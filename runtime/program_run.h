// program.run: starts another program without a shell, and reads what it writes.
#ifndef AN_PROGRAM_RUN_H
#define AN_PROGRAM_RUN_H
#include "std.h"
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_RUN_MOST (10 << 20)   // bytes that it can write
#define AN_RUN_LINE 32767        // letters in the whole command line, as Windows allows

typedef struct {
  const an_str *name;
  const an_list *words; // of text, or NULL
  const an_str *folder; // or NULL
  int64_t timeout_ms;
} an_run;

#ifdef _WIN32
#ifndef PROC_THREAD_ATTRIBUTE_HANDLE_LIST
#define PROC_THREAD_ATTRIBUTE_HANDLE_LIST 0x20002
#endif

typedef struct { HANDLE from; char *data; size_t len, room; bool ended; } an_run_pipe;

typedef struct {
  wchar_t *path, *line, *folder;
  HANDLE process, job, inside[3]; // inside: for the other program
  an_run_pipe out[2];             // what it writes, and its errors
  DWORD problem;
  bool started;
} an_run_work;

static void an_run_close(HANDLE *h) {
  if (*h && *h != INVALID_HANDLE_VALUE) CloseHandle(*h);
  *h = NULL;
}

// Closing the job ends the program, and all that it started.
static void an_run_free(void *data) {
  an_run_work *w = data;
  an_run_close(&w->job);
  an_run_close(&w->process);
  for (int i = 0; i < 3; i++) an_run_close(&w->inside[i]);
  for (int i = 0; i < 2; i++) an_run_close(&w->out[i].from), free(w->out[i].data);
  free(w->path);
  free(w->line);
  free(w->folder);
  free(w);
}

// On another thread, because looking for viruses can make this slow. Touches nothing but `w`.
static void an_run_start(void *data) {
  an_run_work *w = data;
  SECURITY_ATTRIBUTES open = {.nLength = sizeof open, .bInheritHandle = TRUE};
  _Alignas(16) char room[256];
  SIZE_T size = sizeof room;
  STARTUPINFOEXW start = {.StartupInfo = {.cb = sizeof start, .dwFlags = STARTF_USESTDHANDLES}, .lpAttributeList = (void *)room};
  PROCESS_INFORMATION made = {0};
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {.BasicLimitInformation = {.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE}};
  bool ok = (w->job = CreateJobObjectW(NULL, NULL)) && SetInformationJobObject(w->job, JobObjectExtendedLimitInformation, &limits, sizeof limits);
  w->inside[0] = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &open, OPEN_EXISTING, 0, NULL); // it cannot ask for anything
  ok = ok && w->inside[0] != INVALID_HANDLE_VALUE;
  for (int i = 0; i < 2 && ok; i++) ok = CreatePipe(&w->out[i].from, &w->inside[i + 1], &open, 1 << 16) && SetHandleInformation(w->out[i].from, HANDLE_FLAG_INHERIT, 0);
  // Only these three go to the program, and not the sockets and files of this one.
  bool listed = ok && InitializeProcThreadAttributeList(start.lpAttributeList, 1, 0, &size);
  ok = listed && UpdateProcThreadAttribute(start.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST, w->inside, sizeof w->inside, NULL, NULL);
  start.StartupInfo.hStdInput = w->inside[0];
  start.StartupInfo.hStdOutput = w->inside[1];
  start.StartupInfo.hStdError = w->inside[2];
  ok = ok && CreateProcessW(w->path, w->line, NULL, NULL, TRUE, CREATE_SUSPENDED | CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT | EXTENDED_STARTUPINFO_PRESENT, NULL, w->folder, &start.StartupInfo, &made);
  if (!ok) w->problem = GetLastError();
  if (listed) DeleteProcThreadAttributeList(start.lpAttributeList);
  for (int i = 0; i < 3; i++) an_run_close(&w->inside[i]);
  if (!ok) return;
  w->process = made.hProcess;
  if (!AssignProcessToJobObject(w->job, made.hProcess)) {
    w->problem = GetLastError();
    TerminateProcess(made.hProcess, 1);
  } else w->started = ResumeThread(made.hThread) != (DWORD)-1;
  CloseHandle(made.hThread);
}

static wchar_t *an_run_wide(const an_str *s) { // NULL when it is not correct
  if (s->len > AN_RUN_LINE || memchr(s->data, 0, (size_t)s->len)) return NULL;
  wchar_t *w = malloc(((size_t)s->len + 1) * sizeof *w);
  if (!w) an_no_memory();
  int n = s->len ? MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s->data, (int)s->len, w, (int)s->len) : 0;
  if (s->len && !n) return free(w), NULL;
  w[n] = 0;
  return w;
}

