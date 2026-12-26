// The setup of an app with windows: asaan build shop.an --installer. It is a small program of its own, without the rest
// of the runtime. The compiler writes app_name, app_file, app_version, app_maker and app_exe before this text.
// The app is in it as data 200, and as data 201 this same program without data. That one is the uninstaller.
// Everything is for this user only, so Windows does not ask for an administrator:
//   %LOCALAPPDATA%\Programs\<app_file>   the program and uninstall.exe
//   the start menu, and the desktop when the user wants it
//   HKEY_CURRENT_USER\...\Uninstall\Asaan.<app_file>   the line in the list of apps of Windows
// Only these are removed again. Files that the app wrote stay.
#ifndef UNICODE
#define UNICODE
#endif
#define WIN32_LEAN_AND_MEAN // the C compiler that comes with Asaan has only the most important files
#include <windows.h>
#include <stdbool.h>
#include <stdio.h>

#define SETUP_PATH 1200

static wchar_t folder[SETUP_PATH], program[SETUP_PATH], remover[SETUP_PATH], reg_key[SETUP_PATH], menu_link[SETUP_PATH], desk_link[SETUP_PATH];
static bool quiet;
static HWND window, action, cancel, desktop, title_text, more_text;
static bool is_done;

static void *system_call(const wchar_t *file, const char *name) {
  HMODULE m = LoadLibraryExW(file, NULL, 0x800 /* LOAD_LIBRARY_SEARCH_SYSTEM32 */);
  return m ? (void *)GetProcAddress(m, name) : NULL;
}

static int say(UINT kind, const wchar_t *text) {
  if (quiet) return IDCANCEL;
  return MessageBoxW(window, text, app_name, kind);
}

static bool known_folder(int number, wchar_t *out) { // number: CSIDL
  HRESULT (WINAPI *get)(HWND, int, HANDLE, DWORD, wchar_t *) = system_call(L"shell32.dll", "SHGetFolderPathW");
  return get && get(NULL, number | 0x8000 /* make it */, NULL, 0, out) == S_OK;
}

static bool find_places(void) {
  wchar_t local[MAX_PATH], menu[MAX_PATH], desk[MAX_PATH];
  if (!known_folder(0x1C, local) || !known_folder(2, menu) || !known_folder(0x10, desk)) return false;
  swprintf(folder, SETUP_PATH, L"%ls\\Programs\\%ls", local, app_file);
  swprintf(program, SETUP_PATH, L"%ls\\%ls", folder, app_exe);
  swprintf(remover, SETUP_PATH, L"%ls\\uninstall.exe", folder);
  swprintf(menu_link, SETUP_PATH, L"%ls\\%ls.lnk", menu, app_file);
  swprintf(desk_link, SETUP_PATH, L"%ls\\%ls.lnk", desk, app_file);
  swprintf(reg_key, SETUP_PATH, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Asaan.%ls", app_file);
  return true;
}

// The version that is installed now, or "".
static void installed_version(wchar_t *out, DWORD size) {
  DWORD bytes = size * sizeof *out;
  if (RegGetValueW(HKEY_CURRENT_USER, reg_key, L"DisplayVersion", RRF_RT_REG_SZ, NULL, out, &bytes)) *out = 0;
}

static bool has_desktop_link(void) {
  DWORD value = 0, bytes = sizeof value;
  return !RegGetValueW(HKEY_CURRENT_USER, reg_key, L"AsaanDesktop", RRF_RT_REG_DWORD, NULL, &value, &bytes) && value;
}

// IShellLinkW and IPersistFile, only with the functions that are used. The place in the table is what counts.
typedef struct Com { void **calls; } Com;

static bool make_link(const wchar_t *path) {
  static const GUID link_class = {0x00021401, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}}, link_id = {0x000214F9, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}},
                    file_id = {0x0000010B, 0, 0, {0xC0, 0, 0, 0, 0, 0, 0, 0x46}};
  HRESULT (WINAPI *begin)(void *, DWORD) = system_call(L"ole32.dll", "CoInitializeEx");
  HRESULT (WINAPI *create)(const GUID *, void *, DWORD, const GUID *, void **) = system_call(L"ole32.dll", "CoCreateInstance");
  Com *link = NULL, *file = NULL;
  if (!begin || !create) return false;
  begin(NULL, 2);
  if (create(&link_class, NULL, 1, &link_id, (void **)&link) < 0) return false;
  bool ok = ((HRESULT (WINAPI *)(Com *, const wchar_t *))link->calls[20])(link, program) >= 0 // SetPath
         && ((HRESULT (WINAPI *)(Com *, const wchar_t *))link->calls[9])(link, folder) >= 0   // SetWorkingDirectory
         && ((HRESULT (WINAPI *)(Com *, const GUID *, void **))link->calls[0])(link, &file_id, (void **)&file) >= 0;
  if (ok) {
    ok = ((HRESULT (WINAPI *)(Com *, const wchar_t *, BOOL))file->calls[6])(file, path, TRUE) >= 0; // Save
    ((ULONG (WINAPI *)(Com *))file->calls[2])(file);
  }
  ((ULONG (WINAPI *)(Com *))link->calls[2])(link);
  return ok;
}

