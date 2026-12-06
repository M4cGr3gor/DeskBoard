#include "testlib.h"

int main() {
  int failedCases = 0;
  for (auto& c : testlib::cases()) {
    const int before = testlib::failures();
    c.fn();
    if (testlib::failures() != before) {
      std::printf("[FALLA] %s\n", c.name);
      ++failedCases;
    }
  }
  testlib::removeTempRoot();  // también si algo falla: no se acumulan carpetas en %TEMP%
  if (failedCases) {
    std::printf("%d de %zu pruebas fallan\n", failedCases, testlib::cases().size());
    return 1;
  }
  std::printf("%zu pruebas OK\n", testlib::cases().size());
  return 0;
}
