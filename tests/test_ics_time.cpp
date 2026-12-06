#include "model/IcsTime.h"
#include "testlib.h"

namespace {

IcsZoneRule rule(int from, int to, const wchar_t* rrule) {
  IcsZoneRule r;
  r.start = {{1601, 1, 1}, (from > to ? 3 : 2) * 60, false, L""};  // cambio a las 3:00 (invierno) o 2:00 (verano)
  r.offsetFrom = from;
  r.offsetTo = to;
  r.rrule = rrule;
  return r;
}

const IcsZone kMadrid{L"Romance Standard Time",
                      {rule(120, 60, L"FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10"),
                       rule(60, 120, L"FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3")}};
const IcsZone kNewYork{L"Eastern Standard Time",
                       {rule(-240, -300, L"FREQ=YEARLY;BYMONTH=11;BYDAY=1SU"),
                        rule(-300, -240, L"FREQ=YEARLY;BYMONTH=3;BYDAY=2SU")}};

}  // namespace

TEST(minutos_ida_y_vuelta) {
  Date d;
  int m = 0;
  fromMinutes(toMinutes({2026, 10, 30}, 570), d, m);
  CHECK(d == (Date{2026, 10, 30}) && m == 570);
  fromMinutes(toMinutes({2026, 10, 30}, 30) - 60, d, m);  // cruza la medianoche hacia atrás
  CHECK(d == (Date{2026, 10, 29}) && m == 1410);
}

TEST(zona_madrid_invierno_y_verano) {
  CHECK_EQ(zoneOffsetAt(kMadrid, {2026, 10, 30}, 570), 60);  // tras el 25/10/2026
  CHECK_EQ(zoneOffsetAt(kMadrid, {2026, 7, 1}, 600), 120);
  CHECK_EQ(zoneOffsetAt(kMadrid, {2026, 1, 15}, 600), 60);   // enero: la regla de octubre del año anterior
  Date d;
  int m = 0;
  fromMinutes(wallToUtc(kMadrid, {2026, 10, 30}, 570), d, m);
  CHECK(d == (Date{2026, 10, 30}) && m == 510);  // 08:30 UTC
}

TEST(zona_nueva_york_semana_desfasada) {
  // EE. UU. vuelve al horario de invierno el 1/11/2026; Europa, el 25/10. El 28/10 Nueva York aún está en verano.
  Date d;
  int m = 0;
  fromMinutes(wallToUtc(kNewYork, {2026, 10, 28}, 600), d, m);
  CHECK(d == (Date{2026, 10, 28}) && m == 840);  // 10:00 EDT = 14:00 UTC
  fromMinutes(wallToUtc(kNewYork, {2026, 11, 4}, 600), d, m);
  CHECK(d == (Date{2026, 11, 4}) && m == 900);  // 10:00 EST = 15:00 UTC
}

TEST(zona_sin_horario_de_verano) {
  IcsZone z{L"India", {}};
  IcsZoneRule r;
  r.start = {{1601, 1, 1}, 0, false, L""};
  r.offsetFrom = r.offsetTo = 330;
  z.rules.push_back(r);
  CHECK_EQ(zoneOffsetAt(z, {2026, 7, 1}, 0), 330);
  CHECK_EQ(zoneOffsetAt(IcsZone{}, {2026, 7, 1}, 0), 0);
}

