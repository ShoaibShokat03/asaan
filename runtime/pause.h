// asaan pause site.an "Back at 9 o'clock": the website shows one page until `asaan resume`. A part of web.h.
//
// It is a file in the folder where the website was started, so all copies of the program see it, and it stays after a
// restart. The first line is the text for visitors. The second is the secret of the owner, who can go on looking.
//
// With SHARED_REDIS all servers have the same file. Then it has a third line: the number of this pause, which is in Redis too.
// `asaan resume` leaves the file app.resume, so a server that did not run in that moment knows it at its next start.

#define AN_PAUSE_FILE "app.pause"
#define AN_RESUME_FILE "app.resume"
#define AN_PAUSE_LOOK 1000 // milliseconds between two looks at the file
#define AN_PAUSE_COOKIE "asaan_look"
#define AN_PAUSE_PATH "/-look/"

static struct { bool on; int64_t next; char text[1000], secret[80]; } an_pause;
static void an_pause_began(void); // see web.h

static bool an_paused(void) {
  int64_t now = an_net_ms();
  if (now < an_pause.next || an_web_testing) return an_pause.on;
  an_pause.next = now + AN_PAUSE_LOOK;
  errno = 0;
  FILE *f = fopen(AN_PAUSE_FILE, "rb");
  if (!f) {
    if (errno == ENOENT) an_pause.on = false; // else it cannot be read right now, so nothing changes
    return an_pause.on;
  }
  char all[1200] = "", *text = all;
  all[fread(all, 1, sizeof all - 1, f)] = 0;
  fclose(f);
  if (!strncmp(text, "\xEF\xBB\xBF", 3)) text += 3; // some editors put it at the start
  size_t len = strcspn(text, "\r\n");
  char *secret = text + len + strspn(text + len, "\r\n");
  secret[strcspn(secret, "\r\n")] = 0;
  text[len] = 0;
  bool good = len && an_utf8_ok(text, (int64_t)len);
  snprintf(an_pause.text, sizeof an_pause.text, "%s", good ? text : "We are working on this website. Please come back soon.");
  while (!an_utf8_ok(an_pause.text, (int64_t)strlen(an_pause.text))) an_pause.text[strlen(an_pause.text) - 1] = 0; // it was cut to fit
  snprintf(an_pause.secret, sizeof an_pause.secret, "%s", strlen(secret) >= 32 ? secret : "");
  bool was = an_pause.on;
  an_pause.on = true;
  if (!was) an_pause_began();
  return true;
}

// ---------- The same on all servers: only in the first copy ----------

typedef struct { bool on; char text[1000], secret[80], number[20]; } an_pause_state; // number: "" when no other server knows it yet

static void an_pause_line(const char **from, char *to, size_t room) {
  size_t len = strcspn(*from, "\r\n");
  snprintf(to, room, "%.*s", (int)len, *from);
  *from += len;
  if (**from == '\r') ++*from;
  if (**from == '\n') ++*from;
}
static void an_pause_lines(const char *all, an_pause_state *s) {
  if (!strncmp(all, "\xEF\xBB\xBF", 3)) all += 3;
  an_pause_line(&all, s->text, sizeof s->text), an_pause_line(&all, s->secret, sizeof s->secret), an_pause_line(&all, s->number, sizeof s->number);
  while (!an_utf8_ok(s->text, (int64_t)strlen(s->text))) s->text[strlen(s->text) - 1] = 0;
}

static bool an_pause_read(an_pause_state *s) { // false: it cannot be read right now
  *s = (an_pause_state){0};
  errno = 0;
  FILE *f = fopen(AN_PAUSE_FILE, "rb");
  if (!f) return errno == ENOENT;
  char all[1200] = "";
  all[fread(all, 1, sizeof all - 1, f)] = 0;
  bool ok = !ferror(f);
  fclose(f);
  s->on = true;
  an_pause_lines(all, s);
  return ok;
}

static bool an_pause_write(const an_pause_state *s) {
  static bool said;
  bool ok;
  if (s->on) {
    FILE *f = fopen(AN_PAUSE_FILE ".new", "wb");
    ok = f && fprintf(f, "%s\n%s\n%s\n", s->text, s->secret, s->number) > 0;
    if (f && fclose(f)) ok = false;
#ifdef _WIN32
    ok = ok && MoveFileExA(AN_PAUSE_FILE ".new", AN_PAUSE_FILE, MOVEFILE_REPLACE_EXISTING);
#else
    ok = ok && !rename(AN_PAUSE_FILE ".new", AN_PAUSE_FILE);
#endif
  } else ok = !remove(AN_PAUSE_FILE) || errno == ENOENT;
  static int bad; // a copy can read the file right now, so one time says nothing
  bad = ok ? 0 : bad + 1;
  if (bad == 5 && !said) said = true, fprintf(stderr, "Warning: this server cannot %s, so it does not follow `asaan %s` on the other servers\n", s->on ? "write the file app.pause" : "remove the file app.pause", s->on ? "pause" : "resume");
  an_pause.next = 0;
  return ok;
}

