#pragma once
// Popup de información junto al cursor (p. ej. un proceso del monitor). Ventana por capas sin dueño (Win+D), que no
// coge el foco ni el ratón: existe solo mientras se ve (se crea al mostrarla y se destruye al ocultarla).
#include <windows.h>

#include <string>
#include <vector>

class TipWindow {
 public:
  explicit TipWindow(HINSTANCE);
  ~TipWindow();
  TipWindow(const TipWindow&) = delete;
  TipWindow& operator=(const TipWindow&) = delete;

  // Líneas de texto (la primera en negrita) cerca de `cursor` (píxeles de pantalla), dentro del monitor.
  void show(const std::vector<std::wstring>& lines, POINT cursor);
  void hide();
  bool visible() const { return hwnd_ != nullptr; }

 private:
  HINSTANCE inst_;
  HWND hwnd_ = nullptr;
};
