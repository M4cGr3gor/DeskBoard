#include "ui/EventPanel.h"

#include <windowsx.h>

#include <algorithm>

#include "app/App.h"
#include "platform/Clock.h"
#include "ui/CalendarWindow.h"
#include "ui/EditMenu.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

constexpr uint32_t kErrorColor = 0xD32F2F;  // etiqueta roja con texto blanco: se lee con cualquier color
constexpr const wchar_t* kCheckLabels[3] = {L"1 día antes", L"2 días antes", L"3 días antes"};

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

bool keyDown(int vk) { return (GetKeyState(vk) & 0x8000) != 0; }

RectF labelFor(const RectF& field) { return {field.l, field.t - 18, field.r, field.t - 2}; }

void drawError(Renderer& r, const std::wstring& text, const RectF& area, float a) {
  auto l = r.makeLayout(text, TextStyle::Small, area.width());
  DWRITE_TEXT_METRICS m{};
  if (l) l->GetMetrics(&m);
  const float cy = (area.t + area.b) / 2;
  const RectF pill{area.l, cy - 8, std::min(area.r, area.l + m.width + 12), cy + 8};
  r.fillRounded(pill, 3.f, rgbColor(kErrorColor, 0.9f * a));
  r.drawText(text, pill, TextStyle::Small, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
}

}  // namespace

EventPanel::EventPanel(App& app, CalendarWindow& cal, Date d, uint64_t eventId, std::optional<Event> draft, Date end)
    : GlassWindow(app, L"DeskBoard"), cal_(cal), date_(d), eventId_(eventId), layout_(computeEventPanelLayout()) {
  title_.setRect(layout_.titleField);
  hour_.setRect(layout_.hourField);
  minute_.setRect(layout_.minuteField);
  from_.setRect(layout_.fromField);
  to_.setRect(layout_.toField);
  desc_.setRect(layout_.descField);
  if (draft) {
    uid_ = draft->uid;
    moved_ = eventId_ != 0;
  }
  const Event* e = draft ? &*draft : eventId_ ? findEvent(app_.events, eventId_) : nullptr;
  // Varios días: un rango nuevo del calendario o un evento (o invitación) que ya lo es. Se edita con sus fechas.
  Date last = isValid(end) && end > d ? end : d;
  if (e && isMultiDay(*e)) {
    date_ = e->date;
    last = lastDay(*e);
  }
  multiDay_ = last > date_;
  if (multiDay_) {
    from_.setText(formatDmy(date_));
    to_.setText(formatDmy(last));
  }
  if (e) {
    title_.setText(e->title);
    if (e->time >= 0) {
      const std::wstring hm = formatHm(e->time);  // "09:05"
      hour_.setText(hm.substr(0, 2));
      minute_.setText(hm.substr(3, 2));
    }
    desc_.setText(e->description);
    desc_.caretToStart();  // las invitaciones traen descripciones largas: se ve el principio ("Lugar: ...")
    for (int i = 0; i < 3; ++i) checks_[i] = hasReminder(*e, i + 1);
  }
  focusField(0);
  title_.selectAll();
}

void EventPanel::show() {
  showNoActivate();
  bringAboveNotes();
  SetForegroundWindow(hwnd_);  // se escribe en él nada más abrirlo
  SetFocus(hwnd_);
}

TextField* EventPanel::field(int i) {
  if (i == 1) return multiDay_ ? &from_ : &hour_;
  if (i == 2) return multiDay_ ? &to_ : &minute_;
  return i == 0 ? &title_ : &desc_;
}

void EventPanel::focusField(int i) {
  focus_ = i;
  for (int k = 0; k < kFields; ++k) field(k)->setFocused(k == i);
  invalidate();
}

