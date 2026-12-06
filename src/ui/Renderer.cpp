#include "ui/Renderer.h"

#include <algorithm>
#include <cwchar>

#include "ui/Theme.h"

namespace {

D2D1_RECT_F d2(const RectF& r) { return {r.l, r.t, r.r, r.b}; }
D2D1_COLOR_F white(float a) { return D2D1::ColorF(1, 1, 1, a); }

struct Dib {
  HDC dc = nullptr;
  HBITMAP bmp = nullptr;
  HGDIOBJ old = nullptr;
};

Dib makeDib(HDC like, int w, int h) {
  BITMAPINFO bi{};
  bi.bmiHeader = {sizeof(BITMAPINFOHEADER), w, -h, 1, 32, BI_RGB};
  Dib d;
  void* bits = nullptr;
  d.dc = CreateCompatibleDC(like);
  d.bmp = CreateDIBSection(d.dc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
  d.old = SelectObject(d.dc, d.bmp);
  return d;
}

}  // namespace

D2D1_COLOR_F rgbColor(uint32_t c, float a) {
  return D2D1::ColorF(((c >> 16) & 0xFF) / 255.f, ((c >> 8) & 0xFF) / 255.f, (c & 0xFF) / 255.f, a);
}

namespace {
Renderer* g_renderer = nullptr;
void (*g_onCreate)() = nullptr;
}  // namespace

Renderer& Renderer::get() {
  if (!g_renderer) {
    g_renderer = new Renderer();
    if (g_onCreate) g_onCreate();
  }
  return *g_renderer;
}

void Renderer::release() {
  delete g_renderer;
  g_renderer = nullptr;
}

void Renderer::onCreate(void (*callback)()) { g_onCreate = callback; }

Renderer::Renderer() {
  D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, d2d_.GetAddressOf());
  DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                      reinterpret_cast<IUnknown**>(dw_.GetAddressOf()));
  dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_SEMI_BOLD, DWRITE_FONT_STYLE_NORMAL,
                        DWRITE_FONT_STRETCH_NORMAL, kTitleSize, L"es-es", titleFmt_.GetAddressOf());
  dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                        DWRITE_FONT_STRETCH_NORMAL, kBodySize, L"es-es", bodyFmt_.GetAddressOf());
  dw_->CreateTextFormat(L"Segoe UI", nullptr, DWRITE_FONT_WEIGHT_NORMAL, DWRITE_FONT_STYLE_NORMAL,
                        DWRITE_FONT_STRETCH_NORMAL, kSmallSize, L"es-es", smallFmt_.GetAddressOf());
  titleFmt_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  titleFmt_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  smallFmt_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  smallFmt_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);
  const auto props = D2D1::RenderTargetProperties(
      D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED));
  d2d_->CreateDCRenderTarget(&props, rt_.GetAddressOf());
  rt_->CreateSolidColorBrush(white(1), brush_.GetAddressOf());
  const float dashes[] = {3.f, 2.f};
  d2d_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT, D2D1_CAP_STYLE_FLAT,
                                                      D2D1_LINE_JOIN_MITER, 10.f, D2D1_DASH_STYLE_CUSTOM),
                          dashes, 2, dashed_.GetAddressOf());
  d2d_->CreateStrokeStyle(D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                      D2D1_LINE_JOIN_ROUND),
                          nullptr, 0, round_.GetAddressOf());
}

