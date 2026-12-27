// asaan dev: runs a program, and builds and starts it again after every change.
#include "editor.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>

bool is_dev;
static volatile bool stopping;

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

// The memory of the compiler is freed after every build, so what stays is copied here.
static wchar_t *keep(const char *s) {
  wchar_t *w = _wcsdup(wide(s));
  if (!w) stop("The computer is out of memory", "");
  return w;
}

// ---------- Watching files ----------
// Looking at the times of the files is simple, and it also works for editors that save in unusual ways.

static wchar_t **watched;
static int watched_count, watched_cap;
static int looked_at; // files in `public`

static void watch(const char *path) {
  wchar_t *w = keep(path);
  for (int i = 0; i < watched_count; i++)
    if (!wcscmp(watched[i], w)) { free(w); return; }
  if (watched_count == watched_cap) {
    watched_cap = watched_cap ? watched_cap * 2 : 16;
    watched = realloc(watched, sizeof *watched * (size_t)watched_cap);
    if (!watched) stop("The computer is out of memory", "");
  }
  watched[watched_count++] = w;
}

static uint64_t mix(uint64_t h, uint64_t value) { return (h ^ value) * 0x9E3779B97F4A7C15u ^ h >> 29; }

static uint64_t add_file_state(uint64_t h, const wchar_t *path) {
  WIN32_FILE_ATTRIBUTE_DATA info;
  if (!GetFileAttributesExW(path, GetFileExInfoStandard, &info)) return mix(h, 7);
  h = mix(h, (uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime);
  return mix(h, (uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow);
}

static uint64_t add_folder_state(uint64_t h, const wchar_t *folder, int depth) {
  WIN32_FIND_DATAW item;
  size_t len = wcslen(folder);
  if (depth > 16 || len > 30000) return h;
  wchar_t *all = mem(sizeof *all * (len + 3));
  wcscpy(all, folder);
  wcscat(all, L"\\*");
  HANDLE find = FindFirstFileW(all, &item);
  if (find == INVALID_HANDLE_VALUE) return h;
  do {
    if (!wcscmp(item.cFileName, L".") || !wcscmp(item.cFileName, L"..") || ++looked_at > 20000) continue;
    for (const wchar_t *c = item.cFileName; *c; c++) h = mix(h, *c);
    h = mix(h, (uint64_t)item.ftLastWriteTime.dwHighDateTime << 32 | item.ftLastWriteTime.dwLowDateTime);
    h = mix(h, (uint64_t)item.nFileSizeHigh << 32 | item.nFileSizeLow);
    if ((item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(item.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT)) {
      wchar_t *next = mem(sizeof *next * (len + wcslen(item.cFileName) + 2));
      wcscpy(next, folder);
      next[len] = '\\';
      wcscpy(next + len + 1, item.cFileName);
      h = add_folder_state(h, next, depth + 1);
    }
  } while (FindNextFileW(find, &item));
  FindClose(find);
  return h;
}

static wchar_t *public_folder; // next to the main file
static bool public_here;       // the main file is in the current folder

static wchar_t **own_packages;  // the folders where packages of this computer come from
static int own_package_count;

static void watch_own_packages(void) {
  const char **list;
  while (own_package_count) free(own_packages[--own_package_count]);
  free(own_packages);
  int count = local_package_folders(&list);
  own_packages = malloc(sizeof *own_packages * (size_t)(count + 1));
  if (!own_packages) stop("The computer is out of memory", "");
  for (; own_package_count < count; own_package_count++) own_packages[own_package_count] = keep(list[own_package_count]);
}

static uint64_t state_of_files(void) {
  uint64_t h = 1;
  looked_at = 0;
  for (int i = 0; i < watched_count; i++) h = add_file_state(h, watched[i]);
  h = add_file_state(h, L".env");
  h = add_folder_state(h, public_folder, 0);
  for (int i = 0; i < own_package_count; i++) h = add_folder_state(h, own_packages[i], 0);
  return public_here ? h : add_folder_state(h, L"public", 0);
}

static ReadImport read_from_disk;
static wchar_t *top; // the folder of the main file
static const char *read_and_watch(const char *name, int *len, const char **problem) {
  watch(text_format("%s%s", narrow(top), name)); // also when it is not there yet
  return read_from_disk(name, len, problem);
}

// ---------- The program that runs ----------

typedef struct {
  HANDLE process;
  DWORD id;
  wchar_t *folder; // with program.exe
} Running;

static Running now;
static wchar_t *state_path, *own_temp_folder;
static bool with_https; // asaan dev --https

static void empty_folder(const wchar_t *folder) {
  WIN32_FIND_DATAW item;
  const char *name = narrow(folder);
  HANDLE find = FindFirstFileW(wide(text_format("%s/*", name)), &item);
  if (find != INVALID_HANDLE_VALUE) {
    do if (!(item.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
      const char *path = text_format("%s/%s", name, narrow(item.cFileName));
      for (int i = 0; i < 20 && !DeleteFileW(wide(path)) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(50); // virus scanners hold new files
    } while (FindNextFileW(find, &item));
    FindClose(find);
  }
  remove_folder(name);
}

// Asks the program to stop, as Ctrl+C does. A program that does not listen is ended.
static void stop_program(void) {
  if (now.process) {
    if (WaitForSingleObject(now.process, 0) == WAIT_TIMEOUT) {
      bool asked = GenerateConsoleCtrlEvent(CTRL_BREAK_EVENT, now.id);
      if (WaitForSingleObject(now.process, asked ? 2000 : 0) == WAIT_TIMEOUT) TerminateProcess(now.process, 1);
      WaitForSingleObject(now.process, 5000);
    }
    CloseHandle(now.process);
  }
  if (now.folder) empty_folder(now.folder), free(now.folder);
  now = (Running){0};
}

static void start_program(const char *folder, int number) {
  STARTUPINFOW info = {.cb = sizeof info};
  PROCESS_INFORMATION made;
  wchar_t text[20];
  swprintf(text, 20, L"%d", number);
  SetEnvironmentVariableW(L"ASAAN_DEV", state_path);
  SetEnvironmentVariableW(L"ASAAN_DEV_BUILD", text);
  SetEnvironmentVariableW(L"ASAAN_DEV_HTTPS", with_https ? L"1" : NULL);
  now.folder = keep(folder);
  const char *exe = text_format("%s/program.exe", folder);
  // Its own group, because Ctrl+C must reach us first.
  if (!CreateProcessW(wide(exe), wide(text_format("\"%s\"", exe)), NULL, NULL, TRUE, CREATE_NEW_PROCESS_GROUP, NULL, NULL, &info, &made)) {
    fputs("Error: The program could not start\n", stderr);
    return;
  }
  CloseHandle(made.hThread);
  now.process = made.hProcess;
  now.id = made.dwProcessId;
}

static void write_problem(const char *problem) {
  Buf b = {0};
  buf_json(&b, problem, strlen(problem));
  const char *path = narrow(state_path), *next = text_format("%s.new", path);
  FILE *f = open_file(next, "wb");
  if (!f || fputs(b.data, f) < 0 || fclose(f)) return;
  for (int i = 0; i < 40 && !MoveFileExW(wide(next), state_path, MOVEFILE_REPLACE_EXISTING); i++) Sleep(10); // a page is reading it
}

// gcc also gets Ctrl+C, and can end a moment before we know about it.
bool was_stopped(void) {
  for (int i = 0; i < 30 && !stopping; i++) Sleep(10);
  return stopping;
}

static BOOL WINAPI on_stop(DWORD event) {
  stopping = true;
  if (event != CTRL_C_EVENT && event != CTRL_BREAK_EVENT) Sleep(4000); // the window closes: Windows ends us when this returns
  return TRUE;
}

// ---------- One build ----------

static wchar_t *main_path;
static const char *compiler;

static bool is_website(const char *text) {
  for (const char *s = text; s; s = strchr(s, '\n')) {
    if (*s == '\n') s++;
    if (!strncmp(s, "page ", 5) || !strncmp(s, "api ", 4)) return true;
    if (!*s) break;
  }
  return false;
}

// Reads the file. An editor can hold it for a moment while it saves.
static const char *read_main(int *len) {
  const char *path = narrow(main_path);
  for (int i = 0; i < 20 && !file_exists(path); i++) Sleep(50);
  if (!file_exists(path)) return NULL;
  return read_main_file(path, len);
}

static void make_and_start(const Buf *code, int number) {
  const char *folder = new_temp_folder();
  build(compiler, code->data, folder, false);
  if (stopping) {
    empty_folder(wide(folder));
    return;
  }
  stop_program();
  start_program(folder, number);
}

static uint64_t seen; // the state of the files that the last build has read

HANDLE start_screens(const char *command, const char *path); // in main.c
static HANDLE screens; // the other `asaan dev`, for a file that also has screens

static void build_again(int number) {
  static const char waiting[] = "page \"/\" () allow public {\n  title(\"There is a mistake\")\n}\n";
  int len;
  Buf code = {0};
  const char *text = read_main(&len), *path = narrow(main_path);
  while (watched_count > 1) free(watched[--watched_count]);
  if (!text) {
    seen = state_of_files();
    fprintf(stderr, "The file %s is not there any more. Waiting for it.\n", path);
    return;
  }
  watch_own_packages();
  take_local_packages();
  read_from_disk = read_import;
  read_import = read_and_watch;
  bool ok = compile(path, text, len, MODE_PROGRAM, &code);
  seen = state_of_files(); // before gcc, so that a change while it works is not missed
  const bool second = program_side == SIDE_APP; // we only show the screens. The first `asaan dev` tells about mistakes
  if (ok && second && !last_program->is_phone) return;
  if (ok && !second && has_two_sides && !screens) screens = start_screens("dev", path);
  else if (ok && !second && !has_two_sides && screens) CloseHandle(screens), screens = NULL;
  if (ok) {
    write_problem("");
    make_and_start(&code, number);
    return;
  }
  if (second) return;
  fputs(error_text.data, stderr);
  if (error_count > 1) fprintf(stderr, "\n%d errors found\n", error_count);
  fputs(now.process ? "\nThe last good version keeps running. Waiting for a change.\n" : "\nWaiting for a change.\n", stderr);
  write_problem(error_text.data);
  // Nothing runs yet, so a very small website shows the mistake.
  if ((!now.process || WaitForSingleObject(now.process, 0) == WAIT_OBJECT_0) && is_website(text)) {
    code = (Buf){0};
    if (compile("waiting" LANG_EXT, waiting, (int)sizeof waiting - 1, MODE_PROGRAM, &code)) make_and_start(&code, number);
  }
}

int dev(const char *path, bool https) {
  int len, number = (int)(GetTickCount64() / 1000 % 1000000) * 1000; // other numbers than the last time
  read_main_file(path, &len); // stops when the name is wrong
  // When we end, for whatever reason, Windows also ends every program that we started.
  HANDLE job = CreateJobObjectW(NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) AssignProcessToJobObject(job, GetCurrentProcess());
  SetConsoleCtrlHandler(NULL, FALSE);
  SetConsoleCtrlHandler(on_stop, TRUE);
  is_dev = true;
  if (GetEnvironmentVariableW(L"ASAAN_ONLY_SCREENS", NULL, 0)) program_side = SIDE_APP;
  main_path = keep(path);
  with_https = https;
  top = keep(main_folder);
  public_here = !*main_folder;
  public_folder = keep(text_format("%spublic", main_folder));
  compiler = _strdup(plain_name(find_c_compiler()));
  own_temp_folder = keep(new_temp_folder());
  state_path = keep(text_format("%s/state", narrow(own_temp_folder)));
  if (program_side == SIDE_SERVER) SetEnvironmentVariableW(L"ASAAN_SERVER_FILE", wide(text_format("%s/server", narrow(own_temp_folder)))); // for the screens, see runtime/calls.h
  watch(path);
  bool ended = false;
  while (!stopping) {
    uint64_t files_now = state_of_files();
    if (files_now != seen) {
      if (seen && program_side == SIDE_SERVER) printf("\nA file changed. Building again.\n"), fflush(stdout);
      for (uint64_t again; !stopping && (Sleep(30), again = state_of_files()) != files_now;) files_now = again; // it is still being written
      if (stopping) break;
      build_again(++number);
      mem_free_all();
      ended = false;
    }
    DWORD code;
    if (!ended && now.process && WaitForSingleObject(now.process, 0) == WAIT_OBJECT_0 && !stopping) {
      ended = true;
      GetExitCodeProcess(now.process, &code);
      if (code) printf("\nThe program stopped with a mistake. Waiting for a change. Press Ctrl+C to stop.\n");
      else if (program_side == SIDE_APP) printf("\nThe phone is closed. It opens again after a change.\n");
      else printf("\nThe program is finished. Waiting for a change. Press Ctrl+C to stop.\n");
      fflush(stdout);
    }
    mem_free_all();
    for (int i = 0; i < 2 && !stopping; i++) Sleep(50);
  }
  stop_program();
  empty_folder(own_temp_folder);
  return 0;
}

#else
#include "dev_posix.h"
#endif
