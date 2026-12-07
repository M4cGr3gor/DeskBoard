#pragma once
// Lector de iCalendar (RFC 5545) para importar invitaciones: solo lo que DeskBoard usa de VEVENT (y VTODO, como
// evento en su DTSTART o, si no, en su DUE), VALARM y VTIMEZONE. Tolerante con archivos rotos: nunca cuelga ni lanza.
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/Dates.h"

struct IcsDateTime {
  Date date;
  int minute = -1;    // minutos desde las 00:00; -1 = todo el día (VALUE=DATE)
  bool utc = false;   // termina en Z
  std::wstring tzid;  // parámetro TZID, si lo hay
};

struct IcsZoneRule {                 // un bloque STANDARD o DAYLIGHT de una VTIMEZONE
  IcsDateTime start;                 // DTSTART del bloque (hora de pared local)
  int offsetFrom = 0, offsetTo = 0;  // minutos respecto a UTC (TZOFFSETFROM / TZOFFSETTO)
  std::wstring rrule;                // p. ej. "FREQ=YEARLY;BYMONTH=10;BYDAY=-1SU"
};

struct IcsZone {
  std::wstring tzid;
  std::vector<IcsZoneRule> rules;
};

struct IcsEvent {
  std::wstring uid, summary, description, location, rrule, status;  // status en mayúsculas ("CANCELLED")
  std::optional<IcsDateTime> start;
  std::optional<IcsDateTime> end;    // DTEND (no incluido: un evento de todo el día del 14 acaba el 15)
  std::vector<IcsDateTime> exdates;  // EXDATE: sesiones anuladas de una serie
  bool recurrenceOverride = false;  // tiene RECURRENCE-ID (excepción de una serie): se ignora al importar
  uint8_t reminderDays = 0;         // bit n-1 por cada VALARM con TRIGGER de exactamente n días antes (1..3)
};

struct IcsCalendar {
  std::wstring method;  // en mayúsculas ("REQUEST", "CANCEL"...)
  std::vector<IcsEvent> events;
  std::vector<IcsZone> zones;
};

std::optional<IcsCalendar> parseIcs(std::string_view utf8);  // nullopt si no hay BEGIN:VCALENDAR
