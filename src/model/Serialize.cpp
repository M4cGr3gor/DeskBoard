#include "model/Serialize.h"

#include <algorithm>
#include <cwchar>

#include "model/ClockFace.h"
#include "model/Widgets.h"
#include "model/Json.h"

namespace {

void key(std::wstring& out, const wchar_t* k) {
  appendJsonString(out, k);
  out += L':';
}

void num(std::wstring& out, const wchar_t* k, int64_t v) {
  key(out, k);
  out += std::to_wstring(v);
}

void flag(std::wstring& out, const wchar_t* k, bool v) {
  key(out, k);
  out += v ? L"true" : L"false";
}

void str(std::wstring& out, const wchar_t* k, std::wstring_view v) {
  key(out, k);
  appendJsonString(out, v);
}

std::wstring colorToString(uint32_t c) {
  wchar_t buf[8];
  swprintf_s(buf, L"#%06X", c & 0xFFFFFF);
  return buf;
}

uint32_t colorFromString(const std::wstring& s, uint32_t fallback) {
  if (s.size() != 7 || s[0] != L'#') return fallback;
  wchar_t* end = nullptr;
  const unsigned long v = std::wcstoul(s.c_str() + 1, &end, 16);
  return (end && *end == 0) ? static_cast<uint32_t>(v) : fallback;
}

int64_t getNum(const JsonValue& o, const wchar_t* k, int64_t fallback) {
  auto* v = o.get(k);
  return (v && v->kind == JsonValue::Kind::Number) ? v->number : fallback;
}

bool getBool(const JsonValue& o, const wchar_t* k, bool fallback) {
  auto* v = o.get(k);
  return (v && v->kind == JsonValue::Kind::Bool) ? v->boolean : fallback;
}

std::wstring getStr(const JsonValue& o, const wchar_t* k, const std::wstring& fallback) {
  auto* v = o.get(k);
  return (v && v->kind == JsonValue::Kind::String) ? v->string : fallback;
}

// Posición de un widget (monitor, x, y y ancho en DIPs), detrás de una coma; nada si aún no se ha colocado.
void writePlace(std::wstring& o, bool placed, const Placement& p) {
  if (!placed) return;
  o += L",";
  str(o, L"monitor", p.monitorId);
  o += L",";
  num(o, L"x", p.x);
  o += L",";
  num(o, L"y", p.y);
  o += L",";
  num(o, L"w", p.w);
}

// true si el objeto trae posición; el ancho, si falta, queda como estaba.
bool readPlace(const JsonValue& o, Placement& p) {
  if (!o.get(L"x")) return false;
  p.monitorId = getStr(o, L"monitor", L"");
  p.x = static_cast<int>(getNum(o, L"x", 0));
  p.y = static_cast<int>(getNum(o, L"y", 0));
  p.w = static_cast<int>(getNum(o, L"w", p.w));
  return true;
}

// Ids positivos; un valor editado a mano que sea 0, negativo o no numérico cuenta como ausente (0).
uint64_t getId(const JsonValue& o, const wchar_t* k) {
  const int64_t v = getNum(o, k, 0);
  return v > 0 ? static_cast<uint64_t>(v) : 0;
}

const std::vector<JsonValue>& getArr(const JsonValue& o, const wchar_t* k) {
  static const std::vector<JsonValue> kEmpty;
  auto* v = o.get(k);
  return (v && v->kind == JsonValue::Kind::Array) ? v->array : kEmpty;
}

Page readPage(const JsonValue& j) {
  Page p;
  p.title = getStr(j, L"title", p.title);
  p.color = colorFromString(getStr(j, L"color", L""), p.color);
  p.type = getStr(j, L"type", L"text") == L"todo" ? PageType::Todo : PageType::Text;
  p.text = getStr(j, L"text", L"");
  for (auto& it : getArr(j, L"items")) {
    if (it.kind != JsonValue::Kind::Object) continue;
    p.items.push_back({getStr(it, L"text", L""), getBool(it, L"done", false)});
  }
  return p;
}

}  // namespace

