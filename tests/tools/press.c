// Presses Ctrl+C in the console of a program: press id
#include <stdio.h>
#include <stdlib.h>
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
int main(int argc, char **argv) {
  if (argc != 2) return 2;
  FreeConsole();
  if (!AttachConsole((DWORD)atoi(argv[1]))) return printf("no console: %lu\n", GetLastError()), 1;
  SetConsoleCtrlHandler(NULL, TRUE); // not for us
  int ok = GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0);
  Sleep(100);
  return !ok;
}
