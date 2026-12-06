#include "platform/Autostart.h"

#include <windows.h>

namespace {
constexpr wchar_t kRunKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
}

namespace Autostart {

bool isEnabled(const wchar_t* valueName) {
  DWORD size = 0;
  return RegGetValueW(HKEY_CURRENT_USER, kRunKey, valueName, RRF_RT_REG_SZ, nullptr, nullptr, &size) == ERROR_SUCCESS;
}

bool pointsTo(const std::wstring& exePath, const wchar_t* valueName) {
  wchar_t buf[MAX_PATH + 3] = {};
  DWORD size = sizeof buf;
  if (RegGetValueW(HKEY_CURRENT_USER, kRunKey, valueName, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
    return false;
  const std::wstring quoted = L"\"" + exePath + L"\"";
  return CompareStringOrdinal(buf, -1, quoted.c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool setEnabled(bool on, const std::wstring& exePath, const wchar_t* valueName) {
  HKEY key = nullptr;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, kRunKey, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &key, nullptr) !=
      ERROR_SUCCESS)
    return false;
  LSTATUS st;
  if (on) {
    const std::wstring quoted = L"\"" + exePath + L"\"";
    st = RegSetValueExW(key, valueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(quoted.c_str()),
                        static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t)));
  } else {
    st = RegDeleteValueW(key, valueName);
    if (st == ERROR_FILE_NOT_FOUND) st = ERROR_SUCCESS;
  }
  RegCloseKey(key);
  return st == ERROR_SUCCESS;
}

}  // namespace Autostart
