#pragma once
// Panel para añadir o editar un evento: título (obligatorio), hora y descripción opcionales y recordatorios.
// Lo escrito sin guardar se descarta al cerrar, igual que con Cancelar.
#include <optional>

#include "model/Dates.h"
#include "model/Events.h"
#include "ui/CalendarLayout.h"
#include "ui/GlassWindow.h"
#include "ui/TextField.h"

class CalendarWindow;

class EventPanel : public GlassWindow {
 public:
  // eventId 0 = nuevo. draft: invitación importada que rellena los campos (y su uid se guarda con el evento).
  // end posterior a la fecha: evento nuevo de varios días (rango elegido en el calendario).
  EventPanel(App&, CalendarWindow&, Date, uint64_t eventId, std::optional<Event> draft = std::nullopt,
             Date end = {});
  void show();
  uint64_t eventId() const { return eventId_; }

 protected:
  void paint(float wDip, float hDip) override;
  LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) override;

 private:
  TextField* field(int i);
  void focusField(int i);
  void onMouseDown(float x, float y, bool shift);
  void save();
  bool canRemove() const;  // editando un evento que existe
  void remove();           // lo borra del todo y cierra el editor

  CalendarWindow& cal_;
  Date date_;
  uint64_t eventId_;
  std::wstring uid_;    // de la invitación importada; vacío si no viene de una
  bool moved_ = false;  // invitación que cambia de día un evento ya importado
  EventPanelLayout layout_;
  // Hora en dos campos de 2 cifras (24 h): las letras ni se pueden escribir.
  TextField title_{false, L""}, hour_{false, L"hh", 2, true}, minute_{false, L"mm", 2, true}, desc_{true, L""};
  // Evento de varios días (sin hora): primer y último día, dd/mm/aaaa, en lugar de las horas y los minutos.
  bool multiDay_ = false;
  TextField from_{false, L"dd/mm/aaaa", 10}, to_{false, L"dd/mm/aaaa", 10};
  static constexpr int kFields = 4;
  int focus_ = 0;  // 0 título, 1 horas (o primer día), 2 minutos (o último día), 3 descripción
  bool checks_[3] = {};
  bool titleError_ = false, hourError_ = false;
  bool confirmRemove_ = false;  // "Eliminar" pulsado una vez: el segundo clic borra
  bool selecting_ = false;
  bool menuOnField_ = false;  // el último clic derecho cayó en un campo de texto
};
