#include "platform/Wallpaper.h"
#include "testlib.h"

namespace {

// Imagen de 4x2: mitad izquierda roja, mitad derecha azul (0xRRGGBB).
WallpaperImage halves() {
  WallpaperImage img;
  img.w = 4;
  img.h = 2;
  img.origW = 400;
  img.origH = 200;
  img.style = WallpaperImage::Style::Fill;
  for (int y = 0; y < 2; ++y)
    for (int x = 0; x < 4; ++x) img.px.push_back(x < 2 ? 0xFF0000u : 0x0000FFu);
  return img;
}

}  // namespace

TEST(fondo_color_medio_bajo_un_rectangulo) {
  auto img = halves();
  const RECT mon{0, 0, 400, 200};  // mismo aspecto que la imagen: "Rellenar" la cubre sin recortar
  CHECK_EQ(averageUnder(img, RECT{10, 10, 150, 190}, mon), 0xFF0000u);
  CHECK_EQ(averageUnder(img, RECT{250, 10, 390, 190}, mon), 0x0000FFu);
  const uint32_t mid = averageUnder(img, RECT{0, 0, 400, 200}, mon);
  CHECK(((mid >> 16) & 0xFF) > 100 && (mid & 0xFF) > 100);  // mezcla de los dos
}

TEST(fondo_rellenar_recorta_y_centra) {
  auto img = halves();
  // Monitor cuadrado de 200x200: la imagen 2:1 se escala a 400x200 y se centra (se ven del 25 % al 75 %).
  const RECT mon{1000, 0, 1200, 200};
  CHECK_EQ(averageUnder(img, RECT{1000, 0, 1090, 200}, mon), 0xFF0000u);
  CHECK_EQ(averageUnder(img, RECT{1110, 0, 1200, 200}, mon), 0x0000FFu);
}

TEST(fondo_de_color_solido) {
  WallpaperImage img;
  img.solid = 0x336699u;
  CHECK_EQ(averageUnder(img, RECT{0, 0, 50, 50}, RECT{0, 0, 100, 100}), 0x336699u);
}

TEST(cristal_equivalente_mezcla_tinte_y_fondo) {
  CHECK_EQ(glassColor(0xFF0000u, 0x0000FFu, 1.0f), 0xFF0000u);
  CHECK_EQ(glassColor(0xFF0000u, 0x0000FFu, 0.0f), 0x0000FFu);
  const uint32_t half = glassColor(0xFF0000u, 0x0000FFu, 0.5f);
  CHECK(((half >> 16) & 0xFF) >= 127 && ((half >> 16) & 0xFF) <= 128 && (half & 0xFF) >= 127);
}
