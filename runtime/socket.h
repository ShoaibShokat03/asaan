// WebSockets: socket "/chat" (message: string) allow user { open { } message { } close { } }. A part of web.h.
//
// The rules are those of RFC 6455. Each connection is one visit with its own task, which reads and runs the code of
// the program. Sending never waits: it writes what fits, and the rest waits in the memory of the connection. Who
// takes it too slowly loses the connection, so that one bad line cannot hold up the others.
#ifndef AN_SOCKET_H
#define AN_SOCKET_H

// more: where the inputs after the message are. They came once, with the address.
#define AN_SOCKET_WHO 64

typedef struct an_web_socket {
  an_head *(*user)(an_web_call *call); // who is it? NULL for `allow public`
  an_str *(*id)(an_head *user);        // the id of this user, as text
  void (*open)(an_head *user, void *const *more);  // or NULL
  void (*message)(an_head *user, const void *message, void *const *more);
  void (*close)(an_head *user, void *const *more); // or NULL
  bool bytes;                          // the message is `bytes`, not text
} an_web_socket;

struct an_seat;
typedef struct an_held { // the newest value with this name waits until the visitor has taken the others
  struct an_held *next;
  uint64_t number;
  int64_t len;
  int key_len;
  bool bytes;
  char data[];
} an_held;

typedef struct an_socket {
  struct an_socket *next, *before;
  an_web_call *call;        // only for its own task: after a mistake there, it is gone before this is
  const an_web_route *route;
  an_task *task;
  an_http_conn *conn;       // stays longer than this
  bool waiting;             // in an_socket_wait, so an_wake cannot break off another wait
  bool open;                // messages of others go here
  bool lost;                // the visitor is gone, or too slow
  bool said_close, heard_close;
  char *out;                // what the network did not take yet. Belongs to no visit
  int64_t out_at, out_len, out_room, moved; // moved: when it last took something
  char *in;                 // received, but not a whole frame yet. Belongs to this visit, like `text`
  int64_t in_len, in_room;
  char *text;               // the parts of a message until now
  int64_t text_len, text_room;
  bool in_text;             // a message has started
  int64_t heard, pinged, checked;
  int64_t tries;            // how many frames may come now, in thousandths
  int64_t tries_at;
  void *const *more;        // the inputs from the address
  uint64_t id;
  struct an_seat *seats;    // the rooms that it is in
  int room_count;
  bool wraps;               // connect(...) of a page: each message starts with a letter and its number
  bool back;                // it was here before, and knows the last message that it got
  bool gap;                 // but not everything after that is here any more
  uint64_t after;
  an_held *held;
  int64_t held_len;
  char who[AN_SOCKET_WHO];  // the id of the user
} an_socket;

static an_socket *an_sockets;
static uint64_t an_socket_birth; // of this website. After a new start the numbers of messages begin again
static int64_t an_socket_waiting; // bytes in all `out` together

static int64_t an_socket_most_bytes = 64 << 10; // the longest message from a visitor. See SOCKET_KB
static int an_socket_most_frames = 50;     // a visitor may send so many a second, and 4 times that at once. See SOCKET_MESSAGES
#define AN_SOCKET_MESSAGE an_socket_most_bytes
#define AN_SOCKET_OUT (1 << 20)            // so much can wait for one visitor
#define AN_SOCKET_OUT_ALL (128 << 20)      // and for all together
#define AN_SOCKET_FRAMES an_socket_most_frames
#define AN_SOCKET_PING 25000               // ask if the visitor is still there
#define AN_SOCKET_SILENT 60000             // no answer for so long: the connection ends
#define AN_SOCKET_CHECK 60000              // is the visitor still signed in, with the same rights?
#define AN_SOCKET_GOODBYE 5000

enum { AN_WS_MORE, AN_WS_TEXT, AN_WS_BYTES, AN_WS_CLOSE = 8, AN_WS_PING, AN_WS_PONG };

