// Linux and macOS: TLS for the server of http.h, made with OpenSSL. The functions are explained in tls.h.
//
// OpenSSL is opened when the first certificate is loaded, so a program without https does not need it. Nothing is
// written to the disk, except by an_tls_make.
#ifndef AN_POSIX_TLS_H
#define AN_POSIX_TLS_H
#include <stdarg.h>

// Everything here is a pointer to something inside OpenSSL, so its headers are not needed.
#define AN_TLS_CALLS(X) \
  X(const void *, TLS_server_method, (void)) X(void *, SSL_CTX_new, (const void *)) X(void, SSL_CTX_free, (void *)) X(long, SSL_CTX_ctrl, (void *, int, long, void *)) \
  X(unsigned long, SSL_CTX_set_options, (void *, unsigned long)) X(int, SSL_CTX_set_cipher_list, (void *, const char *)) \
  X(int, SSL_CTX_use_certificate, (void *, void *)) X(int, SSL_CTX_use_PrivateKey, (void *, void *)) \
  X(void, SSL_CTX_set_alpn_select_cb, (void *, int (*)(void *, const unsigned char **, unsigned char *, const unsigned char *, unsigned, void *), void *)) \
  X(void *, SSL_new, (void *)) X(void, SSL_free, (void *)) X(int, SSL_set_fd, (void *, int)) X(int, SSL_accept, (void *)) X(int, SSL_get_error, (const void *, int)) \
  X(int, SSL_read, (void *, void *, int)) X(int, SSL_write, (void *, const void *, int)) X(int, SSL_pending, (const void *)) X(int, SSL_shutdown, (void *)) \
  X(void, SSL_get0_alpn_selected, (const void *, const unsigned char **, unsigned *)) X(void, ERR_clear_error, (void)) \
  X(void *, BIO_new_mem_buf, (const void *, int)) X(void *, BIO_new, (const void *)) X(const void *, BIO_s_mem, (void)) X(long, BIO_ctrl, (void *, int, long, void *)) X(int, BIO_free, (void *)) \
  X(void *, PEM_read_bio_X509, (void *, void **, int (*)(char *, int, int, void *), void *)) X(void *, PEM_read_bio_PrivateKey, (void *, void **, int (*)(char *, int, int, void *), void *)) \
  X(int, PEM_write_bio_X509, (void *, void *)) X(int, PEM_write_bio_PrivateKey, (void *, void *, const void *, unsigned char *, int, void *, void *)) \
  X(void *, X509_new, (void)) X(void, X509_free, (void *)) X(int, X509_check_private_key, (void *, void *)) X(void *, X509_get_subject_name, (const void *)) \
  X(void *, X509_get_issuer_name, (const void *)) X(int, X509_NAME_cmp, (const void *, const void *)) X(const void *, X509_get0_notBefore, (const void *)) \
  X(const void *, X509_get0_notAfter, (const void *)) X(int, X509_cmp_current_time, (const void *)) \
  X(int, X509_set_version, (void *, long)) X(void *, X509_get_serialNumber, (void *)) X(int, ASN1_INTEGER_set, (void *, long)) X(void *, X509_getm_notBefore, (const void *)) \
  X(void *, X509_getm_notAfter, (const void *)) X(void *, X509_gmtime_adj, (void *, long)) X(int, X509_set_pubkey, (void *, void *)) X(int, X509_set_issuer_name, (void *, const void *)) \
  X(int, X509_NAME_add_entry_by_txt, (void *, const char *, int, const unsigned char *, int, int, int)) X(void *, X509V3_EXT_conf_nid, (void *, void *, int, const char *)) \
  X(int, X509_add_ext, (void *, void *, int)) X(void, X509_EXTENSION_free, (void *)) X(int, X509_sign, (void *, void *, const void *)) X(const void *, EVP_sha256, (void)) \
  X(void, EVP_PKEY_free, (void *)) X(void *, EVP_PKEY_CTX_new_id, (int, void *)) X(void, EVP_PKEY_CTX_free, (void *)) X(int, EVP_PKEY_keygen_init, (void *)) \
  X(int, EVP_PKEY_CTX_ctrl_str, (void *, const char *, const char *)) X(int, EVP_PKEY_keygen, (void *, void **)) \
  X(void *, d2i_PKCS12_bio, (void *, void **)) X(void, PKCS12_free, (void *)) X(int, PKCS12_mac_present, (const void *)) X(int, PKCS12_verify_mac, (void *, const char *, int)) \
  X(int, PKCS12_parse, (void *, const char *, void **, void **, void **)) X(int, OPENSSL_sk_num, (const void *)) X(void *, OPENSSL_sk_value, (const void *, int)) X(void, OPENSSL_sk_free, (void *))

