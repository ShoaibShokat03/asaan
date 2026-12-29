// parallel(items, work): runs a function of the program for each item, on all cores. background(work): runs one, while the
// program goes on.
//
// Texts and objects belong to one thread, which makes them fast. So the other cores get copies of the whole program.
// A copy starts at the first use, and stays for the next time. What it needs lies packed in memory that both can read, see
// pack.h, so a large list is there once for all cores. The results come over a connection inside this computer, and a copy
// must first say a secret that only it was told.
#ifndef AN_PARALLEL_H
#define AN_PARALLEL_H
#include "std.h"
#include "task.h"
#include "pack.h"
#include "shared.h"
#ifdef __ANDROID__
#include <dirent.h>
#include <sys/stat.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_PARALLEL_MOST 64
#define AN_PARALLEL_LOOK 100 // milliseconds. How often it looks if a copy has ended by mistake
#define AN_PARALLEL_KEY 32

typedef struct {
  void (*work)(an_head *how, const void *item, void *result); // `how`: the function, with all that it remembers
  const an_type *how, *items, *results; // lists. items: NULL for `background`. results: NULL when the function gives nothing
} an_parallel_fn;

typedef struct { int64_t from, len, region, size; int32_t fn, bell; } an_parallel_ask;
// In the region: this, the function, and the items. Numbers are one block. Of other items, their places come first.
typedef struct { int64_t items, count; } an_parallel_top;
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

struct an_parallel_call { an_net bell; int port; an_region region; int64_t id; };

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

// ---------- In a copy ----------

static void an_par_ring(an_net bell, int port) {
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK), .sin_port = htons((unsigned short)port)};
  sendto(bell, "", 1, 0, (struct sockaddr *)&to, sizeof to);
}

typedef struct { const an_parallel_fn *list; int count; int port, bell, number; char key[AN_PARALLEL_KEY * 2 + 1]; } an_parallel_life;

static struct { // what this copy reads now
  int64_t id;
  an_region region;
  an_loan *loans;
  an_head *how;
} an_par_open_now;

static void an_par_close(void) {
  an_drop(an_par_open_now.how);
  an_par_open_now.how = NULL, an_par_open_now.id = 0;
  an_loans_end(&an_par_open_now.loans);
  an_region_close(&an_par_open_now.region);
  an_shared_forget();
}

// The results of the items, or NULL and a failure.
static an_list *an_parallel_here(const an_parallel_fn *f, an_head *how, const an_list *items) {
  an_list *results = f->results ? an_new_list(f->results, items->len) : NULL;
  size_t size = f->items->item->size, room = f->results ? f->results->item->size : 0;
  for (int64_t i = 0; i < items->len; i++) {
    f->work(how, items->data + (size_t)i * size, results ? results->data + (size_t)i * room : NULL);
    if (an_failure) return an_drop(results), NULL;
    if (results) results->len++;
  }
  return results;
}