Content Renderer::buildContent(const Page& p, const NoteLayout& L, const ViewState& v) const {
  Content c;
  const float bodyW = std::max(10.f, L.body.width());
  const bool editingTitle = v.focus == Focus::Title;
  dw_->CreateTextLayout(p.title.c_str(), static_cast<UINT32>(p.title.size()), titleFmt_.Get(),
                        editingTitle ? 4000.f : std::max(1.f, L.title.width()), L.title.height(),
                        c.title.GetAddressOf());
  if (!editingTitle) {
    DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    ComPtr<IDWriteInlineObject> ellipsis;
    dw_->CreateEllipsisTrimmingSign(titleFmt_.Get(), ellipsis.GetAddressOf());
    c.title->SetTrimming(&trim, ellipsis.Get());
  }

  auto measure = [](IDWriteTextLayout* l) {
    DWRITE_TEXT_METRICS m{};
    l->GetMetrics(&m);
    return m.height;
  };

  if (p.type == PageType::Text) {
    ContentRow r;
    dw_->CreateTextLayout(p.text.c_str(), static_cast<UINT32>(p.text.size()), bodyFmt_.Get(), bodyW, 100000.f,
                          r.layout.GetAddressOf());
    r.height = measure(r.layout.Get());
    c.height = r.height;
    c.rows.push_back(std::move(r));
    return c;
  }

  const float textLeft = kCheckSize + 7;
  const float textW = std::max(10.f, bodyW - textLeft - 16);
  float y = 0;
  for (size_t i = 0; i < p.items.size(); ++i) {
    ContentRow r;
    r.item = static_cast<int>(i);
    r.top = y;
    r.textLeft = textLeft;
    const auto& t = p.items[i].text;
    dw_->CreateTextLayout(t.c_str(), static_cast<UINT32>(t.size()), bodyFmt_.Get(), textW, 100000.f,
                          r.layout.GetAddressOf());
    if (p.items[i].done) r.layout->SetStrikethrough(TRUE, {0, static_cast<UINT32>(t.size())});
    r.height = std::max(measure(r.layout.Get()), 18.f) + kRowGap;
    r.check = {0, y + 2.5f, kCheckSize, y + 2.5f + kCheckSize};
    r.del = {bodyW - 14, y + 2, bodyW, y + 16};
    y += r.height;
    c.rows.push_back(std::move(r));
  }
  ContentRow add;
  add.item = -2;
  add.top = y;
  add.textLeft = textLeft;
  const bool editingAdd = v.focus == Focus::AddItem;
  add.placeholder = !editingAdd || v.addText.empty();
  const std::wstring addText = add.placeholder ? std::wstring(L"Añadir tarea") : v.addText;
  dw_->CreateTextLayout(addText.c_str(), static_cast<UINT32>(addText.size()), bodyFmt_.Get(), textW, 100000.f,
                        add.layout.GetAddressOf());
  add.height = std::max(measure(add.layout.Get()), 18.f) + kRowGap;
  y += add.height;
  c.rows.push_back(std::move(add));
  c.height = y;
  return c;
}

void Renderer::fillRounded(const RectF& r, float radius, D2D1_COLOR_F col) {
  brush_->SetColor(col);
  rt_->FillRoundedRectangle({d2(r), radius, radius}, brush_.Get());
}

void Renderer::strokeRounded(const RectF& r, float radius, D2D1_COLOR_F col, float width) {
  brush_->SetColor(col);
  const float h = width / 2;
  rt_->DrawRoundedRectangle({{r.l + h, r.t + h, r.r - h, r.b - h}, radius, radius}, brush_.Get(), width);
}

void Renderer::drawIcon(Icon kind, const RectF& r, float a) {
  brush_->SetColor(white(kIconAlpha * a));
  const float cx = (r.l + r.r) / 2, cy = (r.t + r.b) / 2;
  auto line = [&](float x0, float y0, float x1, float y1, float w = 1.4f) {
    rt_->DrawLine({x0, y0}, {x1, y1}, brush_.Get(), w, round_.Get());
  };
  switch (kind) {
    case kIconList:  // convertir en lista: casillas + líneas
      for (int i = -1; i <= 1; ++i) {
        const float y = cy + i * 4.5f;
        rt_->DrawRectangle({cx - 6, y - 1.5f, cx - 3, y + 1.5f}, brush_.Get(), 1.f);
        line(cx - 0.5f, y, cx + 6, y);
      }
      break;
    case kIconText:  // convertir en texto: líneas alineadas a la izquierda
      line(cx - 6, cy - 4.5f, cx + 6, cy - 4.5f);
      line(cx - 6, cy, cx + 3, cy);
      line(cx - 6, cy + 4.5f, cx + 5, cy + 4.5f);
      break;
    case kIconTrash:
      line(cx - 6, cy - 4, cx + 6, cy - 4);
      line(cx - 2, cy - 6, cx + 2, cy - 6);
      rt_->DrawRectangle({cx - 4.5f, cy - 2.5f, cx + 4.5f, cy + 6.5f}, brush_.Get(), 1.3f);
      line(cx - 1.5f, cy - 0.5f, cx - 1.5f, cy + 4);
      line(cx + 1.5f, cy - 0.5f, cx + 1.5f, cy + 4);
      break;
    case kIconClose:
      line(cx - 4.5f, cy - 4.5f, cx + 4.5f, cy + 4.5f, 1.6f);
      line(cx + 4.5f, cy - 4.5f, cx - 4.5f, cy + 4.5f, 1.6f);
      break;
    case kIconSmallX:
      line(cx - 3.5f, cy - 3.5f, cx + 3.5f, cy + 3.5f, 1.3f);
      line(cx + 3.5f, cy - 3.5f, cx - 3.5f, cy + 3.5f, 1.3f);
      break;
    case kIconPencil:  // lápiz inclinado: cuerpo, punta y goma
      line(cx - 4.5f, cy + 4.5f, cx + 3.5f, cy - 3.5f, 1.4f);
      line(cx - 2.5f, cy + 5.5f, cx + 5.5f, cy - 2.5f, 1.4f);
      line(cx + 3.5f, cy - 3.5f, cx + 5.5f, cy - 2.5f, 1.4f);
      line(cx - 4.5f, cy + 4.5f, cx - 5.5f, cy + 6.f, 1.4f);
      line(cx - 2.5f, cy + 5.5f, cx - 5.5f, cy + 6.f, 1.4f);
      break;
    case kIconPrev:
      line(cx + 2, cy - 5, cx - 3, cy, 1.6f);
      line(cx - 3, cy, cx + 2, cy + 5, 1.6f);
      break;
    case kIconNext:
      line(cx - 2, cy - 5, cx + 3, cy, 1.6f);
      line(cx + 3, cy, cx - 2, cy + 5, 1.6f);
      break;
    case kIconCancel:  // círculo tachado
      rt_->DrawEllipse({{cx, cy}, 5.5f, 5.5f}, brush_.Get(), 1.4f);
      line(cx - 3.9f, cy + 3.9f, cx + 3.9f, cy - 3.9f);
      break;
    case kIconRestore:  // flecha de deshacer: reactivar
      line(cx + 5, cy + 5, cx + 5, cy - 2);
      line(cx + 5, cy - 2, cx - 5, cy - 2);
      line(cx - 5, cy - 2, cx - 2, cy - 5);
      line(cx - 5, cy - 2, cx - 2, cy + 1);
      break;
  }
}

