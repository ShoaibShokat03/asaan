// static page "/prices" () allow public { }: made once, then sent to everybody. A part of web.h.
// The page is made for a request with nothing of the visitor in it: no cookies, no headers, no address. So what is kept
// can never have something of one person, also when the compiler missed it. It is made new when a table that it read
// changes, after `every "10 minutes"`, and after remake("/prices").
#ifndef AN_STATIC_PAGE_H
#define AN_STATIC_PAGE_H

#define AN_KEPT_ALL (32 << 20) // for all pages together. Then the one that was made first goes
#define AN_KEPT_ONE (4 << 20)  // a bigger page is sent, but not kept
#define AN_KEPT_PLACES 1024

typedef struct { int place; int64_t version; } an_kept_read;
typedef struct an_kept { // from HeapAlloc, so it belongs to no visit
  struct an_kept *next;          // with the same place in an_kept_pages.places
  struct an_kept *newer, *older;
  uint64_t hash;
  int64_t until, remade, size;   // until: 0 is for ever
  int remake;
  int reads;
  int64_t page_len, small_len, key_len; // small_len 0: compressing does not help
  char tag[24], policy[600];
  an_kept_read read[]; // then the key, the page and the compressed page
} an_kept;

// Somebody makes this page now. The others wait for it.
typedef struct an_kept_maker { struct an_kept_maker *next; uint64_t hash; int64_t key_len; char *key; } an_kept_maker;
typedef struct an_kept_wait { struct an_kept_wait *next; an_task *task; const an_kept_maker *maker; } an_kept_wait;

static struct {
  an_kept *places[AN_KEPT_PLACES], *newest, *oldest;
  int64_t size;
  an_kept_maker *makers;
  an_kept_wait *waits;
} an_kept_pages;

// One page that is being made, from an_kept_start to an_kept_end.
struct an_kept_visit {
  const an_http_request *asked; // what the visitor really sent
  an_http_request clean;        // what the page can see
  an_http_pairs query;          // only the inputs of the page
  bool on, keep, moves;         // moves: its SQL has the time or something random
  unsigned char reads[AN_DATA_TABLES + 1];
  int64_t before[AN_DATA_TABLES + 1], remade; // the numbers when it started
  int remake;
  uint64_t hash;
  an_bytes key;
  an_end *end;
};

static const an_http_parser an_kept_no_headers;
static bool an_kept_same(const char *a, int64_t a_len, const char *b, int64_t b_len) { return a_len == b_len && !memcmp(a, b, (size_t)a_len); }
static const char *an_kept_key(const an_kept *k) { return (const char *)(k->read + k->reads); }

static int64_t *an_kept_remade(void) {
  static int64_t own[AN_REMAKES];
  return an_cores ? an_cores->remade : own; // all copies of the website share them
}
static int an_kept_remake(an_view path) { return (int)(an_site_hash(path.data, path.len) % AN_REMAKES); }

static void an_kept_drop(an_kept *k) {
  an_kept **link = &an_kept_pages.places[k->hash % AN_KEPT_PLACES];
  while (*link != k) link = &(*link)->next;
  *link = k->next;
  if (k->newer) k->newer->older = k->older; else an_kept_pages.newest = k->older;
  if (k->older) k->older->newer = k->newer; else an_kept_pages.oldest = k->newer;
  an_kept_pages.size -= k->size;
  HeapFree(GetProcessHeap(), 0, k);
}

static bool an_kept_is_new(const an_kept *k) {
  if ((k->until && k->until <= an_net_ms()) || __atomic_load_n(&an_kept_remade()[k->remake], __ATOMIC_SEQ_CST) != k->remade) return false;
  for (int i = 0; i < k->reads; i++) if (__atomic_load_n(&an_data_versions[k->read[i].place], __ATOMIC_SEQ_CST) != k->read[i].version) return false;
  return true;
}

static an_kept *an_kept_find(const an_bytes *key, uint64_t hash) {
  an_kept *k = an_kept_pages.places[hash % AN_KEPT_PLACES];
  while (k && (k->hash != hash || !an_kept_same(an_kept_key(k), k->key_len, key->data, key->len))) k = k->next;
  if (!k || an_kept_is_new(k)) return k;
  an_kept_drop(k);
  return NULL;
}

// ---------- Which tables a page reads ----------

