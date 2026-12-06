#include "ui/TabsWindow.h"

#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "platform/Glass.h"
#include "platform/Wallpaper.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

constexpr wchar_t kClass[] = L"DeskBoardTabs";
constexpr wchar_t kGlassClass[] = L"DeskBoardTabGlass";

void registerOnce(HINSTANCE inst, WNDPROC proc) {
  static bool done = false;
  if (done) return;
  WNDCLASSW wc{};
  wc.lpfnWndProc = proc;
  wc.hInstance = inst;
  wc.hCursor = LoadCursorW(nullptr, IDC_HAND);
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
  wc.lpszClassName = kGlassClass;
  RegisterClassW(&wc);
  done = true;
}

// Resumen de todo lo que cambia el dibujo, para no repintar en cada tecla que se pulsa en la nota.
uint64_t visualKey(const Book& b, UINT dpi, const Settings& s, float w, float h) {
  uint64_t k = 1469598103934665603ULL;
  auto mix = [&k](uint64_t v) { k = (k ^ v) * 1099511628211ULL; };
  mix(b.pages.size());
  mix(b.current);
  for (const Page& p : b.pages) mix(p.color);
  mix(dpi);
  mix(static_cast<uint64_t>(s.transparencyPercent));
  mix(static_cast<uint64_t>(std::lround(w * 10)));
  mix(static_cast<uint64_t>(std::lround(h * 10)));
  return k;
}

}  // namespace

TabsWindow::TabsWindow(HINSTANCE inst, HWND note) : note_(note) {
  registerOnce(inst, proc);
  // NO es propiedad de la nota: una ventana no puede quedar por encima de las suyas, y Win+D no podría subir la
  // nota (como pasaba con la ventana del IME). La capa de escritorio la gestiona igual que a las notas; su orden
  // respecto a su nota da igual porque solo pinta fuera de la hoja.
  hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kClass, L"", WS_POPUP, 0, 0, 1, 1,
                          nullptr, nullptr, inst, this);
  glass_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, kGlassClass, L"", WS_POPUP, 0, 0, 1, 1, nullptr,
                           nullptr, inst, this);
  Glass::apply(glass_);
  // Esquinas redondeadas como las demás pestañas: las de la izquierda quedan bajo la nota (stackBelowNote).
}

TabsWindow::~TabsWindow() {
  if (glass_ && IsWindow(glass_)) {
    SetWindowLongPtrW(glass_, GWLP_USERDATA, 0);
    DestroyWindow(glass_);
  }
  if (hwnd_ && IsWindow(hwnd_)) {
    SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
    DestroyWindow(hwnd_);
  }
}

void TabsWindow::update(const Book& b, const NoteLayout& L, UINT dpi, const Settings& s) {
  const float sc = dpi / 96.f;
  const SizeF over = notebookOverhang();
  RECT nr;
  GetWindowRect(note_, &nr);
  // El color de cristal depende de lo que hay detrás (fondo de pantalla) y del tinte: también de la posición.
  const uint64_t key = visualKey(b, dpi, s, L.sheet.width(), L.sheet.height()) ^
                       (static_cast<uint64_t>(s.tintPercent) << 40) ^ (static_cast<uint64_t>(Wallpaper::generation()) << 48) ^
                       (static_cast<uint64_t>(static_cast<uint32_t>(nr.left)) << 20) ^ static_cast<uint32_t>(nr.top);
  if (b.current < L.tabs.size()) {
    const RectF& t = L.tabs[b.current];
    glassDip_ = {L.sheet.r - kTabTuck, t.t, t.r, t.b};
    tabsDip_ = L.tabs;
    glassColor_ = b.pages[b.current].color;
    settings_ = s;
    dpi_ = dpi;
    if (key != paintedKey_) InvalidateRect(glass_, nullptr, FALSE);
  }
  if (key != paintedKey_) {
    size_ = {static_cast<LONG>(std::lround((L.sheet.width() + over.width + kOverhangMargin) * sc)),
             static_cast<LONG>(std::lround((L.sheet.height() + over.height + kOverhangMargin) * sc))};
    // Cada pestaña y la hoja de detrás con el color que tendría el cristal ahí: tinte de su hoja sobre el fondo
    // de pantalla de esa zona (ampliada un poco, como el desenfoque).
    const WallpaperImage& wall = Wallpaper::current();
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(MonitorFromRect(&nr, MONITOR_DEFAULTTONEAREST), &mi);
    RECT mon = mi.rcMonitor;
    if (wall.style == WallpaperImage::Style::Span)
      mon = {GetSystemMetrics(SM_XVIRTUALSCREEN), GetSystemMetrics(SM_YVIRTUALSCREEN),
             GetSystemMetrics(SM_XVIRTUALSCREEN) + GetSystemMetrics(SM_CXVIRTUALSCREEN),
             GetSystemMetrics(SM_YVIRTUALSCREEN) + GetSystemMetrics(SM_CYVIRTUALSCREEN)};
    const float tint = std::clamp(s.tintPercent, 10, 80) / 100.f;
    auto glassAt = [&](const RectF& r, uint32_t page) {
      constexpr float kBlur = 16.f;
      const RECT sr{nr.left + static_cast<LONG>((r.l - kBlur) * sc), nr.top + static_cast<LONG>((r.t - kBlur) * sc),
                    nr.left + static_cast<LONG>((r.r + kBlur) * sc), nr.top + static_cast<LONG>((r.b + kBlur) * sc)};
      return glassColor(page, averageUnder(wall, sr, mon), tint);
    };
    std::vector<uint32_t> glass;
    for (size_t i = 0; i < L.tabs.size() && i < b.pages.size(); ++i) glass.push_back(glassAt(L.tabs[i], b.pages[i].color));
    if (!L.underSheets.empty())
      glass.push_back(glassAt(L.underSheets[0], b.pages[(b.current + 1) % b.pages.size()].color));
    HBITMAP bmp = Renderer::get().paintTabsDib(size_.cx, size_.cy, b, L, dpi, s, glass);
    HDC screen = GetDC(nullptr);
    HDC mem = CreateCompatibleDC(screen);
    HGDIOBJ old = SelectObject(mem, bmp);
    BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
    POINT src{0, 0}, dst{nr.left, nr.top};
    UpdateLayeredWindow(hwnd_, screen, &dst, &size_, mem, &src, 0, &bf, ULW_ALPHA);
    SelectObject(mem, old);
    DeleteDC(mem);
    ReleaseDC(nullptr, screen);
    DeleteObject(bmp);
    paintedKey_ = key;
  }
  follow();
  setVisible(IsWindowVisible(note_) != FALSE);
}