// Adds one word in quotes. Programs take the line apart again with the same rules, so it always stays one word.
static bool an_run_word(wchar_t *line, size_t *len, const wchar_t *word) {
  size_t n = *len, slashes = 0;
  if (n + 2 * wcslen(word) + 4 > AN_RUN_LINE) return false;
  if (n) line[n++] = ' ';
  line[n++] = '"';
  for (;; word++) {
    if (*word == '\\') { slashes++; continue; }
    for (size_t more = *word == '"' || !*word ? slashes * 2 : slashes; more; more--) line[n++] = '\\';
    slashes = 0;
    if (!*word) break;
    if (*word == '"') line[n++] = '\\';
    line[n++] = *word;
  }
  line[n++] = '"';
  line[n] = 0;
  *len = n;
  return true;
}

static bool an_run_is_file(const wchar_t *path) {
  DWORD a = GetFileAttributesW(path);
  return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}

// The full path of the program. A name without a folder is only looked for in PATH, never in the current folder.
static wchar_t *an_run_find(const wchar_t *name) {
  size_t len = wcslen(name);
  bool has_folder = wcspbrk(name, L"/\\") != NULL, has_ending = len > 4 && !_wcsicmp(name + len - 4, L".exe");
  wchar_t *path = malloc(AN_RUN_LINE * sizeof *path), *given = malloc((len + 5) * sizeof *given), *found = NULL;
  if (!path || !given) an_no_memory();
  memcpy(given, name, (len + 1) * sizeof *given);
  if (!has_ending) memcpy(given + len, L".exe", 5 * sizeof *given), len += 4;
  if (has_folder) {
    DWORD n = GetFullPathNameW(given, AN_RUN_LINE, path, NULL);
    if (n && n < AN_RUN_LINE && an_run_is_file(path)) found = path;
  } else {
    DWORD size = GetEnvironmentVariableW(L"PATH", NULL, 0);
    wchar_t *all = malloc((size + 1) * sizeof *all);
    if (!all) an_no_memory();
    if (!size || GetEnvironmentVariableW(L"PATH", all, size) >= size) all[0] = 0;
    for (wchar_t *p = all; *p && !found;) {
      size_t n = wcscspn(p, L";");
      wchar_t *folder = p;
      p += n + (p[n] == ';');
      if (n > 1 && folder[0] == '"' && folder[n - 1] == '"') folder++, n -= 2;
      bool full = n > 2 && ((folder[1] == ':' && (folder[2] == '\\' || folder[2] == '/')) || (folder[0] == '\\' && folder[1] == '\\'));
      if (!full || n + len + 2 > AN_RUN_LINE) continue;
      memcpy(path, folder, n * sizeof *path);
      path[n] = '\\';
      memcpy(path + n + 1, given, (len + 1) * sizeof *path);
      if (an_run_is_file(path)) found = path;
    }
    free(all);
  }
  free(given);
  if (!found) free(path);
  return found;
}

// Takes what is there now, without waiting. False when it is too much.
static bool an_run_read(an_run_pipe *p, bool *got) {
  DWORD there = 0, n = 0;
  while (!p->ended) {
    if (!PeekNamedPipe(p->from, NULL, 0, NULL, &there, NULL)) p->ended = true; // the other side closed it
    if (p->ended || !there) return true;
    if (p->len + there > AN_RUN_MOST) return false;
    if (p->len + there > p->room) {
      size_t room = p->room * 2 > p->len + there ? p->room * 2 : p->len + there + 4096;
      char *data = realloc(p->data, room);
      if (!data) an_no_memory();
      p->data = data;
      p->room = room;
    }
    if (!ReadFile(p->from, p->data + p->len, there, &n, NULL)) p->ended = true;
    else p->len += n, *got = true;
  }
  return true;
}

// Older programs write in the letters of the terminal, and not in UTF-8. The new lines of Windows become normal ones.
static an_str *an_run_text(const an_run_pipe *p) {
  const char *from = p->data ? p->data : "";
  char *made = NULL;
  size_t len = p->len;
  if (len && !an_utf8_ok(from, (int64_t)len)) {
    int n = MultiByteToWideChar(CP_OEMCP, 0, from, (int)len, NULL, 0);
    wchar_t *w = malloc(((size_t)n + 1) * sizeof *w);
    if (!w) an_no_memory();
    MultiByteToWideChar(CP_OEMCP, 0, from, (int)len, w, n);
    int size = WideCharToMultiByte(CP_UTF8, 0, w, n, NULL, 0, NULL, NULL);
    if (!(made = malloc((size_t)size + 1))) an_no_memory();
    WideCharToMultiByte(CP_UTF8, 0, w, n, made, size, NULL, NULL);
    free(w);
    from = made;
    len = (size_t)size;
  }
  size_t less = 0, k = 0;
  for (size_t i = 0; i + 1 < len; i++) less += from[i] == '\r' && from[i + 1] == '\n';
  an_str *text = an_new_text((int64_t)(len - less));
  for (size_t i = 0; i < len; i++) if (from[i] != '\r' || i + 1 == len || from[i + 1] != '\n') text->data[k++] = from[i];
  free(made);
  return text;
}