// ---------- Sending ----------

static void an_socket_unhold(an_socket *s);

// Writes what fits, without waiting.
static void an_socket_flush(an_socket *s) {
  while (!s->lost && s->out_at < s->out_len) {
    int n = an_conn_out(s->conn, s->out + s->out_at, s->out_len - s->out_at);
    if (n == AN_NET_LATER) return;
    if (n < 0) { s->lost = true; return; }
    s->out_at += n;
    an_socket_waiting -= n;
    s->moved = an_net_ms();
  }
  if (s->out_at < s->out_len) return;
  s->out_at = s->out_len = 0;
  if (s->out_room > 65536) free(s->out), s->out = NULL, s->out_room = 0; // a long message was sent
  if (s->held && !s->lost) an_socket_unhold(s);
}

static void an_socket_put(an_socket *s, const char *data, int64_t len) {
  int64_t waits = s->out_len - s->out_at;
  if (s->lost || s->said_close) return;
  // When much is waiting in all, only those who take their messages well can still get more.
  bool full = waits && (an_socket_waiting + len > AN_SOCKET_OUT_ALL || (an_socket_waiting > AN_SOCKET_OUT_ALL / 2 && waits + len > 65536));
  if (waits + len > AN_SOCKET_OUT + 16 || full) { s->lost = true; return; }
  if (s->out_len + len > s->out_room) {
    if (waits) memmove(s->out, s->out + s->out_at, (size_t)waits);
    s->out_at = 0, s->out_len = waits;
    if (waits + len > s->out_room) {
      int64_t room = waits + len > 2 * s->out_room ? waits + len + 256 : 2 * s->out_room;
      char *more = an_shared_realloc(s->out, (size_t)room); // others write here too
      if (!more) { s->lost = true; return; }
      s->out = more;
      s->out_room = room;
    }
  }
  if (!waits) s->moved = an_net_ms();
  memcpy(s->out + s->out_len, data, (size_t)len);
  s->out_len += len;
  an_socket_waiting += len;
}

// The start of a frame: 2 to 10 bytes. A server does not mask.
static int an_socket_head(unsigned char head[10], int kind, int64_t len) {
  int n = 2, more = len < 126 ? 0 : len < 65536 ? 2 : 8;
  head[0] = (unsigned char)(0x80 | kind);
  head[1] = (unsigned char)(!more ? len : more == 2 ? 126 : 127);
  while (more--) head[n++] = (unsigned char)((uint64_t)len >> 8 * more);
  return n;
}

static void an_socket_frame_in(an_socket *s, int kind, const char *start, int start_len, const char *data, int64_t len) {
  unsigned char head[10];
  int n = an_socket_head(head, kind, start_len + len);
  if (s->out_len - s->out_at + n + start_len + len > AN_SOCKET_OUT) s->lost = true; // all of it or nothing
  an_socket_put(s, (const char *)head, n);
  if (start_len) an_socket_put(s, start, start_len);
  if (len) an_socket_put(s, data, len);
}

static void an_socket_frame(an_socket *s, int kind, const char *data, int64_t len) {
  an_socket_frame_in(s, kind, NULL, 0, data, len);
  an_socket_flush(s);
}

// One message of the program. number: 0 for a message that is only for this visitor.
static void an_socket_message_out(an_socket *s, uint64_t number, an_view text, bool bytes) {
  char start[32];
  int n = s->wraps ? snprintf(start, sizeof start, "m%llu\n", (unsigned long long)number) : 0;
  an_socket_frame_in(s, bytes ? AN_WS_BYTES : AN_WS_TEXT, start, n, text.data, text.len);
}

// Tells connect(...) in a page something: h the start, x messages were lost, d everything old is sent.
static void an_socket_say(an_socket *s, const char *what) { if (s->wraps && !s->said_close && !s->lost) an_socket_frame(s, AN_WS_TEXT, what, (int64_t)strlen(what)); }

