#include "app/App.h"

#include <shellapi.h>
#include <shellscalingapi.h>

#include "app/Tray.h"
#include "model/Import.h"
#include "model/Widgets.h"
#include "platform/Autostart.h"
#include "platform/Clock.h"
#include "platform/DesktopLayer.h"
#include "platform/FileAssoc.h"
#include "platform/Memory.h"
#include "platform/Storage.h"
#include "platform/TimeZones.h"
#include "platform/Wallpaper.h"
#include "ui/CalendarWindow.h"
#include "ui/ClockWindow.h"
#include "ui/WidgetSettingsWindow.h"
#include "ui/WidgetWindows.h"
#include "ui/NoteWindow.h"
#include "ui/Renderer.h"
#include "ui/FontInstaller.h"

namespace {
constexpr wchar_t kMsgClass[] = L"DeskBoardMessageWindow";
constexpr UINT_PTR kSaveTimer = 1;
constexpr UINT_PTR kTrayTimer = 2;
constexpr UINT_PTR kMidnightTimer = 3;  // un solo disparo al día, y solo con el calendario visible
constexpr UINT_PTR kTrimTimer = 4;      // un solo disparo, 2 s después de pintar o de dejar DeskBoard
constexpr UINT kTrimDelayMs = 2000;
App* g_app = nullptr;  // para el aviso de Renderer::onCreate
constexpr UINT kTrayRetryMs = 2000;
constexpr int kTrayMaxRetries = 60;  // ~2 minutos
constexpr UINT kSaveDelayMs = 1000;
constexpr UINT kSaveRetryMs = 5000;
constexpr UINT kReapMsg = WM_APP + 2;
constexpr UINT kImportMsg = WM_APP + 4;  // atender la cola de importaciones
constexpr UINT kCloseWidgetSettingsMsg = WM_APP + 5;  // la ventana "Widgets" no se destruye en su propio mensaje
constexpr UINT kToggleWidgetMsg = WM_APP + 7;        // wParam = WidgetTab
constexpr size_t kMaxQueuedImports = 50;
constexpr int kSnapDip = 10;  // margen de "Alinear al arrastrar"
constexpr size_t kMaxImportBytes = 5 * 1024 * 1024;

std::wstring argValue(const wchar_t* cmdLine, const wchar_t* key) {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(cmdLine && *cmdLine ? cmdLine : L"x", &argc);
  std::wstring out;
  const size_t n = wcslen(key);
  for (int i = 0; argv && i < argc; ++i)
    if (wcsncmp(argv[i], key, n) == 0) out = argv[i] + n;
  LocalFree(argv);
  return out;
}

// Primer argumento que no es una opción (--...): el archivo que Windows pasa al abrir un .ics con DeskBoard.
std::wstring fileArg(const wchar_t* cmdLine) {
  int argc = 0;
  wchar_t** argv = CommandLineToArgvW(cmdLine && *cmdLine ? cmdLine : L"x", &argc);
  std::wstring out;
  for (int i = 1; argv && i < argc && out.empty(); ++i)  // argv[0] es el propio .exe
    if (wcsncmp(argv[i], L"--", 2) != 0) out = argv[i];
  LocalFree(argv);
  return out;
}

bool endsWithNoCase(const std::wstring& s, const wchar_t* suffix) {
  const size_t n = wcslen(suffix);
  return s.size() >= n && CompareStringOrdinal(s.c_str() + s.size() - n, -1, suffix, -1, TRUE) == CSTR_EQUAL;
}

std::wstring exePath() {
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  return exe;
}
}  // namespace

App::App() = default;
App::~App() = default;

