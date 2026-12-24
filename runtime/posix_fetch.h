// Linux and macOS: connections to other servers for fetch.h. OpenSSL does HTTPS. Certificates are always checked,
// against the list of the system.
#ifndef AN_POSIX_FETCH_H
#define AN_POSIX_FETCH_H

#define AN_FETCH_ROOM 33000
typedef struct an_fetch_conn {
  an_net net;
  an_end *close;
  bool tls, has_tls, ended;
  char host[256];
  // Finding the address
  int port, wait_ms, count;
  struct sockaddr_storage found[8];
  // HTTPS
  void *safe;             // SSL *
  int answer, wants;      // of the last step
  long verdict;           // on the certificate
  char in[AN_FETCH_ROOM]; // received
  int in_len;
  char *plain;            // what can be read, inside `in`
  int plain_len, extra;
} an_fetch_conn;

// ---------- OpenSSL ----------

static struct {
  const void *(*TLS_client_method)(void);
  void *(*SSL_CTX_new)(const void *);
  long (*SSL_CTX_ctrl)(void *, int, long, void *);
  int (*SSL_CTX_set_default_verify_paths)(void *);
  int (*SSL_CTX_load_verify_locations)(void *, const char *, const char *);
  void (*SSL_CTX_set_verify)(void *, int, void *);
  void *(*SSL_new)(void *);
  void (*SSL_free)(void *);
  int (*SSL_set_fd)(void *, int);
  int (*SSL_set1_host)(void *, const char *);
  long (*SSL_ctrl)(void *, int, long, void *);
  void *(*SSL_get0_param)(void *);
  int (*X509_VERIFY_PARAM_set1_ip_asc)(void *, const char *);
  int (*SSL_connect)(void *);
  int (*SSL_get_error)(const void *, int);
  int (*SSL_read)(void *, void *, int);
  int (*SSL_write)(void *, const void *, int);
  long (*SSL_get_verify_result)(const void *);
  void (*ERR_clear_error)(void);
  void *settings; // SSL_CTX *, or NULL when HTTPS does not work here
} an_ssl;

static void an_ssl_load(void) {
  static const char *const files[] = {
#ifdef __APPLE__
    "/opt/homebrew/opt/openssl@3/lib/libssl.3.dylib", "/usr/local/opt/openssl@3/lib/libssl.3.dylib", "/opt/local/libexec/openssl3/lib/libssl.3.dylib",
#else
    "libssl.so.3", "libssl.so.4", "libssl.so.1.1",
#endif
    NULL};
  static const char *const names[] = {"TLS_client_method", "SSL_CTX_new", "SSL_CTX_ctrl", "SSL_CTX_set_default_verify_paths", "SSL_CTX_load_verify_locations", "SSL_CTX_set_verify",
    "SSL_new", "SSL_free", "SSL_set_fd", "SSL_set1_host", "SSL_ctrl", "SSL_get0_param", "X509_VERIFY_PARAM_set1_ip_asc", "SSL_connect", "SSL_get_error", "SSL_read", "SSL_write",
    "SSL_get_verify_result", "ERR_clear_error"};
  void *library = an_library_open(files);
  if (!library) return;
  for (size_t i = 0; i < sizeof names / sizeof *names; i++) {
    void *f = dlsym(library, names[i]);
    if (!f) return;
    memcpy((char *)&an_ssl + i * sizeof f, &f, sizeof f);
  }
  void *s = an_ssl.SSL_CTX_new(an_ssl.TLS_client_method());
  if (!s) return;
  an_ssl.SSL_CTX_set_default_verify_paths(s);
#ifdef __APPLE__
  an_ssl.SSL_CTX_load_verify_locations(s, "/etc/ssl/cert.pem", NULL);
#endif
  an_ssl.SSL_CTX_set_verify(s, 1, NULL);     // a wrong certificate ends the greeting
  an_ssl.SSL_CTX_ctrl(s, 33, 1 | 2, NULL);   // SSL_CTRL_MODE: a part may be written, and from another place in memory
  if (an_ssl.SSL_CTX_ctrl(s, 123, 0x0303, NULL)) an_ssl.settings = s; // at least TLS 1.2
  an_ssl.ERR_clear_error();
}
static bool an_ssl_ready(void) {
  static pthread_once_t once = PTHREAD_ONCE_INIT;
  pthread_once(&once, an_ssl_load);
  return an_ssl.settings != NULL;
}

