#pragma once
// Cristal: desenfoque accent (se mantiene con la ventana inactiva) y esquinas redondeadas de Windows 11.
// La transparencia global se aplica al dibujar (WS_EX_LAYERED anula el desenfoque).
#include <windows.h>

namespace Glass {
void apply(HWND);
}
