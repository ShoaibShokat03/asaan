// parallel(items, work): runs a function of the program for each item, on all cores.
//
// Texts and objects belong to one thread, which makes them fast. So the other cores get copies of the whole program.
// A copy starts at the first `parallel`, takes a part of the list as JSON, sends the results back, and stays for the
// next time. They talk over a connection inside this computer, and a copy must first say a secret that only it was told.
#ifndef AN_PARALLEL_H
#define AN_PARALLEL_H
#include "std.h"
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_PARALLEL_MOST 64
#define AN_PARALLEL_LOOK 100 // milliseconds. How often it looks if a copy has ended by mistake
#define AN_PARALLEL_KEY 32

typedef struct {
  void (*work)(const void *item, void *result);
  const an_type *items, *results; // lists. results: NULL when the function gives nothing
} an_parallel_fn;

typedef struct { int64_t len; int32_t fn, bell; } an_parallel_ask;                                // and then the items
typedef struct { int64_t len; int32_t failed, line, is_public; char kind[20]; } an_parallel_reply; // and then the results, or the message

typedef struct an_parallel_call an_parallel_call;
typedef struct {
  enum { AN_COPY_NONE, AN_COPY_STARTS, AN_COPY_FREE, AN_COPY_WORKS } state;
  an_net net;
  an_parallel_call *call;
  int64_t part, since;
#ifdef _WIN32
  HANDLE process;
#else
  pid_t process;
#endif
} an_parallel_copy;

struct an_parallel_call { an_net bell; int port; };

static struct {
  bool inside; // this program is a copy itself
  an_net door;
  int port, count;
  unsigned char key[AN_PARALLEL_KEY];
  an_parallel_copy copies[AN_PARALLEL_MOST];
#ifdef _WIN32
  HANDLE together; // when this program ends in any way, Windows ends the copies
#endif
} an_par = {.door = AN_NO_NET};

// ---------- What the system must do ----------

#ifdef _WIN32
static int an_parallel_cores(void) { DWORD n = GetActiveProcessorCount(ALL_PROCESSOR_GROUPS); return n ? (int)n : 1; }
static bool an_copy_runs(an_parallel_copy *c) { return c->process && WaitForSingleObject(c->process, 0) == WAIT_TIMEOUT; }
static void an_copy_forget(an_parallel_copy *c) { if (c->process) CloseHandle(c->process); c->process = NULL; }
static void an_copy_kill(an_parallel_copy *c) { if (c->process) TerminateProcess(c->process, 1), WaitForSingleObject(c->process, 1000); }

static bool an_copy_start(an_parallel_copy *c, const char *how) {
  static wchar_t path[32768]; // too big for the stack of a task
  wchar_t wide[200];
  const wchar_t *mine = GetCommandLineW();
  wchar_t *line = malloc((wcslen(mine) + 1) * sizeof *line); // CreateProcessW can write into it
  if (line) wcscpy(line, mine);
  if (!an_par.together && (an_par.together = CreateJobObjectW(NULL, NULL))) {
    JOBOBJECT_EXTENDED_LIMIT_INFORMATION rules = {.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE | JOB_OBJECT_LIMIT_SILENT_BREAKAWAY_OK};
    SetInformationJobObject(an_par.together, JobObjectExtendedLimitInformation, &rules, sizeof rules);
  }
  SECURITY_ATTRIBUTES open = {.nLength = sizeof open, .bInheritHandle = TRUE};
  HANDLE nothing = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &open, OPEN_EXISTING, 0, NULL); // only the first program reads the keyboard
  STARTUPINFOW start = {.cb = sizeof start, .dwFlags = STARTF_USESTDHANDLES, .hStdInput = nothing, .hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE), .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
  PROCESS_INFORMATION made = {0};
  DWORD len = GetModuleFileNameW(NULL, path, 32768);
  MultiByteToWideChar(CP_UTF8, 0, how, -1, wide, 200);
  bool ok = line && len && len < 32768 && SetEnvironmentVariableW(L"ASAAN_PARALLEL", wide);
  ok = ok && CreateProcessW(path, line, NULL, NULL, TRUE, CREATE_SUSPENDED | (GetConsoleCP() ? 0 : CREATE_NO_WINDOW), NULL, NULL, &start, &made);
  SetEnvironmentVariableW(L"ASAAN_PARALLEL", NULL);
  if (nothing != INVALID_HANDLE_VALUE) CloseHandle(nothing);
  free(line);
  if (!ok) return false;
  if (an_par.together) AssignProcessToJobObject(an_par.together, made.hProcess);
  ResumeThread(made.hThread);
  CloseHandle(made.hThread);
  c->process = made.hProcess;
  return true;
}
#else
#ifdef __linux__
#include <sys/prctl.h>
#endif
static int an_parallel_cores(void) { long n = sysconf(_SC_NPROCESSORS_ONLN); return n > 0 ? (int)n : 1; }
static bool an_copy_runs(an_parallel_copy *c) {
  if (c->process <= 0) return false;
  pid_t ended = waitpid(c->process, NULL, WNOHANG);
  if (ended != c->process && !(ended < 0 && errno == ECHILD)) return true;
  c->process = 0;
  return false;
}
static void an_copy_forget(an_parallel_copy *c) { c->process = 0; }
static void an_copy_kill(an_parallel_copy *c) { if (an_copy_runs(c)) kill(c->process, SIGKILL), waitpid(c->process, NULL, 0); }