static void an_socket_unhold(an_socket *s) {
  while (s->held) {
    an_held *h = s->held;
    s->held = h->next;
    an_socket_message_out(s, h->number, (an_view){h->data + h->key_len, h->len}, h->bytes);
    free(h);
  }
  s->held_len = 0;
  an_socket_flush(s);
}

static bool an_socket_hold(an_socket *s, uint64_t number, an_view text, bool bytes, an_view key) {
  an_held **at = &s->held;
  for (; *at; at = &(*at)->next) {
    an_held *old = *at;
    if (old->key_len != key.len || memcmp(old->data, key.data, (size_t)key.len)) continue;
    *at = old->next;
    s->held_len -= old->len;
    free(old);
    break;
  }
  if (s->held_len + text.len > AN_SOCKET_OUT / 2) return false;
  an_held *h = an_shared_realloc(NULL, sizeof *h + (size_t)(key.len + text.len));
  if (!h) return false;
  *h = (an_held){.number = number, .len = text.len, .key_len = (int)key.len, .bytes = bytes};
  memcpy(h->data, key.data, (size_t)key.len);
  if (text.len) memcpy(h->data + key.len, text.data, (size_t)text.len);
  while (*at) at = &(*at)->next;
  *at = h;
  s->held_len += text.len;
  return true;
}

// A message for one of the rooms of this connection.
static void an_socket_give(an_socket *s, uint64_t number, an_view text, bool bytes, an_view key) {
  if (!s->open || s->said_close || s->lost) return;
  if (!key.len || s->out_len == s->out_at || !an_socket_hold(s, number, text, bytes, key)) {
    an_socket_message_out(s, number, text, bytes);
    an_socket_flush(s);
  }
  if (s->waiting && (s->lost || s->out_len > s->out_at)) an_wake(s->task); // to wait for the network, or to end
}

// Says goodbye once. After this nothing else can be sent.
static void an_socket_goodbye(an_socket *s, int code, const char *why, int64_t len) {
  char b[125];
  if (s->said_close || s->lost) return;
  if (len > 123) for (len = 123; len && !an_utf8_ok(why, len);) len--;
  b[0] = (char)(code >> 8), b[1] = (char)code;
  if (len > 0) memcpy(b + 2, why, (size_t)len);
  an_socket_frame(s, AN_WS_CLOSE, b, code ? len + 2 : 0);
  s->said_close = true;
}

static void an_socket_end(an_socket *s, int code, const char *why) { an_socket_goodbye(s, code, why, (int64_t)strlen(why)); }

// ---------- send(...) and sendAll(...) ----------

static void an_socket_text_ok(const an_str *text, int line) {
  if (text->len > AN_SOCKET_OUT - 16) an_stop(line, "This message is too long. A message of a socket can have at most 1 MB");
}

static void an_server_socket_send(const an_str *text, bool bytes, int line) {
  an_socket *s = an_web_now->socket;
  an_socket_text_ok(text, line);
  if (!s || s->said_close) return;
  an_socket_message_out(s, 0, an_str_view(text), bytes);
  an_socket_flush(s);
}

#include "socket_rooms.h"

// ---------- The handshake ----------

static bool an_socket_has(const an_http_request *r, const char *name, const char *word) {
  for (int i = 0; i < r->parser->count; i++) {
    an_view rest, part;
    if (!an_view_is(an_http_header_name(r->parser, i), name)) continue;
    for (rest = an_http_header_value(r->parser, i); an_view_next(&rest, ',', &part);)
      if (an_view_is(an_view_trim(part), word)) return true;
  }
  return false;
}

// Does this visitor ask for a WebSocket?
static bool an_socket_asked(const an_http_request *r) { return r->method.len == 3 && !memcmp(r->method.data, "GET", 3) && an_socket_has(r, "upgrade", "websocket"); }

