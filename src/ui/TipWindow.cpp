#include "ui/TipWindow.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

#include "ui/Renderer.h"

namespace {

constexpr wchar_t kClass[] = L"DeskBoardTip";
constexpr float kPad = 9.f, kMaxText = 420.f, kTitleSize = 13.f, kTextSize = 12.f;  // DIP

void registerOnce(HINSTANCE inst) {
  static bool done = false;
  if (done) return;
  WNDCLASSW wc{};
  wc.lpfnWndProc = DefWindowProcW;
  wc.hInstance = inst;
  wc.lpszClassName = kClass;
  RegisterClassW(&wc);
  done = true;
}

}  // namespace

TipWindow::TipWindow(HINSTANCE inst) : inst_(inst) {}

TipWindow::~TipWindow() { hide(); }

void TipWindow::hide() {
  if (!hwnd_) return;
  DestroyWindow(hwnd_);
  hwnd_ = nullptr;
}

void TipWindow::show(const std::vector<std::wstring>& lines, POINT cursor) {
  if (lines.empty()) return hide();
  std::wstring text;
  for (const std::wstring& l : lines) text += (text.empty() ? L"" : L"\n") + l;
  const UINT32 firstLen = static_cast<UINT32>(lines[0].size());

  HMONITOR mon = MonitorFromPoint(cursor, MONITOR_DEFAULTTONEAREST);
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(mon, &mi);
  UINT dpi = 96, dpiY = 96;
  if (FAILED(GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dpi, &dpiY))) dpi = 96;
  const float s = dpi / 96.f;

  // Medir: un solo diseño de texto (la primera línea, el nombre, en negrita y algo mayor).
  Renderer& r = Renderer::get();
  auto measure = [&] {
    auto l = r.makeLayout(text, TextStyle::Body, kMaxText);
    if (!l) return l;
    l->SetFontSize(kTextSize, {0, static_cast<UINT32>(text.size())});
    l->SetFontSize(kTitleSize, {0, firstLen});
    l->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, firstLen});
    return l;
  };
  auto layout = measure();
  if (!layout) return hide();
  DWRITE_TEXT_METRICS m{};
  layout->GetMetrics(&m);
  const float wd = std::ceil(m.widthIncludingTrailingWhitespace) + 2 * kPad, hd = std::ceil(m.height) + 2 * kPad;
  SIZE size{static_cast<LONG>(std::lround(wd * s)), static_cast<LONG>(std::lround(hd * s))};

  // Debajo y a la derecha del cursor; si no cabe, encima o a la izquierda.
  const RECT& wa = mi.rcWork;
  int x = cursor.x + static_cast<int>(12 * s), y = cursor.y + static_cast<int>(20 * s);
  if (x + size.cx > wa.right) x = std::max<int>(wa.left, cursor.x - static_cast<int>(8 * s) - size.cx);
  if (y + size.cy > wa.bottom) y = std::max<int>(wa.top, cursor.y - static_cast<int>(8 * s) - size.cy);

  if (!hwnd_) {
    registerOnce(inst_);
    // Sin dueño (Win+D) y transparente al ratón: no roba el "hover" al widget de debajo.
    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
                            kClass, L"", WS_POPUP, x, y, size.cx, size.cy, nullptr, nullptr, inst_, nullptr);
    if (!hwnd_) return;
  }

  HBITMAP bmp = r.paintCustomDib(size.cx, size.cy, dpi, [&] {
    auto l = measure();  // el diseño se rehace dentro del dibujo (Renderer puede haberse recreado)
    r.fillRounded({0.5f, 0.5f, wd - 0.5f, hd - 0.5f}, 6.f, D2D1::ColorF(0.12f, 0.13f, 0.15f, 0.96f));
    r.strokeRounded({0.5f, 0.5f, wd - 0.5f, hd - 0.5f}, 6.f, D2D1::ColorF(1, 1, 1, 0.22f), 1.f);
    if (l) r.drawLayout(l.Get(), kPad, kPad, D2D1::ColorF(1, 1, 1, 0.95f));
  });
  HDC screen = GetDC(nullptr);
  HDC mem = CreateCompatibleDC(screen);
  HGDIOBJ old = SelectObject(mem, bmp);
  BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  POINT src{0, 0}, dst{x, y};
  UpdateLayeredWindow(hwnd_, screen, &dst, &size, mem, &src, 0, &bf, ULW_ALPHA);
  SelectObject(mem, old);
  DeleteDC(mem);
  ReleaseDC(nullptr, screen);
  DeleteObject(bmp);
  ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}