void TabsWindow::follow() {
  RECT nr, tr;
  GetWindowRect(note_, &nr);
  GetWindowRect(hwnd_, &tr);
  if (nr.left != tr.left || nr.top != tr.top)
    SetWindowPos(hwnd_, nullptr, nr.left, nr.top, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
  placeGlass();
}

void TabsWindow::placeGlass() {
  RECT nr;
  GetWindowRect(note_, &nr);
  const float sc = dpi_ / 96.f;
  const int l = nr.left + static_cast<int>(std::lround(glassDip_.l * sc));
  const int t = nr.top + static_cast<int>(std::lround(glassDip_.t * sc));
  const int r = nr.left + static_cast<int>(std::lround(glassDip_.r * sc));
  const int b = nr.top + static_cast<int>(std::lround(glassDip_.b * sc));
  RECT gr;
  GetWindowRect(glass_, &gr);
  if (gr.left != l || gr.top != t || gr.right != r || gr.bottom != b)
    SetWindowPos(glass_, nullptr, l, t, r - l, b - t, SWP_NOZORDER | SWP_NOACTIVATE);
}

void TabsWindow::setVisible(bool on) {
  if ((IsWindowVisible(hwnd_) != FALSE) == on) return;
  for (HWND h : {hwnd_, glass_}) ShowWindow(h, on ? SW_SHOWNOACTIVATE : SW_HIDE);
  if (on) stackBelowNote();
}

void TabsWindow::stackBelowNote() {
  // Insertar "después de" la nota las deja justo debajo y en su misma banda (normal, o topmost con Win+D).
  SetWindowPos(glass_, note_, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  SetWindowPos(hwnd_, glass_, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
}

LRESULT CALLBACK TabsWindow::proc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE)
    SetWindowLongPtrW(h, GWLP_USERDATA,
                      reinterpret_cast<LONG_PTR>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams));
  auto* self = reinterpret_cast<TabsWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  switch (msg) {
    case WM_MOUSEACTIVATE:
      return MA_NOACTIVATE;
    case WM_SETCURSOR: {
      // Mano solo sobre las pestañas (se pueden pulsar y arrastrar); sobre la hoja de detrás, flecha normal.
      bool overTab = self && h == self->glass_;
      if (self && !overTab) {
        POINT p;
        GetCursorPos(&p);
        ScreenToClient(self->note_, &p);
        const float sc = self->dpi_ / 96.f;
        for (const RectF& t : self->tabsDip_) overTab = overTab || t.contains(p.x / sc, p.y / sc);
      }
      SetCursor(LoadCursorW(nullptr, overTab ? IDC_HAND : IDC_ARROW));
      return TRUE;
    }
    case WM_ERASEBKGND:
      return 1;
    case WM_PAINT:
      if (self && h == self->glass_) {
        PAINTSTRUCT ps;
        HDC dc = BeginPaint(h, &ps);
        RECT rc;
        GetClientRect(h, &rc);
        Renderer::get().paintTabGlass(dc, rc, self->glassColor_, self->dpi_, self->settings_);
        EndPaint(h, &ps);
        return 0;
      }
      break;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:
    case WM_MOUSEMOVE:
      // Las pestañas son parte de la nota: el clic (cambiar de hoja) y el arrastre (separar) los gestiona ella.
      if (self && self->note_) {
        POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        ClientToScreen(h, &p);
        ScreenToClient(self->note_, &p);
        SendMessageW(self->note_, msg, wp, MAKELPARAM(p.x, p.y));
      }
      return 0;
  }
  return DefWindowProcW(h, msg, wp, lp);
}
