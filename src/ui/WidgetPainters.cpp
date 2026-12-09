#include "ui/WidgetPainters.h"

#include <dwrite_1.h>

#include <algorithm>
#include <cmath>
#include <vector>

#include "ui/Fonts.h"
#include "ui/Renderer.h"

namespace {

constexpr float kPi = 3.14159265f;
constexpr uint32_t kCpuColor = 0x85B7EB, kMemColor = 0xAFA9EC, kDiskColor = 0x5DCAA5, kNetColor = 0xF0997B, kNetUpColor = 0x4FC3F7;  // subida: azul cielo, bien distinto del naranja de la bajada

D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

// Una línea de texto con la fuente elegida, espaciado entre letras (DIPs) y una sombra suave debajo. Si no cabe a lo
// ancho (un día largo como MIÉRCOLES, una fuente ancha), se reduce hasta caber.
void textLine(Renderer& r, const std::wstring& text, const RectF& box, float size, const std::wstring& font,
              float spacing, DWRITE_TEXT_ALIGNMENT align, D2D1_COLOR_F col, bool shadow) {
  auto l = r.makeLayout(text, TextStyle::Body, box.width(), box.height());
  if (!l) return;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(align);
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  applyFont(l.Get(), font, all);
  l->SetFontSize(size, all);
  Microsoft::WRL::ComPtr<IDWriteTextLayout1> l1;
  if (spacing > 0 && SUCCEEDED(l.As(&l1))) l1->SetCharacterSpacing(spacing / 2, spacing / 2, 0, all);  // repartido
  DWRITE_TEXT_METRICS m{};
  if (SUCCEEDED(l->GetMetrics(&m)) && m.widthIncludingTrailingWhitespace > box.width() && box.width() > 0) {
    const float k = box.width() / m.widthIncludingTrailingWhitespace * 0.98f;
    l->SetFontSize(size * k, all);
    if (l1) l1->SetCharacterSpacing(spacing * k / 2, spacing * k / 2, 0, all);
    size *= k;
  }
  if (shadow) r.drawLayout(l.Get(), box.l + size * 0.04f + 0.6f, box.t + size * 0.04f + 0.6f, D2D1::ColorF(0, 0, 0, 0.45f * col.a));
  r.drawLayout(l.Get(), box.l, box.t, col);
}

// Una línea medida por su tinta (lo que se ve), no por su caja de línea, que deja hueco para acentos y
// descendentes: así se pueden alinear textos de fuentes y tamaños distintos. Coordenadas relativas al origen.
struct InkLine {
  Microsoft::WRL::ComPtr<IDWriteTextLayout> l;
  float size = 0, top = 0, bottom = 0, left = 0, right = 0;
  float height() const { return bottom - top; }
};

// maxW > 0: se reduce hasta caber a lo ancho.
InkLine inkLine(Renderer& r, const std::wstring& text, float size, const std::wstring& font, float spacing,
                float maxW) {
  InkLine o;
  const float boxW = maxW > 0 ? maxW : 10000.f, boxH = size * 3;
  o.l = r.makeLayout(text, TextStyle::Body, boxW, boxH);
  if (!o.l) return o;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  o.l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  applyFont(o.l.Get(), font, all);
  o.l->SetFontSize(size, all);
  Microsoft::WRL::ComPtr<IDWriteTextLayout1> l1;
  if (spacing > 0 && SUCCEEDED(o.l.As(&l1))) l1->SetCharacterSpacing(spacing / 2, spacing / 2, 0, all);
  DWRITE_TEXT_METRICS m{};
  if (maxW > 0 && SUCCEEDED(o.l->GetMetrics(&m)) && m.widthIncludingTrailingWhitespace > maxW) {
    const float k = maxW / m.widthIncludingTrailingWhitespace * 0.98f;
    o.l->SetFontSize(size * k, all);
    if (l1) l1->SetCharacterSpacing(spacing * k / 2, spacing * k / 2, 0, all);
    size *= k;
  }
  o.size = size;
  DWRITE_OVERHANG_METRICS ov{};
  if (FAILED(o.l->GetOverhangMetrics(&ov))) return o;
  o.top = -ov.top;  // positivo: la tinta sale por encima de la caja
  o.bottom = boxH + ov.bottom;
  o.left = -ov.left;
  o.right = boxW + ov.right;
  if (o.bottom <= o.top) {  // texto vacío
    o.top = 0;
    o.bottom = size;
  }
  return o;
}

// Dibuja la línea con su tinta empezando en (x, y).
void drawInk(Renderer& r, const InkLine& t, float x, float y, D2D1_COLOR_F col, bool shadow) {
  if (!t.l) return;
  const float ox = x - t.left, oy = y - t.top, d = t.size * 0.04f + 0.6f;
  if (shadow) r.drawLayout(t.l.Get(), ox + d, oy + d, D2D1::ColorF(0, 0, 0, 0.45f * col.a));
  r.drawLayout(t.l.Get(), ox, oy, col);
}

// Monitor sin fondo: cada texto lleva debajo una sombra suave (se pinta en un solo hilo, el de la interfaz).
bool g_textShadow = false;

void label(Renderer& r, const std::wstring& text, const RectF& box, float size, float alpha,
           DWRITE_TEXT_ALIGNMENT align = DWRITE_TEXT_ALIGNMENT_LEADING) {
  if (g_textShadow) {
    const float d = std::max(1.f, size * 0.08f);
    r.drawText(text, {box.l + d, box.t + d, box.r + d, box.b + d}, TextStyle::Body, D2D1::ColorF(0, 0, 0, 0.5f), align,
               false, size);
  }
  r.drawText(text, box, TextStyle::Body, white(alpha), align, false, size);
}

// Ancho de una línea de texto (fuente de las etiquetas) a ese tamaño.
float textWidth(Renderer& r, const std::wstring& text, float size, bool bold = false) {
  auto l = r.makeLayout(text, TextStyle::Body, 10000.f, size * 3);
  if (!l) return 0.f;
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetFontSize(size, {0, static_cast<UINT32>(text.size())});
  if (bold) l->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, {0, static_cast<UINT32>(text.size())});
  DWRITE_TEXT_METRICS m{};
  return SUCCEEDED(l->GetMetrics(&m)) ? m.widthIncludingTrailingWhitespace : 0.f;
}

