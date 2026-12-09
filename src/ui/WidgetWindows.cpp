#include "ui/WidgetWindows.h"

#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "model/ClockFace.h"
#include "platform/Clock.h"
#include "ui/Renderer.h"

namespace {

constexpr UINT kMenuStyle = 1;  // 1..n: variantes
constexpr UINT kMenuOption = 10, kMenuOption2 = 11, kMenuOption3 = 12;
constexpr UINT kMenuSettings = 20, kMenuHide = 21;
constexpr UINT kMenuCancelEvent = 30;
constexpr UINT_PTR kPulseTimer = 2;  // latido del próximo evento
constexpr float kFirstRow = 37.f, kRowStep = 40.f;  // filas del próximo evento (DIP)
constexpr int kTickSlack = 15;

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

void addChoice(HMENU m, UINT id, bool checked, const wchar_t* text) {
  AppendMenuW(m, MF_STRING | (checked ? MF_CHECKED : MF_UNCHECKED), id, text);
}

void addCommon(HMENU m, const wchar_t* hide) {
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kMenuSettings, L"Configuración…");
  AppendMenuW(m, MF_STRING, kMenuHide, hide);
}

}  // namespace

// ---------- Fecha ----------

DateWindow::DateWindow(App& app) : WidgetWindow(app, L"Fecha") {}
Placement& DateWindow::place() { return app_.state.settings.date.place; }
bool& DateWindow::placed() { return app_.state.settings.date.placed; }

float DateWindow::defaultWidth() const {
  const auto s = static_cast<DateStyle>(app_.state.settings.date.style);
  return s == DateStyle::BigDay ? 340.f : 520.f;
}
float DateWindow::minWidth() const { return 200.f; }
float DateWindow::maxWidth() const { return 1400.f; }
float DateWindow::heightFor(float width) const {
  const DateSettings& d = app_.state.settings.date;
  return dateHeight(static_cast<DateStyle>(d.style), width, d.time);
}

void DateWindow::draw(Renderer& r, float wDip, float hDip) {
  const DateSettings& d = app_.state.settings.date;
  DateLook look;
  look.style = static_cast<DateStyle>(d.style);
  look.time = d.time;
  look.h24 = app_.state.settings.clock.h24;  // mismo formato que el reloj
  look.font = d.font;
  look.color = d.color;
  SYSTEMTIME now;
  GetLocalTime(&now);
  drawDate(r, look, {0, 0, wDip, hDip}, now);
}

int DateWindow::msToNextTick() const {
  if (!app_.state.settings.date.time) return static_cast<int>(msToNextMidnight());
  SYSTEMTIME now;
  GetLocalTime(&now);
  return ::msToNextTick(now.wSecond, now.wMilliseconds, false);
}

void DateWindow::buildMenu(HMENU m) {
  const DateSettings& d = app_.state.settings.date;
  const wchar_t* names[kDateStyles] = {L"Espaciado", L"Día grande", L"Una línea"};
  for (int i = 0; i < kDateStyles; ++i) addChoice(m, kMenuStyle + i, d.style == i, names[i]);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  addChoice(m, kMenuOption, d.time, L"Mostrar la hora");
  addCommon(m, L"Ocultar fecha");
}

void DateWindow::onMenu(UINT id) {
  DateSettings& d = app_.state.settings.date;
  if (id >= kMenuStyle && id < kMenuStyle + kDateStyles) d.style = static_cast<int>(id - kMenuStyle);
  else if (id == kMenuOption) d.time = !d.time;
  else if (id == kMenuSettings) return app_.openWidgetSettings(WidgetTab::Date);
  else if (id == kMenuHide) return app_.requestToggleWidget(WidgetTab::Date);
  app_.widgetSettingsChanged();
}

// ---------- Monitor del sistema ----------

constexpr ULONGLONG kProcessesEveryMs = 5000;

MonitorWindow::MonitorWindow(App& app) : WidgetWindow(app, L"Monitor del sistema"), tip_(app.inst) {
  last_ = stats_.sample(app_.state.settings.monitor.drives);  // primera lectura: base para la siguiente
  syncVolume();
}

