// Eventos de varios días: rango, consultas por día, guardado, avisos, próximo evento e importación.
#include <string>

#include "model/Events.h"
#include "model/Import.h"
#include "model/Serialize.h"
#include "model/Widgets.h"
#include "testlib.h"

namespace {

Date ymd(int y, int m, int d) { return {y, m, d}; }

Event trip(Date from, Date to, const wchar_t* title = L"Vacaciones") {
  Event e;
  e.date = from;
  e.endDate = to;
  e.title = title;
  return e;
}

}  // namespace

TEST(varios_dias_rango_y_dias_que_ocupa) {
  const Event e = trip({2026, 12, 29}, {2027, 1, 2});
  CHECK(isMultiDay(e));
  CHECK(lastDay(e) == ymd(2027, 1, 2));
  CHECK_EQ(spanDays(e), 5);
  CHECK(covers(e, {2026, 12, 29}) && covers(e, {2026, 12, 31}) && covers(e, {2027, 1, 2}));
  CHECK(!covers(e, {2026, 12, 28}) && !covers(e, {2027, 1, 3}));
  Event one;
  one.date = {2026, 12, 8};
  CHECK(!isMultiDay(one) && lastDay(one) == one.date && spanDays(one) == 1);
  one.endDate = {2026, 12, 8};  // fin igual al inicio: de un día
  CHECK(!isMultiDay(one));
  one.endDate = {2026, 12, 1};  // fin anterior al inicio: se ignora
  CHECK(!isMultiDay(one) && lastDay(one) == one.date);
}

TEST(varios_dias_consultas_por_dia) {
  EventStore s;
  addEvent(s, trip({2026, 12, 8}, {2026, 12, 12}));
  Event cafe;
  cafe.date = {2026, 12, 10};
  cafe.time = 9 * 60;
  cafe.title = L"Café";
  addEvent(s, cafe);
  CHECK_EQ(eventsOn(s, {2026, 12, 10}).size(), 2u);
  CHECK_EQ(eventsOn(s, {2026, 12, 12}).size(), 1u);
  CHECK(eventsOn(s, {2026, 12, 13}).empty());
  CHECK(hasEvents(s, {2026, 12, 11}));
  CHECK(dayEventsSummary(s, {2026, 12, 9}) == L"1 evento");
  // La marca de la cuadrícula solo cuenta los de un día (los de varios días llevan su franja).
  CHECK(!hasActiveSingleDayEvents(s, {2026, 12, 9}));
  CHECK(hasActiveSingleDayEvents(s, {2026, 12, 10}));
  const auto spans = activeMultiDayEvents(s, {2026, 12, 1}, {2026, 12, 31});
  CHECK_EQ(spans.size(), 1u);
  CHECK(activeMultiDayEvents(s, {2026, 12, 13}, {2026, 12, 31}).empty());
  setCancelled(s, 1, true);
  CHECK(activeMultiDayEvents(s, {2026, 12, 1}, {2026, 12, 31}).empty());  // cancelado: sin franja
  // La lista de todos los eventos lo pone una vez, en su primer día.
  const auto rows = buildAgenda(s);
  size_t n = 0;
  for (const auto& r : rows)
    if (r.event && r.event->id == 1) ++n;
  CHECK_EQ(n, 1u);
}

TEST(varios_dias_editar_conserva_el_rango) {
  EventStore s;
  const uint64_t id = addEvent(s, trip({2026, 12, 8}, {2026, 12, 12}));
  Event changed = trip({2026, 12, 20}, {2026, 12, 22}, L"Otro título");
  changed.id = id;
  updateEvent(s, changed, true);  // desde el panel de un día: no se mueve
  CHECK(s.events[0].date == ymd(2026, 12, 8) && lastDay(s.events[0]) == ymd(2026, 12, 12));
  CHECK(s.events[0].title == L"Otro título");
  updateEvent(s, changed, false);  // el editor con fechas sí lo mueve
  CHECK(s.events[0].date == ymd(2026, 12, 20) && lastDay(s.events[0]) == ymd(2026, 12, 22));
}

TEST(varios_dias_fecha_dd_mm_aaaa) {
  CHECK(parseDmy(L"08/12/2026") == ymd(2026, 12, 8));
  CHECK(parseDmy(L" 8/12/2026 ") == ymd(2026, 12, 8));
  CHECK(parseDmy(L"29/02/2028") == ymd(2028, 2, 29));
  CHECK(!parseDmy(L"29/02/2027"));
  CHECK(!parseDmy(L"8/12"));
  CHECK(!parseDmy(L""));
  CHECK(!parseDmy(L"aa/bb/cccc"));
}