// For an address that is only a socket.
static bool an_socket_is_at(const an_web_site *site, const an_http_request *r) {
  for (int i = 0; i < site->count; i++) if (site->routes[i].socket && an_web_matches(&site->routes[i], an_str_view(r->path))) return true;
  return false;
}

static an_view an_socket_header(const an_http_request *r, const char *name) { // empty when it is there twice
  an_view found = {0};
  int count = 0;
  for (int i = 0; i < r->parser->count; i++)
    if (an_view_is(an_http_header_name(r->parser, i), name)) found = an_view_trim(an_http_header_value(r->parser, i)), count++;
  return count == 1 ? found : (an_view){0};
}

// The answer to the key shows that this server knows WebSockets. It is no secret.
static bool an_socket_accept(an_view key, char out[AN_BASE64_SIZE(20) + 2]) {
  static const char fixed[] = "258EAFA5-E914-47DA-95CA-C5AB0DC85B11";
  unsigned char hash[20], bytes[16];
  char b[24 + sizeof fixed];
  if (key.len != 24 || key.data[22] != '=' || key.data[23] != '=' || !an_from_base64(key.data, 22, false, bytes, sizeof bytes)) return false;
  memcpy(b, key.data, 24);
  memcpy(b + 24, fixed, sizeof fixed - 1);
  if (AN_SYS(an_cng_hash((BCRYPT_ALG_HANDLE)(ULONG_PTR)0x31, NULL, 0, (PUCHAR)b, 24 + sizeof fixed - 1, hash, sizeof hash), -1)) return false; // SHA-1
  an_to_base64(hash, sizeof hash, false, out);
  memcpy(out + AN_BASE64_SIZE(20), "=", 2);
  return true;
}

// Everything that can be wrong is found before the connection changes, so the visitor still gets a normal answer.
static bool an_socket_start(an_web_call *c) {
  const an_http_request *r = c->request;
  an_http_response *out = c->response;
  char accept[AN_BASE64_SIZE(20) + 2];
  an_view host;
  if (!an_socket_asked(r) || !an_socket_has(r, "connection", "upgrade") || r->body.len || !out->conn || out->conn->parser.old_version || !an_http_header(r, "host", &host)) return an_web_refuse(c, 400, "This is not a correct request for a WebSocket"), false;
  if (!an_view_is(an_socket_header(r, "sec-websocket-version"), "13")) {
    an_http_set_header(out, an_view_of("Sec-WebSocket-Version"), an_view_of("13"));
    return an_web_refuse(c, 426, "Use version 13 of WebSocket"), false;
  }
  if (!an_socket_accept(an_socket_header(r, "sec-websocket-key"), accept)) return an_web_refuse(c, 400, "The key of this WebSocket is not correct"), false;
  if (!an_web_hold(c)) return false;
  an_bytes head = {0};
  an_grow_add(&head, "HTTP/1.1 101 Switching Protocols\r\n", 34);
  an_http_put_header(&head, "Upgrade", "websocket");
  an_http_put_header(&head, "Connection", "Upgrade");
  an_http_put_header(&head, "Sec-WebSocket-Accept", accept);
  if (an_socket_has(r, "sec-websocket-protocol", "asaan-1")) an_http_put_header(&head, "Sec-WebSocket-Protocol", "asaan-1");
  for (int i = 0; i < out->headers.count; i++) { // such as a new cookie of the login
    an_grow_add(&head, out->headers.items[i].name->data, out->headers.items[i].name->len);
    an_grow_add(&head, ": ", 2);
    an_grow_add(&head, out->headers.items[i].value->data, out->headers.items[i].value->len);
    an_grow_add(&head, "\r\n", 2);
  }
  if (!an_grow_add(&head, "\r\n", 2)) an_stop(0, "There is not enough memory");
  an_http_conn *conn = out->conn;
  conn->streaming = true; // from here on the connection is ours
  conn->chunked = conn->keep = false;
  conn->stream_left = -1;
  out->status = 101;
  bool ok = an_conn_put(conn, head.data, head.len);
  an_grow_free(&head);
  return ok;
}

