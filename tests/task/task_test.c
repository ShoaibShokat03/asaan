// Tests for runtime/task.h: waiting, `all`, cancelling, limits, mistakes, workers and memory.
// task_test            all tests
// task_test deep|main  programs that must stop with an error; started by the test itself
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../json/memory.h"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#pragma GCC diagnostic ignored "-Winfinite-recursion" // on purpose
#include "../../runtime/task.h"
#ifndef _WIN32
#include "../port/names.h"
#endif

#define NOTHING_LEFT() CHECK(live_blocks == 0 && an_live_texts == 0)
#define MESSAGE_IS(want) (!strcmp(last.message, want) || (printf("  message: %s\n", last.message), false))

static struct { an_job_state state; bool stopped, late, ended; int line; int64_t bytes; char message[200]; } last;
static void ended(an_root *r, void *data) {
  (void)data;
  last.state = r->job.state, last.stopped = r->stopped, last.late = r->late, last.line = r->line, last.ended = true, last.bytes = r->memory.bytes;
  snprintf(last.message, sizeof last.message, "%s", r->message);
}

// Runs one request until its end. Gives how long that took.
static int go(const an_limits *limits, bool (*run)(void *), void *data) {
  memset(&last, 0, sizeof last);
  int64_t start = an_net_ms();
  if (!an_root_start(limits, run, data, ended)) return -1;
  while (!last.ended) an_loop_step(1000);
  return (int)(an_net_ms() - start);
}

static void end(int line) {
  checks++;
  if (!an_loop_end(3000) || live_blocks || an_live_texts) failures++, printf("FAIL line %d: %ld blocks, %lld texts left\n", line, live_blocks, (long long)an_live_texts);
}

static int undone, order[8];
static void undo(void *data) { order[undone++ & 7] = (int)(intptr_t)data; }
static void undo_slowly(void *data) { an_sleep(30), undo(data); }

// ---------- Time ----------

static int naps_done, naps_wrong;
static bool nap(void *data) {
  int ms = (int)(intptr_t)data;
  int64_t start = an_net_ms();
  an_str *s = an_text_int(ms);
  an_sleep(ms);
  int64_t took = an_net_ms() - start;
  if (took < ms - 16) naps_wrong++;
  an_release(s);
  naps_done++;
  return true;
}
static bool nap_fail(void *data) { nap(data); return false; }

static bool many_naps(void *data) {
  int n = (int)(intptr_t)data;
  an_job *jobs = malloc((size_t)n * sizeof *jobs);
  for (int i = 0; i < n; i++) jobs[i] = (an_job){nap, (void *)(intptr_t)(i % 97), 0};
  bool ok = an_all(n, jobs) == -1;
  for (int i = 0; i < n; i++) ok = ok && jobs[i].state == AN_JOB_OK;
  free(jobs);
  return ok;
}

static void test_time(void) {
  int took = go(NULL, nap, (void *)100);
  CHECK(took >= 84 && took < 250 && last.state == AN_JOB_OK && !last.stopped);
  for (int round = 0; round < 3; round++) {
    naps_done = naps_wrong = 0;
    took = go(NULL, many_naps, (void *)5000);
    CHECK(last.state == AN_JOB_OK && naps_done == 5000 && !naps_wrong);
  }
  printf("5000 tasks together, waiting up to 96 ms: %d ms\n", took);
  end(__LINE__);
  // Waiting must not use the processor.
  FILETIME a, b, kernel[2], user[2];
  GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel[0], &user[0]);
  go(NULL, nap, (void *)700);
  GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel[1], &user[1]);
  int64_t busy = ((int64_t)(kernel[1].dwLowDateTime - kernel[0].dwLowDateTime) + (user[1].dwLowDateTime - user[0].dwLowDateTime)) / 10000;
  CHECK(busy < 60);
  end(__LINE__);
}

// ---------- all, failing and cancelling ----------

