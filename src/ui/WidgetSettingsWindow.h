#pragma once
// Panel "Configuración" con cuatro pestañas: Notas (tinte y transparencia), Reloj, Fecha y Monitor (estilo en
// miniaturas, formato, opciones, fuente, color y transparencia). Cada cambio se aplica al momento y se guarda; el
// widget hace de vista previa. De cristal, como una ventana normal: se arrastra por el título, sale en la barra de
// tareas y no se cierra al hacer clic fuera (solo con la X, Esc o Alt+F4).
#include <string>
#include <vector>

#include "ui/Fonts.h"
#include "ui/GlassWindow.h"
#include "ui/NoteLayout.h"

class WidgetSettingsWindow : public GlassWindow {
 public:
  enum Tab { Notes = 0, Clock, Date, Monitor };
  explicit WidgetSettingsWindow(App&);
  void show(int tab);
  void fontsChanged();  // se instaló una fuente: vuelve a mirar cuáles hay
  void previewArrived(const std::wstring& label, bool ok);  // llegó (o no) la vista previa de una del catálogo

 protected:
  void paint(float wDip, float hDip) override;
  LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) override;

 private:
  struct Slider {
    float row;
    int* value;
    int lo, hi;
    bool notes;  // tinte o transparencia de las notas (si no, de un widget)
  };
  std::vector<Slider> sliders();
  void onClick(float x, float y);
  void setSliderAt(float x);
  void changed(bool notes = false);
  std::wstring& currentFont();
  const std::wstring& shownFont();         // la de las miniaturas: la pendiente si ya tiene vista previa
  const FontOption* pendingOption() const;
  void stepFont(int step);
  void addFontFromFile();
  void paintNotesTab();
  void paintClockTab();
  void paintDateTab();
  void paintMonitorTab();
  void paintFontRow(float row);

  int tab_ = Clock;
  int dragging_ = -1;            // deslizador que se arrastra
  std::vector<FontOption> fonts_;
  std::wstring pending_;         // fuente del catálogo elegida y aún sin descargar
  std::wstring status_;          // "Descargando…", "No se pudo…"
};
