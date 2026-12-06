#include <windows.h>

#include <fstream>
#include <string>

#include "model/Serialize.h"
#include "platform/Storage.h"
#include "testlib.h"

namespace {

bool sameEvent(const Event& a, const Event& b) {
  return a.id == b.id && a.date == b.date && a.time == b.time && a.title == b.title &&
         a.description == b.description && a.reminders == b.reminders;
}

bool sameStore(const EventStore& a, const EventStore& b) {
  if (a.nextId != b.nextId || a.events.size() != b.events.size()) return false;
  for (size_t i = 0; i < a.events.size(); ++i)
    if (!sameEvent(a.events[i], b.events[i])) return false;
  return true;
}

EventStore sampleEvents(const wchar_t* title) {
  EventStore s;
  Event a;
  a.date = {2026, 11, 3};
  a.title = title;
  a.description = L"Línea 1\nLínea 2 😀";
  a.reminders = 0b101;
  addEvent(s, a);
  Event b;
  b.date = {2027, 1, 1};
  b.time = 10 * 60 + 30;
  b.title = L"Con \"comillas\"";
  addEvent(s, b);
  return s;
}

std::wstring freshDir(const wchar_t* name) {
  const std::wstring d = testlib::tempDir(std::wstring(L"eventos_") + name);
  for (auto f : {L"\\eventos.json", L"\\eventos.json.bak", L"\\eventos.json.tmp", L"\\eventos.json.corrupt",
                 L"\\notas.json", L"\\notas.json.bak"})
    DeleteFileW((d + f).c_str());
  return d;
}

bool exists(const std::wstring& path) { return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES; }

}  // namespace

TEST(eventos_ida_y_vuelta) {
  const EventStore s = sampleEvents(L"Café");
  const auto r = deserializeEvents(serializeEvents(s));
  CHECK(r.has_value());
  CHECK(r && sameStore(*r, s));
  CHECK(serializeEvents(s).find("\"time\":\"10:30\"") != std::string::npos);
  CHECK(serializeEvents(s).find("\"date\":\"2026-11-03\"") != std::string::npos);
  CHECK(serializeEvents(s).find("\"reminders\":[1,3]") != std::string::npos);
}

TEST(eventos_valores_imposibles) {
  const auto s = deserializeEvents(R"({"version":1,"nextId":1,"events":[
    {"id":1,"date":"2026-13-40","title":"Mala"},
    {"id":1,"date":"2026-11-03","time":"25:00","title":"","reminders":[0,2,9]},
    {"id":5,"date":"2026-11-04","title":"Buena"}]})");
  CHECK(s.has_value());
  CHECK(s && s->events.size() == 2);
  if (!s || s->events.size() != 2) return;
  CHECK_EQ(s->events[0].time, -1);
  CHECK(s->events[0].title == L"Sin título");
  CHECK_EQ(s->events[0].reminders, 0b010);
  CHECK(s->events[0].id != s->events[1].id);
  CHECK(s->events[0].id != 0 && s->events[1].id != 0);
  CHECK(s->nextId > 5);
  CHECK(!deserializeEvents("{\"events\":[]}"));  // sin "version"
  CHECK(!deserializeEvents("{basura"));
}

TEST(eventos_archivo_corrupto_usa_bak_y_no_toca_notas) {
  const auto dir = freshDir(L"a");
  AppState notas;
  notas.settings.tintPercent = 61;
  CHECK(saveState(dir, notas));
  const EventStore a = sampleEvents(L"A"), b = sampleEvents(L"B");
  CHECK(saveEvents(dir, a));
  CHECK(saveEvents(dir, b));
  CHECK(sameStore(loadEvents(dir), b));
  {
    std::ofstream f(dir + L"\\eventos.json", std::ios::binary | std::ios::trunc);
    f << "{basura";
  }
  CHECK(sameStore(loadEvents(dir), a));  // el .bak
  CHECK(exists(dir + L"\\eventos.json.corrupt"));
  CHECK_EQ(loadState(dir).settings.tintPercent, 61);  // notas.json intacto
}

TEST(eventos_sin_archivo_da_vacio) {
  const EventStore s = loadEvents(freshDir(L"b"));
  CHECK(s.events.empty());
  CHECK_EQ(s.nextId, 1u);
}

