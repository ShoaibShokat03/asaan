// Values that go to another core: packed into memory that several copies of the program can read.
//
// A text and a long list of numbers are not copied by the one that reads them: they are used where they are. Their count
// is -1, so nothing changes or frees them. All other values are made again, with the normal counting.
// Types and functions are at the same place in every copy of the program, seen from an_plain_fn.
#ifndef AN_PACK_H
#define AN_PACK_H
#include "std.h"
#include "task.h"
#ifndef _WIN32
#include <sys/mman.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_PACK_DEPTH 2000 // objects inside objects
#define AN_PACK_FEW 32     // so many numbers are quicker to copy

// ---------- Memory for several copies of the program ----------

typedef struct {
  char *at;
  size_t size;
#ifdef _WIN32
  HANDLE own;
#else
  char name[48]; // of the one that made it, who also takes the name away
#endif
} an_region;

static char an_region_key[24]; // the same in all copies of this program

static void an_region_name(char *to, size_t room, int64_t id) { snprintf(to, room, "asaan-%s-%llx", an_region_key, (long long)id); }

static void an_region_start(void) {
  unsigned char some[8];
  if (*an_region_key) return;
  if (!an_random(some, sizeof some)) memcpy(some, &(int64_t){an_net_us()}, 8);
  for (int i = 0; i < 8; i++) snprintf(an_region_key + 2 * i, 3, "%02x", some[i]);
}

static int64_t an_region_id(void) {
  static int64_t count;
#ifdef _WIN32
  return (int64_t)GetCurrentProcessId() << 32 | ++count;
#else
  return (int64_t)getpid() << 32 | ++count;
#endif
}

#ifdef _WIN32
static void an_region_close(an_region *r) {
  if (r->at) UnmapViewOfFile(r->at);
  if (r->own) CloseHandle(r->own);
  *r = (an_region){0};
}

// `later`: the memory is only asked for when it is used, see an_region_use
static bool an_region_new(an_region *r, int64_t id, size_t size, bool later) {
  char name[80] = "Local\\";
  an_region_name(name + 6, sizeof name - 6, id);
  *r = (an_region){.size = size};
  r->own = CreateFileMappingA(INVALID_HANDLE_VALUE, NULL, PAGE_READWRITE | (later ? SEC_RESERVE : SEC_COMMIT), (DWORD)((uint64_t)size >> 32), (DWORD)size, name);
  if (r->own && GetLastError() == ERROR_ALREADY_EXISTS) CloseHandle(r->own), r->own = NULL;
  if (r->own) r->at = MapViewOfFile(r->own, FILE_MAP_WRITE, 0, 0, size);
  if (!r->at) return an_region_close(r), false;
  return true;
}

static bool an_region_open(an_region *r, int64_t id, size_t size, bool writes) {
  char name[80] = "Local\\";
  an_region_name(name + 6, sizeof name - 6, id);
  *r = (an_region){.size = size};
  r->own = OpenFileMappingA(writes ? FILE_MAP_WRITE : FILE_MAP_READ, FALSE, name);
  if (r->own) r->at = MapViewOfFile(r->own, writes ? FILE_MAP_WRITE : FILE_MAP_READ, 0, 0, size);
  if (!r->at) return an_region_close(r), false;
  return true;
}

static bool an_region_use(char *from, size_t size) { return VirtualAlloc(from, size, MEM_COMMIT, PAGE_READWRITE) != NULL; }
#else
#ifdef __ANDROID__ // an app has no /dev/shm, so these files are in its own folder. See an_app_main_first
#define AN_REGIONS ".cores"
#else
#define AN_REGIONS "/dev/shm"
#endif

static int an_region_file(const char *name, int how) {
#ifdef __linux__
  char path[80];
  snprintf(path, sizeof path, AN_REGIONS "/%s", name);
  return open(path, how | O_CLOEXEC | O_NOFOLLOW, 0600);
#else
  char path[80];
  snprintf(path, sizeof path, "/%.29s", name + 6); // macOS allows 30 letters
  return shm_open(path, how, 0600);
#endif
}

static void an_region_close(an_region *r) {
  if (r->at) munmap(r->at, r->size);
  if (*r->name) {
    char path[80];
#ifdef __linux__
    snprintf(path, sizeof path, AN_REGIONS "/%s", r->name);
    unlink(path);
#else
    snprintf(path, sizeof path, "/%.29s", r->name + 6);
    shm_unlink(path);
#endif
  }
  *r = (an_region){0};
}

