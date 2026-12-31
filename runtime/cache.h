// cache.get("top", minutes: 10, () => loadTop()): keeps a value for all visitors.
// Every request has its own memory, which is freed at its end. So the value is written into one block of
// bytes that belongs to nobody, and every reader makes new values from it. All of this runs on one thread.
#ifndef AN_CACHE_H
#define AN_CACHE_H
#include "values.h"
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_CACHE_ALL (64 << 20) // for everything together. When it is full, the oldest values go
#define AN_CACHE_ONE (16 << 20) // a bigger value is given, but not kept
#define AN_CACHE_DEEP 1000
#define AN_CACHE_PLACES 4096

typedef struct an_cache_item {
  struct an_cache_item *next;           // with the same place in an_cache.places
  struct an_cache_item *newer, *older;  // only when it has a value
  const an_type *type;
  an_task *loader;                      // this task is making the value now. NULL: it is there
  int64_t state;                        // of the tables of the database, for `keep`. 0: not used
  bool forget;                          // cache.remove or cache.clear was called while it was being made
  int64_t until, size;
  void *lease;                          // of an_servers: only this server makes the value now
  int minutes;
  char *data;
  uint64_t hash;
  int64_t key_len;
  char key[];
} an_cache_item;

typedef struct an_cache_wait { // a task that waits until another has made the value
  struct an_cache_wait *next;
  an_task *task;
  const an_cache_item *item;
} an_cache_wait;

static struct {
  an_cache_item *places[AN_CACHE_PLACES], *newest, *oldest;
  int64_t size;
  an_cache_wait *waits;
} an_cache;

// ---------- A value as bytes ----------

// All types of the program, set at its start. Their numbers are the same on every server with the same program.
__attribute__((unused)) static const an_type *const *an_cache_types;
static int64_t an_cache_type_count;
static uint64_t an_cache_program;  // from the text of the program
static bool an_cache_far, an_cache_near; // far: other servers may read what is written now. near: they cannot

static int64_t an_cache_number(const an_type *t) {
  static int64_t last;
  if (last < an_cache_type_count && an_cache_types[last] == t) return last;
  for (int64_t i = 0; i < an_cache_type_count; i++) if (an_cache_types[i] == t) return last = i;
  return -1;
}

static bool an_cache_put_type(an_bytes *b, const an_type *t) {
  int64_t number = an_cache_far ? an_cache_number(t) : -1;
  if (number < 0) an_cache_near = true, number = (int64_t)(intptr_t)t; // a place in memory is never so low as a number
  return an_grow_add(b, &number, sizeof number);
}

