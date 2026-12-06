#include "ui/NoteWindow.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "platform/DesktopLayer.h"
#include "platform/Glass.h"
#include "ui/EditMenu.h"
#include "ui/Theme.h"

namespace {
constexpr wchar_t kClass[] = L"DeskBoardNote";
constexpr float kWheelStep = 40.f;

bool keyDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }
}  // namespace

void NoteWindow::registerClass(HINSTANCE inst) {
  WNDCLASSW wc{};
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = nullptr;  // se elige en WM_SETCURSOR
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
}

NoteWindow::NoteWindow(App& app, uint64_t bookId) : app_(app), id_(bookId) {
  hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, L"DeskBoard", WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, app.inst,
                          this);
  Glass::apply(hwnd_);
  reposition(app_.monitors);
}

NoteWindow::~NoteWindow() {
  tabs_.reset();
  if (hwnd_) {
    DesktopLayer::detach(hwnd_);
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    DestroyWindow(hwnd_);
  }
}

Book* NoteWindow::book() const { return app_.book(id_); }

Page* NoteWindow::page() const {
  Book* b = book();
  return b ? &b->pages[b->current] : nullptr;
}

void NoteWindow::show() {
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  DesktopLayer::attach(hwnd_);
}

void NoteWindow::commitPendingEdit() {
  if (view_.focus != Focus::AddItem || editorStale()) return;
  view_.addText = editor_.text();
  commitAddText();
  setFocusTarget(Focus::AddItem, -1);
}

void NoteWindow::presentNew() {
  DesktopLayer::raise(hwnd_);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  setFocusTarget(Focus::Title, -1);
  editor_.selectAll();
  syncFromEditor(false);
}

void NoteWindow::reposition(const std::vector<MonitorInfo>& mons) {
  Book* b = book();
  if (!b || mons.empty()) return;
  const bool notebook = b->pages.size() > 1;
  const SizeF over = notebook ? notebookOverhang() : SizeF{0, 0};  // lo que sobresale también debe caber
  const Resolved r = resolvePlacement(b->place, mons, static_cast<int>(std::ceil(over.width)),
                                      static_cast<int>(std::ceil(over.height)));
  dpi_ = mons[r.monitorIndex].dpi;
  sheetW_ = (r.rect.right - r.rect.left) / scale();
  sheetH_ = (r.rect.bottom - r.rect.top) / scale();
  const SizeF win = windowSizeDip(sheetW_, sheetH_, b->pages.size());
  SetWindowPos(hwnd_, nullptr, r.rect.left, r.rect.top, static_cast<int>(std::lround(win.width * scale())),
               static_cast<int>(std::lround(win.height * scale())), SWP_NOZORDER | SWP_NOACTIVATE);
  dpi_ = GetDpiForWindow(hwnd_);
  relayout();
}

void NoteWindow::relayout() {
  Book* b = book();
  if (!b) return;
  layout_ = computeLayout(sheetW_, sheetH_, b->pages.size(), view_.paletteOpen, view_.confirmOpen, b->current);
  content_ = Renderer::get().buildContent(b->pages[b->current], layout_, view_);
  const float maxScroll = std::max(0.f, content_.height - layout_.body.height());
  view_.scrollY = std::clamp(view_.scrollY, 0.f, maxScroll);
  updateShape();
  syncTabs();
  InvalidateRect(hwnd_, nullptr, FALSE);
}

