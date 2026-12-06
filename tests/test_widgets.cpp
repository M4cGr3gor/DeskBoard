#include <algorithm>

#include "model/Serialize.h"
#include "model/Widgets.h"
#include "testlib.h"

TEST(fecha_textos) {
  const DateTexts t = dateTexts({2026, 12, 5}, 22, 23, true);
  CHECK(t.weekday == L"SÁBADO");
  CHECK(t.date == L"5 DICIEMBRE, 2026.");
  CHECK(t.month == L"DICIEMBRE 2026");
  CHECK(t.time == L"22:23");
  CHECK(dateTexts({2026, 12, 5}, 22, 23, false).time == L"10:23 p. m.");
  CHECK(dateTexts({2026, 12, 7}, 9, 5, true).weekday == L"LUNES");
}

TEST(fecha_tamanos) {
  CHECK(dateHeight(DateStyle::Spaced, 520.f, true) > dateHeight(DateStyle::Spaced, 520.f, false));
  CHECK(dateHeight(DateStyle::Line, 520.f, true) < dateHeight(DateStyle::BigDay, 520.f, true));
  CHECK_EQ(clampWidgetWidth(10.f, 200.f, 900.f), 200.f);
}

TEST(monitor_cpu_y_disco) {
  // 4 s de tiempo total (núcleo + usuario incluye el inactivo), 1 s inactivo -> 75 %
  CHECK_EQ(busyPercent(1'000'0000, 4'000'0000), 75);
  CHECK_EQ(busyPercent(0, 0), 0);                 // sin datos
  CHECK_EQ(busyPercent(5, 4), 0);                 // inactivo mayor que el total (relojes desfasados): 0
  CHECK_EQ(busyPercent(992, 1000), 1);            // 0,8 % se redondea a 1 (truncado daba 0 casi siempre)
}