// False: it is too big or too deep to keep. The type of an object is that of the object itself, which can be a child class.
static bool an_cache_write(an_bytes *b, const an_type *t, const void *place, int depth, int line) {
  bool here = !an_is_null(t, place), ok = true;
  if (depth > AN_CACHE_DEEP || b->len > AN_CACHE_ONE || !an_grow_add(b, &here, sizeof here)) return false;
  if (!here) return true;
  place = an_inside(t, place);
  if (t->small) return an_grow_add(b, place, t->size);
  const void *p = t->kind >= AN_TEXT ? *(void *const *)place : NULL;
  switch (t->kind) {
    case AN_BOOL: return an_grow_add(b, place, sizeof(bool));
    case AN_INT: case AN_TIME: return an_grow_add(b, place, sizeof(int64_t));
    case AN_FLOAT: return an_grow_add(b, place, sizeof(double));
    case AN_DECIMAL: return an_grow_add(b, place, sizeof(an_dec));
    case AN_TEXT: {
      const an_str *s = p;
      return s->len <= AN_CACHE_ONE && an_grow_add(b, &s->len, sizeof s->len) && an_grow_add(b, s->data, s->len);
    }
    case AN_LIST: {
      const an_list *l = p;
      ok = an_grow_add(b, &l->len, sizeof l->len);
      for (int64_t i = 0; ok && i < l->len; i++) ok = an_cache_write(b, t->item, l->data + (size_t)i * t->item->size, depth + 1, line);
      return ok;
    }
    case AN_MAP: {
      const an_map *m = p;
      ok = an_grow_add(b, &m->len, sizeof m->len);
      for (int64_t i = 0; ok && i < m->used; i++)
        if (m->hashes[i]) ok = an_cache_write(b, t->key, &m->keys[i], depth + 1, line) && an_cache_write(b, t->item, m->values + (size_t)i * t->item->size, depth + 1, line);
      return ok;
    }
    case AN_ENUM: {
      const an_enum *e = p;
      const an_choice *c = &t->choices[e->choice];
      ok = an_grow_add(b, &e->choice, sizeof e->choice);
      for (int i = 0; ok && i < c->field_count; i++) ok = an_cache_write(b, c->fields[i].type, (const char *)e + c->fields[i].offset, depth + 1, line);
      return ok;
    }
    case AN_OBJECT: {
      const an_type *own = ((const an_head *)p)->type;
      ok = an_cache_put_type(b, own);
      if (own->missing == an_json_mark) { // only its own part of the text
        const an_json_part *j = p;
        int64_t len = j->text ? j->len : -1;
        return ok && len <= AN_CACHE_ONE && an_grow_add(b, &len, sizeof len) && (len < 0 || an_grow_add(b, j->text->data + j->from, len));
      }
      for (int i = 0; ok && i < own->field_count; i++) ok = an_cache_write(b, own->fields[i].type, (const char *)p + own->fields[i].offset, depth + 1, line);
      return ok;
    }
    default: an_stop(line, "A function cannot be kept with `cache.get`"); // inside an object of a child class
  }
}

static void an_cache_take(const char **from, void *to, size_t size) {
  memcpy(to, *from, size);
  *from += size;
}

static an_str *an_cache_take_text(const char **from, int64_t len) {
  an_str *s = an_new_text(len);
  if (len) an_cache_take(from, s->data, (size_t)len);
  return s;
}

// `place` must be filled with zeros. What was written is always complete.
static void an_cache_read(const char **from, const an_type *t, void *place) {
  bool here;
  an_cache_take(from, &here, sizeof here);
  if (!here) return;
  void *inside = (void *)an_inside(t, place);
  if (t->small) return an_cache_take(from, inside, t->size);
  if (t->maybe && t->kind < AN_TEXT) *(bool *)place = true;
  switch (t->kind) {
    case AN_BOOL: an_cache_take(from, inside, sizeof(bool)); break;
    case AN_INT: case AN_TIME: an_cache_take(from, inside, sizeof(int64_t)); break;
    case AN_FLOAT: an_cache_take(from, inside, sizeof(double)); break;
    case AN_DECIMAL: an_cache_take(from, inside, sizeof(an_dec)); break;
    case AN_TEXT: {
      int64_t len;
      an_cache_take(from, &len, sizeof len);
      *(an_str **)place = an_cache_take_text(from, len);
      break;
    }
    case AN_LIST: {
      int64_t len;
      size_t size = t->item->size;
      an_cache_take(from, &len, sizeof len);
      an_list *l = an_new_list(t, len);
      if (len) memset(l->data, 0, (size_t)len * size);
      for (; l->len < len; l->len++) an_cache_read(from, t->item, l->data + (size_t)l->len * size);
      *(an_list **)place = l;
      break;
    }
    case AN_MAP: {
      int64_t len;
      an_cache_take(from, &len, sizeof len);
      an_map *m = an_new_map(t);
      void *item = an_get(t->item->size);
      while (len--) {
        an_key key = {0};
        an_cache_read(from, t->key, &key);
        memset(item, 0, t->item->size);
        an_cache_read(from, t->item, item);
        an_map_set(&m, key, item);
      }
      free(item);
      *(an_map **)place = m;
      break;
    }
    case AN_ENUM: {
      int64_t choice;
      an_cache_take(from, &choice, sizeof choice);
      const an_choice *c = &t->choices[choice];
      an_enum *e = c->only;
      if (!e) {
        e = an_new(t, c->size);
        e->choice = choice;
        for (int i = 0; i < c->field_count; i++) an_cache_read(from, c->fields[i].type, (char *)e + c->fields[i].offset);
      }
      *(an_enum **)place = e;
      break;
    }
    case AN_OBJECT: {
      int64_t number;
      an_cache_take(from, &number, sizeof number);
      const an_type *own = number < an_cache_type_count ? an_cache_types[number] : (const an_type *)(intptr_t)number;
      if (own->missing == an_json_mark) {
        int64_t len;
        an_cache_take(from, &len, sizeof len);
        an_str *text = len < 0 ? NULL : an_cache_take_text(from, len);
        *(an_head **)place = an_json_part_new(own, text, text ? text->data : NULL, text ? text->data + len : NULL);
        an_release(text);
        break;
      }
      an_head *h = an_new(own, an_object_size(own));
      for (int i = 0; i < own->field_count; i++) an_cache_read(from, own->fields[i].type, (char *)h + own->fields[i].offset);
      *(an_head **)place = h;
      break;
    }
    default: break;
  }
}

