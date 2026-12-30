// Part of learn_server.c: runs what people write on the page "Try it" of `asaan learn`.
//
// It is the code of the person at this computer, and it can do what every program of that person can do. So only that
// person may use it: it listens on 127.0.0.1, and every request needs a key that is new at each start. The website gets
// the key from us, and gives it to no page: only the browser that `asaan learn` opened has it, as a cookie.
// NEVER put this on the internet. It is not a closed box.
#include "json_read.h"

// The port is fixed, because a website may only call its own computer at an address that is written in its code: see website/pages/try.an.
enum { RUN_PORT = 27225, RUN_REQUEST = 200000, RUN_OUTPUT = 20000, RUN_ROOM = 200000, RUN_SECONDS = 10, RUN_FIRST_SECONDS = 40 }; // the first program after an update takes longer to make

static Socket runner = NO_SOCKET;
static char run_key[33];
static bool has_run;
#ifndef _WIN32
static volatile pid_t run_child; // what runs now
#endif

static bool random_key(char *key) {
  unsigned char b[16];
#ifdef _WIN32
  for (int i = 0; i < 16; i += 4) {
    unsigned n;
    if (rand_s(&n)) return false;
    memcpy(b + i, &n, 4);
  }
#else
  FILE *f = fopen("/dev/urandom", "rb");
  bool ok = f && fread(b, 1, sizeof b, f) == sizeof b;
  if (f) fclose(f);
  if (!ok) return false;
#endif
  for (int i = 0; i < 16; i++) snprintf(key + 2 * i, 3, "%02x", b[i]);
  return true;
}

// False when it cannot, for example when the port is taken. Then the website shows no "Try it".
static bool start_runner(void) {
  if (!random_key(run_key) || (runner = listen_at(RUN_PORT)) == NO_SOCKET) return false;
#ifdef _WIN32
  SetHandleInformation((HANDLE)runner, HANDLE_FLAG_INHERIT, 0); // only this program has it
#else
  fcntl(runner, F_SETFD, FD_CLOEXEC);
  signal(SIGPIPE, SIG_IGN); // when nobody waits for the answer any more
#endif
  return true;
}

static void set_env(const char *name, const char *value) { // NULL takes it away
#ifdef _WIN32
  SetEnvironmentVariableW(wide(name), value ? wide(value) : NULL);
#else
  if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}

// ---------- One program ----------

typedef struct { char text[RUN_ROOM + 1]; int len, code, most; const char *stopped; } Ran;

static bool take(Ran *r, const char *data, int n) { // false: it wrote too much
  int room = r->most - r->len;
  memcpy(r->text + r->len, data, (size_t)(n < room ? n : room));
  r->len += n < room ? n : room;
  if (n > room) r->stopped = "It was stopped, because it wrote too much.";
  return n <= room;
}

// `words` ends with NULL. No word has a " or ends with \, so they need no signs on Windows.
#ifdef _WIN32
static void run_program(const char *folder, const char *const *words, int seconds, Ran *r) {
  Buf line = {0};
  buf_text(&line, LANG);
  for (; *words; words++) buf_format(&line, " \"%s\"", *words);
  wchar_t own[4096];
  SECURITY_ATTRIBUTES shared = {sizeof shared, NULL, TRUE};
  HANDLE from, to, none = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &shared, OPEN_EXISTING, 0, NULL), job = CreateJobObjectW(NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  r->code = 1;
  DWORD n = GetModuleFileNameW(NULL, own, 4096);
  if (!n || n >= 4096 || !job || !SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits) || !CreatePipe(&from, &to, &shared, 0)) { r->stopped = "It could not start."; return; }
  SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0);
  STARTUPINFOW info = {.cb = sizeof info, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = none, .hStdOutput = to, .hStdError = to};
  PROCESS_INFORMATION made;
  bool ok = CreateProcessW(own, wide(line.data), NULL, NULL, TRUE, CREATE_NO_WINDOW | CREATE_SUSPENDED, NULL, wide(folder), &info, &made);
  CloseHandle(to), CloseHandle(none);
  if (!ok) r->stopped = "It could not start.";
  else if (!AssignProcessToJobObject(job, made.hProcess)) TerminateProcess(made.hProcess, 1), r->stopped = "It could not start."; // then we could not stop what it starts
  else ResumeThread(made.hThread);
  ULONGLONG end = GetTickCount64() + (ULONGLONG)seconds * 1000;
  while (ok && !r->stopped) {
    char part[4096];
    DWORD waiting = 0, got = 0;
    bool open = PeekNamedPipe(from, NULL, 0, NULL, &waiting, NULL);
    if (open && waiting) {
      if (ReadFile(from, part, sizeof part, &got, NULL) && !take(r, part, (int)got)) break;
      continue;
    }
    if (WaitForSingleObject(made.hProcess, open ? 10 : 1000) == WAIT_OBJECT_0) {
      while (!r->stopped && PeekNamedPipe(from, NULL, 0, NULL, &waiting, NULL) && waiting && ReadFile(from, part, sizeof part, &got, NULL)) take(r, part, (int)got);
      break;
    }
    if (GetTickCount64() > end) r->stopped = text_format("It was stopped after %d seconds. Does a loop never end?", seconds);
  }
  DWORD code = 1;
  if (ok && !r->stopped) GetExitCodeProcess(made.hProcess, &code);
  TerminateJobObject(job, 1); // also what it started
  if (ok) WaitForSingleObject(made.hProcess, 3000), CloseHandle(made.hThread), CloseHandle(made.hProcess);
  CloseHandle(job), CloseHandle(from);
  r->code = (int)code;
}

