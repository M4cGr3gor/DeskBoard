#include "model/Model.h"

#include <algorithm>
#include <cwctype>

namespace {

bool isBlank(const std::wstring& s) {
  return std::all_of(s.begin(), s.end(), [](wchar_t c) { return std::iswspace(c) != 0; });
}

void eraseBook(AppState& s, uint64_t id) {
  std::erase_if(s.books, [id](const Book& b) { return b.id == id; });
}

}  // namespace

Book* findBook(AppState& s, uint64_t id) {
  for (auto& b : s.books)
    if (b.id == id) return &b;
  return nullptr;
}

uint64_t createBook(AppState& s, Placement place) {
  Book b;
  b.id = s.nextId++;
  Page p;
  p.color = kPalette[(b.id - 1) % 6];
  b.pages.push_back(std::move(p));
  b.place = std::move(place);
  s.books.push_back(std::move(b));
  return s.books.back().id;
}

void convertToTodo(Page& p) {
  p.items.clear();
  size_t start = 0;
  while (start <= p.text.size()) {
    size_t end = p.text.find(L'\n', start);
    if (end == std::wstring::npos) end = p.text.size();
    std::wstring line = p.text.substr(start, end - start);
    if (!isBlank(line)) p.items.push_back({std::move(line), false});
    start = end + 1;
  }
  p.text.clear();
  p.type = PageType::Todo;
}

void convertToText(Page& p) {
  p.text.clear();
  for (size_t i = 0; i < p.items.size(); ++i) {
    if (i) p.text += L'\n';
    p.text += p.items[i].text;
  }
  p.items.clear();
  p.type = PageType::Text;
}

bool pageHasContent(const Page& p) {
  if (!isBlank(p.text)) return true;
  if (!isBlank(p.title) && p.title != Page{}.title) return true;  // un título propio también es contenido
  return std::any_of(p.items.begin(), p.items.end(), [](const TodoItem& i) { return !isBlank(i.text); });
}

void mergeInto(AppState& s, uint64_t targetId, uint64_t sourceId) {
  if (targetId == sourceId) return;
  Book* t = findBook(s, targetId);
  Book* src = findBook(s, sourceId);
  if (!t || !src) return;
  t->current = t->pages.size();
  for (auto& p : src->pages) t->pages.push_back(std::move(p));
  eraseBook(s, sourceId);
}

uint64_t detachPage(AppState& s, uint64_t bookId, size_t pageIndex, Placement place) {
  Book* b = findBook(s, bookId);
  if (!b || pageIndex >= b->pages.size() || b->pages.size() < 2) return 0;
  Page page = std::move(b->pages[pageIndex]);
  b->pages.erase(b->pages.begin() + static_cast<std::ptrdiff_t>(pageIndex));
  if (b->current > pageIndex || b->current >= b->pages.size()) b->current = b->current ? b->current - 1 : 0;
  Book nb;
  nb.id = s.nextId++;
  nb.pages.push_back(std::move(page));
  nb.place = std::move(place);
  s.books.push_back(std::move(nb));  // invalida b
  return s.books.back().id;
}

bool deleteCurrentPage(AppState& s, uint64_t bookId) {
  Book* b = findBook(s, bookId);
  if (!b) return false;
  if (b->pages.size() <= 1) {
    eraseBook(s, bookId);
    return true;
  }
  b->pages.erase(b->pages.begin() + static_cast<std::ptrdiff_t>(b->current));
  if (b->current >= b->pages.size()) b->current = b->pages.size() - 1;
  return false;
}

size_t insertItemAfter(Page& p, size_t index, std::wstring text) {
  const size_t at = std::min(index + 1, p.items.size());
  p.items.insert(p.items.begin() + static_cast<std::ptrdiff_t>(at), TodoItem{std::move(text), false});
  return at;
}

void removeItem(Page& p, size_t index) {
  if (index < p.items.size()) p.items.erase(p.items.begin() + static_cast<std::ptrdiff_t>(index));
}

void toggleItem(Page& p, size_t index) {
  if (index < p.items.size()) p.items[index].done = !p.items[index].done;
}

size_t addItem(Page& p, std::wstring text) {
  if (isBlank(text)) return SIZE_MAX;
  p.items.push_back({std::move(text), false});
  return p.items.size() - 1;
}

void clampSize(Placement& p) {
  p.w = std::max(p.w, kMinW);
  p.h = std::max(p.h, kMinH);
}

size_t totalNotes(const AppState& s) {
  size_t n = 0;
  for (const auto& b : s.books) n += b.pages.size();
  return n;
}

void clampCalendarSize(Placement& p) {
  p.w = std::clamp(p.w, kCalW, kCalMaxW);
  p.h = std::clamp(p.h, kCalH, kCalMaxH);
}

uint32_t darkShade(uint32_t rgb) {
  constexpr uint32_t kKeep = 45;  // % de cada canal que se conserva
  auto keep = [&](int shift) { return ((rgb >> shift) & 255) * kKeep / 100 << shift; };
  return keep(16) | keep(8) | keep(0);
}

uint32_t eventMarkColor(uint32_t calendarColor) {
  return calendarColor == 0xFAC775 || calendarColor == 0xF0997B ? 0xFFFFFF : 0xFFD166;
}