std::string serialize(const AppState& s) {
  std::wstring o = L"{";
  num(o, L"version", 1);
  o += L",";
  key(o, L"settings");
  o += L"{";
  num(o, L"tint", s.settings.tintPercent);
  o += L",";
  num(o, L"transparency", s.settings.transparencyPercent);
  o += L",";
  flag(o, L"autostart", s.settings.autostart);
  o += L",";
  flag(o, L"snap", s.settings.snapAlign);
  o += L",";
  {
    const CalendarSettings& c = s.settings.calendar;
    key(o, L"calendar");
    o += L"{";
    flag(o, L"visible", c.visible);
    o += L",";
    str(o, L"color", colorToString(c.color));
    if (c.placed) {
      o += L",";
      str(o, L"monitor", c.place.monitorId);
      o += L",";
      num(o, L"x", c.place.x);
      o += L",";
      num(o, L"y", c.place.y);
      o += L",";
      num(o, L"w", c.place.w);
      o += L",";
      num(o, L"h", c.place.h);
    }
    o += L"}";
  }
  o += L",";
  {
    const ClockSettings& k = s.settings.clock;
    key(o, L"clock");
    o += L"{";
    flag(o, L"visible", k.visible);
    o += L",";
    num(o, L"style", k.style);
    o += L",";
    flag(o, L"h24", k.h24);
    o += L",";
    flag(o, L"seconds", k.seconds);
    o += L",";
    flag(o, L"date", k.date);
    o += L",";
    str(o, L"color", colorToString(k.color));
    o += L",";
    num(o, L"transparency", k.transparency);
    o += L",";
    str(o, L"font", k.font);
    o += L",";
    flag(o, L"background", k.background);
    writePlace(o, k.placed, k.place);
    o += L"}";
  }
  o += L",";
  {
    const DateSettings& d = s.settings.date;
    key(o, L"date");
    o += L"{";
    flag(o, L"visible", d.visible);
    o += L",";
    num(o, L"style", d.style);
    o += L",";
    flag(o, L"time", d.time);
    o += L",";
    str(o, L"font", d.font);
    o += L",";
    str(o, L"color", colorToString(d.color));
    writePlace(o, d.placed, d.place);
    o += L"}";
  }
  o += L",";
  {
    const MonitorSettings& m = s.settings.monitor;
    key(o, L"monitor");
    o += L"{";
    flag(o, L"visible", m.visible);
    o += L",";
    num(o, L"style", m.style);
    o += L",";
    num(o, L"interval", m.interval);
    o += L",";
    flag(o, L"volume", m.volume);
    o += L",";
    flag(o, L"processes", m.processes);
    o += L",";
    str(o, L"color", colorToString(m.color));
    o += L",";
    num(o, L"transparency", m.transparency);
    o += L",";
    flag(o, L"background", m.background);
    o += L",";
    str(o, L"drives", m.drives);
    writePlace(o, m.placed, m.place);
    o += L"}";
  }
  o += L",";
  {
    const NextEventSettings& n = s.settings.nextEvent;
    key(o, L"nextEvent");
    o += L"{";
    flag(o, L"visible", n.visible);
    o += L",";
    num(o, L"count", n.count);
    o += L",";
    str(o, L"color", colorToString(n.color));
    writePlace(o, n.placed, n.place);
    o += L"}";
  }
  o += L",";
  key(o, L"fonts");
  o += L"[";
  for (size_t i = 0; i < s.settings.customFonts.size(); ++i) {
    if (i) o += L",";
    appendJsonString(o, s.settings.customFonts[i]);
  }
  o += L"]";
  o += L"},";
  num(o, L"nextId", static_cast<int64_t>(s.nextId));
  o += L",";
  key(o, L"books");
  o += L"[";
  for (size_t bi = 0; bi < s.books.size(); ++bi) {
    const Book& b = s.books[bi];
    if (bi) o += L",";
    o += L"\n{";
    num(o, L"id", static_cast<int64_t>(b.id));
    o += L",";
    flag(o, L"open", b.open);
    o += L",";
    num(o, L"current", static_cast<int64_t>(b.current));
    o += L",";
    key(o, L"place");
    o += L"{";
    str(o, L"monitor", b.place.monitorId);
    o += L",";
    num(o, L"x", b.place.x);
    o += L",";
    num(o, L"y", b.place.y);
    o += L",";
    num(o, L"w", b.place.w);
    o += L",";
    num(o, L"h", b.place.h);
    o += L"},";
    key(o, L"pages");
    o += L"[";
    for (size_t pi = 0; pi < b.pages.size(); ++pi) {
      const Page& p = b.pages[pi];
      if (pi) o += L",";
      o += L"{";
      str(o, L"title", p.title);
      o += L",";
      str(o, L"color", colorToString(p.color));
      o += L",";
      str(o, L"type", p.type == PageType::Todo ? L"todo" : L"text");
      o += L",";
      str(o, L"text", p.text);
      o += L",";
      key(o, L"items");
      o += L"[";
      for (size_t ii = 0; ii < p.items.size(); ++ii) {
        if (ii) o += L",";
        o += L"{";
        str(o, L"text", p.items[ii].text);
        o += L",";
        flag(o, L"done", p.items[ii].done);
        o += L"}";
      }
      o += L"]}";
    }
    o += L"]}";
  }
  o += L"]}\n";
  return toUtf8(o);
}

