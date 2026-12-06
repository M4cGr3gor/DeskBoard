#include "model/TextBuffer.h"

#include <algorithm>
#include <cwctype>

namespace {

bool isHigh(wchar_t c) { return c >= 0xD800 && c <= 0xDBFF; }
bool isLow(wchar_t c) { return c >= 0xDC00 && c <= 0xDFFF; }
bool isWordChar(wchar_t c) { return !std::iswspace(c) && !std::iswpunct(c); }

}  // namespace

TextBuffer::TextBuffer(std::wstring text, bool multiline) : multiline_(multiline) {
  setText(std::move(text));
}

std::wstring TextBuffer::selectedText() const {
  const size_t a = std::min(caret_, anchor_), b = std::max(caret_, anchor_);
  return text_.substr(a, b - a);
}

void TextBuffer::setText(std::wstring t) {
  text_ = std::move(t);
  caret_ = anchor_ = text_.size();
  undo_.clear();
  redo_.clear();
  lastRun_ = Run::None;
}

void TextBuffer::setCaret(size_t pos, bool extend) {
  pos = std::min(pos, text_.size());
  if (pos > 0 && pos < text_.size() && isLow(text_[pos]) && isHigh(text_[pos - 1])) --pos;
  caret_ = pos;
  if (!extend) anchor_ = pos;
  lastRun_ = Run::None;
}

// Tecleo seguido o borrado seguido (sin mover el cursor) forman un solo paso; el historial se limita a
// kMaxUndo pasos para que una nota larga no dispare la memoria.
void TextBuffer::pushUndo(Run run) {
  if (run == Run::None || run != lastRun_) {
    undo_.push_back({text_, caret_, anchor_});
    if (undo_.size() > kMaxUndo) undo_.erase(undo_.begin());
  }
  redo_.clear();
  lastRun_ = run;
  changed_ = true;
}

void TextBuffer::replaceSelection(std::wstring_view s) {
  const size_t a = std::min(caret_, anchor_), b = std::max(caret_, anchor_);
  text_.replace(a, b - a, s);
  caret_ = anchor_ = a + s.size();
}

void TextBuffer::insert(std::wstring_view raw) {
  std::wstring s;
  s.reserve(raw.size());
  for (wchar_t c : raw) {
    if (c == L'\r') continue;
    s += (c == L'\n' && !multiline_) ? L' ' : c;
  }
  if (s.empty() && !hasSelection()) return;
  const bool typing = s.size() == 1 && s[0] != L'\n' && !hasSelection();
  pushUndo(typing ? Run::Typing : Run::None);
  replaceSelection(s);
}

void TextBuffer::backspace() {
  if (!hasSelection()) {
    if (caret_ == 0) return;
    anchor_ = prevPos(caret_);
    pushUndo(Run::Deleting);
  } else {
    pushUndo(Run::None);
  }
  replaceSelection(L"");
}

void TextBuffer::del() {
  if (!hasSelection()) {
    if (caret_ >= text_.size()) return;
    anchor_ = nextPos(caret_);
    pushUndo(Run::Deleting);
  } else {
    pushUndo(Run::None);
  }
  replaceSelection(L"");
}

size_t TextBuffer::prevPos(size_t p) const {
  if (p == 0) return 0;
  if (p >= 2 && isLow(text_[p - 1]) && isHigh(text_[p - 2])) return p - 2;
  return p - 1;
}

size_t TextBuffer::nextPos(size_t p) const {
  if (p >= text_.size()) return text_.size();
  if (p + 1 < text_.size() && isHigh(text_[p]) && isLow(text_[p + 1])) return p + 2;
  return p + 1;
}

size_t TextBuffer::prevWord(size_t p) const {
  while (p > 0 && !isWordChar(text_[p - 1])) --p;
  while (p > 0 && isWordChar(text_[p - 1])) --p;
  return p;
}

size_t TextBuffer::nextWord(size_t p) const {
  const size_t n = text_.size();
  while (p < n && isWordChar(text_[p])) ++p;
  while (p < n && !isWordChar(text_[p])) ++p;
  return p;
}

void TextBuffer::moveLeft(bool extend, bool word) {
  if (hasSelection() && !extend && !word) { setCaret(std::min(caret_, anchor_), false); return; }
  setCaret(word ? prevWord(caret_) : prevPos(caret_), extend);
}

void TextBuffer::moveRight(bool extend, bool word) {
  if (hasSelection() && !extend && !word) { setCaret(std::max(caret_, anchor_), false); return; }
  setCaret(word ? nextWord(caret_) : nextPos(caret_), extend);
}

void TextBuffer::lineHome(bool extend) {
  const size_t nl = caret_ == 0 ? std::wstring::npos : text_.rfind(L'\n', caret_ - 1);
  setCaret(nl == std::wstring::npos ? 0 : nl + 1, extend);
}

void TextBuffer::lineEnd(bool extend) {
  const size_t nl = text_.find(L'\n', caret_);
  setCaret(nl == std::wstring::npos ? text_.size() : nl, extend);
}

void TextBuffer::selectAll() {
  anchor_ = 0;
  caret_ = text_.size();
  lastRun_ = Run::None;
}

bool TextBuffer::undo() {
  if (undo_.empty()) return false;
  redo_.push_back({text_, caret_, anchor_});
  auto s = std::move(undo_.back());
  undo_.pop_back();
  text_ = std::move(s.text);
  caret_ = s.caret;
  anchor_ = s.anchor;
  lastRun_ = Run::None;
  changed_ = true;
  return true;
}

bool TextBuffer::redo() {
  if (redo_.empty()) return false;
  undo_.push_back({text_, caret_, anchor_});
  auto s = std::move(redo_.back());
  redo_.pop_back();
  text_ = std::move(s.text);
  caret_ = s.caret;
  anchor_ = s.anchor;
  lastRun_ = Run::None;
  changed_ = true;
  return true;
}
