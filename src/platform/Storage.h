#pragma once
#include <optional>
#include <string>

#include "model/Events.h"
#include "model/Model.h"

std::wstring appDataPath(const wchar_t* name);                 // %APPDATA%\<name> (sin crearla)
std::wstring defaultDataDir();                                 // %APPDATA%\DeskBoard (lo crea si no existe)
// notas.json.tmp + FlushFileBuffers; ReplaceFileW(notas.json, tmp, notas.json.bak) o MoveFileExW la primera vez.
bool saveState(const std::wstring& dir, const AppState&);
// notas.json; si falta o está corrupto -> lo aparta como notas.json.corrupt y prueba notas.json.bak; si no, AppState{}.
// unreadable: existe pero no se pudo leer (bloqueado por otro programa tras reintentar): no se usa el .bak ni un
// estado vacío, porque guardar después machacaría el archivo bueno. Quien llama no debe guardar nada.
AppState loadState(const std::wstring& dir, bool* unreadable = nullptr);
// eventos.json, con el mismo tratamiento (tmp, .bak, .corrupt, reintento si está bloqueado, errores.log).
bool saveEvents(const std::wstring& dir, const EventStore&);
EventStore loadEvents(const std::wstring& dir, bool* unreadable = nullptr);
// Archivo entero si existe y no pasa de maxBytes; tooBig (opcional) dice si se descartó por tamaño.
std::optional<std::string> readSmallFile(const std::wstring& path, size_t maxBytes, bool* tooBig = nullptr);
