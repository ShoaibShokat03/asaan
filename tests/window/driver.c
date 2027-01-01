// Uses a Windows app as a person does, for run.mjs: driver app.exe < steps, or: driver asaan.exe run app.an < steps
// The app runs on a desktop of its own, so nothing appears on the screen and no key goes to the wrong window.
// Steps, one on each line. A part is found by its text, a field by the label before it:
//   window Title        waits for this window, and uses it from now on
//   message              waits for a message, such as "Delete it?", and uses it from now on
//   click Text, check Text, type Label=words, enter Label, pick Label=option
//   see Text, gone Text, value Label=words, off Text, on Text, checked Text, unchecked Text, focus Label, shown Text (not below the end), tab, menu, noMenu, count Text=2
//   item File>Open, itemOn, itemOff, itemChecked, itemGone, press Ctrl+S, file name.txt (in the window for a file)
//   tab Title (opens a tab; without a title it is the Tab key), titles One|Two, type Label=one\ntwo (two lines)
//   rows List=3, row List=0:Tea|50, choose List=1, chosen List=1, double List=1 (a double click)
//   sort List=1 (a click on the title of the second column), pixel 10,20=#202020 (a color inside the window)
//   size 420x380, wait 200, close, noWindow Title, ends 0, output Text, look (writes all parts), cpu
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
static char problem[300];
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
// A mouse wakes the window that it clicks. BM_CLICK does not, and it is lost when no window of the app is awake.
static void wake_window(void) {
  DWORD thread = GetWindowThreadProcessId(window, NULL), own = GetCurrentThreadId();
  GUITHREADINFO info = {.cbSize = sizeof info};
  if (GetGUIThreadInfo(thread, &info) && info.hwndActive == window) return;
  AttachThreadInput(own, thread, TRUE);
  SetActiveWindow(window);
  AttachThreadInput(own, thread, FALSE);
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

static void picture(const char *path, int x, int y, char color[8]) { // or, without a path, the color of one place in the window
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
  if (!path) {
    POINT p = {x, y};
    ClientToScreen(window, &p);
    p.x -= r.left, p.y -= r.top;
    if (p.x >= 0 && p.y >= 0 && p.x < w && p.y < h) {
      const unsigned char *dot = (unsigned char *)data + ((h - 1 - p.y) * w + p.x) * 4;
      snprintf(color, 8, "#%02x%02x%02x", dot[2], dot[1], dot[0]);
    }
  }
  BITMAPFILEHEADER head = {.bfType = 0x4D42, .bfOffBits = sizeof head + sizeof info, .bfSize = bytes + sizeof head + sizeof info};
  FILE *f = path ? fopen(path, "wb") : NULL;
  if (f) fwrite(&head, sizeof head, 1, f), fwrite(&info, sizeof info, 1, f), fwrite(data, bytes, 1, f), fclose(f);
  free(data);
  DeleteObject(map), DeleteDC(dc), ReleaseDC(NULL, screen);
}

// ---------- Lists, menus, keys and the window for a file ----------

typedef struct { UINT mask; int item, column; UINT state, state_mask; wchar_t *text; int text_len, image; LPARAM data; int more[8]; void *much[4]; } Item;

static LRESULT ask_list(HWND h, UINT message, WPARAM a, Item *item, wchar_t *text) { // the data must be in the memory of the app
  DWORD id = 0;
  GetWindowThreadProcessId(h, &id); // with `asaan run`, it is another program
  HANDLE process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, id);
  char *there = VirtualAllocEx(process, NULL, 4096, MEM_COMMIT, PAGE_READWRITE);
  if (text) item->text = (wchar_t *)(there + 1024), item->text_len = 500;
  WriteProcessMemory(process, there, item, sizeof *item, NULL);
  LRESULT r = SendMessageW(h, message, a, (LPARAM)there);
  if (text) ReadProcessMemory(process, there + 1024, text, 1000, NULL), text[499] = 0;
  VirtualFreeEx(process, there, 0, MEM_RELEASE);
  CloseHandle(process);
  return r;
}

