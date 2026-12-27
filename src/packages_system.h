// What the packages need from the system: folders, and one download. Part of tools.c.
// Everything for Windows is here in one place, with the same functions for Linux below.

typedef struct { const char *name; bool is_folder, is_link; } Entry;
enum { IS_NOTHING, IS_FILE, IS_FOLDER, IS_LINK };

#ifdef _WIN32

// Other programs, such as OneDrive, mark their files too, but only these two marks lead to another place.
static bool is_link_mark(const WIN32_FIND_DATAW *f) {
  return (f->dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && (f->dwReserved0 == 0xA000000C || f->dwReserved0 == 0xA0000003);
}

static int kind_of(const char *path) {
  WIN32_FIND_DATAW found;
  DWORD attributes = GetFileAttributesW(wide(path));
  if (attributes == INVALID_FILE_ATTRIBUTES) return IS_NOTHING;
  if (attributes & FILE_ATTRIBUTE_REPARSE_POINT) {
    HANDLE h = FindFirstFileW(wide(path), &found);
    if (h == INVALID_HANDLE_VALUE) return IS_LINK;
    FindClose(h);
    if (is_link_mark(&found)) return IS_LINK;
  }
  return attributes & FILE_ATTRIBUTE_DIRECTORY ? IS_FOLDER : IS_FILE;
}

static bool list_folder(const char *path, Entry **list, int *count) {
  WIN32_FIND_DATAW found;
  int cap = *count = 0;
  *list = NULL;
  HANDLE h = FindFirstFileW(wide(text_format("%s/*", path)), &found);
  if (h == INVALID_HANDLE_VALUE) return false;
  do {
    if (!wcscmp(found.cFileName, L".") || !wcscmp(found.cFileName, L"..")) continue;
    LIST_ADD(*list, *count, cap, ((Entry){narrow(found.cFileName), found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY, is_link_mark(&found)}));
  } while (FindNextFileW(h, &found));
  FindClose(h);
  return true;
}

static bool move_place(const char *from, const char *to) { // virus scanners hold new files for a moment
  for (int i = 0; i < 40; i++) {
    if (MoveFileExW(wide(from), wide(to), 0)) return true;
    Sleep(50);
  }
  return false;
}

static const char *name_of_folder(void) { // of the current one
  wchar_t w[4096];
  DWORD n = GetCurrentDirectoryW(4096, w);
  if (!n || n >= 4096) return "";
  const char *path = narrow(w), *slash = strrchr(path, '\\');
  return slash ? slash + 1 : path;
}

static const char *test_server(void) {
  const wchar_t *w = _wgetenv(L"ASAAN_TEST_SERVER");
  return w ? narrow(w) : NULL;
}

// winhttp.dll is a part of Windows. It is opened here, because a small gcc does not have its header.
#define WINHTTP_CALLS(X) \
  X(void *, Open, (const wchar_t *, DWORD, const wchar_t *, const wchar_t *, DWORD)) \
  X(void *, Connect, (void *, const wchar_t *, WORD, DWORD)) \
  X(void *, OpenRequest, (void *, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t *, const wchar_t **, DWORD)) \
  X(BOOL, SetTimeouts, (void *, int, int, int, int)) \
  X(BOOL, SetOption, (void *, DWORD, void *, DWORD)) \
  X(BOOL, SendRequest, (void *, const wchar_t *, DWORD, void *, DWORD, DWORD, DWORD_PTR)) \
  X(BOOL, ReceiveResponse, (void *, void *)) \
  X(BOOL, QueryHeaders, (void *, DWORD, const wchar_t *, void *, DWORD *, DWORD *)) \
  X(BOOL, ReadData, (void *, void *, DWORD, DWORD *)) \
  X(BOOL, CloseHandle, (void *))
#define X(result, name, inputs) static result (WINAPI *http_##name) inputs;
WINHTTP_CALLS(X)
#undef X

static bool open_winhttp(void) {
  static HMODULE dll;
  if (dll) return true;
  HMODULE h = LoadLibraryExW(L"winhttp.dll", NULL, 0x800); // only the one of Windows
  if (!h) return false;
#define X(result, name, inputs) if (!(http_##name = (result (WINAPI *) inputs)(void *)GetProcAddress(h, "WinHttp" #name))) return false;
  WINHTTP_CALLS(X)
#undef X
  dll = h;
  return true;
}

static const char *download_part; // "Range: bytes=0-99" when only a part is wanted

// Reads https://host/path, at most `most` bytes. The answer must be freed. Gives a problem, or NULL.
static const char *download(const char *url, size_t most, unsigned char **data, size_t *len, int *status) {
  bool safe = !strncmp(url, "https://", 8);
  const char *host = url + (safe ? 8 : 7), *path = strchr(host, '/'), *name = text_copy(host, (size_t)(path - host)), *port = strchr(name, ':');
  const char *problem = NULL;
  *data = NULL, *len = 0, *status = 0;
  if (!open_winhttp()) return "winhttp.dll of Windows cannot be used";
  if (port) name = text_copy(name, (size_t)(port - name));
  uint64_t start = GetTickCount64();
  DWORD number = 0, size = sizeof number, off = 1 | 4; // no cookies, and never a password of Windows
  size_t room = 0;
  void *web = http_Open(L"asaan", safe ? 4 : 1, NULL, NULL, 0); // 4: with the proxy of Windows
  void *connection = web ? http_Connect(web, wide(name), (WORD)(port ? atoi(port + 1) : safe ? 443 : 80), 0) : NULL;
  void *request = connection ? http_OpenRequest(connection, L"GET", wide(path), NULL, NULL, NULL, safe ? 0x00800000 : 0) : NULL;
  if (request) http_SetTimeouts(request, 15000, 15000, 30000, 30000);
  // A server that answers with another https address is followed. From https to http is never followed.
  bool ok = request && http_SetOption(request, 63, &off, sizeof off) && http_SendRequest(request, download_part ? wide(download_part) : NULL, (DWORD)-1, NULL, 0, 0, 0) && http_ReceiveResponse(request, NULL) &&
            http_QueryHeaders(request, 19 | 0x20000000, NULL, &number, &size, NULL);
  *status = (int)number;
  DWORD promised = 0;
  size = sizeof promised;
  bool is_promised = ok && http_QueryHeaders(request, 5 | 0x20000000, NULL, &promised, &size, NULL);
  while (ok) {
    DWORD got = 0;
    if (room - *len < 65536) {
      room = room ? room * 2 : 1 << 18;
      unsigned char *more = realloc(*data, room);
      if (!more) { problem = "the computer is out of memory"; break; }
      *data = more;
    }
    if (!(ok = http_ReadData(request, *data + *len, 65536, &got))) break;
    if (!got) {
      if (is_promised && *len != promised) problem = "the connection stopped in the middle";
      break;
    }
    *len += got;
    if (*len > most) { problem = "it is too big"; break; }
    if (GetTickCount64() - start > 180000) { problem = "it takes too long"; break; }
  }
  DWORD code = GetLastError();
  if (!ok && !problem)
    problem = code == 12007 || code == 12029 || code == 12030 ? text_format("there is no connection to %s. Check your internet", name)
            : code == 12002 ? "the server does not answer" : code == 12175 ? "the connection is not safe, so it was stopped" : text_format("the connection failed (Windows code %lu)", code);
  if (request) http_CloseHandle(request);
  if (connection) http_CloseHandle(connection);
  if (web) http_CloseHandle(web);
  return problem;
}

#else
#include <dirent.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

static int kind_of(const char *path) {
  struct stat info;
  if (lstat(path, &info)) return IS_NOTHING;
  return S_ISDIR(info.st_mode) ? IS_FOLDER : S_ISREG(info.st_mode) ? IS_FILE : IS_LINK;
}

static bool list_folder(const char *path, Entry **list, int *count) {
  int cap = *count = 0;
  *list = NULL;
  DIR *d = opendir(path);
  if (!d) return false;
  for (struct dirent *e; (e = readdir(d));) {
    if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
    int kind = kind_of(text_format("%s/%s", path, e->d_name));
    LIST_ADD(*list, *count, cap, ((Entry){text_copy(e->d_name, strlen(e->d_name)), kind == IS_FOLDER, kind == IS_LINK}));
  }
  closedir(d);
  return true;
}

static bool move_place(const char *from, const char *to) { return !rename(from, to); }

static const char *name_of_folder(void) {
  char path[4096];
  if (!getcwd(path, sizeof path)) return "";
  const char *slash = strrchr(path, '/');
  return slash ? text_copy(slash + 1, strlen(slash + 1)) : "";
}

static const char *test_server(void) { return getenv("ASAAN_TEST_SERVER"); }

// Uses the program `curl`. It writes the answer, and then the three digits of the status.
static const char *download(const char *url, size_t most, unsigned char **data, size_t *len, int *status) {
  const char *const allowed = !strncmp(url, "https://", 8) ? "=https" : "=http";
  char *const args[] = {"curl", "-q", "-sL", "--proto", (char *)allowed, "--proto-redir", (char *)allowed, "--max-redirs", "5", "--connect-timeout", "15", "--max-time", "180",
                        "-A", "asaan", "-w", "%{http_code}", "--", (char *)url, NULL};
  const char *problem = NULL;
  int ends[2], result = 0;
  size_t room = 0;
  *data = NULL, *len = 0, *status = 0;
  if (pipe(ends)) return "the program curl could not start";
  pid_t child = fork();
  if (!child) {
    dup2(ends[1], 1);
    close(ends[0]), close(ends[1]);
    execvp("curl", args);
    _exit(127);
  }
  close(ends[1]);
  while (child > 0) {
    if (room - *len < 65536) {
      room = room ? room * 2 : 1 << 18;
      unsigned char *more = realloc(*data, room);
      if (!more) { problem = "the computer is out of memory"; break; }
      *data = more;
    }
    ssize_t got = read(ends[0], *data + *len, 65536);
    if (got <= 0) break;
    *len += (size_t)got;
    if (*len > most + 3) { problem = "it is too big"; break; }
  }
  close(ends[0]);
  if (problem) kill(child, SIGTERM);
  if (child < 0 || waitpid(child, &result, 0) < 0) return "the program curl could not start";
  if (problem) return problem;
  if (WIFEXITED(result) && WEXITSTATUS(result) == 127) return "the program `curl` is needed. Install it first";
  if (WIFEXITED(result) && WEXITSTATUS(result) == 18) return "the connection stopped in the middle";
  if (!WIFEXITED(result) || WEXITSTATUS(result) || *len < 3) return "the connection failed. Check your internet";
  *len -= 3;
  *status = atoi(text_copy((const char *)*data + *len, 3));
  return NULL;
}
#endif

// Removes a folder with everything in it. A link is removed itself, never what it leads to.
static bool remove_tree(const char *path) {
  int kind = kind_of(path), count;
  Entry *list;
  if (kind == IS_NOTHING) return true;
  if (kind == IS_FOLDER && list_folder(path, &list, &count))
    for (int i = 0; i < count; i++) {
      const char *one = text_format("%s/%s", path, list[i].name);
      if (list[i].is_folder && !list[i].is_link) remove_tree(one); else remove_file(one), list[i].is_folder ? remove_folder(one) : (void)0;
    }
  if (kind != IS_FOLDER) remove_file(path);
  if (kind != IS_FILE) remove_folder(path);
  return kind_of(path) == IS_NOTHING;
}