// Puts it into Redis. `fresh`: with a new number. Else only when Redis has forgotten it.
static bool an_pause_tell(an_view name, an_pause_state *s, bool fresh) {
  unsigned char some[8];
  if (fresh) {
    if (!an_random(some, sizeof some)) return false;
    for (int i = 0; i < 8; i++) snprintf(s->number + 2 * i, 3, "%02x", some[i]);
  }
  char b[1300];
  int len = snprintf(b, sizeof b - AN_HASH, "pause\n%s\n%s\n%s\n%s\n", s->on ? "on" : "off", s->text, s->secret, s->number);
  if (len < 0 || len >= (int)sizeof b - AN_HASH || !an_hmac(an_servers.key, AN_HASH, b, (size_t)len, (unsigned char *)b + len)) return false;
  return an_servers_ask(fresh ? 3 : 4, (an_view[]){an_view_of("SET"), name, {b, len + AN_HASH}, an_view_of("NX")}, NULL, NULL);
}

// What Redis says. False: nothing that counts.
static bool an_pause_heard(const an_str *found, an_pause_state *s) {
  unsigned char mark[AN_HASH];
  char b[1300] = "";
  int64_t len = found ? found->len - AN_HASH : 0;
  *s = (an_pause_state){0};
  if (len < 12 || len >= (int64_t)sizeof b || !an_hmac(an_servers.key, AN_HASH, found->data, (size_t)len, mark) || !an_same_secret((const char *)mark, found->data + len, AN_HASH)) return false;
  memcpy(b, found->data, (size_t)len);
  if (strncmp(b, "pause\n", 6)) return false;
  const char *from = b + 6;
  char on[8];
  an_pause_line(&from, on, sizeof on);
  an_pause_lines(from, s);
  s->on = !strcmp(on, "on");
  return *s->number;
}

static void an_pause_sync(void) {
  static char known[20];    // the number that this server follows
  static bool began, was;   // was: it was paused at the last look
  char name[96];
  an_view at = an_servers_name(name, "pause", "", 0);
  an_pause_state here, there;
  if (!an_servers.up || !at.len || !an_pause_read(&here)) return;
  FILE *f = fopen(AN_RESUME_FILE, "rb");
  if (f) fclose(f);
  bool opened = f && !here.on;
  if (f && here.on) remove(AN_RESUME_FILE); // it was paused again
  if (!began && *here.number) snprintf(known, sizeof known, "%s", here.number);
  if (here.on && !*here.number) { // `asaan pause` was here
    if (an_pause_tell(at, &here, true) && an_pause_write(&here)) snprintf(known, sizeof known, "%s", here.number), began = was = true;
    return;
  }
  an_str *found = NULL;
  if (!opened) {
    if (!an_servers_ask(2, (an_view[]){an_view_of("GET"), at}, NULL, &found)) return;
    bool ok = an_pause_heard(found, &there);
    if (found) an_release(found);
    if (ok && strcmp(there.number, known)) { // another server was faster
      if ((there.on || here.on) && strcmp(there.number, here.number) && !an_pause_write(&there)) return;
      snprintf(known, sizeof known, "%s", there.number);
      began = true, was = there.on;
      return;
    }
    if (!ok && here.on) an_pause_tell(at, &here, false); // Redis started again, and knows nothing
    opened = began && was && !here.on;
  }
  if (opened) { // `asaan resume` was here
    here = (an_pause_state){0};
    if (!an_pause_tell(at, &here, true)) return;
    remove(AN_RESUME_FILE);
    snprintf(known, sizeof known, "%s", here.number);
  }
  began = true, was = here.on;
}

static bool an_pause_share(void *unused) {
  (void)unused;
  while (!an_servers_ends()) an_pause_sync(), an_servers_rest(AN_PAUSE_LOOK);
  return true;
}

static bool an_pause_same(an_view given) {
  size_t len = strlen(an_pause.secret);
  return len && given.len == (int64_t)len && an_same_secret(given.data, an_pause.secret, len);
}

// Does this visitor have the secret of the owner?
static bool an_pause_may_look(const an_http_request *r) {
  an_str *cookie = an_http_cookie(r, AN_PAUSE_COOKIE);
  bool ok = cookie && an_pause_same(an_str_view(cookie));
  if (cookie) an_release(cookie);
  return ok;
}
