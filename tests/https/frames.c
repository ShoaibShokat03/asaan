// Tests for runtime/hpack.h and runtime/http2.h without HTTPS: broken frames and headers in random pieces.
// frames seconds seed
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../json/memory.h"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#include "../../runtime/http.h"

#define V(text) ((an_view){text, sizeof text - 1})

// ---------- Headers ----------

static an_bytes seen;
static void each(void *data, an_view name, an_view value) {
  (void)data;
  an_grow_add(&seen, name.data, name.len);
  an_grow_add(&seen, "=", 1);
  an_grow_add(&seen, value.data, value.len);
  an_grow_add(&seen, "\n", 1);
}

static bool reads(an_hpack *t, const void *block, int64_t len, const char *want) {
  seen.len = 0;
  memcpy(edge_end() - len, block, (size_t)len); // reading too far crashes
  bool ok = an_hpack_read(t, (const unsigned char *)edge_end() - len, len, each, NULL);
  if (!want) return !ok;
  return ok && seen.len == (int64_t)strlen(want) && !memcmp(seen.data ? seen.data : "", want, (size_t)seen.len);
}
#define READS(t, block, want) CHECK(reads(t, block, sizeof block - 1, want))

static void test_headers(void) {
  an_hpack t, w;
  uint64_t all = 0;
  an_hpack_start(&t);
  for (int i = 0; i < 257; i++) all += 1ull << (30 - an_huffman_bits[i]);
  CHECK(all == 1 << 30); // every code is used once
  // The examples of RFC 7541, C.4.
  READS(&t, "\x82\x86\x84\x41\x8c\xf1\xe3\xc2\xe5\xf2\x3a\x6b\xa0\xab\x90\xf4\xff", ":method=GET\n:scheme=http\n:path=/\n:authority=www.example.com\n");
  READS(&t, "\x82\x86\x84\xbe\x58\x86\xa8\xeb\x10\x64\x9c\xbf", ":method=GET\n:scheme=http\n:path=/\n:authority=www.example.com\ncache-control=no-cache\n");
  READS(&t, "\x82\x87\x85\xbf\x40\x88\x25\xa8\x49\xe9\x5b\xa9\x7d\x7f\x89\x25\xa8\x49\xe9\x5b\xb8\xe8\xb4\xbf", ":method=GET\n:scheme=https\n:path=/index.html\n:authority=www.example.com\ncustom-key=custom-value\n");
  CHECK(t.size == 164 && t.count == 3);
  READS(&t, "\x20\x3f\xe1\x1f\x82", ":method=GET\n"); // empty, and large again
  CHECK(!t.count && t.limit == 4096);
  READS(&t, "\x82\x20", NULL);                 // a new size in the middle
  READS(&t, "\x3f\xe2\x1f", NULL);             // more than we said
  READS(&t, "\x80", NULL);                     // number 0
  READS(&t, "\xbe", NULL);                     // not there
  READS(&t, "\xff\x80\x80\x80\x80\x01", NULL); // too long a number
  READS(&t, "\xff", NULL);
  READS(&t, "\x40", NULL);
  READS(&t, "\x40\x01" "a", NULL);
  READS(&t, "\x40\x01" "a\x05" "b", NULL);
  READS(&t, "\x00\x01" "a\x81\xff", NULL);     // a rest of 8 bits
  READS(&t, "\x00\x01" "a\x81\x18", NULL);     // a rest that is not ones
  READS(&t, "\x00\x01" "a\x84\xff\xff\xff\xfc", NULL); // the end inside
  an_hpack_free(&t);

  // What one side writes, the other side reads, also when the size changes.
  an_hpack_start(&t);
  an_hpack_start(&w);
  random_state = 7;
  for (int round = 0; round < 3000; round++) {
    an_bytes out = {0}, want = {0};
    if (!pick(20)) an_hpack_set_limit(&w, (uint32_t)pick(6000));
    if (!pick(40)) an_hpack_set_limit(&w, 0), an_hpack_set_limit(&w, 4096);
    an_hpack_begin(&w, &out);
    for (int i = (int)pick(8); i >= 0; i--) {
      static const char *const names[] = {"date", "set-cookie", "x-a", "x-b", "content-type", ":status", "vary", "location"};
      char value[600];
      int n = (int)pick(pick(5) ? 20 : sizeof value);
      for (int k = 0; k < n; k++) value[k] = (char)(pick(3) ? 'a' + pick(3) : pick(256));
      an_view name = an_view_of(names[pick(8)]);
      an_hpack_put(&w, &out, name, (an_view){value, n});
      an_grow_add(&want, name.data, name.len);
      an_grow_add(&want, "=", 1);
      an_grow_add(&want, value, n);
      an_grow_add(&want, "\n", 1);
    }
    seen.len = 0;
    bool ok = an_hpack_read(&t, (unsigned char *)out.data, out.len, each, NULL);
    CHECK(ok && seen.len == want.len && !memcmp(seen.data, want.data, (size_t)want.len) && t.size == w.size && t.count == w.count);
    an_grow_free(&out);
    an_grow_free(&want);
    if (failures) break;
  }
  an_hpack_free(&t);
  an_hpack_free(&w);
}