void EventPanel::save() {
  std::wstring title = title_.text();
  const size_t b = title.find_first_not_of(L' '), e = title.find_last_not_of(L' ');
  title = b == std::wstring::npos ? L"" : title.substr(b, e - b + 1);
  titleError_ = title.empty();
  std::optional<int> time = -1;
  std::optional<Date> first, last;
  if (multiDay_) {  // las dos fechas válidas, en orden y, en uno nuevo, sin empezar en el pasado
    first = parseDmy(from_.text());
    last = parseDmy(to_.text());
    const bool firstOk = first && (eventId_ != 0 || canAddEventsOn(*first, localToday()));
    hourError_ = !firstOk || !last || *last < *first;
    if (titleError_ || hourError_) {
      focusField(titleError_ ? 0 : firstOk ? 2 : 1);
      return;
    }
  } else {
    time = parseHourMinute(hour_.text(), minute_.text());
    hourError_ = !time.has_value();
    if (titleError_ || hourError_) {
      // El foco va al campo que hay que corregir: el título, las horas o, si las horas valen, los minutos.
      const bool hoursOk = !hour_.text().empty() && parseHourMinute(hour_.text(), L"").has_value();
      focusField(titleError_ ? 0 : hoursOk ? 2 : 1);
      return;
    }
  }
  Event ev;
  if (const Event* old = eventId_ ? findEvent(app_.events, eventId_) : nullptr) ev = *old;
  ev.date = multiDay_ ? *first : date_;
  ev.endDate = multiDay_ && *last > *first ? *last : Date{};  // mismo día: pasa a ser de un día
  ev.title = title;
  ev.time = *time;
  ev.description = desc_.text();
  ev.reminders = 0;
  for (int i = 0; i < 3; ++i)
    if (checks_[i]) ev.reminders |= static_cast<uint8_t>(1u << i);
  if (!uid_.empty()) ev.uid = uid_;
  // Con fechas, el evento va donde digan; si no, se queda en su día (salvo una invitación que lo cambia).
  if (eventId_ && findEvent(app_.events, eventId_)) updateEvent(app_.events, ev, !moved_ && !multiDay_);
  else addEvent(app_.events, ev);
  app_.markEventsDirty();
  cal_.eventsChanged();
  cal_.requestClose(CalendarWindow::Close::Editor);
}

bool EventPanel::canRemove() const { return eventId_ && findEvent(app_.events, eventId_); }

void EventPanel::remove() {
  const uint64_t id = eventId_;
  removeEvent(app_.events, id);
  app_.markEventsDirty();
  cal_.eventsChanged();
  cal_.requestClose(CalendarWindow::Close::Editor);  // no se destruye dentro de su propio mensaje
}

void EventPanel::onMouseDown(float x, float y, bool shift) {
  const EventPanelLayout& L = layout_;
  const bool confirming = confirmRemove_;
  confirmRemove_ = false;  // cualquier otro clic deja el botón como estaba
  if (confirming) invalidate();
  if (canRemove() && L.remove.contains(x, y)) {
    if (confirming) {
      remove();
    } else {
      confirmRemove_ = true;
      invalidate();
    }
    return;
  }
  if (L.close.contains(x, y) || L.cancel.contains(x, y)) {
    cal_.requestClose(CalendarWindow::Close::Editor);
    return;
  }
  if (L.save.contains(x, y)) {
    save();
    return;
  }
  for (int i = 0; i < 3; ++i)
    if (L.checks[i].contains(x, y)) {
      checks_[i] = !checks_[i];
      invalidate();
      return;
    }
  for (int i = 0; i < kFields; ++i)
    if (field(i)->rect().contains(x, y)) {
      focusField(i);
      field(i)->click(x, y, shift);
      selecting_ = true;
      SetCapture(hwnd_);
      invalidate();
      return;
    }
}

LRESULT EventPanel::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
  handled = true;
  switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      SetFocus(hwnd_);
      const auto p = dip(lp);
      onMouseDown(p.x, p.y, (wp & MK_SHIFT) != 0);
      return 0;
    }
    case WM_RBUTTONDOWN: {  // enfoca el campo bajo el ratón; si ya tenía una selección, se conserva
      SetFocus(hwnd_);
      const auto p = dip(lp);
      menuOnField_ = false;
      for (int i = 0; i < kFields; ++i)
        if (field(i)->rect().contains(p.x, p.y)) {
          menuOnField_ = true;
          if (i != focus_ || !field(i)->hasSelection()) {
            focusField(i);
            field(i)->click(p.x, p.y, false);
          }
          invalidate();
        }
      return 0;
    }
    case WM_CONTEXTMENU: {
      const POINT at{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      if (!menuOnField_ && !(at.x == -1 && at.y == -1)) return 0;  // fuera de los campos no hay menú
      TextField* f = field(focus_);
      switch (showEditMenu(hwnd_, at, f->hasSelection())) {
        case EditCmd::Cut: f->cut(hwnd_); break;
        case EditCmd::Copy: f->copy(hwnd_); break;
        case EditCmd::Paste: f->paste(hwnd_); break;
        case EditCmd::None: break;
      }
      if (focus_ == 0) titleError_ = false;
      if (focus_ == 1 || focus_ == 2) hourError_ = false;
      menuOnField_ = false;
      invalidate();
      return 0;
    }
    case WM_MOUSEMOVE:
      if (selecting_ && (wp & MK_LBUTTON)) {
        const auto p = dip(lp);
        field(focus_)->drag(p.x, p.y);
        invalidate();
      }
      return 0;
    case WM_LBUTTONUP:
      if (selecting_) ReleaseCapture();
      return 0;
    case WM_CAPTURECHANGED:
      selecting_ = false;
      return 0;
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      const float x = pt.x / scale(), y = pt.y / scale();
      bool text = false;
      for (int i = 0; i < kFields; ++i) text = text || field(i)->rect().contains(x, y);
      SetCursor(LoadCursorW(nullptr, text ? IDC_IBEAM : IDC_ARROW));
      return TRUE;
    }
    case WM_CHAR: {
      const wchar_t c = static_cast<wchar_t>(wp);
      if (!field(focus_)->onChar(c) && c == L'\r') {
        save();  // Intro en el título o la hora: guardar
        return 0;
      }
      if (focus_ == 0) titleError_ = false;
      if (focus_ == 1 || focus_ == 2) hourError_ = false;
      invalidate();
      return 0;
    }
    case WM_KEYDOWN: {
      const bool ctrl = keyDown(VK_CONTROL), shift = keyDown(VK_SHIFT);
      if (wp == VK_ESCAPE) {
        cal_.requestClose(CalendarWindow::Close::Top);
        return 0;
      }
      if (wp == VK_TAB) {
        focusField((focus_ + (shift ? kFields - 1 : 1)) % kFields);
        return 0;
      }
      if (field(focus_)->onKey(static_cast<UINT>(wp), ctrl, shift, hwnd_)) {
        if (focus_ == 0 && titleError_) titleError_ = false;
        if ((focus_ == 1 || focus_ == 2) && hourError_) hourError_ = false;
        invalidate();
        return 0;
      }
      break;
    }
  }
  handled = false;
  return 0;
}

