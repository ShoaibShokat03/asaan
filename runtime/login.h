// Logins in the language: `allow user`, `allow role(...)` and auth.... The compiler calls these functions.
// auth.h does the work. This file connects it with the pages and with the class User.
#ifndef AN_LOGIN_H
#define AN_LOGIN_H
#include "web.h"
#include "auth.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"


static an_auth an_login_auth;
static struct { const an_type *type; const an_db_table *table; int id, role, email, password; } an_login_users; // -1 without one
static int an_login_line; // of the call that is running
static int64_t an_login_who_id(void);
static bool an_login_who(an_str **role);
static void *an_login_token_now(int line);
static const void *an_login_field(const void *user, int i);
#define AN_LOGIN_PASSWORD_LEAST 8

static void an_login_fail(const an_auth_error *e, int line) { an_fail(an_from_c(e->message), e->kind == AN_AUTH_PUBLIC, line); }

// Call after an_data_start. `id`, `role`, `email` and `password` are places in the fields of the class User.
static void an_login_start(const an_type *type, const an_db_table *table, int id, int role, int email, int password) {
  an_auth_error e = {0};
  an_auth_settings set = an_auth_normal;
  const char *proxies = getenv("TRUSTED_PROXIES");
  char *end = NULL;
  long n = proxies && *proxies ? strtol(proxies, &end, 10) : 0;
  if (n < 0 || n > 10 || (end && *end)) an_stop(0, "The setting TRUSTED_PROXIES must be a number from 0 to 10");
  set.proxies = (int)n;
  an_login_users = (typeof(an_login_users)){type, table, id, role, email, password};
  an_docs_who = an_login_who;
  an_web_who = an_login_who_id;
  if (!an_auth_make_tables(an_data, &e) || !an_auth_start(&an_login_auth, an_data, &set, &e)) an_stop(0, e.message);
}

// For the documents of the apis.
static void *an_login_now(int line);
static bool an_login_who(an_str **role) {
  void *user = an_login_now(0);
  if (!user && !an_failure) user = an_login_token_now(0);
  if (!user) return false;
  if (an_login_users.role >= 0) *role = an_keep(*(an_str *const *)an_login_field(user, an_login_users.role));
  an_drop(user);
  return true;
}

// For the history of a table.
static int64_t an_login_id(const void *user);
static int64_t an_login_who_id(void) {
  const an_web_call *c = an_web_now;
  an_str *waits = an_failure; // it must go on after this
  an_head *object = an_failure_object;
  int line = an_failure_line;
  an_failure = NULL, an_failure_object = NULL;
  void *user = c && c->request ? an_login_now(0) : NULL;
  if (an_failure) an_release(an_take_failure());
  if (waits) an_failure = waits, an_failure_object = object, an_failure_line = line;
  if (!user) return 0;
  int64_t id = an_login_id(user);
  an_drop(user);
  return id;
}

static void an_login_end(void) { an_auth_stop(&an_login_auth); }

// What is known about the browser of this visit. In tests there is no visit.
static an_auth_visit *an_login_visit(void) {
  static an_auth_visit outside;
  an_web_call *c = an_web_now;
  if (!c) return outside = (an_auth_visit){.auth = &an_login_auth, .db = an_data}, &outside;
  if (!c->login) {
    an_auth_visit *v = c->login = an_db_zeroed(1, sizeof *v);
    *v = (an_auth_visit){.auth = &an_login_auth, .db = an_data, .request = c->request, .response = c->response};
  }
  return c->login;
}

// ---------- The account ----------

static const void *an_login_field(const void *user, int i) { return (const char *)user + an_login_users.type->fields[i].offset; }
static int64_t an_login_id(const void *user) { return *(const int64_t *)an_login_field(user, an_login_users.id); }

static bool an_member_fit(void *user, int line);

