// Tests for the server in runtime/http.h: slow handlers, mistakes, streams, files and uploads. The
// visitors are tasks in the same program, and use real sockets on 127.0.0.1.
// server_test folder             all tests; the folder is used for files
// server_test fuzz seconds seed  changed forms with files
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../json/memory.h"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#include "../../runtime/http.h"
#ifndef _WIN32
#include "../port/names.h"
#endif
#pragma GCC diagnostic ignored "-Winfinite-recursion" // on purpose

#define V(text) ((an_view){text, sizeof text - 1})
#define H "Host: a\r\n"
#define LAST "Connection: close\r\n\r\n"
#ifdef _WIN32
#define SITE "build\\server_test_site"
#else
#define SITE "build/server_test_site"
#endif

static bool same(an_view v, const char *want) { return v.len == (int64_t)strlen(want) && !memcmp(v.data, want, (size_t)v.len); }
static bool text_is(const an_str *s, const char *want) { return s && same(an_str_view(s), want); }

// ---------- Uploads, without a server ----------

static const char *parts_of(const char *body, int64_t len, const an_http_upload_limits *l, an_http_parts *out) {
  memcpy(edge_end() - len, body, (size_t)len); // reading too far crashes
  *out = (an_http_parts){0};
  const char *problem = an_http_parts_read((an_view){edge_end() - len, len}, V("XyZ"), l ? l : &an_http_upload_normal, out);
  if (problem) an_http_parts_free(out);
  return problem;
}
#define PARTS(body, l) parts_of(body, sizeof body - 1, l, &p)
#define D "Content-Disposition: form-data; "
#define REFUSED(body) do { checks++; if (!PARTS(body, NULL)) failures++, printf("FAIL line %d: accepted\n", __LINE__), an_http_parts_free(&p); } while (0)
#define PART(head, data) "--XyZ\r\n" head "\r\n\r\n" data "\r\n"
#define END "--XyZ--\r\n"

static void name_is(int line, const char *given, const char *want) {
  an_str *s = an_http_safe_filename(an_view_of(given));
  checks++;
  if (!text_is(s, want)) failures++, printf("FAIL line %d: %s gives %.*s\n", line, given, (int)s->len, s->data);
  an_release(s);
}

