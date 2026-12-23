// Tests for runtime/auth.h, with the real SQLite in Windows and a clock that the test moves.
// Usage: auth.exe FOLDER
#include <string.h>
#include "fail.h"
static void off_thread(void (*work)(void *), void *data);
#define AN_OFF_THREAD(work, data) off_thread(work, data)
#include "../db/check.h"
#include "../../runtime/auth.h"

static void off_thread(void (*work)(void *), void *data) {
  HANDLE t = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)(void *)work, data, 0, NULL);
  if (!t) an_stop(0, "no thread for the test");
  WaitForSingleObject(t, INFINITE);
  CloseHandle(t);
}

static int64_t now = 1800000000000;
static int64_t test_clock(void) { return now; }
#define MINUTE 60000
#define HOUR 3600000

static an_db *db;
static an_auth auth;
static an_auth_settings settings;
static an_auth_error bad;
// As expressions, so that they fit in one line with the step before them.
static bool check_(bool ok, int line, const char *what, const char *why) {
  checks++;
  if (!ok) failures++, printf("FAIL auth.c:%d: %s %s\n", line, what, why);
  return ok;
}
#undef CHECK
#define CHECK(x) check_(x, __LINE__, #x, "")
#define OK(x) check_(x, __LINE__, #x, bad.message)
#define REFUSED(x, wanted) (bad.kind = AN_AUTH_OK, check_(!(x) && bad.kind == (wanted), __LINE__, #x, bad.message))

// ---------- A browser ----------

static an_http_parser parser;
static an_http_request request;
static an_http_response response;
static char session[600], device[600]; // the cookies it has

static void end_visit(void) {
  an_http_response_free(&response);
  response = (an_http_response){.status = 200};
  an_http_parser_free(&parser);
}

static an_auth_visit visit_from(const char *method, const char *headers, const char *address) {
  char text[4096];
  end_visit();
  int n = snprintf(text, sizeof text, "%s / HTTP/1.1\r\nHost: app.example\r\n%s\r\n", method, headers);
  an_http_parser_start(&parser, NULL);
  if (an_http_feed(&parser, text, n) != n || parser.state != AN_HTTP_DONE) an_stop(0, "the test sent a wrong request");
  request = an_http_request_of(&parser, address);
  return (an_auth_visit){.auth = &auth, .db = db, .request = &request, .response = &response};
}

static an_auth_visit browser(const char *more) {
  char headers[2500];
  snprintf(headers, sizeof headers, "Cookie: other=1; __Host-asaan-session=%s; __Host-asaan-device=%s\r\nOrigin: https://app.example\r\nSec-Fetch-Site: same-origin\r\n%s", session, device, more);
  return visit_from("POST", headers, "203.0.113.5");
}

// Copies the cookies of the answer, as a browser does. Gives how many were set.
static int keep_cookies(void) {
  int n = 0;
  for (int i = 0; i < response.headers.count; i++) {
    an_http_pair h = response.headers.items[i];
    if (!is(h.name, "Set-Cookie")) continue;
    n++;
    static const char s[] = "__Host-asaan-session=", d[] = "__Host-asaan-device=";
    char b[700];
    snprintf(b, sizeof b, "%.*s", (int)h.value->len, h.value->data);
    char *to = !strncmp(b, s, sizeof s - 1) ? session : !strncmp(b, d, sizeof d - 1) ? device : NULL, *value = strchr(b, '=') + 1;
    CHECK(to && strstr(b, "; Secure") && strstr(b, "; HttpOnly") && strstr(b, "; SameSite=") && strstr(b, "; Path=/") && !strstr(b, "Domain"));
    if (to) snprintf(to, 600, "%.*s", (int)strcspn(value, ";"), value);
  }
  return n;
}

static int64_t who(void) { // who does the server think this browser is?
  an_auth_visit v = browser("");
  OK(an_auth_user(&v, &bad));
  return v.user_id;
}

static void sign_in(int64_t user) {
  an_auth_visit v = browser("");
  OK(an_auth_sign_in(&v, user, &bad));
  CHECK(v.user_id == user && keep_cookies() == 1 && strlen(session) == AN_TOKEN_TEXT);
}

static int64_t number(const char *sql) {
  an_db_rows n;
  int64_t out = -1;
  WORKS(an_db_one(db, Q(sql), &n, &err));
  if (n.count) an_db_read_int(&n, 0, 0, &out, &err);
  an_db_rows_free(&n);
  return out;
}

// ---------- Sessions ----------

