#include "ui/CalendarLayout.h"

#include <algorithm>

#include "model/Model.h"
#include "ui/Theme.h"

namespace {

constexpr float kHeaderBtnT = 5.f, kHeaderBtnB = 25.f;

RECT panelAt(LONG left, LONG calTop, SIZE sz, const RECT& work) {
  LONG top = calTop;
  if (top + sz.cy > work.bottom) top = work.bottom - sz.cy;
  if (top < work.top) top = work.top;
  return {left, top, left + sz.cx, top + sz.cy};
}

}  // namespace

CalendarLayout computeCalendarLayout(float W, float H, bool paletteOpen) {
  CalendarLayout L;
  const float left = kLeftBorder + kPad;
  constexpr float kRightMargin = 11.f, kBottomMargin = 8.f, kStatusGap = 4.f;
  L.sheet = {0, 0, W, H};
  L.colorDot = {12, 7, 28, 23};
  // El selector de meses va algo separado del punto de color, con las flechas pegadas al título (en el que cabe
  // "Septiembre 2026") para dejar aire antes de "Hoy".
  L.prev = {36, kHeaderBtnT, 52, kHeaderBtnB};
  L.title = {52, kHeaderBtnT, 172, kHeaderBtnB};
  L.next = {172, kHeaderBtnT, 188, kHeaderBtnB};
  L.close = {W - 6 - kButton, kHeaderBtnT, W - 6, kHeaderBtnB};
  L.today = {L.close.l - 10 - 34, kHeaderBtnT, L.close.l - 10, kHeaderBtnB};  // con aire hasta la X
  const float weekT = kCalHeaderH + kCalHeaderGap;  // aire entre la cabecera y los días
  const float gridT = weekT + kCalWeekdayH;
  // Al mínimo salen las celdas de siempre (35 x 28); al agrandar, la cuadrícula se reparte el espacio.
  L.cellW = (W - left - kRightMargin) / 7;
  L.cellH = (H - gridT - kStatusGap - kCalStatusH - kBottomMargin) / 6;
  L.textScale = std::clamp(std::min(L.cellW / kCalCellW, L.cellH / kCalCellH), 1.f, 1.5f);
  L.weekdays = {left, weekT, left + 7 * L.cellW, gridT};
  L.grid = {left, gridT, left + 7 * L.cellW, gridT + 6 * L.cellH};
  for (int i = 0; i < 42; ++i) {
    const float x = left + (i % 7) * L.cellW, y = gridT + (i / 7) * L.cellH;
    L.cells[i] = {x, y, x + L.cellW, y + L.cellH};
  }
  L.status = {left, L.grid.b + kStatusGap, L.grid.r, L.grid.b + kStatusGap + kCalStatusH};
  L.resize = {W - 14, H - 14, W, H};
  L.allEvents = {L.resize.l - 4 - 62, L.status.t + 3, L.resize.l - 4, L.status.b - 3};
  L.clearRange = {L.allEvents.l - 4 - 18, L.allEvents.t, L.allEvents.l - 4, L.allEvents.b};
  if (paletteOpen) {  // los 16 colores en un recuadro que tapa los primeros días
    L.swatches = swatchGrid(left + 8, kCalHeaderH + 8, W - kRightMargin - 8);
    float r = 0;
    for (const RectF& s : L.swatches) r = std::max(r, s.r);
    L.palette = {left, kCalHeaderH + 2, r + 8, L.swatches.back().b + 8};
  }
  return L;
}

CalHitResult hitCalendar(const CalendarLayout& L, float x, float y) {
  if (!L.sheet.contains(x, y)) return {};
  for (size_t i = 0; i < L.swatches.size(); ++i)
    if (L.swatches[i].contains(x, y)) return {CalHit::Swatch, static_cast<int>(i)};
  if (L.colorDot.contains(x, y)) return {CalHit::ColorDot};
  if (L.palette.contains(x, y)) return {};  // dentro de la paleta, entre dos colores
  if (L.close.contains(x, y)) return {CalHit::Close};
  if (L.today.contains(x, y)) return {CalHit::Today};
  if (L.allEvents.contains(x, y)) return {CalHit::AllEvents};
  if (L.clearRange.contains(x, y)) return {CalHit::ClearRange};
  if (L.prev.contains(x, y)) return {CalHit::Prev};
  if (L.next.contains(x, y)) return {CalHit::Next};
  if (L.resize.contains(x, y)) return {CalHit::Resize};
  if (L.grid.contains(x, y)) {
    const int col = std::clamp(static_cast<int>((x - L.grid.l) / L.cellW), 0, 6);
    const int row = std::clamp(static_cast<int>((y - L.grid.t) / L.cellH), 0, 5);
    return {CalHit::Cell, row * 7 + col};
  }
  if (y < L.weekdays.t) return {CalHit::Drag};
  return {};
}

