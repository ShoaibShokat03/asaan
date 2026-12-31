// Tasks: one thread that runs all Asaan code, and switches when a task has to wait for time, a
// socket or slow work. Also the worker threads for that slow work, and the socket calls.
// Programs that use this must be linked with -lws2_32.
#ifndef AN_TASK_H
#define AN_TASK_H
#ifndef AN_RUNTIME_H
#include "runtime.h"
#endif
#include <setjmp.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- The only part that knows the operating system: sockets, threads and fibers ----------

#ifdef _WIN32
// runtime.h declares this one in its own way, so hide the official one.
#define SetUnhandledExceptionFilter an_hidden_SetUnhandledExceptionFilter
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <process.h>
#undef SetUnhandledExceptionFilter
#ifndef WSA_FLAG_NO_HANDLE_INHERIT
#define WSA_FLAG_NO_HANDLE_INHERIT 0x80
#endif

typedef SOCKET an_net;
typedef WSAPOLLFD an_net_wait; // .fd, .events and .revents, as on Linux
#define AN_NO_NET INVALID_SOCKET
#define AN_NET_LATER (-2) // nothing can be moved right now

static int64_t an_net_ms(void) { return (int64_t)GetTickCount64(); }

// Finer, for the short turns of tasks: an_net_ms moves in steps of about 16 ms.
static int64_t an_net_us(void) {
  static LARGE_INTEGER second;
  LARGE_INTEGER now;
  if (!second.QuadPart) QueryPerformanceFrequency(&second);
  QueryPerformanceCounter(&now);
  return now.QuadPart / second.QuadPart * 1000000 + now.QuadPart % second.QuadPart * 1000000 / second.QuadPart;
}
static void an_net_close(an_net s) { closesocket(s); }
static void an_net_end(an_net s) { shutdown(s, SD_SEND); } // says that nothing more will be sent

static bool an_net_start(void) {
  static bool started;
  WSADATA data;
  if (!started) started = !WSAStartup(MAKEWORD(2, 2), &data);
  return started;
}

static int an_net_read(an_net s, char *to, int len) {
  int n = recv(s, to, len, 0);
  return n >= 0 ? n : WSAGetLastError() == WSAEWOULDBLOCK ? AN_NET_LATER : -1;
}

static int an_net_write(an_net s, const char *from, int64_t len) {
  int n = send(s, from, len > 65536 ? 65536 : (int)len, 0);
  return n >= 0 ? n : WSAGetLastError() == WSAEWOULDBLOCK ? AN_NET_LATER : -1;
}

// The first in the list must be a real socket. Windows does not skip empty places, but reports them as
// wrong at once, so they get the first socket and wait for nothing.
static void an_net_poll(an_net_wait *list, int count, int ms) {
  for (int i = 1; i < count; i++)
    if (list[i].fd == AN_NO_NET) list[i].fd = list[0].fd, list[i].events = 0;
  bool failed = WSAPoll(list, (ULONG)count, ms) < 0;
  for (int i = 0; i < count; i++)
    if (failed || (i && list[i].fd == list[0].fd)) list[i].revents = 0;
  if (failed) Sleep(10);
}

// A socket that never holds up the caller. The program's children do not get it.
static an_net an_net_new(int family, int type) {
  an_net s = an_net_start() ? WSASocketW(family, type, 0, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT) : AN_NO_NET;
  u_long on = 1;
  if (s != AN_NO_NET && ioctlsocket(s, FIONBIO, &on)) closesocket(s), s = AN_NO_NET;
  return s;
}

// A socket that sends to itself. Its only use is to end the waiting of the loop.
static an_net an_net_bell(void) {
  an_net s = an_net_new(AF_INET, SOCK_DGRAM);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  int size = sizeof at;
  if (s == AN_NO_NET) return s;
  if (!bind(s, (struct sockaddr *)&at, sizeof at) && !getsockname(s, (struct sockaddr *)&at, &size) && !connect(s, (struct sockaddr *)&at, sizeof at)) return s;
  closesocket(s);
  return AN_NO_NET;
}

typedef SRWLOCK an_lock;
typedef CONDITION_VARIABLE an_signal;
typedef HANDLE an_thread;
static void an_lock_take(an_lock *l) { AcquireSRWLockExclusive(l); }
static void an_lock_give(an_lock *l) { ReleaseSRWLockExclusive(l); }
static void an_signal_wait(an_signal *s, an_lock *l) { SleepConditionVariableSRW(s, l, INFINITE, 0); }
static void an_signal_one(an_signal *s) { WakeConditionVariable(s); }
static void an_signal_all(an_signal *s) { WakeAllConditionVariable(s); }
static bool an_thread_start(an_thread *t, unsigned(__stdcall *run)(void *)) { return (*t = (HANDLE)_beginthreadex(NULL, 1 << 20, run, NULL, 0, NULL)) != NULL; }
static void an_thread_join(an_thread t) { WaitForSingleObject(t, INFINITE), CloseHandle(t); }