// ---------- What is kept ----------

// The compiler can describe the same type more than once, so the address does not say enough.
static bool an_cache_same_type(const an_type *a, const an_type *b) {
  if (!a || !b || a == b) return a == b;
  return a->kind == b->kind && a->maybe == b->maybe && a->id == b->id && a->size == b->size && a->field_count == b->field_count && !strcmp(a->name, b->name) &&
         an_cache_same_type(a->key, b->key) && an_cache_same_type(a->item, b->item) && (a->kind != AN_ENUM || a->maybe || a->choices == b->choices);
}

static uint64_t an_cache_hash(const an_str *key) {
  uint64_t hash = 14695981039346656037u;
  for (int64_t i = 0; i < key->len; i++) hash = (hash ^ (unsigned char)key->data[i]) * 1099511628211u;
  return hash ^ hash >> 32;
}

static an_cache_item *an_cache_at(const an_str *key, uint64_t hash) {
  an_cache_item *i = an_cache.places[hash % AN_CACHE_PLACES];
  while (i && (i->hash != hash || i->key_len != key->len || memcmp(i->key, key->data, (size_t)key->len))) i = i->next;
  return i;
}

static int64_t an_cache_size(const an_cache_item *i) { return (int64_t)sizeof *i + i->key_len + i->size; }

static void an_cache_lease_end(an_cache_item *i, int64_t ms);

static void an_cache_drop(an_cache_item *i) {
  an_cache_lease_end(i, 0);
  an_cache_item **link = &an_cache.places[i->hash % AN_CACHE_PLACES];
  while (*link != i) link = &(*link)->next;
  *link = i->next;
  if (!i->loader) {
    an_cache.size -= an_cache_size(i);
    if (i->newer) i->newer->older = i->older; else an_cache.newest = i->older;
    if (i->older) i->older->newer = i->newer; else an_cache.oldest = i->newer;
  }
  free(i->data);
  free(i);
}

static void an_cache_wake(const an_cache_item *i) {
  for (an_cache_wait *w = an_cache.waits; w; w = w->next) if (w->item == i) an_wake(w->task);
}

static void an_cache_wait_end(void *data) {
  an_cache_wait **link = &an_cache.waits;
  while (*link != data) link = &(*link)->next;
  *link = (*link)->next;
  free(data);
}

