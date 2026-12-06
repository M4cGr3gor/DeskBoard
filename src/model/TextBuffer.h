#pragma once
// Texto editable: cursor, selección y deshacer. Los movimientos verticales los resuelve la ventana.
#include <string>
#include <string_view>
#include <vector>

class TextBuffer {
 public:
  explicit TextBuffer(std::wstring text = L"", bool multiline = true);

  const std::wstring& text() const { return text_; }
  size_t caret() const { return caret_; }
  size_t anchor() const { return anchor_; }
  bool hasSelection() const { return caret_ != anchor_; }
  std::wstring selectedText() const;

  void setText(std::wstring);                 // vacía el historial
  void setCaret(size_t pos, bool extend);     // no parte pares sustitutos
  void insert(std::wstring_view s);           // reemplaza la selección; quita '\r'; sin multilínea '\n' -> ' '
  void backspace();
  void del();
  void moveLeft(bool extend, bool word);
  void moveRight(bool extend, bool word);
  void lineHome(bool extend);                 // línea lógica (entre '\n')
  void lineEnd(bool extend);
  void selectAll();
  bool undo();
  bool redo();
  size_t undoDepth() const { return undo_.size(); }
  bool changed() const { return changed_; }
  void clearChanged() { changed_ = false; }

 private:
  struct Snapshot { std::wstring text; size_t caret, anchor; };
  enum class Run { None, Typing, Deleting };
  static constexpr size_t kMaxUndo = 100;

  void pushUndo(Run run);
  void replaceSelection(std::wstring_view s);
  size_t prevPos(size_t p) const;
  size_t nextPos(size_t p) const;
  size_t prevWord(size_t p) const;
  size_t nextWord(size_t p) const;

  std::wstring text_;
  bool multiline_;
  size_t caret_ = 0, anchor_ = 0;
  std::vector<Snapshot> undo_, redo_;
  Run lastRun_ = Run::None;
  bool changed_ = false;
};