// Texto de un color, alineado a la izquierda de `box` y centrado en vertical; bold: negrita de verdad (no semi).
void colorText(Renderer& r, const std::wstring& text, const RectF& box, float size, D2D1_COLOR_F col,
               bool bold = false) {
  auto l = r.makeLayout(text, TextStyle::Body, box.width(), box.height());
  if (!l) return;
  const DWRITE_TEXT_RANGE all{0, static_cast<UINT32>(text.size())};
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  l->SetFontSize(size, all);
  if (bold) l->SetFontWeight(DWRITE_FONT_WEIGHT_BOLD, all);
  if (g_textShadow) {
    const float d = std::max(1.f, size * 0.08f);
    r.drawLayout(l.Get(), box.l + d, box.t + d, D2D1::ColorF(0, 0, 0, 0.5f));
  }
  r.drawLayout(l.Get(), box.l, box.t, col);
}

// Bajada y subida alineadas a la derecha de `box`: "↓ 15,0 Kb/s   ↑ 2,1 Kb/s", cada flecha del color de su línea
// y algo separada de la cifra. Si no caben junto al nombre de la celda (minLeft), se reducen.
constexpr float kArrowScale = 1.4f;  // las flechas, algo mayores que las cifras

void rateValues(Renderer& r, const SystemSample& s, const RectF& box, float minLeft, float size, float u, float ta) {
  const std::wstring down = formatRate(s.netDown), up = formatRate(s.netUp);
  auto widths = [&](float sz, float& wa, float& wd, float& wu) {
    wa = textWidth(r, L"↓", sz * kArrowScale, true);  // flechas en negrita y mayores: se distinguen mejor
    wd = textWidth(r, down, sz);
    wu = textWidth(r, up, sz);
  };
  float wa = 0, wd = 0, wu = 0;
  widths(size, wa, wd, wu);
  const float arrowGap = 1.5f * u, pairGap = 6 * u;
  const float total = 2 * (wa + arrowGap) + wd + wu + pairGap, room = box.r - minLeft;
  if (total > room && room > 0) {
    size *= room / total;
    widths(size, wa, wd, wu);
  }
  float x = box.r - wu;
  colorText(r, up, {x, box.t, box.r + 1, box.b}, size, white(0.85f * ta));
  x -= arrowGap + wa;
  colorText(r, L"↑", {x, box.t - 2 * u, x + wa + 1, box.b + 2 * u}, size * kArrowScale, rgbColor(kNetUpColor, ta), true);
  x -= pairGap + wd;
  colorText(r, down, {x, box.t, x + wd + 1, box.b}, size, white(0.85f * ta));
  x -= arrowGap + wa;
  colorText(r, L"↓", {x, box.t - 2 * u, x + wa + 1, box.b + 2 * u}, size * kArrowScale, rgbColor(kNetColor, ta), true);
}

