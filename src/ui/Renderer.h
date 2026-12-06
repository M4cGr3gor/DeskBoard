#pragma once
// Dibujo de una libreta con Direct2D por software sobre un DIB de 32 bits (alfa premultiplicado).
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>
#include <wrl/client.h>

#include <string>
#include <functional>
#include <vector>

#include "model/Model.h"
#include "ui/NoteLayout.h"

using Microsoft::WRL::ComPtr;

enum class Focus { None, Title, BodyText, Item, AddItem };
enum class TextStyle { Title, Body, Small };
enum Icon {
  kIconList, kIconText, kIconTrash, kIconClose, kIconSmallX, kIconPencil, kIconPrev, kIconNext, kIconCancel, kIconRestore
};

struct ViewState {
  bool paletteOpen = false, confirmOpen = false, dropTarget = false, focused = false;
  int hoverItem = -1;
  float scrollY = 0;
  float titleScrollX = 0;  // desplazamiento del título mientras se edita (si no cabe)
  Focus focus = Focus::None;
  int focusItem = -1;
  size_t caret = 0, anchor = 0;
  std::wstring addText;  // texto de la línea "Añadir tarea" mientras se escribe
};

// Una fila del cuerpo, en coordenadas de contenido (x relativa a body.l, y relativa a body.t sin desplazar).
struct ContentRow {
  int item = -1;  // -1 texto de la nota, >=0 tarea, -2 línea "Añadir tarea"
  float top = 0, height = 0, textLeft = 0;
  RectF check, del;
  bool placeholder = false;
  ComPtr<IDWriteTextLayout> layout;
};

struct Content {
  std::vector<ContentRow> rows;
  float height = 0;
  ComPtr<IDWriteTextLayout> title;
};

class Renderer {
 public:
  static Renderer& get();  // lo crea si hace falta (unos 2 ms, 20 ms la primera vez)
  // Direct2D y DirectWrite ocupan ~3,5 MB: en reposo se sueltan y se rehacen al volver a pintar. Solo entre
  // mensajes (nadie guarda punteros a sus recursos fuera de una llamada).
  static void release();
  static void onCreate(void (*callback)());  // para que App programe soltarlo de nuevo

  Content buildContent(const Page&, const NoteLayout&, const ViewState&) const;
  // Pinta la libreta completa en el HDC de la ventana (tamaño del área cliente).
  void paint(HDC target, const RECT& client, const Book&, const NoteLayout&, const Content&, const ViewState&,
             UINT dpi, const Settings&);
  // Pinta en un DIB nuevo de w x h px (para ventanas por capas). El llamador libera el HBITMAP.
  HBITMAP paintToDib(int w, int h, const Book&, const NoteLayout&, const Content&, const ViewState&, UINT dpi,
                     const Settings&, float opacity, float scale, float angleDeg);

  // Hoja de detrás (solo la parte que asoma) y pestañas de una libreta, para su ventana de pestañas sin cristal.
  // Mismo origen de coordenadas que la ventana de la nota.
  // glass: color ya mezclado con el fondo para cada pestaña [0..n) y para la hoja de detrás [n].
  HBITMAP paintTabsDib(int w, int h, const Book&, const NoteLayout&, UINT dpi, const Settings&,
                       const std::vector<uint32_t>& glass);
  // Pestaña de la hoja visible: ventanita de cristal propia, con el mismo tinte que la hoja.
  void paintTabGlass(HDC target, const RECT& client, uint32_t pageColor, UINT dpi, const Settings&);
  // Silueta discontinua del hueco que deja la nota al arrastrarla (DIB de w x h px).
  HBITMAP paintOutlineDib(int w, int h, UINT dpi);
  // DIB transparente de w x h px pintado por `draw` (en DIPs) con este mismo rt_: para ventanas por capas.
  HBITMAP paintCustomDib(int w, int h, UINT dpi, const std::function<void()>& draw);
  // Primitivas para las ventanas de cristal del calendario: mismo aspecto que una hoja, mismo rt_.
  bool beginPaint(HDC target, const RECT& client, UINT dpi);  // false si el tamaño es 0
  void endPaint(HDC target);
  static float alphaFor(const Settings&);  // 1 - transparencia
  // Fondo de hoja: tinte, borde izquierdo de color y borde fino (más marcado con el foco).
  void drawSheet(const RectF&, uint32_t color, const Settings&, float alpha, bool focused);
  void drawColorDot(const RectF&, uint32_t color, float alpha);
  void drawSwatches(const std::vector<RectF>&, uint32_t selected, float alpha);
  // Una línea centrada en vertical, con "…" si no cabe.
  void drawText(std::wstring_view, const RectF&, TextStyle, D2D1_COLOR_F,
                DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING, bool bold = false, float fontSize = 0.f);
  ComPtr<IDWriteTextLayout> makeLayout(std::wstring_view, TextStyle, float maxW, float maxH = 10000.f) const;
  void drawLayout(IDWriteTextLayout*, float x, float y, D2D1_COLOR_F);
  void drawIcon(Icon kind, const RectF&, float alpha);
  void fillRounded(const RectF&, float radius, D2D1_COLOR_F);
  void strokeRounded(const RectF&, float radius, D2D1_COLOR_F, float width);
  void fillEllipse(float cx, float cy, float r, D2D1_COLOR_F);
  void fillRect(const RectF&, D2D1_COLOR_F);
  void drawLine(float x0, float y0, float x1, float y1, float width, D2D1_COLOR_F);  // extremos redondeados
  void strokeEllipse(float cx, float cy, float r, float width, D2D1_COLOR_F);
  ID2D1RenderTarget* target() const { return rt_.Get(); }

  IDWriteFactory* dwrite() const { return dw_.Get(); }
  ID2D1Factory* d2d() const { return d2d_.Get(); }

 private:
  Renderer();
  // overhang: también la hoja de detrás y las pestañas (fantasma del arrastre); la ventana de la nota no las pinta.
  void draw(const Book&, const NoteLayout&, const Content&, const ViewState&, const Settings&, float alpha, bool overhang);
  void drawBackSheet(const Book&, const NoteLayout&, float alpha, bool excludeSheet, const uint32_t* glass = nullptr);
  void drawTabs(const Book&, const NoteLayout&, float alpha, bool includeCurrent,
                const std::vector<uint32_t>* glass = nullptr);

  ComPtr<ID2D1Factory> d2d_;
  ComPtr<IDWriteFactory> dw_;
  ComPtr<IDWriteTextFormat> titleFmt_, bodyFmt_, smallFmt_;
  ComPtr<ID2D1DCRenderTarget> rt_;
  ComPtr<ID2D1SolidColorBrush> brush_;
  ComPtr<ID2D1StrokeStyle> dashed_, round_;
  // DIB de beginPaint/endPaint
  HDC paintDc_ = nullptr;
  HBITMAP paintBmp_ = nullptr;
  HGDIOBJ paintOld_ = nullptr;
  int paintW_ = 0, paintH_ = 0;
};

D2D1_COLOR_F rgbColor(uint32_t rgb, float alpha);
