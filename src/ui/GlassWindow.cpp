#include "ui/GlassWindow.h"

#include <windowsx.h>

#include "app/App.h"
#include "platform/DesktopLayer.h"
#include "platform/Glass.h"
#include "ui/Renderer.h"

namespace {
constexpr wchar_t kClass[] = L"DeskBoardGlass";
}

void GlassWindow::registerClass(HINSTANCE inst) {
  WNDCLASSW wc{};
  wc.style = CS_DBLCLKS;
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
}

GlassWindow::GlassWindow(App& app, const wchar_t* title) : app_(app) {
  hwnd_ = CreateWindowExW(WS_EX_TOOLWINDOW, kClass, title, WS_POPUP, 0, 0, 10, 10, nullptr, nullptr, app.inst, nullptr);
  // Se enlaza después de crearla: durante la creación aún no existe la clase derivada (sus virtuales).
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
  dpi_ = GetDpiForWindow(hwnd_);
  Glass::apply(hwnd_);
}

GlassWindow::~GlassWindow() {
  if (!hwnd_) return;
  DesktopLayer::detach(hwnd_);
  SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
  DestroyWindow(hwnd_);
}

void GlassWindow::setRectPx(const RECT& r) {
  SetWindowPos(hwnd_, nullptr, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOZORDER | SWP_NOACTIVATE);
}

void GlassWindow::showNoActivate() {
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
  DesktopLayer::attach(hwnd_);
}

void GlassWindow::bringAboveNotes() {
  SetWindowPos(hwnd_, HWND_TOP, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

D2D1_POINT_2F GlassWindow::dip(LPARAM lp) const { return {GET_X_LPARAM(lp) / scale(), GET_Y_LPARAM(lp) / scale()}; }

LRESULT CALLBACK GlassWindow::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  auto* self = reinterpret_cast<GlassWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (!self) return DefWindowProcW(h, msg, wp, lp);
  return self->handle(msg, wp, lp);
}

LRESULT GlassWindow::handle(UINT msg, WPARAM wp, LPARAM lp) {
  DesktopLayer::handle(hwnd_, msg, wp, lp);
  switch (msg) {
    case WM_SETFOCUS:
    case WM_KILLFOCUS:
      focused_ = msg == WM_SETFOCUS;
      invalidate();
      break;
    case WM_DPICHANGED: {
      dpi_ = HIWORD(wp);
      const RECT* r = reinterpret_cast<const RECT*>(lp);
      SetWindowPos(hwnd_, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top,
                   SWP_NOZORDER | SWP_NOACTIVATE);
      onDpiChanged();
      invalidate();
      return 0;
    }
  }
  bool handled = false;
  const LRESULT res = onMessage(msg, wp, lp, handled);
  if (handled) return res;
  switch (msg) {
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT: {
      PAINTSTRUCT ps;
      HDC dc = BeginPaint(hwnd_, &ps);
      RECT rc;
      GetClientRect(hwnd_, &rc);
      Renderer& r = Renderer::get();
      if (r.beginPaint(dc, rc, dpi_)) {
        paint(rc.right / scale(), rc.bottom / scale());
        r.endPaint(dc);
      }
      EndPaint(hwnd_, &ps);
      return 0;
    }
    case WM_MOUSEACTIVATE:
      return MA_ACTIVATE;
    case WM_ACTIVATE:
      if (LOWORD(wp) == WA_INACTIVE && DesktopLayer::isRaised(hwnd_))
        DesktopLayer::lower(hwnd_, reinterpret_cast<HWND>(lp));
      break;
    case WM_CLOSE:
      return 0;  // se cierran desde su X o desde la bandeja, nunca desde fuera
  }
  return DefWindowProcW(hwnd_, msg, wp, lp);
}