static void sessions(void) {
  char old[600];
  session[0] = device[0] = 0;
  CHECK(who() == 0);
  sign_in(7);
  CHECK(who() == 7);
  // The database does not have the token, and what it has does not work as one.
  an_db_rows rows;
  WORKS(an_db_all(db, Q("select token_hash from asaan_sessions"), &rows, &err));
  CHECK(rows.count == 1);
  unsigned char raw[32];
  CHECK(an_from_base64(session, strlen(session), true, raw, 32) && memcmp(rows.cells[0].s->data, raw, 32));
  strcpy(old, session);
  an_to_base64(rows.cells[0].s->data, 32, true, session);
  an_db_rows_free(&rows);
  CHECK(who() == 0);
  // Every changed letter is refused.
  for (int i = 0; i < AN_TOKEN_TEXT; i++) {
    strcpy(session, old);
    session[i] = session[i] == 'A' ? 'B' : 'A';
    if (who()) { CHECK(!"a changed token was accepted"); break; }
  }
  strcpy(session, old);
  strcat(session, "A"), CHECK(who() == 0);
  strcpy(session, old), session[42] = 0, CHECK(who() == 0);
  strcpy(session, old), CHECK(who() == 7);

  // A new sign-in, also as someone else, gives a new token and ends the old one.
  sign_in(8);
  CHECK(strcmp(old, session) && who() == 8);
  strcpy(old, session);
  sign_in(8);
  CHECK(strcmp(old, session) && who() == 8 && number("select count(*) from asaan_sessions") == 1);
  char newer[600];
  strcpy(newer, session), strcpy(session, old), CHECK(who() == 0), strcpy(session, newer);

  // Fixation: a token that an attacker chose is never used.
  char chosen[600] = "AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA";
  strcpy(session, chosen);
  CHECK(who() == 0);
  sign_in(9);
  CHECK(strcmp(session, chosen) && who() == 9);
  strcpy(old, session), strcpy(session, chosen), CHECK(who() == 0), strcpy(session, old);

  // A copied cookie stops working after sign out.
  an_auth_visit v = browser("");
  OK(an_auth_user(&v, &bad) && an_auth_sign_out(&v, &bad));
  CHECK(v.user_id == 0 && keep_cookies() == 1 && !session[0]);
  strcpy(session, old), CHECK(who() == 0);
  // Sign out without asking first who it is, and when signed out already.
  sign_in(9), strcpy(old, session);
  v = browser(""), OK(an_auth_sign_out(&v, &bad)), keep_cookies();
  v = browser(""), OK(an_auth_sign_out(&v, &bad));
  strcpy(session, old), CHECK(who() == 0);

  // In one request: only the last cookie is sent, and signing out ends the new session.
  session[0] = 0;
  v = browser("");
  OK(an_auth_sign_in(&v, 3, &bad) && an_auth_sign_in(&v, 4, &bad));
  CHECK(keep_cookies() == 1 && who() == 4 && number("select count(*) from asaan_sessions where user_id = 3") == 0);
  v = browser("");
  OK(an_auth_sign_in(&v, 5, &bad));
  OK(an_auth_sign_out(&v, &bad));
  CHECK(keep_cookies() == 1 && !session[0] && number("select count(*) from asaan_sessions where user_id in (4, 5)") == 0);
  v = browser(""), REFUSED(an_auth_sign_in(&v, 0, &bad), AN_AUTH_SERVER);
}

static void everywhere(void) {
  char phone[600], other[600], here[600];
  session[0] = 0, sign_in(20), strcpy(phone, session);
  session[0] = 0, sign_in(21), strcpy(other, session);
  session[0] = 0, sign_in(20), strcpy(here, session);
  an_auth_visit v = browser("");
  OK(an_auth_sign_out_everywhere(&v, 20, true, &bad));
  CHECK(v.user_id == 20 && who() == 20);
  strcpy(session, phone), CHECK(who() == 0);
  strcpy(session, other), CHECK(who() == 21);
  strcpy(session, here);
  v = browser(""), OK(an_auth_sign_out_everywhere(&v, 20, false, &bad));
  CHECK(v.user_id == 0 && keep_cookies() == 1);
  strcpy(session, here), CHECK(who() == 0);
  // An admin ends the sessions of someone else, and stays signed in.
  session[0] = 0, sign_in(1);
  v = browser(""), OK(an_auth_sign_out_everywhere(&v, 21, false, &bad));
  CHECK(v.user_id == 1 && who() == 1);
  strcpy(session, other), CHECK(who() == 0);
}

static void session_times(void) {
  session[0] = 0, sign_in(30);
  int64_t start = now;
  now += settings.idle_ms - 1, CHECK(who() == 30); // this visit starts the idle time again
  now += settings.idle_ms - 1, CHECK(who() == 30);
  now += settings.idle_ms, CHECK(who() == 0);
  session[0] = 0, sign_in(30), start = now;
  while (now + settings.idle_ms / 2 < start + settings.total_ms) now += settings.idle_ms / 2, CHECK(who() == 30);
  now = start + settings.total_ms - 1, CHECK(who() == 30);
  now = start + settings.total_ms, CHECK(who() == 0);
  // Old rows are removed when someone signs in.
  session[0] = 0, sign_in(31);
  CHECK(number("select count(*) from asaan_sessions") == 1);
  // The clock of the server was set back an hour: nothing breaks.
  now -= HOUR, CHECK(who() == 31), now += HOUR;
}

// ---------- Calls from the browser ----------

static bool call(const char *method, const char *headers, const char *token) {
  char b[2500];
  snprintf(b, sizeof b, "Cookie: __Host-asaan-session=%s\r\n%s", session, headers);
  an_auth_visit v = visit_from(method, b, "203.0.113.5");
  return an_auth_browser_call(&v, an_view_of(token), &bad);
}

