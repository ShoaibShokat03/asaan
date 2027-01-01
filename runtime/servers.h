// One website on several servers. A part of web.h, which includes it after cores.h.
//
// SHARED_REDIS=redis://name:password@host:6379 in .env, on each server. Then the servers share live messages, sockets with their
// rooms, the limits, the mistakes of a form, the values of cache.get, who runs an `every`, the text of `asaan pause`, and which tables were
// changed. The rest is in the database.
//
// Every copy of the website has one connection for commands. The first copy of each server has one more, which hears the news of
// the others. All news carry a mark that only somebody with the SECRET_KEY can make, because their inside is trusted.
// Without Redis each server goes on alone, and says so. When it is back, visitors connect again and nothing old is kept.
//
// Work that only one server may do, such as a value for cache.get or the turn of an `every`, has a lease: a name in Redis with a
// word that only this one knows. It is made longer again and again. So when its server ends in the middle, another one can do it.
#ifndef AN_SERVERS_H
#define AN_SERVERS_H

#define AN_SERVERS_COPIES 64          // so many copies on other servers can be told apart
#define AN_SERVERS_WAITING (8 << 20)  // bytes that wait for the network. More is thrown away, and the others hear that
#define AN_SERVERS_LONGEST (AN_CORES_RING / 2)
#define AN_SERVERS_ASK_MS 500         // a visitor waits no longer than this for Redis
#define AN_SERVERS_ALIVE_MS 3000
#define AN_SERVERS_GONE_MS 10000
#define AN_SERVERS_LEASE_MS 8000
#define AN_SERVERS_AGAIN_MS 2000      // so often a lease is made longer

typedef struct an_servers_job { // one command
  struct an_servers_job *next;
  an_task *task;                // it waits for the answer. NULL: nobody
  bool done, ok, left;          // left: its task has gone, so whoever gets the answer frees it
  int64_t at, number;
  char *text;                   // of the answer, or NULL
  int64_t text_len, len;
  char data[];
} an_servers_job;

typedef struct an_servers_lease { struct an_servers_lease *next; an_task *task; int64_t told; char name[96], word[48]; } an_servers_lease; // task: does the work

typedef struct { char magic[4]; int kind; uint64_t server, routes; int64_t one, two; } an_servers_head; // then one, two and the mark
enum { AN_SERVERS_ALIVE = 100, AN_SERVERS_MISSED, AN_SERVERS_CHANGED };

static struct {
  bool on, up;      // up: the connection for commands works
  bool dropped;     // some news could not be sent
  bool said, heard; // said: Redis is away. heard: it was there before
  char host[256], port[8], user[128], password[512], db[8], channel[48];
  unsigned char key[AN_HASH];
  uint64_t server, routes;
  an_servers_job *first, *last, *sent, *sent_last;
  int64_t waiting, told;
  an_task *writer;
  an_servers_lease *leases;
  bool changes;
  unsigned char data[AN_DATA_TABLES + 1], remade[AN_REMAKES];
  struct { uint64_t server; int core; int64_t heard; } copies[AN_SERVERS_COPIES]; // only in the first copy
} an_servers;

// ---------- Commands ----------

static an_servers_job *an_servers_make(int count, const an_view *words) {
  int64_t len = 32;
  for (int i = 0; i < count; i++) len += words[i].len + 32;
  an_servers_job *j = an_shared_realloc(NULL, sizeof *j + (size_t)len);
  if (!j) return NULL;
  *j = (an_servers_job){.at = an_net_ms()};
  j->len = snprintf(j->data, 32, "*%d\r\n", count);
  for (int i = 0; i < count; i++) {
    j->len += snprintf(j->data + j->len, 32, "$%lld\r\n", (long long)words[i].len);
    if (words[i].len) memcpy(j->data + j->len, words[i].data, (size_t)words[i].len);
    j->len += words[i].len;
    memcpy(j->data + j->len, "\r\n", 2), j->len += 2;
  }
  return j;
}

static void an_servers_free(an_servers_job *j) { free(j->text), free(j); }

static void an_servers_finish(an_servers_job *j) {
  j->done = true;
  if (j->left || !j->task) return an_servers_free(j);
  an_wake(j->task);
}

static void an_servers_put(an_servers_job *j) {
  j->next = NULL;
  if (an_servers.last) an_servers.last->next = j; else an_servers.first = j;
  an_servers.last = j;
  an_servers.waiting += j->len;
  if (an_servers.writer) an_wake(an_servers.writer);
}