static void an_cache_wait_for(const an_cache_item *i) {
  an_cache_wait *w = malloc(sizeof *w);
  if (!w) an_no_memory();
  *w = (an_cache_wait){an_cache.waits, an_task_now, i};
  an_end *end = an_on_end(an_cache_wait_end, w); // also when this visitor is gone in the meantime
  if (!end) free(w), an_no_memory();
  an_cache.waits = w;
  an_park(0, true);
  an_end_done(end, true);
}

// The value was not made: the task was stopped, or it failed. One of those that wait tries it now.
static void an_cache_give_up(void *data) {
  an_cache_wake(data);
  an_cache_drop(data);
}

typedef struct { an_cache_item *item; an_end *end; } an_cache_load; // between an_cache_find and an_cache_loaded

// The value is there now. The item gets its own bytes, which belong to nobody. False: there is no memory
static bool an_cache_keep(an_cache_load *l, const char *data, int64_t len, int64_t ms) {
  an_cache_item *i = l->item;
  an_owner *owner = an_owner_use(NULL);
  i->data = malloc((size_t)len);
  an_owner_use(owner);
  bool ok = i->data != NULL;
  if (ok) memcpy(i->data, data, (size_t)len), i->size = len;
  an_end_done(l->end, !ok); // without memory, somebody who waits tries it
  free(l);
  if (!ok) return false;
  i->until = an_net_ms() + ms;
  i->loader = NULL;
  for (an_cache_item *old = i->next, *next; i->state && old; old = next) { // the one before it
    next = old->next;
    if (!old->loader && old->hash == i->hash && old->key_len == i->key_len && !memcmp(old->key, i->key, (size_t)i->key_len)) an_cache_drop(old);
  }
  i->older = an_cache.newest;
  if (i->older) i->older->newer = i; else an_cache.oldest = i;
  an_cache.newest = i;
  an_cache.size += an_cache_size(i);
  an_cache_wake(i);
  while (an_cache.size > AN_CACHE_ALL && an_cache.oldest != i) an_cache_drop(an_cache.oldest);
  return true;
}

static _Noreturn void an_cache_other_type(const an_type *kept, const an_type *t, int line) {
  char b[200];
  snprintf(b, sizeof b, "The cache already has this key for a value of another type: `%.60s` and `%.60s`. Use another key", kept->name, t->name);
  an_stop(line, b);
}

#ifdef AN_SERVERS_H
// ---------- One value for all servers ----------
// In Redis a name has either a lease (l), while one server makes the value, or the value (d). With it stands what cache.clear() wrote
// last (g), so after a clear nothing old counts. cache.remove takes the name away, and with it the lease: then the value that is just
// being made is already old, and an_cache_share keeps it nowhere.

#define AN_CACHE_WAIT_MS 10000 // for the value of another server. After that, this one makes its own

typedef struct { char name[96]; int64_t type; } an_cache_box; // before the value. After it comes a mark, as for news

static an_view an_cache_name(char out[96], const char *key, int64_t len) {
  static uint64_t program; // with the look of its types, because two builds of the same text can have other ones
  if (!program) {
    program = an_cache_program;
    for (int64_t i = 0; i < an_cache_type_count; i++) {
      const an_type *t = an_cache_types[i];
      for (const char *c = t->name; *c; c++) program = (program ^ (unsigned char)*c) * 1099511628211u;
      program = (program ^ (uint64_t)(t->size * 1000 + (size_t)t->field_count)) * 1099511628211u;
    }
  }
  an_bytes b = {0};
  an_grow_add(&b, &program, sizeof program), an_grow_add(&b, key, len);
  an_view name = an_servers_name(out, "cache", b.data, (size_t)b.len);
  an_grow_free(&b);
  return name;
}

static void an_cache_lease_end(an_cache_item *i, int64_t ms) {
  if (i->lease) an_servers_lease_end(i->lease, ms);
  i->lease = NULL;
}