static bool fail_first(void *data) {
  int64_t start = an_net_ms();
  an_job jobs[4] = {{nap, (void *)3000, 0}, {nap_fail, (void *)200, 0}, {nap_fail, (void *)40, 0}, {nap, (void *)1, 0}};
  CHECK(an_all(4, jobs) == 2);
  CHECK(jobs[0].state == AN_JOB_STOPPED && jobs[1].state == AN_JOB_STOPPED && jobs[2].state == AN_JOB_FAILED && jobs[3].state == AN_JOB_OK);
  CHECK(an_net_ms() - start < 200);
  CHECK(an_all(0, jobs) == -1);
  an_sleep(10); // this task goes on normally
  *(int *)data = 7;
  return true;
}

static bool in_time(void *data) {
  (void)data;
  bool late;
  an_job slow = {nap, (void *)3000, 0}, quick = {nap, (void *)1, 0};
  int64_t start = an_net_ms();
  an_all_within(1, &slow, 50, &late);
  CHECK(late && slow.state == AN_JOB_STOPPED && an_net_ms() - start < 200);
  CHECK(an_all_within(1, &quick, 1000, &late) == -1 && !late && quick.state == AN_JOB_OK);
  return true;
}

static bool change_and_wait(void *data) { // like an open database change
  an_on_end(undo, data);
  an_end *e = an_on_end(undo, (void *)99);
  an_on_end(undo_slowly, (void *)((intptr_t)data + 1));
  an_end_done(e, false);
  an_str *lost = an_text_int(123456);
  an_sleep(5000);
  an_release(lost);
  undone = 1000; // must never happen
  return true;
}
static bool deep_cancel(void *data) {
  an_job inner[2] = {{change_and_wait, data, 0}, {nap, (void *)4000, 0}};
  an_all(2, inner);
  undone = 1000;
  return true;
}
static bool cancel_tree(void *data) {
  (void)data;
  an_job jobs[2] = {{deep_cancel, (void *)1, 0}, {nap_fail, (void *)30, 0}};
  CHECK(an_all(2, jobs) == 1 && jobs[0].state == AN_JOB_STOPPED);
  CHECK(undone == 2 && order[0] == 2 && order[1] == 1); // last one first, and before `all` comes back
  return true;
}

static void test_all(void) {
  int seen = 0;
  go(NULL, fail_first, &seen);
  CHECK(seen == 7 && last.state == AN_JOB_OK);
  go(NULL, in_time, NULL);
  CHECK(last.state == AN_JOB_OK);
  undone = 0;
  go(NULL, cancel_tree, NULL);
  CHECK(last.state == AN_JOB_OK && !last.stopped);
  end(__LINE__);
  // Cancelled from outside, before and after its first step.
  for (int steps = 0; steps < 3; steps++) {
    undone = 0;
    memset(&last, 0, sizeof last);
    an_root *r = an_root_start(NULL, change_and_wait, (void *)1, ended);
    for (int i = 0; i < steps; i++) an_loop_step(1);
    an_cancel(r->task);
    int64_t start = an_net_ms();
    while (!last.ended) an_loop_step(1000);
    CHECK(last.state == AN_JOB_STOPPED && !last.stopped && an_net_ms() - start < 200 && undone == (steps ? 2 : 0));
  }
  // The loop ends with work still open.
  for (int i = 0; i < 50; i++) an_root_start(NULL, deep_cancel, (void *)1, ended);
  an_loop_step(1), an_loop_step(1);
  end(__LINE__);
}

// ---------- Mistakes and limits ----------

static int64_t zero;
static bool divide(void *data) {
  an_str *a = an_from_c("lost"), *b = an_from_c("lost too");
  void *raw = calloc(100, 10);
  raw = realloc(raw, 5000);
  an_on_end(undo_slowly, (void *)5);
  if (data) an_sleep((int)(intptr_t)data);
  int64_t n = an_div(1, zero, 42);
  undone = 1000;
  an_release(a), an_release(b), free(raw);
  return n > 0;
}

#pragma GCC diagnostic ignored "-Winfinite-recursion" // on purpose: the limits must stop it
static int64_t __attribute__((noinline)) forever(int64_t n) {
  an_enter(17);
  volatile char use[200];
  use[n & 127] = 1;
  return forever(n + 1) + use[5];
}
static bool too_deep(void *data) { (void)data; return forever(0) > 0; }