#define AN_STACK_SIZE (1 << 20)
#define AN_STACK_BIG (64 << 20) // for the main task and tests, as big as the stack of a program without tasks
#define AN_STACK_SPARE (96 << 10) // below the limit, for the C code that does not check
static void *an_fiber_new(void(__stdcall *run)(void *), size_t stack) { return CreateFiberEx(16384, stack, FIBER_FLAG_FLOAT_SWITCH, run, NULL); }
static void an_fiber_free(void *fiber) { DeleteFiber(fiber); }
static void an_fiber_go(void *fiber) { SwitchToFiber(fiber); }
static void *an_fiber_of_thread(bool *changed) { return (*changed = !IsThreadAFiber()) ? ConvertThreadToFiberEx(NULL, FIBER_FLAG_FLOAT_SWITCH) : GetCurrentFiber(); }
static void an_fiber_thread_back(void) { ConvertFiberToThread(); }

// Called once on every new fiber. Gives the lowest address that program code may use.
static char *an_fiber_stack_end(void) {
  MEMORY_BASIC_INFORMATION info;
  unsigned long spare = 16384; // to be able to report it when C code goes too deep
  SetThreadStackGuarantee(&spare);
  return VirtualQuery(&info, &info, sizeof info) ? (char *)info.AllocationBase + AN_STACK_SPARE : NULL;
}

// Jumps back up the same stack. NULL means: only restore the registers, and do not walk the stack.
#define AN_SAVE_PLACE(place) _setjmp(place, NULL)
#define AN_GO_BACK(place) longjmp(place, 1)
#else
#include "posix_task.h"
#endif

static void (*an_net_poll_now)(an_net_wait *list, int count, int ms) = an_net_poll; // window.h has its own, which also waits for clicks

// ---------- The records ----------

typedef struct {
  int64_t memory; // for all that the task and its children own
  int time_ms;    // from start to end. 0: no limit
  int run_ms;     // without waiting, so that others get their turn. 0: no limit
  bool big_stack;
} an_limits;
static const an_limits an_limits_normal = {.memory = 128 << 20, .time_ms = 30000, .run_ms = 5000};

typedef enum { AN_JOB_STOPPED, AN_JOB_OK, AN_JOB_FAILED } an_job_state; // stopped: cancelled, or ended by a mistake

typedef struct {
  bool (*run)(void *data); // false: it failed. The details belong in `data`
  void *data;
  an_job_state state;
} an_job;

typedef struct an_end { // something that must be undone if the task stops
  struct an_end *before, *next;
  void (*run)(void *data);
  void *data;
} an_end;

typedef struct an_task {
  struct an_root *root;
  struct an_task *parent, *children, *brother, *next_ready;
  an_job *job, *children_jobs;
  void *fiber;
  char *stack_end;
  int left, first_failed, first_good; // of the children
  bool one_is_enough;     // the first good one cancels the others, and not the first that failed
  int timer;              // place in the list of timers, plus one. 0: not there
  int64_t until;
  int net_at;             // the same, for the list of sockets
  an_net net;
  short events, seen;
  bool big_stack, parked, stoppable, timed_out, cancelled, ending, stopped, finished;
  an_end *ends;
  void *debug;
  int64_t slept_at; // for `asaan profile`
  jmp_buf base;
} an_task;

// A whole request, or the main task: one task, its children, and all they own.
// One request or job, for app.traces. See trace.h. Without that line in the program, nothing sets the hooks.
typedef struct {
  char kind; // 0: it is not followed
  bool sampled, bad, has_parent;
  unsigned char trace[16], span[8], parent[8];
  uint64_t from;
  int status;
  const char *method, *path; // they live as long as the program
  unsigned long long problem; // its number in the log
} an_trace_root;
typedef struct { bool on; uint64_t from; unsigned char id[8]; char header[60]; } an_trace_call; // a call from there to a server or a database
struct an_root;
static struct {
  void (*start)(void), (*last)(void), (*end)(void);
  void (*open)(char kind, const char *method, const char *path, const void *request);
  void (*close)(struct an_root *root);
  void (*begin)(an_trace_call *c);
  void (*asked)(const an_trace_call *c, const char *method, const char *host, int status, bool ok);
  void (*queried)(const an_trace_call *c, const void *query, int kind, bool ok);
  void (*added)(const an_trace_call *c, const char *table, int kind, bool ok);
  unsigned long long problem; // of a root that ends right now
} an_trace;

typedef struct an_root {
  an_owner memory; // must be first: `an_now` points here
  an_limits limits;
  int64_t deadline;
  bool stopped, late; // by a mistake; by the time limit
  int line;
  char message[200];
  an_job job;
  an_task *task;
  int tasks;
  void (*done)(struct an_root *root, void *data);
  struct an_root *before, *next;
  an_trace_root trace;
} an_root;

