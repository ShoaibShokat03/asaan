// The runtime: code that is placed inside every finished program.
#ifndef AN_RUNTIME_H
#define AN_RUNTIME_H
#if !defined(_WIN32) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE 1 // must come before every header of the system
#endif
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <malloc.h> // must be read before `malloc` gets a new meaning, below
#define AN_SYSTEM "Windows" // in messages
#else
#include "posix.h"
#endif
#include "dates.h"

static const char *an_file; // the name of the program's source file
static const char *const *an_files; // all source files, when there are more
static bool an_check_memory; // set by the compiler's own tests, to find memory that was never freed

// ---------- Who owns the memory ----------
// While a task runs, `an_now` is the owner of all memory it asks for. When a web request ends, also by a
// mistake, everything it still owns is freed. Outside tasks `an_now` is NULL. A program without tasks
// is made with AN_NO_OWNERS, and then pays nothing for this.

struct an_head;
typedef struct {
  struct an_head **items;
  size_t count, cap;
} an_stack;

typedef struct { // see "Freeing"
  an_stack roots, work, garbage;
  struct an_head *pending;
  bool freeing;
  size_t seen;  // how many objects the last an_collect looked at
  size_t limit; // how many objects wait before an_collect looks at them
} an_cleaner;

typedef struct an_block { // stands in front of every block of memory; 32 bytes, so the block stays aligned
  struct an_block *before, *next;
  struct an_owner *owner;
  size_t size;
} an_block;

typedef struct an_owner {
  an_block blocks;           // a ring; this one is only its start
  int64_t bytes, most, texts, live[12];
  an_cleaner cleaner;
  void *visit;               // the web request that this is for, or NULL
  const char *work;          // the name of the job that this is for, or NULL
  int browser_line;          // see values.h
  bool untidy;               // a task was broken off, so not everything was given back
  void (*stop)(int line, const char *message); // never returns. NULL: a mistake ends the program
} an_owner;

static an_cleaner an_main_cleaner = {.limit = 10000};
#ifdef AN_NO_OWNERS
#define an_now ((an_owner *)NULL)
#define an_owner_of(p) ((an_owner *)NULL)
#define an_text_memory(size) malloc(size)
#else
static an_owner *an_now;
#define an_owner_of(p) (((an_block *)(p) - 1)->owner)
#endif
static char *an_stack_end;    // functions may not use the stack below this. NULL: not checked
static int64_t an_run_until;  // when code that never waits must stop. 0: never
static unsigned an_ticks;
#ifdef _WIN32
__declspec(dllimport) unsigned long __stdcall GetCurrentThreadId(void);
__declspec(dllimport) unsigned long long __stdcall GetTickCount64(void);
static unsigned long an_main_thread; // 0 until an_start
#ifdef __x86_64__ // every piece of memory asks this, so without a call: the address of what Windows keeps about this thread
static void *an_main_place;
static inline void *an_thread_place(void) {
  void *p;
  __asm__("movq %%gs:0x30, %0" : "=r"(p));
  return p;
}
static inline bool an_on_main(void) { return an_thread_place() == an_main_place || !an_main_thread; }
#else
static bool an_on_main(void) { return !an_main_thread || GetCurrentThreadId() == an_main_thread; }
#endif
#endif

// ---------- Stopping with an error ----------

#ifdef _WIN32
static void *an_test_end[5]; // where to go on when a test stops
#define AN_TEST_PLACE() __builtin_setjmp(an_test_end)
#define AN_TEST_LEAVE() __builtin_longjmp(an_test_end, 1)
#else
static jmp_buf an_test_end;
#define AN_TEST_PLACE() _setjmp(an_test_end)
#define AN_TEST_LEAVE() _longjmp(an_test_end, 1)
#endif
static bool an_in_test, an_test_stopped, an_test_quiet; // quiet: a try of tries.h, which prints nothing

__attribute__((unused)) static void *an_debug_top; // the function that runs now, of this task. Only with `asaan debug`, see debug.h
static void (*an_on_stop)(int line, const char *message);

// A line number also says in which file it is. Gives the file, and leaves only the line.
static const char *an_file_at(int *line) {
  int file = *line >> 21;
  *line &= (1 << 21) - 1;
  return file ? an_files[file] : an_file;
}

static void an_test_place(int line) {
  const char *file = an_file_at(&line);
  if (file == an_file) printf("  line %d: ", line);
  else printf("  %s, line %d: ", file, line);
}

static _Noreturn __attribute__((cold, noinline)) void an_stop(int line, const char *message) {
  if (an_on_stop) an_on_stop(line, message);
  if (an_now && an_now->stop && an_on_main()) an_now->stop(line, message);
  if (an_in_test && line) {
    if (!an_test_quiet) an_test_place(line), printf("stopped with an error: %s\n", message);
    AN_TEST_LEAVE();
  }
  fflush(stdout);
  const char *file = an_file_at(&line);
  if (line) fprintf(stderr, "Error: %s\n  in %s, line %d\n", message, file, line);
  else fprintf(stderr, "Error: %s\n  in %s\n", message, file);
  exit(1);
}

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
__declspec(dllimport) int __stdcall SetConsoleOutputCP(unsigned);
__declspec(dllimport) unsigned __stdcall GetConsoleOutputCP(void);
__declspec(dllimport) int __stdcall SetThreadStackGuarantee(unsigned long *);
__declspec(dllimport) void *__stdcall SetUnhandledExceptionFilter(void *);
__declspec(dllimport) unsigned char __stdcall SystemFunction036(void *, unsigned long); // random bytes
static unsigned an_old_code_page;
static void an_restore_console(void) { if (an_old_code_page) SetConsoleOutputCP(an_old_code_page); }

static long __stdcall an_on_crash(void **info) {
#ifndef AN_NO_OWNERS
  an_now = NULL; // there is no stack left to end only this task
#endif
  if (*(unsigned *)info[0] == 0xC00000FDu) an_stop(0, "A function called itself too many times");
  fflush(stdout);
  fprintf(stderr, "Error: The program ended because of a mistake in Asaan itself (%08X). Please tell us: github.com/ShoaibShokat03/asaan/issues\n", *(unsigned *)info[0]);
  return 0;
}
#else
static unsigned char an_signal_stack[1 << 17]; // a full stack has no room left to say so

static void an_on_crash(int number, siginfo_t *info, void *unused) {
  (void)unused;
  const char *at = info->si_addr;
#ifndef AN_NO_OWNERS
  an_now = NULL; // there is no stack left to end only this task
#endif
  bool full = at >= an_main_stack_low && at < an_main_stack_high;
  if (an_stack_end) full |= at < an_stack_end && at >= an_stack_end - (1 << 18); // the stack of a task, see task.h
  if (full && number != SIGILL && number != SIGFPE) an_stop(0, "A function called itself too many times");
  fflush(stdout);
  fprintf(stderr, "Error: The program ended because of a mistake in Asaan itself (signal %d). Please tell us: github.com/ShoaibShokat03/asaan/issues\n", number);
  signal(number, SIG_DFL);
  raise(number);
}
#endif

static void an_start(const char *file) {
  an_file = file;
  an_check_memory = getenv("ASAAN_CHECK_MEMORY") != NULL;
  if (an_check_memory) an_main_cleaner.limit = 20; // clean up often, to find mistakes sooner
#ifdef _WIN32
#ifdef __x86_64__
  an_main_place = an_thread_place();
#endif
  an_main_thread = GetCurrentThreadId();
  unsigned long spare = 65536;
  SetThreadStackGuarantee(&spare);
  SetUnhandledExceptionFilter((void *)an_on_crash);
  _setmode(_fileno(stdout), _O_BINARY);
  _setmode(_fileno(stderr), _O_BINARY);
  an_old_code_page = GetConsoleOutputCP();
  SetConsoleOutputCP(65001);
  atexit(an_restore_console);
#else
  static const int signals[] = {SIGSEGV, SIGBUS, SIGILL, SIGFPE};
  stack_t stack = {.ss_sp = an_signal_stack, .ss_size = sizeof an_signal_stack};
  struct sigaction action = {.sa_sigaction = an_on_crash, .sa_flags = SA_SIGINFO | SA_ONSTACK};
  an_main_thread = pthread_self();
  an_has_main_thread = true;
  an_start_stack();
  sigaltstack(&stack, NULL);
  for (int i = 0; i < 4; i++) sigaction(signals[i], &action, NULL);
#endif
}

#include "blocks.h"

#ifdef AN_PROFILE
static void an_profile_memory(size_t size);         // both in profile.h
static void an_profile_wait(void *top, int64_t us);
static void an_profile_idle(int64_t us);
#define AN_PROFILE_MEMORY(size) an_profile_memory(size)
#else
#define AN_PROFILE_MEMORY(size) ((void)0)
#endif

#ifdef AN_NO_OWNERS
#ifndef AN_SYSTEM_MEMORY
#define malloc(size) an_piece_new(size)
#define calloc(count, size) an_piece_zero(count, size)
#define realloc(old, size) an_piece_again(old, size)
#define free(old) an_piece_free(old)
#endif
#define an_tick(line) ((void)(line))
#define an_ticks_of(turns, line) ((void)(line))
#define an_enter(line) ((void)0) // the system sees when the stack is full
static inline an_owner *an_owner_use(an_owner *o) { return o; }
#else
// Every turn of a loop in the program calls this.
static inline void an_tick(int line) {
  if (__builtin_expect(!(++an_ticks & 1023), 0) && an_run_until && (int64_t)GetTickCount64() > an_run_until) an_stop(line, "This ran too long without a pause");
}

// The same for many turns at once.
static inline void an_ticks_of(unsigned turns, int line) {
  unsigned before = an_ticks;
  an_ticks += turns;
  if (__builtin_expect((before ^ an_ticks) >> 10, 0) && an_run_until && (int64_t)GetTickCount64() > an_run_until) an_stop(line, "This ran too long without a pause");
}

// Every function of the program calls this first.
static inline void an_enter(int line) {
  if (__builtin_expect((char *)__builtin_frame_address(0) < an_stack_end, 0)) an_stop(line, "A function called itself too many times");
  an_tick(line);
}

// ---------- Memory ----------

static void an_link(an_block *b, an_owner *o) {
  b->owner = o;
  if (!o) return;
  b->before = &o->blocks;
  b->next = o->blocks.next;
  b->next->before = o->blocks.next = b;
  o->bytes += (int64_t)b->size;
}

// `raw` has room for an an_block in front. Gives the part after it.
static void *an_own(void *raw, size_t size, an_owner *o) {
  an_block *b = raw;
  if (!b) return NULL;
  *b = (an_block){.size = size + sizeof *b};
  an_link(b, o);
  return b + 1;
}

static an_block *an_disown(void *p) {
  an_block *b = (an_block *)p - 1;
  if (b->owner) {
    b->before->next = b->next;
    b->next->before = b->before;
    b->owner->bytes -= (int64_t)b->size;
  }
  return b;
}

static bool an_too_much(const an_owner *o, size_t more) { return more > INT64_MAX / 2 || (o && (int64_t)(more + sizeof(an_block)) > o->most - o->bytes); }

// Like malloc, realloc and free. On another thread the memory has no owner.
static void *an_malloc(size_t size) {
  AN_PROFILE_MEMORY(size);
  an_owner *o = an_now && an_on_main() ? an_now : NULL;
  return an_too_much(o, size) ? NULL : an_own(an_piece_new(sizeof(an_block) + size), size, o);
}

// The same for text, under its own name: only here a lack of memory ends the work, and the tests must know that.
static void *an_text_memory(size_t size) {
  AN_PROFILE_MEMORY(size);
  an_owner *o = an_now && an_on_main() ? an_now : NULL;
  return an_too_much(o, size) ? NULL : an_own(an_piece_new(sizeof(an_block) + size), size, o);
}

static void *an_calloc(size_t count, size_t size) {
  AN_PROFILE_MEMORY(count * size);
  size_t all;
  an_owner *o = an_now && an_on_main() ? an_now : NULL;
  if (__builtin_mul_overflow(count, size, &all) || an_too_much(o, all)) return NULL;
  return an_own(an_piece_zero(1, sizeof(an_block) + all), all, o);
}

static void an_free(void *p) {
  if (p) an_piece_free(an_disown(p));
}

static void *an_realloc(void *p, size_t size) {
  if (!p) return an_malloc(size);
  an_block *b = (an_block *)p - 1;
  an_owner *o = b->owner;
  size_t old = b->size - sizeof *b;
  if (size > old) AN_PROFILE_MEMORY(size - old);
  if (size > INT64_MAX / 2 || (size > old && an_too_much(o, size - old))) return NULL;
  an_disown(p);
  an_block *moved = an_piece_again(b, sizeof *b + size);
  if (moved) return an_own(moved, size, o);
  an_link(b, o); // the old block is still there
  return NULL;
}

