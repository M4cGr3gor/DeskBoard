#pragma once
// Layout y hit-test puros del calendario y colocación de sus paneles, en DIPs (salvo la cadena, en px).
#include <windows.h>

#include <cstdint>
#include <utility>
#include <vector>

#include "model/Dates.h"
#include "model/Model.h"
#include "ui/NoteLayout.h"

enum class CalHit { None, Drag, ColorDot, Prev, Next, Today, Close, Swatch, Cell, Resize, AllEvents, ClearRange };

struct CalHitResult {
  CalHit kind = CalHit::None;
  int index = -1;  // Cell: 0..41; Swatch: 0..5
};

struct CalendarLayout {
  RectF sheet, colorDot, prev, title, next, today, close, weekdays, grid, status;
  RectF allEvents;  // botón "Ver todos" a la derecha de la línea inferior ("+ Evento" con un rango elegido)
  RectF clearRange;  // la × que quita el rango, a la izquierda de ese botón (solo cuenta con un rango)
  RectF cells[42];
  RectF resize;                 // esquina inferior derecha para redimensionar
  float cellW = 0, cellH = 0;   // la cuadrícula ocupa lo que gana el calendario al agrandarlo
  float textScale = 1;          // números y letras de la semana crecen con las celdas (1–1,5)
  std::vector<RectF> swatches;  // solo con la paleta abierta: bajo la cabecera, encima de la cuadrícula
  RectF palette;                // fondo de la paleta abierta (un clic ahí que no da en un color la cierra)
};

CalendarLayout computeCalendarLayout(float w, float h, bool paletteOpen);  // w x h DIPs, entre kCalW x kCalH y el máximo
// Orden: muestras > botones > esquina de redimensionar > celdas > resto de la cabecera (Drag).
CalHitResult hitCalendar(const CalendarLayout&, float x, float y);
Date cellDate(int y, int m, int index);  // gridStart(y, m) + index

struct ChainRects {
  RECT day{}, event{};
};
// Paneles a la derecha del calendario (día y luego evento) si caben en el área de trabajo; si no, a la izquierda
// en orden inverso. Cada panel se alinea arriba con el calendario y sube lo necesario para no salirse por abajo.
ChainRects chainPanels(const RECT& cal, SIZE day, SIZE event, bool hasEvent, const RECT& work, int gap);
// Crece con el contenido hasta la altura del calendario + 200 DIP; nunca menos de 120.
float dayPanelHeight(float contentH, float calendarH);

// Filas del panel del día, en coordenadas de la lista (y = 0 arriba, sin desplazar). textHeights: (id, altura del
// texto ya medido). La fila confirmId muestra "¿Eliminar? Sí / No" en lugar del lápiz y la papelera.
struct DayRow {
  uint64_t id = 0;
  float top = 0, height = 0;
  RectF edit, cancel, trash, confirmYes, confirmNo;  // cancel: cancelar o reactivar
};
inline constexpr float kDayRowPad = 6.f, kDayRowGap = 4.f, kDayRowButtons = 76.f;  // botones: hueco a la derecha
std::vector<DayRow> layoutDayRows(const std::vector<std::pair<uint64_t, float>>& textHeights, float width,
                                  uint64_t confirmId);

// Panel de evento (kEventPanelW x kEventPanelH): cabecera, Título, Hora (opcional) o Fechas, Descripción (opcional),
// tres casillas de recordatorio y Cancelar / Guardar. La hora va en dos campos: horas : minutos (24 h).
// Cada etiqueta va justo encima de su campo.
struct EventPanelLayout {
  RectF sheet, close, title, titleField, titleError, hourField, colon, minuteField, hourError, descField, checks[3], cancel,
      save, remove;  // remove: "Eliminar", solo al editar un evento que ya existe
  // Evento de varios días: en la fila de la hora, "Del" [dd/mm/aaaa] "al" [dd/mm/aaaa] y el hueco del error.
  RectF fromField, toWord, toField, datesError;
};
EventPanelLayout computeEventPanelLayout();
