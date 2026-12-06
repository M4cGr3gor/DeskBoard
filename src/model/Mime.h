#pragma once
// Extrae la invitación iCalendar de un correo guardado (.eml, MIME): Teams y Outlook la meten como parte
// text/calendar del mensaje; otros la mandan como adjunto .ics.
#include <optional>
#include <string>
#include <string_view>

// Texto iCalendar en UTF-8: la parte text/calendar (o application/ics) o, si no la hay, un adjunto *.ics.
// Recorre multipart anidados; decodifica base64 y quoted-printable; convierte windows-1252/iso-8859-1 a UTF-8.
std::optional<std::string> extractCalendarFromEmail(std::string_view eml);
