// TCP and UDP for the file runtime/net.an, which is `asaan/net`. A program only sees the numbers of its connections.
#ifndef AN_SOCK_H
#define AN_SOCK_H
#include "fetch.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_SOCK_MOST 10000

// An encrypted connection. Whoever uses it last frees it, because it can be closed while a task waits for it.
typedef struct {
  an_fetch_conn *c;
  int users;
  bool closed, reading, writing;
  bool broken, lost; // while reading, and while writing
} an_sock_safe;

typedef struct {
  an_net net;
  an_sock_safe *safe; // NULL: not encrypted
  uint32_t turn; // how often this place was used: an old number does not reach a newer connection
  bool open, quick; // quick: UDP
  int port;
  char from[72]; // the other side
} an_sock;

static struct { an_sock *all; int count; } an_socks;

static an_str *an_sock_made(const char *data, int64_t len) {
  an_str *s = an_new_text(len);
  memcpy(s->data, data, (size_t)len);
  return s;
}

// A text of Asaan has no 0 at its end, and the system wants one
static const char *an_sock_plain(const an_str *s, char out[256]) {
  int64_t n = s->len < 255 ? s->len : 255;
  memcpy(out, s->data, (size_t)n);
  out[n] = 0;
  return out;
}

static void an_sock_fail(const char *message, int line) { an_fail(an_from_c(message), false, line); }

static int64_t an_sock_add(an_net net, int port, bool quick, const char *from, int line) {
  int at = 0;
  while (at < an_socks.count && an_socks.all[at].open) at++;
  if (at == an_socks.count) {
    int count = at ? at * 2 : 16;
    an_sock *more = at < AN_SOCK_MOST ? an_shared_realloc(an_socks.all, (size_t)count * sizeof *more) : NULL;
    if (!more) return an_net_close(net), an_sock_fail("Too many connections are open. Close those that are not needed: connection.close()", line), 0;
    memset(more + at, 0, (size_t)(count - at) * sizeof *more);
    an_socks.all = more;
    an_socks.count = count;
  }
  an_sock *s = &an_socks.all[at];
  *s = (an_sock){.net = net, .turn = s->turn + 1, .open = true, .quick = quick, .port = port};
  snprintf(s->from, sizeof s->from, "%s", from);
  return (int64_t)s->turn << 20 | at;
}

static void an_sock_safe_free(an_sock_safe *t) {
  an_fetch_close(t->c);
  free(t);
}

// NULL when it is closed. The place can move while a task waits, so it is asked for again after each wait.
static an_sock *an_sock_of(int64_t id) {
  int64_t at = id & 0xFFFFF;
  an_sock *s = at < an_socks.count ? &an_socks.all[at] : NULL;
  return s && s->open && s->turn == (uint32_t)(id >> 20) ? s : NULL;
}

static void an_sock_close(int64_t id) {
  an_sock *s = an_sock_of(id);
  if (!s) return;
  s->open = false;
  for (int i = 0; i < an_loop.net_count; i++) // a task that waits for it goes on, and sees that it is closed
    if (an_loop.nets[i]->net == s->net) an_wake(an_loop.nets[i]);
  if (!s->safe) return an_net_close(s->net);
  s->safe->closed = true;
  shutdown(s->net, 2); // nothing more in both directions. The number of the socket stays taken until nobody uses it
  if (!s->safe->users) an_sock_safe_free(s->safe);
}

static int64_t an_sock_until(int64_t seconds) { return seconds > 0 && seconds < 1000000000 ? an_net_ms() + seconds * 1000 : INT64_MAX; }

// Waits. False: closed or too late, and the failure is set.
static bool an_sock_wait(int64_t id, int events, int64_t until, int line) {
  an_sock *s = an_sock_of(id);
  if (s && !an_wait_net(s->net, events, until) && an_sock_of(id) && an_net_ms() >= until) return an_sock_fail("The other side took too long", line), false;
  if (!an_sock_of(id)) return an_sock_fail("This connection is closed", line), false;
  return true;
}

