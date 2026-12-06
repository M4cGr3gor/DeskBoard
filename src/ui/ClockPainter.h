#pragma once
// Dibujo del reloj (los seis estilos de ClockStyle) con Renderer, en DIPs. Lo usan la ventana del reloj y las
// miniaturas de su ventana de configuración.
#include <windows.h>

#include <cstdint>
#include <string>

#include "model/ClockFace.h"
#include "ui/NoteLayout.h"

class Renderer;

struct ClockLook {
  ClockStyle style = ClockStyle::AnalogClassic;
  bool h24 = true, seconds = false, date = true;
  uint32_t face = 0x85B7EB;  // color del fondo, ya mezclado con lo que hay detrás (cristal calculado)
  float alpha = 1.f;         // 1 - transparencia
  std::wstring font = L"Segoe UI Light";  // hora digital y números (kFontChoices)
  bool background = true;  // false: solo dígitos, fecha, marcas y agujas, con una sombra suave
};

// Digitales: rectángulo redondeado que llena `area`; analógicos: círculo inscrito en `area`.
void drawClock(Renderer&, const ClockLook&, const RectF& area, const SYSTEMTIME& now);