// ---------- Receiving ----------

static char *an_socket_room(char *old, int64_t *room, int64_t want) {
  if (want <= *room) return old;
  int64_t more = want > 2 * *room ? want + 512 : 2 * *room;
  char *p = realloc(old, (size_t)more);
  if (!p) an_stop(0, "There is not enough memory");
  *room = more;
  return p;
}

// Runs one part of the program. False when it failed; then the visitor hears goodbye.
static bool an_socket_worked(an_socket *s) {
  an_time_limit(0);
  s->heard = an_net_ms(); // nobody was listening meanwhile
  if (!an_failure) return true;
  bool is_public = an_failure_public;
  int line = an_failure_line;
  an_str *m = an_take_failure();
  if (is_public) an_socket_goodbye(s, 1008, m->data, m->len);
  else {
    char b[160];
    an_web_note(b, an_web_log_mistake(s->call->request, line, m->data, m->len));
    an_socket_end(s, 1011, b);
  }
  an_release(m);
  return false;
}

// Is it still the same visitor, with the same rights? Someone can sign out, or lose a role, while the line is open.
static void an_socket_check(an_socket *s, an_head **user) {
  an_web_call *c = s->call;
  int64_t now = an_net_ms();
  if (!*user || now - s->checked < AN_SOCKET_CHECK || s->said_close) return;
  s->checked = now;
  free(c->login); // so that nothing remembered is used
  c->login = NULL;
  an_time_limit(an_web_server->limits.work.time_ms);
  an_head *again = c->route->socket->user(c);
  if (again) {
    an_drop(*user);
    *user = again;
  }
  if (!an_socket_worked(s) || again) return;
  an_socket_end(s, 1008, *c->problem ? c->problem : "Please sign in first");
}

// One whole message from the visitor. It must fit the input of the socket.
static void an_socket_message(an_socket *s, an_head **user) {
  an_web_call *c = s->call;
  const an_web_input *in = &c->route->inputs[0];
  _Alignas(16) char place[32] = {0};
  bool ok = true;
  s->in_text = false;
  if (!c->route->socket->bytes && !an_utf8_ok(s->text ? s->text : "", s->text_len)) return an_socket_end(s, 1007, "The message is not UTF-8 text");
  int wait = an_web_over_limit(c, (int)(c->route - c->site->routes));
  if (wait) return an_socket_end(s, 1008, "Too many messages. Try again later");
  an_socket_check(s, user);
  if (s->said_close || s->lost) return;
  if (in->type->kind == AN_TEXT) {
    an_str *text = an_new_text(s->text_len);
    if (s->text_len) memcpy(text->data, s->text, (size_t)s->text_len);
    *(an_str **)place = text;
  } else {
    an_json json;
    an_json_error e;
    if (!an_json_parse_bytes(s->text ? s->text : "", s->text_len, NULL, &json, &e)) return an_socket_end(s, 1008, "The message is not correct JSON");
    an_step step = {NULL, in->name, (int64_t)strlen(in->name), 0};
    an_read_exact = true;
    ok = an_read_value(in->type, &json, place, &step, 0);
    an_read_exact = false;
    an_json_free(&json);
    if (!ok) {
      an_str *m = an_take_failure();
      an_socket_goodbye(s, 1008, m->data, m->len);
      an_release(m);
      return;
    }
  }
  ok = an_web_rules_ok(c, in, place);
  if (ok) {
    an_time_limit(an_web_server->limits.work.time_ms);
    c->route->socket->message(*user, place, s->more);
    an_socket_worked(s);
  } else an_socket_goodbye(s, 1008, c->mistake_text.data, c->mistake_text.len);
  if (in->type->kind == AN_TEXT) an_release(*(an_str **)place);
  else an_drop(*(void **)place);
}

