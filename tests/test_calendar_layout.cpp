#include "ui/CalendarLayout.h"
#include "testlib.h"

namespace {
CalHitResult hitCenter(const CalendarLayout& L, const RectF& r) {
  return hitCalendar(L, (r.l + r.r) / 2, (r.t + r.b) / 2);
}
}  // namespace

TEST(calendario_mide_lo_fijado) {
  const auto L = computeCalendarLayout(kCalW, kCalH, false);
  CHECK_EQ(L.sheet.width(), 290.f);  // algo más ancho que al principio: aire junto a "Hoy"
  CHECK_EQ(L.sheet.height(), 266.f);
  CHECK(L.cells[41].b <= L.status.t);
  CHECK(L.status.b <= L.sheet.b);
  CHECK(L.cells[6].r <= L.sheet.r);
  CHECK(L.swatches.empty());
  CHECK(L.weekdays.t >= 30.f + 12.f);  // aire entre la cabecera y la fila L M X J V S D
  CHECK(L.colorDot.r + 8.f <= L.prev.l);  // el punto de color, separado del selector de meses
  CHECK(L.title.width() >= 120.f);        // cabe "Septiembre 2026", el mes más largo
}

TEST(calendario_hit_test) {
  const auto L = computeCalendarLayout(kCalW, kCalH, false);
  CHECK(hitCenter(L, L.cells[0]).kind == CalHit::Cell);
  CHECK_EQ(hitCenter(L, L.cells[0]).index, 0);
  CHECK_EQ(hitCenter(L, L.cells[41]).index, 41);
  CHECK_EQ(hitCenter(L, L.cells[9]).index, 9);
  CHECK(hitCenter(L, L.prev).kind == CalHit::Prev);
  CHECK(hitCenter(L, L.next).kind == CalHit::Next);
  CHECK(hitCenter(L, L.close).kind == CalHit::Close);
  CHECK(hitCenter(L, L.colorDot).kind == CalHit::ColorDot);
  CHECK(hitCalendar(L, (L.next.r + L.today.l) / 2, 15).kind == CalHit::Drag);  // hueco entre › y "Hoy"
  CHECK(hitCalendar(L, (L.weekdays.l + L.weekdays.r) / 2, 33).kind == CalHit::Drag);  // el aire nuevo también
  CHECK(hitCenter(L, L.title).kind == CalHit::Drag);                            // el título también sirve para arrastrar
  CHECK(hitCenter(L, L.status).kind == CalHit::None);
}

TEST(calendario_paleta_bajo_la_cabecera) {
  const auto L = computeCalendarLayout(kCalW, kCalH, true);
  CHECK_EQ(L.swatches.size(), kWidgetColors.size());
  CHECK(hitCenter(L, L.swatches[2]).kind == CalHit::Swatch);
  CHECK_EQ(hitCenter(L, L.swatches[2]).index, 2);
  CHECK(hitCenter(L, L.prev).kind == CalHit::Prev);  // la cabecera sigue a la vista
  CHECK(L.swatches[0].t >= L.close.b && L.palette.contains(L.swatches[15].l, L.swatches[15].t));
  CHECK(hitCalendar(L, L.palette.r - 2, L.palette.b - 2).kind == CalHit::None);  // entre colores: no elige día
  CHECK(hitCenter(L, L.close).kind == CalHit::Close);
}

TEST(fecha_de_celda) {
  CHECK(cellDate(2026, 10, 0) == (Date{2026, 9, 28}));
  CHECK(cellDate(2026, 10, 33) == (Date{2026, 10, 31}));
  CHECK(cellDate(2026, 10, 41) == (Date{2026, 11, 8}));
}

TEST(cadena_a_la_derecha) {
  const auto r = chainPanels({100, 100, 370, 360}, {250, 300}, {260, 330}, true, {0, 0, 1920, 1040}, 8);
  CHECK_EQ(r.day.left, 378);
  CHECK_EQ(r.day.top, 100);
  CHECK_EQ(r.day.right - r.day.left, 250);
  CHECK_EQ(r.event.left, r.day.right + 8);
  CHECK_EQ(r.event.bottom - r.event.top, 330);
}

