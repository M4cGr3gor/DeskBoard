#pragma once
// Base de los widgets de escritorio (reloj, fecha, monitor del sistema, próximo evento): ventana por capas (alfa por
// píxel, para formas redondas o solo texto), pegada al escritorio como las notas, que se mueve arrastrándola (con
// "Alinear al arrastrar") y se redimensiona desde la esquina o el borde. Un temporizador de un solo disparo que
// cada widget programa a su ritmo y que solo existe mientras el widget está visible.
#include <windows.h>

#include <vector>

#include "model/Model.h"
#include "platform/Monitors.h"

class App;
class Renderer;

class WidgetWindow {
 public:
  virtual ~WidgetWindow();
  WidgetWindow(const WidgetWindow&) = delete;
  WidgetWindow& operator=(const WidgetWindow&) = delete;

  void show();
  void refresh();        // mide si hace falta, pinta y reprograma el tic
  void applySettings();  // estilo, tamaño...: recoloca y pinta
  void reposition(const std::vector<MonitorInfo>&);
  HWND hwnd() const { return hwnd_; }

 protected:
  WidgetWindow(App&, const wchar_t* title);

  // Lo que cambia de un widget a otro
  virtual Placement& place() = 0;
  virtual bool& placed() = 0;
  virtual float defaultWidth() const = 0;
  virtual float minWidth() const = 0;
  virtual float maxWidth() const = 0;
  virtual float heightFor(float width) const = 0;
  virtual bool round() const { return false; }      // redimensionar desde el borde de un círculo
  virtual float defaultTop() const = 0;              // DIPs desde arriba, a 40 DIP del borde derecho
  virtual void draw(Renderer&, float wDip, float hDip) = 0;
  virtual int msToNextTick() const = 0;              // -1: sin temporizador
  virtual void onTick() {}                           // medir (antes de pintar)
  virtual bool pauseWhenCovered() const { return false; }  // tapado por otras ventanas: ni mide ni pinta
  virtual void buildMenu(HMENU) = 0;                 // ids desde 1
  virtual void onMenu(UINT id) = 0;
  virtual void onClickAt(float /*xDip*/, float /*yDip*/) {}  // clic sin arrastrar
  // Arrastre propio (p. ej. la barra del volumen): si beginDragAt devuelve true, el widget no se mueve.
  virtual bool beginDragAt(float /*xDip*/, float /*yDip*/) { return false; }
  virtual void dragTo(float /*xDip*/, float /*yDip*/) {}
  virtual LPCWSTR cursorAt(float /*xDip*/, float /*yDip*/) const { return nullptr; }  // nullptr: el de mover
  virtual void onTimer(UINT_PTR /*id*/) {}  // temporizadores propios (ids desde 2; el 1 es el tic)
  // Ratón quieto encima (WM_MOUSEHOVER, ~0,4 s), moviéndose sin botón, y fuera (o un clic o el menú: se acabó).
  virtual bool wantsHover() const { return false; }
  virtual void onHover(float /*xDip*/, float /*yDip*/) {}
  virtual void onHoverMove(float /*xDip*/, float /*yDip*/) {}
  virtual void onHoverEnd() {}

  uint32_t glassFor(uint32_t color) const;  // color del cristal: el color sobre el fondo de pantalla de detrás
  float scale() const { return dpi_ / 96.f; }
  void render();
  void scheduleTick();
  bool covered() const;  // tapado por otras ventanas (cinco puntos)

  App& app_;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  float widthDip_ = 200.f;

 private:
  static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
  LRESULT handle(UINT, WPARAM, LPARAM);
  SIZE sizePx() const;
  bool inResizeZone(POINT client) const;
  void finishGesture();
  void showMenu();

  bool pressed_ = false, moving_ = false, resizing_ = false, ownDrag_ = false;
  POINT pressCursor_{}, pressWindow_{}, pressClient_{};
  float startW_ = 0;
};
