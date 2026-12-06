#include <chrono>
#include <string>

#include "model/Import.h"
#include "model/IcsTime.h"
#include "model/Serialize.h"
#include "testlib.h"

namespace {

// Hora local de prueba: UTC+1 todo el año (Madrid en invierno).
void utcPlus60(int64_t utc, Date& d, int& m) { fromMinutes(utc + 60, d, m); }
std::optional<IcsZone> noZones(const std::wstring&) { return std::nullopt; }

const char* const kTeams = R"ICS(BEGIN:VCALENDAR
METHOD:REQUEST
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
UID:U-TEAMS
SUMMARY:Fase 3 - Entrevista - Empresa Ejemplo
DTSTART;TZID=Romance Standard Time:20261030T093000
LOCATION:Reunión de Microsoft Teams
DESCRIPTION:Hola Ana:\n\nGracias.
END:VEVENT
END:VCALENDAR
)ICS";

// Hora local de prueba con horario de verano: Madrid (la zona de kTeams).
void utcToMadrid(int64_t utc, Date& d, int& m) {
  static const IcsZone madrid = parseIcs(kTeams)->zones.at(0);
  Date d0;
  int m0 = 0;
  fromMinutes(utc + 60, d0, m0);
  fromMinutes(utc + zoneOffsetAt(madrid, d0, m0), d, m);
}

const char* const kNewYorkZone = "BEGIN:VTIMEZONE\nTZID:Eastern Standard Time\n"
                                 "BEGIN:STANDARD\nDTSTART:16010101T020000\nTZOFFSETFROM:-0400\nTZOFFSETTO:-0500\n"
                                 "RRULE:FREQ=YEARLY;BYDAY=1SU;BYMONTH=11\nEND:STANDARD\n"
                                 "BEGIN:DAYLIGHT\nDTSTART:16010101T020000\nTZOFFSETFROM:-0500\nTZOFFSETTO:-0400\n"
                                 "RRULE:FREQ=YEARLY;BYDAY=2SU;BYMONTH=3\nEND:DAYLIGHT\nEND:VTIMEZONE\n";

std::vector<ImportedEvent> importInMadrid(const std::string& events, const Date& today) {
  const std::string ics = std::string("BEGIN:VCALENDAR\n") + kNewYorkZone + events + "END:VCALENDAR\n";
  return toImported(*parseIcs(ics), today, utcToMadrid, noZones);
}

std::vector<ImportedEvent> importText(const char* ics, const Date& today) {
  return toImported(*parseIcs(ics), today, utcPlus60, noZones);
}

}  // namespace

TEST(evento_uid_ida_y_vuelta) {
  EventStore s;
  Event a;
  a.date = {2026, 11, 3};
  a.title = L"Importado";
  a.uid = L"abc";
  addEvent(s, a);
  Event b;
  b.date = {2026, 11, 4};
  b.title = L"A mano";
  addEvent(s, b);
  const std::string json = serializeEvents(s);
  CHECK(json.find("\"uid\":\"abc\"") != std::string::npos);
  CHECK(json.find("\"uid\":\"\"") == std::string::npos);  // los creados a mano no escriben uid
  const auto r = deserializeEvents(json);
  CHECK(r && r->events.size() == 2 && r->events[0].uid == L"abc" && r->events[1].uid.empty());
  CHECK(findEventByUid(s, L"abc") && findEventByUid(s, L"abc")->title == L"Importado");
  CHECK(!findEventByUid(s, L"otro") && !findEventByUid(s, L""));
}

TEST(actualizar_moviendo_de_dia) {
  EventStore s;
  Event e;
  e.date = {2026, 11, 3};
  e.title = L"X";
  const uint64_t id = addEvent(s, e);
  Event moved = *findEvent(s, id);
  moved.date = {2026, 11, 9};
  CHECK(updateEvent(s, moved));  // por defecto, la fecha se conserva (edición a mano)
  CHECK(findEvent(s, id)->date == (Date{2026, 11, 3}));
  CHECK(updateEvent(s, moved, false));  // importación: se mueve de día
  CHECK(findEvent(s, id)->date == (Date{2026, 11, 9}));
}

