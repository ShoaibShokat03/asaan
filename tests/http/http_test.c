// Tests for runtime/http.h.
// http_test                    parser tests, then a real server on a free port of 127.0.0.1
// http_test fuzz seconds seed  changed requests, in random pieces
// http_test serve              the server for the real test; started by the test itself
#include "../json/memory.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#include "../../runtime/http.h"

#define V(text) ((an_view){text, sizeof text - 1})
#define NOTHING_LEFT() CHECK(live_blocks == 0 && an_live_texts == 0)

static bool same(an_view v, const char *want) { return v.len == (int64_t)strlen(want) && !memcmp(v.data, want, (size_t)v.len); }
static bool text_is(const an_str *s, const char *want) { return s && same(an_str_view(s), want); }
static bool cookie_is(const an_http_request *r, const char *name, const char *want) {
  an_str *s = an_http_cookie(r, name);
  bool ok = want ? text_is(s, want) : !s;
  if (s) an_release(s);
  return ok;
}

// ---------- The parser ----------

// Feeds two pieces, each ending at a forbidden page, so that reading too far crashes.
static int64_t feed(an_http_parser *p, const char *data, int64_t len) {
  if (!len) return 0;
  memcpy(edge_end() - len, data, (size_t)len);
  return an_http_feed(p, edge_end() - len, len);
}

// All that matters about a result, as text, to compare different ways of cutting the same request.
static void describe(const an_http_parser *p, int64_t used, an_bytes *out) {
  char b[200];
  an_grow_add(out, b, snprintf(b, sizeof b, "%d %d %s used=%lld", p->state, p->status, p->reason ? p->reason : "", (long long)used));
  if (p->state != AN_HTTP_DONE) return;
  an_http_request r = an_http_request_of(p, "");
  const an_view parts[] = {r.method, r.target, an_str_view(r.path), r.body};
  for (int i = 0; i < 4; i++) an_grow_add(out, "|", 1), an_grow_add(out, parts[i].data, parts[i].len);
  for (int i = 0; i < p->count; i++) {
    an_view name = an_http_header_name(p, i), value = an_http_header_value(p, i);
    an_grow_add(out, "|", 1), an_grow_add(out, name.data, name.len), an_grow_add(out, "=", 1), an_grow_add(out, value.data, value.len);
  }
  for (int i = 0; i < r.query->count; i++) {
    an_view name = an_str_view(r.query->items[i].name), value = an_str_view(r.query->items[i].value);
    an_grow_add(out, "?", 1), an_grow_add(out, name.data, name.len), an_grow_add(out, "=", 1), an_grow_add(out, value.data, value.len);
  }
  an_grow_add(out, p->keep_alive ? "|keep" : "|close", p->keep_alive ? 5 : 6);
}

static bool same_bytes(const an_bytes *a, const an_bytes *b) { return a->len == b->len && !memcmp(a->data, b->data, (size_t)a->len); }

// Reads the request whole, cut at every position, and one byte at a time. All must agree.
// Leaves the result of the last way in `p`.
static void read_all_ways(int line, an_http_parser *p, const char *in, int64_t len, const an_http_limits *limits) {
  an_bytes want = {0}, got = {0};
  for (int64_t cut = 0; cut <= len + 1; cut++) {
    an_http_parser_start(p, limits);
    int64_t used = 0;
    if (cut <= len) {
      used = feed(p, in, cut);
      if (used == cut) used += feed(p, in + cut, len - cut);
    } else while (used < len && feed(p, in + used, 1)) used++;
    describe(p, used, cut ? &got : &want);
    checks++;
    if (cut && !same_bytes(&want, &got)) {
      failures++;
      printf("FAIL line %d: cut at %lld gives %.*s, not %.*s\n", line, (long long)cut, (int)got.len, got.data, (int)want.len, want.data);
    }
    an_grow_free(&got);
    if (cut <= len) an_http_parser_free(p);
  }
  an_grow_free(&want);
}

#define GOOD(in) good(__LINE__, &p, in, sizeof in - 1)
static an_http_request good(int line, an_http_parser *p, const char *in, int64_t len) {
  read_all_ways(line, p, in, len, NULL);
  if (p->state == AN_HTTP_DONE) return an_http_request_of(p, "");
  printf("FAIL line %d: state %d, status %d, %s\n", line, p->state, p->status, p->reason ? p->reason : "");
  exit(1);
}

