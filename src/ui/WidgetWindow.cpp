#include "ui/WidgetWindow.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "platform/DesktopLayer.h"
#include "platform/Wallpaper.h"
#include "ui/Renderer.h"

namespace {

constexpr wchar_t kClass[] = L"DeskBoardWidget";
constexpr UINT_PTR kTickTimer = 1;
constexpr float kMarginNew = 40.f;  // primera vez: a 40 DIP del borde derecho del monitor principal
constexpr float kResizeDip = 14.f;  // esquina inferior derecha
constexpr float kRimDip = 9.f;      // borde de un widget redondo

void registerOnce(HINSTANCE inst, WNDPROC proc) {
  static bool done = false;
  if (done) return;
  WNDCLASSW wc{};
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
  done = true;
}

}  // namespace

WidgetWindow::WidgetWindow(App& app, const wchar_t* title) : app_(app) {
  registerOnce(app.inst, proc);
  hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, kClass, title, WS_POPUP, 0, 0, 1, 1, nullptr, nullptr,
                          app.inst, this);
  dpi_ = GetDpiForWindow(hwnd_);
}

WidgetWindow::~WidgetWindow() {
  if (!hwnd_) return;
  KillTimer(hwnd_, kTickTimer);
  DesktopLayer::detach(hwnd_);
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
  DestroyWindow(hwnd_);
}

SIZE WidgetWindow::sizePx() const {
  return {static_cast<LONG>(std::lround(widthDip_ * scale())),
          static_cast<LONG>(std::lround(heightFor(widthDip_) * scale()))};
}

void WidgetWindow::show() {
  reposition(app_.monitors);
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  DesktopLayer::attach(hwnd_);
  refresh();
}

void WidgetWindow::reposition(const std::vector<MonitorInfo>& mons) {
  if (mons.empty()) return;
  widthDip_ = std::clamp(placed() && place().w > 0 ? static_cast<float>(place().w) : defaultWidth(), minWidth(),
                         maxWidth());
  Placement p = place();
  p.w = static_cast<int>(std::lround(widthDip_));
  p.h = static_cast<int>(std::lround(heightFor(widthDip_)));
  if (!placed()) {
    const MonitorInfo* m = &mons[0];
    for (const auto& mi : mons)
      if (mi.primary) m = &mi;
    const float s = m->dpi / 96.f;
    const int workW = static_cast<int>((m->work.right - m->work.left) / s);
    p = {m->id, workW - p.w - static_cast<int>(kMarginNew), static_cast<int>(defaultTop()), p.w, p.h};
  }
  const Resolved r = resolvePlacement(p, mons);
  dpi_ = mons[r.monitorIndex].dpi;
  SetWindowPos(hwnd_, nullptr, r.rect.left, r.rect.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  dpi_ = GetDpiForWindow(hwnd_);
  render();
}

void WidgetWindow::applySettings() {
  reposition(app_.monitors);  // el estilo puede cambiar el alto o los límites del ancho
  refresh();
}

void WidgetWindow::refresh() {
  onTick();
  render();
  scheduleTick();
}

void WidgetWindow::scheduleTick() {
  const int ms = msToNextTick();
  if (ms < 0) {
    KillTimer(hwnd_, kTickTimer);
    return;
  }
  // Windows puede agrupar los tics de varios widgets en un solo despertar.
  SetCoalescableTimer(hwnd_, kTickTimer, static_cast<UINT>(ms), nullptr, TIMERV_DEFAULT_COALESCING);
}

uint32_t WidgetWindow::glassFor(uint32_t color) const {
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  const SIZE sz = sizePx();
  const RECT area{wr.left, wr.top, wr.left + sz.cx, wr.top + sz.cy};
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(MonitorFromRect(&area, MONITOR_DEFAULTTONEAREST), &mi);
  const float tint = std::clamp(app_.state.settings.tintPercent, 10, 80) / 100.f;
  return glassColor(color, averageUnder(Wallpaper::current(), area, mi.rcMonitor), tint);
}

void WidgetWindow::render() {
  SIZE size = sizePx();
  if (size.cx <= 0 || size.cy <= 0) return;
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  const float wd = size.cx / scale(), hd = size.cy / scale();
  Renderer& r = Renderer::get();
  HBITMAP bmp = r.paintCustomDib(size.cx, size.cy, dpi_, [&] { draw(r, wd, hd); });
  HDC screen = GetDC(nullptr);
  HDC mem = CreateCompatibleDC(screen);
  HGDIOBJ old = SelectObject(mem, bmp);
  BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  POINT src{0, 0}, dst{wr.left, wr.top};
  UpdateLayeredWindow(hwnd_, screen, &dst, &size, mem, &src, 0, &bf, ULW_ALPHA);
  SelectObject(mem, old);
  DeleteDC(mem);
  ReleaseDC(nullptr, screen);
  DeleteObject(bmp);
}

// Tapado si ninguno de cinco puntos (centro y esquinas) cae en este widget. Barato: sin pintar nada.
bool WidgetWindow::covered() const {
  RECT r;
  GetWindowRect(hwnd_, &r);
  const LONG ix = std::max<LONG>(2, (r.right - r.left) / 6), iy = std::max<LONG>(2, (r.bottom - r.top) / 6);
  const POINT pts[5] = {{(r.left + r.right) / 2, (r.top + r.bottom) / 2},
                        {r.left + ix, r.top + iy},
                        {r.right - ix, r.top + iy},
                        {r.left + ix, r.bottom - iy},
                        {r.right - ix, r.bottom - iy}};
  for (const POINT& p : pts)
    if (GetAncestor(WindowFromPoint(p), GA_ROOT) == hwnd_) return false;
  return true;
}

bool WidgetWindow::inResizeZone(POINT p) const {
  const SIZE sz = sizePx();
  if (!round()) return p.x >= sz.cx - kResizeDip * scale() && p.y >= sz.cy - kResizeDip * scale();
  const float R = sz.cx / 2.f, dx = p.x - R, dy = p.y - R;
  return std::sqrt(dx * dx + dy * dy) >= R - kRimDip * scale();
}

void WidgetWindow::finishGesture() {
  const bool changed = moving_ || resizing_;
  const bool click = pressed_ && !changed;
  pressed_ = moving_ = resizing_ = false;
  if (click) {
    onClickAt(pressClient_.x / scale(), pressClient_.y / scale());
    return;
  }
  if (!changed) return;
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  place() = placementFromRect(wr, app_.monitors);
  place().w = static_cast<int>(std::lround(widthDip_));
  placed() = true;
  app_.markDirty();
  render();  // el color del cristal depende de lo que hay detrás
}

void WidgetWindow::showMenu() {
  HMENU m = CreatePopupMenu();
  buildMenu(m);
  POINT pt;
  GetCursorPos(&pt);
  SetForegroundWindow(hwnd_);  // para que el menú se cierre al hacer clic fuera
  const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, hwnd_, nullptr);
  DestroyMenu(m);
  if (cmd) onMenu(cmd);
}

