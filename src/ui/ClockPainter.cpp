#include "ui/ClockPainter.h"

#include <algorithm>
#include <cmath>
#include <string>

#include "ui/Fonts.h"
#include "ui/Renderer.h"

namespace {

constexpr float kPi = 3.14159265f;

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }
const D2D1_COLOR_F kSecondHand = D2D1::ColorF(1.f, 0.878f, 0.541f, 1.f);  // segundero ámbar (#FFE08A)

// El texto se lee aunque el fondo sea muy transparente.
float textAlpha(float alpha) { return std::max(alpha, 0.6f); }

// Una línea "08:05:07 p. m." centrada con la fuente elegida: la hora en `big` y los segundos y a. m./p. m. en `sub`.
Microsoft::WRL::ComPtr<IDWriteTextLayout> timeLayout(Renderer& r, const ClockText& t, float big, float sub,
                                                     float width, const std::wstring& font) {
  const std::wstring text = t.hm + t.sec + t.suffix;
  auto l = r.makeLayout(text, TextStyle::Body, width, big * 2);
  if (!l) return l;
  const UINT32 hm = static_cast<UINT32>(t.hm.size()), rest = static_cast<UINT32>(text.size() - t.hm.size());
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  applyFont(l.Get(), font, {0, static_cast<UINT32>(text.size())});
  l->SetFontSize(big, {0, hm});
  if (rest) l->SetFontSize(sub, {hm, rest});
  return l;
}

// Cuánto hay que reducir el texto para que quepa en `maxWidth` (1 si ya cabe). Las fuentes anchas (Michroma,
// Orbitron…) ocupan mucho más que Segoe UI con el mismo tamaño.
float shrinkToFit(IDWriteTextLayout* l, float maxWidth) {
  DWRITE_TEXT_METRICS m{};
  if (!l || FAILED(l->GetMetrics(&m)) || m.widthIncludingTrailingWhitespace <= maxWidth || maxWidth <= 0) return 1.f;
  return maxWidth / m.widthIncludingTrailingWhitespace;
}

// Texto de una línea centrado en `box` con la fuente elegida (más pequeño si no cabe a lo ancho).
void drawCentered(Renderer& r, const std::wstring& text, const RectF& box, float size, const std::wstring& font,
                  D2D1_COLOR_F col) {
  auto l = r.makeLayout(text, TextStyle::Body, box.width(), box.height());
  if (!l) return;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  applyFont(l.Get(), font, all);
  l->SetFontSize(size, all);
  if (const float f = shrinkToFit(l.Get(), box.width()); f < 1.f) l->SetFontSize(size * f, all);
  r.drawLayout(l.Get(), box.l, box.t, col);
}

float layoutHeight(IDWriteTextLayout* l) {
  DWRITE_TEXT_METRICS m{};
  if (l) l->GetMetrics(&m);
  return m.height;
}

void drawDigital(Renderer& r, const ClockLook& k, const RectF& a, const SYSTEMTIME& now) {
  const float w = a.width(), h = a.height();
  const float radius = std::clamp(h * 0.1f, 4.f, 12.f);
  if (k.background) {
    r.fillRounded(a, radius, rgbColor(k.face, std::max(k.alpha, 0.01f)));  // al 100 % se sigue pudiendo agarrar
    r.strokeRounded(a, radius, white(0.45f * k.alpha), 1.f);
  } else {
    r.fillRect(a, D2D1::ColorF(0, 0, 0, 0.01f));  // casi invisible: deja agarrar el reloj entre los dígitos
  }
  const bool large = k.style == ClockStyle::DigitalLarge;
  const ClockText t = clockText(now.wHour, now.wMinute, now.wSecond, k.h24, k.seconds);
  const float big = large ? h * 0.40f : h * (k.date ? 0.36f : 0.46f);
  auto line = timeLayout(r, t, big, big * 0.42f, w, k.font);
  const float margin = std::max(h * 0.12f, 4.f);  // a cada lado, para no tocar el borde
  if (const float f = shrinkToFit(line.Get(), w - 2 * margin); f < 1.f)
    line = timeLayout(r, t, big * f, big * 0.42f * f, w, k.font);
  Microsoft::WRL::ComPtr<IDWriteTextLayout> date;
  if (k.date) {
    date = r.makeLayout(clockDate({now.wYear, now.wMonth, now.wDay}), TextStyle::Small, w, h);
    if (date) {
      date->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
      date->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
      const float size = large ? h * 0.12f : h * 0.17f;
      date->SetFontSize(size, {0, 100});
      if (const float f = shrinkToFit(date.Get(), w - 8); f < 1.f) date->SetFontSize(size * f, {0, 100});
    }
  }
  const float lineH = layoutHeight(line.Get()), gap = large ? h * 0.04f : 0.f, dateH = layoutHeight(date.Get());
  const float top = a.t + (h - lineH - (date ? gap + dateH : 0.f)) / 2;
  const float ta = k.background ? textAlpha(k.alpha) : 1.f;
  if (!k.background) {  // sin fondo: sombra suave para leerse sobre cualquier fondo de pantalla
    const float d = std::max(1.f, h * 0.015f);
    r.drawLayout(line.Get(), a.l + d, top + d, D2D1::ColorF(0, 0, 0, 0.45f));
    if (date) r.drawLayout(date.Get(), a.l + d, top + lineH + gap + d, D2D1::ColorF(0, 0, 0, 0.45f));
  }
  r.drawLayout(line.Get(), a.l, top, white(ta));
  if (date) r.drawLayout(date.Get(), a.l, top + lineH + gap, white(0.85f * ta));
}