static void other_sites(void) {
#define SAME "Origin: https://app.example\r\nSec-Fetch-Site: same-origin\r\n"
  char token[AN_TOKEN_TEXT + 1], second[AN_TOKEN_TEXT + 1];
  session[0] = 0;
  an_auth_visit v = browser("");
  OK(an_auth_page_token(&v, token, &bad)), CHECK(!token[0]);
  // Signed out, such as the sign-in form itself.
  OK(call("POST", SAME, ""));
  REFUSED(call("POST", "Origin: https://evil.example\r\nSec-Fetch-Site: cross-site\r\n", ""), AN_AUTH_NOT_ALLOWED);
  sign_in(40);
  v = browser(""), OK(an_auth_page_token(&v, token, &bad));
  CHECK(strlen(token) == AN_TOKEN_TEXT && strcmp(token, session));
  OK(call("POST", SAME, token));
  OK(call("POST", "Origin: https://app.example\r\n", token));
  OK(call("POST", "Origin: HTTPS://APP.EXAMPLE\r\n", token));
  OK(call("POST", "Sec-Fetch-Site: same-origin\r\n", token));
  static const char *const wrong[] = {"", "Origin: null\r\n", "Origin: \r\n", "Origin: https://evil.example\r\n", "Origin: https://app.example.evil.example\r\n", "Origin: https://evil.app.example\r\n",
      "Origin: https://app.example:8443\r\n", "Origin: http://app.example\r\n", "Origin: https://app.example/\r\n", "Origin: app.example\r\n", "Origin: https://\r\n",
      "Sec-Fetch-Site: same-site\r\n", "Sec-Fetch-Site: none\r\n", "Sec-Fetch-Site: \r\n", "Origin: https://app.example\r\nSec-Fetch-Site: cross-site\r\n",
      "Origin: https://app.example\r\nOrigin: https://evil.example\r\n", "Sec-Fetch-Site: same-origin\r\nSec-Fetch-Site: cross-site\r\n", "Sec-Fetch-Site: same-origin\r\nOrigin: https://evil.example\r\n",
      "Referer: https://app.example/\r\n"};
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) REFUSED(call("POST", wrong[i], token), AN_AUTH_NOT_ALLOWED);
  static const char *const methods[] = {"GET", "HEAD", "PUT", "post"};
  for (int i = 0; i < 4; i++) REFUSED(call(methods[i], SAME, token), AN_AUTH_NOT_ALLOWED);
  REFUSED(call("POST", SAME, ""), AN_AUTH_NOT_ALLOWED);
  REFUSED(call("POST", SAME, session), AN_AUTH_NOT_ALLOWED);
  token[5] ^= 1, REFUSED(call("POST", SAME, token), AN_AUTH_NOT_ALLOWED), token[5] ^= 1;
  // The token of another person's session, and of an earlier session, do not work.
  sign_in(40);
  REFUSED(call("POST", SAME, token), AN_AUTH_NOT_ALLOWED);
  v = browser(""), OK(an_auth_page_token(&v, second, &bad)), CHECK(strcmp(token, second));
  OK(call("POST", SAME, second));

  // The own address as a setting, and working on this computer without HTTPS.
  auth.set.origin = "https://public.example";
  REFUSED(call("POST", SAME, second), AN_AUTH_NOT_ALLOWED);
  OK(call("POST", "Origin: https://public.example\r\n", second));
  auth.set.origin = NULL;
  static const struct { const char *host, *origin; bool ok; } local[] = {{"localhost:8080", "http://localhost:8080", true}, {"127.0.0.1", "http://127.0.0.1", true}, {"[::1]:80", "http://[::1]:80", true},
      {"localhost.evil.example", "http://localhost.evil.example", false}, {"localhost:8080", "http://localhost:9090", false}, {"192.168.1.5", "http://192.168.1.5", false}};
  for (int i = 0; i < 6; i++) {
    char b[300];
    end_visit();
    int n = snprintf(b, sizeof b, "POST / HTTP/1.1\r\nHost: %s\r\nOrigin: %s\r\n\r\n", local[i].host, local[i].origin);
    an_http_parser_start(&parser, NULL), an_http_feed(&parser, b, n);
    request = an_http_request_of(&parser, "127.0.0.1");
    v = (an_auth_visit){.auth = &auth, .db = db, .request = &request, .response = &response};
    CHECK(an_auth_browser_call(&v, (an_view){0}, &bad) == local[i].ok);
  }
}

// ---------- Passwords and limits ----------

static an_str *stored; // the hash of "correct horse"
static void fresh_limits(void) { memset(auth.limiter->places, 0, sizeof auth.limiter->places); }

// One try. 1: right, 0: wrong, -1: too many tries, -2: another error.
static int try_as(const char *address, const char *login, const char *password, an_str *hash) {
  char headers[1500];
  snprintf(headers, sizeof headers, "Cookie: __Host-asaan-device=%s\r\n", device);
  an_auth_visit v = visit_from("POST", headers, address);
  an_str *l = login ? an_from_c(login) : NULL, *p = an_from_c(password);
  bool right = true, ok = an_auth_check(&v, l, p, hash, &right, &bad);
  if (l) an_release(l);
  an_release(p);
  if (!ok) { CHECK(!right); return bad.kind == AN_AUTH_PUBLIC && bad.wait > 0 ? -1 : -2; }
  return right;
}

