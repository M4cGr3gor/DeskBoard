#include "platform/Storage.h"

#include <windows.h>

#include <cstdio>

#include "model/Json.h"
#include "model/Serialize.h"

// Definida más abajo; deja constancia de los fallos de guardado en errores.log.
void logSaveError(const std::wstring& dir, const char* step, DWORD err);

namespace {

constexpr int kBusyRetries = 30;   // hasta ~3 s si otro programa (copias, sincronización) tiene el archivo abierto
constexpr DWORD kBusyWaitMs = 100;

// nullopt si no existe o no se puede leer (también si seguía bloqueado por otro programa tras reintentar).
std::optional<std::string> readFile(const std::wstring& path) {
  HANDLE f = INVALID_HANDLE_VALUE;
  for (int i = 0; i <= kBusyRetries; ++i) {
    f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                    OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f != INVALID_HANDLE_VALUE) break;
    const DWORD err = GetLastError();
    if (err != ERROR_SHARING_VIOLATION && err != ERROR_LOCK_VIOLATION) break;
    if (i == kBusyRetries) break;
    Sleep(kBusyWaitMs);
  }
  if (f == INVALID_HANDLE_VALUE) return std::nullopt;
  LARGE_INTEGER size{};
  std::optional<std::string> out;
  if (GetFileSizeEx(f, &size) && size.QuadPart < 64LL * 1024 * 1024) {
    std::string data(static_cast<size_t>(size.QuadPart), '\0');
    DWORD read = 0;
    if (ReadFile(f, data.data(), static_cast<DWORD>(data.size()), &read, nullptr) && read == data.size())
      out = std::move(data);
  }
  CloseHandle(f);
  return out;
}

bool writeFileDurable(const std::wstring& path, const std::string& data) {
  HANDLE f = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD written = 0;
  const bool ok = WriteFile(f, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                  written == data.size() && FlushFileBuffers(f);
  CloseHandle(f);
  return ok;
}

bool fileExists(const std::wstring& path) {
  return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

// name.tmp + FlushFileBuffers; ReplaceFileW(name, tmp, name.bak) o MoveFileExW la primera vez.
bool saveAtomic(const std::wstring& dir, const wchar_t* name, const std::string& data) {
  const std::wstring main = dir + L"\\" + name, tmp = main + L".tmp", bak = main + L".bak";
  const std::string n = toUtf8(name);
  if (!writeFileDurable(tmp, data)) {
    logSaveError(dir, ("escribir " + n + ".tmp").c_str(), GetLastError());
    return false;
  }
  if (fileExists(main)) {
    if (ReplaceFileW(main.c_str(), tmp.c_str(), bak.c_str(), REPLACEFILE_IGNORE_MERGE_ERRORS, nullptr, nullptr))
      return true;
    logSaveError(dir, ("ReplaceFileW " + n).c_str(), GetLastError());
    if (fileExists(main) && !CopyFileW(main.c_str(), bak.c_str(), FALSE))
      logSaveError(dir, ("CopyFileW " + n + ".bak").c_str(), GetLastError());
  }
  if (MoveFileExW(tmp.c_str(), main.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) return true;
  logSaveError(dir, ("MoveFileExW " + n).c_str(), GetLastError());
  return false;
}

// name; si falta o está corrupto -> lo aparta como name.corrupt y prueba name.bak; si no, T{}.
template <class T, class Parse>
T loadWithBackup(const std::wstring& dir, const wchar_t* name, Parse parse, bool* unreadable) {
  const std::wstring main = dir + L"\\" + name, bak = main + L".bak", corrupt = main + L".corrupt";
  if (unreadable) *unreadable = false;
  if (auto data = readFile(main)) {
    if (auto s = parse(*data)) return *s;
    // Solo se aparta si se pudo leer y no es válido; un archivo bloqueado o ilegible no está "corrupto".
    MoveFileExW(main.c_str(), corrupt.c_str(), MOVEFILE_REPLACE_EXISTING);
  } else if (fileExists(main)) {  // existe pero sigue bloqueado: ni el .bak ni vacío (se machacaría al guardar)
    if (unreadable) *unreadable = true;
    return T{};
  }
  if (auto data = readFile(bak))
    if (auto s = parse(*data)) return *s;
  return T{};
}

}  // namespace

std::wstring appDataPath(const wchar_t* name) {
  wchar_t buf[MAX_PATH];
  const DWORD n = GetEnvironmentVariableW(L"APPDATA", buf, MAX_PATH);
  const std::wstring dir = (n > 0 && n < MAX_PATH) ? std::wstring(buf) : std::wstring(L".");
  return dir + L"\\" + name;
}

std::wstring defaultDataDir() {
  std::wstring dir = appDataPath(L"DeskBoard");
  CreateDirectoryW(dir.c_str(), nullptr);
  return dir;
}

// Solo se escribe cuando algo falla: deja constancia de qué paso del guardado falló y con qué código.
void logSaveError(const std::wstring& dir, const char* step, DWORD err) {
  SYSTEMTIME t;
  GetLocalTime(&t);
  char line[160];
  const int n = sprintf_s(line, "%04u-%02u-%02u %02u:%02u:%02u.%03u %s error=%lu\r\n", t.wYear, t.wMonth, t.wDay,
                          t.wHour, t.wMinute, t.wSecond, t.wMilliseconds, step, err);
  HANDLE f = CreateFileW((dir + L"\\errores.log").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS,
                         FILE_ATTRIBUTE_NORMAL, nullptr);
  if (f == INVALID_HANDLE_VALUE) return;
  DWORD written = 0;
  WriteFile(f, line, static_cast<DWORD>(n), &written, nullptr);
  CloseHandle(f);
}

bool saveState(const std::wstring& dir, const AppState& s) { return saveAtomic(dir, L"notas.json", serialize(s)); }

AppState loadState(const std::wstring& dir, bool* unreadable) {
  return loadWithBackup<AppState>(dir, L"notas.json", [](const std::string& d) { return deserialize(d); },
                                  unreadable);
}

bool saveEvents(const std::wstring& dir, const EventStore& s) {
  return saveAtomic(dir, L"eventos.json", serializeEvents(s));
}

EventStore loadEvents(const std::wstring& dir, bool* unreadable) {
  return loadWithBackup<EventStore>(dir, L"eventos.json", [](const std::string& d) { return deserializeEvents(d); },
                                    unreadable);
}

std::optional<std::string> readSmallFile(const std::wstring& path, size_t maxBytes, bool* tooBig) {
  if (tooBig) *tooBig = false;
  WIN32_FILE_ATTRIBUTE_DATA info{};
  if (!GetFileAttributesExW(path.c_str(), GetFileExInfoStandard, &info)) return std::nullopt;
  const unsigned long long size = (static_cast<unsigned long long>(info.nFileSizeHigh) << 32) | info.nFileSizeLow;
  if (size > maxBytes) {
    if (tooBig) *tooBig = true;
    return std::nullopt;
  }
  return readFile(path);
}
