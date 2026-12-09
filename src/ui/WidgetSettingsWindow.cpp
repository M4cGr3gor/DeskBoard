#include "ui/WidgetSettingsWindow.h"

#include <windowsx.h>
#include <commdlg.h>
#include <shellapi.h>

#include <algorithm>
#include <cmath>

#include "app/App.h"
#include "model/ClockFace.h"
#include "model/Widgets.h"
#include "platform/Wallpaper.h"
#include "ui/ClockPainter.h"
#include "ui/FontInstaller.h"
#include "ui/Renderer.h"
#include "ui/Theme.h"
#include "ui/WidgetPainters.h"

namespace {

constexpr float kW = 350.f, kL = 16.f, kR = kW - 16.f;
constexpr float kHeights[4] = {236.f, 560.f, 380.f, 528.f};  // alto de cada pestaña
constexpr uint32_t kSheet = 0x6B7A8C;      // pizarra
constexpr uint32_t kThumbBack = 0x3A4656;  // fondo de las miniaturas
constexpr uint32_t kAccent = 0x5D9AD6;     // interruptor encendido
constexpr uint32_t kSegText = 0x2B3A4A;    // texto sobre el botón elegido
constexpr const wchar_t* kTabNames[4] = {L"Notas y calendario", L"Reloj", L"Fecha", L"Monitor"};

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

RectF closeRect() { return {kW - 6 - kButton, 7, kW - 6, 7 + kButton}; }
RectF tabRect(int i) {  // la primera, más ancha (su nombre es más largo)
  constexpr float first = 136, rest = (kR - kL - first) / 3;
  const float l = i == 0 ? kL : kL + first + (i - 1) * rest;
  return {l, 36, i == 0 ? kL + first : l + rest, 60};
}
RectF thumb3(int i, float top) {  // 3 por fila
  const float gap = 8, w = (kR - kL - 2 * gap) / 3, h = 58;
  const float x = kL + (i % 3) * (w + gap), y = top + (i / 3) * (h + gap);
  return {x, y, x + w, y + h};
}
RectF thumb2(int i, float top) {  // 2 por fila
  const float w = (kR - kL - 8) / 2, h = 58;
  const float x = kL + (i % 2) * (w + 8), y = top + (i / 2) * (h + 8);
  return {x, y, x + w, y + h};
}
RectF segPart(float y, int i, int n, float w) { return {kR - w * (n - i), y, kR - w * (n - i - 1), y + 22}; }
RectF toggleAt(float y) { return {kR - 34, y, kR, y + 18}; }
RectF fontPrev(float y) { return {kR - 186, y, kR - 166, y + 22}; }
RectF fontNext(float y) { return {kR - 20, y, kR, y + 22}; }
RectF downloadButton(float y) { return {kL, y + 30, kL + 120, y + 52}; }
RectF addFontButton(float y) { return {kR - 108, y + 30, kR, y + 52}; }
RectF swatch(int i, float y) {  // dos filas de 8, a todo lo ancho
  const float step = (kR - kL - 24) / 7, x = kL + 2 + (i % 8) * step, t = y + (i / 8) * 28.f;
  return {x, t, x + 20, t + 20};
}
// Botones de las unidades (una letra cada uno), alineados a la derecha.
RectF driveChip(size_t i, size_t n, float y) {
  const float w = 30, gap = 4, l = kR - static_cast<float>(n) * (w + gap) + gap + static_cast<float>(i) * (w + gap);
  return {l, y, l + w, y + 22};
}
// Las que hay conectadas y las ya elegidas (aunque ahora no estén).
std::wstring driveChoices(const std::wstring& chosen) {
  return normalizeDrives(SystemStats::availableDrives() + chosen);
}
RectF titleBar() { return {0, 0, closeRect().l - 2, 32}; }  // de aquí se arrastra la ventana

namespace clockRows {
constexpr float thumbs = 94, format = 230, seconds = 262, date = 292, background = 322, font = 352, color = 436,
                slider = 534;
}
namespace dateRows {
constexpr float thumbs = 94, format = 166, time = 198, font = 228, color = 312;
}
namespace monitorRows {
constexpr float thumbs = 94, interval = 230, volume = 262, processes = 292, background = 322, drives = 352, color = 404,
                slider = 502;
}
namespace notesRows {
constexpr float tint = 108, transparency = 170, snap = 200;
}

// Datos de muestra para las miniaturas del monitor (no se mide nada para pintarlas).
const SystemSample& demoSample() {
  static const SystemSample s = [] {
    SystemSample d{23, 45, 3'650'000'000ull, 8'480'000'000ull, 4, 600'000, 20'000,
                   {{L'C', 41'661'041'664ull, 126'700'000'000ull}}};
    d.processes = true;
    d.top.cpu = {{L"chrome", 62, 0}, {L"Code", 31, 0}, {L"explorer", 9, 0}};
    d.top.mem = {{L"chrome", 0, 1'250'000'000ull}, {L"Code", 0, 860'000'000ull}, {L"Teams", 0, 430'000'000ull}};
    return d;
  }();
  return s;
}
const MonitorHistories& demoHistories() {
  static const MonitorHistories h = [] {
    MonitorHistories m;
    for (int i = 0; i < kHistory; ++i) {
      m.cpu.push(20 + 15 * std::sin(i / 3.f));
      m.mem.push(45);
      m.disk.push(i % 9 == 0 ? 40.f : 2.f);
      m.net.push(i % 5 == 0 ? 600.f : 50.f);
      m.netUp.push(i % 7 == 0 ? 250.f : 20.f);
    }
    return m;
  }();
  return h;
}

// El rectángulo más grande con la proporción `aspect` (ancho / alto) centrado en `box`.
RectF fit(const RectF& box, float aspect) {
  float w = box.width(), h = w / aspect;
  if (h > box.height()) {
    h = box.height();
    w = h * aspect;
  }
  const float cx = (box.l + box.r) / 2, cy = (box.t + box.b) / 2;
  return {cx - w / 2, cy - h / 2, cx + w / 2, cy + h / 2};
}

void segmented(Renderer& r, float row, int n, float w, int selected, const wchar_t* const* names) {
  for (int i = 0; i < n; ++i) {
    const RectF b = segPart(row, i, n, w);
    const bool on = i == selected;
    if (on) r.fillRounded(b, 4.f, white(0.85f));
    r.strokeRounded(b, 4.f, white(0.45f), 1.f);
    r.drawText(names[i], b, TextStyle::Small, on ? rgbColor(kSegText, 1.f) : white(0.95f), DWRITE_TEXT_ALIGNMENT_CENTER);
  }
}

void toggle(Renderer& r, float row, bool on, float alpha) {
  const RectF b = toggleAt(row);
  r.fillRounded(b, 9.f, on ? rgbColor(kAccent, alpha) : white(0.25f * alpha));
  r.fillEllipse(on ? b.r - 9 : b.l + 9, (b.t + b.b) / 2, 7.f, white(alpha));
}

void rowLabel(Renderer& r, const wchar_t* text, float row, float right, float alpha = 1.f) {
  r.drawText(text, {kL, row - 1, right, row + 21}, TextStyle::Body, white(alpha));
}

void caption(Renderer& r, const wchar_t* text, float y) {
  r.drawText(text, {kL, y, kR, y + 16}, TextStyle::Small, white(0.75f), DWRITE_TEXT_ALIGNMENT_LEADING);
}

void button(Renderer& r, const RectF& b, const wchar_t* text, float alpha = 1.f) {
  r.fillRounded(b, 4.f, white(0.12f * alpha));
  r.strokeRounded(b, 4.f, white(0.45f * alpha), 1.f);
  r.drawText(text, b, TextStyle::Small, white(alpha), DWRITE_TEXT_ALIGNMENT_CENTER);
}

void swatches(Renderer& r, float row, uint32_t selected) {
  for (size_t i = 0; i < kWidgetColors.size(); ++i) {
    const RectF sw = swatch(static_cast<int>(i), row);
    const float cx = (sw.l + sw.r) / 2, cy = (sw.t + sw.b) / 2;
    r.fillEllipse(cx, cy, 10.f, rgbColor(kWidgetColors[i], 1.f));
    r.strokeEllipse(cx, cy, 9.5f, 1.f, white(0.6f));
    if (selected == kWidgetColors[i]) r.strokeEllipse(cx, cy, 13.f, 2.f, white(1));
  }
}

void sliderRow(Renderer& r, const wchar_t* text, float row, int value, int lo, int hi, float a = 1.f) {
  r.drawText(text, {kL, row - 34, kR - 50, row - 16}, TextStyle::Body, white(a));
  r.drawText(std::to_wstring(value) + L" %", {kR - 50, row - 34, kR, row - 16}, TextStyle::Body, white(0.85f * a),
             DWRITE_TEXT_ALIGNMENT_TRAILING);
  const float x = kL + (kR - kL) * (value - lo) / static_cast<float>(hi - lo);
  r.fillRounded({kL, row - 2, kR, row + 2}, 2.f, white(0.3f * a));
  r.fillRounded({kL, row - 2, x, row + 2}, 2.f, white(0.85f * a));
  r.fillEllipse(x, row, 8.f, white(a));
}

void thumbFrame(Renderer& r, const RectF& t, bool on) {
  r.fillRounded(t, 6.f, white(on ? 0.16f : 0.06f));
  r.strokeRounded(t, 6.f, white(on ? 1.f : 0.25f), on ? 2.f : 1.f);
}

// Lo que se dibuje dentro no se sale del marco de la miniatura.
struct ThumbClip {
  Renderer& r;
  ThumbClip(Renderer& rr, const RectF& t) : r(rr) {
    r.target()->PushAxisAlignedClip({t.l + 2, t.t + 2, t.r - 2, t.b - 2}, D2D1_ANTIALIAS_MODE_ALIASED);
  }
  ~ThumbClip() { r.target()->PopAxisAlignedClip(); }
};

}  // namespace

WidgetSettingsWindow::WidgetSettingsWindow(App& app) : GlassWindow(app, L"Configuración") {
  fonts_ = fontOptions(app_.state.settings.customFonts);
  // Con botón en la barra de tareas y su icono, como cualquier programa (las demás de cristal no lo tienen).
  const LONG_PTR ex = GetWindowLongPtrW(hwnd_, GWL_EXSTYLE);
  SetWindowLongPtrW(hwnd_, GWL_EXSTYLE, (ex & ~static_cast<LONG_PTR>(WS_EX_TOOLWINDOW)) | WS_EX_APPWINDOW);
  SetWindowLongPtrW(hwnd_, GWL_STYLE, GetWindowLongPtrW(hwnd_, GWL_STYLE) | WS_MINIMIZEBOX | WS_SYSMENU);
  // LR_SHARED: Windows los guarda y no hay que destruirlos.
  const HANDLE big = LoadImageW(app.inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXICON),
                                GetSystemMetrics(SM_CYICON), LR_SHARED);
  const HANDLE sub = LoadImageW(app.inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                  GetSystemMetrics(SM_CYSMICON), LR_SHARED);
  SendMessageW(hwnd_, WM_SETICON, ICON_BIG, reinterpret_cast<LPARAM>(big));
  SendMessageW(hwnd_, WM_SETICON, ICON_SMALL, reinterpret_cast<LPARAM>(sub));
}

void WidgetSettingsWindow::previewArrived(const std::wstring& label, bool ok) {
  if (label != pending_) return;
  status_ = ok ? L"" : L"Sin vista previa";
  invalidate();
}

void WidgetSettingsWindow::show(int tab) {
  tab_ = std::clamp(tab, 0, 3);
  pending_.clear();
  status_.clear();
  const float s = scale();
  const int w = static_cast<int>(std::lround(kW * s)), h = static_cast<int>(std::lround(kHeights[tab_] * s));
  if (IsWindowVisible(hwnd_)) {  // otra pestaña: cambia el alto y se queda donde la dejó el usuario
    SetWindowPos(hwnd_, HWND_TOP, 0, 0, w, h, SWP_NOMOVE);
  } else {  // como una ventana normal: centrada en el monitor principal, en la barra de tareas, no siempre encima
    HMONITOR mon = MonitorFromPoint({0, 0}, MONITOR_DEFAULTTOPRIMARY);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    const int x = (mi.rcWork.left + mi.rcWork.right - w) / 2, y = (mi.rcWork.top + mi.rcWork.bottom - h) / 2;
    SetWindowPos(hwnd_, HWND_TOP, x, y, w, h, SWP_SHOWWINDOW);
  }
  if (IsIconic(hwnd_)) ShowWindow(hwnd_, SW_RESTORE);
  SetForegroundWindow(hwnd_);
  SetFocus(hwnd_);
  invalidate();
}

void WidgetSettingsWindow::fontsChanged() {
  fonts_ = fontOptions(app_.state.settings.customFonts);
  pending_.clear();
  status_.clear();
  invalidate();
}

void WidgetSettingsWindow::changed(bool notes) {
  if (notes) app_.applySettings();  // tinte y transparencia de las notas, en vivo
  else app_.widgetSettingsChanged();
  invalidate();
}

std::vector<WidgetSettingsWindow::Slider> WidgetSettingsWindow::sliders() {
  Settings& s = app_.state.settings;
  switch (tab_) {
    case Notes: return {{notesRows::tint, &s.tintPercent, 10, 80, true}, {notesRows::transparency, &s.transparencyPercent, 0, 70, true}};
    case Clock: return {{clockRows::slider, &s.clock.transparency, 0, 100, false}};
    case Monitor: return {{monitorRows::slider, &s.monitor.transparency, 0, 100, false}};
    default: return {};
  }
}

void WidgetSettingsWindow::setSliderAt(float x) {
  const auto all = sliders();
  if (dragging_ < 0 || dragging_ >= static_cast<int>(all.size())) return;
  const Slider& sl = all[static_cast<size_t>(dragging_)];
  const int v = sl.lo + static_cast<int>(std::lround(std::clamp((x - kL) / (kR - kL), 0.f, 1.f) * (sl.hi - sl.lo)));
  if (v == *sl.value) return;
  *sl.value = v;
  changed(sl.notes);
}

const std::wstring& WidgetSettingsWindow::shownFont() {
  return pending_.empty() || !fontPreviewFile(pending_) ? currentFont() : pending_;
}

std::wstring& WidgetSettingsWindow::currentFont() {
  return tab_ == Date ? app_.state.settings.date.font : app_.state.settings.clock.font;
}

// Las flechas recorren las fuentes instaladas y el catálogo. Una instalada se aplica al momento; una del catálogo
// queda pendiente hasta pulsar "Descargar".
void WidgetSettingsWindow::stepFont(int step) {
  if (fonts_.empty()) return;
  const std::wstring shown = pending_.empty() ? currentFont() : pending_;
  int pos = -1;
  for (size_t i = 0; i < fonts_.size(); ++i)
    if (fonts_[i].label == shown) pos = static_cast<int>(i);
  const int n = static_cast<int>(fonts_.size());
  pos = (((pos < 0 ? 0 : pos + step) % n) + n) % n;
  const FontOption& f = fonts_[static_cast<size_t>(pos)];
  status_.clear();
  if (f.installed) {
    pending_.clear();
    currentFont() = f.label;
    changed();
  } else {
    pending_ = f.label;
    if (f.page) status_ = L"Uso personal";
    else if (!fontPreviewFile(f.label)) {
      status_ = L"Cargando…";
      app_.requestFontPreview(f.label);
    }
    invalidate();
  }
}

const FontOption* WidgetSettingsWindow::pendingOption() const {
  for (const FontOption& f : fonts_)
    if (f.label == pending_) return &f;
  return nullptr;
}

void WidgetSettingsWindow::addFontFromFile() {
  wchar_t file[MAX_PATH] = {};
  OPENFILENAMEW ofn{sizeof ofn};
  ofn.hwndOwner = hwnd_;
  ofn.lpstrFilter = L"Fuentes (*.ttf; *.otf; *.zip)\0*.ttf;*.otf;*.zip\0";
  ofn.lpstrFile = file;
  ofn.nMaxFile = MAX_PATH;
  ofn.lpstrTitle = L"Añadir fuente";
  ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&ofn)) return;
  const std::wstring path = file;
  const bool zip = path.size() > 4 && _wcsicmp(path.c_str() + path.size() - 4, L".zip") == 0;
  const std::wstring family = zip ? FontInstaller::installFromZip(path) : FontInstaller::install(path);
  if (family.empty()) {
    status_ = zip ? L"El .zip no tiene fuentes válidas" : L"No es una fuente válida";
    invalidate();
    return;
  }
  auto& custom = app_.state.settings.customFonts;
  if (fontIndex(family) < 0 && std::find(custom.begin(), custom.end(), family) == custom.end()) custom.push_back(family);
  FontInstaller::refresh();
  currentFont() = family;
  fontsChanged();
  changed();
}