#else
extern char **environ;

typedef struct { int from; char *data; size_t len, room; bool ended; } an_run_pipe;

typedef struct {
  char *path, *folder, **line;
  pid_t process; // it is the first of its own group, so all that it starts can be ended with it
  an_run_pipe out[2];
  int problem;
} an_run_work;

static void an_run_free(void *data) {
  an_run_work *w = data;
  if (w->process > 0) kill(-w->process, SIGKILL), waitpid(w->process, NULL, 0);
  for (int i = 0; i < 2; i++) { if (w->out[i].from >= 0) close(w->out[i].from); free(w->out[i].data); }
  for (int i = 0; w->line && w->line[i]; i++) free(w->line[i]);
  free(w->line);
  free(w->path);
  free(w->folder);
  free(w);
}

static bool an_run_two(int ends[2]) { // a pipe that other programs do not get
  if (pipe(ends)) return ends[0] = ends[1] = -1, false;
  fcntl(ends[0], F_SETFD, FD_CLOEXEC), fcntl(ends[1], F_SETFD, FD_CLOEXEC);
  fcntl(ends[0], F_SETFL, fcntl(ends[0], F_GETFL) | O_NONBLOCK);
  return true;
}

static void an_run_start(an_run_work *w) {
  int out[2] = {-1, -1}, errors[2] = {-1, -1}, said[2] = {-1, -1}, nothing = open("/dev/null", O_RDONLY | O_CLOEXEC); // it cannot ask for anything
  bool ok = nothing >= 0 && an_run_two(out) && an_run_two(errors) && an_run_two(said);
  pid_t made = ok ? fork() : -1;
  if (!made) { // only calls that are allowed after a fork with threads
    setpgid(0, 0);
    signal(SIGPIPE, SIG_DFL);
    sigset_t none;
    sigemptyset(&none);
    sigprocmask(SIG_SETMASK, &none, NULL);
    if (dup2(nothing, 0) == 0 && dup2(out[1], 1) == 1 && dup2(errors[1], 2) == 2 && (!w->folder || !chdir(w->folder))) execve(w->path, w->line, environ);
    int why = errno;
    (void)!write(said[1], &why, sizeof why);
    _exit(127);
  }
  if (made < 0) w->problem = errno ? errno : EAGAIN;
  if (nothing >= 0) close(nothing);
  if (out[1] >= 0) close(out[1]);
  if (errors[1] >= 0) close(errors[1]);
  if (said[1] >= 0) close(said[1]);
  w->out[0].from = out[0], w->out[1].from = errors[0];
  if (made > 0) {
    setpgid(made, made); // both do it, because nobody knows which is first
    fcntl(said[0], F_SETFL, fcntl(said[0], F_GETFL) & ~O_NONBLOCK);
    int why = 0;
    if (read(said[0], &why, sizeof why) == sizeof why) w->problem = why, waitpid(made, NULL, 0); // it closes by itself when the program starts
    else w->process = made;
  }
  if (said[0] >= 0) close(said[0]);
}

static char *an_run_plain(const an_str *s) { // NULL when it is not correct
  if (s->len > AN_RUN_LINE || memchr(s->data, 0, (size_t)s->len)) return NULL;
  char *w = malloc((size_t)s->len + 1);
  if (!w) an_no_memory();
  memcpy(w, s->data, (size_t)s->len);
  w[s->len] = 0;
  return w;
}

static bool an_run_is_file(const char *path) {
  struct stat info;
  return !stat(path, &info) && S_ISREG(info.st_mode) && !access(path, X_OK);
}

static char *an_run_copy(const char *text) { // strdup and realpath give memory that is not from our own malloc
  size_t size = strlen(text) + 1;
  char *copy = malloc(size);
  if (!copy) an_no_memory();
  return memcpy(copy, text, size);
}