static void passwords(void) {
  an_auth_visit v = browser("");
  fresh_limits();
  device[0] = 0;
  OK(an_auth_hash(&v, T("correct horse"), &stored, &bad));
  if (!stored) return;
  CHECK(!an_auth_hash_is_old(&auth, stored) && an_auth_hash_is_old(&auth, T("$scrypt$ln=2,r=1,p=1$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg")));
  an_str *none = NULL, *big = add(an_new_text(AN_PASSWORD_MOST + 1));
  memset(big->data, 'x', (size_t)big->len);
  REFUSED(an_auth_hash(&v, T(""), &none, &bad), AN_AUTH_PUBLIC);
  REFUSED(an_auth_hash(&v, big, &none, &bad), AN_AUTH_PUBLIC);
  CHECK(try_as("203.0.113.5", "ali@x.pk", "correct horse", stored) == 1);
  CHECK(try_as("203.0.113.5", "ali@x.pk", "correct horsf", stored) == 0);
  CHECK(try_as("203.0.113.5", "ali@x.pk", "", stored) == 0);
  CHECK(try_as("203.0.113.5", "no@x.pk", "correct horse", NULL) == 0);
  CHECK(try_as("203.0.113.5", NULL, "correct horse", stored) == 1);
  CHECK(try_as("203.0.113.5", NULL, "correct horse", NULL) == 0);
  CHECK(try_as("203.0.113.5", NULL, "correct horse", T("not a hash")) == 0);
  CHECK(try_as("203.0.113.5", NULL, "correct horse", big) == 0);
  // Outside the web, there is no request.
  v = (an_auth_visit){.auth = &auth, .db = db};
  bool right = false;
  OK(an_auth_check(&v, NULL, T("correct horse"), stored, &right, &bad)), CHECK(right);
}

static void limits(void) {
  // One address on one account: 10 wrong tries. The same for an account that does not exist.
  for (int real = 0; real < 2; real++) {
    fresh_limits(), device[0] = 0;
    an_str *hash = real ? stored : NULL;
    for (int i = 0; i < 10; i++) CHECK(try_as("203.0.113.5", "ali@x.pk", "wrong", hash) == 0);
    CHECK(try_as("203.0.113.5", " ALI@x.pk ", "wrong", hash) == -1);
    CHECK(!strcmp(bad.message, "Too many tries. Please wait 3 minutes and try again") && bad.wait == 180);
    CHECK(try_as("203.0.113.5", "ali@x.pk", "correct horse", hash) == -1); // the right one gets no answer either
    // Asking again does not make the wait longer.
    for (int i = 0; i < 30; i++) try_as("203.0.113.5", "ali@x.pk", "wrong", hash);
    now += 3 * MINUTE;
    CHECK(try_as("203.0.113.5", "ali@x.pk", "correct horse", hash) == real);
    // The owner at another address, and other people at this address, are not stopped.
    CHECK(try_as("198.51.100.9", "ali@x.pk", "correct horse", hash) == real);
    CHECK(try_as("203.0.113.5", "sara@x.pk", "correct horse", hash) == real);
  }

  // Many correct sign-ins are not wrong tries.
  fresh_limits(), device[0] = 0;
  for (int i = 0; i < 60; i++) if (try_as("203.0.113.5", "ali@x.pk", "correct horse", stored) != 1) { CHECK(!"correct sign-ins were stopped"); break; }

  // One address on many accounts: 50, and then one each 10 seconds.
  fresh_limits();
  char b[100];
  int let_in = 0;
  for (int i = 0; i < 80; i++) snprintf(b, sizeof b, "user%d@x.pk", i), let_in += try_as("203.0.113.5", b, "wrong", NULL) == 0;
  CHECK(let_in == 50 && bad.wait == 10);
  now += 10000, CHECK(try_as("203.0.113.5", "new@x.pk", "wrong", NULL) == 0 && try_as("203.0.113.5", "new@x.pk", "wrong", NULL) == -1);

  // The owner signs in once. Then thousands of strangers try the account from everywhere.
  fresh_limits(), device[0] = 0;
  CHECK(try_as("192.0.2.1", "ali@x.pk", "correct horse", stored) == 1);
  keep_cookies();
  char known[600];
  strcpy(known, device);
  CHECK(strlen(known) == AN_BASE64_SIZE(AN_DEVICE));
  device[0] = 0, let_in = 0;
  for (int i = 0; i < 3000; i++) snprintf(b, sizeof b, "10.%d.%d.%d", i % 250, i / 250, i % 7), let_in += try_as(b, "ali@x.pk", "wrong", stored) == 0;
  CHECK(let_in == 100);
  CHECK(try_as("192.0.2.1", "ali@x.pk", "correct horse", stored) == -1); // an unknown browser must wait
  strcpy(device, known);
  CHECK(try_as("192.0.2.77", "ali@x.pk", "correct horse", stored) == 1);  // the owner's browser need not, also at a new address
  CHECK(try_as("192.0.2.77", "sara@x.pk", "wrong", stored) == 0);         // the cookie is only for this account
  device[0] = 0, now += MINUTE;
  CHECK(try_as("192.0.2.1", "ali@x.pk", "correct horse", stored) == 1);   // one place comes back each minute

  // A stolen or changed browser cookie gives few tries, and never signs anyone in.
  strcpy(device, known), let_in = 0;
  for (int i = 0; i < 100; i++) let_in += try_as("192.0.2.1", "ali@x.pk", "wrong", stored) == 0;
  CHECK(let_in == 20);
  session[0] = 0, CHECK(who() == 0);
  strcpy(session, known), CHECK(who() == 0), session[0] = 0;
  fresh_limits(), device[3] = device[3] == 'A' ? 'B' : 'A', let_in = 0;
  for (int i = 0; i < 100; i++) let_in += try_as("192.0.2.1", "ali@x.pk", "wrong", stored) == 0;
  CHECK(let_in == 10);

  // Without a login name, too many tries on an account look exactly like a wrong password, also
  // in how the other limits are used up.
  int seen[2][120];
  for (int real = 0; real < 2; real++) {
    fresh_limits(), device[0] = 0;
    for (int i = 0; i < 120; i++) seen[real][i] = try_as("203.0.113.5", NULL, i > 20 && real ? "correct horse" : "wrong", real ? stored : NULL);
  }
  CHECK(!memcmp(seen[0], seen[1], sizeof seen[0]) && seen[0][49] == 0 && seen[0][50] == -1);

  // Hashing for new accounts is limited too, so that nobody can keep the computer busy.
  fresh_limits(), let_in = 0;
  an_auth_visit v = browser("");
  for (int i = 0; i < 130; i++) {
    an_str *h = NULL;
    if (an_auth_hash(&v, T("some password"), &h, &bad)) let_in++, an_release(h);
  }
  CHECK(let_in == 100 && bad.kind == AN_AUTH_PUBLIC);

  // The clock goes back a year: nobody is locked out for a year.
  fresh_limits();
  for (int i = 0; i < 12; i++) try_as("203.0.113.5", "ali@x.pk", "wrong", stored);
  now -= 365 * AN_DAY;
  CHECK(try_as("203.0.113.5", "ali@x.pk", "correct horse", stored) == -1 && bad.wait <= 180);
  now += 365 * AN_DAY;

  // A flood of new keys does not push out a full bucket.
  fresh_limits();
  for (int i = 0; i < 10; i++) try_as("203.0.113.5", "ali@x.pk", "wrong", stored);
  for (int i = 0; i < 300000; i++) {
    an_limit_key k;
    if (!an_limit_make(&auth, &k, AN_LIMIT_STRANGERS, &i, sizeof i, NULL, 0)) break;
    an_limit_take(auth.limiter, &k, now);
  }
  CHECK(try_as("203.0.113.5", "ali@x.pk", "wrong", stored) == -1);
  fresh_limits();
}