static bool an_copy_start(an_parallel_copy *c, const char *how) {
  static char path[4096];
  char **words = an_own_words(path);
  if (!words || setenv("ASAAN_PARALLEL", how, 1)) return false; // before the fork: the new process may only call a few functions
  int nothing = open("/dev/null", O_RDONLY | O_CLOEXEC);
  pid_t made = fork();
  if (!made) {
    if (nothing >= 0) dup2(nothing, 0); // only the first program reads the keyboard
#ifdef __linux__
    prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
    execv(path, words);
    _exit(127);
  }
  unsetenv("ASAAN_PARALLEL");
  if (nothing >= 0) close(nothing);
  if (made > 0) c->process = made;
  return made > 0;
}
#endif

// ---------- Sending ----------

static bool an_par_send(an_net s, const void *data, int64_t len) {
  for (const char *at = data; len;) {
    int n = an_net_write(s, at, len);
    if (n == AN_NET_LATER) an_wait_net(s, POLLOUT, INT64_MAX);
    else if (n <= 0) return false;
    else at += n, len -= n;
  }
  return true;
}

static bool an_par_get(an_net s, void *to, int64_t len, int64_t until) {
  for (char *at = to; len;) {
    int n = an_net_read(s, at, len > 1 << 20 ? 1 << 20 : (int)len);
    if (n == AN_NET_LATER) { if (!an_wait_net(s, POLLIN, until) && an_net_ms() >= until) return false; }
    else if (n <= 0) return false;
    else at += n, len -= n;
  }
  return true;
}

static void an_par_quick(an_net s) { int on = 1; setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&on, sizeof on); }

static an_net an_par_open(int type, int *port) { // only for programs on this computer
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t size = sizeof at;
  an_net s = an_net_new(AF_INET, type);
  if (s == AN_NO_NET) return s;
  if (bind(s, (struct sockaddr *)&at, sizeof at) || getsockname(s, (struct sockaddr *)&at, &size) || (type == SOCK_STREAM && listen(s, AN_PARALLEL_MOST))) return an_net_close(s), AN_NO_NET;
  *port = ntohs(at.sin_port);
  return s;
}

// The lists come from this program itself, so they can be much bigger than what visitors send.
static void an_par_read(const an_type *t, const an_str *text, void *place, int line) {
  an_json tree;
  an_json_error e;
  if (!an_json_parse(text, &(an_json_limits){INT_MAX, 100, INT_MAX}, &tree, &e)) an_stop(line, e.reason);
  an_read_value(t, &tree, place, NULL, line);
  an_json_free(&tree);
}

// ---------- In a copy ----------

static void an_par_ring(an_net bell, int port) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons((unsigned short)port)};
  sendto(bell, "", 1, 0, (struct sockaddr *)&to, sizeof to);
}

typedef struct { const an_parallel_fn *list; int count; int port, bell, number; char key[AN_PARALLEL_KEY * 2 + 1]; } an_parallel_life;

// The results of the items, or NULL and a failure.
static an_list *an_parallel_here(const an_parallel_fn *f, const an_list *items) {
  an_list *results = f->results ? an_new_list(f->results, items->len) : NULL;
  size_t size = f->items->item->size, room = f->results ? f->results->item->size : 0;
  for (int64_t i = 0; i < items->len; i++) {
    f->work(items->data + (size_t)i * size, results ? results->data + (size_t)i * room : NULL);
    if (an_failure) return an_drop(results), NULL;
    if (results) results->len++;
  }
  return results;
}