MonitorStyle MonitorWindow::style() const { return static_cast<MonitorStyle>(app_.state.settings.monitor.style); }
Placement& MonitorWindow::place() { return app_.state.settings.monitor.place; }
bool& MonitorWindow::placed() { return app_.state.settings.monitor.placed; }

float MonitorWindow::defaultWidth() const {
  switch (style()) {
    case MonitorStyle::Full: return 260.f;
    case MonitorStyle::Line: return 460.f;
    default: return 230.f;
  }
}
float MonitorWindow::minWidth() const { return style() == MonitorStyle::Line ? 260.f : 170.f; }
float MonitorWindow::maxWidth() const { return style() == MonitorStyle::Line ? 1000.f : 620.f; }

float MonitorWindow::heightFor(float width) const {
  const MonitorSettings& m = app_.state.settings.monitor;
  float h = monitorHeight(style(), width, m.drives.size(), m.processes);
  if (style() == MonitorStyle::Full && volume_) h += width * 30.f / 260.f;  // fila del volumen
  return h;
}

void MonitorWindow::syncVolume() {
  const MonitorSettings& m = app_.state.settings.monitor;
  const bool want = m.volume && style() == MonitorStyle::Full;
  if (want && !volume_) {
    // Se queda aunque no haya altavoz ("Sin audio"): Windows avisará cuando se conecte uno.
    volume_ = std::make_unique<AudioVolume>(app_.msgWindow(), App::kVolumeMsg);
    if (!volume_->ok()) volume_.reset();
  } else if (!want && volume_) {
    volume_.reset();  // suelta el audio de Windows
  }
}

void MonitorWindow::volumeChanged() { render(); }

void MonitorWindow::audioDevicesChanged() {
  if (!volume_) return;
  volume_->rebind();
  render();
}

int MonitorWindow::msToNextTick() const { return app_.state.settings.monitor.interval * 1000; }

void MonitorWindow::onTick() {
  syncVolume();
  // Los procesos, cada 5 s como mucho aunque el monitor vaya a 1 o 2 s: medirlos cuesta tanto como todo lo demás.
  const MonitorSettings& m = app_.state.settings.monitor;
  const ULONGLONG now = GetTickCount64();
  const bool due = m.processes && (procAt_ == 0 || now - procAt_ >= kProcessesEveryMs - 500);
  last_ = stats_.sample(m.drives, due);
  if (due) {
    top_ = last_.top;
    procAt_ = now;
  } else if (!m.processes && procAt_) {
    top_ = {};
    procAt_ = 0;
    stats_.forgetProcesses();
  }
  last_.top = top_;
  if (!wantsHover()) onHoverEnd();  // opción apagada o estilo "Una línea"
  else if (due && tip_.visible()) showTip();  // el popup sigue a la fila: datos nuevos
  hist_.cpu.push(static_cast<float>(last_.cpu));
  hist_.mem.push(static_cast<float>(last_.mem));
  hist_.disk.push(static_cast<float>(std::max(0, last_.disk)));
  hist_.net.push(static_cast<float>(last_.netDown) / 1000.f);  // Kb/s (la gráfica se escala a su máximo)
  hist_.netUp.push(static_cast<float>(last_.netUp) / 1000.f);
}

void MonitorWindow::draw(Renderer& r, float wDip, float hDip) {
  const MonitorSettings& m = app_.state.settings.monitor;
  MonitorLook look;
  look.style = style();
  look.face = glassFor(m.color);
  look.alpha = 1.f - std::clamp(m.transparency, 0, 100) / 100.f;
  look.background = m.background;
  look.processes = m.processes;
  if (volume_) {
    look.volume = volume_->hasDevice() ? volume_->level() : 0;
    look.muted = volume_->muted();
    look.noAudio = !volume_->hasDevice();
  }
  drawMonitor(r, look, last_, hist_, {0, 0, wDip, hDip});
}

