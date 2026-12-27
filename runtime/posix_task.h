// Linux and macOS: sockets, threads and fibers for task.h, with the same names as the part for Windows.
#ifndef AN_POSIX_TASK_H
#define AN_POSIX_TASK_H

typedef int an_net;
typedef struct pollfd an_net_wait;
#define AN_NO_NET (-1)
#define AN_NET_LATER (-2) // nothing can be moved right now

static int64_t an_net_ms(void) { return (int64_t)GetTickCount64(); }

// Finer, for the short turns of tasks.
static int64_t an_net_us(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (int64_t)t.tv_sec * 1000000 + t.tv_nsec / 1000;
}
static void an_net_close(an_net s) { close(s); }
static void an_net_end(an_net s) { shutdown(s, SHUT_WR); } // says that nothing more will be sent

static bool an_net_start(void) {
  static bool started;
  if (started) return true;
  signal(SIGPIPE, SIG_IGN); // a visitor who goes away must not end the program
  struct rlimit limit;
  if (!getrlimit(RLIMIT_NOFILE, &limit) && limit.rlim_cur < 65536) { // each visitor is an open file. Many systems start with 1024
    rlim_t want = limit.rlim_max == RLIM_INFINITY || limit.rlim_max > 65536 ? 65536 : limit.rlim_max;
    for (; want > limit.rlim_cur; want /= 2) { // macOS refuses more than it can really give
      struct rlimit next = {want, limit.rlim_max};
      if (!setrlimit(RLIMIT_NOFILE, &next)) break;
    }
  }
  return started = true;
}

// fetch.h asks in this way why `connect` did not finish at once.
#define WSAGetLastError() errno
#define WSAEWOULDBLOCK EINPROGRESS

