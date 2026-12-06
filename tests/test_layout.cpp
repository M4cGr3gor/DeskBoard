#include "testlib.h"
#include "model/Model.h"
#include "ui/NoteLayout.h"
#include "ui/Theme.h"

namespace {
struct Pt { float x, y; };
Pt mid(const RectF& r) { return {(r.l + r.r) / 2, (r.t + r.b) / 2}; }
Hit hitAt(const NoteLayout& L, const RectF& r) {
  auto p = mid(r);
  return hitTest(L, p.x, p.y);
}
}  // namespace

TEST(nota_suelta_sin_pestanas_ni_hojas_detras) {
  auto L = computeLayout(200, 180, 1, false, false);
  CHECK(L.tabs.empty() && L.underSheets.empty());
  CHECK_EQ(L.sheet.r, 200.f);
  auto s = windowSizeDip(200, 180, 1);
  CHECK_EQ(s.width, 200.f);
  CHECK_EQ(s.height, 180.f);
}

TEST(libreta_con_pestanas_que_sobresalen) {
  // Dibujo del usuario (docs/referencia-pestanas.png): hoja de detrás desplazada y pestañas por fuera.
  auto L = computeLayout(200, 180, 3, false, false);
  CHECK_EQ(L.tabs.size(), 3u);
  CHECK_EQ(L.underSheets.size(), 1u);
  CHECK_EQ(L.underSheets[0].l, kBackOffset);
  CHECK_EQ(L.underSheets[0].b, 180.f + kBackOffset);
  // La ventana de la nota sigue midiendo lo mismo que la hoja (el desenfoque cubre la ventana entera).
  auto s = windowSizeDip(200, 180, 3);
  CHECK_EQ(s.width, 200.f);
  CHECK_EQ(s.height, 180.f);
  CHECK_EQ(L.body.r, 200.f - 12.f);  // el texto ya no deja hueco para pestañas
  const float end = 200.f + kBackOffset + kTabOut;
  for (size_t i = 0; i < L.tabs.size(); ++i) {
    const RectF& t = L.tabs[i];
    CHECK_EQ(t.r, end);  // todas acaban a la misma altura, por fuera
    if (i == 0) CHECK(t.l < 200.f);                 // la de la hoja visible (actual = 0) sale de su borde
    else CHECK(t.l < 200.f + kBackOffset && t.l > 200.f);  // las demás, solapadas con el borde de la hoja de detrás
    if (i > 0) CHECK(t.t >= L.tabs[i - 1].b);       // no se solapan en altura
    CHECK(t.b <= 180.f);
  }
  CHECK(L.seam.t >= L.tabs[0].t && L.seam.b <= L.tabs[0].b && L.seam.r == 200.f);  // unión sin borde
}

TEST(pestana_actual_sale_de_la_hoja_visible) {
  auto L = computeLayout(200, 180, 3, false, false, 2);
  CHECK(L.tabs[2].l < 200.f);
  CHECK(L.tabs[0].l < 200.f + kBackOffset && L.tabs[0].l > 200.f);
  CHECK(L.seam.t >= L.tabs[2].t && L.seam.b <= L.tabs[2].b);
}

TEST(orden_cabecera_izquierda_a_derecha) {
  auto L = computeLayout(200, 180, 2, false, false);
  CHECK(L.colorDot.r <= L.title.l && L.title.r <= L.counter.l && L.counter.r <= L.typeBtn.l &&
        L.typeBtn.r <= L.trashBtn.l && L.trashBtn.r <= L.closeBtn.l);
}

TEST(hit_test_botones_y_arrastre) {
  auto L = computeLayout(200, 180, 1, false, false);
  CHECK(hitAt(L, L.closeBtn).kind == HitKind::Close);
  CHECK(hitAt(L, L.trashBtn).kind == HitKind::Trash);
  CHECK(hitAt(L, L.typeBtn).kind == HitKind::TypeBtn);
  CHECK(hitAt(L, L.colorDot).kind == HitKind::ColorDot);
  CHECK(hitAt(L, L.resize).kind == HitKind::Resize);
  CHECK(hitAt(L, L.body).kind == HitKind::Body);
  CHECK(hitAt(L, L.title).kind == HitKind::Title);
  CHECK(hitTest(L, L.title.r + 1, 15).kind == HitKind::Drag);
}

TEST(paleta_abierta_tiene_seis_muestras) {
  auto L = computeLayout(200, 180, 1, true, false);
  CHECK_EQ(L.swatches.size(), kWidgetColors.size());
  auto h = hitAt(L, L.swatches[4]);
  CHECK(h.kind == HitKind::Swatch && h.index == 4);
  CHECK(L.body.t >= L.swatches[0].b);
}

TEST(confirmacion_tiene_prioridad) {
  auto L = computeLayout(200, 180, 1, false, true);
  CHECK(hitAt(L, L.confirmYes).kind == HitKind::ConfirmYes);
  CHECK(hitAt(L, L.confirmNo).kind == HitKind::ConfirmNo);
}

TEST(pestana_devuelve_su_indice) {
  auto L = computeLayout(200, 180, 3, false, false);
  auto h = hitAt(L, L.tabs[2]);
  CHECK(h.kind == HitKind::Tab && h.index == 2);
}

TEST(muchas_pestanas_caben_en_la_hoja) {
  auto L = computeLayout(200, 180, 12, false, false);
  CHECK_EQ(L.tabs.size(), 12u);
  CHECK(L.tabs.back().b <= 180.f);
}

TEST(desplazamiento_para_ver_el_cursor) {
  CHECK_EQ(scrollToShow(0, 50, 100, 300), 0.f);     // ya se ve
  CHECK_EQ(scrollToShow(0, 150, 100, 300), 52.f);   // pasa del borde derecho: se mueve lo justo (+2 del cursor)
  CHECK_EQ(scrollToShow(80, 30, 100, 300), 30.f);   // a la izquierda de lo visible
  CHECK_EQ(scrollToShow(250, 110, 100, 120), 22.f); // el texto encogió: nunca más allá de su final
  CHECK_EQ(scrollToShow(40, 10, 100, 60), 0.f);     // texto más corto que el campo: sin desplazamiento
}
