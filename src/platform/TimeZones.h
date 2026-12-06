#pragma once
// Hora local de Windows y zonas horarias por nombre, para importar invitaciones.
#include <cstdint>
#include <optional>
#include <string>

#include "model/Dates.h"
#include "model/Ics.h"

namespace TimeZones {
void utcToLocal(int64_t utcMinutes, Date&, int& minuteOfDay);  // zona horaria actual de Windows
// Zona por nombre de Windows ("Romance Standard Time") o IANA ("Europe/Madrid", traducida con icu.dll, que solo se
// carga si hace falta). Devuelve una IcsZone equivalente (reglas anuales de invierno y verano).
std::optional<IcsZone> zoneByName(const std::wstring& tzid);
}  // namespace TimeZones
