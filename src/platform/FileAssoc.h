#pragma once
// "Abrir con DeskBoard" para archivos .ics: registro solo del usuario actual (HKCU\Software\Classes), sin permisos
// de administrador. No cambia el programa predeterminado: Windows pregunta al usuario la primera vez.
// Los nombres son configurables para las pruebas.
#include <string>

namespace FileAssoc {
bool isRegistered(const wchar_t* progId = L"DeskBoard.ics", const wchar_t* ext = L".ics");
// on: crea el ProgID con su orden de abrir "<exe>" "%1" y lo añade a <ext>\OpenWithProgids; off: lo quita todo.
bool setRegistered(bool on, const std::wstring& exePath, const wchar_t* progId = L"DeskBoard.ics",
                   const wchar_t* ext = L".ics");
// true si está registrado y abre exePath (sin distinguir mayúsculas). Sirve para detectar un .exe movido.
bool pointsTo(const std::wstring& exePath, const wchar_t* progId = L"DeskBoard.ics");
}  // namespace FileAssoc
