// live orders = try await db.all<Order>(): every open page follows what is saved. Part of web.h.
//
// The browser asks the address of its own page again, with the header x-an-live, and that answer stays open. After a change
// of a table that the `live` lines read, the page runs again on the server, from its inputs and `allow` to its first part. So
// each visitor gets only what a new visit would show now, and who signs out gets nothing more. Many changes together are one run.
// Only the rows that are new are sent; the others are a place in the list that the browser already has.
//
// One line for each message: {"tag":"...","values":{"orders":{"rows":[[0,5],{"row":{...}}]},"count":{"all":7}}}
// or {"end":true}: the page itself has another answer now, so the browser opens it again.
//
// When the compiler is sure that the page is the same for everybody (same_for_all in static_check.h), the open pages with the same
// address, language and `state` are a group: one of them runs the page, and all get its message. After a change they take turns,
// a few in each step of the loop, so that a new visit does not wait for all of them.

#define AN_LIVE_LINES 16
#define AN_LIVE_AGAIN 60000   // also without a change that we know of: another program, a right, or the time
#define AN_LIVE_SAME 100      // connections from one address
#define AN_LIVE_FAILED 10000  // after a mistake in the page
#define AN_LIVE_TURNS 16      // so many work in one step of the loop, and more when very many pages are open

typedef struct an_live_run { // one run of the page, only for its `live` values
  bool reading;              // a `live` line is asking now
  bool same;                 // everybody who sends the same gets the same
  const an_json *states;     // what the browser has in the `state` that a `live` line uses
  unsigned char reads[AN_DATA_TABLES + 1];
} an_live_run;

typedef struct { uint64_t whole, *rows; int64_t count; bool is_list; } an_live_known; // what the browser has

typedef struct an_live_group {
  struct an_live_group *next;
  an_buf key;
  int lines;
  struct an_live_line *runner, *chosen; // runs the page now, or will do it at its turn
  unsigned char reads[AN_DATA_TABLES + 1];
  int64_t versions[AN_DATA_TABLES + 1];
  uint64_t tag, tag_before;
  an_buf news, all;          // the values, for who has `tag_before`, and for others
  an_live_known known[AN_LIVE_LINES];
  int64_t asked, wait, runs;
  bool ended;
} an_live_group;
static an_live_group *an_live_groups;

typedef struct an_live_line {
  struct an_live_line *next, *before;
  an_task *task;
  an_live_group *group;      // or NULL: it runs the page for itself
  int64_t runs;              // of the group, when it came
  struct an_live_line *after_me; // in the queue
  bool queued, turn, waiting; // turn: it may work now. waiting: nothing else is going on in its task
  an_buf key;
  char address[46];
  bool lost, around; // around: these are the values of the `layout`
  an_live_run run;
  an_json states;
  bool has_states;
  int64_t versions[AN_DATA_TABLES + 1];
  uint64_t tag;
  an_live_known known[AN_LIVE_LINES];
} an_live_line;
static an_live_line *an_lives;
static int an_live_count;

// ---------- While the page runs ----------

static void an_live_reads(bool on) { if (an_web_now->rerun) an_web_now->rerun->reading = on; }

// Instead of an_live_send, for a `live` value
static void an_live_follow(const char *name, const an_type *t, const void *place, int line) {
  an_web_call *c = an_web_now;
  an_live_reads(false);
  int64_t from = c->data.bytes.len;
  an_live_send(name, t, place, line);
  from += (c->data.bytes.data[from] == ',') + (int64_t)strlen(name) + 3; // "name":
  if (c->live_count == AN_LIVE_LINES) return;
  c->lives[c->live_count].name = name;
  c->lives[c->live_count].from = from;
  c->lives[c->live_count++].to = c->data.bytes.len;
}

static void an_live_same(void) { if (an_web_now->rerun) an_web_now->rerun->same = true; }
static bool an_live_only(void) { return an_web_now->rerun != NULL; }

