#include "model/Ics.h"

#include <algorithm>
#include <cwctype>

#include "model/Json.h"

namespace {

constexpr size_t kMaxDepth = 16;     // componentes anidados (un archivo real usa 3)
constexpr size_t kMaxEvents = 1000;  // VEVENT/VTODO por archivo: acota el tiempo y la memoria
constexpr size_t kMaxExdates = 500;  // sesiones anuladas por evento

// Lo que se importa como evento: VEVENT y también VTODO (Simple Calendar exporta así sus entradas).
bool isItem(const std::wstring& comp) { return comp == L"VEVENT" || comp == L"VTODO"; }

struct Property {
  std::wstring name;                                         // en mayúsculas
  std::vector<std::pair<std::wstring, std::wstring>> params;  // nombre en mayúsculas, valor sin comillas
  std::wstring value;
};

std::wstring upper(std::wstring s) {
  for (auto& c : s) c = static_cast<wchar_t>(std::towupper(c));
  return s;
}

const std::wstring* param(const Property& p, std::wstring_view name) {
  for (const auto& [k, v] : p.params)
    if (k == name) return &v;
  return nullptr;
}

// Despliega las líneas sobre los octetos (un pliegue puede partir un carácter UTF-8) y quita el BOM.
std::vector<std::string> unfold(std::string_view s) {
  if (s.size() >= 3 && s.substr(0, 3) == "\xEF\xBB\xBF") s.remove_prefix(3);
  std::vector<std::string> lines;
  size_t pos = 0;
  while (pos <= s.size()) {
    size_t end = s.find('\n', pos);
    if (end == std::string_view::npos) end = s.size();
    std::string_view line = s.substr(pos, end - pos);
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (!line.empty() && (line[0] == ' ' || line[0] == '\t') && !lines.empty())
      lines.back().append(line.substr(1));
    else if (!line.empty())
      lines.emplace_back(line);
    pos = end + 1;
  }
  return lines;
}

// nombre;param=valor;param="valor:con;signos":valor
std::optional<Property> parseLine(const std::wstring& line) {
  Property p;
  size_t i = 0;
  while (i < line.size() && line[i] != L';' && line[i] != L':') ++i;
  if (i >= line.size()) return std::nullopt;
  p.name = upper(line.substr(0, i));
  while (i < line.size() && line[i] == L';') {
    const size_t start = ++i;
    bool quoted = false;
    while (i < line.size() && (quoted || (line[i] != L';' && line[i] != L':'))) {
      if (line[i] == L'"') quoted = !quoted;
      ++i;
    }
    const std::wstring raw = line.substr(start, i - start);
    const size_t eq = raw.find(L'=');
    std::wstring value = eq == std::wstring::npos ? L"" : raw.substr(eq + 1);
    std::erase(value, L'"');
    p.params.push_back({upper(raw.substr(0, eq)), value});
  }
  if (i >= line.size() || line[i] != L':') return std::nullopt;
  p.value = line.substr(i + 1);
  return p;
}

std::wstring unescapeText(std::wstring_view v) {
  std::wstring out;
  out.reserve(v.size());
  for (size_t i = 0; i < v.size(); ++i) {
    if (v[i] == L'\\' && i + 1 < v.size()) {
      const wchar_t n = v[++i];
      out += (n == L'n' || n == L'N') ? L'\n' : n;  // \, \; \\ y cualquier otro: el carácter tal cual
    } else {
      out += v[i];
    }
  }
  return out;
}

int digitsAt(std::wstring_view s, size_t pos, size_t len) {
  if (pos + len > s.size()) return -1;
  int v = 0;
  for (size_t i = pos; i < pos + len; ++i) {
    if (s[i] < L'0' || s[i] > L'9') return -1;
    v = v * 10 + (s[i] - L'0');
  }
  return v;
}

// 20261030 o 20261030T093000[Z]
std::optional<IcsDateTime> parseDateTime(const Property& p) {
  IcsDateTime dt;
  const std::wstring& v = p.value;
  dt.date = {digitsAt(v, 0, 4), digitsAt(v, 4, 2), digitsAt(v, 6, 2)};
  if (!isValid(dt.date)) return std::nullopt;
  const std::wstring* valueType = param(p, L"VALUE");
  if (v.size() >= 15 && v[8] == L'T' && !(valueType && upper(*valueType) == L"DATE")) {
    const int h = digitsAt(v, 9, 2), m = digitsAt(v, 11, 2);
    if (h < 0 || h > 23 || m < 0 || m > 59) return std::nullopt;
    dt.minute = h * 60 + m;
    dt.utc = v.size() >= 16 && (v[15] == L'Z' || v[15] == L'z');
  } else if (v.size() != 8) {
    return std::nullopt;
  }
  if (const std::wstring* tz = param(p, L"TZID")) dt.tzid = *tz;
  return dt;
}

// +0200, -0500, +053000
int parseOffset(std::wstring_view v) {
  if (v.size() < 5 || (v[0] != L'+' && v[0] != L'-')) return 0;
  const int h = digitsAt(v, 1, 2), m = digitsAt(v, 3, 2);
  if (h < 0 || m < 0) return 0;
  return (v[0] == L'-' ? -1 : 1) * (h * 60 + m);
}

// Duración de un TRIGGER (-P1D, -PT24H, -P0DT24H0M0S...): días antes del evento si es un número exacto de 1 a 3.
int triggerDays(std::wstring_view v) {
  if (v.size() < 3 || v[0] != L'-' || v[1] != L'P') return 0;
  long long seconds = 0, num = 0;
  bool time = false;
  for (size_t i = 2; i < v.size(); ++i) {
    const wchar_t c = v[i];
    if (c >= L'0' && c <= L'9') {
      num = num * 10 + (c - L'0');
      if (num > 1000000) return 0;
    } else if (c == L'T') {
      time = true;
    } else {
      const long long unit = c == L'W' ? 604800 : c == L'D' ? 86400 : (time && c == L'H') ? 3600
                           : (time && c == L'M') ? 60 : (time && c == L'S') ? 1 : -1;
      if (unit < 0) return 0;
      seconds += num * unit;
      num = 0;
    }
  }
  if (seconds % 86400 != 0) return 0;
  const long long days = seconds / 86400;
  return days >= 1 && days <= 3 ? static_cast<int>(days) : 0;
}

}  // namespace

