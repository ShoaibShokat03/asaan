// asaan pause site.an "Back at 9 o'clock": the website shows one page until `asaan resume`. A part of web.h.
//
// It is a file in the folder where the website was started, so all copies of the program see it, and it stays after a
// restart. The first line is the text for visitors. The second is the secret of the owner, who can go on looking.

#define AN_PAUSE_FILE "app.pause"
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