// A task that is stopped while it connects gives the socket back, see an_fetch_close.
static bool an_sock_find(an_fetch_conn *c, const an_str *host, int64_t port, int line) {
  bool ok = host->len > 0 && host->len < 254 && port > 0 && port < 65536;
  for (int i = 0; ok && i < host->len; i++) ok = (unsigned char)host->data[i] > 32 && (unsigned char)host->data[i] < 127;
  if (!ok) return an_sock_fail(port > 0 && port < 65536 ? "The name of the other computer is not correct" : "The port must be from 1 to 65535", line), false;
  for (int i = 0; i < host->len; i++) c->host[i] = (unsigned char)host->data[i];
  c->net = AN_NO_NET;
  c->port = (int)port;
  return true;
}

static int64_t an_sock_connect(an_str *host, int64_t port, int64_t seconds, bool safe, int line) {
  if (!an_net_start()) return an_sock_fail("The network does not work on this computer", line), 0;
  an_fetch_conn *c = calloc(1, sizeof *c);
  an_fetch_error e = {0};
  if (!c) return an_sock_fail(AN_FETCH_NO_MEMORY, line), 0;
  if (!an_sock_find(c, host, port, line)) return free(c), 0;
  if (!(c->close = an_on_end(an_fetch_close, c))) return free(c), an_sock_fail(AN_FETCH_NO_MEMORY, line), 0;
  char name[256];
  an_sock_plain(host, name);
  int64_t until = an_net_ms() + (seconds > 0 && seconds < 100000 ? seconds : 30) * 1000;
  c->tls = safe;
  bool ok = an_fetch_connect(c, false, until, &e) && (!safe || an_fetch_greet(c, until, &e));
  an_net net = c->net;
  if (ok && safe) {
    an_sock_safe *t = calloc(1, sizeof *t);
    if (!t) return an_end_done(c->close, true), an_sock_fail(AN_FETCH_NO_MEMORY, line), 0;
    c->extra = c->in_len; // what came with the greeting is not decoded yet
    t->c = c;
    an_end_done(c->close, false);
    int64_t id = an_sock_add(net, (int)port, false, name, line);
    if (id) an_sock_of(id)->safe = t;
    else c->net = AN_NO_NET, an_sock_safe_free(t); // an_sock_add closed it
    return id;
  }
  if (ok) c->net = AN_NO_NET;
  an_end_done(c->close, true);
  if (!ok) return an_sock_fail(e.message, line), 0;
  return an_sock_add(net, (int)port, false, name, line);
}

static void an_sock_leave(an_sock_safe *t) {
  if (!--t->users && t->closed) an_sock_safe_free(t);
}
static void an_sock_read_end(void *data) { ((an_sock_safe *)data)->reading = false, an_sock_leave(data); }
static void an_sock_write_end(void *data) { ((an_sock_safe *)data)->writing = false, an_sock_leave(data); }

static an_str *an_sock_read_safe(an_sock_safe *t, int64_t until, int line) {
  if (t->reading) return an_sock_fail("Another task already reads from this connection", line), NULL;
  if (t->broken) return an_sock_fail("The connection broke", line), NULL;
  an_end *end = an_on_end(an_sock_read_end, t);
  if (!end) return an_sock_fail(AN_FETCH_NO_MEMORY, line), NULL;
  t->users++;
  t->reading = t->broken = true; // when this task is stopped while it waits, half a record can be lost
  int n = an_fetch_read(t->c, until);
  t->broken = n < 0 && n != -2;
  if (n == -2) t->c->extra = t->c->in_len; // the start of a record. The rest comes later
  bool closed = t->closed;
  an_str *data = n >= 0 && !closed ? an_sock_made(t->c->plain, n) : NULL;
  an_end_done(end, true);
  if (!data) an_sock_fail(closed ? "This connection is closed" : n == -2 ? "The other side took too long" : "The connection broke", line);
  return data;
}