float Renderer::alphaFor(const Settings& s) { return 1.f - std::clamp(s.transparencyPercent, 0, 70) / 100.f; }

void Renderer::drawSheet(const RectF& r, uint32_t color, const Settings& s, float a, bool focused) {
  const float tint = std::clamp(s.tintPercent, 10, 80) / 100.f;
  fillRounded(r, kRadius, rgbColor(color, tint * a));
  rt_->PushAxisAlignedClip({r.l, r.t, r.l + kLeftBorder, r.b}, D2D1_ANTIALIAS_MODE_ALIASED);
  fillRounded(r, kRadius, rgbColor(color, a));
  rt_->PopAxisAlignedClip();
  if (focused)
    strokeRounded(r, kRadius, white(0.75f * a), 1.5f);
  else
    strokeRounded(r, kRadius, white(kBorderAlpha * a), 1.f);
}

void Renderer::drawColorDot(const RectF& r, uint32_t color, float a) {
  const float cx = (r.l + r.r) / 2, cy = (r.t + r.b) / 2;
  brush_->SetColor(rgbColor(color, a));
  rt_->FillEllipse({{cx, cy}, 6, 6}, brush_.Get());
  brush_->SetColor(white(0.7f * a));
  rt_->DrawEllipse({{cx, cy}, 6, 6}, brush_.Get(), 1.f);
}

void Renderer::drawSwatches(const std::vector<RectF>& swatches, uint32_t selected, float a) {
  for (size_t i = 0; i < swatches.size() && i < kWidgetColors.size(); ++i) {
    const RectF& sw = swatches[i];
    const float cx = (sw.l + sw.r) / 2, cy = (sw.t + sw.b) / 2, rad = sw.width() / 2;
    const uint32_t c = kWidgetColors[i];
    brush_->SetColor(rgbColor(c, a));
    rt_->FillEllipse({{cx, cy}, rad, rad}, brush_.Get());
    brush_->SetColor(white((c == selected ? 1.f : 0.7f) * a));
    rt_->DrawEllipse({{cx, cy}, rad - 0.5f, rad - 0.5f}, brush_.Get(), c == selected ? 2.f : 1.f);
  }
}

ComPtr<IDWriteTextLayout> Renderer::makeLayout(std::wstring_view text, TextStyle style, float maxW,
                                               float maxH) const {
  IDWriteTextFormat* fmt = style == TextStyle::Title ? titleFmt_.Get()
                           : style == TextStyle::Small ? smallFmt_.Get()
                                                       : bodyFmt_.Get();
  ComPtr<IDWriteTextLayout> l;
  dw_->CreateTextLayout(text.data(), static_cast<UINT32>(text.size()), fmt, std::max(1.f, maxW),
                        std::max(1.f, maxH), l.GetAddressOf());
  if (l) {  // los formatos de la nota centran el texto pequeño; aquí todo empieza arriba a la izquierda
    l->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
    l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    if (style != TextStyle::Title) l->SetWordWrapping(DWRITE_WORD_WRAPPING_WRAP);
  }
  return l;
}