static bool an_region_map(an_region *r, int file, bool writes) {
  void *at = file < 0 ? MAP_FAILED : mmap(NULL, r->size, PROT_READ | (writes ? PROT_WRITE : 0), MAP_SHARED, file, 0);
  if (file >= 0) close(file);
  r->at = at == MAP_FAILED ? NULL : at;
  return r->at != NULL;
}

static bool an_region_new(an_region *r, int64_t id, size_t size, bool later) {
  *r = (an_region){.size = size};
  an_region_name(r->name, sizeof r->name, id);
  int file = an_region_file(r->name, O_RDWR | O_CREAT | O_EXCL);
  if (file < 0) return *r->name = 0, false;
  bool ok = !ftruncate(file, (off_t)size);
#ifdef __linux__
  if (ok && !later) ok = !posix_fallocate(file, 0, (off_t)size); // a full disk would stop the program at some later line
#else
  (void)later;
#endif
  if (!ok) close(file), file = -1;
  if (!an_region_map(r, file, true)) return an_region_close(r), false;
  return true;
}

static bool an_region_open(an_region *r, int64_t id, size_t size, bool writes) {
  char name[48];
  *r = (an_region){.size = size};
  an_region_name(name, sizeof name, id);
  return an_region_map(r, an_region_file(name, writes ? O_RDWR : O_RDONLY), writes);
}

static bool an_region_use(char *from, size_t size) { (void)from, (void)size; return true; }
#endif

// ---------- Writing ----------
// Every value starts at a place that 8 divides: its mark, and then what belongs to it.

enum { AN_PACK_NULL, AN_PACK_HERE, AN_PACK_KNOWN, AN_PACK_FIXED, AN_PACK_FIRST }; // KNOWN: the object with this number. FIRST: other values may use it too

typedef struct {
  char *to;     // NULL: only finds out how much room it needs
  size_t used, room;
  int depth, line;
  int64_t count, cap;     // objects with more than one user
  const void **known;     // a table: where the object is, and its number
  int64_t *numbers;
} an_pack;

static void *an_pack_room(an_pack *p, size_t size) {
  size_t at = p->used, all = (size + 7) & ~(size_t)7;
  p->used += all;
  if (!p->to) return NULL;
  if (p->used > p->room) an_stop(p->line, "A value changed while it was sent to another core");
  if (all > size) memset(p->to + at + size, 0, all - size);
  return p->to + at;
}

static void an_pack_number(an_pack *p, int64_t n) {
  void *to = an_pack_room(p, 8);
  if (to) memcpy(to, &n, 8);
}

static void an_pack_raw(an_pack *p, const void *from, size_t size) {
  void *to = an_pack_room(p, size);
  if (to && size) memcpy(to, from, size);
}

static int64_t an_pack_slot(const an_pack *p, const void *h) {
  uint64_t at = ((uintptr_t)h >> 4) * 0x9E3779B97F4A7C15u >> 20;
  while (p->known[at &= (uint64_t)p->cap - 1] && p->known[at] != h) at++;
  return (int64_t)at;
}

// The number of an object that was written before. -1: it is new, and gets the next number.
static int64_t an_pack_known(an_pack *p, const void *h) {
  if (p->count * 2 >= p->cap) {
    an_pack old = *p;
    p->cap = old.cap ? old.cap * 2 : 64;
    p->known = an_get((size_t)p->cap * sizeof *p->known);
    p->numbers = an_get((size_t)p->cap * sizeof *p->numbers);
    for (int64_t i = 0; i < old.cap; i++) {
      if (!old.known[i]) continue;
      int64_t at = an_pack_slot(p, old.known[i]);
      p->known[at] = old.known[i], p->numbers[at] = old.numbers[i];
    }
    free(old.known);
    free(old.numbers);
  }
  int64_t at = an_pack_slot(p, h);
  if (p->known[at]) return p->numbers[at];
  p->known[at] = h, p->numbers[at] = p->count++;
  return -1;
}

static void an_pack_forget(an_pack *p) {
  free(p->known);
  free(p->numbers);
  p->known = NULL, p->numbers = NULL, p->count = p->cap = 0;
}

static int64_t an_pack_place(const void *p) { return (int64_t)((intptr_t)p - (intptr_t)&an_plain_fn); }
static void *an_pack_at(int64_t place) { return (void *)((intptr_t)&an_plain_fn + (intptr_t)place); }