// Gráfica de línea de un historial (0..maxV) dentro de `box`.
void graph(Renderer& r, const History& h, const RectF& box, float maxV, uint32_t color, float a, bool frame = true) {
  if (frame) r.strokeRounded(box, 2.f, white(0.25f * a), 1.f);
  if (h.size() < 2 || maxV <= 0) return;
  const float step = box.width() / (kHistory - 1), x0 = box.r - step * (h.size() - 1);
  auto y = [&](float v) { return box.b - 1.5f - std::clamp(v / maxV, 0.f, 1.f) * (box.height() - 3); };
  for (size_t i = 1; i < h.size(); ++i)
    r.drawLine(x0 + step * (i - 1), y(h.at(i - 1)), x0 + step * i, y(h.at(i)), 1.2f, rgbColor(color, a));
}

void bar(Renderer& r, const RectF& b, float percent, uint32_t color, float a) {
  r.fillRounded(b, b.height() / 2, white(0.2f * a));
  const float w = b.width() * std::clamp(percent, 0.f, 100.f) / 100.f;
  if (w > 0.5f) r.fillRounded({b.l, b.t, b.l + w, b.b}, b.height() / 2, rgbColor(color, a));
}

// Anillo de progreso con segmentos cortos (sin geometrías: barato y sin memoria extra).
void ring(Renderer& r, float cx, float cy, float rad, float width, float percent, uint32_t color, float a) {
  r.strokeEllipse(cx, cy, rad, width, white(0.18f * a));
  const int segs = 60, n = static_cast<int>(std::lround(segs * std::clamp(percent, 0.f, 100.f) / 100.f));
  for (int i = 0; i < n; ++i) {
    const float a0 = (i * 6.f - 90.f) * kPi / 180.f, a1 = ((i + 1) * 6.f - 90.f) * kPi / 180.f;
    r.drawLine(cx + std::cos(a0) * rad, cy + std::sin(a0) * rad, cx + std::cos(a1) * rad, cy + std::sin(a1) * rad,
               width, rgbColor(color, a));
  }
}

std::wstring pct(int v) { return v < 0 ? L"—" : std::to_wstring(v) + L"%"; }
std::wstring usedGb(const SystemSample& s) {
  std::wstring t = formatGb(s.memUsed) + L"/" + formatGb(s.memTotal);
  const size_t gb = t.find(L" GB/");  // "3,4/7,9 GB"
  if (gb != std::wstring::npos) t.erase(gb, 3);
  return t;
}
float diskUsed(const DriveSpace& d) {
  return d.total ? 100.f * static_cast<float>(d.total - d.free) / static_cast<float>(d.total) : 0.f;
}
std::wstring driveName(const DriveSpace& d) { return std::wstring(1, d.letter) + L":"; }

}  // namespace

