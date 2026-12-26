// Uses a Windows app as a person does, for run.mjs: driver app.exe < steps, or: driver asaan.exe run app.an < steps
// The app runs on a desktop of its own, so nothing appears on the screen and no key goes to the wrong window.
// Steps, one on each line. A part is found by its text, a field by the label before it:
//   window Title        waits for this window, and uses it from now on
//   message              waits for a message, such as "Delete it?", and uses it from now on
//   click Text, check Text, type Label=words, enter Label, pick Label=option
//   see Text, gone Text, value Label=words, off Text, on Text, checked Text, unchecked Text, focus Label, shown Text (not below the end), tab, menu, noMenu, count Text=2
//   size 420x380, wait 200, close, noWindow Title, ends 0, output Text, look (writes all parts), memory
#define _WIN32_WINNT 0x0A00
#include <windows.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { HWND h; wchar_t class[40], text[2000]; RECT at; } Part;
static Part parts[4000];
static int part_count, line_number, mistakes;
static HWND window;
static HDESK desk;
static PROCESS_INFORMATION app;
static HANDLE out;
static char output[100000];
static int output_len;

static wchar_t *wide(const char *s) {
  static wchar_t all[8][2000];
  static int at;
  at = (at + 1) % 8;
  MultiByteToWideChar(CP_UTF8, 0, s, -1, all[at], 2000);
  return all[at];
}

static BOOL CALLBACK add_part(HWND h, LPARAM unused) {
  (void)unused;
  if (part_count == 4000 || GetParent(h) != window || !(GetWindowLongPtrW(h, GWL_STYLE) & WS_VISIBLE)) return TRUE;
  Part *p = &parts[part_count++];
  p->h = h, p->text[0] = 0;
  GetClassNameW(h, p->class, 40);
  SendMessageW(h, WM_GETTEXT, 2000, (LPARAM)p->text);
  GetWindowRect(h, &p->at);
  MapWindowPoints(NULL, window, (POINT *)&p->at, 2);
  return TRUE;
}

static void read_parts(void) {
  part_count = 0;
  if (IsWindow(window)) EnumChildWindows(window, add_part, 0);
}

static bool same(const wchar_t *shown, const wchar_t *wanted) { // && in a button is one &
  for (; *shown && *wanted; shown++, wanted++) {
    if (*shown == L'&' && shown[1] == L'&') shown++;
    if (*shown != *wanted) return false;
  }
  return *shown == *wanted;
}

static Part *find(const char *text) {
  const wchar_t *w = wide(text);
  read_parts();
  for (int i = 0; i < part_count; i++) if (same(parts[i].text, w)) return &parts[i];
  return NULL;
}

static Part *field(const char *label) { // the part after the label, or the one with this text inside
  Part *p = find(label);
  if (!p) return NULL;
  if (!_wcsicmp(p->class, L"Static") && p + 1 < parts + part_count) return p + 1;
  return p;
}

typedef struct { const wchar_t *title; HWND found; } Wanted;
static BOOL CALLBACK look_at(HWND h, LPARAM data) {
  Wanted *w = (Wanted *)data;
  DWORD id;
  wchar_t title[500];
  (void)id; // this desktop has only windows of the app
  if (!IsWindowVisible(h)) return TRUE;
  if (!w->title) { // a message
    GetClassNameW(h, title, 500);
    if (wcscmp(title, L"#32770")) return TRUE;
    w->found = h;
    return FALSE;
  }
  GetWindowTextW(h, title, 500);
  if (wcscmp(title, w->title)) return TRUE;
  w->found = h;
  return h == window; // another one with the same title is better: a message has the title of its window
}
static HWND find_window(const char *title) {
  Wanted w = {title ? wide(title) : NULL, NULL};
  EnumDesktopWindows(desk, look_at, (LPARAM)&w);
  return w.found;
}

static void read_output(void) {
  DWORD more, n;
  while (PeekNamedPipe(out, NULL, 0, NULL, &more, NULL) && more && output_len < (int)sizeof output - 1 &&
         ReadFile(out, output + output_len, (DWORD)(sizeof output - 1) - (DWORD)output_len, &n, NULL) && n) output_len += (int)n;
  output[output_len] = 0;
}