TEST(varios_dias_guardado) {
  EventStore s;
  addEvent(s, trip({2026, 12, 8}, {2026, 12, 12}));
  Event one;
  one.date = {2026, 12, 9};
  one.title = L"Uno";
  addEvent(s, one);
  const std::string json = serializeEvents(s);
  CHECK(json.find("\"endDate\":\"2026-12-12\"") != std::string::npos);
  CHECK(json.find("endDate") == json.rfind("endDate"));  // solo el de varios días lo lleva
  const auto r = deserializeEvents(json);
  CHECK(r && r->events.size() == 2);
  if (!r || r->events.size() != 2) return;
  CHECK(lastDay(r->events[0]) == ymd(2026, 12, 12));
  CHECK(!isMultiDay(r->events[1]));
  // Un fin imposible o anterior al inicio se ignora: queda de un día.
  const auto bad = deserializeEvents(R"({"version":1,"nextId":3,"events":[
    {"id":1,"date":"2026-12-08","endDate":"2026-12-01","title":"A"},
    {"id":2,"date":"2026-12-08","endDate":"2026-13-40","title":"B"}]})");
  CHECK(bad && bad->events.size() == 2 && !isMultiDay(bad->events[0]) && !isMultiDay(bad->events[1]));
}

TEST(varios_dias_avisos_solo_al_empezar) {
  EventStore s;
  Event e = trip({2026, 12, 8}, {2026, 12, 12});
  e.reminders = 0b001;  // 1 día antes
  addEvent(s, e);
  CHECK_EQ(computeDigest(s, {2026, 12, 7}).upcoming.size(), 1u);
  const Digest first = computeDigest(s, {2026, 12, 8});
  CHECK_EQ(first.today.size(), 1u);
  CHECK(digestText(first).find(L"(5 días)") != std::wstring::npos);
  CHECK(computeDigest(s, {2026, 12, 9}).empty());  // los demás días no avisa
}

TEST(varios_dias_proximo_evento) {
  EventStore s;
  addEvent(s, trip({2026, 12, 8}, {2026, 12, 12}));
  Event later;
  later.date = {2026, 12, 20};
  later.title = L"Después";
  addEvent(s, later);
  // Antes de empezar y mientras dura sale el primero; al acabar, ya no.
  auto n = nextEvents(s, {2026, 12, 5}, 0, 1);
  CHECK(n.size() == 1 && n[0]->title == L"Vacaciones");
  n = nextEvents(s, {2026, 12, 10}, 23 * 60, 1);
  CHECK(n.size() == 1 && n[0]->title == L"Vacaciones");
  n = nextEvents(s, {2026, 12, 13}, 0, 1);
  CHECK(n.size() == 1 && n[0]->title == L"Después");
  CHECK(eventWhen(*s.events.data(), {2026, 12, 5}) == L"mar 8 – sáb 12 dic · en 3 días");
  CHECK(eventWhen(s.events[0], {2026, 12, 10}) == L"mar 8 – sáb 12 dic · en curso");
  CHECK(eventWhen(trip({2026, 12, 29}, {2027, 1, 2}), {2026, 12, 1}) == L"mar 29 dic – sáb 2 ene · en 28 días");
  Event timed;
  timed.date = {2026, 12, 9};
  timed.time = 8 * 60;
  CHECK(eventWhen(timed, {2026, 12, 9}) == L"mié 9 dic · 08:00 · hoy");
}

TEST(varios_dias_importar_todo_el_dia) {
  const char* ics =
      "BEGIN:VCALENDAR\r\nMETHOD:REQUEST\r\nBEGIN:VEVENT\r\nUID:conf-1\r\nSUMMARY:Congreso\r\n"
      "DTSTART;VALUE=DATE:20261214\r\nDTEND;VALUE=DATE:20261217\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:dia-1\r\nSUMMARY:Un día\r\n"
      "DTSTART;VALUE=DATE:20261220\r\nDTEND;VALUE=DATE:20261221\r\nEND:VEVENT\r\n"
      "BEGIN:VEVENT\r\nUID:noche-1\r\nSUMMARY:Noche\r\n"
      "DTSTART:20261222T220000\r\nDTEND:20261223T020000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
  const auto cal = parseIcs(ics);
  CHECK(cal.has_value());
  if (!cal) return;
  const auto imp = toImported(*cal, {2026, 12, 7}, nullptr, nullptr);
  CHECK_EQ(imp.size(), 3u);
  if (imp.size() != 3) return;
  CHECK(imp[0].date == ymd(2026, 12, 14) && imp[0].endDate == ymd(2026, 12, 16));  // DTEND no incluye su día
  CHECK(imp[1].endDate == Date());  // de un día
  CHECK(imp[2].endDate == Date() && imp[2].time == 22 * 60);  // con hora: en su día de inicio
  EventStore s;
  const ImportPlan p = planImport(s, imp, {2026, 12, 7});
  CHECK_EQ(p.added, 3);
  CHECK(lastDay(s.events[0]) == ymd(2026, 12, 16));
}