// The `state` that a `live` line uses has the value of the browser. That can be any value, as an input of a page.
static bool an_live_state(const char *name, const an_type *t, void *place) {
  an_web_call *c = an_web_now;
  const an_json *v = c->rerun && c->rerun->states ? an_json_find(c->rerun->states, name, (int64_t)strlen(name)) : NULL;
  if (!v) return false;
  const char *reason;
  an_str *text = an_json_text(v, &reason);
  if (text) an_value_from_json(t, text, place, 0), an_release(text);
  if (text && !an_failure) return true;
  if (an_failure) an_release(an_take_failure());
  memset(place, 0, t->size);
  an_web_refuse(c, 400, "`%s` has a value that is not possible", name);
  return false;
}

static uint64_t an_live_tag(const an_web_call *c) {
  uint64_t tag = 1;
  for (int i = 0; i < c->live_count; i++) tag = tag * 31 + an_site_hash(c->data.bytes.data + c->lives[i].from, c->lives[i].to - c->lives[i].from);
  return tag;
}

// The page itself tells the browser which data it has, so the first answer can be empty.
static void an_live_close_data(an_web_call *c) {
  an_json_close(&c->data, '}'); // of the values
  if (c->live_count && !c->data.bytes.failed) {
    char tag[20];
    snprintf(tag, sizeof tag, "%llx", (unsigned long long)an_live_tag(c));
    an_json_put_name(&c->data, "live", 4);
    an_web_put_name(&c->data, tag);
  }
  an_json_close(&c->data, '}');
}

// ---------- What is new ----------

// The end of the value at `s`. Our own JSON is always correct.
static const char *an_live_value_end(const char *s, const char *end) {
  int depth = 0;
  for (bool text = false; s < end; s++) {
    if (text) {
      if (*s == '\\') s++;
      else if (*s == '"') text = false;
      continue;
    }
    if (*s == '"') text = true;
    else if (*s == '[' || *s == '{') depth++;
    else if (*s == ']' || *s == '}') { if (!depth--) break; }
    else if (*s == ',' && !depth) break;
  }
  return s;
}

static void an_live_span_put(an_buf *b, int64_t from, int64_t count, bool *more) {
  char s[60];
  if (count) an_put(b, s, snprintf(s, sizeof s, "%s[%lld,%lld]", *more ? "," : "", (long long)from, (long long)count)), *more = true;
}

// Adds what changed to `b`, or nothing. `k` is then what the browser has.
static void an_live_differs(an_buf *b, const char *name, const char *s, int64_t len, an_live_known *k, bool first) {
  uint64_t whole = an_site_hash(s, len);
  if (!first && whole == k->whole) return;
  const char *end = s + len;
  int64_t count = 0, places = 16, room = 0;
  uint64_t *rows = NULL;
  bool is_list = *s == '[', by_rows = is_list && !first && k->is_list, more = false;
  int64_t *table = NULL;
  if (by_rows) {
    while (places < k->count * 2) places *= 2;
    if ((table = calloc((size_t)places, sizeof *table)))
      for (int64_t i = 0; i < k->count; i++) {
        uint64_t at = k->rows[i] % (uint64_t)places;
        while (table[at] && k->rows[table[at] - 1] != k->rows[i]) at = (at + 1) % (uint64_t)places;
        if (!table[at]) table[at] = i + 1;
      }
    by_rows = table != NULL;
  }
  an_put_c(b, b->len ? ",\"" : "\""), an_put_c(b, name), an_put_c(b, by_rows ? "\":{\"rows\":[" : "\":{\"all\":");
  if (!by_rows) an_put(b, s, len);
  int64_t from = 0, same = 0; // rows that the browser has, one after the other
  for (const char *p = s + 1; is_list && p < end && *p != ']'; count++) {
    const char *stop = an_live_value_end(p, end);
    uint64_t hash = an_site_hash(p, stop - p);
    if (count == room) {
      uint64_t *bigger = realloc(rows, (size_t)(room = room ? room * 2 : 32) * sizeof *rows);
      if (!bigger) { free(rows), free(table); an_stop(0, "There is not enough memory"); }
      rows = bigger;
    }
    rows[count] = hash;
    if (by_rows) {
      int64_t old = same && from + same < k->count && k->rows[from + same] == hash ? from + same : -1;
      if (old < 0) {
        uint64_t at = hash % (uint64_t)places;
        while (table[at] && k->rows[table[at] - 1] != hash) at = (at + 1) % (uint64_t)places;
        old = table[at] - 1;
      }
      if (old >= 0 && same && old == from + same) same++;
      else {
        an_live_span_put(b, from, same, &more);
        from = old, same = old >= 0;
        if (old < 0) an_put_c(b, more ? ",{\"row\":" : "{\"row\":"), an_put(b, p, stop - p), an_put_c(b, "}"), more = true;
      }
    }
    p = stop < end && *stop == ',' ? stop + 1 : stop;
  }
  if (by_rows) an_live_span_put(b, from, same, &more), an_put_c(b, "]");
  an_put_c(b, "}");
  free(table);
  free(k->rows);
  *k = (an_live_known){whole, rows, count, is_list};
}