static void ask_tab(HWND h, int at, wchar_t *text) {
  struct { UINT mask; DWORD state, state_mask; wchar_t *text; int text_len, image; LPARAM data; } item = {.mask = 1, .text_len = 500};
  DWORD id = 0;
  GetWindowThreadProcessId(h, &id);
  HANDLE process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, id);
  char *there = VirtualAllocEx(process, NULL, 4096, MEM_COMMIT, PAGE_READWRITE);
  item.text = (wchar_t *)(there + 1024);
  WriteProcessMemory(process, there, &item, sizeof item, NULL);
  SendMessageW(h, 0x133C, (WPARAM)at, (LPARAM)there);
  ReadProcessMemory(process, there + 1024, text, 1000, NULL), text[499] = 0;
  VirtualFreeEx(process, there, 0, MEM_RELEASE);
  CloseHandle(process);
}

static void ask_place(HWND h, UINT message, int at, RECT *r) {
  DWORD id = 0;
  GetWindowThreadProcessId(h, &id);
  HANDLE process = OpenProcess(PROCESS_VM_OPERATION | PROCESS_VM_READ | PROCESS_VM_WRITE, FALSE, id);
  char *there = VirtualAllocEx(process, NULL, 4096, MEM_COMMIT, PAGE_READWRITE);
  SendMessageW(h, message, (WPARAM)at, (LPARAM)there);
  ReadProcessMemory(process, there, r, sizeof *r, NULL);
  VirtualFreeEx(process, there, 0, MEM_RELEASE);
  CloseHandle(process);
}

static void row_text(HWND h, int row, wchar_t *all) { // "Tea|50"
  HWND head = (HWND)SendMessageW(h, 0x101F, 0, 0);
  int columns = head ? (int)SendMessageW(head, 0x1200, 0, 0) : 1;
  *all = 0;
  for (int i = 0; i < columns && i < 8; i++) {
    wchar_t text[500];
    Item item = {.mask = 1, .column = i};
    ask_list(h, 0x1073, (WPARAM)row, &item, text);
    if (i) wcscat(all, L"|");
    wcscat(all, text);
  }
}

// "File>More>About": the menu and the place of the item in it, or -1.
static int menu_item(const char *path, HMENU *menu) {
  wchar_t all[500], *part = all;
  wcscpy(all, wide(path));
  *menu = GetMenu(window);
  while (*menu) {
    wchar_t *next = wcschr(part, L'>');
    if (next) *next++ = 0;
    int i = GetMenuItemCount(*menu) - 1;
    for (; i >= 0; i--) {
      wchar_t text[500] = L"";
      GetMenuStringW(*menu, (UINT)i, text, 500, MF_BYPOSITION);
      if (!next && wcschr(part, L'~') == NULL) text[wcscspn(text, L"\t")] = 0;
      for (wchar_t *c = text; *c; c++) if (*c == L'\t') *c = L'~';
      if (same(text, part)) break;
    }
    if (i < 0 || !next) return i;
    *menu = GetSubMenu(*menu, i);
    part = next;
  }
  return -1;
}

static bool press(char *keys) { // Ctrl+Shift+S, on the part with the focus
  GUITHREADINFO info = {.cbSize = sizeof info};
  DWORD thread = GetWindowThreadProcessId(window, NULL);
  if (!GetGUIThreadInfo(thread, &info) || !info.hwndFocus) return false;
  BYTE state[256] = {0}, none[256] = {0};
  for (char *next; (next = strchr(keys, '+')); keys = next + 1) state[*keys == 'C' ? VK_CONTROL : *keys == 'S' ? VK_SHIFT : VK_MENU] = 0x80;
  WPARAM key = *keys == 'F' && keys[1] ? (WPARAM)(VK_F1 + atoi(keys + 1) - 1) : !strcmp(keys, "Enter") ? VK_RETURN : !strcmp(keys, "Escape") ? VK_ESCAPE : !strcmp(keys, "Down") ? VK_DOWN : (WPARAM)*keys;
  AttachThreadInput(GetCurrentThreadId(), thread, TRUE);
  SetKeyboardState(state);
  PostMessageW(info.hwndFocus, state[VK_MENU] ? WM_SYSKEYDOWN : WM_KEYDOWN, key, 1);
  SendMessageW(window, WM_NULL, 0, 0);
  Sleep(400); // long enough, also when the computer is busy
  SetKeyboardState(none);
  AttachThreadInput(GetCurrentThreadId(), thread, FALSE);
  return true;
}