// Reads the account again from the database. NULL when it is gone, or with an_failure.
static void *an_login_load(int64_t id, int line) {
  const an_db_table *t = an_login_users.table;
  an_db_buf b = {0};
  an_db_puts(&b, "select ");
  for (int i = 0; i < t->count; i++) {
    if (i) an_db_puts(&b, ", ");
    an_db_put_name(&b, an_data_kind, t->fields[i].name);
  }
  an_db_puts(&b, " from ");
  an_db_put_name(&b, an_data_kind, t->name);
  an_db_puts(&b, " where ");
  an_db_put_name(&b, an_data_kind, t->fields[an_login_users.id].name);
  an_db_puts(&b, " = ");
  an_str *pieces[] = {an_db_finish(&b), an_from_c("")};
  an_db_value value = an_db_int(id);
  void *user = an_data_one(&an_db_main, an_login_users.type, NULL, &(an_query){1, pieces, &value, 0}, NULL, NULL, line);
  an_release(pieces[0]);
  an_release(pieces[1]);
  if (user && !an_member_fit(user, line)) return an_drop(user), NULL;
  return user;
}

// A mark made from the secret fields of the account, such as the saved password. It is kept in each
// session and reset code, so a new password ends all older ones, also when it is changed by hand.
static bool an_login_mark(const void *user, const char *what, int64_t until, unsigned char out[AN_HASH]) {
  const an_type *t = an_login_users.type;
  int64_t head[2] = {an_login_id(user), until};
  an_buf b = {0};
  an_put(&b, what, (int64_t)strlen(what) + 1);
  an_put(&b, (const char *)head, sizeof head);
  for (int i = 0; i < t->field_count; i++) {
    if (!t->fields[i].is_private) continue;
    an_json_out o = {0};
    const char *reason;
    an_web_json(&o, t->fields[i].type, an_login_field(user, i), 0);
    an_str *text = an_json_done(&o, &reason);
    int64_t len = text ? text->len : -1;
    an_put(&b, (const char *)&len, sizeof len);
    if (text) an_put(&b, text->data, len), an_wipe(text->data, (size_t)len), an_release(text);
  }
  bool ok = an_hmac(an_login_auth.key, AN_HASH, b.data, (size_t)b.len, out);
  an_wipe(b.data, (size_t)b.len);
  free(b.data);
  return ok;
}

static void *an_login_token_now(int line);
static void *an_login_now(int line);
#include "member.h"

// Who is signed in? NULL for nobody, or with an_failure.
static void *an_login_now(int line) {
  if (an_web_now && an_web_now->request && (an_web_now->request->as || an_web_now->request->work)) return an_web_now->request->as ? an_login_load(an_web_now->request->as, line) : NULL; // see work.h
  if (an_web_now && an_web_now->route && an_web_now->route->by_token) { // never the cookie
    void *user = an_login_token_now(line);
    if (user) an_user_language_seen(an_login_id(user));
    return user;
  }
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  unsigned char mark[AN_HASH];
  if (!v->request) return NULL;
  if (!an_auth_user(v, &e)) return an_login_fail(&e, line), NULL;
  if (!v->user_id) return NULL;
  void *user = an_login_load(v->user_id, line);
  if (an_failure) return NULL;
  if (user && an_login_mark(user, "session", 0, mark) && an_same_secret(mark, v->mark, AN_HASH)) return an_user_language_seen(v->user_id), user;
  if (user) an_drop(user);
  an_auth_forget(v); // the account was removed, or its password changed
  return NULL;
}

// ---------- Going to the login page and back ----------

#define AN_LOGIN_NEXT "__Host-asaan-next"
#define AN_LOGIN_NEXT_MOST 1500

static void an_login_set_next(an_web_call *c, const char *value, int64_t age) {
  an_http_set_cookie(c->response, an_view_of(AN_LOGIN_NEXT), an_view_of(value), &(an_http_cookie_rules){.max_age = age});
}

static void an_login_next(an_web_call *c, an_view to) {
  if (to.len <= AN_LOGIN_NEXT_MOST) {
    char text[AN_BASE64_SIZE(AN_LOGIN_NEXT_MOST) + 1];
    an_to_base64(to.data, (size_t)to.len, true, text);
    an_login_set_next(c, text, 600);
  }
}

static an_head *an_login_number(int64_t id) { return an_login_load(id, 0); } // for `asaan talk --as`