void WidgetSettingsWindow::onClick(float x, float y) {
  if (closeRect().contains(x, y)) {
    app_.requestCloseWidgetSettings();
    return;
  }
  for (int i = 0; i < 4; ++i)
    if (tabRect(i).contains(x, y) && tab_ != i) {
      const WidgetTab wt = i == Date ? WidgetTab::Date : i == Monitor ? WidgetTab::Monitor : WidgetTab::Clock;
      if (i != Notes && !app_.widgetVisible(wt)) app_.toggleWidget(wt);  // el widget hace de vista previa
      show(i);
      return;
    }
  const auto all = sliders();
  for (size_t i = 0; i < all.size(); ++i)
    if (y >= all[i].row - 10 && y <= all[i].row + 10 && x >= kL - 8 && x <= kR + 8) {
      dragging_ = static_cast<int>(i);
      SetCapture(hwnd_);
      setSliderAt(x);
      return;
    }
  Settings& s = app_.state.settings;
  auto hitSeg = [&](float row, int n, float w) {
    for (int i = 0; i < n; ++i)
      if (segPart(row, i, n, w).contains(x, y)) return i;
    return -1;
  };
  auto hitSwatch = [&](float row) {
    for (int i = 0; i < static_cast<int>(kWidgetColors.size()); ++i)
      if (swatch(i, row).contains(x, y)) return i;
    return -1;
  };
  auto fontClicks = [&](float row) {
    if (fontPrev(row).contains(x, y)) return stepFont(-1), true;
    if (fontNext(row).contains(x, y)) return stepFont(1), true;
    if (addFontButton(row).contains(x, y)) return addFontFromFile(), true;
    if (!pending_.empty() && downloadButton(row).contains(x, y)) {
      if (const FontOption* f = pendingOption(); f && f->page) {  // Anurati: su web, para bajarla a mano
        ShellExecuteW(hwnd_, L"open", f->page, nullptr, nullptr, SW_SHOWNORMAL);
        status_ = L"Luego, añádela →";
        invalidate();
        return true;
      }
      // Con la vista previa ya bajada se instala al momento (y pending_ queda vacía): sin "Descargando…".
      if (!app_.downloadFont(pending_, tab_ == Date ? WidgetTab::Date : WidgetTab::Clock)) status_ = L"Otra en curso";
      else if (!pending_.empty()) status_ = L"Descargando…";
      invalidate();
      return true;
    }
    return false;
  };
  switch (tab_) {
    case Notes:
      if (toggleAt(notesRows::snap).contains(x, y)) {
        s.snapAlign = !s.snapAlign;
        changed();
      }
      break;
    case Clock: {
      ClockSettings& c = s.clock;
      for (int i = 0; i < kClockStyles; ++i)
        if (thumb3(i, clockRows::thumbs).contains(x, y)) return void((c.style = i, changed()));
      if (const int i = hitSeg(clockRows::format, 2, 66); i >= 0) return void((c.h24 = i == 0, changed()));
      if (toggleAt(clockRows::seconds).contains(x, y)) return void((c.seconds = !c.seconds, changed()));
      if (toggleAt(clockRows::date).contains(x, y) && !isAnalog(static_cast<ClockStyle>(c.style)))
        return void((c.date = !c.date, changed()));
      if (toggleAt(clockRows::background).contains(x, y)) return void((c.background = !c.background, changed()));
      if (fontClicks(clockRows::font)) return;
      if (const int i = hitSwatch(clockRows::color); i >= 0) return void((c.color = kWidgetColors[i], changed()));
      break;
    }
    case Date: {
      DateSettings& d = s.date;
      for (int i = 0; i < kDateStyles; ++i)
        if (thumb3(i, dateRows::thumbs).contains(x, y)) return void((d.style = i, changed()));
      if (const int i = hitSeg(dateRows::format, 2, 66); i >= 0) return void((s.clock.h24 = i == 0, changed()));
      if (toggleAt(dateRows::time).contains(x, y)) return void((d.time = !d.time, changed()));
      if (fontClicks(dateRows::font)) return;
      if (const int i = hitSwatch(dateRows::color); i >= 0) return void((d.color = kWidgetColors[i], changed()));
      break;
    }
    case Monitor: {
      MonitorSettings& m = s.monitor;
      for (int i = 0; i < kMonitorStyles; ++i)
        if (thumb2(i, monitorRows::thumbs).contains(x, y)) return void((m.style = i, changed()));
      if (const int i = hitSeg(monitorRows::interval, 3, 44); i >= 0)
        return void((m.interval = i == 0 ? 1 : i == 1 ? 2 : 5, changed()));
      if (toggleAt(monitorRows::volume).contains(x, y) && m.style == static_cast<int>(MonitorStyle::Full))
        return void((m.volume = !m.volume, changed()));
      if (toggleAt(monitorRows::processes).contains(x, y)) return void((m.processes = !m.processes, changed()));
      if (toggleAt(monitorRows::background).contains(x, y)) return void((m.background = !m.background, changed()));
      const std::wstring letters = driveChoices(m.drives);
      for (size_t i = 0; i < letters.size(); ++i)
        if (driveChip(i, letters.size(), monitorRows::drives).contains(x, y)) {  // se añade o se quita
          const size_t at = m.drives.find(letters[i]);
          m.drives = normalizeDrives(at == std::wstring::npos ? m.drives + letters[i]
                                                               : m.drives.substr(0, at) + m.drives.substr(at + 1));
          return void(changed());
        }
      if (const int i = hitSwatch(monitorRows::color); i >= 0) return void((m.color = kWidgetColors[i], changed()));
      break;
    }
  }
}

