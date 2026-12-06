#include "model/ClockFace.h"

#include <algorithm>
#include <cwchar>

namespace {

constexpr const wchar_t* kWeekdays[7] = {L"lunes", L"martes", L"miércoles", L"jueves", L"viernes", L"sábado", L"domingo"};
constexpr const wchar_t* kMonths[12] = {L"ene", L"feb", L"mar", L"abr", L"may", L"jun",
                                        L"jul", L"ago", L"sep", L"oct", L"nov", L"dic"};

std::wstring two(int v) {
  wchar_t b[8];
  swprintf_s(b, L"%02d", v);
  return b;
}

}  // namespace

ClockText clockText(int hour, int minute, int second, bool h24, bool seconds) {
  ClockText t;
  if (h24) {
    t.hm = two(hour) + L":" + two(minute);
  } else {
    const int h = hour % 12 == 0 ? 12 : hour % 12;
    t.hm = std::to_wstring(h) + L":" + two(minute);
    t.suffix = hour < 12 ? L" a. m." : L" p. m.";
  }
  if (seconds) t.sec = L":" + two(second);
  return t;
}

std::wstring clockDate(const Date& d) {
  return std::wstring(kWeekdays[weekdayMon0(d)]) + L", " + std::to_wstring(d.d) + L" " + kMonths[(d.m - 1) % 12];
}

HandAngles handAngles(int hour, int minute, int second) {
  return {((hour % 12) + minute / 60.f) * 30.f, (minute + second / 60.f) * 6.f, second * 6.f};
}

int msToNextTick(int second, int millisecond, bool seconds) {
  const int toNextSecond = 1000 - millisecond;
  return (seconds ? toNextSecond : (59 - second) * 1000 + toNextSecond) + kTickSlackMs;
}

float defaultClockWidth(ClockStyle s) {
  if (s == ClockStyle::DigitalLarge) return 190.f;
  if (s == ClockStyle::DigitalCompact) return 170.f;
  return 130.f;
}

float clampClockWidth(ClockStyle s, float width) {
  const float lo = s == ClockStyle::DigitalLarge     ? kClockMinLarge
                   : s == ClockStyle::DigitalCompact ? kClockMinCompact
                                                     : kClockMinAnalog;
  return std::clamp(width, lo, kClockMaxW);
}

float clockHeight(ClockStyle s, float width, bool date) {
  if (isAnalog(s)) return width;
  if (s == ClockStyle::DigitalLarge) return width * 110.f / 190.f;
  return width * (date ? 64.f : 52.f) / 170.f;
}