static bool address_is(const char *peer, const char *headers, int proxies, const char *want) { // want: hex, or NULL
  unsigned char a[9];
  char hex[19] = "";
  an_auth_visit v = visit_from("GET", headers, peer);
  auth.set.proxies = proxies;
  bool ok = an_auth_address(&v, a);
  auth.set.proxies = 0;
  if (!ok || !want) return !ok && !want;
  for (int i = 0; i < 9; i++) snprintf(hex + i * 2, 3, "%02x", a[i]);
  if (!strcmp(hex, want)) return true;
  printf("  address %s\n", hex);
  return false;
}

static void addresses(void) {
#define FROM "X-Forwarded-For: "
  CHECK(address_is("1.2.3.4", "", 0, "040102030400000000"));
  CHECK(address_is("::ffff:1.2.3.4", "", 0, "040102030400000000"));
  CHECK(address_is("2001:db8:1:2:3:4:5:6", "", 0, "0620010db800010002"));
  CHECK(address_is("fe80::1%12", "", 0, "06fe80000000000000"));
  CHECK(address_is("127.0.0.1", "", 0, "047f00000100000000"));
  CHECK(address_is("1.2.3.4", FROM "9.9.9.9\r\n", 0, "040102030400000000")); // a visitor cannot choose an address
  CHECK(address_is("127.0.0.1", FROM "9.9.9.9\r\n", 0, NULL));                // a proxy that was not set
  CHECK(address_is("::1", "Forwarded: for=9.9.9.9\r\n", 0, NULL));
  CHECK(address_is("127.0.0.1", FROM "6.6.6.6, 1.2.3.4\r\n", 1, "040102030400000000"));
  CHECK(address_is("127.0.0.1", FROM "6.6.6.6\r\n" FROM "1.2.3.4\r\n", 1, "040102030400000000"));
  CHECK(address_is("127.0.0.1", FROM "6.6.6.6, 1.2.3.4, 10.0.0.1\r\n", 2, "040102030400000000"));
  CHECK(address_is("127.0.0.1", FROM "1.2.3.4:5678\r\n", 1, "040102030400000000"));
  CHECK(address_is("127.0.0.1", FROM "[2001:db8:1:2::9]:443\r\n", 1, "0620010db800010002"));
  CHECK(address_is("127.0.0.1", FROM "1.2.3.4\r\n", 2, NULL) && address_is("127.0.0.1", "", 1, NULL));
  CHECK(address_is("127.0.0.1", FROM "1.2.3.4,\r\n", 1, NULL) && address_is("127.0.0.1", FROM "unknown\r\n", 1, NULL) && address_is("", "", 0, NULL));
}

