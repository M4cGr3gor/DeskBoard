#pragma once
// Menú contextual de los campos de texto (notas y paneles del calendario). Se crea al abrirlo y se destruye al
// cerrarlo: no ocupa nada mientras no se usa.
#include <windows.h>

enum class EditCmd { None, Cut, Copy, Paste };

// screen: posición del clic, o (-1,-1) si se abrió con el teclado (entonces se usa la posición del ratón).
EditCmd showEditMenu(HWND owner, POINT screen, bool hasSelection);