// The items `from` and on, of what the first program has packed. False: it is not there any more.
static bool an_par_do(const an_parallel_fn *f, const an_parallel_ask *ask, an_list **results) {
  if (an_par_open_now.id != ask->region) {
    an_par_close();
    if (!an_region_open(&an_par_open_now.region, ask->region, (size_t)ask->size, false)) return false;
    an_par_open_now.id = ask->region;
    an_unpack_from(an_par_open_now.region.at + sizeof(an_parallel_top), f->how, &an_par_open_now.how, &an_par_open_now.loans);
  }
  const char *at = an_par_open_now.region.at;
  const an_parallel_top *top = (const an_parallel_top *)at;
  an_head *how = an_par_open_now.how;
  if (!f->items) {
    static const char nothing[8];
    const an_list one = {.len = 1, .data = (char *)(uintptr_t)nothing};
    static const an_type no_item = {.name = "nothing", .kind = AN_INT, .size = 8}, no_items = {.name = "nothing", .kind = AN_LIST, .size = sizeof(void *), .item = &no_item};
    an_parallel_fn once = *f;
    once.items = &no_items;
    *results = an_parallel_here(&once, how, &one);
    return true;
  }
  const an_type *item = f->items->item;
  if (item->kind < AN_TEXT) {
    const an_list piece = {.head = {.count = -1, .type = f->items}, .len = ask->len, .cap = ask->len, .data = (char *)(uintptr_t)at + top->items + (size_t)ask->from * item->size};
    *results = an_parallel_here(f, how, &piece);
    return true;
  }
  int64_t place;
  an_loan *loans = NULL;
  an_list *items = an_new_list(f->items, ask->len);
  for (; items->len < ask->len; items->len++) {
    memcpy(&place, at + top->items + (size_t)(ask->from + items->len) * 8, 8);
    an_unpack_from(at + place, item, items->data + (size_t)items->len * item->size, &loans);
  }
  *results = an_parallel_here(f, how, items);
  an_drop(items);
  // The results can still use its lists, so these stay until they are sent.
  while (loans) { an_loan *next = loans->next; loans->next = an_par_open_now.loans, an_par_open_now.loans = loans, loans = next; }
  return true;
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
  for (an_parallel_ask ask; open;) {
    if (an_par_open_now.id && !an_wait_net(s, POLLIN, an_net_ms() + 200)) an_par_close(); // nothing more comes now, so give the memory back
    if (!an_par_get(s, &ask, sizeof ask, INT64_MAX) || ask.fn < 0 || ask.fn >= life->count || ask.from < 0 || ask.len < 0) break;
    const an_parallel_fn *f = &life->list[ask.fn];
    an_list *results = NULL;
    if (!an_par_do(f, &ask, &results)) an_stop(0, "The values for another core are not there any more");
    an_parallel_reply reply = {.failed = an_failure != NULL};
    char *packed = NULL;
    an_str *text = NULL;
    if (an_failure) {
      reply.line = an_failure_line, reply.is_public = an_failure_public;
      snprintf(reply.kind, sizeof reply.kind, "%s", an_failure_about);
      text = an_take_failure();
      reply.len = text->len;
    } else if (results) {
      reply.len = (int64_t)an_pack_size(f->results, &results, 0);
      packed = an_get((size_t)reply.len);
      an_pack_to(packed, (size_t)reply.len, f->results, &results, 0);
    }
    an_drop(results);
    fflush(stdout);
    open = an_par_send(s, &reply, sizeof reply);
    an_par_ring(bell, ask.bell);
    open = open && (!reply.len || an_par_send(s, text ? text->data : packed, reply.len));
    if (text) an_release(text);
    free(packed);
  }
  an_par_close();
  an_net_close(s);
  an_net_close(bell);
  return true;
}

// At the start of the program. True when this is a copy, and its work is done.
static bool an_parallel_serve(const an_parallel_fn *list, int count) {
  static an_parallel_life life;
  const char *how = getenv("ASAAN_PARALLEL");
#ifdef __ANDROID__
  if (!how) { // the phone can stop an app at any time, so files of the last time may still be there
    mkdir(AN_REGIONS, 0700);
    DIR *all = opendir(AN_REGIONS);
    for (struct dirent *one; all && (one = readdir(all));) if (!strncmp(one->d_name, "asaan-", 6)) unlinkat(dirfd(all), one->d_name, 0);
    if (all) closedir(all);
  }
#endif
  if (!how) return false;
  bool ok = sscanf(how, "%d,%d,%d,%23[0-9a-f],%64s", &life.port, &life.bell, &life.number, an_region_key, life.key) == 5;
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
  // Jobs that nobody waited for end here too.
  for (int i = 0; i < an_par.count; i++) if (an_par.copies[i].state >= AN_COPY_FREE) an_net_end(an_par.copies[i].net); // all at once, so that they end together
  for (int i = 0; i < an_par.count; i++) if (an_par.copies[i].state) an_copy_end(&an_par.copies[i], an_par.copies[i].state != AN_COPY_FREE);
  if (an_par.door != AN_NO_NET) an_net_close(an_par.door);
  an_par.door = AN_NO_NET, an_par.count = 0;
}