// True: `out` has the value of another server, or of this one before its restart. False: make it here.
static bool an_cache_fetch(an_cache_load *l, const an_type *t, void *out, int line) {
  static const char script[] = "local g=redis.call('GET',KEYS[2]) or '0' if redis.call('HGET',KEYS[1],'g')==g then local d=redis.call('HGET',KEYS[1],'d') "
    "if d then return redis.call('PTTL',KEYS[1])..':'..d end return 'w' end "
    "redis.call('DEL',KEYS[1]) redis.call('HSET',KEYS[1],'g',g,'l',ARGV[1]) redis.call('PEXPIRE',KEYS[1],ARGV[2]) return 'm'";
  an_cache_item *i = l->item;
  char name[96], all[96], ms[24];
  if (!an_servers.up || !an_task_now || an_cache_number(t) < 0) return false;
  an_servers_lease *lease = i->lease = an_servers_lease_new(an_cache_name(name, i->key, i->key_len));
  if (!lease) return false;
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("2"), an_view_of(lease->name), an_servers_all(all), an_view_of(lease->word), an_servers_digits(ms, AN_SERVERS_LEASE_MS)};
  int rest = 20;
  for (int64_t until = an_net_ms() + AN_CACHE_WAIT_MS; an_net_ms() < until;) {
    an_str *got = NULL;
    i->forget = false; // what was removed before this question is not in its answer
    if (!an_servers_ask(7, words, NULL, &got)) return an_cache_lease_end(i, 0), false; // it can have the lease all the same
    char first = got && got->len ? *got->data : 0;
    if (first == 'm') return an_release(got), false;
    if (first == 'w') {
      an_release(got);
      an_sleep(rest);
      rest = rest < 125 ? rest * 2 : 250;
      continue;
    }
    const char *data = first ? memchr(got->data, ':', (size_t)got->len) : NULL;
    int64_t left = data ? strtoll(got->data, NULL, 10) : 0, len = data ? got->len - (++data - got->data) - AN_HASH : 0;
    unsigned char mark[AN_HASH];
    an_cache_box box = {.type = -1};
    if (len > (int64_t)sizeof box && left > 0 && an_hmac(an_servers.key, AN_HASH, data, (size_t)len, mark) && an_same_secret((const char *)mark, data + len, AN_HASH)) memcpy(&box, data, sizeof box);
    if (memcmp(box.name, lease->name, strlen(lease->name) + 1) || box.type < 0 || box.type >= an_cache_type_count) { // too big to share, or somebody else wrote it
      if (got) an_release(got);
      break;
    }
    if (!an_cache_same_type(an_cache_types[box.type], t)) an_cache_other_type(an_cache_types[box.type], t, line);
    if (i->forget) { an_release(got); continue; } // removed since then
    const char *from = data + sizeof box;
    an_cache_read(&from, t, out);
    an_cache_lease_end(i, -1);
    an_cache_keep(l, data + sizeof box, len - (int64_t)sizeof box, left);
    an_release(got);
    return true;
  }
  an_cache_lease_end(i, -1);
  return false;
}

// Gives it to the others. False: it was removed meanwhile, so it is already old.
static bool an_cache_share(an_cache_item *i, const an_type *t, const an_bytes *value) {
  static const char script[] = "local g=redis.call('GET',KEYS[2]) or '0' if redis.call('HGET',KEYS[1],'l')~=ARGV[1] or redis.call('HGET',KEYS[1],'g')~=g then return 0 end "
    "redis.call('DEL',KEYS[1]) redis.call('HSET',KEYS[1],'g',g,'d',ARGV[2]) redis.call('PEXPIRE',KEYS[1],ARGV[3]) return 1";
  an_servers_lease *lease = i->lease;
  char all[96], ms[24];
  int64_t taken = 1;
  an_bytes b = {0};
  if (value && value->len + (int64_t)sizeof(an_cache_box) + AN_HASH < AN_SERVERS_LONGEST) { // else an empty one: each server makes its own
    an_cache_box box = {.type = an_cache_number(t)};
    unsigned char mark[AN_HASH];
    memcpy(box.name, lease->name, strlen(lease->name) + 1);
    if (!an_grow_add(&b, &box, sizeof box) || !an_grow_add(&b, value->data, value->len) || !an_hmac(an_servers.key, AN_HASH, b.data, (size_t)b.len, mark) || !an_grow_add(&b, mark, AN_HASH)) b.len = 0;
  }
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("2"), an_view_of(lease->name), an_servers_all(all), an_view_of(lease->word), {b.data, b.len}, an_servers_digits(ms, (int64_t)i->minutes * 60000)};
  bool said = an_servers_ask(8, words, &taken, NULL);
  an_grow_free(&b);
  an_cache_lease_end(i, said ? -1 : 0);
  return taken;
}
#else
static void an_cache_lease_end(an_cache_item *i, int64_t ms) { (void)i, (void)ms; }
#endif

