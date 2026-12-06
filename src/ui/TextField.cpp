#include "ui/TextField.h"

#include <algorithm>

#include "ui/Renderer.h"

namespace {

constexpr float kPadX = 6.f, kPadY = 4.f;

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

void copyToClipboard(HWND owner, const std::wstring& s) {
  if (!OpenClipboard(owner)) return;
  EmptyClipboard();
  if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, (s.size() + 1) * sizeof(wchar_t))) {
    auto* dst = static_cast<wchar_t*>(GlobalLock(mem));
    std::copy(s.c_str(), s.c_str() + s.size() + 1, dst);
    GlobalUnlock(mem);
    if (!SetClipboardData(CF_UNICODETEXT, mem)) GlobalFree(mem);
  }
  CloseClipboard();
}

std::wstring readClipboard(HWND owner) {
  std::wstring s;
  if (!OpenClipboard(owner)) return s;
  if (HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
    if (auto* src = static_cast<const wchar_t*>(GlobalLock(h))) {
      s = src;
      GlobalUnlock(h);
    }
  }
  CloseClipboard();
  return s;
}

}  // namespace

TextField::TextField(bool multiline, std::wstring placeholder, size_t maxLen, bool digitsOnly)
    : buf_(L"", multiline), multiline_(multiline), maxLen_(maxLen), digitsOnly_(digitsOnly),
      placeholder_(std::move(placeholder)) {}

void TextField::insertFiltered(std::wstring s) {
  if (digitsOnly_) std::erase_if(s, [](wchar_t c) { return c < L'0' || c > L'9'; });
  if (maxLen_) {
    const size_t sel = std::max(buf_.caret(), buf_.anchor()) - std::min(buf_.caret(), buf_.anchor());
    const size_t room = maxLen_ - std::min(maxLen_, buf_.text().size() - sel);
    if (s.size() > room) s.resize(room);
  }
  if (!s.empty() || buf_.hasSelection()) buf_.insert(s);
}

void TextField::setText(std::wstring t) {
  buf_.setText(std::move(t));
  buf_.setCaret(buf_.text().size(), false);
  relayout();
}

void TextField::caretToStart() {
  buf_.setCaret(0, false);
  relayout();
}

void TextField::setRect(const RectF& r) {
  rect_ = r;
  relayout();
}

void TextField::selectAll() {
  buf_.selectAll();
  relayout();
}

RectF TextField::inner() const { return {rect_.l + kPadX, rect_.t + kPadY, rect_.r - kPadX, rect_.b - kPadY}; }

void TextField::relayout() {
  const RectF in = inner();
  layout_ = Renderer::get().makeLayout(buf_.text(), TextStyle::Body, multiline_ ? in.width() : 100000.f);
  if (!layout_) return;
  if (!multiline_) layout_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  // Que el cursor quede a la vista.
  float x = 0, y = 0;
  DWRITE_HIT_TEST_METRICS m{};
  layout_->HitTestTextPosition(static_cast<UINT32>(buf_.caret()), FALSE, &x, &y, &m);
  if (multiline_) {
    if (y < scrollY_) scrollY_ = y;
    if (y + m.height > scrollY_ + in.height()) scrollY_ = y + m.height - in.height();
  } else {
    DWRITE_TEXT_METRICS tm{};
    layout_->GetMetrics(&tm);
    scrollX_ = scrollToShow(scrollX_, x, in.width(), tm.widthIncludingTrailingWhitespace);
  }
}

size_t TextField::posAt(float x, float y) const {
  if (!layout_) return 0;
  const RectF in = inner();
  BOOL trailing = FALSE, inside = FALSE;
  DWRITE_HIT_TEST_METRICS m{};
  layout_->HitTestPoint(x - in.l + scrollX_, y - in.t + scrollY_, &trailing, &inside, &m);
  return m.textPosition + (trailing ? m.length : 0);
}

void TextField::click(float x, float y, bool extend) {
  buf_.setCaret(posAt(x, y), extend);
  relayout();
}

void TextField::drag(float x, float y) {
  buf_.setCaret(posAt(x, y), true);
  relayout();
}

bool TextField::moveVertical(bool up, bool shift) {
  if (!multiline_ || !layout_) return false;
  float x = 0, y = 0;
  DWRITE_HIT_TEST_METRICS m{};
  layout_->HitTestTextPosition(static_cast<UINT32>(buf_.caret()), FALSE, &x, &y, &m);
  const float target = up ? y - m.height / 2 : y + m.height * 1.5f;
  BOOL trailing = FALSE, inside = FALSE;
  DWRITE_HIT_TEST_METRICS hm{};
  layout_->HitTestPoint(x, target, &trailing, &inside, &hm);
  buf_.setCaret(hm.textPosition + (trailing ? hm.length : 0), shift);
  return true;
}