static bool eat(void *data) {
  an_str *s = an_from_c("0123456789");
  for (;;) {
    an_str *t = an_join(2, (an_str *[]){s, s});
    if (!data) an_release(s);
    s = t;
  }
  return true;
}
static bool eat_plain(void *data) { // modules get NULL, and can say so in their own way
  void *p = NULL, *q;
  int64_t size = 1000;
  while ((q = realloc(p, (size_t)size))) p = q, size *= 2;
  CHECK(size > (4 << 20) && size < (16 << 20) && !malloc(SIZE_MAX) && !calloc(SIZE_MAX, 2));
  free(p);
  CHECK((q = malloc(1000)) != NULL);
  free(q);
  *(bool *)data = true;
  return true;
}
static void undo_with_memory(void *data) {
  an_str *s = an_new_text(1 << 20);
  undo(data);
  an_release(s);
}
static bool eat_and_undo(void *data) { an_on_end(undo_with_memory, (void *)3); return eat(data); }

static bool spin(void *data) { (void)data; for (;;) an_tick(9); return true; }
static bool wait_forever(void *data) { (void)data; an_on_end(undo_slowly, (void *)4); for (;;) an_sleep(20); return true; }
static void undo_badly(void *data) { undo(data); an_div(1, zero, 1); }
static bool bad_undo(void *data) { (void)data; an_on_end(undo, (void *)1); an_on_end(undo_badly, (void *)2); return true; }
static bool child_mistake(void *data) {
  (void)data;
  an_on_end(undo, (void *)8);
  an_job jobs[3] = {{change_and_wait, (void *)1, 0}, {divide, (void *)30, 0}, {nap, (void *)3000, 0}};
  an_all(3, jobs);
  undone = 1000;
  return true;
}
static bool too_many(void *data) { (void)data; static an_job jobs[AN_MOST_TASKS]; an_all(AN_MOST_TASKS, jobs); return true; }

static void test_mistakes(void) {
  undone = 0;
  go(NULL, divide, NULL);
  CHECK(last.state == AN_JOB_STOPPED && last.stopped && !last.late && last.line == 42 && MESSAGE_IS("Cannot divide by zero") && undone == 1 && last.bytes > 5000);
  CHECK(an_live_texts == 0);
  go(NULL, too_deep, NULL);
  CHECK(last.stopped && last.line == 17 && MESSAGE_IS("A function called itself too many times"));
  an_limits l = {.memory = 8 << 20, .time_ms = 200, .run_ms = 100};
  int64_t before = an_live_texts;
  go(&l, eat, NULL);
  CHECK(last.stopped && MESSAGE_IS("This used too much memory") && last.bytes <= l.memory && an_live_texts == before);
  go(&l, eat, &l);
  CHECK(last.stopped && MESSAGE_IS("This used too much memory") && an_live_texts == before);
  bool did = false;
  go(&l, eat_plain, &did);
  CHECK(did && last.state == AN_JOB_OK);
  undone = 0;
  go(&l, eat_and_undo, NULL);
  CHECK(undone == 1 && order[0] == 3);
  int took = go(&l, spin, NULL);
  CHECK(last.stopped && last.line == 9 && took >= 84 && took < 300 && MESSAGE_IS("This ran too long without a pause"));
  undone = 0;
  took = go(&l, wait_forever, NULL);
  CHECK(last.stopped && last.late && undone == 1 && took >= 184 && took < 400 && MESSAGE_IS("This took too long"));
  undone = 0;
  go(NULL, bad_undo, NULL);
  CHECK(undone == 2 && order[0] == 2 && order[1] == 1);
  undone = 0;
  go(NULL, child_mistake, NULL);
  CHECK(last.stopped && last.line == 42 && undone == 4 && order[3] == 8);
  go(NULL, too_many, NULL);
  CHECK(last.stopped);
  end(__LINE__);
  // Many mistakes next to others who go on.
  naps_done = naps_wrong = undone = 0;
  for (int i = 0; i < 1000; i++) {
    CHECK(an_root_start(NULL, i % 4 == 0 ? divide : i % 4 == 1 ? too_deep : nap, (void *)(intptr_t)(i % 50), ended));
    if (i % 100 == 0) an_loop_step(1);
  }
  for (int64_t stop = an_net_ms() + 5000; an_loop.tasks && an_net_ms() < stop;) an_loop_step(50);
  CHECK(naps_done == 500 && !naps_wrong && undone == 250);
  end(__LINE__);
}