TEST(importar_teams_a_madrid) {
  const auto imp = importText(kTeams, {2026, 10, 29});
  CHECK_EQ(imp.size(), 1u);
  if (imp.size() != 1) return;
  CHECK(imp[0].date == (Date{2026, 10, 30}) && imp[0].time == 570);  // 09:30 Madrid = 08:30 UTC = 09:30 local
  CHECK(imp[0].uid == L"U-TEAMS" && imp[0].title == L"Fase 3 - Entrevista - Empresa Ejemplo");
  CHECK(imp[0].description.find(L"Lugar: Reunión de Microsoft Teams\nHola Ana:") == 0);
  CHECK(!imp[0].cancelled);
}

TEST(importar_nueva_invitacion_abre_editor) {
  EventStore s;
  const auto imp = importText(kTeams, {2026, 10, 29});
  const ImportPlan p = planImport(s, imp, {2026, 10, 29});
  CHECK(p.action == ImportAction::OpenNew);
  CHECK(p.draft.uid == L"U-TEAMS" && p.draft.date == (Date{2026, 10, 30}) && p.draft.time == 570);
  CHECK(s.events.empty());  // no se guarda nada hasta que el usuario pulsa Guardar
  CHECK(importNotice(p, imp).empty());
}

TEST(importar_dos_veces_actualiza) {
  EventStore s;
  Event old;
  old.uid = L"U-1";
  old.date = {2026, 10, 30};
  old.title = L"Antes";
  old.reminders = 0b010;
  const uint64_t id = addEvent(s, old);
  const auto imp = importText(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:U-1\nSUMMARY:Después\nDTSTART:20261102T100000\nEND:VEVENT\nEND:VCALENDAR\n",
      {2026, 10, 29});
  const ImportPlan p = planImport(s, imp, {2026, 10, 29});
  CHECK(p.action == ImportAction::OpenUpdate && p.targetId == id && p.draft.id == id);
  CHECK(p.draft.date == (Date{2026, 11, 2}) && p.draft.time == 600 && p.draft.title == L"Después");
  CHECK_EQ(p.draft.reminders, 0b010);  // la invitación no trae recordatorios: se conservan
  CHECK_EQ(s.events.size(), 1u);
}

TEST(importar_pasado_avisa) {
  EventStore s;
  const auto imp = importText(kTeams, {2026, 10, 31});
  const ImportPlan p = planImport(s, imp, {2026, 10, 31});
  CHECK(p.action == ImportAction::Past);
  CHECK(importNotice(p, imp) == L"La reunión «Fase 3 - Entrevista - Empresa Ejemplo» fue el 30/10/2026");
}

TEST(importar_cancelacion) {
  const char* cancel = "BEGIN:VCALENDAR\nMETHOD:CANCEL\nBEGIN:VEVENT\nUID:U-1\nSUMMARY:Reunión\n"
                       "DTSTART:20261105T100000\nEND:VEVENT\nEND:VCALENDAR\n";
  EventStore s;
  Event e;
  e.uid = L"U-1";
  e.date = {2026, 11, 5};
  e.title = L"Reunión";
  const uint64_t id = addEvent(s, e);
  const auto imp = importText(cancel, {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].cancelled);
  const ImportPlan p = planImport(s, imp, {2026, 10, 31});
  CHECK(p.action == ImportAction::MarkCancelled && p.targetId == id);  // se marca sin preguntar
  CHECK(findEvent(s, id) && findEvent(s, id)->cancelled);
  CHECK(importNotice(p, imp) == L"La reunión «Reunión» se ha marcado como cancelada");
  EventStore empty;
  const ImportPlan q = planImport(empty, imp, {2026, 10, 31});
  CHECK(q.action == ImportAction::CancelMissing);
  CHECK(importNotice(q, imp) == L"La reunión «Reunión» se ha cancelado, pero no está en el calendario");
}

