// HTTP/2 (RFC 9113) on connections with HTTPS: many requests at once over one connection. A part of http.h.
//
// Every request ("stream") is an an_http_conn of its own, without a network. Its headers become the text of an HTTP/1.1
// request, which the one parser of http.h reads. So the limits, checks and answers are the same for both, and a handler
// does not see a difference. Answers go the same way back: the text of the headers becomes HPACK.
//
// A visitor can ask for a lot of work with very few bytes here. So what is unusual costs points (an_h2_spend), and who
// has none left loses the connection. A request that was taken back still counts until its handler has really ended.
#ifndef AN_HTTP2_H
#define AN_HTTP2_H
#include "hpack.h"

#define AN_H2_STREAMS 100              // requests at once on one connection
#define AN_H2_FRAME 16384              // the longest frame, in both directions
#define AN_H2_WINDOW (256 << 10)       // so much of one body may be on its way
#define AN_H2_WINDOW_ALL (1 << 20)     // and of all together
#define AN_H2_READY (64 << 10)         // so much is made ready: of a connection, and of an answer in pieces
#define AN_H2_WAITING (256 << 10)      // who does not read our answers is not read any more
#define AN_H2_PARTS 64                 // of the headers of one request
#define AN_H2_POINTS 1000              // see an_h2_spend
#define AN_H2_POINTS_BACK 100          // in a second

enum { AN_H2_DATA, AN_H2_HEADERS, AN_H2_PRIORITY, AN_H2_RESET, AN_H2_SETTINGS, AN_H2_PUSH, AN_H2_PING, AN_H2_GOAWAY, AN_H2_UPDATE, AN_H2_MORE };
enum { AN_H2_END = 1, AN_H2_ACK = 1, AN_H2_LAST = 4, AN_H2_PADDED = 8, AN_H2_HAS_PRIORITY = 32 };
enum { AN_H2_FINE, AN_H2_WRONG, AN_H2_INTERNAL, AN_H2_FLOW, AN_H2_CLOSED = 5, AN_H2_SIZE, AN_H2_REFUSED, AN_H2_CANCEL, AN_H2_HPACK, AN_H2_CALM = 11 };

typedef struct an_h2_stream {
  an_http_conn c;           // must be first
  struct an_h2 *two;
  struct an_h2_stream *next;
  uint32_t id;
  int64_t can_send, can_get;
  int64_t length_left;      // of the body, or -1 when the visitor did not say
  bool ended_in;            // the whole request is here
  bool finished, said_end;  // nothing more will be added to the answer; and the visitor knows
  bool reset;               // one side has broken it off
  int64_t total, blocked, blocked_at; // bytes sent; how long the visitor did not want more; since when now
  an_task *waits;           // its handler, for room in `c.output`
} an_h2_stream;

typedef struct an_h2 {
  an_http_conn *c;
  an_hpack reads, writes;
  an_h2_stream *streams;    // the oldest first
  int count;
  uint32_t last, turn;      // the highest number until now; who was the last to send
  int64_t can_send, can_get, window; // window: what a new stream may send
  an_bytes out;             // frames that are ready. Belongs to no visit
  int64_t out_at, stuck_at, stuck_total; // since when something waits here, and what was sent since then
  int have, start;          // bytes in `frame`; bytes of the greeting
  int64_t frame_at;         // when the frame started to come
  bool has_settings, leaving, broken; // leaving: no new requests; broken: nothing is read any more
  an_bytes block;           // the headers of `block_id`, in pieces
  uint32_t block_id;
  int block_parts;
  bool block_end;
  int64_t block_at;
  int64_t points, points_at; // in thousandths
  unsigned char frame[9 + AN_H2_FRAME];
} an_h2;

// ---------- Frames to the visitor ----------

static void an_h2_put_frame(an_h2 *h, int kind, int flags, uint32_t id, const void *data, int64_t len) {
  unsigned char head[9] = {(unsigned char)(len >> 16), (unsigned char)(len >> 8), (unsigned char)len, (unsigned char)kind, (unsigned char)flags,
                           (unsigned char)(id >> 24), (unsigned char)(id >> 16), (unsigned char)(id >> 8), (unsigned char)id};
  an_grow_add(&h->out, head, 9);
  an_grow_add(&h->out, data, len);
  if (h->out.failed) h->c->dead = true;
}

static void an_h2_put_numbers(an_h2 *h, int kind, uint32_t id, uint32_t a, uint32_t b, int count) {
  unsigned char n[8] = {(unsigned char)(a >> 24), (unsigned char)(a >> 16), (unsigned char)(a >> 8), (unsigned char)a, (unsigned char)(b >> 24), (unsigned char)(b >> 16), (unsigned char)(b >> 8), (unsigned char)b};
  an_h2_put_frame(h, kind, 0, id, n, 4 * count);
}

static void an_h2_leave(an_h2 *h, int code) {
  if (h->leaving && !code) return;
  h->leaving = true;
  an_h2_put_numbers(h, AN_H2_GOAWAY, 0, h->last, (uint32_t)code, 2);
}