void NoteWindow::refresh() {
  Book* b = book();
  if (!b) return;
  if (editorStale() ||
      (view_.focus == Focus::Item && view_.focusItem >= static_cast<int>(b->pages[b->current].items.size())))
    resetEditing();
  const SizeF want = windowSizeDip(sheetW_, sheetH_, b->pages.size());
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  const int w = static_cast<int>(std::lround(want.width * scale())), h = static_cast<int>(std::lround(want.height * scale()));
  if (wr.right - wr.left != w || wr.bottom - wr.top != h)
    SetWindowPos(hwnd_, nullptr, 0, 0, w, h, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  relayout();
}

void NoteWindow::applySettings() {
  InvalidateRect(hwnd_, nullptr, FALSE);
  syncTabs();
}

void NoteWindow::syncTabs() {
  Book* b = book();
  if (!b || b->pages.size() < 2) {
    tabs_.reset();
    return;
  }
  if (!tabs_) tabs_ = std::make_unique<TabsWindow>(app_.inst, hwnd_);
  tabs_->update(*b, layout_, dpi_, app_.state.settings);
}

RECT NoteWindow::sheetScreenRect() const {
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  return {wr.left, wr.top, wr.left + static_cast<LONG>(std::lround(sheetW_ * scale())),
          wr.top + static_cast<LONG>(std::lround(sheetH_ * scale()))};
}

HBITMAP NoteWindow::renderGhost(SIZE& size, float opacity, float ghostScale, float angleDeg) {
  Book* b = book();
  if (!b) return nullptr;
  // Caja simétrica alrededor del centro de la hoja, con sitio para pestañas, hojas detrás, escala y giro.
  const float wd = (sheetW_ + 2 * kTabStripW) * 1.1f + 20, hd = (sheetH_ + 4 * kUnderOffset) * 1.1f + 20;
  size = {static_cast<LONG>(std::lround(wd * scale())), static_cast<LONG>(std::lround(hd * scale()))};
  ViewState v = view_;
  v.focused = false;
  v.hoverItem = -1;
  return Renderer::get().paintToDib(size.cx, size.cy, *b, layout_, content(), v, dpi_, app_.state.settings, opacity,
                                    ghostScale, angleDeg);
}

// Una libreta tiene pestañas y hojas detrás: la ventana se recorta a esa forma para que el cristal no asome fuera.
void NoteWindow::updateShape() {
  Book* b = book();
  // Solo cuando cambia algo que afecta a la forma: rehacer la región en cada tecla fuerza redibujados del marco.
  const ShapeKey key{b ? b->pages.size() : 0, dpi_, sheetW_, sheetH_};
  if (key == shapeKey_) return;
  shapeKey_ = key;
  // Todo (pestañas incluidas) cabe en la hoja: sin región, las esquinas las redondea el sistema.
  SetWindowRgn(hwnd_, nullptr, TRUE);
}

void NoteWindow::paint() {
  PAINTSTRUCT ps;
  HDC dc = BeginPaint(hwnd_, &ps);
  if (Book* b = book()) {
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Renderer::get().paint(dc, rc, *b, layout_, content(), view_, dpi_, app_.state.settings);
  }
  EndPaint(hwnd_, &ps);
  releaseContent();
}

// Los textos maquetados (DirectWrite) de una nota pesan ~0,1 MB: en reposo no se guardan. Se rehacen al pintar o
// al pasar el ratón; mientras se edita o el ratón está encima, se conservan.
const Content& NoteWindow::content() const {
  if (!content_.title)
    if (const Book* b = book()) content_ = Renderer::get().buildContent(b->pages[b->current], layout_, view_);
  return content_;
}

void NoteWindow::releaseContent() {
  if (!view_.focused && !trackingLeave_ && gesture_ == Gesture::None && !selecting_) content_ = Content{};
}

// ---------- Edición ----------

void NoteWindow::commitAddText() {
  Page* p = page();
  if (!p || view_.addText.empty()) return;
  if (addItem(*p, view_.addText) != SIZE_MAX) app_.markDirty();
  view_.addText.clear();
}

bool NoteWindow::editorStale() const {
  const Book* b = book();
  return view_.focus != Focus::None && (!b || b->current != boundCurrent_ || b->pages.size() != boundPages_);
}

void NoteWindow::resetEditing() {
  view_.focus = Focus::None;
  view_.focusItem = -1;
  view_.addText.clear();
  view_.confirmOpen = false;
  view_.caret = view_.anchor = 0;
  editor_ = TextBuffer();
  selecting_ = false;
}

void NoteWindow::setFocusTarget(Focus f, int item) {
  if (editorStale()) resetEditing();
  Page* p = page();
  if (!p) return;
  boundCurrent_ = book()->current;
  boundPages_ = book()->pages.size();
  if (view_.focus == Focus::AddItem && f != Focus::AddItem) commitAddText();
  view_.focus = f;
  view_.focusItem = item;
  view_.titleScrollX = 0;
  switch (f) {
    case Focus::Title: editor_ = TextBuffer(p->title, false); break;
    case Focus::BodyText: editor_ = TextBuffer(p->text, true); break;
    case Focus::Item: editor_ = TextBuffer(p->items[static_cast<size_t>(item)].text, false); break;
    case Focus::AddItem: editor_ = TextBuffer(view_.addText, false); break;
    case Focus::None: editor_ = TextBuffer(); break;
  }
  view_.caret = editor_.caret();
  view_.anchor = editor_.anchor();
  relayout();
}

void NoteWindow::syncFromEditor(bool modelChanged) {
  Page* p = page();
  if (!p) return;
  if (modelChanged) {
    switch (view_.focus) {
      case Focus::Title: p->title = editor_.text(); break;
      case Focus::BodyText: p->text = editor_.text(); break;
      case Focus::Item: p->items[static_cast<size_t>(view_.focusItem)].text = editor_.text(); break;
      case Focus::AddItem: view_.addText = editor_.text(); break;
      case Focus::None: break;
    }
    if (view_.focus != Focus::AddItem && view_.focus != Focus::None) app_.markDirty();
  }
  view_.caret = editor_.caret();
  view_.anchor = editor_.anchor();
  relayout();
  ensureCaretVisible();
}

const ContentRow* NoteWindow::rowFor(Focus f, int item) const {
  for (const auto& r : content().rows) {
    if (f == Focus::BodyText && r.item == -1) return &r;
    if (f == Focus::Item && r.item == item) return &r;
    if (f == Focus::AddItem && r.item == -2) return &r;
  }
  return nullptr;
}

const ContentRow* NoteWindow::rowAt(float cy) const {
  if (content().rows.empty()) return nullptr;
  for (const auto& r : content().rows)
    if (cy < r.top + r.height) return &r;
  return &content().rows.back();
}

size_t NoteWindow::hitTextPos(IDWriteTextLayout* l, float x, float y) const {
  BOOL trailing = FALSE, inside = FALSE;
  DWRITE_HIT_TEST_METRICS m{};
  l->HitTestPoint(x, y, &trailing, &inside, &m);
  return m.textPosition + (trailing ? m.length : 0);
}

void NoteWindow::ensureCaretVisible() {
  if (view_.focus == Focus::Title && content().title) {  // título: desplazamiento horizontal
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    content().title->HitTestTextPosition(static_cast<UINT32>(view_.caret), FALSE, &x, &y, &m);
    DWRITE_TEXT_METRICS tm{};
    content().title->GetMetrics(&tm);
    const float before = view_.titleScrollX;
    view_.titleScrollX = scrollToShow(before, x, layout_.title.width(), tm.widthIncludingTrailingWhitespace);
    if (view_.titleScrollX != before) InvalidateRect(hwnd_, nullptr, FALSE);
    return;
  }
  const ContentRow* r = rowFor(view_.focus, view_.focusItem);
  if (!r || !r->layout) return;
  float x = 0, y = 0;
  DWRITE_HIT_TEST_METRICS m{};
  r->layout->HitTestTextPosition(static_cast<UINT32>(r->placeholder ? 0 : view_.caret), FALSE, &x, &y, &m);
  const float top = r->top + y, bottom = top + m.height, h = layout_.body.height();
  const float before = view_.scrollY;
  if (top < view_.scrollY) view_.scrollY = top;
  else if (bottom > view_.scrollY + h) view_.scrollY = bottom - h;
  view_.scrollY = std::clamp(view_.scrollY, 0.f, std::max(0.f, content().height - h));
  if (view_.scrollY != before) InvalidateRect(hwnd_, nullptr, FALSE);
}

void NoteWindow::placeCaretFromPoint(float x, float y, bool extend) {
  if (view_.focus == Focus::Title) {
    editor_.setCaret(hitTextPos(content().title.Get(), x - layout_.title.l + view_.titleScrollX, y - layout_.title.t),
                     extend);
  } else if (const ContentRow* r = rowFor(view_.focus, view_.focusItem)) {
    if (r->placeholder) {
      editor_.setCaret(0, false);
    } else {
      const float cy = y - layout_.body.t + view_.scrollY;
      // Un clic en el hueco bajo el texto lleva el cursor al final, como en una hoja de papel.
      const bool below = view_.focus == Focus::BodyText && cy > r->top + r->height;
      editor_.setCaret(below ? editor_.text().size()
                             : hitTextPos(r->layout.Get(), x - layout_.body.l - r->textLeft, cy - r->top),
                       extend);
    }
  }
  syncFromEditor(false);
}

bool NoteWindow::moveVertical(bool up, bool extend) {
  Page* p = page();
  const ContentRow* r = rowFor(view_.focus, view_.focusItem);
  if (!p || !r || !r->layout) return false;
  float x = 0, y = 0;
  DWRITE_HIT_TEST_METRICS m{};
  r->layout->HitTestTextPosition(static_cast<UINT32>(r->placeholder ? 0 : editor_.caret()), FALSE, &x, &y, &m);
  DWRITE_TEXT_METRICS tm{};
  r->layout->GetMetrics(&tm);
  const bool firstLine = y < 1.f, lastLine = y + m.height >= tm.height - 1.f;
  if (p->type == PageType::Todo && !extend && (up ? firstLine : lastLine)) {
    // Flechas entre tareas: ↑ en la primera línea va a la anterior, ↓ en la última a la siguiente.
    const int n = static_cast<int>(p->items.size());
    if (view_.focus == Focus::AddItem) {
      if (up && n > 0) setFocusTarget(Focus::Item, n - 1);
    } else if (up) {
      if (view_.focusItem > 0) setFocusTarget(Focus::Item, view_.focusItem - 1);
    } else {
      if (view_.focusItem + 1 < n) setFocusTarget(Focus::Item, view_.focusItem + 1);
      else setFocusTarget(Focus::AddItem, -1);
    }
    syncFromEditor(false);
    return true;
  }
  if (up && firstLine) editor_.setCaret(0, extend);
  else if (!up && lastLine) editor_.setCaret(editor_.text().size(), extend);
  else editor_.setCaret(hitTextPos(r->layout.Get(), x, up ? y - 1.f : y + m.height + 1.f), extend);
  syncFromEditor(false);
  return true;
}

Hit NoteWindow::hitAt(float x, float y) const {
  Hit hit = hitTest(layout_, x, y);
  if (hit.kind == HitKind::Title && view_.focus != Focus::Title && content().title) {
    DWRITE_TEXT_METRICS m{};
    content().title->GetMetrics(&m);
    if (x > layout_.title.l + std::max(m.widthIncludingTrailingWhitespace, 20.f) + 6) hit.kind = HitKind::Drag;
  }
  return hit;
}

void NoteWindow::onMouseDown(float x, float y, bool shift) {
  if (editorStale()) resetEditing();
  Page* p = page();
  if (!p) return;
  const Hit hit = hitAt(x, y);
  switch (hit.kind) {
    case HitKind::Title:
      if (view_.focus != Focus::Title) setFocusTarget(Focus::Title, -1);
      placeCaretFromPoint(x, y, shift);
      selecting_ = true;
      SetCapture(hwnd_);
      return;
    case HitKind::Body: {
      if (p->type == PageType::Text) {
        if (view_.focus != Focus::BodyText) setFocusTarget(Focus::BodyText, -1);
        placeCaretFromPoint(x, y, shift);
        selecting_ = true;
        SetCapture(hwnd_);
        return;
      }
      const float cy = y - layout_.body.t + view_.scrollY, bx = x - layout_.body.l;
      const ContentRow* r = rowAt(cy);
      if (!r) return;
      if (r->item >= 0) {
        const RectF& ck = r->check;
        if (RectF{ck.l - 3, r->top, ck.r + 3, r->top + r->height}.contains(bx, cy)) {
          toggleItem(*p, static_cast<size_t>(r->item));
          app_.markDirty();
          relayout();
          return;
        }
        if (view_.hoverItem == r->item && r->del.contains(bx, cy)) {
          const int removed = r->item;
          if (view_.focus == Focus::Item) setFocusTarget(Focus::None, -1);
          removeItem(*p, static_cast<size_t>(removed));
          view_.hoverItem = -1;
          app_.markDirty();
          relayout();
          return;
        }
        if (view_.focus != Focus::Item || view_.focusItem != r->item) setFocusTarget(Focus::Item, r->item);
      } else if (view_.focus != Focus::AddItem) {
        setFocusTarget(Focus::AddItem, -1);
      }
      placeCaretFromPoint(x, y, shift);
      selecting_ = true;
      SetCapture(hwnd_);
      return;
    }
    case HitKind::Drag:
    case HitKind::Resize:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      gesture_ = hit.kind == HitKind::Drag ? Gesture::DragPending : Gesture::Resizing;
      GetCursorPos(&gestureStart_);
      startW_ = sheetW_;
      startH_ = sheetH_;
      SetCapture(hwnd_);
      return;
    case HitKind::ColorDot:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      view_.paletteOpen = !view_.paletteOpen;
      relayout();
      return;
    case HitKind::Swatch:
      p->color = kWidgetColors[static_cast<size_t>(hit.index)];
      view_.paletteOpen = false;
      app_.markDirty();
      relayout();
      return;
    case HitKind::Trash:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      if (pageHasContent(*p)) {
        view_.confirmOpen = true;
        relayout();
      } else {
        app_.deletePage(id_);  // puede ocultar esta ventana: no tocar nada después
      }
      return;
    case HitKind::ConfirmYes:
      resetEditing();
      app_.deletePage(id_);
      return;
    case HitKind::ConfirmNo:
      view_.confirmOpen = false;
      relayout();
      return;
    case HitKind::Close:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      app_.closeBook(id_);
      return;
    case HitKind::Tab:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      gesture_ = Gesture::TabPending;
      gestureTab_ = hit.index;
      GetCursorPos(&gestureStart_);
      SetCapture(hwnd_);
      return;
    case HitKind::TypeBtn:
      setFocusTarget(Focus::None, -1);
      if (p->type == PageType::Text) convertToTodo(*p);
      else convertToText(*p);
      view_.scrollY = 0;
      app_.markDirty();
      relayout();
      return;
    default:
      if (view_.focus != Focus::None) setFocusTarget(Focus::None, -1);
      return;
  }
}

void NoteWindow::focusForMenu(float x, float y) {
  if (editorStale()) resetEditing();
  Page* p = page();
  if (!p) return;
  const Hit hit = hitAt(x, y);
  Focus target = Focus::None;
  int item = -1;
  if (hit.kind == HitKind::Title) {
    target = Focus::Title;
  } else if (hit.kind == HitKind::Body) {
    if (p->type == PageType::Text) {
      target = Focus::BodyText;
    } else {
      const float cy = y - layout_.body.t + view_.scrollY, bx = x - layout_.body.l;
      const ContentRow* r = rowAt(cy);
      if (!r) return;
      if (r->item >= 0) {
        if (bx < r->check.r + 3 || bx >= r->del.l) return;  // casilla o aspa: no son texto
        target = Focus::Item;
        item = r->item;
      } else {
        target = Focus::AddItem;
      }
    }
  }
  if (target == Focus::None) return;
  if (view_.focus == target && view_.focusItem == item && editor_.hasSelection()) return;  // para copiarla o cortarla
  if (view_.focus != target || view_.focusItem != item) setFocusTarget(target, item);
  placeCaretFromPoint(x, y, false);
}

void NoteWindow::onMouseMove(float x, float y, bool buttonDown) {
  if (gesture_ != Gesture::None && buttonDown) {
    POINT cur;
    GetCursorPos(&cur);
    if (gesture_ == Gesture::TabPending) {
      // Arrastrar una pestaña hacia fuera más de 25 DIP saca esa hoja como nota suelta pegada al cursor.
      const float dist = std::hypot(static_cast<float>(cur.x - gestureStart_.x),
                                    static_cast<float>(cur.y - gestureStart_.y)) / scale();
      if (dist < kDetachDistance) return;
      gesture_ = Gesture::None;
      ReleaseCapture();
      app_.detachAndDrag(id_, static_cast<size_t>(gestureTab_), cur);
      return;
    }
    if (gesture_ == Gesture::DragPending) {
      if (std::abs(cur.x - gestureStart_.x) < GetSystemMetrics(SM_CXDRAG) &&
          std::abs(cur.y - gestureStart_.y) < GetSystemMetrics(SM_CYDRAG))
        return;
      gesture_ = Gesture::None;
      ReleaseCapture();
      const RECT sheet = sheetScreenRect();
      app_.drag.begin(app_, id_, {gestureStart_.x - sheet.left, gestureStart_.y - sheet.top}, true);
      return;
    }
    // Redimensionar: mínimo 150 x 110 DIP y sin salirse del área de trabajo del monitor.
    RECT wr;
    GetWindowRect(hwnd_, &wr);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const SizeF extra = (book() && book()->pages.size() > 1) ? notebookOverhang() : SizeF{0, 0};
    const float maxW = std::max<float>(kMinW, (mi.rcWork.right - wr.left) / scale() - extra.width);
    const float maxH = std::max<float>(kMinH, (mi.rcWork.bottom - wr.top) / scale() - extra.height);
    sheetW_ = std::clamp(startW_ + (cur.x - gestureStart_.x) / scale(), static_cast<float>(kMinW), maxW);
    sheetH_ = std::clamp(startH_ + (cur.y - gestureStart_.y) / scale(), static_cast<float>(kMinH), maxH);
    refresh();
    UpdateWindow(hwnd_);
    return;
  }
  if (selecting_ && buttonDown) {
    placeCaretFromPoint(x, y, true);
    return;
  }
  Page* p = page();
  int hover = -1;
  if (p && p->type == PageType::Todo && layout_.body.contains(x, y)) {
    const ContentRow* r = rowAt(y - layout_.body.t + view_.scrollY);
    if (r && r->item >= 0) hover = r->item;
  }
  if (hover != view_.hoverItem) {
    view_.hoverItem = hover;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
  if (!trackingLeave_) {
    TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, hwnd_, 0};
    trackingLeave_ = TrackMouseEvent(&t) != 0;
  }
}

void NoteWindow::onChar(wchar_t c) {
  if (editorStale()) resetEditing();
  if (view_.focus == Focus::None) return;
  Page* p = page();
  if (!p) return;
  if (c == L'\r') {
    switch (view_.focus) {
      case Focus::BodyText:
        editor_.insert(L"\n");
        syncFromEditor(true);
        break;
      case Focus::Item: {
        const size_t at = insertItemAfter(*p, static_cast<size_t>(view_.focusItem));
        app_.markDirty();
        setFocusTarget(Focus::Item, static_cast<int>(at));
        syncFromEditor(false);
        break;
      }
      case Focus::AddItem:
        view_.addText = editor_.text();
        commitAddText();
        setFocusTarget(Focus::AddItem, -1);
        syncFromEditor(false);
        break;
      default:
        break;
    }
    return;
  }
  if (c < 0x20 || c == 0x7F) return;  // controles (Ctrl+letra, Tab, Retroceso...) van por WM_KEYDOWN
  editor_.insert(std::wstring_view(&c, 1));
  syncFromEditor(true);
}

bool NoteWindow::onKeyDown(UINT vk) {
  if (editorStale()) resetEditing();
  if (vk == VK_ESCAPE && (view_.confirmOpen || view_.paletteOpen)) {
    view_.confirmOpen = view_.paletteOpen = false;
    relayout();
    return true;
  }
  if (view_.focus == Focus::None) return false;
  const bool ctrl = keyDown(VK_CONTROL), shift = keyDown(VK_SHIFT);
  Page* p = page();
  switch (vk) {
    case VK_LEFT: editor_.moveLeft(shift, ctrl); break;
    case VK_RIGHT: editor_.moveRight(shift, ctrl); break;
    case VK_HOME:
      if (ctrl) editor_.setCaret(0, shift);
      else editor_.lineHome(shift);
      break;
    case VK_END:
      if (ctrl) editor_.setCaret(editor_.text().size(), shift);
      else editor_.lineEnd(shift);
      break;
    case VK_UP: return moveVertical(true, shift);
    case VK_DOWN: return moveVertical(false, shift);
    case VK_DELETE: editor_.del(); syncFromEditor(true); return true;
    case VK_BACK:
      // Retroceso en una tarea vacía: la borra y salta al final de la anterior.
      if (p && view_.focus == Focus::Item && editor_.text().empty()) {
        const int i = view_.focusItem;
        view_.focus = Focus::None;
        removeItem(*p, static_cast<size_t>(i));
        app_.markDirty();
        if (i > 0) setFocusTarget(Focus::Item, i - 1);
        else if (!p->items.empty()) setFocusTarget(Focus::Item, 0);
        else setFocusTarget(Focus::AddItem, -1);
        syncFromEditor(false);
        return true;
      }
      editor_.backspace();
      syncFromEditor(true);
      return true;
    case VK_ESCAPE: setFocusTarget(Focus::None, -1); return true;
    default:
      if (!ctrl) return false;
      switch (vk) {
        case 'A': editor_.selectAll(); break;
        case 'C': copySelection(false); return true;
        case 'X': copySelection(true); return true;
        case 'V': paste(); return true;
        case 'Z':
          if (shift ? editor_.redo() : editor_.undo()) syncFromEditor(true);
          return true;
        case 'Y':
          if (editor_.redo()) syncFromEditor(true);
          return true;
        default: return false;
      }
  }
  syncFromEditor(false);
  return true;
}

void NoteWindow::copySelection(bool cut) {
  if (!editor_.hasSelection()) return;
  const std::wstring s = editor_.selectedText();
  if (OpenClipboard(hwnd_)) {
    EmptyClipboard();
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t))) {
      auto* dst = static_cast<wchar_t*>(GlobalLock(mem));
      std::copy(s.c_str(), s.c_str() + s.size() + 1, dst);
      GlobalUnlock(mem);
      if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
    }
    CloseClipboard();
  }
  if (cut) {
    editor_.insert(L"");
    syncFromEditor(true);
  }
}