static void sign_up_helpers(void) {
  static const char *const good[] = {"ali@example.com", "a.b+c@mail.example.pk", "علی@مثال.پاکستان", "o'neil@x.co"};
  static const char *const wrong[] = {"", "@", "ali", "ali@", "@example.com", "ali@example", "a@b@c.com", "ali@.com", "ali@x..com", "ali@x.com.", "a li@x.com", "ali@x.com\r\nBcc: b@x.com", "<ali@x.com>", "ali@-x.com", "\"a\"@x.com", "\xFF@x.com"};
  for (size_t i = 0; i < sizeof good / sizeof *good; i++) CHECK(an_auth_email_ok(T(good[i])));
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) CHECK(!an_auth_email_ok(T(wrong[i])));
  static const char *const easy[] = {"short", "aaaaaaaaaaaaaaaa", "123456789012", "987654321098", "Password1234", "qwertyuiop12", "ali.khan1234", "ali.khan@x.pk", "\xFF\xFE\xFF\xFE\xFF\xFE\xFF\xFE\xFF\xFE\xFF\xFE"};
  static const char *const fine[] = {"blue table river 9", "یہ ایک لمبا پاس ورڈ ہے", "mypasswordisverylongindeed", "ali.khan likes tea"};
  for (size_t i = 0; i < sizeof easy / sizeof *easy; i++) { CHECK(an_auth_password_problem(T(easy[i]), T("ali.khan@x.pk"), 12)); }
  for (size_t i = 0; i < sizeof fine / sizeof *fine; i++) CHECK(!an_auth_password_problem(T(fine[i]), T("ali.khan@x.pk"), 12));
  CHECK(!an_auth_password_problem(T("blue table river 9"), NULL, 12) && !an_auth_password_problem(T("blue table river 9"), T(""), 12));
}

// ---------- Tokens for programs ----------

static int64_t token_user(const char *headers) {
  int64_t user = -1;
  an_auth_visit v = visit_from("GET", headers, "203.0.113.5");
  OK(an_auth_token_user(&v, &user, NULL, &bad));
  return user;
}

static void api_tokens(void) {
  an_str *a = NULL, *b = NULL;
  char h[1300], cookie[700];
  an_auth_visit v = browser("");
  OK(an_auth_token_make(&v, 50, T("phone app"), 30, NULL, &a, &bad) && an_auth_token_make(&v, 50, T("backup"), 0, NULL, &b, &bad));
  if (!a || !b) return;
  add(a), add(b);
  int n = (int)a->len;
  CHECK(n == 46 && !memcmp(a->data, "an_", 3) && !an_same(a, b));
  snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\n", n, a->data);
  CHECK(token_user(h) == 50 && token_user("") == 0);
  snprintf(cookie, sizeof cookie, "Cookie: __Host-asaan-session=%.*s; Authorization=Bearer %.*s\r\n", n - 3, a->data + 3, n, a->data);
  CHECK(token_user(cookie) == 0);
  v = visit_from("GET", cookie, "1.1.1.1"), OK(an_auth_user(&v, &bad)), CHECK(!v.user_id); // not a session either
  snprintf(h, sizeof h, "authorization: bearer   %.*s  \r\n", n, a->data), CHECK(token_user(h) == 50);
  snprintf(h, sizeof h, "Authorization: Basic %.*s\r\n", n, a->data), CHECK(token_user(h) == 0);
  snprintf(h, sizeof h, "Authorization: %.*s\r\n", n, a->data), CHECK(token_user(h) == 0);
  snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\n", n - 1, a->data), CHECK(token_user(h) == 0);
  snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\nAuthorization: Bearer x\r\n", n, a->data), CHECK(token_user(h) == 0);
  a->data[20] ^= 1, snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\n", n, a->data), CHECK(token_user(h) == 0), a->data[20] ^= 1;
  // A session cookie is not a token.
  session[0] = 0, sign_in(50);
  snprintf(h, sizeof h, "Cookie: __Host-asaan-session=%s\r\nAuthorization: Bearer an_%s\r\n", session, session), CHECK(token_user(h) == 0);

  an_db_rows rows;
  bool found = true;
  OK(an_auth_token_list(db, 50, &rows, &bad));
  CHECK(rows.count == 2 && is(rows.cells[1].s, "phone app") && an_db_is_null(&rows, 1, 4) && an_db_column(&rows, "token_hash") < 0);
  int64_t second = rows.count == 2 ? rows.cells[5].i : 0;
  an_db_rows_free(&rows);
  OK(an_auth_token_remove(db, 51, second, &found, &bad)), CHECK(!found); // not the owner
  snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\n", n, b->data), CHECK(token_user(h) == 50);
  OK(an_auth_token_remove(db, 50, second, &found, &bad)), CHECK(found && token_user(h) == 0);
  snprintf(h, sizeof h, "Authorization: Bearer %.*s\r\n", n, a->data);
  now += 30 * AN_DAY - 1, CHECK(token_user(h) == 50), now++, CHECK(token_user(h) == 0), now -= AN_DAY;
  CHECK(token_user(h) == 50);
  OK(an_auth_token_remove_all(db, 50, &bad)), CHECK(token_user(h) == 0);
  v = browser("");
  an_str *none = NULL;
  REFUSED(an_auth_token_make(&v, 0, T("x"), 1, NULL, &none, &bad), AN_AUTH_BAD_INPUT);
  REFUSED(an_auth_token_make(&v, 1, T("x"), -1, NULL, &none, &bad), AN_AUTH_BAD_INPUT);
  char long_name[102];
  memset(long_name, 'n', 101), long_name[101] = 0;
  REFUSED(an_auth_token_make(&v, 1, T(long_name), 1, NULL, &none, &bad), AN_AUTH_SERVER);
}

// ---------- When things break ----------

static const an_db_driver *real_driver;
static int query_fail_in = -1;
static bool failing_query(an_db *d, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *id, an_db_error *e) {
  if (query_fail_in >= 0 && !query_fail_in--) return fail_hits++, an_db_fail_known(e, AN_DB_BUSY);
  return real_driver->query(d, sql, count, values, rows, changed, id, e);
}

