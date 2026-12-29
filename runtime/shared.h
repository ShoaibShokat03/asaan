// shared(value): one value that several cores may change. It lies in memory that all copies of the program can use.
//
// Only one at a time may work with it. Who that is stands in the memory itself, so when a copy ends in the middle of a
// change, the next one sees that and goes on with the value from before. A new value is written beside the old one.
#ifndef AN_SHARED_H
#define AN_SHARED_H
#include "pack.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_SHARED_ROOM ((size_t)(sizeof(void *) > 4 ? 64 : 8) << 20) // for one value

typedef struct {
  int32_t owner; // the number of its program, or 0
  int32_t which; // which of the two values counts
  int64_t room;
  char data[];   // two values
} an_shared_box;

typedef struct { an_head head; int64_t id; } an_shared; // as src/check_more.h makes it

typedef struct an_shared_map {
  struct an_shared_map *next;
  int64_t id;
  an_region region;
  bool is_mine; // made by this copy of the program
  int users;    // so many objects here
  an_owner *owner;
} an_shared_map;

static an_shared_map *an_shared_maps;
static an_shared_box *an_shared_busy; // `change` runs now
static void *an_shared_task;

static int32_t an_program_number(void) {
#ifdef _WIN32
  return (int32_t)GetCurrentProcessId();
#else
  return (int32_t)getpid();
#endif
}

static bool an_program_runs(int32_t number) {
#ifdef _WIN32
  HANDLE p = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)number);
  if (!p) return GetLastError() == ERROR_ACCESS_DENIED;
  bool runs = WaitForSingleObject(p, 0) == WAIT_TIMEOUT;
  CloseHandle(p);
  return runs;
#else
  return !kill(number, 0) || errno == EPERM;
#endif
}

static size_t an_shared_size(bool is_small) { return sizeof(an_shared_box) + 2 * (is_small ? 64 : AN_SHARED_ROOM); }

static an_shared_box *an_shared_find(const an_shared *s, bool is_small, int line) {
  for (an_shared_map *m = an_shared_maps; m; m = m->next) if (m->id == s->id) return (an_shared_box *)m->region.at;
  an_owner *old = an_owner_use(NULL);
  an_shared_map *m = an_get(sizeof *m);
  an_owner_use(old);
  m->id = s->id;
  if (!an_region_open(&m->region, s->id, an_shared_size(is_small), true)) {
    free(m);
    an_stop(line, "This shared value is not there any more");
  }
  m->next = an_shared_maps, an_shared_maps = m;
  return (an_shared_box *)m->region.at;
}

static void an_shared_close(an_shared_map **place) {
  an_shared_map *m = *place;
  *place = m->next;
  an_region_close(&m->region);
  free(m);
}

// The object in this copy of the program goes away. The others only look.
static void an_shared_end(an_head *h) {
  for (an_shared_map **m = &an_shared_maps; *m; m = &(*m)->next)
    if ((*m)->id == ((an_shared *)h)->id && (*m)->is_mine) {
      if (!--(*m)->users) an_shared_close(m);
      return;
    }
}

static void an_shared_again(an_head *h) {
  for (an_shared_map *m = an_shared_maps; m; m = m->next) if (m->id == ((an_shared *)h)->id && m->is_mine) m->users++;
}

#ifndef AN_NO_OWNERS
static void (*an_shared_owner_before)(an_owner *o);
static void an_shared_owner_end(an_owner *o) { // a visit that was broken off
  if (an_shared_owner_before) an_shared_owner_before(o);
  for (an_shared_map **m = &an_shared_maps; *m;) if ((*m)->is_mine && (*m)->owner == o) an_shared_close(m); else m = &(*m)->next;
}
#endif

static void an_shared_start(void) {
  if (an_unpack_shared) return;
  an_unpack_shared = an_shared_again;
#ifndef AN_NO_OWNERS
  an_shared_owner_before = an_on_owner_end;
  an_on_owner_end = an_shared_owner_end;
#endif
}

// After its work, a copy of the program needs no value of the others.
static void an_shared_forget(void) {
  for (an_shared_map **m = &an_shared_maps; *m;) if ((*m)->is_mine) m = &(*m)->next; else an_shared_close(m);
}

