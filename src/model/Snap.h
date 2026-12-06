#pragma once
// Alinear al arrastrar: el borde de lo que se mueve salta al borde igual (arriba con arriba, izquierda con
// izquierda...) de otra nota, libreta, del calendario o de un widget si está a menos de un margen, y su centro al
// centro de la pantalla. No pega unos a otros.
#include <vector>

struct SnapRect {
  int l = 0, t = 0, r = 0, b = 0;  // px de pantalla
};

struct SnapOffset {
  int dx = 0, dy = 0;
};

// Desplazamiento que alinea `moving` con el borde igual más cercano de `others` (a `threshold` px o menos) o, con
// `screen` (el monitor entero), su centro con el centro de la pantalla. Horizontal y vertical se deciden por
// separado y gana lo más cercano; 0 si nada queda cerca.
SnapOffset snapEdges(const SnapRect& moving, const std::vector<SnapRect>& others, int threshold,
                     const SnapRect* screen = nullptr);