// For work.h
static void *an_login_of_email(const an_str *email, int line);
static int64_t an_login_number_of(const an_str *email, int line) {
  void *user = an_login_of_email(email, line);
  int64_t id = user ? an_login_id(user) : 0;
  if (user) an_drop(user);
  return id;
}
// For ai.h: the company and the department of the person of this visit
static int an_login_company = -1, an_login_department = -1; // fields of the class User
static int an_login_share(char kind, an_buf *out, int line) {
  int field = kind == 'c' ? an_login_company : an_login_department;
  void *user = field >= 0 && an_web_now ? an_login_now(line) : NULL;
  if (an_failure || !user) return 0;
  const an_type *t = an_login_users.type;
  char text[60];
  if (kind == 'd' && an_login_company >= 0) snprintf(text, sizeof text, "%lld ", (long long)*(const int64_t *)an_login_field(user, an_login_company)), an_put_c(out, text);
  if (kind == 'd' && t->fields[field].type->kind == AN_TEXT) {
    const an_str *name = *(an_str *const *)an_login_field(user, field);
    an_put(out, name->data, name->len);
  } else snprintf(text, sizeof text, "%lld", (long long)*(const int64_t *)an_login_field(user, field)), an_put_c(out, text);
  an_drop(user);
  return 1;
}
static an_str *an_login_role_of(int64_t id, int line) {
  void *user = an_login_users.role >= 0 ? an_login_load(id, line) : NULL;
  if (an_failure || !user) return an_from_c("");
  an_str *role = an_keep(*(an_str *const *)an_login_field(user, an_login_users.role));
  an_drop(user);
  return role;
}
static int64_t an_login_company_of(int64_t id, int field, int line) {
  void *user = an_login_load(id, line);
  if (an_failure || !user) return 0;
  int64_t company = *(const int64_t *)an_login_field(user, field);
  an_drop(user);
  return company;
}

static void an_login_ask(an_web_call *c, int line) {
  an_login_next(c, c->request->target);
  an_str *login = an_from_c("/login");
  an_web_go_to(login, false, line);
  an_release(login);
}

// Goes to the page that the visitor wanted before signing in, or else to `other`. The cookie comes from
// the browser, so it is not trusted: only a page of this site is possible.
static void an_login_go_back(an_web_call *c, an_str *other, int line) {
  an_str *text = an_http_cookie(c->request, AN_LOGIN_NEXT), *to = NULL;
  if (text) {
    int64_t len = text->len / 4 * 3 + (text->len % 4 ? text->len % 4 - 1 : 0);
    char place[AN_LOGIN_NEXT_MOST];
    an_http_response r = {0};
    if (len && len <= AN_LOGIN_NEXT_MOST && an_from_base64(text->data, (size_t)text->len, true, place, (size_t)len) && an_utf8_ok(place, len) && an_http_go_to(&r, (an_view){place, len})) to = an_db_copy(place, len);
    an_http_response_free(&r);
    an_release(text);
    an_login_set_next(c, "", -1);
  }
  an_web_go_to(to ? to : other, false, line);
  if (to) an_release(to);
}

// ---------- allow user, allow role ----------

// Gives the user, or NULL when the visit must stop here: the answer is then ready.
static void *an_login_need(an_web_call *c, const char *role, int line) {
  an_auth_error e = {0};
  void *user = an_login_now(line);
  if (an_failure) return NULL;
  if (!user) {
    if (c->route->is_page) an_login_ask(c, line);
    else an_web_refuse(c, 401, "Please sign in first");
    return NULL;
  }
  bool in = role && !strncmp(role, "member ", 7), may = !in || an_member_may(user, role + 7, line);
  if (an_failure) return an_drop(user), NULL;
  const an_str *has = role && !in ? *(an_str *const *)an_login_field(user, an_login_users.role) : NULL;
  if (!may) an_web_refuse(c, 403, "Your account cannot use this in this company");
  else if (has && (has->len != (int64_t)strlen(role) || memcmp(has->data, role, (size_t)has->len))) an_web_refuse(c, 403, "Your account cannot use this");
  else if ((c->route->socket || an_web_reads_body(c)) && !c->request->as && !an_web_from_app(c) && !an_auth_from_here(an_login_visit(), &e)) an_web_refuse(c, 403, "%s", e.message);
  else return user;
  an_drop(user);
  return NULL;
}