TEST(cadena_a_la_izquierda_si_no_cabe) {
  const auto r = chainPanels({1600, 100, 1870, 360}, {250, 300}, {260, 330}, true, {0, 0, 1920, 1040}, 8);
  CHECK_EQ(r.day.right, 1592);
  CHECK_EQ(r.event.right, r.day.left - 8);
  // Sin panel de evento, el del día sí cabe a la derecha... si hay sitio: aquí no (1878 + 250 > 1920).
  const auto s = chainPanels({1400, 100, 1670, 360}, {240, 300}, {260, 330}, false, {0, 0, 1920, 1040}, 8);
  CHECK_EQ(s.day.left, 1678);
}

TEST(cadena_sube_si_no_cabe_abajo) {
  const auto r = chainPanels({1600, 780, 1870, 1040}, {250, 460}, {260, 330}, true, {0, 0, 1920, 1040}, 8);
  CHECK(r.day.bottom <= 1040 && r.day.top >= 0);
  CHECK_EQ(r.day.right, 1592);
  CHECK(r.event.bottom <= 1040);
  CHECK_EQ(r.event.right, r.day.left - 8);
  // Monitor con origen negativo (a la izquierda del principal).
  const auto n = chainPanels({-500, 900, -230, 1160}, {250, 460}, {0, 0}, false, {-1920, 0, 0, 1040}, 8);
  CHECK_EQ(n.day.right, -508);  // -230 + 8 + 250 > 0: no cabe a la derecha
  CHECK(n.day.bottom <= 1040);
}

TEST(altura_panel_dia) {
  CHECK_EQ(dayPanelHeight(50, 260), 120.f);
  CHECK_EQ(dayPanelHeight(300, 260), 300.f);
  CHECK_EQ(dayPanelHeight(900, 260), 460.f);
}

TEST(filas_del_panel_del_dia) {
  const auto r = layoutDayRows({{1, 40.f}, {2, 60.f}}, 250.f, 0);
  CHECK_EQ(r.size(), 2u);
  if (r.size() != 2) return;
  CHECK(r[1].top >= r[0].top + r[0].height);
  CHECK(r[0].height >= 40.f);
  CHECK(r[0].trash.r <= 250.f && r[0].edit.r <= r[0].trash.l);
  // Cancelar va entre el lápiz y la papelera, sin solaparse, y todo cabe en el hueco de los botones.
  CHECK(r[0].cancel.width() > 0 && r[0].edit.r <= r[0].cancel.l && r[0].cancel.r <= r[0].trash.l);
  CHECK(250.f - r[0].edit.l <= kDayRowButtons);
  CHECK(r[0].confirmYes.width() == 0);  // sin confirmación abierta
  const auto c = layoutDayRows({{1, 40.f}}, 250.f, 1);
  CHECK(c.size() == 1 && c[0].confirmYes.width() > 0 && c[0].confirmNo.l >= c[0].confirmYes.r);
  CHECK(c.size() == 1 && c[0].confirmNo.r <= 250.f);
}

TEST(layout_panel_evento) {
  const auto L = computeEventPanelLayout();
  CHECK_EQ(L.sheet.width(), 260.f);
  CHECK_EQ(L.sheet.height(), 330.f);
  CHECK(L.titleField.b <= L.hourField.t && L.hourField.b <= L.descField.t && L.descField.b <= L.checks[0].t);
  CHECK(L.checks[0].b <= L.checks[1].t && L.checks[1].b <= L.checks[2].t);
  CHECK(L.checks[2].b <= L.save.t && L.save.b <= L.sheet.b && L.cancel.r <= L.save.l);
  CHECK(L.titleError.t >= L.titleField.b && L.titleError.b <= L.hourField.t);
  // Horas y minutos en dos campos, en la misma fila, con los dos puntos en medio y el error a la derecha.
  CHECK(L.minuteField.t == L.hourField.t && L.minuteField.b == L.hourField.b);
  CHECK(L.colon.l >= L.hourField.r && L.minuteField.l >= L.colon.r);
  CHECK(L.hourError.l >= L.minuteField.r && L.hourError.r <= L.sheet.r);
  CHECK(L.close.r <= L.sheet.r && L.title.r <= L.close.l);
}

