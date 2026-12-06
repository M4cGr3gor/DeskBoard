#include "platform/TimeZones.h"

#include <windows.h>

#include "model/IcsTime.h"

namespace {

// Valor TZI de HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Time Zones\<nombre>
struct RegTzi {
  LONG bias, standardBias, daylightBias;
  SYSTEMTIME standardDate, daylightDate;
};

constexpr const wchar_t* kDays[7] = {L"SU", L"MO", L"TU", L"WE", L"TH", L"FR", L"SA"};  // wDayOfWeek: 0 = domingo

IcsZoneRule ruleFrom(const SYSTEMTIME& when, int from, int to) {
  IcsZoneRule r;
  r.start = {{1601, 1, 1}, when.wHour * 60 + when.wMinute, false, L""};
  r.offsetFrom = from;
  r.offsetTo = to;
  const int week = when.wDay >= 5 ? -1 : when.wDay;  // 5 = la última semana del mes
  r.rrule = L"FREQ=YEARLY;BYMONTH=" + std::to_wstring(when.wMonth) + L";BYDAY=" + std::to_wstring(week) +
            kDays[when.wDayOfWeek % 7];
  return r;
}

std::optional<IcsZone> windowsZone(const std::wstring& name) {
  if (name.empty() || name.find(L'\\') != std::wstring::npos) return std::nullopt;
  const std::wstring key = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion\\Time Zones\\" + name;
  RegTzi tzi{};
  DWORD size = sizeof tzi;
  if (RegGetValueW(HKEY_LOCAL_MACHINE, key.c_str(), L"TZI", RRF_RT_REG_BINARY, nullptr, &tzi, &size) != ERROR_SUCCESS ||
      size != sizeof tzi)
    return std::nullopt;
  const int standard = -(tzi.bias + tzi.standardBias), daylight = -(tzi.bias + tzi.daylightBias);
  IcsZone z;
  z.tzid = name;
  if (tzi.standardDate.wMonth == 0) {  // sin horario de verano: una sola regla fija
    IcsZoneRule r;
    r.start = {{1601, 1, 1}, 0, false, L""};
    r.offsetFrom = r.offsetTo = standard;
    z.rules.push_back(r);
    return z;
  }
  z.rules.push_back(ruleFrom(tzi.standardDate, daylight, standard));
  z.rules.push_back(ruleFrom(tzi.daylightDate, standard, daylight));
  return z;
}

// IANA -> Windows con la ICU de Windows 10 1903+ (icu.dll).
std::optional<std::wstring> ianaToWindows(const std::wstring& iana) {
  using Fn = int32_t(__cdecl*)(const wchar_t*, int32_t, wchar_t*, int32_t, int*);
  HMODULE icu = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!icu) return std::nullopt;
  std::optional<std::wstring> out;
  if (auto fn = reinterpret_cast<Fn>(GetProcAddress(icu, "ucal_getWindowsTimeZoneID"))) {
    wchar_t buf[128] = {};
    int status = 0;
    const int32_t n = fn(iana.c_str(), static_cast<int32_t>(iana.size()), buf, 127, &status);
    if (status <= 0 && n > 0 && n < 128) out = std::wstring(buf, static_cast<size_t>(n));
  }
  FreeLibrary(icu);  // no se queda en memoria
  return out;
}

}  // namespace

namespace TimeZones {

void utcToLocal(int64_t utcMinutes, Date& d, int& minuteOfDay) {
  Date ud;
  int um = 0;
  fromMinutes(utcMinutes, ud, um);
  SYSTEMTIME utc{static_cast<WORD>(ud.y), static_cast<WORD>(ud.m), 0, static_cast<WORD>(ud.d),
                 static_cast<WORD>(um / 60), static_cast<WORD>(um % 60), 0, 0};
  SYSTEMTIME local{};
  if (!SystemTimeToTzSpecificLocalTime(nullptr, &utc, &local)) {
    d = ud;
    minuteOfDay = um;
    return;
  }
  d = {local.wYear, local.wMonth, local.wDay};
  minuteOfDay = local.wHour * 60 + local.wMinute;
}

std::optional<IcsZone> zoneByName(const std::wstring& tzid) {
  if (auto z = windowsZone(tzid)) return z;
  if (const auto win = ianaToWindows(tzid)) return windowsZone(*win);
  return std::nullopt;
}

}  // namespace TimeZones
