// app.cores(): a website on all cores. A part of web.h, which includes it before server.h.
//
// One copy of the program runs for each core. The first copy starts the others, and starts one again that ends by
// mistake. All of them take visitors from the same port. They have some memory together: the secret key, the counts
// for `limit` and for signing in, the mistakes of forms, and a ring with messages for all copies.
#ifndef AN_CORES_H
#define AN_CORES_H

#define AN_CORES_MOST 64
#define AN_CORES_RING (4 << 20)  // bytes of messages that not every copy has read yet
#define AN_CORES_NOTES 256
#define AN_REMAKES 256 // numbers for remake("/prices"). Two addresses can share one
#define AN_CORES_NOTE 16000
#define AN_CORES_LOOK 500        // milliseconds. How often a copy looks if the others still run

typedef struct { uint64_t who; int count; int64_t until; } an_web_count;
#define AN_WEB_COUNTS 16384

typedef struct { char id[33]; int64_t until; int len; char data[AN_CORES_NOTE]; } an_cores_note;
typedef struct { int64_t len; int from, kind, first; } an_cores_head; // before each message. first: bytes of its first part

// See numbers.h
#define AN_NUMBERS_PAGES 1000 // the last one: everything else
#define AN_NUMBERS_STEPS 11
typedef struct { int64_t kinds[5], ms, steps[AN_NUMBERS_STEPS + 1]; } an_numbers_page; // kinds: 1xx to 5xx
typedef struct { int64_t second, visits; } an_numbers_second;
typedef struct { an_numbers_page pages[AN_NUMBERS_PAGES]; an_numbers_second seconds[60]; int64_t memory[AN_CORES_MOST]; } an_numbers;

typedef struct {
  volatile LONG stopping;
  int count, port;
  unsigned char key[32];
  int64_t visits, began, server; // server: see servers.h
  int bells[AN_CORES_MOST];  // the port where each copy hears that there is a message
  int64_t open[AN_CORES_MOST];
  uint64_t written;          // bytes that were ever put into the ring
#ifdef _WIN32
  WSAPROTOCOL_INFOW door[AN_CORES_MOST];
#endif
  an_web_count counts[AN_WEB_COUNTS];
  _Alignas(16) char logins[(1 << 20) + 64]; // see an_limiter in auth.h
  an_cores_note notes[AN_CORES_NOTES];
  int64_t data[AN_DATA_TABLES + 1]; // see an_data_place
  int64_t remade[AN_REMAKES];       // see static_page.h
  an_numbers numbers;
  char ring[AN_CORES_RING];
} an_cores_memory;

static an_cores_memory *an_cores; // NULL: this website runs on one core
static int an_core;               // the number of this copy. The first is 0
static an_http_server *an_web_server;
static void (*an_cores_cache)(an_view name); // set by cache.h. An empty name: all of it
static struct {
  an_net bell;
  uint64_t read;
#ifdef _WIN32
  HANDLE memory, lock, first, copies[AN_CORES_MOST];
  HANDLE together; // when the first copy ends in any way, Windows ends the others
#else
  int memory;
  pid_t first, copies[AN_CORES_MOST];
#endif
  int64_t started[AN_CORES_MOST];
  int quick[AN_CORES_MOST]; // how often it ended soon after its start
} an_cores_own;

// ---------- What the system must do ----------

#ifdef _WIN32
// A copy that ends while it holds the lock gives it back.
static void an_cores_lock(void) { WaitForSingleObject(an_cores_own.lock, INFINITE); }
static void an_cores_unlock(void) { ReleaseMutex(an_cores_own.lock); }
static void an_cores_alone(bool on) { if (on) an_cores_lock(); else an_cores_unlock(); }
static int an_cores_here(void) { DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); return n ? (int)n : 1; }