// From here on, all code (the other modules and the program) uses memory with an owner.
#undef malloc
#undef calloc
#undef realloc
#undef free
#define malloc(size) an_malloc(size)
#define calloc(count, size) an_calloc(count, size)
#define realloc(old, size) an_realloc(old, size)
#define free(old) an_free(old)

// For what must live longer than this request, such as an open database: an_owner_use(NULL), ask for the
// memory, and give the old owner back at once. In between, do not wait, and do not run program code.
static inline an_owner *an_owner_use(an_owner *o) {
  an_owner *old = an_now;
  an_now = o;
  return old;
}

// Gives memory without an owner to the task that runs now.
static void an_adopt(void *p) {
  if (p && an_now && !an_owner_of(p)) an_link((an_block *)p - 1, an_now);
}
#endif

static char an_memory_most[24]; // app.memory(most: "4 gb"). Empty: no limit
static _Noreturn __attribute__((cold, noinline)) void an_no_memory(void) {
  static char text[120];
  if (an_large_asked) {
    char need[24], left[24];
    uint64_t now = an_memory_left();
    an_memory_words(need, an_large_asked), an_memory_words(left, now);
    if (now && now < an_large_asked) snprintf(text, sizeof text, "This needs %s of memory at once, and only %s is free", need, left);
  }
  if (*an_memory_most) snprintf(text, sizeof text, "This program may use only %s of memory, and it needs more", an_memory_most);
  an_stop(0, an_now && an_now->stop ? "This used too much memory" : *text ? text : "The computer is out of memory");
}

// ---------- Text ----------

typedef struct {
  int64_t count; // how many places use it; -1 for text written in the code. Above AN_ROOM_AT: see an_bytes_room
  int64_t len;
  char data[];
} an_str;

#define AN_ROOM_AT 40 // the bits of `count` from here on say how much room bytes have that grow

static int64_t an_live_texts;

static an_str *an_new_text(int64_t len) {
  an_str *s = an_text_memory(sizeof(an_str) + (size_t)len);
  if (!s) an_no_memory();
  s->count = 1;
  s->len = len;
  if (an_owner_of(s)) an_owner_of(s)->texts++;
  an_live_texts++;
  return s;
}

static inline an_str *an_keep(an_str *s) {
  if (s && s->count > 0) s->count++;
  return s;
}

static inline void an_release(an_str *s) {
  if (s && s->count > 0 && !((uint64_t)--s->count << (64 - AN_ROOM_AT))) {
    if (an_owner_of(s)) an_owner_of(s)->texts--;
    free(s);
    an_live_texts--;
  }
}

// Short texts are the most common ones, and a call for each of them takes longer than the copy.
static inline void an_copy(char *to, const char *from, size_t len) {
  uint64_t a[2], b[2];
  if (len > 16) memcpy(to, from, len);
  else if (len >= 8) memcpy(a, from, 8), memcpy(b, from + len - 8, 8), memcpy(to, a, 8), memcpy(to + len - 8, b, 8);
  else if (len >= 4) memcpy(a, from, 4), memcpy(b, from + len - 4, 4), memcpy(to, a, 4), memcpy(to + len - 4, b, 4);
  else if (len) { // 1 to 3, without a choice between them
    char first = from[0], middle = from[len >> 1], last = from[len - 1];
    to[0] = first, to[len >> 1] = middle, to[len - 1] = last;
  }
}

static inline uint64_t an_word(const char *p) { uint64_t w; return memcpy(&w, p, 8), w; }

// Up to 16 bytes as two numbers. With the same length, they are only the same for the same bytes.
static inline void an_words(const char *p, size_t len, uint64_t w[2]) {
  uint32_t a, b;
  if (len >= 8) w[0] = an_word(p), w[1] = an_word(p + len - 8);
  else if (len >= 4) memcpy(&a, p, 4), memcpy(&b, p + len - 4, 4), w[0] = a, w[1] = b;
  else w[0] = len ? (uint64_t)(unsigned char)p[0] << 16 | (uint64_t)(unsigned char)p[len >> 1] << 8 | (unsigned char)p[len - 1] : 0, w[1] = 0;
}

static inline bool an_same_bytes(const char *a, const char *b, size_t len) {
  uint64_t x[2], y[2];
  if (len > 16) return !memcmp(a, b, len);
  an_words(a, len, x), an_words(b, len, y);
  return !((x[0] ^ y[0]) | (x[1] ^ y[1]));
}

static bool an_same(const an_str *a, const an_str *b) { return a == b || (a && b && a->len == b->len && an_same_bytes(a->data, b->data, (size_t)a->len)); }

static an_str *an_from_c(const char *s) {
  size_t len = strlen(s);
  an_str *t = an_new_text((int64_t)len);
  memcpy(t->data, s, len);
  return t;
}

#ifndef _WIN32
// For text that the system gives, which can be anything: each byte that is not UTF-8 becomes a question mark.
static an_str *an_system_text(const char *s) {
  an_str *text = an_from_c(s);
  for (int64_t i = 0, size; i < text->len; i += size) {
    unsigned char *c = (unsigned char *)text->data + i; // there is a zero at the end
    unsigned low = c[0] == 0xE0 ? 0xA0 : c[0] == 0xF0 ? 0x90 : 0x80, high = c[0] == 0xED ? 0x9F : c[0] == 0xF4 ? 0x8F : 0xBF;
    size = c[0] < 0x80 ? 1 : c[0] >= 0xC2 && c[0] < 0xE0 ? 2 : c[0] >= 0xE0 && c[0] < 0xF0 ? 3 : c[0] >= 0xF0 && c[0] < 0xF5 ? 4 : 0;
    bool ok = size == 1 || (size && c[1] >= low && c[1] <= high);
    for (int k = 2; ok && k < size; k++) ok = c[k] >= 0x80 && c[k] < 0xC0;
    if (!ok) c[0] = '?', size = 1;
  }
  return text;
}
#endif

// The same for two and three parts, which are almost all of them
static an_str *an_join2(const an_str *a, const an_str *b) {
  int64_t len;
  if (__builtin_add_overflow(a->len, b->len, &len) || len > INT64_MAX / 2) an_stop(0, "This text is too long");
  an_str *s = an_new_text(len);
  an_copy(s->data, a->data, (size_t)a->len);
  an_copy(s->data + a->len, b->data, (size_t)b->len);
  return s;
}
static an_str *an_join3(const an_str *a, const an_str *b, const an_str *c) {
  int64_t len;
  if (__builtin_add_overflow(a->len, b->len, &len) || __builtin_add_overflow(len, c->len, &len) || len > INT64_MAX / 2) an_stop(0, "This text is too long");
  an_str *s = an_new_text(len);
  an_copy(s->data, a->data, (size_t)a->len);
  an_copy(s->data + a->len, b->data, (size_t)b->len);
  an_copy(s->data + a->len + b->len, c->data, (size_t)c->len);
  return s;
}

static an_str *an_join(int n, an_str **parts) {
  int64_t len = 0;
  for (int i = 0; i < n; i++)
    if (__builtin_add_overflow(len, parts[i]->len, &len) || len > INT64_MAX / 2) an_stop(0, "This text is too long");
  an_str *s = an_new_text(len);
  char *p = s->data;
  for (int i = 0; i < n; i++) {
    an_copy(p, parts[i]->data, (size_t)parts[i]->len);
    p += parts[i]->len;
  }
  return s;
}

// A joined text that is only looked at, and then forgotten. Up to 48 bytes need no memory of their own.
typedef struct { int64_t head[(sizeof(an_str) + 7) / 8]; char room[48]; } an_short_join;
static an_str *an_look_join(an_short_join *room, int n, an_str **parts) {
  int64_t len = 0;
  for (int i = 0; i < n; i++) {
    if (parts[i]->len > 48 - len) return an_join(n, parts);
    len += parts[i]->len;
  }
  an_str *s = (an_str *)room;
  s->count = -1;
  s->len = len;
  char *p = s->data;
  for (int i = 0; i < n; i++) an_copy(p, parts[i]->data, (size_t)parts[i]->len), p += parts[i]->len;
  return s;
}

static bool an_print_at_once; // a website runs for days, so what it prints must not wait for more

static void an_print(const an_str *s) {
  if (an_test_quiet) return;
  fwrite(s->data, 1, (size_t)s->len, stdout);
  putchar('\n');
  if (an_print_at_once) fflush(stdout);
}

// ---------- Numbers ----------

typedef __int128 an_dec; // a decimal is stored as a whole number, times 10^12
typedef unsigned __int128 an_big;
#define AN_ONE 1000000000000
#define AN_DEC(high, low) ((an_dec)(((an_big)(uint64_t)(high) << 64) | (uint64_t)(low)))
#define AN_TOO_BIG "The result is too big for `int`"
#define AN_DEC_TOO_BIG "The result is too big for `decimal`"
#define AN_ZERO "Cannot divide by zero"

#define AN_CHECKED(name, type, builtin, message)                      \
  static inline type name(type a, type b, int line) {                 \
    type r;                                                           \
    if (__builtin_expect(builtin(a, b, &r), 0)) an_stop(line, message); \
    return r;                                                         \
  }
AN_CHECKED(an_add_int, int64_t, __builtin_add_overflow, AN_TOO_BIG)
AN_CHECKED(an_sub_int, int64_t, __builtin_sub_overflow, AN_TOO_BIG)
AN_CHECKED(an_mul_int, int64_t, __builtin_mul_overflow, AN_TOO_BIG)
AN_CHECKED(an_add_dec, an_dec, __builtin_add_overflow, AN_DEC_TOO_BIG)
AN_CHECKED(an_sub_dec, an_dec, __builtin_sub_overflow, AN_DEC_TOO_BIG)

// Many processors divide small numbers 2 to 4 times quicker, but only when the program asks for a small division.
// Not for a number that is written in the code: gcc makes a multiplication of it.
#define AN_SMALL(a, b) (!__builtin_constant_p(b) && !((uint64_t)((a) | (b)) >> 32))

static inline int64_t an_div(int64_t a, int64_t b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  if (AN_SMALL(a, b)) return (uint32_t)a / (uint32_t)b;
  if (b == -1) return an_sub_int(0, a, line);
  return a / b;
}

static inline int64_t an_rest_int(int64_t a, int64_t b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  if (AN_SMALL(a, b)) return (uint32_t)a % (uint32_t)b;
  return b == -1 ? 0 : a % b;
}

#define AN_SHIFT "The number after `<<` and `>>` must be from 0 to 63"
static inline int64_t an_left_int(int64_t a, int64_t b, int line) {
  if (b < 0 || b > 63) an_stop(line, AN_SHIFT);
  int64_t r = (int64_t)((uint64_t)a << b);
  if (r >> b != a) an_stop(line, AN_TOO_BIG); // bits fell off
  return r;
}
static inline int64_t an_right_int(int64_t a, int64_t b, int line) {
  if (b < 0 || b > 63) an_stop(line, AN_SHIFT);
  return a >> b;
}

// Too big, or not a number at all.
#define AN_FLOAT_TOO_BIG "The result is too big for `float`"
#define AN_NOT_REAL(x) __builtin_expect(!(__builtin_fabs(x) <= __DBL_MAX__), 0)
// Is one of 64 results too big, or not a number? x - x is 0 for any real one.
typedef double an_two_numbers __attribute__((vector_size(16)));
typedef float an_four_numbers __attribute__((vector_size(16)));
static inline bool an_not_real_64(const double *x) {
  an_two_numbers a = {0}, b = {0}, one, two;
  for (int i = 0; i < 64; i += 4) memcpy(&one, x + i, 16), memcpy(&two, x + i + 2, 16), a += one - one, b += two - two;
  a += b;
  return __builtin_expect(a[0] + a[1] != 0, 0);
}
static inline bool an_not_real_64f(const float *x) {
  an_four_numbers a = {0}, one;
  for (int i = 0; i < 64; i += 4) memcpy(&one, x + i, 16), a += one - one;
  return __builtin_expect(a[0] + a[1] + a[2] + a[3] != 0, 0);
}

static inline double an_real(double x, int line) {
  if (AN_NOT_REAL(x)) an_stop(line, AN_FLOAT_TOO_BIG);
  return x;
}
static inline double an_add_float(double a, double b, int line) { return an_real(a + b, line); }
static inline double an_sub_float(double a, double b, int line) { return an_real(a - b, line); }
static inline double an_mul_float(double a, double b, int line) { return an_real(a * b, line); }

static inline double an_divide_float(double a, double b, int line) {
  double r = a / b; // by zero, this is too big or no number
  if (AN_NOT_REAL(r)) an_stop(line, b == 0 ? AN_ZERO : AN_FLOAT_TOO_BIG);
  return r;
}

