#pragma once
// Instalar fuentes para el usuario actual (sin permisos de administrador): copia el archivo a
// %LOCALAPPDATA%\Microsoft\Windows\Fonts, lo registra en HKCU\...\Fonts y avisa a Windows (WM_FONTCHANGE).
// La descarga del catálogo va en un hilo aparte con WinHTTP (winhttp.dll solo se carga al descargar).
#include <windows.h>

#include <string>

namespace FontInstaller {
// Familia de la fuente de un archivo .ttf/.otf (vacía si no es una fuente válida).
std::wstring familyOf(const std::wstring& path);
// Instala el archivo y devuelve su familia (vacía si falla).
std::wstring install(const std::wstring& path);
// Instala la primera fuente (.ttf/.otf, mejor la "Regular") que haya dentro de un .zip. Familia, o vacía.
std::wstring installFromZip(const std::wstring& zip);
// Descarga `url` en segundo plano. Al acabar envía `msg` a `wnd` con wParam = `tag` y lParam = std::wstring* (ruta
// del archivo descargado, vacía si falló), que quien lo recibe debe borrar (el puntero y el archivo).
void download(const std::wstring& url, HWND wnd, UINT msg, WPARAM tag = 0);
// Tras instalar: DirectWrite vuelve a mirar las fuentes y el dibujo se rehace con ellas.
void refresh();
}  // namespace FontInstaller
