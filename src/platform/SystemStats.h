#pragma once
// Lecturas baratas del sistema para el monitor: CPU (GetSystemTimes), memoria (GlobalMemoryStatusEx), actividad del
// disco C: (IOCTL_DISK_PERFORMANCE), red (GetIfTable2, de iphlpapi.dll cargada solo mientras hay monitor) y espacio
// libre de las unidades elegidas y, si se piden, los procesos que más gastan (una sola llamada a
// NtQuerySystemInformation). Sin contadores PDH. Cada lectura compara con la anterior.
#include <windows.h>

#include <cstdint>
#include <string>
#include <vector>

#include "model/Widgets.h"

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
  bool processes = false;               // se midieron los procesos en esta lectura
  TopProcesses top;                     // los 3 que más CPU y memoria gastan (CPU vacía en la primera medida)
};

// Para el popup de un proceso: ruta del ejecutable y su descripción ("Google Chrome"). Vacías si Windows no las da
// (procesos protegidos o del sistema) o si el pid ya es de otro programa (expectedName no coincide).
struct ProcessDetails {
  std::wstring path, description;
};

class SystemStats {
 public:
  SystemStats();
  ~SystemStats();
  SystemStats(const SystemStats&) = delete;
  SystemStats& operator=(const SystemStats&) = delete;
  // La primera lectura de CPU, disco y red da 0 (no hay anterior). processes: medir también los procesos; su CPU
  // es la media desde la última vez que se midieron (aunque haya lecturas sin procesos entre medias).
  SystemSample sample(const std::wstring& drives, bool processes = false);
  void forgetProcesses();  // opción apagada: suelta la medida anterior
  static std::wstring availableDrives();
  // Solo al pasar el ratón por un proceso: abre el proceso y lee la versión del archivo (version.dll se carga y
  // se suelta en la llamada).
  static ProcessDetails processDetails(uint32_t pid, const std::wstring& expectedName);          // letras de los discos fijos y extraíbles conectados

 private:
  bool netTotals(uint64_t& in, uint64_t& out);
  void sampleProcesses(SystemSample&, uint64_t totalDelta);

  uint64_t idle_ = 0, kernel_ = 0, user_ = 0;
  HANDLE volume_ = INVALID_HANDLE_VALUE;
  int64_t diskIdle_ = 0, diskQuery_ = 0;
  HMODULE iphlp_ = nullptr;
  void* getIfTable2_ = nullptr;
  void* freeMibTable_ = nullptr;
  uint64_t netIn_ = 0, netOut_ = 0;
  ULONGLONG netTime_ = 0;
  bool first_ = true;
  void* ntQuery_ = nullptr;             // NtQuerySystemInformation
  std::vector<ProcessTime> procPrev_;   // medida anterior de los procesos (vacía con la opción apagada)
  uint64_t procElapsed_ = 0;            // tiempo de CPU del equipo desde esa medida
  ULONG procBytes_ = 0;                 // lo que ocupó la última respuesta: así casi siempre basta una llamada
};
