#include "app/Tray.h"

#include "app/App.h"
#include "platform/Autostart.h"
#include "platform/FileAssoc.h"

namespace {
enum MenuId : UINT {
  kNew = 1, kShowAll, kCloseAll, kSettings, kAutostart, kExit, kCalendar, kIcsAssoc, kSnap, kClock, kWidgetSettings,
  kDate, kMonitor, kNextEvent
};
static_assert(kCalendar == Tray::kCalendarCmd);
}

Tray::Tray(App& app, HWND msgWnd) : app_(app) {
  icon_ = static_cast<HICON>(LoadImageW(app.inst, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON),
                                        GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR));
  nid_.cbSize = sizeof nid_;
  nid_.hWnd = msgWnd;
  nid_.uID = 1;
  nid_.uFlags = NIF_ICON | NIF_MESSAGE | NIF_TIP | NIF_SHOWTIP;
  nid_.uCallbackMessage = kCallbackMsg;
  nid_.hIcon = icon_;
  wcscpy_s(nid_.szTip, L"DeskBoard");  // App llama a add() y lo reintenta si la barra aún no está lista
}

Tray::~Tray() {
  Shell_NotifyIconW(NIM_DELETE, &nid_);
  if (icon_) DestroyIcon(icon_);
}

bool Tray::add() {
  // Al iniciar sesión la barra de tareas puede no estar lista; si el icono ya existía, basta con actualizarlo.
  if (!Shell_NotifyIconW(NIM_ADD, &nid_) && !Shell_NotifyIconW(NIM_MODIFY, &nid_)) return false;
  nid_.uVersion = NOTIFYICON_VERSION_4;
  Shell_NotifyIconW(NIM_SETVERSION, &nid_);
  added_ = true;
  if (!pendingText_.empty()) {
    notify(pendingTitle_, pendingText_);
    pendingTitle_.clear();
    pendingText_.clear();
  }
  return true;
}

void Tray::notify(const std::wstring& title, const std::wstring& text) {
  NOTIFYICONDATAW n = nid_;
  n.uFlags = NIF_INFO;
  n.dwInfoFlags = NIIF_INFO;
  wcsncpy_s(n.szInfoTitle, title.c_str(), _TRUNCATE);
  wcsncpy_s(n.szInfo, text.c_str(), _TRUNCATE);
  if (added_ && Shell_NotifyIconW(NIM_MODIFY, &n)) return;
  pendingTitle_ = title;  // la barra aún no está lista: App reintenta add() y entonces se envía
  pendingText_ = text;
}

void Tray::onCallback(LPARAM lp) {
  switch (LOWORD(lp)) {
    case WM_LBUTTONDBLCLK: app_.newNote(); break;
    case WM_CONTEXTMENU: showMenu(); break;
    case NIN_BALLOONUSERCLICK: app_.showAgendaFromNotice(); break;  // para cancelar desde ahí
  }
}

void Tray::showMenu() {
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, MF_STRING, kNew, L"Nueva nota");
  // El total va tras un tabulador: Windows lo alinea a la derecha, como un atajo de teclado.
  const std::wstring showAll = L"Mostrar todas las notas\t" + std::to_wstring(totalNotes(app_.state));
  AppendMenuW(m, MF_STRING, kShowAll, showAll.c_str());
  AppendMenuW(m, MF_STRING, kCloseAll, L"Cerrar todas las notas");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING | (app_.state.settings.calendar.visible ? MF_CHECKED : MF_UNCHECKED), kCalendar,
              L"Mostrar calendario");
  auto check = [&](UINT id, bool on, const wchar_t* text) {
    AppendMenuW(m, MF_STRING | (on ? MF_CHECKED : MF_UNCHECKED), id, text);
  };
  const Settings& s = app_.state.settings;
  check(kNextEvent, s.nextEvent.visible, L"Mostrar próximo evento");
  check(kClock, s.clock.visible, L"Mostrar reloj");
  check(kDate, s.date.visible, L"Mostrar fecha");
  check(kMonitor, s.monitor.visible, L"Mostrar monitor del sistema");
  check(kSnap, s.snapAlign, L"Alinear al arrastrar");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kSettings, L"Configuración…");
  AppendMenuW(m, MF_STRING | (Autostart::isEnabled() ? MF_CHECKED : MF_UNCHECKED), kAutostart, L"Iniciar con Windows");
  AppendMenuW(m, MF_STRING | (FileAssoc::isRegistered() ? MF_CHECKED : MF_UNCHECKED), kIcsAssoc,
              L"Abrir archivos .ics con DeskBoard");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kExit, L"Salir");
  POINT pt;
  GetCursorPos(&pt);
  SetForegroundWindow(nid_.hWnd);  // necesario para que el menú se cierre al hacer clic fuera
  const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, pt.x, pt.y, 0, nid_.hWnd, nullptr);
  PostMessageW(nid_.hWnd, WM_NULL, 0, 0);
  DestroyMenu(m);
  execute(cmd);
}

void Tray::execute(UINT cmd) {
  switch (cmd) {
    case kNew: app_.newNote(); break;
    case kShowAll: app_.showAll(); break;
    case kCloseAll: app_.closeAll(); break;
    case kSettings: app_.openSettings(); break;
    case kAutostart: app_.toggleAutostart(); break;
    case kExit: app_.exit(); break;
    case kCalendar: app_.toggleCalendar(); break;
    case kIcsAssoc: app_.toggleIcsAssoc(); break;
    case kSnap: app_.toggleSnap(); break;
    case kClock: app_.toggleWidget(WidgetTab::Clock); break;
    case kDate: app_.toggleWidget(WidgetTab::Date); break;
    case kMonitor: app_.toggleWidget(WidgetTab::Monitor); break;
    case kNextEvent: app_.toggleWidget(WidgetTab::NextEvent); break;

  }
}
