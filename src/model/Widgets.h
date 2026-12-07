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
// Alto según cuántas unidades se muestran (el diseño base trae una: C:).
float monitorHeight(MonitorStyle, float width, size_t drives = 1);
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