static bool step(int what, an_auth_visit *v) {
  char text[AN_TOKEN_TEXT + 1];
  an_str *out = NULL;
  bool right = false, ok = true;
  int64_t user = 0;
  an_auth second;
  switch (what) {
    case 0: return an_auth_user(v, &bad);
    case 1: return an_auth_sign_in(v, 61, &bad);
    case 2: return an_auth_sign_out(v, &bad);
    case 3: return an_auth_sign_out_everywhere(v, 60, true, &bad);
    case 4: ok = an_auth_page_token(v, text, &bad); CHECK(ok || !text[0]); return ok;
    case 5: ok = an_auth_token_make(v, 60, T("x"), 1, NULL, &out, &bad); CHECK(ok == (out != NULL)); if (out) an_release(out); return ok;
    case 6: ok = an_auth_token_user(v, &user, NULL, &bad); CHECK(ok || !user); return ok;
    case 7: ok = an_auth_hash(v, T("some password"), &out, &bad); CHECK(ok == (out != NULL)); if (out) an_release(out); return ok;
    case 8: ok = an_auth_check(v, T("ali@x.pk"), T("correct horse"), stored, &right, &bad); CHECK(ok == right); return ok;
    case 9: ok = an_auth_start(&second, db, &settings, &bad); CHECK(ok == (second.limiter != NULL)); if (ok) an_auth_stop(&second); return ok;
    case 10: WORKS(an_db_run(db, Q("delete from asaan_keys"), NULL, &err)); ok = an_auth_start(&second, db, &settings, &bad); if (ok) an_auth_stop(&second); return ok;
    default: return an_auth_make_tables(db, &bad);
  }
}

static void broken(void) {
  an_db_driver driver = *db->driver;
  real_driver = db->driver;
  driver.query = failing_query;
  session[0] = device[0] = 0, sign_in(60);
  char mine[600], header[700];
  strcpy(mine, session);
  an_auth_visit v = browser("");
  an_str *token = NULL;
  OK(an_auth_token_make(&v, 60, T("t"), 0, NULL, &token, &bad));
  if (!token) return;
  snprintf(header, sizeof header, "Authorization: Bearer %.*s\r\n", (int)token->len, token->data);
  an_release(token);
  int failed_steps = 0;
  for (int what = 0; what < 12; what++)
    for (int kind = 0; kind < 2; kind++)
      for (int at = 0; at < 12; at++) {
        fresh_limits();
        session[0] = 0, sign_in(60);
        v = browser(header);
        db->driver = &driver;
        fail_hits = 0;
        // The delete that prepares step 10 must work.
        *(kind ? &query_fail_in : &fail_in) = at + (kind && what == 10);
        bad.kind = AN_AUTH_OK;
        bool ok = step(what, &v);
        fail_in = query_fail_in = -1;
        db->driver = real_driver;
        if (!ok) {
          failed_steps++;
          CHECK(fail_hits && bad.kind == AN_AUTH_SERVER && bad.message[0]);
          if (what == 1) { CHECK(!v.user_id); keep_cookies(); CHECK(!session[0]); }
          if (what == 2) { CHECK(!v.user_id); keep_cookies(); CHECK(!session[0]); }
        } else if (what == 1) CHECK(v.user_id == 61 && keep_cookies() && who() == 61);
        if (!fail_hits) break;
      }
  CHECK(failed_steps >= 25);
  printf("     %d failures were made on purpose\n", failed_steps);

  // A session that is found while the time of the last visit cannot be saved still works.
  session[0] = 0, sign_in(60);
  now += settings.idle_ms / 2;
  v = browser(""), db->driver = &driver, query_fail_in = 1;
  OK(an_auth_user(&v, &bad)), CHECK(v.user_id == 60);
  query_fail_in = -1, db->driver = real_driver;

  // Inside a transaction that is undone, the new session is gone too.
  WORKS(an_db_begin(db, &err));
  v = browser(""), OK(an_auth_sign_in(&v, 62, &bad)), keep_cookies();
  WORKS(an_db_rollback(db, &err));
  CHECK(who() == 0);

  an_auth second;
  an_auth_settings wrong = settings;
  wrong.idle_ms = 0, REFUSED(an_auth_start(&second, db, &wrong, &bad), AN_AUTH_SERVER);
  wrong = settings, wrong.total_ms = 1, REFUSED(an_auth_start(&second, db, &wrong, &bad), AN_AUTH_SERVER);
  wrong = settings, wrong.cost.log_n = 40, REFUSED(an_auth_start(&second, db, &wrong, &bad), AN_AUTH_SERVER);
  // The key is saved: a second server accepts the browser cookies of the first.
  OK(an_auth_start(&second, db, &settings, &bad));
  an_auth third;
  OK(an_auth_start(&third, db, NULL, &bad));
  CHECK(!memcmp(second.key, third.key, AN_HASH) && third.set.cost.log_n == 15);
  an_auth_stop(&second), an_auth_stop(&third);
}