// Notes every word of a command that could be the name of a table. That can be too many, but never too few.
static void an_kept_word(unsigned char *reads, bool *moves, const an_database *b, const char *s, size_t len) {
  static const char *const moving[] = {"now", "current_timestamp", "current_date", "current_time", "localtime", "localtimestamp", "curdate", "curtime", "sysdate",
    "getdate", "utc_timestamp", "unix_timestamp", "clock_timestamp", "random", "rand", "uuid", "gen_random_uuid", "randomblob"};
  reads[an_data_place(b, s, len)] = 1;
  for (size_t i = 0; i < sizeof moving / sizeof *moving && !*moves; i++) *moves = strlen(moving[i]) == len && !_strnicmp(moving[i], s, len);
}

static bool an_kept_letter(char c) { return an_db_is_letter(c) || c == '_' || (c >= '0' && c <= '9') || (unsigned char)c >= 0x80; }

static void an_kept_tables(unsigned char *reads, bool *moves, const an_database *b, const an_query *q) {
  for (int i = 0; i <= q->count; i++) {
    const char *p = q->pieces[i]->data, *end = p + q->pieces[i]->len;
    while (p < end) {
      char close = *p == '"' || *p == '`' ? *p : *p == '[' ? ']' : 0;
      const char *start = p, *stop = close ? memchr(p + 1, close, (size_t)(end - p - 1)) : NULL;
      if (stop) an_kept_word(reads, moves, b, p + 1, (size_t)(stop - p - 1)); // a name with a space. Its parts are looked at too
      if (!an_kept_letter(*p)) { p++; continue; }
      while (p < end && an_kept_letter(*p)) p++;
      an_kept_word(reads, moves, b, start, (size_t)(p - start));
    }
  }
}

static void an_kept_seen(const an_database *b, const an_query *q) {
  an_web_call *c = an_web_now;
  bool moves = false;
  if (c && c->keeping) c->keeping->reads[AN_DATA_TABLES] = 1, an_kept_tables(c->keeping->reads, &c->keeping->moves, b, q); // [AN_DATA_TABLES]: a change that could be in any table
  if (c && c->rerun && c->rerun->reading) an_kept_tables(c->rerun->reads, &moves, b, q);
}

// ---------- Sending ----------

static void an_kept_send(const an_kept *k, const an_http_request *r, an_http_response *out) {
  const char *page = an_kept_key(k) + k->key_len;
  an_grow_free(&out->body);
  an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of(k->policy));
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("private, no-cache")); // the browser asks every time
  if (an_site_known(r, out, k->tag)) return;
  bool small = k->small_len && an_http_takes_gzip(r); // nothing in it is private, so this is also fine for people who are signed in
  if (small) {
    char tag[32];
    snprintf(tag, sizeof tag, "W/%s", k->tag);
    an_http_set_header(out, an_view_of("ETag"), an_view_of(tag));
    an_http_set_header(out, an_view_of("Content-Encoding"), an_view_of("gzip"));
    an_http_add_header(out, an_view_of("Vary"), an_view_of("Accept-Encoding"));
  }
  an_http_send(out, 200, "text/html; charset=utf-8", small ? (an_view){page + k->page_len, k->small_len} : (an_view){page, k->page_len});
}

// ---------- Making ----------

static void an_kept_wait_end(void *data) {
  an_kept_wait **link = &an_kept_pages.waits;
  while (*link != data) link = &(*link)->next;
  *link = (*link)->next;
  HeapFree(GetProcessHeap(), 0, data);
}

// The page is ready, or it went wrong. Those who wait look again.
static void an_kept_maker_end(void *data) {
  an_kept_maker *m = data, **link = &an_kept_pages.makers;
  for (an_kept_wait *w = an_kept_pages.waits; w; w = w->next) if (w->maker == m) an_wake(w->task);
  while (*link != m) link = &(*link)->next;
  *link = m->next;
  HeapFree(GetProcessHeap(), 0, m);
}

static an_kept_maker *an_kept_maker_of(const struct an_kept_visit *v) {
  an_kept_maker *m = an_kept_pages.makers;
  while (m && (m->hash != v->hash || !an_kept_same(m->key, m->key_len, v->key.data, v->key.len))) m = m->next;
  return m;
}

static void an_kept_key_part(an_bytes *b, const void *data, int64_t len) { an_grow_add(b, &len, sizeof len), an_grow_add(b, data, len); }

static void an_kept_free(struct an_kept_visit *v) {
  an_http_pairs_free(&v->query);
  an_grow_free(&v->key);
  v->on = false;
}