static void fuzz_headers(void) {
  unsigned char b[400];
  an_hpack t;
  an_hpack_start(&t);
  for (int round = 0; round < 60; round++) {
    int len = (int)pick(sizeof b);
    for (int i = 0; i < len; i++) b[i] = (unsigned char)(pick(3) ? (unsigned char)"\x40\x82\xbe\x01\x02\x00\x81\xff\x7f\x20\x3f\x10"[pick(12)] : pick(256));
    seen.len = 0;
    memcpy(edge_end() - len, b, (size_t)len);
    an_hpack_read(&t, (unsigned char *)edge_end() - len, len, each, NULL);
    int size = 0;
    for (int i = 0; i < AN_HPACK_MOST; i++) if (t.entries[i]) size += t.entries[i]->name_len + t.entries[i]->value_len + 32;
    CHECK(size == t.size && t.size <= t.limit && t.limit <= AN_HPACK_ROOM);
  }
  an_hpack_free(&t);
}

// ---------- Frames ----------

static int handled, wrong_request;
static void handle(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  handled++;
  an_view path = an_str_view(r->path);
  for (int64_t i = 0; i < r->target.len; i++) wrong_request += (unsigned char)r->target.data[i] <= ' ';
  for (int i = 0; i < r->parser->count; i++) wrong_request += !an_http_is_name(an_http_header_name(r->parser, i)) || !an_http_is_value(an_http_header_value(r->parser, i));
  if (path.len > 1 && path.data[1] == 's') an_sleep((int)(r->target.len % 7)); // some take longer
  if (path.len > 1 && path.data[1] == 'm') {
    if (!an_http_stream(out, -1)) return;
    for (int i = 0; i < 40; i++) if (!an_http_stream_write(out, (an_view){"0123456789012345678901234567890123456789", 40})) return;
    return;
  }
  char big[3000];
  memset(big, 'x', sizeof big);
  an_http_write(out, (an_view){big, r->body.len % (int64_t)sizeof big});
}

static void put(an_bytes *b, int kind, int flags, uint32_t id, const void *data, int len) {
  unsigned char h[9] = {0, (unsigned char)(len >> 8), (unsigned char)len, (unsigned char)kind, (unsigned char)flags, 0, 0, (unsigned char)(id >> 8), (unsigned char)id};
  an_grow_add(b, h, 9);
  an_grow_add(b, data, len);
}

static void make_visit(an_bytes *b) {
  an_hpack w;
  uint32_t id = 1;
  bool wild = !pick(3); // then most connections end soon
  an_hpack_start(&w);
  an_grow_add(b, "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", 24);
  put(b, AN_H2_SETTINGS, 0, 0, "\0\4\0\0\x10\0", pick(2) ? 6 : 0);
  for (int n = (int)pick(40); n >= 0; n--) {
    char data[300];
    int len = (int)pick(sizeof data);
    for (int i = 0; i < len; i++) data[i] = (char)pick(256);
    uint32_t some = pick(4) ? id : (uint32_t)pick(id / 2 + 1) * 2 + 1;
    if (wild && !pick(5)) some = (uint32_t)pick(id + 3);
    switch (id == 1 ? 0 : pick(wild ? 9 : 8)) {
      case 0: case 1: case 2: {
        an_bytes h = {0};
        static const char *const paths[] = {"/", "/slow", "/many", "/%zz", "/a?b=c&d"}, *const names[] = {"accept", "cookie", "x-long", "content-length", "host", "expect", "te"};
        bool post = pick(2);
        an_hpack_put(&w, &h, V(":method"), post ? V("POST") : V("GET"));
        an_hpack_put(&w, &h, V(":scheme"), V("https"));
        an_hpack_put(&w, &h, V(":path"), an_view_of(paths[pick(5)]));
        an_hpack_put(&w, &h, V(":authority"), V("a"));
        for (int i = (int)pick(4); i > 0; i--) an_hpack_put(&w, &h, an_view_of(names[pick(wild ? 7 : 3)]), pick(2) ? V("5") : V("a=100-continue"));
        id += 2;
        int flags = (post ? 0 : AN_H2_END), cut = pick(3) ? (int)h.len : (int)pick((uint32_t)h.len);
        put(b, AN_H2_HEADERS, flags | (cut == h.len ? AN_H2_LAST : 0), id, h.data, cut);
        if (cut < h.len) put(b, AN_H2_MORE, AN_H2_LAST, id, h.data + cut, (int)h.len - cut);
        an_grow_free(&h);
        break;
      }
      case 3: case 4: put(b, AN_H2_DATA, (int)pick(2) | (!wild || pick(5) ? 0 : AN_H2_PADDED), some, data, len); break;
      case 5: put(b, AN_H2_RESET, 0, some, "\0\0\0\x08", 4); break;
      case 6: put(b, AN_H2_UPDATE, 0, pick(2) ? some : 0, "\0\0\x20\0", 4); break;
      case 7: put(b, AN_H2_PING, 0, 0, "12345678", 8); break;
      default: put(b, (int)pick(12), (int)pick(256), some, data, len);
    }
  }
  an_hpack_free(&w);
  if (!wild || pick(3)) return;
  for (int i = (int)pick(4); i >= 0; i--) b->data[pick((uint32_t)b->len)] = (char)pick(256);
}

