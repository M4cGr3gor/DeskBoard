#include "model/Dates.h"

#include <cwchar>

namespace {

constexpr const wchar_t* kMonths[12] = {L"Enero", L"Febrero", L"Marzo",      L"Abril",   L"Mayo",      L"Junio",
                                        L"Julio", L"Agosto",  L"Septiembre", L"Octubre", L"Noviembre", L"Diciembre"};

bool isDigit(wchar_t c) { return c >= L'0' && c <= L'9'; }

// Número de exactamente `len` dígitos a partir de `pos`; -1 si no lo es.
int digits(std::wstring_view s, size_t pos, size_t len) {
  if (pos + len > s.size()) return -1;
  int v = 0;
  for (size_t i = pos; i < pos + len; ++i) {
    if (!isDigit(s[i])) return -1;
    v = v * 10 + (s[i] - L'0');
  }
  return v;
}

}  // namespace

bool isLeap(int y) { return (y % 4 == 0 && y % 100 != 0) || y % 400 == 0; }

int daysInMonth(int y, int m) {
  static constexpr int kDays[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (m < 1 || m > 12) return 0;
  return m == 2 && isLeap(y) ? 29 : kDays[m - 1];
}

bool isValid(const Date& d) { return d.m >= 1 && d.m <= 12 && d.d >= 1 && d.d <= daysInMonth(d.y, d.m); }

// Algoritmo civil de Howard Hinnant (días desde 1970-01-01 en el calendario gregoriano proléptico).
int64_t toDays(const Date& d) {
  const int64_t y = d.y - (d.m <= 2 ? 1 : 0);
  const int64_t era = (y >= 0 ? y : y - 399) / 400;
  const int64_t yoe = y - era * 400;
  const int64_t doy = (153 * (d.m + (d.m > 2 ? -3 : 9)) + 2) / 5 + d.d - 1;
  const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

Date fromDays(int64_t z) {
  z += 719468;
  const int64_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int64_t doe = z - era * 146097;
  const int64_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int64_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int64_t mp = (5 * doy + 2) / 153;
  const int d = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  const int m = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  return {static_cast<int>(yoe + era * 400 + (m <= 2 ? 1 : 0)), m, d};
}

int daysBetween(const Date& from, const Date& to) { return static_cast<int>(toDays(to) - toDays(from)); }

Date addMonths(int y, int m, int delta) {
  const int idx = y * 12 + (m - 1) + delta;
  const int ny = idx >= 0 ? idx / 12 : (idx - 11) / 12;
  return {ny, idx - ny * 12 + 1, 1};
}

int weekdayMon0(const Date& d) {
  const int64_t w = (toDays(d) + 3) % 7;  // 1970-01-01 fue jueves (3 con lunes = 0)
  return static_cast<int>(w < 0 ? w + 7 : w);
}

Date gridStart(int y, int m) {
  const Date first{y, m, 1};
  return fromDays(toDays(first) - weekdayMon0(first));
}

std::wstring formatDmy(const Date& d) {
  wchar_t buf[16];
  swprintf_s(buf, L"%02d/%02d/%04d", d.d, d.m, d.y);
  return buf;
}

std::wstring formatIso(const Date& d) {
  wchar_t buf[16];
  swprintf_s(buf, L"%04d-%02d-%02d", d.y, d.m, d.d);
  return buf;
}

std::optional<Date> parseIso(std::wstring_view s) {
  if (s.size() != 10 || s[4] != L'-' || s[7] != L'-') return std::nullopt;
  const Date d{digits(s, 0, 4), digits(s, 5, 2), digits(s, 8, 2)};
  if (d.y < 0 || !isValid(d)) return std::nullopt;
  return d;
}

std::optional<Date> parseDmy(std::wstring_view s) {
  while (!s.empty() && s.front() == L' ') s.remove_prefix(1);
  while (!s.empty() && s.back() == L' ') s.remove_suffix(1);
  int part[3] = {}, n = 0, len = 0;
  for (const wchar_t c : s) {
    if (c == L'/') {
      if (len == 0 || ++n > 2) return std::nullopt;
      len = 0;
    } else if (c >= L'0' && c <= L'9' && len < 4) {
      part[n] = part[n] * 10 + (c - L'0');
      ++len;
    } else {
      return std::nullopt;
    }
  }
  if (n != 2 || len != 4) return std::nullopt;  // el año, con 4 cifras
  const Date d{part[2], part[1], part[0]};
  if (!isValid(d)) return std::nullopt;
  return d;
}

std::wstring monthTitle(int y, int m) {
  if (m < 1 || m > 12) return L"";
  return std::wstring(kMonths[m - 1]) + L" " + std::to_wstring(y);
}

std::wstring weekdayName(const Date& d) {
  static constexpr const wchar_t* kDays[7] = {L"Lunes", L"Martes", L"Miércoles", L"Jueves",
                                              L"Viernes", L"Sábado", L"Domingo"};
  return kDays[weekdayMon0(d)];
}

std::optional<int> parseHm(std::wstring_view s) {
  while (!s.empty() && s.front() == L' ') s.remove_prefix(1);
  while (!s.empty() && s.back() == L' ') s.remove_suffix(1);
  if (s.empty()) return -1;
  const size_t colon = s.find_first_of(L":.,");  // "9:30", "9.30" o "9,30"
  const size_t hourLen = colon == std::wstring_view::npos ? s.size() : colon;
  if (hourLen < 1 || hourLen > 2) return std::nullopt;
  const int h = digits(s, 0, hourLen);
  int min = 0;
  if (colon != std::wstring_view::npos) {
    if (s.size() != colon + 3) return std::nullopt;
    min = digits(s, colon + 1, 2);
  }
  if (h < 0 || h > 23 || min < 0 || min > 59) return std::nullopt;
  return h * 60 + min;
}

std::optional<int> parseHourMinute(std::wstring_view hours, std::wstring_view minutes) {
  if (hours.empty()) return minutes.empty() ? std::optional<int>(-1) : std::nullopt;
  if (hours.size() > 2 || minutes.size() > 2) return std::nullopt;
  const int h = digits(hours, 0, hours.size());
  const int m = minutes.empty() ? 0 : digits(minutes, 0, minutes.size());
  if (h < 0 || h > 23 || m < 0 || m > 59) return std::nullopt;
  return h * 60 + m;
}

std::wstring formatHm(int minutes) {
  wchar_t buf[8];
  swprintf_s(buf, L"%02d:%02d", minutes / 60, minutes % 60);
  return buf;
}

int64_t msUntilMidnight(int hour, int minute, int second, int millis) {
  return 86400000LL - (((hour * 60LL + minute) * 60 + second) * 1000 + millis);
}
