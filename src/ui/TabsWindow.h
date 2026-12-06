#pragma once
// Ventana de pestañas de una libreta: lo que sobresale de la hoja (hoja de detrás y pestañas), SIN cristal.
// El desenfoque de Windows cubre la ventana entera de la nota, así que esto no puede ir en ella.
// Ventana independiente en la capa de escritorio (como las notas) y por capas con alfa por píxel: donde no pinta
// nada es transparente también para el ratón. Los clics los reenvía a la nota.
#include <windows.h>

#include <cstdint>
#include <vector>

#include "model/Model.h"
#include "ui/NoteLayout.h"

class TabsWindow {
 public:
  TabsWindow(HINSTANCE, HWND note);
  ~TabsWindow();
  TabsWindow(const TabsWindow&) = delete;
  TabsWindow& operator=(const TabsWindow&) = delete;

  // Vuelve a pintar si cambió algo que se ve (hojas, colores, tamaño, ajustes) y se coloca sobre la nota.
  void update(const Book&, const NoteLayout&, UINT dpi, const Settings&);
  void follow();  // la nota se movió: acompañarla
  // Justo debajo de la nota en el orden Z (también en la banda topmost con Win+D): la pestaña de cristal se
  // mete bajo la nota y sus esquinas izquierdas quedan ocultas.
  void stackBelowNote();
  void setVisible(bool);
  HWND hwnd() const { return hwnd_; }
  HWND glassHwnd() const { return glass_; }

 private:
  static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
  void placeGlass();

  HWND hwnd_ = nullptr;
  HWND note_ = nullptr;
  // Pestaña de la hoja visible: ventana de cristal del tamaño exacto de la pestaña (rectangular, así el
  // desenfoque no deja franjas) para que tenga el mismo color que la hoja.
  HWND glass_ = nullptr;
  RectF glassDip_{};  // en coordenadas de la nota
  std::vector<RectF> tabsDip_;  // pestañas, para mostrar la mano solo sobre ellas
  uint32_t glassColor_ = 0;  // color de la hoja visible (su pestaña de cristal)
  Settings settings_;
  UINT dpi_ = 96;
  uint64_t paintedKey_ = 0;
  SIZE size_{};
};
