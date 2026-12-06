#include "ui/FontInstaller.h"

#include <dwrite_3.h>
#include <shlobj.h>
#include <winhttp.h>
#include <wrl/client.h>

#include <algorithm>
#include <thread>
#include <vector>

#include "ui/Renderer.h"

using Microsoft::WRL::ComPtr;

namespace {

constexpr DWORD kMaxFontBytes = 20 * 1024 * 1024;

std::wstring firstString(IDWriteLocalizedStrings* s) {
  if (!s || s->GetCount() == 0) return L"";
  UINT32 index = 0;
  BOOL exists = FALSE;
  if (FAILED(s->FindLocaleName(L"en-us", &index, &exists)) || !exists) index = 0;
  UINT32 len = 0;
  if (FAILED(s->GetStringLength(index, &len))) return L"";
  std::wstring out(len + 1, L'\0');
  if (FAILED(s->GetString(index, out.data(), len + 1))) return L"";
  out.resize(len);
  return out;
}

// Descarga a un archivo temporal (solo https://host/ruta). Ruta del archivo, o vacía si falla.
std::wstring fetch(const std::wstring& url) {
  const std::wstring prefix = L"https://";
  if (url.rfind(prefix, 0) != 0) return L"";
  const size_t slash = url.find(L'/', prefix.size());
  if (slash == std::wstring::npos) return L"";
  const std::wstring host = url.substr(prefix.size(), slash - prefix.size()), path = url.substr(slash);
  std::vector<char> data;
  bool ok = false;
  HINTERNET session = WinHttpOpen(L"DeskBoard", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME,
                                  WINHTTP_NO_PROXY_BYPASS, 0);
  HINTERNET connect = session ? WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
  HINTERNET request = connect ? WinHttpOpenRequest(connect, L"GET", path.c_str(), nullptr, WINHTTP_NO_REFERER,
                                                   WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                              : nullptr;
  if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
      WinHttpReceiveResponse(request, nullptr)) {
    DWORD status = 0, size = sizeof status;
    WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                        &status, &size, WINHTTP_NO_HEADER_INDEX);
    if (status == 200) {
      ok = true;
      for (;;) {
        DWORD avail = 0;
        if (!WinHttpQueryDataAvailable(request, &avail)) {
          ok = false;
          break;
        }
        if (avail == 0) break;
        if (data.size() + avail > kMaxFontBytes) {
          ok = false;
          break;
        }
        const size_t at = data.size();
        data.resize(at + avail);
        DWORD read = 0;
        if (!WinHttpReadData(request, data.data() + at, avail, &read)) {
          ok = false;
          break;
        }
        data.resize(at + read);
      }
    }
  }
  if (request) WinHttpCloseHandle(request);
  if (connect) WinHttpCloseHandle(connect);
  if (session) WinHttpCloseHandle(session);
  if (!ok || data.empty()) return L"";
  wchar_t dir[MAX_PATH], file[MAX_PATH];
  GetTempPathW(MAX_PATH, dir);
  if (!GetTempFileNameW(dir, L"dbf", 0, file)) return L"";
  std::wstring out = file;
  const size_t dot = path.find_last_of(L'.');
  const std::wstring ext = dot == std::wstring::npos ? L".ttf" : path.substr(dot);
  const std::wstring named = out + ext;  // la extensión cuenta para Windows (.ttf / .otf)
  DeleteFileW(out.c_str());
  HANDLE h = CreateFileW(named.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
  if (h == INVALID_HANDLE_VALUE) return L"";
  DWORD written = 0;
  const bool wrote = WriteFile(h, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                     written == data.size();
  CloseHandle(h);
  if (!wrote) {
    DeleteFileW(named.c_str());
    return L"";
  }
  return named;
}

bool isFontFile(const std::wstring& name) {
  const size_t dot = name.find_last_of(L'.');
  if (dot == std::wstring::npos) return false;
  const std::wstring ext = name.substr(dot);
  return _wcsicmp(ext.c_str(), L".ttf") == 0 || _wcsicmp(ext.c_str(), L".otf") == 0;
}

// Archivos de fuente bajo `dir` (subcarpetas incluidas; no las de macOS "__MACOSX").
void collectFonts(const std::wstring& dir, std::vector<std::wstring>& out) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h == INVALID_HANDLE_VALUE) return;
  do {
    const std::wstring name = fd.cFileName;
    if (name == L"." || name == L".." || name == L"__MACOSX") continue;
    if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) collectFonts(dir + L"\\" + name, out);
    else if (isFontFile(name)) out.push_back(dir + L"\\" + name);
  } while (FindNextFileW(h, &fd));
  FindClose(h);
}

