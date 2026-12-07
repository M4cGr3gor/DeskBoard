#include "model/Import.h"

#include <algorithm>
#include <map>

#include "model/IcsTime.h"
#include "model/Mime.h"

namespace {

constexpr size_t kMaxDescription = 4000;
constexpr int kOccurrenceBudget = 200000;  // fechas de series que se miran como mucho en una importación

const IcsZone* zoneIn(const IcsCalendar& c, const std::wstring& tzid) {
  for (const IcsZone& z : c.zones)
    if (z.tzid == tzid) return &z;
  return nullptr;
}

// Evento existente actualizado con la invitación: día, hora, título y descripción nuevos; los recordatorios solo si
// la invitación trae alguno (si no, se conservan los que puso el usuario).
Event merged(const Event& existing, const ImportedEvent& in) {
  Event e = existing;
  e.date = in.date;
  e.endDate = in.endDate;
  e.time = in.time;
  e.title = in.title;
  e.description = in.description;
  if (in.reminders) e.reminders = in.reminders;
  e.cancelled = false;  // una invitación nueva de una reunión cancelada la reactiva
  return e;
}

Event fresh(const ImportedEvent& in) {
  Event e;
  e.uid = in.uid;
  e.date = in.date;
  e.endDate = in.endDate;
  e.time = in.time;
  e.title = in.title;
  e.description = in.description;
  e.reminders = in.reminders;
  return e;
}

}  // namespace

std::optional<IcsCalendar> readInvitation(std::string_view data, bool isEmail) {
  if (!isEmail)
    if (auto c = parseIcs(data)) return c;
  if (const auto ics = extractCalendarFromEmail(data)) return parseIcs(*ics);
  return std::nullopt;
}

std::vector<ImportedEvent> toImported(const IcsCalendar& c, const Date& today, const UtcToLocal& utcToLocal,
                                      const ZoneByName& zoneByName) {
  std::vector<ImportedEvent> out;
  std::map<std::wstring, std::optional<IcsZone>> windowsZones;  // zoneByName una vez por nombre
  int budget = kOccurrenceBudget;
  for (const IcsEvent& ev : c.events) {
    if (ev.recurrenceOverride || !ev.start) continue;
    const IcsDateTime& st = *ev.start;
    const IcsZone* zone = nullptr;
    if (st.minute >= 0 && !st.utc && !st.tzid.empty()) {
      zone = zoneIn(c, st.tzid);
      if (!zone && zoneByName) {
        auto it = windowsZones.find(st.tzid);
        if (it == windowsZones.end()) it = windowsZones.emplace(st.tzid, zoneByName(st.tzid)).first;
        if (it->second) zone = &*it->second;
      }
    }
    // Fecha de pared (en UTC, en la zona del inicio o flotante) -> fecha y hora locales.
    auto toLocal = [&](const Date& wall, Date& d, int& minute) {
      d = wall;
      minute = st.minute;
      if (st.minute < 0) return;  // los de todo el día no tienen hora que convertir
      std::optional<int64_t> utc;
      if (st.utc) utc = toMinutes(wall, st.minute);
      else if (zone) utc = wallToUtc(*zone, wall, st.minute);
      if (utc && utcToLocal) utcToLocal(*utc, d, minute);  // sin zona conocida: hora local tal cual
    };
    Date wall = st.date;
    if (!ev.rrule.empty()) {
      // Sesiones anuladas, como fechas de pared del inicio (una en UTC se pasa a la zona del inicio).
      std::vector<Date> skipped;
      for (const IcsDateTime& ex : ev.exdates) {
        Date d = ex.date;
        int minute = 0;
        if (ex.utc && !st.utc && ex.minute >= 0) {
          const int64_t u = toMinutes(ex.date, ex.minute);
          if (zone) {
            fromMinutes(u, d, minute);
            fromMinutes(u + zoneOffsetAt(*zone, d, minute), d, minute);
          } else if (utcToLocal) {
            utcToLocal(u, d, minute);
          }
        }
        skipped.push_back(d);
      }
      // La regla vale donde la escribió el organizador: el día de la semana y el horario de verano son los suyos.
      // Se busca desde ayer (la hora local puede ir un día por delante) y se salta la que ya haya pasado aquí.
      Date from = fromDays(toDays(today) - 1);
      for (size_t tries = 0; tries < 3 + skipped.size(); ++tries) {
        const auto next = nextOccurrence(st.date, ev.rrule, from, &budget);
        if (!next) break;
        from = fromDays(toDays(*next) + 1);
        if (std::find(skipped.begin(), skipped.end(), *next) != skipped.end()) continue;
        wall = *next;
        Date d;
        int minute = 0;
        toLocal(wall, d, minute);
        if (d >= today) break;
      }
    }
    ImportedEvent in;
    in.uid = ev.uid;
    toLocal(wall, in.date, in.time);
    // Todo el día y más de un día (DTEND no se incluye): evento de varios días, con la misma duración en cada serie.
    if (st.minute < 0 && ev.end && ev.end->minute < 0) {
      const int extra = daysBetween(st.date, ev.end->date) - 1;
      if (extra >= 1) in.endDate = fromDays(toDays(in.date) + extra);
    }
    in.title = ev.summary.find_first_not_of(L" \t") == std::wstring::npos ? L"Sin título" : ev.summary;
    in.description = ev.location.empty() ? ev.description : L"Lugar: " + ev.location + L"\n" + ev.description;
    if (in.description.size() > kMaxDescription) in.description.resize(kMaxDescription);
    in.reminders = ev.reminderDays;
    in.cancelled = c.method == L"CANCEL" || ev.status == L"CANCELLED";
    if (!in.uid.empty())  // la misma invitación repetida en el archivo: vale la última
      std::erase_if(out, [&](const ImportedEvent& o) { return o.uid == in.uid; });
    out.push_back(std::move(in));
  }
  return out;
}