void NoteWindow::paste() {
  if (!OpenClipboard(hwnd_)) return;
  std::wstring s;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (auto* src = static_cast<const wchar_t*>(GlobalLock(h))) {
      s = src;
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  if (s.empty()) return;
  editor_.insert(s);
  syncFromEditor(true);
}

// ---------- Mensajes ----------

LRESULT CALLBACK NoteWindow::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* self = static_cast<NoteWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    self->hwnd_ = h;
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self = reinterpret_cast<NoteWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (!self) return DefWindowProcW(h, msg, wp, lp);
  return self->handle(msg, wp, lp);
}

LRESULT NoteWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
  DesktopLayer::handle(hwnd_, msg, wp, lp);
  const float x = GET_X_LPARAM(lp) / scale(), y = GET_Y_LPARAM(lp) / scale();
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      paint();
      return 0;
    case WM_MOUSEACTIVATE:
      return MA_ACTIVATE;
    case WM_ACTIVATE:
      if (LOWORD(wp) == WA_INACTIVE && DesktopLayer::isRaised(hwnd_))
        DesktopLayer::lower(hwnd_, reinterpret_cast<HWND>(lp));
      break;
    case WM_SETFOCUS:
      view_.focused = true;
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_KILLFOCUS:
      view_.focused = false;
      if (view_.confirmOpen) {
        view_.confirmOpen = false;
        relayout();
      }
      if (view_.focus == Focus::AddItem) {
        view_.addText = editor_.text();
        setFocusTarget(Focus::None, -1);
      }
      InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    case WM_LBUTTONDOWN:
      SetFocus(hwnd_);
      onMouseDown(x, y, (wp & MK_SHIFT) != 0);
      return 0;
    case WM_MOUSEMOVE:
      onMouseMove(x, y, (wp & MK_LBUTTON) != 0);
      return 0;
    case WM_RBUTTONDOWN:
      SetFocus(hwnd_);
      focusForMenu(x, y);
      return 0;
    case WM_CONTEXTMENU: {  // tras WM_RBUTTONUP, o con la tecla de menú (lp = -1)
      if (view_.focus == Focus::None || editorStale()) return 0;
      switch (showEditMenu(hwnd_, {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)}, editor_.hasSelection())) {
        case EditCmd::Cut: copySelection(true); break;
        case EditCmd::Copy: copySelection(false); break;
        case EditCmd::Paste: paste(); break;
        case EditCmd::None: break;
      }
      return 0;
    }
    case WM_LBUTTONUP:
      if (selecting_) {
        selecting_ = false;
        ReleaseCapture();
      }
      if (gesture_ == Gesture::TabPending) {  // clic en la pestaña: cambiar de hoja
        Book* b = book();
        if (b && gestureTab_ >= 0 && static_cast<size_t>(gestureTab_) < b->pages.size()) {
          b->current = static_cast<size_t>(gestureTab_);
          view_.scrollY = 0;
          app_.markDirty();
          relayout();
        }
      }
      if (gesture_ != Gesture::None) ReleaseCapture();  // WM_CAPTURECHANGED termina el gesto
      return 0;
    case WM_CAPTURECHANGED:
      selecting_ = false;
      if (gesture_ == Gesture::Resizing) {
        if (Book* b = book()) {
          b->place.w = static_cast<int>(std::lround(sheetW_));
          b->place.h = static_cast<int>(std::lround(sheetH_));
          clampSize(b->place);
          app_.markDirty();
        }
      }
      gesture_ = Gesture::None;
      return 0;
    case WM_MOUSELEAVE:
      trackingLeave_ = false;
      if (view_.hoverItem != -1) {
        view_.hoverItem = -1;
        InvalidateRect(hwnd_, nullptr, FALSE);
      }
      releaseContent();
      return 0;
    case WM_MOUSEWHEEL: {
      const float delta = GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA);
      const float maxScroll = std::max(0.f, content().height - layout_.body.height());
      const float before = view_.scrollY;
      view_.scrollY = std::clamp(view_.scrollY - delta * kWheelStep, 0.f, maxScroll);
      if (view_.scrollY != before) InvalidateRect(hwnd_, nullptr, FALSE);
      return 0;
    }
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      const Hit hit = hitAt(pt.x / scale(), pt.y / scale());
      LPCWSTR cur = IDC_ARROW;
      if (hit.kind == HitKind::Resize) cur = IDC_SIZENWSE;
      else if (hit.kind == HitKind::Drag) cur = IDC_SIZEALL;
      else if (hit.kind == HitKind::Title || hit.kind == HitKind::Body) cur = IDC_IBEAM;
      if (hit.kind == HitKind::Body && page() && page()->type == PageType::Todo) {
        const ContentRow* r = rowAt(pt.y / scale() - layout_.body.t + view_.scrollY);
        const float bx = pt.x / scale() - layout_.body.l;
        if (r && r->item >= 0 && (bx < r->check.r + 3 || bx >= r->del.l)) cur = IDC_HAND;
      }
      SetCursor(LoadCursorW(nullptr, cur));
      return TRUE;
    }
    case WM_CHAR:
      onChar(static_cast<wchar_t>(wp));
      return 0;
    case WM_KEYDOWN:
      if (onKeyDown(static_cast<UINT>(wp))) return 0;
      break;
    case WM_WINDOWPOSCHANGED:
      if (tabs_) {
        tabs_->follow();
        if (!(reinterpret_cast<WINDOWPOS*>(lp)->flags & SWP_NOZORDER)) tabs_->stackBelowNote();
      }
      break;
    case WM_SHOWWINDOW:
      if (tabs_) tabs_->setVisible(wp != 0);
      break;
    case WM_DPICHANGED:
      app_.monitors = enumerateMonitors();  // la lista puede no reflejar aún la nueva escala
      reposition(app_.monitors);
      return 0;
    case WM_CLOSE:
      return 0;  // las notas se cierran desde la X o la bandeja, nunca desde fuera
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}
