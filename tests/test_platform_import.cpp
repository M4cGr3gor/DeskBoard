#include <windows.h>

#include <fstream>
#include <string>

#include "model/IcsTime.h"
#include "platform/FileAssoc.h"
#include "platform/Storage.h"
#include "platform/TimeZones.h"
#include "testlib.h"

namespace {
constexpr wchar_t kProg[] = L"DeskBoardTest.ics";  // nunca el ProgID real
constexpr wchar_t kExt[] = L".deskboardtest";       // nunca la extensión .ics real
}  // namespace

TEST(zona_de_windows_por_nombre) {
  const auto z = TimeZones::zoneByName(L"Romance Standard Time");
  CHECK(z.has_value());
  if (!z) return;
  CHECK_EQ(zoneOffsetAt(*z, {2026, 7, 1}, 600), 120);
  CHECK_EQ(zoneOffsetAt(*z, {2026, 12, 1}, 600), 60);
  CHECK_EQ(zoneOffsetAt(*z, {2026, 10, 30}, 570), 60);  // tras el último domingo de octubre
}

TEST(zona_iana_por_nombre) {
  const auto z = TimeZones::zoneByName(L"Europe/Madrid");
  CHECK(z && zoneOffsetAt(*z, {2026, 12, 1}, 600) == 60);
  const auto ny = TimeZones::zoneByName(L"America/New_York");
  CHECK(ny && zoneOffsetAt(*ny, {2026, 10, 28}, 600) == -240);
}

TEST(zona_sin_horario_de_verano_de_windows) {
  const auto z = TimeZones::zoneByName(L"India Standard Time");
  CHECK(z && zoneOffsetAt(*z, {2026, 7, 1}, 600) == 330 && zoneOffsetAt(*z, {2026, 1, 1}, 600) == 330);
}

TEST(zona_desconocida) {
  CHECK(!TimeZones::zoneByName(L"Zona/Inventada"));
  CHECK(!TimeZones::zoneByName(L""));
}

TEST(leer_archivo_limitado) {
  const std::wstring path = testlib::tempDir(L"lectura") + L"\\invitacion.ics";
  {
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    f << "0123456789";
  }
  bool tooBig = false;
  const auto ok = readSmallFile(path, 100, &tooBig);
  CHECK(ok && *ok == "0123456789" && !tooBig);
  CHECK(!readSmallFile(path, 5, &tooBig) && tooBig);
  CHECK(!readSmallFile(path + L".no", 100, &tooBig) && !tooBig);
  DeleteFileW(path.c_str());
}

TEST(asociacion_ics_de_prueba) {
  FileAssoc::setRegistered(false, L"", kProg, kExt);  // por si quedó de una ejecución anterior
  CHECK(!FileAssoc::isRegistered(kProg, kExt));
  CHECK(FileAssoc::setRegistered(true, L"C:\\x\\DeskBoard.exe", kProg, kExt));
  CHECK(FileAssoc::isRegistered(kProg, kExt));
  CHECK(FileAssoc::pointsTo(L"C:\\x\\DeskBoard.exe", kProg));
  CHECK(FileAssoc::pointsTo(L"c:\\X\\deskboard.exe", kProg));  // rutas sin distinguir mayúsculas
  CHECK(!FileAssoc::pointsTo(L"C:\\y\\DeskBoard.exe", kProg));
  CHECK(FileAssoc::setRegistered(false, L"", kProg, kExt));
  CHECK(!FileAssoc::isRegistered(kProg, kExt));
  CHECK(!FileAssoc::pointsTo(L"C:\\x\\DeskBoard.exe", kProg));
}
