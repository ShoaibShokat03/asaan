// The small web server of the database page. Included by db_page.h.

typedef struct { SOCKET socket; char *data; size_t len, room, whole; } an_desk_visitor; // whole: how long the request is, 0 when not known yet

static bool an_desk_send(SOCKET s, const char *data, size_t len) {
  while (len) {
    int n = (int)send(s, data, len > 65536 ? 65536 : (int)len, 0);
    if (n <= 0) return false;
    data += n, len -= (size_t)n;
  }
  return true;
}

static void an_desk_answer(SOCKET s, const char *status, const char *type, const char *data, size_t len) {
  char head[700];
  snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\n"
    "Content-Security-Policy: default-src 'none'; script-src 'self'; style-src 'self'; img-src data:; connect-src 'self'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'\r\nConnection: close\r\n\r\n", status, type, len);
  if (an_desk_send(s, head, strlen(head))) an_desk_send(s, data, len);
}

// The text of a header, or NULL.
static const char *an_desk_header(const char *head, const char *name, size_t *len) {
  size_t n = strlen(name);
  for (const char *line = strstr(head, "\r\n"); line; line = strstr(line + 2, "\r\n")) {
    if (_strnicmp(line + 2, name, n) || line[2 + n] != ':') continue;
    const char *p = line + 3 + n;
    p += strspn(p, " ");
    *len = strcspn(p, "\r");
    return p;
  }
  return NULL;
}

static void an_desk_serve(SOCKET s, char *text, size_t len) {
  char *body = strstr(text, "\r\n\r\n") + 4;
  size_t body_len = len - (size_t)(body - text), n;
  body[-2] = 0; // so the headers end here
  const char *host = an_desk_header(text, "Host", &n);
  if (host) n = strcspn(host, ":\r");
  // Another website could give its own name the address of this computer. So the name must be ours.
  if (!host || n != 9 || (memcmp(host, "localhost", 9) && memcmp(host, "127.0.0.1", 9))) return an_desk_answer(s, "403 Forbidden", "text/plain", "Open http://localhost\n", 22);
  bool get = !strncmp(text, "GET /", 5), post = !strncmp(text, "POST /", 6);
  if (!get && !post) return an_desk_answer(s, "405 Method Not Allowed", "text/plain", "", 0);
  const char *path = text + (get ? 4 : 5);
  size_t path_len = strcspn(path, " ?\r\n");
#define AN_DESK_AT(name) (path_len == sizeof name - 1 && !memcmp(path, name, sizeof name - 1))
  if (get) { // the page itself has nothing secret
    if (AN_DESK_AT("/")) return an_desk_answer(s, "200 OK", "text/html", AN_DESK_HTML, sizeof AN_DESK_HTML - 1);
    if (AN_DESK_AT("/page.css")) return an_desk_answer(s, "200 OK", "text/css", an_desk_css, sizeof an_desk_css - 1);
    if (AN_DESK_AT("/page.js")) return an_desk_answer(s, "200 OK", "text/javascript", an_desk_js, sizeof an_desk_js - 1);
    return an_desk_answer(s, "404 Not Found", "text/plain", "", 0);
  }
  // A page of another website cannot send this header, and does not know the key.
  const char *key = an_desk_header(text, "X-Asaan-Key", &n);
  unsigned char other = n != 32;
  for (int i = 0; key && !other && i < 32; i++) other |= (unsigned char)(key[i] ^ an_desk_key[i]);
  if (!key || other) return an_desk_answer(s, "403 Forbidden", "application/json", "{\"key\":true}", 12);

  const char *query = path[path_len] == '?' ? path + path_len + 1 : "";
  bool is_import = AN_DESK_AT("/import");
  an_desk_form f = is_import ? an_desk_read_form(query, strcspn(query, " \r\n")) : an_desk_read_form(body, body_len);
  const an_str *base = an_desk_get(&f, "", "base"), *table = an_desk_get(&f, "", "table");
  const an_desk_base *d = NULL;
  const an_db_table *t = NULL;
  an_db_buf b = {0};
  for (int i = 0; i < an_desk_count; i++) if (an_desk_is(base, an_desk_bases[i].name)) d = &an_desk_bases[i];
  for (int i = 0; d && i < d->count; i++) if (an_desk_is(table, d->tables[i]->name)) t = d->tables[i];
  const char *type = "application/json";
  if (AN_DESK_AT("/start")) an_desk_start_page(&b);
  else if (d && AN_DESK_AT("/sql")) an_desk_sql(d, &f, &b);
  else if (!t) an_desk_say(&b, "This table is not in the program any more. Stop the page and start it again");
  else if (AN_DESK_AT("/rows")) an_desk_rows(d, t, &f, &b);
  else if (AN_DESK_AT("/row")) an_desk_row(d, t, &f, &b);
  else if (AN_DESK_AT("/save")) an_desk_save(d, t, &f, &b);
  else if (AN_DESK_AT("/delete")) an_desk_delete(d, t, &f, &b);
  else if (AN_DESK_AT("/export")) { if (an_desk_export(d, t, &f, &b)) type = "text/csv"; }
  else if (is_import) an_desk_import(d, t, &f, body, body_len, &b);
  else an_desk_say(&b, "This page is not known");
#undef AN_DESK_AT
  an_desk_answer(s, "200 OK", type, b.data, b.len);
  free(b.data);
  an_desk_free_form(&f);
}