static void remove_all(const wchar_t *folder) {
  WIN32_FIND_DATAW one;
  HANDLE h = FindFirstFileW(wide(text_format("%s\\*", narrow(folder))), &one);
  for (bool more = h != INVALID_HANDLE_VALUE; more; more = FindNextFileW(h, &one)) {
    if (!wcscmp(one.cFileName, L".") || !wcscmp(one.cFileName, L"..")) continue;
    const wchar_t *path = wide(text_format("%s\\%s", narrow(folder), narrow(one.cFileName)));
    bool link = one.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT; // what it leads to is not ours
    if (!(one.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) DeleteFileW(path);
    else if (link) RemoveDirectoryW(path);
    else remove_all(path);
  }
  if (h != INVALID_HANDLE_VALUE) FindClose(h);
  for (int i = 0; i < 20 && !RemoveDirectoryW(folder) && GetLastError() != ERROR_FILE_NOT_FOUND; i++) Sleep(50); // the program has only just ended
}
static void remove_run(const char *folder) { remove_all(wide(folder)); }
#else
static void run_program(const char *folder, const char *const *words, int seconds, Ran *r) {
  int ends[2], count = 1;
  const char *own = text_format("%s/" LANG, own_folder()), *all[12] = {own};
  for (; *words && count < 11; words++) all[count++] = *words;
  r->code = 1;
  if (pipe(ends)) { r->stopped = "It could not start."; return; }
  fflush(stdout);
  pid_t child = fork();
  if (!child) {
    setpgid(0, 0); // so that we can stop it with all that it starts
    int none = open("/dev/null", O_RDONLY);
    if (none >= 0) dup2(none, 0);
    dup2(ends[1], 1), dup2(ends[1], 2);
    for (int i = 3; i < 256; i++) close(i);
    signal(SIGINT, SIG_DFL), signal(SIGTERM, SIG_DFL), signal(SIGHUP, SIG_DFL), signal(SIGPIPE, SIG_DFL);
    if (chdir(folder)) _exit(1);
    execv(own, (char *const *)all);
    _exit(1);
  }
  close(ends[1]);
  if (child < 0) { close(ends[0]); r->stopped = "It could not start."; return; }
  setpgid(child, child);
  run_child = child;
  time_t end = time(NULL) + seconds;
  int status = 1 << 8;
  bool ended = false;
  while (!r->stopped) {
    char part[4096];
    fd_set set;
    FD_ZERO(&set);
    FD_SET(ends[0], &set);
    struct timeval wait = {0, 50000};
    if (select(ends[0] + 1, &set, NULL, NULL, &wait) > 0) {
      int n = (int)read(ends[0], part, sizeof part);
      if (n > 0) { take(r, part, n); continue; }
      if (!ended && waitpid(child, &status, 0) == child) ended = true;
      break;
    }
    if (ended) break;
    if (waitpid(child, &status, WNOHANG) == child) ended = true; // one more look at what it wrote
    else if (time(NULL) > end) r->stopped = text_format("It was stopped after %d seconds. Does a loop never end?", seconds);
  }
  kill(-child, SIGKILL);
  if (!ended) waitpid(child, &status, 0);
  run_child = 0;
  close(ends[0]);
  r->code = WIFEXITED(status) ? WEXITSTATUS(status) : 1;
}

static void remove_run(const char *folder) {
  pid_t child = fork();
  if (!child) { execl("/bin/rm", "rm", "-rf", "--", folder, (char *)NULL); _exit(1); }
  if (child > 0) waitpid(child, NULL, 0);
}
#endif

// For `asaan mcp`: one of our own commands.
int run_self(const char *folder, const char *const *words, int seconds, const char **text, int *len, const char **stopped) {
  static Ran r;
  r.len = r.code = 0, r.stopped = NULL, r.most = RUN_ROOM;
  run_program(folder, words, seconds, &r);
  *text = r.text, *len = r.len, *stopped = r.stopped;
  return r.stopped ? 1 : r.code;
}

// ---------- One request ----------

// The program can write any bytes, also half a letter where we cut it.
static void put_text(Buf *b, const char *s, size_t len) {
  for (size_t i = 0; i < len;) {
    unsigned char c = (unsigned char)s[i];
    size_t n = c < 0x80 ? 1 : c >= 0xC2 && c < 0xE0 ? 2 : c >= 0xE0 && c < 0xF0 ? 3 : c >= 0xF0 && c < 0xF5 ? 4 : 0;
    bool good = n && i + n <= len;
    for (size_t k = 1; good && k < n; k++) good = ((unsigned char)s[i + k] & 0xC0) == 0x80;
    if (good && n == 3) good = !(c == 0xE0 && (unsigned char)s[i + 1] < 0xA0) && !(c == 0xED && (unsigned char)s[i + 1] > 0x9F);
    if (good && n == 4) good = !(c == 0xF0 && (unsigned char)s[i + 1] < 0x90) && !(c == 0xF4 && (unsigned char)s[i + 1] > 0x8F);
    if (!good) { buf_text(b, "?"); i++; continue; }
    if (c == '\r') { i++; continue; }
    if (c == '"' || c == '\\') buf_format(b, "\\%c", c);
    else if (c < 0x20) buf_format(b, "\\u%04x", c);
    else buf_add(b, s + i, n);
    i += n;
  }
}

static void answer(Socket s, int status, const char *text, size_t len, const char *more, bool good) {
  Buf b = {0}, all = {0};
  buf_text(&b, "{\"text\":\"");
  put_text(&b, text, len);
  if (more) put_text(&b, len ? "\n" : "", len ? 1 : 0), put_text(&b, more, strlen(more));
  buf_format(&b, "\",\"good\":%s}", good ? "true" : "false");
  buf_format(&all, "HTTP/1.1 %d %s\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n", status, status == 200 ? "OK" : "No", (int)b.len);
  buf_add(&all, b.data, b.len);
  send_all(s, all.data, all.len);
}

static const char *header(const char *head, const char *end, const char *name) { // where its value starts, or NULL
  size_t n = strlen(name);
  for (const char *line = head; (line = strstr(line, "\r\n")) && line < end;) {
    line += 2;
    size_t i = 0;
    while (i < n && (line[i] | 32) == name[i]) i++; // the names have only letters and -
    if (i < n || line[i] != ':') continue;
    for (line += n + 1; *line == ' ';) line++;
    return line;
  }
  return NULL;
}

static bool same_key(const char *given) {
  if (!given || strspn(given, "0123456789abcdef") != 32 || given[32] != '\r') return false;
  int other = 0; // looks at every letter, so the time says nothing
  for (int i = 0; i < 32; i++) other |= given[i] ^ run_key[i];
  return !other;
}

static void run_request(Socket s) {
  static char data[RUN_REQUEST + 1];
  int len = 0, want = -1;
  const char *body = NULL;
  set_patience(s, 5);
  while (len < RUN_REQUEST) {
    int n = (int)recv(s, data + len, RUN_REQUEST - len, 0);
    if (n <= 0) return;
    len += n, data[len] = 0;
    if (!body) {
      char *end = strstr(data, "\r\n\r\n");
      if (!end) { if (len > 16000) return; continue; }
      const char *size = header(data, end, "content-length");
      if (strncmp(data, "POST / ", 7) || !same_key(header(data, end, "x-key"))) { answer(s, 403, "No", 2, NULL, false); return; }
      body = end + 4, want = size ? atoi(size) : -1;
      if (want < 0 || want > RUN_REQUEST - (int)(body - data)) { answer(s, 413, "The code is too long.", 21, NULL, false); return; }
    }
    if (len - (int)(body - data) >= want) break;
  }
  const Json *j = body ? json_read(body, (size_t)want) : NULL, *code = json_get_text(j, "code"), *work = json_get_text(j, "work");
  if (!code || !work) { answer(s, 400, "This did not work.", 18, NULL, false); return; }
  bool format = !strcmp(work->text, "format");
  const char *folder = new_temp_folder(), *file = text_format("%s/main" LANG_EXT, folder);
  FILE *f = open_file(file, "wb");
  bool written = f && fwrite(code->text, 1, code->len, f) == code->len;
  if (f) written = !fclose(f) && written;
  static Ran r;
  r.len = r.code = 0, r.stopped = NULL, r.most = RUN_OUTPUT;
  if (!written) r.stopped = "The code could not be saved.", r.code = 1;
  else run_program(folder, (const char *const[]){format ? "format" : "run", "main" LANG_EXT, NULL}, has_run ? RUN_SECONDS : RUN_FIRST_SECONDS, &r);
  has_run |= !format && !r.code;
  bool good = !r.code && !r.stopped;
  if (good && format) {
    int size;
    const char *text = read_main_file(file, &size);
    answer(s, 200, text, (size_t)size, NULL, true);
  } else answer(s, 200, r.text, (size_t)r.len, r.stopped, good);
  remove_run(folder);
}

// Looks once if there is work, and waits a moment for it.
static void run_what_comes(void) {
  fd_set set;
  FD_ZERO(&set);
  FD_SET(runner, &set);
  struct timeval wait = {0, 300000};
  if (select((int)runner + 1, &set, NULL, NULL, &wait) <= 0) return;
  Socket s = accept(runner, NULL, NULL);
  if (s == NO_SOCKET) return;
#ifdef _WIN32
  SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0); // not for the program that runs
#endif
  run_request(s);
  close_socket(s);
}