// True: `out` is filled. False: the caller must make the value now, and then call an_cache_loaded with `load`.
// `state`: what is older than this is not used. For `keep`, an answer that is only old by time is given while one visitor makes a new one.
static bool an_cache_find_at(const an_type *t, const an_str *key, int64_t minutes, int64_t state, void *out, void **load, int line) {
  if (minutes < 1 || minutes > 525600) an_stop(line, state ? "`keep` must be from 1 to 525600 minutes (one year)" : "`minutes` must be from 1 to 525600 (one year)");
  uint64_t hash = an_cache_hash(key);
  for (an_cache_item *i; (i = an_cache_at(key, hash));) {
    if (!an_cache_same_type(i->type, t)) an_cache_other_type(i->type, t, line);
    an_cache_item *old = i->loader && state ? i->next : NULL;
    while (old && (old->loader || old->hash != hash || old->key_len != key->len || memcmp(old->key, key->data, (size_t)key->len))) old = old->next;
    if (old && old->state == state) {
      const char *from = old->data;
      an_cache_read(&from, t, out);
      return true;
    }
    if (i->loader) {
      for (an_task *task = an_task_now; task; task = task->parent)
        if (task == i->loader) an_stop(line, "This value needs itself: `cache.get` is called with the same key while it is being made");
      an_cache_wait_for(i);
    } else if (i->state < state) {
      an_cache_drop(i);
    } else if (i->until <= an_net_ms()) {
      if (state) break; // the others still get it, until an_cache_loaded
      an_cache_drop(i);
    } else {
      const char *from = i->data;
      an_cache_read(&from, t, out);
      return true;
    }
  }
  an_cache_load *l = malloc(sizeof *l);
  an_owner *owner = an_owner_use(NULL);
  an_cache_item *i = malloc(sizeof *i + (size_t)key->len);
  an_owner_use(owner);
  if (!l || !i) free(i), free(l), an_no_memory();
  *i = (an_cache_item){.type = t, .loader = an_task_now, .state = state, .minutes = (int)minutes, .hash = hash, .key_len = key->len, .next = an_cache.places[hash % AN_CACHE_PLACES]};
  memcpy(i->key, key->data, (size_t)key->len);
  an_cache.places[hash % AN_CACHE_PLACES] = i;
  l->item = i;
  l->end = an_on_end(an_cache_give_up, i);
  if (!l->end) an_cache_drop(i), free(l), an_no_memory();
#ifdef AN_SERVERS_H
  if (!state && an_servers.on && an_cache_fetch(l, t, out, line)) return true;
#endif
  *load = l;
  return false;
}

static bool an_cache_find(const an_type *t, const an_str *key, int64_t minutes, void *out, void **load, int line) { return an_cache_find_at(t, key, minutes, 0, out, load, line); }

