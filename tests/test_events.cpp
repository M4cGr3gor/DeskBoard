#include <string>

#include "model/Events.h"
#include "testlib.h"

namespace {

Event ev(Date date, const wchar_t* title, uint8_t reminders, int time = -1) {
  Event e;
  e.date = date;
  e.title = title;
  e.reminders = reminders;
  e.time = time;
  return e;
}

size_t countOf(const std::wstring& s, std::wstring_view what) {
  size_t n = 0;
  for (size_t p = s.find(what); p != std::wstring::npos; p = s.find(what, p + what.size())) ++n;
  return n;
}

}  // namespace

TEST(ejemplo_del_usuario_dia_6_con_3_dias) {
  EventStore s;
  addEvent(s, ev({2026, 11, 6}, L"Evento", 0b100));
  CHECK(computeDigest(s, {2026, 11, 2}).empty());
  for (int d : {3, 4, 5}) {
    const Digest g = computeDigest(s, {2026, 11, d});
    CHECK_EQ(g.upcoming.size(), 1u);
    CHECK(!g.upcoming.empty() && g.upcoming[0].daysAway == 6 - d);
    CHECK(g.today.empty());
  }
  const Digest g6 = computeDigest(s, {2026, 11, 6});
  CHECK_EQ(g6.today.size(), 1u);
  CHECK(g6.upcoming.empty());
  CHECK(computeDigest(s, {2026, 11, 7}).empty());
}

TEST(tres_eventos_mismo_dia_recordatorios_2_3_1) {
  const Date D{2026, 11, 10};
  EventStore s;
  addEvent(s, ev(D, L"E1", 0b010));
  addEvent(s, ev(D, L"E2", 0b100));
  addEvent(s, ev(D, L"E3", 0b001));
  const Digest a = computeDigest(s, {2026, 11, 8});
  CHECK_EQ(a.upcoming.size(), 2u);  // E1 y E2
  CHECK(a.upcoming.size() == 2 && a.upcoming[0].event->title == L"E1" && a.upcoming[1].event->title == L"E2");
  CHECK_EQ(computeDigest(s, {2026, 11, 9}).upcoming.size(), 3u);
  CHECK_EQ(computeDigest(s, {2026, 11, 7}).upcoming.size(), 1u);  // solo E2 (3 días)
}

TEST(hoy_sale_aunque_no_tenga_recordatorios) {
  EventStore s;
  addEvent(s, ev({2026, 11, 6}, L"Sin aviso", 0));
  CHECK_EQ(computeDigest(s, {2026, 11, 6}).today.size(), 1u);
  CHECK(computeDigest(s, {2026, 11, 5}).empty());
}

TEST(recordatorio_cruza_anio) {
  EventStore s;
  addEvent(s, ev({2027, 1, 1}, L"Año nuevo", 0b100));
  const Digest g = computeDigest(s, {2026, 12, 29});
  CHECK_EQ(g.upcoming.size(), 1u);
  CHECK(!g.upcoming.empty() && g.upcoming[0].daysAway == 3);
  CHECK(computeDigest(s, {2026, 12, 28}).empty());
}

TEST(proximos_por_fecha_y_hora) {
  EventStore s;
  addEvent(s, ev({2026, 11, 5}, L"Tarde", 0b100, 18 * 60));
  addEvent(s, ev({2026, 11, 4}, L"Antes", 0b100));
  addEvent(s, ev({2026, 11, 5}, L"Mañana", 0b100, 9 * 60));
  const Digest g = computeDigest(s, {2026, 11, 3});
  CHECK_EQ(g.upcoming.size(), 3u);
  CHECK(g.upcoming.size() == 3 && g.upcoming[0].event->title == L"Antes" && g.upcoming[1].event->title == L"Mañana" &&
        g.upcoming[2].event->title == L"Tarde");
}

TEST(orden_de_eventos_del_dia) {
  const Date D{2026, 11, 3};
  EventStore s;
  addEvent(s, ev(D, L"B", 0, 10 * 60 + 30));
  addEvent(s, ev(D, L"Sin hora", 0));
  addEvent(s, ev(D, L"A", 0, 8 * 60));
  addEvent(s, ev({2026, 11, 4}, L"Otro día", 0));
  const auto list = eventsOn(s, D);
  CHECK_EQ(list.size(), 3u);
  CHECK(list.size() == 3 && list[0]->title == L"A" && list[1]->title == L"B" && list[2]->title == L"Sin hora");
  CHECK(hasEvents(s, D));
  CHECK(!hasEvents(s, {2026, 11, 5}));
}