static an_big an_size(an_dec a) { return a < 0 ? -(an_big)a : (an_big)a; }

static an_dec an_with_sign(an_big size, bool minus, int line) {
  if (size > ((an_big)1 << 127) - !minus) an_stop(line, AN_DEC_TOO_BIG); // the lowest number has no positive twin
  return minus ? (an_dec)-size : (an_dec)size;
}

// Rounds to the nearest. An exact half goes to the even digit, as banks do.
static an_big an_round(an_big whole, an_big rest, an_big by) {
  an_big left = by - rest;
  return whole + (rest > left || (rest == left && (whole & 1)));
}

// Multiplies into four 64-bit pieces, lowest first.
static void an_wide_mul(an_big a, an_big b, uint64_t r[4]) {
  uint64_t x[2] = {(uint64_t)a, (uint64_t)(a >> 64)}, y[2] = {(uint64_t)b, (uint64_t)(b >> 64)};
  memset(r, 0, 32);
  for (int i = 0; i < 2; i++) {
    uint64_t carry = 0;
    for (int k = 0; k < 2; k++) {
      an_big t = (an_big)x[i] * y[k] + r[i + k] + carry;
      r[i + k] = (uint64_t)t;
      carry = (uint64_t)(t >> 64);
    }
    r[i + 2] = carry;
  }
}

static an_dec an_mul_dec(an_dec a, an_dec b, int line) {
  bool minus = (a < 0) != (b < 0);
  an_big x = an_size(a), y = an_size(b), small;
  if (!__builtin_mul_overflow(x, y, &small)) return an_with_sign(an_round(small / AN_ONE, small % AN_ONE, AN_ONE), minus, line);
  uint64_t r[4], rest = 0;
  an_wide_mul(x, y, r);
  for (int i = 3; i >= 0; i--) {
    an_big t = ((an_big)rest << 64) | r[i];
    r[i] = (uint64_t)(t / AN_ONE);
    rest = (uint64_t)(t % AN_ONE);
  }
  if (r[3] || r[2]) an_stop(line, AN_DEC_TOO_BIG);
  return an_with_sign(an_round(((an_big)r[1] << 64) | r[0], rest, AN_ONE), minus, line);
}

static an_dec an_divide_dec(an_dec a, an_dec b, int line) {
  if (!b) an_stop(line, AN_ZERO);
  bool minus = (a < 0) != (b < 0);
  an_big x = an_size(a), y = an_size(b), small;
  if (!__builtin_mul_overflow(x, (an_big)AN_ONE, &small)) return an_with_sign(an_round(small / y, small % y, y), minus, line);
  uint64_t r[4];
  an_wide_mul(x, AN_ONE, r);
  an_big whole = 0, rest = 0;
  for (int bit = 255; bit >= 0; bit--) {
    if (whole >> 126) an_stop(line, AN_DEC_TOO_BIG);
    rest = rest << 1 | (r[bit / 64] >> (bit % 64) & 1);
    whole <<= 1;
    if (rest >= y) rest -= y, whole |= 1;
  }
  return an_with_sign(an_round(whole, rest, y), minus, line);
}

// ---------- What a value looks like ----------
// The compiler writes one an_type for each type that a program uses.

typedef enum { AN_BOOL, AN_INT, AN_FLOAT, AN_DECIMAL, AN_TIME, AN_TEXT, AN_LIST, AN_MAP, AN_OBJECT, AN_ENUM, AN_FN, AN_KINDS } an_kind;

typedef struct an_type an_type;

typedef struct {
  const char *name;
  const an_type *type;
  size_t offset;
  bool is_private; // never sent to a visitor
} an_field;

typedef struct {
  const char *name;
  int field_count;
  const an_field *fields;
  size_t size;
  void *only; // the one value of a choice without data
} an_choice;

struct an_type {
  const char *name;
  an_kind kind;
  bool maybe; // can be null. Counted values use NULL. Others are {bool has; value v;}
  bool loops; // a value of this type can lead back to itself
  bool is_set; // an AN_MAP where every value is true
  char small; // the numbers of a [uint16] or [float32]: which size, see an_small
  bool is_union; // int | string: an AN_ENUM where each choice is a type and holds one value of it
  int id;     // of a class
  size_t size;
  const an_type *key, *item;
  int field_count; // of a class, or what a short function remembers. For an enum: its choices
  const an_field *fields;
  const an_choice *choices;
  bool (*missing)(void *object, int field); // gives a field its default value. False when it has none
  bool (*equal)(struct an_head *a, struct an_head *b); // a class with its own ==. NULL: only the same object is equal
  const struct an_rules *rules; // type Percent = int min 0 max 100. Every value from outside is checked
  void (*end)(struct an_head *h); // a handle with `closed by`: closes it, when nothing uses it any more
};

typedef struct { bool has; bool v; } an_maybe_bool;
typedef struct { bool has; int64_t v; } an_maybe_int, an_maybe_time;
typedef struct { bool has; double v; } an_maybe_float;
typedef struct { bool has; an_dec v; } an_maybe_dec;

// Everything that is counted, except text, starts with this.
typedef struct an_head {
  int64_t count; // how many places use it; -1 for values that always exist
  const an_type *type;
  struct an_head *next; // while waiting to be freed
  int color;            // for an_collect
  bool listed;          // is in an_roots
} an_head;

typedef struct {
  an_head head;
  int64_t len, cap;
  char *data;
} an_list;

typedef union { int64_t i; an_str *s; an_head *h; } an_key; // `h` for a choice without data

// Keeps the order in which keys were added. `places` finds a key fast.
typedef struct {
  an_head head;
  int64_t len, used, cap; // `used` also counts removed items
  uint64_t *hashes;       // 0 for a removed item
  an_key *keys;
  char *values;
  uint64_t *places;       // twice as many as `cap`. Item number + 1 in the low half, or 0. A part of its hash is in the high half
  int64_t last;           // the item that was found last. Programs often read a key, and then set it
} an_map;

typedef struct {
  an_head head;
  int64_t choice;
} an_enum;

typedef struct {
  an_head head;
  void *code;
} an_fn;

static const an_type an_plain_fn = {.name = "fn", .kind = AN_FN, .size = sizeof(void *)};
static int64_t an_live[AN_KINDS];

static void *an_get(size_t size) {
  void *p = calloc(1, size ? size : 1);
  if (!p) an_no_memory();
  return p;
}

static void *an_grow(void *old, size_t count, size_t size) {
  size_t bytes;
  void *p = __builtin_mul_overflow(count, size, &bytes) ? NULL : realloc(old, bytes ? bytes : 1);
  if (!p) an_no_memory();
  return p;
}

// Twice as much room for a list that grows. When there is not enough memory for that, a quarter more.
static void *an_grow_twice(void *old, int64_t *room, size_t size) {
  if ((uint64_t)*room * size >= 1 << 20) {
    void *p = realloc(old, (size_t)*room * 2 * size);
    if (p) return *room *= 2, p;
    *room += *room / 4;
  } else *room = *room < 4 ? 8 : *room * 2;
  return an_grow(old, (size_t)*room, size);
}

static void *an_new(const an_type *type, size_t size) {
  an_head *h = an_get(size);
  h->count = 1;
  h->type = type;
  an_live[type->kind]++;
  if (an_owner_of(h)) an_owner_of(h)->live[type->kind]++;
  return h;
}

static inline void *an_share(void *p) {
  an_head *h = p;
  if (h && h->count > 0) h->count++;
  return p;
}

// Calls `each` for every place inside `h` that holds a counted value.
static void an_visit(an_head *h, void (*each)(const an_type *, void *)) {
  const an_type *t = h->type;
  const an_field *fields = t->fields;
  int count = t->field_count;
  if (t->kind == AN_LIST) {
    an_list *l = (an_list *)h;
    if (t->item->kind >= AN_TEXT)
      for (int64_t i = 0; i < l->len; i++) each(t->item, l->data + (size_t)i * sizeof(void *));
    return;
  }
  if (t->kind == AN_MAP) {
    an_map *m = (an_map *)h;
    for (int64_t i = 0; i < m->used; i++) {
      if (!m->hashes[i]) continue;
      if (t->key->kind == AN_TEXT) each(t->key, &m->keys[i].s);
      if (t->item->kind >= AN_TEXT) each(t->item, m->values + (size_t)i * sizeof(void *));
    }
    return;
  }
  if (t->kind == AN_ENUM) {
    const an_choice *c = &t->choices[((an_enum *)h)->choice];
    fields = c->fields;
    count = c->field_count;
  }
  for (int i = 0; i < count; i++)
    if (fields[i].type->kind >= AN_TEXT) each(fields[i].type, (char *)h + fields[i].offset);
}

static void an_free_parts(an_head *h) {
  an_live[h->type->kind]--;
  if (an_owner_of(h)) an_owner_of(h)->live[h->type->kind]--;
  if (h->type->kind == AN_LIST) free(((an_list *)h)->data);
  if (h->type->kind == AN_MAP) {
    an_map *m = (an_map *)h;
    free(m->hashes);
    free(m->keys);
    free(m->values);
    free(m->places);
  }
  if (__builtin_expect(h->type->end != NULL, 0)) h->type->end(h);
}

// ---------- Freeing ----------
// Objects that lose their last user wait in an_pending, so that a very long chain of objects
// does not need a very deep stack.
//
// Objects that point to each other never lose their last user. An object that lost a user but
// still has others may be part of such a group, so it goes in an_roots. When that is full,
// an_collect takes away the counts that come from inside each group. If nothing is left, nobody
// outside uses the group. (This is "trial deletion", by Bacon and Rajan. PHP does the same.)

enum { AN_NORMAL, AN_GRAY, AN_WHITE, AN_GARBAGE };

_Static_assert(AN_KINDS <= sizeof ((an_owner *)NULL)->live / sizeof(int64_t), "make `live` longer");
#define AN_CLEANER (an_now ? &an_now->cleaner : &an_main_cleaner)
#define an_roots (AN_CLEANER->roots)
#define an_to_do (AN_CLEANER->work)
#define an_garbage (AN_CLEANER->garbage)
#define an_pending (AN_CLEANER->pending)
#define an_freeing (AN_CLEANER->freeing)
#define an_seen (AN_CLEANER->seen)
#define an_root_limit (AN_CLEANER->limit)

static void an_push(an_stack *s, an_head *h) {
  if (s->count == s->cap) {
    s->cap = s->cap ? s->cap * 2 : 256;
    s->items = an_grow(s->items, s->cap, sizeof *s->items);
  }
  s->items[s->count++] = h;
}

static void an_lose(an_head *h) {
  if (!h || h->count < 0) return;
  if (--h->count == 0) {
    h->next = an_pending;
    an_pending = h;
  } else if (h->type->loops && !h->listed) {
    h->listed = true;
    an_push(&an_roots, h);
  }
}

static void an_lose_part(const an_type *t, void *place) {
  if (t->kind == AN_TEXT) an_release(*(void **)place);
  else an_lose(*(void **)place);
}

static void an_keep_part(const an_type *t, void *place) {
  if (t->kind == AN_TEXT) an_keep(*(void **)place);
  else an_share(*(void **)place);
}

// A new object with the same fields. `size` is that of its real class.
static inline void *an_copy_object(void *from, size_t size) {
  an_head *o = from, *made = an_new(o->type, size);
  memcpy((char *)made + sizeof *made, (char *)o + sizeof *o, size - sizeof *o);
  an_visit(made, an_keep_part);
  return made;
}

static void an_free_pending(void) {
  while (an_pending) {
    an_head *h = an_pending;
    an_pending = h->next;
    if (h->type->kind == AN_LIST && h->type->item->kind == AN_TEXT) {
      an_str **texts = (an_str **)((an_list *)h)->data;
      for (int64_t i = 0, n = ((an_list *)h)->len; i < n; i++) an_release(texts[i]);
    } else {
      an_visit(h, an_lose_part);
    }
    an_free_parts(h);
    if (!h->listed) free(h); // an_collect frees the others
  }
}

static an_head *an_loop_part(const an_type *t, void *place) {
  an_head *h = t->kind == AN_TEXT ? NULL : *(void **)place;
  return h && h->count >= 0 && h->type->loops ? h : NULL;
}

static void an_make_gray(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (!h) return;
  h->count--;
  if (h->color != AN_GRAY) h->color = AN_GRAY, an_seen++, an_push(&an_to_do, h);
}

static void an_make_normal(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (!h) return;
  h->count++;
  if (h->color != AN_NORMAL) h->color = AN_NORMAL, an_push(&an_to_do, h);
}