// Packs the function and all items, once for all cores. The items start at a place that 16 divides, as an_dec needs.
static void an_par_pack(an_parallel_call *call, const an_parallel_fn *f, an_head *how, const an_list *items, int line) {
  bool is_block = items && items->head.type->item->kind < AN_TEXT;
  size_t width = !items ? 0 : is_block ? items->head.type->item->size : 8, count = items ? (size_t)items->len : 0;
  size_t start = (sizeof(an_parallel_top) + an_pack_size(f->how, &how, line) + 15) & ~(size_t)15, size = start + ((count * width + 7) & ~(size_t)7);
  int64_t *places = is_block || !count ? NULL : an_get(count * 8);
  for (size_t i = 0; places && i < count; i++) places[i] = (int64_t)size, size += an_pack_size(items->head.type->item, items->data + i * sizeof(void *), line);
  an_region_start();
  call->id = an_region_id();
  if (!an_region_new(&call->region, call->id, size, false)) an_stop(line, "The computer has no memory to give these values to the other cores");
  char *at = call->region.at;
  *(an_parallel_top *)at = (an_parallel_top){(int64_t)start, (int64_t)count};
  an_pack_to(at + sizeof(an_parallel_top), start - sizeof(an_parallel_top), f->how, &how, line);
  if (count) memcpy(at + start, is_block ? items->data : (const char *)places, count * width);
  for (size_t i = 0; places && i < count; i++) an_pack_to(at + places[i], (i + 1 < count ? (size_t)places[i + 1] : size) - (size_t)places[i], items->head.type->item, items->data + i * sizeof(void *), line);
  free(places);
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
  an_region_close(&call->region);
  free(call);
}

