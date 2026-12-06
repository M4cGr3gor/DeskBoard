#pragma once
// Icono junto al reloj: doble clic crea una nota; clic derecho abre el menú.
#include <windows.h>
#include <shellapi.h>

#include <string>

class App;

class Tray {
 public:
  static constexpr UINT kCallbackMsg = WM_APP + 3;
  static constexpr UINT kCalendarCmd = 7;  // "Mostrar calendario" (también por WM_COMMAND)

  Tray(App&, HWND msgWnd);
  ~Tray();
  Tray(const Tray&) = delete;
  Tray& operator=(const Tray&) = delete;

  bool add();  // también tras reiniciarse el Explorador (TaskbarCreated); false si la barra aún no está lista
  void onCallback(LPARAM);
  void execute(UINT cmd);  // opción del menú (también llega como WM_COMMAND a la ventana de mensajes)
  // Notificación de Windows desde el icono. Si el icono aún no está (inicio de sesión), sale en cuanto se añada.
  void notify(const std::wstring& title, const std::wstring& text);

 private:
  void showMenu();

  App& app_;
  NOTIFYICONDATAW nid_{};
  HICON icon_ = nullptr;
  bool added_ = false;
  std::wstring pendingTitle_, pendingText_;
};