// Marcas, números y agujas. Sin fondo se pintan dos veces: una sombra desplazada y encima el blanco.
void drawAnalogMarks(Renderer& r, const ClockLook& k, const RectF& a, const SYSTEMTIME& now, float off, bool shadow);

void drawAnalog(Renderer& r, const ClockLook& k, const RectF& a, const SYSTEMTIME& now) {
  const float cx = (a.l + a.r) / 2, cy = (a.t + a.b) / 2;
  const float R = std::min(a.width(), a.height()) / 2 - 1;
  if (k.background) {
    r.fillEllipse(cx, cy, R, rgbColor(k.face, std::max(k.alpha, 0.01f)));
    r.strokeEllipse(cx, cy, R - 0.5f, 1.f, white(0.45f * k.alpha));
  } else {
    r.fillEllipse(cx, cy, R, D2D1::ColorF(0, 0, 0, 0.01f));  // casi invisible: deja agarrar el reloj
    drawAnalogMarks(r, k, a, now, std::max(1.f, R * 0.02f), true);
  }
  drawAnalogMarks(r, k, a, now, 0.f, false);
}

void drawAnalogMarks(Renderer& r, const ClockLook& k, const RectF& a, const SYSTEMTIME& now, float off, bool shadow) {
  const float cx = (a.l + a.r) / 2 + off, cy = (a.t + a.b) / 2 + off;
  const float R = std::min(a.width(), a.height()) / 2 - 1, u = R / 50.f;  // u: unidad del boceto (radio 50)
  const float ta = k.background ? textAlpha(k.alpha) : 1.f;
  // En la pasada de sombra todo es negro translúcido.
  auto white = [shadow](float al) { return shadow ? D2D1::ColorF(0, 0, 0, 0.4f) : D2D1::ColorF(1, 1, 1, al); };
  auto at = [&](float deg, float dist) {
    const float rad = deg * kPi / 180.f;
    return D2D1_POINT_2F{cx + std::sin(rad) * dist * u, cy - std::cos(rad) * dist * u};
  };
  auto tick = [&](float deg, float from, float to, float width, float alpha) {
    const auto p0 = at(deg, from), p1 = at(deg, to);
    r.drawLine(p0.x, p0.y, p1.x, p1.y, width * u, white(alpha * ta));
  };
  switch (k.style) {
    case ClockStyle::AnalogClassic:
      for (int i = 0; i < 60; ++i) {
        if (i % 5) tick(i * 6.f, 42, 45, 0.8f, 0.55f);
        else tick(i * 6.f, 37, 45, 2.f, 0.95f);
      }
      break;
    case ClockStyle::AnalogMinimal:
      for (int i = 0; i < 4; ++i) tick(i * 90.f, 36, 44, 2.5f, 1.f);
      break;
    case ClockStyle::AnalogNumbers:
      for (int i = 1; i <= 12; ++i) {
        const auto p = at(i * 30.f, 36);
        drawCentered(r, std::to_wstring(i), {p.x - 12 * u, p.y - 9 * u, p.x + 12 * u, p.y + 9 * u}, 11 * u, k.font,
                     white(ta));
      }
      break;
    case ClockStyle::AnalogDigital: {
      for (int i = 0; i < 12; ++i) tick(i * 30.f, 38, 45, 1.6f, 1.f);
      const ClockText t = clockText(now.wHour, now.wMinute, now.wSecond, k.h24, k.seconds);
      drawCentered(r, t.hm + t.sec + t.suffix, {cx - 40 * u, cy + 14 * u, cx + 40 * u, cy + 30 * u}, 10 * u, k.font,
                   white(0.9f * ta));
      break;
    }
    default:
      break;
  }
  const HandAngles h = handAngles(now.wHour, now.wMinute, now.wSecond);
  const bool thin = k.style == ClockStyle::AnalogMinimal;
  auto hand = [&](float deg, float len, float width, D2D1_COLOR_F col) {
    const auto p = at(deg, len);
    r.drawLine(cx, cy, p.x, p.y, std::max(1.f, width * u), col);
  };
  hand(h.hour, 23, thin ? 2.5f : 3.5f, white(ta));
  hand(h.minute, 34, thin ? 1.6f : 2.2f, white(ta));
  if (k.seconds) hand(h.second, 38, 1.f, shadow ? static_cast<D2D1_COLOR_F>(white(1)) : kSecondHand);
  r.fillEllipse(cx, cy, 2.6f * u, white(ta));
}

}  // namespace

void drawClock(Renderer& r, const ClockLook& k, const RectF& area, const SYSTEMTIME& now) {
  if (isAnalog(k.style)) drawAnalog(r, k, area, now);
  else drawDigital(r, k, area, now);
}