// The whole connection is wrong. Always false.
static bool an_h2_break(an_h2 *h, int code) {
  if (h->broken) return false;
  h->broken = true;
  an_h2_leave(h, code);
  for (an_h2_stream *s = h->streams; s; s = s->next) s->reset = s->c.dead = true;
  return false;
}

static void an_h2_reset(an_h2_stream *s, int code) {
  if (!s->reset) an_h2_put_numbers(s->two, AN_H2_RESET, s->id, (uint32_t)code, 0, 1);
  s->reset = s->c.dead = true;
}

static bool an_h2_spend(an_h2 *h, int points) {
  int64_t now = an_net_ms();
  h->points += (now - h->points_at) * AN_H2_POINTS_BACK;
  h->points_at = now;
  if (h->points > AN_H2_POINTS * 1000) h->points = AN_H2_POINTS * 1000;
  h->points -= points * 1000;
  return h->points >= 0 || an_h2_break(h, AN_H2_CALM);
}

static void an_h2_earn(an_h2 *h, int points) { h->points += points * 1000; } // an_h2_spend knows the most

// The names of `text` become small, and what only HTTP/1.1 has is left out.
static void an_h2_put_head(an_h2 *h, uint32_t id, const an_bytes *text, bool end) {
  an_view rest = {text->data, text->len}, line, name;
  an_bytes b = {0};
  char small[200];
  if (text->failed || text->len < 12) { h->c->dead = true; return; }
  an_hpack_begin(&h->writes, &b);
  an_hpack_put(&h->writes, &b, an_view_of(":status"), (an_view){text->data + 9, 3});
  an_view_next(&rest, '\n', &line);
  while (an_view_next(&rest, '\n', &line) && line.len > 1) {
    line.len--; // the \r
    an_view_next(&line, ':', &name);
    line = an_view_trim(line);
    if (an_view_is(name, "connection") || an_view_is(name, "transfer-encoding") || an_view_is(name, "proxy-connection")) continue;
    if (name.len > (int64_t)sizeof small) continue; // no real header is that long
    for (int64_t i = 0; i < name.len; i++) small[i] = an_lower(name.data[i]);
    an_hpack_put(&h->writes, &b, (an_view){small, name.len}, line);
  }
  if (b.failed) h->c->dead = true;
  int64_t at = 0;
  do {
    int64_t n = b.len - at < AN_H2_FRAME ? b.len - at : AN_H2_FRAME;
    an_h2_put_frame(h, at ? AN_H2_MORE : AN_H2_HEADERS, (at || !end ? 0 : AN_H2_END) | (at + n == b.len ? AN_H2_LAST : 0), id, b.data + at, n);
    at += n;
  } while (at < b.len);
  an_grow_free(&b);
}

// ---------- Sending ----------

static bool an_h2_may_send(const an_h2 *h, const an_h2_stream *s) {
  if (s->said_end || s->reset || (s->c.state != AN_CONN_SENDING && !s->c.streaming)) return false;
  return s->c.output.len > s->c.sent ? s->can_send > 0 && h->can_send > 0 : s->finished;
}

// Notes for how long the visitor does not take what is there.
static void an_h2_note_blocked(an_h2 *h) {
  int64_t now = an_net_ms();
  for (an_h2_stream *s = h->streams; s; s = s->next) {
    bool blocked = s->c.output.len > s->c.sent && !s->reset && (s->can_send <= 0 || h->can_send <= 0);
    if (blocked == (s->blocked_at != 0)) continue;
    if (!blocked) s->blocked += now - s->blocked_at;
    s->blocked_at = blocked ? now : 0;
  }
}

// Makes frames ready, one of each stream in turn.
static void an_h2_fill_out(an_h2 *h) {
  while (h->out.len - h->out_at < AN_H2_READY && !h->broken && !h->c->dead) {
    an_h2_stream *s = NULL;
    for (an_h2_stream *i = h->streams; i; i = i->next) {
      if (!an_h2_may_send(h, i)) continue;
      if (!s) s = i;
      if (i->id > h->turn) { s = i; break; }
    }
    if (!s) return;
    an_http_conn *c = &s->c;
    int64_t n = c->output.len - c->sent;
    if (n > AN_H2_FRAME) n = AN_H2_FRAME;
    if (n > s->can_send) n = s->can_send > 0 ? s->can_send : 0;
    if (n > h->can_send) n = h->can_send > 0 ? h->can_send : 0;
    s->said_end = s->finished && c->sent + n == c->output.len;
    an_h2_put_frame(h, AN_H2_DATA, s->said_end ? AN_H2_END : 0, s->id, c->output.data + c->sent, n);
    c->sent += n;
    s->can_send -= n;
    h->can_send -= n;
    s->total += n;
    h->turn = s->id;
    an_h2_earn(h, 2);
    if (c->sent == c->output.len) {
      s->total = s->blocked = 0;
      c->sent = c->output.len = 0;
      if (s->said_end) an_grow_free(&c->output);
    }
    if (s->waits && !s->waits->cancelled && c->output.len - c->sent < AN_H2_READY / 2) an_wake(s->waits);
  }
}