void drawDate(Renderer& r, const DateLook& k, const RectF& a, const SYSTEMTIME& now) {
  r.fillRect(a, D2D1::ColorF(0, 0, 0, 0.01f));  // casi invisible: deja agarrar el widget entre las letras
  const DateTexts t = dateTexts({now.wYear, now.wMonth, now.wDay}, now.wHour, now.wMinute, k.h24);
  const D2D1_COLOR_F col = rgbColor(k.color, 1.f);
  const float w = a.width(), h = a.height();
  const auto C = DWRITE_TEXT_ALIGNMENT_CENTER;
  switch (k.style) {
    case DateStyle::Spaced: {
      const float big = h * (k.time ? 0.40f : 0.52f);
      const float wdH = h * (k.time ? 0.52f : 0.64f);
      textLine(r, t.weekday, {a.l, a.t, a.r, a.t + wdH}, big, k.font, big * 0.5f, C, col, true);
      const float ds = h * (k.time ? 0.12f : 0.16f);
      textLine(r, t.date, {a.l, a.t + wdH, a.r, a.t + wdH + ds * 1.6f}, ds, L"Segoe UI Semibold", ds * 0.15f, C, col, true);
      if (k.time)
        textLine(r, L"- " + t.time + L" -", {a.l, a.t + h * 0.76f, a.r, a.t + h * 0.98f}, h * 0.11f, L"Segoe UI",
                 h * 0.03f, C, col, true);
      break;
    }
    case DateStyle::BigDay: {
      // Alineado por la tinta: el número mide lo mismo que el bloque de texto (arriba con el día de la semana,
      // abajo con la última línea) y el conjunto va centrado en vertical, ocupando unas 3/4 partes del alto.
      const float pad = h * 0.03f;
      const std::wstring dayText = std::to_wstring(now.wDay);
      const InkLine probe = inkLine(r, dayText, h, k.font, 0, 0);
      std::vector<InkLine> lines;
      InkLine day;
      float colH = 0, textX = a.l, avail = 0, s = 1;  // s: escala de los textos
      // 0: mide a tamaño base para sacar la escala; 1: con el ancho estimado; 2: con el que queda junto al número.
      for (int pass = 0; pass < 3; ++pass) {
        const float gap = h * 0.09f * s;
        lines.clear();
        lines.push_back(inkLine(r, t.weekday, h * 0.24f * s, k.font, h * 0.06f * s, avail));
        lines.push_back(inkLine(r, t.month, h * 0.15f * s, L"Segoe UI", h * 0.03f * s, avail));
        if (k.time) lines.push_back(inkLine(r, t.time, h * 0.14f * s, L"Segoe UI", 0, avail));
        colH = gap * static_cast<float>(lines.size() - 1);
        for (const InkLine& c : lines) colH += c.height();
        if (pass == 0) {
          s = colH > 0 ? std::clamp(h * 0.74f / colH, 0.5f, 2.f) : 1.f;
          avail = w * 0.6f;
          continue;
        }
        const float size = probe.height() > 0 ? h * colH / probe.height() : h * 0.6f;
        day = inkLine(r, dayText, size, k.font, 0, w * 0.42f);
        textX = a.l + pad + (day.right - day.left) + h * 0.17f;  // separación entre el número y el texto
        avail = std::max(1.f, a.r - textX);
      }
      const float gap = h * 0.09f * s;
      const float blockH = std::max(colH, day.height()), top = a.t + (h - blockH) / 2;
      drawInk(r, day, a.l + pad, top + (blockH - day.height()) / 2, col, true);
      float y = top + (blockH - colH) / 2;
      for (const InkLine& c : lines) {
        drawInk(r, c, textX, y, col, true);
        y += c.height() + gap;
      }
      break;
    }
    case DateStyle::Line: {
      std::wstring text = t.weekday + L" · " + std::to_wstring(now.wDay) + L" " + t.month.substr(0, t.month.find(L' '));
      if (k.time) text += L" · " + t.time;
      textLine(r, text, a, h * 0.62f, k.font, h * 0.15f, C, col, true);
      break;
    }
  }
}

// ---- Procesos ----
// Bloque: una raya, la cabecera ("Más CPU") y tres filas; medidas en unidades del widget.
constexpr float kProcGap = 5, kProcHead = 14, kProcRow = 17;
constexpr float kProcBlock = kProcGap + kProcHead + 3 * kProcRow;

