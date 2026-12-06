#pragma once
// Pegado al escritorio (técnica aprobada en docs/prueba-minima-resultados.md):
// siempre al fondo; topmost solo mientras Win+D tiene el escritorio levantado; al salir NOTOPMOST y luego BOTTOM.
#include <windows.h>

namespace DesktopLayer {
void init();      // ImmDisableIME(-1) y ganchos FOREGROUND/REORDER; antes de crear ninguna ventana
void shutdown();
void attach(HWND);
void detach(HWND);
bool isOurs(HWND);
// Nota recién creada, lista abierta desde el widget...: delante del resto hasta que el foco sale de DeskBoard;
// entonces vuelve a su capa.
void raise(HWND);
// Al perder la activación. next: la ventana que la recibe (lParam de WM_ACTIVATE). Si es nuestra (p. ej. el editor
// abierto desde la lista), también sube y el grupo sigue delante; si no, todas las subidas vuelven a su capa.
void lower(HWND, HWND next = nullptr);
bool isRaised(HWND);
// WM_WINDOWPOSCHANGING: impide que otros suban la nota. Devuelve false (la ventana sigue con DefWindowProc).
bool handle(HWND, UINT msg, WPARAM, LPARAM);
}  // namespace DesktopLayer
