#pragma once
// Horas de las invitaciones: desplazamiento de una VTIMEZONE en una fecha, paso de hora de pared a UTC y próxima
// fecha de una serie que se repite.
#include <cstdint>
#include <optional>
#include <string_view>

#include "model/Dates.h"
#include "model/Ics.h"

int64_t toMinutes(const Date&, int minuteOfDay);  // minutos desde 1970-01-01 00:00 (minuto -1 cuenta como 0)
void fromMinutes(int64_t minutes, Date& d, int& minuteOfDay);
// Desplazamiento en minutos (UTC + desplazamiento = hora de pared) de la zona en esa hora de pared.
// Sin reglas aplicables: el offsetTo de la primera regla, o 0.
int zoneOffsetAt(const IcsZone&, const Date&, int minuteOfDay);
int64_t wallToUtc(const IcsZone&, const Date&, int minuteOfDay);  // minutos UTC
// Próxima fecha de una serie desde `today` (incluido). nullopt si la serie terminó o la regla no se entiende.
// Admite FREQ=DAILY/WEEKLY/MONTHLY/YEARLY con INTERVAL, COUNT, UNTIL y, en WEEKLY, BYDAY sin ordinal.
// budget: fechas que aún se pueden mirar, compartido por toda una importación (nullopt al agotarlo).
std::optional<Date> nextOccurrence(const Date& start, std::wstring_view rrule, const Date& today,
                                   int* budget = nullptr);