// The full path of the program. A name without a folder is only looked for in PATH, never in the current folder.
static char *an_run_find(const char *name) {
  char path[PATH_MAX > 4096 ? PATH_MAX : 4096];
  if (!*name) return NULL;
  if (strchr(name, '/')) return an_run_is_file(name) && realpath(name, path) ? an_run_copy(path) : NULL;
  const char *all = getenv("PATH");
  for (const char *p = all ? all : "/usr/local/bin:/usr/bin:/bin"; *p;) {
    size_t n = strcspn(p, ":");
    if (n && p[0] == '/' && n + strlen(name) + 2 < sizeof path) {
      snprintf(path, sizeof path, "%.*s/%s", (int)n, p, name);
      if (an_run_is_file(path)) return an_run_copy(path); // not its real path: some programs look at the name of their link
    }
    p += n + (p[n] == ':');
  }
  return NULL;
}

// Takes what is there now, without waiting. False when it is too much.
static bool an_run_read(an_run_pipe *p, bool *got) {
  char part[65536];
  while (!p->ended) {
    ssize_t n = read(p->from, part, sizeof part);
    if (n < 0 && errno == EINTR) continue;
    if (n < 0 && errno == EAGAIN) return true;
    if (n <= 0) { p->ended = true; return true; }
    if (p->len + (size_t)n > AN_RUN_MOST) return false;
    if (p->len + (size_t)n > p->room) {
      size_t room = p->room * 2 > p->len + (size_t)n ? p->room * 2 : p->len + (size_t)n + 4096;
      char *data = realloc(p->data, room);
      if (!data) an_no_memory();
      p->data = data;
      p->room = room;
    }
    memcpy(p->data + p->len, part, (size_t)n);
    p->len += (size_t)n, *got = true;
  }
  return true;
}

// What is not UTF-8 becomes a ?, because other programs can write anything.
static an_str *an_run_text(const an_run_pipe *p) {
  an_str *text = an_new_text((int64_t)p->len);
  if (p->len) memcpy(text->data, p->data, p->len);
  if (!an_utf8_ok(text->data, text->len))
    for (int64_t i = 0; i < text->len;) {
      int64_t n = 1;
      while (n < 4 && i + n < text->len && ((unsigned char)text->data[i + n] & 0xC0) == 0x80) n++;
      if (!an_utf8_ok(text->data + i, n)) memset(text->data + i, '?', (size_t)n);
      i += n;
    }
  return text;
}

#endif

static void an_run_failed(const an_run *a, const char *kind, int line, const char *message) {
  char text[700];
  int n = a->name->len > 200 ? 200 : (int)a->name->len;
  while (n && !an_utf8_ok(a->name->data, n)) n--;
  snprintf(text, sizeof text, message, n, a->name->data);
  an_fail_as(kind, an_from_c(text), line);
}