TEST(importar_lote) {
  const char* lote =
      "BEGIN:VCALENDAR\n"
      "BEGIN:VEVENT\nUID:P\nSUMMARY:Pasado\nDTSTART:20261001\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:C\nSUMMARY:Cancelado\nSTATUS:CANCELLED\nDTSTART:20261110\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:E\nSUMMARY:Existente movido\nDTSTART:20261112\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:N\nSUMMARY:Nuevo v1\nDTSTART:20261113\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:N\nSUMMARY:Nuevo v2\nDTSTART:20261114\nEND:VEVENT\n"
      "END:VCALENDAR\n";
  EventStore s;
  Event e;
  e.uid = L"E";
  e.date = {2026, 11, 11};
  e.title = L"Existente";
  const uint64_t idE = addEvent(s, e);
  const auto imp = importText(lote, {2026, 10, 31});
  CHECK_EQ(imp.size(), 4u);  // N repetido cuenta una vez
  const ImportPlan p = planImport(s, imp, {2026, 10, 31});
  CHECK(p.action == ImportAction::Batch && p.added == 1 && p.updated == 1);
  CHECK(importNotice(p, imp) == L"Se han añadido 1 eventos (1 actualizados)");
  CHECK_EQ(s.events.size(), 2u);
  CHECK(findEvent(s, idE)->date == (Date{2026, 11, 12}) && findEvent(s, idE)->title == L"Existente movido");
  const Event* n = findEventByUid(s, L"N");
  CHECK(n && n->title == L"Nuevo v2" && n->date == (Date{2026, 11, 14}));
}

TEST(importar_serie_semanal_empezada) {
  EventStore s;
  const auto imp = importText(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:S\nSUMMARY:Daily\nDTSTART:20260907T100000\nRRULE:FREQ=WEEKLY;BYDAY=MO\n"
      "END:VEVENT\nEND:VCALENDAR\n",
      {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 11, 2}) && imp[0].time == 600);
  CHECK(planImport(s, imp, {2026, 10, 31}).action == ImportAction::OpenNew);
}

TEST(importar_nada) {
  EventStore s;
  const auto imp = importText("BEGIN:VCALENDAR\nEND:VCALENDAR\n", {2026, 10, 31});
  const ImportPlan p = planImport(s, imp, {2026, 10, 31});
  CHECK(p.action == ImportAction::Nothing);
  CHECK(importNotice(p, imp) == L"No se ha encontrado ninguna convocatoria en el archivo");
}

// La regla de una serie vale en la zona del organizador: el día de la semana y el horario de verano son los suyos.
TEST(importar_serie_de_nueva_york_en_semana_desfasada) {
  // Miércoles 10:00 en Nueva York; el 28/10 Nueva York aún está en verano y Madrid ya no: 14:00 UTC = 15:00.
  const auto imp = importInMadrid(
      "BEGIN:VEVENT\nUID:A\nSUMMARY:A\nDTSTART;TZID=Eastern Standard Time:20260902T100000\n"
      "RRULE:FREQ=WEEKLY;BYDAY=WE\nEND:VEVENT\n",
      {2026, 10, 26});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 10, 28}));
  CHECK(!imp.empty() && imp[0].time == 900);
}

TEST(importar_serie_en_utc_cruza_el_cambio_de_hora) {
  // Lunes 08:00 UTC desde septiembre (10:00 en verano): en noviembre son las 09:00 en Madrid.
  const auto imp = importInMadrid(
      "BEGIN:VEVENT\nUID:B\nSUMMARY:B\nDTSTART:20260907T080000Z\nRRULE:FREQ=WEEKLY;BYDAY=MO\nEND:VEVENT\n",
      {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 11, 2}));
  CHECK(!imp.empty() && imp[0].time == 540);
}