static void an_cache_loaded(void *load, const an_type *t, const void *value, int line) {
  an_cache_load *l = load;
  an_cache_item *i = l->item;
  an_bytes b = {0};
  bool keep = false;
  if (!an_failure && (!i->forget || i->lease)) { // these bytes belong to this task, because an_stop can end it
    an_cache_far = i->lease != NULL, an_cache_near = false;
    keep = an_cache_write(&b, t, value, 0, line) && b.len <= AN_CACHE_ONE;
#ifdef AN_SERVERS_H
    if (i->lease && !an_cache_share(i, t, keep && !an_cache_near ? &b : NULL)) keep = false;
#endif
    keep = keep && !i->forget;
  }
  if (keep) an_cache_keep(l, b.data, b.len, (int64_t)i->minutes * 60000);
  else an_end_done(l->end, true), free(l);
  an_grow_free(&b);
}

static void an_cache_remove_here(const an_str *key) {
  an_cache_item *i = an_cache_at(key, an_cache_hash(key));
  if (i && i->loader) i->forget = true;
  else if (i) an_cache_drop(i);
}

static void an_cache_clear_here(void) {
  while (an_cache.newest) an_cache_drop(an_cache.newest);
  for (int k = 0; k < AN_CACHE_PLACES; k++)
    for (an_cache_item *i = an_cache.places[k]; i; i = i->next) i->forget = true;
}

#ifdef AN_STORE_H
// ---------- keep: db.all<Product>(keep: 10) ----------
// The rows of each command are kept, under its SQL with all values. So users never get the rows of each other.

static void an_keep_text(an_bytes *b, const char *data, int64_t len) { an_grow_add(b, &len, sizeof len), an_grow_add(b, data, len); }
static void an_keep_value(an_bytes *b, const an_db_value *v) {
  int type = (int)v->type;
  an_grow_add(b, &type, sizeof type);
  switch (v->type) {
    case AN_DB_BOOL: an_grow_add(b, &v->b, sizeof v->b); break;
    case AN_DB_INT: an_grow_add(b, &v->i, sizeof v->i); break;
    case AN_DB_FLOAT: an_grow_add(b, &v->f, sizeof v->f); break;
    case AN_DB_DECIMAL: an_grow_add(b, &v->d, sizeof v->d); break;
    case AN_DB_TEXT: case AN_DB_BYTES: an_keep_text(b, v->s->data, v->s->len); break;
    default: break;
  }
}
static an_str *an_keep_finish(an_bytes *b) {
  an_str *s = an_new_text(b->len);
  memcpy(s->data, b->data, (size_t)b->len);
  an_grow_free(b);
  return s;
}

static an_db_value an_keep_read(const char **from) {
  an_db_value v = {0};
  int type;
  int64_t len;
  an_cache_take(from, &type, sizeof type);
  v.type = (an_db_type)type;
  switch (v.type) {
    case AN_DB_BOOL: an_cache_take(from, &v.b, sizeof v.b); break;
    case AN_DB_INT: an_cache_take(from, &v.i, sizeof v.i); break;
    case AN_DB_FLOAT: an_cache_take(from, &v.f, sizeof v.f); break;
    case AN_DB_DECIMAL: an_cache_take(from, &v.d, sizeof v.d); break;
    case AN_DB_TEXT: case AN_DB_BYTES:
      an_cache_take(from, &len, sizeof len);
      v.s = an_db_own(*from, len);
      *from += len;
      break;
    default: break;
  }
  return v;
}

