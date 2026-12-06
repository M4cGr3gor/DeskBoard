#include "model/Serialize.h"
#include "model/Snap.h"
#include "testlib.h"

namespace {
const SnapRect kCalendar{100, 100, 390, 366};
}  // namespace

TEST(alinear_por_arriba) {
  const SnapOffset o = snapEdges({400, 106, 620, 306}, {kCalendar}, 10);
  CHECK_EQ(o.dy, -6);
  CHECK_EQ(o.dx, 0);  // los lados no están cerca de los del calendario
}

TEST(alinear_por_abajo) {
  const SnapOffset o = snapEdges({400, 170, 620, 360}, {kCalendar}, 10);
  CHECK_EQ(o.dy, 6);
}

TEST(alinear_por_los_lados) {
  CHECK_EQ(snapEdges({95, 400, 315, 600}, {kCalendar}, 10).dx, 5);    // izquierda con izquierda
  CHECK_EQ(snapEdges({180, 400, 398, 600}, {kCalendar}, 10).dx, -8);  // derecha con derecha
}

TEST(alinear_lejos_no_cambia_nada) {
  const SnapOffset o = snapEdges({400, 130, 620, 330}, {kCalendar}, 10);
  CHECK(o.dx == 0 && o.dy == 0);
  CHECK_EQ(snapEdges({400, 111, 620, 311}, {kCalendar}, 10).dy, 0);  // 11 px: fuera del margen
  CHECK_EQ(snapEdges({400, 110, 620, 310}, {kCalendar}, 10).dy, -10);  // 10 px: dentro
}

TEST(alinear_con_el_borde_mas_cercano_y_en_los_dos_ejes) {
  // Arriba con la nota (a 3 px) mejor que con el calendario (a 7 px); a la vez, izquierda con el calendario.
  const SnapOffset o = snapEdges({104, 107, 300, 300}, {kCalendar, {500, 110, 700, 320}}, 10);
  CHECK_EQ(o.dy, 3);
  CHECK_EQ(o.dx, -4);
}

TEST(alinear_al_centro_de_la_pantalla) {
  const SnapRect screen{0, 0, 1920, 1080};  // centro: 960, 540
  // Widget de 400 x 200 con su centro en (955, 546): salta a (960, 540) en los dos ejes.
  const SnapOffset o = snapEdges({755, 446, 1155, 646}, {}, 10, &screen);
  CHECK_EQ(o.dx, 5);
  CHECK_EQ(o.dy, -6);
  // Lejos del centro no cambia nada, y sin pantalla tampoco.
  const SnapOffset far = snapEdges({700, 300, 1100, 500}, {}, 10, &screen);
  CHECK(far.dx == 0 && far.dy == 0);
  CHECK_EQ(snapEdges({755, 446, 1155, 646}, {}, 10).dx, 0);
}

TEST(alinear_al_centro_en_pantallas_desplazadas) {
  const SnapRect left{-1920, 0, 0, 1080};  // monitor a la izquierda del principal: centro (-960, 540)
  const SnapOffset o = snapEdges({-1163, 438, -763, 638}, {}, 10, &left);
  CHECK_EQ(o.dx, 3);
  CHECK_EQ(o.dy, 2);
}

TEST(alinear_gana_lo_mas_cercano_entre_borde_y_centro) {
  const SnapRect screen{0, 0, 1920, 1080};
  // Centro horizontal a 8 px del de la pantalla; su borde izquierdo, a 2 px del de una nota: gana la nota.
  const SnapOffset o = snapEdges({752, 100, 1152, 300}, {{750, 400, 950, 600}}, 10, &screen);
  CHECK_EQ(o.dx, -2);
  // Al revés: el centro a 1 px gana al borde a 6 px.
  CHECK_EQ(snapEdges({761, 100, 1161, 300}, {{755, 400, 950, 600}}, 10, &screen).dx, -1);
}

TEST(ajuste_alinear_al_arrastrar_se_guarda) {
  AppState s;
  CHECK(s.settings.snapAlign);  // activado de entrada
  s.settings.snapAlign = false;
  const auto back = deserialize(serialize(s));
  CHECK(back && !back->settings.snapAlign);
  const auto old = deserialize("{\"version\":1,\"settings\":{},\"books\":[]}");  // archivos de antes: activado
  CHECK(old && old->settings.snapAlign);
}