bool MonitorWindow::onVolumeBar(float x, float y) const {
  if (!volume_ || !volume_->hasDevice()) return false;
  const RectF bar = monitorVolumeBar({0, 0, widthDip_, heightFor(widthDip_)}, app_.state.settings.monitor.processes);
  return y >= bar.t - 9 && y <= bar.b + 9 && x >= bar.l - 8 && x <= bar.r + 8;
}

// La barra del volumen se arrastra (o se pulsa): el widget no se mueve. Windows avisa del cambio y se repinta.
bool MonitorWindow::beginDragAt(float x, float y) {
  if (!onVolumeBar(x, y)) return false;
  dragTo(x, y);
  return true;
}

void MonitorWindow::dragTo(float x, float) {
  if (!volume_) return;
  const RectF bar = monitorVolumeBar({0, 0, widthDip_, heightFor(widthDip_)}, app_.state.settings.monitor.processes);
  volume_->setLevel(static_cast<int>(std::lround((x - bar.l) / bar.width() * 100)));
}

LPCWSTR MonitorWindow::cursorAt(float x, float y) const { return onVolumeBar(x, y) ? IDC_HAND : nullptr; }

bool MonitorWindow::wantsHover() const {
  return app_.state.settings.monitor.processes && style() != MonitorStyle::Line;
}

const ProcessUsage* MonitorWindow::processAt(float x, float y, int& list, int& row) const {
  const MonitorSettings& m = app_.state.settings.monitor;
  if (!wantsHover() ||
      !monitorProcessAt(style(), {0, 0, widthDip_, heightFor(widthDip_)}, m.drives.size(), x, y, list, row))
    return nullptr;
  const std::vector<ProcessUsage>& v = list == 0 ? top_.cpu : top_.mem;
  return row < static_cast<int>(v.size()) ? &v[static_cast<size_t>(row)] : nullptr;
}

void MonitorWindow::onHover(float x, float y) {
  int list = -1, row = -1;
  if (!processAt(x, y, list, row)) return;
  tipList_ = list;
  tipRow_ = row;
  GetCursorPos(&tipCursor_);
  showTip();
}

void MonitorWindow::onHoverMove(float x, float y) {
  if (!tip_.visible()) return;
  int list = -1, row = -1;
  if (!processAt(x, y, list, row) || list != tipList_ || row != tipRow_) onHoverEnd();
}

void MonitorWindow::onHoverEnd() {
  tip_.hide();
  tipList_ = tipRow_ = -1;
}

void MonitorWindow::showTip() {
  const std::vector<ProcessUsage>& v = tipList_ == 0 ? top_.cpu : top_.mem;
  if (tipRow_ < 0 || tipRow_ >= static_cast<int>(v.size())) return onHoverEnd();
  const ProcessUsage& p = v[static_cast<size_t>(tipRow_)];
  if (p.pid != detailsPid_ || p.fullName != detailsName_) {  // solo al cambiar de proceso
    details_ = SystemStats::processDetails(p.pid, p.fullName);
    detailsPid_ = p.pid;
    detailsName_ = p.fullName;
  }
  std::vector<std::wstring> lines{p.fullName};
  if (!details_.description.empty() && details_.description != p.name) lines.push_back(details_.description);
  if (!details_.path.empty()) lines.push_back(details_.path);
  std::wstring use = L"CPU " + formatCpuTenths(p.cpuTenths) + L" · Memoria " + formatMemory(p.mem);
  const std::wstring share = memoryPercent(p.mem, last_.memTotal);
  if (!share.empty()) use += L" (" + share + L")";
  lines.push_back(use);
  lines.push_back(p.count > 1 ? std::to_wstring(p.count) + L" procesos con este nombre (sumados)"
                              : L"PID " + std::to_wstring(p.pid));
  tip_.show(lines, tipCursor_);
}

