#include "model/Dates.h"
#include "testlib.h"

TEST(bisiestos) {
  CHECK(isLeap(2024));
  CHECK(!isLeap(1900));
  CHECK(isLeap(2000));
  CHECK(!isLeap(2026));
  CHECK_EQ(daysInMonth(2026, 2), 28);
  CHECK_EQ(daysInMonth(2028, 2), 29);
  CHECK_EQ(daysInMonth(2026, 4), 30);
  CHECK_EQ(daysInMonth(2026, 12), 31);
}

TEST(fecha_valida) {
  CHECK(isValid({2028, 2, 29}));
  CHECK(!isValid({2026, 2, 29}));
  CHECK(!isValid({2026, 0, 1}));
  CHECK(!isValid({2026, 1, 32}));
}

TEST(diferencia_cruza_anio) {
  CHECK_EQ(daysBetween({2026, 12, 30}, {2027, 1, 2}), 3);
  CHECK_EQ(daysBetween({2028, 2, 28}, {2028, 3, 1}), 2);
  CHECK_EQ(daysBetween({2026, 11, 6}, {2026, 11, 2}), -4);
  CHECK(fromDays(toDays({2027, 1, 1})) == (Date{2027, 1, 1}));
  CHECK(fromDays(toDays({2000, 2, 29})) == (Date{2000, 2, 29}));
}

TEST(dia_de_la_semana) {
  CHECK_EQ(weekdayMon0({2026, 10, 30}), 4);  // viernes
  CHECK_EQ(weekdayMon0({2027, 1, 1}), 4);
  CHECK_EQ(weekdayMon0({2026, 6, 1}), 0);    // lunes
  CHECK_EQ(weekdayMon0({2026, 11, 1}), 6);   // domingo
}

TEST(primer_dia_de_la_cuadricula) {
  CHECK(gridStart(2026, 10) == (Date{2026, 9, 28}));
  CHECK(gridStart(2026, 6) == (Date{2026, 6, 1}));  // el 1 ya es lunes
  CHECK(gridStart(2026, 11) == (Date{2026, 10, 26}));  // el 1 es domingo
}

TEST(cambiar_de_mes) {
  CHECK(addMonths(2026, 12, 1) == (Date{2027, 1, 1}));
  CHECK(addMonths(2026, 1, -1) == (Date{2025, 12, 1}));
  CHECK(addMonths(2026, 10, 0) == (Date{2026, 10, 1}));
  CHECK(addMonths(2026, 10, -22) == (Date{2024, 12, 1}));
}

TEST(formatos_de_fecha) {
  CHECK(formatDmy({2026, 11, 3}) == L"03/11/2026");
  CHECK(monthTitle(2026, 10) == L"Octubre 2026");
  CHECK(monthTitle(2027, 1) == L"Enero 2027");
  CHECK(formatIso({2026, 11, 3}) == L"2026-11-03");
  CHECK(parseIso(L"2026-11-03") == (Date{2026, 11, 3}));
  CHECK(!parseIso(L"2026-02-30"));
  CHECK(!parseIso(L"2026-13-01"));
  CHECK(!parseIso(L"hola"));
  CHECK(!parseIso(L"2026-1-3"));
  CHECK(!parseIso(L""));
}

TEST(hora_formatos_aceptados) {
  CHECK(parseHm(L"") == -1);
  CHECK(parseHm(L"  ") == -1);
  CHECK(parseHm(L" 9:30 ") == 570);
  CHECK(parseHm(L"10:30") == 630);
  CHECK(parseHm(L"9") == 540);
  CHECK(parseHm(L"00:00") == 0);
  CHECK(parseHm(L"23:59") == 1439);
  CHECK(!parseHm(L"24:00"));
  CHECK(!parseHm(L"9:5"));
  CHECK(!parseHm(L"930"));
  CHECK(!parseHm(L"10:60"));
  CHECK(!parseHm(L"a:bc"));
  CHECK(!parseHm(L"-1"));
  CHECK(parseHm(L"9.30") == 570);   // en España también se escribe con punto o coma
  CHECK(parseHm(L"21,15") == 1275);
  CHECK(!parseHm(L"9.5"));
  CHECK(!parseHm(L"9:30.5"));
  CHECK(formatHm(545) == L"09:05");
  CHECK(formatHm(1439) == L"23:59");
}

TEST(hora_en_dos_campos) {
  CHECK(parseHourMinute(L"", L"") == -1);     // sin hora
  CHECK(parseHourMinute(L"9", L"30") == 570);
  CHECK(parseHourMinute(L"09", L"05") == 545);
  CHECK(parseHourMinute(L"0", L"0") == 0);
  CHECK(parseHourMinute(L"23", L"59") == 1439);
  CHECK(parseHourMinute(L"9", L"") == 540);   // sin minutos: en punto
  CHECK(!parseHourMinute(L"", L"30"));        // minutos sin hora
  CHECK(!parseHourMinute(L"24", L"00"));
  CHECK(!parseHourMinute(L"12", L"60"));
  CHECK(!parseHourMinute(L"123", L"0"));
  CHECK(!parseHourMinute(L"1a", L"0"));
}

TEST(milisegundos_hasta_medianoche) {
  CHECK_EQ(msUntilMidnight(23, 59, 59, 0), 1000);
  CHECK_EQ(msUntilMidnight(0, 0, 0, 0), 86400000);
  CHECK_EQ(msUntilMidnight(12, 0, 0, 500), 43199500);
}

TEST(nombre_del_dia_de_la_semana) {
  CHECK(weekdayName({2026, 10, 30}) == L"Viernes");
  CHECK(weekdayName({2026, 11, 2}) == L"Lunes");
  CHECK(weekdayName({2026, 11, 1}) == L"Domingo");
  CHECK(weekdayName({2026, 10, 28}) == L"Miércoles");
}