static void an_pack_value(an_pack *p, const an_type *t, const void *place) {
  if (t->kind < AN_TEXT) {
    an_pack_raw(p, place, t->size);
    return;
  }
  const an_head *h = *(an_head *const *)place;
  if (!h) { an_pack_number(p, AN_PACK_NULL); return; }
  if (t->kind == AN_TEXT) {
    const an_str *s = (const an_str *)h;
    an_pack_number(p, AN_PACK_HERE);
    an_pack_number(p, -1); // the count of an_str
    an_pack_number(p, s->len);
    an_pack_raw(p, s->data, (size_t)s->len);
    return;
  }
  t = h->type;
  if (h->count < 0 && (t->kind == AN_ENUM || t->kind == AN_FN)) { // always there, in every copy of the program
    an_pack_number(p, AN_PACK_FIXED);
    an_pack_number(p, an_pack_place(h));
    return;
  }
  if (h->count != 1 && (t->kind == AN_OBJECT || t->kind == AN_ENUM || t->kind == AN_FN)) {
    int64_t number = an_pack_known(p, h);
    if (number >= 0) {
      an_pack_number(p, AN_PACK_KNOWN);
      an_pack_number(p, number);
      return;
    }
    an_pack_number(p, AN_PACK_FIRST);
  } else an_pack_number(p, AN_PACK_HERE);
  if (++p->depth > AN_PACK_DEPTH) an_stop(p->line, "These objects are too deep inside each other to send them to another core");
  an_pack_number(p, an_pack_place(t));
  const an_field *fields = t->fields;
  int count = t->field_count;
  switch (t->kind) {
    case AN_LIST: {
      const an_list *l = (const an_list *)h;
      an_pack_number(p, l->len);
      if (t->item->kind < AN_TEXT) an_pack_raw(p, l->data, (size_t)l->len * t->item->size);
      else for (int64_t i = 0; i < l->len; i++) an_pack_value(p, t->item, l->data + (size_t)i * sizeof(void *));
      count = 0;
      break;
    }
    case AN_MAP: {
      const an_map *m = (const an_map *)h;
      an_pack_number(p, m->len);
      for (int64_t i = 0; i < m->used; i++) {
        if (!m->hashes[i]) continue;
        an_pack_value(p, t->key, &m->keys[i]);
        an_pack_value(p, t->item, m->values + (size_t)i * t->item->size);
      }
      count = 0;
      break;
    }
    case AN_ENUM: {
      const an_choice *c = &t->choices[((const an_enum *)h)->choice];
      an_pack_number(p, ((const an_enum *)h)->choice);
      fields = c->fields, count = c->field_count;
      break;
    }
    case AN_FN: an_pack_number(p, an_pack_place(((const an_fn *)h)->code)); break;
    default: break;
  }
  for (int i = 0; i < count; i++) an_pack_value(p, fields[i].type, (const char *)h + fields[i].offset);
  p->depth--;
}

// ---------- Reading ----------

static void (*an_unpack_shared)(an_head *h); // one more object for the same shared value

typedef struct an_loan { // the head of a list whose numbers are not its own
  struct an_loan *next;
  an_list list;
} an_loan;

typedef struct {
  const char *at;
  an_loan **loans; // NULL: the memory goes away, so everything is copied
  an_head **known;
  int64_t count, cap;
} an_unpack;

static int64_t an_unpack_number(an_unpack *u) {
  int64_t n;
  memcpy(&n, u->at, 8);
  u->at += 8;
  return n;
}

static const char *an_unpack_raw(an_unpack *u, size_t size) {
  const char *at = u->at;
  u->at += (size + 7) & ~(size_t)7;
  return at;
}

static void an_loans_end(an_loan **loans) {
  for (an_loan *l = *loans, *next; l; l = next) next = l->next, free(l);
  *loans = NULL;
}

static void an_unpack_value(an_unpack *u, const an_type *t, void *place);

