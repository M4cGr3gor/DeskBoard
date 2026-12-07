#pragma once
// Calendario de cristal en el escritorio, redimensionable entre kCalW x kCalH y kCalMaxW x kCalMaxH.
// Es dueño de sus paneles y los coloca.
#include <algorithm>
#include <memory>
#include <vector>

#include "model/Dates.h"
#include "model/Import.h"
#include "platform/Monitors.h"
#include "ui/CalendarLayout.h"
#include "ui/GlassWindow.h"

class AgendaPanel;
class DayPanel;
class EventPanel;

class CalendarWindow : public GlassWindow {
 public:
  explicit CalendarWindow(App&);
  ~CalendarWindow() override;
  void show();
  void refresh();        // eventos o ajustes cambiados: repinta (y los paneles abiertos)
  void applySettings();  // tinte / transparencia, también en los paneles abiertos
  void reposition(const std::vector<MonitorInfo>&);
  void onDayChanged();   // medianoche: el "hoy" se calcula al pintar

  // Paneles en cadena (calendario -> día -> evento). Se crean al abrirlos y se destruyen al cerrarlos.
  enum class Close { Top, Day, Editor, Agenda };  // Top = Esc: primero el editor, luego el día o la lista
  void openDay(const Date&);
  void openEditor(const Date&, uint64_t eventId);  // 0 = evento nuevo
  // Invitación importada (OpenNew / OpenUpdate): editor relleno en su día.
  void importPlan(const ImportPlan&);
  bool importOpen() const { return importPanel_ != ImportPanel::None; }  // esperando respuesta a una importación
  void requestClose(Close);  // desde un panel: se cierra fuera de su propio mensaje
  void openAgenda();                    // todos los eventos, en el hueco del panel del día
  void openAgendaInFront();             // lo mismo, delante de las demás ventanas (clic en una notificación)
  void requestOpenDay(const Date&);     // desde la lista: lleva el calendario a ese día y abre su panel
  void editFromAgenda(const Date&, uint64_t eventId);  // desde la lista: editor junto a ella, en ese día
  void eventsChanged();      // marcas, línea inferior y lista del día
  void eventDeleted(uint64_t id);
  void layoutPanels();
  float heightDip() const { return sizeH_; }

 protected:
  void paint(float wDip, float hDip) override;
  LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) override;
  void onDpiChanged() override;

 private:
  uint32_t color() const;
  void showMonth(int y, int m);
  void onClick(float x, float y, bool shift = false);
  void finishDrag();
  void relayout();                  // layout_ con el tamaño y la paleta actuales
  void resizeTo(float w, float h);  // DIPs, ya limitados
  void closeDay();
  void closeEditor();
  bool closeTopPanel();
  void closeAgenda();
  bool anyPanel() const { return day_ || editor_ || agenda_; }
  void releasePanelMemory();
  // Clic fuera del calendario y sus paneles: cierra el de arriba (el editor, luego el día), sin guardar.
  // El gancho de ratón solo existe mientras hay algún panel abierto.
  void watchOutsideClicks(bool on);
  static LRESULT CALLBACK mouseHook(int code, WPARAM wp, LPARAM lp);

  void clearRange();
  void newRangeEvent();             // "+ Evento" con un rango: editor de un evento de varios días
  Date rangeFirst() const { return std::min(rangeA_, rangeB_); }
  Date rangeLast() const { return std::max(rangeA_, rangeB_); }

  CalendarLayout layout_;
  int viewY_ = 0, viewM_ = 0;
  Date selected_;
  // Rango de días elegido arrastrando por la cuadrícula o con Mayús+clic (para un evento de varios días).
  bool hasRange_ = false, cellPressed_ = false;
  Date rangeA_, rangeB_, anchor_;
  bool paletteOpen_ = false;
  float sizeW_ = kCalW, sizeH_ = kCalH;  // DIPs
  // Arrastre directo desde la cabecera (sin fantasma) o redimensionado desde la esquina
  bool pressed_ = false, dragging_ = false, resizing_ = false;
  POINT pressCursor_{}, pressWindow_{};
  float startW_ = 0, startH_ = 0;
  enum class ImportPanel { None, Editor };  // panel abierto por una importación
  ImportPanel importPanel_ = ImportPanel::None;
  void endImport(ImportPanel closing);  // si se cierra el panel de la importación, avisa a App
  std::unique_ptr<DayPanel> day_;
  std::unique_ptr<EventPanel> editor_;
  std::unique_ptr<AgendaPanel> agenda_;
};
