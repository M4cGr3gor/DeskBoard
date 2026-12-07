#include "ui/DayPanel.h"

#include <windowsx.h>

#include <algorithm>
#include <cwctype>

#include "app/App.h"
#include "platform/Clock.h"
#include "ui/CalendarWindow.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

constexpr float kHeader = 34.f;   // título y X
constexpr float kFooter = 40.f;   // botón "Añadir evento"
constexpr float kEmptyH = 50.f;   // "No hay eventos este día."
constexpr float kChipsH = 18.f;
constexpr float kWheelStep = 40.f;
constexpr float kTextLeft = kLeftBorder + kPad;

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

float layoutHeight(IDWriteTextLayout* l) {
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  return m.height;
}

RectF closeRect() { return {kDayPanelW - 6 - kButton, 7, kDayPanelW - 6, 7 + kButton}; }

UINT32 lineCount(IDWriteTextLayout* l) {
  UINT32 n = 0;
  l->GetLineMetrics(nullptr, 0, &n);  // E_NOT_SUFFICIENT_BUFFER: solo da el número de líneas
  return n;
}

// Descripción en 3 líneas como mucho (las invitaciones traen textos largos): lo demás se corta con "…".
Microsoft::WRL::ComPtr<IDWriteTextLayout> shortDescription(Renderer& r, const std::wstring& text, float width) {
  constexpr UINT32 kMaxLines = 3;
  auto l = r.makeLayout(text, TextStyle::Small, width);
  const UINT32 n = l ? lineCount(l.Get()) : 0;
  if (n <= kMaxLines) return l;
  std::vector<DWRITE_LINE_METRICS> lines(n);
  UINT32 got = 0;
  if (FAILED(l->GetLineMetrics(lines.data(), n, &got)) || got != n) return l;
  size_t keep = 0;
  for (UINT32 i = 0; i < kMaxLines; ++i) keep += lines[i].length;
  keep = std::min(keep, text.size());
  // Se quitan caracteres del final hasta que el texto con "…" quepa en 3 líneas (unas pocas vueltas).
  for (; keep > 0; --keep) {
    std::wstring cut = text.substr(0, keep);
    while (!cut.empty() && iswspace(cut.back())) cut.pop_back();
    auto shorter = r.makeLayout(cut + L"…", TextStyle::Small, width);
    if (shorter && lineCount(shorter.Get()) <= kMaxLines) return shorter;
  }
  return l;
}

}  // namespace

DayPanel::DayPanel(App& app, CalendarWindow& cal, Date d) : GlassWindow(app, L"DeskBoard"), cal_(cal), date_(d) {
  reload();
}

void DayPanel::show() {
  showNoActivate();
  bringAboveNotes();
}

float DayPanel::contentHeight() const {
  const float list = rows_.empty() ? kEmptyH : rows_.back().top + rows_.back().height;
  return kHeader + list + footer();
}

float DayPanel::footer() const { return canAdd_ ? kFooter : 8.f; }

float DayPanel::heightDip() const { return dayPanelHeight(contentHeight(), cal_.heightDip()); }

RectF DayPanel::listRect(float hDip) const { return {kTextLeft, kHeader, kDayPanelW - 6, hDip - footer()}; }

RectF DayPanel::addRect(float hDip) const { return {kTextLeft, hDip - kFooter + 6, kDayPanelW - 8, hDip - 8}; }