// Lets other code wait for sockets in the loop, without a task for each.
typedef struct an_source {
  int most; // sockets that `fill` may add
  int (*fill)(struct an_source *s, an_net_wait *list, int64_t now, int64_t *until); // may make `until` earlier
  void (*seen)(struct an_source *s, const an_net_wait *list, int count); // `list` is gone once a task is started
  int count;
  struct an_source *next;
} an_source;

typedef struct an_work {
  struct an_work *next;
  void (*run)(void *data);
  void *data;
  an_task *task;
  bool done;
} an_work;

#define AN_WORKERS 200 // the most. an_pool_most says how many there are now
#define AN_MOST_TASKS 10000 // at the same time in one request
#define AN_SPARE_FIBERS 256 // making one takes longer than a small answer. Each one that was used needs about 20 KB

static an_task *an_task_now; // NULL in the loop and outside it

static struct {
  bool started, changed_thread;
  void *fiber;
  an_task *ready, *ready_last;
  int ready_count;
  an_task *later, *later_last; // gave way in the middle of much work, see an_give_way
  int64_t turns;     // of all tasks, see window.h
  int64_t step_at, turn_at;    // when this step, and the turn of this task, began. In microseconds
  an_root *roots;
  int tasks;
  an_task **timers, **nets; // `room` places each: one for every task
  int timer_count, net_count, room;
  an_source *sources;
  an_net_wait *polls;
  int poll_room, source_most;
  void *spare[AN_SPARE_FIBERS];
  int spare_count;
  an_net bell;
  volatile LONG rung;
} an_loop;

static int an_pool_most = 8; // threads that help. More are made when the database may use more connections

static struct { // `lock` guards everything here
  an_lock lock;
  an_signal more;
  an_work *first, *last, *finished;
  int waiting, idle, count;
  bool ending;
  an_thread threads[AN_WORKERS];
} an_pool;

// ---------- Timers: the earliest is always first ----------

static void an_timer_put(int at, an_task *t) {
  an_loop.timers[at] = t;
  t->timer = at + 1;
}

static void an_timer_place(int at, an_task *t) { // moves it up or down to where it belongs
  for (; at && an_loop.timers[(at - 1) / 2]->until > t->until; at = (at - 1) / 2) an_timer_put(at, an_loop.timers[(at - 1) / 2]);
  for (int child; (child = at * 2 + 1) < an_loop.timer_count; at = child) {
    if (child + 1 < an_loop.timer_count && an_loop.timers[child + 1]->until < an_loop.timers[child]->until) child++;
    if (an_loop.timers[child]->until >= t->until) break;
    an_timer_put(at, an_loop.timers[child]);
  }
  an_timer_put(at, t);
}

static void an_timer_remove(an_task *t) {
  if (!t->timer) return;
  int at = t->timer - 1;
  an_task *last = an_loop.timers[--an_loop.timer_count];
  t->timer = 0;
  if (last != t) an_timer_place(at, last);
}

// ---------- Waiting and stopping ----------

static void an_ready(an_task *t) {
  t->next_ready = NULL;
  if (an_loop.ready) an_loop.ready_last->next_ready = t;
  else an_loop.ready = t;
  an_loop.ready_last = t;
  an_loop.ready_count++;
}

static void an_wake(an_task *t) {
  if (!t->parked) return;
  t->parked = false;
  an_timer_remove(t);
  if (t->net_at) {
    an_task *last = an_loop.nets[--an_loop.net_count];
    an_loop.nets[t->net_at - 1] = last;
    last->net_at = t->net_at;
    t->net_at = 0;
  }
  an_ready(t);
}

// The task and its children stop at their next wait. Waits that may not be broken off end first.
static void an_cancel(an_task *t) {
  if (t->cancelled) return;
  t->cancelled = true;
  for (an_task *c = t->children; c; c = c->brother) an_cancel(c);
  if (t->stoppable) an_wake(t);
}

// Leaves everything the task was doing, and goes back to an_fiber_run.
static _Noreturn void an_quit(void) {
  an_failure = NULL; // its text and object are freed with everything else
  an_failure_object = NULL;
  an_task_now->stopped = true;
  an_task_now->root->memory.untidy = true;
  AN_GO_BACK(an_task_now->base);
}

// an_stop comes here for a mistake inside a request: the whole request ends, and nothing else.
static void an_task_mistake(int line, const char *message) {
  an_root *r = an_task_now->root;
  if (!r->stopped) {
    r->stopped = true;
    r->line = line;
    snprintf(r->message, sizeof r->message, "%s", message);
    an_cancel(r->task);
  }
  an_quit();
}

static void an_stop_if_cancelled(void) {
  an_task *t = an_task_now;
  if (!t->ending && t->cancelled) an_quit();
}