static bool an_cores_make(void) {
  SECURITY_ATTRIBUTES open = {.nLength = sizeof open, .bInheritHandle = TRUE};
  an_cores_own.memory = CreateFileMappingW(INVALID_HANDLE_VALUE, &open, PAGE_READWRITE, 0, sizeof *an_cores, NULL);
  an_cores_own.lock = CreateMutexW(&open, FALSE, NULL);
  an_cores_own.together = CreateJobObjectW(NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION rules = {.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK}; // not the programs that a copy starts
  if (an_cores_own.together) SetInformationJobObject(an_cores_own.together, JobObjectExtendedLimitInformation, &rules, sizeof rules);
  if (!DuplicateHandle(GetCurrentProcess(), GetCurrentProcess(), GetCurrentProcess(), &an_cores_own.first, SYNCHRONIZE, TRUE, 0)) return false;
  return an_cores_own.memory && an_cores_own.lock && (an_cores = MapViewOfFile(an_cores_own.memory, FILE_MAP_ALL_ACCESS, 0, 0, 0));
}

static bool an_cores_join(const char *how) {
  long long memory, lock, first;
  if (sscanf(how, "%d,%lld,%lld,%lld", &an_core, &memory, &lock, &first) != 4) return false;
  an_cores_own.memory = (HANDLE)(intptr_t)memory, an_cores_own.lock = (HANDLE)(intptr_t)lock, an_cores_own.first = (HANDLE)(intptr_t)first;
  SetHandleInformation(an_cores_own.memory, HANDLE_FLAG_INHERIT, 0); // not for programs that this copy starts
  SetHandleInformation(an_cores_own.lock, HANDLE_FLAG_INHERIT, 0);
  SetHandleInformation(an_cores_own.first, HANDLE_FLAG_INHERIT, 0);
  return (an_cores = MapViewOfFile(an_cores_own.memory, FILE_MAP_ALL_ACCESS, 0, 0, 0)) != NULL;
}

static bool an_cores_first_runs(void) { return WaitForSingleObject(an_cores_own.first, 0) == WAIT_TIMEOUT; }
static bool an_cores_runs(int k) { return an_cores_own.copies[k] && WaitForSingleObject(an_cores_own.copies[k], 0) == WAIT_TIMEOUT; }
static void an_cores_end_copy(int k) {
  if (!an_cores_own.copies[k]) return;
  if (an_cores_runs(k)) TerminateProcess(an_cores_own.copies[k], 1);
  CloseHandle(an_cores_own.copies[k]);
  an_cores_own.copies[k] = NULL;
}

static bool an_cores_start_copy(int k, an_net door) {
  static wchar_t path[32768]; // too big for the stack of a task
  wchar_t how[120];
  const wchar_t *mine = GetCommandLineW();
  wchar_t *line = malloc((wcslen(mine) + 1) * sizeof *line); // CreateProcessW can write into it
  if (line) wcscpy(line, mine);
  STARTUPINFOW start = {.cb = sizeof start};
  PROCESS_INFORMATION made = {0};
  DWORD len = GetModuleFileNameW(NULL, path, 32768);
  _snwprintf(how, 120, L"%d,%lld,%lld,%lld", k, (long long)(intptr_t)an_cores_own.memory, (long long)(intptr_t)an_cores_own.lock, (long long)(intptr_t)an_cores_own.first);
  bool ok = line && len && len < 32768 && SetEnvironmentVariableW(L"ASAAN_CORE", how);
  // It gets the same window, so Ctrl+C reaches it too. Without a window it must not open one.
  ok = ok && CreateProcessW(path, line, NULL, NULL, TRUE, CREATE_SUSPENDED | (GetConsoleCP() ? 0 : CREATE_NO_WINDOW), NULL, NULL, &start, &made);
  SetEnvironmentVariableW(L"ASAAN_CORE", NULL);
  free(line);
  if (!ok) return false;
  if (an_cores_own.together) AssignProcessToJobObject(an_cores_own.together, made.hProcess); // without it, a copy sees by itself that the first is gone
  ok = !WSADuplicateSocketW(door, made.dwProcessId, &an_cores->door[k]) && ResumeThread(made.hThread) != (DWORD)-1;
  if (!ok) TerminateProcess(made.hProcess, 1);
  CloseHandle(made.hThread);
  if (!ok) CloseHandle(made.hProcess);
  else an_cores_own.copies[k] = made.hProcess;
  return ok;
}

static an_net an_cores_door(void) {
  an_net s = an_net_start() ? WSASocketW(FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, FROM_PROTOCOL_INFO, &an_cores->door[an_core], 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT) : AN_NO_NET;
  u_long on = 1;
  if (s != AN_NO_NET) ioctlsocket(s, FIONBIO, &on); // each copy must say so itself, or it waits for ever when another one was faster
  return s;
}
#else
static int an_cores_given = -1; // the door that this copy got from the first

static void an_cores_flock(short type) {
  struct flock how = {.l_type = type, .l_whence = SEEK_SET, .l_len = 1};
  while (fcntl(an_cores_own.memory, F_SETLKW, &how) < 0 && errno == EINTR) {}
}
static void an_cores_lock(void) { an_cores_flock(F_WRLCK); } // the system gives it back when a copy ends
static void an_cores_unlock(void) { an_cores_flock(F_UNLCK); }
static int an_cores_here(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1; }

static bool an_cores_map(void) {
  void *p = mmap(NULL, sizeof *an_cores, PROT_READ | PROT_WRITE, MAP_SHARED, an_cores_own.memory, 0);
  an_cores = p == MAP_FAILED ? NULL : p;
  return an_cores;
}

static bool an_cores_make(void) {
  char name[] = "/tmp/asaan-XXXXXX";
  an_cores_own.memory = mkstemp(name); // only this user can open it
  if (an_cores_own.memory < 0) return false;
  unlink(name); // no other program finds it
  fcntl(an_cores_own.memory, F_SETFD, FD_CLOEXEC);
  an_cores_own.first = getpid();
  return !ftruncate(an_cores_own.memory, sizeof *an_cores) && an_cores_map();
}

static bool an_cores_join(const char *how) {
  int first;
  if (sscanf(how, "%d,%d,%d,%d", &an_core, &an_cores_own.memory, &an_cores_given, &first) != 4) return false;
  an_cores_own.first = first;
  fcntl(an_cores_own.memory, F_SETFD, FD_CLOEXEC);
  fcntl(an_cores_given, F_SETFD, FD_CLOEXEC);
  return an_cores_map();
}

static bool an_cores_first_runs(void) { return getppid() == an_cores_own.first; }
static bool an_cores_runs(int k) {
  if (an_cores_own.copies[k] <= 0) return false;
  pid_t ended = waitpid(an_cores_own.copies[k], NULL, WNOHANG);
  if (ended != an_cores_own.copies[k] && !(ended < 0 && errno == ECHILD)) return true;
  an_cores_own.copies[k] = 0;
  return false;
}
static void an_cores_end_copy(int k) {
  if (!an_cores_runs(k)) return;
  kill(an_cores_own.copies[k], SIGKILL);
  waitpid(an_cores_own.copies[k], NULL, 0);
  an_cores_own.copies[k] = 0;
}

static bool an_cores_start_copy(int k, an_net door) {
  static char path[4096];
  char how[80], **words = an_own_words(path);
  if (!words) return false;
  snprintf(how, sizeof how, "%d,%d,%d,%d", k, an_cores_own.memory, door, (int)getpid());
  if (setenv("ASAAN_CORE", how, 1)) return false; // before the fork: the new process may only call a few functions
  pid_t made = fork();
  if (!made) {
    fcntl(an_cores_own.memory, F_SETFD, 0);
    fcntl(door, F_SETFD, 0);
    execv(path, words);
    _exit(127);
  }
  unsetenv("ASAAN_CORE");
  if (made > 0) an_cores_own.copies[k] = made;
  return made > 0;
}

static an_net an_cores_door(void) { return an_cores_given; }
#endif

// ---------- Messages for all copies ----------

enum { AN_CORES_ROOM = 1, AN_CORES_SOCKET, AN_CORES_CACHE, AN_CORES_MISSED };

static void an_cores_copy(uint64_t at, void *data, size_t len, bool in) { // the ring ends somewhere, and goes on at its start
  size_t from = at % AN_CORES_RING, one = AN_CORES_RING - from < len ? AN_CORES_RING - from : len;
  if (in) memcpy(an_cores->ring + from, data, one), memcpy(an_cores->ring, (char *)data + one, len - one);
  else memcpy(data, an_cores->ring + from, one), memcpy((char *)data + one, an_cores->ring, len - one);
}

// The other copies get this soon. `one` is a name or a number, `two` the text. from: -1 is another server.
static void an_cores_put(int kind, an_view one, an_view two, int from) {
  if (!an_cores || an_cores->count < 2) return;
  an_cores_head h = {.len = one.len + two.len, .from = from, .kind = kind, .first = (int)one.len};
  if (h.len > AN_CORES_RING / 2) return;
  an_cores_lock();
  uint64_t at = an_cores->written;
  an_cores_copy(at, &h, sizeof h, true);
  an_cores_copy(at + sizeof h, (void *)one.data, (size_t)one.len, true);
  an_cores_copy(at + sizeof h + (size_t)one.len, (void *)two.data, (size_t)two.len, true);
  an_cores->written = at + sizeof h + (uint64_t)h.len;
  an_cores_unlock();
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  for (int k = 0; k < an_cores->count; k++)
    if (k != an_core && an_cores->bells[k]) to.sin_port = htons((unsigned short)an_cores->bells[k]), sendto(an_cores_own.bell, "", 1, 0, (struct sockaddr *)&to, sizeof to);
}

static void an_servers_tell(int kind, an_view one, an_view two); // see servers.h

// The same, and also for the other servers.
static void an_cores_tell(int kind, an_view one, an_view two) {
  an_servers_tell(kind, one, two);
  an_cores_put(kind, one, two, an_core);
}

static void an_cores_heard(int kind, an_view one, an_view two); // see the end of web.h
static void an_cores_missed(void);
static uint64_t an_cores_at; // the number of the message that an_cores_heard gets. Later ones have a higher number

static void an_cores_read(bool gives_way) {
  while (an_cores_own.read != __atomic_load_n(&an_cores->written, __ATOMIC_ACQUIRE)) {
    an_cores_head h;
    char *text = NULL;
    an_cores_lock();
    bool missed = an_cores->written - an_cores_own.read > AN_CORES_RING;
    if (!missed) {
      an_cores_copy(an_cores_own.read, &h, sizeof h, false);
      if ((h.from != an_core || h.kind == AN_CORES_SOCKET) && (text = malloc((size_t)h.len + 1))) an_cores_copy(an_cores_own.read + sizeof h, text, (size_t)h.len, false);
      an_cores_own.read += sizeof h + (uint64_t)h.len;
    } else an_cores_own.read = an_cores->written;
    uint64_t number = an_cores_at = an_cores_own.read;
    an_cores_unlock();
    if (missed) an_cores_missed();
    an_cores_at = number;
    if (text) an_cores_heard(h.kind, (an_view){text, h.first}, (an_view){text + h.first, h.len - h.first});
    free(text);
    if (gives_way) an_give_way();
  }
}

// ---------- Running ----------

static void an_cores_lost(int copy); // see the end of web.h

static void an_cores_watch(an_net door) { // only in the first copy
  int64_t now = an_net_ms();
  for (int k = 1; k < an_cores->count; k++) {
    if (an_cores_own.quick[k] >= 3 || an_cores_runs(k)) continue;
    if (an_web_server->stopping) return; // Ctrl+C reaches all copies, and this one was only faster
    if (an_cores_own.started[k]) {
      an_cores_own.quick[k] = now - an_cores_own.started[k] < 5000 ? an_cores_own.quick[k] + 1 : 0;
      an_cores->bells[k] = 0, an_cores->open[k] = 0;
      an_cores_end_copy(k);
      an_cores_lost(k);
      fprintf(stderr, an_cores_own.quick[k] >= 3 ? "Copy %d of the website cannot start, so the others go on without it\n" : "Copy %d of the website ended by mistake. It starts again\n", k + 1);
      if (an_cores_own.quick[k] >= 3) continue;
    }
    an_cores_own.started[k] = now;
    an_cores_start_copy(k, door); // if this fails, the next look counts it
  }
}

static void an_cores_new(void);

static bool an_cores_work(void *unused) {
  (void)unused;
  an_cores_new();
  for (;;) {
    an_http_server *s = an_web_server;
    if (!s) return true;
    if (an_core && s->stopping && an_http_signalled && !an_cores->stopping) return true; // `kill` for only this copy. The first starts it again
    if (s->stopping) an_cores->stopping = 1;
    if (an_cores->stopping || (an_core && !an_cores_first_runs())) { an_cores->stopping = 1; an_http_stop(s); return true; }
    an_cores->open[an_core] = s->count;
    if (!an_core) an_cores_watch(s->listener);
    an_cores_read(true);
    if (an_wait_net(an_cores_own.bell, POLLIN, an_net_ms() + AN_CORES_LOOK)) {
      char b[8];
      while (recv(an_cores_own.bell, b, sizeof b, 0) > 0) {}
    }
  }
}
static void an_cores_worked(an_root *root, void *unused) {
  (void)unused;
  if (root->stopped && an_web_server && !an_web_server->stopping) fprintf(stderr, "Error: %s\n", root->message), an_http_stop(an_web_server);
}

// How many copies app.cores(...) or the setting CORES asks for.
static int an_cores_asked(void) {
  an_str *s = an_web_setting("CORES");
  if (!s) return 1;
  int n = 0;
  bool all = an_view_is(an_str_view(s), "all");
  for (int64_t i = 0; i < s->len && !all; i++) n = s->data[i] >= '0' && s->data[i] <= '9' && n < 1000 ? n * 10 + (s->data[i] - '0') : 100000;
  an_release(s);
  if (all) n = an_cores_here() < AN_CORES_MOST ? an_cores_here() : AN_CORES_MOST;
  if (n < 1 || n > AN_CORES_MOST) an_stop(0, "The number of cores must be from 1 to 64. For all cores, write app.cores(), or CORES=all");
  return n;
}

// Before the website starts. True when this program is one of the later copies.
static bool an_cores_begin(void) {
  const char *how = getenv("ASAAN_CORE");
  if (how) {
    if (!an_cores_join(how)) an_stop(0, "This copy of the website could not find the first one");
#ifdef _WIN32
    _putenv_s("ASAAN_CORE", "");
    SetEnvironmentVariableW(L"ASAAN_CORE", NULL);
#else
    unsetenv("ASAAN_CORE");
#endif
    an_cores_own.read = an_cores->written;
    return true;
  }
  int n = an_cores_asked();
  if (n < 2) return false;
#ifdef AN_DEV
  return false; // `asaan dev` starts the program again after each change, and one copy is faster there
#endif
  if (an_data && !an_db_main.url) an_stop(0, "This website keeps its database in memory, so it can only use one core. Write a file, such as sqlite:app.db, or leave out app.cores()");
  if (!an_cores_make() || !an_random(an_cores->logins, 32)) an_stop(0, "The website could not start on more than one core. Leave out app.cores(), or try CORES=1");
  an_cores->count = n;
  an_cores->began = (int64_t)time(NULL) << 20 ^ an_net_ms();
  if (!an_random(&an_cores->server, sizeof an_cores->server)) an_stop(0, AN_SYSTEM " gives no random numbers, so the website cannot be safe");
  return false;
}

// When the server listens.
static void an_cores_go(an_http_server *s) {
  if (!an_cores) return;
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t size = sizeof at;
  an_cores_own.bell = an_net_new(AF_INET, SOCK_DGRAM);
  bool ok = an_cores_own.bell != AN_NO_NET && !bind(an_cores_own.bell, (struct sockaddr *)&at, sizeof at) && !getsockname(an_cores_own.bell, (struct sockaddr *)&at, &size);
  if (!an_core) an_cores->port = s->port;
  if (ok) an_cores->bells[an_core] = ntohs(at.sin_port);
  if (!ok || !an_root_start(&(an_limits){.memory = INT64_MAX / 2}, an_cores_work, NULL, an_cores_worked)) an_stop(0, "The copies of the website cannot talk to each other");
}

// After the last visit of this copy.
static void an_cores_end(void) {
  if (!an_cores) return;
  if (!an_core || !an_http_signalled) an_cores->stopping = 1;
  for (int64_t until = an_net_ms() + 8000; !an_core && an_net_ms() < until;) {
    int left = 0;
    for (int k = 1; k < an_cores->count; k++) left += an_cores_runs(k);
    if (!left) break;
    Sleep(20);
  }
  for (int k = 1; k < an_cores->count && !an_core; k++) an_cores_end_copy(k);
}
#endif