TEST(ajustes_del_calendario_ida_y_vuelta) {
  AppState s;
  s.settings.calendar.visible = true;
  s.settings.calendar.color = 0xED93B1;
  s.settings.calendar.place = {L"m1", 10, 20, 320, 300};
  s.settings.calendar.placed = true;
  const auto r = deserialize(serialize(s));
  CHECK(r.has_value());
  if (!r) return;
  const CalendarSettings& c = r->settings.calendar;
  CHECK(c.visible);
  CHECK_EQ(c.color, 0xED93B1u);
  CHECK(c.place.monitorId == L"m1");
  CHECK_EQ(c.place.x, 10);
  CHECK_EQ(c.place.y, 20);
  CHECK_EQ(c.place.w, 320);  // tamaño elegido al redimensionar
  CHECK_EQ(c.place.h, 300);
  CHECK(c.placed);
  // Valores imposibles editados a mano: se limitan; sin tamaño guardado, el mínimo de siempre.
  auto big = deserialize(R"({"version":1,"settings":{"calendar":{"visible":true,"x":1,"y":2,"w":5000,"h":10}}})");
  CHECK(big && big->settings.calendar.place.w == kCalMaxW && big->settings.calendar.place.h == kCalH);
  auto none = deserialize(R"({"version":1,"settings":{"calendar":{"visible":true,"x":1,"y":2}}})");
  CHECK(none && none->settings.calendar.place.w == kCalW && none->settings.calendar.place.h == kCalH);
}

TEST(ajustes_del_calendario_por_defecto_y_color_invalido) {
  auto r = deserialize(R"({"version":1,"settings":{"tint":45}})");
  CHECK(r && !r->settings.calendar.visible && !r->settings.calendar.placed);
  CHECK(r && r->settings.calendar.color == 0x85B7EBu);
  r = deserialize(R"({"version":1,"settings":{"calendar":{"visible":true,"color":"#123456"}}})");
  CHECK(r && r->settings.calendar.visible);
  CHECK(r && r->settings.calendar.color == 0x85B7EBu);  // fuera de la paleta
  CHECK(r && !r->settings.calendar.placed);
}

TEST(eventos_ids_negativos) {
  // Editado a mano: ids negativos o nextId negativo no deben dar ids repetidos ni a cero.
  const auto s = deserializeEvents(R"({"version":1,"nextId":-5,"events":[
    {"id":-1,"date":"2026-11-03","title":"A"},
    {"id":-1,"date":"2026-11-04","title":"B"},
    {"id":3,"date":"2026-11-05","title":"C"}]})");
  CHECK(s && s->events.size() == 3);
  if (!s || s->events.size() != 3) return;
  for (const auto& e : s->events) CHECK(e.id > 0 && e.id < 1000);
  CHECK(s->events[0].id != s->events[1].id && s->events[0].id != s->events[2].id &&
        s->events[1].id != s->events[2].id);
  for (const auto& e : s->events) CHECK(s->nextId > e.id);
  CHECK(s->nextId < 1000);
}

TEST(notas_ids_negativos) {
  const auto s = deserialize(R"({"version":1,"nextId":-5,"books":[
    {"id":-1,"pages":[{"title":"A"}]},{"id":-1,"pages":[{"title":"B"}]},{"id":2,"pages":[{"title":"C"}]}]})");
  CHECK(s && s->books.size() == 3);
  if (!s || s->books.size() != 3) return;
  for (const auto& b : s->books) CHECK(b.id > 0 && b.id < 1000);
  CHECK(s->books[0].id != s->books[1].id && s->books[0].id != s->books[2].id && s->books[1].id != s->books[2].id);
  for (const auto& b : s->books) CHECK(s->nextId > b.id);
  CHECK(s->nextId < 1000);
}

TEST(evento_cancelado_se_guarda) {
  EventStore s;
  Event e;
  e.date = {2026, 12, 9};
  e.title = L"Natación";
  const uint64_t id = addEvent(s, e);
  addEvent(s, e);
  setCancelled(s, id, true);
  const std::string json = serializeEvents(s);
  CHECK(json.find("\"cancelled\":true") != std::string::npos);
  const auto back = deserializeEvents(json);
  CHECK(back && back->events.size() == 2 && back->events[0].cancelled && !back->events[1].cancelled);
}
