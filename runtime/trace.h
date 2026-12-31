// app.traces(): follows each request through all servers, and sends what it did and how long that took to a service that shows it.
// Only programs with this line have this file. The format is OTLP with JSON, the standard of OpenTelemetry. What is written into .env:
//
//   OTEL_EXPORTER_OTLP_ENDPOINT=https://otlp.example.com     without it, nothing is measured or sent
//   OTEL_EXPORTER_OTLP_HEADERS=Authorization=Bearer%20abc    the key of the service
//   OTEL_SERVICE_NAME=shop                                   or app.name
//   OTEL_TRACES_SAMPLER_ARG=0.1                              only one of ten requests
//
// The hooks for it are in task.h. No values of the program go out: only the pattern of an address, SQL with ? in it, and names of servers.

#define AN_TRACE_MOST 4096 // that wait to be sent. When there are more, the new ones are left out
#define AN_TRACE_TOGETHER 256
#define AN_TRACE_WAIT 5000

typedef struct {
  unsigned char trace[16], id[8], parent[8];
  bool has_parent, bad;
  char kind; // 's' request, 'd' database, 'c' call of another server, 'j' work in the background
  int status;
  uint64_t from, to; // nanoseconds since 1970
  unsigned long long problem;
  const char *system;
  char name[120], what[600];
} an_trace_span;

static struct {
  an_trace_span *all;
  int first, count;
  long long lost;
  double share;
  an_bytes address;
  an_http_pairs headers;
  char service[100];
  an_task *sleeper;
  bool running, ending, silent;
} an_traces;

#ifdef _WIN32
void __stdcall an_trace_ticks(uint64_t *) __asm__("GetSystemTimePreciseAsFileTime");
static uint64_t an_trace_now(void) {
  uint64_t t;
  an_trace_ticks(&t);
  return (t - 116444736000000000ull) * 100;
}
#else
static uint64_t an_trace_now(void) {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}
#endif

static void an_trace_hex(char *out, const unsigned char *b, int len) {
  for (int i = 0; i < len; i++) snprintf(out + 2 * i, 3, "%02x", b[i]);
}

static bool an_trace_unhex(unsigned char *out, const char *text, int len) { // false also when all of it is 0
  int any = 0;
  for (int i = 0; i < len * 2; i++) {
    int c = text[i], v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
    if (v < 0) return false;
    out[i / 2] = (unsigned char)(i % 2 ? out[i / 2] | v : v << 4);
    any |= v;
  }
  return any;
}

static void an_trace_text(char *out, size_t room, const char *text, int64_t len) { // cuts only between letters
  size_t n = len < 0 ? 0 : (size_t)len;
  if (n >= room) for (n = room - 1; n && ((unsigned char)text[n] & 0xC0) == 0x80;) n--;
  memcpy(out, text, n), out[n] = 0;
}

static an_trace_span *an_trace_add(const an_trace_root *t) {
  if (an_traces.count == AN_TRACE_MOST) return an_traces.lost++, NULL;
  an_trace_span *s = &an_traces.all[(an_traces.first + an_traces.count++) % AN_TRACE_MOST];
  memset(s, 0, sizeof *s);
  memcpy(s->trace, t->trace, 16);
  s->to = an_trace_now();
  return s;
}

// ---------- The hooks ----------