static void an_socket_heard_close(an_socket *s, const char *data, int64_t len) {
  int code = len >= 2 ? (unsigned char)data[0] << 8 | (unsigned char)data[1] : 0;
  s->heard_close = true;
  bool known = !len || (code >= 1000 && code <= 1014 && code != 1004 && code != 1005 && code != 1006) || (code >= 3000 && code <= 4999);
  if (!known) an_socket_end(s, 1002, "");
  else if (len > 2 && !an_utf8_ok(data + 2, len - 2)) an_socket_end(s, 1007, "");
  else an_socket_goodbye(s, code, NULL, 0); // the same number back
}

// Takes the whole frames out of `in`. Stops at the first mistake of the visitor, as the rules say.
static void an_socket_read_frames(an_socket *s, an_head **user) {
  int64_t at = 0;
  while (!s->said_close && !s->lost && !s->heard_close) {
    int64_t now = an_net_ms(), full = 4000LL * AN_SOCKET_FRAMES;
    s->tries += (now - s->tries_at) * AN_SOCKET_FRAMES;
    s->tries_at = now;
    if (s->tries > full) s->tries = full;
    const unsigned char *f = (unsigned char *)s->in + at;
    int64_t have = s->in_len - at, len;
    if (have < 2) break;
    int kind = f[0] & 15, more = (f[1] & 127) == 126 ? 2 : (f[1] & 127) == 127 ? 8 : 0, head = 2 + more + 4;
    bool last = f[0] & 128, control = kind >= 8;
    if (f[0] & 0x70 || (kind > 2 && kind < 8) || kind > 10) return an_socket_end(s, 1002, "This kind of message is not known");
    if (!(f[1] & 128)) return an_socket_end(s, 1002, "A visitor must mask its messages");
    if (control && (!last || more)) return an_socket_end(s, 1002, "This control message is too long");
    if (!control && s->in_text != (kind == AN_WS_MORE)) return an_socket_end(s, 1002, "The parts of a message are in the wrong order");
    if (kind == (s->route->socket->bytes ? AN_WS_TEXT : AN_WS_BYTES)) return an_socket_end(s, 1003, s->route->socket->bytes ? "This address only takes bytes" : "This address only takes text");
    if (have < head) break;
    uint64_t size = f[1] & 127;
    if (more) size = 0;
    for (int i = 0; i < more; i++) size = size << 8 | f[2 + i];
    if ((more == 2 && size < 126) || (more == 8 && size < 65536)) return an_socket_end(s, 1002, "The length of this message is not correct");
    if (size > (uint64_t)AN_SOCKET_MESSAGE || (!control && s->text_len * s->in_text + (int64_t)size > AN_SOCKET_MESSAGE)) return an_socket_end(s, 1009, "The message is too long");
    len = (int64_t)size;
    if (have < head + len) break;
    if (s->tries < 1000) break; // the rest waits, and then the visitor waits too
    s->tries -= 1000;
    char *data = s->in + at + head;
    for (int64_t i = 0; i < len; i++) data[i] ^= (char)f[head - 4 + (i & 3)];
    at += head + len;
    if (kind == AN_WS_CLOSE) {
      if (len == 1) return an_socket_end(s, 1002, "");
      an_socket_heard_close(s, data, len);
    } else if (kind == AN_WS_PING) an_socket_frame(s, AN_WS_PONG, data, len);
    else if (!control) {
      if (kind != AN_WS_MORE) s->in_text = true, s->text_len = 0;
      s->text = an_socket_room(s->text, &s->text_room, s->text_len + len);
      if (len) memcpy(s->text + s->text_len, data, (size_t)len);
      s->text_len += len;
      if (last) an_socket_message(s, user);
    }
  }
  if (!at) return;
  s->heard = an_net_ms(); // also when these came earlier, and had to wait
  s->in_len -= at;
  memmove(s->in, s->in + at, (size_t)s->in_len);
}