static void an_fetch_close(void *data) {
  an_fetch_conn *c = data;
  if (c->safe) an_ssl.SSL_free(c->safe);
  if (c->net != AN_NO_NET) an_net_close(c->net);
  free(c);
}

// ---------- Finding the address of a name ----------

// The system can need a long time for this, and cannot be stopped. So a thread of its own does it, and nobody
// waits for that thread when the time is up. The last one who leaves frees the record.
typedef struct {
  pthread_mutex_t lock;
  pthread_cond_t ready;
  int users, count;
  bool done;
  char host[256], port[8];
  struct sockaddr_storage found[8];
} an_lookup;

static void an_lookup_leave(an_lookup *l) { // the lock is taken
  bool last = !--l->users;
  pthread_mutex_unlock(&l->lock);
  if (!last) return;
  pthread_mutex_destroy(&l->lock);
  pthread_cond_destroy(&l->ready);
  an_system_free(l);
}

static void *an_lookup_run(void *data) {
  an_lookup *l = data;
  struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *all = NULL;
  int code = getaddrinfo(l->host, l->port, &hints, &all);
  pthread_mutex_lock(&l->lock);
  for (struct addrinfo *a = code ? NULL : all; a && l->count < 8; a = a->ai_next)
    if (a->ai_addrlen <= sizeof *l->found) memcpy(&l->found[l->count++], a->ai_addr, a->ai_addrlen);
  l->done = true;
  pthread_cond_signal(&l->ready);
  an_lookup_leave(l);
  if (!code) freeaddrinfo(all);
  return NULL;
}

static void an_fetch_find(void *data) { // on a worker
  an_fetch_conn *c = data;
  an_lookup *l = an_system_memory(sizeof *l);
  if (!l) return;
  pthread_mutex_init(&l->lock, NULL);
  pthread_cond_init(&l->ready, NULL);
  l->users = 2;
  memcpy(l->host, c->host, sizeof l->host);
  snprintf(l->port, sizeof l->port, "%d", c->port);
  pthread_t thread;
  pthread_attr_t how;
  pthread_attr_init(&how);
  pthread_attr_setdetachstate(&how, PTHREAD_CREATE_DETACHED);
  pthread_attr_setstacksize(&how, 1 << 20);
  bool started = !pthread_create(&thread, &how, an_lookup_run, l);
  pthread_attr_destroy(&how);
  if (!started) an_lookup_run(l);
  struct timespec until;
  clock_gettime(CLOCK_REALTIME, &until);
  until.tv_sec += c->wait_ms / 1000;
  until.tv_nsec += (long)(c->wait_ms % 1000) * 1000000;
  if (until.tv_nsec >= 1000000000) until.tv_sec++, until.tv_nsec -= 1000000000;
  pthread_mutex_lock(&l->lock);
  while (!l->done && pthread_cond_timedwait(&l->ready, &l->lock, &until) != ETIMEDOUT) {}
  if (l->done) memcpy(c->found, l->found, sizeof c->found), c->count = l->count;
  an_lookup_leave(l);
}

static void an_net_ask_once(an_net s) { (void)s; } // only Windows asks three times

// ---------- HTTPS ----------

