#pragma once
// Panel con los eventos de un día: lista ordenada por hora, editar, eliminar (con confirmación) y "Añadir evento".
#include <dwrite.h>
#include <wrl/client.h>

#include <vector>

#include "model/Dates.h"
#include "ui/CalendarLayout.h"
#include "ui/GlassWindow.h"

class CalendarWindow;

class DayPanel : public GlassWindow {
 public:
  DayPanel(App&, CalendarWindow&, Date);
  void show();
  void reload();  // los eventos cambiaron: vuelve a medir (la altura puede cambiar)
  const Date& date() const { return date_; }
  float heightDip() const;

 protected:
  void paint(float wDip, float hDip) override;
  LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) override;

 private:
  struct Item {
    uint64_t id = 0;
    Microsoft::WRL::ComPtr<IDWriteTextLayout> title, desc;
    std::vector<int> reminders;  // días antes
    bool cancelled = false;      // tachado y apagado
    float titleH = 0, descH = 0;
  };
  RectF listRect(float hDip) const;
  RectF addRect(float hDip) const;
  float footer() const;  // alto del pie: el botón "Añadir evento" solo existe en hoy y días futuros
  float contentHeight() const;
  void onClick(float x, float y);

  CalendarWindow& cal_;
  Date date_;
  std::vector<Item> items_;
  std::vector<DayRow> rows_;
  uint64_t confirmId_ = 0;
  bool canAdd_ = true;
  float scrollY_ = 0;
};
