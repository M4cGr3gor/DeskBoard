#pragma once
#include <windows.h>

#include <string>
#include <vector>

#include "model/Model.h"

struct MonitorInfo {
  std::wstring id;  // identificador estable (ruta de interfaz del monitor)
  RECT work;        // área de trabajo en px físicos
  UINT dpi;
  bool primary;
};

std::vector<MonitorInfo> enumerateMonitors();

struct Resolved {
  size_t monitorIndex;
  RECT rect;      // rect físico de la HOJA
  bool fallback;  // el monitor guardado no está: se muestra en el principal
};

// Nunca modifica el Placement: si el monitor falta, se muestra en el principal sin olvidar el original.
// extraW/extraH (DIPs): lo que la ventana sobresale de la hoja (pestañas y hojas de una libreta), que también debe caber.
Resolved resolvePlacement(const Placement&, const std::vector<MonitorInfo>&, int extraW = 0, int extraH = 0);
// Monitor que contiene el centro (o el más cercano) y posición relativa en DIPs.
Placement placementFromRect(const RECT& sheetPhysical, const std::vector<MonitorInfo>&);