// True: the page was sent. False: the caller must make it now with the request that `c` has then, and call an_kept_end.
static bool an_kept_start(an_web_call *c, an_http_response *out, struct an_kept_visit *v) {
  const an_http_request *r = c->request;
  const an_web_route *route = c->route;
  const char *query = memchr(r->target.data, '?', (size_t)r->target.len);
  an_view target = {r->target.data, query ? query - r->target.data : r->target.len};
  *v = (struct an_kept_visit){.on = true, .asked = r, .clean = {.method = an_view_of("GET"), .target = target, .path = r->path, .address = "", .secure = r->secure}};
  int64_t about[] = {route - an_web_all.routes, c->translated, c->language_chosen};
  an_grow_add(&v->key, about, sizeof about);
  an_kept_key_part(&v->key, c->language, (int64_t)strlen(c->language));
  an_kept_key_part(&v->key, target.data, target.len);
  for (int i = 0; i < route->input_count; i++) { // other names in the address do not make another page
    int at = 0;
    for (an_str *s; *route->inputs[i].name && (s = an_web_next_value(r->query, route->inputs[i].name, &at));) {
      an_grow_add(&v->key, &i, sizeof i);
      an_kept_key_part(&v->key, s->data, s->len);
      if (!an_http_pairs_add(&v->query, an_from_c(route->inputs[i].name), an_keep(s))) an_no_memory();
    }
  }
  if (v->key.failed) an_no_memory();
  v->clean.parser = &an_kept_no_headers;
  v->clean.query = &v->query;
  v->hash = an_site_hash(v->key.data, v->key.len);
#ifndef AN_DEV
  v->keep = !an_web_testing && v->key.len < 8192;
#endif
  for (bool waited = false; v->keep; waited = true) {
    an_kept *k = an_kept_find(&v->key, v->hash);
    if (k) {
      an_kept_send(k, r, out);
      an_kept_free(v);
      return true;
    }
    an_kept_maker *m = an_kept_maker_of(v);
    if (waited || !m) break; // after one turn it cannot be kept, such as a 404. Then nobody waits for others
    an_kept_wait *w = HeapAlloc(GetProcessHeap(), 0, sizeof *w);
    if (!w) an_no_memory();
    *w = (an_kept_wait){an_kept_pages.waits, an_task_now, m};
    an_end *end = an_on_end(an_kept_wait_end, w); // also when this visitor is gone in the meantime
    if (!end) HeapFree(GetProcessHeap(), 0, w), an_no_memory();
    an_kept_pages.waits = w;
    an_park(0, true);
    an_end_done(end, true);
  }
  if (v->keep && !an_kept_maker_of(v)) {
    an_kept_maker *m = HeapAlloc(GetProcessHeap(), 0, sizeof *m + (size_t)v->key.len);
    if (!m) an_no_memory();
    *m = (an_kept_maker){.next = an_kept_pages.makers, .hash = v->hash, .key_len = v->key.len, .key = (char *)(m + 1)};
    memcpy(m->key, v->key.data, (size_t)v->key.len);
    v->end = an_on_end(an_kept_maker_end, m);
    if (!v->end) HeapFree(GetProcessHeap(), 0, m), an_no_memory();
    an_kept_pages.makers = m;
  }
  for (int i = 0; i <= AN_DATA_TABLES; i++) v->before[i] = __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST);
  v->remake = an_kept_remake(an_str_view(r->path));
  v->remade = __atomic_load_n(&an_kept_remade()[v->remake], __ATOMIC_SEQ_CST);
  c->request = &v->clean;
  c->keeping = v;
  return false;
}

// Nothing that it used changed while it was made?
static bool an_kept_still(const struct an_kept_visit *v) {
  for (int i = 0; i <= AN_DATA_TABLES; i++) if (v->reads[i] && __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST) != v->before[i]) return false;
  return __atomic_load_n(&an_kept_remade()[v->remake], __ATOMIC_SEQ_CST) == v->remade;
}