// Nobody waits for the answer. False: it was not sent.
static bool an_servers_send(int count, const an_view *words) {
  an_servers_job *j = an_servers.up && an_servers.waiting < AN_SERVERS_WAITING ? an_servers_make(count, words) : NULL;
  if (j) an_servers_put(j);
  return j;
}

static void an_servers_leave(void *data) {
  an_servers_job *j = data;
  if (j->done) an_servers_free(j); else j->left = true, j->task = NULL;
}

// Waits for the answer: a number, or a text that belongs to this visit. False when Redis is away or too slow.
static bool an_servers_ask(int count, const an_view *words, int64_t *number, an_str **text) {
  if (text) *text = NULL;
  if (!an_servers.up || !an_task_now || an_servers.waiting >= AN_SERVERS_WAITING) return false;
  an_servers_job *j = an_servers_make(count, words);
  if (!j) return false;
  an_end *end = an_on_end(an_servers_leave, j);
  if (!end) return an_servers_free(j), false;
  j->task = an_task_now;
  an_servers_put(j);
  for (int64_t until = an_net_ms() + AN_SERVERS_ASK_MS; !j->done && an_net_ms() < until;) an_park(until, true);
  bool ok = j->done && j->ok;
  if (ok && number) *number = j->number;
  if (ok && text && j->text) *text = an_new_text(j->text_len), memcpy((*text)->data, j->text, (size_t)j->text_len);
  an_end_done(end, true);
  return ok;
}

// A name in Redis from something that nobody should read there.
static an_view an_servers_name(char out[96], const char *kind, const void *data, size_t len) {
  unsigned char hash[AN_HASH];
  if (!an_hmac(an_servers.key, AN_HASH, data, len, hash)) return (an_view){0};
  int n = snprintf(out, 96, "%s:%s:", an_servers.channel, kind);
  for (int i = 0; i < 16; i++) n += snprintf(out + n, (size_t)(96 - n), "%02x", hash[i]);
  return (an_view){out, n};
}

static an_view an_servers_digits(char out[24], int64_t n) { return (an_view){out, snprintf(out, 24, "%lld", (long long)n)}; }

// ---------- Work that only one server does ----------

static const char an_servers_longer[] = "if redis.call('HGET',KEYS[1],'l')==ARGV[1] and redis.call('PTTL',KEYS[1])<tonumber(ARGV[2]) then redis.call('PEXPIRE',KEYS[1],ARGV[2]) end return 0";
static const char an_servers_give_back[] = "if redis.call('HGET',KEYS[1],'l')==ARGV[1] then if tonumber(ARGV[2])>0 then redis.call('PEXPIRE',KEYS[1],ARGV[2]) else redis.call('DEL',KEYS[1]) end end return 0";

static bool an_servers_say_lease(const char *script, const an_servers_lease *l, int64_t ms) {
  char b[24];
  return an_servers_send(6, (an_view[]){an_view_of("EVAL"), an_view_of(script), an_view_of("1"), an_view_of(l->name), an_view_of(l->word), an_servers_digits(b, ms)});
}

// It counts only after the command that puts its word into Redis. NULL: no memory
static an_servers_lease *an_servers_lease_new(an_view name) {
  static int64_t count;
  an_servers_lease *l = name.len ? an_shared_realloc(NULL, sizeof *l) : NULL;
  if (!l) return NULL;
  *l = (an_servers_lease){.next = an_servers.leases, .task = an_task_now, .told = an_net_ms()};
  snprintf(l->name, sizeof l->name, "%.*s", (int)name.len, name.data);
  snprintf(l->word, sizeof l->word, "%016llx-%d-%lld", (unsigned long long)an_servers.server, an_core, (long long)++count);
  return an_servers.leases = l;
}

// `ms`: so long nobody else may take the name. 0: at once. -1: Redis knows it already
static void an_servers_lease_end(an_servers_lease *l, int64_t ms) {
  if (ms >= 0) an_servers_say_lease(an_servers_give_back, l, ms);
  an_servers_lease **place = &an_servers.leases;
  while (*place != l) place = &(*place)->next;
  *place = l->next;
  free(l);
}

static void an_servers_lease_all(int64_t now) {
  for (an_servers_lease *l = an_servers.leases; l; l = l->next)
    if (now - l->told >= AN_SERVERS_AGAIN_MS) l->told = now, an_servers_say_lease(an_servers_longer, l, AN_SERVERS_LEASE_MS);
}

