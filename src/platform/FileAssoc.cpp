#include "platform/FileAssoc.h"

#include <windows.h>
#include <shlobj.h>

namespace {

const std::wstring kClasses = L"Software\\Classes\\";

std::wstring command(const std::wstring& exe) { return L"\"" + exe + L"\" \"%1\""; }

bool setString(const std::wstring& key, const wchar_t* name, const std::wstring& value) {
  return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(),
                         static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
}

}  // namespace

namespace FileAssoc {

bool isRegistered(const wchar_t* progId, const wchar_t* ext) {
  const std::wstring cmdKey = kClasses + progId + L"\\shell\\open\\command";
  const std::wstring withKey = kClasses + ext + L"\\OpenWithProgids";
  DWORD size = 0;
  return RegGetValueW(HKEY_CURRENT_USER, cmdKey.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &size) ==
             ERROR_SUCCESS &&
         RegGetValueW(HKEY_CURRENT_USER, withKey.c_str(), progId, RRF_RT_ANY, nullptr, nullptr, &size) == ERROR_SUCCESS;
}

bool pointsTo(const std::wstring& exePath, const wchar_t* progId) {
  const std::wstring cmdKey = kClasses + progId + L"\\shell\\open\\command";
  wchar_t buf[MAX_PATH + 16] = {};
  DWORD size = sizeof buf;
  if (RegGetValueW(HKEY_CURRENT_USER, cmdKey.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, buf, &size) != ERROR_SUCCESS)
    return false;
  return CompareStringOrdinal(buf, -1, command(exePath).c_str(), -1, TRUE) == CSTR_EQUAL;
}

bool setRegistered(bool on, const std::wstring& exePath, const wchar_t* progId, const wchar_t* ext) {
  const std::wstring prog = kClasses + progId;
  const std::wstring withKey = kClasses + ext + L"\\OpenWithProgids";
  bool ok = true;
  if (on) {
    ok = setString(prog, nullptr, L"Invitación de calendario") &&
         setString(prog + L"\\DefaultIcon", nullptr, L"\"" + exePath + L"\",0") &&
         setString(prog + L"\\shell\\open\\command", nullptr, command(exePath)) &&
         RegSetKeyValueW(HKEY_CURRENT_USER, withKey.c_str(), progId, REG_NONE, nullptr, 0) == ERROR_SUCCESS;
  } else {
    const LSTATUS a = RegDeleteTreeW(HKEY_CURRENT_USER, prog.c_str());
    const LSTATUS b = RegDeleteKeyValueW(HKEY_CURRENT_USER, withKey.c_str(), progId);
    ok = (a == ERROR_SUCCESS || a == ERROR_FILE_NOT_FOUND) && (b == ERROR_SUCCESS || b == ERROR_FILE_NOT_FOUND);
  }
  SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);  // el Explorador relee "Abrir con"
  return ok;
}

}  // namespace FileAssoc