static an_head *an_unpack_new(an_unpack *u, const an_type *t, bool is_first) {
  size_t size = t->kind == AN_FN ? sizeof(an_fn) : t->kind == AN_ENUM ? sizeof(an_enum) : sizeof(an_head);
  const an_field *fields = t->fields;
  int count = t->field_count;
  int64_t more = 0;
  if (t->kind == AN_ENUM) more = an_unpack_number(u), fields = t->choices[more].fields, count = t->choices[more].field_count, size = t->choices[more].size;
  if (t->kind == AN_FN) more = an_unpack_number(u);
  for (int i = 0; i < count; i++) if (fields[i].offset + fields[i].type->size > size) size = fields[i].offset + fields[i].type->size;
  an_head *h = an_new(t, (size + 7) & ~(size_t)7);
  if (t->kind == AN_ENUM) ((an_enum *)h)->choice = more;
  if (t->kind == AN_FN) ((an_fn *)h)->code = an_pack_at(more);
  if (is_first) { // before its fields, because they can lead back to it
    if (u->count == u->cap) u->cap = u->cap ? u->cap * 2 : 64, u->known = an_grow(u->known, (size_t)u->cap, sizeof *u->known);
    u->known[u->count++] = h;
  }
  for (int i = 0; i < count; i++) an_unpack_value(u, fields[i].type, (char *)h + fields[i].offset);
  if (t->end && an_unpack_shared) an_unpack_shared(h);
  return h;
}

static void an_unpack_value(an_unpack *u, const an_type *t, void *place) {
  if (t->kind < AN_TEXT) {
    memcpy(place, an_unpack_raw(u, t->size), t->size);
    return;
  }
  int64_t mark = an_unpack_number(u);
  void *made = NULL;
  if (mark == AN_PACK_NULL) made = NULL;
  else if (t->kind == AN_TEXT) {
    an_str *s = (an_str *)(uintptr_t)u->at;
    u->at += sizeof(an_str);
    an_unpack_raw(u, (size_t)s->len);
    if (u->loans) made = s;
    else {
      an_str *own = an_new_text(s->len);
      if (s->len) memcpy(own->data, s->data, (size_t)s->len);
      made = own;
    }
  } else if (mark == AN_PACK_FIXED) made = an_pack_at(an_unpack_number(u));
  else if (mark == AN_PACK_KNOWN) made = an_share(u->known[an_unpack_number(u)]);
  else {
    t = an_pack_at(an_unpack_number(u));
    if (t->kind == AN_LIST) {
      int64_t len = an_unpack_number(u);
      size_t size = t->item->size;
      if (t->item->kind < AN_TEXT) {
        const char *data = an_unpack_raw(u, (size_t)len * size);
        if (u->loans && len > AN_PACK_FEW && (size % 16 || !((uintptr_t)data % 16))) { // an_dec needs a place that 16 divides
          an_loan *l = an_get(sizeof *l);
          l->next = *u->loans, *u->loans = l;
          l->list = (an_list){.head = {.count = -1, .type = t}, .len = len, .cap = len, .data = (char *)(uintptr_t)data};
          made = &l->list;
        } else made = an_list_of(t, len, data);
      } else {
        an_list *l = an_new_list(t, len);
        for (; l->len < len; l->len++) an_unpack_value(u, t->item, l->data + (size_t)l->len * size);
        made = l;
      }
    } else if (t->kind == AN_MAP) { // made again, because every copy of the program mixes its keys in another way
      an_map *m = an_new_map(t);
      union { int64_t whole; char room[64]; } v;
      for (int64_t n = an_unpack_number(u); n > 0; n--) {
        an_key key = {0};
        an_unpack_value(u, t->key, &key);
        an_unpack_value(u, t->item, &v);
        an_map_set(&m, key, &v);
      }
      made = m;
    } else made = an_unpack_new(u, t, mark == AN_PACK_FIRST);
  }
  memcpy(place, &made, sizeof made);
}

static void an_unpack_end(an_unpack *u) {
  free(u->known);
  u->known = NULL, u->count = u->cap = 0;
}

// How much room a value needs.
static size_t an_pack_size(const an_type *t, const void *place, int line) {
  an_pack p = {.line = line};
  an_pack_value(&p, t, place);
  an_pack_forget(&p);
  return p.used;
}

static void an_pack_to(char *to, size_t room, const an_type *t, const void *place, int line) {
  an_pack p = {.to = to, .room = room, .line = line};
  an_pack_value(&p, t, place);
  an_pack_forget(&p);
}

static void an_unpack_from(const char *from, const an_type *t, void *place, an_loan **loans) {
  an_unpack u = {.at = from, .loans = loans};
  an_unpack_value(&u, t, place);
  an_unpack_end(&u);
}

#pragma GCC diagnostic pop
#endif