void Renderer::drawLayout(IDWriteTextLayout* l, float x, float y, D2D1_COLOR_F col) {
  if (!l) return;
  brush_->SetColor(col);
  rt_->DrawTextLayout({x, y}, l, brush_.Get());
}

void Renderer::drawText(std::wstring_view text, const RectF& r, TextStyle style, D2D1_COLOR_F col,
                        DWRITE_TEXT_ALIGNMENT align, bool bold, float fontSize) {
  auto l = makeLayout(text, style, r.width(), r.height());
  if (!l) return;
  l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
  l->SetTextAlignment(align);
  l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
  if (bold) l->SetFontWeight(DWRITE_FONT_WEIGHT_SEMI_BOLD, {0, static_cast<UINT32>(text.size())});
  if (fontSize > 0) l->SetFontSize(fontSize, {0, static_cast<UINT32>(text.size())});
  DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
  ComPtr<IDWriteInlineObject> ellipsis;
  dw_->CreateEllipsisTrimmingSign(l.Get(), ellipsis.GetAddressOf());
  l->SetTrimming(&trim, ellipsis.Get());
  drawLayout(l.Get(), r.l, r.t, col);
}

void Renderer::fillEllipse(float cx, float cy, float r, D2D1_COLOR_F col) {
  brush_->SetColor(col);
  rt_->FillEllipse({{cx, cy}, r, r}, brush_.Get());
}

void Renderer::fillRect(const RectF& r, D2D1_COLOR_F col) {
  brush_->SetColor(col);
  rt_->FillRectangle(d2(r), brush_.Get());
}

void Renderer::drawLine(float x0, float y0, float x1, float y1, float width, D2D1_COLOR_F col) {
  brush_->SetColor(col);
  rt_->DrawLine({x0, y0}, {x1, y1}, brush_.Get(), width, round_.Get());
}

void Renderer::strokeEllipse(float cx, float cy, float r, float width, D2D1_COLOR_F col) {
  brush_->SetColor(col);
  rt_->DrawEllipse({{cx, cy}, r, r}, brush_.Get(), width);
}

HBITMAP Renderer::paintCustomDib(int w, int h, UINT dpi, const std::function<void()>& draw) {
  HDC screen = GetDC(nullptr);
  Dib dib = makeDib(screen, w, h);
  ReleaseDC(nullptr, screen);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  draw();
  rt_->EndDraw();
  SelectObject(dib.dc, dib.old);
  DeleteDC(dib.dc);
  return dib.bmp;
}