static bool an_net_must_wait(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

static int an_net_read(an_net s, char *to, int len) {
  ssize_t n = recv(s, to, (size_t)len, 0);
  return n >= 0 ? (int)n : an_net_must_wait() ? AN_NET_LATER : -1;
}

static int an_net_write(an_net s, const char *from, int64_t len) {
  ssize_t n = send(s, from, len > 65536 ? 65536 : (size_t)len, 0);
  return n >= 0 ? (int)n : an_net_must_wait() ? AN_NET_LATER : -1;
}

// Empty places have a number below 0, and poll skips those.
static void an_net_poll(an_net_wait *list, int count, int ms) {
#ifdef __APPLE__
  // For a connection that waits for nothing, Linux and Windows still tell when it is broken. macOS says nothing then,
  // so a visitor who has left would keep his program running. We ask ourselves, a few times each second.
  static int64_t asked;
  bool silent = false;
  for (int i = 0; i < count; i++) silent |= list[i].fd >= 0 && !list[i].events;
  if (silent) {
    int64_t now = an_net_ms();
    if (now - asked >= 200) {
      asked = now;
      for (int i = 0; i < count; i++) {
        int problem = 0;
        socklen_t size = sizeof problem;
        if (list[i].fd < 0 || list[i].events || getsockopt(list[i].fd, SOL_SOCKET, SO_ERROR, &problem, &size) || !problem) continue;
        for (int k = 0; k < count; k++) list[k].revents = 0;
        list[i].revents = POLLERR; // the others are looked at in the next step
        return;
      }
    }
    if (ms > 200) ms = 200;
  }
#endif
  if (poll(list, (nfds_t)count, ms) >= 0) return;
  bool broken = errno != EINTR;
  for (int i = 0; i < count; i++) list[i].revents = 0;
  if (broken) Sleep(10);
}

// Never holds up the caller, and the program's children do not get it.
static bool an_net_prepare(an_net s) {
#ifdef SO_NOSIGPIPE
  int yes = 1;
  setsockopt(s, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
  int flags = fcntl(s, F_GETFL);
  return flags >= 0 && fcntl(s, F_SETFL, flags | O_NONBLOCK) >= 0 && fcntl(s, F_SETFD, FD_CLOEXEC) >= 0;
}

static an_net an_net_new(int family, int type) {
  an_net s = an_net_start() ? socket(family, type, 0) : AN_NO_NET;
  if (s != AN_NO_NET && !an_net_prepare(s)) close(s), s = AN_NO_NET;
  return s;
}

// A socket that sends to itself. Its only use is to end the waiting of the loop.
static an_net an_net_bell(void) {
#ifdef __ANDROID__ // one without a network, because an app may only use that after asking for it
  an_net u = an_net_new(AF_UNIX, SOCK_DGRAM);
  struct sockaddr_un own = {.sun_family = AF_UNIX};
  socklen_t len = sizeof own.sun_family; // the system gives it a name
  if (u == AN_NO_NET) return u;
  if (!bind(u, (struct sockaddr *)&own, len) && (len = sizeof own, !getsockname(u, (struct sockaddr *)&own, &len)) && !connect(u, (struct sockaddr *)&own, len)) return u;
  close(u);
  return AN_NO_NET;
#endif
  an_net s = an_net_new(AF_INET, SOCK_DGRAM);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  socklen_t size = sizeof at;
  if (s == AN_NO_NET) return s;
  if (!bind(s, (struct sockaddr *)&at, sizeof at) && !getsockname(s, (struct sockaddr *)&at, &size) && !connect(s, (struct sockaddr *)&at, sizeof at)) return s;
  close(s);
  return AN_NO_NET;
}

// ---------- Threads ----------

// Memory full of zeros must be a lock that is ready, as on Windows. That is not so on macOS, so each one is
// prepared when it is used first. A signal is only used while its lock is taken.
typedef struct { int state; pthread_mutex_t real; } an_lock; // 0: new, 1: being prepared, 2: ready
typedef struct { bool ready; pthread_cond_t real; } an_signal;
typedef pthread_t an_thread;

static void an_lock_take(an_lock *l) {
  while (__atomic_load_n(&l->state, __ATOMIC_ACQUIRE) != 2) {
    int is_new = 0;
    if (__atomic_compare_exchange_n(&l->state, &is_new, 1, false, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) {
      pthread_mutex_init(&l->real, NULL);
      __atomic_store_n(&l->state, 2, __ATOMIC_RELEASE);
    } else Sleep(1);
  }
  pthread_mutex_lock(&l->real);
}
static void an_lock_give(an_lock *l) { pthread_mutex_unlock(&l->real); }

static pthread_cond_t *an_signal_real(an_signal *s) {
  if (!s->ready) pthread_cond_init(&s->real, NULL), s->ready = true;
  return &s->real;
}
static void an_signal_wait(an_signal *s, an_lock *l) { pthread_cond_wait(an_signal_real(s), &l->real); }
static void an_signal_one(an_signal *s) { pthread_cond_signal(an_signal_real(s)); }
static void an_signal_all(an_signal *s) { pthread_cond_broadcast(an_signal_real(s)); }

static void *an_thread_main(void *run) {
  ((unsigned (*)(void *))run)(NULL);
  return NULL;
}
static bool an_thread_start(an_thread *t, unsigned (*run)(void *)) {
  pthread_attr_t how;
  sigset_t none, before;
  sigemptyset(&none);
  sigaddset(&none, SIGINT), sigaddset(&none, SIGTERM), sigaddset(&none, SIGHUP); // those are for the main thread
  pthread_attr_init(&how);
  pthread_attr_setstacksize(&how, 4 << 20);
  pthread_sigmask(SIG_BLOCK, &none, &before);
  bool ok = !pthread_create(t, &how, an_thread_main, (void *)run);
  pthread_sigmask(SIG_SETMASK, &before, NULL);
  pthread_attr_destroy(&how);
  return ok;
}
static void an_thread_join(an_thread t) { pthread_join(t, NULL); }

// ---------- Fibers ----------

#define AN_STACK_SIZE (1 << 20)
#define AN_STACK_BIG (64 << 20) // for the main task and tests, as big as the stack of a program without tasks
#define AN_STACK_SPARE (96 << 10) // below the limit, for the C code that does not check
#define AN_STACK_GUARD (64 << 10) // cannot be used at all, so going too far is noticed

#if defined(__SANITIZE_ADDRESS__)
#define AN_CHECKED_STACKS
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
#define AN_CHECKED_STACKS
#endif
#endif
#ifdef AN_CHECKED_STACKS // the checks of the C compiler must know about each change of stack
void __sanitizer_start_switch_fiber(void **save, const void *bottom, size_t size);
void __sanitizer_finish_switch_fiber(void *save, const void **bottom, size_t *size);
#endif

typedef struct {
  void *at;    // where its stack was when it stopped running
  char *stack; // NULL for the thread itself
  size_t size;
  void (*run)(void *);
  void *checks;
  const void *bottom; // of the stack, for the checks
  size_t room;
} an_fiber;

static an_fiber *an_fiber_now, *an_fiber_before;

// Keeps the registers that a C function must not change on the old stack, and takes those of the new one.
void an_fiber_swap(void **from, void *to) __asm__("an_fiber_swap");
#if defined(__x86_64__)
#define AN_FIBER_SAVED 72 // bytes on a new stack, with the address where it starts
__asm__(".text\n.globl an_fiber_swap\nan_fiber_swap:\n"
        "pushq %rbp\npushq %rbx\npushq %r12\npushq %r13\npushq %r14\npushq %r15\nsubq $8, %rsp\nstmxcsr (%rsp)\nfnstcw 4(%rsp)\n"
        "movq %rsp, (%rdi)\nmovq %rsi, %rsp\n"
        "ldmxcsr (%rsp)\nfldcw 4(%rsp)\naddq $8, %rsp\npopq %r15\npopq %r14\npopq %r13\npopq %r12\npopq %rbx\npopq %rbp\nret\n");
#elif defined(__aarch64__)
#define AN_FIBER_SAVED 160
__asm__(".text\n.globl an_fiber_swap\n.p2align 2\nan_fiber_swap:\n"
        "sub sp, sp, #160\nstp x19, x20, [sp, #0]\nstp x21, x22, [sp, #16]\nstp x23, x24, [sp, #32]\nstp x25, x26, [sp, #48]\nstp x27, x28, [sp, #64]\n"
        "stp x29, x30, [sp, #80]\nstp d8, d9, [sp, #96]\nstp d10, d11, [sp, #112]\nstp d12, d13, [sp, #128]\nstp d14, d15, [sp, #144]\n"
        "mov x9, sp\nstr x9, [x0]\nmov sp, x1\n"
        "ldp x19, x20, [sp, #0]\nldp x21, x22, [sp, #16]\nldp x23, x24, [sp, #32]\nldp x25, x26, [sp, #48]\nldp x27, x28, [sp, #64]\n"
        "ldp x29, x30, [sp, #80]\nldp d8, d9, [sp, #96]\nldp d10, d11, [sp, #112]\nldp d12, d13, [sp, #128]\nldp d14, d15, [sp, #144]\n"
        "add sp, sp, #160\nret\n");
#else
#error "Asaan knows only Intel, AMD and ARM processors with 64 bits"
#endif

static void an_fiber_arrived(void) {
#ifdef AN_CHECKED_STACKS
  __sanitizer_finish_switch_fiber(an_fiber_now->checks, &an_fiber_before->bottom, &an_fiber_before->room);
#endif
}

static __attribute__((noinline)) void an_fiber_go(void *fiber) {
  an_fiber *old = an_fiber_now, *next = fiber;
  an_fiber_before = old;
  an_fiber_now = next;
#ifdef AN_CHECKED_STACKS
  __sanitizer_start_switch_fiber(&old->checks, next->bottom, next->room);
#endif
  an_fiber_swap(&old->at, next->at);
  an_fiber_arrived();
}

static void an_fiber_first(void) {
  an_fiber_arrived();
  an_fiber_now->run(NULL); // never comes back
  abort();
}

static void *an_fiber_new(void (*run)(void *), size_t stack) {
  an_owner *owner = an_owner_use(NULL);
  an_fiber *f = calloc(1, sizeof *f);
  an_owner_use(owner);
  if (!f) return NULL;
  f->size = stack + AN_STACK_GUARD;
  void *memory = mmap(NULL, f->size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0); // real memory only for what is used
  if (memory == MAP_FAILED) return free(f), NULL;
  f->stack = memory;
  mprotect(f->stack, AN_STACK_GUARD, PROT_NONE);
  f->run = run;
  f->bottom = f->stack + AN_STACK_GUARD;
  f->room = stack;
  char *at = f->stack + f->size - 16 - AN_FIBER_SAVED;
  void (*first)(void) = an_fiber_first;
#if defined(__x86_64__)
  // The numbers above fit so that a function starts 8 bytes away from a multiple of 16, as after a call.
  uint32_t modes[2] = {0x1F80, 0x037F}; // the normal way to calculate with decimals
  memcpy(at, modes, 8);
  memcpy(at + 56, &first, 8);
#else
  memcpy(at + 88, &first, 8); // x30, the address to go back to
#endif
  f->at = at;
  return f;
}

static void an_fiber_free(void *fiber) {
  an_fiber *f = fiber;
#ifdef AN_CHECKED_STACKS
  void __asan_unpoison_memory_region(void const volatile *, size_t);
  __asan_unpoison_memory_region(f->stack + AN_STACK_GUARD, f->size - AN_STACK_GUARD);
#endif
  munmap(f->stack, f->size);
  free(f);
}

static void *an_fiber_of_thread(bool *changed) {
  static an_fiber thread;
  if ((*changed = !an_fiber_now)) thread = (an_fiber){0}, an_fiber_now = &thread;
  return an_fiber_now;
}
static void an_fiber_thread_back(void) { an_fiber_now = NULL; }

// Gives the lowest address that program code may use.
static char *an_fiber_stack_end(void) { return an_fiber_now->stack + AN_STACK_GUARD + AN_STACK_SPARE; }

#define AN_SAVE_PLACE(place) _setjmp(place)
#define AN_GO_BACK(place) _longjmp(place, 1)
#endif
