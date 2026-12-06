#include <cmath>
#include "model/Model.h"
#include "testlib.h"

TEST(convierte_texto_a_lista) {
  Page p;
  p.text = L"Leche\n  \nPan";
  convertToTodo(p);
  CHECK(p.type == PageType::Todo);
  CHECK_EQ(p.items.size(), 2u);
  CHECK(p.items[1].text == L"Pan" && !p.items[1].done);
  CHECK(p.text.empty());
}

TEST(convierte_lista_a_texto_y_pierde_marcas) {
  Page p;
  p.type = PageType::Todo;
  p.items = {{L"A", true}, {L"B", false}};
  convertToText(p);
  CHECK(p.text == L"A\nB");
  CHECK(p.items.empty());
  CHECK(p.type == PageType::Text);
}

TEST(nueva_libreta_alterna_color) {
  AppState s;
  auto a = createBook(s, {});
  auto b = createBook(s, {});
  CHECK_EQ(findBook(s, a)->pages[0].color, kPalette[0]);
  CHECK_EQ(findBook(s, b)->pages[0].color, kPalette[1]);
  CHECK(findBook(s, a)->pages[0].title == L"Nueva nota");
}

TEST(agrupar_anade_al_final_y_muestra_la_anadida) {
  AppState s;
  auto t = createBook(s, {});
  auto src = createBook(s, {});
  findBook(s, src)->pages.push_back(Page{});
  findBook(s, src)->pages[0].title = L"S1";
  findBook(s, src)->pages[1].title = L"S2";
  mergeInto(s, t, src);
  CHECK_EQ(s.books.size(), 1u);
  Book* tb = findBook(s, t);
  CHECK_EQ(tb->pages.size(), 3u);
  CHECK_EQ(tb->current, 1u);
  CHECK(tb->pages[1].title == L"S1" && tb->pages[2].title == L"S2");
  CHECK(findBook(s, src) == nullptr);
}

TEST(agrupar_sobre_si_misma_no_hace_nada) {
  AppState s;
  auto a = createBook(s, {});
  mergeInto(s, a, a);
  CHECK_EQ(s.books.size(), 1u);
  CHECK_EQ(findBook(s, a)->pages.size(), 1u);
}

TEST(separar_penultima_hoja_deja_nota_normal) {
  AppState s;
  auto a = createBook(s, {});
  Book* b = findBook(s, a);
  b->pages[0].title = L"P0";
  b->pages.push_back(Page{});
  b->pages[1].title = L"P1";
  b->current = 1;
  auto n = detachPage(s, a, 0, Placement{L"M", 5, 6, 200, 180});
  CHECK_EQ(s.books.size(), 2u);
  CHECK_EQ(findBook(s, a)->pages.size(), 1u);
  CHECK_EQ(findBook(s, a)->current, 0u);
  CHECK(findBook(s, a)->pages[0].title == L"P1");
  CHECK(findBook(s, n)->pages[0].title == L"P0");
  CHECK(findBook(s, n)->place.monitorId == L"M" && findBook(s, n)->place.x == 5);
}

TEST(borrar_hoja_de_libreta_y_ultima_hoja) {
  AppState s;
  auto a = createBook(s, {});
  findBook(s, a)->pages.push_back(Page{});
  CHECK(!deleteCurrentPage(s, a));
  CHECK_EQ(findBook(s, a)->pages.size(), 1u);
  CHECK(deleteCurrentPage(s, a));
  CHECK(findBook(s, a) == nullptr);
}

TEST(insertar_tarea_despues) {
  Page p;
  p.type = PageType::Todo;
  p.items = {{L"A", false}, {L"B", false}};
  const size_t i = insertItemAfter(p, 0, L"N");
  CHECK_EQ(i, 1u);
  CHECK_EQ(p.items.size(), 3u);
  CHECK(p.items[1].text == L"N" && p.items[2].text == L"B");
}

TEST(quitar_tarea) {
  Page p;
  p.items = {{L"A", false}, {L"B", true}};
  removeItem(p, 0);
  CHECK_EQ(p.items.size(), 1u);
  CHECK(p.items[0].text == L"B");
  removeItem(p, 5);
  CHECK_EQ(p.items.size(), 1u);
}

TEST(marcar_y_desmarcar) {
  Page p;
  p.items = {{L"A", false}};
  toggleItem(p, 0);
  CHECK(p.items[0].done);
  toggleItem(p, 0);
  CHECK(!p.items[0].done);
}

TEST(anadir_tarea_vacia_se_ignora) {
  Page p;
  CHECK_EQ(addItem(p, L"   "), SIZE_MAX);
  CHECK(p.items.empty());
  CHECK_EQ(addItem(p, L"Pan"), 0u);
  CHECK(p.items[0].text == L"Pan" && !p.items[0].done);
}

TEST(titulo_propio_cuenta_como_contenido) {
  Page p;
  CHECK(!pageHasContent(p));  // título por defecto y sin texto
  p.title = L"Cumpleaños de Ana";
  CHECK(pageHasContent(p));
  p.title = L"   ";
  CHECK(!pageHasContent(p));
}

TEST(tamano_minimo) {
  Placement p;
  p.w = 10;
  p.h = 5;
  clampSize(p);
  CHECK_EQ(p.w, 150);
  CHECK_EQ(p.h, 110);
}

TEST(total_de_notas_cuenta_todas_las_hojas) {
  AppState s;
  CHECK_EQ(totalNotes(s), 0u);
  createBook(s, Placement{});
  const uint64_t b = createBook(s, Placement{});
  findBook(s, b)->pages.push_back(Page{});
  findBook(s, b)->pages.push_back(Page{});
  findBook(s, b)->open = false;  // también las cerradas: existen aunque no se vean
  CHECK_EQ(totalNotes(s), 4u);
}

namespace {
// Luminancia relativa y contraste según WCAG 2.
double channel(uint32_t c) {
  const double v = c / 255.0;
  return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
}
double luminance(uint32_t rgb) {
  return 0.2126 * channel((rgb >> 16) & 255) + 0.7152 * channel((rgb >> 8) & 255) + 0.0722 * channel(rgb & 255);
}
}  // namespace

TEST(tono_oscuro_se_lee_sobre_blanco) {
  // El número del día de hoy va sobre un recuadro blanco: con cualquier color de la paleta debe leerse (AA, 4,5:1).
  for (uint32_t c : kPalette) {
    const double contrast = (1.0 + 0.05) / (luminance(darkShade(c)) + 0.05);
    CHECK(contrast >= 4.5);
  }
  CHECK(darkShade(0x85B7EB) != 0x85B7EB);
}

TEST(marca_de_eventos_se_distingue_del_calendario) {
  // Barrita bajo el número de los días con eventos: amarilla, salvo en los calendarios amarillo o coral (blanca).
  CHECK_EQ(eventMarkColor(0x85B7EB), 0xFFD166u);
  CHECK_EQ(eventMarkColor(0xAFA9EC), 0xFFD166u);
  CHECK_EQ(eventMarkColor(0xFAC775), 0xFFFFFFu);
  CHECK_EQ(eventMarkColor(0xF0997B), 0xFFFFFFu);
}
