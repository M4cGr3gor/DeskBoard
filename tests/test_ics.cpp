#include <string>

#include "model/Ics.h"

#include <chrono>
#include <string>
#include "testlib.h"

// Invitación al estilo de Teams / Outlook (los saltos de línea del literal son LF; el analizador acepta LF y CRLF).
const char* const kTeams = R"ICS(BEGIN:VCALENDAR
METHOD:REQUEST
PRODID:Microsoft Exchange Server 2010
VERSION:2.0
BEGIN:VTIMEZONE
TZID:Romance Standard Time
BEGIN:STANDARD
DTSTART:16010101T030000
TZOFFSETFROM:+0200
TZOFFSETTO:+0100
RRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10
END:STANDARD
BEGIN:DAYLIGHT
DTSTART:16010101T020000
TZOFFSETFROM:+0100
TZOFFSETTO:+0200
RRULE:FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=3
END:DAYLIGHT
END:VTIMEZONE
BEGIN:VEVENT
ORGANIZER;CN=Laura Martin Ruiz:mailto:laura.martin@example.com
ATTENDEE;ROLE=REQ-PARTICIPANT;PARTSTAT=NEEDS-ACTION;RSVP=TRUE;CN=usuario@example.com:mailto:usuario@example.com
DESCRIPTION;LANGUAGE=es-ES:Hola Ana:\n\nGracias de nuevo por tu tiempo\, de verdad.\n
UID:040000008200E00074C5B7101A82E00800000000
SUMMARY;LANGUAGE=es-ES:Fase 3 - Entrevista - Empresa Ejemplo
DTSTART;TZID=Romance Standard Time:20261030T093000
DTEND;TZID=Romance Standard Time:20261030T103000
CLASS:PUBLIC
STATUS:CONFIRMED
LOCATION;LANGUAGE=es-ES:Reunión de Microsoft Teams
BEGIN:VALARM
DESCRIPTION:REMINDER
TRIGGER;RELATED=START:-PT15M
ACTION:DISPLAY
END:VALARM
END:VEVENT
END:VCALENDAR
)ICS";

TEST(ics_teams) {
  const auto c = parseIcs(kTeams);
  CHECK(c.has_value());
  if (!c) return;
  CHECK(c->method == L"REQUEST");
  CHECK_EQ(c->events.size(), 1u);
  CHECK_EQ(c->zones.size(), 1u);
  if (c->events.size() != 1 || c->zones.size() != 1) return;
  const IcsEvent& e = c->events[0];
  CHECK(e.uid == L"040000008200E00074C5B7101A82E00800000000");
  CHECK(e.summary == L"Fase 3 - Entrevista - Empresa Ejemplo");
  CHECK(e.start && e.start->date == (Date{2026, 10, 30}) && e.start->minute == 570);
  CHECK(e.start && e.start->tzid == L"Romance Standard Time" && !e.start->utc);
  CHECK(e.location == L"Reunión de Microsoft Teams");
  CHECK(e.description.find(L"Hola Ana:\n\nGracias de nuevo por tu tiempo, de verdad.") == 0);
  CHECK_EQ(e.reminderDays, 0);  // -PT15M no cuenta: la precisión de DeskBoard es el día
  CHECK(e.status == L"CONFIRMED");
  CHECK(!e.recurrenceOverride);
  const IcsZone& z = c->zones[0];
  CHECK(z.tzid == L"Romance Standard Time");
  CHECK_EQ(z.rules.size(), 2u);
  if (z.rules.size() == 2) {
    CHECK_EQ(z.rules[0].offsetFrom, 120);
    CHECK_EQ(z.rules[0].offsetTo, 60);
    CHECK(z.rules[0].rrule == L"FREQ=YEARLY;INTERVAL=1;BYDAY=-1SU;BYMONTH=10");
    CHECK_EQ(z.rules[1].offsetTo, 120);
  }
}

TEST(ics_pliegue_parte_un_caracter) {
  // El plegado de iCalendar va por octetos: Outlook parte "ó" (C3 B3) entre dos líneas.
  const std::string s = "BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nSUMMARY:Reuni\xC3\r\n \xB3n semanal\r\nDTSTART:20261103T"
                        "083000Z\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n";
  const auto c = parseIcs(s);
  CHECK(c && c->events.size() == 1);
  if (!c || c->events.size() != 1) return;
  CHECK(c->events[0].summary == L"Reunión semanal");
  CHECK(c->events[0].start && c->events[0].start->minute == 8 * 60 + 30);  // también un pliegue dentro del valor
}

TEST(ics_parametros_entrecomillados) {
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nORGANIZER;CN=\"Lima, Ale: jefe\":mailto:a@b.c\n"
      "DESCRIPTION:Enlace: https://x.y/z?a=1\\,b\\;c \\\\ fin\nSUMMARY:A\nDTSTART:20261103\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(c && c->events.size() == 1);
  if (!c || c->events.size() != 1) return;
  CHECK(c->events[0].description == L"Enlace: https://x.y/z?a=1,b;c \\ fin");
  CHECK(c->events[0].summary == L"A");
}