// Texto alineado a la derecha de `box` con un solo diseño de texto (se mide y se pinta con el mismo). Devuelve lo
// que ocupa a lo ancho, para dejar el resto al nombre.
float rightText(Renderer& r, const std::wstring& text, const RectF& box, float size, float alpha) {
  auto l = r.makeLayout(text, TextStyle::Body, box.width(), box.height());
  if (!l) return 0.f;
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  l->SetFontSize(size, {0, static_cast<UINT32>(text.size())});
  if (g_textShadow) {
    const float d = std::max(1.f, size * 0.08f);
    r.drawLayout(l.Get(), box.l + d, box.t + d, D2D1::ColorF(0, 0, 0, 0.5f));
  }
  r.drawLayout(l.Get(), box.l, box.t, white(alpha));
  DWRITE_TEXT_METRICS m{};
  return SUCCEEDED(l->GetMetrics(&m)) ? m.widthIncludingTrailingWhitespace : 0.f;
}

// Una lista: cabecera y hasta tres filas con el nombre a la izquierda (cortado con "…") y la cifra a la derecha.
// Sin datos (la CPU necesita dos medidas): "—".
void processList(Renderer& r, const wchar_t* title, const std::vector<ProcessUsage>& rows, bool cpu,
                 uint64_t memTotal, const RectF& box, float u, float fs, float ta) {
  label(r, title, {box.l, box.t, box.r, box.t + kProcHead * u}, fs * 0.85f, 0.7f * ta);
  if (rows.empty()) {
    label(r, L"—", {box.l, box.t + kProcHead * u, box.r, box.t + (kProcHead + kProcRow) * u}, fs * 0.92f, 0.6f * ta);
    return;
  }
  for (size_t i = 0; i < rows.size() && i < 3; ++i) {
    const ProcessUsage& p = rows[i];
    std::wstring value = cpu ? formatCpuTenths(p.cpuTenths) : formatMemory(p.mem);
    if (!cpu) {
      const std::wstring share = memoryPercent(p.mem, memTotal);
      if (!share.empty()) value += L" · " + share;
    }
    const float y = box.t + (kProcHead + kProcRow * static_cast<float>(i)) * u, vs = fs * 0.88f;
    const float vw = rightText(r, value, {box.l, y, box.r, y + kProcRow * u}, vs, 0.85f * ta);
    label(r, p.name, {box.l, y, std::max(box.l, box.r - vw - 6 * u), y + kProcRow * u}, fs * 0.92f, ta);
  }
}

// Las dos listas: lado a lado (sideBySide) o una debajo de otra. Devuelve dónde termina el bloque.
float processBlock(Renderer& r, const SystemSample& s, float l, float rr, float top, float u, float fs, float ta,
                   bool sideBySide) {
  r.fillRect({l, top + 2 * u, rr, top + 2 * u + 1.f}, white(0.2f * ta));
  const float y = top + kProcGap * u;
  if (sideBySide) {
    const float mid = (l + rr) / 2, gap = 6 * u;
    processList(r, L"Más CPU", s.top.cpu, true, s.memTotal, {l, y, mid - gap, y + (kProcHead + 3 * kProcRow) * u}, u, fs,
                ta);
    processList(r, L"Más memoria", s.top.mem, false, s.memTotal, {mid + gap, y, rr, y + (kProcHead + 3 * kProcRow) * u},
                u, fs, ta);
    return top + kProcBlock * u;
  }
  const float list = (kProcHead + 3 * kProcRow) * u;
  processList(r, L"Más CPU", s.top.cpu, true, s.memTotal, {l, y, rr, y + list}, u, fs, ta);
  processList(r, L"Más memoria", s.top.mem, false, s.memTotal, {l, y + list + 4 * u, rr, y + 2 * list + 4 * u}, u, fs,
              ta);
  return y + 2 * list + 4 * u;
}

