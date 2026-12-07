#include "model/Widgets.h"

#include <algorithm>
#include <cmath>
#include <cwchar>

#include "model/ClockFace.h"

namespace {

constexpr const wchar_t* kWeekdays[7] = {L"LUNES", L"MARTES", L"MIÉRCOLES", L"JUEVES", L"VIERNES", L"SÁBADO", L"DOMINGO"};
constexpr const wchar_t* kMonths[12] = {L"ENERO", L"FEBRERO", L"MARZO", L"ABRIL", L"MAYO", L"JUNIO",
                                        L"JULIO", L"AGOSTO", L"SEPTIEMBRE", L"OCTUBRE", L"NOVIEMBRE", L"DICIEMBRE"};

// Un decimal con coma; sin decimales desde 100.
std::wstring oneDecimal(double v) {
  wchar_t b[32];
  if (v >= 100) swprintf_s(b, L"%.0f", v);
  else swprintf_s(b, L"%.1f", v);
  std::wstring s = b;
  std::replace(s.begin(), s.end(), L'.', L',');
  return s;
}

}  // namespace

float clampWidgetWidth(float width, float lo, float hi) { return std::clamp(width, lo, hi); }

DateTexts dateTexts(const Date& d, int hour, int minute, bool h24) {
  DateTexts t;
  t.weekday = kWeekdays[weekdayMon0(d)];
  const std::wstring month = kMonths[(d.m - 1) % 12];
  t.date = std::to_wstring(d.d) + L" " + month + L", " + std::to_wstring(d.y) + L".";
  t.month = month + L" " + std::to_wstring(d.y);
  const ClockText c = clockText(hour, minute, 0, h24, false);
  t.time = c.hm + c.suffix;
  return t;
}

float dateHeight(DateStyle s, float width, bool time) {
  switch (s) {
    case DateStyle::Spaced: return width * (time ? 0.30f : 0.23f);
    case DateStyle::BigDay: return width * 0.36f;
    case DateStyle::Line: return width * 0.09f;
  }
  return width * 0.3f;
}

int busyPercent(uint64_t idleDelta, uint64_t totalDelta) {
  if (totalDelta == 0 || idleDelta >= totalDelta) return 0;
  return static_cast<int>(((totalDelta - idleDelta) * 100 + totalDelta / 2) / totalDelta);  // redondeado
}

std::wstring formatGb(uint64_t bytes) { return oneDecimal(bytes / 1073741824.0) + L" GB"; }

std::wstring formatRate(uint64_t bitsPerSec) {
  if (bitsPerSec == 0) return L"0 Kb/s";
  if (bitsPerSec < 1'000'000) return oneDecimal(bitsPerSec / 1000.0) + L" Kb/s";
  return oneDecimal(bitsPerSec / 1'000'000.0) + L" Mb/s";
}

void History::push(float v) {
  v_[(head_ + n_) % kHistory] = v;
  if (n_ < kHistory) ++n_;
  else head_ = (head_ + 1) % kHistory;
}

float History::at(size_t i) const { return v_[(head_ + i) % kHistory]; }

std::wstring normalizeDrives(const std::wstring& letters) {
  std::wstring out;
  for (wchar_t c = L'A'; c <= L'Z'; ++c)
    if (letters.find(c) != std::wstring::npos || letters.find(static_cast<wchar_t>(c - L'A' + L'a')) != std::wstring::npos)
      out += c;
  return out;
}

float monitorHeight(MonitorStyle s, float width, size_t drives) {
  const float extra = static_cast<float>(drives) - 1.f;  // puede ser -1: ninguna unidad
  switch (s) {
    case MonitorStyle::Full: return width * (0.63f + extra * 40.f / 260.f);  // sin el volumen (se suma aparte)
    case MonitorStyle::Bars: return width * (0.56f + extra * 28.f / 230.f);
    case MonitorStyle::Rings: return width * 0.42f;
    case MonitorStyle::Line: return width * 0.075f;
  }
  return width;
}

std::vector<const Event*> nextEvents(const EventStore& s, const Date& today, int minuteNow, size_t count) {
  std::vector<const Event*> out;
  for (const auto& e : s.events) {
    if (e.cancelled || lastDay(e) < today) continue;  // los de varios días siguen mientras duran
    if (e.date == today && e.time >= 0 && e.time <= minuteNow) continue;  // ya empezó
    out.push_back(&e);
  }
  std::sort(out.begin(), out.end(), [](const Event* a, const Event* b) {
    if (a->date != b->date) return a->date < b->date;
    if (a->time != b->time) return a->time < b->time;  // sin hora (-1) delante
    return a->id < b->id;
  });
  if (out.size() > count) out.resize(count);
  return out;
}