// ---------- The open answer ----------

static an_live_line *an_live_queue, *an_live_queue_last;
static int an_live_turns;

static void an_live_give_turns(void) {
  while (an_live_queue && an_live_turns < AN_LIVE_TURNS + an_live_count / 40) {
    an_live_line *l = an_live_queue;
    if (!(an_live_queue = l->after_me)) an_live_queue_last = NULL;
    l->queued = false;
    if (!l->waiting && l->task != an_task_now) { // it is still sending, and looks for changes by itself after that
      if (l->group && l->group->chosen == l) l->group->chosen = NULL;
      continue;
    }
    l->turn = true;
    an_live_turns++;
    if (l->task != an_task_now) an_wake(l->task); // it goes on in the next step of the loop
  }
}

static void an_live_line_up(an_live_line *l) {
  if (l->queued || l->turn) return;
  l->queued = true;
  l->after_me = NULL;
  if (an_live_queue) an_live_queue_last->after_me = l; else an_live_queue = l;
  an_live_queue_last = l;
}

static void an_live_turn_ends(an_live_line *l) {
  if (!l->turn) return;
  l->turn = false;
  an_live_turns--;
  an_live_give_turns();
}

static void an_live_leave(an_live_line *l) {
  an_live_group *g = l->group;
  l->group = NULL;
  if (!g) return;
  if (g->chosen == l) g->chosen = NULL;
  if (g->runner == l) g->runner = NULL, g->asked = an_net_ms(), g->wait = AN_LIVE_FAILED; // it was stopped while it ran the page
  if (--g->lines) return;
  for (an_live_group **at = &an_live_groups; *at; at = &(*at)->next) if (*at == g) { *at = g->next; break; }
  for (int i = 0; i < AN_LIVE_LINES; i++) free(g->known[i].rows);
  free(g->key.data), free(g->news.data), free(g->all.data), free(g);
}

static void an_live_free(void *data) {
  an_live_line *l = data;
  if (l->next) l->next->before = l->before;
  if (l->before) l->before->next = l->next; else an_lives = l->next;
  an_live_count--;
  for (an_live_line **at = &an_live_queue, *last = NULL; l->queued && *at; last = *at, at = &(*at)->after_me) if (*at == l) {
    *at = l->after_me;
    if (an_live_queue_last == l) an_live_queue_last = last;
    break;
  }
  an_live_leave(l);
  an_live_turn_ends(l);
  for (int i = 0; i < AN_LIVE_LINES; i++) free(l->known[i].rows);
  if (l->has_states) an_json_free(&l->states);
  free(l->key.data), free(l);
}

static bool an_live_changed(const unsigned char *reads, const int64_t *versions) {
  for (int i = 0; i <= AN_DATA_TABLES; i++) if (reads[i] && versions[i] != __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST)) return true;
  return false;
}

// ---------- A `live` line of an app: POST /_an/call/orders?live=<what it has seen> ----------
// The answer has "seen":"<number>:<table>,<table>", the tables that the function read and one number for how they were. The app
// sends it with the next call, and that one waits until one of them has changed, or 25 seconds. Then the function runs as always,
// with all its rights. So nothing is kept between two calls, and each can go to another core or server.