static bool an_parallel_live(void *data) {
  an_parallel_life *life = data;
  an_net s = an_net_new(AF_INET, SOCK_STREAM), bell = an_net_new(AF_INET, SOCK_DGRAM);
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons((unsigned short)life->port)};
  if (s == AN_NO_NET || bell == AN_NO_NET) return true;
  connect(s, (struct sockaddr *)&to, sizeof to);
  an_wait_net(s, POLLOUT, an_net_ms() + 10000);
  an_par_quick(s);
  int32_t number = life->number;
  bool open = an_par_send(s, life->key, AN_PARALLEL_KEY * 2) && an_par_send(s, &number, sizeof number);
  an_par_ring(bell, life->bell);
  for (an_parallel_ask ask; open && an_par_get(s, &ask, sizeof ask, INT64_MAX);) {
    if (ask.fn < 0 || ask.fn >= life->count || ask.len < 0) break;
    const an_parallel_fn *f = &life->list[ask.fn];
    an_str *text = an_new_text(ask.len);
    if (!an_par_get(s, text->data, ask.len, INT64_MAX)) { an_release(text); break; }
    an_list *items = NULL, *results = NULL;
    an_par_read(f->items, text, &items, 0);
    an_release(text);
    text = NULL;
    if (!an_failure) results = an_parallel_here(f, items);
    an_drop(items);
    an_parallel_reply reply = {.failed = an_failure != NULL};
    if (an_failure) {
      reply.line = an_failure_line, reply.is_public = an_failure_public;
      snprintf(reply.kind, sizeof reply.kind, "%s", an_failure_about);
      text = an_take_failure();
    } else if (results) text = an_value_to_json(f->results, &results, 0);
    an_drop(results);
    reply.len = text ? text->len : 0;
    fflush(stdout);
    open = an_par_send(s, &reply, sizeof reply);
    an_par_ring(bell, ask.bell);
    open = open && (!text || an_par_send(s, text->data, text->len));
    if (text) an_release(text);
  }
  an_net_close(s);
  an_net_close(bell);
  return true;
}

// At the start of the program. True when this is a copy, and its work is done.
static bool an_parallel_serve(const an_parallel_fn *list, int count) {
  static an_parallel_life life;
  const char *how = getenv("ASAAN_PARALLEL");
  if (!how) return false;
  bool ok = sscanf(how, "%d,%d,%d,%64s", &life.port, &life.bell, &life.number, life.key) == 4;
  life.list = list, life.count = count;
#ifdef _WIN32
  _putenv_s("ASAAN_PARALLEL", "");
  SetEnvironmentVariableW(L"ASAAN_PARALLEL", NULL);
#else
  unsetenv("ASAAN_PARALLEL"); // not for programs that this one starts
#endif
  an_par.inside = true;
  if (ok) an_run_main(an_parallel_live, &life);
  return true;
}

// ---------- In the first program ----------

static void an_copy_end(an_parallel_copy *c, bool hard) {
  if (c->net != AN_NO_NET && c->state >= AN_COPY_FREE) an_net_close(c->net);
  for (int64_t until = an_net_ms() + 3000; !hard && an_copy_runs(c) && an_net_ms() < until;) Sleep(5); // it sees that the connection is closed
  an_copy_kill(c);
  an_copy_forget(c);
  *c = (an_parallel_copy){.net = AN_NO_NET};
}

static void an_parallel_end(void) {
  for (int i = 0; i < an_par.count; i++) if (an_par.copies[i].state >= AN_COPY_FREE) an_net_end(an_par.copies[i].net); // all at once, so that they end together
  for (int i = 0; i < an_par.count; i++) if (an_par.copies[i].state) an_copy_end(&an_par.copies[i], an_par.copies[i].state != AN_COPY_FREE);
  if (an_par.door != AN_NO_NET) an_net_close(an_par.door);
  an_par.door = AN_NO_NET, an_par.count = 0;
}

// The call ends, also when its visitor went away: nobody needs what these copies still do.
static void an_parallel_done(void *data) {
  an_parallel_call *call = data;
  for (int i = 0; i < an_par.count; i++) {
    an_parallel_copy *c = &an_par.copies[i];
    if (c->call == call && c->state == AN_COPY_WORKS) an_copy_end(c, true);
    c->call = NULL;
  }
  if (call->bell != AN_NO_NET) an_net_close(call->bell);
  free(call);
}

