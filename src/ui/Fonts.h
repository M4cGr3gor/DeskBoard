#pragma once
// Fuentes elegibles para el texto del reloj y de la fecha: las de Windows (kFontChoices), las añadidas desde un
// archivo (Settings::customFonts) y el catálogo, que se descarga e instala al elegirlo. Si la fuente guardada ya
// no está, DirectWrite usa Segoe UI.
#include <dwrite.h>

#include <string>
#include <vector>

struct FontOption {
  std::wstring label;
  bool installed = false;
  const wchar_t* url = nullptr;   // del catálogo y aún sin instalar: se puede descargar
  const wchar_t* page = nullptr;  // sin instalar y solo desde la web de su autor
};

// La lista que se recorre con las flechas (se consulta al abrir la configuración y tras instalar una fuente).
std::vector<FontOption> fontOptions(const std::vector<std::wstring>& customFonts);
// Vista previa de una fuente del catálogo sin instalar: su archivo descargado se carga solo en DirectWrite (no en
// Windows) y las miniaturas lo usan. Se suelta todo al cerrar la configuración (clearFontPreviews).
bool setFontPreview(const std::wstring& label, const std::wstring& path);  // false si el archivo no vale
const std::wstring* fontPreviewFile(const std::wstring& label);           // nullptr si no hay
void dropFontPreview(const std::wstring& label);
void clearFontPreviews();
// Familia, peso y anchura de la fuente `label` en el tramo dado (una fuente añadida: su familia, peso normal).
void applyFont(IDWriteTextLayout*, const std::wstring& label, DWRITE_TEXT_RANGE, int weightOverride = 0);
