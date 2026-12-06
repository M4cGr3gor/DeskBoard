// winsock2.h, ws2ipdef.h e iphlpapi.h antes que windows.h (lo incluye SystemStats.h): si no, netioapi.h no compila.
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>

#include "platform/SystemStats.h"

#include <winioctl.h>

#include "model/Widgets.h"

namespace {

uint64_t ft(const FILETIME& f) { return (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

using GetIfTable2Fn = DWORD(WINAPI*)(PMIB_IF_TABLE2*);
using FreeMibTableFn = VOID(WINAPI*)(PVOID);

}  // namespace

SystemStats::SystemStats() {
  // Volumen C: sin permisos de lectura: basta para IOCTL_DISK_PERFORMANCE.
  volume_ = CreateFileW(L"\\\\.\\C:", 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  iphlp_ = LoadLibraryExW(L"iphlpapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (iphlp_) {
    getIfTable2_ = reinterpret_cast<void*>(GetProcAddress(iphlp_, "GetIfTable2"));
    freeMibTable_ = reinterpret_cast<void*>(GetProcAddress(iphlp_, "FreeMibTable"));
  }
}

SystemStats::~SystemStats() {
  if (volume_ != INVALID_HANDLE_VALUE) CloseHandle(volume_);
  if (iphlp_) FreeLibrary(iphlp_);
}

// Suma de lo recibido y enviado por las interfaces físicas activas (sin la de bucle ni los filtros).
bool SystemStats::netTotals(uint64_t& in, uint64_t& out) {
  if (!getIfTable2_ || !freeMibTable_) return false;
  PMIB_IF_TABLE2 table = nullptr;
  if (reinterpret_cast<GetIfTable2Fn>(getIfTable2_)(&table) != NO_ERROR || !table) return false;
  in = out = 0;
  for (ULONG i = 0; i < table->NumEntries; ++i) {
    const MIB_IF_ROW2& r = table->Table[i];
    if (r.OperStatus != IfOperStatusUp || r.Type == IF_TYPE_SOFTWARE_LOOPBACK) continue;
    if (!r.InterfaceAndOperStatusFlags.HardwareInterface || r.InterfaceAndOperStatusFlags.FilterInterface) continue;
    in += r.InOctets;
    out += r.OutOctets;
  }
  reinterpret_cast<FreeMibTableFn>(freeMibTable_)(table);
  return true;
}

std::wstring SystemStats::availableDrives() {
  std::wstring out;
  const DWORD mask = GetLogicalDrives();
  for (int i = 0; i < 26; ++i) {
    if (!(mask & (1u << i))) continue;
    const wchar_t root[4] = {static_cast<wchar_t>(L'A' + i), L':', L'\\', 0};
    const UINT type = GetDriveTypeW(root);
    if (type == DRIVE_FIXED || type == DRIVE_REMOVABLE) out += root[0];
  }
  return out;
}

SystemSample SystemStats::sample(const std::wstring& drives) {
  SystemSample s;
  FILETIME fi, fk, fu;
  if (GetSystemTimes(&fi, &fk, &fu)) {
    const uint64_t idle = ft(fi), kernel = ft(fk), user = ft(fu);  // el tiempo de núcleo incluye el inactivo
    if (!first_) s.cpu = busyPercent(idle - idle_, (kernel - kernel_) + (user - user_));
    idle_ = idle;
    kernel_ = kernel;
    user_ = user;
  }
  MEMORYSTATUSEX m{sizeof m};
  if (GlobalMemoryStatusEx(&m)) {
    s.mem = static_cast<int>(m.dwMemoryLoad);
    s.memTotal = m.ullTotalPhys;
    s.memUsed = m.ullTotalPhys - m.ullAvailPhys;
  }
  if (volume_ != INVALID_HANDLE_VALUE) {
    DISK_PERFORMANCE p{};
    DWORD got = 0;
    if (DeviceIoControl(volume_, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &got, nullptr)) {
      const int64_t idle = p.IdleTime.QuadPart, query = p.QueryTime.QuadPart;
      s.disk = first_ ? 0 : busyPercent(static_cast<uint64_t>(idle - diskIdle_), static_cast<uint64_t>(query - diskQuery_));
      diskIdle_ = idle;
      diskQuery_ = query;
    }
  }
  uint64_t in = 0, out = 0;
  const ULONGLONG now = GetTickCount64();
  if (netTotals(in, out)) {
    const ULONGLONG ms = now - netTime_;
    if (!first_ && ms > 0 && in >= netIn_ && out >= netOut_) {
      s.netDown = (in - netIn_) * 8 * 1000 / ms;
      s.netUp = (out - netOut_) * 8 * 1000 / ms;
    }
    netIn_ = in;
    netOut_ = out;
    netTime_ = now;
  }
  // Sin el aviso de Windows "inserte un disco" si una unidad extraíble está vacía.
  DWORD oldMode = 0;
  SetThreadErrorMode(SEM_FAILCRITICALERRORS, &oldMode);
  for (const wchar_t letter : drives) {
    const wchar_t root[4] = {letter, L':', L'\\', 0};
    DriveSpace d{letter, 0, 0};
    ULARGE_INTEGER freeBytes{}, total{};
    if (GetDiskFreeSpaceExW(root, &freeBytes, &total, nullptr)) {
      d.free = freeBytes.QuadPart;
      d.total = total.QuadPart;
    }
    s.drives.push_back(d);
  }
  SetThreadErrorMode(oldMode, nullptr);
  first_ = false;
  return s;
}