static bool an_desk_browser(const char *address) {
  if (getenv("ASAAN_NO_BROWSER")) return false; // for the tests
#ifdef _WIN32
  return (INT_PTR)ShellExecuteA(NULL, "open", address, NULL, NULL, SW_SHOWNORMAL) > 32;
#else
#ifdef __APPLE__
  const char *program = "open";
#else
  const char *program = "xdg-open";
  if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return false;
#endif
  pid_t child = fork();
  if (!child) {
    if (!freopen("/dev/null", "w", stderr) || !freopen("/dev/null", "w", stdout)) _exit(1);
    execlp(program, program, address, (char *)NULL);
    _exit(1);
  }
  return child > 0;
#endif
}

static SOCKET an_desk_listen(int port) {
  SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == INVALID_SOCKET) return s;
  int yes = 1;
#ifdef _WIN32
  setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&yes, sizeof yes);
#else
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET;
  a.sin_port = htons((unsigned short)port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK); // nobody outside this computer
  if (!bind(s, (struct sockaddr *)&a, sizeof a) && !listen(s, 32)) return s;
  closesocket(s);
  return INVALID_SOCKET;
}

// True when the whole request is here.
static bool an_desk_ready(an_desk_visitor *v) {
  if (!v->whole) {
    char *end = strstr(v->data, "\r\n\r\n");
    if (!end) return false;
    size_t n, size = 0;
    const char *length = an_desk_header(v->data, "Content-Length", &n);
    if (length && length < end) size = (size_t)strtoull(length, NULL, 10);
    v->whole = (size_t)(end + 4 - v->data) + (size > AN_DESK_BODY ? (size_t)AN_DESK_BODY + 1 : size);
  }
  return v->len >= v->whole;
}

// The settings of the program say where `db` is. Here nothing is made or changed, so a missing file is not made.
static int64_t an_desk_who(char *place, size_t room) { return snprintf(place, room, "asaan db"), 0; }

static void an_desk_main(void) {
  an_past_who = an_desk_who;
  an_db_error e = {0};
  an_str *url = an_data_code_url ? an_data_code_url : an_web_setting("DATABASE_URL");
  if (!url) url = an_from_c("sqlite:app.db");
  an_str *password = an_data_code_password ? an_data_code_password : an_web_setting("DATABASE_PASSWORD");
  if (!an_data_remember_address(&an_db_main, url, password, &e)) an_data_stop(&e);
  an_db_wipe(url->data, (size_t)url->len);
  an_release(url);
  if (password) an_db_wipe(password->data, (size_t)password->len), an_release(password);
}