TEST(ics_utc_y_todo_el_dia) {
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:1\nDTSTART:20261103T083000Z\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:2\nDTSTART;VALUE=DATE:20261105\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(c && c->events.size() == 2);
  if (!c || c->events.size() != 2) return;
  CHECK(c->events[0].start && c->events[0].start->utc && c->events[0].start->minute == 510);
  CHECK(c->events[1].start && c->events[1].start->date == (Date{2026, 11, 5}) && c->events[1].start->minute == -1);
}

TEST(ics_recordatorios_en_dias) {
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nDTSTART:20261110\n"
      "BEGIN:VALARM\nTRIGGER:-P1D\nEND:VALARM\nBEGIN:VALARM\nTRIGGER;RELATED=START:-PT72H\nEND:VALARM\n"
      "BEGIN:VALARM\nTRIGGER:-PT30M\nEND:VALARM\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(c && c->events.size() == 1 && c->events[0].reminderDays == 0b101);
}

TEST(ics_cancelacion_y_excepcion) {
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nMETHOD:CANCEL\nBEGIN:VEVENT\nUID:A\nSTATUS:CANCELLED\nDTSTART:20261110\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:A\nRECURRENCE-ID:20261117\nDTSTART:20261118\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(c && c->method == L"CANCEL" && c->events.size() == 2);
  if (!c || c->events.size() != 2) return;
  CHECK(c->events[0].status == L"CANCELLED" && !c->events[0].recurrenceOverride);
  CHECK(c->events[1].recurrenceOverride);
}

TEST(ics_roto_no_cuelga) {
  CHECK(!parseIcs("hola"));
  CHECK(!parseIcs(""));
  const auto c = parseIcs("BEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nSUMMARY:x");  // sin cerrar
  CHECK(c && c->events.size() <= 1);
  const auto d = parseIcs("\xEF\xBB\xBF" "BEGIN:VCALENDAR\nBEGIN:VEVENT\nDTSTART:2026XX03\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(d && d->events.size() == 1 && !d->events[0].start);  // fecha imposible: sin inicio
}

TEST(ics_anidado_hostil_no_cuelga) {
  std::string ics = "BEGIN:VCALENDAR\n";
  for (int i = 0; i < 40000; ++i) ics += "BEGIN:A\n";
  for (int i = 0; i < 40000; ++i) ics += "END:B\n";
  for (int i = 0; i < 3000; ++i) ics += "BEGIN:VEVENT\nSUMMARY:x\nDTSTART:20261105\nEND:VEVENT\n";
  ics += "END:VCALENDAR\n";
  const auto t0 = std::chrono::steady_clock::now();
  const auto c = parseIcs(ics);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0);
  CHECK(ms.count() < 1000);
  CHECK(c && c->events.size() <= 1000);  // tope de eventos por archivo
}

TEST(ics_sesiones_anuladas_exdate) {
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nDTSTART;TZID=Romance Standard Time:20260907T100000\n"
      "RRULE:FREQ=WEEKLY;BYDAY=MO\nEXDATE;TZID=Romance Standard Time:20261102T100000,20261109T100000\n"
      "EXDATE:20261116T090000Z\nEND:VEVENT\nEND:VCALENDAR\n");
  CHECK(c && c->events.size() == 1);
  if (!c || c->events.empty()) return;
  const auto& ex = c->events[0].exdates;
  CHECK(ex.size() == 3);
  if (ex.size() != 3) return;
  CHECK(ex[0].date == (Date{2026, 11, 2}) && ex[0].minute == 600 && ex[0].tzid == L"Romance Standard Time");
  CHECK(ex[1].date == (Date{2026, 11, 9}));
  CHECK(ex[2].date == (Date{2026, 11, 16}) && ex[2].utc);
}

TEST(ics_tareas_vtodo_como_eventos) {
  // Simple Calendar (y otros) exportan sus entradas como tareas VTODO: cuentan como eventos.
  const auto c = parseIcs(
      "BEGIN:VCALENDAR\nVERSION:2.0\n"
      "BEGIN:VTODO\nSUMMARY:Médico\nUID:t1\nDTSTART:20261204T110000Z\n"
      "BEGIN:VALARM\nACTION:DISPLAY\nTRIGGER:-P3DT0H0M0S\nEND:VALARM\nEND:VTODO\n"
      "BEGIN:VTODO\nSUMMARY:Entrega\nUID:t2\nDUE;VALUE=DATE:20261220\nEND:VTODO\n"
      "BEGIN:VTODO\nSUMMARY:Sin fecha\nUID:t3\nEND:VTODO\n"
      "END:VCALENDAR\n");
  CHECK(c && c->events.size() == 3);
  if (!c || c->events.size() != 3) return;
  const IcsEvent& a = c->events[0];
  CHECK(a.summary == L"Médico" && a.uid == L"t1");
  CHECK(a.start && a.start->date == (Date{2026, 12, 4}) && a.start->minute == 660 && a.start->utc);
  CHECK_EQ(a.reminderDays, 4);  // 3 días antes
  const IcsEvent& b = c->events[1];  // sin DTSTART: vale la fecha de vencimiento (DUE)
  CHECK(b.start && b.start->date == (Date{2026, 12, 20}) && b.start->minute == -1);
  CHECK(!c->events[2].start);
}