static BOOL CALLBACK look_for_edit(HWND h, LPARAM data) {
  wchar_t class[50];
  GetClassNameW(h, class, 50);
  if (wcscmp(class, L"Edit") || !IsWindowVisible(h)) return TRUE;
  *(HWND *)data = h;
  return FALSE;
}

static bool step(const char *word, char *rest) {
  char *value = strchr(rest, '=');
  if (!strcmp(word, "type") || !strcmp(word, "pick") || !strcmp(word, "value") || !strcmp(word, "count") || !strcmp(word, "rows") || !strcmp(word, "row") || !strcmp(word, "choose") || !strcmp(word, "chosen") || !strcmp(word, "double") || !strcmp(word, "tap") || !strcmp(word, "sort") || !strcmp(word, "pixel")) { if (value) *value++ = 0; else return false; }
  bool ok = false;
  for (char *c = value ? value : rest; (c = strstr(c, "\\n")); c += 2) memcpy(c, "\r\n", 2); // a new line in a field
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
    bool over = WaitForSingleObject(app.hProcess, 0) == WAIT_OBJECT_0;
    ok = over && GetExitCodeProcess(app.hProcess, &code) && (int)code == atoi(rest);
    if (!over) snprintf(problem, sizeof problem, "it still runs");
    else if (!ok) snprintf(problem, sizeof problem, "it ended with %lx", code);
  } else if (!strcmp(word, "item") || !strcmp(word, "itemOn") || !strcmp(word, "itemOff") || !strcmp(word, "itemChecked") || !strcmp(word, "itemGone")) {
    HMENU menu;
    int i = menu_item(rest, &menu);
    UINT state = i < 0 ? 0 : GetMenuState(menu, (UINT)i, MF_BYPOSITION);
    if (!strcmp(word, "itemGone")) return i < 0;
    if (i < 0) return false;
    if (!strcmp(word, "item") && (ok = !(state & MF_GRAYED))) PostMessageW(window, WM_COMMAND, GetMenuItemID(menu, i), 0);
    if (!strcmp(word, "itemOn")) ok = !(state & MF_GRAYED);
    if (!strcmp(word, "itemOff")) ok = state & MF_GRAYED;
    if (!strcmp(word, "itemChecked")) ok = state & MF_CHECKED;
  } else if (!strcmp(word, "tab") || !strcmp(word, "titles")) {
    wchar_t all[1000] = L"";
    read_parts();
    for (int i = 0; i < part_count && !ok; i++) {
      if (wcscmp(parts[i].class, L"SysTabControl32")) continue;
      int n = (int)SendMessageW(parts[i].h, 0x1304, 0, 0);
      for (int k = 0; k < n && !ok; k++) {
        wchar_t text[500];
        ask_tab(parts[i].h, k, text);
        if (k) wcscat(all, L"|");
        wcscat(all, text);
        if (!strcmp(word, "tab") && same(text, wide(rest))) { // clicks on the title
          RECT r;
          ask_place(parts[i].h, 0x130A, k, &r);
          PostMessageW(parts[i].h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2));
          PostMessageW(parts[i].h, WM_LBUTTONUP, 0, MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2));
          ok = true;
        }
      }
      if (!strcmp(word, "titles")) ok = same(all, wide(rest)), snprintf(problem, sizeof problem, "it is: %ls", all);
    }
  } else if (!strcmp(word, "foot")) { // foot 2/3: a click on the second of three tabs at the bottom of a phone
    int n = 0, of = 0;
    RECT r;
    if (sscanf(rest, "%d/%d", &n, &of) != 2 || !GetWindowRect(window, &r)) return false;
    PostMessageW(window, WM_NCLBUTTONDOWN, 19 /* HTOBJECT */, MAKELPARAM(r.left + (r.right - r.left) * (2 * n - 1) / (2 * of), r.bottom - 35));
    ok = true;
  } else if (!strcmp(word, "burger")) { // the sign at the left of the title of a phone: its menu, or the way back
    RECT r, in;
    POINT at = {0, 0};
    GetWindowRect(window, &r), GetClientRect(window, &in), ClientToScreen(window, &at);
    PostMessageW(window, WM_NCLBUTTONDOWN, 19 /* HTOBJECT */, MAKELPARAM(at.x + (*rest == 'r' ? in.right - 20 : 20), at.y - 20)); // burger right: in Urdu
    ok = true;
  } else if (!strcmp(word, "beside")) { // beside the open menu
    RECT in;
    GetClientRect(window, &in);
    PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(*rest == 'l' ? 10 : in.right - 10, 200));
    ok = true;
  } else if (!strcmp(word, "clickAt")) PostMessageW(window, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(strchr(rest, ',') ? atoi(strchr(rest, ',') + 1) : 20, atoi(rest))), ok = true; // a click on a small window of a phone, this far from its top
  else if (!strcmp(word, "press")) ok = press(rest);
  else if (!strcmp(word, "file")) { // writes the name into the window for a file, and clicks its main button
    HWND edit = NULL;
    EnumChildWindows(window, look_for_edit, (LPARAM)&edit);
    wchar_t path[1000];
    if (!edit) return false;
    GetFullPathNameW(wide(rest), 1000, path, NULL);
    Sleep(500); // it writes its own name first
    SendMessageW(edit, WM_SETTEXT, 0, 0);
    for (wchar_t *c = path; *c; c++) SendMessageW(edit, WM_CHAR, *c, 1);
    Sleep(100);
    PostMessageW(window, WM_COMMAND, IDOK, 0);
    ok = true;
  } else if (!strcmp(word, "pixel")) {
    char color[8] = "";
    picture(NULL, atoi(rest), atoi(strchr(rest, ',') + 1), color);
    ok = !strcmp(color, value);
    snprintf(problem, sizeof problem, "it is: %s", color);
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
    if (!strcmp(word, "click") || !strcmp(word, "check")) { if ((ok = IsWindowEnabled(p->h))) wake_window(), PostMessageW(p->h, BM_CLICK, 0, 0); }
    if (!strcmp(word, "type") && GetWindowLongPtrW(p->h, GWL_STYLE) & ES_MULTILINE && !_wcsicmp(p->class, L"Edit")) SendMessageW(p->h, EM_SETSEL, 0, -1), SendMessageW(p->h, EM_REPLACESEL, TRUE, (LPARAM)wide(value)), ok = true; // it does not tell about WM_SETTEXT
    else if (!strcmp(word, "type")) SendMessageW(p->h, WM_SETTEXT, 0, (LPARAM)wide(value)), ok = true;
    if (!strcmp(word, "enter")) PostMessageW(p->h, WM_KEYDOWN, VK_RETURN, 0x1C0001), ok = true;
    if (!strcmp(word, "rows")) ok = SendMessageW(p->h, 0x1004, 0, 0) == atoi(value);
    if (!strcmp(word, "row")) { // row Items=0:Tea|50
      wchar_t text[4200];
      row_text(p->h, atoi(value), text);
      ok = !wcscmp(text, wide(strchr(value, ':') + 1));
      if (!ok) snprintf(problem, sizeof problem, "it is: %ls", text);
    }
    if (!strcmp(word, "chosen")) ok = (int)SendMessageW(p->h, 0x100C, (WPARAM)-1, 2) == atoi(value);
    if (!strcmp(word, "choose")) {
      Item item = {.state = 3, .state_mask = 3};
      DWORD thread = GetWindowThreadProcessId(window, NULL);
      AttachThreadInput(GetCurrentThreadId(), thread, TRUE);
      SetFocus(p->h);
      AttachThreadInput(GetCurrentThreadId(), thread, FALSE);
      ok = ask_list(p->h, 0x102B, (WPARAM)atoi(value), &item, NULL);
    }
    if (!strcmp(word, "double") || !strcmp(word, "tap")) { // tap: one click, on a phone
      HWND head = (HWND)SendMessageW(p->h, 0x101F, 0, 0);
      RECT r = {0};
      if (head && IsWindowVisible(head)) GetClientRect(head, &r);
      int height = (int)HIWORD(SendMessageW(p->h, 0x1040, 1, 0)) - (int)HIWORD(SendMessageW(p->h, 0x1040, 0, 0));
      LPARAM at = MAKELPARAM(20, r.bottom + height * atoi(value) + height / 2);
      PostMessageW(p->h, WM_LBUTTONDOWN, MK_LBUTTON, at), PostMessageW(p->h, WM_LBUTTONUP, 0, at);
      if (*word == 'd') PostMessageW(p->h, WM_LBUTTONDBLCLK, MK_LBUTTON, at), PostMessageW(p->h, WM_LBUTTONUP, 0, at);
      ok = true;
    }
    if (!strcmp(word, "sort")) {
      HWND head = (HWND)SendMessageW(p->h, 0x101F, 0, 0);
      RECT r = {0};
      if (!head) return false;
      ask_place(head, 0x1207, atoi(value), &r);
      LPARAM at = MAKELPARAM((r.left + r.right) / 2, (r.top + r.bottom) / 2);
      PostMessageW(head, WM_LBUTTONDOWN, MK_LBUTTON, at), PostMessageW(head, WM_LBUTTONUP, 0, at);
      ok = true;
    }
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
  HANDLE to, job = CreateJobObjectW(NULL, NULL); // when we end, everything ends that the app started
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE};
  SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
  AssignProcessToJobObject(job, GetCurrentProcess());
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
    if (!strcmp(line, "cpu")) { // writes how long the app has worked, in milliseconds
      FILETIME a, b, system, own;
      GetProcessTimes(app.hProcess, &a, &b, &system, &own);
      printf("cpu %lu\n", (own.dwLowDateTime + system.dwLowDateTime) / 10000);
      continue;
    }
    if (!strcmp(line, "noMenu")) { // again and again, because a menu that only just opens does not hear it
      GUITHREADINFO info = {.cbSize = sizeof info, .flags = GUI_INMENUMODE};
      for (int i = 0; i < 100 && (info.flags & GUI_INMENUMODE); i++) PostMessageW(window, WM_CANCELMODE, 0, 0), Sleep(10), GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info);
      continue;
    }
    if (!strcmp(line, "tab") && !*rest) {
      GUITHREADINFO info = {.cbSize = sizeof info};
      if (GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &info)) PostMessageW(info.hwndFocus, WM_KEYDOWN, VK_TAB, 0xF0001);
      Sleep(60);
      continue;
    }
    if (!strcmp(line, "picture")) { picture(rest, 0, 0, NULL); continue; }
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
    if (!ok) printf("step %d failed: %s %s\n%s\n", line_number, line, rest, problem), mistakes++;
  }
  GUITHREADINFO last = {.cbSize = sizeof last};
  if (mistakes && GetGUIThreadInfo(GetWindowThreadProcessId(window, NULL), &last)) {
    wchar_t text[200] = L"";
    if (last.hwndFocus) SendMessageW(last.hwndFocus, WM_GETTEXT, 200, (LPARAM)text);
    printf("the focus is in: %ls\n", text);
    read_parts();
    for (int i = 0; i < part_count; i++) printf("  %ls: %ls\n", parts[i].class, parts[i].text);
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