// Dónde va el bloque de procesos en cada estilo (lo comparten el dibujo y monitorProcessAt).
struct ProcPlace {
  float l, r, top, u;
  bool sideBySide;
};
ProcPlace procPlace(MonitorStyle style, const RectF& a, size_t drives) {
  const float u = a.width() / (style == MonitorStyle::Full ? 260.f : 230.f), pad = 10 * u;
  switch (style) {
    case MonitorStyle::Full: return {a.l + pad, a.r - pad, a.t + 110 * u, u, true};
    case MonitorStyle::Bars:  // bajo las barras de CPU, memoria y una por unidad
      return {a.l + pad, a.r - pad, a.t + pad + 28 * u * static_cast<float>(2 + drives) - 4 * u, u, false};
    default:  // anillos: bajo los anillos, que miden lo mismo con o sin procesos
      return {a.l + pad, a.r - pad, a.t + monitorHeight(MonitorStyle::Rings, a.width()) - 4 * u, u, true};
  }
}

float drawProcesses(Renderer& r, const MonitorLook& k, const SystemSample& s, const RectF& a, float u, float fs,
                    float ta) {
  const ProcPlace p = procPlace(k.style, a, s.drives.size());
  return processBlock(r, s, p.l, p.r, p.top, u, fs, ta, p.sideBySide);
}

bool monitorProcessAt(MonitorStyle style, const RectF& a, size_t drives, float x, float y, int& list, int& row) {
  if (style == MonitorStyle::Line) return false;
  const ProcPlace p = procPlace(style, a, drives);
  const float u = p.u, y0 = p.top + kProcGap * u, listH = (kProcHead + 3 * kProcRow) * u;
  if (x < p.l || x > p.r) return false;
  float rowsTop;
  if (p.sideBySide) {
    const float mid = (p.l + p.r) / 2, gap = 6 * u;
    if (x > mid - gap && x < mid + gap) return false;
    list = x < mid ? 0 : 1;
    rowsTop = y0 + kProcHead * u;
  } else {
    list = y < y0 + listH + 2 * u ? 0 : 1;
    rowsTop = y0 + kProcHead * u + (list == 1 ? listH + 4 * u : 0.f);
  }
  if (y < rowsTop) return false;
  row = static_cast<int>((y - rowsTop) / (kProcRow * u));
  return row >= 0 && row < 3;
}

RectF monitorVolumeBar(const RectF& a, bool processes) {
  const float u = a.width() / 260.f, y = a.t + 124 * u + (processes ? kProcBlock * u : 0.f);
  return {a.l + 30 * u, y, a.r - 52 * u, y + 6 * u};  // a la derecha cabe "100"
}