std::optional<AppState> deserialize(std::string_view utf8) {
  auto root = parseJson(utf8);
  if (!root || root->kind != JsonValue::Kind::Object) return std::nullopt;
  auto* version = root->get(L"version");
  if (!version || version->kind != JsonValue::Kind::Number) return std::nullopt;

  AppState s;
  if (auto* st = root->get(L"settings"); st && st->kind == JsonValue::Kind::Object) {
    s.settings.tintPercent = static_cast<int>(getNum(*st, L"tint", s.settings.tintPercent));
    s.settings.transparencyPercent = static_cast<int>(getNum(*st, L"transparency", s.settings.transparencyPercent));
    s.settings.autostart = getBool(*st, L"autostart", s.settings.autostart);
    s.settings.snapAlign = getBool(*st, L"snap", s.settings.snapAlign);
    if (auto* cj = st->get(L"calendar"); cj && cj->kind == JsonValue::Kind::Object) {
      CalendarSettings& c = s.settings.calendar;
      c.visible = getBool(*cj, L"visible", false);
      const uint32_t color = colorFromString(getStr(*cj, L"color", L""), c.color);
      if (isWidgetColor(color)) c.color = color;
      if (cj->get(L"x")) {
        c.placed = true;
        c.place.monitorId = getStr(*cj, L"monitor", L"");
        c.place.x = static_cast<int>(getNum(*cj, L"x", 0));
        c.place.y = static_cast<int>(getNum(*cj, L"y", 0));
        c.place.w = static_cast<int>(getNum(*cj, L"w", kCalW));
        c.place.h = static_cast<int>(getNum(*cj, L"h", kCalH));
        clampCalendarSize(c.place);
      }
    }
    if (auto* kj = st->get(L"clock"); kj && kj->kind == JsonValue::Kind::Object) {
      ClockSettings& k = s.settings.clock;
      k.visible = getBool(*kj, L"visible", false);
      const int style = static_cast<int>(getNum(*kj, L"style", k.style));
      if (style >= 0 && style < kClockStyles) k.style = style;
      k.h24 = getBool(*kj, L"h24", k.h24);
      k.seconds = getBool(*kj, L"seconds", k.seconds);
      k.date = getBool(*kj, L"date", k.date);
      const uint32_t color = colorFromString(getStr(*kj, L"color", L""), k.color);
      if (isWidgetColor(color)) k.color = color;
      k.transparency = std::clamp(static_cast<int>(getNum(*kj, L"transparency", 0)), 0, 100);
      k.font = getStr(*kj, L"font", k.font);
      k.background = getBool(*kj, L"background", true);
      if (readPlace(*kj, k.place)) {
        k.placed = true;
        const ClockStyle cs = static_cast<ClockStyle>(k.style);
        k.place.w = static_cast<int>(clampClockWidth(cs, static_cast<float>(k.place.w ? k.place.w : defaultClockWidth(cs))));
      }
    }
    if (auto* dj = st->get(L"date"); dj && dj->kind == JsonValue::Kind::Object) {
      DateSettings& d = s.settings.date;
      d.visible = getBool(*dj, L"visible", false);
      const int style = static_cast<int>(getNum(*dj, L"style", 0));
      if (style >= 0 && style < kDateStyles) d.style = style;
      d.time = getBool(*dj, L"time", d.time);
      d.font = getStr(*dj, L"font", d.font);
      const uint32_t color = colorFromString(getStr(*dj, L"color", L""), d.color);
      if (isWidgetColor(color)) d.color = color;
      d.placed = readPlace(*dj, d.place);
    }
    if (auto* mj = st->get(L"monitor"); mj && mj->kind == JsonValue::Kind::Object) {
      MonitorSettings& m = s.settings.monitor;
      m.visible = getBool(*mj, L"visible", false);
      const int style = static_cast<int>(getNum(*mj, L"style", 0));
      if (style >= 0 && style < kMonitorStyles) m.style = style;
      const int interval = static_cast<int>(getNum(*mj, L"interval", 5));
      if (interval == 1 || interval == 2 || interval == 5) m.interval = interval;
      m.volume = getBool(*mj, L"volume", false);
      m.processes = getBool(*mj, L"processes", false);
      const uint32_t color = colorFromString(getStr(*mj, L"color", L""), m.color);
      if (isWidgetColor(color)) m.color = color;
      m.transparency = std::clamp(static_cast<int>(getNum(*mj, L"transparency", 0)), 0, 100);
      m.background = getBool(*mj, L"background", true);
      m.drives = normalizeDrives(getStr(*mj, L"drives", L"C"));
      m.placed = readPlace(*mj, m.place);
    }
    for (auto& f : getArr(*st, L"fonts"))
      if (f.kind == JsonValue::Kind::String && !f.string.empty() && s.settings.customFonts.size() < 50)
        s.settings.customFonts.push_back(f.string);
    if (auto* nj = st->get(L"nextEvent"); nj && nj->kind == JsonValue::Kind::Object) {
      NextEventSettings& n = s.settings.nextEvent;
      n.visible = getBool(*nj, L"visible", false);
      n.count = getNum(*nj, L"count", 1) == 3 ? 3 : 1;
      // Antes usaba el del calendario: es el que toma si aún no tiene uno propio.
      const uint32_t color = colorFromString(getStr(*nj, L"color", L""), s.settings.calendar.color);
      n.color = isWidgetColor(color) ? color : s.settings.calendar.color;
      n.placed = readPlace(*nj, n.place);
    } else {
      s.settings.nextEvent.color = s.settings.calendar.color;
    }
  }
  uint64_t maxId = 0;
  for (auto& jb : getArr(*root, L"books")) {
    if (jb.kind != JsonValue::Kind::Object) continue;
    Book b;
    b.id = getId(jb, L"id");
    b.open = getBool(jb, L"open", true);
    for (auto& jp : getArr(jb, L"pages"))
      if (jp.kind == JsonValue::Kind::Object) b.pages.push_back(readPage(jp));
    if (b.pages.empty()) continue;
    b.current = static_cast<size_t>(getNum(jb, L"current", 0));
    if (b.current >= b.pages.size()) b.current = 0;
    if (auto* pl = jb.get(L"place"); pl && pl->kind == JsonValue::Kind::Object) {
      b.place.monitorId = getStr(*pl, L"monitor", L"");
      b.place.x = static_cast<int>(getNum(*pl, L"x", 0));
      b.place.y = static_cast<int>(getNum(*pl, L"y", 0));
      b.place.w = static_cast<int>(getNum(*pl, L"w", kNewW));
      b.place.h = static_cast<int>(getNum(*pl, L"h", kNewH));
    }
    clampSize(b.place);
    maxId = b.id > maxId ? b.id : maxId;
    s.books.push_back(std::move(b));
  }
  // Un archivo editado a mano puede traer valores imposibles: se corrigen en vez de rechazar el archivo.
  s.settings.tintPercent = std::clamp(s.settings.tintPercent, 10, 80);
  s.settings.transparencyPercent = std::clamp(s.settings.transparencyPercent, 0, 70);
  std::vector<uint64_t> seen;
  for (auto& b : s.books) {  // ids ausentes o repetidos se renumeran (agrupar y cerrar dependen de que sean únicos)
    if (b.id == 0 || std::find(seen.begin(), seen.end(), b.id) != seen.end()) b.id = ++maxId;
    seen.push_back(b.id);
  }
  s.nextId = std::max<uint64_t>(getId(*root, L"nextId"), 1);
  if (s.nextId <= maxId) s.nextId = maxId + 1;
  return s;
}