static void an_sock_write_safe(int64_t id, an_str *data, int line) {
  an_sock *s;
  while ((s = an_sock_of(id)) && s->safe->writing) an_sleep(5); // two messages at the same time would mix
  if (!s) return an_sock_fail("This connection is closed", line);
  an_sock_safe *t = s->safe;
  an_end *end = t->lost ? NULL : an_on_end(an_sock_write_end, t);
  if (!end) return an_sock_fail(t->lost ? "The connection broke" : AN_FETCH_NO_MEMORY, line);
  t->users++;
  t->writing = true;
  bool ok = false;
  t->lost = true; // when this task is stopped in the middle, half a message is out
  for (int64_t at = 0;;) {
    int64_t n = data->len - at > 65536 ? 65536 : data->len - at;
    if ((ok = !n) || !an_fetch_send(t->c, data->data + at, n, an_net_ms() + 30000)) break;
    at += n;
    an_give_way();
  }
  bool closed = t->closed;
  t->lost = !ok;
  an_end_done(end, true);
  if (!ok) an_sock_fail(closed ? "This connection is closed" : "The connection broke", line);
}

// Some bytes, as soon as there are any. Empty: the other side has ended the connection.
static an_str *an_sock_read(int64_t id, int64_t seconds, int line) {
  int64_t until = an_sock_until(seconds);
  char b[16384];
  for (;;) {
    an_sock *s = an_sock_of(id);
    if (!s) return an_sock_fail("This connection is closed", line), NULL;
    if (s->safe) return an_sock_read_safe(s->safe, until, line);
    int n = an_net_read(s->net, b, sizeof b);
    if (n >= 0) return an_sock_made(b, n);
    if (n != AN_NET_LATER) return an_sock_fail("The connection broke", line), NULL;
    if (!an_sock_wait(id, POLLIN, until, line)) return NULL;
  }
}

static void an_sock_write(int64_t id, an_str *data, int line) {
  if (an_sock_of(id) && an_sock_of(id)->safe) return an_sock_write_safe(id, data, line);
  int64_t until = an_net_ms() + 30000, at = 0;
  while (at < data->len) {
    an_sock *s = an_sock_of(id);
    if (!s) return an_sock_fail("This connection is closed", line);
    int n = an_net_write(s->net, data->data + at, data->len - at);
    if (n > 0) at += n, until = an_net_ms() + 30000, an_give_way();
    else if (n != AN_NET_LATER) return an_sock_fail("The connection broke", line);
    else if (!an_sock_wait(id, POLLOUT, until, line)) return;
  }
}

static int64_t an_sock_listen(int64_t port, an_str *address, int line) {
  const char *reason = NULL;
  int own = port < 0 || port > 65535 ? -1 : (int)port;
  char place[256];
  an_net s = an_net_listen(an_sock_plain(address, place), &own, &reason);
  if (s == AN_NO_NET) return an_sock_fail(reason, line), 0;
  return an_sock_add(s, own, false, place, line);
}

static int64_t an_sock_port(int64_t id) { return an_sock_of(id) ? an_sock_of(id)->port : 0; }
static an_str *an_sock_from(int64_t id) { return an_from_c(an_sock_of(id) ? an_sock_of(id)->from : ""); }

static int64_t an_sock_accept(int64_t id, int64_t seconds, int line) {
  int64_t until = an_sock_until(seconds);
  for (an_sock *s; (s = an_sock_of(id));) {
    char address[46];
    an_net net = an_net_accept(s->net, address);
    if (net != AN_NO_NET) return an_sock_add(net, s->port, false, address, line);
    if (!an_sock_wait(id, POLLIN, until, line)) return 0;
  }
  return an_sock_fail("This server is closed", line), 0;
}

// ---------- Bytes ----------

static an_str *an_sock_joined(an_str *a, an_str *b) {
  char *all = an_get((size_t)(a->len + b->len + 1));
  memcpy(all, a->data, (size_t)a->len);
  memcpy(all + a->len, b->data, (size_t)b->len);
  an_str *made = an_sock_made(all, a->len + b->len);
  free(all);
  return made;
}

static an_maybe_int an_sock_line_end(an_str *s, int64_t from) {
  const char *at = from < s->len ? memchr(s->data + from, '\n', (size_t)(s->len - from)) : NULL;
  return (an_maybe_int){at != NULL, at ? at - s->data : 0};
}

// Up to `end`, and without the \r of a line
static an_str *an_sock_part(an_str *s, int64_t start, int64_t end) {
  if (start == 0 && end < s->len && end > 0 && s->data[end - 1] == '\r') end--;
  return an_sock_made(s->data + start, end - start);
}

// ---------- WebSockets, for openSocket in net.an ----------