void DayPanel::reload() {
  Renderer& r = Renderer::get();
  const float listW = kDayPanelW - 6 - kTextLeft;
  const float textW = listW - kDayRowButtons;
  canAdd_ = canAddEventsOn(date_, localToday());  // en días pasados no se añaden eventos
  items_.clear();
  std::vector<std::pair<uint64_t, float>> heights;
  for (const Event* e : eventsOn(app_.events, date_)) {
    Item it;
    it.id = e->id;
    it.cancelled = e->cancelled;
    // Delante del título, en seminegrita: la hora o, en un evento de varios días, "Día 2 de 5".
    const std::wstring hour = isMultiDay(*e) ? L"Día " + std::to_wstring(daysBetween(e->date, date_) + 1) + L" de " +
                                                   std::to_wstring(spanDays(*e)) + L"  "
                              : e->time >= 0 ? formatHm(e->time) + L"  "
                                             : L"";
    it.title = r.makeLayout(hour + e->title, TextStyle::Body, textW);
    if (it.title) {
      it.title->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, static_cast<UINT32>(hour.size())});
      if (e->cancelled) it.title->SetStrikethrough(TRUE, {0, static_cast<UINT32>(hour.size() + e->title.size())});
      it.titleH = layoutHeight(it.title.Get());
    }
    if (!e->description.empty()) {
      it.desc = shortDescription(r, e->description, textW);
      it.descH = layoutHeight(it.desc.Get()) + 2;
    }
    for (int d = 1; d <= kMaxReminderDays; ++d)
      if (hasReminder(*e, d)) it.reminders.push_back(d);
    heights.push_back({it.id, it.titleH + it.descH + (it.reminders.empty() ? 0 : kChipsH + 2)});
    items_.push_back(std::move(it));
  }
  if (confirmId_ && std::none_of(items_.begin(), items_.end(), [&](const Item& i) { return i.id == confirmId_; }))
    confirmId_ = 0;
  rows_ = layoutDayRows(heights, listW, confirmId_);
  const float maxScroll = std::max(0.f, contentHeight() - heightDip());
  scrollY_ = std::clamp(scrollY_, 0.f, maxScroll);
  invalidate();
}

void DayPanel::onClick(float x, float y) {
  RECT rc;
  GetClientRect(hwnd_, &rc);
  const float h = rc.bottom / scale();
  if (closeRect().contains(x, y)) {
    cal_.requestClose(CalendarWindow::Close::Day);
    return;
  }
  if (canAdd_ && addRect(h).contains(x, y)) {
    confirmId_ = 0;
    cal_.openEditor(date_, 0);
    reload();
    return;
  }
  const RectF list = listRect(h);
  const uint64_t before = confirmId_;
  if (list.contains(x, y)) {
    const float lx = x - list.l, ly = y - list.t + scrollY_;
    for (const DayRow& row : rows_) {
      if (ly < row.top || ly >= row.top + row.height) continue;
      if (row.confirmYes.contains(lx, ly)) {
        const uint64_t id = row.id;
        confirmId_ = 0;
        removeEvent(app_.events, id);
        app_.markEventsDirty();
        cal_.eventDeleted(id);  // repinta el calendario, cierra el editor de ese evento y recarga este panel
        return;
      }
      if (row.cancel.contains(lx, ly)) {  // cancelar o reactivar: sigue en la lista, tachado, y no avisa
        const Event* e = findEvent(app_.events, row.id);
        if (e && setCancelled(app_.events, row.id, !e->cancelled)) {
          confirmId_ = 0;
          app_.markEventsDirty();
          cal_.eventsChanged();  // marcas del calendario y esta lista
          return;
        }
      }
      if (row.confirmNo.contains(lx, ly)) confirmId_ = 0;
      else if (row.trash.contains(lx, ly)) confirmId_ = row.id;
      else if (row.edit.contains(lx, ly)) {
        confirmId_ = 0;
        cal_.openEditor(date_, row.id);
      }
      break;
    }
  }
  if (confirmId_ == before && before != 0) confirmId_ = 0;  // un clic en otra parte cancela la confirmación
  reload();
}

LRESULT DayPanel::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
  handled = true;
  switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      SetFocus(hwnd_);
      const auto p = dip(lp);
      onClick(p.x, p.y);
      return 0;
    }
    case WM_MOUSEWHEEL: {
      const float maxScroll = std::max(0.f, contentHeight() - heightDip());
      const float before = scrollY_;
      scrollY_ = std::clamp(scrollY_ - GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA) * kWheelStep, 0.f,
                            maxScroll);
      if (scrollY_ != before) invalidate();
      return 0;
    }
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        cal_.requestClose(CalendarWindow::Close::Top);
        return 0;
      }
      break;
  }
  handled = false;
  return 0;
}