int App::run(HINSTANCE hinst, const wchar_t* cmdLine) {
  inst = hinst;
  const std::wstring custom = argValue(cmdLine, L"--data=");
  const std::wstring importPath = fileArg(cmdLine);
  // Instancia única (salvo con --data, que es para pruebas): la segunda pide mostrar todas las notas o, si trae un
  // archivo, le pasa la ruta a la primera para que lo importe.
  HANDLE mutex = nullptr;
  if (custom.empty()) {
    mutex = CreateMutexW(nullptr, TRUE, L"Local\\DeskBoard.SingleInstance");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
      // Al abrir varios .ics a la vez, Windows lanza una copia por archivo: la primera puede no tener aún su
      // ventana de mensajes. Se espera hasta 5 s (esta copia sale enseguida; no es un temporizador).
      HWND other = FindWindowW(kMsgClass, nullptr);
      for (int i = 0; !other && !importPath.empty() && i < 50; ++i) {
        Sleep(100);
        other = FindWindowW(kMsgClass, nullptr);
      }
      if (other) {
        if (importPath.empty()) {
          PostMessageW(other, kShowAllMsg, 0, 0);
        } else {
          AllowSetForegroundWindow(ASFW_ANY);  // el editor relleno de la otra instancia puede tomar el foco
          COPYDATASTRUCT cds{kImportCopyData, static_cast<DWORD>((importPath.size() + 1) * sizeof(wchar_t)),
                             const_cast<wchar_t*>(importPath.c_str())};
          SendMessageTimeoutW(other, WM_COPYDATA, 0, reinterpret_cast<LPARAM>(&cds), SMTO_ABORTIFHUNG, 5000, nullptr);
        }
      }
      if (mutex) CloseHandle(mutex);
      return 0;
    }
  }
  DesktopLayer::init();

  WNDCLASSW wc{};
  wc.lpfnWndProc = msgProc;
  wc.hInstance = inst;
  wc.lpszClassName = kMsgClass;
  RegisterClassW(&wc);
  // Ventana oculta de primer nivel (no solo-mensajes): recibe WM_DISPLAYCHANGE, apagado y TaskbarCreated.
  msgWnd_ = CreateWindowExW(WS_EX_TOOLWINDOW, kMsgClass, L"DeskBoard", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, this);
  g_app = this;
  Renderer::onCreate([] {  // cada vez que se crea el dibujo, se programa soltarlo
    if (g_app) g_app->scheduleTrim();
  });
  NoteWindow::registerClass(inst);
  GlassWindow::registerClass(inst);
  taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

  dataDir = custom.empty() ? defaultDataDir() : custom;
  if (!custom.empty()) CreateDirectoryW(dataDir.c_str(), nullptr);
  // Archivos que existen pero otro programa (antivirus, copias, sincronización) tiene bloqueados al iniciar sesión:
  // se reintenta hasta ~30 s y, si siguen así, se avisa y se sale sin guardar nada, para no machacarlos.
  bool stateLocked = false, eventsLocked = false;
  for (int tries = 0; tries < 6; ++tries) {
    state = loadState(dataDir, &stateLocked);
    events = loadEvents(dataDir, &eventsLocked);
    if (!stateLocked && !eventsLocked) break;
    Sleep(2000);
  }
  if (stateLocked || eventsLocked) {
    const std::wstring file = dataDir + (stateLocked ? L"\\notas.json" : L"\\eventos.json");
    MessageBoxW(nullptr,
                (L"DeskBoard no puede leer " + file +
                 L" porque otro programa lo tiene bloqueado.\n\nNo se ha tocado nada. Vuelve a abrir DeskBoard en "
                 L"unos minutos.")
                    .c_str(),
                L"DeskBoard", MB_OK | MB_ICONWARNING);
    DestroyWindow(msgWnd_);
    DesktopLayer::shutdown();
    if (mutex) CloseHandle(mutex);
    return 0;
  }
  monitors = enumerateMonitors();

  // Si "Iniciar con Windows" está activado pero apunta a otra ruta (el .exe se movió), se actualiza a este.
  // Con --data (pruebas) nunca: una copia de prueba no debe quedarse con el inicio de la instalación real.
  testMode_ = !custom.empty();
  if (!testMode_) {
    const std::wstring exe = exePath();
    if (Autostart::isEnabled() && !Autostart::pointsTo(exe)) Autostart::setEnabled(true, exe);
    if (FileAssoc::isRegistered() && !FileAssoc::pointsTo(exe)) FileAssoc::setRegistered(true, exe);  // igual con .ics
  }
  state.settings.autostart = Autostart::isEnabled();

  Wallpaper::reload();
  for (auto& b : state.books)
    if (b.open) openWindow(b.id);
  if (state.settings.calendar.visible) {
    calendar_ = std::make_unique<CalendarWindow>(*this);
    calendar_->show();
  }
  for (const WidgetTab t : {WidgetTab::Clock, WidgetTab::Date, WidgetTab::Monitor, WidgetTab::NextEvent})
    if (widgetVisible(t)) createWidget(t);
  tray_ = std::make_unique<Tray>(*this, msgWnd_);
  if (!tray_->add()) SetTimer(msgWnd_, kTrayTimer, kTrayRetryMs, nullptr);  // solo mientras falle
  if (calendar_) {  // en cada inicio, también varias veces el mismo día
    lastNotified_ = localToday();
    notifyDigest(lastNotified_);
    scheduleMidnight();
  }
  if (!importPath.empty()) importFile(importPath);  // doble clic en un .ics sin DeskBoard abierto

  MSG msg;
  while (GetMessageW(&msg, nullptr, 0, 0)) {
    TranslateMessage(&msg);
    DispatchMessageW(&msg);
  }
  saveNow();
  tray_.reset();
  widgetSettings_.reset();
  clock_.reset();
  date_.reset();
  monitor_.reset();
  nextEvent_.reset();
  calendar_.reset();
  windows_.clear();
  g_app = nullptr;
  Renderer::release();
  DesktopLayer::shutdown();
  if (mutex) CloseHandle(mutex);
  return 0;
}