static void an_desk_run(const char *program, const an_desk_base *bases, int count, bool edit) {
  unsigned char random[16];
  an_desk_program = program, an_desk_bases = bases, an_desk_count = count, an_desk_edit = edit;
  if (!SystemFunction036(random, sizeof random)) an_stop(0, "The computer gives no random numbers, so the page cannot be protected");
  for (int i = 0; i < 16; i++) snprintf(an_desk_key + i * 2, 3, "%02x", random[i]);
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data)) an_stop(0, "Windows gives no network, so the page cannot be shown");
#else
  signal(SIGPIPE, SIG_IGN);
#endif
  SOCKET door = INVALID_SOCKET;
  int port = AN_DESK_PORT;
  while ((door = an_desk_listen(port)) == INVALID_SOCKET && ++port < AN_DESK_PORT + AN_DESK_PORTS) {}
  if (door == INVALID_SOCKET) an_stop(0, "There is no free port for the page. Close another `asaan db` first");
  char address[100];
  snprintf(address, sizeof address, "http://localhost:%d/#key=%s", port, an_desk_key);
  bool opened = an_desk_browser(address);
  printf("%s: %s\n", opened ? "The database page is open in your browser" : "Open this in your browser", address);
  for (int i = 0; i < count; i++) if (!an_desk_near(bases[i].base)) printf("`%s` is on another computer (%s): %s\n", bases[i].name, bases[i].base->host, edit ? "CHANGES GO TO THAT DATABASE" : "only for reading. --edit allows changes");
  puts("To stop it, press Ctrl+C or close this window.");
  fflush(stdout);

  static an_desk_visitor visitors[AN_DESK_VISITORS]; // a browser can open a connection and say nothing for a while, so nobody waits for another one
  int now = 0;
  for (;;) {
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(door, &ready);
    SOCKET top = door;
    for (int i = 0; i < now; i++) {
      FD_SET(visitors[i].socket, &ready);
      if (visitors[i].socket > top) top = visitors[i].socket;
    }
    if (select((int)top + 1, &ready, NULL, NULL, NULL) < 0) continue;
    for (int i = now - 1; i >= 0; i--) {
      an_desk_visitor *v = &visitors[i];
      if (!FD_ISSET(v->socket, &ready)) continue;
      if (v->room - v->len < 65536 + 1) {
        v->room = (v->room + 65536) * 2;
        v->data = realloc(v->data, v->room);
        if (!v->data) an_stop(0, "The computer is out of memory");
      }
      int n = (int)recv(v->socket, v->data + v->len, 65536, 0);
      if (n > 0) v->data[v->len += (size_t)n] = 0;
      bool whole = n > 0 && an_desk_ready(v), big = !whole && (v->whole ? v->whole : v->len) > (v->whole ? AN_DESK_BODY : AN_DESK_HEAD);
      if (n > 0 && !whole && !big) continue;
      static const char limit[] = "{\"error\":\"This file is too big. The limit is 64 MB\"}";
      if (big) an_desk_answer(v->socket, "200 OK", "application/json", limit, sizeof limit - 1);
      else if (whole) an_desk_serve(v->socket, v->data, v->len);
      fflush(stdout);
      closesocket(v->socket);
      free(v->data);
      if (i != --now) *v = visitors[now];
    }
    if (!FD_ISSET(door, &ready)) continue;
    SOCKET s = accept(door, NULL, NULL);
    if (s == INVALID_SOCKET) continue;
    if (now == AN_DESK_VISITORS) { // the oldest one goes
      closesocket(visitors[0].socket), free(visitors[0].data);
      memmove(visitors, visitors + 1, sizeof *visitors * (size_t)--now);
    }
#ifdef _WIN32
    DWORD time = 10000;
#else
    struct timeval time = {10, 0};
#endif
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&time, sizeof time);
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&time, sizeof time);
    visitors[now++] = (an_desk_visitor){.socket = s};
  }
}
