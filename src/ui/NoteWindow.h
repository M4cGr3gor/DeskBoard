#pragma once
// Ventana de una libreta (una nota suelta es una libreta de una hoja).
#include <windows.h>

#include <cstdint>
#include <memory>
#include <vector>

#include "model/TextBuffer.h"
#include "platform/Monitors.h"
#include "ui/NoteLayout.h"
#include "ui/Renderer.h"
#include "ui/TabsWindow.h"

class App;

class NoteWindow {
 public:
  NoteWindow(App&, uint64_t bookId);
  ~NoteWindow();
  NoteWindow(const NoteWindow&) = delete;
  NoteWindow& operator=(const NoteWindow&) = delete;

  static void registerClass(HINSTANCE);

  void show();
  void presentNew();
  void commitPendingEdit();  // confirma lo escrito en "Añadir tarea" (antes de apagar o salir)      // nota recién creada: delante, activa y con el título seleccionado para escribirlo
  void refresh();         // re-layout + repintar tras cambiar el modelo
  void applySettings();   // tinte / transparencia
  void reposition(const std::vector<MonitorInfo>&);
  void hide() { ShowWindow(hwnd_, SW_HIDE); }
  void setDropTarget(bool on) {
    view_.dropTarget = on;
    InvalidateRect(hwnd_, nullptr, FALSE);
  }
  HWND hwnd() const { return hwnd_; }
  HWND tabsHwnd() const { return tabs_ ? tabs_->hwnd() : nullptr; }
  HWND tabGlassHwnd() const { return tabs_ ? tabs_->glassHwnd() : nullptr; }
  uint64_t bookId() const { return id_; }
  UINT dpi() const { return dpi_; }
  RECT sheetScreenRect() const;  // rect físico de la hoja visible
  // Imagen de la libreta para el fantasma del arrastre; size recibe su tamaño en px.
  HBITMAP renderGhost(SIZE& size, float opacity, float scale, float angleDeg);

 private:
  static LRESULT CALLBACK proc(HWND, UINT, WPARAM, LPARAM);
  LRESULT handle(UINT, WPARAM, LPARAM);
  Book* book() const;
  Page* page() const;
  float scale() const { return dpi_ / 96.f; }
  void relayout();
  void updateShape();
  void paint();
  const Content& content() const;  // textos maquetados, rehechos si se soltaron
  void releaseContent();          // en reposo (sin foco, sin ratón encima ni gesto) se sueltan

  // Edición
  bool editorStale() const;  // la hoja ligada al editor ya no es la visible (agrupar, eliminar, separar)
  void resetEditing();       // descarta el estado de edición sin escribir nada en el modelo
  void setFocusTarget(Focus f, int item);
  void commitAddText();
  void syncFromEditor(bool modelChanged);
  void ensureCaretVisible();
  const ContentRow* rowFor(Focus f, int item) const;
  const ContentRow* rowAt(float contentY) const;
  size_t hitTextPos(IDWriteTextLayout*, float x, float y) const;
  void placeCaretFromPoint(float x, float y, bool extend);
  bool moveVertical(bool up, bool extend);
  Hit hitAt(float x, float y) const;  // hitTest + el hueco de la cabecera tras el título sirve para arrastrar
  void onMouseDown(float x, float y, bool shift);
  void focusForMenu(float x, float y);  // clic derecho: enfoca el texto bajo el ratón (conserva su selección)
  void onMouseMove(float x, float y, bool buttonDown);
  void onChar(wchar_t c);
  bool onKeyDown(UINT vk);
  void copySelection(bool cut);
  void paste();

  App& app_;
  uint64_t id_;
  HWND hwnd_ = nullptr;
  UINT dpi_ = 96;
  float sheetW_ = 200, sheetH_ = 180;  // DIPs reales de la hoja (puede ser menor que place si no cabe)
  NoteLayout layout_;
  mutable Content content_;  // vacío en reposo: content() lo rehace (ver releaseContent)
  ViewState view_;
  void syncTabs();  // crea, repinta o quita la ventana de pestañas según la libreta
  std::unique_ptr<TabsWindow> tabs_;
  TextBuffer editor_;
  size_t boundCurrent_ = 0, boundPages_ = 0;  // hoja a la que está ligado editor_
  bool selecting_ = false;
  bool trackingLeave_ = false;
  struct ShapeKey {
    size_t pages = SIZE_MAX;
    UINT dpi = 0;
    float w = 0, h = 0;
    bool operator==(const ShapeKey&) const = default;
  } shapeKey_;  // forma aplicada por última vez (updateShape)
  enum class Gesture { None, DragPending, Resizing, TabPending } gesture_ = Gesture::None;
  int gestureTab_ = -1;
  POINT gestureStart_{};          // px de pantalla
  float startW_ = 0, startH_ = 0;  // DIPs de la hoja al empezar a redimensionar
};
