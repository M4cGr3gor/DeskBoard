#include "platform/Glass.h"

#include <dwmapi.h>

namespace {

struct AccentPolicy { int state; int flags; DWORD gradient; int animation; };
struct WinCompAttrData { int attribute; void* data; SIZE_T size; };
using SetWindowCompositionAttributeFn = BOOL(WINAPI*)(HWND, WinCompAttrData*);

constexpr int kAccentEnableBlurBehind = 3;
constexpr int kWcaAccentPolicy = 19;

}  // namespace

namespace Glass {

void apply(HWND h) {
  static auto fn = reinterpret_cast<SetWindowCompositionAttributeFn>(
      GetProcAddress(GetModuleHandleW(L"user32.dll"), "SetWindowCompositionAttribute"));
  if (fn) {
    AccentPolicy p{kAccentEnableBlurBehind, 0, 0, 0};
    WinCompAttrData d{kWcaAccentPolicy, &p, sizeof p};
    fn(h, &d);
  }
  const DWM_WINDOW_CORNER_PREFERENCE pref = DWMWCP_ROUNDSMALL;
  DwmSetWindowAttribute(h, DWMWA_WINDOW_CORNER_PREFERENCE, &pref, sizeof pref);
  // El borde lo dibuja la nota; el marco del sistema rodearía el rectángulo entero de una libreta.
  const COLORREF none = DWMWA_COLOR_NONE;
  DwmSetWindowAttribute(h, DWMWA_BORDER_COLOR, &none, sizeof none);
}

}  // namespace Glass