void App::openWindow(uint64_t id) {
  if (NoteWindow* w = windowFor(id)) {  // aún pendiente de destruir: se reutiliza
    std::erase(pendingClose_, id);
    w->refresh();
    w->show();
    return;
  }
  windows_.push_back(std::make_unique<NoteWindow>(*this, id));
  windows_.back()->show();
}

void App::newNote() {
  POINT cur;
  GetCursorPos(&cur);
  monitors = enumerateMonitors();
  if (monitors.empty()) return;
  // Monitor bajo el ratón, cerca del centro del área de trabajo y en cascada si se crean varias seguidas.
  const MonitorInfo* m = &monitors[0];
  for (const auto& mi : monitors) {
    if (mi.primary) m = &mi;
  }
  for (const auto& mi : monitors)
    if (PtInRect(&mi.work, cur)) m = &mi;
  const float s = m->dpi / 96.f;
  const int workW = static_cast<int>((m->work.right - m->work.left) / s);
  const int workH = static_cast<int>((m->work.bottom - m->work.top) / s);
  const int cascade = 24 * (createdThisSession_++ % 8);
  Placement p{m->id, (workW - kNewW) / 2 + cascade, (workH - kNewH) / 2 + cascade, kNewW, kNewH};
  const uint64_t id = createBook(state, p);
  openWindow(id);
  if (NoteWindow* w = windowFor(id)) w->presentNew();
  markDirty();
}

void App::showAll() {
  for (auto& b : state.books) {
    b.open = true;
    openWindow(b.id);
  }
  markDirty();
}

void App::closeAll() {
  for (auto& b : state.books)
    if (b.open) closeBook(b.id);
}

void App::openSettings() {
  if (!widgetSettings_) widgetSettings_ = std::make_unique<WidgetSettingsWindow>(*this);
  widgetSettings_->show(WidgetSettingsWindow::Notes);
}

void App::applySettings() {
  for (auto& w : windows_) w->applySettings();
  if (calendar_) calendar_->applySettings();
  for (WidgetWindow* w : widgets()) w->refresh();  // el tinte cambia el color del cristal
  markDirty();
}

void App::toggleAutostart() {
  if (testMode_) return;  // con --data no se toca el registro de la instalación real
  wchar_t exe[MAX_PATH];
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  Autostart::setEnabled(!Autostart::isEnabled(), exe);
  state.settings.autostart = Autostart::isEnabled();
  markDirty();
}

void App::toggleSnap() {
  state.settings.snapAlign = !state.settings.snapAlign;
  markDirty();
}

