// HTTPS for websites: its settings, the small server that sends people from http to https, and what else changes
// for a page that came that way. A part of web.h. The connections themselves are in tls.h.
#ifndef AN_HTTPS_H
#define AN_HTTPS_H

static struct {
  an_tls_keys *keys;     // NULL: no HTTPS
  bool own;              // made here, for trying. Browsers do not trust it
  long port, http_port;  // http_port: 0 for none
  char hsts[60];
  char proofs[1000];     // ACME_FOLDER
  an_http_server *second;
} an_https;

// Did the visitor come over HTTPS? A proxy with HTTPS says so itself, but only one that the owner named counts.
static bool an_web_is_https(const an_http_request *r) {
  an_view said;
  if (r->secure) return true;
  return an_http_header(r, "x-forwarded-proto", &said) && an_view_same(said, an_view_of("https")) && an_web_is_proxy(r->address);
}

// Over HTTPS every cookie can be secure, also at home.
static bool an_web_cookie_over_http(const an_http_request *r) { return an_web_is_home(r) && !an_web_is_https(r); }

// Browsers remember this, and then never use http for this name. For localhost and plain addresses that would only
// disturb other programs.
static void an_https_mark(const an_http_request *r, an_http_response *out) {
  an_view host;
  if (!r->secure || !*an_https.hsts || an_web_is_home(r) || !an_http_header(r, "host", &host)) return;
  bool letters = false;
  for (int64_t i = 0; i < host.len && host.data[i] != ':'; i++) letters |= an_lower(host.data[i]) >= 'a' && an_lower(host.data[i]) <= 'z';
  if (letters) an_http_set_header(out, an_view_of("Strict-Transport-Security"), an_view_of(an_https.hsts));
}

// ---------- The proof for a certificate ----------

// Let's Encrypt asks for a file at this address. Its program puts it into the folder ACME_FOLDER.
static bool an_https_proof(const an_http_request *r, an_http_response *out) {
  static const char start[] = "/.well-known/acme-challenge/";
  const int n = sizeof start - 1;
  an_view path = an_str_view(r->path);
  if (!*an_https.proofs || path.len <= n || memcmp(path.data, start, (size_t)n)) return false;
  bool ok = an_view_is(r->method, "GET") || an_view_is(r->method, "HEAD");
  for (int64_t i = n; i < path.len; i++) {
    char c = an_lower(path.data[i]);
    ok = ok && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_');
  }
  if (!ok || !an_http_file(r, out, an_https.proofs, (an_view){path.data + 1, path.len - 1})) an_http_send(out, 404, "text/plain; charset=utf-8", an_view_of("This page does not exist"));
  return true;
}

// ---------- From http to https ----------

static void an_https_go(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_view host;
  if (an_https_proof(r, out)) return;
  bool ok = an_http_header(r, "host", &host) && host.len && r->target.len && *r->target.data == '/';
  int64_t n = 0;
  if (ok) {
    if (*host.data == '[') while (n < host.len && host.data[n - (n > 0)] != ']') n++;
    else while (n < host.len && host.data[n] != ':') n++;
  }
  for (int64_t i = 0; i < n; i++) {
    char c = an_lower(host.data[i]);
    ok = ok && ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || strchr("-._[]:", c));
  }
  if (!ok || !n) { an_http_send(out, 400, "text/plain; charset=utf-8", an_view_of("This website uses https. Write https:// in the address")); return; }
  char port[20] = "";
  if (an_https.port != 443) snprintf(port, sizeof port, ":%ld", an_https.port);
  an_bytes to = {0};
  an_grow_add(&to, "https://", 8);
  an_grow_add(&to, host.data, n);
  an_grow_add(&to, port, (int64_t)strlen(port));
  an_grow_add(&to, r->target.data, r->target.len);
  if (!to.failed) an_http_set_header(out, an_view_of("Location"), (an_view){to.data, to.len});
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("max-age=3600")); // so that a mistake does not stay for ever
  an_http_send(out, 308, "text/plain; charset=utf-8", an_view_of("This website uses https"));
  an_grow_free(&to);
}

// ---------- The settings ----------

static bool an_https_path(const char *name, an_tls_letter out[AN_TLS_PATH]) {
  an_str *s = an_web_setting(name);
  memset(out, 0, AN_TLS_PATH * sizeof *out);
  if (!s) return false;
  char b[200];
  snprintf(b, sizeof b, "The setting %s is too long. It must be the name of a file", name);
#ifdef _WIN32
  if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s->data, (int)s->len, out, AN_TLS_PATH - 1)) an_stop(0, b);
#else
  if (s->len >= AN_TLS_PATH) an_stop(0, b);
  memcpy(out, s->data, (size_t)s->len);
#endif
  an_release(s);
  return true;
}

