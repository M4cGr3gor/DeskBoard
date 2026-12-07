#pragma once
// Qué hacer con una invitación importada (.ics o .eml): convertirla a hora local y decidir si se abre el editor
// relleno, se actualiza un evento ya importado, se propone borrarlo (cancelación), se avisa o se añade un lote.
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "model/Events.h"
#include "model/Ics.h"

struct ImportedEvent {
  std::wstring uid;
  Date date;      // local
  int time = -1;  // local; -1 = sin hora
  Date endDate;   // último día de una invitación de varios días completos; vacía si es de un día
  std::wstring title, description;
  uint8_t reminders = 0;
  bool cancelled = false;
};

// Conversiones que dependen de Windows; en las pruebas se pasan unas fijas.
using UtcToLocal = std::function<void(int64_t utcMinutes, Date&, int& minuteOfDay)>;
using ZoneByName = std::function<std::optional<IcsZone>(const std::wstring& tzid)>;

// Invitación de un archivo: un .ics se lee como iCalendar (aunque traiga líneas en blanco delante) y, si no lo es,
// como correo; un .eml, siempre como correo.
std::optional<IcsCalendar> readInvitation(std::string_view data, bool isEmail);

// Eventos importables, en hora local. Descarta excepciones de series (RECURRENCE-ID) y los que no tienen inicio;
// las series pasan a su próxima fecha (sin las sesiones anuladas); un uid repetido cuenta una vez (el último).
std::vector<ImportedEvent> toImported(const IcsCalendar&, const Date& today, const UtcToLocal&, const ZoneByName&);

// MarkCancelled: la cancelación de una reunión que ya está se aplica directamente (queda tachada).
enum class ImportAction { Nothing, Past, OpenNew, OpenUpdate, MarkCancelled, CancelMissing, Batch };

struct ImportPlan {
  ImportAction action = ImportAction::Nothing;
  Event draft;                 // OpenNew / OpenUpdate: el evento relleno (en OpenUpdate, con el id existente)
  uint64_t targetId = 0;       // OpenUpdate / MarkCancelled
  int added = 0, updated = 0;  // Batch (ya aplicado sobre el EventStore)
};

// Aplica directamente el lote (Batch) y la cancelación (MarkCancelled); en el resto no toca el EventStore.
ImportPlan planImport(EventStore&, const std::vector<ImportedEvent>&, const Date& today);
// Texto del aviso para el usuario; vacío cuando la acción abre el editor o el panel del día.
std::wstring importNotice(const ImportPlan&, const std::vector<ImportedEvent>&);