void MonitorWindow::buildMenu(HMENU m) {
  const MonitorSettings& s = app_.state.settings.monitor;
  const wchar_t* names[kMonitorStyles] = {L"Completo con gráficas", L"Barras", L"Anillos", L"Una línea"};
  for (int i = 0; i < kMonitorStyles; ++i) addChoice(m, kMenuStyle + i, s.style == i, names[i]);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  addChoice(m, kMenuOption, s.interval == 1, L"Actualizar cada segundo");
  addChoice(m, kMenuOption2, s.interval == 2, L"Actualizar cada 2 segundos");
  addChoice(m, kMenuOption3, s.interval == 5, L"Actualizar cada 5 segundos");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  if (style() == MonitorStyle::Full) addChoice(m, kMenuOption3 + 1, s.volume, L"Mostrar el volumen");
  addChoice(m, kMenuOption3 + 2, s.processes, L"Mostrar procesos");
  addCommon(m, L"Ocultar monitor");
}

void MonitorWindow::onMenu(UINT id) {
  MonitorSettings& s = app_.state.settings.monitor;
  if (id >= kMenuStyle && id < kMenuStyle + kMonitorStyles) s.style = static_cast<int>(id - kMenuStyle);
  else if (id == kMenuOption) s.interval = 1;
  else if (id == kMenuOption2) s.interval = 2;
  else if (id == kMenuOption3) s.interval = 5;
  else if (id == kMenuOption3 + 1) s.volume = !s.volume;
  else if (id == kMenuOption3 + 2) s.processes = !s.processes;
  else if (id == kMenuSettings) return app_.openWidgetSettings(WidgetTab::Monitor);
  else if (id == kMenuHide) return app_.requestToggleWidget(WidgetTab::Monitor);
  app_.widgetSettingsChanged();
}

// ---------- Próximo evento ----------

NextEventWindow::NextEventWindow(App& app) : WidgetWindow(app, L"Próximo evento") {}
Placement& NextEventWindow::place() { return app_.state.settings.nextEvent.place; }
bool& NextEventWindow::placed() { return app_.state.settings.nextEvent.placed; }
float NextEventWindow::heightFor(float width) const {
  (void)width;  // texto de tamaño fijo: ensanchar solo deja sitio a títulos más largos
  return app_.state.settings.nextEvent.count == 3 ? 160.f : 80.f;
}

RectF NextEventWindow::colorDot(float) const {
  const float u = 1.f;
  return {8 * u, 7 * u, 22 * u, 21 * u};
}

// Dos filas de 8 que tapan el contenido (el alto mínimo del widget no da para más filas).
std::vector<RectF> NextEventWindow::swatches(float wDip, float hDip) const {
  const float u = 1.f, gap = 5 * u, top = colorDot(wDip).b + 4 * u;
  const float size = std::min((wDip - 16 * u - 7 * gap) / 8, (hDip - top - 6 * u - gap) / 2);
  const float left = (wDip - (8 * size + 7 * gap)) / 2;
  std::vector<RectF> out;
  for (size_t i = 0; i < kWidgetColors.size(); ++i) {
    const float x = left + static_cast<float>(i % 8) * (size + gap), y = top + static_cast<float>(i / 8) * (size + gap);
    out.push_back({x, y, x + size, y + size});
  }
  return out;
}