// The turn of an `every`. False: another server has it. `lease` is NULL when this server is alone.
static bool an_servers_turn(uint64_t job, int64_t ms, an_servers_lease **lease) {
  static const char script[] = "if redis.call('EXISTS',KEYS[1])==1 then return 0 end redis.call('HSET',KEYS[1],'l',ARGV[1]) redis.call('PEXPIRE',KEYS[1],ARGV[2]) return 1";
  char name[96], b[24];
  int64_t mine = 1;
  *lease = NULL;
  if (!an_servers.up) return true;
  an_servers_lease *l = an_servers_lease_new(an_servers_name(name, "every", &job, sizeof job));
  if (!l) return true;
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("1"), an_view_of(l->name), an_view_of(l->word), an_servers_digits(b, ms > AN_SERVERS_LEASE_MS ? ms : AN_SERVERS_LEASE_MS)}; // never shorter than until the lease is made longer
  if (an_servers_ask(6, words, &mine, NULL) && !mine) return an_servers_lease_end(l, -1), false;
  *lease = l;
  return true;
}

// ---------- The values of cache.get, see cache.h ----------

static an_view an_servers_all(char out[96]) { return an_servers_name(out, "all", "", 0); } // cache.clear() changes what is written there

static void an_servers_clear(void) {
  char name[96];
  unsigned char some[8];
  uint64_t mark = (uint64_t)an_net_us();
  if (an_random(some, sizeof some)) memcpy(&mark, some, sizeof mark);
  char text[24];
  snprintf(text, sizeof text, "%016llx", (unsigned long long)mark);
  if (!an_servers_send(3, (an_view[]){an_view_of("SET"), an_servers_all(name), an_view_of(text)})) an_servers.dropped = true;
}

// ---------- News for the other servers ----------

static void an_servers_tell(int kind, an_view one, an_view two) {
  if (!an_servers.on) return;
  int64_t len = (int64_t)sizeof(an_servers_head) + one.len + two.len;
  if (len > AN_SERVERS_LONGEST) return;
  char *b = an_servers.up ? an_shared_realloc(NULL, (size_t)len + AN_HASH) : NULL;
  if (!b) { an_servers.dropped = true; return; }
  an_servers_head h = {.kind = kind, .server = an_servers.server, .routes = an_servers.routes, .one = one.len, .two = two.len};
  memcpy(h.magic, "asn1", 4);
  memcpy(b, &h, sizeof h);
  if (one.len) memcpy(b + sizeof h, one.data, (size_t)one.len);
  if (two.len) memcpy(b + sizeof h + one.len, two.data, (size_t)two.len);
  bool ok = an_hmac(an_servers.key, AN_HASH, b, (size_t)len, (unsigned char *)b + len);
  ok = ok && an_servers_send(3, (an_view[]){an_view_of("PUBLISH"), an_view_of(an_servers.channel), {b, len + AN_HASH}});
  if (!ok) an_servers.dropped = true;
  free(b);
}

static void an_servers_changed(unsigned char *place) { // many changes at once are told together
  if (!an_servers.on) return;
  *place = 1, an_servers.changes = true;
  if (an_servers.writer) an_wake(an_servers.writer);
}
static void an_servers_data(int place) { an_servers_changed(&an_servers.data[place]); }

static void an_servers_tell_changes(void) {
  if (!an_servers.changes) return;
  unsigned char data[sizeof an_servers.data], remade[sizeof an_servers.remade];
  memcpy(data, an_servers.data, sizeof data), memcpy(remade, an_servers.remade, sizeof remade);
  memset(an_servers.data, 0, sizeof data), memset(an_servers.remade, 0, sizeof remade);
  an_servers.changes = false;
  an_servers_tell(AN_SERVERS_CHANGED, (an_view){(char *)data, sizeof data}, (an_view){(char *)remade, sizeof remade});
}

// ---------- The connection ----------

static bool an_servers_ends(void) { return !an_web_server || an_web_server->stopping; }

typedef struct { char host[256], port[8]; int count; struct sockaddr_storage found[8]; int size[8]; an_net net; char *in; int64_t len, room; } an_servers_line;

static void an_servers_find(void *data) { // on another thread
  an_servers_line *l = data;
  struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *all = NULL;
  if (getaddrinfo(l->host, l->port, &hints, &all)) return;
  for (struct addrinfo *a = all; a && l->count < 8; a = a->ai_next)
    if (a->ai_addrlen <= sizeof *l->found) memcpy(&l->found[l->count], a->ai_addr, a->ai_addrlen), l->size[l->count++] = (int)a->ai_addrlen;
  freeaddrinfo(all);
}