// ---------- auth. ----------

static an_str *an_login_hash(an_str *password) {
  int line = an_login_line;
  an_auth_error e = {0};
  an_str *out = NULL;
  const char *problem = an_auth_password_problem(password, NULL, AN_LOGIN_PASSWORD_LEAST);
  if (an_db_letters(password) < AN_LOGIN_PASSWORD_LEAST) problem = "Use at least 8 letters in the password";
  if (problem) return an_fail(an_from_c(problem), true, line), NULL;
  if (!an_auth_hash(an_login_visit(), password, &out, &e)) return an_login_fail(&e, line), NULL;
  return out;
}

static bool an_login_check(an_str *password, an_str *hash, an_str *login) {
  int line = an_login_line;
  an_auth_error e = {0};
  bool right = false;
  if (!an_auth_check(an_login_visit(), login, password, hash, &right, &e)) an_login_fail(&e, line);
  return right;
}

static void an_login_sign_in(an_head *given, an_str *go_to) {
  int line = an_login_line;
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  if (an_web_now && an_web_now->route && an_web_now->route->by_token) return an_fail(an_from_c("Here people sign in with a token, so auth.signIn cannot be used"), false, line);
  void *user = an_login_load(an_login_id(given), line); // it can have a new password by now
  if (an_failure) return;
  if (!user) {
    an_fail(an_from_c("This account does not exist, so it cannot sign in"), false, line);
    return;
  }
  int64_t id = an_login_id(user);
  unsigned char mark[AN_HASH];
  bool ok = an_login_mark(user, "session", 0, mark) || an_auth_fail(&e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  an_drop(user);
  ok = ok && (an_auth_user(v, &e)); // so that an older session of this browser is found and ended
  if (ok) memcpy(v->mark, mark, AN_HASH), ok = an_auth_sign_in(v, id, &e);
  if (!ok) an_login_fail(&e, line);
  else if (go_to) an_login_go_back(an_web_now, go_to, line);
}

static void an_login_sign_out(bool everywhere) {
  int line = an_login_line;
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  bool ok = an_auth_user(v, &e);
  int64_t id = v->user_id;
  if (ok && everywhere && id) ok = an_auth_token_remove_all(v->db, id, &e) && an_auth_sign_out_everywhere(v, id, false, &e); // apps too
  else if (ok) ok = an_auth_sign_out(v, &e);
  if (!ok) an_login_fail(&e, line);
}

static an_head *an_login_user(void) { return an_login_now(an_login_line); }

// ---------- A code for a forgotten password ----------

// Works for one hour, and only until the password is changed. Nothing about it is saved.
typedef struct { int64_t id, until; unsigned char mark[AN_HASH]; } an_login_code;
#define AN_LOGIN_CODE_TEXT AN_BASE64_SIZE(sizeof(an_login_code))

static an_str *an_login_reset_code(an_head *user) {
  int line = an_login_line;
  an_login_code code = {.id = an_login_id(user), .until = an_auth_clock() + 3600000};
  void *now = an_login_load(code.id, line);
  char text[AN_LOGIN_CODE_TEXT + 1];
  if (an_failure) return NULL;
  bool ok = now && an_login_mark(now, "reset", code.until, code.mark);
  if (now) an_drop(now);
  if (!ok) return an_fail(an_from_c("A code for this account could not be made"), false, line), NULL;
  an_to_base64(&code, sizeof code, true, text);
  return an_from_c(text);
}

static an_head *an_login_user_of_code(an_str *text) {
  int line = an_login_line;
  an_login_code code;
  unsigned char mark[AN_HASH];
  if (text->len != (int64_t)AN_LOGIN_CODE_TEXT || !an_from_base64(text->data, (size_t)text->len, true, &code, sizeof code) || code.until < an_auth_clock()) return NULL;
  void *user = an_login_load(code.id, line);
  if (an_failure || !user) return NULL;
  if (an_login_mark(user, "reset", code.until, mark) && an_same_secret(mark, code.mark, AN_HASH)) return user;
  an_drop(user);
  return NULL;
}

#include "token.h"
#include "twostep.h"

#pragma GCC diagnostic pop
#endif