#ifdef _WIN32
static void an_program_run(const an_run *a, int64_t *code, an_str **result, an_str **errors, int line) {
  if (a->timeout_ms < 1 || a->timeout_ms > 86400000) an_stop(line, "timeoutMs must be from 1 to 86400000 (one day)");
  an_run_work *w = calloc(1, sizeof *w);
  an_end *end = w ? an_on_end(an_run_free, w) : NULL;
  if (!end) an_no_memory();
  const char *problem = NULL, *kind = "server";
  wchar_t *name = an_run_wide(a->name);
  if (!name || !(w->path = an_run_find(name))) problem = "The program `%.*s` was not found. Is it installed, and is its folder in PATH?";
  size_t len = 0;
  if (!problem) {
    if (!(w->line = malloc((AN_RUN_LINE + 1) * sizeof *w->line))) an_no_memory();
    bool ok = an_run_word(w->line, &len, name);
    for (int64_t i = 0; ok && a->words && i < a->words->len; i++) {
      wchar_t *word = an_run_wide(((an_str **)a->words->data)[i]);
      ok = word && an_run_word(w->line, &len, word);
      free(word);
    }
    if (!ok) problem = "The words for `%.*s` are too long, or have an empty letter in them", kind = "badInput";
  }
  free(name);
  if (!problem && a->folder) {
    an_std_error e;
    wchar_t *folder = an_path_ok(a->folder, &e) ? an_file_name(a->folder, an_visiting, &e) : NULL;
    DWORD room = folder ? GetFullPathNameW(folder, 0, NULL, NULL) : 0;
    if (room && !(w->folder = malloc(room * sizeof *w->folder))) an_no_memory();
    if (room) GetFullPathNameW(folder, room, w->folder, NULL);
    free(folder);
    DWORD is = room ? GetFileAttributesW(w->folder) : INVALID_FILE_ATTRIBUTES;
    if (is == INVALID_FILE_ATTRIBUTES || !(is & FILE_ATTRIBUTE_DIRECTORY)) problem = "The folder for `%.*s` was not found, or cannot be used", kind = "badInput";
  }
  int64_t until = an_net_ms() + a->timeout_ms;
  if (!problem) {
    an_off_thread(an_run_start, w);
    if (!w->started) problem = w->problem == ERROR_ELEVATION_REQUIRED ? "The program `%.*s` needs the rights of an administrator" : w->problem == ERROR_ACCESS_DENIED ? "Windows does not allow the program `%.*s` to start" : "The program `%.*s` could not start";
  }
  for (int wait = 1; !problem;) {
    bool ended = WaitForSingleObject(w->process, 0) == WAIT_OBJECT_0, got = false; // first this, so that its last words are read too
    if (!an_run_read(&w->out[0], &got) || !an_run_read(&w->out[1], &got)) problem = "The program `%.*s` wrote more than 10 MB, so it was stopped";
    else if (ended) break;
    else if (an_net_ms() >= until) problem = "The program `%.*s` took too long, so it was stopped. For more time, use `timeoutMs`";
    else an_sleep(wait = got ? 1 : wait < 20 ? wait * 2 : 20);
  }
  DWORD number = 0;
  if (problem) an_run_failed(a, kind, line, problem);
  else {
    GetExitCodeProcess(w->process, &number);
    *code = (int32_t)number;
    *result = an_run_text(&w->out[0]);
    *errors = an_run_text(&w->out[1]);
  }
  an_end_done(end, true);
}
#else
static void an_program_run(const an_run *a, int64_t *code, an_str **result, an_str **errors, int line) {
  if (a->timeout_ms < 1 || a->timeout_ms > 86400000) an_stop(line, "timeoutMs must be from 1 to 86400000 (one day)");
  an_run_work *w = calloc(1, sizeof *w);
  an_end *end = w ? an_on_end(an_run_free, w) : NULL;
  if (!end) an_no_memory();
  w->out[0].from = w->out[1].from = -1;
  const char *problem = NULL, *kind = "server";
  char *name = an_run_plain(a->name);
  if (!name || !(w->path = an_run_find(name))) problem = "The program `%.*s` was not found. Is it installed, and is its folder in PATH?";
  int64_t count = a->words ? a->words->len : 0, len = 0;
  if (!problem) {
    if (!(w->line = calloc((size_t)count + 2, sizeof *w->line))) an_no_memory();
    w->line[0] = name, name = NULL;
    bool ok = true;
    for (int64_t i = 0; ok && i < count; i++) {
      w->line[i + 1] = an_run_plain(((an_str **)a->words->data)[i]);
      ok = w->line[i + 1] && (len += (int64_t)strlen(w->line[i + 1]) + 1) < 1 << 20;
    }
    if (!ok) problem = "The words for `%.*s` are too long, or have an empty letter in them", kind = "badInput";
  }
  free(name);
  if (!problem && a->folder) {
    an_std_error e;
    struct stat info;
    w->folder = an_path_ok(a->folder, &e) ? an_file_name(a->folder, an_visiting, &e) : NULL;
    if (!w->folder || stat(w->folder, &info) || !S_ISDIR(info.st_mode)) problem = "The folder for `%.*s` was not found, or cannot be used", kind = "badInput";
  }
  int64_t until = an_net_ms() + a->timeout_ms;
  if (!problem) {
    fflush(NULL);
    an_run_start(w);
    if (!w->process) problem = w->problem == EACCES || w->problem == EPERM ? "This computer does not allow the program `%.*s` to start" : "The program `%.*s` could not start";
  }
  int state = 0;
  for (int wait = 1; !problem;) {
    bool got = false, ended = waitpid(w->process, &state, WNOHANG) == w->process; // first this, so that its last words are read too
    if (ended) kill(-w->process, SIGKILL), w->process = 0; // also what it left running
    if (!an_run_read(&w->out[0], &got) || !an_run_read(&w->out[1], &got)) problem = "The program `%.*s` wrote more than 10 MB, so it was stopped";
    else if (ended) break;
    else if (an_net_ms() >= until) problem = "The program `%.*s` took too long, so it was stopped. For more time, use `timeoutMs`";
    else an_sleep(wait = got ? 1 : wait < 20 ? wait * 2 : 20);
  }
  if (problem) an_run_failed(a, kind, line, problem);
  else {
    *code = WIFEXITED(state) ? WEXITSTATUS(state) : 128 + WTERMSIG(state);
    *result = an_run_text(&w->out[0]);
    *errors = an_run_text(&w->out[1]);
  }
  an_end_done(end, true);
}
#endif
#pragma GCC diagnostic pop
#endif