// What the other side must answer to this key. It shows that it knows WebSockets, and is no secret.
static an_str *an_sock_answer(an_str *key) {
  unsigned char hash[20];
  char b[100], out[AN_BASE64_SIZE(20) + 2];
  int n = snprintf(b, sizeof b, "%.*s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key->len < 40 ? (int)key->len : 40, key->data);
  if (AN_SYS(an_cng_hash((BCRYPT_ALG_HANDLE)(ULONG_PTR)0x31, NULL, 0, (PUCHAR)b, (ULONG)n, hash, sizeof hash), -1)) return an_from_c("?"); // SHA-1
  an_to_base64(hash, sizeof hash, false, out);
  memcpy(out + AN_BASE64_SIZE(20), "=", 2);
  return an_from_c(out);
}

static an_str *an_sock_key(void) {
  unsigned char b[16];
  char out[AN_BASE64_SIZE(16) + 3];
  if (!an_random(b, sizeof b)) an_stop(0, "This computer has no random numbers");
  an_to_base64(b, sizeof b, false, out);
  memcpy(out + AN_BASE64_SIZE(16), "==", 3);
  return an_from_c(out);
}

// One message to a server: 1 text, 2 bytes, 8 the end, 9 and 10 "are you there?". What goes to a server is always mixed with a random key.
static an_str *an_sock_frame(int64_t kind, an_str *data) {
  unsigned char head[14], key[4];
  int n = 2;
  if (!an_random(key, 4)) an_stop(0, "This computer has no random numbers");
  head[0] = (unsigned char)(0x80 | (kind & 15));
  if (data->len < 126) head[1] = (unsigned char)(0x80 | data->len);
  else {
    int bytes = data->len < 65536 ? 2 : 8;
    head[1] = bytes == 2 ? 0x80 | 126 : 0x80 | 127;
    for (int i = bytes - 1; i >= 0; i--) head[n++] = (unsigned char)((uint64_t)data->len >> 8 * i);
  }
  memcpy(head + n, key, 4);
  n += 4;
  an_str *out = an_new_text(n + data->len);
  memcpy(out->data, head, (size_t)n);
  for (int64_t i = 0; i < data->len; i++) out->data[n + i] = (char)(data->data[i] ^ key[i & 3]);
  return out;
}

// ---------- A server ----------

typedef struct { int64_t id; an_head *fn; } an_sock_work;

static void an_sock_closed(void *data) {
  int64_t id = *(int64_t *)data;
  free(data);
  an_sock_close(id);
}

// One of many tasks that each take a visitor, and then the next. False: the server cannot go on.
static bool an_sock_serve_one(void *data) {
  an_sock_work *w = data;
  for (an_sock *s; (s = an_sock_of(w->id));) {
    char address[46];
    an_net net = an_net_accept(s->net, address);
    if (net == AN_NO_NET) {
      an_wait_net(s->net, POLLIN, an_net_ms() + 60000);
      continue;
    }
    int64_t id = an_sock_add(net, s->port, false, address, 0), *kept = id ? malloc(sizeof *kept) : NULL;
    if (kept) *kept = id;
    an_end *end = kept ? an_on_end(an_sock_closed, kept) : NULL;
    if (end) {
      ((void (*)(an_head *, int64_t))((an_fn *)w->fn)->code)(w->fn, id);
      an_end_done(end, true);
    } else {
      free(kept);
      an_sock_close(id);
      an_sleep(100);
    }
    if (an_failure) { // the others go on
      int line = an_failure_line;
      an_str *message = an_take_failure();
      const char *file = an_file_at(&line);
      fprintf(stderr, "Error: %s\n  in %s, line %d\n", message->data, file, line);
      an_release(message);
      an_drop(an_failure_object);
      an_failure_object = NULL;
    }
  }
  return true;
}

// Until the server is closed.
static void an_sock_serve(int64_t id, int64_t most, an_head *fn, int line) {
  int count = most < 1 ? 1 : most > 5000 ? 5000 : (int)most;
  if (!an_sock_of(id)) return an_sock_fail("This server is closed", line);
  an_sock_work w = {id, fn}, *shared = an_get(sizeof *shared);
  an_job *jobs = an_get((size_t)count * sizeof *jobs);
  *shared = w;
  for (int i = 0; i < count; i++) jobs[i] = (an_job){.run = an_sock_serve_one, .data = shared};
  an_all(count, jobs);
  free(jobs);
  free(shared);
}

// ---------- UDP ----------

static int64_t an_sock_udp(int64_t port, an_str *address, int line) {
  char place[256];
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((unsigned short)port)};
  if (port < 0 || port > 65535 || inet_pton(AF_INET, an_sock_plain(address, place), &at.sin_addr) != 1) return an_sock_fail("This address or port is not correct", line), 0;
  an_net s = an_net_new(AF_INET, SOCK_DGRAM);
  socklen_t size = sizeof at;
#ifdef _WIN32
  BOOL off = 0; // otherwise a message to a closed port breaks the next `receive`
  DWORD n;
  if (s != AN_NO_NET) WSAIoctl(s, 0x9800000C /* SIO_UDP_CONNRESET */, &off, sizeof off, NULL, 0, &n, NULL, NULL);
#endif
  if (s == AN_NO_NET || bind(s, (struct sockaddr *)&at, sizeof at) || getsockname(s, (struct sockaddr *)&at, &size)) {
    if (s != AN_NO_NET) an_net_close(s);
    return an_sock_fail("Another program already uses this port, or it is not allowed", line), 0;
  }
  int yes = 1;
  setsockopt(s, SOL_SOCKET, SO_BROADCAST, (const char *)&yes, sizeof yes);
  return an_sock_add(s, ntohs(at.sin_port), true, "", line);
}

