#pragma once
// Dueño del estado, las ventanas de notas, el guardado diferido y los monitores.
#include <windows.h>

#include <deque>
#include <memory>
#include <string>
#include <vector>

#include "model/Events.h"
#include "model/Model.h"
#include "model/Snap.h"
#include "platform/Monitors.h"
#include "ui/DragController.h"

class CalendarWindow;
class ClockWindow;
class DateWindow;
class MonitorWindow;
class NextEventWindow;
class WidgetSettingsWindow;
class WidgetWindow;

enum class WidgetTab { Clock = 0, Date, Monitor, NextEvent };
class NoteWindow;
class Tray;

class App {
 public:
  App();
  ~App();
  int run(HINSTANCE, const wchar_t* cmdLine);

  void markDirty();        // guarda notas.json 1 s después del último cambio
  void markEventsDirty();  // lo mismo para eventos.json
  void saveNow();
  Book* book(uint64_t id) { return findBook(state, id); }
  NoteWindow* windowFor(uint64_t id);

  // Cerrar no borra nada (open=false); eliminar borra la hoja visible o, si es la última, la libreta.
  void closeBook(uint64_t id);
  void deletePage(uint64_t id);

  // Libretas
  void mergeBooks(uint64_t targetId, uint64_t sourceId);
  void detachAndDrag(uint64_t bookId, size_t pageIndex, POINT cursor);

  // Bandeja
  void newNote();
  void showAll();
  void closeAll();
  void openSettings();  // panel "Configuración" en la pestaña Notas
  void applySettings();  // tinte / transparencia en vivo en todas las notas
  void toggleAutostart();
  void toggleSnap();  // "Alinear al arrastrar"
  // Widgets (reloj, fecha, monitor del sistema, próximo evento)
  void toggleWidget(WidgetTab);
  void requestToggleWidget(WidgetTab);  // desde el propio widget: se hace fuera de su mensaje
  void openWidgetSettings(WidgetTab);   // si el widget de esa pestaña está oculto, lo muestra: hace de vista previa
  void requestCloseWidgetSettings();
  void widgetSettingsChanged();         // aplicar a los widgets visibles y guardar
  // Descarga e instala una fuente del catálogo y la aplica al reloj o a la fecha. false si ya hay una en curso.
  bool downloadFont(const std::wstring& label, WidgetTab target);
  // Baja (sin instalar) una fuente del catálogo para verla en las miniaturas. Avisa a la configuración al acabar.
  void requestFontPreview(const std::wstring& label);
  bool widgetVisible(WidgetTab) const;
  HWND msgWindow() const { return msgWnd_; }
  void toggleIcsAssoc();  // "Abrir archivos .ics con DeskBoard" (solo HKCU; en modo prueba no hace nada)
  void toggleCalendar();
  void exit();

  // Calendario
  void scheduleTrim();  // soltar Direct2D/DirectWrite y la memoria libre 2 s después (un solo disparo)
  // Alinear al arrastrar: cuánto mover `moving` (px de pantalla) para que un borde coincida con el mismo borde de
  // una nota, libreta (su hoja) o del calendario visibles en su monitor. Sin la opción activada, nada.
  // exceptWindow: la ventana que se mueve (calendario o widget), que no cuenta.
  SnapOffset snapOffset(const SnapRect& moving, uint64_t exceptBook, HWND exceptWindow);
  void showAgendaFromNotice();  // clic en una notificación: calendario con todos los eventos, delante
  void cancelEvent(uint64_t id);  // desde el próximo evento: tachado en el calendario, sin avisos; se guarda
  void requestToggleCalendar();       // desde la propia ventana del calendario: se hace fuera de su mensaje
  void calendarMoved(const RECT& px, int wDip, int hDip);  // fin del arrastre o del redimensionado

  // Invitación (.ics o .eml): se pone en cola y se importa al volver al bucle de mensajes, una cada vez. Muestra
  // el calendario si está oculto y abre el editor relleno, el día con la confirmación de borrado o un aviso.
  void importFile(const std::wstring& path);
  void importPanelClosed();  // el calendario cerró el panel de una importación: sigue con la siguiente

  static constexpr UINT kShowAllMsg = WM_APP + 1;  // lo envía una segunda instancia
  static constexpr UINT kVolumeMsg = WM_APP + 6;   // Windows cambió el volumen (monitor del sistema)
  static constexpr UINT kFontDownloadedMsg = WM_APP + 8;  // lParam = std::wstring* con el archivo descargado
  static constexpr UINT kFontPreviewMsg = WM_APP + 9;     // igual, con wParam = índice en kFontChoices
  static constexpr ULONG_PTR kImportCopyData = 0x44424943;  // "DBIC": WM_COPYDATA con la ruta de una segunda instancia

  HINSTANCE inst = nullptr;
  AppState state;
  std::vector<MonitorInfo> monitors;
  std::wstring dataDir;
  DragController drag;
  EventStore events;

 private:
  static LRESULT CALLBACK msgProc(HWND, UINT, WPARAM, LPARAM);
  LRESULT handleMsg(UINT, WPARAM, LPARAM);
  void openWindow(uint64_t id);
  void closeWindow(uint64_t id);

  void reapClosedWindows();
  // Avisos del calendario: al iniciar y al cambiar de día (medianoche, vuelta de suspensión, cambio de hora).
  void notifyDigest(const Date& today);
  void onDayTick();
  void scheduleMidnight();
  void onDisplayChanged();
  void commitPendingEdits();
  void trimNow();  // si DeskBoard no está delante: Renderer::release y releaseFreeMemory
  void processImports();  // la siguiente de la cola, si no hay ya una esperando respuesta
  void importNow(const std::wstring& path);  // lo escrito sin confirmar en "Añadir tarea", antes de apagar o salir

  HWND msgWnd_ = nullptr;
  bool dirty_ = false;
  bool eventsDirty_ = false;
  Date lastNotified_{};  // último día avisado automáticamente
  std::vector<uint64_t> pendingClose_;  // ventanas ya ocultas que se destruyen fuera de su propio mensaje
  std::unique_ptr<Tray> tray_;
  std::deque<std::wstring> importQueue_;  // varios .ics abiertos a la vez: uno detrás de otro
  UINT taskbarCreatedMsg_ = 0;
  int createdThisSession_ = 0;  // para colocar notas nuevas en cascada
  int trayRetries_ = 0;
  bool testMode_ = false;  // --data=: carpeta de pruebas, sin instancia única ni cambios en el registro
  std::vector<std::unique_ptr<NoteWindow>> windows_;
  std::unique_ptr<CalendarWindow> calendar_;
  std::unique_ptr<ClockWindow> clock_;
  std::unique_ptr<DateWindow> date_;
  std::unique_ptr<MonitorWindow> monitor_;
  std::unique_ptr<NextEventWindow> nextEvent_;
  std::unique_ptr<WidgetSettingsWindow> widgetSettings_;
  std::vector<WidgetWindow*> widgets() const;  // los visibles
  void fontDownloaded(std::wstring path, bool fromPreview = false);
  void fontPreviewArrived(size_t index, const std::wstring& path);
  std::vector<bool> previewLoading_;  // por índice de kFontChoices
  bool downloadingFont_ = false;
  std::wstring fontLabel_;  // la que se descarga
  WidgetTab fontTarget_{};
  void createWidget(WidgetTab);
};