// Waits for the visitor, the network, or another connection that has a message for this one.
static int an_socket_wait(an_socket *s, int events, int64_t until) {
  int seen = 0;
  if ((events & POLLIN) && an_conn_has(s->conn)) return POLLIN;
  s->waiting = true;
  if (events) seen = an_wait_net(s->conn->net, events, until);
  else an_park(until, true);
  s->waiting = false;
  return seen;
}

// Gets what has come. False when nothing more will come.
static bool an_socket_read(an_socket *s) {
  char *b = an_web_server->buffer;
  int n = an_conn_in(s->conn, b, sizeof an_web_server->buffer);
  if (n == AN_NET_LATER) return true;
  if (n <= 0) return false;
  s->heard = an_net_ms();
  s->in = an_socket_room(s->in, &s->in_room, s->in_len + n);
  memcpy(s->in + s->in_len, b, (size_t)n);
  s->in_len += n;
  return true;
}

static void an_socket_loop(an_socket *s, an_head **user) {
  while (!s->said_close && !s->lost) {
    if (an_paused() && !an_pause_may_look(s->call->request)) return an_socket_end(s, 1012, "The website is paused. Try again soon");
    an_socket_read_frames(s, user);
    an_socket_flush(s);
    if (s->said_close || s->lost) return;
    int64_t now = an_net_ms();
    if (an_web_server->stopping) return an_socket_end(s, 1001, "The website stops. Try again soon");
    if (*user && now - s->checked >= AN_SOCKET_CHECK) { an_socket_check(s, user); continue; } // also when only pings come
    if (now - s->heard >= AN_SOCKET_SILENT || (s->out_len > s->out_at && now - s->moved >= an_web_server->limits.send_ms)) { s->lost = true; return; }
    if (now - s->heard >= AN_SOCKET_PING && now - s->pinged >= AN_SOCKET_PING) {
      s->pinged = now;
      an_socket_frame(s, AN_WS_PING, "", 0);
      an_socket_check(s, user);
      continue;
    }
    bool full = s->in_len >= AN_SOCKET_MESSAGE + 14; // too many frames at once: these have to wait first
    int events = (full ? 0 : POLLIN) | (s->out_len > s->out_at ? POLLOUT : 0);
    bool slow = s->tries < 1000 && s->in_len; // also stops reading, so that the visitor cannot fill the memory
    int seen = an_socket_wait(s, slow ? 0 : events, now + (slow ? 1000 / AN_SOCKET_FRAMES : 500));
    if ((seen & ~POLLOUT) && !an_socket_read(s)) s->lost = true;
  }
}

// ---------- One connection ----------

static void an_socket_free(void *data) {
  an_socket *s = data;
  if (!s->said_close && !s->lost) an_socket_end(s, 1011, "Something went wrong"); // a mistake stopped the program here
  an_room_leave_all(s);
  for (an_held *h = s->held, *next; h; h = next) next = h->next, free(h);
  if (s->next) s->next->before = s->before;
  if (s->before) s->before->next = s->next;
  else an_sockets = s->next;
  an_socket_waiting -= s->out_len - s->out_at;
  free(s->out);
  free(s->in);
  free(s->text);
  free(s);
}

// For connect(...) in a page: which website is this, and what was the last message that the page got before?
static void an_socket_hello(an_socket *s) {
  const an_http_request *r = s->call->request;
  char b[48];
  if (!(s->wraps = an_socket_has(r, "sec-websocket-protocol", "asaan-1"))) return;
  if (!an_socket_birth) {
    if (an_cores) memcpy(&an_socket_birth, an_cores->key, sizeof an_socket_birth), an_socket_birth ^= (uint64_t)an_cores->began;
    else if (!an_random(&an_socket_birth, sizeof an_socket_birth)) an_socket_birth = (uint64_t)an_net_ms();
    an_socket_birth |= 1;
  }
  an_view rest = an_socket_header(r, "sec-websocket-protocol"), part;
  while (an_view_next(&rest, ',', &part)) {
    unsigned long long birth, after;
    part = an_view_trim(part);
    if (part.len > 60 || part.len < 12 || memcmp(part.data, "asaan-after-", 12)) continue;
    snprintf(b, sizeof b, "%.*s", (int)part.len - 12, part.data + 12);
    if (sscanf(b, "%llx-%llu", &birth, &after) != 2) continue;
    if (birth == an_socket_birth) s->back = true, s->after = after; else s->gap = true;
  }
  snprintf(b, sizeof b, "h%llx", (unsigned long long)an_socket_birth);
  an_socket_say(s, b);
  if (s->gap) an_socket_say(s, "x");
}

