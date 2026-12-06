#include <windows.h>

#include "app/App.h"

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE, PWSTR, int) {
  App app;
  return app.run(inst, GetCommandLineW());
}