std::string serializeEvents(const EventStore& s) {
  std::wstring o = L"{";
  num(o, L"version", 1);
  o += L",";
  num(o, L"nextId", static_cast<int64_t>(s.nextId));
  o += L",";
  key(o, L"events");
  o += L"[";
  for (size_t i = 0; i < s.events.size(); ++i) {
    const Event& e = s.events[i];
    if (i) o += L",";
    o += L"\n{";
    num(o, L"id", static_cast<int64_t>(e.id));
    o += L",";
    str(o, L"date", formatIso(e.date));
    o += L",";
    if (isMultiDay(e)) {  // solo los de varios días
      str(o, L"endDate", formatIso(e.endDate));
      o += L",";
    }
    str(o, L"time", e.time >= 0 ? formatHm(e.time) : L"");
    o += L",";
    str(o, L"title", e.title);
    o += L",";
    str(o, L"description", e.description);
    o += L",";
    if (!e.uid.empty()) {  // solo las invitaciones importadas
      str(o, L"uid", e.uid);
      o += L",";
    }
    if (e.cancelled) {
      flag(o, L"cancelled", true);
      o += L",";
    }
    key(o, L"reminders");
    o += L"[";
    bool first = true;
    for (int r = 1; r <= kMaxReminderDays; ++r)
      if (hasReminder(e, r)) {
        if (!first) o += L",";
        o += std::to_wstring(r);
        first = false;
      }
    o += L"]}";
  }
  o += L"]}\n";
  return toUtf8(o);
}

