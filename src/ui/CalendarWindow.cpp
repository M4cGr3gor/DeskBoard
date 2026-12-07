#include "ui/CalendarWindow.h"

#include <shellapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "platform/Clock.h"
#include "platform/DesktopLayer.h"
#include "platform/Memory.h"
#include "ui/AgendaPanel.h"
#include "ui/DayPanel.h"
#include "ui/EventPanel.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"

namespace {

constexpr float kMarginNew = 40.f;  // primera vez: a 40 DIP de la esquina superior derecha del monitor principal
constexpr const wchar_t* kWeekdays[7] = {L"L", L"M", L"X", L"J", L"V", L"S", L"D"};
constexpr UINT kCloseMsg = WM_APP + 20;    // wParam = CalendarWindow::Close
constexpr UINT kOpenDayMsg = WM_APP + 21;  // wParam = toDays(fecha), desde la lista de todos los eventos

// Gancho de ratón de bajo nivel, puesto solo con algún panel abierto (hay un único calendario).
HHOOK g_mouseHook = nullptr;
HWND g_hookCalendar = nullptr, g_hookDay = nullptr, g_hookEditor = nullptr, g_hookAgenda = nullptr;

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

RectF inset(const RectF& r, float dx, float dy) { return {r.l + dx, r.t + dy, r.r - dx, r.b - dy}; }

}  // namespace

CalendarWindow::CalendarWindow(App& app) : GlassWindow(app, L"DeskBoard") {
  selected_ = localToday();
  viewY_ = selected_.y;
  viewM_ = selected_.m;
  reposition(app_.monitors);
  DragAcceptFiles(hwnd_, TRUE);  // invitaciones .ics o correos .eml soltados encima
}

CalendarWindow::~CalendarWindow() {
  watchOutsideClicks(false);
  endImport(importPanel_);
}

void CalendarWindow::endImport(ImportPanel closing) {
  if (closing == ImportPanel::None || closing != importPanel_) return;
  importPanel_ = ImportPanel::None;
  app_.importPanelClosed();
}

void CalendarWindow::watchOutsideClicks(bool on) {
  if (on && !g_mouseHook) g_mouseHook = SetWindowsHookExW(WH_MOUSE_LL, mouseHook, GetModuleHandleW(nullptr), 0);
  if (!on && g_mouseHook) {
    UnhookWindowsHookEx(g_mouseHook);
    g_mouseHook = nullptr;
  }
  g_hookCalendar = hwnd_;
  g_hookDay = day_ ? day_->hwnd() : nullptr;
  g_hookEditor = editor_ ? editor_->hwnd() : nullptr;
  g_hookAgenda = agenda_ ? agenda_->hwnd() : nullptr;
}

// Se ejecuta en este mismo hilo con cada evento de ratón del sistema: solo mira los clics y deja un mensaje.
LRESULT CALLBACK CalendarWindow::mouseHook(int code, WPARAM wp, LPARAM lp) {
  if (code == HC_ACTION && (wp == WM_LBUTTONDOWN || wp == WM_RBUTTONDOWN || wp == WM_MBUTTONDOWN)) {
    const POINT pt = reinterpret_cast<const MSLLHOOKSTRUCT*>(lp)->pt;
    HWND root = GetAncestor(WindowFromPoint(pt), GA_ROOT);
    wchar_t cls[16] = {};
    if (root) GetClassNameW(root, cls, 16);
    // Dentro del calendario, de sus paneles o de un menú (p. ej. Cortar / Copiar / Pegar) no cuenta como "fuera".
    const bool inside = root == g_hookCalendar || root == g_hookDay || root == g_hookEditor ||
                        root == g_hookAgenda || wcscmp(cls, L"#32768") == 0;
    if (!inside && g_hookCalendar) PostMessageW(g_hookCalendar, kCloseMsg, static_cast<WPARAM>(Close::Top), 0);
  }
  return CallNextHookEx(nullptr, code, wp, lp);
}

uint32_t CalendarWindow::color() const { return app_.state.settings.calendar.color; }

void CalendarWindow::show() {
  showNoActivate();
  bringAboveNotes();
}

void CalendarWindow::refresh() {
  invalidate();
  if (day_) day_->invalidate();
  if (editor_) editor_->invalidate();
  if (agenda_) agenda_->invalidate();
}