// Gives the other tasks their turn until an_wake or `until` (0: no limit). True when the time was up.
// A stoppable wait does not come back when the task is cancelled, or out of time.
static bool an_park(int64_t until, bool stoppable) {
  an_task *t = an_task_now;
  if (!t) an_stop(0, "Internal mistake: waiting outside a task");
  stoppable = stoppable && !t->ending;
  int64_t deadline = stoppable ? t->root->deadline : 0;
  if (stoppable) an_stop_if_cancelled();
  t->until = deadline && (!until || deadline < until) ? deadline : until;
  t->timed_out = false;
  t->stoppable = stoppable;
  t->parked = true;
  if (t->until) an_timer_place(an_loop.timer_count++, t);
  an_fiber_go(an_loop.fiber);
  t->stoppable = false;
  if (!stoppable) return t->timed_out;
  an_stop_if_cancelled();
  if (deadline && t->timed_out && an_net_ms() >= deadline) {
    t->root->late = true;
    an_stop(0, "This took too long");
  }
  return t->timed_out;
}

#define AN_STEP_US 10000      // so long may tasks with much work hold up the network
#define AN_TURN_US 2000       // of one task that sends much
#define AN_TURN_SHORT_US 250  // the same, when this step has already taken long

// For places where a task can do much without ever waiting, such as sending: the network takes megabytes at
// once, also for a visitor who reads nothing. After a short turn, all others go first.
static void an_give_way(void) {
  an_task *t = an_task_now;
  if (!t || t->ending) return;
  int64_t now = an_net_us();
  if (now - an_loop.turn_at < (now - an_loop.step_at < AN_STEP_US ? AN_TURN_US : AN_TURN_SHORT_US)) return;
  t->next_ready = NULL; // not parked, so nothing else can wake it
  if (an_loop.later) an_loop.later_last->next_ready = t;
  else an_loop.later = t;
  an_loop.later_last = t;
  an_fiber_go(an_loop.fiber);
  an_stop_if_cancelled();
}

static void an_sleep(int64_t ms) {
  int64_t now = an_net_ms();
  an_park(ms <= 0 ? now : ms > INT64_MAX - now ? INT64_MAX : now + ms, true);
}

// Waits until something in `events` can be done, or the other side is gone. 0: the time was up.
static int an_wait_net(an_net s, int events, int64_t until) {
  an_task *t = an_task_now;
  if (!t) an_stop(0, "Internal mistake: waiting outside a task");
  an_stop_if_cancelled();
  t->net = s;
  t->events = (short)events;
  t->seen = 0;
  an_loop.nets[an_loop.net_count++] = t;
  t->net_at = an_loop.net_count;
  an_park(until, true);
  return t->seen;
}

// Says what must be undone if this task stops before an_end_done, for example a database change.
// It may wait. `data` must not be on the stack. NULL when there is not enough memory.
static an_end *an_on_end(void (*run)(void *), void *data) {
  an_end *e = malloc(sizeof *e);
  if (!e) return NULL;
  *e = (an_end){.next = an_task_now->ends, .run = run, .data = data};
  if (e->next) e->next->before = e;
  return an_task_now->ends = e;
}

// No longer needed, or with `run`: do it now. The same task must call this.
static void an_end_done(an_end *e, bool run) {
  void (*undo)(void *) = e->run;
  void *data = e->data;
  if (e->next) e->next->before = e->before;
  if (e->before) e->before->next = e->next;
  else an_task_now->ends = e->next;
  free(e);
  if (run) undo(data);
}

// Changes the time limit of this request, counted from now. 0: no limit.
static void an_time_limit(int ms) { an_task_now->root->deadline = ms ? an_net_ms() + ms : 0; }

// ---------- Running tasks ----------

#define AN_UNDO_MEMORY (16 << 20) // extra, so that undoing works when all memory was used

static __attribute__((noinline)) void an_fiber_run(void) {
  if (!AN_SAVE_PLACE(an_task_now->base)) {
    an_task *t = an_task_now;
    an_stop_if_cancelled();
    t->job->state = t->job->run(t->job->data) ? AN_JOB_OK : AN_JOB_FAILED;
  }
  // After an_quit, also one below here, the task continues at this place.
  an_task *t = an_task_now;
  an_debug_top = NULL;
  if (!t->ending) {
    t->ending = true;
    t->root->memory.most += AN_UNDO_MEMORY;
  }
  while (t->ends) an_end_done(t->ends, true);
  t->root->memory.most -= AN_UNDO_MEMORY;
  t->finished = true;
}

static void __stdcall an_fiber_main(void *unused) {
  (void)unused;
  char *end = an_fiber_stack_end();
  for (;;) {
    an_stack_end = an_task_now->stack_end = end;
    an_fiber_run();
    an_fiber_go(an_loop.fiber);
  }
}

static void an_task_free(an_task *t) {
  if (!t->stopped && !t->big_stack && an_loop.spare_count < AN_SPARE_FIBERS) an_loop.spare[an_loop.spare_count++] = t->fiber;
  else an_fiber_free(t->fiber); // after a mistake: its stack may have grown a lot
  an_loop.tasks--;
  t->root->tasks--;
  free(t);
}

