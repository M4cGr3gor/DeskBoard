// winsock2.h, ws2ipdef.h e iphlpapi.h antes que windows.h (lo incluye SystemStats.h): si no, netioapi.h no compila.
#include <winsock2.h>
#include <ws2ipdef.h>
#include <iphlpapi.h>

#include "platform/SystemStats.h"

#include <winioctl.h>

#include <algorithm>
#include <cstddef>
#include <cwchar>

#include "model/Widgets.h"

namespace {

uint64_t ft(const FILETIME& f) { return (static_cast<uint64_t>(f.dwHighDateTime) << 32) | f.dwLowDateTime; }

using GetIfTable2Fn = DWORD(WINAPI*)(PMIB_IF_TABLE2*);
using FreeMibTableFn = VOID(WINAPI*)(PVOID);
using NtQuerySystemInformationFn = LONG(NTAPI*)(ULONG, PVOID, ULONG, PULONG);

constexpr ULONG kSystemProcessInformation = 5;
constexpr LONG kStatusInfoLengthMismatch = static_cast<LONG>(0xC0000004);

struct NtUnicodeString {
  USHORT Length, MaximumLength;
  PWSTR Buffer;
};
// SYSTEM_PROCESS_INFORMATION con los campos que winternl.h deja como "Reserved" (los usa el Administrador de tareas).
struct SystemProcessInfo {
  ULONG NextEntryOffset;
  ULONG NumberOfThreads;
  LARGE_INTEGER WorkingSetPrivateSize;  // la columna "Memoria" del Administrador de tareas
  ULONG HardFaultCount;
  ULONG NumberOfThreadsHighWatermark;
  ULONGLONG CycleTime;
  LARGE_INTEGER CreateTime;
  LARGE_INTEGER UserTime;
  LARGE_INTEGER KernelTime;
  NtUnicodeString ImageName;
  LONG BasePriority;
  HANDLE UniqueProcessId;
};
static_assert(offsetof(SystemProcessInfo, ImageName) == 0x38 && offsetof(SystemProcessInfo, UniqueProcessId) == 0x50,
              "SYSTEM_PROCESS_INFORMATION (x64)");

}  // namespace

