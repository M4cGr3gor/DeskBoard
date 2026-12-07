#include "model/Events.h"

#include <algorithm>

namespace {

// Sin hora va después de cualquier hora.
int timeKey(const Event& e) { return e.time < 0 ? 24 * 60 : e.time; }

bool byTime(const Event* a, const Event* b) {
  if (timeKey(*a) != timeKey(*b)) return timeKey(*a) < timeKey(*b);
  return a->id < b->id;
}

// Primeras `shown` líneas y, si quedan más, "y N más" en otra línea.
std::wstring withMore(const std::vector<std::wstring>& lines, size_t shown) {
  std::wstring out;
  for (size_t i = 0; i < shown; ++i) {
    if (i) out += L"\n";
    out += lines[i];
  }
  if (shown < lines.size()) out += L"\ny " + std::to_wstring(lines.size() - shown) + L" más";
  return out;
}

}  // namespace

bool hasReminder(const Event& e, int days) {
  return days >= 1 && days <= kMaxReminderDays && (e.reminders & (1u << (days - 1))) != 0;
}

bool isMultiDay(const Event& e) { return isValid(e.endDate) && e.endDate > e.date; }
Date lastDay(const Event& e) { return isMultiDay(e) ? e.endDate : e.date; }
int spanDays(const Event& e) { return daysBetween(e.date, lastDay(e)) + 1; }
bool covers(const Event& e, const Date& d) { return d >= e.date && d <= lastDay(e); }

uint64_t addEvent(EventStore& s, Event e) {
  e.id = s.nextId++;
  s.events.push_back(std::move(e));
  return s.events.back().id;
}

bool updateEvent(EventStore& s, const Event& e, bool keepDate) {
  for (auto& x : s.events)
    if (x.id == e.id) {
      const Date keep = x.date, keepEnd = x.endDate;
      x = e;
      if (keepDate) {  // el rango también: un evento de varios días no se mueve al editarlo desde un día
        x.date = keep;
        x.endDate = keepEnd;
      }
      return true;
    }
  return false;
}

const Event* findEventByUid(const EventStore& s, std::wstring_view uid) {
  if (uid.empty()) return nullptr;
  for (const auto& e : s.events)
    if (e.uid == uid) return &e;
  return nullptr;
}

bool removeEvent(EventStore& s, uint64_t id) {
  return std::erase_if(s.events, [id](const Event& e) { return e.id == id; }) > 0;
}

const Event* findEvent(const EventStore& s, uint64_t id) {
  for (const auto& e : s.events)
    if (e.id == id) return &e;
  return nullptr;
}

std::vector<const Event*> eventsOn(const EventStore& s, const Date& d) {
  std::vector<const Event*> out;
  for (const auto& e : s.events)
    if (covers(e, d)) out.push_back(&e);
  std::sort(out.begin(), out.end(), byTime);
  return out;
}

bool hasEvents(const EventStore& s, const Date& d) {
  return std::any_of(s.events.begin(), s.events.end(), [&](const Event& e) { return covers(e, d); });
}

bool hasActiveSingleDayEvents(const EventStore& s, const Date& d) {
  return std::any_of(s.events.begin(), s.events.end(),
                     [&](const Event& e) { return e.date == d && !isMultiDay(e) && !e.cancelled; });
}

std::vector<const Event*> activeMultiDayEvents(const EventStore& s, const Date& from, const Date& to) {
  std::vector<const Event*> out;
  for (const auto& e : s.events)
    if (isMultiDay(e) && !e.cancelled && e.date <= to && lastDay(e) >= from) out.push_back(&e);
  std::sort(out.begin(), out.end(), [](const Event* a, const Event* b) {
    if (a->date != b->date) return a->date < b->date;
    return a->id < b->id;
  });
  return out;
}

bool setCancelled(EventStore& s, uint64_t id, bool cancelled) {
  for (auto& e : s.events)
    if (e.id == id) {
      e.cancelled = cancelled;
      return true;
    }
  return false;
}

std::wstring dayEventsSummary(const EventStore& s, const Date& d) {
  size_t n = 0, cancelled = 0;
  for (const auto& e : s.events)
    if (covers(e, d)) {
      ++n;
      if (e.cancelled) ++cancelled;
    }
  if (n == 0) return L"sin eventos";
  std::wstring t = n == 1 ? L"1 evento" : std::to_wstring(n) + L" eventos";
  if (cancelled) t += L" · " + std::to_wstring(cancelled) + (cancelled == 1 ? L" cancelado" : L" cancelados");
  return t;
}

