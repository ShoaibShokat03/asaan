// Types into a new, hidden console, for a program that reads it: ask program.exe out.txt [end]
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>

static void type_key(HANDLE in, wchar_t letter) {
  INPUT_RECORD r = {.EventType = KEY_EVENT, .Event.KeyEvent = {.bKeyDown = TRUE, .wRepeatCount = 1, .uChar.UnicodeChar = letter}};
  DWORD done;
  if (letter == 26) r.Event.KeyEvent.wVirtualKeyCode = 'Z', r.Event.KeyEvent.dwControlKeyState = LEFT_CTRL_PRESSED;
  if (letter == '\r') r.Event.KeyEvent.wVirtualKeyCode = VK_RETURN;
  WriteConsoleInputW(in, &r, 1, &done);
  r.Event.KeyEvent.bKeyDown = FALSE;
  WriteConsoleInputW(in, &r, 1, &done);
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  FreeConsole();
  if (!AllocConsole()) return printf("no console: %lu\n", GetLastError()), 3;
  ShowWindow(GetConsoleWindow(), SW_HIDE);
  SECURITY_ATTRIBUTES share = {sizeof share, NULL, TRUE};
  HANDLE in = CreateFileW(L"CONIN$", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &share, OPEN_EXISTING, 0, NULL);
  HANDLE out = CreateFileA(argv[2], GENERIC_WRITE, FILE_SHARE_READ, &share, CREATE_ALWAYS, 0, NULL);
  const wchar_t *text = argc > 3 ? L"\x1A\r" : L"\x0639\x0644\x06CC \xD83D\xDE00\r\x0030\x0034\r"; // Ali and a smile, then 04
  for (; *text; text++) type_key(in, *text);
  STARTUPINFOA info = {.cb = sizeof info, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = in, .hStdOutput = out, .hStdError = out};
  PROCESS_INFORMATION made;
  if (!CreateProcessA(argv[1], NULL, NULL, NULL, TRUE, 0, NULL, NULL, &info, &made)) return 4;
  if (WaitForSingleObject(made.hProcess, 10000)) return TerminateProcess(made.hProcess, 9), 5;
  DWORD code = 6;
  GetExitCodeProcess(made.hProcess, &code);
  return (int)code * 10;
}