void NextEventWindow::draw(Renderer& r, float wDip, float hDip) {
  const Settings& s = app_.state.settings;
  const float u = 1.f, pad = 10 * u;  // tamaños fijos en DIP, sea cual sea el ancho
  const RectF a{0, 0, wDip, hDip};
  const float al = Renderer::alphaFor(s);  // la transparencia de las notas y el calendario
  const uint32_t col = s.nextEvent.color;
  r.fillRounded(a, 8 * u, rgbColor(glassFor(col), al));
  r.strokeRounded(a, 8 * u, white(0.45f * al), 1.f);
  const RectF dot = colorDot(wDip);
  const float dcx = (dot.l + dot.r) / 2, dcy = (dot.t + dot.b) / 2, dr = dot.width() / 2 - 1;
  r.fillEllipse(dcx, dcy, dr, rgbColor(col, 1.f));
  r.strokeEllipse(dcx, dcy, dr, 1.f, white(0.7f));
  if (paletteOpen_) {
    const auto sws = swatches(wDip, hDip);
    for (size_t i = 0; i < sws.size(); ++i) {
      const RectF& sw = sws[i];
      const float cx = (sw.l + sw.r) / 2, cy = (sw.t + sw.b) / 2, rad = sw.width() / 2;
      r.fillEllipse(cx, cy, rad, rgbColor(kWidgetColors[i], 1.f));
      r.strokeEllipse(cx, cy, rad - 0.5f, kWidgetColors[i] == col ? 2.f : 1.f, white(kWidgetColors[i] == col ? 1.f : 0.7f));
    }
    r.drawText(L"Color", {dot.r + 6 * u, 6 * u, wDip - pad, 22 * u}, TextStyle::Body, white(0.8f),
               DWRITE_TEXT_ALIGNMENT_LEADING, false, 12 * u);
    return;
  }
  const Date today = localToday();
  if (seenDay_ != today) {  // otro día: sus eventos vuelven a avisar
    seen_.clear();
    seenDay_ = today;
  }
  const auto list = shown();
  bool anyBlink = false;
  for (const Event* e : list) anyBlink = anyBlink || blinks(*e);
  syncPulse(anyBlink);
  r.drawText(list.size() > 1 ? L"Próximos eventos" : L"Próximo evento", {dot.r + 6 * u, 6 * u, wDip - pad, 22 * u},
             TextStyle::Body, white(0.85f), DWRITE_TEXT_ALIGNMENT_LEADING, false, 12.5f * u);
  if (list.empty()) {
    r.drawText(L"Sin eventos próximos", {pad, 26 * u, wDip - pad, 48 * u}, TextStyle::Body, white(0.9f),
               DWRITE_TEXT_ALIGNMENT_LEADING, false, 14 * u);
    return;
  }
  float y = kFirstRow * u;
  for (const Event* e : list) {
    if (level_ > 0 && blinks(*e)) {  // destello: la fila se ilumina con el color del widget y vuelve a apagarse
      const RectF row{5 * u, y - 3 * u, wDip - 5 * u, y + 37 * u};
      r.fillRounded(row, 6 * u, rgbColor(col, 0.75f * level_));
      r.fillRounded(row, 6 * u, white(0.22f * level_));
      r.strokeRounded(row, 6 * u, white(0.95f * level_), 1.5f);
    }
    r.drawText(e->title, {pad, y + 1 * u, wDip - pad, y + 19 * u}, TextStyle::Body, white(1), DWRITE_TEXT_ALIGNMENT_LEADING,
               true, 13 * u);
    const std::wstring when = eventWhen(*e, today);
    r.drawText(when, {pad, y + 19 * u, wDip - pad, y + 35 * u}, TextStyle::Body, white(0.75f),
               DWRITE_TEXT_ALIGNMENT_LEADING, false, 11 * u);
    y += kRowStep * u;
  }
}

// Al empezar el siguiente evento de hoy (sale de la lista) o a medianoche ("en 2 días" pasa a "mañana").
int NextEventWindow::msToNextTick() const {
  SYSTEMTIME now;
  GetLocalTime(&now);
  const int minutes = minutesToNextChange(app_.events, {now.wYear, now.wMonth, now.wDay}, now.wHour * 60 + now.wMinute);
  return std::max(1000, minutes * 60000 - now.wSecond * 1000 - now.wMilliseconds + kTickSlack);
}

// El punto abre y cierra la paleta; con ella abierta, un clic elige color (o la cierra). Si no, la lista de eventos.
void NextEventWindow::onClickAt(float x, float y) {
  const float w = widthDip_, h = heightFor(widthDip_);
  if (colorDot(w).contains(x, y)) {
    paletteOpen_ = !paletteOpen_;
    return render();
  }
  if (paletteOpen_) {
    const auto sw = swatches(w, h);
    for (size_t i = 0; i < sw.size(); ++i)
      if (sw[i].contains(x, y)) {
        app_.state.settings.nextEvent.color = kWidgetColors[i];
        app_.markDirty();
      }
    paletteOpen_ = false;
    return render();
  }
  // Visto: los eventos de hoy que enseña dejan de latir. Y se abre la lista de todos los eventos.
  for (const Event* e : shown())
    if (blinks(*e)) seen_.push_back(e->id);
  render();
  app_.showAgendaFromNotice();
}

