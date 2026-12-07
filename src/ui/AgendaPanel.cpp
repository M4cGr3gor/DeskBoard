#include "ui/AgendaPanel.h"

#include <windowsx.h>

#include <algorithm>

#include "app/App.h"
#include "platform/Clock.h"
#include "ui/CalendarLayout.h"
#include "ui/CalendarWindow.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

constexpr float kHeader = 34.f;    // título y X
constexpr float kDayRowH = 26.f;   // cabecera de cada día
constexpr float kEventRowH = 24.f;
constexpr float kBottom = 8.f;
constexpr float kEmptyH = 50.f;    // "No hay eventos."
constexpr float kWheelStep = 40.f;
constexpr float kTextLeft = kLeftBorder + kPad;
constexpr float kHourW = 44.f;
constexpr float kPastAlpha = 0.5f;  // los eventos pasados, apagados

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

RectF closeRect() { return {kDayPanelW - 6 - kButton, 7, kDayPanelW - 6, 7 + kButton}; }

// Botón cancelar / reactivar al final de la fila de un evento (top: arriba de la fila en el panel).
RectF cancelRect(const RectF& list, float top) {
  return {list.r - 4 - kButton, top + (kEventRowH - kButton) / 2, list.r - 4, top + (kEventRowH + kButton) / 2};
}

// Papelera, a la izquierda de cancelar.
RectF trashRect(const RectF& list, float top) {
  const RectF c = cancelRect(list, top);
  return {c.l - 4 - kButton, c.t, c.l - 4, c.b};
}

// Confirmación de borrado en la fila: "Sí" y "No" al final.
RectF confirmNoRect(const RectF& list, float top) {
  const RectF c = cancelRect(list, top);
  return {list.r - 4 - 34, c.t, list.r - 4, c.b};
}
RectF confirmYesRect(const RectF& list, float top) {
  const RectF no = confirmNoRect(list, top);
  return {no.l - 4 - 34, no.t, no.l - 4, no.b};
}

}  // namespace

AgendaPanel::AgendaPanel(App& app, CalendarWindow& cal) : GlassWindow(app, L"DeskBoard"), cal_(cal) {
  reload();
  // Se abre en hoy o en el próximo día con eventos.
  const size_t first = firstUpcomingRow(rows_, localToday());
  scrollY_ = std::clamp(first < tops_.size() ? tops_[first] : 0.f, 0.f, maxScroll());
}

void AgendaPanel::show() {
  showNoActivate();
  bringAboveNotes();
}

void AgendaPanel::reload() {
  rows_ = buildAgenda(app_.events);
  if (confirmId_ && !findEvent(app_.events, confirmId_)) confirmId_ = 0;
  tops_.clear();
  float y = 0;
  for (const AgendaRow& r : rows_) {
    tops_.push_back(y);
    y += r.event ? kEventRowH : kDayRowH;
  }
  scrollY_ = std::clamp(scrollY_, 0.f, maxScroll());
  invalidate();
}

float AgendaPanel::contentHeight() const {
  float list = kEmptyH;
  if (!rows_.empty()) list = tops_.back() + (rows_.back().event ? kEventRowH : kDayRowH);
  return kHeader + list + kBottom;
}

float AgendaPanel::heightDip() const { return dayPanelHeight(contentHeight(), cal_.heightDip()); }

float AgendaPanel::maxScroll() const { return std::max(0.f, contentHeight() - heightDip()); }

RectF AgendaPanel::listRect(float hDip) const { return {kTextLeft, kHeader, kDayPanelW - 6, hDip - kBottom}; }

LRESULT AgendaPanel::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
  handled = true;
  switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      SetFocus(hwnd_);
      const auto p = dip(lp);
      if (closeRect().contains(p.x, p.y)) {
        cal_.requestClose(CalendarWindow::Close::Agenda);
        return 0;
      }
      RECT rc;
      GetClientRect(hwnd_, &rc);
      const RectF list = listRect(rc.bottom / scale());
      if (!list.contains(p.x, p.y)) return 0;
      const float ly = p.y - list.t + scrollY_;
      const uint64_t confirming = confirmId_;
      confirmId_ = 0;  // cualquier clic quita la confirmación; solo "Sí" borra
      if (confirming) invalidate();
      for (size_t i = 0; i < rows_.size(); ++i) {
        const float h = rows_[i].event ? kEventRowH : kDayRowH;
        if (ly >= tops_[i] && ly < tops_[i] + h) {
          const Event* e = rows_[i].event;
          const float top = list.t + tops_[i] - scrollY_;
          if (e && e->id == confirming) {  // la fila muestra "¿Eliminar? Sí / No"
            if (confirmYesRect(list, top).contains(p.x, p.y)) {
              const uint64_t id = e->id;
              removeEvent(app_.events, id);
              app_.markEventsDirty();
              cal_.eventDeleted(id);  // cierra su editor si está abierto y recarga esta lista
            }
            return 0;
          }
          if (e && trashRect(list, top).contains(p.x, p.y)) {
            confirmId_ = e->id;
            invalidate();
            return 0;
          }
          if (e && cancelRect(list, top).contains(p.x, p.y)) {  // cancelar o reactivar
            setCancelled(app_.events, e->id, !e->cancelled);
            app_.markEventsDirty();
            cal_.eventsChanged();  // recarga esta lista (rows_ ya no vale)
            return 0;
          }
          if (e) cal_.editFromAgenda(rows_[i].date, e->id);  // un evento: editarlo
          else cal_.requestOpenDay(rows_[i].date);  // la cabecera de un día: ese día en el calendario
          break;
        }
      }
      return 0;
    }
    case WM_MOUSEWHEEL: {
      const float before = scrollY_;
      scrollY_ = std::clamp(scrollY_ - GET_WHEEL_DELTA_WPARAM(wp) / static_cast<float>(WHEEL_DELTA) * kWheelStep, 0.f,
                            maxScroll());
      if (scrollY_ != before) invalidate();
      return 0;
    }
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      RECT rc;
      GetClientRect(hwnd_, &rc);
      const bool row = !rows_.empty() && listRect(rc.bottom / scale()).contains(pt.x / scale(), pt.y / scale());
      SetCursor(LoadCursorW(nullptr, row ? IDC_HAND : IDC_ARROW));
      return TRUE;
    }
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        if (confirmId_) {  // Esc primero quita la confirmación
          confirmId_ = 0;
          invalidate();
        } else {
          cal_.requestClose(CalendarWindow::Close::Top);
        }
        return 0;
      }
      break;
  }
  handled = false;
  return 0;
}