#define AN_LIVE_CALL_MS 25000

typedef struct an_live_caller {
  struct an_live_caller *next;
  an_task *task;
  char address[46];
  unsigned char reads[AN_DATA_TABLES + 1];
  int64_t versions[AN_DATA_TABLES + 1];
} an_live_caller;
static an_live_caller *an_live_callers;

static void an_live_caller_free(void *data) {
  for (an_live_caller **at = &an_live_callers; *at; at = &(*at)->next) if (*at == data) { *at = (*at)->next; break; }
  free(data);
}

static int64_t an_live_since(void) { // the numbers of the tables start again with the program
  static int64_t since;
  if (!since) since = an_net_ms() * 1000003 + 1;
  return an_cores ? 0 : since; // with several cores, all copies must say the same
}

static uint64_t an_live_versions_tag(const unsigned char *reads, const int64_t *versions) {
  uint64_t tag = 1469598103934665603u ^ (uint64_t)an_live_since();
  for (int i = 0; i <= AN_DATA_TABLES; i++) if (reads[i]) tag = (tag ^ ((uint64_t)versions[i] * 1024 + (uint64_t)i)) * 1099511628211u;
  return tag;
}

static void an_live_versions_now(int64_t *versions) { for (int i = 0; i <= AN_DATA_TABLES; i++) versions[i] = __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST); }

// Waits if there is nothing new. Then the function must run, and `run` collects the tables. False: it is a normal call.
static bool an_live_call(an_web_call *c, an_live_run *run, int64_t *versions) {
  const an_str *given = an_http_pairs_get(c->request->query, "live");
  if (!given) return false;
  char text[1100];
  size_t len = given->len < (int64_t)sizeof text ? (size_t)given->len : 0;
  memcpy(text, given->data, len), text[len] = 0;
  char *at;
  uint64_t tag = strtoull(text, &at, 16);
  int same = 0, all = 0;
  for (const an_live_caller *l = an_live_callers; l; l = l->next) all++, same += !strcmp(l->address, c->address);
  if (*at == ':' && same < AN_LIVE_SAME && all + an_live_count + an_web_listener_count < an_web_most_listeners) {
    an_live_caller *l = an_shared_realloc(NULL, sizeof *l);
    if (!l) an_no_memory();
    memset(l, 0, sizeof *l);
    l->next = an_live_callers, l->task = an_task_now;
    memcpy(l->address, c->address, sizeof l->address);
    an_live_callers = l;
    an_end *end = an_on_end(an_live_caller_free, l);
    if (!end) an_live_caller_free(l), an_no_memory();
    l->reads[AN_DATA_TABLES] = 1;
    while (*at == ':' || *at == ',') {
      long place = strtol(at + 1, &at, 10);
      if (place >= 0 && place < AN_DATA_TABLES) l->reads[place] = 1;
    }
    an_live_versions_now(l->versions);
    if (an_live_versions_tag(l->reads, l->versions) == tag)
      for (int64_t until = an_net_ms() + AN_LIVE_CALL_MS, now; (now = an_net_ms()) < until && !an_live_changed(l->reads, l->versions) && !an_web_server->stopping && !an_paused();)
        an_park(now + 500 < until ? now + 500 : until, true);
    an_end_done(end, true);
  }
  an_live_versions_now(versions); // before the function reads
  memset(run, 0, sizeof *run);
  run->reads[AN_DATA_TABLES] = 1, run->reading = true;
  c->rerun = run;
  return true;
}

static void an_live_call_seen(const an_live_run *run, const int64_t *versions, char *seen, size_t size) {
  size_t n = (size_t)snprintf(seen, size, "%llx:", (unsigned long long)an_live_versions_tag(run->reads, versions));
  for (int i = 0; i < AN_DATA_TABLES && n + 6 < size; i++) if (run->reads[i]) n += (size_t)snprintf(seen + n, size - n, "%s%d", seen[n - 1] == ':' ? "" : ",", i);
}