static bool an_keep_rows(an_data_sql *s, const an_query *q, an_db_rows *rows, int64_t max_rows, an_db_error *e) {
  static const an_type text_type = {.kind = AN_TEXT, .name = "string", .size = sizeof(an_str *)};
  an_database *base = an_data_base(s);
  an_bytes b = {0};
  if (an_data_seen) an_data_seen(base, q); // also when the rows are in the cache
  int64_t state = 1 + __atomic_load_n(&an_data_versions[AN_DATA_TABLES], __ATOMIC_SEQ_CST);
  for (int i = 0; s->tables && s->tables[i]; i++) state += __atomic_load_n(&an_data_versions[an_data_place(base, s->tables[i], strlen(s->tables[i]))], __ATOMIC_SEQ_CST);
  an_grow_add(&b, "\1db", 3); // no key of cache.get starts like this
  an_keep_text(&b, base->name ? base->name : "", base->name ? (int64_t)strlen(base->name) : 0);
  an_grow_add(&b, &max_rows, sizeof max_rows);
  for (int i = 0; i <= q->count; i++) {
    an_keep_text(&b, q->pieces[i]->data, q->pieces[i]->len);
    if (i < q->count) an_keep_value(&b, &q->values[i]);
  }
  an_str *key = an_keep_finish(&b), *text = NULL;
  void *load;
  bool found = an_cache_find_at(&text_type, key, s->keep, state, &text, &load, s->line);
  an_release(key);
  if (found) {
    const char *from = text->data;
    int columns;
    int64_t used;
    *rows = (an_db_rows){.max_rows = max_rows};
    an_cache_take(&from, &columns, sizeof columns);
    an_cache_take(&from, &rows->count, sizeof rows->count);
    an_cache_take(&from, &used, sizeof used);
    an_db_set_columns(rows, columns);
    for (int i = 0; i < columns; i++) rows->names[i] = an_keep_read(&from).s;
    rows->cells = an_db_zeroed(used, sizeof *rows->cells);
    rows->room = used;
    for (; rows->used < used; rows->used++) rows->cells[rows->used] = an_keep_read(&from);
    an_release(text);
    return true;
  }
  bool ok = an_data_command(base, q, rows, max_rows, NULL, e);
  if (!ok || rows->bytes > AN_CACHE_ONE / 4) {
    an_cache_load *l = load;
    an_end_done(l->end, true);
    free(l);
    return ok;
  }
  an_grow_add(&b, &rows->columns, sizeof rows->columns);
  an_grow_add(&b, &rows->count, sizeof rows->count);
  an_grow_add(&b, &rows->used, sizeof rows->used);
  for (int i = 0; i < rows->columns; i++) an_keep_value(&b, &(an_db_value){.type = AN_DB_TEXT, .s = rows->names[i]});
  for (int64_t i = 0; i < rows->used; i++) an_keep_value(&b, &rows->cells[i]);
  text = an_keep_finish(&b);
  an_cache_loaded(load, &text_type, &text, s->line);
  an_release(text);
  return true;
}
__attribute__((constructor)) static void an_keep_listen(void) { an_data_kept = an_keep_rows; }
#endif

// With app.cores(), each copy of the website has its own cache. But what is removed is removed in all of them.
#ifdef AN_CORES_H
static void an_cache_told(an_view name) {
  if (!name.len) return an_cache_clear_here();
  an_str *key = an_new_text(name.len);
  memcpy(key->data, name.data, (size_t)name.len);
  an_cache_remove_here(key);
  an_release(key);
}
__attribute__((constructor)) static void an_cache_listen(void) { an_cores_cache = an_cache_told; }
#endif

static void an_cache_remove(const an_str *key) {
  an_cache_remove_here(key);
#ifdef AN_SERVERS_H
  char name[96];
  if (an_servers.on && !an_servers_send(2, (an_view[]){an_view_of("DEL"), an_cache_name(name, key->data, key->len)})) an_servers.dropped = true;
#endif
#ifdef AN_CORES_H
  if (key->len) an_cores_tell(AN_CORES_CACHE, an_str_view(key), (an_view){"", 0});
#endif
}

static void an_cache_clear(void) {
  an_cache_clear_here();
#ifdef AN_SERVERS_H
  if (an_servers.on) an_servers_clear();
#endif
#ifdef AN_CORES_H
  an_cores_tell(AN_CORES_CACHE, (an_view){"", 0}, (an_view){"", 0});
#endif
}

#pragma GCC diagnostic pop
#endif