bool Renderer::beginPaint(HDC target, const RECT& client, UINT dpi) {
  paintW_ = client.right - client.left;
  paintH_ = client.bottom - client.top;
  if (paintW_ <= 0 || paintH_ <= 0) return false;
  Dib dib = makeDib(target, paintW_, paintH_);
  paintDc_ = dib.dc;
  paintBmp_ = dib.bmp;
  paintOld_ = dib.old;
  RECT rc{0, 0, paintW_, paintH_};
  rt_->BindDC(paintDc_, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  return true;
}

void Renderer::endPaint(HDC target) {
  rt_->EndDraw();
  BitBlt(target, 0, 0, paintW_, paintH_, paintDc_, 0, 0, SRCCOPY);
  SelectObject(paintDc_, paintOld_);
  DeleteObject(paintBmp_);
  DeleteDC(paintDc_);
  paintDc_ = nullptr;
  paintBmp_ = nullptr;
  paintOld_ = nullptr;
}

// Lo que sobresale de una libreta (dibujo del usuario, docs/referencia-pestanas.png): la hoja de detrás desplazada
// y las pestañas por fuera. Sin cristal detrás, así que van casi opacas.
void Renderer::drawBackSheet(const Book& b, const NoteLayout& L, float a, bool excludeSheet, const uint32_t* glass) {
  if (L.underSheets.empty() || b.pages.size() < 2) return;
  const Page& behind = b.pages[(b.current + 1) % b.pages.size()];
  const RectF& u = L.underSheets[0];
  ComPtr<ID2D1RoundedRectangleGeometry> back, sheet;
  d2d_->CreateRoundedRectangleGeometry({d2(u), kBackRadius, kBackRadius}, back.GetAddressOf());
  ComPtr<ID2D1Geometry> shape = back;
  if (excludeSheet) {  // en la ventana de pestañas, la hoja visible la pinta la nota (con cristal) por debajo
    d2d_->CreateRoundedRectangleGeometry({d2(L.sheet), kRadius, kRadius}, sheet.GetAddressOf());
    ComPtr<ID2D1PathGeometry> path;
    d2d_->CreatePathGeometry(path.GetAddressOf());
    ComPtr<ID2D1GeometrySink> sink;
    path->Open(sink.GetAddressOf());
    back->CombineWithGeometry(sheet.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, sink.Get());
    sink->Close();
    shape = path;
    if (b.current < L.tabs.size()) {  // ni bajo la pestaña de cristal: su desenfoque mezclaría este color
      const RectF& t = L.tabs[b.current];
      ComPtr<ID2D1RectangleGeometry> tab;
      d2d_->CreateRectangleGeometry({L.sheet.r, t.t, t.r, t.b}, tab.GetAddressOf());
      ComPtr<ID2D1PathGeometry> path2;
      d2d_->CreatePathGeometry(path2.GetAddressOf());
      ComPtr<ID2D1GeometrySink> sink2;
      path2->Open(sink2.GetAddressOf());
      path->CombineWithGeometry(tab.Get(), D2D1_COMBINE_MODE_EXCLUDE, nullptr, sink2.Get());
      sink2->Close();
      shape = path2;
    }
  }
  // Con color de cristal: opaco y ya mezclado con el fondo, así se ve igual que cuando esa hoja está delante.
  brush_->SetColor(glass ? rgbColor(*glass, a) : rgbColor(behind.color, kOverhangAlpha * a));
  rt_->FillGeometry(shape.Get(), brush_.Get());
  brush_->SetColor(white(0.45f * a));
  rt_->DrawGeometry(shape.Get(), brush_.Get(), 1.f);
}

void Renderer::drawTabs(const Book& b, const NoteLayout& L, float a, bool includeCurrent,
                        const std::vector<uint32_t>* glass) {
  for (size_t i = 0; i < L.tabs.size() && i < b.pages.size(); ++i) {
    if (i == b.current) continue;
    // Solapada con el borde de la hoja de detrás y sin trazo en ese lado: hoja y pestaña son una sola figura.
    const RectF& t = L.tabs[i];
    const D2D1_COLOR_F col = (glass && i < glass->size()) ? rgbColor((*glass)[i], a)
                                                           : rgbColor(b.pages[i].color, kOverhangAlpha * a);
    fillRounded(t, 4.f, col);
    strokeRounded(t, 4.f, white(0.55f * a), 1.f);
    brush_->SetColor(col);
    rt_->FillRectangle({t.l, t.t + 1.f, t.l + 3.5f, t.b - 1.f}, brush_.Get());
  }
  if (includeCurrent && b.current < L.tabs.size()) {  // la de la hoja visible, encima y fundida con ella (sin trazo en su lado)
    const RectF& t = L.tabs[b.current];
    const D2D1_COLOR_F col = rgbColor(b.pages[b.current].color, 0.95f * a);
    fillRounded(t, 4.f, col);
    strokeRounded(t, 4.f, white(0.9f * a), 1.2f);
    brush_->SetColor(col);
    rt_->FillRectangle({t.l, t.t + 1.2f, t.l + 3.f, t.b - 1.2f}, brush_.Get());
  }
}

void Renderer::draw(const Book& b, const NoteLayout& L, const Content& c, const ViewState& v, const Settings& s,
                    float a, bool overhang) {
  const Page& p = b.pages[b.current];
  const float tint = std::clamp(s.tintPercent, 10, 80) / 100.f;
  const size_t n = b.pages.size();

  if (overhang) drawBackSheet(b, L, a, false);
  drawSheet(L.sheet, p.color, s, a, v.focused);  // hoja visible
  // Donde nace la pestaña de esta hoja no hay borde: hoja y pestaña son una sola figura.
  if (L.seam.width() > 0) {
    rt_->PushAxisAlignedClip(d2(L.seam), D2D1_ANTIALIAS_MODE_ALIASED);
    rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
    brush_->SetColor(rgbColor(p.color, tint * a));
    rt_->FillRectangle(d2(L.seam), brush_.Get());
    rt_->PopAxisAlignedClip();
  }
  if (overhang) drawTabs(b, L, a, true);

  // Cabecera
  drawColorDot(L.colorDot, p.color, a);
  rt_->PushAxisAlignedClip(d2(L.title), D2D1_ANTIALIAS_MODE_ALIASED);
  // Editando, un título más largo que la cabecera se desplaza para que el cursor quede a la vista.
  const float tx = L.title.l - (v.focus == Focus::Title ? v.titleScrollX : 0.f);
  if (v.focus == Focus::Title && v.caret != v.anchor) {
    UINT32 count = 0;
    const UINT32 start = static_cast<UINT32>(std::min(v.caret, v.anchor));
    const UINT32 len = static_cast<UINT32>(std::max(v.caret, v.anchor)) - start;
    c.title->HitTestTextRange(start, len, 0, 0, nullptr, 0, &count);
    std::vector<DWRITE_HIT_TEST_METRICS> m(count);
    if (count) c.title->HitTestTextRange(start, len, 0, 0, m.data(), count, &count);
    brush_->SetColor(white(0.28f * a));
    for (auto& r : m)
      rt_->FillRectangle({tx + r.left, L.title.t + r.top, tx + r.left + r.width, L.title.t + r.top + r.height},
                         brush_.Get());
  }
  brush_->SetColor(white(a));
  rt_->DrawTextLayout({tx, L.title.t}, c.title.Get(), brush_.Get());
  if (v.focus == Focus::Title && v.focused) {
    float x = 0, y = 0;
    DWRITE_HIT_TEST_METRICS m{};
    c.title->HitTestTextPosition(static_cast<UINT32>(v.caret), FALSE, &x, &y, &m);
    rt_->FillRectangle({tx + x, L.title.t + y, tx + x + 1.5f, L.title.t + y + m.height}, brush_.Get());
  }
  rt_->PopAxisAlignedClip();

  if (n > 1) {
    wchar_t buf[16];
    swprintf_s(buf, L"%zu/%zu", b.current + 1, n);
    brush_->SetColor(white(0.8f * a));
    rt_->DrawText(buf, static_cast<UINT32>(wcslen(buf)), smallFmt_.Get(), d2(L.counter), brush_.Get());
  }
  drawIcon(p.type == PageType::Todo ? kIconText : kIconList, L.typeBtn, a);
  drawIcon(kIconTrash, L.trashBtn, a);
  drawIcon(kIconClose, L.closeBtn, a);

  drawSwatches(L.swatches, p.color, a);  // paleta

  // Confirmación de borrado
  if (v.confirmOpen) {
    fillRounded(L.confirm, 4.f, D2D1::ColorF(0, 0, 0, 0.18f * a));
    brush_->SetColor(white(a));
    const RectF label{L.confirm.l + 8, L.confirm.t, L.confirmYes.l - 4, L.confirm.b};
    bodyFmt_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    rt_->DrawText(L"¿Eliminar?", 10, bodyFmt_.Get(), d2(label), brush_.Get());
    bodyFmt_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_NEAR);
    strokeRounded(L.confirmYes, 4.f, white(0.8f * a), 1.f);
    strokeRounded(L.confirmNo, 4.f, white(0.8f * a), 1.f);
    brush_->SetColor(white(a));
    smallFmt_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    rt_->DrawText(L"Sí", 2, smallFmt_.Get(), d2(L.confirmYes), brush_.Get());
    rt_->DrawText(L"No", 2, smallFmt_.Get(), d2(L.confirmNo), brush_.Get());
  }

  // Cuerpo
  rt_->PushAxisAlignedClip(d2(L.body), D2D1_ANTIALIAS_MODE_ALIASED);
  const float ox = L.body.l, oy = L.body.t - v.scrollY;
  for (const auto& r : c.rows) {
    if (oy + r.top > L.body.b || oy + r.top + r.height < L.body.t) continue;
    const bool done = r.item >= 0 && p.items[static_cast<size_t>(r.item)].done;
    const bool rowFocused =
        (r.item == -1 && v.focus == Focus::BodyText) || (r.item >= 0 && v.focus == Focus::Item && v.focusItem == r.item) ||
        (r.item == -2 && v.focus == Focus::AddItem);
    const D2D1_POINT_2F origin{ox + r.textLeft, oy + r.top};
    if (r.item >= 0) {
      const RectF ck{ox + r.check.l, oy + r.check.t, ox + r.check.r, oy + r.check.b};
      if (done) {
        fillRounded(ck, 3.f, white(0.9f * a));
        brush_->SetColor(rgbColor(p.color, a));
        rt_->DrawLine({ck.l + 3.5f, ck.t + 7.5f}, {ck.l + 6, ck.t + 10}, brush_.Get(), 1.8f, round_.Get());
        rt_->DrawLine({ck.l + 6, ck.t + 10}, {ck.l + 10.5f, ck.t + 4}, brush_.Get(), 1.8f, round_.Get());
      } else {
        strokeRounded(ck, 3.f, white(0.85f * a), 1.2f);
      }
      if (v.hoverItem == r.item)
        drawIcon(kIconSmallX, {ox + r.del.l, oy + r.del.t, ox + r.del.r, oy + r.del.b}, a);
    }
    if (rowFocused && v.focused && v.caret != v.anchor && !r.placeholder) {
      UINT32 count = 0;
      const UINT32 start = static_cast<UINT32>(std::min(v.caret, v.anchor));
      const UINT32 len = static_cast<UINT32>(std::max(v.caret, v.anchor)) - start;
      r.layout->HitTestTextRange(start, len, 0, 0, nullptr, 0, &count);
      std::vector<DWRITE_HIT_TEST_METRICS> m(count);
      if (count) r.layout->HitTestTextRange(start, len, 0, 0, m.data(), count, &count);
      brush_->SetColor(white(0.28f * a));
      for (auto& h : m)
        rt_->FillRectangle({origin.x + h.left, origin.y + h.top, origin.x + h.left + h.width,
                            origin.y + h.top + h.height},
                           brush_.Get());
    }
    float textAlpha = 0.95f;
    if (done) textAlpha = kDoneAlpha;
    if (r.placeholder) textAlpha = kPlaceholderAlpha;
    brush_->SetColor(white(textAlpha * a));
    rt_->DrawTextLayout(origin, r.layout.Get(), brush_.Get());
    if (rowFocused && v.focused) {
      float x = 0, y = 0;
      DWRITE_HIT_TEST_METRICS m{};
      r.layout->HitTestTextPosition(r.placeholder ? 0 : static_cast<UINT32>(v.caret), FALSE, &x, &y, &m);
      brush_->SetColor(white(a));
      rt_->FillRectangle({origin.x + x, origin.y + y, origin.x + x + 1.5f, origin.y + y + m.height}, brush_.Get());
    }
  }
  rt_->PopAxisAlignedClip();

  // Indicador de desplazamiento
  if (c.height > L.body.height() + 0.5f) {
    const float trackH = L.body.height();
    const float thumbH = std::max(16.f, trackH * trackH / c.height);
    const float thumbY = L.body.t + (trackH - thumbH) * (v.scrollY / (c.height - trackH));
    fillRounded({L.sheet.r - 5, thumbY, L.sheet.r - 2, thumbY + thumbH}, 1.5f, white(0.45f * a));
  }

  // Esquina de redimensionado
  brush_->SetColor(white(0.7f * a));
  rt_->DrawLine({L.sheet.r - 4, L.sheet.b - 13}, {L.sheet.r - 4, L.sheet.b - 4}, brush_.Get(), 2.f);
  rt_->DrawLine({L.sheet.r - 13, L.sheet.b - 4}, {L.sheet.r - 3, L.sheet.b - 4}, brush_.Get(), 2.f);

  // Destino al agrupar
  if (v.dropTarget) {
    strokeRounded({L.sheet.l + 2, L.sheet.t + 2, L.sheet.r - 2, L.sheet.b - 2}, kRadius, white(a), 2.f);
    const RectF msg{L.sheet.l, L.sheet.b - 30, L.sheet.r, L.sheet.b - 10};
    fillRounded({L.sheet.l + 20, msg.t, L.sheet.r - 20, msg.b}, 4.f, D2D1::ColorF(0, 0, 0, 0.30f * a));
    brush_->SetColor(white(a));
    rt_->DrawText(L"Soltar para agrupar", 19, smallFmt_.Get(), d2(msg), brush_.Get());
  }
}