std::optional<EventStore> deserializeEvents(std::string_view utf8) {
  auto root = parseJson(utf8);
  if (!root || root->kind != JsonValue::Kind::Object) return std::nullopt;
  auto* version = root->get(L"version");
  if (!version || version->kind != JsonValue::Kind::Number) return std::nullopt;

  EventStore s;
  uint64_t maxId = 0;
  for (auto& je : getArr(*root, L"events")) {
    if (je.kind != JsonValue::Kind::Object) continue;
    const auto date = parseIso(getStr(je, L"date", L""));
    if (!date) continue;  // sin un día válido el evento no se puede mostrar
    Event e;
    e.id = getId(je, L"id");
    e.date = *date;
    if (const auto end = parseIso(getStr(je, L"endDate", L"")); end && *end > *date) e.endDate = *end;
    e.time = isMultiDay(e) ? -1 : parseHm(getStr(je, L"time", L"")).value_or(-1);  // los de varios días, sin hora
    e.title = getStr(je, L"title", L"");
    if (e.title.find_first_not_of(L' ') == std::wstring::npos) e.title = L"Sin título";
    e.description = getStr(je, L"description", L"");
    e.uid = getStr(je, L"uid", L"");
    e.cancelled = getBool(je, L"cancelled", false);
    for (auto& r : getArr(je, L"reminders"))
      if (r.kind == JsonValue::Kind::Number && r.number >= 1 && r.number <= kMaxReminderDays)
        e.reminders |= static_cast<uint8_t>(1u << (r.number - 1));
    maxId = e.id > maxId ? e.id : maxId;
    s.events.push_back(std::move(e));
  }
  std::vector<uint64_t> seen;
  for (auto& e : s.events) {  // editar y borrar dependen de que los ids sean únicos
    if (e.id == 0 || std::find(seen.begin(), seen.end(), e.id) != seen.end()) e.id = ++maxId;
    seen.push_back(e.id);
  }
  s.nextId = std::max<uint64_t>(getId(*root, L"nextId"), 1);
  if (s.nextId <= maxId) s.nextId = maxId + 1;
  return s;
}