void TextField::copy(HWND owner) const {
  if (buf_.hasSelection()) copyToClipboard(owner, buf_.selectedText());
}

void TextField::cut(HWND owner) {
  if (!buf_.hasSelection()) return;
  copyToClipboard(owner, buf_.selectedText());
  buf_.insert(L"");
  relayout();
}

void TextField::paste(HWND owner) {
  const std::wstring s = readClipboard(owner);
  if (s.empty()) return;
  insertFiltered(s);
  relayout();
}

bool TextField::onChar(wchar_t c) {
  if (c == L'\r') {
    if (!multiline_) return false;
    buf_.insert(L"\n");
  } else if (c < 0x20 || c == 0x7F) {
    return true;  // controles (Ctrl+letra, Tab, Retroceso...) van por WM_KEYDOWN
  } else {
    insertFiltered(std::wstring(1, c));
  }
  relayout();
  return true;
}

bool TextField::onKey(UINT vk, bool ctrl, bool shift, HWND owner) {
  switch (vk) {
    case VK_LEFT: buf_.moveLeft(shift, ctrl); break;
    case VK_RIGHT: buf_.moveRight(shift, ctrl); break;
    case VK_HOME:
      if (ctrl) buf_.setCaret(0, shift);
      else buf_.lineHome(shift);
      break;
    case VK_END:
      if (ctrl) buf_.setCaret(buf_.text().size(), shift);
      else buf_.lineEnd(shift);
      break;
    case VK_UP:
    case VK_DOWN:
      if (!moveVertical(vk == VK_UP, shift)) return false;
      break;
    case VK_DELETE: buf_.del(); break;
    case VK_BACK: buf_.backspace(); break;
    default:
      if (!ctrl) return false;
      switch (vk) {
        case 'A': buf_.selectAll(); break;
        case 'C': copy(owner); return true;
        case 'X': cut(owner); return true;
        case 'V': paste(owner); return true;
        case 'Z':
          if (shift) buf_.redo();
          else buf_.undo();
          break;
        case 'Y': buf_.redo(); break;
        default: return false;
      }
  }
  relayout();
  return true;
}

void TextField::paint(Renderer& r, float a) {
  r.fillRounded(rect_, 4.f, white(0.12f * a));
  r.strokeRounded(rect_, 4.f, white((focused_ ? 0.7f : 0.25f) * a), 1.f);
  const RectF in = inner();
  ID2D1RenderTarget* rt = r.target();
  rt->PushAxisAlignedClip({in.l - 1, in.t, in.r + 1, in.b}, D2D1_ANTIALIAS_MODE_ALIASED);
  // Una sola línea: centrada en vertical en el campo.
  const float ox = in.l - scrollX_, oy = multiline_ ? in.t - scrollY_ : in.t + (in.height() - 17.f) / 2;
  if (buf_.text().empty()) {
    if (!placeholder_.empty())
      r.drawText(placeholder_, {in.l, in.t, in.r, multiline_ ? in.t + 18 : in.b}, TextStyle::Body, white(0.45f * a));
  } else if (layout_) {
    if (focused_ && buf_.hasSelection()) {
      const UINT32 start = static_cast<UINT32>(std::min(buf_.caret(), buf_.anchor()));
      const UINT32 len = static_cast<UINT32>(std::max(buf_.caret(), buf_.anchor())) - start;
      UINT32 count = 0;
      layout_->HitTestTextRange(start, len, 0, 0, nullptr, 0, &count);
      std::vector<DWRITE_HIT_TEST_METRICS> m(count);
      if (count) layout_->HitTestTextRange(start, len, 0, 0, m.data(), count, &count);
      for (const auto& hm : m)
        r.fillRect({ox + hm.left, oy + hm.top, ox + hm.left + hm.width, oy + hm.top + hm.height}, white(0.28f * a));
    }
    r.drawLayout(layout_.Get(), ox, oy, white(a));
  }
  if (focused_ && layout_) {
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    layout_->HitTestTextPosition(static_cast<UINT32>(buf_.caret()), FALSE, &x, &y, &m);
    const float h = m.height > 0 ? m.height : 17.f;
    r.fillRect({ox + x, oy + y, ox + x + 1.5f, oy + y + h}, white(a));
  }
  rt->PopAxisAlignedClip();
}