static void *an_shared_who(void) { return an_task_now ? (void *)an_task_now : (void *)&an_shared_busy; }

static void an_shared_lock(an_shared_box *b, int line) {
  int32_t me = an_program_number(), nobody = 0;
  if (an_shared_busy && an_shared_task == an_shared_who()) an_stop(line, "`change` cannot use a shared value inside it. Read what you need before it");
  an_shared_busy = NULL; // a `change` that was broken off by a mistake
  for (int turn = 0; !__atomic_compare_exchange_n(&b->owner, &nobody, me, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED); turn++) {
    int32_t other = nobody;
    nobody = 0;
    if (other == me || (turn > 200 && turn % 64 == 0 && !an_program_runs(other))) { // it will never give it back
      if (__atomic_compare_exchange_n(&b->owner, &other, me, false, __ATOMIC_ACQUIRE, __ATOMIC_RELAXED)) break;
    }
    if (turn < 100) {
#if defined(__x86_64__) || defined(__i386__)
      __builtin_ia32_pause();
#endif
    } else Sleep(turn < 200 ? 0 : 1);
  }
}

static void an_shared_unlock(an_shared_box *b) { __atomic_store_n(&b->owner, 0, __ATOMIC_RELEASE); }

static bool an_shared_small(const an_type *t) { return t->kind < AN_TEXT && t->size <= 64; }
static char *an_shared_value(an_shared_box *b, int which) { return b->data + (size_t)which * (size_t)b->room; }

static void an_shared_write(an_shared_box *b, const an_type *t, const void *value, int line) {
  int next = !b->which;
  size_t size = an_pack_size(t, value, line);
  if (size > (size_t)b->room) {
    an_shared_unlock(b);
    an_stop(line, "This is too big for a shared value. It can have 64 MB");
  }
  if (!an_shared_small(t) && !an_region_use(an_shared_value(b, next), size)) {
    an_shared_unlock(b);
    an_no_memory();
  }
  an_pack_to(an_shared_value(b, next), size, t, value, line);
  __atomic_store_n(&b->which, next, __ATOMIC_RELEASE);
}

static void *an_shared_new(const an_type *type, const an_type *t, const void *value, int line) {
  bool is_small = an_shared_small(t);
  an_shared_start();
  an_region_start();
  an_owner *old = an_owner_use(NULL);
  an_shared_map *m = an_get(sizeof *m);
  an_owner_use(old);
  m->id = an_region_id(), m->is_mine = true, m->users = 1, m->owner = an_now;
  if (!an_region_new(&m->region, m->id, an_shared_size(is_small), true) || !an_region_use(m->region.at, is_small ? an_shared_size(true) : sizeof(an_shared_box))) {
    free(m);
    an_stop(line, "The computer has no memory for a shared value");
  }
  m->next = an_shared_maps, an_shared_maps = m;
  an_shared_box *b = (an_shared_box *)m->region.at;
  b->room = is_small ? 64 : (int64_t)AN_SHARED_ROOM;
  an_shared_write(b, t, value, line);
  an_shared *s = an_new(type, sizeof *s);
  s->id = m->id;
  return s;
}

static void an_shared_get(const void *s, const an_type *t, void *to, int line) {
  an_shared_box *b = an_shared_find(s, an_shared_small(t), line);
  an_shared_lock(b, line);
  an_unpack_from(an_shared_value(b, b->which), t, to, NULL);
  an_shared_unlock(b);
}

// total.change(...): between these two, the function runs.
static void an_shared_take(const void *s, const an_type *t, void *to, int line) {
  an_shared_box *b = an_shared_find(s, an_shared_small(t), line);
  an_shared_lock(b, line);
  an_unpack_from(an_shared_value(b, b->which), t, to, NULL);
  an_shared_busy = b;
  an_shared_task = an_shared_who();
}

static void an_shared_give(const an_type *t, const void *value, int line) {
  an_shared_box *b = an_shared_busy;
  an_shared_busy = NULL;
  an_shared_write(b, t, value, line);
  an_shared_unlock(b);
}

#pragma GCC diagnostic pop
#endif