static void an_look_later(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (h && h->color == AN_GRAY) an_push(&an_to_do, h);
}

static void an_find_garbage(const an_type *t, void *place) {
  an_head *h = an_loop_part(t, place);
  if (h && h->color == AN_WHITE) h->color = AN_GARBAGE, an_push(&an_garbage, h);
}

// The parts that can lead back were already counted down.
static void an_lose_outside_part(const an_type *t, void *place) {
  if (!an_loop_part(t, place)) an_lose_part(t, place);
}

static __attribute__((noinline)) void an_collect(void) {
  an_freeing = true;
  an_seen = 0;
  size_t n = 0;
  for (size_t i = 0; i < an_roots.count; i++) {
    an_head *h = an_roots.items[i];
    if (h->count) an_roots.items[n++] = h;
    else free(h);
  }
  an_roots.count = n;
  for (size_t i = 0; i < n; i++) {
    if (an_roots.items[i]->color == AN_GRAY) continue;
    an_roots.items[i]->color = AN_GRAY;
    an_seen++;
    an_push(&an_to_do, an_roots.items[i]);
    while (an_to_do.count) an_visit(an_to_do.items[--an_to_do.count], an_make_gray);
  }
  for (size_t i = 0; i < n; i++) {
    an_push(&an_to_do, an_roots.items[i]);
    while (an_to_do.count) {
      an_head *h = an_to_do.items[--an_to_do.count];
      if (h->color != AN_GRAY) continue;
      if (!h->count) {
        h->color = AN_WHITE;
        an_visit(h, an_look_later);
        continue;
      }
      // Something outside uses it, so everything it leads to stays.
      size_t start = an_to_do.count;
      h->color = AN_NORMAL;
      an_push(&an_to_do, h);
      while (an_to_do.count > start) an_visit(an_to_do.items[--an_to_do.count], an_make_normal);
    }
  }
  for (size_t i = 0; i < n; i++) {
    an_head *h = an_roots.items[i];
    h->listed = false;
    if (h->color == AN_WHITE) h->color = AN_GARBAGE, an_push(&an_garbage, h);
  }
  an_roots.count = 0;
  for (size_t i = 0; i < an_garbage.count; i++) an_visit(an_garbage.items[i], an_find_garbage);
  size_t found = an_garbage.count;
  for (size_t i = 0; i < found; i++) an_visit(an_garbage.items[i], an_lose_outside_part);
  for (size_t i = 0; i < found; i++) {
    an_free_parts(an_garbage.items[i]);
    free(an_garbage.items[i]);
  }
  an_garbage.count = 0;
  an_free_pending();
  an_freeing = false;
  // Waits longer when many objects stay, so the work never grows faster than the program's own.
  size_t stay = (an_seen - found) / (an_check_memory ? 10 : 1), least = an_check_memory ? 20 : 10000;
  an_root_limit = stay > least ? stay : least;
}

static __attribute__((noinline)) void an_drop_more(an_head *h) {
  h->count++;
  an_lose(h);
  if (an_freeing) return;
  an_freeing = true;
  an_free_pending();
  an_freeing = false;
  if (an_roots.count >= an_root_limit) an_collect();
}

static inline void an_drop(void *p) {
  an_head *h = p;
  if (!h || h->count < 0) return;
  if (--h->count && !h->type->loops) return;
  an_drop_more(h);
}

// Used for every counted variable: C calls these when the variable goes away.
static inline void an_end_text(void *variable) { an_release(*(void **)variable); }
static inline void an_end_value(void *variable) { an_drop(*(void **)variable); }
#define AN_TEXT_NAME __attribute__((cleanup(an_end_text)))
#define AN_NAME __attribute__((cleanup(an_end_value)))

#ifndef AN_NO_OWNERS
static void an_owner_start(an_owner *o, int64_t most) {
  *o = (an_owner){.most = most, .cleaner.limit = an_check_memory ? 20 : 10000};
  o->blocks.before = o->blocks.next = &o->blocks;
}

// Frees everything that is left.
static void (*an_on_owner_end)(an_owner *o); // closes the handles of C code that are still open
static void an_owner_free(an_owner *o) {
  if (an_on_owner_end) an_on_owner_end(o);
  for (an_block *b = o->blocks.next, *next; b != &o->blocks; b = next) next = b->next, b->owner = NULL, an_free(b + 1);
  an_live_texts -= o->texts;
  for (int i = 0; i < AN_KINDS; i++) an_live[i] -= o->live[i];
  an_owner_start(o, o->most);
}

// Like an_adopt, for a text.
static void an_adopt_text(an_str *s) {
  if (s && s->count > 0 && an_now && !an_owner_of(s)) an_now->texts++, an_adopt(s);
}
#endif

static const char *const an_kind_names[AN_KINDS] = {[AN_TEXT] = "texts", [AN_LIST] = "lists", [AN_MAP] = "maps", [AN_OBJECT] = "objects", [AN_ENUM] = "choices", [AN_FN] = "functions"};
static bool an_leaked;

// Only for our own tests: says what the task that runs now did not give back, except `texts` texts.
static void an_check_owner(int64_t texts) {
  if (!an_check_memory || !an_now || an_now->untidy) return;
  an_collect();
  an_now->live[AN_TEXT] = an_now->texts - texts;
  for (int i = AN_TEXT; i < AN_KINDS; i++)
    if (an_now->live[i]) fprintf(stderr, "Memory: %lld %s were not freed by a task\n", (long long)an_now->live[i], an_kind_names[i]), an_leaked = true;
  an_now->live[AN_TEXT] = 0;
}

// ---------- Errors that a program handles ----------

static an_str *an_failure; // the message, until something handles it
static bool an_failure_public;
static int an_failure_line;
static const char *an_failure_about; // its kind: public, badInput, signedOut, notAllowed, network or server
static an_head *an_failure_object;   // the object of `fail OutOfStock(...)`, or NULL. Only there together with an_failure

static void an_fail(an_str *message, bool is_public, int line) {
  an_failure = message;
  an_failure_object = NULL;
  an_failure_public = is_public;
  an_failure_line = line;
  an_failure_about = is_public ? "public" : "server";
}

static void an_fail_as(const char *kind, an_str *message, int line) {
  an_fail(message, false, line);
  an_failure_about = kind;
}

// `fail` with an object, which it takes over. `kind` is the text in its field.
static void an_fail_with(an_head *object, an_str *message, const an_str *kind, int line) {
  an_fail(message, kind->len == 6 && !memcmp(kind->data, "public", 6), line);
  an_failure_object = object;
}

// Gives only the message, for code that needs no object.
static an_str *an_take_failure(void) {
  an_str *s = an_failure;
  an_head *object = an_failure_object;
  an_failure = NULL;
  an_failure_object = NULL;
  an_drop(object);
  return s;
}

// Gives the object, for `catch err`. NULL when there is none: then the message is still there.
static an_head *an_take_error(void) {
  an_head *object = an_failure_object;
  if (!object) return NULL;
  an_failure_object = NULL;
  an_release(an_take_failure());
  return object;
}

static an_str *an_failure_kind(void) { return an_from_c(an_failure_about); }

// One `on` that goes wrong does not stop the others, or the place where the event happened.
static void an_event_failed(const char *name) {
  int line = an_failure_line;
  an_str *m = an_take_failure();
  const char *file = an_file_at(&line);
  fflush(stdout);
  fprintf(stderr, "Error in `on %s`: %.*s\n  in %s, line %d\n", name, (int)m->len, m->data, file, line);
  an_release(m);
}

static void an_end_main(void) {
  if (!an_failure) return;
  fflush(stdout);
  const char *file = an_file_at(&an_failure_line);
  fprintf(stderr, "Error: %.*s\n  in %s, line %d\n", (int)an_failure->len, an_failure->data, file, an_failure_line);
  exit(1);
}

// ---------- Numbers to text ----------

static an_str *an_text_bool(bool b) { return an_from_c(b ? "true" : "false"); }

static char *an_write_int(int64_t n, char b[24]) { // gives where it starts in `b`
  char *p = b + 23;
  uint64_t u = n < 0 ? -(uint64_t)n : (uint64_t)n;
  *p = 0;
  for (; u >= 100; u /= 100) memcpy(p -= 2, "00010203040506070809101112131415161718192021222324252627282930313233343536373839404142434445464748495051525354555657585960616263646566676869707172737475767778798081828384858687888990919293949596979899" + u % 100 * 2, 2);
  if (u >= 10) *--p = (char)('0' + u % 10), u /= 10;
  *--p = (char)('0' + u);
  if (n < 0) *--p = '-';
  return p;
}
static an_str *an_text_int(int64_t n) {
  char b[24];
  return an_from_c(an_write_int(n, b));
}

// The digits of a number inside a longer text. Nobody counts it, so it needs no memory of its own.
typedef struct { int64_t head[(sizeof(an_str) + 7) / 8]; char room[24]; } an_short_text;
static an_str *an_short_int(an_short_text *d, int64_t n) {
  char b[48], *from = an_write_int(n, b); // longer than needed, so that 24 can always be copied
  an_str *s = (an_str *)d;
  s->count = -1;
  s->len = b + 23 - from;
  memcpy(s->data, from, 24);
  return s;
}

// Exact as a float: 10 to the power of 0 up to 22.
static const double an_tens[] = {1e0, 1e1, 1e2, 1e3, 1e4, 1e5, 1e6, 1e7, 1e8, 1e9, 1e10, 1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21, 1e22};

// Like strtod for the whole text. Most numbers are short: then both parts are exact, and one step gives the right answer.
static double an_read_float(const char *s) {
  const char *p = s + (*s == '-');
  uint64_t n = 0;
  int digits = 0, after = 0;
  for (; *p >= '0' && *p <= '9' && digits < 16; p++) n = n * 10 + (uint64_t)(*p - '0'), digits += n > 0;
  if (*p == '.') for (p++; *p >= '0' && *p <= '9' && digits < 16; p++) n = n * 10 + (uint64_t)(*p - '0'), digits += n > 0, after++;
  if (*p || p == s || digits > 15 || after > 22) return strtod(s, NULL);
  double x = (double)n / an_tens[after];
  return *s == '-' ? -x : x;
}

// The shortest digits that read back as the same float, without its sign. Gives how many.
static int an_digits(double x, char digits[20], int *before) {
  char b[40];
  double size = x < 0 ? -x : x;
  // Up to 15 digits, no two numbers are the same float. So the first one that reads back is the right one.
  for (int after = 0; size >= 1e-5 && after <= 20 && size * an_tens[after] < 999999999999999.0; after++) {
    uint64_t n = (uint64_t)(size * an_tens[after] + 0.5);
    if ((double)n / an_tens[after] != size) continue;
    int count = 0;
    for (uint64_t left = n; left; left /= 10) count++;
    for (int i = count; i--; n /= 10) digits[i] = (char)('0' + n % 10);
    *before = count - after;
    while (count > 1 && digits[count - 1] == '0') count--;
    return count;
  }
  // Very small numbers have fewer digits, so all lengths are tried.
  for (int count = x > -1e-300 && x < 1e-300 ? 1 : 15; count <= 17; count++) {
    snprintf(b, sizeof b, "%.*e", count - 1, x < 0 ? -x : x);
    if (strtod(b, NULL) == (x < 0 ? -x : x)) break;
  }
  int n = 0;
  *before = atoi(strchr(b, 'e') + 1) + 1;
  for (char *c = b; *c != 'e'; c++)
    if (*c != '.') digits[n++] = *c;
  while (n > 1 && digits[n - 1] == '0') n--;
  return n;
}

// The shortest text that reads back as the same number, written as JavaScript does.
static void an_write_float(double x, char out[48]) {
  char digits[20], *p = out;
  if (x == 0) { memcpy(out, "0", 2); return; } // no "-0"
  int before, n = an_digits(x, digits, &before); // digits before the point
  if (x < 0) *p++ = '-';
  if (before > 21 || before < -5) {
    *p++ = digits[0];
    if (n > 1) *p++ = '.';
    for (int i = 1; i < n; i++) *p++ = digits[i];
    snprintf(p, 14, "e%+d", before - 1);
    return;
  }
  if (before <= 0) *p++ = '0', *p++ = '.';
  for (int i = before; i < 0; i++) *p++ = '0';
  for (int i = 0; i < n || i < before; i++) {
    if (i && i == before) *p++ = '.';
    *p++ = i < n ? digits[i] : '0';
  }
  *p = 0;
}
static an_str *an_text_float(double x) {
  char out[48];
  an_write_float(x, out);
  return an_from_c(out);
}