#ifdef AN_DEV
// `asaan dev --https`: the certificate stays the same after every build, so that the browser asks only once.
static void an_https_home(an_tls_files *f) {
#ifdef _WIN32
  const wchar_t *base = _wgetenv(L"LOCALAPPDATA");
  wchar_t folder[AN_TLS_PATH - 20];
  if (!base || wcslen(base) > AN_TLS_PATH - 60) an_stop(0, "There is no folder for the certificate of this computer");
  _snwprintf(folder, AN_TLS_PATH - 20, L"%ls\\Asaan", base);
  CreateDirectoryW(folder, NULL);
  wcscat(folder, L"\\https");
  CreateDirectoryW(folder, NULL);
  _snwprintf(f->cert, AN_TLS_PATH, L"%ls\\localhost.pem", folder);
  _snwprintf(f->key, AN_TLS_PATH, L"%ls\\localhost.key", folder);
  bool none = GetFileAttributesW(f->cert) == INVALID_FILE_ATTRIBUTES;
#else
  const char *home = getenv("HOME"), *chosen = getenv("XDG_CACHE_HOME"), *more = "";
  char folder[AN_TLS_PATH - 20];
  if (chosen && *chosen == '/') home = chosen;
  else more = "/.cache";
  if (!home || *home != '/' || strlen(home) > AN_TLS_PATH - 60) an_stop(0, "There is no folder for the certificate of this computer");
  snprintf(folder, sizeof folder, "%s%s", home, more), mkdir(folder, 0700);
  strcat(folder, "/asaan"), mkdir(folder, 0755);
  strcat(folder, "/https"), mkdir(folder, 0700); // only you can read the key
  snprintf(f->cert, sizeof f->cert, "%s/localhost.pem", folder);
  snprintf(f->key, sizeof f->key, "%s/localhost.key", folder);
  bool none = access(f->cert, R_OK) != 0;
#endif
  an_https.own = true;
  char why[300];
  if (none) { if (!an_tls_make(f->cert, f->key)) an_stop(0, AN_SYSTEM " could not make a certificate for this computer"); }
  an_owner *owner = an_owner_use(NULL);
  an_https.keys = an_tls_load(f, why);
  an_owner_use(owner);
  if (an_https.keys && !*an_https.keys->note) return;
  an_tls_leave(an_https.keys); // it has ended, or the files are broken
  an_https.keys = NULL;
  if (!an_tls_make(f->cert, f->key)) an_stop(0, AN_SYSTEM " could not make a certificate for this computer");
}
#endif

// Before the server starts. The files are read now, so that a mistake in them is seen at once.
static void an_https_start(void) {
  an_tls_files f = {0};
  char why[300], line[400];
  bool on = an_https_path("HTTPS_CERT", f.cert), key = an_https_path("HTTPS_KEY", f.key);
  if (key && !on) an_stop(0, "HTTPS_KEY is set, but HTTPS_CERT is missing. It must be the file of the certificate");
  an_str *s = an_web_setting("HTTP2");
  if (s) {
    f.no_two = an_view_is(an_str_view(s), "off");
    if (!f.no_two && !an_view_is(an_str_view(s), "on")) an_stop(0, "The setting HTTP2 must be on or off");
    an_release(s);
  }
  if ((s = an_web_setting("HTTPS_PASSWORD"))) {
    bool fits = s->len < (int64_t)sizeof f.password;
    if (fits) memcpy(f.password, s->data, (size_t)s->len);
    an_tls_wipe(s->data, (size_t)s->len);
    an_release(s);
    if (!fits) an_stop(0, "HTTPS_PASSWORD is too long");
  }
  if ((s = an_web_setting("ACME_FOLDER"))) {
    if (s->len >= (int64_t)sizeof an_https.proofs) an_stop(0, "The setting ACME_FOLDER is too long. It must be the name of a folder");
    snprintf(an_https.proofs, sizeof an_https.proofs, "%.*s", (int)s->len, s->data);
    an_release(s);
  }
#ifdef AN_DEV
  if (!on && getenv("ASAAN_DEV_HTTPS")) on = true, an_https_home(&f);
#endif
  an_https.http_port = (long)an_web_setting_number("HTTP_PORT", 0, 1, 65535);
  int days = (int)an_web_setting_number("HSTS_DAYS", 30, 0, 3650);
  an_owner *owner = an_owner_use(NULL); // they belong to no visit
  if (on && !an_https.keys) an_https.keys = an_tls_load(&f, why);
  an_owner_use(owner);
  if (on && !an_https.keys) {
    an_tls_wipe(&f, sizeof f);
    snprintf(line, sizeof line, "The website could not start with https: %s", why);
    an_stop(0, line);
  }
  an_tls_wipe(&f, sizeof f);
  if (!on && an_https.http_port) an_stop(0, "HTTP_PORT sends people to https, but https is not on. Set HTTPS_CERT and HTTPS_KEY too, or use PORT");
  if (!on) return;
  if (*an_https.keys->note) an_http_log(an_https.keys->note);
  if (days && !an_https.own) snprintf(an_https.hsts, sizeof an_https.hsts, "max-age=%lld", (long long)days * 86400);
}

// When the server listens already.
static void an_https_begin(an_http_server *s, const char *host, long port) {
  const char *reason;
  char message[300];
  an_https.port = port;
  if (!an_https.keys) return;
  s->keys = an_https.keys; // belongs to the server now
  s->keys_seen = an_net_ms();
  an_https.keys = NULL;
  if (!an_https.http_port || an_core) return; // the first copy does this for all
  an_http_limits limits = an_http_normal;
  limits.max_body = 1 << 16;
  an_https.second = an_http_listen(host, (int)an_https.http_port, &limits, an_https_go, NULL, &reason);
  if (an_https.second) return;
  snprintf(message, sizeof message, "The website could not start on port %ld, which HTTP_PORT asks for: %s", an_https.http_port, reason);
  an_stop(0, message);
}

static void an_https_end(void) {
  if (!an_https.second) return;
  an_http_stop(an_https.second);
  an_http_run(an_https.second); // until its last answer is sent
  an_https.second = NULL;
}

#endif
