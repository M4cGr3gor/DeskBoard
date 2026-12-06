#include "ui/DragController.h"

#include "app/App.h"
#include "ui/NoteWindow.h"
#include "ui/Renderer.h"

namespace {

constexpr wchar_t kClass[] = L"DeskBoardDrag";
// Recto y del mismo tamaño que la hoja: el fantasma está donde quedará la nota (y se puede alinear a ojo).
constexpr float kGhostOpacity = 0.5f, kGhostScale = 1.f, kGhostAngle = 0.f;

void updateLayered(HWND h, HBITMAP bmp, POINT pos, SIZE size) {
  HDC screen = GetDC(nullptr);
  HDC mem = CreateCompatibleDC(screen);
  HGDIOBJ old = SelectObject(mem, bmp);
  BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  POINT src{0, 0};
  UpdateLayeredWindow(h, screen, &pos, &size, mem, &src, 0, &bf, ULW_ALPHA);
  SelectObject(mem, old);
  DeleteDC(mem);
  ReleaseDC(nullptr, screen);
}

void registerClassOnce(HINSTANCE inst, WNDPROC proc) {
  static bool done = false;
  if (done) return;
  WNDCLASSW wc{};
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_SIZEALL);
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
  done = true;
}

HWND createLayered(HINSTANCE inst, void* self) {
  return CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                         kClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr, nullptr, inst, self);
}

}  // namespace

void DragController::begin(App& app, uint64_t bookId, POINT grab, bool showSilhouette) {
  if (active()) return;
  NoteWindow* w = app.windowFor(bookId);
  if (!w) return;
  app_ = &app;
  id_ = bookId;
  grab_ = grab;
  target_ = 0;
  snap_ = {};
  registerClassOnce(app.inst, proc);

  const RECT sheet = w->sheetScreenRect();
  sheetPx_ = {sheet.right - sheet.left, sheet.bottom - sheet.top};

  if (showSilhouette) {
    silhouette_ = createLayered(app.inst, this);
    HBITMAP s = Renderer::get().paintOutlineDib(sheetPx_.cx, sheetPx_.cy, w->dpi());
    updateLayered(silhouette_, s, {sheet.left, sheet.top}, sheetPx_);
    DeleteObject(s);
    ShowWindow(silhouette_, SW_SHOWNOACTIVATE);
  }

  ghost_ = createLayered(app.inst, this);
  HBITMAP g = w->renderGhost(ghostPx_, kGhostOpacity, kGhostScale, kGhostAngle);
  GetCursorPos(&last_);
  const POINT pos{last_.x - grab_.x + sheetPx_.cx / 2 - ghostPx_.cx / 2,
                  last_.y - grab_.y + sheetPx_.cy / 2 - ghostPx_.cy / 2};
  updateLayered(ghost_, g, pos, ghostPx_);
  DeleteObject(g);
  ShowWindow(ghost_, SW_SHOWNOACTIVATE);
  w->hide();
  SetCapture(ghost_);
}

void DragController::move(POINT p) {
  if (!active() || (p.x == last_.x && p.y == last_.y)) return;
  last_ = p;
  // Alinear al arrastrar: la hoja salta al borde igual de otra nota o del calendario cercano; al soltar queda ahí.
  const int left = p.x - grab_.x, top = p.y - grab_.y;
  snap_ = app_->snapOffset({left, top, left + sheetPx_.cx, top + sheetPx_.cy}, id_, nullptr);
  SetWindowPos(ghost_, HWND_TOPMOST, left + snap_.dx + sheetPx_.cx / 2 - ghostPx_.cx / 2,
               top + snap_.dy + sheetPx_.cy / 2 - ghostPx_.cy / 2, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  // Destino al agrupar: la nota que de verdad se ve bajo el puntero (el fantasma y la silueta son transparentes
  // al ratón), así que nunca una tapada por otra ventana; y solo si el puntero está sobre su hoja.
  uint64_t target = 0;
  const HWND under = GetAncestor(WindowFromPoint(p), GA_ROOT);
  for (const auto& b : app_->state.books) {
    if (b.id == id_ || !b.open) continue;
    NoteWindow* w = app_->windowFor(b.id);
    if (!w || (w->hwnd() != under && w->tabsHwnd() != under && w->tabGlassHwnd() != under)) continue;  // sus pestañas cuentan
    const RECT r = w->sheetScreenRect();
    if (PtInRect(&r, p)) target = b.id;
    break;
  }
  setTarget(target);
}

void DragController::setTarget(uint64_t target) {
  if (target == target_) return;
  if (NoteWindow* old = app_->windowFor(target_)) old->setDropTarget(false);
  target_ = target;
  if (NoteWindow* now = app_->windowFor(target_)) now->setDropTarget(true);
}

void DragController::finish(bool commit) {
  if (!active()) return;
  HWND g = ghost_;
  ghost_ = nullptr;  // antes de soltar la captura: WM_CAPTURECHANGED no debe volver a entrar
  if (GetCapture() == g) ReleaseCapture();
  DestroyWindow(g);
  if (silhouette_) DestroyWindow(silhouette_);
  silhouette_ = nullptr;

  const uint64_t target = target_;
  setTarget(0);
  if (commit && target) {
    app_->mergeBooks(target, id_);
    return;
  }
  Book* b = app_->book(id_);
  NoteWindow* w = app_->windowFor(id_);
  if (!b || !w) return;
  if (commit) {
    POINT cur;
    GetCursorPos(&cur);
    const int left = cur.x - grab_.x + snap_.dx, top = cur.y - grab_.y + snap_.dy;
    const RECT r{left, top, left + sheetPx_.cx, top + sheetPx_.cy};
    // El tamaño se conserva en DIPs: al cambiar de monitor con otra escala la nota se ve igual de grande.
    Placement p = placementFromRect(r, app_->monitors);
    p.w = b->place.w;
    p.h = b->place.h;
    const bool notebook = b->pages.size() > 1;
    const SizeF over = notebook ? notebookOverhang() : SizeF{0, 0};
    const Resolved inside = resolvePlacement(p, app_->monitors, static_cast<int>(over.width + 0.99f),
                                             static_cast<int>(over.height + 0.99f));
    const Placement clamped = placementFromRect(inside.rect, app_->monitors);
    p.monitorId = clamped.monitorId;
    p.x = clamped.x;
    p.y = clamped.y;
    b->place = p;
    app_->markDirty();
  }
  w->reposition(app_->monitors);
  w->show();
}

LRESULT CALLBACK DragController::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE)
    SetWindowLongPtrW(h, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
  auto* self = reinterpret_cast<DragController*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (self && h == self->ghost_) {
    switch (msg) {
      case WM_MOUSEMOVE: {
        // El fantasma no recibe teclado: Esc se consulta aquí y cancela (la nota vuelve a su sitio).
        if (GetAsyncKeyState(VK_ESCAPE) & 0x8000) {
          self->finish(false);
          return 0;
        }
        POINT p;
        GetCursorPos(&p);
        self->move(p);
        return 0;
      }
      case WM_LBUTTONUP:
        self->finish(true);
        return 0;
      case WM_CAPTURECHANGED:
        if (reinterpret_cast<HWND>(lp) != h) self->finish(false);
        return 0;
    }
  }
  return DefWindowProcW(h, msg, wp, lp);
}