static struct {
  bool ready;
#define AN_TLS_CALL(result, name, inputs) result (*name) inputs;
  AN_TLS_CALLS(AN_TLS_CALL)
#undef AN_TLS_CALL
} an_tls_os;

// NULL, or what is missing.
static const char *an_tls_start(void) { // the first time not at the same time as another call
  if (an_tls_os.ready) return NULL;
  void *library = an_ssl_library();
  if (!library) return "https needs OpenSSL 3 (libssl) on this computer, but it was not found";
#define AN_TLS_CALL(result, name, inputs) \
  void *found_##name = dlsym(library, #name); \
  if (!found_##name) return "The OpenSSL on this computer does not have " #name; \
  memcpy(&an_tls_os.name, &found_##name, sizeof found_##name);
  AN_TLS_CALLS(AN_TLS_CALL)
#undef AN_TLS_CALL
  an_tls_os.ready = true;
  return NULL;
}

// Like an_wipe, which is not in every program.
static void an_tls_wipe(void *p, size_t len) {
  if (p && len) memset(p, 0, len);
  __asm__ volatile("" : : "r"(p) : "memory");
}

typedef struct { uint64_t changed, size; } an_tls_state; // of a file

typedef struct an_tls_keys {
  volatile LONG users;
  void *settings; // SSL_CTX *
  bool no_two;
  an_tls_files files;
  an_tls_state cert, key;
  char note[300]; // for the owner of the website, such as: the certificate has ended
} an_tls_keys;

// ---------- Files ----------

static an_tls_state an_tls_state_of(const char *path) {
  struct stat info;
  if (!*path || stat(path, &info)) return (an_tls_state){0};
#ifdef __APPLE__
  const struct timespec t = info.st_mtimespec;
#else
  const struct timespec t = info.st_mtim;
#endif
  return (an_tls_state){(uint64_t)t.tv_sec * 1000000000u + (uint64_t)t.tv_nsec, (uint64_t)info.st_size};
}

static bool an_tls_look(const an_tls_keys *k) {
  an_tls_state cert = an_tls_state_of(k->files.cert), key = an_tls_state_of(k->files.key);
  return memcmp(&cert, &k->cert, sizeof cert) || memcmp(&key, &k->key, sizeof key);
}

// The whole file with a 0 after it, or NULL.
static char *an_tls_read_file(const char *path, int *len) {
  struct stat info;
  char *b = NULL;
  DWORD got = 0;
  *len = 0;
  int f = open(path, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
  if (f < 0) return NULL;
  if (!fstat(f, &info) && S_ISREG(info.st_mode) && info.st_size > 0 && info.st_size < 1 << 20 && (b = malloc((size_t)info.st_size + 1))) {
    if (ReadFile(f, b, (DWORD)info.st_size, &got, NULL) && got == info.st_size) b[got] = 0, *len = (int)got;
    else an_tls_wipe(b, (size_t)info.st_size), free(b), b = NULL;
  }
  close(f);
  return b;
}

// ---------- Loading ----------

#define AN_TLS_MOST 100
typedef struct {
  const char *path;
  an_tls_keys *keys;
  void *key;                 // EVP_PKEY *
  void *certs[AN_TLS_MOST];  // X509 *
  int count, ours;           // ours: the place of the certificate of the website
  char *why;                 // 300 letters
} an_tls_loading;

static bool an_tls_no(an_tls_loading *l, const char *format, ...) __attribute__((format(printf, 2, 3)));
static bool an_tls_no(an_tls_loading *l, const char *format, ...) {
  va_list args;
  va_start(args, format);
  vsnprintf(l->why, 300, format, args);
  va_end(args);
  return false;
}

// The last part of a path, for messages.
static const char *an_tls_name(const char *path, char out[200]) {
  const char *slash = strrchr(path, '/');
  snprintf(out, 200, "%s", slash ? slash + 1 : path);
  return out;
}

// Without this, OpenSSL would ask for a password in the terminal.
static int an_tls_no_password(char *to, int room, int writes, void *data) { return (void)to, (void)room, (void)writes, (void)data, -1; }

static int an_tls_count(const char *text, const char *what) {
  int n = 0;
  while ((text = strstr(text, what))) n++, text += strlen(what);
  return n;
}

static bool an_tls_load_key(an_tls_loading *l, const char *text, int len, bool only) {
  char file[200];
  an_tls_name(l->path, file);
  if (!strstr(text, "PRIVATE KEY-----")) return only ? an_tls_no(l, "There is no private key in %s. It must have a line with BEGIN PRIVATE KEY", file) : an_tls_no(l, "The private key is missing. Set HTTPS_KEY to its file");
  if (strstr(text, "BEGIN ENCRYPTED PRIVATE KEY")) return an_tls_no(l, "The private key in %s has a password. Use a key without a password", file);
  void *from = an_tls_os.BIO_new_mem_buf(text, len);
  if (from) l->key = an_tls_os.PEM_read_bio_PrivateKey(from, NULL, an_tls_no_password, NULL), an_tls_os.BIO_free(from);
  return l->key || an_tls_no(l, "The private key in %s is not correct, or it has a password. Use a key without a password", file);
}

static bool an_tls_load_pem(an_tls_loading *l, const char *text, int len) {
  char file[200];
  int want = an_tls_count(text, "-----BEGIN CERTIFICATE-----") + an_tls_count(text, "-----BEGIN X509 CERTIFICATE-----");
  if (!want) return an_tls_no(l, "There is no certificate in %s. It must have a line with BEGIN CERTIFICATE", an_tls_name(l->path, file));
  void *from = an_tls_os.BIO_new_mem_buf(text, len);
  if (!from) return an_tls_no(l, "There is not enough memory");
  while (l->count < want && l->count < AN_TLS_MOST && (l->certs[l->count] = an_tls_os.PEM_read_bio_X509(from, NULL, an_tls_no_password, NULL))) l->count++;
  an_tls_os.BIO_free(from);
  if (l->count < want) return an_tls_no(l, "A certificate in %s is not correct", an_tls_name(l->path, file));
  if (!*l->keys->files.key) return an_tls_load_key(l, text, len, false);
  l->path = l->keys->files.key;
  int key_len;
  char *key = an_tls_read_file(l->path, &key_len);
  if (!key) return an_tls_no(l, "The file %s cannot be read", an_tls_name(l->path, file));
  bool ok = an_tls_load_key(l, key, key_len, true);
  an_tls_wipe(key, (size_t)key_len);
  free(key);
  return ok;
}

static bool an_tls_load_pfx(an_tls_loading *l, const char *data, int len) {
  const char *password = l->keys->files.password;
  char file[200];
  void *from = an_tls_os.BIO_new_mem_buf(data, len), *box = from ? an_tls_os.d2i_PKCS12_bio(from, NULL) : NULL, *cert = NULL, *more = NULL;
  an_tls_name(l->path, file);
  if (from) an_tls_os.BIO_free(from);
  bool right = box && (!an_tls_os.PKCS12_mac_present(box) || an_tls_os.PKCS12_verify_mac(box, password, -1) || (!*password && an_tls_os.PKCS12_verify_mac(box, NULL, 0)));
  bool ok = right && an_tls_os.PKCS12_parse(box, password, &l->key, &cert, &more);
  if (cert) l->certs[l->count++] = cert;
  for (int i = 0, n = more ? an_tls_os.OPENSSL_sk_num(more) : 0; i < n; i++) {
    void *c = an_tls_os.OPENSSL_sk_value(more, i);
    if (l->count < AN_TLS_MOST) l->certs[l->count++] = c;
    else an_tls_os.X509_free(c);
  }
  if (more) an_tls_os.OPENSSL_sk_free(more);
  if (box) an_tls_os.PKCS12_free(box);
  if (box && !right) return an_tls_no(l, "The password of %s is wrong. Set HTTPS_PASSWORD", file);
  if (!ok) return an_tls_no(l, "The file %s is not a correct .pfx file, or it is made in an old way that OpenSSL does not read", file);
  return (l->key && l->count) || an_tls_no(l, "There is no certificate with a private key in %s", file);
}

// Which protocol is used after the greeting: HTTP/2 when the other side can.
static int an_tls_choose(void *ssl, const unsigned char **out, unsigned char *out_len, const unsigned char *in, unsigned len, void *data) {
  (void)ssl;
  for (int two = !((const an_tls_keys *)data)->no_two; two >= 0; two--) {
    const char *name = two ? "h2" : "http/1.1";
    for (unsigned i = 0; i < len && i + 1 + in[i] <= len; i += 1u + in[i])
      if (in[i] == strlen(name) && !memcmp(in + i + 1, name, in[i])) return *out = in + i + 1, *out_len = in[i], 0;
  }
  return 3; // nothing is chosen, and the connection goes on
}

static bool an_tls_open(an_tls_loading *l) {
  for (l->ours = 0; l->ours < l->count && !an_tls_os.X509_check_private_key(l->certs[l->ours], l->key);) l->ours++;
  if (l->ours == l->count) return an_tls_no(l, "The private key does not belong to the certificate");
  void *s = l->keys->settings = an_tls_os.SSL_CTX_new(an_tls_os.TLS_server_method()), *now = l->certs[l->ours];
  if (!s) return an_tls_no(l, "There is not enough memory");
  an_tls_os.SSL_CTX_set_options(s, 1ul << 30 | 1ul << 17); // no new greeting inside a connection, and no compression
  an_tls_os.SSL_CTX_ctrl(s, 33, 1 | 2 | 16, NULL);          // SSL_CTRL_MODE: a part may be written, from another place in memory. Silent connections use little memory
  an_tls_os.SSL_CTX_ctrl(s, 44, 0, NULL);                   // keeps no sessions here. The visitors keep them
  an_tls_os.SSL_CTX_set_alpn_select_cb(s, an_tls_choose, l->keys);
  if (an_tls_os.SSL_CTX_ctrl(s, 123, 0x0303, NULL) != 1 || an_tls_os.SSL_CTX_set_cipher_list(s, "ECDHE+AESGCM:ECDHE+CHACHA20") != 1) return an_tls_no(l, "The OpenSSL on this computer cannot do TLS 1.2");
  if (an_tls_os.SSL_CTX_use_certificate(s, now) != 1 || an_tls_os.SSL_CTX_use_PrivateKey(s, l->key) != 1)
    return an_tls_no(l, "OpenSSL cannot use this certificate for a server. Use an RSA key with 2048 bits or more, or an EC key such as P-256");
  // The certificates between ours and the known ones, each one signed by the next. Everybody has the top one already.
  bool used[AN_TLS_MOST] = {[0] = false};
  used[l->ours] = true;
  for (bool more = true; more;) {
    more = false;
    for (int i = 0; i < l->count && !more; i++) {
      void *c = l->certs[i], *subject = an_tls_os.X509_get_subject_name(c);
      if (used[i] || an_tls_os.X509_NAME_cmp(an_tls_os.X509_get_issuer_name(now), subject) || !an_tls_os.X509_NAME_cmp(an_tls_os.X509_get_issuer_name(c), subject)) continue;
      if (an_tls_os.SSL_CTX_ctrl(s, 89, 1, c) != 1) return an_tls_no(l, "OpenSSL cannot use the certificates between yours and the known ones");
      used[i] = more = true;
      now = c;
    }
  }
  return true;
}

static void an_tls_load_end(an_tls_loading *l) {
  for (int i = 0; i < l->count; i++) an_tls_os.X509_free(l->certs[i]);
  if (l->key) an_tls_os.EVP_PKEY_free(l->key);
  an_tls_os.ERR_clear_error();
}

static void an_tls_keep(an_tls_keys *k) { __atomic_add_fetch(&k->users, 1, __ATOMIC_SEQ_CST); }

static void an_tls_leave(an_tls_keys *k) {
  if (!k || __atomic_sub_fetch(&k->users, 1, __ATOMIC_SEQ_CST)) return;
  if (k->settings) an_tls_os.SSL_CTX_free(k->settings);
  an_tls_wipe(k, sizeof *k); // the password
  free(k);
}

// NULL, and the reason in `why`. It never has a part of the key in it.
static an_tls_keys *an_tls_load(const an_tls_files *files, char why[300]) {
  an_tls_loading l = {.path = files->cert, .why = why};
  char file[200];
  const char *missing = an_tls_start();
  *why = 0;
  if (missing) return snprintf(why, 300, "%s", missing), NULL;
  an_tls_keys *k = l.keys = calloc(1, sizeof *k);
  if (!k) return snprintf(why, 300, "There is not enough memory"), NULL;
  k->users = 1;
  k->files = *files;
  k->no_two = files->no_two;
  k->cert = an_tls_state_of(files->cert); // before reading, so that a later change is always seen
  k->key = an_tls_state_of(files->key);
  an_tls_os.ERR_clear_error();
  int len;
  char *text = an_tls_read_file(files->cert, &len);
  bool ok = text || an_tls_no(&l, "The file %s cannot be read", an_tls_name(files->cert, file));
  ok = ok && (*text == 0x30 ? an_tls_load_pfx(&l, text, len) : an_tls_load_pem(&l, text, len));
  ok = ok && an_tls_open(&l);
  if (ok) {
    bool ended = an_tls_os.X509_cmp_current_time(an_tls_os.X509_get0_notAfter(l.certs[l.ours])) < 0, early = an_tls_os.X509_cmp_current_time(an_tls_os.X509_get0_notBefore(l.certs[l.ours])) > 0;
    if (ended || early) snprintf(k->note, sizeof k->note, ended ? "The certificate in %s has ended. Browsers will refuse the website" : "The certificate in %s is not valid yet. Is the clock of this computer right?", an_tls_name(files->cert, file));
  }
  if (text) an_tls_wipe(text, (size_t)len), free(text);
  an_tls_load_end(&l);
  if (ok) return k;
  an_tls_leave(k);
  return NULL;
}

// ---------- One connection ----------

typedef struct an_tls {
  an_net net;
  an_tls_keys *keys;
  void *ssl;
  bool begun, open, two, failed; // open: the greeting is done. failed: nothing can be sent any more
} an_tls;

static an_tls *an_tls_new(an_tls_keys *keys, an_net net) {
  an_tls *t = an_shared_realloc(NULL, sizeof *t);
  if (!t) return NULL;
  *t = (an_tls){.net = net, .keys = keys, .ssl = an_tls_os.SSL_new(keys->settings)};
  if (!t->ssl || an_tls_os.SSL_set_fd(t->ssl, net) != 1) {
    if (t->ssl) an_tls_os.SSL_free(t->ssl);
    free(t);
    return NULL;
  }
  an_tls_keep(keys);
  return t;
}

static void an_tls_free(an_tls *t) {
  if (!t) return;
  an_tls_os.SSL_free(t->ssl);
  an_tls_leave(t->keys);
  free(t);
}

static bool an_tls_two(const an_tls *t) { return t->two; }

// 2 and 3 are SSL_ERROR_WANT_READ and SSL_ERROR_WANT_WRITE. After most other mistakes OpenSSL must not be used again.
static int an_tls_wants(an_tls *t, int result) {
  int e = an_tls_os.SSL_get_error(t->ssl, result);
  if (e != 2 && e != 3 && e != 6) t->failed = true;
  an_tls_os.ERR_clear_error(); // the list of mistakes belongs to the thread, not to this connection
  return e;
}

static int an_tls_greet(an_tls *t) {
  if (!t->begun) {
    char first;
    ssize_t n = recv(t->net, &first, 1, MSG_PEEK);
    if (n < 0) return an_net_must_wait() ? POLLIN : -1;
    if (!n) return -1;
    if (first != 0x16) { // not TLS
      static const char no[] = "This website uses https. Write https:// in the address\n";
      char b[4096], c = (char)(first | 32);
      for (int i = 0; i < 16 && an_net_read(t->net, b, sizeof b) > 0; i++) {} // or the answer could be lost
      int len = snprintf(b, sizeof b, "HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", (int)sizeof no - 1, no);
      if (c >= 'a' && c <= 'z') an_net_write(t->net, b, len), an_net_end(t->net);
      return -1;
    }
    t->begun = true;
  }
  an_tls_os.ERR_clear_error();
  int done = an_tls_os.SSL_accept(t->ssl);
  if (done != 1) {
    int wants = an_tls_wants(t, done);
    return wants == 2 ? POLLIN : wants == 3 ? POLLOUT : -1;
  }
  const unsigned char *name;
  unsigned len;
  an_tls_os.SSL_get0_alpn_selected(t->ssl, &name, &len);
  t->two = len == 2 && !memcmp(name, "h2", 2);
  t->open = true;
  return AN_TLS_DONE;
}

static int an_tls_write(an_tls *t, const char *from, int64_t len) {
  if (t->failed) return -1;
  if (len <= 0) return 0;
  an_tls_os.ERR_clear_error();
  int n = an_tls_os.SSL_write(t->ssl, from, len > 65536 ? 65536 : (int)len);
  if (n > 0) return n;
  return an_tls_wants(t, n) == 3 ? AN_NET_LATER : -1;
}

static int an_tls_read(an_tls *t, char *to, int len) {
  an_tls_os.ERR_clear_error();
  int n = an_tls_os.SSL_read(t->ssl, to, len);
  if (n > 0) return n;
  int wants = an_tls_wants(t, n);
  return wants == 2 || wants == 3 ? AN_NET_LATER : wants == 6 ? 0 : -1;
}

static bool an_tls_has(const an_tls *t) { return an_tls_os.SSL_pending(t->ssl) > 0; }

static void an_tls_end(an_tls *t) {
  if (!t->open || t->failed) return;
  an_tls_os.ERR_clear_error();
  an_tls_os.SSL_shutdown(t->ssl);
  an_tls_os.ERR_clear_error();
  t->failed = true; // nothing can be sent after this
}

// ---------- A certificate for trying ----------

static bool an_tls_save(const char *path, void *from) {
  char *text;
  long len = an_tls_os.BIO_ctrl(from, 3, 0, &text); // BIO_CTRL_INFO
  int f = len > 0 ? open(path, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600) : -1;
  if (f < 0) return false;
  bool ok = write(f, text, (size_t)len) == len;
  return !close(f) && ok;
}

// Writes a certificate for localhost and its key, in two files. Nobody trusts it, so the browser asks first.
static bool an_tls_make(const char *cert_path, const char *key_path) {
  unsigned number;
  if (an_tls_start() || !an_system_random(&number, sizeof number)) return false;
  void *how = an_tls_os.EVP_PKEY_CTX_new_id(408, NULL), *key = NULL, *cert = an_tls_os.X509_new(), *more = NULL; // 408: EC
  void *key_text = an_tls_os.BIO_new(an_tls_os.BIO_s_mem()), *cert_text = an_tls_os.BIO_new(an_tls_os.BIO_s_mem());
  bool ok = how && cert && key_text && cert_text && an_tls_os.EVP_PKEY_keygen_init(how) == 1 && an_tls_os.EVP_PKEY_CTX_ctrl_str(how, "ec_paramgen_curve", "P-256") == 1 &&
            an_tls_os.EVP_PKEY_keygen(how, &key) == 1;
  if (ok) {
    void *name = an_tls_os.X509_get_subject_name(cert);
    more = an_tls_os.X509V3_EXT_conf_nid(NULL, NULL, 85, "DNS:localhost,IP:127.0.0.1,IP:::1"); // subjectAltName
    ok = more && an_tls_os.X509_set_version(cert, 2) && an_tls_os.ASN1_INTEGER_set(an_tls_os.X509_get_serialNumber(cert), (long)(number >> 2) + 1) &&
         an_tls_os.X509_gmtime_adj(an_tls_os.X509_getm_notBefore(cert), -3600) && an_tls_os.X509_gmtime_adj(an_tls_os.X509_getm_notAfter(cert), 365L * 86400) &&
         an_tls_os.X509_NAME_add_entry_by_txt(name, "CN", 0x1001, (const unsigned char *)"localhost", -1, -1, 0) && an_tls_os.X509_set_issuer_name(cert, name) &&
         an_tls_os.X509_set_pubkey(cert, key) && an_tls_os.X509_add_ext(cert, more, -1) && an_tls_os.X509_sign(cert, key, an_tls_os.EVP_sha256()) &&
         an_tls_os.PEM_write_bio_PrivateKey(key_text, key, NULL, NULL, 0, NULL, NULL) && an_tls_os.PEM_write_bio_X509(cert_text, cert) &&
         an_tls_save(key_path, key_text) && an_tls_save(cert_path, cert_text);
  }
  if (more) an_tls_os.X509_EXTENSION_free(more);
  if (cert) an_tls_os.X509_free(cert);
  if (key) an_tls_os.EVP_PKEY_free(key);
  if (how) an_tls_os.EVP_PKEY_CTX_free(how);
  if (key_text) an_tls_os.BIO_free(key_text);
  if (cert_text) an_tls_os.BIO_free(cert_text);
  an_tls_os.ERR_clear_error();
  return ok;
}
#endif