void Renderer::paint(HDC target, const RECT& client, const Book& b, const NoteLayout& L, const Content& c,
                     const ViewState& v, UINT dpi, const Settings& s) {
  const int w = client.right - client.left, h = client.bottom - client.top;
  if (w <= 0 || h <= 0 || b.pages.empty()) return;
  Dib dib = makeDib(target, w, h);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  draw(b, L, c, v, s, 1.f - std::clamp(s.transparencyPercent, 0, 70) / 100.f, false);
  rt_->EndDraw();
  BitBlt(target, 0, 0, w, h, dib.dc, 0, 0, SRCCOPY);
  SelectObject(dib.dc, dib.old);
  DeleteObject(dib.bmp);
  DeleteDC(dib.dc);
}

HBITMAP Renderer::paintOutlineDib(int w, int h, UINT dpi) {
  HDC screen = GetDC(nullptr);
  Dib dib = makeDib(screen, w, h);
  ReleaseDC(nullptr, screen);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  const float wd = w * 96.f / dpi, hd = h * 96.f / dpi;
  brush_->SetColor(white(0.7f));
  rt_->DrawRoundedRectangle({{1, 1, wd - 1, hd - 1}, 8, 8}, brush_.Get(), 2.f, dashed_.Get());
  rt_->EndDraw();
  SelectObject(dib.dc, dib.old);
  DeleteDC(dib.dc);
  return dib.bmp;
}