static void an_sock_send(int64_t id, an_str *host, int64_t port, an_str *data, int line) {
  if (data->len > 65507) return an_sock_fail("One UDP message can have at most 65507 bytes", line);
  an_fetch_conn *c = calloc(1, sizeof *c);
  if (!c) return an_sock_fail(AN_FETCH_NO_MEMORY, line);
  if (!an_sock_find(c, host, port, line)) return free(c);
  if (!(c->close = an_on_end(an_fetch_close, c))) return free(c), an_sock_fail(AN_FETCH_NO_MEMORY, line);
  char plain[256];
  struct in_addr ready;
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((unsigned short)port)};
  bool found = inet_pton(AF_INET, an_sock_plain(host, plain), &ready) == 1;
  if (found) to.sin_addr = ready;
  else {
    c->wait_ms = 10000;
    an_off_thread(an_fetch_find, c);
    for (int i = 0; i < c->count && !found; i++)
      if (((struct sockaddr *)&c->found[i])->sa_family == AF_INET) memcpy(&to, &c->found[i], sizeof to), found = true;
  }
  an_end_done(c->close, true);
  if (!found) return an_sock_fail("The other computer was not found", line);
  for (an_sock *s; (s = an_sock_of(id));) {
    if (sendto(s->net, data->data, (int)data->len, 0, (struct sockaddr *)&to, sizeof to) >= 0) return;
#ifdef _WIN32
    bool later = WSAGetLastError() == WSAEWOULDBLOCK;
#else
    bool later = errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR;
#endif
    if (!later) return an_sock_fail("This message could not be sent", line);
    if (!an_sock_wait(id, POLLOUT, an_net_ms() + 30000, line)) return;
  }
  an_sock_fail("This connection is closed", line);
}

// The next message. Who sent it is asked for right after this, with an_sock_from.
static an_str *an_sock_receive(int64_t id, int64_t seconds, int line) {
  int64_t until = an_sock_until(seconds);
  char *b = an_get(65536);
  for (an_sock *s; (s = an_sock_of(id));) {
    struct sockaddr_in from;
    socklen_t size = sizeof from;
    int n = (int)recvfrom(s->net, b, 65536, 0, (struct sockaddr *)&from, &size);
    if (n >= 0) {
      char address[46];
      inet_ntop(AF_INET, &from.sin_addr, address, sizeof address);
      snprintf(s->from, sizeof s->from, "%s:%d", address, ntohs(from.sin_port));
      an_str *data = an_sock_made(b, n);
      free(b);
      return data;
    }
    if (!an_sock_wait(id, POLLIN, until, line)) return free(b), NULL;
  }
  free(b);
  an_sock_fail("This connection is closed", line);
  return NULL;
}

#pragma GCC diagnostic pop
#endif