ImportPlan planImport(EventStore& s, const std::vector<ImportedEvent>& imp, const Date& today) {
  ImportPlan p;
  if (imp.empty()) return p;
  if (imp.size() == 1) {
    const ImportedEvent& in = imp[0];
    const Event* existing = findEventByUid(s, in.uid);
    if (in.cancelled) {
      p.action = existing ? ImportAction::MarkCancelled : ImportAction::CancelMissing;
      if (existing) {
        p.targetId = existing->id;
        setCancelled(s, existing->id, true);
      }
    } else if (!canAddEventsOn(in.date, today)) {
      p.action = ImportAction::Past;
    } else if (existing) {
      p.action = ImportAction::OpenUpdate;
      p.targetId = existing->id;
      p.draft = merged(*existing, in);
    } else {
      p.action = ImportAction::OpenNew;
      p.draft = fresh(in);
    }
    return p;
  }
  p.action = ImportAction::Batch;
  for (const ImportedEvent& in : imp) {
    const Event* existing = findEventByUid(s, in.uid);
    if (in.cancelled) {  // se marca cancelada (nunca se borra); si no está, no hay nada que hacer
      if (existing && !existing->cancelled) {
        setCancelled(s, existing->id, true);
        ++p.updated;
      }
      continue;
    }
    if (!canAddEventsOn(in.date, today)) continue;
    if (existing) {
      updateEvent(s, merged(*existing, in), false);
      ++p.updated;
    } else {
      addEvent(s, fresh(in));
      ++p.added;
    }
  }
  return p;
}

std::wstring importNotice(const ImportPlan& p, const std::vector<ImportedEvent>& imp) {
  const std::wstring title = imp.empty() ? L"" : imp[0].title;
  switch (p.action) {
    case ImportAction::Nothing: return L"No se ha encontrado ninguna convocatoria en el archivo";
    case ImportAction::Past: return L"La reunión «" + title + L"» fue el " + formatDmy(imp[0].date);
    case ImportAction::MarkCancelled: return L"La reunión «" + title + L"» se ha marcado como cancelada";
    case ImportAction::CancelMissing: return L"La reunión «" + title + L"» se ha cancelado, pero no está en el calendario";
    case ImportAction::Batch:
      if (p.added + p.updated == 0) return L"Las reuniones del archivo ya pasaron o están canceladas";
      return L"Se han añadido " + std::to_wstring(p.added) + L" eventos (" + std::to_wstring(p.updated) +
             L" actualizados)";
    default: return L"";
  }
}