LRESULT CALLBACK WidgetWindow::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* self = static_cast<WidgetWindow*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    self->hwnd_ = h;
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
  }
  auto* self = reinterpret_cast<WidgetWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (!self) return DefWindowProcW(h, msg, wp, lp);
  return self->handle(msg, wp, lp);
}

LRESULT WidgetWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
  DesktopLayer::handle(hwnd_, msg, wp, lp);
  switch (msg) {
    case WM_TIMER:
      if (wp == kTickTimer) {
        KillTimer(hwnd_, kTickTimer);
        if (pauseWhenCovered() && covered()) scheduleTick();  // tapado: ni mide ni pinta
        else refresh();
      } else {
        onTimer(wp);
      }
      return 0;
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;  // no recibe teclado: no se queda con el foco
    case WM_LBUTTONDOWN: {
      onHoverEnd();
      pressClient_ = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      pressed_ = true;
      moving_ = resizing_ = false;
      GetCursorPos(&pressCursor_);
      RECT wr;
      GetWindowRect(hwnd_, &wr);
      pressWindow_ = {wr.left, wr.top};
      startW_ = widthDip_;
      resizing_ = inResizeZone(pressClient_);
      ownDrag_ = !resizing_ && beginDragAt(pressClient_.x / scale(), pressClient_.y / scale());
      SetCapture(hwnd_);
      return 0;
    }
    case WM_MOUSEMOVE: {
      if (!pressed_) {
        if (wantsHover()) {
          TRACKMOUSEEVENT t{sizeof t, TME_HOVER | TME_LEAVE, hwnd_, HOVER_DEFAULT};
          TrackMouseEvent(&t);
          onHoverMove(GET_X_LPARAM(lp) / scale(), GET_Y_LPARAM(lp) / scale());
        }
        return 0;
      }
      if (ownDrag_) {
        dragTo(GET_X_LPARAM(lp) / scale(), GET_Y_LPARAM(lp) / scale());
        return 0;
      }
      POINT c;
      GetCursorPos(&c);
      const int dx = c.x - pressCursor_.x, dy = c.y - pressCursor_.y;
      if (resizing_) {
        const float w = std::clamp(std::round(startW_ + std::max(dx, dy) / scale()), minWidth(), maxWidth());
        if (w != widthDip_) {
          widthDip_ = w;
          render();
        }
        return 0;
      }
      if (!moving_ && (std::abs(dx) > GetSystemMetrics(SM_CXDRAG) || std::abs(dy) > GetSystemMetrics(SM_CYDRAG)))
        moving_ = true;
      if (moving_) {
        const SIZE sz = sizePx();
        const int x = pressWindow_.x + dx, y = pressWindow_.y + dy;
        // Alinear al arrastrar: con los bordes de notas, calendario y los demás widgets.
        const SnapOffset s = app_.snapOffset({x, y, x + sz.cx, y + sz.cy}, 0, hwnd_);
        SetWindowPos(hwnd_, nullptr, x + s.dx, y + s.dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      }
      return 0;
    }
    case WM_MOUSEHOVER:
      if (!pressed_ && wantsHover()) onHover(GET_X_LPARAM(lp) / scale(), GET_Y_LPARAM(lp) / scale());
      return 0;
    case WM_MOUSELEAVE:
      onHoverEnd();
      return 0;
    case WM_LBUTTONUP:
      if (pressed_) ReleaseCapture();  // WM_CAPTURECHANGED termina el gesto
      return 0;
    case WM_CAPTURECHANGED:
      if (ownDrag_) {
        pressed_ = ownDrag_ = false;
        return 0;
      }
      if (pressed_) finishGesture();
      return 0;
    case WM_RBUTTONUP:
      onHoverEnd();
      showMenu();
      return 0;
    case WM_SETCURSOR: {
      POINT p;
      GetCursorPos(&p);
      ScreenToClient(hwnd_, &p);
      LPCWSTR own = inResizeZone(p) ? nullptr : cursorAt(p.x / scale(), p.y / scale());
      SetCursor(LoadCursorW(nullptr, own ? own : inResizeZone(p) ? IDC_SIZENWSE : IDC_SIZEALL));
      return TRUE;
    }
    case WM_DPICHANGED: {
      dpi_ = HIWORD(wp);
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
      render();  // el ancho se guarda en DIPs: mismo tamaño aparente en otro monitor
      return 0;
    }
    case WM_CLOSE:
      return 0;  // se ocultan desde su menú o desde la bandeja, nunca desde fuera
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}
