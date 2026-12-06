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

TEST(ajuste_alinear_al_arrastrar_se_guarda) {
  AppState s;
  CHECK(s.settings.snapAlign);  // activado de entrada
  s.settings.snapAlign = false;
  const auto back = deserialize(serialize(s));
  CHECK(back && !back->settings.snapAlign);
  const auto old = deserialize("{\"version\":1,\"settings\":{},\"books\":[]}");  // archivos de antes: activado
  CHECK(old && old->settings.snapAlign);
}