// Records must not belong to the task that happens to run.
static void *an_shared_realloc(void *old, size_t size) {
  an_owner *owner = an_owner_use(NULL);
  void *p = realloc(old, size);
  an_owner_use(owner);
  return p;
}

static bool an_loop_room(int tasks, int source_most) {
  int polls = 1 + tasks + source_most;
  if (tasks > an_loop.room) {
    int room = tasks > 32 ? tasks * 2 : 64;
    an_task **timers = an_shared_realloc(an_loop.timers, (size_t)room * sizeof *timers);
    if (timers) an_loop.timers = timers;
    an_task **nets = timers ? an_shared_realloc(an_loop.nets, (size_t)room * sizeof *nets) : NULL;
    if (!nets) return false;
    an_loop.nets = nets;
    an_loop.room = room;
  }
  if (polls > an_loop.poll_room) {
    polls = 1 + an_loop.room + source_most;
    an_net_wait *list = an_shared_realloc(an_loop.polls, (size_t)polls * sizeof *list);
    if (!list) return false;
    an_loop.polls = list;
    an_loop.poll_room = polls;
  }
  return true;
}

static bool an_loop_start(void) {
  if (an_loop.started) return true;
  an_loop.bell = an_net_bell();
  if (an_loop.bell == AN_NO_NET) return false;
  an_loop.fiber = an_fiber_of_thread(&an_loop.changed_thread);
  if (an_loop.fiber && an_loop_room(1, 0)) return an_loop.started = true;
  if (an_loop.fiber && an_loop.changed_thread) an_fiber_thread_back();
  free(an_loop.timers), free(an_loop.nets), free(an_loop.polls);
  an_net_close(an_loop.bell);
  memset(&an_loop, 0, sizeof an_loop);
  return false;
}

static an_task *an_task_new(an_root *root, an_task *parent, an_job *job) {
  if (!an_loop_room(an_loop.tasks + 1, an_loop.source_most)) return NULL;
  an_task *t = an_shared_realloc(NULL, sizeof *t);
  if (!t) return NULL;
  memset(t, 0, sizeof *t);
  t->big_stack = !parent && root->limits.big_stack;
  if (t->big_stack) t->fiber = an_fiber_new(an_fiber_main, AN_STACK_BIG);
  else t->fiber = an_loop.spare_count ? an_loop.spare[--an_loop.spare_count] : an_fiber_new(an_fiber_main, AN_STACK_SIZE);
  if (!t->fiber) return free(t), NULL;
  t->root = root;
  t->parent = parent;
  t->job = job;
  t->first_failed = t->first_good = -1;
  job->state = AN_JOB_STOPPED;
  an_loop.tasks++;
  root->tasks++;
  return t;
}

// Starts a request or the main task. `done` is called by the loop at the end; then the root and all
// it owns are freed. NULL when there is not enough memory. Limits can be NULL.
static an_root *an_root_start(const an_limits *limits, bool (*run)(void *), void *data, void (*done)(an_root *, void *)) {
  if (!an_loop_start()) return NULL;
  an_root *r = an_shared_realloc(NULL, sizeof *r);
  if (!r) return NULL;
  *r = (an_root){.limits = limits ? *limits : an_limits_normal, .job = {run, data, AN_JOB_STOPPED}, .done = done, .next = an_loop.roots};
  an_owner_start(&r->memory, r->limits.memory);
  r->memory.stop = an_task_mistake;
  r->deadline = r->limits.time_ms ? an_net_ms() + r->limits.time_ms : 0;
  r->task = an_task_new(r, NULL, &r->job);
  if (!r->task) return free(r), NULL;
  if (r->next) r->next->before = r;
  an_loop.roots = r;
  an_ready(r->task);
  return r;
}

static void an_root_finished(an_root *r) {
  if (r->done) r->done(r, r->job.data);
  else if (r->stopped) {
    const char *file = an_file_at(&r->line);
    fprintf(stderr, "Error: %s\n  in %s, line %d\n", r->message, file, r->line);
  }
  if (an_trace.close) an_trace.close(r);
  if (r->next) r->next->before = r->before;
  if (r->before) r->before->next = r->next;
  else an_loop.roots = r->next;
  an_owner_free(&r->memory);
  free(r);
}

static void an_task_finished(an_task *t) {
  an_task *p = t->parent;
  an_root *root = t->root;
  bool failed = t->job->state == AN_JOB_FAILED;
  if (p) {
    an_task **link = &p->children;
    while (*link != t) link = &(*link)->brother;
    *link = t->brother;
    bool good = t->job->state == AN_JOB_OK;
    if (failed && p->first_failed < 0) p->first_failed = (int)(t->job - p->children_jobs);
    else if (good && p->first_good < 0) p->first_good = (int)(t->job - p->children_jobs);
    else failed = good = false;
    if (p->one_is_enough ? good : failed) {
      for (an_task *c = p->children; c; c = c->brother) an_cancel(c);
    }
    if (!--p->left) an_wake(p);
  }
  an_task_free(t);
  if (!p) an_root_finished(root);
}

