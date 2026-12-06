#include "model/Snap.h"

#include <cstdlib>

namespace {

// Mejor ajuste de un eje: el borde de `others` más cercano a uno de los dos de `moving` (mismo lado).
int bestDelta(int lo, int hi, const std::vector<SnapRect>& others, bool vertical, int threshold) {
  int best = 0, bestDist = threshold + 1;
  for (const SnapRect& o : others)
    for (const int d : {(vertical ? o.t : o.l) - lo, (vertical ? o.b : o.r) - hi})
      if (std::abs(d) < bestDist) {
        bestDist = std::abs(d);
        best = d;
      }
  return best;
}

}  // namespace

SnapOffset snapEdges(const SnapRect& moving, const std::vector<SnapRect>& others, int threshold) {
  return {bestDelta(moving.l, moving.r, others, false, threshold), bestDelta(moving.t, moving.b, others, true, threshold)};
}
