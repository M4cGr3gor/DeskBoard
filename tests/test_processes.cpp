#include <algorithm>

#include "model/Widgets.h"
#include "platform/SystemStats.h"
#include "testlib.h"

namespace {

ProcessSnapshot snap(uint32_t pid, const wchar_t* name, uint64_t cpu, uint64_t mem, uint64_t created = 1) {
  return {pid, created, cpu, mem, name};
}

}  // namespace

TEST(procesos_agrupa_por_nombre) {
  // Dos chrome (en mayúsculas y minúsculas distintas) cuentan como uno y se suman; sin ".exe".
  const std::vector<ProcessTime> prev = {{10, 1, 1000}, {11, 1, 2000}, {20, 1, 500}};
  const std::vector<ProcessSnapshot> cur = {snap(10, L"chrome.exe", 3000, 100), snap(11, L"Chrome.EXE", 3000, 200),
                                            snap(20, L"Code.exe", 1500, 900)};
  const TopProcesses t = topProcesses(prev, cur, 10000, 3);
  CHECK_EQ(t.cpu.size(), 2u);
  CHECK(t.cpu[0].name == L"chrome");  // 2000 + 1000 de 10000 = 30 %
  CHECK_EQ(t.cpu[0].cpuTenths, 300);
  CHECK(t.cpu[1].name == L"Code");
  CHECK_EQ(t.cpu[1].cpuTenths, 100);
  CHECK_EQ(t.mem.size(), 2u);
  CHECK(t.mem[0].name == L"Code");
  CHECK_EQ(t.mem[0].mem, 900u);
  CHECK(t.mem[1].name == L"chrome");
  CHECK_EQ(t.mem[1].mem, 300u);
}

TEST(procesos_datos_del_popup) {
  // Nombre completo, cuántos se suman y el pid más bajo con memoria; en la lista de memoria también va la CPU.
  const std::vector<ProcessTime> prev = {{10, 1, 1000}, {11, 1, 1000}};
  const std::vector<ProcessSnapshot> cur = {snap(11, L"chrome.exe", 1500, 200), snap(10, L"chrome.exe", 2000, 100)};
  const TopProcesses t = topProcesses(prev, cur, 10000, 3);
  CHECK_EQ(t.mem.size(), 1u);
  CHECK(t.mem[0].fullName == L"chrome.exe");
  CHECK_EQ(t.mem[0].count, 2);
  CHECK_EQ(t.mem[0].pid, 10u);
  CHECK_EQ(t.mem[0].cpuTenths, 150);
  // Sin medida anterior, la CPU de la lista de memoria queda sin dato.
  CHECK_EQ(topProcesses({}, cur, 10000, 3).mem[0].cpuTenths, -1);
  CHECK(formatCpuTenths(-1) == L"—");
}

TEST(procesos_cpu_necesita_medida_anterior) {
  const std::vector<ProcessSnapshot> cur = {snap(10, L"a.exe", 3000, 100)};
  // Sin medida anterior (o sin tiempo transcurrido) no hay lista de CPU, pero sí de memoria.
  TopProcesses t = topProcesses({}, cur, 10000, 3);
  CHECK(t.cpu.empty());
  CHECK_EQ(t.mem.size(), 1u);
  t = topProcesses({{10, 1, 1000}}, cur, 0, 3);
  CHECK(t.cpu.empty());
}

TEST(procesos_pid_reutilizado) {
  // Mismo PID pero creado en otro momento: es otro proceso y no cuenta su tiempo de antes.
  const std::vector<ProcessTime> prev = {{10, 1, 1000}};
  const std::vector<ProcessSnapshot> cur = {snap(10, L"nuevo.exe", 5000, 100, 2)};
  CHECK(topProcesses(prev, cur, 10000, 3).cpu.empty());
}