static an_str *an_text_dec(an_dec d) {
  char b[48], *p = b + sizeof b - 1;
  an_big size = an_size(d);
  uint64_t after = (uint64_t)(size % AN_ONE);
  size /= AN_ONE;
  *p = 0;
  if (after) {
    int digits = 12;
    while (after % 10 == 0) after /= 10, digits--;
    for (; digits; digits--, after /= 10) *--p = (char)('0' + after % 10);
    *--p = '.';
  }
  do *--p = (char)('0' + (int)(size % 10)); while (size /= 10);
  if (d < 0) *--p = '-';
  return an_from_c(p);
}

// A `time` is milliseconds since the start of 1970, UTC.
static an_str *an_text_time(int64_t t) {
  char b[AN_TIME_TEXT];
  an_time_write(t, b);
  return an_from_c(b);
}

// ---------- Changing number types ----------

static inline double an_int_to_float(int64_t n, int line) { (void)line; return (double)n; }
static inline an_dec an_int_to_dec(int64_t n, int line) { (void)line; return (an_dec)n * AN_ONE; }

static int64_t an_float_to_int(double x, int line) {
  if (!(x >= -9223372036854775808.0 && x < 9223372036854775808.0)) an_stop(line, AN_TOO_BIG);
  return (int64_t)x;
}

static int64_t an_dec_to_int(an_dec d, int line) {
  d /= AN_ONE;
  if (d < INT64_MIN || d > INT64_MAX) an_stop(line, AN_TOO_BIG);
  return (int64_t)d;
}

static double an_dec_to_float(an_dec d, int line) {
  (void)line;
  an_str *s = an_text_dec(d);
  char b[48];
  memcpy(b, s->data, (size_t)s->len);
  b[s->len] = 0;
  an_release(s);
  return an_read_float(b);
}

static an_dec an_float_to_dec(double x, int line) {
  if (!(x > -3e26 && x < 3e26)) an_stop(line, AN_DEC_TOO_BIG); // an_with_sign checks the exact limit
  if (x == 0) return 0;
  // From the shortest digits, so that 0.1 stays exactly 0.1.
  char digits[20];
  int before, count = an_digits(x, digits, &before), keep = before + 12;
  an_big n = 0;
  for (int i = 0; i < keep; i++) n = n * 10 + (unsigned)(i < count ? digits[i] - '0' : 0);
  if (keep >= 0 && keep < count && digits[keep] >= '5') n++;
  return an_with_sign(n, x < 0, line);
}

// ---------- Text from any value ----------

typedef struct {
  char *data;
  int64_t len, cap;
} an_buf;

static void an_put(an_buf *b, const char *s, int64_t len) {
  if (b->cap - b->len < len || !b->data) {
    if (len > INT64_MAX / 4 - b->len) an_stop(0, "This text is too long");
    b->cap = (b->len + len) * 2 + 16;
    b->data = an_grow(b->data, (size_t)b->cap, 1);
  }
  if (len) memcpy(b->data + b->len, s, (size_t)len); // of nothing, `s` can be NULL
  b->len += len;
}

static void an_put_c(an_buf *b, const char *s) { an_put(b, s, (int64_t)strlen(s)); }

static an_str *an_buf_text(an_buf *b) {
  an_str *s = an_new_text(b->len);
  if (b->len) memcpy(s->data, b->data, (size_t)b->len);
  free(b->data);
  return s;
}

static void an_put_quoted(an_buf *b, const an_str *s) {
  an_put(b, "\"", 1);
  for (int64_t i = 0; i < s->len; i++) {
    char c = s->data[i];
    if (c == '"') an_put(b, "\\\"", 2);
    else if (c == '\\') an_put(b, "\\\\", 2);
    else if (c == '\n') an_put(b, "\\n", 2);
    else if (c == '\r') an_put(b, "\\r", 2);
    else if (c == '\t') an_put(b, "\\t", 2);
    else an_put(b, &c, 1);
  }
  an_put(b, "\"", 1);
}

static bool an_is_null(const an_type *t, const void *place) {
  return t->kind >= AN_TEXT ? !*(void *const *)place : t->maybe && !*(const bool *)place;
}

// ---------- Lists of small numbers, such as [uint16] ----------

static const an_type an_small[] = { // by the number of the size, see CType in asaan.h
  [1] = {.name = "int8", .kind = AN_INT, .small = 1, .size = 1}, [2] = {.name = "int16", .kind = AN_INT, .small = 2, .size = 2}, [3] = {.name = "int32", .kind = AN_INT, .small = 3, .size = 4},
  [5] = {.name = "uint8", .kind = AN_INT, .small = 5, .size = 1}, [6] = {.name = "uint16", .kind = AN_INT, .small = 6, .size = 2}, [7] = {.name = "uint32", .kind = AN_INT, .small = 7, .size = 4},
  [9] = {.name = "float32", .kind = AN_FLOAT, .small = 9, .size = 4},
};
typedef union { int64_t i; double f; } an_wide_number;

// The number in its usual size. Any other value stays where it is.
static inline const void *an_wide(const an_type *t, const void *place, an_wide_number *to) {
  switch (t->small) {
    case 1: to->i = *(const int8_t *)place; break;
    case 2: to->i = *(const int16_t *)place; break;
    case 3: to->i = *(const int32_t *)place; break;
    case 5: to->i = *(const uint8_t *)place; break;
    case 6: to->i = *(const uint16_t *)place; break;
    case 7: to->i = *(const uint32_t *)place; break;
    case 9: to->f = *(const float *)place; break;
    default: return place;
  }
  return to;
}

// False when it does not fit.
static bool an_narrow(const an_type *t, const an_wide_number *from, void *place) {
  switch (t->small) {
    case 1: *(int8_t *)place = (int8_t)from->i; return *(int8_t *)place == from->i;
    case 2: *(int16_t *)place = (int16_t)from->i; return *(int16_t *)place == from->i;
    case 3: *(int32_t *)place = (int32_t)from->i; return *(int32_t *)place == from->i;
    case 5: *(uint8_t *)place = (uint8_t)from->i; return *(uint8_t *)place == from->i;
    case 6: *(uint16_t *)place = (uint16_t)from->i; return *(uint16_t *)place == from->i;
    case 7: *(uint32_t *)place = (uint32_t)from->i; return *(uint32_t *)place == from->i;
    default: *(float *)place = (float)from->f; return __builtin_isfinite(*(float *)place);
  }
}

static _Noreturn __attribute__((cold, noinline)) void an_no_fit(int64_t n, const char *list, const char *range, int line) {
  char b[160];
  snprintf(b, sizeof b, "%lld does not fit in this `%s`. Its numbers go %s", (long long)n, list, range);
  an_stop(line, b);
}

static inline int64_t an_fit(int64_t n, int64_t least, int64_t most, const char *list, const char *range, int line) {
  if (__builtin_expect(n < least || n > most, 0)) an_no_fit(n, list, range, line);
  return n;
}

static inline float an_fit_float(double x, int line) {
  float small = (float)x;
  if (__builtin_expect(!__builtin_isfinite(small), 0)) an_stop(line, "This number is too big for a `[float32]`");
  return small;
}

// Where the value itself is, for a value that may be null.
static const void *an_inside(const an_type *t, const void *place) {
  if (!t->maybe || t->kind >= AN_TEXT) return place;
  size_t offset = t->kind == AN_BOOL ? offsetof(an_maybe_bool, v) : t->kind == AN_DECIMAL ? offsetof(an_maybe_dec, v) : offsetof(an_maybe_int, v);
  return (const char *)place + offset;
}

static void an_put_value(an_buf *b, const an_type *t, const void *place) {
  an_str *text = NULL;
  an_wide_number wide;
  place = an_wide(t, place, &wide);
  if (an_is_null(t, place)) {
    an_put_c(b, "null");
    return;
  }
  place = an_inside(t, place);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  switch (t->kind) {
    case AN_BOOL: text = an_text_bool(*(const bool *)place); break;
    case AN_INT: text = an_text_int(*(const int64_t *)place); break;
    case AN_FLOAT: text = an_text_float(*(const double *)place); break;
    case AN_DECIMAL: text = an_text_dec(*(const an_dec *)place); break;
    case AN_TIME: text = an_text_time(*(const int64_t *)place); break;
    case AN_TEXT: an_put_quoted(b, p); return;
    case AN_LIST: {
      const an_list *l = p;
      an_put_c(b, "[");
      for (int64_t i = 0; i < l->len; i++) {
        if (i) an_put_c(b, ", ");
        an_put_value(b, t->item, l->data + (size_t)i * t->item->size);
      }
      an_put_c(b, "]");
      return;
    }
    case AN_MAP: {
      const an_map *m = p;
      an_put_c(b, t->is_set ? "Set([" : "{");
      for (int64_t i = 0, shown = 0; i < m->used; i++) {
        if (!m->hashes[i]) continue;
        if (shown++) an_put_c(b, ", ");
        an_put_value(b, t->key, &m->keys[i]);
        if (t->is_set) continue;
        an_put_c(b, ": ");
        an_put_value(b, t->item, m->values + (size_t)i * t->item->size);
      }
      an_put_c(b, t->is_set ? "])" : "}");
      return;
    }
    case AN_ENUM: {
      const an_enum *e = p;
      const an_choice *c = &t->choices[e->choice];
      if (t->is_union) {
        an_put_value(b, c->fields[0].type, (const char *)e + c->fields[0].offset);
        return;
      }
      an_put_c(b, c->name);
      for (int i = 0; i < c->field_count; i++) {
        an_put_c(b, i ? ", " : "(");
        an_put_value(b, c->fields[i].type, (const char *)e + c->fields[i].offset);
      }
      if (c->field_count) an_put_c(b, ")");
      return;
    }
    case AN_OBJECT: an_put_c(b, ((const an_head *)p)->type->name); return;
    default: an_put_c(b, "function"); return;
  }
  an_put(b, text->data, text->len);
  an_release(text);
}

static an_str *an_text_of(const an_type *t, const void *place) {
  if (t->is_union) { // int | string: text is shown without quotes, as in "{name}"
    const an_enum *e = *(an_enum *const *)place;
    const an_field *f = &t->choices[e->choice].fields[0];
    t = f->type;
    place = (const char *)e + f->offset;
    if (t->kind == AN_TEXT) return an_keep(*(an_str *const *)place);
  }
  an_buf b = {0};
  an_put_value(&b, t, place);
  return an_buf_text(&b);
}

// ---------- Comparing any two values ----------

static int64_t an_find_key(const an_map *m, an_key key);

// The class of the left one decides.
static bool an_same_object(const an_head *a, const an_head *b) {
  return a == b || (a->type->equal && a->type->equal((an_head *)a, (an_head *)b));
}

static bool an_equal(const an_type *t, const void *a, const void *b);

// (1, 2) == (1, 2): several values together are equal when each of them is.
static bool an_same_parts(an_head *a, an_head *b) {
  bool same = a->type == b->type;
  for (int i = 0; same && i < a->type->field_count; i++) {
    const an_field *f = &a->type->fields[i];
    same = an_equal(f->type, (char *)a + f->offset, (char *)b + f->offset);
  }
  return same;
}

static bool an_equal(const an_type *t, const void *a, const void *b) {
  an_wide_number wide_a, wide_b;
  a = an_wide(t, a, &wide_a);
  b = an_wide(t, b, &wide_b);
  bool no_a = an_is_null(t, a), no_b = an_is_null(t, b);
  if (no_a || no_b) return no_a && no_b;
  a = an_inside(t, a);
  b = an_inside(t, b);
  if (t->kind >= AN_TEXT) {
    a = *(void *const *)a;
    b = *(void *const *)b;
  }
  switch (t->kind) {
    case AN_BOOL: return *(const bool *)a == *(const bool *)b;
    case AN_INT: case AN_TIME: return *(const int64_t *)a == *(const int64_t *)b;
    case AN_FLOAT: return *(const double *)a == *(const double *)b;
    case AN_DECIMAL: return *(const an_dec *)a == *(const an_dec *)b;
    case AN_TEXT: return an_same(a, b);
    case AN_LIST: {
      const an_list *x = a, *y = b;
      if (x == y) return true;
      if (x->len != y->len) return false;
      for (size_t i = 0, size = t->item->size; i < (size_t)x->len; i++)
        if (!an_equal(t->item, x->data + i * size, y->data + i * size)) return false;
      return true;
    }
    case AN_MAP: {
      const an_map *x = a, *y = b;
      if (x == y) return true;
      if (x->len != y->len) return false;
      for (size_t i = 0, size = t->item->size; i < (size_t)x->used; i++) {
        if (!x->hashes[i]) continue;
        int64_t k = an_find_key(y, x->keys[i]);
        if (k < 0 || !an_equal(t->item, x->values + i * size, y->values + (size_t)k * size)) return false;
      }
      return true;
    }
    case AN_ENUM: {
      const an_enum *x = a, *y = b;
      if (x == y) return true;
      if (x->choice != y->choice) return false;
      const an_choice *c = &t->choices[x->choice];
      for (int i = 0; i < c->field_count; i++)
        if (!an_equal(c->fields[i].type, (const char *)x + c->fields[i].offset, (const char *)y + c->fields[i].offset)) return false;
      return true;
    }
    case AN_OBJECT: return an_same_object(a, b);
    default: return a == b;
  }
}