// Something was saved here. What another core or server saved is seen after half a second at most.
static void an_live_saved(void) {
  for (an_live_caller *l = an_live_callers; l; l = l->next) if (l->task != an_task_now && an_live_changed(l->reads, l->versions)) an_wake(l->task);
  for (an_live_line *l = an_lives; l; l = l->next) {
    an_live_group *g = l->group;
    if (!l->waiting || l->task == an_task_now || l->queued || l->turn) continue;
    if (g && (g->runner || g->chosen || !an_live_changed(g->reads, g->versions))) continue;
    if (!g && !an_live_changed(l->run.reads, l->versions)) continue;
    if (g) g->chosen = l;
    an_live_line_up(l);
  }
  an_live_give_turns();
}

typedef enum { AN_LIVE_OK, AN_LIVE_END, AN_LIVE_MISTAKE } an_live_result;

// Runs the page once more, with all its steps and rights. `b` gets what is new, as `"name":{...}`.
// For a group: everything goes into the group.
static an_live_result an_live_ask(an_live_line *l, const an_http_request *r, const an_web_site *site, bool first, an_buf *b) {
  char allowed[200];
  an_http_response none = {.status = 200};
  an_live_result result = AN_LIVE_OK;
  an_web_call c = an_web_find(r, site, allowed);
  memset(l->run.reads, 0, sizeof l->run.reads);
  l->run.reads[AN_DATA_TABLES] = 1; // a change that could be in any table
  l->run.reading = l->run.same = false;
  for (int i = 0; i <= AN_DATA_TABLES; i++) l->versions[i] = __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST);
  c.response = &none;
  c.rerun = &l->run;
  an_language_choose(&c);
  an_time_limit(an_web_server->limits.work.time_ms);
  if (l->around) c.route = an_web_special(AN_WEB_LAYOUT), c.content = an_new_text(0);
  if (!c.route || (an_web_steps && !l->around && !an_web_before(&c, &none, false))) result = AN_LIVE_END;
  else {
    an_web_run(&c, c.route);
    if (an_failure) an_web_answer_failure(&c, &none), result = none.status >= 500 ? AN_LIVE_MISTAKE : AN_LIVE_END;
    else if (c.status || c.go_to || c.answer_status >= 400 || !c.live_count) result = AN_LIVE_END;
  }
  an_time_limit(0);
  if (result == AN_LIVE_OK) {
    an_owner *owner = an_owner_use(NULL); // it can become a part of a group, which stays longer than this task. Nothing waits here
    an_live_group *g = l->group;
    uint64_t tag = an_live_tag(&c);
    if (g) g->news.len = g->all.len = 0;
    for (int i = 0; i < c.live_count; i++) {
      const char *value = c.data.bytes.data + c.lives[i].from;
      int64_t len = c.lives[i].to - c.lives[i].from;
      an_live_differs(g ? &g->news : b, c.lives[i].name, value, len, g ? &g->known[i] : &l->known[i], first);
      if (g) an_put_c(&g->all, i ? ",\"" : "\""), an_put_c(&g->all, c.lives[i].name), an_put_c(&g->all, "\":{\"all\":"), an_put(&g->all, value, len), an_put_c(&g->all, "}");
    }
    if (g) {
      memcpy(g->reads, l->run.reads, sizeof g->reads), memcpy(g->versions, l->versions, sizeof g->versions);
      g->tag_before = g->tag, g->tag = tag, g->runs++;
    } else l->tag = tag;
    if (first && l->run.same) { // what the page can depend on
      an_view host;
      char s[60];
      if (!an_http_header(r, "host", &host)) host = (an_view){"", 0};
      an_put(&l->key, s, snprintf(s, sizeof s, "%d %d %s %lld ", l->around, c.translated, c.language, (long long)r->target.len));
      an_put(&l->key, r->target.data, r->target.len), an_put_c(&l->key, " "), an_put(&l->key, host.data, host.len), an_put_c(&l->key, " ");
      const char *reason;
      an_str *states = l->run.states ? an_json_text(l->run.states, &reason) : NULL;
      if (states) an_put(&l->key, states->data, states->len), an_release(states);
    }
    an_owner_use(owner);
  }
  an_grow_free(&c.data.bytes);
  if (l->around) an_release(c.content), c.content = NULL;
  c.live = 0;
  an_http_response_free(&none);
  an_web_free(&c);
  return result;
}