SystemStats::SystemStats() {
  // Volumen C: sin permisos de lectura: basta para IOCTL_DISK_PERFORMANCE.
  volume_ = CreateFileW(L"\\\\.\\C:", 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
  iphlp_ = LoadLibraryExW(L"iphlpapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (HMODULE ntdll = GetModuleHandleW(L"ntdll.dll"))
    ntQuery_ = reinterpret_cast<void*>(GetProcAddress(ntdll, "NtQuerySystemInformation"));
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

void SystemStats::forgetProcesses() {
  procPrev_.clear();
  procPrev_.shrink_to_fit();
  procBytes_ = 0;
  procElapsed_ = 0;
}

// Una llamada con un búfer del tamaño de la anterior (más margen): se suelta al terminar, para no retener memoria.
void SystemStats::sampleProcesses(SystemSample& s, uint64_t totalDelta) {
  s.processes = true;
  if (!ntQuery_) return;
  const auto query = reinterpret_cast<NtQuerySystemInformationFn>(ntQuery_);
  std::vector<BYTE> buf;
  ULONG need = procBytes_ ? procBytes_ + procBytes_ / 8 : 256 * 1024;
  LONG st = kStatusInfoLengthMismatch;
  for (int tries = 0; tries < 4 && st == kStatusInfoLengthMismatch; ++tries) {
    buf.resize(need);
    ULONG got = 0;
    st = query(kSystemProcessInformation, buf.data(), need, &got);
    if (st == kStatusInfoLengthMismatch) need = std::max(got, need) + 64 * 1024;  // aparecieron procesos
    else procBytes_ = got;
  }
  if (st < 0) {
    procPrev_.clear();
    return;
  }
  std::vector<ProcessSnapshot> cur;
  cur.reserve(400);
  for (size_t off = 0;;) {
    const auto* p = reinterpret_cast<const SystemProcessInfo*>(buf.data() + off);
    ProcessSnapshot snap;
    snap.pid = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(p->UniqueProcessId));
    snap.created = static_cast<uint64_t>(p->CreateTime.QuadPart);
    snap.cpuTime = static_cast<uint64_t>(p->KernelTime.QuadPart) + static_cast<uint64_t>(p->UserTime.QuadPart);
    snap.mem = static_cast<uint64_t>(p->WorkingSetPrivateSize.QuadPart);
    if (p->ImageName.Buffer) snap.name = {p->ImageName.Buffer, p->ImageName.Length / sizeof(wchar_t)};
    cur.push_back(snap);
    if (!p->NextEntryOffset || off + p->NextEntryOffset >= buf.size()) break;
    off += p->NextEntryOffset;
  }
  s.top = topProcesses(procPrev_, cur, totalDelta, 3);
  procPrev_ = processTimes(cur);
}

SystemSample SystemStats::sample(const std::wstring& drives, bool processes) {
  SystemSample s;
  uint64_t totalDelta = 0;
  FILETIME fi, fk, fu;
  if (GetSystemTimes(&fi, &fk, &fu)) {
    const uint64_t idle = ft(fi), kernel = ft(fk), user = ft(fu);  // el tiempo de núcleo incluye el inactivo
    if (!first_) totalDelta = (kernel - kernel_) + (user - user_);
    if (!first_) s.cpu = busyPercent(idle - idle_, totalDelta);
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
  procElapsed_ += totalDelta;
  if (processes) {
    sampleProcesses(s, procElapsed_);
    procElapsed_ = 0;
  }
  first_ = false;
  return s;
}

ProcessDetails SystemStats::processDetails(uint32_t pid, const std::wstring& expectedName) {
  ProcessDetails d;
  HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
  if (!h) return d;
  std::wstring path(1024, L'\0');
  DWORD n = static_cast<DWORD>(path.size());
  const bool ok = QueryFullProcessImageNameW(h, 0, path.data(), &n) != 0;
  CloseHandle(h);
  if (!ok) return d;
  path.resize(n);
  const size_t slash = path.find_last_of(L'\\');
  const std::wstring file = slash == std::wstring::npos ? path : path.substr(slash + 1);
  if (CompareStringOrdinal(file.c_str(), -1, expectedName.c_str(), -1, TRUE) != CSTR_EQUAL) return d;  // pid reutilizado
  d.path = path;

  HMODULE ver = LoadLibraryExW(L"version.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!ver) return d;
  using SizeFn = DWORD(WINAPI*)(LPCWSTR, LPDWORD);
  using InfoFn = BOOL(WINAPI*)(LPCWSTR, DWORD, DWORD, LPVOID);
  using QueryFn = BOOL(WINAPI*)(LPCVOID, LPCWSTR, LPVOID*, PUINT);
  const auto size = reinterpret_cast<SizeFn>(reinterpret_cast<void*>(GetProcAddress(ver, "GetFileVersionInfoSizeW")));
  const auto info = reinterpret_cast<InfoFn>(reinterpret_cast<void*>(GetProcAddress(ver, "GetFileVersionInfoW")));
  const auto query = reinterpret_cast<QueryFn>(reinterpret_cast<void*>(GetProcAddress(ver, "VerQueryValueW")));
  DWORD dummy = 0;
  const DWORD bytes = size && info && query ? size(path.c_str(), &dummy) : 0;
  if (bytes) {
    std::vector<BYTE> data(bytes);
    struct Lang {
      WORD lang, page;
    }* langs = nullptr;
    UINT langBytes = 0;
    if (info(path.c_str(), 0, bytes, data.data()) &&
        query(data.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<void**>(&langs), &langBytes) &&
        langBytes >= sizeof(Lang)) {
      wchar_t key[64];
      swprintf_s(key, L"\\StringFileInfo\\%04x%04x\\FileDescription", langs[0].lang, langs[0].page);
      wchar_t* text = nullptr;
      UINT len = 0;
      if (query(data.data(), key, reinterpret_cast<void**>(&text), &len) && text && len > 1) d.description = text;
    }
  }
  FreeLibrary(ver);
  return d;
}
