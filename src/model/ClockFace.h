#pragma once
// Reloj de escritorio: lo que no depende de ventanas (textos de la hora, agujas, próximo tic y tamaños por estilo).
#include <string>

#include "model/Dates.h"

enum class ClockStyle : int {
  DigitalLarge = 0,   // hora grande y fecha opcional
  DigitalCompact,     // una línea y fecha opcional
  AnalogClassic,      // 60 marcas
  AnalogMinimal,      // 4 marcas
  AnalogNumbers,      // 12 números
  AnalogDigital,      // marcas de las horas y la hora digital dentro
};
inline constexpr int kClockStyles = 6;
inline bool isAnalog(ClockStyle s) { return static_cast<int>(s) >= static_cast<int>(ClockStyle::AnalogClassic); }

struct ClockText {
  std::wstring hm;      // "08:05" (24 h) o "8:05" (12 h)
  std::wstring sec;     // ":07" con segundos; vacío sin ellos
  std::wstring suffix;  // " a. m." / " p. m." en 12 h; vacío en 24 h
};
ClockText clockText(int hour, int minute, int second, bool h24, bool seconds);
std::wstring clockDate(const Date&);  // "sábado, 5 dic"

struct HandAngles {
  float hour, minute, second;  // grados desde las 12, en el sentido de las agujas
};
HandAngles handAngles(int hour, int minute, int second);

// Milisegundos hasta el comienzo del siguiente segundo (o minuto), más un pequeño margen para no quedarse corto.
inline constexpr int kTickSlackMs = 15;
int msToNextTick(int second, int millisecond, bool seconds);

// Tamaño en DIPs. Se guarda el ancho; el alto sale del estilo (los analógicos son redondos).
inline constexpr float kClockMinAnalog = 80.f, kClockMinLarge = 130.f, kClockMinCompact = 110.f, kClockMaxW = 480.f;
float defaultClockWidth(ClockStyle);
float clampClockWidth(ClockStyle, float width);
float clockHeight(ClockStyle, float width, bool date);
