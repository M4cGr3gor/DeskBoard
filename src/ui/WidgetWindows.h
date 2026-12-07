#pragma once
// Widgets de fecha, monitor del sistema y próximo evento (sobre WidgetWindow).
#include <memory>
#include <vector>

#include "platform/AudioVolume.h"
#include "platform/SystemStats.h"
#include "ui/TipWindow.h"
#include "ui/WidgetPainters.h"
#include "ui/WidgetWindow.h"

// Fecha al estilo Rainmeter: solo texto. Tic al empezar el siguiente minuto si muestra la hora; si no, a medianoche.
class DateWindow : public WidgetWindow {
 public:
  explicit DateWindow(App&);

 protected:
  Placement& place() override;
  bool& placed() override;
  float defaultWidth() const override;
  float minWidth() const override;
  float maxWidth() const override;
  float heightFor(float width) const override;
  float defaultTop() const override { return 380.f; }
  void draw(Renderer&, float wDip, float hDip) override;
  int msToNextTick() const override;
  void buildMenu(HMENU) override;
  void onMenu(UINT id) override;
};

// Monitor del sistema: mide cada 1, 2 o 5 s, pero nada mientras lo tapan otras ventanas.
class MonitorWindow : public WidgetWindow {
 public:
  explicit MonitorWindow(App&);
  void volumeChanged();         // desde App: Windows avisó de un cambio de volumen
  void audioDevicesChanged();   // desde App: se conectó, quitó o cambió el altavoz predeterminado

 protected:
  Placement& place() override;
  bool& placed() override;
  float defaultWidth() const override;
  float minWidth() const override;
  float maxWidth() const override;
  float heightFor(float width) const override;
  float defaultTop() const override { return 560.f; }  // bajo la fecha
  void draw(Renderer&, float wDip, float hDip) override;
  int msToNextTick() const override;
  void onTick() override;
  bool pauseWhenCovered() const override { return true; }
  void buildMenu(HMENU) override;
  void onMenu(UINT id) override;
  bool beginDragAt(float xDip, float yDip) override;
  void dragTo(float xDip, float yDip) override;
  LPCWSTR cursorAt(float xDip, float yDip) const override;
  bool wantsHover() const override;
  void onHover(float xDip, float yDip) override;
  void onHoverMove(float xDip, float yDip) override;
  void onHoverEnd() override;

 private:
  MonitorStyle style() const;
  const ProcessUsage* processAt(float xDip, float yDip, int& list, int& row) const;
  void showTip();  // el popup del proceso de la fila tipList_/tipRow_, con los datos de ahora
  bool onVolumeBar(float xDip, float yDip) const;
  void syncVolume();  // crea o suelta el acceso al audio según la variante y la opción

  SystemStats stats_;
  SystemSample last_;
  TopProcesses top_;          // la última medida de procesos (se repite en los tics entre medidas)
  ULONGLONG procAt_ = 0;      // cuándo se midieron (0: nunca o con la opción apagada)
  TipWindow tip_;             // popup de un proceso (solo existe la ventana mientras se ve)
  int tipList_ = -1, tipRow_ = -1;
  POINT tipCursor_{};
  uint32_t detailsPid_ = 0;
  std::wstring detailsName_;   // ruta y descripción del último proceso del popup (no se piden en cada medida)
  ProcessDetails details_;
  MonitorHistories hist_;
  std::unique_ptr<AudioVolume> volume_;
};

// Próximo evento (o los tres siguientes). Su color se elige con el punto de arriba a la izquierda (paleta de 16,
// como notas y calendario) y su transparencia es la de las notas y el calendario. Cambia solo al empezar un evento
// de hoy, a medianoche o cuando cambian los eventos.
// Los eventos de hoy laten (un destello suave cada 3 s) hasta que se hace clic en el widget: solo entonces repinta
// a menudo, y nada mientras lo tapan otras ventanas. Clic derecho sobre un evento: cancelarlo.
class NextEventWindow : public WidgetWindow {
 public:
  explicit NextEventWindow(App&);

 protected:
  Placement& place() override;
  bool& placed() override;
  float defaultWidth() const override { return 230.f; }
  float minWidth() const override { return 170.f; }
  float maxWidth() const override { return 520.f; }
  float heightFor(float width) const override;
  float defaultTop() const override { return 750.f; }  // bajo el monitor
  void draw(Renderer&, float wDip, float hDip) override;
  int msToNextTick() const override;
  void buildMenu(HMENU) override;
  void onMenu(UINT id) override;
  void onClickAt(float xDip, float yDip) override;
  LPCWSTR cursorAt(float xDip, float yDip) const override;
  void onTimer(UINT_PTR id) override;

 private:
  RectF colorDot(float wDip) const;
  std::vector<RectF> swatches(float wDip, float hDip) const;  // con la paleta abierta
  std::vector<const Event*> shown() const;                    // los eventos que enseña ahora
  int rowAt(float yDip) const;                                // índice en shown(), o -1
  bool blinks(const Event&) const;                            // de hoy y sin clic todavía
  void syncPulse(bool want);                                  // arranca o para el latido

  bool paletteOpen_ = false;
  std::vector<uint64_t> seen_;  // eventos de hoy ya vistos (clic en el widget); se olvida al cambiar de día
  Date seenDay_{};
  bool pulsing_ = false;
  uint64_t pulseStart_ = 0;  // GetTickCount64 al empezar a latir
  float level_ = 0.f;        // brillo del destello en el fotograma actual
  uint64_t menuEvent_ = 0;   // el evento bajo el clic derecho
};