TEST(alta_edicion_baja) {
  EventStore s;
  const uint64_t a = addEvent(s, ev({2026, 11, 3}, L"Uno", 0));
  const uint64_t b = addEvent(s, ev({2026, 11, 3}, L"Dos", 0));
  CHECK_EQ(a, 1u);
  CHECK_EQ(b, 2u);
  CHECK_EQ(s.nextId, 3u);
  Event e = *findEvent(s, a);
  e.title = L"Uno bis";
  e.date = {2030, 1, 1};  // la fecha no se cambia al editar
  e.reminders = 0b011;
  CHECK(updateEvent(s, e));
  CHECK(findEvent(s, a)->title == L"Uno bis");
  CHECK(findEvent(s, a)->date == (Date{2026, 11, 3}));
  CHECK(hasReminder(*findEvent(s, a), 1) && hasReminder(*findEvent(s, a), 2) && !hasReminder(*findEvent(s, a), 3));
  CHECK(removeEvent(s, a));
  CHECK(findEvent(s, a) == nullptr);
  CHECK(!removeEvent(s, a));
  Event fantasma;
  fantasma.id = 99;
  CHECK(!updateEvent(s, fantasma));
}

TEST(no_se_anaden_eventos_en_dias_pasados) {
  const Date hoy{2026, 10, 30};
  CHECK(canAddEventsOn({2026, 10, 30}, hoy));   // hoy sí
  CHECK(canAddEventsOn({2026, 10, 31}, hoy));
  CHECK(canAddEventsOn({2027, 1, 1}, hoy));
  CHECK(!canAddEventsOn({2026, 10, 29}, hoy));
  CHECK(!canAddEventsOn({2025, 12, 31}, hoy));
}

TEST(texto_del_aviso) {
  EventStore s;
  addEvent(s, ev({2026, 11, 1}, L"Dentista", 0));
  addEvent(s, ev({2026, 11, 1}, L"Reunión", 0, 10 * 60 + 30));
  addEvent(s, ev({2026, 11, 3}, L"Cumpleaños", 0b100));
  addEvent(s, ev({2026, 11, 2}, L"Cena", 0b001, 21 * 60));
  const Digest g = computeDigest(s, {2026, 11, 1});
  CHECK(digestTitle(g) == L"Recordatorios: 2 hoy, 2 próximos");
  CHECK(digestText(g) ==
        L"Hoy 10:30 · Reunión\nHoy · Dentista\n02/11/2026 21:00 · Cena (en 1 día)\n03/11/2026 · Cumpleaños (en 2 días)");
  EventStore solo;
  addEvent(solo, ev({2026, 11, 3}, L"Cumpleaños", 0b100));
  const Digest h = computeDigest(solo, {2026, 11, 1});
  CHECK(digestTitle(h) == L"Recordatorios: 1 próximo");
  CHECK(digestText(h) == L"03/11/2026 · Cumpleaños (en 2 días)");
  CHECK(digestTitle(computeDigest(s, {2026, 11, 3})) == L"Recordatorios: 1 hoy");
}

TEST(texto_del_aviso_cabe_en_4_lineas) {
  // La notificación de Windows 11 solo enseña unas 4 líneas: con 5 eventos salen 3 y "y 2 más".
  EventStore s;
  for (int i = 0; i < 5; ++i) addEvent(s, ev({2026, 11, 1}, L"E", 0));
  CHECK(digestText(computeDigest(s, {2026, 11, 1})) == L"Hoy · E\nHoy · E\nHoy · E\ny 2 más");
  EventStore c;
  for (int i = 0; i < 4; ++i) addEvent(c, ev({2026, 11, 1}, L"E", 0));
  CHECK(digestText(computeDigest(c, {2026, 11, 1})) == L"Hoy · E\nHoy · E\nHoy · E\nHoy · E");
}

TEST(texto_del_aviso_largo) {
  EventStore s;
  for (int i = 0; i < 30; ++i) addEvent(s, ev({2026, 11, 1}, std::wstring(100, L'e').c_str(), 0));
  const std::wstring t = digestText(computeDigest(s, {2026, 11, 1}));
  CHECK(t.size() <= 255);
  CHECK(t.ends_with(L" más"));
  const size_t yPos = t.rfind(L"\ny ");
  CHECK(yPos != std::wstring::npos);
  const int rest = yPos == std::wstring::npos ? 0 : std::stoi(t.substr(yPos + 3));
  CHECK_EQ(countOf(t, L"Hoy · ") + rest, 30u);
  CHECK(countOf(t, L"Hoy · ") >= 1);

  EventStore largo;
  addEvent(largo, ev({2026, 11, 1}, std::wstring(400, L'x').c_str(), 0));
  const std::wstring u = digestText(computeDigest(largo, {2026, 11, 1}));
  CHECK(u.size() <= 255);
  CHECK(u.starts_with(L"Hoy · x"));
  CHECK(u.ends_with(L"…"));

  addEvent(largo, ev({2026, 11, 1}, L"Otro", 0));
  const std::wstring v = digestText(computeDigest(largo, {2026, 11, 1}));
  CHECK(v.size() <= 255);
  CHECK(v.ends_with(L"\ny 1 más"));
}