// ---------- Lists ----------

static an_list *an_new_list(const an_type *type, int64_t cap) {
  an_list *l = an_new(type, sizeof *l);
  if (cap) l->data = an_grow(NULL, (size_t)cap, type->item->size);
  l->cap = cap;
  return l;
}

// The new list takes over the items.
static an_list *an_list_of(const an_type *type, int64_t len, const void *items) {
  an_list *l = an_new_list(type, len);
  if (len) memcpy(l->data, items, (size_t)len * type->item->size);
  l->len = len;
  return l;
}

// Makes a real copy when someone else uses the same list.
static __attribute__((noinline)) void an_copy_list(an_list **place) {
  an_list *old = *place, *l = an_list_of(old->head.type, old->len, old->data);
  an_visit(&l->head, an_keep_part);
  *place = l;
  an_drop(old);
}

static inline void an_own_list(an_list **place) {
  if ((*place)->head.count != 1) an_copy_list(place);
}

static _Noreturn __attribute__((cold, noinline)) void an_bad_position(const an_list *l, int64_t i, int line) {
  char b[120];
  if (l->len) snprintf(b, sizeof b, "Position %lld is not in this list. Its positions are 0 to %lld", (long long)i, (long long)l->len - 1);
  else snprintf(b, sizeof b, "Position %lld is not in this list, because it is empty", (long long)i);
  an_stop(line, b);
}

static inline void an_check_position(const an_list *l, int64_t i, int line) {
  if (__builtin_expect(i < 0 || i >= l->len, 0)) an_bad_position(l, i, line);
}

static __attribute__((noinline)) void an_list_add_slow(an_list **place, const void *item) {
  an_own_list(place);
  an_list *l = *place;
  size_t size = l->head.type->item->size;
  if (l->len == l->cap) l->data = an_grow_twice(l->data, &l->cap, size);
  if (size == 8) memcpy(l->data + (size_t)l->len++ * 8, item, 8);
  else memcpy(l->data + (size_t)l->len++ * size, item, size);
}

// Almost always there is room, and nobody else has the list.
static inline void an_list_add(an_list **place, const void *item) {
  an_list *l = *place;
  if (__builtin_expect(l->head.count == 1 && l->len < l->cap && l->head.type->item->size == 8, 1)) memcpy(l->data + (size_t)l->len++ * 8, item, 8);
  else an_list_add_slow(place, item);
}

// `size` is known when the program is compiled, so this is as fast.
static inline void an_list_add_small(an_list **place, const void *item, size_t size) {
  an_list *l = *place;
  if (__builtin_expect(l->head.count == 1 && l->len < l->cap, 1)) memcpy(l->data + (size_t)l->len++ * size, item, size);
  else an_list_add_slow(place, item);
}

// Adds the numbers of a list whose numbers have another size.
static __attribute__((unused)) void an_add_sizes(an_list **place, const an_list *from, const char *list, const char *range, int line) {
  const an_type *t = from->head.type->item, *to = (*place)->head.type->item;
  for (int64_t i = 0; i < from->len; i++) {
    an_wide_number wide, small;
    const an_wide_number *n = an_wide(t, from->data + (size_t)i * t->size, &wide);
    if (!to->small) an_list_add_slow(place, n);
    else if (an_narrow(to, n, &small)) an_list_add_slow(place, &small);
    else if (to->kind == AN_FLOAT) an_stop(line, "This number is too big for a `[float32]`");
    else an_no_fit(n->i, list, range, line);
  }
}

static void an_list_remove(an_list **place, int64_t i, int line) {
  an_check_position(*place, i, line);
  an_own_list(place);
  an_list *l = *place;
  const an_type *item = l->head.type->item;
  char *at = l->data + (size_t)i * item->size;
  void *old = NULL;
  if (item->kind >= AN_TEXT) memcpy(&old, at, sizeof old);
  l->len--;
  memmove(at, at + item->size, (size_t)(l->len - i) * item->size);
  if (item->kind == AN_TEXT) an_release(old);
  else an_drop(old);
}

static bool an_list_contains(const an_list *l, const void *item) {
  const an_type *t = l->head.type->item;
  for (int64_t i = 0; i < l->len; i++)
    if (an_equal(t, l->data + (size_t)i * t->size, item)) return true;
  return false;
}

static int an_compare(const an_type *t, const char *a, const char *b) {
#define AN_COMPARE(type) return (*(const type *)a > *(const type *)b) - (*(const type *)a < *(const type *)b)
  switch (t->kind) {
    case AN_INT: case AN_TIME: AN_COMPARE(int64_t);
    case AN_FLOAT: AN_COMPARE(double);
    case AN_DECIMAL: AN_COMPARE(an_dec);
    default: {
      const an_str *x = *(void *const *)a, *y = *(void *const *)b;
      int c = memcmp(x->data, y->data, (size_t)(x->len < y->len ? x->len : y->len));
      return c ? c : (x->len > y->len) - (x->len < y->len);
    }
  }
}

static an_str *an_list_join(const an_list *l, const an_str *between) {
  int64_t len = 0;
  for (int64_t i = 0; i < l->len; i++)
    if (__builtin_add_overflow(len, ((an_str **)l->data)[i]->len + (i ? between->len : 0), &len) || len > INT64_MAX / 4) an_stop(0, "This text is too long");
  an_str *all = an_new_text(len);
  char *to = all->data;
  for (int64_t i = 0; i < l->len; i++) {
    const an_str *s = ((an_str **)l->data)[i];
    if (i) an_copy(to, between->data, (size_t)between->len), to += between->len;
    an_copy(to, s->data, (size_t)s->len);
    to += s->len;
  }
  return all;
}

// ---------- Maps ----------

static uint64_t an_seed[2];

// Keys may come from outside, so the hash uses a secret that is new in every run. Otherwise
// someone could send many keys that land in the same place and make the program very slow.
static void an_start_hash(void) {
#ifdef _WIN32
  bool ok = SystemFunction036(an_seed, sizeof an_seed);
#else
  bool ok = an_system_random(an_seed, sizeof an_seed);
#endif
  if (!ok) an_stop(0, "The computer gave no random numbers");
  an_seed[0] |= 1;
}

#define AN_TURN(x, n) ((x) << (n) | (x) >> (64 - (n)))
static inline void an_mix(uint64_t v[4]) {
  v[0] += v[1], v[1] = AN_TURN(v[1], 13) ^ v[0], v[0] = AN_TURN(v[0], 32);
  v[2] += v[3], v[3] = AN_TURN(v[3], 16) ^ v[2];
  v[0] += v[3], v[3] = AN_TURN(v[3], 21) ^ v[0];
  v[2] += v[1], v[1] = AN_TURN(v[1], 17) ^ v[2], v[2] = AN_TURN(v[2], 32);
}

// SipHash-1-3
static uint64_t an_hash(const char *data, size_t len) {
  if (!an_seed[0]) an_start_hash();
  uint64_t v[4] = {an_seed[0] ^ 0x736f6d6570736575u, an_seed[1] ^ 0x646f72616e646f6du, an_seed[0] ^ 0x6c7967656e657261u, an_seed[1] ^ 0x7465646279746573u};
  uint64_t last = (uint64_t)len << 56, word;
  for (; len >= 8; len -= 8, data += 8) {
    memcpy(&word, data, 8);
    v[3] ^= word;
    an_mix(v);
    v[0] ^= word;
  }
  for (size_t i = 0; i < len; i++) last |= (uint64_t)(unsigned char)data[i] << (8 * i);
  v[3] ^= last;
  an_mix(v);
  v[0] ^= last;
  v[2] ^= 0xff;
  for (int i = 0; i < 3; i++) an_mix(v);
  return v[0] ^ v[1] ^ v[2] ^ v[3];
}

static bool an_text_keys(const an_map *m) { return m->head.type->key->kind == AN_TEXT; }

// Multiplies to 128 bits, and puts both halves together.
static inline uint64_t an_fold(uint64_t a, uint64_t b) { unsigned __int128 r = (unsigned __int128)a * b; return (uint64_t)r ^ (uint64_t)(r >> 64); }

// For up to 16 bytes, as in wyhash: Go uses it for its maps too. Each number is mixed with the secret of this run first.
static inline uint64_t an_hash_words(const uint64_t w[2], uint64_t len) {
  if (__builtin_expect(!an_seed[0], 0)) an_start_hash();
  uint64_t h = an_fold(w[0] ^ an_seed[0] ^ 0xa0761d6478bd642fu, w[1] ^ an_seed[1] ^ 0xe7037ed1a0b428dbu);
  return an_fold(h ^ an_seed[1] ^ 0x8ebc6af09c88c6e3u, len ^ an_seed[0] ^ 0x589965cc75374cc3u);
}

static inline uint64_t an_hash_key(const an_map *m, an_key key) {
  uint64_t h, w[2] = {(uint64_t)key.i, 0};
  if (!an_text_keys(m)) h = an_hash_words(w, 8);
  else if (key.s->len > 16) h = an_hash(key.s->data, (size_t)key.s->len);
  else an_words(key.s->data, (size_t)key.s->len, w), h = an_hash_words(w, (uint64_t)key.s->len);
  return h ? h : 1;
}

#define AN_PLACE_GONE UINT32_MAX // the item was removed, but others may come after it
static int64_t an_find_hash(const an_map *m, an_key key, uint64_t hash) {
  if (!m->len) return -1;
  uint64_t mask = (uint64_t)m->cap * 2 - 1;
  bool text = an_text_keys(m);
  int64_t last = m->last;
  if (last < m->used && m->hashes[last] == hash && (text ? an_same(m->keys[last].s, key.s) : m->keys[last].i == key.i)) return last;
  for (uint64_t at = hash & mask, p; (p = m->places[at]); at = (at + 1) & mask) {
    if ((p ^ hash) >> 32 || (uint32_t)p == AN_PLACE_GONE) continue;
    int64_t i = (int64_t)(uint32_t)p - 1;
    if ((text ? an_same(m->keys[i].s, key.s) : m->keys[i].i == key.i)) return ((an_map *)m)->last = i;
  }
  return -1;
}

static int64_t an_find_key(const an_map *m, an_key key) { return m->len ? an_find_hash(m, key, an_hash_key(m, key)) : -1; }

static void an_place(an_map *m, int64_t i) {
  uint64_t mask = (uint64_t)m->cap * 2 - 1, at = m->hashes[i] & mask;
  while (m->places[at]) at = (at + 1) & mask;
  m->places[at] = m->hashes[i] >> 32 << 32 | (uint64_t)(i + 1);
}

// Moves the items of `from` into `m`, with room for `cap`, and leaves out removed ones.
static void an_map_resize(an_map *m, const an_map *from, int64_t cap) {
  size_t size = m->head.type->item->size;
  if (cap > INT32_MAX) an_stop(0, "This map is too big");
  uint64_t *hashes = an_grow(NULL, (size_t)cap, sizeof *hashes);
  an_key *keys = an_grow(NULL, (size_t)cap, sizeof *keys);
  char *values = an_grow(NULL, (size_t)cap, size);
  uint64_t *places = an_get((size_t)cap * 2 * sizeof *places);
  int64_t n = 0;
  for (int64_t i = 0; i < from->used; i++) {
    if (!from->hashes[i]) continue;
    hashes[n] = from->hashes[i];
    keys[n] = from->keys[i];
    memcpy(values + (size_t)n++ * size, from->values + (size_t)i * size, size);
  }
  if (m == from) {
    free(m->hashes);
    free(m->keys);
    free(m->values);
    free(m->places);
  }
  m->hashes = hashes, m->keys = keys, m->values = values, m->places = places;
  m->len = m->used = n;
  m->last = 0;
  m->cap = cap;
  for (int64_t i = 0; i < n; i++) an_place(m, i);
}

static an_map *an_new_map(const an_type *type) { return an_new(type, sizeof(an_map)); }

static void an_own_map(an_map **place) {
  an_map *old = *place;
  if (old->head.count == 1) return;
  an_map *m = an_new_map(old->head.type);
  if (old->len) {
    an_map_resize(m, old, old->cap);
    an_visit(&m->head, an_keep_part);
  }
  *place = m;
  an_drop(old);
}