TEST(importar_serie_que_cambia_de_dia_en_hora_local) {
  // Lunes 19:00 en Nueva York = martes 01:00 en Madrid: la próxima es el martes 03/11, no el lunes 02/11.
  const auto imp = importInMadrid(
      "BEGIN:VEVENT\nUID:C\nSUMMARY:C\nDTSTART;TZID=Eastern Standard Time:20260907T190000\n"
      "RRULE:FREQ=WEEKLY;BYDAY=MO\nEND:VEVENT\n",
      {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 11, 3}));
  CHECK(!imp.empty() && imp[0].time == 60);
}

// --- Archivos hostiles: terminan pronto aunque pidan millones de repeticiones ---
TEST(importar_muchas_series_absurdas_no_cuelga) {
  std::string ics = "BEGIN:VCALENDAR\n";
  for (int i = 0; i < 2000; ++i)
    ics += "BEGIN:VEVENT\nUID:" + std::to_string(i) +
           "\nSUMMARY:x\nDTSTART:00010101T100000\nRRULE:FREQ=WEEKLY;COUNT=999999999;BYDAY=MO,TU,WE,TH,FR,SA,SU\n"
           "END:VEVENT\n";
  ics += "END:VCALENDAR\n";
  const auto t0 = std::chrono::steady_clock::now();
  const auto imp = toImported(*parseIcs(ics), {2026, 10, 31}, utcPlus60, noZones);
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0);
  CHECK(ms.count() < 1000);
  CHECK(imp.size() == 1000 && imp[0].date == (Date{2026, 10, 31}));  // tope de 1000; desde el año 1 todos los días: hoy
}

TEST(importar_serie_salta_sesiones_anuladas) {
  const auto imp = importText(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:X\nSUMMARY:Semanal\nDTSTART:20260907T100000\nRRULE:FREQ=WEEKLY;BYDAY=MO\n"
      "EXDATE:20261102T100000,20261109T100000\nEND:VEVENT\nEND:VCALENDAR\n",
      {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 11, 16}));
}

TEST(importar_serie_sesion_anulada_en_utc) {
  // Lunes 19:00 en Nueva York; la del 2/11 se anula en UTC (martes 00:00Z). La siguiente: lunes 9/11, que en
  // Madrid es el martes 10/11 a la 01:00.
  const auto imp = importInMadrid(
      "BEGIN:VEVENT\nUID:Y\nSUMMARY:Y\nDTSTART;TZID=Eastern Standard Time:20260907T190000\n"
      "RRULE:FREQ=WEEKLY;BYDAY=MO\nEXDATE:20261103T000000Z\nEND:VEVENT\n",
      {2026, 10, 31});
  CHECK(imp.size() == 1 && imp[0].date == (Date{2026, 11, 10}) && imp[0].time == 60);
}

TEST(leer_invitacion_ics_irregular_o_correo) {
  // .ics con líneas en blanco delante y en minúsculas: se lee como iCalendar, no como correo.
  const auto a = readInvitation("\r\n\r\nbegin:vcalendar\r\nbegin:vevent\r\nuid:a\r\nsummary:A\r\n"
                                "dtstart:20261105T100000\r\nend:vevent\r\nend:vcalendar\r\n",
                                false);
  CHECK(a && a->events.size() == 1);
  const auto b = readInvitation(
      "Subject: x\r\nMIME-Version: 1.0\r\nContent-Type: multipart/alternative; boundary=\"z\"\r\n\r\n"
      "--z\r\nContent-Type: text/plain\r\n\r\nHola\r\n"
      "--z\r\nContent-Type: text/calendar; method=REQUEST\r\n\r\nBEGIN:VCALENDAR\r\nBEGIN:VEVENT\r\nUID:b\r\n"
      "SUMMARY:B\r\nDTSTART:20261105T100000\r\nEND:VEVENT\r\nEND:VCALENDAR\r\n--z--\r\n",
      true);
  CHECK(b && b->events.size() == 1 && b->events[0].uid == L"b");
  CHECK(!readInvitation("hola", false));
  CHECK(!readInvitation("", true));
}

