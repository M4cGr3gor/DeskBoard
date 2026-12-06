#include "model/Snap.h"

#include <cstdlib>

namespace {

// Mejor ajuste de un eje: el borde de `others` más cercano a uno de los dos de `moving` (mismo lado).
// Con `screen`, también el centro de lo que se mueve con el centro de la pantalla.
int bestDelta(int lo, int hi, const std::vector<SnapRect>& others, bool vertical, int threshold,
              const SnapRect* screen) {
  int best = 0, bestDist = threshold + 1;
  auto consider = [&](int d) {
    if (std::abs(d) < bestDist) {
      bestDist = std::abs(d);
      best = d;
    }
  };
  for (const SnapRect& o : others)
    for (const int d : {(vertical ? o.t : o.l) - lo, (vertical ? o.b : o.r) - hi}) consider(d);
  if (screen) consider(((vertical ? screen->t + screen->b : screen->l + screen->r) - (lo + hi)) / 2);
  return best;
}

}  // namespace

SnapOffset snapEdges(const SnapRect& moving, const std::vector<SnapRect>& others, int threshold,
                     const SnapRect* screen) {
  return {bestDelta(moving.l, moving.r, others, false, threshold, screen),
          bestDelta(moving.t, moving.b, others, true, threshold, screen)};
}