SnapOffset App::snapOffset(const SnapRect& moving, uint64_t exceptBook, HWND exceptWindow) {
  if (!state.settings.snapAlign) return {};
  const RECT mr{moving.l, moving.t, moving.r, moving.b};
  const HMONITOR mon = MonitorFromRect(&mr, MONITOR_DEFAULTTONEAREST);
  std::vector<SnapRect> others;
  auto add = [&](const RECT& r) {
    if (MonitorFromRect(&r, MONITOR_DEFAULTTONEAREST) == mon) others.push_back({r.left, r.top, r.right, r.bottom});
  };
  for (const auto& w : windows_) {
    const Book* b = findBook(state, w->bookId());
    if (b && b->open && w->bookId() != exceptBook && IsWindowVisible(w->hwnd())) add(w->sheetScreenRect());
  }
  std::vector<HWND> others2;
  if (calendar_) others2.push_back(calendar_->hwnd());
  for (WidgetWindow* w : widgets()) others2.push_back(w->hwnd());
  for (HWND h : others2) {
    if (h == exceptWindow) continue;
    RECT r;
    GetWindowRect(h, &r);
    add(r);
  }
  UINT dx = 96, dy = 96;
  GetDpiForMonitor(mon, MDT_EFFECTIVE_DPI, &dx, &dy);
  // Centro del monitor entero (con la barra de tareas), que es donde queda centrado el fondo de pantalla.
  MONITORINFO mi{sizeof(mi)};
  const bool hasScreen = GetMonitorInfoW(mon, &mi) != FALSE;
  const SnapRect screen{mi.rcMonitor.left, mi.rcMonitor.top, mi.rcMonitor.right, mi.rcMonitor.bottom};
  return snapEdges(moving, others, static_cast<int>(kSnapDip * dx / 96), hasScreen ? &screen : nullptr);
}

void App::toggleIcsAssoc() {
  if (testMode_) return;  // con --data no se toca el registro de la instalación real
  FileAssoc::setRegistered(!FileAssoc::isRegistered(), exePath());
}

void App::importFile(const std::wstring& path) {
  if (importQueue_.size() >= kMaxQueuedImports) return;
  importQueue_.push_back(path);
  PostMessageW(msgWnd_, kImportMsg, 0, 0);  // fuera del mensaje que lo trae (WM_COPYDATA, WM_DROPFILES)
}

void App::importPanelClosed() { PostMessageW(msgWnd_, kImportMsg, 0, 0); }

void App::processImports() {
  if (importQueue_.empty() || (calendar_ && calendar_->importOpen())) return;  // espera a que se cierre
  const std::wstring path = std::move(importQueue_.front());
  importQueue_.pop_front();
  importNow(path);
  if (!importQueue_.empty()) PostMessageW(msgWnd_, kImportMsg, 0, 0);  // si esta solo dio un aviso, la siguiente
}

void App::importNow(const std::wstring& path) {
  auto notice = [&](const std::wstring& text) {
    if (tray_ && !text.empty()) tray_->notify(L"DeskBoard", text);
  };
  bool tooBig = false;
  std::optional<std::string> data = readSmallFile(path, kMaxImportBytes, &tooBig);
  if (!data) {
    notice(tooBig ? L"El archivo es demasiado grande" : L"No se ha podido abrir el archivo");
    return;
  }
  const Date today = localToday();
  std::vector<ImportedEvent> imported;
  if (const auto cal = readInvitation(*data, endsWithNoCase(path, L".eml")))
    imported = toImported(*cal, today, TimeZones::utcToLocal, TimeZones::zoneByName);
  const ImportPlan plan = planImport(events, imported, today);
  const ImportAction a = plan.action;
  const bool batchChanged = a == ImportAction::Batch && plan.added + plan.updated > 0;
  if (batchChanged || a == ImportAction::MarkCancelled) {  // ya aplicados por planImport
    markEventsDirty();
    if (calendar_) calendar_->eventsChanged();
  }
  if (a == ImportAction::OpenNew || a == ImportAction::OpenUpdate || batchChanged) {
    if (!calendar_) toggleCalendar();  // la invitación se ve en el calendario
    if (a == ImportAction::Batch) calendar_->eventsChanged();
    else calendar_->importPlan(plan);
  }
  notice(importNotice(plan, imported));
}

void App::cancelEvent(uint64_t id) {
  if (!setCancelled(events, id, true)) return;
  markEventsDirty();
  if (calendar_) calendar_->eventsChanged();
}

void App::showAgendaFromNotice() {
  if (!calendar_) toggleCalendar();
  calendar_->openAgendaInFront();
}

bool App::widgetVisible(WidgetTab t) const {
  switch (t) {
    case WidgetTab::Clock: return state.settings.clock.visible;
    case WidgetTab::Date: return state.settings.date.visible;
    case WidgetTab::Monitor: return state.settings.monitor.visible;
    case WidgetTab::NextEvent: return state.settings.nextEvent.visible;
  }
  return false;
}