static void an_trace_open(char kind, const char *method, const char *path, const void *request) {
  an_trace_root *t = &an_task_now->root->trace;
  if (t->kind) return; // a tool or a step inside of it
  unsigned char fresh[24];
  if (!an_random(fresh, sizeof fresh)) return;
  *t = (an_trace_root){.kind = kind, .method = method, .path = path, .from = an_trace_now()};
  memcpy(t->trace, fresh, 16), memcpy(t->span, fresh + 16, 8);
  an_view from;
  unsigned char trace[16], parent[8], flags[1] = {0};
  // 00-4bf92f3577b34da6a3ce929d0e0e4736-00f067aa0ba902b7-01
  if (request && an_http_header(request, "traceparent", &from) && from.len >= 55 && (from.len == 55 || from.data[55] == '-') && memcmp(from.data, "ff", 2) && from.data[2] == '-' && from.data[35] == '-' && from.data[52] == '-'
      && an_trace_unhex(trace, from.data + 3, 16) && an_trace_unhex(parent, from.data + 36, 8)) {
    an_trace_unhex(flags, from.data + 53, 1);
    memcpy(t->trace, trace, 16), memcpy(t->parent, parent, 8);
    t->has_parent = true;
    t->sampled = flags[0] & 1;
  } else {
    uint64_t number = 0;
    for (int i = 8; i < 16; i++) number = number << 8 | t->trace[i];
    t->sampled = (double)(number >> 1) < an_traces.share * 9223372036854775808.0;
  }
}

static void an_trace_begin(an_trace_call *c) {
  const an_trace_root *t = an_task_now ? &an_task_now->root->trace : NULL;
  if (!t || !t->kind || !an_random(c->id, sizeof c->id)) return;
  char trace[33], id[17];
  an_trace_hex(trace, t->trace, 16), an_trace_hex(id, c->id, 8);
  snprintf(c->header, sizeof c->header, "00-%s-%s-%02d", trace, id, t->sampled);
  c->on = t->sampled;
  c->from = an_trace_now();
}

static an_trace_span *an_trace_end(const an_trace_call *c, char kind, bool ok) {
  const an_trace_root *t = &an_task_now->root->trace;
  an_trace_span *s = c->on ? an_trace_add(t) : NULL;
  if (!s) return NULL;
  memcpy(s->id, c->id, 8), memcpy(s->parent, t->span, 8);
  s->has_parent = true;
  s->kind = kind, s->bad = !ok, s->from = c->from;
  return s;
}

static void an_trace_asked(const an_trace_call *c, const char *method, const char *host, int status, bool ok) {
  an_trace_span *s = an_trace_end(c, 'c', ok && status < 400);
  if (!s) return;
  s->status = ok ? status : 0;
  snprintf(s->name, sizeof s->name, "%s", method);
  snprintf(s->what, sizeof s->what, "%s", host);
}

static const char *an_trace_system(int kind) { return kind == AN_DB_SQLITE ? "sqlite" : kind == AN_DB_MYSQL ? "mysql" : "postgresql"; }

static void an_trace_queried(const an_trace_call *c, const void *query, int kind, bool ok) {
  an_trace_span *s = an_trace_end(c, 'd', ok);
  const an_query *q = query;
  if (!s) return;
  s->system = an_trace_system(kind);
  char text[sizeof s->what + 8];
  size_t n = 0;
  for (int i = 0; i <= q->count && n < sizeof s->what; i++) {
    if (i) text[n++] = '?';
    for (int64_t k = 0; k < q->pieces[i]->len && n < sizeof s->what + 1; k++) text[n++] = q->pieces[i]->data[k];
  }
  an_trace_text(s->what, sizeof s->what, text, (int64_t)n);
  int from = 0, to = 0; // the first word is the name
  while (s->what[from] && !isalpha((unsigned char)s->what[from])) from++;
  for (to = from; isalpha((unsigned char)s->what[to]) && to - from < 20;) to++;
  snprintf(s->name, sizeof s->name, "%.*s", to - from, s->what + from);
}

static void an_trace_added(const an_trace_call *c, const char *table, int kind, bool ok) {
  an_trace_span *s = an_trace_end(c, 'd', ok);
  if (!s) return;
  s->system = an_trace_system(kind);
  snprintf(s->name, sizeof s->name, "insert %s", table);
  snprintf(s->what, sizeof s->what, "insert into %s", table);
}