// Also called by handlers, so what it asks for must not belong to their visit.
static void an_h2_send(an_h2 *h) {
  an_http_conn *c = h->c;
  an_owner *owner = an_owner_use(NULL);
  an_h2_fill_out(h);
  for (int i = 0; i < 16 && !c->dead && h->out_at < h->out.len; i++) { // then others get a turn
    if (!h->stuck_at) h->stuck_at = an_net_ms(), h->stuck_total = 0;
    int n = an_conn_out(c, h->out.data + h->out_at, h->out.len - h->out_at);
    if (n == AN_NET_LATER) break;
    if (n < 0) { c->dead = true; break; }
    h->out_at += n;
    h->stuck_total += n;
    if (h->out_at == h->out.len) h->out_at = h->out.len = h->stuck_at = 0;
    else if (h->out_at > AN_H2_READY) memmove(h->out.data, h->out.data + h->out_at, (size_t)(h->out.len - h->out_at)), h->out.len -= h->out_at, h->out_at = 0;
    an_h2_fill_out(h);
  }
  if (!h->out.len && h->out.room > 2 * AN_H2_READY) an_grow_free(&h->out);
  an_h2_note_blocked(h);
  an_owner_use(owner);
}

// ---------- The answer of a handler, see http.h ----------

static void an_h2_reply(an_http_conn *c, const an_http_response *r, bool only_headers) {
  an_h2_stream *s = c->stream;
  an_bytes head = {0};
  bool no_body = only_headers || r->status == 204 || r->status == 304 || !r->body.len;
  if (r->body.failed || s->two->c->dead) c->dead = true;
  if (c->dead) return;
  an_http_head_bytes(r, r->body.len, true, &head);
  if (!head.failed && !no_body) an_grow_add(&c->output, r->body.data, r->body.len);
  if (head.failed || c->output.failed) c->dead = true;
  else {
    an_h2_put_head(s->two, s->id, &head, no_body);
    an_http_parser_free(&c->parser);
    c->state = AN_CONN_SENDING;
    c->sent = c->not_before = 0;
    c->since = an_net_ms();
    s->finished = true;
    s->said_end = no_body;
  }
  an_grow_free(&head);
}

static bool an_h2_head(an_http_conn *c, const an_http_response *r) {
  an_h2_stream *s = c->stream;
  an_bytes head = {0};
  if (c->dead || s->two->c->dead) return false;
  an_owner *owner = an_owner_use(NULL);
  bool ok = an_http_head_bytes(r, c->stream_left >= 0 ? c->stream_left : AN_HTTP_UNTIL_CLOSED, true, &head);
  if (ok) {
    an_h2_put_head(s->two, s->id, &head, c->only_headers);
    s->said_end = c->only_headers;
    c->streaming = true;
  }
  an_grow_free(&head);
  an_owner_use(owner);
  if (ok) an_h2_send(s->two);
  return ok && !s->two->c->dead;
}

// Waits only when much is waiting already. How long that may take is decided in an_h2_seen, which then cancels this.
static bool an_h2_put(an_http_conn *c, const char *data, int64_t len) {
  an_h2_stream *s = c->stream;
  while (len > 0 && !c->dead && !s->two->c->dead) {
    int64_t room = AN_H2_READY - (c->output.len - c->sent);
    if (room <= 0) {
      s->waits = an_task_now;
      an_park(0, true);
      s->waits = NULL;
      continue;
    }
    int64_t n = len < room ? len : room;
    an_owner *owner = an_owner_use(NULL);
    if (c->sent) memmove(c->output.data, c->output.data + c->sent, (size_t)(c->output.len - c->sent)), c->output.len -= c->sent, c->sent = 0;
    if (!an_grow_add(&c->output, data, n)) c->dead = true;
    an_owner_use(owner);
    data += n, len -= n;
    an_h2_send(s->two);
  }
  return !c->dead && !s->two->c->dead;
}

static void an_h2_go(an_http_conn *c) {
  if (c->state == AN_CONN_SENDING) c->stream->finished = true;
  an_h2_send(c->stream->two);
}

// ---------- Streams ----------

static an_h2_stream *an_h2_find(const an_h2 *h, uint32_t id) {
  an_h2_stream *s = h->streams;
  while (s && s->id != id) s = s->next;
  return s;
}

static an_h2_stream *an_h2_new_stream(an_h2 *h, uint32_t id) {
  an_h2_stream *s = calloc(1, sizeof *s), **link = &h->streams;
  if (!s) return NULL;
  an_http_server *server = h->c->server;
  s->c = (an_http_conn){.server = server, .net = AN_NO_NET, .stream = s, .since = an_net_ms(), .busy = true, .in_body = true};
  memcpy(s->c.address, h->c->address, sizeof s->c.address);
  an_http_parser_start(&s->c.parser, &server->limits);
  s->two = h;
  s->id = id;
  s->can_send = h->window;
  s->can_get = AN_H2_WINDOW;
  s->length_left = -1;
  while (*link) link = &(*link)->next;
  *link = s;
  h->count++;
  server->streams++;
  return s;
}

