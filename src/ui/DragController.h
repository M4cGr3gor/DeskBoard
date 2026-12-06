#pragma once
// Arrastre con efecto fantasma: la nota real se oculta, una silueta discontinua marca el origen y una
// imagen semitransparente del mismo tamaño sigue al puntero (también entre monitores). Con "Alinear al arrastrar"
// la hoja se ajusta a los bordes de las notas y el calendario cercanos.
#include <windows.h>

#include <cstdint>

#include "model/Model.h"
#include "model/Snap.h"

class App;

class DragController {
 public:
  // grabOffset = posición del puntero dentro de la hoja (px físicos).
  // showSilhouette=false cuando la hoja acaba de salir de una pestaña.
  void begin(App&, uint64_t bookId, POINT grabOffset, bool showSilhouette);
  bool active() const { return ghost_ != nullptr; }
  uint64_t dropTarget() const { return target_; }

 private:
  static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
  void move(POINT screen);
  void setTarget(uint64_t target);
  void finish(bool commit);

  App* app_ = nullptr;
  uint64_t id_ = 0;
  uint64_t target_ = 0;
  POINT grab_{};
  SIZE sheetPx_{};
  SIZE ghostPx_{};
  POINT last_{};
  SnapOffset snap_;  // ajuste aplicado en el último movimiento
  HWND ghost_ = nullptr;
  HWND silhouette_ = nullptr;
};