void AgendaPanel::paint(float wDip, float hDip) {
  Renderer& r = Renderer::get();
  const Settings& s = app_.state.settings;
  const float a = Renderer::alphaFor(s);
  const Date today = localToday();
  r.drawSheet({0, 0, wDip, hDip}, s.calendar.color, s, a, focused());
  r.drawText(L"Todos los eventos", {kTextLeft, 7, closeRect().l - 4, 7 + kButton}, TextStyle::Body, white(a),
             DWRITE_TEXT_ALIGNMENT_LEADING, true);
  r.drawIcon(kIconClose, closeRect(), a);

  const RectF list = listRect(hDip);
  ID2D1RenderTarget* rt = r.target();
  rt->PushAxisAlignedClip({list.l - 2, list.t, list.r, list.b}, D2D1_ANTIALIAS_MODE_ALIASED);
  if (rows_.empty())
    r.drawText(L"No hay eventos.", {list.l, list.t, list.r, list.t + kEmptyH}, TextStyle::Body, white(0.7f * a),
               DWRITE_TEXT_ALIGNMENT_CENTER);
  for (size_t i = 0; i < rows_.size(); ++i) {
    const AgendaRow& row = rows_[i];
    const float top = list.t + tops_[i] - scrollY_;
    const float h = row.event ? kEventRowH : kDayRowH;
    if (top + h < list.t || top > list.b) continue;  // fuera de la vista
    const float k = row.date < today ? kPastAlpha : 1.f;
    if (!row.event) {
      if (i) r.fillRect({list.l, top + 2, list.r - 4, top + 3}, white(0.15f * a));
      std::wstring head = weekdayName(row.date) + L", " + formatDmy(row.date);
      if (row.date == today) head += L" · hoy";
      r.drawText(head, {list.l, top + 4, list.r - 4, top + h}, TextStyle::Small, white(0.75f * k * a));
    } else {
      const Event& e = *row.event;
      if (e.id == confirmId_) {  // en lugar del evento: "¿Eliminar «título»? Sí / No"
        const RectF yes = confirmYesRect(list, top), no = confirmNoRect(list, top);
        r.fillRounded({list.l - 2, top + 1, list.r - 2, top + h - 1}, 4.f, D2D1::ColorF(0, 0, 0, 0.35f * a));
        r.drawText(L"¿Eliminar «" + e.title + L"»?", {list.l + 4, top, yes.l - 4, top + h}, TextStyle::Body, white(a));
        r.strokeRounded(yes, 4.f, white(0.8f * a), 1.f);
        r.drawText(L"Sí", yes, TextStyle::Small, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
        r.strokeRounded(no, 4.f, white(0.8f * a), 1.f);
        r.drawText(L"No", no, TextStyle::Small, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
        continue;
      }
      const float kc = e.cancelled ? 0.55f * k : k;  // cancelado: tachado y apagado
      if (e.time >= 0)
        r.drawText(formatHm(e.time), {list.l, top, list.l + kHourW, top + h}, TextStyle::Body, white(kc * a),
                   DWRITE_TEXT_ALIGNMENT_LEADING, true);
      const RectF cancel = cancelRect(list, top);
      const RectF trash = trashRect(list, top);
      const RectF title{e.time >= 0 ? list.l + kHourW : list.l, top, trash.l - 4, top + h};  // sin hora, desde el borde
      // Un evento de varios días sale una vez, en su primer día, con hasta cuándo dura.
      const std::wstring text = isMultiDay(e) ? e.title + L"  · hasta el " + formatDmy(lastDay(e)).substr(0, 5) : e.title;
      if (auto l = r.makeLayout(text, TextStyle::Body, title.width(), h)) {
        l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
        Microsoft::WRL::ComPtr<IDWriteInlineObject> ellipsis;
        r.dwrite()->CreateEllipsisTrimmingSign(l.Get(), ellipsis.GetAddressOf());
        l->SetTrimming(&trim, ellipsis.Get());
        if (e.cancelled) l->SetStrikethrough(TRUE, {0, static_cast<UINT32>(e.title.size())});
        r.drawLayout(l.Get(), title.l, title.t, white(kc * a));
      }
      r.drawIcon(kIconTrash, trash, k * a);
      r.drawIcon(e.cancelled ? kIconRestore : kIconCancel, cancel, k * a);
    }
  }
  rt->PopAxisAlignedClip();
}
