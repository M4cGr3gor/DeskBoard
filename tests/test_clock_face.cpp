#include "model/ClockFace.h"
#include "model/Serialize.h"
#include "testlib.h"

TEST(reloj_texto_24_horas) {
  const ClockText t = clockText(8, 5, 7, true, false);
  CHECK(t.hm == L"08:05" && t.sec.empty() && t.suffix.empty());
  CHECK(clockText(23, 59, 7, true, true).sec == L":07");
  CHECK(clockText(0, 0, 0, true, false).hm == L"00:00");
}

TEST(reloj_texto_12_horas) {
  CHECK(clockText(0, 30, 0, false, false).hm == L"12:30");  // medianoche: 12 a. m.
  CHECK(clockText(0, 30, 0, false, false).suffix == L" a. m.");
  CHECK(clockText(12, 0, 0, false, false).suffix == L" p. m.");
  const ClockText t = clockText(14, 5, 9, false, true);
  CHECK(t.hm == L"2:05" && t.sec == L":09" && t.suffix == L" p. m.");
}

TEST(reloj_fecha) {
  CHECK(clockDate({2026, 12, 5}) == L"sábado, 5 dic");
  CHECK(clockDate({2027, 1, 31}) == L"domingo, 31 ene");
}

TEST(reloj_angulos_de_las_agujas) {
  const HandAngles a = handAngles(15, 30, 45);
  CHECK(a.hour == 105.f);    // 3:30 -> 3,5 * 30
  CHECK(a.minute == 184.5f);  // 30,75 * 6
  CHECK(a.second == 270.f);
  CHECK(handAngles(0, 0, 0).hour == 0.f && handAngles(12, 0, 0).hour == 0.f);
}

TEST(reloj_siguiente_tic) {
  // Un solo disparo al empezar el siguiente segundo o minuto (con un poco de margen).
  CHECK_EQ(msToNextTick(10, 250, true), 750 + kTickSlackMs);
  CHECK_EQ(msToNextTick(10, 250, false), 49750 + kTickSlackMs);
  CHECK_EQ(msToNextTick(59, 999, false), 1 + kTickSlackMs);
}

TEST(reloj_tamanos_por_estilo) {
  CHECK(isAnalog(ClockStyle::AnalogClassic) && !isAnalog(ClockStyle::DigitalCompact));
  CHECK_EQ(clockHeight(ClockStyle::AnalogNumbers, 150.f, true), 150.f);  // redondo
  CHECK(clockHeight(ClockStyle::DigitalLarge, 190.f, true) == 110.f);
  CHECK(clockHeight(ClockStyle::DigitalCompact, 170.f, true) > clockHeight(ClockStyle::DigitalCompact, 170.f, false));
  CHECK_EQ(clampClockWidth(ClockStyle::AnalogClassic, 10.f), kClockMinAnalog);
  CHECK_EQ(clampClockWidth(ClockStyle::DigitalLarge, 9999.f), kClockMaxW);
  CHECK_EQ(defaultClockWidth(ClockStyle::DigitalLarge), 190.f);
}

TEST(ajustes_del_reloj_se_guardan) {
  AppState s;
  CHECK(!s.settings.clock.visible && s.settings.clock.style == 2 && s.settings.clock.h24);
  ClockSettings& c = s.settings.clock;
  c.visible = true;
  c.style = 5;
  c.h24 = false;
  c.seconds = true;
  c.date = false;
  c.color = kClockGray;
  c.transparency = 30;
  c.placed = true;
  c.place = {L"MON", 40, 60, 150, 150};
  const auto back = deserialize(serialize(s));
  CHECK(back.has_value());
  if (!back) return;
  const ClockSettings& b = back->settings.clock;
  CHECK(b.visible && b.style == 5 && !b.h24 && b.seconds && !b.date && b.color == kClockGray);
  CHECK(b.transparency == 30 && b.placed && b.place.monitorId == L"MON" && b.place.x == 40 && b.place.w == 150);
  // Valores imposibles: se corrigen al cargar.
  const auto bad = deserialize(
      "{\"version\":1,\"settings\":{\"clock\":{\"style\":9,\"transparency\":200,\"color\":\"#123456\"}},\"books\":[]}");
  CHECK(bad && bad->settings.clock.style == 2 && bad->settings.clock.transparency == 100);  // hasta el 100 %
  CHECK(bad && bad->settings.clock.color == ClockSettings{}.color);
}