TEST(procesos_orden_y_limite) {
  std::vector<ProcessTime> prev;
  std::vector<ProcessSnapshot> cur;
  const wchar_t* names[5] = {L"a.exe", L"b.exe", L"c.exe", L"d.exe", L"e.exe"};
  for (uint32_t i = 0; i < 5; ++i) {
    prev.push_back({i + 1, 1, 0});
    cur.push_back(snap(i + 1, names[i], (i + 1) * 100, (5 - i) * 10));
  }
  const TopProcesses t = topProcesses(prev, cur, 10000, 3);
  CHECK_EQ(t.cpu.size(), 3u);
  CHECK(t.cpu[0].name == L"e");
  CHECK(t.cpu[2].name == L"c");
  CHECK_EQ(t.mem.size(), 3u);
  CHECK(t.mem[0].name == L"a");
}

TEST(procesos_sin_uso_no_salen) {
  // Un proceso que no gastó CPU no entra en la lista de CPU; el inactivo (PID 0) y los internos no salen nunca.
  const std::vector<ProcessTime> prev = {{0, 0, 0}, {5, 1, 100}, {6, 1, 100}};
  const std::vector<ProcessSnapshot> cur = {snap(0, L"", 9000, 0, 0), snap(5, L"quieto.exe", 100, 50),
                                            snap(6, L"Memory Compression", 200, 999999)};
  const TopProcesses t = topProcesses(prev, cur, 10000, 3);
  CHECK(t.cpu.empty());
  CHECK_EQ(t.mem.size(), 1u);
  CHECK(t.mem[0].name == L"quieto");
}

TEST(procesos_formatos) {
  CHECK(formatCpuTenths(300) == L"30 %");
  CHECK(formatCpuTenths(24) == L"2,4 %");
  CHECK(formatCpuTenths(0) == L"<0,1 %");
  CHECK(formatCpuTenths(1000) == L"100 %");
  CHECK(formatMemory(820ull * 1048576) == L"820 MB");
  CHECK(formatMemory(1288490189ull) == L"1,2 GB");
  CHECK(memoryPercent(1, 1000) == L"<1 %");
  CHECK(memoryPercent(80, 1000) == L"8 %");
  CHECK(memoryPercent(80, 0) == L"");
}

TEST(procesos_altura_del_monitor) {
  for (int s = 0; s < kMonitorStyles; ++s) {
    const auto style = static_cast<MonitorStyle>(s);
    if (style == MonitorStyle::Line) CHECK_EQ(monitorHeight(style, 460.f, 1, true), monitorHeight(style, 460.f, 1));
    else CHECK(monitorHeight(style, 230.f, 1, true) > monitorHeight(style, 230.f, 1));
  }
}

TEST(procesos_medida_real) {
  // Lee los procesos de verdad: en la primera lectura hay memoria y no CPU; en la segunda, nombres con sentido.
  SystemStats st;
  SystemSample a = st.sample(L"", true);
  CHECK(a.processes);
  CHECK(a.top.cpu.empty());
  CHECK_EQ(a.top.mem.size(), 3u);
  for (const ProcessUsage& p : a.top.mem) {
    CHECK(!p.name.empty());
    CHECK(p.mem > 0 && p.mem < a.memTotal);
    CHECK(p.name.find(L".exe") == std::wstring::npos);
  }
  // Gasta CPU 150 ms para salir en la lista: Windows anota el tiempo de CPU de cada proceso en pasos de ~16 ms.
  const ULONGLONG t0 = GetTickCount64();
  volatile uint64_t spin = 0;
  while (GetTickCount64() - t0 < 150) spin = spin + 1;
  // Una lectura sin procesos entre medias (el monitor a 1 s y los procesos cada 5 s): no pierde ese tiempo.
  CHECK(!st.sample(L"", false).processes);
  SystemSample b = st.sample(L"", true);
  CHECK(!b.top.cpu.empty());
  CHECK(std::all_of(b.top.cpu.begin(), b.top.cpu.end(), [](const ProcessUsage& p) { return p.cpuTenths <= 1000; }));
  // Sin la opción no se mide nada.
  CHECK(st.sample(L"", false).top.mem.empty());
}