// The request or the job is over, also when it was stopped in the middle. In the loop.
static void an_trace_close(an_root *root) {
  an_trace_root *t = &root->trace;
  unsigned long long problem = t->problem ? t->problem : an_trace.problem;
  an_trace.problem = 0;
  if (!t->kind || !t->sampled || !t->method) return;
  an_trace_span *s = an_trace_add(t);
  if (!s) return;
  memcpy(s->id, t->span, 8), memcpy(s->parent, t->parent, 8);
  s->has_parent = t->has_parent;
  s->kind = t->kind, s->from = t->from;
  s->status = t->kind == 's' && !t->status && root->stopped ? 500 : t->status;
  s->bad = t->bad || root->stopped || s->status >= 500;
  s->problem = problem;
  snprintf(s->name, sizeof s->name, "%s %s", t->method, t->path ? t->path : "");
  if (t->kind == 's') snprintf(s->what, sizeof s->what, "%s", t->path);
}

// ---------- Sending ----------

static void an_trace_put(an_bytes *b, const char *s) { an_grow_add(b, s, (int64_t)strlen(s)); }

static void an_trace_put_text(an_bytes *b, const char *s) { // with " "
  char code[8];
  an_grow_add(b, "\"", 1);
  for (; *s; s++) {
    if (*s == '"' || *s == '\\') an_grow_add(b, "\\", 1), an_grow_add(b, s, 1);
    else if ((unsigned char)*s < 32) an_grow_add(b, code, snprintf(code, sizeof code, "\\u%04x", *s));
    else an_grow_add(b, s, 1);
  }
  an_grow_add(b, "\"", 1);
}

static void an_trace_put_value(an_bytes *b, bool *any, const char *key, const char *text, unsigned long long number) {
  char n[60];
  an_trace_put(b, *any ? ",{\"key\":\"" : "{\"key\":\"");
  *any = true;
  an_trace_put(b, key), an_trace_put(b, "\",\"value\":{");
  if (text) an_trace_put(b, "\"stringValue\":"), an_trace_put_text(b, text);
  else snprintf(n, sizeof n, "\"intValue\":\"%llu\"", number), an_trace_put(b, n);
  an_trace_put(b, "}}");
}

static void an_trace_put_span(an_bytes *b, const an_trace_span *s) {
  char t[33], id[17], up[17], line[260], method[20];
  bool any = false;
  an_trace_hex(t, s->trace, 16), an_trace_hex(id, s->id, 8), an_trace_hex(up, s->parent, 8);
  an_grow_add(b, line, snprintf(line, sizeof line, "{\"traceId\":\"%s\",\"spanId\":\"%s\",%s%s%s\"name\":", t, id, s->has_parent ? "\"parentSpanId\":\"" : "", s->has_parent ? up : "", s->has_parent ? "\"," : ""));
  an_trace_put_text(b, s->name);
  an_grow_add(b, line, snprintf(line, sizeof line, ",\"kind\":%d,\"startTimeUnixNano\":\"%llu\",\"endTimeUnixNano\":\"%llu\",\"attributes\":[", s->kind == 's' ? 2 : s->kind == 'j' ? 1 : 3,
                                (unsigned long long)s->from, (unsigned long long)(s->to < s->from ? s->from : s->to)));
  if (s->kind == 'd') an_trace_put_value(b, &any, "db.system.name", s->system, 0), an_trace_put_value(b, &any, "db.query.text", s->what, 0);
  if (s->kind == 's' || s->kind == 'c') {
    snprintf(method, sizeof method, "%.*s", (int)strcspn(s->name, " "), s->name);
    an_trace_put_value(b, &any, "http.request.method", method, 0);
    an_trace_put_value(b, &any, s->kind == 's' ? "http.route" : "server.address", s->what, 0);
    if (s->status) an_trace_put_value(b, &any, "http.response.status_code", NULL, (unsigned long long)s->status);
  }
  if (s->problem) an_trace_put_value(b, &any, "asaan.problem", NULL, s->problem); // the number in the log
  an_trace_put(b, s->bad ? "],\"status\":{\"code\":2}}" : "],\"status\":{}}");
}