// The compiler calls this for a visit to a socket. Returns when the connection has ended.
// It got `user`, and gives it back in the end. NULL for `allow public`.
static void an_socket_serve(an_web_call *c, an_head *user, void *const *more) {
  const an_web_socket *w = c->route->socket;
  if (!an_socket_start(c)) {
    if (user) an_drop(user);
    return;
  }
  an_http_conn *conn = c->response->conn;
  an_socket *s = an_shared_realloc(NULL, sizeof *s); // others send to it
  if (!s) an_stop(0, "There is not enough memory");
  int64_t now = an_net_ms();
  *s = (an_socket){.next = an_sockets, .call = c, .route = c->route, .task = an_task_now, .conn = conn, .heard = now, .pinged = now, .checked = now, .tries = 4000LL * AN_SOCKET_FRAMES, .tries_at = now, .more = more, .id = (uint64_t)an_core << 48 | ++an_socket_ids};
  if (user) {
    an_str *id = w->id(user);
    snprintf(s->who, sizeof s->who, "%.*s", (int)id->len, id->data);
    an_release(id);
  }
  if (s->next) s->next->before = s;
  an_sockets = s;
  c->socket = s;
  an_end *end = an_on_end(an_socket_free, s);
  if (!end) { an_socket_free(s); an_stop(0, "There is not enough memory"); }
  if (conn->input_len) { // came together with the request
    s->in = an_socket_room(NULL, &s->in_room, conn->input_len);
    memcpy(s->in, conn->input + conn->input_at, (size_t)conn->input_len);
    s->in_len = conn->input_len;
    free(conn->input);
    conn->input = NULL;
    conn->input_at = conn->input_len = 0;
  }
  s->open = true;
  an_socket_hello(s);
  an_room_join(s, an_view_of("a"));
  if (user) {
    char b[AN_SOCKET_WHO + 1];
    snprintf(b, sizeof b, "u%s", s->who);
    an_room_join(s, (an_view){b, (int64_t)strlen(b)});
  }
  an_time_limit(an_web_server->limits.work.time_ms);
  if (w->open) w->open(user, more);
  s->back = false; // a room that it joins later is a new one
  an_socket_say(s, "d");
  if (an_socket_worked(s)) an_socket_loop(s, &user);
  s->open = false; // messages of others do not go here any more
  an_room_leave_all(s);
  if (w->close) {
    an_time_limit(an_web_server->limits.work.time_ms);
    w->close(user, more);
    an_socket_worked(s);
  }
  // Goodbye on both sides, but not for ever.
  for (int64_t until = an_net_ms() + AN_SOCKET_GOODBYE; !s->lost && an_net_ms() < until;) {
    bool sending = s->out_len > s->out_at;
    if (!sending && s->heard_close) break;
    int seen = an_socket_wait(s, POLLIN | (sending ? POLLOUT : 0), until);
    s->in_len = 0;
    if ((seen & ~POLLOUT) && !an_socket_read(s)) break;
    for (int64_t i = 0; i + 1 < s->in_len && !s->heard_close; i++) s->heard_close = (unsigned char)s->in[i] == 0x88 && (s->in[i + 1] & 128);
    an_socket_flush(s);
  }
  if (s->lost) conn->dead = true;
  if (user) an_drop(user);
  c->socket = NULL;
  an_end_done(end, true);
}

#endif
