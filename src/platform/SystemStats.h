#pragma once
// Lecturas baratas del sistema para el monitor: CPU (GetSystemTimes), memoria (GlobalMemoryStatusEx), actividad del
// disco C: (IOCTL_DISK_PERFORMANCE), red (GetIfTable2, de iphlpapi.dll cargada solo mientras hay monitor) y espacio
// libre de las unidades elegidas. Sin contadores PDH. Cada lectura compara con la anterior.
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

struct DriveSpace {
  wchar_t letter = L'C';
  uint64_t free = 0, total = 0;  // total 0: la unidad no está (desconectada, sin disco…)
};

struct SystemSample {
  int cpu = 0;                          // %
  int mem = 0;                          // %
  uint64_t memUsed = 0, memTotal = 0;   // bytes
  int disk = -1;                        // % de actividad de C:; -1 si no se puede leer
  uint64_t netDown = 0, netUp = 0;      // bits por segundo
  std::vector<DriveSpace> drives;       // bytes, en el orden elegido
};

class SystemStats {
 public:
  SystemStats();
  ~SystemStats();
  SystemStats(const SystemStats&) = delete;
  SystemStats& operator=(const SystemStats&) = delete;
  SystemSample sample(const std::wstring& drives);  // la primera lectura de CPU, disco y red da 0 (no hay anterior)
  static std::wstring availableDrives();          // letras de los discos fijos y extraíbles conectados

 private:
  bool netTotals(uint64_t& in, uint64_t& out);

  uint64_t idle_ = 0, kernel_ = 0, user_ = 0;
  HANDLE volume_ = INVALID_HANDLE_VALUE;
  int64_t diskIdle_ = 0, diskQuery_ = 0;
  HMODULE iphlp_ = nullptr;
  void* getIfTable2_ = nullptr;
  void* freeMibTable_ = nullptr;
  uint64_t netIn_ = 0, netOut_ = 0;
  ULONGLONG netTime_ = 0;
  bool first_ = true;
};