static void an_task_go(an_task *t) {
  an_owner *owner = an_now;
  char *stack_end = an_stack_end;
  int64_t run_until = an_run_until;
  void *debug = an_debug_top;
  an_debug_top = t->debug;
#ifdef AN_PROFILE
  if (t->debug) an_profile_wait(t->debug, an_net_us() - t->slept_at);
#endif
  an_task_now = t;
  an_now = &t->root->memory;
  an_stack_end = t->stack_end;
  an_loop.turns++;
  an_loop.turn_at = an_net_us();
  an_run_until = t->root->limits.run_ms ? an_net_ms() + t->root->limits.run_ms : 0;
  an_fiber_go(t->fiber);
  t->debug = an_debug_top;
#ifdef AN_PROFILE
  t->slept_at = an_net_us();
#endif
  an_debug_top = debug;
  an_task_now = NULL;
  an_now = owner;
  an_stack_end = stack_end;
  an_run_until = run_until;
  if (t->finished) an_task_finished(t);
}

// Runs the jobs together, and waits until every one has ended. -1: all are done. Otherwise one failed,
// the others were cancelled, and this is the number of the first that failed: see `state` of each.
// With `ms`, all are cancelled when that time is up; *late then says so.
// `one_is_enough`: the first that ends well cancels the others, and this is its number. -1: none did.
static int an_all_within(int count, an_job *jobs, int ms, bool *late, bool one_is_enough) {
  an_task *me = an_task_now, *first = NULL;
  if (!me) an_stop(0, "Internal mistake: starting tasks outside a task");
  an_stop_if_cancelled();
  *late = false;
  if (count > AN_MOST_TASKS - me->root->tasks) an_stop(0, "This started too many things at the same time");
  int made = 0;
  for (an_task *t; made < count && (t = an_task_new(me->root, me, &jobs[count - 1 - made])); made++) t->brother = first, first = t;
  if (made < count) {
    for (an_task *next; first; first = next) next = first->brother, an_task_free(first);
    an_stop(0, "The computer is out of memory");
  }
  me->children = first;
  me->children_jobs = jobs;
  me->left = count;
  me->first_failed = me->first_good = -1;
  me->one_is_enough = one_is_enough;
  for (an_task *t = first; t; t = t->brother) an_ready(t);
  int64_t until = ms > 0 ? an_net_ms() + ms : 0;
  while (me->left)
    if (an_park(*late ? 0 : until, false) && me->left && !*late) {
      *late = true;
      for (an_task *c = me->children; c; c = c->brother) an_cancel(c);
    }
  an_stop_if_cancelled();
  return one_is_enough ? me->first_good : me->first_failed;
}

static int an_all(int count, an_job *jobs) {
  bool late;
  return an_all_within(count, jobs, 0, &late, false);
}

// One call inside `await all(...)`, as the compiler writes it.
typedef struct {
  an_head *fn;     // the short function that makes the call
  void *result;    // where its result goes, on the stack of the task that waits
  an_str *failure; // `an_failure` is only for one task at a time, so each call keeps its own
  an_head *object;
  const char *about;
  bool is_public;
  int line;
} an_call;

static bool an_call_ended(an_call *c) {
  if (!an_failure) return true;
  c->object = an_failure_object;
  an_failure_object = NULL;
  c->failure = an_take_failure();
  c->is_public = an_failure_public;
  c->about = an_failure_about;
  c->line = an_failure_line;
  return false;
}

// Gives the error of the call `first` to the task that waited, and forgets the others. -1: forgets all.
static void an_calls_failed(int count, an_call *calls, int first) {
  for (int i = 0; i < count; i++) if (i != first && calls[i].failure) an_release(calls[i].failure), an_drop(calls[i].object);
  if (first < 0) return;
  an_fail(calls[first].failure, calls[first].is_public, calls[first].line);
  an_failure_about = calls[first].about;
  an_failure_object = calls[first].object;
}

static void an_call_all(int count, an_call *calls, bool (*const *run)(void *)) {
  an_job *jobs = an_get((size_t)count * sizeof *jobs);
  for (int i = 0; i < count; i++) jobs[i] = (an_job){.run = run[i], .data = &calls[i]};
  int first = an_all(count, jobs);
  free(jobs);
  an_calls_failed(count, calls, first);
}

// `await first(...)`. Gives the number of the call that counts, or -1 with `an_failure` when all have failed.
static __attribute__((unused)) int an_call_first(int count, an_call *calls, bool (*const *run)(void *)) {
  an_job *jobs = an_get((size_t)count * sizeof *jobs);
  for (int i = 0; i < count; i++) jobs[i] = (an_job){.run = run[i], .data = &calls[i]};
  bool late;
  int good = an_all_within(count, jobs, 0, &late, true);
  free(jobs);
  an_calls_failed(count, calls, good < 0 ? an_task_now->first_failed : -1);
  return good;
}