#define BAD(status, in) bad(__LINE__, status, in, sizeof in - 1, NULL)
static void bad(int line, int status, const char *in, int64_t len, const an_http_limits *limits) {
  an_http_parser p;
  read_all_ways(line, &p, in, len, limits);
  checks++;
  if (p.state != AN_HTTP_BAD || p.status != status) {
    failures++;
    printf("FAIL line %d: state %d, status %d, wanted %d\n", line, p.state, p.status, status);
  }
  an_http_parser_free(&p);
  NOTHING_LEFT();
}

#define H "Host: a\r\n"

static void test_good_requests(void) {
  an_http_parser p;
  an_view v;
  an_http_request r = GOOD("GET /notes/caf%C3%A9%20x?q=a+b%26c&q=2&empty=&flag&%C3%A9=%F0%9F%98%80 HTTP/1.1\r\nHost: Example.com:8080\r\nX-One:  two words \t\r\nX-Empty:\r\n\r\n");
  CHECK(same(r.method, "GET") && text_is(r.path, "/notes/caf\xC3\xA9 x") && p.keep_alive && !r.body.len);
  CHECK(text_is(an_http_pairs_get(r.query, "q"), "a b&c") && r.query->count == 5 && text_is(r.query->items[1].value, "2"));
  CHECK(text_is(an_http_pairs_get(r.query, "empty"), "") && text_is(an_http_pairs_get(r.query, "flag"), ""));
  CHECK(text_is(an_http_pairs_get(r.query, "\xC3\xA9"), "\xF0\x9F\x98\x80") && !an_http_pairs_get(r.query, "none"));
  CHECK(an_http_header(&r, "x-one", &v) && same(v, "two words") && an_http_header(&r, "X-EMPTY", &v) && !v.len && !an_http_header(&r, "x", &v));
  an_http_parser_free(&p);

  r = GOOD("POST /form HTTP/1.1\r\n" H "Content-Type: Application/x-www-form-urlencoded; charset=utf-8\r\nContent-Length: 27\r\n\r\nname=Ali+K&note=1%2B1%3D2%0AGET /next");
  an_http_pairs form;
  CHECK(same(r.body, "name=Ali+K&note=1%2B1%3D2%0"));
  CHECK(!an_http_form(&r, &form)); // Content-Length cuts the last code in half
  an_http_parser_free(&p);
  r = GOOD("POST /form HTTP/1.1\r\n" H "Content-Type: application/x-www-form-urlencoded\r\nContent-Length: 28\r\n\r\nname=Ali+K&note=1%2B1%3D2%0AGET /next");
  CHECK(an_http_form(&r, &form) && form.count == 2 && text_is(an_http_pairs_get(&form, "name"), "Ali K") && text_is(an_http_pairs_get(&form, "note"), "1+1=2\n"));
  an_http_pairs_free(&form);
  an_http_parser_free(&p);
  r = GOOD("POST / HTTP/1.1\r\n" H "Content-Type: text/plain\r\nContent-Length: 3\r\n\r\na=1");
  CHECK(!an_http_form(&r, &form) && same(r.body, "a=1"));
  an_http_parser_free(&p);

  r = GOOD("POST / HTTP/1.1\r\n" H "Transfer-Encoding: Chunked\r\n\r\n4\r\nWiki\r\n005;note=\"x\"\r\npedia\r\nA\r\n\r\n12345678\r\n0\r\nX-Later: 1\r\n\r\nGET");
  CHECK(same(r.body, "Wikipedia\r\n12345678") && !an_http_header(&r, "x-later", &v));
  an_http_parser_free(&p);
  r = GOOD("POST / HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n");
  CHECK(!r.body.len);
  an_http_parser_free(&p);

  r = GOOD("\r\nGET / HTTP/1.0\r\n\r\n");
  CHECK(!p.keep_alive);
  an_http_parser_free(&p);
  r = GOOD("GET / HTTP/1.1\r\n" H "Connection: x, Close\r\n\r\n");
  CHECK(!p.keep_alive);
  an_http_parser_free(&p);
  r = GOOD("OPTIONS * HTTP/1.1\r\nHost: [::1]:80\r\nContent-Length: 0\r\n\r\n");
  CHECK(text_is(r.path, "*"));
  an_http_parser_free(&p);
  r = GOOD("GET /a/..b/.c/...?next=/../x HTTP/1.1\r\n" H "Expect: 100-Continue\r\n\r\n");
  CHECK(text_is(r.path, "/a/..b/.c/...") && p.expects_continue);
  an_http_parser_free(&p);

  r = GOOD("GET / HTTP/1.1\r\n" H "Cookie: a=1; session=x=y ; =bad; none; b=\"q\"; bytes=\xFF; SESSION=big\r\ncookie: a=2; c=\xC3\xA9;d=\r\n\r\n");
  CHECK(cookie_is(&r, "a", "1") && cookie_is(&r, "session", "x=y") && cookie_is(&r, "b", "\"q\"") && cookie_is(&r, "c", "\xC3\xA9") && cookie_is(&r, "d", ""));
  CHECK(cookie_is(&r, "none", NULL) && cookie_is(&r, "", NULL) && cookie_is(&r, "bytes", NULL) && cookie_is(&r, "sess", NULL));
  an_http_parser_free(&p);
  NOTHING_LEFT();
}