std::wstring eventWhen(const Event& e, const Date& today) {
  static const wchar_t* kDays[7] = {L"lun", L"mar", L"mié", L"jue", L"vie", L"sáb", L"dom"};
  static const wchar_t* kShortMonths[12] = {L"ene", L"feb", L"mar", L"abr", L"may", L"jun",
                                            L"jul", L"ago", L"sep", L"oct", L"nov", L"dic"};
  auto day = [&](const Date& d) { return std::wstring(kDays[weekdayMon0(d)]) + L" " + std::to_wstring(d.d); };
  auto month = [&](const Date& d) { return std::wstring(kShortMonths[(d.m - 1) % 12]); };
  if (isMultiDay(e)) {  // "mar 8 – sáb 12 dic" o, si cambia de mes, "mar 29 dic – sáb 2 ene"
    const Date end = lastDay(e);
    std::wstring t = day(e.date) + (end.m != e.date.m ? L" " + month(e.date) : L"") + L" – " + day(end) + L" " +
                     month(end);
    return t + L" · " + (e.date <= today ? L"en curso" : relativeDay(e.date, today));
  }
  std::wstring t = day(e.date) + L" " + month(e.date);
  if (e.time >= 0) t += L" · " + formatHm(e.time);
  return t + L" · " + relativeDay(e.date, today);
}

std::wstring relativeDay(const Date& day, const Date& today) {
  const int n = daysBetween(today, day);
  if (n <= 0) return L"hoy";
  if (n == 1) return L"mañana";
  return L"en " + std::to_wstring(n) + L" días";
}

int minutesToNextChange(const EventStore& s, const Date& today, int minuteNow) {
  int next = 24 * 60;  // medianoche
  for (const auto& e : s.events)
    if (!e.cancelled && e.date == today && e.time > minuteNow) next = std::min(next, e.time);
  return next - minuteNow;
}

float pulseLevel(uint64_t msSinceStart) {
  const int t = static_cast<int>(msSinceStart % kPulseCycleMs);
  if (t >= kPulseOnMs) return 0.f;
  const float s = std::sin(3.14159265f * static_cast<float>(t) / kPulseOnMs);  // sube y baja, sin saltos
  return s * s;
}

int msToNextPulseFrame(uint64_t msSinceStart) {
  const int t = static_cast<int>(msSinceStart % kPulseCycleMs);
  if (t < kPulseOnMs) return std::min(kPulseFrameMs, kPulseOnMs - t);  // el último fotograma deja el brillo a 0
  return kPulseCycleMs - t;
}

const std::vector<FontChoice> kFontChoices = {
    {L"Segoe UI", L"Segoe UI", 400, false},
    {L"Segoe UI Light", L"Segoe UI", 300, false},
    {L"Segoe UI Semibold", L"Segoe UI", 600, false},
    {L"Bahnschrift", L"Bahnschrift", 400, false},
    {L"Bahnschrift Light", L"Bahnschrift", 300, false},
    {L"Bahnschrift Condensed", L"Bahnschrift", 300, true},
    {L"Consolas", L"Consolas", 400, false},
    {L"Georgia", L"Georgia", 400, false},
    {L"Segoe Print", L"Segoe Print", 400, false},
    {L"Segoe Script", L"Segoe Script", 400, false},
    // La de los temas de Rainmeter: gratis solo para uso personal y solo desde la web del autor (no se descarga sola)
    {L"Anurati", L"Anurati", 400, false, nullptr, L"https://troisieme-type.com/anurati-pro"},
    // Catálogo: fuentes libres de Google Fonts que DeskBoard descarga e instala al elegirlas
#define GF L"https://raw.githubusercontent.com/google/fonts/main/ofl/"
    {L"Montserrat", L"Montserrat", 300, false, GF L"montserrat/Montserrat%5Bwght%5D.ttf"},
    {L"Quicksand", L"Quicksand", 400, false, GF L"quicksand/Quicksand%5Bwght%5D.ttf"},
    {L"Poppins", L"Poppins", 300, false, GF L"poppins/Poppins-Light.ttf"},
    {L"Raleway", L"Raleway", 300, false, GF L"raleway/Raleway%5Bwght%5D.ttf"},
    {L"Orbitron", L"Orbitron", 400, false, GF L"orbitron/Orbitron%5Bwght%5D.ttf"},
    {L"Audiowide", L"Audiowide", 400, false, GF L"audiowide/Audiowide-Regular.ttf"},
    {L"Michroma", L"Michroma", 400, false, GF L"michroma/Michroma-Regular.ttf"},
    {L"Exo 2", L"Exo 2", 300, false, GF L"exo2/Exo2%5Bwght%5D.ttf"},
    {L"Oswald", L"Oswald", 300, false, GF L"oswald/Oswald%5Bwght%5D.ttf"},
    {L"Comfortaa", L"Comfortaa", 300, false, GF L"comfortaa/Comfortaa%5Bwght%5D.ttf"},
    {L"Inter", L"Inter", 300, false, GF L"inter/Inter%5Bopsz,wght%5D.ttf"},
    {L"Roboto", L"Roboto", 300, false, GF L"roboto/Roboto%5Bwdth,wght%5D.ttf"},
    {L"Major Mono Display", L"Major Mono Display", 400, false, GF L"majormonodisplay/MajorMonoDisplay-Regular.ttf"},
    {L"Tektur", L"Tektur", 400, false, GF L"tektur/Tektur%5Bwdth,wght%5D.ttf"},
    {L"Lexend", L"Lexend", 300, false, GF L"lexend/Lexend%5Bwght%5D.ttf"},
#undef GF
};

int fontIndex(std::wstring_view label) {
  for (size_t i = 0; i < kFontChoices.size(); ++i)
    if (label == kFontChoices[i].label) return static_cast<int>(i);
  return -1;
}