void CalendarWindow::applySettings() { refresh(); }

void CalendarWindow::eventsChanged() {
  invalidate();
  if (day_) day_->reload();
  if (agenda_) agenda_->reload();
  layoutPanels();  // su altura depende de cuántos eventos tenga
}

void CalendarWindow::eventDeleted(uint64_t id) {
  if (editor_ && editor_->eventId() == id) closeEditor();  // se estaba editando el evento borrado
  eventsChanged();
}

void CalendarWindow::openDay(const Date& d) {
  closeEditor();
  agenda_.reset();  // ocupan el mismo hueco
  day_ = std::make_unique<DayPanel>(app_, *this, d);
  layoutPanels();
  day_->show();
  watchOutsideClicks(true);
}

void CalendarWindow::openEditor(const Date& d, uint64_t eventId) {
  if (eventId == 0 && !canAddEventsOn(d, localToday())) return;  // no se añaden eventos en días pasados
  editor_.reset();  // sustituye al que estuviera abierto
  editor_ = std::make_unique<EventPanel>(app_, *this, d, eventId);
  layoutPanels();
  editor_->show();
  watchOutsideClicks(true);
}

void CalendarWindow::clearRange() {
  hasRange_ = false;
  invalidate();
}

void CalendarWindow::newRangeEvent() {
  const Date first = rangeFirst(), last = rangeLast();
  if (!canAddEventsOn(first, localToday())) return;  // no empieza en el pasado (el botón sale apagado)
  selected_ = first;
  clearRange();
  openDay(first);  // el editor va encadenado al panel de su primer día
  editor_ = std::make_unique<EventPanel>(app_, *this, first, 0, std::nullopt, last);
  layoutPanels();
  editor_->show();
  watchOutsideClicks(true);
}

void CalendarWindow::importPlan(const ImportPlan& p) {
  const Date d = p.draft.date;
  selected_ = d;
  showMonth(d.y, d.m);
  openDay(d);  // el editor va encadenado al panel de su día
  // Se importa desde el Explorador o el correo, que tapan el escritorio: el editor se pone delante, como una nota
  // nueva, hasta que pierde la activación.
  editor_ = std::make_unique<EventPanel>(app_, *this, d, p.targetId, p.draft);
  layoutPanels();
  editor_->show();
  watchOutsideClicks(true);
  importPanel_ = ImportPanel::Editor;
  DesktopLayer::raise(editor_->hwnd());
}

void CalendarWindow::closeEditor() {
  if (!editor_) return;
  // Si tenía el foco, pasa al panel de al lado (el del día o la lista): si no, Windows activaría cualquier otra.
  GlassWindow* slot = day_ ? static_cast<GlassWindow*>(day_.get()) : agenda_.get();
  if (slot && GetForegroundWindow() == editor_->hwnd()) SetForegroundWindow(slot->hwnd());
  editor_.reset();
  endImport(ImportPanel::Editor);
  watchOutsideClicks(anyPanel());
  layoutPanels();  // sin el editor, el panel del día puede volver a caber a la derecha
}

void CalendarWindow::closeDay() {
  closeEditor();
  if (!day_) return;
  day_.reset();
  watchOutsideClicks(anyPanel());
  releasePanelMemory();
}

void CalendarWindow::openAgenda() {
  closeDay();
  agenda_ = std::make_unique<AgendaPanel>(app_, *this);
  layoutPanels();
  agenda_->show();
  watchOutsideClicks(true);
}

void CalendarWindow::openAgendaInFront() {
  openAgenda();
  // Desde una notificación: la pantalla puede estar tapada por otras ventanas.
  SetForegroundWindow(agenda_->hwnd());
  DesktopLayer::raise(agenda_->hwnd());
}

void CalendarWindow::closeAgenda() {
  if (!agenda_) return;
  agenda_.reset();
  watchOutsideClicks(anyPanel());
  releasePanelMemory();
}

void CalendarWindow::editFromAgenda(const Date& d, uint64_t eventId) {
  selected_ = d;
  showMonth(d.y, d.m);
  openEditor(d, eventId);  // la lista sigue abierta: el editor va a su lado
}

