#pragma once
// Eventos del calendario y cálculo de los avisos (sin ventanas).
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "model/Dates.h"

struct Event {
  uint64_t id = 0;
  Date date;
  int time = -1;  // minutos desde las 00:00; -1 = sin hora (solo informativa)
  std::wstring title, description;
  uint8_t reminders = 0;  // bit (n-1) = "n días antes", n = 1..3
  std::wstring uid;       // identificador de la invitación importada (UID de iCalendar); vacío si se creó a mano
  bool cancelled = false;  // sigue en el calendario, tachado, pero no avisa
  // Último día de un evento de varios días (incluido; sin hora). Vacía o no posterior a `date`: de un día.
  Date endDate;
};

inline constexpr int kMaxReminderDays = 3;
bool hasReminder(const Event&, int days);
bool isMultiDay(const Event&);
Date lastDay(const Event&);              // endDate si es de varios días; si no, date
int spanDays(const Event&);              // 1 si es de un día
bool covers(const Event&, const Date&);  // el día está entre el primero y el último

struct EventStore {
  std::vector<Event> events;
  uint64_t nextId = 1;
};

uint64_t addEvent(EventStore&, Event);        // asigna id = nextId++
// Por id. keepDate: conserva la fecha guardada (edición a mano); la importación de una invitación sí la mueve.
bool updateEvent(EventStore&, const Event&, bool keepDate = true);
bool removeEvent(EventStore&, uint64_t id);
const Event* findEvent(const EventStore&, uint64_t id);
const Event* findEventByUid(const EventStore&, std::wstring_view uid);  // nullptr si uid está vacío o no existe
// Los que ocupan ese día (también los de varios días). Por hora, los que no tienen hora al final; a igual hora,
// por orden de alta.
std::vector<const Event*> eventsOn(const EventStore&, const Date&);
bool hasEvents(const EventStore&, const Date&);
// La marca del día en la cuadrícula: eventos de un día sin cancelar (los de varios días llevan su franja).
bool hasActiveSingleDayEvents(const EventStore&, const Date&);
// Eventos de varios días sin cancelar que tocan [from, to], por fecha de inicio: las franjas de la cuadrícula.
std::vector<const Event*> activeMultiDayEvents(const EventStore&, const Date& from, const Date& to);
bool setCancelled(EventStore&, uint64_t id, bool cancelled);  // false si no existe
// Línea inferior del calendario: "sin eventos", "1 evento", "2 eventos · 1 cancelado".
std::wstring dayEventsSummary(const EventStore&, const Date&);
// No se añaden eventos en días pasados (los que ya existen se pueden ver, editar y borrar).
inline bool canAddEventsOn(const Date& day, const Date& today) { return day >= today; }

// Lista de todos los eventos: una cabecera por día (event == nullptr) seguida de sus eventos, por fecha y hora.
struct AgendaRow {
  Date date;
  const Event* event = nullptr;
};
std::vector<AgendaRow> buildAgenda(const EventStore&);
// Fila donde abrir la lista: la cabecera de hoy o del próximo día con eventos; si todo es pasado, la del último día.
size_t firstUpcomingRow(const std::vector<AgendaRow>&, const Date& today);

struct Upcoming {
  const Event* event;
  int daysAway;
};

struct Digest {
  std::vector<const Event*> today;  // todos los del día, tengan o no recordatorios
  std::vector<Upcoming> upcoming;   // 1 <= días que faltan <= algún recordatorio; por fecha y hora
  bool empty() const { return today.empty() && upcoming.empty(); }
};

Digest computeDigest(const EventStore&, const Date& today);
// "Recordatorios: 2 hoy, 1 próximo".
std::wstring digestTitle(const Digest&);
// Una línea por evento: "Hoy 10:30 · Título" o "03/11/2026 · Título (en 2 días)". La notificación de Windows 11
// solo enseña unas 4 líneas y 255 caracteres: si no cabe todo, la última línea es "y N más". La primera línea
// siempre aparece, cortada con "…" si hace falta.
std::wstring digestText(const Digest&, size_t maxChars = 255, size_t maxLines = 4);