// `await within("2 seconds", ...)`. An answer that came at the last moment still counts: its work is done.
static __attribute__((unused)) void an_call_within(an_call *call, bool (*const *run)(void *), int ms, const char *problem, int line) {
  an_job job = {.run = run[0], .data = call};
  bool late;
  an_all_within(1, &job, ms, &late, false);
  if (job.state == AN_JOB_FAILED) an_calls_failed(1, call, 0);
  else if (job.state != AN_JOB_OK) an_fail(an_from_c(problem), false, line);
}

// ---------- Slow work on another thread ----------

// Ends the waiting of the loop. The only function here that other threads may call.
static void an_ring(void) {
  if (!InterlockedExchange(&an_loop.rung, 1)) send(an_loop.bell, "", 1, 0);
}

static unsigned __stdcall an_worker(void *unused) {
  (void)unused;
  an_lock_take(&an_pool.lock);
  for (;;) {
    while (!an_pool.first && !an_pool.ending) {
      an_pool.idle++;
      an_signal_wait(&an_pool.more, &an_pool.lock);
      an_pool.idle--;
    }
    an_work *w = an_pool.first;
    if (!w) break;
    an_pool.first = w->next;
    an_pool.waiting--;
    an_lock_give(&an_pool.lock);
    w->run(w->data);
    an_lock_take(&an_pool.lock);
    w->next = an_pool.finished;
    an_pool.finished = w;
    an_ring();
  }
  an_lock_give(&an_pool.lock);
  return 0;
}

// Runs `run(data)` on another thread, and lets other tasks work until it is done. It cannot be broken
// off, so it needs its own time limit. It must not touch texts, objects, or memory of this thread
// except the bytes in `data`, and must not call an_stop.
static void an_off_thread(void (*run)(void *data), void *data) {
  if (!an_task_now) return run(data);
  an_stop_if_cancelled();
  an_work w = {.run = run, .data = data, .task = an_task_now};
  an_lock_take(&an_pool.lock);
  if (an_pool.waiting >= an_pool.idle && an_pool.count < an_pool_most && an_thread_start(&an_pool.threads[an_pool.count], an_worker)) an_pool.count++;
  bool here = !an_pool.count;
  if (!here) {
    if (an_pool.first) an_pool.last->next = &w;
    else an_pool.first = &w;
    an_pool.last = &w;
    an_pool.waiting++;
    an_signal_one(&an_pool.more);
  }
  an_lock_give(&an_pool.lock);
  if (here) return run(data); // no thread could be started
  while (!w.done) an_park(0, false);
  an_stop_if_cancelled();
}

static void an_pool_collect(void) {
  an_lock_take(&an_pool.lock);
  an_work *w = an_pool.finished;
  an_pool.finished = NULL;
  an_lock_give(&an_pool.lock);
  for (an_work *next; w; w = next) {
    next = w->next; // `w` is on the stack of the task, and gone once it runs
    w->done = true;
    an_wake(w->task);
  }
}

static void an_pool_end(void) { // only when no work is left
  an_lock_take(&an_pool.lock);
  an_pool.ending = true;
  an_signal_all(&an_pool.more);
  an_lock_give(&an_pool.lock);
  for (int i = 0; i < an_pool.count; i++) an_thread_join(an_pool.threads[i]);
  memset(&an_pool, 0, sizeof an_pool);
}

// ---------- The loop ----------

static bool an_source_add(an_source *s) {
  if (!an_loop_start() || !an_loop_room(an_loop.tasks, an_loop.source_most + s->most)) return false;
  an_loop.source_most += s->most;
  s->next = an_loop.sources;
  an_loop.sources = s;
  return true;
}

static void an_source_remove(an_source *s) {
  an_source **link = &an_loop.sources;
  while (*link != s) link = &(*link)->next;
  *link = s->next;
  an_loop.source_most -= s->most;
}