void drawMonitor(Renderer& r, const MonitorLook& k, const SystemSample& s, const MonitorHistories& hs, const RectF& a) {
  // La transparencia es solo del fondo: textos, gráficas y barras siempre opacos.
  const float alpha = k.background ? k.alpha : 0.f, ta = 1.f;
  if (k.style == MonitorStyle::Line) {
    r.fillRect(a, D2D1::ColorF(0, 0, 0, 0.01f));
    std::wstring text = L"CPU " + pct(s.cpu) + L" · RAM " + pct(s.mem);
    for (const DriveSpace& d : s.drives)
      text += L" · " + driveName(d) + L" " + (d.total ? formatGb(d.free) + L" libres" : std::wstring(L"—"));
    text += L" · ↓ " + formatRate(s.netDown) + L"  ↑ " + formatRate(s.netUp);
    if (k.processes) {  // solo el primero de cada lista
      if (!s.top.cpu.empty()) text += L" · CPU: " + s.top.cpu[0].name + L" " + formatCpuTenths(s.top.cpu[0].cpuTenths);
      if (!s.top.mem.empty()) text += L" · RAM: " + s.top.mem[0].name + L" " + formatMemory(s.top.mem[0].mem);
    }
    textLine(r, text, a, a.height() * 0.62f, L"Segoe UI", 0.5f, DWRITE_TEXT_ALIGNMENT_CENTER, white(1), true);
    return;
  }
  const float u = a.width() / (k.style == MonitorStyle::Full ? 260.f : 230.f);
  // Nunca del todo transparente: al 100 % (o sin fondo) se sigue pudiendo agarrar (y saber si está tapado).
  if (k.background) {
    r.fillRounded(a, 8 * u, rgbColor(k.face, std::max(alpha, 0.01f)));
    r.strokeRounded(a, 8 * u, white(0.45f * alpha), 1.f);
  } else {
    r.fillRect(a, D2D1::ColorF(0, 0, 0, 0.01f));
  }
  struct ShadowScope {  // se apaga al salir, también por los return
    explicit ShadowScope(bool on) { g_textShadow = on; }
    ~ShadowScope() { g_textShadow = false; }
  } shadow(!k.background);
  const float pad = 10 * u, fs = 12 * u;
  switch (k.style) {
    case MonitorStyle::Full: {
      const float cw = (a.width() - 2 * pad - 10 * u) / 2;
      float netMax = 1;
      for (size_t i = 0; i < hs.net.size(); ++i) netMax = std::max(netMax, hs.net.at(i));
      for (size_t i = 0; i < hs.netUp.size(); ++i) netMax = std::max(netMax, hs.netUp.at(i));
      struct Cell {
        const wchar_t* name;
        std::wstring value;
        const History* h;
        float maxV;
        uint32_t color;
      } cells[4] = {{L"CPU", pct(s.cpu), &hs.cpu, 100, kCpuColor},
                    {L"Memoria", usedGb(s), &hs.mem, 100, kMemColor},
                    {L"Disco (C:)", pct(s.disk), &hs.disk, 100, kDiskColor},
                    {L"Red", L"", &hs.net, netMax, kNetColor}};
      for (int i = 0; i < 4; ++i) {
        const float x = a.l + pad + (i % 2) * (cw + 10 * u), y = a.t + pad + (i / 2) * 52 * u;
        label(r, cells[i].name, {x, y, x + cw, y + 16 * u}, fs, ta);
        const RectF plot{x, y + 18 * u, x + cw, y + 48 * u};
        graph(r, *cells[i].h, plot, cells[i].maxV, cells[i].color, ta);
        if (i < 3) {
          label(r, cells[i].value, {x, y, x + cw, y + 16 * u}, fs * 0.92f, 0.85f * ta, DWRITE_TEXT_ALIGNMENT_TRAILING);
        } else {  // red: subida encima de la bajada, en la misma escala; las dos cifras por separado
          graph(r, hs.netUp, plot, netMax, kNetUpColor, ta, false);
          rateValues(r, s, {x, y, x + cw, y + 16 * u}, x + textWidth(r, cells[i].name, fs) + 5 * u, fs * 0.92f, u, ta);
        }
      }
      float y = a.t + 118 * u;
      if (k.processes) y = drawProcesses(r, k, s, a, u, fs, ta) + 8 * u;
      if (k.volume >= 0) {
        const RectF vb = monitorVolumeBar(a, k.processes);
        const float cy = (vb.t + vb.b) / 2, sx = a.l + pad + 2 * u;
        r.fillRect({sx, cy - 2 * u, sx + 3.5f * u, cy + 2 * u}, white(ta));  // altavoz pequeño
        r.drawLine(sx + 3.5f * u, cy - 2 * u, sx + 7.5f * u, cy - 5.5f * u, 1.2f * u, white(ta));
        r.drawLine(sx + 3.5f * u, cy + 2 * u, sx + 7.5f * u, cy + 5.5f * u, 1.2f * u, white(ta));
        r.drawLine(sx + 7.5f * u, cy - 5.5f * u, sx + 7.5f * u, cy + 5.5f * u, 1.2f * u, white(ta));
        if (k.noAudio) {
          label(r, L"Sin audio", {vb.l, cy - 9 * u, a.r - pad, cy + 9 * u}, fs, 0.85f * ta);
        } else {
          bar(r, vb, static_cast<float>(k.volume), k.muted ? 0xB4B2A9 : kCpuColor, ta);
          const float kx = vb.l + vb.width() * std::clamp(k.volume, 0, 100) / 100.f;  // tirador: se puede deslizar
          r.fillEllipse(kx, cy, 6 * u, white(ta));
          r.strokeEllipse(kx, cy, 6 * u, 1.f, rgbColor(k.muted ? 0xB4B2A9 : kCpuColor, ta));
          label(r, k.muted ? L"—" : std::to_wstring(k.volume), {vb.r + 10 * u, cy - 9 * u, a.r - pad, cy + 9 * u},
                fs * 1.2f, ta, DWRITE_TEXT_ALIGNMENT_TRAILING);
        }
        y += 30 * u;
      }
      for (const DriveSpace& d : s.drives) {  // una fila por unidad: libre, total y barra de lo ocupado
        label(r, driveName(d) + L"\\  " + (d.total ? formatGb(d.free) : std::wstring(L"—")),
              {a.l + pad, y, a.r - pad, y + 22 * u}, 13 * u, ta);
        label(r, d.total ? L"libres de " + formatGb(d.total) : std::wstring(L"no disponible"),
              {a.l + pad, y, a.r - pad, y + 22 * u}, fs, 0.85f * ta, DWRITE_TEXT_ALIGNMENT_TRAILING);
        bar(r, {a.l + pad, y + 27 * u, a.r - pad, y + 32 * u}, diskUsed(d), kCpuColor, ta);
        y += 40 * u;
      }
      break;
    }
    case MonitorStyle::Bars: {
      struct Row {
        std::wstring name, value;
        float p;
        uint32_t color;
      };
      std::vector<Row> rows = {{L"CPU", pct(s.cpu), static_cast<float>(s.cpu), kCpuColor},
                               {L"Memoria", pct(s.mem), static_cast<float>(s.mem), kMemColor}};
      for (const DriveSpace& d : s.drives)  // una barra por unidad (lo ocupado)
        rows.push_back({L"Disco " + driveName(d),
                        d.total ? pct(static_cast<int>(std::lround(diskUsed(d)))) : std::wstring(L"—"), diskUsed(d),
                        kDiskColor});
      float y = a.t + pad;
      for (const Row& row : rows) {
        label(r, row.name, {a.l + pad, y, a.r - pad, y + 16 * u}, fs, ta);
        label(r, row.value, {a.l + pad, y, a.r - pad, y + 16 * u}, fs, 0.85f * ta, DWRITE_TEXT_ALIGNMENT_TRAILING);
        bar(r, {a.l + pad, y + 18 * u, a.r - pad, y + 23 * u}, row.p, row.color, ta);
        y += 28 * u;
      }
      if (k.processes) y = drawProcesses(r, k, s, a, u, fs, ta) + 4 * u;
      label(r, L"Red   ↓ " + formatRate(s.netDown) + L"   ↑ " + formatRate(s.netUp), {a.l + pad, y + 2 * u, a.r - pad, y + 20 * u},
            fs, 0.85f * ta);
      break;
    }
    case MonitorStyle::Rings: {
      struct Ring {
        std::wstring name;
        float p;
        uint32_t color;
      };
      std::vector<Ring> rs = {{L"CPU", static_cast<float>(s.cpu), kCpuColor},
                              {L"RAM", static_cast<float>(s.mem), kMemColor}};
      for (const DriveSpace& d : s.drives) rs.push_back({driveName(d), diskUsed(d), kDiskColor});  // un anillo por unidad
      // Medidas sobre el alto de los anillos solos: las listas de procesos van debajo, sin moverlos.
      const float ringsH = monitorHeight(MonitorStyle::Rings, a.width());
      const float slot = a.width() / static_cast<float>(rs.size()), rad = std::min(slot, ringsH * 0.8f) * 0.32f;
      for (size_t i = 0; i < rs.size(); ++i) {
        const float cx = a.l + slot * (static_cast<float>(i) + 0.5f), cy = a.t + ringsH * 0.42f;
        ring(r, cx, cy, rad, 5 * u, rs[i].p, rs[i].color, ta);
        label(r, pct(static_cast<int>(std::lround(rs[i].p))), {cx - rad, cy - 9 * u, cx + rad, cy + 9 * u}, fs * 1.1f, ta,
              DWRITE_TEXT_ALIGNMENT_CENTER);
        label(r, rs[i].name, {cx - rad, cy + rad + 4 * u, cx + rad, cy + rad + 20 * u}, fs * 0.95f, 0.85f * ta,
              DWRITE_TEXT_ALIGNMENT_CENTER);
      }
      if (k.processes) drawProcesses(r, k, s, a, u, fs, ta);
      break;
    }
    default:
      break;
  }
}
