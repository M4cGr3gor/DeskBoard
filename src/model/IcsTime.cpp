#include "model/IcsTime.h"

#include <algorithm>
#include <string>
#include <vector>

namespace {

constexpr int kMinutesPerDay = 1440;
constexpr int kMaxOccurrences = 100000;  // tope: una regla absurda no cuelga el programa
constexpr const wchar_t* kDays[7] = {L"MO", L"TU", L"WE", L"TH", L"FR", L"SA", L"SU"};

// "FREQ=YEARLY;BYMONTH=10" -> valor de una clave ("" si no está)
std::wstring_view ruleValue(std::wstring_view rule, std::wstring_view key) {
  size_t pos = 0;
  while (pos < rule.size()) {
    size_t end = rule.find(L';', pos);
    if (end == std::wstring_view::npos) end = rule.size();
    const std::wstring_view part = rule.substr(pos, end - pos);
    const size_t eq = part.find(L'=');
    if (eq != std::wstring_view::npos && part.substr(0, eq) == key) return part.substr(eq + 1);
    pos = end + 1;
  }
  return {};
}

int toInt(std::wstring_view s, int fallback) {
  if (s.empty() || s.size() > 9) return fallback;
  int v = 0;
  for (wchar_t c : s) {
    if (c < L'0' || c > L'9') return fallback;
    v = v * 10 + (c - L'0');
  }
  return v;
}

int weekdayIndex(std::wstring_view code) {
  for (int i = 0; i < 7; ++i)
    if (code == kDays[i]) return i;
  return -1;
}

// n-ésimo `weekday` (0 = lunes) del mes; n < 0 cuenta desde el final (-1 = el último).
std::optional<Date> nthWeekday(int y, int m, int weekday, int n) {
  if (n > 0) {
    const int first = weekdayMon0({y, m, 1});
    const int d = 1 + (weekday - first + 7) % 7 + (n - 1) * 7;
    if (d > daysInMonth(y, m)) return std::nullopt;
    return Date{y, m, d};
  }
  if (n < 0) {
    const int lastDay = daysInMonth(y, m);
    const int last = weekdayMon0({y, m, lastDay});
    const int d = lastDay - (last - weekday + 7) % 7 + (n + 1) * 7;
    if (d < 1) return std::nullopt;
    return Date{y, m, d};
  }
  return std::nullopt;
}

std::optional<Date> parseUntil(std::wstring_view v) {
  if (v.size() < 8) return std::nullopt;
  const Date d{toInt(v.substr(0, 4), -1), toInt(v.substr(4, 2), -1), toInt(v.substr(6, 2), -1)};
  if (!isValid(d)) return std::nullopt;
  return d;
}

// Instante (hora de pared) en que una regla de la zona entra en vigor en el año `year`.
std::optional<int64_t> transitionIn(const IcsZoneRule& r, int year) {
  const int startMinute = std::max(0, r.start.minute);
  if (r.rrule.empty()) {  // regla de una sola vez
    if (r.start.date.y != year) return std::nullopt;
    return toMinutes(r.start.date, startMinute);
  }
  if (year < r.start.date.y) return std::nullopt;
  const int month = toInt(ruleValue(r.rrule, L"BYMONTH"), 0);
  const std::wstring_view byday = ruleValue(r.rrule, L"BYDAY");
  if (month < 1 || month > 12 || byday.size() < 2) return std::nullopt;
  const int wd = weekdayIndex(byday.substr(byday.size() - 2));
  const std::wstring_view ord = byday.substr(0, byday.size() - 2);
  const bool negative = !ord.empty() && ord[0] == L'-';
  const int n = toInt(negative || (!ord.empty() && ord[0] == L'+') ? ord.substr(1) : ord, 0);
  if (wd < 0 || n == 0) return std::nullopt;
  const auto d = nthWeekday(year, month, wd, negative ? -n : n);
  if (!d) return std::nullopt;
  // Reglas históricas (iCloud manda las de EE. UU. anteriores a 2007): ya no valen tras su UNTIL.
  if (const auto until = parseUntil(ruleValue(r.rrule, L"UNTIL")); until && *until < *d) return std::nullopt;
  return toMinutes(*d, startMinute);
}

}  // namespace

int64_t toMinutes(const Date& d, int minuteOfDay) {
  return toDays(d) * kMinutesPerDay + std::max(0, minuteOfDay);
}

void fromMinutes(int64_t minutes, Date& d, int& minuteOfDay) {
  int64_t days = minutes / kMinutesPerDay, rest = minutes % kMinutesPerDay;
  if (rest < 0) {
    rest += kMinutesPerDay;
    --days;
  }
  d = fromDays(days);
  minuteOfDay = static_cast<int>(rest);
}

int zoneOffsetAt(const IcsZone& z, const Date& d, int minuteOfDay) {
  if (z.rules.empty()) return 0;
  const int64_t wall = toMinutes(d, minuteOfDay);
  std::optional<int64_t> best;
  int offset = z.rules.front().offsetTo;
  for (const IcsZoneRule& r : z.rules)
    for (int year : {d.y - 1, d.y}) {  // la regla vigente entró este año o el anterior
      const auto t = transitionIn(r, year);
      if (t && *t <= wall && (!best || *t > *best)) {
        best = t;
        offset = r.offsetTo;
      }
    }
  return offset;
}

