#pragma once
// Reloj de escritorio (seis estilos; los analógicos, redondos). Tic de un solo disparo al empezar el siguiente minuto,
// o segundo con "Mostrar segundos".
#include "model/ClockFace.h"
#include "ui/WidgetWindow.h"

class ClockWindow : public WidgetWindow {
 public:
  explicit ClockWindow(App&);

 protected:
  Placement& place() override;
  bool& placed() override;
  float defaultWidth() const override;
  float minWidth() const override;
  float maxWidth() const override { return kClockMaxW; }
  float heightFor(float width) const override;
  bool round() const override;
  float defaultTop() const override { return 40.f + kCalH + 16.f; }  // bajo el calendario
  void draw(Renderer&, float wDip, float hDip) override;
  int msToNextTick() const override;
  void buildMenu(HMENU) override;
  void onMenu(UINT id) override;

 private:
  ClockStyle style() const;
};