void CalendarWindow::requestOpenDay(const Date& d) {
  PostMessageW(hwnd_, kOpenDayMsg, static_cast<WPARAM>(toDays(d)), 0);
}

// Pintar los paneles (sobre todo a 150 %) deja el montón crecido aunque se libere todo: se devuelve la memoria
// libre al sistema para que los paneles no ocupen memoria cuando no se usan.
void CalendarWindow::releasePanelMemory() { releaseFreeMemory(); }

bool CalendarWindow::closeTopPanel() {
  if (editor_) {
    closeEditor();
    return true;
  }
  if (day_) {
    closeDay();
    return true;
  }
  if (agenda_) {
    closeAgenda();
    return true;
  }
  return false;
}

void CalendarWindow::requestClose(Close which) { PostMessageW(hwnd_, kCloseMsg, static_cast<WPARAM>(which), 0); }

void CalendarWindow::layoutPanels() {
  GlassWindow* slot = day_ ? static_cast<GlassWindow*>(day_.get()) : agenda_.get();  // panel junto al calendario
  if (!slot) return;
  const float slotH = day_ ? day_->heightDip() : agenda_->heightDip();
  RECT cal;
  GetWindowRect(hwnd_, &cal);
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
  const float s = scale();
  const SIZE daySz{static_cast<LONG>(std::lround(kDayPanelW * s)), static_cast<LONG>(std::lround(slotH * s))};
  const SIZE evSz{static_cast<LONG>(std::lround(kEventPanelW * s)), static_cast<LONG>(std::lround(kEventPanelH * s))};
  const ChainRects r =
      chainPanels(cal, daySz, evSz, editor_ != nullptr, mi.rcWork, static_cast<int>(std::lround(kPanelGap * s)));
  slot->setRectPx(r.day);
  if (editor_) editor_->setRectPx(r.event);
}

void CalendarWindow::onDayChanged() { eventsChanged(); }  // nuevo "hoy"; el día abierto puede haber pasado

void CalendarWindow::reposition(const std::vector<MonitorInfo>& mons) {
  if (mons.empty()) return;
  const CalendarSettings& c = app_.state.settings.calendar;
  Placement p = c.place;
  clampCalendarSize(p);
  if (!c.placed) {
    const MonitorInfo* m = &mons[0];
    for (const auto& mi : mons)
      if (mi.primary) m = &mi;
    const float s = m->dpi / 96.f;
    const int workW = static_cast<int>((m->work.right - m->work.left) / s);
    p = {m->id, workW - p.w - static_cast<int>(kMarginNew), static_cast<int>(kMarginNew), p.w, p.h};
  }
  sizeW_ = static_cast<float>(p.w);
  sizeH_ = static_cast<float>(p.h);
  relayout();
  const Resolved r = resolvePlacement(p, mons);
  dpi_ = mons[r.monitorIndex].dpi;
  setRectPx(r.rect);
  dpi_ = GetDpiForWindow(hwnd_);
  layoutPanels();
}