// Writes it beside its place first, so a stopped setup never leaves half a program.
static bool write_part(int number, const wchar_t *path, DWORD *size) {
  HRSRC found = FindResourceW(NULL, MAKEINTRESOURCEW(number), (LPCWSTR)MAKEINTRESOURCEW(10));
  const void *data = found ? LockResource(LoadResource(NULL, found)) : NULL;
  wchar_t fresh[SETUP_PATH + 8];
  if (!data) return false;
  *size = SizeofResource(NULL, found);
  swprintf(fresh, SETUP_PATH + 8, L"%ls.new", path);
  HANDLE f = CreateFileW(fresh, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD done = 0;
  bool ok = WriteFile(f, data, *size, &done, NULL) && done == *size;
  ok = CloseHandle(f) && ok;
  for (int i = 0; ok && i < 20; i++) { // a virus scanner can hold a new file for a moment
    if (MoveFileExW(fresh, path, MOVEFILE_REPLACE_EXISTING)) return true;
    Sleep(50);
  }
  DeleteFileW(fresh);
  return false;
}

static void write_text(HKEY key, const wchar_t *name, const wchar_t *text) {
  RegSetValueExW(key, name, 0, REG_SZ, (const BYTE *)text, (DWORD)((wcslen(text) + 1) * sizeof *text));
}

static void write_number(HKEY key, const wchar_t *name, DWORD value) {
  RegSetValueExW(key, name, 0, REG_DWORD, (const BYTE *)&value, sizeof value);
}

static bool install(bool on_desktop) {
  wchar_t text[SETUP_PATH * 2], up[SETUP_PATH];
  DWORD size = 0, more = 0;
  wcscpy(up, folder);
  *wcsrchr(up, L'\\') = 0;
  CreateDirectoryW(up, NULL);
  if (!CreateDirectoryW(folder, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) {
    swprintf(text, SETUP_PATH * 2, L"Windows does not let me make the folder\n%ls", folder);
    say(MB_ICONERROR, text);
    return false;
  }
  while (!write_part(200, program, &size)) {
    swprintf(text, SETUP_PATH * 2, L"The program cannot be written. If %ls is open, close it. Then try again.", app_name);
    if (say(MB_RETRYCANCEL | MB_ICONWARNING, text) != IDRETRY) return false;
  }
  HKEY key;
  if (!write_part(201, remover, &more) || RegCreateKeyExW(HKEY_CURRENT_USER, reg_key, 0, NULL, 0, KEY_WRITE, NULL, &key, NULL)) {
    say(MB_ICONERROR, L"Windows did not let me finish. Start this setup again.");
    return false;
  }
  write_text(key, L"DisplayName", app_name);
  write_text(key, L"DisplayVersion", app_version);
  if (*app_maker) write_text(key, L"Publisher", app_maker);
  write_text(key, L"DisplayIcon", program);
  write_text(key, L"InstallLocation", folder);
  swprintf(text, SETUP_PATH * 2, L"\"%ls\"", remover);
  write_text(key, L"UninstallString", text);
  swprintf(text, SETUP_PATH * 2, L"\"%ls\" /quiet", remover);
  write_text(key, L"QuietUninstallString", text);
  write_number(key, L"EstimatedSize", (size + more) / 1024);
  write_number(key, L"NoModify", 1);
  write_number(key, L"NoRepair", 1);
  bool linked = make_link(menu_link), before = has_desktop_link();
  if (on_desktop) linked = make_link(desk_link) && linked;
  else if (before) DeleteFileW(desk_link);
  write_number(key, L"AsaanDesktop", on_desktop);
  RegCloseKey(key);
  if (!linked) say(MB_ICONWARNING, L"The program is installed, but Windows did not let me make its shortcut.");
  return true;
}

static void open_program(void) {
  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION made;
  wchar_t line[SETUP_PATH + 4];
  swprintf(line, SETUP_PATH + 4, L"\"%ls\"", program);
  if (!CreateProcessW(program, line, NULL, NULL, FALSE, 0, NULL, folder, &start, &made)) return;
  CloseHandle(made.hThread), CloseHandle(made.hProcess);
}

// A program cannot delete itself. So a copy in the temporary folder does the work, see clean_up.
static int start_removing(void) {
  wchar_t own[SETUP_PATH], temp[MAX_PATH + 1], copy[SETUP_PATH], line[SETUP_PATH * 2], text[600];
  swprintf(text, 600, L"Remove %ls from this computer?\n\nFiles that you made with it stay.", app_name);
  if (!quiet && MessageBoxW(NULL, text, app_name, MB_YESNO | MB_ICONQUESTION) != IDYES) return 0;
  GetModuleFileNameW(NULL, own, SETUP_PATH);
  if (!GetTempPathW(MAX_PATH + 1, temp)) return 1;
  swprintf(copy, SETUP_PATH, L"%lsasaan-remove-%lu-%lu.exe", temp, GetCurrentProcessId(), GetTickCount());
  if (!CopyFileW(own, copy, TRUE)) return say(MB_ICONERROR, L"Windows did not let me start removing it."), 1;
  swprintf(line, SETUP_PATH * 2, L"\"%ls\" /remove %lu%ls", copy, GetCurrentProcessId(), quiet ? L" /quiet" : L"");
  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION made;
  bool ok = CreateProcessW(copy, line, NULL, NULL, FALSE, 0, NULL, temp, &start, &made);
  if (ok) CloseHandle(made.hThread), CloseHandle(made.hProcess);
  else DeleteFileW(copy);
  return ok ? 0 : 1;
}

// The last thing the copy does: the command line of Windows deletes it, as soon as it has ended.
static void clean_up(void) {
  wchar_t own[SETUP_PATH], shell[SETUP_PATH], line[600];
  UINT n = GetSystemDirectoryW(shell, MAX_PATH);
  GetModuleFileNameW(NULL, own, SETUP_PATH);
  wchar_t *name = wcsrchr(own, L'\\');
  if (!n || !name || wcsncmp(name + 1, L"asaan-remove-", 13)) return;
  *name++ = 0; // the name has only letters, numbers and -, and the folder is where the command starts
  wcscat(shell, L"\\cmd.exe");
  swprintf(line, 600, L"cmd.exe /d /c for /l %%i in (1,1,20) do @if exist %ls (del /f %ls & if exist %ls ping -n 2 127.0.0.1)", name, name, name);
  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION made;
  if (CreateProcessW(shell, line, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, own, &start, &made)) CloseHandle(made.hThread), CloseHandle(made.hProcess);
}

static bool remove_one(const wchar_t *path) {
  for (int i = 0; i < 20; i++) {
    if (DeleteFileW(path) || GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND) return true;
    Sleep(50);
  }
  return false;
}

static int remove_all(DWORD first) {
  wchar_t text[SETUP_PATH * 2];
  HANDLE other = OpenProcess(SYNCHRONIZE, FALSE, first);
  if (other) WaitForSingleObject(other, 10000), CloseHandle(other);
  while (!remove_one(program)) {
    swprintf(text, SETUP_PATH * 2, L"%ls is open. Close it, and try again.", app_name);
    if (say(MB_RETRYCANCEL | MB_ICONWARNING, text) != IDRETRY) return 1;
  }
  remove_one(remover);
  DeleteFileW(menu_link);
  if (has_desktop_link()) DeleteFileW(desk_link);
  RegDeleteKeyW(HKEY_CURRENT_USER, reg_key);
  if (RemoveDirectoryW(folder)) swprintf(text, SETUP_PATH * 2, L"%ls is removed.", app_name); // only an empty one
  else swprintf(text, SETUP_PATH * 2, L"%ls is removed. Its own files are still in\n%ls", app_name, folder);
  say(MB_ICONINFORMATION, text);
  return 0;
}

static LRESULT CALLBACK on_message(HWND w, UINT message, WPARAM a, LPARAM b) {
  if (message == WM_CTLCOLORSTATIC) return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
  if (message == WM_DESTROY) return PostQuitMessage(0), 0;
  if (message == WM_CLOSE || (message == WM_COMMAND && LOWORD(a) == IDCANCEL)) return DestroyWindow(w), 0;
  if (message == WM_COMMAND && LOWORD(a) == IDOK) {
    if (is_done) return open_program(), DestroyWindow(w), 0;
    EnableWindow(action, FALSE);
    SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_WAIT));
    is_done = install(SendMessageW(desktop, BM_GETCHECK, 0, 0) == BST_CHECKED);
    EnableWindow(action, TRUE);
    if (is_done) {
      wchar_t text[600];
      swprintf(text, 600, L"%ls is installed", app_name);
      SetWindowTextW(title_text, text);
      SetWindowTextW(more_text, L"You find it in the start menu.");
      ShowWindow(desktop, SW_HIDE);
      SetWindowTextW(action, L"&Open");
      SetWindowTextW(cancel, L"&Close");
    }
    SetFocus(action);
    return 0;
  }
  return DefWindowProcW(w, message, a, b);
}

