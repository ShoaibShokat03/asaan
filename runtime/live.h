// live orders = try await db.all<Order>(): every open page follows what is saved. Part of web.h.
//
// The browser asks the address of its own page again, with the header x-an-live, and that answer stays open. After a change
// of a table that the `live` lines read, the page runs again on the server, from its inputs and `allow` to its first part. So
// each visitor gets only what a new visit would show now, and who signs out gets nothing more. Many changes together are one run.
// Only the rows that are new are sent; the others are a place in the list that the browser already has.
//
// One line for each message: {"tag":"...","values":{"orders":{"rows":[[0,5],{"row":{...}}]},"count":{"all":7}}}
// or {"end":true}: the page itself has another answer now, so the browser opens it again.

#define AN_LIVE_LINES 16
#define AN_LIVE_AGAIN 60000   // also without a change that we know of: another program, a right, or the time
#define AN_LIVE_SAME 100      // connections from one address
#define AN_LIVE_FAILED 10000  // after a mistake in the page

typedef struct an_live_run { // one run of the page, only for its `live` values
  bool reading;              // a `live` line is asking now
  const an_json *states;     // what the browser has in the `state` that a `live` line uses
  unsigned char reads[AN_DATA_TABLES + 1];
} an_live_run;

typedef struct { uint64_t whole, *rows; int64_t count; bool is_list; } an_live_known; // what the browser has

typedef struct an_live_line {
  struct an_live_line *next, *before;
  an_task *task;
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

static void an_live_free(void *data) {
  an_live_line *l = data;
  if (l->next) l->next->before = l->before;
  if (l->before) l->before->next = l->next; else an_lives = l->next;
  an_live_count--;
  for (int i = 0; i < AN_LIVE_LINES; i++) free(l->known[i].rows);
  if (l->has_states) an_json_free(&l->states);
  free(l);
}

static bool an_live_changed(const an_live_line *l) {
  for (int i = 0; i <= AN_DATA_TABLES; i++) if (l->run.reads[i] && l->versions[i] != __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST)) return true;
  return false;
}

// Something was saved here. What another core or server saved is seen after half a second at most.
static void an_live_saved(void) { for (an_live_line *l = an_lives; l; l = l->next) if (l->task != an_task_now && an_live_changed(l)) an_wake(l->task); }

typedef enum { AN_LIVE_OK, AN_LIVE_END, AN_LIVE_MISTAKE } an_live_result;

// Runs the page once more, with all its steps and rights. `b` gets what is new, as `"name":{...}`.
static an_live_result an_live_ask(an_live_line *l, const an_http_request *r, const an_web_site *site, bool first, an_buf *b) {
  char allowed[200];
  an_http_response none = {.status = 200};
  an_live_result result = AN_LIVE_OK;
  an_web_call c = an_web_find(r, site, allowed);
  memset(l->run.reads, 0, sizeof l->run.reads);
  l->run.reads[AN_DATA_TABLES] = 1; // a change that could be in any table
  l->run.reading = false;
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
    for (int i = 0; i < c.live_count; i++) an_live_differs(b, c.lives[i].name, c.data.bytes.data + c.lives[i].from, c.lives[i].to - c.lives[i].from, &l->known[i], first);
    l->tag = an_live_tag(&c);
  }
  an_grow_free(&c.data.bytes);
  if (l->around) an_release(c.content), c.content = NULL;
  c.live = 0;
  an_http_response_free(&none);
  an_web_free(&c);
  return result;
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
  for (bool first = true; open && !l->lost && !an_web_server->stopping && !an_paused();) {
    int64_t now = an_net_ms();
    if (now - asked >= wait && (first || wait >= AN_LIVE_FAILED || now - asked >= AN_LIVE_AGAIN || an_live_changed(l))) {
      an_buf b = {0}, all = {0};
      an_live_result result = an_live_ask(l, c->request, c->site, first, &b);
      asked = an_net_ms();
      wait = result == AN_LIVE_MISTAKE ? AN_LIVE_FAILED : 8 * (asked - now); // a slow page, or many visitors: not again at once
      if (wait < 50) wait = 50;
      if (result != AN_LIVE_MISTAKE && wait > 2000) wait = 2000;
      if (result == AN_LIVE_END) an_put_c(&all, "{\"end\":true}\n");
      else if (b.len && !(first && l->tag == has)) {
        char start[60];
        an_put(&all, start, snprintf(start, sizeof start, "{\"tag\":\"%llx\",\"values\":{", (unsigned long long)l->tag));
        an_put(&all, b.data, b.len);
        an_put_c(&all, "}}\n");
      }
      if (result == AN_LIVE_OK) first = false;
      free(b.data);
      if (all.len) open = an_http_stream_write(out, (an_view){all.data, all.len}), said = an_net_ms();
      free(all.data);
      if (result == AN_LIVE_END) open = false;
      continue;
    }
    if (now - said >= 15000) { // finds out if the visitor is still there
      open = an_http_stream_write(out, an_view_of("\n"));
      said = an_net_ms();
      continue;
    }
    int64_t until = now + 500;
    if (now - asked < wait && asked + wait < until) until = asked + wait;
    an_park(until, true);
  }
  an_end_done(end, true);
}