static void picture(const char *path) {
  RECT r;
  GetWindowRect(window, &r);
  int w = r.right - r.left, h = r.bottom - r.top;
  HDC screen = GetDC(NULL), dc = CreateCompatibleDC(screen);
  HBITMAP map = CreateCompatibleBitmap(screen, w, h);
  HGDIOBJ old = SelectObject(dc, map);
  PrintWindow(window, dc, 2);
  SelectObject(dc, old);
  BITMAPINFOHEADER info = {.biSize = sizeof info, .biWidth = w, .biHeight = h, .biPlanes = 1, .biBitCount = 32};
  DWORD bytes = (DWORD)(w * h * 4);
  char *data = malloc(bytes);
  GetDIBits(dc, map, 0, (UINT)h, data, (BITMAPINFO *)&info, DIB_RGB_COLORS);
  BITMAPFILEHEADER head = {.bfType = 0x4D42, .bfOffBits = sizeof head + sizeof info, .bfSize = bytes + sizeof head + sizeof info};
  FILE *f = fopen(path, "wb");
  if (f) fwrite(&head, sizeof head, 1, f), fwrite(&info, sizeof info, 1, f), fwrite(data, bytes, 1, f), fclose(f);
  free(data);
  DeleteObject(map), DeleteDC(dc), ReleaseDC(NULL, screen);
}

static bool step(const char *word, char *rest) {
  char *value = strchr(rest, '=');
  if (!strcmp(word, "type") || !strcmp(word, "pick") || !strcmp(word, "value") || !strcmp(word, "count")) { if (value) *value++ = 0; else return false; }
  bool ok = false;
  if (!strcmp(word, "window")) { HWND h = find_window(rest); if (h) window = h; ok = h != NULL; }
  else if (!strcmp(word, "message")) { HWND h = find_window(NULL); if (h) window = h; ok = h != NULL; }
  else if (!strcmp(word, "noMessage")) ok = !find_window(NULL);
  else if (!strcmp(word, "noWindow")) ok = !find_window(rest);
  else if (!strcmp(word, "see")) ok = find(rest) != NULL;
  else if (!strcmp(word, "gone")) ok = !find(rest);
  else if (!strcmp(word, "count")) {
    read_parts();
    int n = 0;
    for (int i = 0; i < part_count; i++) n += same(parts[i].text, wide(rest));
    ok = n == atoi(value);
  } else if (!strcmp(word, "output")) read_output(), ok = strstr(output, rest) != NULL;
  else if (!strcmp(word, "ends")) {
    DWORD code;
    ok = WaitForSingleObject(app.hProcess, 0) == WAIT_OBJECT_0 && GetExitCodeProcess(app.hProcess, &code) && (int)code == atoi(rest);
  } else if (!strcmp(word, "size")) {
    RECT r;
    GetClientRect(window, &r);
    ok = !strcmp(rest, (snprintf(output + sizeof output - 40, 40, "%ldx%ld", r.right, r.bottom), output + sizeof output - 40));
  } else {
    Part *p = strcmp(word, "click") && strcmp(word, "check") && strcmp(word, "on") && strcmp(word, "off") && strcmp(word, "checked") && strcmp(word, "unchecked") ? field(rest) : find(rest);
    if (!p) return false;
    if (!strcmp(word, "on")) ok = IsWindowEnabled(p->h);
    if (!strcmp(word, "off")) ok = !IsWindowEnabled(p->h);
    if (!strcmp(word, "checked")) ok = SendMessageW(p->h, BM_GETCHECK, 0, 0) == BST_CHECKED;
    if (!strcmp(word, "unchecked")) ok = SendMessageW(p->h, BM_GETCHECK, 0, 0) == BST_UNCHECKED;
    if (!strcmp(word, "value")) ok = !wcscmp(p->text, wide(value));
    if (!strcmp(word, "shown")) {
      RECT r;
      GetClientRect(window, &r);
      ok = p->at.top >= 0 && p->at.bottom <= r.bottom;
    }
    if (!strcmp(word, "focus")) {
      GUITHREADINFO info = {.cbSize = sizeof info};
      ok = GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info) && info.hwndFocus == p->h;
    }
    if (!strcmp(word, "click") || !strcmp(word, "check")) { if ((ok = IsWindowEnabled(p->h))) PostMessageW(p->h, BM_CLICK, 0, 0); }
    if (!strcmp(word, "type")) SendMessageW(p->h, WM_SETTEXT, 0, (LPARAM)wide(value)), ok = true;
    if (!strcmp(word, "enter")) PostMessageW(p->h, WM_KEYDOWN, VK_RETURN, 0x1C0001), ok = true;
    if (!strcmp(word, "pick")) {
      LRESULT i = SendMessageW(p->h, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)wide(value));
      if ((ok = i >= 0)) SendMessageW(p->h, CB_SETCURSEL, (WPARAM)i, 0), SendMessageW(window, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(p->h), CBN_SELCHANGE), (LPARAM)p->h);
    }
  }
  return ok;
}

