#include "ui/Fonts.h"

#include <dwrite_3.h>
#include <wrl/client.h>

#include <algorithm>
#include <map>

#include "model/Widgets.h"
#include "ui/Renderer.h"

std::vector<FontOption> fontOptions(const std::vector<std::wstring>& customFonts) {
  std::vector<FontOption> out;
  Microsoft::WRL::ComPtr<IDWriteFontCollection> fonts;
  Renderer::get().dwrite()->GetSystemFontCollection(fonts.GetAddressOf(), FALSE);
  auto installed = [&](const wchar_t* family) {
    UINT32 index = 0;
    BOOL exists = FALSE;
    return fonts && SUCCEEDED(fonts->FindFamilyName(family, &index, &exists)) && exists;
  };
  for (const FontChoice& f : kFontChoices) {
    const bool has = installed(f.family);
    if (has || f.url || f.page)  // las demás, solo si están
      out.push_back({f.label, has, has ? nullptr : f.url, has ? nullptr : f.page});
  }
  for (const std::wstring& c : customFonts)
    if (fontIndex(c) < 0 && installed(c.c_str())) out.push_back({c, true, nullptr});
  // Primero las instaladas; detrás, el catálogo por descargar.
  std::stable_partition(out.begin(), out.end(), [](const FontOption& o) { return o.installed; });
  return out;
}

namespace {
struct Preview {
  std::wstring file;
  Microsoft::WRL::ComPtr<IDWriteFontCollection1> fonts;
};
std::map<std::wstring, Preview>& previews() {
  static std::map<std::wstring, Preview> p;
  return p;
}
}  // namespace

bool setFontPreview(const std::wstring& label, const std::wstring& path) {
  using Microsoft::WRL::ComPtr;
  ComPtr<IDWriteFactory5> f;
  ComPtr<IDWriteFontFile> file;
  ComPtr<IDWriteFontSetBuilder1> builder;
  ComPtr<IDWriteFontSet> set;
  Preview p{path, nullptr};
  if (FAILED(Renderer::get().dwrite()->QueryInterface(IID_PPV_ARGS(f.GetAddressOf()))) ||
      FAILED(f->CreateFontFileReference(path.c_str(), nullptr, file.GetAddressOf())) ||
      FAILED(f->CreateFontSetBuilder(builder.GetAddressOf())) || FAILED(builder->AddFontFile(file.Get())) ||
      FAILED(builder->CreateFontSet(set.GetAddressOf())) || set->GetFontCount() == 0 ||
      FAILED(f->CreateFontCollectionFromFontSet(set.Get(), p.fonts.GetAddressOf())))
    return false;
  dropFontPreview(label);
  previews()[label] = std::move(p);
  return true;
}

const std::wstring* fontPreviewFile(const std::wstring& label) {
  const auto it = previews().find(label);
  return it == previews().end() ? nullptr : &it->second.file;
}

void dropFontPreview(const std::wstring& label) {
  const auto it = previews().find(label);
  if (it == previews().end()) return;
  const std::wstring file = it->second.file;
  previews().erase(it);  // suelta el archivo (DirectWrite lo tenía abierto) antes de borrarlo
  DeleteFileW(file.c_str());
}

void clearFontPreviews() {
  while (!previews().empty()) dropFontPreview(previews().begin()->first);
}

void applyFont(IDWriteTextLayout* l, const std::wstring& label, DWRITE_TEXT_RANGE range, int weightOverride) {
  if (!l || label.empty()) return;
  const int i = fontIndex(label);
  if (i < 0) {  // añadida desde un archivo: el nombre es la familia
    l->SetFontFamilyName(label.c_str(), range);
    if (weightOverride > 0) l->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(weightOverride), range);
    return;
  }
  const FontChoice& f = kFontChoices[static_cast<size_t>(i)];
  if (const auto it = previews().find(label); it != previews().end()) l->SetFontCollection(it->second.fonts.Get(), range);
  l->SetFontFamilyName(f.family, range);
  l->SetFontWeight(static_cast<DWRITE_FONT_WEIGHT>(weightOverride > 0 ? weightOverride : f.weight), range);
  if (f.condensed) l->SetFontStretch(DWRITE_FONT_STRETCH_CONDENSED, range);
}