// Where the value is, or NULL.
static void *an_map_get(const an_map *m, an_key key) {
  int64_t i = an_find_key(m, key);
  return i < 0 ? NULL : m->values + (size_t)i * m->head.type->item->size;
}

// The map takes over the key and the value.
static void an_map_set(an_map **place, an_key key, const void *value) {
  an_own_map(place);
  an_map *m = *place;
  const an_type *item = m->head.type->item;
  // Often the program has just read the same key: counts.set(word, (counts.get(word) ?? 0) + 1)
  int64_t i = m->last;
  uint64_t hash = 0;
  if (i >= m->used || !m->hashes[i] || !(an_text_keys(m) ? an_same(m->keys[i].s, key.s) : m->keys[i].i == key.i)) hash = an_hash_key(m, key), i = an_find_hash(m, key, hash);
  if (i >= 0) {
    char *at = m->values + (size_t)i * item->size;
    void *old = NULL;
    if (item->kind >= AN_TEXT) memcpy(&old, at, sizeof old);
    if (item->size == 8) memcpy(at, value, 8);
    else memcpy(at, value, item->size);
    if (an_text_keys(m)) an_release(key.s);
    if (item->kind == AN_TEXT) an_release(old);
    else an_drop(old);
    return;
  }
  if (m->used == m->cap) an_map_resize(m, m, !m->cap ? 8 : m->len * 2 <= m->cap ? m->cap : m->cap * 2);
  i = m->used++;
  m->len++;
  m->hashes[i] = hash;
  m->keys[i] = key;
  memcpy(m->values + (size_t)i * item->size, value, item->size);
  an_place(m, i);
}

static void an_map_remove(an_map **place, an_key key) {
  if (an_find_key(*place, key) < 0) return;
  an_own_map(place);
  an_map *m = *place;
  const an_type *item = m->head.type->item;
  int64_t i = an_find_key(m, key);
  an_key old_key = m->keys[i];
  void *old = NULL;
  if (item->kind >= AN_TEXT) memcpy(&old, m->values + (size_t)i * item->size, sizeof old);
  uint64_t mask = (uint64_t)m->cap * 2 - 1, at = m->hashes[i] & mask;
  while ((uint32_t)m->places[at] != (uint32_t)i + 1) at = (at + 1) & mask;
  m->places[at] |= AN_PLACE_GONE;
  m->hashes[i] = 0;
  if (!--m->len) {
    m->used = 0;
    memset(m->places, 0, (size_t)m->cap * 2 * sizeof *m->places);
  }
  if (an_text_keys(m)) an_release(old_key.s);
  if (item->kind == AN_TEXT) an_release(old);
  else an_drop(old);
}

static an_list *an_map_keys(const an_type *type, const an_map *m) {
  an_list *l = an_new_list(type, m->len);
  size_t size = type->item->size;
  for (int64_t i = 0; i < m->used; i++)
    if (m->hashes[i]) memcpy(l->data + (size_t)l->len++ * size, &m->keys[i], size);
  an_visit(&l->head, an_keep_part);
  return l;
}

// ---------- Working with text ----------

static int64_t an_text_length(const an_str *s) {
  const uint64_t ones = 0x0101010101010101u;
  int64_t n = s->len, i = 0;
  while (i + 8 <= s->len) { // 8 bytes at a time: a byte that only continues a letter begins with the bits 10
    uint64_t more = 0;
    for (int64_t end = s->len - i > 255 * 8 ? i + 255 * 8 : s->len; i + 8 <= end; i += 8) {
      uint64_t w = an_word(s->data + i);
      more += w >> 7 & ~w >> 6 & ones; // 8 small counts, each up to 255
    }
    more = (more & 0x00FF00FF00FF00FFu) + (more >> 8 & 0x00FF00FF00FF00FFu);
    n -= (int64_t)(more * 0x0001000100010001u >> 48);
  }
  for (; i < s->len; i++) n -= ((unsigned char)s->data[i] & 0xC0) == 0x80;
  return n;
}

static an_str *an_part(const an_str *s, int64_t start, int64_t end) {
  an_str *t = an_new_text(end - start);
  an_copy(t->data, s->data + start, (size_t)(end - start));
  return t;
}

static bool an_is_space(char c) { return c == ' ' || (c >= '\t' && c <= '\r'); }

// How many bytes the space at the start of `p` takes. 0 when it is something else. People often paste
// spaces that are not the normal one, such as U+00A0.
static int an_space_size(const char *p, int64_t left) {
  if (left > 0 && an_is_space(*p)) return 1;
  if (left > 1 && !memcmp(p, "\xC2\xA0", 2)) return 2;
  if (left < 3) return 0;
  const unsigned char *u = (const unsigned char *)p;
  if (u[0] == 0xE2 && u[1] == 0x80 && ((u[2] >= 0x80 && u[2] <= 0x8A) || u[2] == 0xA8 || u[2] == 0xA9 || u[2] == 0xAF)) return 3;
  return !memcmp(p, "\xE3\x80\x80", 3) || !memcmp(p, "\xEF\xBB\xBF", 3) || !memcmp(p, "\xE2\x81\x9F", 3) ? 3 : 0;
}

static an_str *an_trim_sides(const an_str *s, bool left, bool right) {
  int64_t start = 0, end = s->len;
  for (int n; left && (n = an_space_size(s->data + start, end - start)); start += n) {}
  while (right && end > start) {
    int64_t at = end - 1;
    while (at > start && ((unsigned char)s->data[at] & 0xC0) == 0x80) at--;
    if (an_space_size(s->data + at, end - at) != end - at) break;
    end = at;
  }
  return an_part(s, start, end);
}
static an_str *an_trim(const an_str *s) { return an_trim_sides(s, true, true); }

// Where `part` starts in `s`, at or after `from`. -1 when it is not there.
static int64_t an_find(const an_str *s, const an_str *part, int64_t from) {
  if (!part->len) return from;
  if (part->len == 1) { // often it is only a few letters away. Then 8 bytes at a time are quicker than a call
    const uint64_t ones = 0x0101010101010101u, letter = ones * (unsigned char)part->data[0];
    for (int64_t near = from + 32; from + 8 <= s->len && from < near; from += 8) {
      uint64_t x = an_word(s->data + from) ^ letter, zero = (x - ones) & ~x & ones << 7; // its lowest bit is in the first byte that is the letter
      if (zero) return from + (__builtin_ctzll(zero) >> 3);
    }
    if (from >= s->len) return -1;
    const char *p = memchr(s->data + from, part->data[0], (size_t)(s->len - from));
    return p ? p - s->data : -1;
  }
  // The same for longer parts.
  for (int64_t most = s->len - part->len, near = from + 16; from <= most && from < near; from++)
    if (s->data[from] == part->data[0] && (part->len == 1 || !memcmp(s->data + from, part->data, (size_t)part->len))) return from;
  while (from <= s->len - part->len) {
    const char *p = memchr(s->data + from, part->data[0], (size_t)(s->len - part->len - from + 1));
    if (!p) return -1;
    if (!memcmp(p, part->data, (size_t)part->len)) return p - s->data;
    from = p - s->data + 1;
  }
  return -1;
}

static bool an_contains(const an_str *s, const an_str *part) { return an_find(s, part, 0) >= 0; }
static bool an_starts_with(const an_str *s, const an_str *part) { return part->len <= s->len && !memcmp(s->data, part->data, (size_t)part->len); }
static bool an_ends_with(const an_str *s, const an_str *part) { return part->len <= s->len && !memcmp(s->data + s->len - part->len, part->data, (size_t)part->len); }

// Splitting by "" gives every character.
static an_list *an_split(const an_type *type, const an_str *s, const an_str *by) {
  an_list *l = an_new_list(type, 0);
  for (int64_t start = 0, end;; start = end + by->len) {
    if (by->len) {
      end = an_find(s, by, start);
    } else {
      if (start == s->len) return l;
      for (end = start + 1; end < s->len && ((unsigned char)s->data[end] & 0xC0) == 0x80; end++) {}
    }
    an_str *part = an_part(s, start, end < 0 ? s->len : end);
    an_list_add(&l, &part);
    if (end < 0) return l;
  }
}

// for word in text.split(" ") { }: makes each part only when the loop wants it, so there is no list.
typedef struct { const an_str *s, *by; int64_t start; bool ended; int64_t room; } an_split_walk;

static bool an_split_next(an_split_walk *w, an_str **part) {
  if (w->ended || (!w->by->len && w->start == w->s->len)) return an_release(*part), *part = NULL, false;
  int64_t start = w->start, end;
  if (w->by->len) end = an_find(w->s, w->by, start);
  else {
    for (end = start + 1; end < w->s->len && ((unsigned char)w->s->data[end] & 0xC0) == 0x80; end++) {}
  }
  w->ended = end < 0;
  w->start = end + w->by->len;
  int64_t len = (end < 0 ? w->s->len : end) - start;
  if (!*part || (*part)->count != 1 || len > w->room) { // else nobody kept the last part, so its memory is used again
    an_release(*part);
    *part = NULL;
    *part = an_new_text(w->room = len < 16 ? 16 : len);
  }
  (*part)->len = len;
  if (len <= 16 && start + 16 <= w->s->len) memcpy((*part)->data, w->s->data + start, 16); // there is room for 16, and so there is no choice to make
  else an_copy((*part)->data, w->s->data + start, (size_t)len);
  return true;
}

static an_str *an_replace(const an_str *s, const an_str *old, const an_str *new) {
  an_buf b = {0};
  int64_t start = 0, at;
  while (old->len && (at = an_find(s, old, start)) >= 0) {
    an_put(&b, s->data + start, at - start);
    an_put(&b, new->data, new->len);
    start = at + old->len;
  }
  an_put(&b, s->data + start, s->len - start);
  return an_buf_text(&b);
}

// Letters that come in pairs, a capital and then its small letter.
static bool an_capital_is_even(unsigned c) {
  return (c >= 0x100 && c <= 0x137 && c != 0x130 && c != 0x131) || (c >= 0x14A && c <= 0x177) || (c >= 0x460 && c <= 0x481) || (c >= 0x48A && c <= 0x4BF) || (c >= 0x4D0 && c <= 0x52F);
}
static bool an_capital_is_odd(unsigned c) { return (c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E) || (c >= 0x4C1 && c <= 0x4CE); }

// Latin, Greek and Cyrillic letters below U+0800.
static unsigned an_change_letter(unsigned c, bool upper) {
  static const unsigned short odd[][2] = {{0x3AC, 0x386}, {0x3AD, 0x388}, {0x3AE, 0x389}, {0x3AF, 0x38A}, {0x3CC, 0x38C}, {0x3CD, 0x38E}, {0x3CE, 0x38F}, {0xFF, 0x178}, {0x4CF, 0x4C0}};
  if (an_capital_is_even(c)) return upper ? c & ~1u : c | 1;
  if (an_capital_is_odd(c)) return upper ? c - !(c & 1) : c + (c & 1);
  for (size_t i = 0; i < sizeof odd / sizeof *odd; i++)
    if (c == odd[i][!upper]) return odd[i][upper];
  if (upper) {
    if ((c >= 0xE0 && c <= 0xFE && c != 0xF7) || (c >= 0x3B1 && c <= 0x3CB && c != 0x3C2) || (c >= 0x430 && c <= 0x44F)) return c - 32;
    if (c == 0x3C2) return 0x3A3;
    if (c >= 0x450 && c <= 0x45F) return c - 80;
  } else {
    if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3AB && c != 0x3A2) || (c >= 0x410 && c <= 0x42F)) return c + 32;
    if (c >= 0x400 && c <= 0x40F) return c + 80;
  }
  return c;
}

static an_str *an_change_case(const an_str *s, bool upper) {
  an_str *t = an_part(s, 0, s->len);
  for (int64_t i = 0; i < t->len; i++) {
    unsigned char c = (unsigned char)t->data[i];
    if (c < 0x80) {
      if (upper ? c >= 'a' && c <= 'z' : c >= 'A' && c <= 'Z') t->data[i] = (char)(c ^ 32);
    } else if (c >= 0xC2 && c < 0xE0 && i + 1 < t->len) {
      unsigned letter = an_change_letter((c & 31u) << 6 | ((unsigned char)t->data[i + 1] & 63u), upper);
      t->data[i++] = (char)(0xC0 | letter >> 6);
      t->data[i] = (char)(0x80 | (letter & 63));
    }
  }
  return t;
}

// ---------- Reading numbers from text ----------

static void an_not_a_number(const an_str *s, const char *problem, int line) {
  int64_t len = s->len < 40 ? s->len : 40;
  while (len < s->len && ((unsigned char)s->data[len] & 0xC0) == 0x80) len--;
  an_buf b = {0};
  an_put_c(&b, "\"");
  an_put(&b, s->data, len);
  an_put_c(&b, len < s->len ? "...\" " : "\" ");
  an_put_c(&b, problem);
  an_fail_as("badInput", an_buf_text(&b), line);
}