static void test_parts(void) {
  an_http_parts p;
  CHECK(!PARTS(PART(D "name=\"a\"", "one") PART(D "name=\"f\"; filename=\"C:\\fakepath\\x.png\"\r\nContent-Type: image/png", "\x89PNG\r\n--Xy\0\r\n") PART(D "name=\"\"", "") END, NULL));
  CHECK(p.count == 3 && text_is(p.items[0].name, "a") && same(p.items[0].data, "one") && !p.items[0].filename && same(p.items[0].type, "text/plain"));
  CHECK(text_is(p.items[1].filename, "x.png") && same(p.items[1].type, "image/png") && p.items[1].data.len == 13 && !memcmp(p.items[1].data.data, "\x89PNG\r\n--Xy\0\r\n", 13));
  CHECK(!p.items[2].name->len && !p.items[2].data.len && an_http_parts_get(&p, "f") == &p.items[1] && !an_http_parts_get(&p, "g"));
  an_http_parts_free(&p);
  CHECK(!PARTS(END, NULL) && !p.count);
  CHECK(!PARTS("--XyZ--", NULL) && !p.count);
  CHECK(!PARTS(PART("content-disposition:form-data;NAME=a ; filename=\"\"", "") END, NULL) && text_is(p.items[0].name, "a") && p.items[0].filename && !p.items[0].filename->len);
  an_http_parts_free(&p);
  CHECK(!PARTS(PART(D "name=\"a%22%0D%0A%41\"; filename=\"\xC3\xA9%22.txt\"", "") END, NULL) && text_is(p.items[0].name, "a\"\r\n%41") && text_is(p.items[0].filename, "\xC3\xA9_.txt"));
  an_http_parts_free(&p);

  REFUSED("");
  REFUSED("--XyZ");
  REFUSED("--XyZ\r\n");
  REFUSED("x\r\n" PART(D "name=a", "1") END);
  REFUSED(PART(D "name=a", "1"));
  REFUSED(PART(D "name=a", "1") "--XyZ");
  REFUSED(PART(D "name=a", "1") "--XyZ-");
  REFUSED(PART(D "name=a", "1") END "more");
  REFUSED(PART(D "name=a", "1") "--XyZ1\r\n" D "name=b\r\n\r\n2\r\n" END);
  REFUSED("--XyZ\r\n" D "name=a\r\n\r\n1--XyZ--\r\n");
  REFUSED("--XyZ\n" D "name=a\n\n1\n--XyZ--\n");
  REFUSED(PART("Content-Type: text/plain", "1") END);
  REFUSED(PART(D "filename=x", "1") END);
  REFUSED(PART("Content-Disposition: attachment; name=a", "1") END);
  REFUSED(PART(D "name=\"a", "1") END);
  REFUSED(PART(D "name=\"a\"b\"", "1") END);
  REFUSED(PART(D "name=a; name=b", "1") END);
  REFUSED(PART(D "name=a; filename=b; filename=c", "1") END);
  REFUSED(PART(D "name=a; filename*=UTF-8''x", "1") END);
  REFUSED(PART(D "name=a\r\n" D "name=b", "1") END);
  REFUSED(PART(D "name=\"\xFF\"", "1") END);
  REFUSED(PART(D "name=a\r\n folded", "1") END);
  REFUSED(PART(D "name=a\r\nX : 1", "1") END);
  REFUSED(PART(D "name=a\r\nX: \x01", "1") END);
  REFUSED(PART(D "name=a\r\nContent-Transfer-Encoding: base64", "1") END);
  REFUSED(PART(D "name=a\r\nA:1\r\nA:2\r\nA:3\r\nA:4\r\nA:5\r\nA:6\r\nA:7\r\nA:8\r\nA:9\r\nA:10", "1") END);

  an_http_upload_limits l = {2, 1, 3};
  CHECK(!PARTS(PART(D "name=a; filename=x", "123") PART(D "name=b", "12345") END, &l));
  an_http_parts_free(&p);
  CHECK(PARTS(PART(D "name=a; filename=x", "1234") END, &l) != NULL);
  CHECK(PARTS(PART(D "name=a; filename=x", "1") PART(D "name=a; filename=x", "1") END, &l) != NULL);
  CHECK(PARTS(PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") END, &l) != NULL);
  static char big[6000];
  int len = sprintf(big, "--XyZ\r\n" D "name=a\r\nX: ");
  memset(big + len, 'x', 5000), len += 5000;
  len += sprintf(big + len, "\r\n\r\n1\r\n" END);
  CHECK(parts_of(big, len, NULL, &p) != NULL);

#define NAME(given, want) name_is(__LINE__, given, want)
  NAME("../../etc/passwd", "passwd");
  NAME("..\\..\\x.exe", "x.exe");
  NAME("C:\\a\\b.txt", "b.txt");
  NAME("a.txt:hidden", "a.txt_hidden");
  NAME("..", "file");
  NAME("a/", "file");
  NAME(".htaccess", "htaccess");
  NAME("a.txt. . ", "a.txt");
  NAME("CON", "_CON");
  NAME("nul.tar.gz", "_nul.tar.gz");
  NAME("com1.txt", "_com1.txt");
  NAME("COM\xC2\xB9", "_COM\xC2\xB9");
  NAME("console.txt", "console.txt");
  NAME("company.txt", "company.txt");
  NAME("a<b>|c?.txt\n", "a_b__c_.txt_");
  CHECK(live_blocks == 0 && an_live_texts == 0);

  bool ok = false;
  for (long n = 0; !ok && n < 100; n++) { // every request for memory fails once
    fail_in = n;
    const char *problem = PARTS(PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") PART(D "name=a", "1") END, NULL);
    ok = fail_in >= 0;
    fail_in = -1;
    CHECK(ok ? !problem : !strcmp(problem, "The server is busy"));
    if (!problem) an_http_parts_free(&p);
    CHECK(live_blocks == 0 && an_live_texts == 0);
  }
  CHECK(ok);
}

static int fuzz(int seconds, uint64_t seed) {
  static const char *const pieces[] = {"\r\n", "\r", "\n", "\r\n\r\n", "--XyZ", "\r\n--XyZ", "\r\n--XyZ--", "--", "\"", ";", "=", ":", "%22", "%0D", "%", "filename=\"a\"", "name=\"b\"", D, "Content-Type: a/b\r\n", "/", "\\", "..", "\xFF", "\xC3\xA9", " "};
  static const char from[] = PART(D "name=\"a\"", "one") PART(D "name=\"f\"; filename=\"dir/x.png\"\r\nContent-Type: image/png", "data\r\n--Xy") END;
  random_state = seed;
  long tries = 0, fine = 0;
  for (time_t end = time(NULL) + seconds; time(NULL) < end;) {
    for (int k = 0; k < 500; k++, tries++) {
      static char text[4096];
      int len = sizeof from - 1;
      memcpy(text, from, sizeof from);
      len = change(text, len, sizeof text, pieces, sizeof pieces / sizeof *pieces);
      an_http_parts p;
      if (!parts_of(text, len, NULL, &p)) {
        fine++;
        bool wrong = p.count > 100;
        for (int i = 0; i < p.count; i++) {
          const an_http_part *a = &p.items[i];
          wrong = wrong || a->data.data < edge_end() - len || a->data.data + a->data.len > edge_end() || an_http_find(a->data, V("\r\n--XyZ"));
          for (int64_t c = 0; a->filename && c < a->filename->len; c++) wrong = wrong || a->filename->data[c] == '/' || a->filename->data[c] == '\\' || a->filename->data[c] == ':';
        }
        an_http_parts_free(&p);
        if (wrong) return printf("FAIL fuzz: seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
      }
      if (live_blocks || an_live_texts) return printf("FAIL fuzz: memory left. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
      // Random content must come back exactly.
      char data[60], whole[300];
      int size = (int)pick(sizeof data);
      for (int i = 0; i < size; i++) data[i] = "\r\n-XyZ\0a"[pick(8)];
      if (an_http_find((an_view){data, size}, V("\r\n--XyZ"))) continue;
      len = sprintf(whole, "--XyZ\r\n" D "name=r\r\n\r\n");
      memcpy(whole + len, data, (size_t)size), len += size;
      len += sprintf(whole + len, "\r\n" END);
      bool back = !parts_of(whole, len, NULL, &p) && p.count == 1 && p.items[0].data.len == size && !memcmp(p.items[0].data.data, data, (size_t)size);
      an_http_parts_free(&p);
      if (!back) return printf("FAIL fuzz: content changed. Seed %llu\n", (unsigned long long)seed), 1;
    }
  }
  printf("forms fuzz: %ld forms, %ld were valid, no crash\n", tries, fine);
  return 0;
}

// ---------- The handler ----------

static int64_t zero;
static int undone, slow_now, slow_most, gone_seen, writes;
static void undo(void *data) { (void)data; an_sleep(5), undone++; }

static int64_t __attribute__((noinline)) forever(int64_t n) {
  an_enter(17);
  volatile char use[200];
  use[n & 127] = 1;
  return forever(n + 1) + use[5];
}
static void slow_work(void *data) { Sleep(*(DWORD *)data); }

static void handle(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_str *kept = an_keep(r->path); // a mistake never gives this back
  an_view path = an_str_view(r->path);
  if (an_view_is(path, "/hello")) an_http_write(out, V("hello"));
  else if (an_view_is(path, "/slow")) {
    if (++slow_now > slow_most) slow_most = slow_now;
    an_sleep(500);
    slow_now--;
    an_http_write(out, V("slow"));
  } else if (an_view_is(path, "/worker")) {
    DWORD ms = 20;
    an_off_thread(slow_work, &ms);
    an_http_write(out, V("worker"));
  } else if (an_view_is(path, "/divide")) {
    an_on_end(undo, NULL);
    an_http_write(out, V("never sent"));
    an_div(1, zero, 42);
  } else if (an_view_is(path, "/deep")) forever(0);
  else if (an_view_is(path, "/eat")) {
    for (an_str *s = an_from_c("0123456789");;) s = an_join(2, (an_str *[]){s, s});
  } else if (an_view_is(path, "/eat-body")) while (an_http_write(out, V("0123456789"))) {}
  else if (an_view_is(path, "/spin")) for (;;) an_tick(9);
  else if (an_view_is(path, "/late")) an_on_end(undo, NULL), an_sleep(60000);
  else if (an_view_is(path, "/forever")) an_time_limit(0), an_on_end(undo, NULL), an_sleep(60000);
  else if (an_view_is(path, "/stream") || an_view_is(path, "/stream-mistake")) {
    an_http_set_header(out, V("X-A"), V("b"));
    if (!an_http_stream(out, -1)) return an_release(kept); // no memory, or the visitor has left
    CHECK(!an_http_stream(out, -1));
    for (int i = 0; i < 3; i++) {
      an_http_stream_write(out, V("piece "));
      an_http_stream_write(out, V(""));
      an_sleep(20);
      if (path.len > 7 && i == 1) an_div(1, zero, 43);
    }
  } else if (an_view_is(path, "/stream-long")) {
    int64_t promised = r->query->count ? 30 : 12;
    CHECK(an_http_stream(out, promised));
    an_http_stream_write(out, V("piece "));
    an_http_stream_write(out, V("piece "));
  } else if (an_view_is(path, "/stream-endless")) {
    char block[10000];
    memset(block, 'e', sizeof block);
    an_time_limit(0);
    an_on_end(undo, NULL);
    an_http_stream(out, -1);
    while (an_http_stream_write(out, (an_view){block, sizeof block})) writes++;
    gone_seen++;
  } else if (an_view_is(path, "/stream-drops")) { // very many small pieces: the network takes them for seconds
    an_time_limit(0);
    an_on_end(undo, NULL);
    an_http_stream(out, -1);
    while (an_http_stream_write(out, V("drop"))) {}
  } else if (an_view_is(path, "/upload")) {
    an_http_parts p;
    const char *problem = an_http_multipart(r, NULL, &p);
    if (problem) an_http_send(out, 400, "text/plain", an_view_of(problem));
    else {
      const an_http_part *f = an_http_parts_get(&p, "f");
      if (f) an_http_write(out, an_str_view(f->filename)), an_http_write(out, V("=")), an_http_write(out, f->data);
      an_http_parts_free(&p);
    }
  } else if (!an_http_file(r, out, SITE, (an_view){path.data + 1, path.len - 1})) an_http_send(out, 404, "text/plain", V("no such file"));
  an_release(kept);
}

// ---------- The visitors ----------

static int port;
static char log_text[2000];
static int log_lines;
static void keep_log(const char *line) { log_lines++, snprintf(log_text, sizeof log_text, "%s", line); }

typedef struct { const char *request; const char *want; int64_t len; int status, ms; an_bytes answer; an_view body; bool broken; } visit;

static an_net visitor(void) {
  an_net s = an_net_new(AF_INET, SOCK_STREAM);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((u_short)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  connect(s, (struct sockaddr *)&at, sizeof at);
  if (!(an_wait_net(s, POLLOUT, an_net_ms() + 8000) & POLLOUT)) printf("could not connect\n");
  return s;
}

static bool say(an_net s, const char *text, int64_t len) {
  while (len) {
    int n = an_net_write(s, text, len);
    if (n == AN_NET_LATER) { an_wait_net(s, POLLOUT, an_net_ms() + 8000); continue; }
    if (n < 0) return false;
    text += n, len -= n;
  }
  return true;
}

// Asks once, and reads until the server closes the connection.
static bool go(void *data) {
  visit *v = data;
  int64_t start = an_net_ms();
  an_net s = visitor();
  say(s, v->request, v->len ? v->len : (int64_t)strlen(v->request));
  char *block = malloc(65536);
  for (;;) {
    int n = an_net_read(s, block, 65536);
    if (n == AN_NET_LATER) { if (!an_wait_net(s, POLLIN, an_net_ms() + 10000)) break; continue; }
    if (n < 0) v->broken = true;
    if (n <= 0) break;
    an_grow_add(&v->answer, block, n);
  }
  free(block);
  an_net_close(s);
  an_view all = {v->answer.data, v->answer.len};
  const char *end = all.len ? an_http_find(all, V("\r\n\r\n")) : NULL;
  v->status = all.len > 12 ? atoi(all.data + 9) : 0;
  v->body = end ? (an_view){end + 4, all.len - (end + 4 - all.data)} : (an_view){"", 0};
  v->ms = (int)(an_net_ms() - start);
  return true;
}
static visit get(const char *request) { visit v = {.request = request}; go(&v); return v; }
static bool has(const visit *v, const char *text) { return v->answer.len && an_http_find((an_view){v->answer.data, v->answer.len}, an_view_of(text)); }
#define GET(path) "GET " path " HTTP/1.1\r\n" H LAST
#define ASK(request, code, text) do { visit v_ = get(request); checks++; if (v_.status != (code) || !same(v_.body, text)) failures++, printf("FAIL line %d: %.*s\n", __LINE__, (int)(v_.answer.len < 600 ? v_.answer.len : 600), v_.answer.data); an_grow_free(&v_.answer); } while (0)

// Many visitors at once. Gives the longest time of one.
static int crowd(int count, const char *const *requests, int kinds, const int *status, int *wrong) {
  visit *v = calloc((size_t)count, sizeof *v);
  an_job *jobs = calloc((size_t)count, sizeof *jobs);
  int most = 0;
  *wrong = 0;
  for (int i = 0; i < count; i++) v[i].request = requests[i % kinds], jobs[i] = (an_job){go, &v[i], 0};
  an_all(count, jobs);
  for (int i = 0; i < count; i++) {
    if (v[i].status != status[i % kinds]) ++*wrong;
    if (v[i].ms > most) most = v[i].ms;
    an_grow_free(&v[i].answer);
  }
  free(v), free(jobs);
  return most;
}

static bool slow_crowd(void *data) {
  static const char *const r[] = {GET("/slow")};
  static const int s[] = {200};
  int wrong;
  *(int *)data = crowd(400, r, 1, s, &wrong);
  CHECK(!wrong);
  return true;
}
static bool quick_crowd(void *data) {
  static const char *const r[] = {GET("/hello"), GET("/hello"), GET("/worker")};
  static const int s[] = {200, 200, 200};
  int wrong, *quick = data;
  an_sleep(100);
  int64_t start = an_net_ms();
  for (int i = 0; i < 6; i++) crowd(50, r, 3, s, &wrong), CHECK(!wrong);
  *quick = (int)(an_net_ms() - start);
  return true;
}

static void test_many(void) {
  int slow = 0, quick = 0;
  an_job jobs[2] = {{slow_crowd, &slow, 0}, {quick_crowd, &quick, 0}};
  an_all(2, jobs);
  printf("400 slow visitors (500 ms each) took %d ms, %d at once; 300 quick ones next to them: %d ms\n", slow, slow_most, quick);
#ifdef __APPLE__ // it lets only 128 new visitors wait at once, and the others try again a second later
  CHECK(slow < 6000 && slow_most > 100 && quick < 6000);
#else
  CHECK(slow < 2000 && slow_most > 300 && quick < 1500);
#endif
}

static void test_mistakes(void) {
  visit v = get("GET /divide?token=secret HTTP/1.1\r\n" H "Accept: text/html, */*\r\n" LAST);
  CHECK(v.status == 500 && undone == 1 && has(&v, "Content-Type: text/html") && has(&v, "<h1>Something went wrong</h1>") && !has(&v, "zero") && !has(&v, "never sent") && !has(&v, "server_test"));
  const char *id = an_http_find(v.body, V("Error id: "));
  CHECK(id && strstr(log_text, "Cannot divide by zero in server_test.c, line 42 (GET /divide)") && !strstr(log_text, "secret"));
  char number[17] = "";
  if (id) memcpy(number, id + 10, 16);
  CHECK(strlen(number) == 16 && strstr(log_text, number));
  an_grow_free(&v.answer);
  v = get(GET("/divide"));
  CHECK(v.status == 500 && v.body.len == 48 && has(&v, "Content-Type: text/plain") && !(id && has(&v, number)));
  an_grow_free(&v.answer);
  static const struct { const char *request, *log; int status; } all[] = {
      {GET("/deep"), "A function called itself too many times in server_test.c, line 17", 500}, {GET("/eat"), "This used too much memory", 500}, {GET("/eat-body"), "The answer is not correct, or too big", 500},
      {GET("/spin"), "This ran too long without a pause in server_test.c, line 9", 500}, {GET("/late"), "This took too long", 503}};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
    v = get(all[i].request);
    CHECK(v.status == all[i].status && has(&v, "Something went wrong"));
    if (!strstr(log_text, all[i].log)) failures++, printf("FAIL: log says %s, not %s\n", log_text, all[i].log);
    an_grow_free(&v.answer);
  }
  // A mistake does not end the connection.
  v = get("GET /divide HTTP/1.1\r\n" H "\r\nGET /hello HTTP/1.1\r\n" H LAST);
  CHECK(v.status == 500 && has(&v, "Connection: keep-alive") && has(&v, "HTTP/1.1 200 OK") && has(&v, "hello"));
  an_grow_free(&v.answer);

  static const char *const r[] = {GET("/hello"), GET("/divide"), GET("/slow"), GET("/deep"), GET("/worker"), GET("/hello"), GET("/eat"), GET("/hello")};
  static const int s[] = {200, 500, 200, 500, 200, 200, 500, 200};
  int wrong, before = log_lines;
  undone = 0;
  int64_t start = an_net_ms();
  for (int i = 0; i < 4; i++) crowd(400, r, 8, s, &wrong), CHECK(!wrong);
  CHECK(undone == 200 && log_lines - before == 600);
  printf("1600 visitors, 600 of them hit a mistake: %d ms\n", (int)(an_net_ms() - start));
}

static void leave_hard(an_net s) {
  struct linger hard = {1, 0};
  setsockopt(s, SOL_SOCKET, SO_LINGER, (const char *)&hard, sizeof hard);
  an_net_close(s);
}

static int busy_ms(void) { // of the processor
  FILETIME a, b, kernel, user;
  GetProcessTimes(GetCurrentProcess(), &a, &b, &kernel, &user);
  return (int)(((uint64_t)kernel.dwLowDateTime + user.dwLowDateTime) / 10000);
}

static void test_leaving(void) {
  undone = 0;
  an_net s = visitor();
  say(s, GET("/forever"), sizeof GET("/forever") - 1);
  an_sleep(100);
  leave_hard(s);
  for (int i = 0; i < 100 && !undone; i++) an_sleep(20);
  CHECK(undone == 1); // the handler was cancelled
  // Someone who only stops sending still gets the answer. Waiting for that must not use the processor.
  int busy = busy_ms();
  s = visitor();
  say(s, GET("/slow"), sizeof GET("/slow") - 1);
  an_net_end(s);
  char b[2000];
  int got = 0;
  for (int n; got < 1900 && ((n = an_net_read(s, b + got, 1900 - got)) > 0 || n == AN_NET_LATER);) n > 0 ? (void)(got += n) : (void)an_wait_net(s, POLLIN, 0);
  b[got] = 0;
  CHECK(strstr(b, "\r\n\r\nslow") && busy_ms() - busy < 100);
  an_net_close(s);
}

static void test_streams(void) {
  visit v = get(GET("/stream"));
  CHECK(v.status == 200 && has(&v, "Transfer-Encoding: chunked") && !has(&v, "Content-Length") && has(&v, "X-A: b") && same(v.body, "6\r\npiece \r\n6\r\npiece \r\n6\r\npiece \r\n0\r\n\r\n"));
  an_grow_free(&v.answer);
  v = get("GET /stream HTTP/1.0\r\n\r\n");
  CHECK(v.status == 200 && !has(&v, "chunked") && has(&v, "Connection: close") && same(v.body, "piece piece piece "));
  an_grow_free(&v.answer);
  v = get("HEAD /stream HTTP/1.1\r\n" H LAST);
  CHECK(v.status == 200 && has(&v, "chunked") && !v.body.len);
  an_grow_free(&v.answer);
  v = get("GET /stream HTTP/1.1\r\n" H "\r\nGET /hello HTTP/1.1\r\n" H LAST);
  CHECK(has(&v, "0\r\n\r\nHTTP/1.1 200 OK") && has(&v, "hello"));
  an_grow_free(&v.answer);
  ASK(GET("/stream-long"), 200, "piece piece ");
  v = get(GET("/stream-long?short=1")); // fewer than promised: the connection just ends
  CHECK(v.status == 200 && has(&v, "Content-Length: 30") && same(v.body, "piece piece "));
  an_grow_free(&v.answer);
  int before = log_lines;
  v = get("GET /stream-mistake HTTP/1.1\r\n" H "\r\nGET /hello HTTP/1.1\r\n" H LAST);
  CHECK(v.status == 200 && same(v.body, "6\r\npiece \r\n6\r\npiece \r\n") && log_lines == before + 1 && strstr(log_text, "line 43"));
  an_grow_free(&v.answer);

  // A visitor who reads nothing holds up only the own handler, and then leaves.
  undone = gone_seen = writes = 0;
  an_net s = visitor();
  say(s, GET("/stream-endless"), sizeof GET("/stream-endless") - 1);
  an_sleep(300);
  int w = writes;
  an_sleep(200);
  CHECK(w > 0 && w == writes);
  ASK(GET("/hello"), 200, "hello");
  leave_hard(s);
  for (int i = 0; i < 100 && !undone; i++) an_sleep(20);
  CHECK(undone == 1 && gone_seen == 1);
  // The same, but the visitor stays: the time limit of sending ends it.
  undone = gone_seen = 0;
  s = visitor();
  say(s, GET("/stream-endless"), sizeof GET("/stream-endless") - 1);
  for (int i = 0; i < 300 && !undone; i++) an_sleep(20);
  CHECK(undone == 1 && gone_seen == 1);
  an_net_close(s);

  // Many who ask for much and read nothing. The others must not wait for them.
  an_net greedy[100];
  int count = sizeof greedy / sizeof *greedy, most = 0;
  undone = 0;
  for (int i = 0; i < count; i++) greedy[i] = visitor(), say(greedy[i], GET("/stream-drops"), sizeof GET("/stream-drops") - 1);
  for (int i = 0; i < 10; i++) {
    v = get(GET("/hello"));
    CHECK(v.status == 200);
    if (v.ms > most) most = v.ms;
    an_grow_free(&v.answer);
  }
  printf("next to %d visitors who read nothing: %d ms\n", count, most);
  CHECK(most < 1500 && undone < count);
  for (int i = 0; i < count; i++) leave_hard(greedy[i]);
  for (int i = 0; i < 500 && undone < count; i++) an_sleep(20);
  CHECK(undone == count);
}

// ---------- Files ----------

static void put(const char *path, const char *text, size_t len) {
#ifndef _WIN32
  static char other[300]; // with / between the folders
  snprintf(other, sizeof other, "%s", path);
  for (char *c = other; *c; c++) if (*c == '\\') *c = '/';
  path = other;
#endif
  FILE *f = fopen(path, "wb");
  if (!f || fwrite(text, 1, len, f) != len || fclose(f)) printf("FAIL: could not write %s\n", path), exit(1);
}
#define PUT(path, text) put(SITE "\\" path, text, sizeof text - 1)

static void test_files(void) {
#ifndef _WIN32
#define FOLDER "build/server_test_site"
  CHECK(!system("rm -rf " FOLDER " build/server_test_secret; mkdir -p " FOLDER "/sub " FOLDER "/.git " FOLDER "/.well-known build/server_test_secret"));
#else
  system("rmdir /s /q " SITE " 2>nul & mkdir " SITE "\\sub " SITE "\\.git " SITE "\\.well-known build\\server_test_secret");
#endif
  PUT("index.html", "<p>start</p>");
  PUT("a.css", "a{}");
  PUT("empty.txt", "");
  PUT("sub\\index.html", "sub start");
  PUT(".env", "SECRET=1");
  PUT(".git\\config", "secret");
  PUT(".well-known\\x.txt", "known");
  PUT("a long name.txt", "long");
  PUT("hidden.txt", "hidden");
  PUT("noext", "bytes");
  PUT("a.txt", "text");
  put("build\\server_test_secret\\s.txt", "outside", 7);
  put("build\\server_test_site_x.txt", "outside", 7);
#ifndef _WIN32
  put(SITE "\\\u00e9.txt", "accent", 6);
  CHECK(!system("rm " FOLDER "/hidden.txt; ln -s ../server_test_secret " FOLDER "/link; ln -s a.txt " FOLDER "/link.txt; mkfifo " FOLDER "/pipe.txt"));
#else
  FILE *f = _wfopen(L"" SITE "\\\u00e9.txt", L"wb");
  if (f) fputs("accent", f), fclose(f);
  f = fopen(SITE "\\a.txt:stream", "wb");
  if (f) fputs("stream", f), fclose(f);
  system("attrib +h " SITE "\\hidden.txt & mklink /J " SITE "\\link build\\server_test_secret >nul");
#endif
  int64_t size = 3000001;
  char *big = malloc((size_t)size);
  for (int64_t i = 0; i < size; i++) big[i] = (char)(i * 7 % 251);
  put(SITE "\\big.bin", big, (size_t)size);

#ifndef _WIN32
  FILE *f;
  CHECK((f = fopen(FOLDER "/link/s.txt", "rb")) && !fclose(f)); // so the tricks below are real
#else
  CHECK((f = fopen(SITE "\\link\\s.txt", "rb")) && !fclose(f)); // so the tricks below are real
  CHECK((f = fopen(SITE "\\a.txt:stream", "rb")) && !fclose(f));
#endif
  ASK(GET("/"), 200, "<p>start</p>");
  ASK(GET("/index.html"), 200, "<p>start</p>");
  ASK(GET("/sub/"), 200, "sub start");
  ASK(GET("/empty.txt"), 200, "");
  ASK(GET("/a%20long%20name.txt"), 200, "long");
  ASK(GET("/%C3%A9.txt"), 200, "accent");
  ASK(GET("/.well-known/x.txt"), 200, "known");
  visit v = get(GET("/a.css"));
  CHECK(has(&v, "Content-Type: text/css; charset=utf-8\r\n") && has(&v, "Cache-Control: no-cache\r\n") && !has(&v, "no-store") && has(&v, "nosniff"));
  const char *at = an_http_find((an_view){v.answer.data, v.answer.len}, V("ETag: \""));
  CHECK(at != NULL);
  char tag[60] = "", ask[300];
  if (at) sscanf(at + 6, "%50[^\r]", tag);
  an_grow_free(&v.answer);
  const char *const forms[] = {"%s", "W/%s", "\"x\", %s", "*"};
  for (int i = 0; i < 4; i++) {
    char list[100];
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
#pragma GCC diagnostic ignored "-Wformat-extra-args"
    snprintf(list, sizeof list, forms[i], tag);
#pragma GCC diagnostic pop
    snprintf(ask, sizeof ask, "GET /a.css HTTP/1.1\r\n" H "If-None-Match: %s\r\n" LAST, list);
    v = get(ask);
    CHECK(v.status == 304 && !v.body.len && has(&v, tag) && !has(&v, "Content-Length"));
    an_grow_free(&v.answer);
  }
  ASK("GET /a.css HTTP/1.1\r\n" H "If-None-Match: \"x\"\r\n" LAST, 200, "a{}");
  PUT("a.css", "a{b:c}");
  snprintf(ask, sizeof ask, "GET /a.css HTTP/1.1\r\n" H "If-None-Match: %s\r\n" LAST, tag);
  ASK(ask, 200, "a{b:c}"); // changed
  v = get(GET("/noext"));
  CHECK(has(&v, "Content-Type: application/octet-stream\r\n"));
  an_grow_free(&v.answer);
  v = get(GET("/big.bin"));
  CHECK(v.status == 200 && v.body.len == size && !memcmp(v.body.data, big, (size_t)size) && has(&v, "Content-Length: 3000001\r\n"));
  an_grow_free(&v.answer);
  free(big);
  v = get("HEAD /big.bin HTTP/1.1\r\n" H LAST);
  CHECK(v.status == 200 && !v.body.len && has(&v, "Content-Length: 3000001\r\n"));
  an_grow_free(&v.answer);
  // None of these may give a file. The first group is already refused by the address rules.
#define NO(path) do { visit n_ = get(GET(path)); checks++; if (n_.status != 404 && n_.status != 400) failures++, printf("FAIL line %d: status %d\n", __LINE__, n_.status); an_grow_free(&n_.answer); } while (0)
  NO("/../server_test_site_x.txt");
  NO("/%2e%2e/server_test_site_x.txt");
  NO("/..%5cserver_test_site_x.txt");
  NO("/sub/..%2f..%2fserver_test_secret/s.txt");
  NO("/link/s.txt");
  NO("/link.txt");
  NO("/pipe.txt");
  NO("/.env");
  NO("/.git/config");
  NO("/hidden.txt");
  NO("/sub");
  NO("/a.txt::$DATA");
  NO("/a.txt:stream");
  NO("/a.txt.");
  NO("/a.txt%20");
  NO("/ALONGN~1.TXT");
  NO("/a%20lon~1.txt");
  NO("/con");
  NO("/nul.txt");
  NO("/sub//index.html");
  NO("/C:/Windows/win.ini");
  NO("/%3f%3f/C:/Windows/win.ini");
  NO("/*.txt");
  NO("/a%3F.txt");
  NO("/sub/x/");
  ASK("POST /a.txt HTTP/1.1\r\n" H "Content-Length: 0\r\n" LAST, 404, "no such file");
  static const char *const r[] = {GET("/big.bin"), GET("/a.css"), GET("/sub/"), GET("/nothing")};
  static const int s[] = {200, 200, 200, 404};
  int wrong;
  crowd(200, r, 4, s, &wrong);
  CHECK(!wrong);
#ifndef _WIN32
  CHECK(!system("rm -rf " FOLDER " build/server_test_secret build/server_test_site_x.txt"));
#else
  system("rmdir " SITE "\\link & rmdir /s /q " SITE " build\\server_test_secret & del build\\server_test_site_x.txt");
#endif
}

// Asks without using memory, so that every failure of memory is one of the server.
static int small_ask(const char *request, char *b, int room) {
  an_net s = visitor();
  int got = 0;
  say(s, request, (int64_t)strlen(request));
  for (int n; got < room - 1; got += n) {
    n = an_net_read(s, b + got, room - 1 - got);
    if (n == AN_NET_LATER) { n = 0; if (!an_wait_net(s, POLLIN, an_net_ms() + 4000)) break; continue; }
    if (n <= 0) break;
  }
  b[got] = 0;
  an_net_close(s);
  return got > 12 ? atoi(b + 9) : 0;
}

static void test_no_memory(void) {
  static const struct { const char *request, *want; int status; } all[] = {
      {GET("/hello?a=b&c=d"), "\r\n\r\nhello", 200}, {GET("/divide"), "Something went wrong", 500}, {GET("/stream"), "\r\n0\r\n\r\n", 200}, {GET("/a.txt"), "\r\n\r\ntext", 200},
      {"POST /upload HTTP/1.1\r\n" H "Content-Type: multipart/form-data; boundary=XyZ\r\nContent-Length: 82\r\n" LAST PART(D "name=f; filename=cat.jpg", "meow") END, "cat.jpg=meow", 200}};
  static char b[4000];
#ifndef _WIN32
  CHECK(!system("mkdir -p " FOLDER));
#else
  system("mkdir " SITE);
#endif
  PUT("a.txt", "text");
  for (size_t k = 0; k < sizeof all / sizeof *all; k++) {
    bool ok = false;
    long n = 0;
    for (; !ok && n < 300; n++) {
      fail_in = n;
      int status = small_ask(all[k].request, b, sizeof b);
      ok = fail_in >= 0;
      fail_in = -1;
      bool right = status == all[k].status && strstr(b, all[k].want);
      CHECK(ok ? right : right || !status || status >= 400 || !strstr(b, all[k].want));
    }
    CHECK(ok && n > 5);
  }
#ifndef _WIN32
  CHECK(!system("rm -rf " FOLDER));
#else
  system("rmdir /s /q " SITE);
#endif
  ASK(GET("/hello"), 200, "hello");
}

static void test_upload(void) {
#define FORM PART(D "name=t", "x") PART(D "name=\"f\"; filename=\"../cat.jpg\"\r\nContent-Type: image/jpeg", "\r\nmeow\r\n") END
  char ask[1000];
  snprintf(ask, sizeof ask, "POST /upload HTTP/1.1\r\n" H "Content-Type: multipart/form-data; boundary=XyZ\r\nContent-Length: %d\r\n" LAST FORM, (int)sizeof FORM - 1);
  ASK(ask, 200, "cat.jpg=\r\nmeow\r\n");
  snprintf(ask, sizeof ask, "POST /upload HTTP/1.1\r\n" H "Content-Type: Multipart/Form-Data; charset=utf-8; boundary=\"XyZ\"\r\nContent-Length: %d\r\n" LAST FORM, (int)sizeof FORM - 1);
  ASK(ask, 200, "cat.jpg=\r\nmeow\r\n");
  snprintf(ask, sizeof ask, "POST /upload HTTP/1.1\r\n" H "Content-Type: multipart/form-data; boundary=XyA\r\nContent-Length: %d\r\n" LAST FORM, (int)sizeof FORM - 1);
  ASK(ask, 400, "The form is not complete, or not correct");
  ASK("POST /upload HTTP/1.1\r\n" H "Content-Type: multipart/form-data\r\nContent-Length: 0\r\n" LAST, 400, "The form is not complete, or not correct");
  ASK("POST /upload HTTP/1.1\r\n" H "Content-Type: multipart/form-data; boundary=a; boundary=b\r\nContent-Length: 0\r\n" LAST, 400, "The Content-Type header is not correct");
  ASK("POST /upload HTTP/1.1\r\n" H "Content-Type: text/plain\r\nContent-Length: 0\r\n" LAST, 400, "This is not a form with files");
}

// ---------- Running ----------

static an_http_server *server;
static bool serve(void *data) { (void)data; an_http_run(server); return true; }
#ifndef _WIN32
static unsigned press_ctrl_c(void *data) { (void)data; Sleep(50); return (unsigned)kill(getpid(), SIGINT); }
#else
static unsigned __stdcall press_ctrl_c(void *data) { (void)data; Sleep(50); return (unsigned)an_http_on_console(CTRL_C_EVENT); }
#endif

static bool tests(void *data) {
  (void)data;
  test_many();
  test_mistakes();
  test_leaving();
  test_streams();
  test_files();
  test_upload();
  test_no_memory();
  // Stopping: the slow one still gets the answer, and the endless one is cancelled.
  undone = 0;
  visit slow = {.request = GET("/slow")}, never = {.request = GET("/forever")};
  an_job jobs[2] = {{go, &slow, 0}, {go, &never, 0}};
  an_thread t;
  CHECK(an_http_stop_on_ctrl_c(server) && an_thread_start(&t, press_ctrl_c));
  int64_t start = an_net_ms();
  an_all(2, jobs);
  CHECK(slow.status == 200 && !never.status && undone == 1 && never.ms > 4500 && never.ms < 6500);
  printf("stopping with a handler that never ends: %d ms\n", (int)(an_net_ms() - start));
  an_grow_free(&slow.answer), an_grow_free(&never.answer);
  an_thread_join(t);
  return true;
}

static bool both(void *data) {
  (void)data;
  an_http_limits l = an_http_normal;
  l.work = (an_limits){.memory = 8 << 20, .time_ms = 1500, .run_ms = 300};
  l.send_ms = 1500;
  const char *reason;
  server = an_http_listen(NULL, 0, &l, handle, NULL, &reason);
  if (!server) return printf("FAIL: %s\n", reason), false;
  port = server->port;
  an_job jobs[2] = {{serve, NULL, 0}, {tests, NULL, 0}};
  return an_all(2, jobs) == -1;
}

static void check_end(void) { if (live_blocks || an_live_texts) failures++, printf("FAIL: %ld blocks, %lld texts left\n", live_blocks, (long long)an_live_texts); }

int main(int argc, char **argv) {
  an_start("server_test.c");
  if (argc == 4) return fuzz(atoi(argv[2]), strtoull(argv[3], NULL, 10));
  an_http_log = keep_log;
  test_parts();
  CHECK(an_run_main(both, NULL));
  check_end();
  // Started and stopped without a main task.
  const char *reason;
  an_http_server *s = an_http_listen(NULL, 0, NULL, handle, NULL, &reason), *busy = s ? an_http_listen(NULL, s->port, NULL, handle, NULL, &reason) : NULL;
  CHECK(s && !busy && strstr(reason, "already uses"));
  if (s) an_http_stop(s), an_http_run(s);
  check_end();
  printf("server: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