void Renderer::paintTabGlass(HDC target, const RECT& client, uint32_t pageColor, UINT dpi, const Settings& s) {
  const int w = client.right - client.left, h = client.bottom - client.top;
  if (w <= 0 || h <= 0) return;
  Dib dib = makeDib(target, w, h);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  const float a = 1.f - std::clamp(s.transparencyPercent, 0, 70) / 100.f;
  const float tint = std::clamp(s.tintPercent, 10, 80) / 100.f;
  const float wd = w * 96.f / dpi, hd = h * 96.f / dpi;
  brush_->SetColor(rgbColor(pageColor, tint * a));  // mismo tinte que la hoja: sobre el mismo desenfoque, mismo color
  rt_->FillRectangle({0, 0, wd, hd}, brush_.Get());
  // Borde con el mismo radio que las demás pestañas; el lado izquierdo queda oculto bajo la nota.
  strokeRounded({0, 0, wd, hd}, kRadius, white(kBorderAlpha * a), 1.f);
  rt_->EndDraw();
  BitBlt(target, 0, 0, w, h, dib.dc, 0, 0, SRCCOPY);
  SelectObject(dib.dc, dib.old);
  DeleteObject(dib.bmp);
  DeleteDC(dib.dc);
}

HBITMAP Renderer::paintTabsDib(int w, int h, const Book& b, const NoteLayout& L, UINT dpi, const Settings& s,
                               const std::vector<uint32_t>& glass) {
  HDC screen = GetDC(nullptr);
  Dib dib = makeDib(screen, w, h);
  ReleaseDC(nullptr, screen);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  const float a = 1.f - std::clamp(s.transparencyPercent, 0, 70) / 100.f;
  drawBackSheet(b, L, a, true, glass.size() > b.pages.size() ? &glass[b.pages.size()] : nullptr);
  drawTabs(b, L, a, false, &glass);  // la de la hoja visible la pinta su ventana de cristal
  rt_->EndDraw();
  SelectObject(dib.dc, dib.old);
  DeleteDC(dib.dc);
  return dib.bmp;
}