static void an_servers_close(void *data) {
  an_servers_line *l = data;
  if (l->net != AN_NO_NET) an_net_close(l->net);
  free(l->in), free(l);
}

static bool an_servers_connect(an_servers_line *l) {
  snprintf(l->host, sizeof l->host, "%s", an_servers.host), snprintf(l->port, sizeof l->port, "%s", an_servers.port);
  an_off_thread(an_servers_find, l);
  for (int i = 0; i < l->count; i++) {
    struct sockaddr *to = (struct sockaddr *)&l->found[i];
    if (l->net != AN_NO_NET) an_net_close(l->net);
    l->net = an_net_new(to->sa_family, SOCK_STREAM);
    if (l->net == AN_NO_NET) continue;
    int code = 0, yes = 1;
    socklen_t size = sizeof code;
    connect(l->net, to, (socklen_t)l->size[i]); // the answer comes below, also when it failed at once
    if (!(an_wait_net(l->net, POLLOUT, an_net_ms() + 2000) & POLLOUT) || getsockopt(l->net, SOL_SOCKET, SO_ERROR, (char *)&code, &size) || code) continue;
    setsockopt(l->net, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
    return true;
  }
  return false;
}

// Takes what has come. False: the other side is gone.
static bool an_servers_read(an_servers_line *l) {
  for (;;) {
    if (l->room - l->len < 65536) {
      char *more = l->room < 4 * AN_SERVERS_LONGEST ? realloc(l->in, (size_t)(l->room ? l->room * 2 : 131072)) : NULL;
      if (!more) return false;
      l->in = more, l->room = l->room ? l->room * 2 : 131072;
    }
    int n = an_net_read(l->net, l->in + l->len, 65536);
    if (n == AN_NET_LATER) return true;
    if (n <= 0) return false;
    l->len += n;
    if (n < 65536) return true;
  }
}

static bool an_servers_write(an_net net, const char *data, int64_t len) { // only for the few words at the start
  for (int64_t until = an_net_ms() + 2000; len;) {
    int n = an_net_write(net, data, len);
    if (n == AN_NET_LATER) { if (!(an_wait_net(net, POLLOUT, until) & POLLOUT)) return false; continue; }
    if (n < 0) return false;
    data += n, len -= n;
  }
  return true;
}

// One part of an answer. 1: it is complete, 0: more must come, -1: this is not Redis. A list gives only its count.
static int an_servers_part(const an_servers_line *l, int64_t *at, char *kind, int64_t *number, an_view *text) {
  const char *start = l->in + *at, *end = l->len > *at ? memchr(start, '\n', (size_t)(l->len - *at)) : NULL;
  if (!end) return l->len - *at > 70000 ? -1 : 0;
  if (end - start < 2 || end[-1] != '\r') return -1;
  *kind = *start, *text = (an_view){start + 1, end - start - 2}, *number = 0;
  int64_t next = end + 1 - l->in;
  if (*kind == ':' || *kind == '$' || *kind == '*') {
    char digits[24];
    if (text->len > 20 || !text->len) return -1;
    snprintf(digits, sizeof digits, "%.*s", (int)text->len, text->data);
    *number = strtoll(digits, NULL, 10);
  } else if (*kind != '+' && *kind != '-') return -1;
  if (*kind == '$') {
    if (*number > 2 * AN_SERVERS_LONGEST) return -1;
    if (*number < 0) *text = (an_view){NULL, 0}; // nothing has this name
    else if (l->len - next < *number + 2) return 0;
    else *text = (an_view){l->in + next, *number}, next += *number + 2;
  }
  *at = next;
  return 1;
}

static void an_servers_used(an_servers_line *l, int64_t at) { if (at) memmove(l->in, l->in + at, (size_t)(l->len - at)), l->len -= at; }

// Says once that Redis is away, and once that it is back.
static void an_servers_say(const char *reason) {
  if (an_core || an_servers.said == (reason != NULL)) return;
  an_servers.said = reason != NULL;
  if (reason) fprintf(stderr, "Warning: this server goes on alone, because the shared Redis at %s:%s %s\n", an_servers.host, an_servers.port, reason);
  else fprintf(stderr, "The shared Redis is back\n");
  fflush(stderr);
}

// Signs in. NULL, or what went wrong.
static const char *an_servers_open(an_servers_line *l, char problem[300]) {
  if (!an_servers_connect(l)) return "cannot be reached";
  an_servers_job *jobs[2] = {NULL};
  int count = 0;
  bool ok = true;
  if (*an_servers.password) jobs[count++] = *an_servers.user ? an_servers_make(3, (an_view[]){an_view_of("AUTH"), an_view_of(an_servers.user), an_view_of(an_servers.password)})
                                                            : an_servers_make(2, (an_view[]){an_view_of("AUTH"), an_view_of(an_servers.password)});
  jobs[count++] = an_servers_make(2, (an_view[]){an_view_of("SELECT"), an_view_of(*an_servers.db ? an_servers.db : "0")});
  char words[1200]; // a wait can stop this task, so nothing may be left behind
  int64_t len = 0;
  for (int i = 0; i < count; i++) {
    if (!jobs[i] || len + jobs[i]->len > (int64_t)sizeof words) ok = false;
    else memcpy(words + len, jobs[i]->data, (size_t)jobs[i]->len), len += jobs[i]->len;
    if (jobs[i]) an_wipe(jobs[i]->data, (size_t)jobs[i]->len), free(jobs[i]);
  }
  ok = ok && an_servers_write(l->net, words, len);
  an_wipe(words, sizeof words);
  for (int64_t until = an_net_ms() + 3000; ok && count;) {
    int64_t at = 0, number;
    char kind;
    an_view text;
    int got = an_servers_part(l, &at, &kind, &number, &text);
    if (got < 0) return "does not answer like Redis";
    if (got) {
      if (kind == '-') return snprintf(problem, 300, "said: %.*s", text.len > 200 ? 200 : (int)text.len, text.data), problem;
      an_servers_used(l, at), count--;
      continue;
    }
    if (!an_wait_net(l->net, POLLIN, until) && an_net_ms() >= until) return "does not answer";
    ok = an_servers_read(l);
  }
  return ok ? NULL : "ended the connection";
}

static an_servers_line *an_servers_new(an_end **end) {
  an_servers_line *l = calloc(1, sizeof *l);
  if (!l) return NULL;
  l->net = AN_NO_NET;
  if (!(*end = an_on_end(an_servers_close, l))) return free(l), NULL;
  return l;
}

static void an_servers_rest(int ms) { for (int64_t until = an_net_ms() + ms; an_net_ms() < until && !an_servers_ends();) an_sleep(200); }

// ---------- The task that sends commands ----------

static void an_servers_exchange(an_servers_line *l) {
  int64_t out = 0; // of the first job, already sent
  for (;;) {
    int64_t now = an_net_ms();
    if (!an_core && now - an_servers.told >= AN_SERVERS_ALIVE_MS) an_servers.told = now, an_servers_tell(AN_SERVERS_ALIVE, (an_view){0}, (an_view){0});
    an_servers_tell_changes();
    an_servers_lease_all(now);
    if (an_servers_ends() && !an_servers.first && !an_servers.sent && !an_servers.leases) return;
    for (int turns = 0; an_servers.first && turns < 200; turns++) {
      an_servers_job *j = an_servers.first;
      int n = an_net_write(l->net, j->data + out, j->len - out);
      if (n == AN_NET_LATER) break;
      if (n < 0) return;
      if ((out += n) < j->len) continue;
      if (!(an_servers.first = j->next)) an_servers.last = NULL;
      an_servers.waiting -= j->len, j->next = NULL, j->at = now, out = 0;
      if (an_servers.sent_last) an_servers.sent_last->next = j; else an_servers.sent = j;
      an_servers.sent_last = j;
    }
    an_wait_net(l->net, POLLIN | (an_servers.first ? POLLOUT : 0), an_net_ms() + 500);
    if (!an_servers_read(l)) return;
    int64_t at = 0, number;
    char kind;
    an_view text;
    int got;
    while ((got = an_servers_part(l, &at, &kind, &number, &text)) > 0) {
      an_servers_job *j = an_servers.sent;
      if (!j || kind == '*') return; // an answer without a question
      if (!(an_servers.sent = j->next)) an_servers.sent_last = NULL;
      j->ok = kind != '-', j->number = number;
      if (kind == '-') an_servers_say("cannot do a command. It needs Redis 5 or newer, or Valkey");
      if (kind == '$' && text.data && j->task && (j->text = an_shared_realloc(NULL, (size_t)text.len + 1))) memcpy(j->text, text.data, (size_t)text.len), j->text_len = text.len;
      an_servers_finish(j);
    }
    if (got < 0) return;
    an_servers_used(l, at);
    if (an_servers.sent && an_net_ms() - an_servers.sent->at > 5000) return; // it hangs
  }
}

static void an_servers_down(void) { // nobody gets an answer any more
  an_servers.up = false;
  for (int part = 0; part < 2; part++) {
    an_servers_job *j = part ? an_servers.first : an_servers.sent, *next;
    if (j) an_servers.dropped = true;
    if (part) an_servers.first = an_servers.last = NULL; else an_servers.sent = an_servers.sent_last = NULL;
    for (; j; j = next) next = j->next, j->ok = false, an_servers_finish(j);
  }
  an_servers.waiting = 0;
}

static bool an_servers_work(void *unused) {
  (void)unused;
  an_servers.writer = an_task_now;
  while (!an_servers_ends()) {
    char problem[300];
    an_end *end;
    an_servers_line *l = an_servers_new(&end);
    if (!l) return true;
    const char *reason = an_servers_open(l, problem);
    if (!reason) {
      an_servers.up = true;
      an_servers_say(NULL);
      if (an_servers.dropped) an_servers.dropped = false, an_servers_clear(), an_servers_tell(AN_SERVERS_MISSED, (an_view){0}, (an_view){0});
      an_servers_exchange(l);
      reason = "ended the connection";
      an_servers_down();
    }
    if (!an_servers_ends()) an_servers_say(reason);
    an_end_done(end, true);
    if (!an_servers_ends()) an_servers_rest(1000);
  }
  return true;
}
static void an_servers_worked(an_root *root, void *unused) {
  (void)unused;
  an_servers.writer = NULL;
  an_servers_down();
  if (root->stopped && !an_servers_ends()) fprintf(stderr, "Error: this server cannot talk to the others any more: %s\n", root->message);
}

// Before this server ends: what it still does for all servers stops first, and gives its lease back. So another one can go on at once.
static void an_servers_let_go(void) {
  if (!an_servers.writer) return;
  for (an_servers_lease *l = an_servers.leases; l; l = l->next) if (l->task) an_cancel(l->task);
  for (int64_t until = an_net_ms() + 2000; an_servers.up && an_net_ms() < until && (an_servers.leases || an_servers.first || an_servers.sent);) an_loop_step(50);
}

// ---------- The task that hears the others: only in the first copy ----------

static void an_servers_news(const an_servers_head *h, an_view one, an_view two); // see the end of web.h
static void an_servers_give(int kind, an_view one, an_view two);
static void an_servers_look(bool all); // copies of servers that are gone
static void an_servers_joined(bool again);

static void an_servers_heard(an_view text) {
  an_servers_head h;
  unsigned char mark[AN_HASH];
  if (text.len < (int64_t)sizeof h + AN_HASH) return;
  memcpy(&h, text.data, sizeof h);
  int64_t len = text.len - AN_HASH;
  // Another copy of this server could take an old value from Redis, just before it was removed there. So the copies hear it again.
  bool own = h.server == an_servers.server, again = own && an_cores && (h.kind == AN_CORES_CACHE || h.kind == AN_SERVERS_MISSED);
  if ((own && !again) || memcmp(h.magic, "asn1", 4) || !an_hmac(an_servers.key, AN_HASH, text.data, (size_t)len, mark) || !an_same_secret((const char *)mark, text.data + len, AN_HASH)) return;
  if (h.one < 0 || h.two < 0 || h.one > len || h.two > len || (int64_t)sizeof h + h.one + h.two != len) return;
  if (again) return an_servers_give(AN_CORES_CACHE, (an_view){text.data + sizeof h, h.kind == AN_CORES_CACHE ? h.one : 0}, an_view_of(""));
  an_servers_news(&h, (an_view){text.data + sizeof h, h.one}, (an_view){text.data + sizeof h + h.one, h.two});
}

static void an_servers_listen(an_servers_line *l) {
  an_servers_job *j = an_servers_make(2, (an_view[]){an_view_of("SUBSCRIBE"), an_view_of(an_servers.channel)});
  if (!j) return;
  char words[200];
  int64_t len = j->len < (int64_t)sizeof words ? j->len : 0;
  memcpy(words, j->data, (size_t)len);
  free(j);
  if (!an_servers_write(l->net, words, len)) return;
  for (int64_t heard = an_net_ms(); !an_servers_ends();) {
    for (;;) {
      int64_t at = 0, number, ignored;
      char kind;
      an_view what, channel, text;
      int got = an_servers_part(l, &at, &kind, &number, &what);
      if (got > 0 && (kind != '*' || number != 3)) return;
      if (got > 0) got = an_servers_part(l, &at, &kind, &ignored, &what);
      if (got > 0) got = an_servers_part(l, &at, &kind, &ignored, &channel);
      if (got > 0) got = an_servers_part(l, &at, &kind, &ignored, &text);
      if (got < 0) return;
      if (!got) break;
      heard = an_net_ms();
      if (an_view_is(what, "message") && kind == '$') an_servers_heard(text); // this can wait, but nobody else touches l
      else if (an_view_is(what, "subscribe")) an_servers_joined(an_servers.heard), an_servers.heard = true;
      an_servers_used(l, at);
      an_give_way();
    }
    an_servers_look(false);
    if (an_net_ms() - heard > AN_SERVERS_GONE_MS) return; // even its own news do not come back
    an_wait_net(l->net, POLLIN, an_net_ms() + 500);
    if (!an_servers_read(l)) return;
  }
}

static bool an_servers_hear(void *unused) {
  (void)unused;
  while (!an_servers_ends()) {
    char problem[300];
    an_end *end;
    an_servers_line *l = an_servers_new(&end);
    if (!l) return true;
    if (!an_servers_open(l, problem)) an_servers_listen(l);
    an_end_done(end, true);
    if (an_servers_ends()) break;
    an_servers_look(false);
    an_servers_rest(1000);
  }
  return true;
}

// ---------- The start ----------

static bool an_servers_decode(an_view v, char *out, size_t room) { // %40 is @
  size_t n = 0;
  for (int64_t i = 0; i < v.len; i++) {
    char c = v.data[i];
    if (c == '%' && i + 2 < v.len && isxdigit((unsigned char)v.data[i + 1]) && isxdigit((unsigned char)v.data[i + 2])) {
      char two[3] = {v.data[i + 1], v.data[i + 2], 0};
      c = (char)strtol(two, NULL, 16), i += 2;
    }
    if (!c || n + 1 >= room) return false;
    out[n++] = c;
  }
  out[n] = 0;
  return true;
}

static bool an_servers_address(an_view v) {
  if (v.len > 8 && !memcmp(v.data, "redis://", 8)) v.data += 8, v.len -= 8;
  else if (v.len > 9 && !memcmp(v.data, "valkey://", 9)) v.data += 9, v.len -= 9;
  int64_t at = v.len;
  while (at > 0 && v.data[at - 1] != '@') at--;
  if (at) {
    int64_t colon = 0;
    while (colon < at - 1 && v.data[colon] != ':') colon++;
    if (colon == at - 1 || !an_servers_decode((an_view){v.data, colon}, an_servers.user, sizeof an_servers.user) ||
        !an_servers_decode((an_view){v.data + colon + 1, at - 2 - colon}, an_servers.password, sizeof an_servers.password)) return false;
    v.data += at, v.len -= at;
  }
  int64_t end = 0, n;
  while (end < v.len && v.data[end] != '/') end++;
  if (end + 1 < v.len && !an_servers_decode((an_view){v.data + end + 1, v.len - end - 1}, an_servers.db, sizeof an_servers.db)) return false;
  for (const char *c = an_servers.db; *c; c++) if (*c < '0' || *c > '9') return false;
  bool six = end && *v.data == '[';
  for (n = six; n < end && v.data[n] != (six ? ']' : ':'); n++) if (!isalnum((unsigned char)v.data[n]) && !strchr("-._:", v.data[n])) return false;
  if (n == six || n - six >= (int64_t)sizeof an_servers.host || (six && n == end)) return false;
  snprintf(an_servers.host, sizeof an_servers.host, "%.*s", (int)(n - six), v.data + six);
  n += six;
  snprintf(an_servers.port, sizeof an_servers.port, "6379");
  if (n == end) return true;
  int64_t port = 0;
  if (v.data[n++] != ':' || n == end || end - n > 5) return false;
  for (; n < end; n++) { if (v.data[n] < '0' || v.data[n] > '9') return false; port = port * 10 + v.data[n] - '0'; }
  snprintf(an_servers.port, sizeof an_servers.port, "%d", (int)port);
  return port > 0 && port < 65536;
}

// After the key of the website is known. `routes`: servers with another version of the program do not share their sockets.
static void an_servers_start(const unsigned char key[32], uint64_t routes) {
  an_str *address = an_web_setting("SHARED_REDIS");
  if (!address || !address->len) { if (address) an_release(address); return; }
  if (address->len > 9 && !memcmp(address->data, "rediss://", 9)) an_stop(0, "SHARED_REDIS cannot use `rediss://` yet. Put Redis into the same private network, and write redis://");
  if (!an_servers_address(an_str_view(address))) an_stop(0, "The setting SHARED_REDIS is not correct. Write it like redis://localhost:6379, or redis://name:password@host:6379. Write @ in a password as %40");
  an_wipe(address->data, (size_t)address->len), an_release(address);
  an_str *secret = an_web_setting("SECRET_KEY");
  if (!secret) an_stop(0, "SHARED_REDIS needs the setting SECRET_KEY too: the same long text on every server");
  an_release(secret);
  unsigned char hash[AN_HASH];
  if (!an_hmac(key, 32, "servers", 7, an_servers.key) || !an_hmac(key, 32, "channel", 7, hash)) an_stop(0, AN_SYSTEM " cannot make the key for the other servers");
  snprintf(an_servers.channel, sizeof an_servers.channel, "asaan:%02x%02x%02x%02x%02x%02x%02x%02x", hash[0], hash[1], hash[2], hash[3], hash[4], hash[5], hash[6], hash[7]);
  if (an_cores) an_servers.server = (uint64_t)an_cores->server;
  else if (!an_random(&an_servers.server, sizeof an_servers.server)) an_stop(0, AN_SYSTEM " gives no random numbers");
  an_servers.routes = routes;
  an_servers.on = true;
  an_data_told = an_servers_data;
}

static bool an_pause_share(void *unused); // see pause.h

// When the server listens.
static void an_servers_go(void) {
  if (!an_servers.on) return;
  if (!an_core && an_data && an_data_kind == AN_DB_SQLITE)
    fprintf(stderr, "Note: all servers need the same database. SQLite is a file on one computer, so with several computers use PostgreSQL or MySQL\n");
  static const an_limits plenty = {.memory = 256 << 20};
  if (!an_root_start(&plenty, an_servers_work, NULL, an_servers_worked) || (!an_core && (!an_root_start(&plenty, an_servers_hear, NULL, NULL) || !an_root_start(&plenty, an_pause_share, NULL, NULL)))) an_stop(0, "This server cannot talk to the others");
}

// ---------- Limits that count on all servers ----------

// 0, or the milliseconds to wait. For signing in: a bucket that drains, as in auth.h.
static int64_t an_servers_bucket(an_view name, int64_t every, int64_t most) {
  static const char script[] = "local t=redis.call('TIME') local now=t[1]*1000+math.floor(t[2]/1000) local e,m=tonumber(ARGV[1]),tonumber(ARGV[2]) "
    "local l=math.max((tonumber(redis.call('GET',KEYS[1]) or '0'))-now,0) if l+e>m then return l+e-m end "
    "redis.call('SET',KEYS[1],string.format('%d',now+l+e),'PX',string.format('%d',l+e)) return 0";
  char a[24], b[24];
  int64_t wait = 0;
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("1"), name, an_servers_digits(a, every), an_servers_digits(b, most)};
  return an_servers_ask(6, words, &wait, NULL) && wait > 0 ? wait : 0;
}
static void an_servers_bucket_back(an_view name, int64_t every) {
  static const char script[] = "local u=redis.call('GET',KEYS[1]) local p=redis.call('PTTL',KEYS[1]) local e=tonumber(ARGV[1]) if u and p>e then "
    "redis.call('SET',KEYS[1],string.format('%d',tonumber(u)-e),'PX',string.format('%d',p-e)) elseif u then redis.call('DEL',KEYS[1]) end return 0";
  char a[24];
  an_servers_send(5, (an_view[]){an_view_of("EVAL"), an_view_of(script), an_view_of("1"), name, an_servers_digits(a, every)});
}

// For `limit 10 per minute`. 0, or the milliseconds to wait.
static int64_t an_servers_count(an_view name, int64_t most, int64_t ms) {
  static const char script[] = "local n=redis.call('INCR',KEYS[1]) if n==1 then redis.call('PEXPIRE',KEYS[1],ARGV[1]) end "
    "if n>tonumber(ARGV[2]) then return math.max(1,redis.call('PTTL',KEYS[1])) end return 0";
  char a[24], b[24];
  int64_t wait = 0;
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("1"), name, an_servers_digits(a, ms), an_servers_digits(b, most)};
  return an_servers_ask(6, words, &wait, NULL) && wait > 0 ? wait : 0;
}

#endif
