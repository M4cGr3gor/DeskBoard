#pragma once
// Widgets de escritorio (fecha, monitor del sistema, próximo evento): lo que no depende de ventanas.
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "model/Dates.h"
#include "model/Events.h"

float clampWidgetWidth(float width, float lo, float hi);

// ---- Fecha ----
enum class DateStyle : int { Spaced = 0, BigDay, Line };  // A: espaciado, B: día grande, C: una línea
inline constexpr int kDateStyles = 3;
struct DateTexts {
  std::wstring weekday;  // "SÁBADO"
  std::wstring date;     // "5 DICIEMBRE, 2026."
  std::wstring month;    // "DICIEMBRE 2026"
  std::wstring time;     // "22:23" o "10:23 p. m."
};
DateTexts dateTexts(const Date&, int hour, int minute, bool h24);
float dateHeight(DateStyle, float width, bool time);

// ---- Monitor del sistema ----
enum class MonitorStyle : int { Full = 0, Bars, Rings, Line };  // A: completo, B: barras, C: anillos, D: una línea
inline constexpr int kMonitorStyles = 4;
// Porcentaje ocupado (0..100) a partir de lo que avanzó el tiempo inactivo y el total en el intervalo.
int busyPercent(uint64_t idleDelta, uint64_t totalDelta);
std::wstring formatGb(uint64_t bytes);         // "38,8 GB" (GiB, como el Explorador)
std::wstring formatRate(uint64_t bitsPerSec);  // "0,6 Kb/s", "1,5 Mb/s", "120 Mb/s"
inline constexpr int kHistory = 40;            // puntos de cada gráfica
class History {
 public:
  void push(float v);
  size_t size() const { return n_; }
  float at(size_t i) const;  // 0 = el más viejo
  float last() const { return n_ ? at(n_ - 1) : 0.f; }
  void clear() { n_ = head_ = 0; }

 private:
  std::array<float, kHistory> v_{};
  size_t head_ = 0, n_ = 0;
};
// Alto según cuántas unidades se muestran (el diseño base trae una: C:) y si se ven los procesos.
float monitorHeight(MonitorStyle, float width, size_t drives = 1, bool processes = false);
// Lo que añaden las listas de procesos (0 en la variante de una línea), en DIPs.
float monitorProcessesHeight(MonitorStyle, float width);

// Procesos que más CPU y memoria gastan. Una medida de Windows (pid, cuándo se creó, tiempo de CPU acumulado en
// unidades de 100 ns y memoria privada en uso, la columna «Memoria» del Administrador de tareas).
struct ProcessSnapshot {
  uint32_t pid = 0;
  uint64_t created = 0;
  uint64_t cpuTime = 0;
  uint64_t mem = 0;
  std::wstring_view name;  // "chrome.exe"; apunta a la respuesta de Windows, que vive mientras se calcula
};
struct ProcessTime {  // lo que se guarda de una medida para la siguiente
  uint32_t pid = 0;
  uint64_t created = 0;
  uint64_t cpuTime = 0;
};
struct ProcessUsage {
  std::wstring name;   // sin ".exe"
  int cpuTenths = -1;  // décimas de % del equipo entero (0..1000); -1: aún sin medida anterior
  uint64_t mem = 0;    // bytes
  std::wstring fullName;  // "chrome.exe" (para el popup)
  int count = 1;          // procesos con ese nombre que se han sumado
  uint32_t pid = 0;       // uno de ellos (para leer su ruta y descripción en el popup)
};
struct TopProcesses {
  std::vector<ProcessUsage> cpu, mem;  // de más a menos; vacías si aún no hay datos
};
// Agrupa por nombre (sin mayúsculas ni ".exe") y saca los `n` que más gastan. prev: la medida anterior ordenada por
// pid (vacía si no la hay); totalDelta: tiempo de CPU de todo el equipo entre las dos medidas (todos los núcleos).
// Sin medida anterior no hay lista de CPU. Fuera: el proceso inactivo (pid 0) y los internos de Windows.
TopProcesses topProcesses(const std::vector<ProcessTime>& prev, const std::vector<ProcessSnapshot>& cur,
                          uint64_t totalDelta, size_t n);
std::vector<ProcessTime> processTimes(const std::vector<ProcessSnapshot>&);  // ordenados por pid
std::wstring formatCpuTenths(int tenths);                  // "30 %", "2,4 %", "<0,1 %"; "—" si es -1
std::wstring formatMemory(uint64_t bytes);                 // "820 MB", "1,2 GB"
std::wstring memoryPercent(uint64_t bytes, uint64_t total);  // "8 %", "<1 %"; "" sin total
// Letras de unidad válidas (A-Z), en mayúsculas, sin repetir y en orden.
std::wstring normalizeDrives(const std::wstring& letters);

// ---- Próximo evento ----
// Los `count` siguientes eventos activos: de hoy los que no tienen hora o aún no han empezado, y los de días futuros.
std::vector<const Event*> nextEvents(const EventStore&, const Date& today, int minuteNow, size_t count);
std::wstring relativeDay(const Date& day, const Date& today);  // "hoy", "mañana", "en 4 días"
// Línea de cuándo del próximo evento: "mié 9 dic · 08:00 · hoy" o "mar 8 – sáb 12 dic · en curso".
std::wstring eventWhen(const Event&, const Date& today);
// Minutos hasta que la lista cambie sola: el inicio del siguiente evento de hoy o la medianoche.
int minutesToNextChange(const EventStore&, const Date& today, int minuteNow);

// Pulso del aviso de un evento de hoy: un ciclo de kPulseCycleMs con un destello suave de kPulseOnMs al principio y
// el resto quieto (sin repintar). pulseLevel: brillo de 0 a 1 en ese momento del ciclo.
inline constexpr int kPulseCycleMs = 3000, kPulseOnMs = 1400, kPulseFrameMs = 66;  // ~15 fotogramas/s
float pulseLevel(uint64_t msSinceStart);
// Cuánto esperar hasta el siguiente fotograma: kPulseFrameMs durante el destello; si no, hasta el próximo destello.
int msToNextPulseFrame(uint64_t msSinceStart);

// ---- Fuentes del texto (reloj y fecha) ----
struct FontChoice {
  const wchar_t* label;   // lo que se guarda y se ve
  const wchar_t* family;  // familia de DirectWrite
  int weight;             // 100..900
  bool condensed;
  const wchar_t* url = nullptr;   // catálogo: se descarga (Google Fonts, licencia libre) e instala al elegirla
  const wchar_t* page = nullptr;  // solo se puede bajar desde la web de su autor (licencia de uso personal)
};
// Fuentes que trae Windows, y algunas populares en Rainmeter que solo salen si están instaladas.
extern const std::vector<FontChoice> kFontChoices;
int fontIndex(std::wstring_view label);  // -1 si no está en la lista