TEST(texto_del_aviso_no_parte_emojis) {
  // "x" + 200 emojis (2 unidades UTF-16 cada uno): el corte cae en mitad de un emoji y no debe dejarlo partido.
  std::wstring title = L"x";
  for (int i = 0; i < 200; ++i) title += L"\U0001F600";
  EventStore s;
  addEvent(s, ev({2026, 11, 1}, title.c_str(), 0));
  const std::wstring t = digestText(computeDigest(s, {2026, 11, 1}));
  CHECK(t.size() <= 255);
  CHECK(t.ends_with(L"…"));
  CHECK(t.size() >= 2);
  if (t.size() < 2) return;
  const wchar_t before = t[t.size() - 2];
  CHECK(!(before >= 0xD800 && before <= 0xDBFF));  // ningún sustituto alto suelto antes del "…"
}

TEST(agenda_agrupa_por_dia_y_ordena) {
  EventStore s;
  addEvent(s, ev({2026, 11, 3}, L"B", 0, 10 * 60 + 30));
  addEvent(s, ev({2026, 11, 3}, L"C", 0));
  addEvent(s, ev({2026, 10, 1}, L"A", 0));
  addEvent(s, ev({2026, 11, 3}, L"D", 0, 8 * 60));
  const auto rows = buildAgenda(s);
  CHECK_EQ(rows.size(), 6u);
  if (rows.size() != 6) return;
  CHECK(rows[0].event == nullptr && rows[0].date == (Date{2026, 10, 1}));  // cabecera del día
  CHECK(rows[1].event && rows[1].event->title == L"A");
  CHECK(rows[2].event == nullptr && rows[2].date == (Date{2026, 11, 3}));
  CHECK(rows[3].event && rows[3].event->title == L"D");
  CHECK(rows[4].event && rows[4].event->title == L"B");
  CHECK(rows[5].event && rows[5].event->title == L"C");  // sin hora, al final del día
  CHECK_EQ(firstUpcomingRow(rows, {2026, 10, 30}), 2u);  // se abre en hoy o el próximo día con eventos
  CHECK_EQ(firstUpcomingRow(rows, {2026, 11, 3}), 2u);
  CHECK_EQ(firstUpcomingRow(rows, {2027, 1, 1}), 2u);    // todo pasado: el último día
  CHECK_EQ(firstUpcomingRow(rows, {2026, 1, 1}), 0u);
  CHECK(buildAgenda(EventStore{}).empty());
  CHECK_EQ(firstUpcomingRow({}, {2026, 1, 1}), 0u);
}

TEST(eventos_cancelados_no_avisan) {
  EventStore s;
  Event a;
  a.date = {2026, 12, 5};
  a.title = L"Hoy";
  const uint64_t idA = addEvent(s, a);
  Event b;
  b.date = {2026, 12, 7};
  b.title = L"Dentro de 2 días";
  b.reminders = 0b100;
  const uint64_t idB = addEvent(s, b);
  CHECK(!computeDigest(s, {2026, 12, 5}).empty());
  CHECK(setCancelled(s, idA, true) && setCancelled(s, idB, true));
  CHECK(findEvent(s, idA)->cancelled);
  CHECK(computeDigest(s, {2026, 12, 5}).empty());  // ni hoy ni próximos
  CHECK(!hasActiveSingleDayEvents(s, {2026, 12, 5}));          // sin barrita en el calendario
  CHECK(!eventsOn(s, {2026, 12, 5}).empty());         // pero sigue en la lista del día
  CHECK(setCancelled(s, idA, false) && hasActiveSingleDayEvents(s, {2026, 12, 5}));
  CHECK(!setCancelled(s, 999, true));
}

TEST(linea_del_dia_con_cancelados) {
  EventStore s;
  Event e;
  e.date = {2026, 12, 9};
  e.title = L"A";
  addEvent(s, e);
  const uint64_t id = addEvent(s, e);
  CHECK(dayEventsSummary(s, {2026, 12, 9}) == L"2 eventos");
  setCancelled(s, id, true);
  CHECK(dayEventsSummary(s, {2026, 12, 9}) == L"2 eventos · 1 cancelado");
  setCancelled(s, 1, true);
  CHECK(dayEventsSummary(s, {2026, 12, 9}) == L"2 eventos · 2 cancelados");
  CHECK(dayEventsSummary(s, {2026, 12, 10}) == L"sin eventos");
  EventStore one;
  addEvent(one, e);
  CHECK(dayEventsSummary(one, {2026, 12, 9}) == L"1 evento");
}