std::vector<WidgetWindow*> App::widgets() const {
  std::vector<WidgetWindow*> v;
  if (clock_) v.push_back(clock_.get());
  if (date_) v.push_back(date_.get());
  if (monitor_) v.push_back(monitor_.get());
  if (nextEvent_) v.push_back(nextEvent_.get());
  return v;
}

void App::createWidget(WidgetTab t) {
  WidgetWindow* w = nullptr;
  switch (t) {
    case WidgetTab::Clock: w = (clock_ = std::make_unique<ClockWindow>(*this)).get(); break;
    case WidgetTab::Date: w = (date_ = std::make_unique<DateWindow>(*this)).get(); break;
    case WidgetTab::Monitor: w = (monitor_ = std::make_unique<MonitorWindow>(*this)).get(); break;
    case WidgetTab::NextEvent: w = (nextEvent_ = std::make_unique<NextEventWindow>(*this)).get(); break;
  }
  w->show();
}

void App::toggleWidget(WidgetTab t) {
  bool& visible = t == WidgetTab::Clock  ? state.settings.clock.visible
                  : t == WidgetTab::Date ? state.settings.date.visible
                  : t == WidgetTab::Monitor ? state.settings.monitor.visible
                                            : state.settings.nextEvent.visible;
  visible = !visible;
  if (visible) {
    monitors = enumerateMonitors();
    createWidget(t);
  } else {
    switch (t) {  // sin el widget no queda temporizador
      case WidgetTab::Clock: clock_.reset(); break;
      case WidgetTab::Date: date_.reset(); break;
      case WidgetTab::Monitor: monitor_.reset(); break;
      case WidgetTab::NextEvent: nextEvent_.reset(); break;
    }
    releaseFreeMemory();
  }
  markDirty();
}

void App::requestToggleWidget(WidgetTab t) { PostMessageW(msgWnd_, kToggleWidgetMsg, static_cast<WPARAM>(t), 0); }

void App::openWidgetSettings(WidgetTab t) {
  if (t != WidgetTab::NextEvent && !widgetVisible(t)) toggleWidget(t);
  if (!widgetSettings_) widgetSettings_ = std::make_unique<WidgetSettingsWindow>(*this);
  widgetSettings_->show(t == WidgetTab::Date      ? WidgetSettingsWindow::Date
                        : t == WidgetTab::Monitor ? WidgetSettingsWindow::Monitor
                                                  : WidgetSettingsWindow::Clock);
}

bool App::downloadFont(const std::wstring& label, WidgetTab target) {
  const int i = fontIndex(label);
  if (downloadingFont_ || i < 0 || !kFontChoices[static_cast<size_t>(i)].url) return false;
  downloadingFont_ = true;
  fontLabel_ = label;
  fontTarget_ = target;
  if (const std::wstring* file = fontPreviewFile(label)) {  // ya bajada para la vista previa: se instala esa
    fontDownloaded(*file, true);
    return true;
  }
  FontInstaller::download(kFontChoices[static_cast<size_t>(i)].url, msgWnd_, kFontDownloadedMsg);
  return true;
}

// En el hilo de la interfaz: instala lo descargado y lo aplica a quien lo pidió.
void App::fontDownloaded(std::wstring path, bool fromPreview) {
  downloadingFont_ = false;
  const std::wstring family = path.empty() ? L"" : FontInstaller::install(path);
  if (fromPreview) dropFontPreview(fontLabel_);  // ya instalada: la de la vista previa sobra
  else if (!path.empty()) DeleteFileW(path.c_str());
  if (family.empty()) {
    if (tray_) tray_->notify(L"DeskBoard", L"No se pudo descargar la fuente " + fontLabel_);
    if (widgetSettings_) widgetSettings_->fontsChanged();
    return;
  }
  FontInstaller::refresh();
  (fontTarget_ == WidgetTab::Date ? state.settings.date.font : state.settings.clock.font) = fontLabel_;
  widgetSettingsChanged();
  if (widgetSettings_) widgetSettings_->fontsChanged();
}

