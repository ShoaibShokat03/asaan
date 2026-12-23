// measure output.txt program inputs...   Runs a program and prints: milliseconds, processor milliseconds,
// highest memory in KB, exit code. What the program prints goes to output.txt.
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#include <stdio.h>

static double ms_of(FILETIME t) { return (double)(((unsigned long long)t.dwHighDateTime << 32) | t.dwLowDateTime) / 10000; }

static char *after_first(char *p) { // the command line without its first part
  bool quoted = false;
  for (; *p && (quoted || *p != ' '); p++) quoted ^= *p == '"';
  while (*p == ' ') p++;
  return p;
}

int main(int argc, char **argv) {
  if (argc < 3) return 2;
  SECURITY_ATTRIBUTES shared = {sizeof shared, NULL, TRUE};
  HANDLE out = CreateFileA(argv[1], GENERIC_WRITE, FILE_SHARE_READ, &shared, CREATE_ALWAYS, 0, NULL);
  if (out == INVALID_HANDLE_VALUE) return 2;
  STARTUPINFOA s = {.cb = sizeof s, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = out, .hStdError = out};
  PROCESS_INFORMATION p;
  LARGE_INTEGER start, end, second;
  QueryPerformanceFrequency(&second);
  QueryPerformanceCounter(&start);
  if (!CreateProcessA(NULL, after_first(after_first(GetCommandLineA())), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &s, &p)) {
    fprintf(stderr, "cannot start: %lu\n", GetLastError());
    return 2;
  }
  WaitForSingleObject(p.hProcess, INFINITE);
  QueryPerformanceCounter(&end);
  FILETIME made, ended, kernel, user;
  PROCESS_MEMORY_COUNTERS m = {.cb = sizeof m};
  DWORD code = 1;
  GetProcessTimes(p.hProcess, &made, &ended, &kernel, &user);
  GetProcessMemoryInfo(p.hProcess, &m, sizeof m);
  GetExitCodeProcess(p.hProcess, &code);
  printf("%.2f %.2f %llu %lu\n", (double)(end.QuadPart - start.QuadPart) * 1000 / (double)second.QuadPart, ms_of(kernel) + ms_of(user), (unsigned long long)m.PeakWorkingSetSize / 1024, code);
  return 0;
}