static void an_h2_free_stream(an_h2_stream *s) { // never while its handler runs
  an_h2 *h = s->two;
  an_h2_stream **link = &h->streams;
  while (*link != s) link = &(*link)->next;
  *link = s->next;
  h->count--;
  h->c->server->streams--;
  h->c->server->memory -= s->c.memory;
  h->c->answers++;
  h->c->since = an_net_ms();
  an_http_parser_free(&s->c.parser);
  an_http_response_free(&s->c.plain);
  an_grow_free(&s->c.output);
  free(s);
}

static void an_h2_refuse(an_h2_stream *s, int status, const char *reason) {
  an_http_reply_error(s->c.server, &s->c, status, reason);
  an_h2_send(s->two);
}

// The visitor may send more, once half of it is used.
static void an_h2_give(an_h2 *h, uint32_t id, int64_t *can_get, int64_t most) {
  if (*can_get > most / 2) return;
  an_h2_put_numbers(h, AN_H2_UPDATE, id, (uint32_t)(most - *can_get), 0, 1);
  *can_get = most;
}

static void an_h2_body(an_h2_stream *s, const char *data, int64_t len, bool end) {
  an_http_conn *c = &s->c;
  an_http_server *server = c->server;
  s->ended_in = end;
  if (c->state != AN_CONN_READING || c->dead) return; // it has its answer already
  if (s->length_left >= 0) {
    if (len > s->length_left || (end && len < s->length_left)) { an_h2_reset(s, AN_H2_WRONG); an_h2_spend(s->two, 5); return; }
    s->length_left -= len;
  }
  if (len > c->parser.limits.max_body - c->parser.body.len) { an_h2_refuse(s, 413, "The request is too big"); return; }
  bool ok = an_grow_add(&c->parser.body, data, len);
  an_conn_count_memory(server, c);
  if (!ok || server->memory > server->limits.max_memory) an_h2_refuse(s, 503, "The server is busy");
  else if (end) {
    c->parser.state = AN_HTTP_DONE;
    an_http_run_handler(server, c);
    if (c->state == AN_CONN_SENDING) an_h2_send(s->two);
  }
}

// ---------- The headers of a request ----------

typedef struct {
  an_bytes method, path, host, scheme, cookie, lines;
  int64_t total, most;
  bool bad, big, other_host, regular, trailers;
} an_h2_fields;

static void an_h2_field(void *data, an_view name, an_view value) {
  static const char *const refused[] = {"connection", "proxy-connection", "keep-alive", "transfer-encoding", "upgrade"};
  an_h2_fields *f = data;
  f->total += name.len + value.len + 32;
  if (f->total > f->most) f->big = true;
  if (f->big || f->bad) return; // reading goes on, because of what both sides remember
  f->bad = !an_http_is_value(value);
  if (name.len && *name.data == ':') {
    an_bytes *to = an_view_is(name, ":method") ? &f->method : an_view_is(name, ":path") ? &f->path : an_view_is(name, ":authority") ? &f->host : an_view_is(name, ":scheme") ? &f->scheme : NULL;
    f->bad = f->bad || !to || to->len || !value.len || f->regular || f->trailers;
    for (int64_t i = 0; i < value.len; i++) f->bad = f->bad || value.data[i] == ' ' || value.data[i] == '\t';
    if (!f->bad) an_grow_add(to, value.data, value.len);
    return;
  }
  f->regular = true;
  f->bad = f->bad || !an_http_is_name(name);
  for (int64_t i = 0; i < name.len; i++) f->bad = f->bad || (name.data[i] >= 'A' && name.data[i] <= 'Z');
  for (size_t i = 0; i < sizeof refused / sizeof *refused; i++) f->bad = f->bad || an_view_is(name, refused[i]);
  f->bad = f->bad || (an_view_is(name, "te") && !an_view_is(value, "trailers"));
  if (f->bad || f->trailers) return;
  if (an_view_is(name, "host")) { // the same as :authority, or instead of it
    value = an_view_trim(value);
    if (f->host.len) f->bad = f->other_host || !an_view_same(value, (an_view){f->host.data, f->host.len});
    else an_grow_add(&f->host, value.data, value.len);
    f->other_host = true;
    return;
  }
  bool cookie = an_view_is(name, "cookie"); // browsers send each one alone; here they become one line again
  an_bytes *to = cookie ? &f->cookie : &f->lines;
  if (cookie) an_grow_add(to, to->len ? "; " : "cookie: ", to->len ? 2 : 8);
  else an_grow_add(to, name.data, name.len), an_grow_add(to, ": ", 2);
  an_grow_add(to, value.data, value.len);
  if (!cookie) an_grow_add(to, "\r\n", 2);
}

