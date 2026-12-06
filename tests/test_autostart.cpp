#include <windows.h>

#include "platform/Autostart.h"
#include "testlib.h"

namespace {
constexpr wchar_t kTestValue[] = L"DeskBoardTest";  // nunca toca la entrada real "DeskBoard"

std::wstring readRunValue(const wchar_t* name) {
  wchar_t buf[512] = {};
  DWORD size = sizeof buf;
  if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", name, RRF_RT_REG_SZ,
                   nullptr, buf, &size) != ERROR_SUCCESS)
    return L"";
  return buf;
}
}  // namespace

TEST(autostart_activa_y_desactiva) {
  const bool before = Autostart::isEnabled(kTestValue);
  CHECK(Autostart::setEnabled(true, L"C:\\x\\DeskBoard.exe", kTestValue));
  CHECK(Autostart::isEnabled(kTestValue));
  CHECK(readRunValue(kTestValue) == L"\"C:\\x\\DeskBoard.exe\"");
  CHECK(Autostart::setEnabled(false, L"C:\\x\\DeskBoard.exe", kTestValue));
  CHECK(!Autostart::isEnabled(kTestValue));
  CHECK(readRunValue(kTestValue).empty());
  CHECK(!before);
}

TEST(autostart_detecta_exe_movido) {
  CHECK(Autostart::setEnabled(true, L"C:\\viejo\\DeskBoard.exe", kTestValue));
  CHECK(Autostart::pointsTo(L"C:\\viejo\\DeskBoard.exe", kTestValue));
  CHECK(Autostart::pointsTo(L"c:\\VIEJO\\deskboard.exe", kTestValue));  // rutas de Windows sin distinguir mayúsculas
  CHECK(!Autostart::pointsTo(L"C:\\nuevo\\DeskBoard.exe", kTestValue));
  CHECK(Autostart::setEnabled(false, L"", kTestValue));
  CHECK(!Autostart::pointsTo(L"C:\\viejo\\DeskBoard.exe", kTestValue));
}