std::vector<const Event*> NextEventWindow::shown() const {
  SYSTEMTIME now;
  GetLocalTime(&now);
  return nextEvents(app_.events, {now.wYear, now.wMonth, now.wDay}, now.wHour * 60 + now.wMinute,
                    static_cast<size_t>(app_.state.settings.nextEvent.count));
}

int NextEventWindow::rowAt(float yDip) const {
  const float u = 1.f;
  const int i = static_cast<int>(std::floor((yDip - (kFirstRow - 3) * u) / (kRowStep * u)));
  return i >= 0 && i < static_cast<int>(shown().size()) ? i : -1;
}

bool NextEventWindow::blinks(const Event& e) const {
  return e.date == seenDay_ && std::find(seen_.begin(), seen_.end(), e.id) == seen_.end();
}

void NextEventWindow::syncPulse(bool want) {
  if (want == pulsing_) return;
  pulsing_ = want;
  level_ = 0.f;
  if (want) {
    pulseStart_ = GetTickCount64();
    SetTimer(hwnd_, kPulseTimer, kPulseFrameMs, nullptr);
  } else {
    KillTimer(hwnd_, kPulseTimer);
  }
}

// Un fotograma del destello. Tapado por otras ventanas: no pinta y espera al siguiente destello.
void NextEventWindow::onTimer(UINT_PTR id) {
  if (id != kPulseTimer) return;
  KillTimer(hwnd_, kPulseTimer);
  if (!pulsing_) return;
  const uint64_t t = GetTickCount64() - pulseStart_;
  const float level = pulseLevel(t);
  if (covered()) {
    level_ = 0.f;
    SetTimer(hwnd_, kPulseTimer, static_cast<UINT>(kPulseCycleMs - t % kPulseCycleMs), nullptr);
    return;
  }
  if (level != level_ || level > 0) {  // quieto y apagado: no hace falta repintar
    level_ = level;
    render();
  }
  if (pulsing_) SetTimer(hwnd_, kPulseTimer, static_cast<UINT>(msToNextPulseFrame(t)), nullptr);
}

LPCWSTR NextEventWindow::cursorAt(float x, float y) const {
  if (colorDot(widthDip_).contains(x, y)) return IDC_HAND;
  if (paletteOpen_)
    for (const RectF& s : swatches(widthDip_, heightFor(widthDip_)))
      if (s.contains(x, y)) return IDC_HAND;
  return nullptr;
}

void NextEventWindow::buildMenu(HMENU m) {
  menuEvent_ = 0;
  if (!paletteOpen_) {  // sobre un evento: cancelarlo (sigue en el calendario, tachado, y se puede reactivar allí)
    POINT p;
    GetCursorPos(&p);
    ScreenToClient(hwnd_, &p);
    const int i = rowAt(p.y / scale());
    if (i >= 0) {
      const Event* e = shown()[static_cast<size_t>(i)];
      menuEvent_ = e->id;
      std::wstring title = e->title.size() > 40 ? e->title.substr(0, 39) + L"…" : e->title;
      for (size_t k = 0; (k = title.find(L'&', k)) != std::wstring::npos; k += 2) title.insert(k, 1, L'&');  // literal
      AppendMenuW(m, MF_STRING, kMenuCancelEvent, (L"Cancelar «" + title + L"»").c_str());
      AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
    }
  }
  const int c = app_.state.settings.nextEvent.count;
  addChoice(m, kMenuOption, c == 1, L"Mostrar 1 evento");
  addChoice(m, kMenuOption2, c == 3, L"Mostrar 3 eventos");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kMenuHide, L"Ocultar próximo evento");
}

void NextEventWindow::onMenu(UINT id) {
  if (id == kMenuCancelEvent) return app_.cancelEvent(menuEvent_);
  if (id == kMenuHide) return app_.requestToggleWidget(WidgetTab::NextEvent);
  app_.state.settings.nextEvent.count = id == kMenuOption2 ? 3 : 1;
  app_.widgetSettingsChanged();
}