// Every request for memory by the tasks themselves fails once.
static bool small_all(void *data) {
  (void)data;
  an_job jobs[3] = {{nap, (void *)1, 0}, {nap, (void *)0, 0}, {nap, (void *)2, 0}};
  an_end *e = an_on_end(undo, NULL);
  if (!e) return false;
  bool ok = an_all(3, jobs) == -1;
  an_end_done(e, false);
  return ok;
}
static void test_no_memory(void) {
  bool ok = false;
  long n = 0;
  for (; !ok && n < 200; n++) {
    fail_in = n;
    int took = go(NULL, small_all, NULL);
    ok = fail_in >= 0;
    fail_in = -1;
    CHECK(ok ? last.state == AN_JOB_OK : took < 0 || last.state != AN_JOB_OK);
    end(__LINE__);
  }
  CHECK(ok && n > 5);
}

// ---------- Workers ----------

typedef struct { int ms, result; DWORD thread; } slow_work;
static void work(void *data) {
  slow_work *w = data;
  Sleep((DWORD)w->ms);
  static SRWLOCK one = SRWLOCK_INIT; // memory.h counts without a lock
  AcquireSRWLockExclusive(&one);
  void *p = malloc(100), *q = realloc(p, 1 << 20); // memory without an owner
  free(q);
  ReleaseSRWLockExclusive(&one);
  w->thread = GetCurrentThreadId();
  w->result++;
}
static bool use_worker(void *data) {
  slow_work *w = data;
  an_off_thread(work, w);
  return w->result == 1 && w->thread != GetCurrentThreadId();
}
static bool work_and_naps(void *data) {
  (void)data;
  slow_work w[40];
  an_job jobs[41];
  for (int i = 0; i < 40; i++) w[i] = (slow_work){20, 0, 0}, jobs[i] = (an_job){use_worker, &w[i], 0};
  jobs[40] = (an_job){nap, (void *)10, 0};
  int64_t start = an_net_ms();
  CHECK(an_all(41, jobs) == -1);
  int took = (int)(an_net_ms() - start);
  CHECK(took >= 80 && took < 500); // 40 times 20 ms by 8 workers
  return true;
}
static bool cancel_worker(void *data) {
  slow_work *w = data;
  an_job jobs[2] = {{use_worker, w, 0}, {nap_fail, (void *)10, 0}};
  CHECK(an_all(2, jobs) == 1 && jobs[0].state == AN_JOB_STOPPED && w->result == 1); // its data stayed alive until it was done
  return true;
}
static void test_workers(void) {
  go(NULL, work_and_naps, NULL);
  CHECK(last.state == AN_JOB_OK);
  slow_work w = {100, 0, 0};
  go(NULL, cancel_worker, &w);
  CHECK(last.state == AN_JOB_OK);
  slow_work quick[200] = {0};
  for (int i = 0; i < 200; i++) an_root_start(NULL, use_worker, &quick[i], ended);
  while (an_loop.tasks) an_loop_step(1000);
  int fine = 0;
  for (int i = 0; i < 200; i++) fine += quick[i].result == 1;
  CHECK(fine == 200);
  end(__LINE__);
}

// ---------- Sockets ----------

