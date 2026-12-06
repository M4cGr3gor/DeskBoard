#pragma once
// Base de las ventanas de cristal del calendario (calendario, panel del día y panel de evento): cristal, capa de
// escritorio como las notas, DPI y pintado con Renderer. Nunca son propiedad (owner) de otra ventana.
#include <windows.h>
#include <d2d1.h>

class App;

class GlassWindow {
 public:
  virtual ~GlassWindow();
  GlassWindow(const GlassWindow&) = delete;
  GlassWindow& operator=(const GlassWindow&) = delete;

  static void registerClass(HINSTANCE);

  HWND hwnd() const { return hwnd_; }
  UINT dpi() const { return dpi_; }
  float scale() const { return dpi_ / 96.f; }
  void setRectPx(const RECT&);  // sin cambiar el orden Z ni activar
  void invalidate() { InvalidateRect(hwnd_, nullptr, FALSE); }
  void bringAboveNotes();       // delante de las notas, nunca de las ventanas normales (DesktopLayer)

 protected:
  GlassWindow(App&, const wchar_t* title);
  void showNoActivate();
  virtual void paint(float wDip, float hDip) = 0;  // entre Renderer::beginPaint y endPaint
  virtual LRESULT onMessage(UINT, WPARAM, LPARAM, bool& handled) = 0;
  virtual void onDpiChanged() {}
  D2D1_POINT_2F dip(LPARAM) const;  // coordenadas de cliente del ratón en DIPs
  bool focused() const { return focused_; }

  App& app_;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;

 private:
  static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
  LRESULT handle(UINT, WPARAM, LPARAM);
  bool focused_ = false;
};