LRESULT WidgetSettingsWindow::onMessage(UINT msg, WPARAM wp, LPARAM lp, bool& handled) {
  handled = true;
  switch (msg) {
    case WM_LBUTTONDOWN:
    case WM_LBUTTONDBLCLK: {
      const auto p = dip(lp);
      onClick(p.x, p.y);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (dragging_ >= 0) setSliderAt(dip(lp).x);
      return 0;
    case WM_LBUTTONUP:
      if (dragging_ >= 0) ReleaseCapture();
      return 0;
    case WM_CAPTURECHANGED:
      dragging_ = -1;
      return 0;
    case WM_NCHITTEST: {  // el título arrastra la ventana
      POINT p{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
      ScreenToClient(hwnd_, &p);
      const float x = p.x / scale(), y = p.y / scale();
      return titleBar().contains(x, y) ? HTCAPTION : HTCLIENT;
    }
    case WM_SETCURSOR:
      SetCursor(LoadCursorW(nullptr, IDC_ARROW));
      return TRUE;
    case WM_KEYDOWN:
      if (wp == VK_ESCAPE) {
        app_.requestCloseWidgetSettings();
        return 0;
      }
      break;
    case WM_ACTIVATE:
      invalidate();  // el borde cambia con el foco
      break;
    case WM_SYSCOMMAND:  // Alt+F4 o "Cerrar" del menú de la barra de tareas
      if ((wp & 0xFFF0) == SC_CLOSE) {
        app_.requestCloseWidgetSettings();
        return 0;
      }
      break;
  }
  handled = false;
  return 0;
}

void WidgetSettingsWindow::paintFontRow(float row) {
  Renderer& r = Renderer::get();
  rowLabel(r, L"Fuente", row, fontPrev(row).l - 4);
  r.drawIcon(kIconPrev, fontPrev(row), 1.f);
  r.drawIcon(kIconNext, fontNext(row), 1.f);
  const std::wstring shown = pending_.empty() ? currentFont() : pending_ + L"  ↓";
  r.drawText(shown, {fontPrev(row).r, row, fontNext(row).l, row + 22}, TextStyle::Body, white(pending_.empty() ? 1 : 0.75f),
             DWRITE_TEXT_ALIGNMENT_CENTER);
  const FontOption* p = pendingOption();
  if (p) button(r, downloadButton(row), p->page ? L"Abrir su web" : L"Descargar e instalar");
  else if (!status_.empty())
    r.drawText(status_, {kL, downloadButton(row).t, addFontButton(row).l - 6, downloadButton(row).b}, TextStyle::Small,
               white(0.8f));
  if (p && !status_.empty())
    r.drawText(status_, {downloadButton(row).r + 6, downloadButton(row).t, addFontButton(row).l - 4, downloadButton(row).b},
               TextStyle::Small, white(0.8f));
  button(r, addFontButton(row), L"Añadir fuente…");
}

void WidgetSettingsWindow::paintNotesTab() {
  Renderer& r = Renderer::get();
  const Settings& s = app_.state.settings;
  sliderRow(r, L"Tinte de las notas y el calendario", notesRows::tint, s.tintPercent, 10, 80);
  sliderRow(r, L"Transparencia de las notas y el calendario", notesRows::transparency, s.transparencyPercent, 0, 70);
  rowLabel(r, L"Alinear al arrastrar", notesRows::snap, toggleAt(0).l - 4);
  toggle(r, notesRows::snap, s.snapAlign, 1.f);
}

void WidgetSettingsWindow::paintClockTab() {
  Renderer& r = Renderer::get();
  const ClockSettings& c = app_.state.settings.clock;
  const float tint = std::clamp(app_.state.settings.tintPercent, 10, 80) / 100.f;
  caption(r, L"Estilo", 74);
  SYSTEMTIME now;
  GetLocalTime(&now);
  for (int i = 0; i < kClockStyles; ++i) {
    const RectF t = thumb3(i, clockRows::thumbs);
    thumbFrame(r, t, c.style == i);
    ThumbClip clip(r, t);
    ClockLook look;
    look.style = static_cast<ClockStyle>(i);
    look.h24 = c.h24;
    look.date = false;
    look.font = shownFont();  // la del catálogo que se está mirando, ya como vista previa
    look.background = c.background;
    look.face = glassColor(c.color, kThumbBack, tint);
    const float dw = defaultClockWidth(look.style);
    drawClock(r, look, fit({t.l + 6, t.t + 6, t.r - 6, t.b - 6}, dw / clockHeight(look.style, dw, false)), now);
  }
  const wchar_t* formats[2] = {L"24 h", L"12 h"};
  rowLabel(r, L"Formato", clockRows::format, segPart(clockRows::format, 0, 2, 66).l - 4);
  segmented(r, clockRows::format, 2, 66, c.h24 ? 0 : 1, formats);
  rowLabel(r, L"Mostrar segundos", clockRows::seconds, toggleAt(0).l - 4);
  toggle(r, clockRows::seconds, c.seconds, 1.f);
  const bool dateApplies = !isAnalog(static_cast<ClockStyle>(c.style));
  rowLabel(r, dateApplies ? L"Mostrar fecha" : L"Mostrar fecha (solo digitales)", clockRows::date, toggleAt(0).l - 4,
           dateApplies ? 1.f : 0.5f);
  toggle(r, clockRows::date, c.date, dateApplies ? 1.f : 0.4f);
  rowLabel(r, L"Mostrar fondo", clockRows::background, toggleAt(0).l - 4);
  toggle(r, clockRows::background, c.background, 1.f);
  paintFontRow(clockRows::font);
  caption(r, L"Color", clockRows::color - 20);
  swatches(r, clockRows::color, c.color);
  sliderRow(r, L"Transparencia del fondo", clockRows::slider, c.transparency, 0, 100, c.background ? 1.f : 0.5f);
}

void WidgetSettingsWindow::paintDateTab() {
  Renderer& r = Renderer::get();
  const DateSettings& d = app_.state.settings.date;
  caption(r, L"Estilo", 74);
  SYSTEMTIME now;
  GetLocalTime(&now);
  for (int i = 0; i < kDateStyles; ++i) {
    const RectF t = thumb3(i, dateRows::thumbs);
    thumbFrame(r, t, d.style == i);
    ThumbClip clip(r, t);
    r.fillRounded({t.l + 3, t.t + 3, t.r - 3, t.b - 3}, 4.f, rgbColor(kThumbBack, 1.f));
    DateLook look;
    look.style = static_cast<DateStyle>(i);
    look.time = d.time;
    look.h24 = app_.state.settings.clock.h24;
    look.font = shownFont();
    look.color = d.color;
    drawDate(r, look, fit({t.l + 5, t.t + 5, t.r - 5, t.b - 5}, 1.f / (dateHeight(look.style, 100.f, d.time) / 100.f)),
             now);
  }
  const wchar_t* formats[2] = {L"24 h", L"12 h"};
  rowLabel(r, L"Formato (el del reloj)", dateRows::format, segPart(dateRows::format, 0, 2, 66).l - 4);
  segmented(r, dateRows::format, 2, 66, app_.state.settings.clock.h24 ? 0 : 1, formats);
  rowLabel(r, L"Mostrar la hora", dateRows::time, toggleAt(0).l - 4);
  toggle(r, dateRows::time, d.time, 1.f);
  paintFontRow(dateRows::font);
  caption(r, L"Color del texto", dateRows::color - 20);
  swatches(r, dateRows::color, d.color);
}

void WidgetSettingsWindow::paintMonitorTab() {
  Renderer& r = Renderer::get();
  const MonitorSettings& m = app_.state.settings.monitor;
  const float tint = std::clamp(app_.state.settings.tintPercent, 10, 80) / 100.f;
  caption(r, L"Estilo", 74);
  for (int i = 0; i < kMonitorStyles; ++i) {
    const RectF t = thumb2(i, monitorRows::thumbs);
    thumbFrame(r, t, m.style == i);
    ThumbClip clip(r, t);
    MonitorLook look;
    look.style = static_cast<MonitorStyle>(i);
    look.face = glassColor(m.color, kThumbBack, tint);
    look.background = m.background;
    look.processes = m.processes;
    if (look.style == MonitorStyle::Line || !m.background)  // sin fondo propio: un fondo oscuro para verse
      r.fillRounded({t.l + 3, t.t + 3, t.r - 3, t.b - 3}, 4.f, rgbColor(kThumbBack, 1.f));
    drawMonitor(r, look, demoSample(), demoHistories(),
                fit({t.l + 6, t.t + 6, t.r - 6, t.b - 6}, 100.f / monitorHeight(look.style, 100.f, 1, m.processes)));
  }
  const wchar_t* intervals[3] = {L"1 s", L"2 s", L"5 s"};
  rowLabel(r, L"Actualizar cada", monitorRows::interval, segPart(monitorRows::interval, 0, 3, 44).l - 4);
  segmented(r, monitorRows::interval, 3, 44, m.interval == 1 ? 0 : m.interval == 2 ? 1 : 2, intervals);
  const bool full = m.style == static_cast<int>(MonitorStyle::Full);
  rowLabel(r, full ? L"Mostrar el volumen" : L"Mostrar el volumen (solo completo)", monitorRows::volume,
           toggleAt(0).l - 4, full ? 1.f : 0.5f);
  toggle(r, monitorRows::volume, m.volume, full ? 1.f : 0.4f);
  rowLabel(r, L"Mostrar procesos (CPU y memoria)", monitorRows::processes, toggleAt(0).l - 4);
  toggle(r, monitorRows::processes, m.processes, 1.f);
  rowLabel(r, L"Mostrar fondo", monitorRows::background, toggleAt(0).l - 4);
  toggle(r, monitorRows::background, m.background, 1.f);
  const std::wstring all = driveChoices(m.drives);
  rowLabel(r, L"Unidades", monitorRows::drives, all.empty() ? kR : driveChip(0, all.size(), 0).l - 4);
  for (size_t i = 0; i < all.size(); ++i) {
    const RectF b = driveChip(i, all.size(), monitorRows::drives);
    const bool on = m.drives.find(all[i]) != std::wstring::npos;
    if (on) r.fillRounded(b, 4.f, white(0.85f));
    r.strokeRounded(b, 4.f, white(0.45f), 1.f);
    r.drawText(std::wstring(1, all[i]) + L":", b, TextStyle::Small, on ? rgbColor(kSegText, 1.f) : white(0.95f),
               DWRITE_TEXT_ALIGNMENT_CENTER);
  }
  caption(r, L"Color", monitorRows::color - 20);
  swatches(r, monitorRows::color, m.color);
  sliderRow(r, L"Transparencia del fondo", monitorRows::slider, m.transparency, 0, 100, m.background ? 1.f : 0.5f);
}

void WidgetSettingsWindow::paint(float wDip, float hDip) {
  Renderer& r = Renderer::get();
  r.drawSheet({0, 0, wDip, hDip}, kSheet, app_.state.settings, 1.f, focused());
  r.drawText(L"Configuración", {kL, 7, closeRect().l - 4, 7 + kButton}, TextStyle::Body, white(1),
             DWRITE_TEXT_ALIGNMENT_LEADING, true);
  r.drawIcon(kIconClose, closeRect(), 1.f);
  for (int i = 0; i < 4; ++i) {
    const RectF t = tabRect(i);
    if (i == tab_) r.fillRounded(t, 4.f, white(0.2f));
    r.drawText(kTabNames[i], t, TextStyle::Body, white(i == tab_ ? 1.f : 0.7f), DWRITE_TEXT_ALIGNMENT_CENTER, i == tab_);
  }
  r.fillRect({kL, 62, kR, 63}, white(0.2f));
  switch (tab_) {
    case Notes: paintNotesTab(); break;
    case Clock: paintClockTab(); break;
    case Date: paintDateTab(); break;
    default: paintMonitorTab(); break;
  }
}
