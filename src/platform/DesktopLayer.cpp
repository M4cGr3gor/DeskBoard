#include "platform/DesktopLayer.h"

#include <imm.h>

#include <algorithm>
#include <cwchar>
#include <vector>

namespace {

std::vector<HWND> g_windows;
HWINEVENTHOOK g_fgHook = nullptr, g_reorderHook = nullptr;
bool g_desktopMode = false;   // Win+D: notas topmost sobre el escritorio levantado
bool g_pendingBottom = false;  // al salir: falta mandarlas al fondo cuando el escritorio vuelva abajo
bool g_selfPos = false;
std::vector<HWND> g_raised;    // delante temporalmente (nota nueva, lista desde el widget...), en orden de subida
UINT_PTR g_checkTimer = 0;     // comprobaciones tras pasar al escritorio (un solo disparo, se repite pocas veces)
int g_checksLeft = 0;
constexpr int kChecks = 8;     // 8 x 100 ms
constexpr UINT kCheckMs = 100;

bool isDesktopClass(HWND w) {
  wchar_t cls[16] = {};
  GetClassNameW(w, cls, 16);
  return !wcscmp(cls, L"WorkerW") || !wcscmp(cls, L"Progman");
}

// Win+D sube la ventana del escritorio por encima de las notas; un simple clic en el escritorio no.
bool desktopAboveNotes() {
  for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT)) {
    if (DesktopLayer::isOurs(w)) return false;
    if (IsWindowVisible(w) && isDesktopClass(w)) return true;
  }
  return false;
}

bool desktopIsLowest() {
  HWND progman = FindWindowW(L"Progman", nullptr);
  if (!progman) return true;
  for (HWND w = GetWindow(progman, GW_HWNDNEXT); w; w = GetWindow(w, GW_HWNDNEXT))
    if (IsWindowVisible(w) && !DesktopLayer::isOurs(w)) return false;
  return true;
}

