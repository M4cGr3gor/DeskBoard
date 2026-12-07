#pragma once
// Datos de las notas y operaciones puras sobre ellos (sin ventanas).
#include <array>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

enum class PageType { Text, Todo };

struct TodoItem {
  std::wstring text;
  bool done = false;
};

struct Page {
  std::wstring title = L"Nueva nota";
  uint32_t color = 0xFAC775;  // RGB
  PageType type = PageType::Text;
  std::wstring text;              // solo Text; líneas separadas por L'\n'
  std::vector<TodoItem> items;    // solo Todo
};

// DIPs relativos al área de trabajo del monitor; w,h = tamaño de la hoja.
struct Placement {
  std::wstring monitorId;
  int x = 0, y = 0, w = 200, h = 180;
};

struct Book {
  uint64_t id = 0;
  std::vector<Page> pages;
  size_t current = 0;
  Placement place;
  bool open = true;
};

// Tamaño del calendario (DIPs): mínimo = el de siempre; máximo = hasta donde la cuadrícula sigue viéndose bien.
inline constexpr int kCalW = 290, kCalH = 266, kCalMaxW = 460, kCalMaxH = 446;

struct CalendarSettings {
  bool visible = false;
  uint32_t color = 0x85B7EB;
  Placement place{L"", 0, 0, kCalW, kCalH};
  bool placed = false;  // false: aún no se ha colocado nunca
};

inline constexpr uint32_t kClockGray = 0xB4B2A9;
// Colores de los widgets (dos filas de 8): la paleta de las notas, gris, blanco, casi negro y ocho tonos más vivos.
inline constexpr std::array<uint32_t, 16> kWidgetColors = {
    0xFAC775, 0xED93B1, 0x5DCAA5, 0x85B7EB, 0xAFA9EC, 0xF0997B, kClockGray, 0xFFFFFF,
    0x2C2C2A, 0xE24B4A, 0xEF9F27, 0x97C459, 0x1D9E75, 0x378ADD, 0x7F77DD, 0xD4537E};
inline bool isWidgetColor(uint32_t c) {
  for (uint32_t w : kWidgetColors)
    if (w == c) return true;
  return false;
}

// Reloj de escritorio. place.w es el ancho en DIPs (el alto sale del estilo); style es un ClockStyle (0..5).
struct ClockSettings {
  bool visible = false;
  int style = 2;  // analógico clásico
  bool h24 = true;
  bool seconds = false;
  bool date = true;  // solo en los digitales
  uint32_t color = 0x85B7EB;
  int transparency = 0;  // 0..100 %
  Placement place{L"", 0, 0, 130, 130};
  bool placed = false;
  std::wstring font = L"Segoe UI Light";  // digitales y números (ver kFontChoices)
  bool background = true;  // false: solo dígitos, fecha, marcas y agujas (con sombra)
};

// Widget de fecha: solo texto sobre el escritorio. style es un DateStyle (0..2); place.w es el ancho en DIPs.
struct DateSettings {
  bool visible = false;
  int style = 0;
  bool time = true;
  std::wstring font = L"Bahnschrift Light";
  uint32_t color = 0xFFFFFF;  // blanco o la paleta de las notas
  Placement place{L"", 0, 0, 520, 0};
  bool placed = false;
};

// Monitor del sistema. style es un MonitorStyle (0..3); interval en segundos (1, 2 o 5).
struct MonitorSettings {
  bool visible = false;
  int style = 0;
  int interval = 5;  // 5 s: el dibujo se suelta entre medida y medida (~4 MB)
  bool volume = false;  // carga el audio de Windows: apagado de entrada
  bool processes = false;  // los 3 procesos que más CPU y memoria gastan: apagado de entrada (cuesta medirlos)
  uint32_t color = 0x85B7EB;
  int transparency = 0;   // solo del fondo: textos y gráficas siempre opacos
  bool background = true; // sin fondo: solo textos y gráficas, con sombra
  std::wstring drives = L"C";  // unidades de las que se muestra el espacio libre (letras, en orden)
  Placement place{L"", 0, 0, 260, 0};
  bool placed = false;
};

// Próximo evento (color del calendario). count: 1 o 3.
struct NextEventSettings {
  bool visible = false;
  int count = 1;
  uint32_t color = 0x85B7EB;  // si no está guardado, el del calendario
  Placement place{L"", 0, 0, 230, 0};
  bool placed = false;
};

struct Settings {
  int tintPercent = 45;
  int transparencyPercent = 0;
  bool autostart = false;
  bool snapAlign = true;  // "Alinear al arrastrar": bordes de notas y calendario
  CalendarSettings calendar;
  ClockSettings clock;
  DateSettings date;
  MonitorSettings monitor;
  NextEventSettings nextEvent;
  std::vector<std::wstring> customFonts;  // familias añadidas desde un archivo (además de kFontChoices)
};

struct AppState {
  std::vector<Book> books;
  Settings settings;
  uint64_t nextId = 1;
};

inline constexpr uint32_t kPalette[6] = {0xFAC775, 0xED93B1, 0x5DCAA5, 0x85B7EB, 0xAFA9EC, 0xF0997B};
// Mismo tono, oscurecido: se lee sobre blanco con cualquier color de la paleta (contraste WCAG AA).
uint32_t darkShade(uint32_t rgb);
// Barrita de los días con eventos: amarilla, que destaca sobre el cristal; blanca en calendarios amarillo o coral.
uint32_t eventMarkColor(uint32_t calendarColor);
inline constexpr int kMinW = 150, kMinH = 110, kNewW = 200, kNewH = 180;

Book* findBook(AppState&, uint64_t id);
size_t totalNotes(const AppState&);  // todas las hojas de todas las libretas, abiertas o cerradas
// 1 página de texto, título "Nueva nota", color kPalette[(nextId-1) % 6].
uint64_t createBook(AppState&, Placement);
void convertToTodo(Page&);
void convertToText(Page&);
bool pageHasContent(const Page&);
// Añade las páginas de source al final de target y muestra la primera añadida; borra source. No-op si son la misma.
void mergeInto(AppState&, uint64_t targetId, uint64_t sourceId);
// Saca una página a una libreta nueva; devuelve su id.
uint64_t detachPage(AppState&, uint64_t bookId, size_t pageIndex, Placement place);
// Borra la página visible; true si con ello desaparece la libreta entera.
bool deleteCurrentPage(AppState&, uint64_t bookId);
void clampSize(Placement&);
void clampCalendarSize(Placement&);  // w/h dentro de [kCalW, kCalMaxW] x [kCalH, kCalMaxH]

size_t insertItemAfter(Page&, size_t index, std::wstring text = L"");  // devuelve el índice nuevo
void removeItem(Page&, size_t index);
void toggleItem(Page&, size_t index);
size_t addItem(Page&, std::wstring text);  // ignora texto vacío; devuelve el índice o SIZE_MAX
