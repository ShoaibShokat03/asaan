// email.send(...): gives an email to the mail server that the settings EMAIL_HOST, EMAIL_PORT, EMAIL_USER,
// EMAIL_PASSWORD and EMAIL_FROM describe. The connection is the one of fetch.h, so certificates are always
// checked. Port 465 starts with TLS; every other port must change to TLS (STARTTLS) before anything private is
// sent. Without TLS it only works with a mail server on this computer, and then no password is sent.
#ifndef AN_EMAIL_H
#define AN_EMAIL_H
#include "fetch.h"
#include "std.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { an_str *to, *subject, *text, *html, *from, *reply_to; } an_email; // the last three can be NULL

#define AN_EMAIL_MS 25000           // for everything together, so less than the time of a visit
#define AN_EMAIL_MOST (10 << 20)    // of the text and html together
#define AN_EMAIL_SUBJECT 1000

// ---------- Writing the email ----------

static void an_email_put(an_bytes *b, const char *s) { an_grow_add(b, s, (int64_t)strlen(s)); }

// `line`: a line break after every so many letters. 0: none.
static void an_email_base64(an_bytes *b, const char *s, int64_t len, int line) {
  static const char set[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  int used = 0;
  for (int64_t i = 0; i < len && !b->failed; i += 3) {
    unsigned a = (unsigned char)s[i], c = i + 1 < len ? (unsigned char)s[i + 1] : 0, d = i + 2 < len ? (unsigned char)s[i + 2] : 0;
    char four[4] = {set[a >> 2], set[(a & 3) << 4 | c >> 4], i + 1 < len ? set[(c & 15) << 2 | d >> 6] : '=', i + 2 < len ? set[d & 63] : '='};
    if (line && used == line) an_email_put(b, "\r\n"), used = 0;
    an_grow_add(b, four, 4);
    used += 4;
  }
}

static bool an_email_is_plain(const char *s, int64_t len) {
  for (int64_t i = 0; i < len; i++)
    if (s[i] < 0x20 || s[i] > 0x7E) return false;
  return true;
}

// Text in a header, such as the subject. Other letters than ASCII become =?UTF-8?B?...?= in pieces.
static void an_email_words(an_bytes *b, const char *s, int64_t len) {
  bool code = !an_email_is_plain(s, len) || len > 200;
  for (int64_t i = 0; i + 1 < len; i++) code |= s[i] == '=' && s[i + 1] == '?';
  if (!code) {
    an_grow_add(b, s, len);
    return;
  }
  for (int64_t from = 0, end; from < len; from = end) {
    for (end = from; end < len;) { // never half a letter
      int size = an_utf8_size(s + end, len - end);
      if (!size) size = 1;
      if (end + size - from > 45) break;
      end += size;
    }
    an_email_put(b, from ? "\r\n =?UTF-8?B?" : "=?UTF-8?B?");
    an_email_base64(b, s + from, end - from, 0);
    an_email_put(b, "?=");
  }
}

static bool an_email_has_breaks(const an_str *s) { // also the other control characters
  for (int64_t i = 0; i < s->len; i++)
    if ((unsigned char)s->data[i] < 0x20 || s->data[i] == 0x7F) return true;
  return false;
}

typedef struct { an_view name, address; } an_email_who;

// ali@example.com or: Ali Khan <ali@example.com>
static bool an_email_read_who(const an_str *s, an_email_who *who) {
  an_view all = an_str_view(s);
  if (an_email_has_breaks(s) || s->len > 500 || !an_utf8_ok(s->data, s->len)) return false;
  while (all.len && *all.data == ' ') all.data++, all.len--;
  while (all.len && all.data[all.len - 1] == ' ') all.len--;
  *who = (an_email_who){.address = all};
  const char *open = all.len && all.data[all.len - 1] == '>' ? memchr(all.data, '<', (size_t)all.len) : NULL;
  if (open) {
    who->name = (an_view){all.data, open - all.data};
    who->address = (an_view){open + 1, all.data + all.len - open - 2};
    while (who->name.len && who->name.data[who->name.len - 1] == ' ') who->name.len--;
    if (who->name.len > 1 && *who->name.data == '"' && who->name.data[who->name.len - 1] == '"') who->name.data++, who->name.len -= 2;
  }
  int64_t at = -1;
  const an_view a = who->address;
  for (int64_t i = 0; i < a.len; i++) {
    char c = a.data[i], low = an_lower(c);
    if (c <= ' ' || c > '~' || strchr("<>()[],;:\"\\", c)) return false;
    if (c == '@' && at >= 0) return false;
    if (c == '@') at = i;
    else if (at >= 0 && !((low >= 'a' && low <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '.')) return false;
  }
  return at > 0 && at <= 64 && a.len <= 254 && at + 1 < a.len && a.data[at + 1] != '.' && a.data[a.len - 1] != '.';
}

static void an_email_put_who(an_bytes *b, const char *header, const an_email_who *who) {
  an_email_put(b, header);
  if (who->name.len) {
    if (an_email_is_plain(who->name.data, who->name.len) && who->name.len < 100) {
      an_email_put(b, "\"");
      for (int64_t i = 0; i < who->name.len; i++) {
        if (strchr("\"\\", who->name.data[i])) an_email_put(b, "\\");
        an_grow_add(b, who->name.data + i, 1);
      }
      an_email_put(b, "\"");
    } else an_email_words(b, who->name.data, who->name.len);
    an_email_put(b, "\r\n ");
  }
  an_email_put(b, "<");
  an_grow_add(b, who->address.data, who->address.len);
  an_email_put(b, ">\r\n");
}

static void an_email_put_body(an_bytes *b, const char *kind, const an_str *text) {
  an_bytes lines = {0}; // every line break is \r\n
  for (int64_t i = 0, from = 0; i <= text->len; i++) {
    if (i < text->len && text->data[i] != '\n') continue;
    int64_t end = i > from && i < text->len && text->data[i - 1] == '\r' ? i - 1 : i;
    an_grow_add(&lines, text->data + from, end - from);
    if (i < text->len) an_grow_add(&lines, "\r\n", 2);
    from = i + 1;
  }
  b->failed |= lines.failed;
  an_email_put(b, "Content-Type: text/");
  an_email_put(b, kind);
  an_email_put(b, "; charset=utf-8\r\nContent-Transfer-Encoding: base64\r\n\r\n");
  if (!lines.failed) an_email_base64(b, lines.data, lines.len, 76);
  an_email_put(b, "\r\n");
  an_grow_free(&lines);
}

static bool an_email_random(char out[33]) {
  unsigned char r[16];
  if (!SystemFunction036(r, sizeof r)) return false;
  for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", r[i]);
  return true;
}

static bool an_email_write(an_bytes *b, const an_email *e, const an_email_who *from, const an_email_who *to, const an_email_who *reply_to) {
  static const char *const days[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
  static const char *const months[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};
  char id[33], border[33], line[200];
  SYSTEMTIME now;
  if (!an_email_random(id) || !an_email_random(border)) return false;
  GetSystemTime(&now);
  snprintf(line, sizeof line, "Date: %s, %02d %s %04d %02d:%02d:%02d +0000\r\n", days[now.wDayOfWeek % 7], now.wDay, months[(now.wMonth + 11) % 12], now.wYear, now.wHour, now.wMinute, now.wSecond);
  an_email_put(b, line);
  an_email_put_who(b, "From: ", from);
  an_email_put_who(b, "To: ", to);
  if (reply_to) an_email_put_who(b, "Reply-To: ", reply_to);
  an_email_put(b, "Subject: ");
  an_email_words(b, e->subject->data, e->subject->len);
  an_email_put(b, "\r\nMessage-ID: <");
  an_email_put(b, id);
  const char *domain = memchr(from->address.data, '@', (size_t)from->address.len);
  an_grow_add(b, domain, from->address.data + from->address.len - domain);
  an_email_put(b, ">\r\nMIME-Version: 1.0\r\n");
  if (!e->html) {
    an_email_put_body(b, "plain", e->text);
    return !b->failed;
  }
  snprintf(line, sizeof line, "Content-Type: multipart/alternative; boundary=\"%s\"\r\n\r\n--%s\r\n", border, border);
  an_email_put(b, line);
  an_email_put_body(b, "plain", e->text);
  snprintf(line, sizeof line, "--%s\r\n", border);
  an_email_put(b, line);
  an_email_put_body(b, "html", e->html); // programs show the last one that they can
  snprintf(line, sizeof line, "--%s--\r\n", border);
  an_email_put(b, line);
  return !b->failed;
}

// A line that starts with a dot gets another one, because a line with only a dot is the end.
static void an_email_dots(an_bytes *out, const an_bytes *mail) {
  for (int64_t i = 0, from = 0; i < mail->len; i++) {
    if (i == from && mail->data[i] == '.') an_grow_add(out, ".", 1);
    if (mail->data[i] != '\n' && i + 1 < mail->len) continue;
    an_grow_add(out, mail->data + from, i + 1 - from);
    from = i + 1;
  }
  an_email_put(out, mail->len > 1 && mail->data[mail->len - 1] == '\n' ? ".\r\n" : "\r\n.\r\n");
}

// ---------- Talking to the mail server ----------

typedef struct {
  an_fetch_conn *c;
  int64_t until;
  const char *data; // received, and not used yet
  int left, code;
  bool can_tls, can_plain, can_login;
  char line[600];   // the last line of the answer
  char message[400];
  const char *kind;
} an_email_talk;

static bool an_email_failed(an_email_talk *t, const char *kind, const char *message) {
  t->kind = kind;
  snprintf(t->message, sizeof t->message, "%s", message);
  return false;
}

static bool an_email_word_in(const char *line, const char *word) { // in small letters
  size_t len = strlen(word);
  for (const char *s = line; *s; s++) {
    size_t n = 0;
    while (n < len && an_lower(s[n]) == word[n]) n++;
    if (n == len && (s == line || s[-1] == ' ' || s[-1] == '=' || s[-1] == '-') && (!s[n] || s[n] == ' ')) return true;
  }
  return false;
}

// Reads one answer: lines such as "250-SIZE 100" and at last "250 OK".
static bool an_email_answer(an_email_talk *t) {
  int len = 0;
  for (int lines = 0; lines < 100;) {
    if (!t->left) {
      int n = an_fetch_read(t->c, t->until);
      if (n <= 0) return an_email_failed(t, "network", n == -2 ? "The mail server took too long" : "The connection to the mail server broke");
      t->data = t->c->plain, t->left = n;
    }
    char c = *t->data++;
    t->left--;
    if (c != '\n') {
      if (len < (int)sizeof t->line - 1) t->line[len++] = c >= ' ' && c <= '~' ? c : ' ';
      continue;
    }
    while (len && t->line[len - 1] == ' ') len--;
    t->line[len] = 0;
    for (int i = 0; i < 3; i++) if (len < 3 || t->line[i] < '0' || t->line[i] > '9') return an_email_failed(t, "network", "The answer of the mail server is not correct");
    t->code = (t->line[0] - '0') * 100 + (t->line[1] - '0') * 10 + (t->line[2] - '0');
    if (len > 4) {
      const char *rest = t->line + 4;
      t->can_tls |= an_email_word_in(rest, "starttls");
      if (an_lower(rest[0]) == 'a' && an_email_word_in(rest, "auth")) t->can_plain |= an_email_word_in(rest, "plain"), t->can_login |= an_email_word_in(rest, "login");
    }
    if (len == 3 || t->line[3] != '-') return true;
    len = 0;
    lines++;
  }
  return an_email_failed(t, "network", "The answer of the mail server is not correct");
}

// Sends a line, and reads the answer. False when the connection broke; the code can still be anything.
static bool an_email_say(an_email_talk *t, const char *data, int64_t len) {
  if (!an_fetch_send(t->c, data, len, t->until)) return an_email_failed(t, "network", an_net_ms() >= t->until ? "The mail server took too long" : "The connection to the mail server broke");
  return an_email_answer(t);
}

static bool an_email_hello(an_email_talk *t) {
  t->can_tls = t->can_plain = t->can_login = false; // what was said before TLS does not count
  if (!an_email_say(t, "EHLO [127.0.0.1]\r\n", 18)) return false;
  return t->code == 250 || an_email_failed(t, "network", "The mail server does not accept this computer");
}

// The words of the server help here. They are never shown after the password was sent and refused.
static bool an_email_refused(an_email_talk *t, const char *kind, const char *what) {
  t->kind = kind;
  snprintf(t->message, sizeof t->message, "The mail server refused %s: %.250s", what, t->line);
  return false;
}

static bool an_email_sign_in(an_email_talk *t, const an_str *user, const an_str *password) {
  an_bytes plain = {0}, line = {0};
  bool ok = false;
  if (t->can_plain) {
    an_grow_add(&plain, "", 1);
    an_grow_add(&plain, user->data, user->len);
    an_grow_add(&plain, "", 1);
    an_grow_add(&plain, password->data, password->len);
    an_email_put(&line, "AUTH PLAIN ");
    an_email_base64(&line, plain.data, plain.len, 0);
    an_email_put(&line, "\r\n");
    ok = !plain.failed && !line.failed && an_email_say(t, line.data, line.len);
  } else if (t->can_login) {
    if (an_email_say(t, "AUTH LOGIN\r\n", 12) && t->code == 334) {
      an_email_base64(&line, user->data, user->len, 0);
      an_email_put(&line, "\r\n");
      if (!line.failed && an_email_say(t, line.data, line.len) && t->code == 334) {
        line.len = 0;
        an_email_base64(&line, password->data, password->len, 0);
        an_email_put(&line, "\r\n");
        ok = !line.failed && an_email_say(t, line.data, line.len);
      }
    }
  } else return an_email_failed(t, "server", "The mail server has no way to sign in that is known here (PLAIN or LOGIN)");
  if (plain.data) an_wipe(plain.data, (size_t)plain.room);
  if (line.data) an_wipe(line.data, (size_t)line.room);
  an_grow_free(&plain);
  an_grow_free(&line);
  if (!ok) return t->kind ? false : an_email_failed(t, "server", "The mail server refused the way to sign in");
  return t->code == 235 || an_email_failed(t, "server", "The mail server refused EMAIL_USER and EMAIL_PASSWORD");
}

static bool an_email_command(an_email_talk *t, const char *start, an_view address) {
  char b[300];
  int n = snprintf(b, sizeof b, "%s<%.*s>\r\n", start, (int)address.len, address.data);
  return an_email_say(t, b, n);
}

static bool an_email_talk_all(an_email_talk *t, bool here, const an_str *user, const an_str *password, an_view from, an_view to, const an_bytes *mail) {
  an_fetch_error e = {0};
  an_fetch_conn *c = t->c;
  if (!an_fetch_connect(c, false, t->until, &e)) return an_email_failed(t, "network", c->count ? "Could not connect to the mail server. Check EMAIL_HOST and EMAIL_PORT" : "The mail server in EMAIL_HOST was not found");
  if (c->tls && !an_fetch_greet(c, t->until, &e)) return an_email_failed(t, "network", e.message);
  c->extra = c->tls ? c->in_len : 0; // this server speaks first, so its first words can already be here
  if (!an_email_answer(t)) return false;
  if (t->code != 220) return an_email_refused(t, "network", "the connection");
  if (!an_email_hello(t)) return false;
  if (!c->tls && t->can_tls) {
    if (!an_email_say(t, "STARTTLS\r\n", 10)) return false;
    // Anything after this answer was not protected, so someone else may have added it.
    if (t->code != 220 || t->left) return an_email_failed(t, "network", "A safe connection to the mail server was not possible");
    c->in_len = c->extra = 0;
    c->tls = true;
    if (!an_fetch_greet(c, t->until, &e)) return an_email_failed(t, "network", e.message);
    c->extra = c->in_len;
    if (!an_email_hello(t)) return false;
  }
  if (!c->tls && (!here || user)) return an_email_failed(t, "network", "The mail server has no safe connection (STARTTLS), so nothing was sent. Try EMAIL_PORT=465");
  if (user && !an_email_sign_in(t, user, password)) return false;
  if (!an_email_command(t, "MAIL FROM:", from)) return false;
  if (t->code / 100 != 2) return an_email_refused(t, "server", "the sender");
  if (!an_email_command(t, "RCPT TO:", to)) return false;
  if (t->code / 100 != 2) return an_email_refused(t, t->code == 550 || t->code == 551 || t->code == 553 ? "badInput" : "server", "this address");
  if (!an_email_say(t, "DATA\r\n", 6)) return false;
  if (t->code != 354) return an_email_refused(t, "server", "the email");
  if (!an_email_say(t, mail->data, mail->len)) return false;
  if (t->code / 100 != 2) return an_email_refused(t, "server", "the email");
  an_fetch_send(c, "QUIT\r\n", 6, t->until); // it has the email now, so what comes after this does not matter
  return true;
}

// ---------- For the program ----------

static an_str *an_email_setting(const char *name) { // NULL when it is not there or empty
  an_str *key = an_from_c(name), *value = an_env(key);
  an_release(key);
  if (value && !value->len) an_release(value), value = NULL;
  return value;
}

static void an_email_forget(an_str *secret) {
  if (secret) an_wipe(secret->data, (size_t)secret->len);
  an_release(secret);
}

static const char *an_email_wrong(const an_email *e, an_email_who *to, an_email_who *reply_to) {
  if (!an_email_read_who(e->to, to)) return "`to` is not a correct email address";
  if (e->reply_to && !an_email_read_who(e->reply_to, reply_to)) return "`replyTo` is not a correct email address";
  if (an_email_has_breaks(e->subject)) return "The subject of an email cannot have line breaks";
  if (e->subject->len > AN_EMAIL_SUBJECT) return "The subject of this email is too long";
  if (e->text->len + (e->html ? e->html->len : 0) > AN_EMAIL_MOST) return "This email is too big. The most is 10 MB";
  return NULL;
}

static void an_email_send(const an_email *e, int line) {
  an_email_who to, reply_to, from;
  const char *wrong = an_email_wrong(e, &to, &reply_to), *kind = "badInput", *setting = NULL;
  if (wrong) {
    an_fail_as(kind, an_from_c(wrong), line);
    return;
  }
#ifdef AN_FAKES
  if (an_fake_email_on) return an_fake_mail(e->to, e->subject, e->text);
#endif
  an_str *host = an_email_setting("EMAIL_HOST"), *port = an_email_setting("EMAIL_PORT"), *user = an_email_setting("EMAIL_USER"), *password = an_email_setting("EMAIL_PASSWORD");
  an_str *sender = e->from ? an_keep(e->from) : an_email_setting("EMAIL_FROM");
  if (!sender) sender = an_keep(user);
  int number = port ? 0 : 587;
  for (int64_t i = 0; port && i < port->len; i++) number = port->data[i] >= '0' && port->data[i] <= '9' && i < 5 ? number * 10 + (port->data[i] - '0') : 1 << 20;
  bool good_host = host && host->len < 254;
  for (int64_t i = 0; good_host && i < host->len; i++) {
    char c = an_lower(host->data[i]);
    good_host = (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || c == '-' || c == '_' || c == ':';
  }
  if (!host) setting = "To send email, set EMAIL_HOST in the .env file, like: EMAIL_HOST=smtp.example.com";
  else if (!good_host) setting = "EMAIL_HOST is not correct. Write only the name, like: EMAIL_HOST=smtp.example.com";
  else if (number < 1 || number > 65535) setting = "EMAIL_PORT is not correct. It is mostly 587 or 465";
  else if (!user != !password) setting = "Set both EMAIL_USER and EMAIL_PASSWORD, or none of them";
  else if (user && (memchr(user->data, 0, (size_t)user->len) || user->len > 500 || password->len > 500)) setting = "EMAIL_USER or EMAIL_PASSWORD is not correct";
  else if (!sender) setting = "Set EMAIL_FROM in the .env file, like: EMAIL_FROM=shop@example.com";
  else if (!an_email_read_who(sender, &from)) setting = e->from ? "`from` is not a correct email address" : "EMAIL_FROM is not a correct email address, like: EMAIL_FROM=shop@example.com";
  an_bytes mail = {0}, sent = {0};
  if (!setting) {
    bool ok = an_email_write(&mail, e, &from, &to, e->reply_to ? &reply_to : NULL);
    if (ok) an_email_dots(&sent, &mail);
    an_grow_free(&mail);
    if (!ok || sent.failed) setting = "There is not enough memory to send this email";
  }
  if (setting) {
    an_fail_as(e->from && *setting == '`' ? "badInput" : "server", an_from_c(setting), line);
  } else {
    an_email_talk *t = an_get(sizeof *t);
    an_fetch_conn *c = malloc(sizeof *c);
    if (!c) an_no_memory();
    memset(c, 0, offsetof(an_fetch_conn, in));
    c->in_len = c->plain_len = c->extra = 0;
    c->net = AN_NO_NET;
    c->tls = number == 465;
    c->port = number;
    for (int64_t i = 0; i < host->len; i++) c->host[i] = (unsigned char)host->data[i];
    c->close = an_on_end(an_fetch_close, c); // also when this task is stopped in one of the waits
    if (!c->close) free(c), an_no_memory();
    *t = (an_email_talk){.c = c, .until = an_net_ms() + AN_EMAIL_MS};
    an_view name = an_str_view(host);
    bool here = an_view_is(name, "localhost") || an_view_is(name, "127.0.0.1") || an_view_is(name, "::1");
    bool ok = an_email_talk_all(t, here, user, password, from.address, to.address, &sent);
    an_end_done(c->close, true);
    if (!ok) an_fail_as(t->kind, an_from_c(t->message), line);
    free(t);
  }
  an_grow_free(&sent);
  an_release(sender);
  an_release(host);
  an_release(port);
  an_release(user);
  an_email_forget(password);
}

#pragma GCC diagnostic pop
#endif