static void an_h2_fields_free(an_h2_fields *f) {
  an_bytes *const all[] = {&f->method, &f->path, &f->host, &f->scheme, &f->cookie, &f->lines};
  for (int i = 0; i < 6; i++) an_grow_free(all[i]);
}

// Gives the parser the same request in the words of HTTP/1.1. Nothing in the fields has a line break or, where that
// matters, a space: an_h2_field has refused those.
static void an_h2_feed_head(an_http_parser *p, const an_h2_fields *f) {
  an_bytes t = {0};
  const an_bytes *const parts[] = {&f->method, &f->path, &f->host, &f->lines, &f->cookie};
  const char *const after[] = {" ", " HTTP/1.1\r\nhost: ", "\r\n", "", f->cookie.len ? "\r\n\r\n" : "\r\n"};
  for (int i = 0; i < 5; i++) {
    t.failed |= parts[i]->failed;
    an_grow_add(&t, parts[i]->data, parts[i]->len);
    an_grow_add(&t, after[i], (int64_t)strlen(after[i]));
  }
  if (t.failed) an_http_no_memory(p);
  else an_http_feed(p, t.data, t.len);
  an_grow_free(&t);
}

static void an_h2_sweep(an_h2 *h, int64_t now);

static void an_h2_open(an_h2 *h, uint32_t id, an_h2_fields *f, bool end) {
  an_http_server *server = h->c->server;
  if (h->count >= AN_H2_STREAMS) an_h2_sweep(h, an_net_ms()); // the visitor knows already that some are over
  an_h2_stream *s = h->count < AN_H2_STREAMS && server->streams < server->limits.max_connections ? an_h2_new_stream(h, id) : NULL;
  if (!s) { // the visitor may try this one again
    an_h2_put_numbers(h, AN_H2_RESET, id, AN_H2_REFUSED, 0, 1);
    an_h2_spend(h, 5);
    return;
  }
  an_http_parser *p = &s->c.parser;
  an_view length;
  s->ended_in = end;
  if (f->big) { an_h2_refuse(s, 431, "The headers are too big"); return; }
  if (!f->bad) f->bad = !f->method.len || !f->path.len || !an_view_is((an_view){f->scheme.data, f->scheme.len}, "https") || !an_http_is_name((an_view){f->method.data, f->method.len});
  if (f->bad) { an_h2_reset(s, AN_H2_WRONG); an_h2_spend(h, 5); return; }
  an_h2_feed_head(p, f);
  if (p->state == AN_HTTP_BAD || p->state < AN_HTTP_BODY) { an_h2_refuse(s, p->state == AN_HTTP_BAD ? p->status : 400, p->state == AN_HTTP_BAD ? p->reason : "The request is not correct"); return; }
  for (int i = 0; i < p->count; i++)
    if (an_view_is(an_http_header_name(p, i), "content-length")) length = an_http_header_value(p, i), an_http_length(length, &s->length_left);
  p->state = AN_HTTP_BODY; // its end is said in another way here
  if (p->expects_continue && !end) {
    static char go_on[] = "HTTP/1.1 100 Continue\r\n\r\n";
    an_h2_put_head(h, id, &(an_bytes){.data = go_on, .len = sizeof go_on - 1}, false);
  }
  if (end) an_h2_body(s, "", 0, true);
}

static bool an_h2_block_done(an_h2 *h) {
  uint32_t id = h->block_id;
  an_h2_stream *s = an_h2_find(h, id);
  an_h2_fields f = {.most = 2 * (int64_t)h->c->server->limits.max_header_bytes, .trailers = id <= h->last};
  bool ok = an_hpack_read(&h->reads, (unsigned char *)h->block.data, h->block.len, an_h2_field, &f);
  an_grow_free(&h->block);
  h->block_id = 0;
  if (!ok) an_h2_break(h, AN_H2_HPACK);
  else if (s) { // after the body
    if (s->ended_in) an_h2_reset(s, AN_H2_CLOSED), an_h2_spend(h, 5);
    else if (!h->block_end || f.bad || f.big) an_h2_reset(s, AN_H2_WRONG), an_h2_spend(h, 5);
    else an_h2_body(s, "", 0, true);
  } else if (id <= h->last) an_h2_spend(h, 5); // that one is over already
  else if (!h->leaving) {
    h->last = id;
    an_h2_open(h, id, &f, h->block_end);
  }
  an_h2_fields_free(&f);
  return !h->broken;
}

// ---------- Frames from the visitor ----------