// 1: it is there, or can never be. 0: try again later
static bool an_trace_send(int count) {
  an_bytes b = {0};
  bool any = false;
  an_trace_put(&b, "{\"resourceSpans\":[{\"resource\":{\"attributes\":[");
  an_trace_put_value(&b, &any, "service.name", an_traces.service, 0);
  an_trace_put(&b, "]},\"scopeSpans\":[{\"scope\":{\"name\":\"asaan\"},\"spans\":[");
  for (int i = 0; i < count; i++) {
    if (i) an_trace_put(&b, ",");
    an_trace_put_span(&b, &an_traces.all[(an_traces.first + i) % AN_TRACE_MOST]);
  }
  an_trace_put(&b, "]}]}]}");
  if (b.failed) return an_grow_free(&b), false;
  an_fetch_options o = {.method = "POST", .headers = &an_traces.headers, .body = {b.data, b.len}, .time_ms = an_traces.ending ? 2500 : 10000, .redirects = -1};
  an_fetch_answer answer = {0};
  an_fetch_error e = {0};
  bool ok = an_fetch((an_view){an_traces.address.data, an_traces.address.len}, &o, &answer, &e);
  int status = ok ? answer.status : 0;
  an_fetch_answer_free(&answer);
  an_grow_free(&b);
  bool good = status >= 200 && status < 300;
  if (good && an_traces.silent) an_traces.silent = false, fprintf(stderr, "Traces are sent again. %lld were left out\n", an_traces.lost), an_traces.lost = 0;
  if (!good && !an_traces.silent) {
    an_traces.silent = true; // only once
    if (status) fprintf(stderr, "Traces could not be sent: the service answers with status %d%s\n", status, status == 401 || status == 403 ? ". Look at OTEL_EXPORTER_OTLP_HEADERS in .env" : status == 404 ? ". Look at OTEL_EXPORTER_OTLP_ENDPOINT in .env" : "");
    else fprintf(stderr, "Traces could not be sent: %s\n", e.message);
  }
  if (!good && status && status != 429 && status < 500) return an_traces.lost += count, true; // it does not want them
  return good;
}

static bool an_trace_work(void *unused) {
  (void)unused;
  for (int64_t wait = AN_TRACE_WAIT;;) {
    if (!an_traces.ending) {
      an_traces.sleeper = an_task_now;
      an_park(an_net_ms() + wait, true);
      an_traces.sleeper = NULL;
    }
    bool ok = true;
    while (ok && an_traces.count) {
      int count = an_traces.count < AN_TRACE_TOGETHER ? an_traces.count : AN_TRACE_TOGETHER;
      ok = an_trace_send(count);
      if (ok) an_traces.first = (an_traces.first + count) % AN_TRACE_MOST, an_traces.count -= count;
    }
    if (an_traces.ending) return true;
    wait = ok ? AN_TRACE_WAIT : wait < 60000 ? wait * 2 : wait;
  }
}

static void an_trace_worked(an_root *root, void *unused) {
  (void)unused;
  an_traces.running = false;
  if (root->stopped && !an_traces.ending) fprintf(stderr, "Error in app.traces: %s\n", root->message);
}

static void an_trace_free(void) {
  free(an_traces.all);
  an_grow_free(&an_traces.address);
  an_http_pairs_free(&an_traces.headers);
  memset(&an_traces, 0, sizeof an_traces);
  memset(&an_trace, 0, sizeof an_trace);
}

// The website ends: a few seconds for the last ones
static void an_trace_last(void) {
  an_traces.ending = true;
  if (an_traces.sleeper) an_wake(an_traces.sleeper);
  for (int64_t end = an_net_ms() + 3000; an_traces.running && an_net_ms() < end;) an_loop_step(50);
}

// ---------- The settings ----------