static void test_bad_requests(void) {
  // The first line.
  BAD(400, "\r\n\r\n");
  BAD(400, "GET /\r\n");
  BAD(400, "GET  / HTTP/1.1\r\n");
  BAD(400, "GET / HTTP/1.1 \r\n");
  BAD(400, "GET / x HTTP/1.1\r\n");
  BAD(400, " GET / HTTP/1.1\r\n");
  BAD(400, "GET\t/ HTTP/1.1\r\n");
  BAD(400, "G(T / HTTP/1.1\r\n");
  BAD(400, "GET / http/1.1\r\n");
  BAD(400, "GET / HTTP/1.10\r\n");
  BAD(505, "GET / HTTP/2.0\r\n");
  BAD(400, "GET http://a/ HTTP/1.1\r\n");
  BAD(400, "GET * HTTP/1.1\r\n");
  BAD(501, "CONNECT a:443 HTTP/1.1\r\n");
  BAD(400, "GET /\x01 HTTP/1.1\r\n");
  BAD(400, "GET /\xC3\xA9 HTTP/1.1\r\n");
  BAD(400, "GET /#x HTTP/1.1\r\n");
  BAD(400, "GET /\0 HTTP/1.1\r\n");
  // Paths that hide something.
  BAD(400, "GET /%2 HTTP/1.1\r\n");
  BAD(400, "GET /%zz HTTP/1.1\r\n");
  BAD(400, "GET /%00 HTTP/1.1\r\n");
  BAD(400, "GET /%0a HTTP/1.1\r\n");
  BAD(400, "GET /%FF HTTP/1.1\r\n");
  BAD(400, "GET /%C0%AF HTTP/1.1\r\n");
  BAD(400, "GET /a%2Fb HTTP/1.1\r\n");
  BAD(400, "GET /a%5Cb HTTP/1.1\r\n");
  BAD(400, "GET /a\\b HTTP/1.1\r\n");
  BAD(400, "GET /../x HTTP/1.1\r\n");
  BAD(400, "GET /a/%2e%2E HTTP/1.1\r\n");
  BAD(400, "GET /./x HTTP/1.1\r\n");
  BAD(400, "GET //bad.example HTTP/1.1\r\n");
  BAD(400, "GET /?a=%f HTTP/1.1\r\n");
  BAD(400, "GET /?a=%ff HTTP/1.1\r\n");
  // Line breaks.
  BAD(400, "GET / HTTP/1.1\nHost: a\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\nHost: a\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "\n");
  BAD(400, "GET / HTTP/1.1\r\nHost: a\rX: b\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\r\n" H "\r\n");
  BAD(400, "\nGET / HTTP/1.1\r\n");
  // Headers.
  BAD(400, "GET / HTTP/1.1\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H H "\r\n");
  BAD(400, "GET / HTTP/1.1\r\nHost: a/b\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\nHost: a@b\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X : 1\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X\t: 1\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X: 1\r\n folded\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n X: 1\r\n" H "\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H ": 1\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X: a\x01" "b\r\n\r\n");
  BAD(400, "GET / HTTP/1.1\r\n" H "X: a\0b\r\n\r\n");
  BAD(417, "GET / HTTP/1.1\r\n" H "Expect: magic\r\n\r\n");
  // Request smuggling: every doubt about the length of the body.
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n");
  BAD(400, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\nContent-Length: 1\r\n\r\n0\r\n\r\n");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 1\r\nContent-Length: 1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 1\r\ncontent-length: 2\r\n\r\nxx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 1, 1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: +1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: -1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 01\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 0x1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 1 1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length:\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length: 18446744073709551617\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Content-Length : 1\r\n\r\nx");
  BAD(400, "POST / HTTP/1.1\r\n" H "Transfer-Encoding : chunked\r\n\r\n0\r\n\r\n");
  BAD(400, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n");
  BAD(400, "POST / HTTP/1.0\r\n" H "Transfer-Encoding: chunked\r\n\r\n0\r\n\r\n");
  BAD(501, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: gzip, chunked\r\n\r\n0\r\n\r\n");
  BAD(501, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: xchunked\r\n\r\n0\r\n\r\n");
  BAD(501, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: identity\r\n\r\n");
  BAD(501, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: \"chunked\"\r\n\r\n");
#define C "POST / HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\n\r\n"
  BAD(400, C "\r\n");
  BAD(400, C "g\r\n");
  BAD(400, C "-1\r\n");
  BAD(400, C " 1\r\nx\r\n");
  BAD(400, C "1 \r\nx\r\n");
  BAD(400, C "0x1\r\nx\r\n");
  BAD(400, C "1\nx\r\n");
  BAD(400, C "1;a\nx\r\n");
  BAD(400, C "1\r\nxy\r\n");
  BAD(400, C "1\r\nx\n");
  BAD(400, C "1\r\nx0\r\n\r\n");
  BAD(400, C "00000000000000001\r\nx\r\n");
  BAD(413, C "FFFFFFFFFFFFFFFF\r\n");
  BAD(413, C "1\r\nx\r\n100000\r\n");
  BAD(400, C "0\r\nX : 1\r\n\r\n");
  BAD(400, C "0\r\n\n");
}

static void test_limits(void) {
  const an_http_limits l = {.max_line = 30, .max_headers = 3, .max_header_bytes = 60, .max_body = 5};
#define LIMIT(status, in) bad(__LINE__, status, in, sizeof in - 1, &l)
  LIMIT(414, "GET /3456789012345678901 HTTP/1.1\r\n");
  LIMIT(431, "GET / HTTP/1.1\r\nHost: 7890123456789012345678901\r\n");
  LIMIT(431, "GET / HTTP/1.1\r\n" H "A: 1\r\nB: 2\r\nC: 3\r\n");
  LIMIT(431, "GET / HTTP/1.1\r\n" H "A: 456789012345678901234567\r\nB: 456789012345678901234567\r\n");
  LIMIT(413, "POST / HTTP/1.1\r\n" H "Content-Length: 6\r\n\r\n");
  LIMIT(413, C "3\r\nabc\r\n3\r\n");
  LIMIT(431, "POST / HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\n\r\n0\r\nA: 1\r\nB: 45678901234567890\r\n");
  // Exactly at the limit still works.
  an_http_parser p;
  const char fits[] = "POST /67890123456789 HTTP/1.1\r\n" H "Content-Length: 5\r\n\r\nabcde";
  read_all_ways(__LINE__, &p, fits, sizeof fits - 1, &l);
  CHECK(p.state == AN_HTTP_DONE && p.body.len == 5);
  an_http_parser_free(&p);

  static char many[8000] = "GET /?a";
  int len = 7;
  for (int i = 0; i < 1000; i++) len += sprintf(many + len, "&b");
  len += sprintf(many + len, " HTTP/1.1\r\n");
  an_http_parser_start(&p, NULL);
  an_http_feed(&p, many, len);
  CHECK(p.state == AN_HTTP_BAD && p.status == 400); // 1001 names
  an_http_parser_free(&p);
  NOTHING_LEFT();
}

static bool has(const an_bytes *g, const char *part) {
  int64_t len = (int64_t)strlen(part);
  for (int64_t i = 0; i + len <= g->len; i++)
    if (!memcmp(g->data + i, part, (size_t)len)) return true;
  return false;
}

static void test_answers(void) {
  an_http_response r = {.status = 200};
  an_bytes out = {0};
  CHECK(!an_http_set_header(&r, V("X-A"), V("a\r\nSet-Cookie: x=1")));
  CHECK(!an_http_set_header(&r, V("X-A"), V("a\nb")) && !an_http_set_header(&r, V("X-A"), V("a\rb")) && !an_http_set_header(&r, V("X-A"), V("a\0b")));
  CHECK(!an_http_set_header(&r, V("X-A\r\nB"), V("a")) && !an_http_set_header(&r, V("X A"), V("a")) && !an_http_set_header(&r, V(""), V("a")));
  CHECK(!an_http_set_header(&r, V("Content-Length"), V("5")) && !an_http_set_header(&r, V("transfer-encoding"), V("chunked")));
  CHECK(an_http_set_header(&r, V("X-A"), V("first")) && an_http_set_header(&r, V("x-a"), V("two")) && an_http_set_header(&r, V("X-Frame-Options"), V("DENY")));
  CHECK(an_http_set_header(&r, V("Referrer-Policy"), V("")));
  CHECK(an_http_set_cookie(&r, V("session"), V("abc"), NULL));
  CHECK(an_http_set_cookie(&r, V("b"), V("1"), &(an_http_cookie_rules){60, true, true, true}) && an_http_set_cookie(&r, V("old"), V(""), &(an_http_cookie_rules){.max_age = -1}));
  CHECK(!an_http_set_cookie(&r, V("b"), V("1; Domain=x"), NULL) && !an_http_set_cookie(&r, V("b"), V("1\r\n"), NULL) && !an_http_set_cookie(&r, V("b="), V("1"), NULL));
  CHECK(an_http_send(&r, 404, "text/html; charset=utf-8", V("<p>no</p>")));
  CHECK(an_http_answer_bytes(&r, false, true, &out));
  CHECK(has(&out, "HTTP/1.1 404 Not Found\r\n") && has(&out, "\r\nContent-Length: 9\r\n") && has(&out, "\r\n\r\n<p>no</p>") && has(&out, "\r\nConnection: keep-alive\r\n"));
  CHECK(has(&out, "\r\nx-a: two\r\n") && !has(&out, "first") && has(&out, "X-Frame-Options: DENY") && !has(&out, "SAMEORIGIN") && !has(&out, "Referrer-Policy"));
  CHECK(has(&out, "X-Content-Type-Options: nosniff") && has(&out, "Content-Type: text/html; charset=utf-8\r\n") && !has(&out, "text/plain") && has(&out, " GMT\r\n"));
  CHECK(has(&out, "Set-Cookie: session=abc; Path=/; Secure; HttpOnly; SameSite=Lax\r\n"));
  CHECK(has(&out, "Set-Cookie: b=1; Path=/; Max-Age=60; SameSite=Strict\r\n") && has(&out, "Set-Cookie: old=; Path=/; Max-Age=0; Secure"));
  an_grow_free(&out);
  CHECK(an_http_answer_bytes(&r, true, false, &out) && has(&out, "Content-Length: 9\r\n") && !has(&out, "<p>") && has(&out, "Connection: close"));
  an_grow_free(&out);
  r.status = 204;
  CHECK(an_http_answer_bytes(&r, false, false, &out) && !has(&out, "Content-Length") && !has(&out, "<p>"));
  an_grow_free(&out);

  CHECK(!an_http_go_to(&r, V("//bad.example")) && !an_http_go_to(&r, V("/\\bad.example")) && !an_http_go_to(&r, V("https://bad.example")) && !an_http_go_to(&r, V("")) && !an_http_go_to(&r, V("/a\r\nb")));
  CHECK(an_http_go_to(&r, V("/a b/\xC3\xA9?x=%20")) && r.status == 303 && an_http_answer_bytes(&r, false, true, &out) && has(&out, "\r\nLocation: /a%20b/%C3%A9?x=%20\r\n"));
  an_grow_free(&out);
  an_http_response_free(&r);
  NOTHING_LEFT();
}

static const char *const examples[] = {
    "GET /notes/caf%C3%A9?q=a+b&x=%26&y HTTP/1.1\r\nHost: a.example:80\r\nCookie: session=abc; b=2\r\nAccept: */*\r\n\r\nGET /next HTTP/1.1\r\n",
    "POST /form HTTP/1.1\r\nHost: a\r\nContent-Type: application/x-www-form-urlencoded\r\nContent-Length: 19\r\n\r\nname=Ali+K&note=%41GET / HTTP/1.1",
    "POST /x HTTP/1.1\r\nHost: a\r\nTransfer-Encoding: chunked\r\nExpect: 100-continue\r\n\r\n4\r\nWiki\r\n5;a=b\r\npedia\r\n0\r\nX-T: 1\r\n\r\nrest",
    "OPTIONS * HTTP/1.0\r\nConnection: close, x\r\nX-Empty:\r\n\r\n"};

// Every request for memory fails once.
static void test_no_memory(void) {
  for (int k = 0; k < 4; k++) {
    bool ok = false;
    for (long n = 0; !ok && n < 1000; n++) {
      an_http_parser p;
      an_http_parser_start(&p, NULL);
      fail_in = n;
      an_http_feed(&p, examples[k], (int64_t)strlen(examples[k]));
      ok = fail_in >= 0;
      fail_in = -1;
      // A failure while reading names from the address looks the same as a wrong address.
      CHECK(ok ? p.state == AN_HTTP_DONE : p.state == AN_HTTP_BAD && (p.status == 503 || p.status == 400));
      an_http_parser_free(&p);
      NOTHING_LEFT();
    }
    CHECK(ok);
  }
  bool ok = false;
  for (long n = 0; !ok && n < 1000; n++) {
    an_http_response r = {.status = 200};
    an_bytes out = {0};
    fail_in = n;
    bool did = an_http_set_cookie(&r, V("a"), V("b"), NULL) && an_http_send(&r, 200, "text/html", V("hello")) && an_http_answer_bytes(&r, false, true, &out);
    ok = fail_in >= 0;
    fail_in = -1;
    CHECK(did == ok);
    an_grow_free(&out);
    an_http_response_free(&r);
    NOTHING_LEFT();
  }
  CHECK(ok);
}

static int fuzz(int seconds, uint64_t seed) {
  static const char *const pieces[] = {"\r\n", "\n", "\r", "\r\n\r\n", " ", ":", ": ", "%", "%00", "%2F", "%C3", "/../", "?", "&", "=", ";", "0\r\n\r\n", "HTTP/1.1", "GET / ",
                                       "Content-Length: 5\r\n", "Transfer-Encoding: chunked\r\n", "Host: a\r\n", "Expect: 100-continue\r\n", "Cookie: a=b\r\n", "FFFFFFFFFFFFFFFF", "7FFFFFFFFFFFFFFF\r\n", "1\r\nx\r\n"};
  random_state = seed;
  const an_http_limits small = {.max_line = 120, .max_headers = 5, .max_header_bytes = 200, .max_body = 12};
  time_t end = time(NULL) + seconds;
  long tries = 0, fine = 0;
  while (time(NULL) < end) {
    for (int k = 0; k < 500; k++, tries++) {
      static char text[4096];
      const char *from = examples[pick(4)];
      int len = (int)strlen(from);
      memcpy(text, from, (size_t)len);
      len = change(text, len, sizeof text, pieces, sizeof pieces / sizeof *pieces);
      const an_http_limits *limits = pick(4) ? NULL : &small;
      an_bytes seen[2] = {{0}, {0}};
      for (int way = 0; way < 2; way++) {
        an_http_parser p;
        an_http_parser_start(&p, limits);
        int64_t used = 0, last = -1;
        while (used < len && used != last && p.state < AN_HTTP_DONE) {
          int64_t n = way ? (int)pick(20) + 1 : len;
          last = used;
          used += feed(&p, text + used, n < len - used ? n : len - used);
        }
        describe(&p, used, &seen[way]);
        if (p.state == AN_HTTP_DONE) {
          fine += !way;
          an_http_request r = an_http_request_of(&p, "");
          an_http_pairs form;
          if (an_http_form(&r, &form)) an_http_pairs_free(&form);
          an_str *cookie = an_http_cookie(&r, "a");
          if (cookie) an_release(cookie);
        }
        an_http_parser_free(&p);
      }
      if (!same_bytes(&seen[0], &seen[1])) return printf("FAIL fuzz: pieces change the result. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
      an_grow_free(&seen[0]);
      an_grow_free(&seen[1]);
      if (live_blocks || an_live_texts) return printf("FAIL fuzz: memory left. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
    }
  }
  printf("http fuzz: %ld requests, %ld were valid, no crash\n", tries, fine);
  return 0;
}

// ---------- A real server ----------

#define BIG 8000000

static void handle(const an_http_request *r, an_http_response *out, void *data) {
  char b[200];
  if (text_is(r->path, "/hello")) {
    an_str *name = an_http_pairs_get(r->query, "name");
    an_http_write(out, V("Hello "));
    if (name) an_http_write(out, an_str_view(name));
  } else if (text_is(r->path, "/echo")) {
    an_http_send(out, 200, "application/octet-stream", r->body);
  } else if (text_is(r->path, "/big")) {
    char block[1000];
    memset(block, 'b', sizeof block);
    for (int i = 0; i < BIG / 1000; i++) an_http_write(out, (an_view){block, 1000});
  } else if (text_is(r->path, "/who")) {
    snprintf(b, sizeof b, "%s", r->address);
    an_http_send(out, 200, "text/plain", an_view_of(b));
  } else if (text_is(r->path, "/wrong")) {
    out->status = 7;
  } else if (text_is(r->path, "/stop")) {
    an_http_write(out, V("bye"));
    an_http_stop(*(an_http_server **)data);
  } else an_http_send(out, 404, "text/plain", V("Nothing here"));
}

static int serve(void) {
  an_http_limits l = an_http_normal;
  l.header_ms = 1500;
  l.body_ms = 1500;
  l.idle_ms = 2500;
  l.max_connections = 40;
  l.max_memory = 12 << 20; // room for one big answer, not for two
  const char *reason;
  static an_http_server *s;
  s = an_http_listen(NULL, 0, &l, handle, &s, &reason);
  if (!s) return printf("%s\n", reason), 1;
  printf("port %d\n", s->port);
  fflush(stdout);
  an_http_run(s);
  if (live_blocks || an_live_texts) return printf("memory left: %ld blocks, %lld texts\n", live_blocks, (long long)an_live_texts), 3;
  return 0;
}

static int port;

static SOCKET visit(void) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((u_short)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  DWORD wait = 8000;
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&wait, sizeof wait);
  if (connect(s, (struct sockaddr *)&at, sizeof at)) printf("could not connect: %d\n", WSAGetLastError());
  return s;
}

static void say(SOCKET s, const char *text) { send(s, text, (int)strlen(text), 0); }

// Reads one answer. Gives its status; 0 if the connection closed, -1 for a timeout or error.
static int hear(SOCKET s, an_bytes *body) {
  char head[4000];
  int len = 0;
  an_grow_free(body);
  while (len < 4 || memcmp(head + len - 4, "\r\n\r\n", 4)) {
    int n = len < 3999 ? recv(s, head + len, 1, 0) : -1;
    if (n <= 0) return len ? -1 : n;
    len++;
  }
  head[len] = 0;
  int status = atoi(head + 9);
  const char *length = strstr(head, "Content-Length: ");
  int64_t left = length ? atoll(length + 16) : 0;
  static char block[65536];
  while (left) {
    int n = recv(s, block, left < 65536 ? (int)left : 65536, 0);
    if (n <= 0) return -1;
    an_grow_add(body, block, n);
    left -= n;
  }
  return status;
}

static bool body_is(const an_bytes *g, const char *want) { return same((an_view){g->data, g->len}, want); }
#define ASK(s, status, want) (hear(s, &body) == status && body_is(&body, want))

static void test_real(void) {
  char self[MAX_PATH], command[MAX_PATH + 20], line[100] = "";
  SECURITY_ATTRIBUTES share = {sizeof share, NULL, TRUE};
  STARTUPINFOA start = {.cb = sizeof start, .dwFlags = STARTF_USESTDHANDLES};
  PROCESS_INFORMATION server;
  HANDLE from;
  WSADATA data;
  DWORD got = 0, code = 99;
  an_bytes body = {0};
  GetModuleFileNameA(NULL, self, sizeof self);
  snprintf(command, sizeof command, "\"%s\" serve", self);
  if (WSAStartup(MAKEWORD(2, 2), &data) || !CreatePipe(&from, &start.hStdOutput, &share, 0)) exit(1);
  SetHandleInformation(from, HANDLE_FLAG_INHERIT, 0);
  start.hStdError = start.hStdOutput;
  if (!CreateProcessA(self, command, NULL, NULL, TRUE, 0, NULL, NULL, &start, &server)) printf("FAIL: could not start the server\n"), exit(1);
  CloseHandle(start.hStdOutput);
  ReadFile(from, line, sizeof line - 1, &got, NULL);
  if (sscanf(line, "port %d", &port) != 1) printf("FAIL: server said %s\n", line), TerminateProcess(server.hProcess, 1), exit(1);

  // Normal use, and many requests on one connection.
  SOCKET a = visit();
  say(a, "GET /hello?name=Ali HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(a, 200, "Hello Ali"));
  say(a, "GET /who HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(a, 200, "127.0.0.1"));
  say(a, "GET /nope HTTP/1.1\r\n" H "\r\nPOST /echo HTTP/1.1\r\n" H "Content-Length: 3\r\n\r\nabcGET /hello HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(a, 404, "Nothing here"));
  CHECK(ASK(a, 200, "abc"));
  CHECK(ASK(a, 200, "Hello "));
  say(a, "GET /wrong HTTP/1.1\r\n" H "\r\n");
  CHECK(hear(a, &body) == 500 && body.len == 48 && !memcmp(body.data, "Something went wrong\nError id: ", 31)); // and 16 letters
  say(a, "POST /echo HTTP/1.1\r\n" H "Transfer-Encoding: chunked\r\nExpect: 100-continue\r\n\r\n");
  CHECK(hear(a, &body) == 100);
  say(a, "2\r\nhi\r\n0\r\n\r\n");
  CHECK(ASK(a, 200, "hi"));

  // A wrong request gets an answer, and the connection is closed.
  SOCKET b = visit();
  say(b, "GET / HTTP/1.1\r\n" H "X : 1\r\n\r\nGET /hello HTTP/1.1\r\n" H "\r\n");
  CHECK(hear(b, &body) == 400);
  CHECK(hear(b, &body) == 0);
  closesocket(b);
  b = visit();
  say(b, "GET /hello HTTP/1.0\r\n\r\n");
  CHECK(ASK(b, 200, "Hello "));
  CHECK(hear(b, &body) == 0);
  closesocket(b);

  // Slow visitors: half a request, half a body, and one who does not read a big answer.
  SOCKET slow = visit(), half = visit(), lazy = visit(), silent = visit();
  say(slow, "GET /hel");
  say(half, "POST /echo HTTP/1.1\r\n" H "Content-Length: 9\r\n\r\nabc");
  say(lazy, "GET /big HTTP/1.1\r\n" H "\r\n");
  Sleep(100);
  ULONGLONG before = GetTickCount64();
  for (int i = 0; i < 200; i++) {
    b = visit();
    say(b, "GET /hello?name=x HTTP/1.1\r\n" H "\r\n");
    CHECK(ASK(b, 200, "Hello x"));
    closesocket(b);
  }
  int quick = (int)(GetTickCount64() - before);
  printf("200 visits next to slow ones: %d ms\n", quick);
  CHECK(quick < 1300); // before the slow ones run out of time
  before = GetTickCount64();
  CHECK(hear(slow, &body) == 408);
  CHECK(hear(half, &body) == 408);
  CHECK(hear(silent, &body) == 0);
  CHECK(GetTickCount64() - before < 3000);
  CHECK(hear(lazy, &body) == 200 && body.len == BIG);
  say(lazy, "GET /hello HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(lazy, 200, "Hello "));
  closesocket(slow), closesocket(half), closesocket(lazy), closesocket(silent);

  // More visitors than allowed: unused connections make room.
  SOCKET many[60];
  int served = 0;
  for (int i = 0; i < 60; i++) {
    many[i] = visit();
    say(many[i], "GET /hello HTTP/1.1\r\n" H "\r\n");
    served += ASK(many[i], 200, "Hello ");
  }
  CHECK(served == 60);
  for (int i = 0; i < 60; i++) closesocket(many[i]);

  // Unused connections are closed after a while.
  b = visit();
  say(b, "GET /hello HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(b, 200, "Hello "));
  before = GetTickCount64();
  CHECK(hear(b, &body) == 0);
  int idle = (int)(GetTickCount64() - before);
  CHECK(idle > 2000 && idle < 3500);
  closesocket(b);

  // A visitor who leaves in the middle, and one who says it will send nothing more.
  b = visit();
  say(b, "GET /big HTTP/1.1\r\n" H "\r\n");
  struct linger hard = {1, 0};
  setsockopt(b, SOL_SOCKET, SO_LINGER, (const char *)&hard, sizeof hard);
  closesocket(b);
  b = visit();
  say(b, "GET /big HTTP/1.1\r\n" H "\r\n");
  shutdown(b, SD_SEND);
  Sleep(300);
  CHECK(hear(b, &body) == 200 && body.len == BIG);
  closesocket(b);

  // Too much memory in use: new work is refused, and what was started still ends well.
  SOCKET big[2] = {visit(), visit()};
  for (int i = 0; i < 2; i++) say(big[i], "GET /big HTTP/1.1\r\n" H "\r\n");
  Sleep(200);
  b = visit();
  say(b, "POST /echo HTTP/1.1\r\n" H "Content-Length: 9\r\n\r\nabc");
  CHECK(ASK(b, 503, "The server is busy"));
  closesocket(b);
  for (int i = 0; i < 2; i++) CHECK(hear(big[i], &body) == 200 && body.len == BIG), closesocket(big[i]);

  b = visit();
  say(b, "GET /stop HTTP/1.1\r\n" H "\r\n");
  CHECK(ASK(b, 200, "bye"));
  CHECK(hear(b, &body) == 0);
  closesocket(b);
  closesocket(a);
  bool ended = WaitForSingleObject(server.hProcess, 8000) == WAIT_OBJECT_0;
  CHECK(ended);
  if (!ended) TerminateProcess(server.hProcess, 1); // only the process started above
  GetExitCodeProcess(server.hProcess, &code);
  CHECK(code == 0); // 3 means memory was left
  if (code && ReadFile(from, line, sizeof line - 1, &got, NULL)) printf("server said: %.*s\n", (int)got, line);
  CloseHandle(server.hProcess);
  CloseHandle(server.hThread);
  CloseHandle(from);
  an_grow_free(&body);
  NOTHING_LEFT();
}

int main(int argc, char **argv) {
  an_start("http_test.c");
  if (argc == 2 && !strcmp(argv[1], "serve")) return serve();
  if (argc == 4 && !strcmp(argv[1], "fuzz")) return fuzz(atoi(argv[2]), strtoull(argv[3], NULL, 10));
  test_good_requests();
  test_bad_requests();
  test_limits();
  test_answers();
  test_no_memory();
  test_real();
  printf("http: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