int main(int count, char **args) {
  if (count < 2) return 2;
  wchar_t name[100], command[1000];
  _snwprintf(name, 100, L"asaan-test-%lu", GetCurrentProcessId());
  desk = CreateDesktopW(name, NULL, NULL, 0, GENERIC_ALL, NULL);
  if (!desk || !SetThreadDesktop(desk)) return printf("No desktop for the test: %lu\n", GetLastError()), 2;
  SECURITY_ATTRIBUTES both = {sizeof both, NULL, TRUE};
  HANDLE to;
  CreatePipe(&out, &to, &both, 1 << 16);
  SetHandleInformation(out, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW start = {.cb = sizeof start, .lpDesktop = name, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = to, .hStdError = to};
  SetEnvironmentVariableW(L"ASAAN_CHECK_MEMORY", L"1");
  wchar_t path[900];
  if (!GetFullPathNameW(wide(args[1]), 900, path, NULL)) return 2;
  _snwprintf(command, 1000, L"\"%s\"", path);
  for (int i = 2; i < count; i++) wcscat(wcscat(command, L" "), wide(args[i])); // asaan.exe run file.an
  if (!CreateProcessW(NULL, command, NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &start, &app)) return printf("The app does not start: %lu\n", GetLastError()), 2;
  CloseHandle(to);
  char line[2100];
  while (!mistakes && fgets(line, sizeof line, stdin)) {
    line_number++;
    line[strcspn(line, "\r\n")] = 0;
    if (!*line || *line == '#') continue;
    char *rest = strchr(line, ' ');
    if (rest) *rest++ = 0; else rest = line + strlen(line);
    if (!strcmp(line, "wait")) { Sleep((DWORD)atoi(rest)); continue; }
    if (!strcmp(line, "close")) { PostMessageW(window, WM_CLOSE, 0, 0); continue; }
    if (!strcmp(line, "resize")) { SetWindowPos(window, NULL, 0, 0, atoi(rest), atoi(strchr(rest, 'x') + 1), SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); continue; }
    if (!strcmp(line, "menu")) { // the menu of the window. Windows then waits in a loop of its own
      SendMessageTimeoutW(window, WM_NULL, 0, 0, 0, 1000, NULL);
      PostMessageW(window, WM_SYSCOMMAND, SC_KEYMENU, L' ');
      GUITHREADINFO info = {.cbSize = sizeof info};
      for (int i = 0; i < 100 && !(info.flags & GUI_INMENUMODE); i++) Sleep(5), GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info);
      if (!(info.flags & GUI_INMENUMODE)) printf("no menu opened\n"), mistakes++;
      continue;
    }
    if (!strcmp(line, "noMenu")) { // again and again, because a menu that only just opens does not hear it
      GUITHREADINFO info = {.cbSize = sizeof info, .flags = GUI_INMENUMODE};
      for (int i = 0; i < 100 && (info.flags & GUI_INMENUMODE); i++) PostMessageW(window, WM_CANCELMODE, 0, 0), Sleep(10), GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info);
      continue;
    }
    if (!strcmp(line, "tab")) {
      GUITHREADINFO info = {.cbSize = sizeof info};
      if (GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info)) PostMessageW(info.hwndFocus, WM_KEYDOWN, VK_TAB, 0xF0001);
      Sleep(60);
      continue;
    }
    if (!strcmp(line, "picture")) { picture(rest); continue; }
    if (!strcmp(line, "look")) {
      read_parts();
      for (int i = 0; i < part_count; i++) {
        char text[4000];
        WideCharToMultiByte(CP_UTF8, 0, parts[i].text, -1, text, sizeof text, NULL, NULL);
        printf("  %-9ls %4ld,%-4ld %4ldx%-4ld %s\n", parts[i].class, parts[i].at.left, parts[i].at.top, parts[i].at.right - parts[i].at.left, parts[i].at.bottom - parts[i].at.top, text);
      }
      continue;
    }
    char copy[2100];
    bool ok = false;
    for (ULONGLONG until = GetTickCount64() + (line_number < 3 ? 25000 : 4000); !ok && GetTickCount64() < until;) {
      strcpy(copy, rest);
      if (!(ok = step(line, copy))) Sleep(15);
    }
    if (!ok) printf("step %d failed: %s %s\n", line_number, line, rest), mistakes++;
  }
  GUITHREADINFO last = {.cbSize = sizeof last};
  if (mistakes && GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &last)) {
    wchar_t text[200] = L"";
    if (last.hwndFocus) SendMessageW(last.hwndFocus, WM_GETTEXT, 200, (LPARAM)text);
    printf("the focus is in: %ls\n", text);
  }
  read_output();
  if (mistakes) printf("its output: %s\n", output);
  if (WaitForSingleObject(app.hProcess, 0) != WAIT_OBJECT_0) {
    if (!mistakes) printf("the app still runs\n"), mistakes++;
    TerminateProcess(app.hProcess, 9);
  }
  CloseDesktop(desk);
  return mistakes ? 1 : 0;
}