void CalendarWindow::onDpiChanged() {
  // El tamaño se guarda en DIPs: al pasar a un monitor con otra escala se ajustan los píxeles.
  SetWindowPos(hwnd_, nullptr, 0, 0, static_cast<int>(std::lround(sizeW_ * scale())),
               static_cast<int>(std::lround(sizeH_ * scale())), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  layoutPanels();  // los paneles abiertos se recolocan y se miden con la nueva escala
}

void CalendarWindow::relayout() { layout_ = computeCalendarLayout(sizeW_, sizeH_, paletteOpen_); }

void CalendarWindow::resizeTo(float w, float h) {
  if (w == sizeW_ && h == sizeH_) return;
  sizeW_ = w;
  sizeH_ = h;
  SetWindowPos(hwnd_, nullptr, 0, 0, static_cast<int>(std::lround(w * scale())),
               static_cast<int>(std::lround(h * scale())), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
  relayout();
  layoutPanels();  // el panel del día toma la altura del calendario como referencia
  invalidate();
}

void CalendarWindow::showMonth(int y, int m) {
  viewY_ = y;
  viewM_ = m;
  invalidate();
}

void CalendarWindow::onClick(float x, float y, bool shift) {
  const CalHitResult hit = hitCalendar(layout_, x, y);
  if (paletteOpen_ && hit.kind != CalHit::Swatch && hit.kind != CalHit::ColorDot) {
    paletteOpen_ = false;  // un clic fuera de la paleta la cierra
    relayout();
    invalidate();
    if (hit.kind != CalHit::Cell && hit.kind != CalHit::Close && hit.kind != CalHit::Today &&
        hit.kind != CalHit::AllEvents)
      return;
  }
  switch (hit.kind) {
    case CalHit::ColorDot:
      paletteOpen_ = !paletteOpen_;
      relayout();
      invalidate();
      break;
    case CalHit::Swatch:
      app_.state.settings.calendar.color = kWidgetColors[static_cast<size_t>(hit.index)];
      paletteOpen_ = false;
      relayout();
      app_.widgetSettingsChanged();  // guarda
      refresh();
      break;
    case CalHit::Prev: {
      const Date d = addMonths(viewY_, viewM_, -1);
      showMonth(d.y, d.m);
      break;
    }
    case CalHit::Next: {
      const Date d = addMonths(viewY_, viewM_, 1);
      showMonth(d.y, d.m);
      break;
    }
    case CalHit::Today:  // vuelve al mes actual y selecciona hoy
      selected_ = localToday();
      showMonth(selected_.y, selected_.m);
      break;
    case CalHit::AllEvents:
      if (hasRange_) newRangeEvent();  // con un rango elegido, el botón es "+ Evento"
      else if (agenda_) closeAgenda();  // el mismo botón abre y cierra la lista
      else openAgenda();
      break;
    case CalHit::ClearRange:
      if (hasRange_) clearRange();
      break;
    case CalHit::Close:
      app_.requestToggleCalendar();  // destruye esta ventana: fuera de su propio mensaje
      break;
    case CalHit::Cell: {
      const Date d = cellDate(viewY_, viewM_, hit.index);
      if (shift) {  // Mayús+clic: rango desde el día seleccionado
        rangeA_ = selected_;
        rangeB_ = d;
        hasRange_ = rangeA_ != rangeB_;
        invalidate();
        break;
      }
      hasRange_ = false;  // un clic normal quita el rango
      selected_ = d;
      if (selected_.m != viewM_ || selected_.y != viewY_) {
        showMonth(selected_.y, selected_.m);
      } else {  // arrastrando a otro día se elige un rango
        cellPressed_ = true;
        anchor_ = d;
        SetCapture(hwnd_);
      }
      invalidate();
      break;
    }
    case CalHit::Resize:
      pressed_ = resizing_ = true;
      dragging_ = false;
      GetCursorPos(&pressCursor_);
      startW_ = sizeW_;
      startH_ = sizeH_;
      SetCapture(hwnd_);
      break;
    case CalHit::Drag: {
      pressed_ = true;
      dragging_ = resizing_ = false;
      GetCursorPos(&pressCursor_);
      RECT wr;
      GetWindowRect(hwnd_, &wr);
      pressWindow_ = {wr.left, wr.top};
      SetCapture(hwnd_);
      break;
    }
    case CalHit::None:
      break;
  }
}

void CalendarWindow::finishDrag() {
  const bool changed = dragging_ || resizing_;
  pressed_ = dragging_ = resizing_ = false;
  if (!changed) return;
  RECT wr;
  GetWindowRect(hwnd_, &wr);
  app_.calendarMoved(wr, static_cast<int>(std::lround(sizeW_)), static_cast<int>(std::lround(sizeH_)));
}

LRESULT CalendarWindow::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
  handled = true;
  switch (msg) {
    case WM_LBUTTONDOWN: {
      SetFocus(hwnd_);
      const auto p = dip(lp);
      onClick(p.x, p.y, (wp & MK_SHIFT) != 0);  // el estado de Mayús de este clic, no el de ahora
      return 0;
    }
    case WM_LBUTTONDBLCLK: {  // doble clic en un día: su panel de eventos
      // El primer clic ya seleccionó el día (y quizá cambió de mes): se abre ese, no la celda que quede debajo.
      const auto p = dip(lp);
      if (hitCalendar(layout_, p.x, p.y).kind == CalHit::Cell) openDay(selected_);
      else onClick(p.x, p.y);
      return 0;
    }
    case kCloseMsg:
      switch (static_cast<Close>(wp)) {
        case Close::Top: closeTopPanel(); break;
        case Close::Day: closeDay(); break;
        case Close::Editor: closeEditor(); break;
        case Close::Agenda: closeAgenda(); break;
      }
      return 0;
    case kOpenDayMsg: {  // desde la lista de todos los eventos
      const Date d = fromDays(static_cast<int64_t>(wp));
      selected_ = d;
      showMonth(d.y, d.m);
      openDay(d);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (cellPressed_) {
        const auto p = dip(lp);
        const CalHitResult h = hitCalendar(layout_, p.x, p.y);
        if (h.kind == CalHit::Cell) {
          const Date d = cellDate(viewY_, viewM_, h.index);
          const bool had = hasRange_;
          const Date before = rangeB_;
          rangeA_ = anchor_;
          rangeB_ = d;
          hasRange_ = d != anchor_;
          if (had != hasRange_ || before != rangeB_) invalidate();
        }
      } else if (pressed_ && resizing_) {
        POINT c;
        GetCursorPos(&c);
        const float w = std::round(startW_ + (c.x - pressCursor_.x) / scale());
        const float h = std::round(startH_ + (c.y - pressCursor_.y) / scale());
        resizeTo(std::clamp(w, static_cast<float>(kCalW), static_cast<float>(kCalMaxW)),
                 std::clamp(h, static_cast<float>(kCalH), static_cast<float>(kCalMaxH)));
      } else if (pressed_) {
        POINT c;
        GetCursorPos(&c);
        const int dx = c.x - pressCursor_.x, dy = c.y - pressCursor_.y;
        if (!dragging_ && (std::abs(dx) > GetSystemMetrics(SM_CXDRAG) || std::abs(dy) > GetSystemMetrics(SM_CYDRAG)))
          dragging_ = true;
        if (dragging_) {
          RECT wr;
          GetWindowRect(hwnd_, &wr);
          const int x = pressWindow_.x + dx, y = pressWindow_.y + dy;
          // Alinear al arrastrar: con los bordes de las notas cercanas.
          const SnapOffset s = app_.snapOffset({x, y, x + wr.right - wr.left, y + wr.bottom - wr.top}, 0, hwnd_);
          SetWindowPos(hwnd_, nullptr, x + s.dx, y + s.dy, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
          layoutPanels();  // los paneles acompañan al calendario
        }
      }
      return 0;
    case WM_LBUTTONUP:
      if (pressed_ || cellPressed_) ReleaseCapture();  // WM_CAPTURECHANGED termina el arrastre
      return 0;
    case WM_CAPTURECHANGED:
      cellPressed_ = false;
      if (pressed_) finishDrag();
      return 0;
    case WM_DROPFILES: {  // se importa el primer .ics o .eml soltado
      auto drop = reinterpret_cast<HDROP>(wp);
      std::wstring path;
      const UINT n = DragQueryFileW(drop, 0xFFFFFFFF, nullptr, 0);
      for (UINT i = 0; i < n && path.empty(); ++i) {
        std::wstring f(DragQueryFileW(drop, i, nullptr, 0) + 1, L'\0');
        f.resize(DragQueryFileW(drop, i, f.data(), static_cast<UINT>(f.size())));
        const size_t dot = f.find_last_of(L'.');
        const std::wstring ext = dot == std::wstring::npos ? L"" : f.substr(dot);
        if (CompareStringOrdinal(ext.c_str(), -1, L".ics", -1, TRUE) == CSTR_EQUAL ||
            CompareStringOrdinal(ext.c_str(), -1, L".eml", -1, TRUE) == CSTR_EQUAL)
          path = f;
      }
      DragFinish(drop);
      if (!path.empty()) app_.importFile(path);
      return 0;
    }
    case WM_MOUSEWHEEL: {
      const Date d = addMonths(viewY_, viewM_, GET_WHEEL_DELTA_WPARAM(wp) > 0 ? -1 : 1);
      showMonth(d.y, d.m);
      return 0;
    }
    case WM_SETCURSOR: {
      POINT pt;
      GetCursorPos(&pt);
      ScreenToClient(hwnd_, &pt);
      const CalHit k = hitCalendar(layout_, pt.x / scale(), pt.y / scale()).kind;
      const LPCWSTR cur = k == CalHit::Drag ? IDC_SIZEALL : k == CalHit::Resize ? IDC_SIZENWSE : IDC_ARROW;
      SetCursor(LoadCursorW(nullptr, cur));
      return TRUE;
    }
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE && paletteOpen_) {
        paletteOpen_ = false;
        relayout();
        invalidate();
        return 0;
      }
      if (wp == VK_ESCAPE && hasRange_) {
        clearRange();
        return 0;
      }
      if (wp == VK_ESCAPE && closeTopPanel()) return 0;
      break;
  }
  handled = false;
  return 0;
}

void CalendarWindow::paint(float, float) {
  Renderer& r = Renderer::get();
  const Settings& s = app_.state.settings;
  const float a = Renderer::alphaFor(s);
  const uint32_t col = color();
  const CalendarLayout& L = layout_;
  const Date today = localToday();

  r.drawSheet(L.sheet, col, s, a, focused());
  r.drawColorDot(L.colorDot, col, a);
  r.drawIcon(kIconPrev, L.prev, a);
  r.drawText(monthTitle(viewY_, viewM_), L.title, TextStyle::Title, white(a), DWRITE_TEXT_ALIGNMENT_CENTER);
  r.drawIcon(kIconNext, L.next, a);
  r.strokeRounded({L.today.l, L.today.t + 1, L.today.r, L.today.b - 1}, 4.f, white(0.45f * a), 1.f);
  r.drawText(L"Hoy", L.today, TextStyle::Small, white(0.9f * a), DWRITE_TEXT_ALIGNMENT_CENTER);
  r.drawIcon(kIconClose, L.close, a);

  const float k = L.textScale;  // al agrandar el calendario, los números y las letras crecen con las celdas
  for (int i = 0; i < 7; ++i) {
    const RectF cell{L.weekdays.l + i * L.cellW, L.weekdays.t, L.weekdays.l + (i + 1) * L.cellW, L.weekdays.b};
    r.drawText(kWeekdays[i], cell, TextStyle::Small, white(0.65f * a), DWRITE_TEXT_ALIGNMENT_CENTER, false,
               kSmallSize * k);
  }

  // Tramos por fila de un rango de días [first, last] visible en la cuadrícula: (primera celda, última celda).
  const int64_t gridDay0 = toDays(cellDate(viewY_, viewM_, 0));
  auto rowSpans = [&](const Date& first, const Date& last, auto&& fn) {
    const int a0 = static_cast<int>(std::max<int64_t>(0, toDays(first) - gridDay0));
    const int b0 = static_cast<int>(std::min<int64_t>(41, toDays(last) - gridDay0));
    for (int i = a0; i <= b0;) {
      const int end = std::min(b0, i / 7 * 7 + 6);
      fn(i, end);
      i = end + 1;
    }
  };
  if (hasRange_) {  // el rango elegido: una franja clara por fila, por debajo de los números
    rowSpans(rangeFirst(), rangeLast(), [&](int i, int j) {
      r.fillRounded({L.cells[i].l + 1, L.cells[i].t + 1, L.cells[j].r - 1, L.cells[j].b - 1}, 6.f * k,
                    white(0.22f * a));
    });
  }

  for (int i = 0; i < 42; ++i) {
    const Date d = cellDate(viewY_, viewM_, i);
    const RectF& cell = L.cells[i];
    const RectF box = inset(cell, 3 * k, 2 * k);
    const bool isToday = d == today, other = d.m != viewM_, past = d < today;
    if (isToday) r.fillRounded(box, 4.f, white(0.95f * a));
    if (d == selected_) r.strokeRounded(box, 4.f, white(a), 1.2f);
    // Hoy: número en un tono oscuro del color del calendario, que se lee sobre el recuadro blanco.
    // Los días que ya han pasado, apagados (y aún más si son de otro mes).
    const float dim = other ? (past ? 0.28f : kDoneAlpha * 0.8f) : (past ? 0.45f : 1.f);
    const D2D1_COLOR_F text = isToday ? rgbColor(darkShade(col), a) : white(dim * a);
    const bool marked = hasActiveSingleDayEvents(app_.events, d);  // días con eventos: número en seminegrita y barrita de color
    r.drawText(std::to_wstring(d.d), {cell.l, cell.t, cell.r, cell.b - 3 * k}, TextStyle::Body, text,
               DWRITE_TEXT_ALIGNMENT_CENTER, isToday || marked, kBodySize * k);
    if (marked) {
      const float cx = (cell.l + cell.r) / 2, cy = cell.b - 6.f * k, hw = 6.f * k, hh = 1.25f * k;
      const D2D1_COLOR_F bar = isToday ? rgbColor(darkShade(col), a)
                                       : rgbColor(eventMarkColor(col), (past || other ? 0.5f : 1.f) * a);
      r.fillRect({cx - hw, cy - hh, cx + hw, cy + hh}, bar);
    }
  }

  // Eventos de varios días: una franja fina de color que une sus días, bajo los números (con los extremos
  // redondeados en el primer y el último día; si cambia de semana, sigue en la fila siguiente).
  for (const Event* e : activeMultiDayEvents(app_.events, cellDate(viewY_, viewM_, 0), cellDate(viewY_, viewM_, 41))) {
    const Date last = lastDay(*e);
    rowSpans(e->date, last, [&](int i, int j) {
      const Date di = cellDate(viewY_, viewM_, i), dj = cellDate(viewY_, viewM_, j);
      const float l = L.cells[i].l + (di == e->date ? 6.f * k : 0.f), rr = L.cells[j].r - (dj == last ? 6.f * k : 0.f);
      const float y = L.cells[i].b - 2.5f * k;
      const bool faded = last < today;
      r.fillRounded({l, y - 1.25f * k, rr, y + 1.25f * k}, 1.25f * k,
                    rgbColor(eventMarkColor(col), (faded ? 0.5f : 1.f) * a));
    });
  }

  std::wstring status;
  if (hasRange_) {
    const Date f = rangeFirst(), l = rangeLast();
    const int n = daysBetween(f, l) + 1;
    status = formatDmy(f).substr(0, 5) + L" – " + formatDmy(l).substr(0, 5) + L" · " + std::to_wstring(n) + L" días";
  } else {
    status = formatDmy(selected_) + L" · " + dayEventsSummary(app_.events, selected_);
  }
  const float statusR = hasRange_ ? L.clearRange.l - 2 : L.allEvents.l - 4;
  r.drawText(status, {L.status.l, L.status.t, statusR, L.status.b}, TextStyle::Small, white(0.85f * a));
  if (hasRange_) {
    // "+ Evento": apagado si el rango empieza en un día pasado. La × quita el rango.
    const float on = canAddEventsOn(rangeFirst(), today) ? 1.f : 0.4f;
    r.fillRounded(L.allEvents, 4.f, white(0.22f * on * a));
    r.strokeRounded(L.allEvents, 4.f, white(0.6f * on * a), 1.f);
    r.drawText(L"+ Evento", L.allEvents, TextStyle::Small, white(on * a), DWRITE_TEXT_ALIGNMENT_CENTER);
    r.drawIcon(kIconSmallX, L.clearRange, a);
  } else {
    r.fillRounded(L.allEvents, 4.f, white((agenda_ ? 0.28f : 0.12f) * a));  // más claro con la lista abierta
    r.strokeRounded(L.allEvents, 4.f, white(0.45f * a), 1.f);
    r.drawText(L"Ver todos", L.allEvents, TextStyle::Small, white(0.95f * a), DWRITE_TEXT_ALIGNMENT_CENTER);
  }

  // Esquina de redimensionar, como en las notas (con rectángulos: no retienen memoria como las figuras suavizadas)
  const RectF& g = L.resize;
  r.fillRect({g.r - 5, g.b - 13, g.r - 3, g.b - 3}, white(0.7f * a));
  r.fillRect({g.r - 13, g.b - 5, g.r - 3, g.b - 3}, white(0.7f * a));

  if (paletteOpen_) {  // encima de todo: recuadro oscuro con los 16 colores
    r.fillRounded(L.palette, 6.f, D2D1::ColorF(0.1f, 0.12f, 0.15f, 0.85f * a));
    r.strokeRounded(L.palette, 6.f, white(0.35f * a), 1.f);
    r.drawSwatches(L.swatches, col, a);
  }
}
