#include "platform/Monitors.h"

#include <shellscalingapi.h>

#include <algorithm>
#include <cmath>

namespace {

int toPx(int dip, UINT dpi) { return static_cast<int>(std::lround(dip * static_cast<double>(dpi) / 96.0)); }
int toDip(int px, UINT dpi) { return static_cast<int>(std::lround(px * 96.0 / dpi)); }

size_t primaryIndex(const std::vector<MonitorInfo>& mons) {
  for (size_t i = 0; i < mons.size(); ++i)
    if (mons[i].primary) return i;
  return 0;
}

long distanceToRect(const RECT& r, POINT p) {
  const long dx = p.x < r.left ? r.left - p.x : (p.x >= r.right ? p.x - r.right + 1 : 0);
  const long dy = p.y < r.top ? r.top - p.y : (p.y >= r.bottom ? p.y - r.bottom + 1 : 0);
  return dx + dy;
}

}  // namespace

std::vector<MonitorInfo> enumerateMonitors() {
  std::vector<MonitorInfo> out;
  EnumDisplayMonitors(nullptr, nullptr, [](HMONITOR hm, HDC, LPRECT, LPARAM lp) -> BOOL {
    MONITORINFOEXW mi{};
    mi.cbSize = sizeof mi;
    if (!GetMonitorInfoW(hm, &mi)) return TRUE;
    MonitorInfo m{};
    m.work = mi.rcWork;
    m.primary = (mi.dwFlags & MONITORINFOF_PRIMARY) != 0;
    UINT dx = 96, dy = 96;
    m.dpi = SUCCEEDED(GetDpiForMonitor(hm, MDT_EFFECTIVE_DPI, &dx, &dy)) ? dx : 96;
    DISPLAY_DEVICEW dd{};
    dd.cb = sizeof dd;
    m.id = (EnumDisplayDevicesW(mi.szDevice, 0, &dd, EDD_GET_DEVICE_INTERFACE_NAME) && dd.DeviceID[0])
               ? std::wstring(dd.DeviceID)
               : std::wstring(mi.szDevice);
    reinterpret_cast<std::vector<MonitorInfo>*>(lp)->push_back(std::move(m));
    return TRUE;
  }, reinterpret_cast<LPARAM>(&out));
  return out;
}

Resolved resolvePlacement(const Placement& p, const std::vector<MonitorInfo>& mons, int extraW, int extraH) {
  Resolved r{0, RECT{0, 0, 0, 0}, true};
  if (mons.empty()) return r;
  r.monitorIndex = primaryIndex(mons);
  for (size_t i = 0; i < mons.size(); ++i)
    if (mons[i].id == p.monitorId) {
      r.monitorIndex = i;
      r.fallback = false;
      break;
    }
  const MonitorInfo& m = mons[r.monitorIndex];
  const LONG ex = toPx(extraW, m.dpi), ey = toPx(extraH, m.dpi);
  const LONG workW = m.work.right - m.work.left, workH = m.work.bottom - m.work.top;
  const LONG w = std::max<LONG>(1, std::min<LONG>(toPx(p.w, m.dpi), workW - ex));
  const LONG h = std::max<LONG>(1, std::min<LONG>(toPx(p.h, m.dpi), workH - ey));
  LONG x = m.work.left + toPx(p.x, m.dpi);
  LONG y = m.work.top + toPx(p.y, m.dpi);
  x = std::clamp<LONG>(x, m.work.left, m.work.right - w - ex);
  y = std::clamp<LONG>(y, m.work.top, m.work.bottom - h - ey);
  r.rect = RECT{x, y, x + w, y + h};
  return r;
}

Placement placementFromRect(const RECT& sheet, const std::vector<MonitorInfo>& mons) {
  Placement p;
  if (mons.empty()) return p;
  const POINT c{(sheet.left + sheet.right) / 2, (sheet.top + sheet.bottom) / 2};
  size_t best = primaryIndex(mons);
  long bestDist = LONG_MAX;
  for (size_t i = 0; i < mons.size(); ++i) {
    const long d = distanceToRect(mons[i].work, c);
    if (d < bestDist) {
      bestDist = d;
      best = i;
    }
  }
  const MonitorInfo& m = mons[best];
  p.monitorId = m.id;
  p.x = toDip(sheet.left - m.work.left, m.dpi);
  p.y = toDip(sheet.top - m.work.top, m.dpi);
  p.w = toDip(sheet.right - sheet.left, m.dpi);
  p.h = toDip(sheet.bottom - sheet.top, m.dpi);
  return p;
}