void removeTree(const std::wstring& dir) {
  WIN32_FIND_DATAW fd;
  HANDLE h = FindFirstFileW((dir + L"\\*").c_str(), &fd);
  if (h != INVALID_HANDLE_VALUE) {
    do {
      const std::wstring name = fd.cFileName;
      if (name == L"." || name == L"..") continue;
      const std::wstring path = dir + L"\\" + name;
      if ((fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
        removeTree(path);
      else {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        DeleteFileW(path.c_str());
      }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
  }
  RemoveDirectoryW(dir.c_str());
}

}  // namespace

namespace FontInstaller {

std::wstring familyOf(const std::wstring& path) {
  ComPtr<IDWriteFactory3> f;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_ISOLATED, __uuidof(IDWriteFactory3),
                                 reinterpret_cast<IUnknown**>(f.GetAddressOf()))))
    return L"";
  ComPtr<IDWriteFontFile> file;
  ComPtr<IDWriteFontSetBuilder> builder;
  ComPtr<IDWriteFontSetBuilder1> builder1;
  ComPtr<IDWriteFontSet> set;
  if (FAILED(f->CreateFontFileReference(path.c_str(), nullptr, file.GetAddressOf())) ||
      FAILED(f->CreateFontSetBuilder(builder.GetAddressOf())) || FAILED(builder.As(&builder1)) ||
      FAILED(builder1->AddFontFile(file.Get())) || FAILED(builder1->CreateFontSet(set.GetAddressOf())) ||
      set->GetFontCount() == 0)
    return L"";
  ComPtr<IDWriteLocalizedStrings> names;
  BOOL exists = FALSE;
  if (FAILED(set->GetPropertyValues(0, DWRITE_FONT_PROPERTY_ID_WEIGHT_STRETCH_STYLE_FAMILY_NAME, &exists,
                                    names.GetAddressOf())) ||
      !exists)
    return L"";
  return firstString(names.Get());
}

std::wstring install(const std::wstring& path) {
  const std::wstring family = familyOf(path);
  if (family.empty()) return L"";
  PWSTR local = nullptr;
  if (FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local))) return L"";
  std::wstring dir = std::wstring(local) + L"\\Microsoft\\Windows\\Fonts";
  CoTaskMemFree(local);
  SHCreateDirectoryExW(nullptr, dir.c_str(), nullptr);
  // Nombre del archivo: el de la familia (sin caracteres raros) y la extensión original.
  std::wstring name = family;
  for (wchar_t& c : name)
    if (!iswalnum(c)) c = L'_';
  const size_t dot = path.find_last_of(L'.');
  const std::wstring target = dir + L"\\" + name + (dot == std::wstring::npos ? L".ttf" : path.substr(dot));
  // Si ya estaba instalada, Windows tiene el archivo abierto y no se puede sobrescribir: vale el que hay.
  if (!CopyFileW(path.c_str(), target.c_str(), FALSE) && GetFileAttributesW(target.c_str()) == INVALID_FILE_ATTRIBUTES)
    return L"";
  const std::wstring value = family + L" (TrueType)";
  RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows NT\\CurrentVersion\\Fonts", value.c_str(), REG_SZ,
                  target.c_str(), static_cast<DWORD>((target.size() + 1) * sizeof(wchar_t)));
  AddFontResourceW(target.c_str());
  SendMessageTimeoutW(HWND_BROADCAST, WM_FONTCHANGE, 0, 0, SMTO_ABORTIFHUNG, 1000, nullptr);
  return family;
}

void download(const std::wstring& url, HWND wnd, UINT msg, WPARAM tag) {
  std::thread([url, wnd, msg, tag] {
    auto* result = new std::wstring(fetch(url));
    if (!PostMessageW(wnd, msg, tag, reinterpret_cast<LPARAM>(result))) {
      if (!result->empty()) DeleteFileW(result->c_str());
      delete result;
    }
  }).detach();
}

std::wstring installFromZip(const std::wstring& zip) {
  wchar_t tmp[MAX_PATH], sys[MAX_PATH];
  GetTempPathW(MAX_PATH, tmp);
  GetSystemDirectoryW(sys, MAX_PATH);
  const std::wstring dir = std::wstring(tmp) + L"DeskBoardZip" + std::to_wstring(GetTickCount64());
  if (!CreateDirectoryW(dir.c_str(), nullptr)) return L"";
  // tar.exe (de Windows 10 en adelante) abre los .zip; se espera como mucho 15 s.
  std::wstring cmd = L"\"" + std::wstring(sys) + L"\\tar.exe\" -xf \"" + zip + L"\" -C \"" + dir + L"\"";
  STARTUPINFOW si{sizeof si};
  PROCESS_INFORMATION pi{};
  std::wstring family;
  if (CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    std::vector<std::wstring> found;
    collectFonts(dir, found);
    std::stable_partition(found.begin(), found.end(),
                          [](const std::wstring& f) { return f.find(L"Regular") != std::wstring::npos; });
    for (const std::wstring& f : found)
      if (!(family = install(f)).empty()) break;
  }
  removeTree(dir);
  return family;
}

void refresh() {
  ComPtr<IDWriteFontCollection> fonts;
  Renderer::get().dwrite()->GetSystemFontCollection(fonts.GetAddressOf(), TRUE);
  Renderer::release();  // los formatos de texto se rehacen con las fuentes nuevas
}

}  // namespace FontInstaller
