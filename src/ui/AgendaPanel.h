#pragma once
// Panel con todos los eventos, agrupados por día y ordenados por fecha y hora. Ocupa el hueco del panel del día.
// Un clic en un evento abre su editor al lado; en la cabecera de un día, lleva el calendario a ese día y abre su
// panel. La papelera borra el evento del todo, tras confirmar en la propia fila.
#include <vector>

#include "model/Events.h"
#include "ui/GlassWindow.h"
#include "ui/NoteLayout.h"

class CalendarWindow;

class AgendaPanel : public GlassWindow {
 public:
  AgendaPanel(App&, CalendarWindow&);
  void show();
  void reload();  // los eventos cambiaron
  float heightDip() const;

 protected:
  void paint(float wDip, float hDip) override;
  LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) override;

 private:
  float contentHeight() const;
  float maxScroll() const;
  RectF listRect(float hDip) const;

  CalendarWindow& cal_;
  std::vector<AgendaRow> rows_;
  std::vector<float> tops_;  // posición de cada fila dentro de la lista
  float scrollY_ = 0;
  uint64_t confirmId_ = 0;  // evento que pide "¿Eliminar? Sí / No"
};