static void an_kept_save(const an_web_call *c, struct an_kept_visit *v, an_http_response *out) {
  an_view policy = {0}, tag = {0};
  int64_t started = an_net_ms();
  for (int i = 0; i < out->headers.count; i++) {
    an_view name = an_str_view(out->headers.items[i].name), value = an_str_view(out->headers.items[i].value);
    if (an_view_is(name, "set-cookie")) return;
    if (an_view_is(name, "content-security-policy")) policy = value;
    if (an_view_is(name, "etag")) tag = value;
  }
  if (!tag.len || !policy.len) return; // a page for one person has no tag
  an_gzip_job *j = malloc(sizeof *j);
  if (!j) return;
  *j = (an_gzip_job){.file = INVALID_HANDLE_VALUE, .data = out->body.data, .len = out->body.len};
  an_end *end = an_on_end(an_gzip_job_end, j);
  if (!end) { free(j); return; }
  if (j->len > 65536) an_off_thread(an_gzip_work, j);
  else if (j->len >= AN_GZIP_LEAST) an_gzip_work(j);
  int reads = 0;
  for (int i = 0; i <= AN_DATA_TABLES; i++) reads += v->reads[i];
  int64_t small = j->out ? j->out_len : 0, size = (int64_t)sizeof(an_kept) + reads * (int64_t)sizeof(an_kept_read) + v->key.len + out->body.len + small;
  an_kept *k = an_kept_still(v) && tag.len < (int64_t)sizeof k->tag && policy.len < (int64_t)sizeof k->policy ? HeapAlloc(GetProcessHeap(), 0, (size_t)size) : NULL;
  if (k) {
    an_kept *old = an_kept_find(&v->key, v->hash);
    if (old) an_kept_drop(old);
    an_kept **place = &an_kept_pages.places[v->hash % AN_KEPT_PLACES];
    *k = (an_kept){.next = *place, .older = an_kept_pages.newest, .hash = v->hash, .until = c->route->renew ? started + (int64_t)c->route->renew * 1000 : 0,
      .remade = v->remade, .size = size, .remake = v->remake, .reads = reads, .page_len = out->body.len, .small_len = small, .key_len = v->key.len};
    memcpy(k->tag, tag.data, (size_t)tag.len);
    memcpy(k->policy, policy.data, (size_t)policy.len);
    for (int i = 0, n = 0; i <= AN_DATA_TABLES; i++) if (v->reads[i]) k->read[n++] = (an_kept_read){i, v->before[i]};
    char *to = (char *)an_kept_key(k);
    memcpy(to, v->key.data, (size_t)v->key.len);
    memcpy(to + k->key_len, out->body.data, (size_t)k->page_len);
    if (small) memcpy(to + k->key_len + k->page_len, j->out, (size_t)small);
    *place = k;
    if (k->older) k->older->newer = k; else an_kept_pages.oldest = k;
    an_kept_pages.newest = k;
    an_kept_pages.size += size;
    while (an_kept_pages.size > AN_KEPT_ALL && an_kept_pages.oldest != k) an_kept_drop(an_kept_pages.oldest);
  }
  an_end_done(end, true);
  if (k) an_kept_send(k, v->asked, out);
}

// After the page. `sent`: it is a normal page, and not a mistake or another address.
static void an_kept_end(an_web_call *c, an_http_response *out, struct an_kept_visit *v, bool sent) {
  static bool said;
  bool keep = v->keep && sent && out->status == 200 && !c->head.personal && !out->body.failed && out->body.len <= AN_KEPT_ONE;
  if (keep && v->moves && !c->route->renew) {
    if (!said) fprintf(stderr, "Note: static page %s is made again for each visitor, because its SQL uses the time or something random. Add: every \"10 minutes\"\n", c->route->path);
    said = true, keep = false;
  }
  c->keeping = NULL;
  c->request = v->asked;
  if (keep) an_kept_save(c, v, out);
  if (v->end) an_end_done(v->end, true);
  an_kept_free(v);
}

// remake("/prices"): the next visitor gets a new page, whichever copy of the website that is.
static void an_server_remake(const an_str *path, int line) {
  bool found = false;
  for (int i = 0; i < an_web_all.count && !found; i++) found = an_web_all.routes[i].fixed && an_web_matches(&an_web_all.routes[i], an_str_view(path));
  if (!found) an_stop(line, "`remake` found no `static page` with this address. Write only the path, such as \"/prices\"");
  int place = an_kept_remake(an_str_view(path));
  __atomic_add_fetch(&an_kept_remade()[place], 1, __ATOMIC_SEQ_CST);
  an_servers_changed(&an_servers.remade[place]);
}

__attribute__((constructor)) static void an_kept_listen(void) { an_data_seen = an_kept_seen, an_data_followed = an_live_saved; }

#endif
