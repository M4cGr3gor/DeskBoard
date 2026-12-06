#include "platform/Monitors.h"
#include "testlib.h"

namespace {

// A principal 1920x1040 a 96 ppp; B 2560x1400 a 144 ppp a la derecha; C a la izquierda (x negativa).
std::vector<MonitorInfo> fakeMonitors() {
  return {
      {L"A", RECT{0, 0, 1920, 1040}, 96, true},
      {L"B", RECT{1920, 0, 1920 + 2560, 1400}, 144, false},
      {L"C", RECT{-1920, 0, 0, 1040}, 96, false},
  };
}

}  // namespace

TEST(coloca_en_su_monitor_con_dpi) {
  auto mons = fakeMonitors();
  Placement p{L"B", 100, 50, 200, 180};
  auto r = resolvePlacement(p, mons);
  CHECK_EQ(r.monitorIndex, 1u);
  CHECK(!r.fallback);
  CHECK_EQ(r.rect.left, 1920 + 150);
  CHECK_EQ(r.rect.right - r.rect.left, 300);
}

TEST(monitor_ausente_va_al_principal_sin_olvidar) {
  auto mons = fakeMonitors();
  Placement p{L"Z", 100, 50, 200, 180};
  auto r = resolvePlacement(p, mons);
  CHECK(r.fallback);
  CHECK_EQ(r.monitorIndex, 0u);
  CHECK(p.monitorId == L"Z");
}

TEST(fuera_de_pantalla_se_recoloca_entera) {
  auto mons = fakeMonitors();
  Placement p{L"A", 1850, 1000, 200, 180};
  auto r = resolvePlacement(p, mons);
  CHECK(r.rect.right <= 1920 && r.rect.bottom <= 1040 && r.rect.left >= 0 && r.rect.top >= 0);
  CHECK_EQ(r.rect.right - r.rect.left, 200);
}

TEST(libreta_en_el_borde_deja_pestanas_dentro) {
  auto mons = fakeMonitors();
  Placement p{L"A", 1850, 1000, 200, 180};
  auto r = resolvePlacement(p, mons, 12, 10);  // pestañas (12 DIP) y hojas de detrás (10 DIP)
  CHECK(r.rect.right + 12 <= 1920);
  CHECK(r.rect.bottom + 10 <= 1040);
  CHECK_EQ(r.rect.right - r.rect.left, 200);
}

TEST(mas_grande_que_pantalla_se_reduce) {
  auto mons = fakeMonitors();
  Placement p{L"A", 0, 0, 5000, 5000};
  auto r = resolvePlacement(p, mons);
  CHECK_EQ(r.rect.right - r.rect.left, 1920);
  CHECK_EQ(r.rect.bottom - r.rect.top, 1040);
}

TEST(monitor_con_x_negativa) {
  auto mons = fakeMonitors();
  Placement p{L"C", 10, 10, 200, 180};
  auto r = resolvePlacement(p, mons);
  CHECK(r.rect.left < 0);
}

TEST(rect_a_placement_ida_y_vuelta) {
  auto mons = fakeMonitors();
  Placement p{L"B", 100, 50, 200, 180};
  auto r = resolvePlacement(p, mons);
  auto q = placementFromRect(r.rect, mons);
  CHECK(q.monitorId == L"B" && q.x == 100 && q.y == 50 && q.w == 200 && q.h == 180);
}

TEST(enumera_monitores_reales) {
  auto mons = enumerateMonitors();
  CHECK(!mons.empty());
  int primaries = 0;
  for (auto& m : mons) {
    primaries += m.primary ? 1 : 0;
    CHECK(!m.id.empty());
    CHECK(m.dpi >= 96);
  }
  CHECK_EQ(primaries, 1);
}
