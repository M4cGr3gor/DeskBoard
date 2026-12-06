#include "ui/ClockWindow.h"

#include <algorithm>

#include "app/App.h"
#include "ui/ClockPainter.h"
#include "ui/Renderer.h"

namespace {
constexpr UINT kMenuStyle = 1;  // 1..6: estilos
constexpr UINT kMenuSettings = 20, kMenuHide = 21;
constexpr const wchar_t* kStyleNames[kClockStyles] = {L"Digital grande", L"Digital compacto", L"Analógico clásico",
                                                      L"Analógico minimal", L"Analógico con números",
                                                      L"Analógico + digital"};
}  // namespace

ClockWindow::ClockWindow(App& app) : WidgetWindow(app, L"Reloj") {}

ClockStyle ClockWindow::style() const { return static_cast<ClockStyle>(app_.state.settings.clock.style); }
Placement& ClockWindow::place() { return app_.state.settings.clock.place; }
bool& ClockWindow::placed() { return app_.state.settings.clock.placed; }
float ClockWindow::defaultWidth() const { return defaultClockWidth(style()); }
float ClockWindow::minWidth() const { return clampClockWidth(style(), 0.f); }
float ClockWindow::heightFor(float width) const { return clockHeight(style(), width, app_.state.settings.clock.date); }
bool ClockWindow::round() const { return isAnalog(style()); }

void ClockWindow::draw(Renderer& r, float wDip, float hDip) {
  const ClockSettings& c = app_.state.settings.clock;
  ClockLook look;
  look.style = style();
  look.h24 = c.h24;
  look.seconds = c.seconds;
  look.date = c.date;
  look.face = glassFor(c.color);
  look.alpha = 1.f - std::clamp(c.transparency, 0, 100) / 100.f;
  look.font = c.font;
  look.background = c.background;
  SYSTEMTIME now;
  GetLocalTime(&now);
  drawClock(r, look, {0, 0, wDip, hDip}, now);
}

// Un solo disparo al empezar el siguiente minuto (o segundo, con "Mostrar segundos").
int ClockWindow::msToNextTick() const {
  SYSTEMTIME now;
  GetLocalTime(&now);
  return ::msToNextTick(now.wSecond, now.wMilliseconds, app_.state.settings.clock.seconds);
}

void ClockWindow::buildMenu(HMENU m) {
  for (int i = 0; i < kClockStyles; ++i)
    AppendMenuW(m, MF_STRING | (app_.state.settings.clock.style == i ? MF_CHECKED : MF_UNCHECKED), kMenuStyle + i,
                kStyleNames[i]);
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, MF_STRING, kMenuSettings, L"Configuración…");
  AppendMenuW(m, MF_STRING, kMenuHide, L"Ocultar reloj");
}

void ClockWindow::onMenu(UINT id) {
  if (id >= kMenuStyle && id < kMenuStyle + kClockStyles) {
    app_.state.settings.clock.style = static_cast<int>(id - kMenuStyle);
    app_.widgetSettingsChanged();
  } else if (id == kMenuSettings) {
    app_.openWidgetSettings(WidgetTab::Clock);
  } else if (id == kMenuHide) {
    app_.requestToggleWidget(WidgetTab::Clock);  // se destruye fuera de este mensaje
  }
}