Date cellDate(int y, int m, int index) { return fromDays(toDays(gridStart(y, m)) + index); }

ChainRects chainPanels(const RECT& cal, SIZE day, SIZE event, bool hasEvent, const RECT& work, int gap) {
  const LONG need = gap + day.cx + (hasEvent ? gap + event.cx : 0);
  const LONG roomRight = work.right - cal.right, roomLeft = cal.left - work.left;
  // A la derecha si cabe; si no, a la izquierda si cabe; si no cabe a ningún lado, al lado con más sitio.
  const bool right = need <= roomRight || (need > roomLeft && roomRight >= roomLeft);
  ChainRects r;
  if (right) {
    r.day = panelAt(cal.right + gap, cal.top, day, work);
    if (hasEvent) r.event = panelAt(r.day.right + gap, cal.top, event, work);
  } else {
    r.day = panelAt(cal.left - gap - day.cx, cal.top, day, work);
    if (hasEvent) r.event = panelAt(r.day.left - gap - event.cx, cal.top, event, work);
  }
  // Nunca fuera de la pantalla: en pantallas estrechas el editor puede solapar el panel del día.
  for (RECT* p : {&r.day, &r.event}) {
    const LONG w = p->right - p->left;
    if (w == 0) continue;
    const LONG left = std::clamp(p->left, work.left, std::max(work.left, work.right - w));
    p->left = left;
    p->right = left + w;
  }
  return r;
}

float dayPanelHeight(float contentH, float calendarH) { return std::clamp(contentH, 120.f, calendarH + 200.f); }

std::vector<DayRow> layoutDayRows(const std::vector<std::pair<uint64_t, float>>& textHeights, float width,
                                  uint64_t confirmId) {
  std::vector<DayRow> rows;
  float y = 0;
  for (const auto& [id, textH] : textHeights) {
    DayRow r;
    r.id = id;
    r.top = y;
    r.height = std::max(textH, kButton) + 2 * kDayRowPad;
    const float bt = y + kDayRowPad;
    if (id == confirmId) {
      r.confirmNo = {width - 4 - 34, bt, width - 4, bt + kButton};
      r.confirmYes = {r.confirmNo.l - 4 - 34, bt, r.confirmNo.l - 4, bt + kButton};
    } else {
      r.trash = {width - 2 - kButton, bt, width - 2, bt + kButton};
      r.cancel = {r.trash.l - 4 - kButton, bt, r.trash.l - 4, bt + kButton};
      r.edit = {r.cancel.l - 4 - kButton, bt, r.cancel.l - 4, bt + kButton};
    }
    rows.push_back(r);
    y += r.height + kDayRowGap;
  }
  return rows;
}

EventPanelLayout computeEventPanelLayout() {
  EventPanelLayout L;
  const float W = kEventPanelW, H = kEventPanelH, left = kLeftBorder + kPad, right = W - 10;
  L.sheet = {0, 0, W, H};
  L.close = {W - 6 - kButton, 7, W - 6, 7 + kButton};
  L.title = {left, 7, L.close.l - 4, 7 + kButton};
  L.titleField = {left, 54, right, 80};
  L.titleError = {left, 80, right, 94};
  L.hourField = {left, 114, left + 40, 140};  // ancho para "hh"/"mm" de ayuda sin cortarse
  L.colon = {L.hourField.r, 114, L.hourField.r + 10, 140};
  L.minuteField = {L.colon.r, 114, L.colon.r + 40, 140};
  L.hourError = {L.minuteField.r + 8, 114, right, 140};
  L.fromField = {left, 114, left + 88, 140};  // "08/12/2026" cabe entero, sin desplazarse
  L.toWord = {L.fromField.r, 114, L.fromField.r + 16, 140};
  L.toField = {L.toWord.r, 114, L.toWord.r + 88, 140};
  L.datesError = {left + 140, 96, right, 112};  // en la fila de la etiqueta: al lado de los campos no cabe
  L.descField = {left, 162, right, 222};
  for (int i = 0; i < 3; ++i) L.checks[i] = {left, 230 + i * 22.f, right, 250 + i * 22.f};
  L.save = {right - 80, H - 30, right, H - 6};
  L.cancel = {L.save.l - 8 - 80, H - 30, L.save.l - 8, H - 6};
  L.remove = {left, H - 30, L.cancel.l - 8, H - 6};
  return L;
}
