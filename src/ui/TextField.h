#pragma once
// Campo de texto sobre TextBuffer (selección, deshacer, acentos) para los paneles del calendario.
// El cursor no parpadea: nada de temporizadores.
#include <windows.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>

#include "model/TextBuffer.h"
#include "ui/NoteLayout.h"

class Renderer;

class TextField {
 public:
  // maxLen 0 = sin límite; digitsOnly: solo admite cifras (también al pegar).
  TextField(bool multiline, std::wstring placeholder, size_t maxLen = 0, bool digitsOnly = false);
  void setText(std::wstring);  // con el cursor al final
  void caretToStart();         // cursor al principio y texto desde arriba
  const std::wstring& text() const { return buf_.text(); }
  void setRect(const RectF&);
  const RectF& rect() const { return rect_; }
  void setFocused(bool f) { focused_ = f; }
  bool focused() const { return focused_; }
  void selectAll();
  bool hasSelection() const { return buf_.hasSelection(); }
  // Portapapeles (atajos de teclado y menú contextual). El portapapeles necesita una ventana dueña.
  void copy(HWND owner) const;
  void cut(HWND owner);
  void paste(HWND owner);

  void click(float x, float y, bool extend);  // coordenadas del panel en DIPs
  void drag(float x, float y);                // con el botón pulsado: amplía la selección
  bool onChar(wchar_t);  // false si no lo usa (Intro en una sola línea: lo trata el panel)
  // Flechas, Inicio/Fin, Supr, Retroceso, Ctrl+A/C/X/V/Z/Y. true si lo usó. El portapapeles necesita una ventana.
  bool onKey(UINT vk, bool ctrl, bool shift, HWND clipboardOwner);
  void paint(Renderer&, float alpha);

 private:
  RectF inner() const;
  void relayout();  // rehace el layout y deja el cursor a la vista
  size_t posAt(float x, float y) const;
  bool moveVertical(bool up, bool shift);
  void insertFiltered(std::wstring s);  // aplica digitsOnly y maxLen

  TextBuffer buf_;
  bool multiline_;
  size_t maxLen_;
  bool digitsOnly_;
  std::wstring placeholder_;
  RectF rect_;
  bool focused_ = false;
  float scrollX_ = 0, scrollY_ = 0;
  Microsoft::WRL::ComPtr<IDWriteTextLayout> layout_;
};