static long visits;
static bool fuzz_frames(uint64_t seed) {
  const char *reason;
  an_http_limits limits = an_http_normal;
  limits.idle_ms = 300;
  limits.max_body = 5000;
  an_http_server *s = an_http_listen(NULL, 0, &limits, handle, NULL, &reason);
  if (!s) return printf("FAIL frames: %s\n", reason), false;
  for (int round = 0; round < 60; round++, visits++) {
    an_bytes b = {0};
    make_visit(&b);
    SOCKET c = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((unsigned short)s->port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    if (connect(c, (struct sockaddr *)&at, sizeof at)) return printf("FAIL frames: no connection\n"), false;
    ioctlsocket(c, FIONBIO, &(u_long){1});
    int64_t sent = 0;
    bool lazy = !pick(6);
    for (int k = 0; k < 400; k++) {
      an_http_step(s, sent < b.len ? 0 : 1);
      for (int i = 0; i < s->count; i++) {
        an_http_conn *v = s->conns[i];
        if (v->state != AN_CONN_READING || v->two || v->parser.state == AN_HTTP_DONE || v->dead) continue;
        CHECK(an_h2_start(v)); // instead of what TLS would say
      }
      if (!s->count) continue;
      int n = (int)pick(pick(2) ? 40 : 2000);
      if (n > b.len - sent) n = (int)(b.len - sent);
      if (n) n = send(c, b.data + sent, n, 0);
      if (n > 0) sent += n;
      char got[4096];
      if (!lazy) while (recv(c, got, sizeof got, 0) > 0) {}
      if (sent >= b.len && k < 380) k = pick(4) ? 398 : 380;
    }
    closesocket(c);
    an_grow_free(&b);
  }
  for (int i = 0; i < 3000 && s->count; i++) an_http_step(s, 5);
  if (s->count || s->memory || s->streams) return printf("FAIL frames: %d connections, %lld bytes, %d requests stay. Seed %llu\n", s->count, (long long)s->memory, s->streams, (unsigned long long)seed), false;
  an_http_stop(s);
  an_http_run(s);
  return true;
}

static void keep_quiet(const char *line) { (void)line; }

int main(int argc, char **argv) {
  an_start("frames.c");
  an_http_log = keep_quiet;
  uint64_t seed = argc > 2 ? strtoull(argv[2], NULL, 10) : 1;
  test_headers();
  random_state = seed + 1;
  for (time_t end = time(NULL) + (argc > 1 ? atoi(argv[1]) : 5); time(NULL) < end && !failures;) {
    fuzz_headers();
    an_grow_free(&seen);
    if (!fuzz_frames(seed)) return 1;
    CHECK(!wrong_request);
    if (live_blocks || an_live_texts) return printf("FAIL frames: %ld blocks, %lld texts left. Seed %llu\n", live_blocks, (long long)an_live_texts, (unsigned long long)seed), 1;
  }
  printf("frames: %d checks, %d failed, %ld visits, %d requests handled%s%s\n", checks, failures, visits, handled, failures ? ". Seed " : "", failures ? argv[argc > 2 ? 2 : 0] : "");
  return failures != 0;
}