void App::requestFontPreview(const std::wstring& label) {
  const int i = fontIndex(label);
  if (i < 0 || !kFontChoices[static_cast<size_t>(i)].url || fontPreviewFile(label)) return;
  previewLoading_.resize(kFontChoices.size());
  if (previewLoading_[static_cast<size_t>(i)]) return;
  previewLoading_[static_cast<size_t>(i)] = true;
  FontInstaller::download(kFontChoices[static_cast<size_t>(i)].url, msgWnd_, kFontPreviewMsg, static_cast<WPARAM>(i));
}

void App::fontPreviewArrived(size_t index, const std::wstring& path) {
  if (index >= kFontChoices.size()) return;
  if (index < previewLoading_.size()) previewLoading_[index] = false;
  const std::wstring label = kFontChoices[index].label;
  // Con la configuración ya cerrada no hace falta: se borra.
  const bool ok = widgetSettings_ && !path.empty() && setFontPreview(label, path);
  if (!ok && !path.empty()) DeleteFileW(path.c_str());
  if (widgetSettings_) widgetSettings_->previewArrived(label, ok);
}

void App::requestCloseWidgetSettings() { PostMessageW(msgWnd_, kCloseWidgetSettingsMsg, 0, 0); }

void App::widgetSettingsChanged() {
  for (WidgetWindow* w : widgets()) w->applySettings();
  markDirty();
}

void App::toggleCalendar() {
  CalendarSettings& c = state.settings.calendar;
  c.visible = !c.visible;
  if (c.visible) {
    monitors = enumerateMonitors();
    calendar_ = std::make_unique<CalendarWindow>(*this);
    calendar_->show();
    lastNotified_ = localToday();  // mostrarlo desde el menú no avisa: solo el inicio y el cambio de día
    scheduleMidnight();
  } else {
    calendar_.reset();
    KillTimer(msgWnd_, kMidnightTimer);
  }
  markDirty();
}

void App::notifyDigest(const Date& today) {
  const Digest g = computeDigest(events, today);
  if (!g.empty() && tray_) tray_->notify(digestTitle(g), digestText(g));
}

void App::onDayTick() {
  if (!calendar_) {
    KillTimer(msgWnd_, kMidnightTimer);
    return;
  }
  const Date today = localToday();
  if (today != lastNotified_) {  // un temporizador adelantado o un cambio de hora del mismo día no repiten aviso
    lastNotified_ = today;
    notifyDigest(today);
    calendar_->onDayChanged();
  }
  scheduleMidnight();
}

void App::scheduleMidnight() { SetTimer(msgWnd_, kMidnightTimer, msToNextMidnight(), nullptr); }

void App::requestToggleCalendar() { PostMessageW(msgWnd_, WM_COMMAND, Tray::kCalendarCmd, 0); }

void App::calendarMoved(const RECT& px, int wDip, int hDip) {
  CalendarSettings& c = state.settings.calendar;
  c.place = placementFromRect(px, monitors);
  c.place.w = wDip;
  c.place.h = hDip;
  clampCalendarSize(c.place);
  c.placed = true;
  markDirty();
}

// Monitores conectados/desconectados, resolución o escala: cada nota vuelve a su monitor si está, o pasa
// temporalmente al principal sin olvidar el suyo (resolvePlacement no modifica book.place).
void App::onDisplayChanged() {
  monitors = enumerateMonitors();
  for (auto& w : windows_) w->reposition(monitors);
  if (calendar_) calendar_->reposition(monitors);
  for (WidgetWindow* w : widgets()) w->reposition(monitors);
}

void App::commitPendingEdits() {
  for (auto& w : windows_) w->commitPendingEdit();
}

void App::exit() {
  commitPendingEdits();
  saveNow();
  widgetSettings_.reset();  // y los archivos de las vistas previas de fuentes
  Renderer::release();
  clearFontPreviews();
  PostQuitMessage(0);
}

NoteWindow* App::windowFor(uint64_t id) {
  for (auto& w : windows_)
    if (w->bookId() == id) return w.get();
  return nullptr;
}

// La ventana puede estar procesando el clic que la cierra: se oculta ya y se destruye al volver al bucle.
void App::closeWindow(uint64_t id) {
  NoteWindow* w = windowFor(id);
  if (!w) return;
  w->hide();
  pendingClose_.push_back(id);
  PostMessageW(msgWnd_, kReapMsg, 0, 0);
}