typedef struct { an_net from, to; int got; } line_test;
static bool reader(void *data) {
  line_test *t = data;
  char b[4000];
  for (;;) {
    int n = an_net_read(t->from, b, sizeof b);
    if (n == AN_NET_LATER) { an_wait_net(t->from, POLLIN, 0); continue; }
    if (n <= 0) return n == 0;
    t->got += n;
  }
}
static bool writer(void *data) {
  line_test *t = data;
  char *b = malloc(100000);
  memset(b, 'x', 100000);
  for (int left = 3000000; left;) {
    int n = an_net_write(t->to, b, left < 100000 ? left : 100000);
    if (n == AN_NET_LATER) { an_wait_net(t->to, POLLOUT, 0); continue; }
    if (n < 0) return false;
    left -= n;
  }
  free(b);
  an_net_end(t->to);
  return true;
}
static bool sockets(void *data) {
  (void)data;
  an_net l = an_net_new(AF_INET, SOCK_STREAM), c = an_net_new(AF_INET, SOCK_STREAM);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  int size = sizeof at;
  CHECK(!bind(l, (struct sockaddr *)&at, sizeof at) && !listen(l, 5) && !getsockname(l, (struct sockaddr *)&at, &size));
  int64_t start = an_net_ms();
  CHECK(!an_wait_net(l, POLLIN, start + 60) && an_net_ms() - start >= 44);
  connect(c, (struct sockaddr *)&at, sizeof at);
  CHECK(an_wait_net(l, POLLIN, start + 5000) & POLLIN);
  an_net s = accept(l, NULL, NULL);
  u_long on = 1;
  ioctlsocket(s, FIONBIO, &on);
  CHECK(an_wait_net(c, POLLOUT, 0) & POLLOUT);
  line_test t = {s, c, 0};
  an_job jobs[2] = {{reader, &t, 0}, {writer, &t, 0}};
  CHECK(an_all(2, jobs) == -1 && t.got == 3000000);
  // A cancelled wait for a socket.
  t.from = c;
  an_job stop[2] = {{reader, &t, 0}, {nap_fail, (void *)20, 0}};
  CHECK(an_all(2, stop) == 1 && stop[0].state == AN_JOB_STOPPED);
  an_net_close(l), an_net_close(c), an_net_close(s);
  return true;
}

// ---------- The main task, and programs that must stop ----------

static bool main_task(void *data) {
  an_str *s = an_from_c("main");
  an_job jobs[2] = {{nap, (void *)5, 0}, {nap, (void *)6, 0}};
  *(int *)data = an_all(2, jobs);
  an_release(s);
  return true;
}
static bool main_mistake(void *data) { (void)data; an_sleep(5); return an_div(1, zero, 77) > 0; }
static int __attribute__((noinline)) c_too_deep(volatile int n) { volatile char b[3000]; b[n % 3000] = 1; return c_too_deep(n + 1) + b[7]; }
static bool main_deep(void *data) { (void)data; return c_too_deep(0) > 0; }

static void stops_with(const char *what, const char *want) {
  char self[MAX_PATH], command[MAX_PATH + 40], text[1000] = "";
  GetModuleFileNameA(NULL, self, sizeof self);
#ifdef _WIN32
  snprintf(command, sizeof command, "\"\"%s\" %s 2>&1\"", self, what);
#else
  snprintf(command, sizeof command, "'%s' %s 2>&1", self, what);
#endif
  FILE *f = _popen(command, "rb");
  size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
  text[n] = 0;
  int code = f ? _pclose(f) : -1;
  checks++;
  if (code != 1 || !strstr(text, want)) failures++, printf("FAIL %s: exit %d, %s\n", what, code, text);
}

static long handles(void) { DWORD n = 0; GetProcessHandleCount(GetCurrentProcess(), &n); return (long)n; }

int main(int argc, char **argv) {
  an_start("task_test.c");
  if (argc > 1) return an_run_main(strcmp(argv[1], "deep") ? main_mistake : main_deep, NULL) ? 0 : 9;
  long before = 0;
  for (int round = 0; round < 3; round++) { // Windows opens some handles once, and keeps them
    if (round == 1) before = handles();
    test_time();
    test_all();
    test_mistakes();
    test_no_memory();
    test_workers();
    go(NULL, sockets, NULL);
    CHECK(last.state == AN_JOB_OK);
    end(__LINE__);
    int result = 5;
    CHECK(an_run_main(main_task, &result) && result == -1);
    NOTHING_LEFT();
  }
  printf("open handles: %ld before, %ld after\n", before, handles());
  CHECK(handles() <= before);
  stops_with("main", "Error: Cannot divide by zero\n  in task_test.c, line 77");
  stops_with("deep", "A function called itself too many times");
  printf("task: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