std::optional<IcsCalendar> parseIcs(std::string_view utf8) {
  IcsCalendar cal;
  bool sawCalendar = false;
  std::vector<std::wstring> stack;  // componentes abiertos
  IcsEvent event;
  std::optional<IcsDateTime> due;  // DUE de un VTODO: su fecha si no trae DTSTART
  IcsZone zone;
  IcsZoneRule rule;
  auto inside = [&](std::wstring_view name) { return !stack.empty() && stack.back() == name; };

  for (const std::string& raw : unfold(utf8)) {
    const auto prop = parseLine(fromUtf8(raw));
    if (!prop) continue;
    const Property& p = *prop;
    if (p.name == L"BEGIN") {
      if (stack.size() >= kMaxDepth) continue;  // anidamiento absurdo: cada END recorrería toda la pila
      const std::wstring comp = upper(p.value);
      if (comp == L"VCALENDAR") sawCalendar = true;
      if (isItem(comp)) {
        event = IcsEvent{};
        due.reset();
      }
      if (comp == L"VTIMEZONE") zone = IcsZone{};
      if (comp == L"STANDARD" || comp == L"DAYLIGHT") rule = IcsZoneRule{};
      stack.push_back(comp);
      continue;
    }
    if (p.name == L"END") {
      const std::wstring comp = upper(p.value);
      const auto it = std::find(stack.rbegin(), stack.rend(), comp);
      if (it == stack.rend()) continue;  // END sin BEGIN: se ignora
      stack.erase(std::prev(it.base()), stack.end());
      if (isItem(comp) && cal.events.size() < kMaxEvents) {
        if (!event.start) event.start = due;
        cal.events.push_back(std::move(event));
      }
      if (comp == L"VTIMEZONE") cal.zones.push_back(std::move(zone));
      if ((comp == L"STANDARD" || comp == L"DAYLIGHT") && inside(L"VTIMEZONE")) zone.rules.push_back(rule);
      continue;
    }
    if (inside(L"VCALENDAR") && p.name == L"METHOD") {
      cal.method = upper(p.value);
    } else if (inside(L"VEVENT") || inside(L"VTODO")) {
      if (p.name == L"UID") event.uid = p.value;
      else if (p.name == L"SUMMARY") event.summary = unescapeText(p.value);
      else if (p.name == L"DESCRIPTION") event.description = unescapeText(p.value);
      else if (p.name == L"LOCATION") event.location = unescapeText(p.value);
      else if (p.name == L"RRULE") event.rrule = p.value;
      else if (p.name == L"STATUS") event.status = upper(p.value);
      else if (p.name == L"DTSTART") event.start = parseDateTime(p);
      else if (p.name == L"DTEND") event.end = parseDateTime(p);
      else if (p.name == L"DUE") due = parseDateTime(p);
      else if (p.name == L"RECURRENCE-ID") event.recurrenceOverride = true;
      else if (p.name == L"EXDATE") {  // una o varias fechas separadas por comas, con los parámetros de la línea
        Property one = p;
        for (size_t pos = 0; pos <= p.value.size() && event.exdates.size() < kMaxExdates;) {
          size_t end = p.value.find(L',', pos);
          if (end == std::wstring::npos) end = p.value.size();
          one.value = p.value.substr(pos, end - pos);
          if (const auto dt = parseDateTime(one)) event.exdates.push_back(*dt);
          pos = end + 1;
        }
      }
    } else if (inside(L"VALARM") && p.name == L"TRIGGER") {
      const std::wstring* related = param(p, L"RELATED");
      if (!related || upper(*related) != L"END")
        if (const int d = triggerDays(p.value)) event.reminderDays |= static_cast<uint8_t>(1u << (d - 1));
    } else if (inside(L"VTIMEZONE") && p.name == L"TZID") {
      zone.tzid = p.value;
    } else if (inside(L"STANDARD") || inside(L"DAYLIGHT")) {
      if (p.name == L"DTSTART") {
        if (auto dt = parseDateTime(p)) rule.start = *dt;
      } else if (p.name == L"TZOFFSETFROM") {
        rule.offsetFrom = parseOffset(p.value);
      } else if (p.name == L"TZOFFSETTO") {
        rule.offsetTo = parseOffset(p.value);
      } else if (p.name == L"RRULE") {
        rule.rrule = p.value;
      }
    }
  }
  if (!sawCalendar) return std::nullopt;
  if (std::any_of(stack.begin(), stack.end(), isItem) && cal.events.size() < kMaxEvents) {  // sin cerrar
    if (!event.start) event.start = due;
    cal.events.push_back(std::move(event));
  }
  return cal;
}