static void an_trace_headers(an_view v) { // name=value,name=value with %20
  static const char *const help = "The setting OTEL_EXPORTER_OTLP_HEADERS is not correct. Write it like: Authorization=Bearer%20abc,other=value";
  an_view one;
  while (v.len) {
    an_view_next(&v, ',', &one);
    while (one.len && *one.data == ' ') one.data++, one.len--;
    while (one.len && one.data[one.len - 1] == ' ') one.len--;
    if (!one.len) continue;
    const char *is = memchr(one.data, '=', (size_t)one.len);
    if (!is) an_stop(0, help);
    an_view name = {one.data, is - one.data}, value = {is + 1, one.data + one.len - is - 1};
    an_str *text = an_new_text(value.len);
    int64_t n = 0;
    for (int64_t i = 0; i < value.len; i++) {
      int hex;
      if (value.data[i] == '%' && i + 2 < value.len && isxdigit((unsigned char)value.data[i + 1]) && isxdigit((unsigned char)value.data[i + 2]) && sscanf(value.data + i + 1, "%2x", (unsigned *)&hex) == 1) text->data[n++] = (char)hex, i += 2;
      else text->data[n++] = value.data[i];
    }
    an_str *whole = an_view_text((an_view){text->data, n});
    an_release(text);
    if (!whole || !an_http_is_name(name) || !an_http_is_value(an_str_view(whole))) an_stop(0, help);
    if (!an_http_pairs_add(&an_traces.headers, an_view_text(name), whole)) an_stop(0, "The computer is out of memory");
  }
}

static void an_trace_start(void) { // when the website starts, after its settings are known
  bool own = true;
  an_str *to = an_web_setting("OTEL_EXPORTER_OTLP_TRACES_ENDPOINT");
  if (!to || !to->len) {
    if (to) an_release(to);
    own = false, to = an_web_setting("OTEL_EXPORTER_OTLP_ENDPOINT");
  }
  if (!to || !to->len) { if (to) an_release(to); return; }
  int64_t len = to->len;
  while (!own && len && to->data[len - 1] == '/') len--;
  an_grow_add(&an_traces.address, to->data, len);
  if (!own) an_trace_put(&an_traces.address, "/v1/traces");
  an_release(to);
  an_url u;
  bool ok = an_url_read((an_view){an_traces.address.data, an_traces.address.len}, &u);
  an_grow_free(&u.path);
  if (!ok) an_stop(0, "The setting OTEL_EXPORTER_OTLP_ENDPOINT is not correct. Write it like: https://otlp.example.com");
  an_str *headers = an_web_setting("OTEL_EXPORTER_OTLP_HEADERS"), *share = an_web_setting("OTEL_TRACES_SAMPLER_ARG"), *name = an_web_setting("OTEL_SERVICE_NAME");
  if (headers) an_trace_headers(an_str_view(headers)), an_wipe(headers->data, (size_t)headers->len), an_release(headers);
  if (!an_http_pairs_add(&an_traces.headers, an_from_c("Content-Type"), an_from_c("application/json"))) an_stop(0, "The computer is out of memory");
  an_traces.share = 1;
  if (share && share->len) {
    char text[40], *end;
    an_trace_text(text, sizeof text, share->data, share->len);
    an_traces.share = strtod(text, &end);
    if (*end || !(an_traces.share >= 0 && an_traces.share <= 1)) an_stop(0, "The setting OTEL_TRACES_SAMPLER_ARG is not correct. Write a number from 0 to 1. 0.1 is one of ten requests");
  }
  if (share) an_release(share);
  if (!name) name = an_web_setting("APP_NAME");
  if (name && name->len) an_trace_text(an_traces.service, sizeof an_traces.service, name->data, name->len);
  else snprintf(an_traces.service, sizeof an_traces.service, "asaan");
  if (name) an_release(name);
  an_traces.all = malloc(AN_TRACE_MOST * sizeof *an_traces.all);
  if (!an_traces.all) an_stop(0, "The computer is out of memory");
  an_trace.open = an_trace_open, an_trace.begin = an_trace_begin, an_trace.close = an_trace_close;
  an_trace.asked = an_trace_asked, an_trace.queried = an_trace_queried, an_trace.added = an_trace_added, an_trace.last = an_trace_last, an_trace.end = an_trace_free;
  an_traces.running = true;
  if (!an_root_start(&(an_limits){.memory = 64 << 20}, an_trace_work, NULL, an_trace_worked)) an_stop(0, "The computer is out of memory");
}