static uint32_t an_h2_number(const unsigned char *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

// Takes the padding away. False when there is more of it than there are bytes.
static bool an_h2_unpad(int flags, const unsigned char **p, int *len) {
  if (!(flags & AN_H2_PADDED)) return true;
  if (*len < 1 || **p >= *len) return false;
  *len -= 1 + **p;
  ++*p;
  return true;
}

static bool an_h2_got_data(an_h2 *h, int flags, uint32_t id, const unsigned char *p, int len) {
  int all = len;
  if (!id || !an_h2_unpad(flags, &p, &len)) return an_h2_break(h, AN_H2_WRONG);
  if (all > h->can_get) return an_h2_break(h, AN_H2_FLOW);
  h->can_get -= all;
  an_h2_give(h, 0, &h->can_get, AN_H2_WINDOW_ALL);
  an_h2_stream *s = an_h2_find(h, id);
  if (!s) return id > h->last && !h->leaving ? an_h2_break(h, AN_H2_WRONG) : an_h2_spend(h, 1);
  if (s->reset) return an_h2_spend(h, 1);
  if (s->ended_in) return an_h2_reset(s, AN_H2_CLOSED), an_h2_spend(h, 5);
  if (all > s->can_get) return an_h2_reset(s, AN_H2_FLOW), an_h2_spend(h, 5);
  s->can_get -= all;
  if (!len && !(flags & AN_H2_END) && !an_h2_spend(h, 1)) return false;
  an_h2_body(s, (const char *)p, len, flags & AN_H2_END);
  if (!s->ended_in && !s->reset && s->c.state == AN_CONN_READING) an_h2_give(h, id, &s->can_get, AN_H2_WINDOW);
  return !h->broken;
}

static bool an_h2_got_headers(an_h2 *h, int kind, int flags, uint32_t id, const unsigned char *p, int len) {
  if (kind == AN_H2_HEADERS) {
    if (!(id & 1) || !an_h2_unpad(flags, &p, &len)) return an_h2_break(h, AN_H2_WRONG);
    if (flags & AN_H2_HAS_PRIORITY) {
      if (len < 5) return an_h2_break(h, AN_H2_SIZE);
      p += 5, len -= 5;
    }
    h->block_id = id;
    h->block_end = flags & AN_H2_END;
    h->block_parts = 0;
    h->block_at = an_net_ms();
  } else if (!h->block_id) return an_h2_break(h, AN_H2_WRONG);
  if (++h->block_parts > AN_H2_PARTS || h->block.len + len > h->c->server->limits.max_header_bytes) return an_h2_break(h, AN_H2_CALM);
  if (!an_grow_add(&h->block, p, len)) return an_h2_break(h, AN_H2_INTERNAL);
  return !(flags & AN_H2_LAST) || an_h2_block_done(h);
}

static bool an_h2_got_settings(an_h2 *h, int flags, uint32_t id, const unsigned char *p, int len) {
  if (id) return an_h2_break(h, AN_H2_WRONG);
  if (flags & AN_H2_ACK ? len : len % 6) return an_h2_break(h, AN_H2_SIZE);
  if (flags & AN_H2_ACK) return an_h2_spend(h, 1);
  if (len > 6 * 32) return an_h2_break(h, AN_H2_CALM);
  if (h->has_settings && !an_h2_spend(h, 10)) return false;
  h->has_settings = true;
  for (; len; p += 6, len -= 6) {
    int name = p[0] << 8 | p[1];
    uint32_t value = an_h2_number(p + 2);
    if (name == 1) an_hpack_set_limit(&h->writes, value);
    if (name == 2 && value > 1) return an_h2_break(h, AN_H2_WRONG);
    if (name == 5 && (value < 16384 || value > 16777215)) return an_h2_break(h, AN_H2_WRONG);
    if (name != 4) continue;
    if (value > INT32_MAX) return an_h2_break(h, AN_H2_FLOW);
    for (an_h2_stream *s = h->streams; s; s = s->next)
      if ((s->can_send += value - h->window) > INT32_MAX) return an_h2_break(h, AN_H2_FLOW);
    h->window = value;
  }
  an_h2_put_frame(h, AN_H2_SETTINGS, AN_H2_ACK, 0, NULL, 0);
  return true;
}

static bool an_h2_got_update(an_h2 *h, uint32_t id, const unsigned char *p, int len) {
  if (len != 4) return an_h2_break(h, AN_H2_SIZE);
  uint32_t more = an_h2_number(p) & INT32_MAX;
  if (more < 1024 && !an_h2_spend(h, 1)) return false;
  if (!id) return more && (h->can_send += more) <= INT32_MAX ? true : an_h2_break(h, more ? AN_H2_FLOW : AN_H2_WRONG);
  if (id > h->last && !h->leaving) return an_h2_break(h, AN_H2_WRONG);
  an_h2_stream *s = an_h2_find(h, id);
  if (!s || s->reset) return true;
  if (!more || (s->can_send += more) > INT32_MAX) return an_h2_reset(s, more ? AN_H2_FLOW : AN_H2_WRONG), an_h2_spend(h, 5);
  return true;
}

// One whole frame. False when the connection has to end.
static bool an_h2_got_frame(an_h2 *h) {
  const unsigned char *p = h->frame + 9;
  int len = h->have - 9, kind = h->frame[3], flags = h->frame[4];
  uint32_t id = an_h2_number(h->frame + 5) & INT32_MAX;
  if (!h->has_settings && (kind != AN_H2_SETTINGS || (flags & AN_H2_ACK))) return an_h2_break(h, AN_H2_WRONG);
  if (h->block_id && (kind != AN_H2_MORE || id != h->block_id)) return an_h2_break(h, AN_H2_WRONG);
  switch (kind) {
    case AN_H2_DATA: return an_h2_got_data(h, flags, id, p, len);
    case AN_H2_HEADERS: case AN_H2_MORE: return an_h2_got_headers(h, kind, flags, id, p, len);
    case AN_H2_SETTINGS: return an_h2_got_settings(h, flags, id, p, len);
    case AN_H2_UPDATE: return an_h2_got_update(h, id, p, len);
    case AN_H2_PRIORITY: return !id ? an_h2_break(h, AN_H2_WRONG) : len != 5 ? an_h2_break(h, AN_H2_SIZE) : an_h2_spend(h, 1);
    case AN_H2_PUSH: return an_h2_break(h, AN_H2_WRONG);
    case AN_H2_RESET: {
      if (len != 4) return an_h2_break(h, AN_H2_SIZE);
      if (!id || (id > h->last && !h->leaving)) return an_h2_break(h, AN_H2_WRONG);
      an_h2_stream *s = an_h2_find(h, id);
      if (s) s->reset = s->c.dead = true; // its handler is stopped in an_h2_seen
      return an_h2_spend(h, 5);
    }
    case AN_H2_PING:
      if (id || len != 8) return an_h2_break(h, id ? AN_H2_WRONG : AN_H2_SIZE);
      if (!an_h2_spend(h, flags & AN_H2_ACK ? 1 : 5)) return false;
      if (!(flags & AN_H2_ACK)) an_h2_put_frame(h, AN_H2_PING, AN_H2_ACK, 0, p, 8);
      return true;
    case AN_H2_GOAWAY:
      if (id || len < 8) return an_h2_break(h, id ? AN_H2_WRONG : AN_H2_SIZE);
      an_h2_leave(h, AN_H2_FINE); // what was asked until now still gets its answer
      return an_h2_spend(h, 5);
    default: return an_h2_spend(h, 1); // unknown ones are ignored
  }
}

static void an_h2_feed(an_h2 *h, const char *data, int len) {
  static const char greeting[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";
  const char *end = data + len;
  for (; h->start < 24 && data < end; data++)
    if (*data != greeting[h->start++]) { an_h2_break(h, AN_H2_WRONG); return; }
  while (data < end && !h->broken && !h->c->dead) {
    if (!h->have) h->frame_at = an_net_ms();
    int size = h->have < 9 ? 9 : 9 + (h->frame[0] << 16 | h->frame[1] << 8 | h->frame[2]);
    int n = size - h->have < end - data ? size - h->have : (int)(end - data);
    memcpy(h->frame + h->have, data, (size_t)n);
    h->have += n;
    data += n;
    if (h->have < size) return;
    if (size == 9 && (h->frame[0] || h->frame[1] || h->frame[2])) { // the head is here, now its body
      if ((h->frame[0] << 16 | h->frame[1] << 8 | h->frame[2]) > AN_H2_FRAME) { an_h2_break(h, AN_H2_SIZE); return; }
      continue;
    }
    if (!an_h2_got_frame(h)) return;
    h->have = 0;
  }
}

// ---------- The connection ----------

static int64_t an_h2_waiting(const an_h2 *h) { return h->out.len - h->out_at; }

static bool an_h2_start(an_http_conn *c) {
  an_h2 *h = calloc(1, sizeof *h);
  if (!h) return false;
  c->two = h;
  h->c = c;
  h->can_send = h->window = 65535;
  h->can_get = AN_H2_WINDOW_ALL;
  h->points = AN_H2_POINTS * 1000;
  h->points_at = an_net_ms();
  an_hpack_start(&h->reads);
  an_hpack_start(&h->writes);
  const uint32_t most = (uint32_t)c->server->limits.max_header_bytes, window = AN_H2_WINDOW;
  unsigned char all[18] = {0, 3, 0, 0, 0, AN_H2_STREAMS, 0, 4, (unsigned char)(window >> 24), (unsigned char)(window >> 16), (unsigned char)(window >> 8), (unsigned char)window,
                           0, 6, (unsigned char)(most >> 24), (unsigned char)(most >> 16), (unsigned char)(most >> 8), (unsigned char)most};
  an_h2_put_frame(h, AN_H2_SETTINGS, 0, 0, all, sizeof all);
  an_h2_put_numbers(h, AN_H2_UPDATE, 0, AN_H2_WINDOW_ALL - 65535, 0, 1);
  an_h2_send(h);
  return !c->dead;
}

static void an_h2_free(an_http_conn *c) { // only without streams
  an_h2 *h = c->two;
  an_hpack_free(&h->reads);
  an_hpack_free(&h->writes);
  an_grow_free(&h->out);
  an_grow_free(&h->block);
  free(h);
  c->two = NULL;
}

static void an_h2_read(an_http_conn *c) {
  an_h2 *h = c->two;
  an_http_server *s = c->server;
  for (int i = 0; i < 16 && !h->broken && !c->dead && an_h2_waiting(h) < AN_H2_WAITING; i++) {
    int n = an_conn_in(c, s->buffer, sizeof s->buffer);
    if (n == AN_NET_LATER) return;
    if (n <= 0) c->dead = true;
    else an_h2_feed(h, s->buffer, n);
  }
}

static int64_t an_h2_stream_deadline(const an_h2_stream *s) {
  const an_http_conn *c = &s->c;
  const an_http_limits *l = &c->server->limits;
  if (c->dead) return c->task ? INT64_MAX : 0;
  if (c->state == AN_CONN_READING) return c->since + l->body_ms + c->parser.body.len / 4;
  return s->blocked_at ? s->blocked_at + l->send_ms + s->total / 4 - s->blocked : INT64_MAX;
}

static int64_t an_h2_deadline(const an_h2 *h) {
  const an_http_conn *c = h->c;
  const an_http_limits *l = &c->server->limits;
  int64_t at = INT64_MAX;
  if (h->stuck_at) at = h->stuck_at + l->send_ms + h->stuck_total / 4;
  if (h->block_id && h->block_at + l->header_ms < at) at = h->block_at + l->header_ms;
  if (h->have && h->frame_at + l->body_ms < at) at = h->frame_at + l->body_ms;
  if (!h->count && !h->have && !h->block_id && !h->stuck_at && c->since + (c->answers ? l->idle_ms : l->header_ms) < at) at = c->since + (c->answers ? l->idle_ms : l->header_ms);
  return at;
}

static short an_h2_events(const an_http_conn *c, int64_t *until) {
  const an_h2 *h = c->two;
  int64_t next = c->dead ? INT64_MAX : an_h2_deadline(h);
  if ((c->dead || h->leaving) && !h->count) next = 0;
  for (const an_h2_stream *s = h->streams; s; s = s->next) {
    int64_t at = an_h2_stream_deadline(s);
    if (at < next) next = at;
  }
  if (h->leaving && !h->count && an_h2_waiting(h) && !c->dead) next = an_h2_deadline(h);
  if (next < *until) *until = next;
  return (short)((!h->broken && an_h2_waiting(h) < AN_H2_WAITING ? POLLIN : 0) | (an_h2_waiting(h) ? POLLOUT : 0));
}

// Ends what is too slow, and takes away what is over.
static void an_h2_sweep(an_h2 *h, int64_t now) {
  for (an_h2_stream *s = h->streams, *next; s; s = next) {
    next = s->next;
    an_http_conn *c = &s->c;
    if (h->c->dead) c->dead = s->reset = true;
    if (!c->dead && now >= an_h2_stream_deadline(s)) {
      if (c->state == AN_CONN_READING) an_http_reply_error(c->server, c, 408, "The request took too long");
      else an_h2_reset(s, AN_H2_CANCEL);
    }
    an_conn_count_memory(c->server, c);
    if (c->task) {
      if (c->dead) an_cancel(c->task->task); // nobody needs the answer
      continue;
    }
    if (!c->dead && !s->said_end) continue;
    if (!s->reset && !s->said_end) an_h2_reset(s, AN_H2_INTERNAL); // the visitor must see that it is not complete
    else if (!s->reset && !s->ended_in) an_h2_reset(s, AN_H2_FINE); // the rest of the request is not needed
    if (s->said_end) an_h2_earn(h, 5);
    an_h2_free_stream(s);
  }
}

// What the network has brought. True when nothing is left of the connection.
static bool an_h2_seen(an_http_conn *c, int64_t now, bool cut) {
  an_h2 *h = c->two;
  an_http_server *server = c->server;
  if (cut) c->dead = true;
  if (!c->dead && (c->seen & ~POLLOUT)) {
    if (h->broken || an_h2_waiting(h) >= AN_H2_WAITING) c->dead = c->seen & (POLLERR | POLLHUP | POLLNVAL);
    else an_h2_read(c);
  }
  if (!c->dead && server->stopping) an_h2_leave(h, AN_H2_FINE);
  an_h2_sweep(h, now);
  if (!c->dead) an_h2_send(h);
  if (!c->dead && now >= an_h2_deadline(h)) {
    if (h->count || h->stuck_at || h->have || h->block_id) c->dead = true;
    else an_h2_leave(h, AN_H2_FINE), an_h2_send(h);
  }
  int64_t memory = (int64_t)sizeof *h + h->out.room + h->block.room + h->reads.size + h->writes.size;
  server->memory += memory - c->memory;
  c->memory = memory;
  c->busy = h->count || h->have || h->block_id;
  if (h->count) return false;
  if (!c->dead && h->leaving && !an_h2_waiting(h)) { // closing at once could destroy the last answer
    an_conn_bye(c);
    c->state = AN_CONN_ENDING;
    c->since = now;
  }
  return c->dead;
}

#endif