static bool an_copy_new(an_parallel_copy *c, int number, const an_parallel_call *call) {
  static const char hex[] = "0123456789abcdef";
  char how[160], key[AN_PARALLEL_KEY * 2 + 1] = {0};
  if (an_par.door == AN_NO_NET && (!an_random(an_par.key, sizeof an_par.key) || (an_par.door = an_par_open(SOCK_STREAM, &an_par.port)) == AN_NO_NET)) return false;
  for (int i = 0; i < AN_PARALLEL_KEY; i++) key[2 * i] = hex[an_par.key[i] >> 4], key[2 * i + 1] = hex[an_par.key[i] & 15];
  an_region_start();
  snprintf(how, sizeof how, "%d,%d,%d,%s,%s", an_par.port, call->port, number, an_region_key, key);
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

static bool an_copy_give(an_parallel_copy *c, an_parallel_call *call, int fn, int64_t from, int64_t len, int64_t part) {
  an_parallel_ask ask = {.from = from, .len = len, .region = call->id, .size = (int64_t)call->region.size, .fn = fn, .bell = call->port};
  c->state = AN_COPY_WORKS, c->call = call, c->part = part;
  return an_par_send(c->net, &ask, sizeof ask);
}

static an_str *an_par_text(const char *data, int64_t len) {
  an_str *s = an_new_text(len);
  if (len) memcpy(s->data, data, (size_t)len);
  return s;
}

static void an_par_fail(an_str *message, const an_parallel_reply *bad) {
  static const char *const kinds[] = {"public", "badInput", "signedOut", "notAllowed", "network", "server"};
  const char *kind = "server";
  for (int i = 0; i < 6; i++) if (!strcmp(kinds[i], bad->kind)) kind = kinds[i];
  an_fail(message, bad->is_public, bad->line);
  an_failure_about = kind;
}

// NULL when the function gives nothing, or when it failed.
static an_list *an_parallel(const an_parallel_fn *list, int fn, const an_list *items, an_head *how, int64_t cores, int line) {
  const an_parallel_fn *f = &list[fn];
  if (cores < 0 || cores > AN_PARALLEL_MOST) an_stop(line, "`cores` must be from 1 to 64");
  if (!cores) cores = an_parallel_cores();
  if (cores > AN_PARALLEL_MOST) cores = AN_PARALLEL_MOST;
  if (cores > items->len) cores = items->len;
  if (an_par.inside || !items->len) return an_parallel_here(f, how, items);
  int64_t size = items->len / (cores * 8) + 1, parts = (items->len + size - 1) / size, next = 0, done = 0, failed = -1;
  an_parallel_call *call = calloc(1, sizeof *call);
  an_list **made = calloc((size_t)parts, sizeof *made);
  an_end *end = call && made ? an_on_end(an_parallel_done, call) : NULL;
  if (!end) an_no_memory();
  call->bell = an_par_open(SOCK_DGRAM, &call->port);
  if (call->bell == AN_NO_NET) an_stop(line, "`parallel` could not start: this computer gives no connection");
  an_par_pack(call, f, how, items, line);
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
      alive += c->state != AN_COPY_NONE && (c->state != AN_COPY_WORKS || c->call == call); // others are busy, maybe for long
    }
    for (int i = 0; i < an_par.count && works < cores && next < parts && failed < 0; i++) {
      an_parallel_copy *c = &an_par.copies[i];
      if (c->state != AN_COPY_FREE) continue;
      int64_t from = next * size, len = items->len - from < size ? items->len - from : size;
      if (!an_copy_runs(c)) { an_copy_end(c, true); alive--; continue; } // somebody ended it. A new one comes
      if (!an_copy_give(c, call, fn, from, len, next)) an_stop(line, "A copy of the program for `parallel` ended by mistake");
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
      char *got = NULL;
      bool ok = n > 0 && an_par_get(c->net, (char *)&r + n, (int64_t)sizeof r - n, INT64_MAX) && r.len >= 0;
      if (ok) got = an_get((size_t)r.len), ok = an_par_get(c->net, got, r.len, INT64_MAX);
      if (!ok) an_stop(line, "The work in `parallel` stopped by a mistake. The lines above say which one"); // the copy has written it
      c->state = AN_COPY_FREE, c->call = NULL;
      done++;
      if (r.failed) { // the first one in the list counts, so that the answer is always the same
        if (failed < 0 || c->part < failed) {
          if (message) an_release(message);
          failed = c->part, bad = r, message = an_par_text(got, r.len);
        }
      } else if (f->results) an_unpack_from(got, f->results, &made[c->part], NULL);
      free(got);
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
  if (failed >= 0) an_par_fail(message, &bad);
  return all;
}

// ---------- background(work) ----------

typedef struct an_background {
  an_parallel_call call; // the first, because a copy of the program knows it by this
  struct an_background *next;
  const an_parallel_fn *f;
  int64_t id;
  an_parallel_copy *copy; // NULL: it is not working any more
  an_parallel_reply reply;
  char *got;              // the packed result, or the message
  bool reads, stopped, broken;
  int users;
  an_owner *owner;
} an_background;

typedef struct { an_head head; int64_t id; } an_job_value; // as src/check_more.h makes it

static an_background *an_backgrounds;

static void an_background_close(an_background *b) {
  if (b->copy) an_copy_end(b->copy, true);
  b->copy = NULL;
  if (b->call.bell != AN_NO_NET) an_net_close(b->call.bell);
  b->call.bell = AN_NO_NET;
  an_region_close(&b->call.region);
}

static void an_background_free(an_background **place) {
  an_background *b = *place;
  *place = b->next;
  an_background_close(b);
  free(b->got);
  free(b);
}

// Nothing keeps the job any more, so nobody can get its result.
static void an_background_end(an_head *h) {
  for (an_background **b = &an_backgrounds; *b; b = &(*b)->next)
    if ((*b)->id == ((an_job_value *)h)->id) { an_background_free(b); return; }
}

#ifndef AN_NO_OWNERS
static void (*an_background_owner_before)(an_owner *o);
static void an_background_owner_end(an_owner *o) {
  if (an_background_owner_before) an_background_owner_before(o);
  for (an_background **b = &an_backgrounds; *b;) if ((*b)->owner == o) an_background_free(b); else b = &(*b)->next;
}
#endif

static an_background *an_background_of(const void *h, int line) {
  for (an_background *b = an_backgrounds; b; b = b->next) if (b->id == ((const an_job_value *)h)->id) return b;
  an_stop(line, "This job is not there any more");
}

// A copy that is free, or a new one. It waits here for a new one, about as long as a program needs to start.
static an_parallel_copy *an_background_copy(an_background *b, int line) {
  an_parallel_welcome();
  for (int i = 0; i < an_par.count; i++) {
    an_parallel_copy *c = &an_par.copies[i];
    if (c->state != AN_COPY_FREE) continue;
    if (an_copy_runs(c)) return c;
    an_copy_end(c, true);
  }
  int i = 0;
  while (i < an_par.count && an_par.copies[i].state) i++;
  if (i == AN_PARALLEL_MOST) an_stop(line, "There are 64 jobs in the background already");
  if (i == an_par.count) an_par.copies[an_par.count++].net = AN_NO_NET;
  an_parallel_copy *c = &an_par.copies[i];
  if (!an_copy_new(c, i, &b->call)) an_stop(line, "`background` could not start a copy of the program");
  for (int64_t until = an_net_ms() + 30000; c->state == AN_COPY_STARTS;) {
    an_net_wait door = {.fd = an_par.door, .events = POLLIN};
    an_net_poll(&door, 1, 50);
    an_parallel_welcome();
    if (c->state == AN_COPY_STARTS && (!an_copy_runs(c) || an_net_ms() > until)) an_copy_end(c, true), an_stop(line, "A copy of the program for `background` could not start");
  }
  return c;
}

static void *an_background_start(const an_parallel_fn *list, int fn, const an_type *type, an_head *how, int line) {
  static int64_t count;
#ifndef AN_NO_OWNERS
  static bool ready;
  if (!ready) ready = true, an_background_owner_before = an_on_owner_end, an_on_owner_end = an_background_owner_end;
#endif
  if (an_par.inside) an_stop(line, "Work that is in the background already cannot start more work there");
  if (!an_loop_start()) an_no_memory();
  an_owner *old = an_owner_use(NULL);
  an_background *b = an_get(sizeof *b);
  an_owner_use(old);
  b->f = &list[fn], b->id = ++count, b->owner = an_now, b->call.bell = AN_NO_NET;
  b->next = an_backgrounds, an_backgrounds = b;
  an_job_value *job = an_new(type, sizeof *job);
  job->id = b->id;
  b->call.bell = an_par_open(SOCK_DGRAM, &b->call.port);
  if (b->call.bell == AN_NO_NET) an_stop(line, "`background` could not start: this computer gives no connection");
  an_par_pack(&b->call, b->f, how, NULL, line);
  fflush(stdout);
  an_parallel_copy *c = an_background_copy(b, line);
  if (!an_copy_give(c, &b->call, fn, 0, 1, 0)) an_stop(line, "A copy of the program for `background` ended by mistake");
  b->copy = c;
  return job;
}

// Takes the result when it is there. It may wait for the rest of it, but not for the first part.
static bool an_background_look(an_background *b) {
  if (!b->copy) return true;
  if (b->reads) return false;
  int n = an_net_read(b->copy->net, (char *)&b->reply, sizeof b->reply);
  if (n == AN_NET_LATER) return false;
  b->reads = true;
  bool ok = n > 0 && an_par_get(b->copy->net, (char *)&b->reply + n, (int64_t)sizeof b->reply - n, INT64_MAX) && b->reply.len >= 0;
  an_owner *old = an_owner_use(NULL);
  if (ok) b->got = an_get((size_t)b->reply.len);
  an_owner_use(old);
  ok = ok && an_par_get(b->copy->net, b->got, b->reply.len, INT64_MAX);
  b->reads = false;
  if (!b->copy) return true; // stopped while it waited
  if (ok) b->copy->state = AN_COPY_FREE, b->copy->call = NULL, b->copy = NULL;
  else b->broken = true;
  an_background_close(b);
  return true;
}

static bool an_background_ready(const void *job, int line) { return an_background_look(an_background_of(job, line)); }

static void an_background_stop(const void *job, int line) {
  an_background *b = an_background_of(job, line);
  if (b->copy) b->stopped = true, an_background_close(b);
}

// await job. Puts the result in `to`, or fails. Each time it is made again from the packed one.
static void an_background_wait(const void *job, void *to, int line) {
  an_background *b;
  for (;;) {
    b = an_background_of(job, line); // others may run while this waits
    if (an_background_look(b)) break;
    if (an_wait_net(b->call.bell, POLLIN, an_net_ms() + AN_PARALLEL_LOOK)) {
      char some[8];
      b = an_background_of(job, line);
      while (b->call.bell != AN_NO_NET && recv(b->call.bell, some, sizeof some, 0) > 0) {}
    }
  }
  b = an_background_of(job, line);
  if (b->stopped) an_stop(line, "This job was stopped, so it has no result");
  if (b->broken) an_stop(line, "The work in `background` stopped by a mistake. The lines above say which one");
  if (b->reply.failed) { an_par_fail(an_par_text(b->got, b->reply.len), &b->reply); return; }
  if (!b->f->results) return;
  an_list *one = NULL;
  an_unpack_from(b->got, b->f->results, &one, NULL);
  memcpy(to, one->data, b->f->results->item->size);
  one->len = 0; // the result moves
  an_drop(one);
}

#pragma GCC diagnostic pop
#endif