// After its first run
static void an_live_join(an_live_line *l) {
  if (!l->run.same || !l->key.len) return;
  an_live_group *g = an_live_groups;
  while (g && (g->ended || g->key.len != l->key.len || memcmp(g->key.data, l->key.data, (size_t)g->key.len))) g = g->next;
  if (!g) {
    if (!(g = an_shared_realloc(NULL, sizeof *g))) return;
    *g = (an_live_group){.next = an_live_groups, .key = l->key, .tag = l->tag, .tag_before = l->tag, .asked = an_net_ms(), .wait = 50};
    memcpy(g->reads, l->run.reads, sizeof g->reads), memcpy(g->versions, l->versions, sizeof g->versions);
    memcpy(g->known, l->known, sizeof g->known);
    memset(l->known, 0, sizeof l->known);
    l->key = (an_buf){0};
    an_live_groups = g;
  }
  g->lines++;
  l->group = g, l->runs = g->runs;
  for (int i = 0; i < AN_LIVE_LINES; i++) free(l->known[i].rows), l->known[i] = (an_live_known){0};
  free(l->key.data), l->key = (an_buf){0};
}

static bool an_live_send_values(an_live_line *l, an_http_response *out, uint64_t tag, const an_buf *values) {
  an_buf all = {0}; // a copy, because sending can wait
  char start[60];
  an_put(&all, start, snprintf(start, sizeof start, "{\"tag\":\"%llx\",\"values\":{", (unsigned long long)tag));
  an_put(&all, values->data, values->len);
  an_put_c(&all, "}}\n");
  l->tag = tag;
  bool open = an_http_stream_write(out, (an_view){all.data, all.len});
  free(all.data);
  return open;
}

static int64_t an_live_wait(an_live_result result, int64_t took) { // a slow page, or many visitors: not again at once
  int64_t wait = 8 * took;
  return result == AN_LIVE_MISTAKE ? AN_LIVE_FAILED : wait < 50 ? 50 : wait > 2000 ? 2000 : wait;
}