void EventPanel::paint(float, float) {
  Renderer& r = Renderer::get();
  const Settings& s = app_.state.settings;
  const float a = Renderer::alphaFor(s);
  const EventPanelLayout& L = layout_;
  r.drawSheet(L.sheet, s.calendar.color, s, a, focused());
  r.drawText((eventId_ ? L"Editar evento" : L"Nuevo evento") + std::wstring(multiDay_ ? L"" : L" · " + formatDmy(date_)),
             L.title, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_LEADING, true);
  r.drawIcon(kIconClose, L.close, a);

  r.drawText(L"Título", labelFor(L.titleField), TextStyle::Small, white(0.75f * a));
  const RectF hourLabel = labelFor(L.hourField);  // la etiqueta abarca las horas, los minutos y el hueco del error
  r.drawText(multiDay_ ? L"Fechas (días completos)" : L"Hora (opcional)",
             {hourLabel.l, hourLabel.t, L.hourError.r, hourLabel.b}, TextStyle::Small, white(0.75f * a));
  r.drawText(L"Descripción (opcional)", labelFor(L.descField), TextStyle::Small, white(0.75f * a));
  title_.paint(r, a);
  if (multiDay_) {
    from_.paint(r, a);
    r.drawText(L"al", L.toWord, TextStyle::Small, white(0.85f * a), DWRITE_TEXT_ALIGNMENT_CENTER);
    to_.paint(r, a);
  } else {
    hour_.paint(r, a);
    r.drawText(L":", L.colon, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_CENTER, true);
    minute_.paint(r, a);
  }
  desc_.paint(r, a);
  if (titleError_)
    drawError(r, L"Escribe un título", {L.titleError.l, L.titleError.t + 1, L.titleError.r, L.titleError.b + 2}, a);
  if (hourError_) drawError(r, multiDay_ ? L"No válidas" : L"Hora no válida", multiDay_ ? L.datesError : L.hourError, a);

  for (int i = 0; i < 3; ++i) {
    const RectF& c = L.checks[i];
    const float cy = (c.t + c.b) / 2;
    const RectF box{c.l, cy - kCheckSize / 2, c.l + kCheckSize, cy + kCheckSize / 2};
    r.strokeRounded(box, 3.f, white(0.8f * a), 1.2f);
    if (checks_[i]) {
      r.fillRounded({box.l + 3, box.t + 3, box.r - 3, box.b - 3}, 1.5f, white(0.95f * a));
    }
    r.drawText(kCheckLabels[i], {box.r + 8, c.t, c.r, c.b}, TextStyle::Body, white(a));
  }

  if (canRemove()) {
    if (confirmRemove_) {  // segundo clic para borrar del todo
      r.fillRounded(L.remove, 4.f, rgbColor(kErrorColor, 0.9f * a));
      r.drawText(L"¿Seguro?", L.remove, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_CENTER, true);
    } else {
      r.strokeRounded(L.remove, 4.f, rgbColor(kErrorColor, 0.9f * a), 1.f);
      r.drawText(L"Eliminar", L.remove, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
    }
  }
  r.strokeRounded(L.cancel, 4.f, white(0.6f * a), 1.f);
  r.drawText(L"Cancelar", L.cancel, TextStyle::Body, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
  r.fillRounded(L.save, 4.f, white(0.9f * a));
  r.drawText(L"Guardar", L.save, TextStyle::Body, D2D1::ColorF(0.12f, 0.12f, 0.12f, a), DWRITE_TEXT_ALIGNMENT_CENTER,
             true);
}
