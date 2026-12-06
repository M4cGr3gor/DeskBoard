#include "platform/Wallpaper.h"

#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <string>

using Microsoft::WRL::ComPtr;

namespace {

constexpr int kMaxSide = 256;  // copia reducida: ~256 KB como mucho, y basta para colores medios por zona
constexpr int kSamples = 12;   // puntos por lado al promediar una zona

uint32_t toRgb(COLORREF c) { return (GetRValue(c) << 16) | (GetGValue(c) << 8) | GetBValue(c); }

WallpaperImage g_image;
uint32_t g_generation = 0;

WallpaperImage::Style readStyle() {
  wchar_t style[8] = L"10", tile[8] = L"0";
  DWORD size = sizeof style;
  RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"WallpaperStyle", RRF_RT_REG_SZ, nullptr, style, &size);
  size = sizeof tile;
  RegGetValueW(HKEY_CURRENT_USER, L"Control Panel\\Desktop", L"TileWallpaper", RRF_RT_REG_SZ, nullptr, tile, &size);
  const int s = _wtoi(style);
  if (s == 0) return _wtoi(tile) ? WallpaperImage::Style::Tile : WallpaperImage::Style::Center;
  if (s == 2) return WallpaperImage::Style::Stretch;
  if (s == 6) return WallpaperImage::Style::Fit;
  if (s == 22) return WallpaperImage::Style::Span;
  return WallpaperImage::Style::Fill;
}

bool decode(const std::wstring& path, WallpaperImage& img) {
  ComPtr<IWICImagingFactory> f;
  if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return false;
  ComPtr<IWICBitmapDecoder> dec;
  if (FAILED(f->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &dec)))
    return false;
  ComPtr<IWICBitmapFrameDecode> frame;
  UINT ow = 0, oh = 0;
  if (FAILED(dec->GetFrame(0, &frame)) || FAILED(frame->GetSize(&ow, &oh)) || !ow || !oh) return false;
  const UINT tw = std::min<UINT>(kMaxSide, ow), th = std::max<UINT>(1, oh * tw / ow);
  ComPtr<IWICBitmapScaler> scaler;
  ComPtr<IWICFormatConverter> conv;
  if (FAILED(f->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), tw, th, WICBitmapInterpolationModeFant)) ||
      FAILED(f->CreateFormatConverter(&conv)) ||
      FAILED(conv->Initialize(scaler.Get(), GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr, 0,
                              WICBitmapPaletteTypeCustom)))
    return false;
  std::vector<uint32_t> px(static_cast<size_t>(tw) * th);
  if (FAILED(conv->CopyPixels(nullptr, tw * 4, static_cast<UINT>(px.size() * 4), reinterpret_cast<BYTE*>(px.data()))))
    return false;
  for (auto& p : px) p &= 0xFFFFFFu;  // BGRA en memoria = 0xAARRGGBB
  img.w = static_cast<int>(tw);
  img.h = static_cast<int>(th);
  img.origW = static_cast<int>(ow);
  img.origH = static_cast<int>(oh);
  img.px = std::move(px);
  return true;
}

}  // namespace

uint32_t averageUnder(const WallpaperImage& img, const RECT& r, const RECT& mon) {
  if (img.px.empty() || img.w <= 0 || img.h <= 0 || img.origW <= 0 || img.origH <= 0) return img.solid;
  const double mw = mon.right - mon.left, mh = mon.bottom - mon.top;
  double dispW = img.origW, dispH = img.origH;
  switch (img.style) {
    case WallpaperImage::Style::Fill:
    case WallpaperImage::Style::Span: {
      const double s = std::max(mw / img.origW, mh / img.origH);
      dispW *= s;
      dispH *= s;
      break;
    }
    case WallpaperImage::Style::Fit: {
      const double s = std::min(mw / img.origW, mh / img.origH);
      dispW *= s;
      dispH *= s;
      break;
    }
    case WallpaperImage::Style::Stretch:
      dispW = mw;
      dispH = mh;
      break;
    default:
      break;  // Centrar y Mosaico: tamaño original
  }
  const bool tile = img.style == WallpaperImage::Style::Tile;
  const double left = tile ? mon.left : mon.left + (mw - dispW) / 2, top = tile ? mon.top : mon.top + (mh - dispH) / 2;
  double rs = 0, gs = 0, bs = 0;
  int n = 0;
  for (int j = 0; j < kSamples; ++j)
    for (int i = 0; i < kSamples; ++i) {
      const double x = r.left + (r.right - r.left) * (i + 0.5) / kSamples;
      const double y = r.top + (r.bottom - r.top) * (j + 0.5) / kSamples;
      double u = (x - left) / dispW, v = (y - top) / dispH;
      if (tile) {
        u -= std::floor(u);
        v -= std::floor(v);
      }
      uint32_t c = img.solid;
      if (u >= 0 && u < 1 && v >= 0 && v < 1)
        c = img.px[static_cast<size_t>(static_cast<int>(v * img.h)) * img.w + static_cast<size_t>(u * img.w)];
      rs += (c >> 16) & 0xFF;
      gs += (c >> 8) & 0xFF;
      bs += c & 0xFF;
      ++n;
    }
  auto ch = [n](double v) { return static_cast<uint32_t>(std::lround(v / n)); };
  return (ch(rs) << 16) | (ch(gs) << 8) | ch(bs);
}

uint32_t glassColor(uint32_t page, uint32_t bg, float tint) {
  tint = std::clamp(tint, 0.f, 1.f);
  auto mix = [tint](uint32_t a, uint32_t b) {
    return static_cast<uint32_t>(std::lround(a * tint + b * (1.f - tint)));
  };
  return (mix((page >> 16) & 0xFF, (bg >> 16) & 0xFF) << 16) | (mix((page >> 8) & 0xFF, (bg >> 8) & 0xFF) << 8) |
         mix(page & 0xFF, bg & 0xFF);
}

namespace Wallpaper {

void reload() {
  WallpaperImage img;
  img.solid = toRgb(GetSysColor(COLOR_BACKGROUND));
  img.style = readStyle();
  wchar_t path[MAX_PATH] = {};
  if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0]) {
    const HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    if (!decode(path, img)) img.px.clear();
    if (SUCCEEDED(hr)) CoUninitialize();
  }
  g_image = std::move(img);
  ++g_generation;
}

const WallpaperImage& current() { return g_image; }
uint32_t generation() { return g_generation; }

}  // namespace Wallpaper