// x-an-live: {"tag":"1f","home":"/_an/12/","states":{"room":"sales"}}, written as in an address.
static void an_live_serve(an_web_call *c, an_view header) {
  int same = 0;
  for (an_live_line *l = an_lives; l; l = l->next) same += !strcmp(l->address, c->address);
  if (same >= AN_LIVE_SAME || an_live_count + an_web_listener_count >= an_web_most_listeners) return an_web_refuse(c, same >= AN_LIVE_SAME ? 429 : 503, "Too many open connections. Try again later");
  an_live_line *l = an_shared_realloc(NULL, sizeof *l);
  if (!l) an_no_memory();
  *l = (an_live_line){.next = an_lives, .task = an_task_now};
  memcpy(l->address, c->address, sizeof l->address);
  if (l->next) l->next->before = l;
  an_lives = l;
  an_live_count++;
  an_end *end = an_on_end(an_live_free, l);
  if (!end) an_live_free(l), an_no_memory();
  an_json_error e;
  an_str *text = an_http_decode(header, false);
  if (text) l->has_states = an_json_parse_bytes(text->data, text->len, NULL, &l->states, &e), an_release(text);
  const an_json *tag = l->has_states ? an_json_find(&l->states, "tag", 3) : NULL, *home = l->has_states ? an_json_find(&l->states, "home", 4) : NULL;
  const an_json *around = l->has_states ? an_json_find(&l->states, "around", 6) : NULL;
  l->around = around && around->kind == AN_JSON_BOOL && around->yes;
  l->run.states = l->has_states ? an_json_find(&l->states, "states", 6) : NULL;
  if (l->run.states && l->run.states->kind != AN_JSON_OBJECT) l->run.states = NULL;
  uint64_t has = tag && tag->kind == AN_JSON_TEXT ? strtoull(tag->text->data, NULL, 16) : 0;
  bool old_page = !home || home->kind != AN_JSON_TEXT || !an_view_is(an_str_view(home->text), an_web_site_look->home);
  an_http_response *out = c->response;
  out->status = 200;
  an_http_set_header(out, an_view_of("Content-Type"), an_view_of("application/x-ndjson; charset=utf-8"));
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
  an_http_set_header(out, an_view_of("X-Accel-Buffering"), an_view_of("no")); // for a proxy that collects answers
  bool open = an_http_stream(out, -1) && an_http_stream_write(out, an_view_of("\n"));
  if (open && old_page) an_http_stream_write(out, an_view_of("{\"old\":true}\n")), open = false;
  int64_t asked = 0, wait = 0, said = an_net_ms();
  const char *finish = "{\"end\":true}\n";
  for (bool first = true; open && !l->lost && !an_web_server->stopping && !an_paused();) {
    an_live_group *g = l->group;
    int64_t now = an_net_ms(), until = now + 500;
    bool work = first, runs = first;
    if (g && g->ended) {
      an_http_stream_write(out, an_view_of(finish));
      break;
    }
    if (g && !g->runner) {
      bool changed = an_live_changed(g->reads, g->versions), old = l->tag != g->tag && (g->runs > l->runs || !changed);
      runs = changed || g->wait >= AN_LIVE_FAILED || now - g->asked >= AN_LIVE_AGAIN || (old && l->tag != g->tag_before && !g->all.len);
      if (runs && now - g->asked < g->wait) {
        if (g->asked + g->wait < until) until = g->asked + g->wait;
        runs = false;
      }
      if (runs && g->chosen && g->chosen != l) runs = false; // another one does it
      if (runs) g->chosen = l;
      work = runs || (old && (g->all.len || l->tag == g->tag_before));
    } else if (!g && !first) {
      runs = wait >= AN_LIVE_FAILED || now - asked >= AN_LIVE_AGAIN || an_live_changed(l->run.reads, l->versions);
      if (runs && now - asked < wait) {
        if (asked + wait < until) until = asked + wait;
        runs = false;
      }
      work = runs;
    }
    if (work && !first && !l->turn) {
      an_live_line_up(l);
      an_live_give_turns();
      if (l->turn) until = now; // now, but after others that wait in this step
      work = false;
    } else an_live_turn_ends(l);
    if (work && g && runs) {
      an_buf none = {0};
      g->chosen = NULL, g->runner = l;
      an_live_result result = an_live_ask(l, c->request, c->site, false, &none);
      g->runner = NULL;
      g->asked = an_net_ms(), g->wait = an_live_wait(result, g->asked - now);
      g->ended = result == AN_LIVE_END;
      for (an_live_line *o = an_lives; o; o = o->next) if (o != l && o->group == g && o->waiting && (g->ended || o->tag != g->tag)) an_live_line_up(o);
      an_live_give_turns();
      if (g->ended || l->tag == g->tag) continue;
    }
    if (work && g) {
      open = an_live_send_values(l, out, g->tag, l->tag == g->tag_before && g->news.len ? &g->news : &g->all), said = an_net_ms();
      continue;
    }
    if (work) {
      an_buf b = {0};
      uint64_t had = first ? has : l->tag;
      an_live_result result = an_live_ask(l, c->request, c->site, first, &b);
      asked = an_net_ms(), wait = an_live_wait(result, asked - now);
      if (result == AN_LIVE_END) an_http_stream_write(out, an_view_of(finish)), open = false;
      else if (result == AN_LIVE_OK) {
        uint64_t tag = l->tag;
        if (first) an_live_join(l);
        first = false;
        if (b.len && tag != had) open = an_live_send_values(l, out, tag, &b), said = an_net_ms();
      }
      free(b.data);
      continue;
    }
    if (now - said >= 15000) { // finds out if the visitor is still there
      open = an_http_stream_write(out, an_view_of("\n"));
      said = an_net_ms();
      continue;
    }
    l->waiting = true;
    an_park(until, true);
    l->waiting = false;
  }
  an_end_done(end, true);
}