static int px(int n) {
  static int dpi;
  if (!dpi) {
    UINT (WINAPI *get)(void) = system_call(L"user32.dll", "GetDpiForSystem");
    dpi = get ? (int)get() : 96;
  }
  return MulDiv(n, dpi, 96);
}

static HWND add_part(const wchar_t *kind, const wchar_t *text, DWORD style, int number, int x, int y, int w, int h, HFONT font) {
  HWND made = CreateWindowExW(0, kind, text, WS_CHILD | WS_VISIBLE | style, px(x), px(y), px(w), px(h), window, (HMENU)(INT_PTR)number, GetModuleHandleW(NULL), NULL);
  SendMessageW(made, WM_SETFONT, (WPARAM)font, 0);
  return made;
}

static int show_window(void) {
  wchar_t old[100], text[600];
  installed_version(old, 100);
  HFONT (WINAPI *make_font)(const LOGFONTW *) = system_call(L"gdi32.dll", "CreateFontIndirectW");
  LOGFONTW look = {.lfHeight = -px(15), .lfWeight = 400, .lfCharSet = DEFAULT_CHARSET, .lfQuality = CLEARTYPE_QUALITY, .lfFaceName = L"Segoe UI"};
  HFONT font = make_font ? make_font(&look) : NULL;
  look.lfHeight = -px(22), look.lfWeight = 600;
  HFONT big = make_font ? make_font(&look) : NULL;
  HINSTANCE self = GetModuleHandleW(NULL);
  HICON icon = LoadIconW(self, MAKEINTRESOURCEW(1));
  if (!icon) icon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
  WNDCLASSEXW c = {.cbSize = sizeof c, .lpfnWndProc = on_message, .hInstance = self, .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .hIcon = icon,
                   .hIconSm = LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0),
                   .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1), .lpszClassName = L"AsaanSetup"};
  RegisterClassExW(&c);
  RECT r = {0, 0, px(480), px(210)};
  DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
  AdjustWindowRectEx(&r, style, FALSE, 0);
  int w = r.right - r.left, h = r.bottom - r.top;
  swprintf(text, 600, L"%ls setup", app_name);
  window = CreateWindowExW(WS_EX_CONTROLPARENT, L"AsaanSetup", text, style, (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, NULL, NULL, self, NULL);
  if (!window) return 1;
  HWND picture = add_part(L"STATIC", L"", SS_ICON | SS_REALSIZECONTROL, 0, 24, 24, 48, 48, font);
  HICON large = LoadImageW(self, MAKEINTRESOURCEW(1), IMAGE_ICON, px(48), px(48), 0);
  SendMessageW(picture, 0x170 /* STM_SETICON */, (WPARAM)(large ? large : icon), 0);
  swprintf(text, 600, *old ? L"Update %ls" : L"Install %ls", app_name);
  title_text = add_part(L"STATIC", text, SS_NOPREFIX | SS_ENDELLIPSIS, 0, 92, 20, 364, 32, big);
  if (*old && wcscmp(old, app_version)) swprintf(text, 600, L"From version %ls to %ls", old, app_version);
  else swprintf(text, 600, *app_maker ? L"Version %ls, made by %ls" : L"Version %ls", app_version, app_maker);
  more_text = add_part(L"STATIC", text, SS_NOPREFIX | SS_ENDELLIPSIS, 0, 92, 54, 364, 24, font);
  desktop = add_part(L"BUTTON", L"Also put it on the &desktop", WS_TABSTOP | BS_AUTOCHECKBOX, 10, 92, 92, 364, 26, font);
  if (*old && has_desktop_link()) SendMessageW(desktop, BM_SETCHECK, BST_CHECKED, 0);
  action = add_part(L"BUTTON", *old ? L"&Update" : L"&Install", WS_TABSTOP | BS_DEFPUSHBUTTON, IDOK, 236, 156, 106, 32, font);
  cancel = add_part(L"BUTTON", L"&Cancel", WS_TABSTOP, IDCANCEL, 350, 156, 106, 32, font);
  ShowWindow(window, SW_SHOWNORMAL);
  SetFocus(action);
  for (MSG m; GetMessageW(&m, NULL, 0, 0) > 0;)
    if (!IsDialogMessageW(window, &m)) TranslateMessage(&m), DispatchMessageW(&m);
  return 0;
}

int main(void) {
  int count = __argc;
  bool on_desktop = false;
  DWORD first = 0;
  for (int i = 1; i < count; i++) {
    if (!strcmp(__argv[i], "/quiet")) quiet = true;
    if (!strcmp(__argv[i], "/desktop")) on_desktop = true;
    if (!strcmp(__argv[i], "/remove") && i + 1 < count) first = strtoul(__argv[++i], NULL, 10);
  }
  if (!find_places()) return say(MB_ICONERROR, L"Windows did not tell me where programs are kept."), 1;
  if (first) {
    int result = remove_all(first);
    clean_up();
    return result;
  }
  if (!FindResourceW(NULL, MAKEINTRESOURCEW(200), (LPCWSTR)MAKEINTRESOURCEW(10))) return start_removing();
  if (quiet) return install(on_desktop || has_desktop_link()) ? 0 : 1;
  return show_window();
}
