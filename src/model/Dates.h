#pragma once
// Fechas de calendario (sin horas ni zonas horarias) y horas hh:mm, para el calendario y sus avisos.
#include <compare>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

struct Date {
  int y = 0, m = 0, d = 0;
  auto operator<=>(const Date&) const = default;
};

bool isLeap(int y);
int daysInMonth(int y, int m);
bool isValid(const Date&);
int64_t toDays(const Date&);  // días desde 1970-01-01
Date fromDays(int64_t);
int daysBetween(const Date& from, const Date& to);  // to - from
Date addMonths(int y, int m, int delta);             // día 1 del mes resultante
int weekdayMon0(const Date&);                        // 0 = lunes … 6 = domingo
Date gridStart(int y, int m);                        // lunes de la semana que contiene el día 1
std::wstring formatDmy(const Date&);                 // "03/11/2026"
std::wstring formatIso(const Date&);                 // "2026-11-03"
std::optional<Date> parseIso(std::wstring_view);
std::optional<Date> parseDmy(std::wstring_view);     // "8/12/2026" o "08/12/2026" (espacios alrededor permitidos)
std::wstring monthTitle(int y, int m);               // "Octubre 2026"
std::wstring weekdayName(const Date&);               // "Viernes"

// Horas en minutos desde las 00:00; -1 = sin hora.
// Acepta H, HH, H:MM o HH:MM, también con "." o "," (espacios alrededor permitidos); vacío -> -1; si no, nullopt.
std::optional<int> parseHm(std::wstring_view);
std::wstring formatHm(int minutes);  // "09:05"
// Hora del editor en dos campos (24 h): los dos vacíos -> -1 (sin hora); horas sin minutos -> en punto;
// minutos sin horas, horas fuera de 0–23 o minutos fuera de 0–59 -> nullopt.
std::optional<int> parseHourMinute(std::wstring_view hours, std::wstring_view minutes);

int64_t msUntilMidnight(int hour, int minute, int second, int millis);