TEST(importar_lote_sin_nada_nuevo) {
  EventStore s;
  const auto imp = importText(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:P1\nSUMMARY:P1\nDTSTART:20261001T100000\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:P2\nSUMMARY:P2\nDTSTART:20261002T100000\nEND:VEVENT\nEND:VCALENDAR\n",
      {2026, 10, 31});
  const ImportPlan p = planImport(s, imp, {2026, 10, 31});
  CHECK(p.action == ImportAction::Batch && p.added == 0 && p.updated == 0);
  CHECK(importNotice(p, imp) == L"Las reuniones del archivo ya pasaron o están canceladas");
}

TEST(importar_tareas_de_simple_calendar) {
  EventStore s;
  const auto imp = importText(
      "BEGIN:VCALENDAR\nPRODID:-//Simple Mobile Tools//NONSGML Event Calendar//EN\nVERSION:2.0\n"
      "BEGIN:VTODO\nSUMMARY:Revisión\nUID:a1\nDTSTART:20261204T110000Z\nEND:VTODO\n"
      "BEGIN:VTODO\nSUMMARY:Dentista\nUID:a2\nDTSTART:20261114T230000Z\nEND:VTODO\n"
      "END:VCALENDAR\n",
      {2026, 11, 10});
  CHECK(imp.size() == 2);
  if (imp.size() != 2) return;
  CHECK(imp[1].date == (Date{2026, 11, 15}) && imp[1].time == 0);  // 23:00 UTC = 00:00 del día siguiente (UTC+1)
  const ImportPlan p = planImport(s, imp, {2026, 11, 10});
  CHECK(p.action == ImportAction::Batch && p.added == 2);
  CHECK(importNotice(p, imp) == L"Se han añadido 2 eventos (0 actualizados)");
}

TEST(importar_reactiva_una_reunion_cancelada) {
  EventStore s;
  Event e;
  e.uid = L"U-9";
  e.date = {2026, 12, 9};
  e.title = L"Comité";
  e.cancelled = true;
  const uint64_t id = addEvent(s, e);
  const auto imp = importText(
      "BEGIN:VCALENDAR\nMETHOD:REQUEST\nBEGIN:VEVENT\nUID:U-9\nSUMMARY:Comité\nDTSTART:20261210T100000\n"
      "END:VEVENT\nEND:VCALENDAR\n",
      {2026, 12, 5});
  const ImportPlan p = planImport(s, imp, {2026, 12, 5});
  CHECK(p.action == ImportAction::OpenUpdate && p.targetId == id && !p.draft.cancelled);
}

TEST(importar_lote_con_cancelacion) {
  EventStore s;
  Event e;
  e.uid = L"L-1";
  e.date = {2026, 12, 9};
  e.title = L"Uno";
  const uint64_t id = addEvent(s, e);
  const auto imp = importText(
      "BEGIN:VCALENDAR\nBEGIN:VEVENT\nUID:L-1\nSUMMARY:Uno\nSTATUS:CANCELLED\nDTSTART:20261209T100000\nEND:VEVENT\n"
      "BEGIN:VEVENT\nUID:L-2\nSUMMARY:Dos\nDTSTART:20261211T100000\nEND:VEVENT\nEND:VCALENDAR\n",
      {2026, 12, 5});
  const ImportPlan p = planImport(s, imp, {2026, 12, 5});
  CHECK(p.action == ImportAction::Batch && p.added == 1 && p.updated == 1);
  CHECK(findEvent(s, id)->cancelled);
}