void DayPanel::paint(float wDip, float hDip) {
  Renderer& r = Renderer::get();
  const Settings& s = app_.state.settings;
  const float a = Renderer::alphaFor(s);
  const RectF sheet{0, 0, wDip, hDip};
  r.drawSheet(sheet, s.calendar.color, s, a, focused());
  r.drawText(L"Eventos del " + formatDmy(date_), {kTextLeft, 7, closeRect().l - 4, 7 + kButton}, TextStyle::Body,
             white(a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
  r.drawIcon(kIconClose, closeRect(), a);

  const RectF list = listRect(hDip);
  ID2D1RenderTarget* rt = r.target();
  rt->PushAxisAlignedClip({list.l - 2, list.t, list.r, list.b}, D2D1_ANTIALIAS_MODE_ALIASED);
  if (items_.empty())
    r.drawText(L"No hay eventos este día.", {list.l, list.t, list.r, list.t + kEmptyH}, TextStyle::Body,
               white(0.7f * a), DWRITE_TEXT_ALIGNMENT_CENTER);
  for (size_t i = 0; i < rows_.size() && i < items_.size(); ++i) {
    const DayRow& row = rows_[i];
    const Item& it = items_[i];
    const float ox = list.l, oy = list.t - scrollY_;
    const float top = oy + row.top;
    if (i) r.fillRect({ox, top - kDayRowGap / 2 - 0.5f, list.r - 4, top - kDayRowGap / 2 + 0.5f}, white(0.15f * a));
    if (row.id != confirmId_) {  // la fila que pide confirmación solo muestra "¿Eliminar? Sí / No"
      float y = top + kDayRowPad;
      const float k = it.cancelled ? 0.55f : 1.f;  // cancelado: apagado
      r.drawLayout(it.title.Get(), ox, y, white(k * a));
      y += it.titleH;
      if (it.desc) {
        r.drawLayout(it.desc.Get(), ox, y + 2, white(0.8f * k * a));
        y += it.descH;
      }
      float cx = ox;
      for (int d : it.reminders) {
        const std::wstring label = d == 1 ? L"1 día antes" : std::to_wstring(d) + L" días antes";
        const RectF chip{cx, y + 2, cx + 66, y + 2 + kChipsH - 2};
        r.fillRounded(chip, 4.f, white(0.18f * k * a));
        r.drawText(label, chip, TextStyle::Small, white(0.9f * k * a), DWRITE_TEXT_ALIGNMENT_CENTER);
        cx = chip.r + 4;
      }
    }
    auto at = [&](const RectF& b) { return RectF{ox + b.l, oy + b.t, ox + b.r, oy + b.b}; };
    if (row.id == confirmId_) {
      const RectF band{ox - 2, top + 2, list.r - 2, top + row.height - 2};
      r.fillRounded(band, 4.f, D2D1::ColorF(0, 0, 0, 0.35f * a));
      r.drawText(L"¿Eliminar?", {ox + 6, top + kDayRowPad, at(row.confirmYes).l - 4, top + kDayRowPad + kButton},
                 TextStyle::Body, white(a));
      r.strokeRounded(at(row.confirmYes), 4.f, white(0.8f * a), 1.f);
      r.drawText(L"Sí", at(row.confirmYes), TextStyle::Small, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
      r.strokeRounded(at(row.confirmNo), 4.f, white(0.8f * a), 1.f);
      r.drawText(L"No", at(row.confirmNo), TextStyle::Small, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
    } else {
      r.drawIcon(kIconPencil, at(row.edit), a);
      r.drawIcon(it.cancelled ? kIconRestore : kIconCancel, at(row.cancel), a);
      r.drawIcon(kIconTrash, at(row.trash), a);
    }
  }
  rt->PopAxisAlignedClip();

  if (!canAdd_) return;
  const RectF add = addRect(hDip);
  r.fillRounded(add, 4.f, white(0.12f * a));
  r.strokeRounded(add, 4.f, white(0.45f * a), 1.f);
  r.drawText(L"+  Añadir evento", add, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
}