void App::reapClosedWindows() {
  for (uint64_t id : pendingClose_) {
    const Book* b = book(id);
    if (b && b->open) continue;  // se volvió a abrir entre medias
    std::erase_if(windows_, [id](const std::unique_ptr<NoteWindow>& w) { return w->bookId() == id; });
  }
  pendingClose_.clear();
}

void App::closeBook(uint64_t id) {
  Book* b = book(id);
  if (!b) return;
  b->open = false;
  closeWindow(id);
  markDirty();
}

void App::deletePage(uint64_t id) {
  if (deleteCurrentPage(state, id)) closeWindow(id);
  else if (NoteWindow* w = windowFor(id)) w->refresh();
  markDirty();
}

void App::mergeBooks(uint64_t targetId, uint64_t sourceId) {
  if (targetId == sourceId) return;
  closeWindow(sourceId);
  mergeInto(state, targetId, sourceId);
  if (NoteWindow* w = windowFor(targetId)) w->refresh();
  markDirty();
}

void App::detachAndDrag(uint64_t bookId, size_t pageIndex, POINT cursor) {
  NoteWindow* src = windowFor(bookId);
  Book* b = book(bookId);
  if (!src || !b || b->pages.size() < 2) return;
  const float s = src->dpi() / 96.f;
  const POINT grab{static_cast<LONG>(30 * s), static_cast<LONG>(12 * s)};
  const RECT r{cursor.x - grab.x, cursor.y - grab.y, cursor.x - grab.x + static_cast<LONG>(b->place.w * s),
               cursor.y - grab.y + static_cast<LONG>(b->place.h * s)};
  Placement p = placementFromRect(r, monitors);
  p.w = b->place.w;
  p.h = b->place.h;
  const uint64_t nid = detachPage(state, bookId, pageIndex, p);  // invalida b
  if (!nid) return;
  src->refresh();
  openWindow(nid);
  markDirty();
  drag.begin(*this, nid, grab, false);
}

void App::scheduleTrim() { SetTimer(msgWnd_, kTrimTimer, kTrimDelayMs, nullptr); }

// Mientras se usa DeskBoard (una de sus ventanas está delante) se espera: al dejarlo llega WM_ACTIVATEAPP.
void App::trimNow() {
  DWORD pid = 0;
  GetWindowThreadProcessId(GetForegroundWindow(), &pid);
  if (pid == GetCurrentProcessId()) return;
  Renderer::release();
  releaseFreeMemory();
}

void App::markDirty() {
  dirty_ = true;
  SetTimer(msgWnd_, kSaveTimer, kSaveDelayMs, nullptr);
}

void App::markEventsDirty() {
  if (nextEvent_) nextEvent_->refresh();
  eventsDirty_ = true;
  SetTimer(msgWnd_, kSaveTimer, kSaveDelayMs, nullptr);
}

void App::saveNow() {
  KillTimer(msgWnd_, kSaveTimer);
  bool failed = false;  // un archivo que falla no impide guardar el otro
  if (dirty_) {
    if (saveState(dataDir, state)) dirty_ = false;
    else failed = true;
  }
  if (eventsDirty_) {
    if (saveEvents(dataDir, events)) eventsDirty_ = false;
    else failed = true;
  }
  if (failed) SetTimer(msgWnd_, kSaveTimer, kSaveRetryMs, nullptr);  // reintento: el temporizador solo vive mientras falle
  else scheduleTrim();  // 1 s después del último cambio: si ya no se usa DeskBoard, se suelta el dibujo
}

LRESULT CALLBACK App::msgProc(HWND h, UINT msg, WPARAM wp, LPARAM lp) {
  if (msg == WM_NCCREATE) {
    auto* app = static_cast<App*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
    app->msgWnd_ = h;  // antes de que CreateWindowExW vuelva: DefWindowProc necesita la ventana real
    SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(app));
  }
  auto* self = reinterpret_cast<App*>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (!self) return DefWindowProcW(h, msg, wp, lp);
  return self->handleMsg(msg, wp, lp);
}