// Random cookies, tokens and headers must never sign anyone in, or crash.
static void random_input(void) {
  session[0] = device[0] = 0, sign_in(70);
  char good[600], text[700], headers[2500];
  strcpy(good, session);
  int found = 0;
  for (int turn = 0; turn < 20000; turn++) {
    int start = snprintf(text, sizeof text, "x=1; __Host-asaan-session=%s; __Host-asaan-device=%s", good, good);
    int len = change_text(text, start, 600, "=;, \"abcXYZ_-");
    for (int i = 0; i < len; i++) if ((unsigned char)text[i] < 32 || text[i] == 127) text[i] = '?'; // the parser refuses these already
    text[len] = 0;
    snprintf(headers, sizeof headers, "Cookie: %s\r\nAuthorization: Bearer %s\r\nOrigin: %s\r\nX-Forwarded-For: %s\r\n", text, text + pick((unsigned)len + 1), text + pick((unsigned)len + 1), text + pick((unsigned)len + 1));
    an_auth_visit v = visit_from("POST", headers, "127.0.0.1");
    int64_t user = 0;
    unsigned char a[9], account[AN_HASH] = {0}, id[AN_DEVICE_ID];
    if (!an_auth_user(&v, &bad) || !an_auth_token_user(&v, &user, NULL, &bad) || user) { CHECK(!"random input gave an error or a user"); break; }
    if (v.user_id) {
      found++;
      if (v.user_id != 70 || !strstr(text, good)) { CHECK(!"a changed cookie signed someone in"); break; }
    }
    if (an_auth_browser_call(&v, an_view_of(text), &bad) || an_auth_known_device(&v, account, id)) { CHECK(!"random input was believed"); break; }
    auth.set.proxies = 1, an_auth_address(&v, a), auth.set.proxies = 0;
  }
  CHECK(found > 100);
}

// ---------- One real visit, through a socket ----------

static void handle(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_auth_visit v = {.auth = &auth, .db = db, .request = r, .response = out};
  bool ok = an_view_is(r->method, "GET") || an_auth_browser_call(&v, (an_view){0}, &bad);
  if (ok && is(r->path, "/in")) {
    bool right = false;
    ok = an_auth_check(&v, T("ali@x.pk"), add(an_view_text(r->body)), stored, &right, &bad) && right && an_auth_sign_in(&v, 80, &bad);
  } else ok = ok && an_auth_user(&v, &bad) && v.user_id == 80;
  an_http_send(out, ok ? 200 : 401, "text/plain", an_view_of(ok ? "hello 80" : "no"));
}

static const char *visit(an_http_server *s, const char *text) {
  static char answer[8192];
  SOCKET c = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((unsigned short)s->port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  CHECK(!connect(c, (struct sockaddr *)&to, sizeof to) && send(c, text, (int)strlen(text), 0) == (int)strlen(text));
  u_long no_wait = 1;
  ioctlsocket(c, FIONBIO, &no_wait);
  int have = 0;
  for (int turn = 0; turn < 500; turn++) {
    an_http_step(s, 10);
    int n = recv(c, answer + have, (int)sizeof answer - 1 - have, 0);
    if (n == 0) break;
    if (n > 0) have += n;
  }
  answer[have] = 0;
  closesocket(c);
  return answer;
}

static void real_visit(void) {
  const char *reason;
  fresh_limits();
  an_http_server *s = an_http_listen(NULL, 0, NULL, handle, NULL, &reason);
  CHECK(s != NULL);
  if (!s) return;
#define ENTER "POST /in HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: 13\r\nOrigin: "
  CHECK(strstr(visit(s, ENTER "http://evil.example\r\n\r\ncorrect horse"), " 401 "));
  CHECK(strstr(visit(s, ENTER "http://localhost\r\n\r\ncorrect horsf"), " 401 "));
  const char *a = visit(s, ENTER "http://localhost\r\n\r\ncorrect horse"), *cookie = strstr(a, "__Host-asaan-session=");
  CHECK(strstr(a, " 200 ") && cookie);
  char next[400];
  snprintf(next, sizeof next, "GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nCookie: %.*s\r\n\r\n", cookie ? (int)strcspn(cookie, ";") : 0, cookie ? cookie : "");
  CHECK(strstr(visit(s, next), "hello 80"));
  CHECK(strstr(visit(s, "GET / HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n"), " 401 "));
  an_http_stop(s);
  an_http_run(s);
}

int main(int argc, char **argv) {
  an_start("auth");
  char path[700];
  snprintf(path, sizeof path, "%s\\auth.db", argc > 1 ? argv[1] : ".");
  remove(path);
  snprintf(path, sizeof path, "sqlite:%s\\auth.db", argc > 1 ? argv[1] : ".");
  db = an_db_open(T(path), NULL, &err);
  WORKS(db != NULL);
  if (!db) return 1;
  settings = an_auth_normal;
  settings.clock = test_clock;
  settings.cost = (an_scrypt_cost){1, 1, 1}; // quick: the real cost is tested in crypto.c
  CHECK(!an_auth_start(&auth, db, &settings, &bad) && bad.kind == AN_AUTH_SERVER); // no tables yet
  OK(an_auth_make_tables(db, &bad));
  OK(an_auth_make_tables(db, &bad)); // twice is fine
  if (!OK(an_auth_start(&auth, db, &settings, &bad))) return 1;
  // Speeds up the tests: no waiting for the disk.
  WORKS(an_db_run(db, Q("pragma synchronous = off"), NULL, &err));
  int64_t real = an_auth_clock() / 1000 - (int64_t)time(NULL);
  CHECK(real >= -1 && real <= 1);
  sessions();
  everywhere();
  session_times();
  other_sites();
  passwords();
  if (stored) limits();
  addresses();
  sign_up_helpers();
  api_tokens();
  if (stored) broken(), real_visit();
  random_input();
  if (stored) an_release(stored);
  end_visit();
  an_auth_stop(&auth);
  an_db_close(db);
  return finish("auth");
}