static const char *an_skip_digits(const char *p, const char *end) {
  while (p < end && *p >= '0' && *p <= '9') p++;
  return p;
}

// Does the text look like -12.5 ? `exponent` also allows 1e9.
static bool an_looks_like_number(const an_str *s, bool point, bool exponent) {
  const char *p = s->data, *end = p + s->len, *start;
  if (p < end && *p == '-') p++;
  start = p;
  if ((p = an_skip_digits(p, end)) == start) return false;
  if (point && p < end && *p == '.') {
    start = ++p;
    if ((p = an_skip_digits(p, end)) == start) return false;
  }
  if (exponent && p < end && (*p == 'e' || *p == 'E')) {
    p++;
    if (p < end && (*p == '-' || *p == '+')) p++;
    start = p;
    if ((p = an_skip_digits(p, end)) == start) return false;
  }
  return p == end;
}

// Color(text): is the text this name, and what to say when it is none of them.
static bool an_is_written(const an_str *s, const char *name) { return (size_t)s->len == strlen(name) && !memcmp(s->data, name, (size_t)s->len); }
static __attribute__((noinline)) void an_not_one_of(const an_str *s, const char *names, int line) {
  an_buf b = {0};
  an_put_c(&b, "is not one of: ");
  an_put_c(&b, names);
  an_put(&b, "", 1);
  an_not_a_number(s, b.data, line);
  free(b.data);
}

// int(text): a wrong text stops the program, as a mistake does.
static _Noreturn __attribute__((cold, noinline)) void an_stop_failed(int line) {
  static char message[400]; // the end of this task may give its memory back
  an_str *s = an_take_failure();
  int64_t len = s->len < 396 ? s->len : 396;
  while (len < s->len && len && ((unsigned char)s->data[len] & 0xC0) == 0x80) len--;
  memcpy(message, s->data, (size_t)len);
  message[len] = 0;
  an_release(s);
  an_stop(line, message);
}

static int64_t an_parse_int(const an_str *s, int line) {
  if (!an_looks_like_number(s, false, false)) return an_not_a_number(s, "is not a whole number", line), 0;
  bool minus = s->data[0] == '-';
  int64_t n = 0; // counted down, because the lowest number has no positive twin
  for (int64_t i = minus; i < s->len; i++)
    if (__builtin_mul_overflow(n, 10, &n) || __builtin_sub_overflow(n, s->data[i] - '0', &n)) return an_not_a_number(s, "is too big for `int`", line), 0;
  if (!minus && n == INT64_MIN) return an_not_a_number(s, "is too big for `int`", line), 0;
  return minus ? n : -n;
}

static double an_parse_float(const an_str *s, int line) {
  if (!an_looks_like_number(s, true, true)) return an_not_a_number(s, "is not a number", line), 0;
  char *copy = an_get((size_t)s->len + 1);
  memcpy(copy, s->data, (size_t)s->len);
  double x = an_read_float(copy);
  free(copy);
  if (x - x != 0) return an_not_a_number(s, "is too big for `float`", line), 0;
  return x;
}

static an_dec an_parse_dec(const an_str *s, int line) {
  if (!an_looks_like_number(s, true, false)) return an_not_a_number(s, "is not a number", line), 0;
  bool minus = s->data[0] == '-';
  int after = -1;
  an_dec n = 0;
  for (int64_t i = minus; i < s->len; i++) {
    int digit = s->data[i] - '0';
    if (s->data[i] == '.') {
      after = 0;
    } else if (after == 12) {
      if (digit) return an_not_a_number(s, "has more than 12 digits after the point", line), 0;
    } else {
      if (__builtin_mul_overflow(n, 10, &n) || __builtin_add_overflow(n, digit, &n)) return an_not_a_number(s, "is too big for `decimal`", line), 0;
      if (after >= 0) after++;
    }
  }
  for (int i = after < 0 ? 0 : after; i < 12; i++)
    if (__builtin_mul_overflow(n, 10, &n)) return an_not_a_number(s, "is too big for `decimal`", line), 0;
  return minus ? -n : n;
}

// ---------- Tests and the end of the program ----------

static int an_failed_checks, an_failed_tests, an_tests;

static void an_expect_failed(int line, const char *op, const an_str *left, const an_str *right) {
  an_failed_checks++;
  if (an_test_quiet) return;
  an_test_place(line);
  printf("expected %.*s %s %.*s\n", (int)left->len, left->data, op, (int)right->len, right->data);
}

static void an_expect(bool ok, int line) {
  if (ok) return;
  an_failed_checks++;
  if (an_test_quiet) return;
  an_test_place(line);
  printf("expected true, but it was false\n");
}

static void an_test_failure(void) {
  if (!an_failure) return;
  an_failed_checks++;
  if (!an_test_quiet) an_test_place(an_failure_line), printf("stopped with an error: %.*s\n", (int)an_failure->len, an_failure->data);
  an_release(an_take_failure());
}

static char *an_test_marks; // 1 for each test that passed and 0 for the others, for needed_tests.c
static void an_test_done(const char *name) {
  if (an_tests % 1024 == 0) an_test_marks = realloc(an_test_marks, (size_t)an_tests + 1025);
  if (an_test_marks) an_test_marks[an_tests] = an_failed_checks ? '0' : '1';
  an_tests++;
  an_failed_tests += an_failed_checks > 0;
  printf("%s  %s\n", an_failed_checks ? "FAIL" : "ok  ", name);
}

#ifdef AN_FAKES // use fake clock, fake files. See fakes.h
typedef struct an_fake_mail_note { struct an_fake_mail_note *next; char *to, *text; } an_fake_mail_note;
static int64_t an_fake_ms;        // the time now, or 0
static an_str *an_fake_folder;    // where all files are, or NULL
static bool an_fake_network_on, an_fake_email_on;
static an_fake_mail_note *an_fake_mails;
static uint64_t an_fake_seed;     // random numbers, or 0
static void an_fakes_end(void);
#else
#define an_fakes_end() ((void)0)
#endif

static void an_test_once(void (*test)(void), void (*before)(void)) {
  if (before) before();
  an_failed_checks = 0;
  if (!AN_TEST_PLACE()) {
    an_in_test = true;
    test();
  } else {
    an_failed_checks++;
    an_test_stopped = true; // what it was using is not freed
  }
  an_in_test = false;
  an_test_failure();
  an_fakes_end();
}

static void an_run_test(const char *name, void (*test)(void)) {
  an_test_once(test, NULL);
  an_test_done(name);
}

static int an_finish(void) {
  if (fflush(stdout) || ferror(stdout)) return 1;
  if (!an_check_memory) return 0;
  int result = an_leaked ? 3 : 0;
  an_collect();
  an_live[AN_TEXT] = an_live_texts;
  for (int i = AN_TEXT; i < AN_KINDS; i++)
    if (an_live[i]) fprintf(stderr, "Memory: %lld %s were not freed\n", (long long)an_live[i], an_kind_names[i]), result = 3;
  return result;
}

static int an_finish_tests(void) {
  printf("\n%d passed, %d failed\n", an_tests - an_failed_tests, an_failed_tests);
  if (an_test_stopped) an_check_memory = false;
  int result = an_finish();
  const char *place = getenv("ASAAN_TESTS_FILE");
  FILE *f = place && !result && an_test_marks ? fopen(place, "wb") : NULL;
  if (f) fwrite(an_test_marks, 1, (size_t)an_tests, f), fclose(f);
  free(an_test_marks);
  return an_failed_tests ? 1 : result;
}

// ---------- Rules: string min 3 max 100, and type Percent = int min 0 max 100 ----------

#include "rules.h"

typedef struct an_rules {
  bool email, has_min, has_max;
  an_dec min, max;    // for text and lists: their length
  const char *only;   // for a file: ".jpg .png", or "*"
  int64_t max_bytes;
  int text;          // an_rule_kind
  const char *words, *from, *until, *same, *same_title;
  bool has_step;
  an_dec step;
} an_rules;

static __attribute__((unused)) bool an_rules_email(const char *text, int64_t len) {
  const char *p = text, *end = p + len, *at = memchr(p, '@', (size_t)len);
  if (!at || at == p || at - p > 64 || len > 254 || *p == '.' || at[-1] == '.') return false;
  for (const char *q = p; q < at; q++) {
    char low = (char)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q);
    if (!((low >= 'a' && low <= 'z') || (*q >= '0' && *q <= '9') || (*q && strchr(".!#$%&'*+/=?^_`{|}~-", *q))) || (*q == '.' && q[1] == '.')) return false;
  }
  int parts = 0;
  for (const char *start = at + 1, *q = start;; q++) {
    if (q == end || *q == '.') {
      if (q == start || q - start > 63 || *start == '-' || q[-1] == '-') return false;
      parts++;
      if (q == end) return parts > 1;
      start = q + 1;
      continue;
    }
    char low = (char)(*q >= 'A' && *q <= 'Z' ? *q + 32 : *q);
    if (!((low >= 'a' && low <= 'z') || (*q >= '0' && *q <= '9') || *q == '-')) return false;
  }
}

// Does the value at `place` follow the rules? Else `b` says what it must be, such as "must be at most 100".
static __attribute__((unused)) bool an_rules_ok(const an_rules *r, const an_type *t, const void *place, char *b, size_t room) {
  const char *unit = NULL;
  an_dec n = 0;
  bool low, high;
  if (!r || an_is_null(t, place)) return true;
  place = an_inside(t, place);
  if (t->kind == AN_TEXT) {
    const an_str *s = *(an_str *const *)place;
    int64_t i = 0;
    while (i < s->len && (s->data[i] == ' ' || (s->data[i] >= 9 && s->data[i] <= 13))) i++;
    if (i == s->len && ((r->has_min && r->min > 0) || r->email)) return snprintf(b, room, "is missing"), false;
    const char *wrong = an_rule_text(r->text, r->words, r->from, r->until, s->data, s->len, b, room);
    if (wrong && wrong != b) snprintf(b, room, "%s", wrong);
    if (wrong) return false;
    if (r->email && !an_rules_email(s->data, s->len)) return snprintf(b, room, "must be an email address, such as name@example.com"), false;
    n = (an_dec)an_text_length(s) * AN_ONE;
    unit = "letter";
  } else if (t->kind == AN_LIST) {
    n = (an_dec)(*(an_list *const *)place)->len * AN_ONE;
    unit = "item";
    const an_list *l = *(an_list *const *)place;
    for (int64_t i = 0; r->text && i < l->len; i++) {
      const an_str *one = ((an_str *const *)l->data)[i];
      const char *wrong = an_rule_text(r->text, r->words, r->from, r->until, one->data, one->len, b, room);
      if (wrong && wrong != b) snprintf(b, room, "%s", wrong);
      if (wrong) return false;
    }
  } else if (t->kind == AN_INT) n = (an_dec)*(const int64_t *)place * AN_ONE;
  else if (t->kind == AN_DECIMAL) n = *(const an_dec *)place;
  if (t->kind == AN_FLOAT) {
    double x = *(const double *)place;
    low = r->has_min && !(x >= (double)r->min / 1e12); // also for a number that is no number
    high = r->has_max && !(x <= (double)r->max / 1e12);
  } else low = r->has_min && n < r->min, high = r->has_max && n > r->max;
  if (!low && !high) {
    if (!r->has_step || unit || (n - (r->has_min ? r->min : 0)) % r->step == 0) return true;
    an_str *by = an_text_dec(r->step);
    snprintf(b, room, "must go in steps of %.*s", (int)by->len, by->data);
    an_release(by);
    return false;
  }
  an_str *wanted = an_text_dec(low ? r->min : r->max);
  bool one = wanted->len == 1 && *wanted->data == '1';
  if (unit && r->has_min && r->has_max && r->min == r->max) snprintf(b, room, "must have exactly %.*s %s%s", (int)wanted->len, wanted->data, unit, one ? "" : "s");
  else if (unit) snprintf(b, room, "must have at %s %.*s %s%s", low ? "least" : "most", (int)wanted->len, wanted->data, unit, one ? "" : "s");
  else snprintf(b, room, "must be at %s %.*s", low ? "least" : "most", (int)wanted->len, wanted->data);
  an_release(wanted);
  return false;
}

// Percent.from(n)
static __attribute__((unused)) void an_rules_need(const an_type *t, const void *place, int line) {
  char b[160], text[200];
  if (an_rules_ok(t->rules, t, place, b, sizeof b)) return;
  snprintf(text, sizeof text, "This %s", b);
  an_fail_as("badInput", an_from_c(text), line);
}

// ---------- The program ----------

#endif