TEST(monitor_formatos) {
  CHECK(formatGb(41'661'041'664ull) == L"38,8 GB");
  CHECK(formatGb(500'000'000ull) == L"0,5 GB");
  CHECK(formatRate(0) == L"0 Kb/s");
  CHECK(formatRate(600) == L"0,6 Kb/s");
  CHECK(formatRate(1'500'000) == L"1,5 Mb/s");
  CHECK(formatRate(120'000'000) == L"120 Mb/s");
}

TEST(monitor_historial) {
  History h;
  CHECK(h.size() == 0);
  for (int i = 0; i < kHistory + 5; ++i) h.push(static_cast<float>(i));
  CHECK_EQ(h.size(), static_cast<size_t>(kHistory));
  CHECK(h.at(0) == 5.f && h.at(kHistory - 1) == static_cast<float>(kHistory + 4));  // del más viejo al más nuevo
  CHECK(h.last() == static_cast<float>(kHistory + 4));
}

TEST(proximos_eventos) {
  EventStore s;
  auto add = [&](Date d, int t, const wchar_t* title, bool cancelled = false) {
    Event e;
    e.date = d;
    e.time = t;
    e.title = title;
    e.cancelled = cancelled;
    return addEvent(s, e);
  };
  add({2026, 12, 5}, 8 * 60, L"Ya pasó");
  add({2026, 12, 5}, -1, L"Todo el día");
  add({2026, 12, 5}, 20 * 60, L"Esta noche");
  add({2026, 12, 6}, 9 * 60, L"Cancelado", true);
  add({2026, 12, 9}, 8 * 60, L"Natación");
  const auto n = nextEvents(s, {2026, 12, 5}, 12 * 60, 3);
  CHECK(n.size() == 3);
  if (n.size() != 3) return;
  CHECK(n[0]->title == L"Todo el día" && n[1]->title == L"Esta noche" && n[2]->title == L"Natación");
  CHECK(relativeDay({2026, 12, 5}, {2026, 12, 5}) == L"hoy");
  CHECK(relativeDay({2026, 12, 6}, {2026, 12, 5}) == L"mañana");
  CHECK(relativeDay({2026, 12, 9}, {2026, 12, 5}) == L"en 4 días");
  CHECK(nextEvents(EventStore{}, {2026, 12, 5}, 0, 1).empty());
  // Próximo cambio: a la hora del siguiente evento de hoy, o a medianoche.
  CHECK_EQ(minutesToNextChange(s, {2026, 12, 5}, 12 * 60), 8 * 60);  // las 20:00
  CHECK_EQ(minutesToNextChange(s, {2026, 12, 5}, 21 * 60), 3 * 60);  // medianoche
}

TEST(pulso_del_evento_de_hoy) {
  CHECK(pulseLevel(0) == 0.f);                                        // empieza apagado
  CHECK(pulseLevel(kPulseOnMs / 2) > 0.99f);                          // brillo máximo a mitad del destello
  CHECK(pulseLevel(kPulseOnMs) == 0.f && pulseLevel(2500) == 0.f);    // quieto el resto del ciclo
  CHECK(pulseLevel(kPulseCycleMs + kPulseOnMs / 2) > 0.99f);          // se repite
  CHECK_EQ(msToNextPulseFrame(0), kPulseFrameMs);                     // durante el destello: fotogramas
  CHECK_EQ(msToNextPulseFrame(kPulseOnMs - 20), 20);                  // el último cae justo al apagarse
  CHECK_EQ(msToNextPulseFrame(kPulseOnMs), kPulseCycleMs - kPulseOnMs);  // quieto: espera al siguiente
  CHECK_EQ(msToNextPulseFrame(2 * kPulseCycleMs - 100), 100);
}

TEST(fuentes_disponibles) {
  CHECK(kFontChoices.size() >= 6);
  CHECK(fontIndex(L"Bahnschrift Light") >= 0 && fontIndex(L"No existe") == -1);
}

TEST(ajustes_de_widgets_se_guardan) {
  AppState s;
  CHECK(!s.settings.date.visible && !s.settings.monitor.visible && !s.settings.nextEvent.visible);
  CHECK(s.settings.monitor.interval == 5 && !s.settings.monitor.volume);
  s.settings.date = {true, 1, false, L"Anurati", 0xED93B1, {L"M", 10, 20, 400, 0}, true};
  s.settings.monitor.visible = true;
  s.settings.monitor.style = 3;
  s.settings.monitor.interval = 5;
  s.settings.monitor.volume = true;
  s.settings.monitor.background = false;
  s.settings.nextEvent.visible = true;
  s.settings.nextEvent.count = 3;
  s.settings.nextEvent.color = 0xD4537E;
  s.settings.calendar.color = 0x2C2C2A;  // ya no solo los 6 de antes
  s.settings.clock.font = L"Segoe UI Light";
  const auto b = deserialize(serialize(s));
  CHECK(b.has_value());
  if (!b) return;
  CHECK(b->settings.date.visible && b->settings.date.style == 1 && !b->settings.date.time);
  CHECK(b->settings.date.font == L"Anurati" && b->settings.date.color == 0xED93B1 && b->settings.date.place.w == 400);
  CHECK(b->settings.monitor.style == 3 && b->settings.monitor.interval == 5 && b->settings.monitor.volume);
  CHECK(!b->settings.monitor.background);
  CHECK(b->settings.nextEvent.visible && b->settings.nextEvent.count == 3);
  CHECK(b->settings.nextEvent.color == 0xD4537E && b->settings.calendar.color == 0x2C2C2A);
  CHECK(b->settings.clock.font == L"Segoe UI Light");
  const auto bad = deserialize(
      "{\"version\":1,\"settings\":{\"monitor\":{\"interval\":7,\"style\":9},\"nextEvent\":{\"count\":8}},\"books\":[]}");
  CHECK(bad && bad->settings.monitor.interval == 5 && bad->settings.monitor.style == 0 && bad->settings.nextEvent.count == 1);
  // Unidades del monitor: letras válidas, sin repetir y en orden; por defecto C
  CHECK(normalizeDrives(L"dc?Dz1") == L"CDZ" && normalizeDrives(L"") == L"");
  CHECK(bad->settings.monitor.drives == L"C");
  s.settings.monitor.drives = L"CE";
  const auto withDrives = deserialize(serialize(s));
  CHECK(withDrives && withDrives->settings.monitor.drives == L"CE");
  CHECK(monitorHeight(MonitorStyle::Full, 260.f, 2) > monitorHeight(MonitorStyle::Full, 260.f, 1));
  CHECK(monitorHeight(MonitorStyle::Bars, 230.f, 0) < monitorHeight(MonitorStyle::Bars, 230.f, 1));
  // Sin color propio guardado (datos de antes), el próximo evento toma el del calendario
  const auto old = deserialize("{\"version\":1,\"settings\":{\"calendar\":{\"color\":\"#5DCAA5\"},\"nextEvent\":{}},\"books\":[]}");
  CHECK(old && old->settings.nextEvent.color == 0x5DCAA5);
}

TEST(colores_y_opciones_nuevas_de_los_widgets) {
  CHECK_EQ(kWidgetColors.size(), 16u);
  CHECK(std::find(kWidgetColors.begin(), kWidgetColors.end(), 0xFFFFFFu) != kWidgetColors.end());
  AppState s;
  CHECK(s.settings.clock.background);  // con fondo, como hasta ahora
  s.settings.clock.background = false;
  s.settings.clock.color = 0x2C2C2A;  // uno de los colores nuevos
  s.settings.monitor.color = 0xE24B4A;
  s.settings.monitor.transparency = 100;
  s.settings.customFonts = {L"Anurati", L"Mi fuente"};
  const auto b = deserialize(serialize(s));
  CHECK(b.has_value());
  if (!b) return;
  CHECK(!b->settings.clock.background && b->settings.clock.color == 0x2C2C2A);
  CHECK(b->settings.monitor.color == 0xE24B4A && b->settings.monitor.transparency == 100);
  CHECK(b->settings.customFonts.size() == 2 && b->settings.customFonts[1] == L"Mi fuente");
}

TEST(catalogo_de_fuentes) {
  int catalog = 0;
  for (const FontChoice& f : kFontChoices)
    if (f.url) {
      ++catalog;
      CHECK(std::wstring_view(f.url).starts_with(L"https://raw.githubusercontent.com/google/fonts/main/"));
    }
  CHECK(catalog >= 12);
  CHECK(fontIndex(L"Orbitron") >= 0 && kFontChoices[static_cast<size_t>(fontIndex(L"Orbitron"))].url);
  CHECK(!kFontChoices[static_cast<size_t>(fontIndex(L"Segoe UI"))].url);  // las de Windows no se descargan
  // Anurati: sin descarga automática, con la web del autor
  const FontChoice& a = kFontChoices[static_cast<size_t>(fontIndex(L"Anurati"))];
  CHECK(!a.url && a.page && std::wstring_view(a.page).starts_with(L"https://"));
}
