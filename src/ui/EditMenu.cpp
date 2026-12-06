#include "ui/EditMenu.h"

EditCmd showEditMenu(HWND owner, POINT screen, bool hasSelection) {
  if (screen.x == -1 && screen.y == -1) GetCursorPos(&screen);
  const UINT sel = hasSelection ? MF_ENABLED : MF_GRAYED;
  const UINT clip = IsClipboardFormatAvailable(CF_UNICODETEXT) ? MF_ENABLED : MF_GRAYED;
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, MF_STRING | sel, static_cast<UINT>(EditCmd::Cut), L"Cortar\tCtrl+X");
  AppendMenuW(m, MF_STRING | sel, static_cast<UINT>(EditCmd::Copy), L"Copiar\tCtrl+C");
  AppendMenuW(m, MF_STRING | clip, static_cast<UINT>(EditCmd::Paste), L"Pegar\tCtrl+V");
  const UINT cmd = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY, screen.x, screen.y, 0, owner,
                                  nullptr);
  DestroyMenu(m);
  return static_cast<EditCmd>(cmd);
}
