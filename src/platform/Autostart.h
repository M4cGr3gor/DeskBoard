#pragma once
// Inicio con Windows: valor en HKCU\Software\Microsoft\Windows\CurrentVersion\Run (sin permisos de administrador).
#include <string>

namespace Autostart {
bool isEnabled(const wchar_t* valueName = L"DeskBoard");
// on: escribe "\"<exePath>\""; off: borra el valor. Devuelve true si el registro quedó como se pidió.
bool setEnabled(bool on, const std::wstring& exePath, const wchar_t* valueName = L"DeskBoard");
// true si está activado y apunta a exePath (sin distinguir mayúsculas). Sirve para detectar un .exe movido.
bool pointsTo(const std::wstring& exePath, const wchar_t* valueName = L"DeskBoard");
}  // namespace Autostart
