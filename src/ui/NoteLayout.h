#pragma once
// Layout y hit-test puros de una libreta, en DIPs relativos a la ventana. La hoja visible está en (0,0).
#include <cstddef>
#include <vector>

struct RectF {
  float l = 0, t = 0, r = 0, b = 0;
  bool contains(float x, float y) const { return x >= l && x < r && y >= t && y < b; }
  float width() const { return r - l; }
  float height() const { return b - t; }
};

struct SizeF {
  float width, height;
};

enum class HitKind { None, Drag, ColorDot, Title, TypeBtn, Trash, Close, Swatch, Body, Resize, Tab, ConfirmYes, ConfirmNo };

struct Hit {
  HitKind kind = HitKind::None;
  int index = -1;
};

struct NoteLayout {
  RectF sheet, colorDot, title, counter, typeBtn, trashBtn, closeBtn, body, resize, confirm, confirmYes, confirmNo;
  RectF seam;  // tramo del borde derecho donde la pestaña de la hoja visible se une a ella (sin línea)
  // Libreta: hoja de detrás y pestañas quedan FUERA de la hoja (x >= ancho); las dibuja la ventana de pestañas.
  std::vector<RectF> swatches, tabs, underSheets;
};

// La ventana de la nota mide lo mismo que la hoja: el desenfoque de Windows cubre la ventana entera.
SizeF windowSizeDip(float sheetW, float sheetH, size_t pageCount);
// Lo que sobresale una libreta por la derecha y por abajo (hoja de detrás y pestañas), en DIPs.
SizeF notebookOverhang();
NoteLayout computeLayout(float sheetW, float sheetH, size_t pageCount, bool paletteOpen, bool confirmOpen,
                         size_t current = 0);
// Orden: confirmación > botones > muestras > pestañas > esquina > título > cuerpo > resto de la cabecera (Drag).
Hit hitTest(const NoteLayout&, float x, float y);
// Paleta de los 16 colores (kWidgetColors) en filas desde (l, t), tantos por fila como quepan antes de r.
std::vector<RectF> swatchGrid(float l, float t, float r);
// Campo de una línea más corto que su texto: desplazamiento horizontal que deja el cursor (de 2 DIP) a la vista,
// moviéndose lo justo y sin pasar del final del texto. Sirve también al seleccionar arrastrando más allá del borde.
float scrollToShow(float scroll, float caretX, float viewW, float contentW);