LRESULT App::handleMsg(UINT msg, WPARAM wp, LPARAM lp) {
  switch (msg) {
    case WM_TIMER:
      if (wp == kSaveTimer) saveNow();
      if (wp == kTrayTimer && (!tray_ || tray_->add() || ++trayRetries_ >= kTrayMaxRetries))
        KillTimer(msgWnd_, kTrayTimer);
      if (wp == kTrimTimer) {
        KillTimer(msgWnd_, kTrimTimer);
        trimNow();
      }
      if (wp == kMidnightTimer) {
        KillTimer(msgWnd_, kMidnightTimer);
        onDayTick();
      }
      return 0;
    case WM_POWERBROADCAST:  // el temporizador no avanza con el equipo dormido
      if (wp == PBT_APMRESUMEAUTOMATIC) {
        onDayTick();
        for (WidgetWindow* w : widgets()) w->refresh();
      }
      return TRUE;
    case WM_TIMECHANGE:
      onDayTick();
      for (WidgetWindow* w : widgets()) w->refresh();
      return 0;
    case kCloseWidgetSettingsMsg:
      widgetSettings_.reset();
      Renderer::release();  // suelta las fuentes de las vistas previas antes de borrar sus archivos
      clearFontPreviews();
      return 0;
    case kToggleWidgetMsg:
      toggleWidget(static_cast<WidgetTab>(wp));
      return 0;
    case kFontDownloadedMsg: {
      std::unique_ptr<std::wstring> path(reinterpret_cast<std::wstring*>(lp));
      fontDownloaded(path ? *path : L"");
      return 0;
    }
    case kFontPreviewMsg: {
      std::unique_ptr<std::wstring> path(reinterpret_cast<std::wstring*>(lp));
      fontPreviewArrived(static_cast<size_t>(wp), path ? *path : L"");
      return 0;
    }
    case kVolumeMsg:
      if (monitor_ && wp == AudioVolume::kDevices) monitor_->audioDevicesChanged();
      else if (monitor_) monitor_->volumeChanged();
      return 0;
    case kReapMsg:
      reapClosedWindows();
      return 0;
    case kShowAllMsg:
      showAll();
      return 0;
    case kImportMsg:
      processImports();
      return 0;
    case WM_ACTIVATEAPP:  // también llega a esta ventana oculta: DeskBoard ha dejado de estar delante
      if (!wp) scheduleTrim();
      return 0;
    case WM_COPYDATA: {  // una segunda instancia con un archivo (doble clic en un .ics)
      const auto* cds = reinterpret_cast<const COPYDATASTRUCT*>(lp);
      if (!cds || cds->dwData != kImportCopyData || !cds->lpData || cds->cbData < sizeof(wchar_t) ||
          cds->cbData > 64 * 1024)
        return FALSE;
      std::wstring path(static_cast<const wchar_t*>(cds->lpData), cds->cbData / sizeof(wchar_t));
      path.resize(wcsnlen(path.c_str(), path.size()));
      importFile(path);  // solo la pone en cola: la otra instancia no espera a que se importe
      return TRUE;
    }
    case Tray::kCallbackMsg:
      if (tray_) tray_->onCallback(lp);
      return 0;
    case WM_COMMAND:
      if (tray_) tray_->execute(LOWORD(wp));
      return 0;
    case WM_DISPLAYCHANGE:
    case WM_DPICHANGED:
      onDisplayChanged();
      return 0;
    case WM_SETTINGCHANGE:
      if (wp == SPI_SETWORKAREA) onDisplayChanged();
      if (wp == SPI_SETDESKWALLPAPER) {  // nuevo fondo: las partes sin cristal de las libretas cambian de color
        Wallpaper::reload();
        for (auto& w : windows_) w->applySettings();
        for (WidgetWindow* w : widgets()) w->refresh();
      }
      return 0;
    case WM_CLOSE:  // taskkill sin /f, instaladores, Restart Manager: salir guardando, no quedarse sin ventana
      exit();
      return 0;
    case WM_DESTROY:
      PostQuitMessage(0);
      return 0;
    case WM_QUERYENDSESSION:
      commitPendingEdits();
      saveNow();
      return TRUE;
    case WM_ENDSESSION:
      if (wp) {
        commitPendingEdits();
        saveNow();
      }
      return 0;
  }
  if (msg == taskbarCreatedMsg_ && taskbarCreatedMsg_ && tray_) {
    tray_->add();  // el Explorador se ha reiniciado
    return 0;
  }
  return DefWindowProcW(msgWnd_, msg, wp, lp);
}
