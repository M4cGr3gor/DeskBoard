#pragma once
// Mini arnés de pruebas: TEST(nombre) { CHECK(...); CHECK_EQ(a, b); }
#include <process.h>

#include <cstdio>
#include <filesystem>
#include <functional>
#include <string>
#include <system_error>
#include <vector>

namespace testlib {
struct Case { const char* name; std::function<void()> fn; };
inline std::vector<Case>& cases() { static std::vector<Case> v; return v; }
inline int& failures() { static int n = 0; return n; }
struct Registrar { Registrar(const char* n, std::function<void()> f) { cases().push_back({n, std::move(f)}); } };
inline void fail(const char* file, int line, const char* expr) {
  std::printf("  FALLO %s:%d: %s\n", file, line, expr);
  ++failures();
}

// Carpeta temporal de esta ejecución (%TEMP%\deskboard_pruebas_<pid>): main la borra al terminar.
inline const std::filesystem::path& tempRoot() {
  static const std::filesystem::path root =
      std::filesystem::temp_directory_path() / ("deskboard_pruebas_" + std::to_string(_getpid()));
  return root;
}
// Subcarpeta con ese nombre (creada si falta).
inline std::wstring tempDir(const std::wstring& name) {
  const std::filesystem::path d = tempRoot() / name;
  std::error_code ec;
  std::filesystem::create_directories(d, ec);
  return d.wstring();
}
inline void removeTempRoot() {
  std::error_code ec;
  std::filesystem::remove_all(tempRoot(), ec);
}
}  // namespace testlib

#define TEST_CAT2(a, b) a##b
#define TEST_CAT(a, b) TEST_CAT2(a, b)
#define TEST(name)                                                                   \
  static void name();                                                                \
  static testlib::Registrar TEST_CAT(reg_, name)(#name, name);                       \
  static void name()
#define CHECK(expr) \
  do { if (!(expr)) testlib::fail(__FILE__, __LINE__, #expr); } while (0)
#define CHECK_EQ(a, b) \
  do { if (!((a) == (b))) testlib::fail(__FILE__, __LINE__, #a " == " #b); } while (0)