std::vector<AgendaRow> buildAgenda(const EventStore& s) {
  std::vector<const Event*> all;
  for (const auto& e : s.events) all.push_back(&e);
  std::sort(all.begin(), all.end(), [](const Event* a, const Event* b) {
    if (a->date != b->date) return a->date < b->date;
    return byTime(a, b);
  });
  std::vector<AgendaRow> rows;
  for (const Event* e : all) {
    if (rows.empty() || rows.back().date != e->date) rows.push_back({e->date, nullptr});
    rows.push_back({e->date, e});
  }
  return rows;
}

size_t firstUpcomingRow(const std::vector<AgendaRow>& rows, const Date& today) {
  size_t lastHeader = 0;
  for (size_t i = 0; i < rows.size(); ++i) {
    if (rows[i].event) continue;
    if (rows[i].date >= today) return i;
    lastHeader = i;
  }
  return lastHeader;
}

Digest computeDigest(const EventStore& s, const Date& today) {
  Digest g;
  for (const auto& e : s.events) {
    if (e.cancelled) continue;  // los cancelados no avisan
    const int diff = daysBetween(today, e.date);
    if (diff == 0) {
      g.today.push_back(&e);
    } else if (diff >= 1 && diff <= kMaxReminderDays) {
      // Basta con que algún recordatorio alcance: el de 3 días avisa también a 2 y a 1 día.
      for (int r = diff; r <= kMaxReminderDays; ++r)
        if (hasReminder(e, r)) {
          g.upcoming.push_back({&e, diff});
          break;
        }
    }
  }
  std::sort(g.today.begin(), g.today.end(), byTime);
  std::sort(g.upcoming.begin(), g.upcoming.end(), [](const Upcoming& a, const Upcoming& b) {
    if (a.daysAway != b.daysAway) return a.daysAway < b.daysAway;
    return byTime(a.event, b.event);
  });
  return g;
}

std::wstring digestTitle(const Digest& g) {
  std::wstring t = L"Recordatorios: ";
  if (!g.today.empty()) t += std::to_wstring(g.today.size()) + L" hoy";
  if (!g.today.empty() && !g.upcoming.empty()) t += L", ";
  if (!g.upcoming.empty())
    t += std::to_wstring(g.upcoming.size()) + (g.upcoming.size() == 1 ? L" próximo" : L" próximos");
  return t;
}

std::wstring digestText(const Digest& g, size_t maxChars, size_t maxLines) {
  std::vector<std::wstring> lines;
  for (const Event* e : g.today) {
    std::wstring t = L"Hoy " + (e->time >= 0 ? formatHm(e->time) + L" " : L"") + L"· " + e->title;
    if (isMultiDay(*e)) t += L" (" + std::to_wstring(spanDays(*e)) + L" días)";  // solo avisa el primer día
    lines.push_back(std::move(t));
  }
  for (const Upcoming& u : g.upcoming) {
    std::wstring t = formatDmy(u.event->date);
    if (u.event->time >= 0) t += L" " + formatHm(u.event->time);
    t += L" · " + u.event->title;
    t += u.daysAway == 1 ? L" (en 1 día)" : L" (en " + std::to_wstring(u.daysAway) + L" días)";
    lines.push_back(std::move(t));
  }
  if (lines.empty()) return L"";
  const size_t maxShown = lines.size() <= maxLines ? lines.size() : maxLines - 1;  // la última línea dice "y N más"
  for (size_t shown = maxShown; shown >= 1; --shown) {
    std::wstring out = withMore(lines, shown);
    if (out.size() <= maxChars) return out;
  }
  // Ni siquiera la primera línea cabe entera: se corta con "…".
  const size_t over = withMore(lines, 1).size() + 1 - maxChars;  // +1 por el "…"
  std::wstring& first = lines[0];
  size_t keep = first.size() > over ? first.size() - over : 0;
  if (keep > 0 && first[keep - 1] >= 0xD800 && first[keep - 1] <= 0xDBFF) --keep;  // no partir un emoji
  first = first.substr(0, keep) + L"…";
  return withMore(lines, 1);
}