HBITMAP Renderer::paintToDib(int w, int h, const Book& b, const NoteLayout& L, const Content& c, const ViewState& v,
                             UINT dpi, const Settings& s, float opacity, float scale, float angleDeg) {
  HDC screen = GetDC(nullptr);
  Dib dib = makeDib(screen, w, h);
  ReleaseDC(nullptr, screen);
  RECT rc{0, 0, w, h};
  rt_->BindDC(dib.dc, &rc);
  rt_->SetDpi(static_cast<float>(dpi), static_cast<float>(dpi));
  rt_->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  rt_->BeginDraw();
  rt_->Clear(D2D1::ColorF(0, 0, 0, 0));
  const float wd = w * 96.f / dpi, hd = h * 96.f / dpi;
  const float sw = L.sheet.width(), sh = L.sheet.height();
  rt_->SetTransform(D2D1::Matrix3x2F::Translation(-sw / 2, -sh / 2) * D2D1::Matrix3x2F::Scale(scale, scale) *
                    D2D1::Matrix3x2F::Rotation(angleDeg) * D2D1::Matrix3x2F::Translation(wd / 2, hd / 2));
  Settings opaque = s;
  opaque.tintPercent = std::max(s.tintPercent, 70);  // sin cristal detrás, el tinte sustituye al desenfoque
  draw(b, L, c, v, opaque, opacity, true);
  rt_->SetTransform(D2D1::Matrix3x2F::Identity());
  rt_->EndDraw();
  SelectObject(dib.dc, dib.old);
  DeleteDC(dib.dc);
  return dib.bmp;
}