int64_t wallToUtc(const IcsZone& z, const Date& d, int minuteOfDay) {
  return toMinutes(d, minuteOfDay) - zoneOffsetAt(z, d, minuteOfDay);
}

std::optional<Date> nextOccurrence(const Date& start, std::wstring_view rrule, const Date& today, int* budget) {
  const std::wstring_view freq = ruleValue(rrule, L"FREQ");
  if (freq.empty()) return std::nullopt;
  // Solo las claves que se entienden; cualquier otra (BYSETPOS...) hace la regla "compleja". BYMONTHDAY y BYMONTH
  // se aceptan si solo repiten el día y el mes de inicio, como hacen Google y Outlook.
  for (std::wstring_view part : {L"BYSETPOS", L"BYYEARDAY", L"BYWEEKNO", L"BYHOUR", L"BYMINUTE", L"BYSECOND"})
    if (!ruleValue(rrule, part).empty()) return std::nullopt;
  if (const std::wstring_view md = ruleValue(rrule, L"BYMONTHDAY"); !md.empty() && toInt(md, -1) != start.d)
    return std::nullopt;
  if (const std::wstring_view mo = ruleValue(rrule, L"BYMONTH");
      !mo.empty() && (freq != L"YEARLY" || toInt(mo, -1) != start.m))
    return std::nullopt;
  const int interval = std::max(1, toInt(ruleValue(rrule, L"INTERVAL"), 1));
  const int count = toInt(ruleValue(rrule, L"COUNT"), 0);
  const std::optional<Date> until = parseUntil(ruleValue(rrule, L"UNTIL"));

  std::vector<int> weekdays;  // WEEKLY: días de la semana (0 = lunes)
  if (const std::wstring_view byday = ruleValue(rrule, L"BYDAY"); !byday.empty()) {
    if (freq != L"WEEKLY") return std::nullopt;
    size_t pos = 0;
    while (pos <= byday.size()) {
      size_t end = byday.find(L',', pos);
      if (end == std::wstring_view::npos) end = byday.size();
      const int wd = weekdayIndex(byday.substr(pos, end - pos));
      if (wd < 0) return std::nullopt;  // con ordinal ("2MO") o desconocido
      weekdays.push_back(wd);
      pos = end + 1;
    }
    std::sort(weekdays.begin(), weekdays.end());
  }

  int64_t seen = 0;
  // Devuelve true si hay que parar: la fecha cumple, la serie terminó o se agotó el tope.
  std::optional<Date> found;
  bool exhausted = false;
  auto consider = [&](const Date& d) {
    if (budget && --*budget < 0) {
      exhausted = true;
      return true;
    }
    if (d < start) return false;
    if (until && *until < d) return true;
    if (count && seen >= count) return true;
    ++seen;
    if (d >= today) {
      found = d;
      return true;
    }
    return false;
  };

  // DAILY y WEEKLY saltan directamente a la víspera de hoy, contando las fechas saltadas (para COUNT): una serie
  // que empezó hace siglos no recorre una a una todas sus fechas.
  const int64_t ahead = toDays(today) - toDays(start);
  if (freq == L"DAILY") {
    const int64_t k0 = std::max<int64_t>(0, ahead / interval - 1);
    seen = k0;
    for (int64_t k = k0; k < k0 + kMaxOccurrences; ++k)
      if (consider(fromDays(toDays(start) + k * interval))) return exhausted ? std::nullopt : found;
  } else if (freq == L"WEEKLY") {
    if (weekdays.empty()) weekdays.push_back(weekdayMon0(start));
    const int64_t monday = toDays(start) - weekdayMon0(start);
    const int64_t w0 = std::max<int64_t>(0, (toDays(today) - monday) / (7 * static_cast<int64_t>(interval)) - 1);
    if (w0 > 0) {  // la primera semana solo cuenta desde el día de inicio
      seen = std::count_if(weekdays.begin(), weekdays.end(), [&](int wd) { return wd >= weekdayMon0(start); }) +
             (w0 - 1) * static_cast<int64_t>(weekdays.size());
    }
    for (int64_t w = w0; w < w0 + kMaxOccurrences; ++w)
      for (int wd : weekdays)
        if (consider(fromDays(monday + w * interval * 7 + wd))) return exhausted ? std::nullopt : found;
  } else if (freq == L"MONTHLY") {
    for (int k = 0; k < kMaxOccurrences; ++k) {
      const Date first = addMonths(start.y, start.m, k * interval);
      if (start.d > daysInMonth(first.y, first.m)) continue;  // RFC 5545: los meses sin ese día se saltan
      if (consider({first.y, first.m, start.d})) return exhausted ? std::nullopt : found;
    }
  } else if (freq == L"YEARLY") {
    for (int k = 0; k < kMaxOccurrences; ++k) {
      const Date d{start.y + k * interval, start.m, start.d};
      if (!isValid(d)) continue;  // 29 de febrero
      if (consider(d)) return exhausted ? std::nullopt : found;
    }
  }
  return std::nullopt;
}