// One step of the greeting, on a worker, because it takes some work.
static void an_fetch_greet_step(void *data) {
  an_fetch_conn *c = data;
  c->answer = -1;
  c->wants = 0;
  if (!an_ssl_ready()) { c->verdict = -1; return; }
  an_ssl.ERR_clear_error();
  if (!c->safe) {
    c->safe = an_ssl.SSL_new(an_ssl.settings);
    if (!c->safe) return;
    struct in6_addr number;
    bool is_number = inet_pton(AF_INET, c->host, &number) == 1 || inet_pton(AF_INET6, c->host, &number) == 1;
    // The certificate must be for this name. The other server also gets the name, because it can have many websites.
    bool ok = is_number ? an_ssl.X509_VERIFY_PARAM_set1_ip_asc(an_ssl.SSL_get0_param(c->safe), c->host) == 1
      : an_ssl.SSL_set1_host(c->safe, c->host) == 1 && an_ssl.SSL_ctrl(c->safe, 55, 0, c->host) == 1;
    if (!ok || an_ssl.SSL_set_fd(c->safe, c->net) != 1) return;
  }
  c->answer = an_ssl.SSL_connect(c->safe);
  if (c->answer == 1) return;
  c->wants = an_ssl.SSL_get_error(c->safe, c->answer);
  c->verdict = an_ssl.SSL_get_verify_result(c->safe);
}

static const char *an_fetch_tls_reason(long verdict) {
  switch (verdict) {
    case -1: return "HTTPS needs OpenSSL 3 (libssl) on this computer, but it was not found";
    case 0: return "A safe connection to the other server was not possible";
    case 2: case 18: case 19: case 20: case 21: return "The certificate of the other server is not trusted";
    case 9: case 10: return "The certificate of the other server has expired";
    case 23: return "The certificate of the other server was withdrawn";
    case 62: case 64: return "The certificate of the other server is for another name";
    default: return "The certificate of the other server is not correct";
  }
}

// Waits for what OpenSSL needs (2: to read, 3: to write). 0: the time was up. -1: it was a real mistake.
static int an_ssl_wait(an_fetch_conn *c, int wants, int64_t until) {
  return wants != 2 && wants != 3 ? -1 : an_wait_net(c->net, wants == 2 ? POLLIN : POLLOUT, until) != 0;
}

static bool an_fetch_greet(an_fetch_conn *c, int64_t until, an_fetch_error *e) {
  c->in_len = 0; // what came before was not protected
  for (;;) {
    an_off_thread(an_fetch_greet_step, c);
    if (c->answer == 1) return c->has_tls = true;
    int more = an_ssl_wait(c, c->wants, until);
    if (!more) return an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_LATE);
    if (more < 0) return an_fetch_failed(e, AN_FETCH_NETWORK, an_fetch_tls_reason(c->verdict));
  }
}

static bool an_fetch_send(an_fetch_conn *c, const char *data, int64_t len, int64_t until) {
  if (!c->tls) return an_fetch_put(c, data, len, until);
  while (len) {
    an_ssl.ERR_clear_error();
    int n = an_ssl.SSL_write(c->safe, data, len > 16384 ? 16384 : (int)len);
    if (n > 0) data += n, len -= n;
    else if (an_ssl_wait(c, an_ssl.SSL_get_error(c->safe, n), until) <= 0) return false;
  }
  return true;
}

// The next readable bytes, in `plain`. 0: a proper end. -1: broken. -2: the time was up.
static int an_fetch_read(an_fetch_conn *c, int64_t until) {
  c->plain = c->in;
  c->in_len = 0;
  if (!c->tls) return an_fetch_more(c, until);
  for (;;) {
    an_ssl.ERR_clear_error();
    int n = an_ssl.SSL_read(c->safe, c->in, AN_FETCH_ROOM);
    if (n > 0) return n;
    int wants = an_ssl.SSL_get_error(c->safe, n);
    if (wants == 6) return 0; // the TLS goodbye. Without it, someone may have cut the answer short
    int more = an_ssl_wait(c, wants, until);
    if (more <= 0) return more ? -1 : -2;
  }
}
#endif
