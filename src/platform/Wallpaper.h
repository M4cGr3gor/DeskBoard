#pragma once
// Fondo de pantalla: una copia reducida para saber de qué color es el escritorio detrás de una zona.
// Sirve para pintar las partes de una libreta que no llevan cristal (hoja de detrás, pestañas) con el color que
// tendría el cristal ahí: tinte de la hoja mezclado con el fondo, igual que la hoja visible.
#include <windows.h>

#include <cstdint>
#include <vector>

struct WallpaperImage {
  enum class Style { Fill, Fit, Stretch, Center, Tile, Span };
  int w = 0, h = 0;             // copia reducida
  int origW = 0, origH = 0;     // tamaño original (para colocarla como Windows)
  std::vector<uint32_t> px;     // 0xRRGGBB, fila a fila
  Style style = Style::Fill;
  uint32_t solid = 0x000000u;   // color de fondo (sin imagen, o bandas del modo Ajustar/Centrar)
};

// Color medio (0xRRGGBB) de lo que el fondo muestra bajo screenRect, en un monitor cuyo rectángulo completo es mon.
uint32_t averageUnder(const WallpaperImage&, const RECT& screenRect, const RECT& mon);
// Color que tendría el cristal: tinte de la hoja sobre el fondo desenfocado (alpha = intensidad del tinte).
uint32_t glassColor(uint32_t page, uint32_t background, float tint);

namespace Wallpaper {
void reload();                       // al arrancar y cuando cambia el fondo (WM_SETTINGCHANGE)
const WallpaperImage& current();
uint32_t generation();               // cambia con cada reload, para saber cuándo repintar
}  // namespace Wallpaper