static bool an_copy_new(an_parallel_copy *c, int number, const an_parallel_call *call) {
  static const char hex[] = "0123456789abcdef";
  char how[160], key[AN_PARALLEL_KEY * 2 + 1] = {0};
  if (an_par.door == AN_NO_NET && (!an_random(an_par.key, sizeof an_par.key) || (an_par.door = an_par_open(SOCK_STREAM, &an_par.port)) == AN_NO_NET)) return false;
  for (int i = 0; i < AN_PARALLEL_KEY; i++) key[2 * i] = hex[an_par.key[i] >> 4], key[2 * i + 1] = hex[an_par.key[i] & 15];
  snprintf(how, sizeof how, "%d,%d,%d,%s", an_par.port, call->port, number, key);
  *c = (an_parallel_copy){.net = AN_NO_NET};
  if (!an_copy_start(c, how)) return false;
  c->state = AN_COPY_STARTS, c->since = an_net_ms();
  return true;
}

// Takes the copies that are ready with starting.
static void an_parallel_welcome(void) {
  for (an_net s; an_par.door != AN_NO_NET && (s = accept(an_par.door, NULL, NULL)) != AN_NO_NET;) {
    char key[AN_PARALLEL_KEY * 2], want[AN_PARALLEL_KEY * 2 + 1];
    int32_t number = -1;
    for (int i = 0; i < AN_PARALLEL_KEY; i++) snprintf(want + 2 * i, 3, "%02x", an_par.key[i]);
#ifdef _WIN32
    u_long on = 1;
    SetHandleInformation((HANDLE)s, HANDLE_FLAG_INHERIT, 0);
    bool ok = !ioctlsocket(s, FIONBIO, &on);
#else
    bool ok = an_net_prepare(s);
#endif
    ok = ok && an_par_get(s, key, sizeof key, an_net_ms() + 5000) && an_same_secret(key, want, sizeof key) && an_par_get(s, &number, sizeof number, an_net_ms() + 5000);
    ok = ok && number >= 0 && number < an_par.count && an_par.copies[number].state == AN_COPY_STARTS;
    if (!ok) { an_net_close(s); continue; }
    an_par_quick(s);
    an_par.copies[number].net = s;
    an_par.copies[number].state = AN_COPY_FREE;
  }
}

static bool an_copy_give(an_parallel_copy *c, an_parallel_call *call, int fn, const an_parallel_fn *f, const an_list *items, int64_t from, int64_t len, int64_t part, int line) {
  an_list piece = *items, *place = &piece; // the same items, only looked at
  piece.data += (size_t)from * f->items->item->size;
  piece.len = len;
  an_str *text = an_value_to_json(f->items, &place, line);
  an_parallel_ask ask = {.len = text->len, .fn = fn, .bell = call->port};
  c->state = AN_COPY_WORKS, c->call = call, c->part = part;
  bool ok = an_par_send(c->net, &ask, sizeof ask) && an_par_send(c->net, text->data, text->len);
  an_release(text);
  return ok;
}