void placeAll(HWND insertAfter) {
  g_selfPos = true;
  for (HWND h : g_windows)
    if (!DesktopLayer::isRaised(h)) SetWindowPos(h, insertAfter, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  g_selfPos = false;
}

void enterDesktopMode() {
  g_desktopMode = true;
  g_pendingBottom = false;
  placeAll(HWND_TOPMOST);
}

void bottomIfReady() {
  if (!g_pendingBottom || g_desktopMode || !desktopIsLowest()) return;
  g_pendingBottom = false;
  placeAll(HWND_BOTTOM);
}

// Dónde colocar h para quedar justo encima de nuestra ventana visible más alta (sin contar h ni las subidas):
// delante de las demás notas, nunca de una ventana normal. Sin otras, al fondo.
HWND slotAboveNotes(HWND h) {
  HWND highest = nullptr;
  for (HWND w = GetTopWindow(nullptr); w && !highest; w = GetWindow(w, GW_HWNDNEXT))
    if (w != h && DesktopLayer::isOurs(w) && IsWindowVisible(w) && !DesktopLayer::isRaised(w)) highest = w;
  if (!highest) return HWND_BOTTOM;
  HWND above = GetWindow(highest, GW_HWNDPREV);
  while (above && GetWindow(above, GW_OWNER) == highest) above = GetWindow(above, GW_HWNDPREV);  // sus pestañas
  return above ? above : HWND_TOP;
}

// Las ventanas subidas vuelven a su capa, encima de las notas (si fueran al fondo, una nota taparía la lista que
// estaba delante), o topmost si el escritorio está levantado. En orden de subida: la última queda encima.
void lowerAll() {
  const std::vector<HWND> raised = std::move(g_raised);
  g_raised.clear();
  for (HWND h : raised) {
    if (g_desktopMode) {
      DesktopLayer::attach(h);
      continue;
    }
    g_selfPos = true;  // quitar topmost sin taparla de golpe; luego encima de las notas
    SetWindowPos(h, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    if (const HWND slot = slotAboveNotes(h); slot != h)
      SetWindowPos(h, slot, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    g_selfPos = false;
  }
}

// Win+D: el aviso de primer plano llega antes de que el escritorio suba por encima de las notas, y Windows 11
// (build 26300) ya no envía EVENT_OBJECT_REORDER del escritorio. Se vuelve a mirar unas pocas veces (~0,8 s) con
// un temporizador de un solo uso que se apaga solo; en reposo no hay ninguno.
void CALLBACK onCheck(HWND, UINT, UINT_PTR, DWORD) {
  if (!g_desktopMode && isDesktopClass(GetForegroundWindow()) && desktopAboveNotes()) enterDesktopMode();
  bottomIfReady();
  if (--g_checksLeft <= 0 || (g_desktopMode && !g_pendingBottom)) {
    KillTimer(nullptr, g_checkTimer);
    g_checkTimer = 0;
  }
}

void scheduleChecks() {
  g_checksLeft = kChecks;
  if (!g_checkTimer) g_checkTimer = SetTimer(nullptr, 0, kCheckMs, onCheck);
}

void CALLBACK onForeground(HWINEVENTHOOK, DWORD, HWND fg, LONG, LONG, DWORD, DWORD) {
  if (!fg || DesktopLayer::isOurs(fg)) return;
  // Otra aplicación al frente: la nota nueva vuelve a su capa. El aviso llega con retraso: si entretanto una
  // ventana nuestra ha vuelto al frente (p. ej. el editor de una invitación importada), no se baja.
  if (!g_raised.empty() && !DesktopLayer::isOurs(GetForegroundWindow())) lowerAll();
  const bool desktop = isDesktopClass(fg);
  if (!desktop && g_desktopMode) {
    g_desktopMode = false;
    placeAll(HWND_NOTOPMOST);  // sin taparlas: las ventanas restauradas se colocan encima
    g_pendingBottom = true;
    bottomIfReady();
    if (g_pendingBottom) scheduleChecks();  // el escritorio aún no ha bajado
  } else if (desktop && desktopAboveNotes()) {
    enterDesktopMode();
  } else if (desktop) {
    scheduleChecks();  // quizá Win+D y el escritorio aún no ha subido (un clic en el escritorio no lo sube)
  }
}

void CALLBACK onReorder(HWINEVENTHOOK, DWORD, HWND w, LONG, LONG, DWORD, DWORD) {
  if (g_selfPos || w != GetDesktopWindow() || g_windows.empty()) return;
  if (isDesktopClass(GetForegroundWindow()) && desktopAboveNotes()) enterDesktopMode();
  bottomIfReady();
}

}  // namespace

namespace DesktopLayer {

void init() {
  ImmDisableIME(static_cast<DWORD>(-1));
  g_fgHook = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr, onForeground, 0, 0,
                             WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
  g_reorderHook = SetWinEventHook(EVENT_OBJECT_REORDER, EVENT_OBJECT_REORDER, nullptr, onReorder, 0, 0,
                                  WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS);
}

void shutdown() {
  if (g_checkTimer) KillTimer(nullptr, g_checkTimer);
  g_checkTimer = 0;
  if (g_fgHook) UnhookWinEvent(g_fgHook);
  if (g_reorderHook) UnhookWinEvent(g_reorderHook);
  g_fgHook = g_reorderHook = nullptr;
}

void attach(HWND h) {
  if (!isOurs(h)) g_windows.push_back(h);
  g_selfPos = true;
  SetWindowPos(h, g_desktopMode ? HWND_TOPMOST : HWND_BOTTOM, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
  g_selfPos = false;
}

void detach(HWND h) {
  std::erase(g_windows, h);
  std::erase(g_raised, h);
}

bool isOurs(HWND h) { return std::find(g_windows.begin(), g_windows.end(), h) != g_windows.end(); }

// Topmost funciona aunque el proceso no tenga permiso de primer plano (HWND_TOP no). Se quita al perder la
// activación o en cuanto otra aplicación pasa a primer plano (onForeground).
void raise(HWND h) {
  if (!isRaised(h)) g_raised.push_back(h);
  g_selfPos = true;
  SetWindowPos(h, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
  g_selfPos = false;
}

void lower(HWND h, HWND next) {
  if (!isRaised(h)) return;
  if (!g_desktopMode && next && next != h && isOurs(next) && IsWindowVisible(next)) {
    // El foco pasa a otra ventana nuestra (p. ej. el editor abierto desde la lista): el grupo sigue delante con
    // ella encima; si no, la lista se iría al fondo, debajo de las notas, y el editor podría quedar tapado.
    if (!isRaised(next)) {
      g_raised.push_back(next);
      g_selfPos = true;
      SetWindowPos(next, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
      g_selfPos = false;
    }
    return;
  }
  lowerAll();
}

bool isRaised(HWND h) { return h && std::find(g_raised.begin(), g_raised.end(), h) != g_raised.end(); }

// Si algo intenta subir una nota (p. ej. al hacer clic en ella), sube solo hasta encima de la nota más alta:
// queda delante de las demás notas pero nunca por encima de una ventana normal.
bool handle(HWND h, UINT msg, WPARAM, LPARAM lp) {
  if (msg == WM_WINDOWPOSCHANGING && !g_desktopMode && !g_selfPos && !isRaised(h) && isOurs(h)) {
    auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
    if (pos->flags & SWP_NOZORDER) return false;
    const HWND slot = slotAboveNotes(h);
    if (slot == h) pos->flags |= SWP_NOZORDER;  // ya está justo encima
    else pos->hwndInsertAfter = slot;
  }
  return false;
}

}  // namespace DesktopLayer
