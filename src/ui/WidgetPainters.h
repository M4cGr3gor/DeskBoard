#pragma once
// Dibujo de los widgets de fecha y del monitor del sistema con Renderer, en DIPs. Lo usan sus ventanas y las
// miniaturas de la ventana "Widgets".
#include <windows.h>

#include <cstdint>
#include <string>

#include "model/Widgets.h"
#include "platform/SystemStats.h"
#include "ui/NoteLayout.h"

class Renderer;

struct DateLook {
  DateStyle style = DateStyle::Spaced;
  bool time = true, h24 = true;
  std::wstring font = L"Bahnschrift Light";
  uint32_t color = 0xFFFFFF;
};
// Solo texto (con una sombra suave para leerse sobre cualquier fondo), sobre un fondo casi invisible que deja
// agarrar el widget con el ratón.
void drawDate(Renderer&, const DateLook&, const RectF& area, const SYSTEMTIME& now);

struct MonitorHistories {
  History cpu, mem, disk, net;
};
struct MonitorLook {
  MonitorStyle style = MonitorStyle::Full;
  uint32_t face = 0x85B7EB;  // cristal ya mezclado con el fondo
  float alpha = 1.f;          // del fondo; textos y gráficas, siempre opacos
  bool background = true;     // sin fondo: textos con sombra para leerse sobre el escritorio
  int volume = -1;           // 0..100; -1: sin volumen
  bool muted = false;
  bool noAudio = false;      // sin altavoz ni auriculares
};
void drawMonitor(Renderer&, const MonitorLook&, const SystemSample&, const MonitorHistories&, const RectF& area);
// Barra del volumen (variante completa), en las mismas coordenadas que drawMonitor.
RectF monitorVolumeBar(const RectF& area);