// NULL when the function gives nothing, or when it failed.
static an_list *an_parallel(const an_parallel_fn *list, int fn, const an_list *items, int64_t cores, int line) {
  const an_parallel_fn *f = &list[fn];
  if (cores < 0 || cores > AN_PARALLEL_MOST) an_stop(line, "`cores` must be from 1 to 64");
  if (!cores) cores = an_parallel_cores();
  if (cores > AN_PARALLEL_MOST) cores = AN_PARALLEL_MOST;
  if (cores > items->len) cores = items->len;
  if (an_par.inside || !items->len) return an_parallel_here(f, items);
  int64_t size = items->len / (cores * 8) + 1, parts = (items->len + size - 1) / size, next = 0, done = 0, failed = -1;
  an_parallel_call *call = calloc(1, sizeof *call);
  an_list **made = calloc((size_t)parts, sizeof *made);
  an_end *end = call && made ? an_on_end(an_parallel_done, call) : NULL;
  if (!end) an_no_memory();
  call->bell = an_par_open(SOCK_DGRAM, &call->port);
  if (call->bell == AN_NO_NET) an_stop(line, "`parallel` could not start: this computer gives no connection");
  fflush(stdout); // so that lines stay in their order
  an_parallel_reply bad = {0};
  an_str *message = NULL;
  while (done < next || (next < parts && failed < 0)) {
    int works = 0, starts = 0, alive = 0;
    an_parallel_welcome();
    for (int i = 0; i < an_par.count; i++) {
      an_parallel_copy *c = &an_par.copies[i];
      if (c->state == AN_COPY_STARTS && (!an_copy_runs(c) || an_net_ms() - c->since > 30000)) an_copy_end(c, true), an_stop(line, "A copy of the program for `parallel` could not start");
      works += c->state == AN_COPY_WORKS && c->call == call;
      starts += c->state == AN_COPY_STARTS;
      alive += c->state != AN_COPY_NONE;
    }
    for (int i = 0; i < an_par.count && works < cores && next < parts && failed < 0; i++) {
      an_parallel_copy *c = &an_par.copies[i];
      if (c->state != AN_COPY_FREE) continue;
      int64_t from = next * size, len = items->len - from < size ? items->len - from : size;
      if (!an_copy_runs(c)) { an_copy_end(c, true); alive--; continue; } // somebody ended it. A new one comes
      if (!an_copy_give(c, call, fn, f, items, from, len, next, line)) an_stop(line, "A copy of the program for `parallel` ended by mistake");
      next++, works++;
    }
    while (alive < cores && works + starts < cores && next + starts < parts && failed < 0) {
      int i = 0;
      while (i < an_par.count && an_par.copies[i].state) i++;
      if (i == AN_PARALLEL_MOST) break;
      if (i == an_par.count) an_par.copies[an_par.count++].net = AN_NO_NET;
      if (!an_copy_new(&an_par.copies[i], i, call)) {
        if (alive) break;
        an_stop(line, "`parallel` could not start a copy of the program");
      }
      alive++, starts++;
    }
    if (an_wait_net(call->bell, POLLIN, an_net_ms() + (works || starts ? AN_PARALLEL_LOOK : 5))) {
      char b[8];
      while (recv(call->bell, b, sizeof b, 0) > 0) {}
    }
    for (int i = 0; i < an_par.count; i++) {
      an_parallel_copy *c = &an_par.copies[i];
      if (c->state != AN_COPY_WORKS || c->call != call) continue;
      an_parallel_reply r;
      int n = an_net_read(c->net, (char *)&r, sizeof r);
      if (n == AN_NET_LATER) continue;
      an_str *text = NULL;
      bool ok = n > 0 && an_par_get(c->net, (char *)&r + n, (int64_t)sizeof r - n, INT64_MAX) && r.len >= 0;
      if (ok) text = an_new_text(r.len), ok = an_par_get(c->net, text->data, r.len, INT64_MAX);
      if (!ok) an_stop(line, "The work in `parallel` stopped by a mistake. The lines above say which one"); // the copy has written it
      c->state = AN_COPY_FREE, c->call = NULL;
      done++;
      if (r.failed) { // the first one in the list counts, so that the answer is always the same
        if (failed < 0 || c->part < failed) {
          if (message) an_release(message);
          failed = c->part, bad = r, message = an_keep(text);
        }
      } else if (f->results) an_par_read(f->results, text, &made[c->part], line);
      an_release(text);
      if (an_failure) an_stop(line, "The results of `parallel` could not be read");
    }
  }
  an_list *all = f->results && failed < 0 ? an_new_list(f->results, items->len) : NULL;
  for (int64_t i = 0; i < parts; i++) {
    an_list *l = made[i];
    if (!l) continue;
    if (all && l->len) { // the items move, so they are not freed with the list
      size_t room = f->results->item->size;
      memcpy(all->data + (size_t)all->len * room, l->data, (size_t)l->len * room);
      all->len += l->len;
      l->len = 0;
    }
    an_drop(l);
  }
  free(made);
  an_end_done(end, true);
  if (failed >= 0) {
    static const char *const kinds[] = {"public", "badInput", "signedOut", "notAllowed", "network", "server"};
    const char *kind = "server";
    for (int i = 0; i < 6; i++) if (!strcmp(kinds[i], bad.kind)) kind = kinds[i];
    an_fail(message, bad.is_public, bad.line);
    an_failure_about = kind;
  }
  return all;
}

#pragma GCC diagnostic pop
#endif
