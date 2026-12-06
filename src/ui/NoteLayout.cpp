#include "ui/NoteLayout.h"

#include <algorithm>

#include "model/Model.h"
#include "ui/Theme.h"

SizeF windowSizeDip(float sheetW, float sheetH, size_t pageCount) {
  (void)pageCount;  // lo que sobresale una libreta lo dibuja su ventana de pestañas, sin cristal
  return {sheetW, sheetH};
}

SizeF notebookOverhang() { return {kBackOffset + kTabOut, kBackOffset}; }

std::vector<RectF> swatchGrid(float l, float t, float r) {
  constexpr float gap = 6.f, step = kSwatch + gap;
  const size_t perRow = std::max<size_t>(1, static_cast<size_t>((r - l + gap) / step));
  std::vector<RectF> out;
  for (size_t i = 0; i < kWidgetColors.size(); ++i) {
    const float x = l + static_cast<float>(i % perRow) * step, y = t + static_cast<float>(i / perRow) * step;
    out.push_back({x, y, x + kSwatch, y + kSwatch});
  }
  return out;
}

NoteLayout computeLayout(float W, float H, size_t pageCount, bool paletteOpen, bool confirmOpen, size_t current) {
  NoteLayout L;
  L.sheet = {0, 0, W, H};

  const float bt = (kHeaderH - kButton) / 2;  // botones centrados en la cabecera
  L.closeBtn = {W - 6 - kButton, bt, W - 6, bt + kButton};
  L.trashBtn = {L.closeBtn.l - 2 - kButton, bt, L.closeBtn.l - 2, bt + kButton};
  L.typeBtn = {L.trashBtn.l - 2 - kButton, bt, L.trashBtn.l - 2, bt + kButton};
  const float counterW = pageCount > 1 ? 28.f : 0.f;
  L.counter = {L.typeBtn.l - 2 - counterW, bt, L.typeBtn.l - 2, bt + kButton};
  L.colorDot = {kPad, bt, kPad + 16, bt + kButton};
  L.title = {L.colorDot.r + 4, bt, std::max(L.colorDot.r + 4, L.counter.l - 4), bt + kButton};

  float top = kHeaderH;
  if (paletteOpen) {  // los 16 colores, en las filas que hagan falta según el ancho
    L.swatches = swatchGrid(kPad + kLeftBorder, top, W - kPad);
    top = L.swatches.back().b + 6;
  }
  if (confirmOpen) {
    L.confirm = {kPad + kLeftBorder, top, W - kPad, top + 28};
    L.confirmNo = {W - kPad - 40, top + 3, W - kPad, top + 25};
    L.confirmYes = {L.confirmNo.l - 6 - 40, top + 3, L.confirmNo.l - 6, top + 25};
    top += 32;
  }
  L.body = {kPad + kLeftBorder, top + 2, W - 12, H - 14};
  L.resize = {W - 14, H - 14, W, H};

  if (pageCount > 1) {
    const float first = 36.f, avail = H - first - 16.f;  // sin tapar la esquina de redimensionar
    float th = kTabH, gap = kTabGap;
    if (pageCount * (th + gap) > avail) {
      gap = 2.f;
      th = std::max(4.f, avail / static_cast<float>(pageCount) - gap);
    }
    // Dibujo del usuario: la hoja de detrás asoma desplazada; cada pestaña sale por fuera. La de la hoja visible
    // nace de su propio borde (un poco solapada para fundirse); las demás, del borde de la hoja de detrás.
    L.underSheets.push_back({kBackOffset, kBackOffset, W + kBackOffset, H + kBackOffset});
    const float end = W + kBackOffset + kTabOut;
    for (size_t i = 0; i < pageCount; ++i) {
      const float y = first + static_cast<float>(i) * (th + gap);
      L.tabs.push_back({i == current ? W - 2.f : W + kBackOffset - 2.f, y, end, y + th});  // solapadas: unidas
    }
    if (current < L.tabs.size()) L.seam = {W - 2.f, L.tabs[current].t + 1, W, L.tabs[current].b - 1};
  }
  return L;
}

Hit hitTest(const NoteLayout& L, float x, float y) {
  if (L.confirmYes.contains(x, y)) return {HitKind::ConfirmYes};
  if (L.confirmNo.contains(x, y)) return {HitKind::ConfirmNo};
  if (L.closeBtn.contains(x, y)) return {HitKind::Close};
  if (L.trashBtn.contains(x, y)) return {HitKind::Trash};
  if (L.typeBtn.contains(x, y)) return {HitKind::TypeBtn};
  if (L.colorDot.contains(x, y)) return {HitKind::ColorDot};
  for (size_t i = 0; i < L.swatches.size(); ++i)
    if (L.swatches[i].contains(x, y)) return {HitKind::Swatch, static_cast<int>(i)};
  for (size_t i = 0; i < L.tabs.size(); ++i) {
    const RectF& t = L.tabs[i];
    if (RectF{t.l - 3, t.t, t.r + 1, t.b}.contains(x, y)) return {HitKind::Tab, static_cast<int>(i)};
  }
  if (L.resize.contains(x, y)) return {HitKind::Resize};
  if (L.title.contains(x, y)) return {HitKind::Title};
  if (L.body.contains(x, y)) return {HitKind::Body};
  if (L.sheet.contains(x, y)) return {y < kHeaderH ? HitKind::Drag : HitKind::Body};
  return {};
}

float scrollToShow(float scroll, float caretX, float viewW, float contentW) {
  constexpr float kCaretW = 2.f;
  if (caretX < scroll) scroll = caretX;
  if (caretX + kCaretW > scroll + viewW) scroll = caretX + kCaretW - viewW;
  return std::clamp(scroll, 0.f, std::max(0.f, contentW + kCaretW - viewW));
}