TEST(cadena_sin_sitio_a_ningun_lado_queda_en_pantalla) {
  // Pantalla estrecha (1366 px al 125 %): la cadena completa no cabe ni a la derecha ni a la izquierda.
  const RECT work{0, 0, 1093, 800};
  const auto r = chainPanels({400, 100, 670, 360}, {250, 300}, {260, 330}, true, work, 8);
  CHECK(r.day.left >= work.left && r.day.right <= work.right);
  CHECK(r.event.left >= work.left && r.event.right <= work.right);
  CHECK_EQ(r.day.right - r.day.left, 250);
  CHECK_EQ(r.event.right - r.event.left, 260);
  // Más sitio a la derecha (423) que a la izquierda (400): va a la derecha, con el panel del día pegado.
  CHECK_EQ(r.day.left, 678);
}

TEST(calendario_al_minimo_es_el_de_siempre) {
  const auto L = computeCalendarLayout(kCalW, kCalH, false);
  CHECK(L.cellW >= 35.f);  // las celdas, como mínimo las de siempre
  CHECK_EQ(L.cellH, 28.f);
  CHECK_EQ(L.textScale, 1.f);
  CHECK(hitCalendar(L, kCalW - 5.f, kCalH - 5.f).kind == CalHit::Resize);  // esquina de redimensionar
}

TEST(calendario_al_maximo_cabe_y_crece_con_medida) {
  const auto L = computeCalendarLayout(kCalMaxW, kCalMaxH, false);
  CHECK_EQ(L.sheet.width(), static_cast<float>(kCalMaxW));
  CHECK(L.cellW > 35.f && L.cellH > 28.f);
  CHECK(L.cells[41].r <= L.sheet.r && L.cells[41].b <= L.status.t && L.status.b <= L.sheet.b);
  CHECK(L.textScale > 1.f && L.textScale <= 1.5f);
  CHECK(!L.resize.contains((L.cells[41].l + L.cells[41].r) / 2, (L.cells[41].t + L.cells[41].b) / 2));
  CHECK_EQ(hitCalendar(L, (L.cells[41].l + L.cells[41].r) / 2, (L.cells[41].t + L.cells[41].b) / 2).index, 41);
  CHECK(hitCalendar(L, kCalMaxW - 5.f, kCalMaxH - 5.f).kind == CalHit::Resize);
  CHECK(L.close.r <= L.sheet.r && L.close.l > L.next.r);
}

TEST(tamano_del_calendario_se_limita) {
  Placement p{L"", 0, 0, 100, 5000};
  clampCalendarSize(p);
  CHECK_EQ(p.w, kCalW);
  CHECK_EQ(p.h, kCalMaxH);
}

TEST(calendario_boton_hoy_y_ver_todos) {
  for (const auto& L : {computeCalendarLayout(kCalW, kCalH, false), computeCalendarLayout(kCalMaxW, kCalMaxH, false)}) {
    CHECK(hitCenter(L, L.today).kind == CalHit::Today);
    CHECK(L.today.l >= L.next.r + 30 && L.today.r + 10 <= L.close.l);  // "Hoy" con aire a los dos lados
    CHECK(hitCenter(L, L.allEvents).kind == CalHit::AllEvents);
    CHECK(L.allEvents.r <= L.resize.l && L.allEvents.t >= L.status.t && L.allEvents.b <= L.status.b);
    CHECK(L.allEvents.width() >= 56.f);
  }
}