TEST(proxima_repeticion) {
  CHECK(nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY;BYDAY=MO", {2026, 10, 31}) == (Date{2026, 11, 2}));
  CHECK(nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY;INTERVAL=2;BYDAY=MO,TH", {2026, 10, 31}) == (Date{2026, 11, 2}));
  CHECK(nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY", {2026, 9, 7}) == (Date{2026, 9, 7}));  // hoy mismo cuenta
  CHECK(nextOccurrence({2026, 10, 1}, L"FREQ=DAILY;INTERVAL=3", {2026, 10, 31}) == (Date{2026, 10, 31}));
  CHECK(nextOccurrence({2026, 1, 31}, L"FREQ=MONTHLY", {2026, 10, 31}) == (Date{2026, 10, 31}));  // salta meses sin 31
  CHECK(nextOccurrence({2020, 11, 2}, L"FREQ=YEARLY", {2026, 10, 31}) == (Date{2026, 11, 2}));
  CHECK(!nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY;COUNT=3", {2026, 10, 31}));  // terminó
  CHECK(!nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY;UNTIL=20261001T000000Z", {2026, 10, 31}));
  CHECK(!nextOccurrence({2026, 9, 7}, L"FREQ=MONTHLY;BYSETPOS=-1;BYDAY=FR", {2026, 10, 31}));  // no se entiende
  CHECK(!nextOccurrence({2026, 9, 7}, L"", {2026, 10, 31}));
}

TEST(proxima_repeticion_claves_redundantes) {
  // Google y Outlook repiten el mes y el día de inicio en las series anuales y mensuales: no las hacen "complejas".
  CHECK(nextOccurrence({2020, 11, 2}, L"FREQ=YEARLY;BYMONTH=11;BYMONTHDAY=2", {2026, 10, 31}) == (Date{2026, 11, 2}));
  CHECK(nextOccurrence({2026, 1, 31}, L"FREQ=MONTHLY;BYMONTHDAY=31", {2026, 10, 31}) == (Date{2026, 10, 31}));
  CHECK(nextOccurrence({2026, 9, 7}, L"FREQ=WEEKLY;INTERVAL=1;BYDAY=MO;WKST=SU", {2026, 10, 31}) == (Date{2026, 11, 2}));
  CHECK(!nextOccurrence({2020, 11, 2}, L"FREQ=YEARLY;BYMONTH=11;BYMONTHDAY=3", {2026, 10, 31}));  // no es redundante
}

TEST(zona_con_reglas_historicas_until) {
  // Como las manda iCloud: las reglas de EE. UU. anteriores a 2007 terminan con UNTIL.
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nBEGIN:VTIMEZONE\nTZID:America/New_York\n"
      "BEGIN:DAYLIGHT\nDTSTART:19870405T020000\nRRULE:FREQ=YEARLY;UNTIL=20060402T070000Z;BYMONTH=4;BYDAY=1SU\n"
      "TZOFFSETFROM:-0500\nTZOFFSETTO:-0400\nEND:DAYLIGHT\n"
      "BEGIN:STANDARD\nDTSTART:19671029T020000\nRRULE:FREQ=YEARLY;UNTIL=20061029T060000Z;BYMONTH=10;BYDAY=-1SU\n"
      "TZOFFSETFROM:-0400\nTZOFFSETTO:-0500\nEND:STANDARD\n"
      "BEGIN:DAYLIGHT\nDTSTART:20070311T020000\nRRULE:FREQ=YEARLY;BYMONTH=3;BYDAY=2SU\n"
      "TZOFFSETFROM:-0500\nTZOFFSETTO:-0400\nEND:DAYLIGHT\n"
      "BEGIN:STANDARD\nDTSTART:20071104T020000\nRRULE:FREQ=YEARLY;BYMONTH=11;BYDAY=1SU\n"
      "TZOFFSETFROM:-0400\nTZOFFSETTO:-0500\nEND:STANDARD\n"
      "END:VTIMEZONE\nEND:VCALENDAR\n");
  CHECK(c && c->zones.size() == 1);
  if (!c || c->zones.empty()) return;
  const IcsZone& z = c->zones[0];
  CHECK_EQ(zoneOffsetAt(z, {2026, 10, 28}, 600), -240);  // la vieja regla del último domingo de octubre ya no vale
  CHECK_EQ(zoneOffsetAt(z, {2026, 11, 4}, 600), -300);
  CHECK_EQ(zoneOffsetAt(z, {2005, 10, 28}, 600), -240);  // en 2005 sí
  CHECK_EQ(zoneOffsetAt(z, {2005, 11, 2}, 600), -300);
}