// Waits up to `ms` for something to happen, and runs every task that can go on.
static void an_loop_step(int ms) {
  if (an_task_now) an_stop(0, "Internal mistake: the loop was started inside a task");
  if (!an_loop_start()) an_stop(0, "The network does not work on this computer");
  int64_t now = an_net_ms(), until = now + ms;
  if (an_loop.timer_count && an_loop.timers[0]->until < until) until = an_loop.timers[0]->until;
  an_net_wait *list = an_loop.polls;
  int count = 0, nets = an_loop.net_count;
  list[count++] = (an_net_wait){.fd = an_loop.bell, .events = POLLIN};
  for (int i = 0; i < nets; i++) list[count++] = (an_net_wait){.fd = an_loop.nets[i]->net, .events = an_loop.nets[i]->events};
  for (an_source *s = an_loop.sources; s; s = s->next) count += s->count = s->fill(s, list + count, now, &until);
  if (an_loop.ready || an_loop.later || until < now) until = now;
  void *top = an_debug_top;
  an_debug_top = NULL; // `asaan profile` counts waiting apart
#ifdef AN_PROFILE
  int64_t idle_from = an_net_us();
#endif
  an_net_poll_now(list, count, (int)(until - now));
#ifdef AN_PROFILE
  an_profile_idle(an_net_us() - idle_from);
#endif
  an_debug_top = top;

  if (list[0].revents) {
    char b[8];
    while (recv(an_loop.bell, b, sizeof b, 0) > 0) {}
    InterlockedExchange(&an_loop.rung, 0); // before looking, so that later work rings again
  }
  an_pool_collect();
  for (int i = nets - 1; i >= 0; i--) // backwards, because waking one moves the last one here
    if (list[1 + i].revents) an_loop.nets[i]->seen = list[1 + i].revents, an_wake(an_loop.nets[i]);
  int at = 1 + nets;
  for (an_source *s = an_loop.sources, *next; s; s = next) {
    next = s->next;
    int used = s->count;
    s->seen(s, an_loop.polls + at, used);
    at += used;
  }
  now = an_net_ms();
  while (an_loop.timer_count && an_loop.timers[0]->until <= now) {
    an_loop.timers[0]->timed_out = true;
    an_wake(an_loop.timers[0]);
  }
  an_loop.step_at = an_net_us();
  for (int left = an_loop.ready_count; left; left--) { // tasks that become ready now have to wait for the next step
    an_task *t = an_loop.ready;
    an_loop.ready = t->next_ready;
    an_loop.ready_count--;
    an_task_go(t);
  }
  while (an_loop.later) { // at least one, however much the others had to do
    an_task *t = an_loop.later;
    an_loop.later = t->next_ready;
    an_task_go(t);
    if (an_net_us() - an_loop.step_at >= AN_STEP_US) break;
  }
}

// Cancels what still runs, waits for it, and frees everything. False if something did not end in time.
static bool an_loop_end(int ms) {
  if (!an_loop.started) return true;
  for (an_root *r = an_loop.roots; r; r = r->next) an_cancel(r->task);
  for (int64_t end = an_net_ms() + ms; an_loop.tasks && an_net_ms() < end;) an_loop_step(50);
  if (an_loop.tasks || an_loop.sources) return false;
  an_pool_end();
  while (an_loop.spare_count) an_fiber_free(an_loop.spare[--an_loop.spare_count]);
  an_net_close(an_loop.bell);
  if (an_loop.changed_thread) an_fiber_thread_back();
  free(an_loop.timers), free(an_loop.nets), free(an_loop.polls);
  memset(&an_loop, 0, sizeof an_loop);
  return true;
}

typedef struct { an_job_state state; bool ended; bool (*run)(void *); void *data; } an_main_job;
static bool an_main_run(void *data) { return ((an_main_job *)data)->run(((an_main_job *)data)->data); }
static void an_main_finished(an_root *r, void *data) {
  an_main_job *m = data;
  m->state = r->job.state;
  m->ended = true;
}

// Runs the async main function of a program. In it, a mistake ends the program, as everywhere
// outside requests. False if it failed.
static bool an_run_main(bool (*run)(void *), void *data) {
  an_main_job m = {.run = run, .data = data};
  an_root *r = an_root_start(&(an_limits){.memory = INT64_MAX / 2, .big_stack = true}, an_main_run, &m, an_main_finished);
  if (!r) an_stop(0, "The program could not start its first task");
  r->memory.stop = NULL;
  while (!m.ended) an_loop_step(1000);
  if (!an_loop_end(10000)) an_stop(0, "Some work did not stop in time");
  return m.state == AN_JOB_OK;
}

// Runs one test. A mistake ends only this test, and everything it was using is freed.
static bool an_test_job(void *test) {
  ((void (*)(void))test)();
  an_test_failure();
  an_check_owner(0);
  return true;
}
static void an_test_ended(an_root *r, void *test) {
  (void)test;
  if (!r->stopped) return;
  an_failed_checks++;
  if (an_test_quiet) return;
  an_test_place(r->line);
  printf("stopped with an error: %s\n", r->message);
}
static void an_task_test_once(void (*test)(void), void (*before)(void)) {
  if (before) before();
  an_failed_checks = 0;
  if (!an_root_start(&(an_limits){.memory = INT64_MAX / 2, .big_stack = true}, an_test_job, (void *)test, an_test_ended)) an_stop(0, "The program could not start this test");
  while (an_loop.tasks) an_loop_step(1000);
  an_fakes_end();
}
static void an_run_task_test(const char *name, void (*test)(void)) {
  an_task_test_once(test, NULL);
  an_test_done(name);
}

#pragma GCC diagnostic pop
#endif
