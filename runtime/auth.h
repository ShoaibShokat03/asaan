// Signing in: passwords, sessions, calls from the browser, tokens for other programs, and
// limits on wrong passwords. Everything here runs on the thread of the program; only the
// password hashing goes to a worker, as plain bytes.
#ifndef AN_AUTH_H
#define AN_AUTH_H
#ifndef AN_DB_H
#include "db.h"
#endif
#ifndef AN_HTTP_H
#include "http.h"
#endif
#ifndef AN_CRYPTO_H
#include "crypto.h"
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Errors ----------

// The same kinds as errors in the language. Only the message of PUBLIC is for the visitor.
typedef enum { AN_AUTH_OK, AN_AUTH_PUBLIC, AN_AUTH_BAD_INPUT, AN_AUTH_SIGNED_OUT, AN_AUTH_NOT_ALLOWED, AN_AUTH_NETWORK, AN_AUTH_SERVER } an_auth_problem;

typedef struct {
  an_auth_problem kind;
  int wait; // seconds, after too many tries. Good for a Retry-After header
  char message[300];
} an_auth_error;

static bool an_auth_fail(an_auth_error *e, an_auth_problem kind, const char *message) { // always false
  e->kind = kind;
  e->wait = 0;
  snprintf(e->message, sizeof e->message, "%s", message);
  return false;
}

static bool an_auth_fail_db(an_auth_error *e, an_db_error *from) { // also frees `from`
  an_auth_fail(e, from->kind == AN_DB_LOST ? AN_AUTH_NETWORK : AN_AUTH_SERVER, "The sign-in data could not be read or saved");
  if (from->message) {
    size_t used = strlen(e->message), len = (size_t)from->message->len;
    if (len > 200) len = 200;
    while (len && !an_db_utf8(from->message->data, (int64_t)len)) len--;
    snprintf(e->message + used, sizeof e->message - used, ": %.*s", (int)len, from->message->data);
  }
  an_db_error_free(from);
  return false;
}

#define AN_AUTH_NO_CRYPTO AN_SYSTEM " could not give random numbers or a hash"

// ---------- Tables ----------

// Only hashes of tokens are saved, so someone who can read the database cannot sign in with them.
// Times are milliseconds since 1970, UTC.
static const an_db_field an_auth_session_fields[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "token_hash", .type = AN_DB_BYTES, .unique = true, .max = AN_HASH},
    {.name = "user_id", .type = AN_DB_INT}, {.name = "created", .type = AN_DB_INT}, {.name = "seen", .type = AN_DB_INT},
    {.name = "mark", .type = AN_DB_BYTES, .max = AN_HASH}};
static const an_db_field an_auth_token_fields[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "token_hash", .type = AN_DB_BYTES, .unique = true, .max = AN_HASH},
    {.name = "user_id", .type = AN_DB_INT}, {.name = "name", .type = AN_DB_TEXT, .max = 100}, {.name = "created", .type = AN_DB_INT},
    {.name = "seen", .type = AN_DB_INT, .nullable = true}, {.name = "expires", .type = AN_DB_INT, .nullable = true},
    {.name = "mark", .type = AN_DB_BYTES, .nullable = true, .max = AN_HASH}};
static const an_db_field an_auth_key_fields[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "name", .type = AN_DB_TEXT, .unique = true, .max = 64}, {.name = "value", .type = AN_DB_BYTES, .max = 64}};
// The last step of 30 seconds that a two-step code was used for, so that each code works once. See twostep.h.
static const an_db_field an_auth_code_fields[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "code_key", .type = AN_DB_BYTES, .unique = true, .max = AN_HASH}, {.name = "step", .type = AN_DB_INT}};
// Invitations into a company, see member.h
static const an_db_field an_auth_invite_fields[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "code_key", .type = AN_DB_BYTES, .unique = true, .max = AN_HASH}, {.name = "company_id", .type = AN_DB_INT}, {.name = "email", .type = AN_DB_TEXT, .max = 255}, {.name = "role", .type = AN_DB_TEXT, .max = 100}, {.name = "until_ms", .type = AN_DB_INT}};
static const an_db_table an_auth_tables[] = {{.name = "asaan_sessions", .count = 6, .fields = an_auth_session_fields}, {.name = "asaan_user_tokens", .count = 8, .fields = an_auth_token_fields}, {.name = "asaan_keys", .count = 3, .fields = an_auth_key_fields}, {.name = "asaan_codes", .count = 3, .fields = an_auth_code_fields}, {.name = "asaan_invites", .count = 6, .fields = an_auth_invite_fields}};
#define AN_AUTH_TABLES 4
#define AN_AUTH_INVITES 4 // only made when the program has members
static bool an_auth_invites;

// In a program, each command waits for a free connection, so that other visitors go on, or it uses the
// connection of the open transaction. `db` is only for programs without store.h.
#ifdef AN_STORE_H
static bool an_auth_in_transaction(const an_db *db) { (void)db; return an_data_open(&an_db_main) != NULL; }
static bool an_auth_command(an_db *db, const an_query *q, an_db_rows *rows, int64_t *changed, an_db_error *e) { (void)db; an_data_own = true; return an_data_command(&an_db_main, q, rows, AN_DB_MAX_ROWS, changed, e); }
static bool an_auth_db_insert(an_db *db, const an_db_table *t, int n, const int *fields, const an_db_value *values, an_db_rows *row, an_db_error *e) { (void)db; an_data_own = true; return an_data_add(&an_db_main, t, n, fields, values, row, e); }
#else
static bool an_auth_in_transaction(const an_db *db) { return db->in_transaction; }
static bool an_auth_command(an_db *db, const an_query *q, an_db_rows *rows, int64_t *changed, an_db_error *e) { return rows ? an_db_all(db, q, rows, e) : an_db_run(db, q, changed, e); }
static bool an_auth_db_insert(an_db *db, const an_db_table *t, int n, const int *fields, const an_db_value *values, an_db_rows *row, an_db_error *e) { return an_db_insert(db, t, n, fields, values, row, e); }
#endif

// Runs SQL with a `?` for each value.
static bool an_auth_do(an_db *db, an_db_rows *rows, int64_t *changed, an_auth_error *e, const char *sql, int count, const an_db_value *values) {
  an_str *pieces[8];
  for (int i = 0; i <= count; i++) {
    const char *end = i < count ? strchr(sql, '?') : sql + strlen(sql);
    pieces[i] = an_db_copy(sql, end - sql);
    sql = end + 1;
  }
  an_query q = {count, pieces, values, 0};
  an_db_error problem = {0};
  bool ok = an_auth_command(db, &q, rows, changed, &problem);
  for (int i = 0; i <= count; i++) an_release(pieces[i]);
  return ok || an_auth_fail_db(e, &problem);
}
#define AN_AUTH_VALUES(...) (int)(sizeof((an_db_value[]){__VA_ARGS__}) / sizeof(an_db_value)), (an_db_value[]){__VA_ARGS__}

// Makes the tables that are missing.
static bool an_auth_make_tables(an_db *db, an_auth_error *e) {
  for (int i = 0; i < AN_AUTH_TABLES + an_auth_invites; i++) {
    an_db_error problem = {0};
    an_str *sql = an_db_table_sql(db->kind, &an_auth_tables[i], &problem);
    if (!sql) return an_auth_fail_db(e, &problem);
    static const char start[] = "create table ", safe[] = "create table if not exists ";
    an_db_buf b = {0};
    an_db_puts(&b, safe);
    an_db_put(&b, sql->data + sizeof start - 1, (size_t)sql->len - (sizeof start - 1));
    an_release(sql);
    sql = an_db_finish(&b);
    bool ok = an_db_run(db, &(an_query){0, &sql, NULL, 0}, NULL, &problem);
    an_release(sql);
    if (!ok) return an_auth_fail_db(e, &problem);
  }
  return true;
}

// ---------- Limits on tries ----------

// Each key has a bucket with room for `most` tries, and one try drains away every `every` ms.
// The buckets are in memory, and a restart empties them. The copies of app.cores() count together, and with SHARED_REDIS all servers.
typedef enum { AN_LIMIT_WORK, AN_LIMIT_ADDRESS, AN_LIMIT_PAIR, AN_LIMIT_STRANGERS, AN_LIMIT_DEVICE, AN_LIMIT_CODE, AN_LIMIT_CODE_ADDRESS } an_limit_kind;
static const struct { int64_t most, every; } an_try_limits[] = {
    [AN_LIMIT_WORK] = {100, 1000},       // all password work for one address, right or wrong
    [AN_LIMIT_ADDRESS] = {50, 10000},    // wrong tries from one address, on any account. Many people can share one
    [AN_LIMIT_PAIR] = {10, 180000},      // wrong tries from one address on one account
    [AN_LIMIT_STRANGERS] = {100, 60000}, // wrong tries on one account, from all unknown browsers
    [AN_LIMIT_DEVICE] = {20, 60000},     // tries from one browser that signed in to this account before
    [AN_LIMIT_CODE] = {10, 600000},      // wrong two-step codes on one account, from everywhere: a code is short, so few tries
    [AN_LIMIT_CODE_ADDRESS] = {50, 10000}, // wrong two-step codes from one address
};

#define AN_LIMIT_SETS 8192 // each with 8 places: 1 MB together
typedef struct { uint64_t tag; int64_t until; } an_limit_place; // until: when the bucket is empty
typedef struct { unsigned char secret[AN_HASH]; an_limit_place places[AN_LIMIT_SETS][8]; } an_limiter;
typedef struct { an_limit_kind kind; unsigned char key[AN_HASH]; } an_limit_key;

// The place of this key. A new key takes the place that is emptiest, so a flood of new
// keys cannot push out one that has had many tries.
static an_limit_place *an_limit_find(an_limiter *l, const an_limit_key *k, bool add) {
  an_limit_place *set = l->places[(k->key[0] | k->key[1] << 8) % AN_LIMIT_SETS], *best = set;
  uint64_t tag;
  memcpy(&tag, k->key + 8, sizeof tag);
  tag |= 1; // 0 is an unused place
  for (int i = 0; i < 8; i++) {
    if (set[i].tag == tag) return &set[i];
    if (set[i].until < best->until) best = &set[i];
  }
  if (add) *best = (an_limit_place){tag, 0};
  return add ? best : NULL;
}

// Gives 0 when the try is allowed and counted, or how many ms to wait.
static int64_t an_limit_take_one(an_limiter *l, const an_limit_key *k, int64_t now) {
  an_limit_place *p = an_limit_find(l, k, true);
  int64_t every = an_try_limits[k->kind].every, most = every * an_try_limits[k->kind].most, level = p->until - now;
  if (level < 0) level = 0;
  if (level > most) level = most; // the clock was set back
  if (level + every > most) return p->until = now + level, level + every - most;
  p->until = now + level + every;
  return 0;
}

static void an_limit_give_back_one(an_limiter *l, const an_limit_key *k) {
  an_limit_place *p = an_limit_find(l, k, false);
  if (p) p->until -= an_try_limits[k->kind].every;
}

// With app.cores(), all copies of the website count together: otherwise a stranger could try more passwords.
#ifdef AN_CORES_H
_Static_assert(sizeof(an_limiter) <= sizeof((an_cores_memory *)0)->logins, "an_limiter does not fit");
static an_limiter *an_limit_all(an_limiter *own) { return an_cores ? (an_limiter *)an_cores->logins : own; }
static void an_limit_lock(bool on) { if (an_cores && on) an_cores_lock(); else if (an_cores) an_cores_unlock(); }
#else
static an_limiter *an_limit_all(an_limiter *own) { return own; }
static void an_limit_lock(bool on) { (void)on; }
#endif
static int64_t an_limit_take(an_limiter *l, const an_limit_key *k, int64_t now) {
  an_limit_lock(true);
  int64_t wait = an_limit_take_one(an_limit_all(l), k, now);
  an_limit_lock(false);
#ifdef AN_SERVERS_H
  if (!wait && an_servers.up) {
    char name[96];
    int64_t every = an_try_limits[k->kind].every;
    wait = an_servers_bucket(an_servers_name(name, "try", k->key, AN_HASH), every, every * an_try_limits[k->kind].most);
    if (wait) an_limit_lock(true), an_limit_give_back_one(an_limit_all(l), k), an_limit_lock(false);
  }
#endif
  return wait;
}
static void an_limit_give_back(an_limiter *l, const an_limit_key *k) {
  an_limit_lock(true);
  an_limit_give_back_one(an_limit_all(l), k);
  an_limit_lock(false);
#ifdef AN_SERVERS_H
  char name[96];
  if (an_servers.up) an_servers_bucket_back(an_servers_name(name, "try", k->key, AN_HASH), an_try_limits[k->kind].every);
#endif
}

// ---------- Settings, and one visit ----------

typedef struct {
  int64_t idle_ms, total_ms;   // a session ends after this long without a visit, and after this long in any case
  int64_t (*clock)(void);      // milliseconds since 1970, UTC
  an_scrypt_cost cost;         // for new password hashes
  const char *origin;          // such as "https://example.com". NULL: the Host header decides
  int proxies;                 // how many trusted servers, such as an HTTPS proxy, stand in front
  bool over_http;              // only for development on a phone or old browser: cookies also without HTTPS
} an_auth_settings;

#define AN_DAY ((int64_t)86400000)

static int64_t an_auth_clock(void) {
#ifdef AN_FAKES
  if (an_fake_ms) return an_fake_ms;
#endif
  FILETIME t;
  GetSystemTimeAsFileTime(&t);
  return (int64_t)(((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000) - 11644473600000;
}
static const an_auth_settings an_auth_normal = {7 * AN_DAY, 30 * AN_DAY, an_auth_clock, {15, 8, 3}, NULL, 0, false};

typedef struct {
  an_auth_settings set;
  unsigned char key[AN_HASH]; // signs the cookies of known browsers. Saved in the database
  an_limiter *limiter;
  int64_t next_cleaning, next_token_cleaning, next_code_cleaning;
} an_auth;

#define AN_TOKEN 32
#define AN_TOKEN_TEXT AN_BASE64_SIZE(AN_TOKEN)

// One request. Start with {auth, db, request, response}; the rest is filled in when needed.
// `request` may be NULL outside the web, but then only hashing and API tokens work.
typedef struct {
  an_auth *auth;
  an_db *db;
  const an_http_request *request;
  an_http_response *response;
  bool looked;                   // the cookie was already checked
  int64_t session_id, user_id;   // 0 when signed out
  unsigned char token[AN_TOKEN]; // of this session
  unsigned char mark[AN_HASH];   // given at sign_in and read back by an_auth_user. login.h puts a hash of the password in it
} an_auth_visit;

static void an_auth_stop(an_auth *a) {
  if (a->limiter) an_wipe(a->limiter->secret, AN_HASH);
  free(a->limiter);
  an_wipe(a, sizeof *a);
}

static bool an_auth_read_key(an_auth *a, an_db *db, bool *found, an_auth_error *e) {
  an_db_rows rows;
  an_str *name = an_from_c("device"), *value;
  bool ok = an_auth_do(db, &rows, NULL, e, "select value from asaan_keys where name = ?", AN_AUTH_VALUES(an_db_text(name)));
  an_release(name);
  if (!ok) return false;
  an_db_error problem = {0};
  *found = rows.count > 0;
  if (*found) {
    ok = an_db_read_bytes(&rows, 0, 0, &value, &problem);
    if (!ok) an_auth_fail_db(e, &problem);
    else {
      if (value->len == AN_HASH) memcpy(a->key, value->data, AN_HASH);
      else ok = an_auth_fail(e, AN_AUTH_SERVER, "The key in the table asaan_keys is damaged");
      an_release(value);
    }
  }
  an_db_rows_free(&rows);
  return ok;
}

// Call once, when the program starts and the tables exist. `settings` may be NULL. After an error there is nothing to stop.
static bool an_auth_start(an_auth *a, an_db *db, const an_auth_settings *settings, an_auth_error *e) {
  *a = (an_auth){.set = settings ? *settings : an_auth_normal};
  const an_auth_settings *s = &a->set;
  if (s->idle_ms < 60000 || s->total_ms < s->idle_ms || s->total_ms > 3650 * AN_DAY || !s->clock || s->proxies < 0 || s->proxies > 10 || !an_scrypt_cost_ok(&s->cost))
    return an_auth_fail(e, AN_AUTH_SERVER, "The settings for signing in are not correct");
  a->limiter = AN_SYS(calloc(1, sizeof *a->limiter), NULL);
  if (!a->limiter) return an_auth_fail(e, AN_AUTH_SERVER, "There is not enough memory");
  bool found = false, ok = an_random(a->limiter->secret, AN_HASH) || an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  ok = ok && an_auth_read_key(a, db, &found, e);
  if (ok && !found) {
    unsigned char key[AN_HASH];
    ok = an_random(key, AN_HASH) || an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
    if (ok) {
      an_str *name = an_from_c("device"), *value = an_db_copy((char *)key, AN_HASH);
      an_db_error problem = {0};
      ok = an_auth_db_insert(db, &an_auth_tables[2], 2, (int[]){1, 2}, (an_db_value[]){an_db_text(name), an_db_bytes(value)}, NULL, &problem);
      // Another server that starts at the same moment may have been first.
      if (!ok && problem.kind == AN_DB_UNIQUE) an_db_error_free(&problem), ok = true;
      if (!ok) an_auth_fail_db(e, &problem);
      an_wipe(value->data, AN_HASH);
      an_release(name);
      an_release(value);
      if (ok) ok = an_auth_read_key(a, db, &found, e) && (found || an_auth_fail(e, AN_AUTH_SERVER, "The key for signing in could not be saved"));
    }
    an_wipe(key, sizeof key);
  }
  if (!ok) an_auth_stop(a);
  return ok;
}

// ---------- Cookies ----------

// `__Host-` makes browsers refuse the cookie unless it is Secure and for this exact site,
// so another site under the same main name cannot plant one.
static const char *an_auth_cookie_name(const an_auth *a, bool device) {
  if (device) return a->set.over_http ? "asaan-device" : "__Host-asaan-device";
  return a->set.over_http ? "asaan-session" : "__Host-asaan-session";
}

// Replaces a cookie of the same name that was set earlier in this answer. An empty value deletes it.
static bool an_auth_set_cookie(const an_auth_visit *v, bool device, const char *value) {
  const char *name = an_auth_cookie_name(v->auth, device);
  size_t len = strlen(name);
  an_http_pairs *h = &v->response->headers;
  int kept = 0;
  for (int i = 0; i < h->count; i++) {
    an_http_pair p = h->items[i];
    if (an_view_is(an_str_view(p.name), "set-cookie") && p.value->len > (int64_t)len && !memcmp(p.value->data, name, len) && p.value->data[len] == '=') {
      an_release(p.name);
      an_release(p.value);
    } else h->items[kept++] = p;
  }
  h->count = kept;
  int64_t age = device ? 180 * 86400 : v->auth->set.total_ms / 1000;
  an_http_cookie_rules rules = {.max_age = *value ? age : -1, .also_over_http = v->auth->set.over_http, .same_site_only = device};
  return an_http_set_cookie(v->response, an_view_of(name), an_view_of(value), &rules);
}

static bool an_auth_read_token(const an_auth_visit *v, unsigned char token[AN_TOKEN]) {
  an_str *text = v->request ? an_http_cookie(v->request, an_auth_cookie_name(v->auth, false)) : NULL;
  if (!text) return false;
  bool ok = an_from_base64(text->data, (size_t)text->len, true, token, AN_TOKEN);
  an_wipe(text->data, (size_t)text->len);
  an_release(text);
  return ok;
}

// ---------- Sessions ----------

// Finds who is signed in: v->user_id, or 0. False only when the database fails.
// The program must still look up the user: the account may have been removed.
static bool an_auth_user(an_auth_visit *v, an_auth_error *e) {
  unsigned char token[AN_TOKEN], hash[AN_HASH];
  if (v->looked) return true;
  if (!an_auth_read_token(v, token)) return v->looked = true;
  if (!an_sha256(token, sizeof token, hash)) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  an_str *key = an_db_copy((char *)hash, AN_HASH);
  an_db_rows rows;
  bool ok = an_auth_do(v->db, &rows, NULL, e, "select id, user_id, created, seen, mark from asaan_sessions where token_hash = ?", AN_AUTH_VALUES(an_db_bytes(key)));
  an_release(key);
  if (!ok) return false;
  int64_t id = 0, user = 0, created = 0, seen = 0, now = v->auth->set.clock();
  an_db_error problem = {0};
  an_str *mark = NULL;
  if (rows.count)
    ok = an_db_read_int(&rows, 0, 0, &id, &problem) && an_db_read_int(&rows, 0, 1, &user, &problem) && an_db_read_int(&rows, 0, 2, &created, &problem) && an_db_read_int(&rows, 0, 3, &seen, &problem) && an_db_read_bytes(&rows, 0, 4, &mark, &problem);
  an_db_rows_free(&rows);
  if (mark && mark->len == AN_HASH) memcpy(v->mark, mark->data, AN_HASH);
  if (mark) an_release(mark);
  if (!ok) return an_auth_fail_db(e, &problem);
  v->looked = true;
  if (!id || now - created >= v->auth->set.total_ms || now - seen >= v->auth->set.idle_ms) return true;
  v->session_id = id;
  v->user_id = user;
  memcpy(v->token, token, sizeof token);
  an_wipe(token, sizeof token);
  // Not on every visit, to save work. A session can so end up to 5% earlier than idle_ms.
  // If it cannot be saved now, a later visit will do it.
  if (now - seen >= v->auth->set.idle_ms / 20 && !an_auth_in_transaction(v->db)) {
    an_auth_error later;
    an_auth_do(v->db, NULL, NULL, &later, "update asaan_sessions set seen = ? where id = ?", AN_AUTH_VALUES(an_db_int(now), an_db_int(id)));
  }
  return true;
}

static void an_auth_forget(an_auth_visit *v) {
  v->looked = true;
  v->session_id = v->user_id = 0;
  an_wipe(v->token, sizeof v->token);
}

static bool an_auth_remove_session(an_db *db, const unsigned char token[AN_TOKEN], an_auth_error *e) {
  unsigned char hash[AN_HASH];
  if (!an_sha256(token, AN_TOKEN, hash)) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  an_str *key = an_db_copy((char *)hash, AN_HASH);
  bool ok = an_auth_do(db, NULL, NULL, e, "delete from asaan_sessions where token_hash = ?", AN_AUTH_VALUES(an_db_bytes(key)));
  an_release(key);
  return ok;
}

// Ends this session, also for someone who has copied the cookie. The cookie is removed even when
// this gives false, but then the session may still exist in the database.
static bool an_auth_sign_out(an_auth_visit *v, an_auth_error *e) {
  unsigned char token[AN_TOKEN];
  bool have = v->user_id != 0;
  if (have) memcpy(token, v->token, sizeof token); // may be newer than the cookie of the request
  else have = !v->looked && an_auth_read_token(v, token);
  bool ok = !have || an_auth_remove_session(v->db, token, e);
  an_wipe(token, sizeof token);
  an_auth_forget(v);
  if (!an_auth_set_cookie(v, false, "") && ok) ok = an_auth_fail(e, AN_AUTH_SERVER, "The sign-in cookie could not be removed");
  return ok;
}

// Starts a session for this user. The token is always new: one that the browser brought is
// ended and never used again, so nobody can prepare a session for someone else.
static bool an_auth_sign_in(an_auth_visit *v, int64_t user_id, an_auth_error *e) {
  if (user_id < 1) return an_auth_fail(e, AN_AUTH_SERVER, "This account has no id, so it cannot sign in");
  if (!an_auth_sign_out(v, e)) return false;
  unsigned char hash[AN_HASH];
  char text[AN_TOKEN_TEXT + 1];
  if (!an_random(v->token, AN_TOKEN) || !an_sha256(v->token, AN_TOKEN, hash)) return an_auth_forget(v), an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  int64_t now = v->auth->set.clock();
  an_str *key = an_db_copy((char *)hash, AN_HASH), *mark = an_db_copy((char *)v->mark, AN_HASH);
  an_db_rows row;
  an_db_error problem = {0};
  bool ok = an_auth_db_insert(v->db, &an_auth_tables[0], 5, (int[]){1, 2, 3, 4, 5}, (an_db_value[]){an_db_bytes(key), an_db_int(user_id), an_db_int(now), an_db_int(now), an_db_bytes(mark)}, &row, &problem);
  an_release(key);
  an_release(mark);
  if (!ok) return an_auth_forget(v), an_auth_fail_db(e, &problem);
  v->session_id = row.cells[0].i;
  v->user_id = user_id;
  an_db_rows_free(&row);
  an_to_base64(v->token, AN_TOKEN, true, text);
  ok = an_auth_set_cookie(v, false, text);
  an_wipe(text, sizeof text);
  if (!ok) {
    an_auth_remove_session(v->db, v->token, e);
    an_auth_forget(v);
    return an_auth_fail(e, AN_AUTH_SERVER, "The sign-in cookie could not be set");
  }
  if (now >= v->auth->next_cleaning && !an_auth_in_transaction(v->db)) {
    an_auth_error later;
    v->auth->next_cleaning = now + 3600000;
    an_auth_do(v->db, NULL, NULL, &later, "delete from asaan_sessions where created <= ? or seen <= ?",
               AN_AUTH_VALUES(an_db_int(now - v->auth->set.total_ms), an_db_int(now - v->auth->set.idle_ms)));
  }
  return true;
}

// Ends all sessions of a user. Do this after a new password. With `keep_this`, the browser of
// this visit stays signed in. API tokens stay: see an_auth_token_remove_all.
static bool an_auth_sign_out_everywhere(an_auth_visit *v, int64_t user_id, bool keep_this, an_auth_error *e) {
  if (!an_auth_user(v, e)) return false;
  bool mine = v->user_id && v->user_id == user_id;
  if (mine && !keep_this && !an_auth_sign_out(v, e)) return false;
  return an_auth_do(v->db, NULL, NULL, e, "delete from asaan_sessions where user_id = ? and id <> ?", AN_AUTH_VALUES(an_db_int(user_id), an_db_int(v->session_id)));
}

// ---------- Calls from the browser ----------

// The page gives this to its own scripts, and they send it back with each call. Another site
// cannot read it. Empty when signed out. False when there is an error.
static bool an_auth_page_token(an_auth_visit *v, char out[AN_TOKEN_TEXT + 1], an_auth_error *e) {
  unsigned char mac[AN_HASH];
  static const char what[] = "asaan page token";
  out[0] = 0;
  if (!an_auth_user(v, e)) return false;
  if (!v->user_id) return true;
  if (!an_hmac(v->token, AN_TOKEN, what, sizeof what - 1, mac)) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  an_to_base64(mac, AN_HASH, true, out);
  return true;
}

// Is `origin` the site that this request was sent to?
static bool an_auth_own_origin(const an_auth *a, const an_http_request *r, an_view origin) {
  if (a->set.origin) return an_view_is(origin, a->set.origin);
  an_view host;
  if (!an_http_header(r, "host", &host) || !host.len) return false;
  bool https = origin.len > 8 && an_view_is((an_view){origin.data, 8}, "https://");
  if (!https && !(origin.len > 7 && an_view_is((an_view){origin.data, 7}, "http://"))) return false;
  if (r->secure && !https) return false; // someone on the way could have written that page
  int skip = https ? 8 : 7;
  if (!an_view_same((an_view){origin.data + skip, origin.len - skip}, host)) return false;
  if (https || a->set.over_http) return true;
  // Without HTTPS only on this computer. Someone on the network could change such a page.
  static const char *const local[] = {"localhost", "127.0.0.1", "[::1]"};
  for (int i = 0; i < 3; i++) {
    int64_t n = (int64_t)strlen(local[i]);
    if (host.len >= n && an_view_is((an_view){host.data, n}, local[i]) && (host.len == n || host.data[n] == ':')) return true;
  }
  return false;
}

static int an_auth_count_header(const an_http_request *r, const char *name) {
  int n = 0;
  for (int i = 0; i < r->parser->count; i++) n += an_view_is(an_http_header_name(r->parser, i), name);
  return n;
}

// Did a page of this site make this call? Browsers say themselves where a call comes from, and another
// site cannot change that. So a call that does not say it is refused.
static bool an_auth_from_here(const an_auth_visit *v, an_auth_error *e) {
  static const char refused[] = "This call did not come from a page of this site";
  const an_http_request *r = v->request;
  an_view origin, site;
  int origins = an_auth_count_header(r, "origin"), sites = an_auth_count_header(r, "sec-fetch-site");
  if (origins > 1 || sites > 1 || origins + sites == 0) return an_auth_fail(e, AN_AUTH_NOT_ALLOWED, refused);
  if (sites && (!an_http_header(r, "sec-fetch-site", &site) || !an_view_is(site, "same-origin"))) return an_auth_fail(e, AN_AUTH_NOT_ALLOWED, refused);
  if (origins && (!an_http_header(r, "origin", &origin) || !an_auth_own_origin(v->auth, r, origin))) return an_auth_fail(e, AN_AUTH_NOT_ALLOWED, refused);
  return true;
}

// Call this before every `server fn`. `page_token` is what the browser sent, or {0}.
static bool an_auth_browser_call(an_auth_visit *v, an_view page_token, an_auth_error *e) {
  const an_http_request *r = v->request;
  if (r->method.len != 4 || memcmp(r->method.data, "POST", 4)) return an_auth_fail(e, AN_AUTH_NOT_ALLOWED, "A call from the browser must use POST");
  if (!an_auth_from_here(v, e)) return false;
  char want[AN_TOKEN_TEXT + 1];
  if (!an_auth_page_token(v, want, e)) return false;
  if (!v->user_id) return true;
  bool ok = page_token.len == AN_TOKEN_TEXT && an_same_secret(page_token.data, want, AN_TOKEN_TEXT);
  an_wipe(want, sizeof want);
  // Also happens when the visitor signed in again in another tab.
  return ok || an_auth_fail(e, AN_AUTH_NOT_ALLOWED, "This page is too old. Load it again");
}

// ---------- Who is trying ----------

// Reads an address from a proxy: 1.2.3.4, 1.2.3.4:80, 2001:db8::1 or [2001:db8::1]:443. One home or
// company has a whole block of IPv6 addresses, so only the first half of those counts.
static bool an_auth_read_address(an_view text, unsigned char out[9]) {
  char b[64];
  text = an_view_trim(text);
  const char *colon = text.len ? memchr(text.data, ':', (size_t)text.len) : NULL, *end = NULL;
  if (text.len && *text.data == '[') text.data++, text.len--, end = memchr(text.data, ']', (size_t)text.len);
  else if (colon && !memchr(colon + 1, ':', (size_t)(text.data + text.len - colon - 1))) end = colon;
  else end = text.len ? memchr(text.data, '%', (size_t)text.len) : NULL; // fe80::1%eth0
  if (end) text.len = end - text.data;
  if (!text.len || text.len >= (int64_t)sizeof b) return false;
  memcpy(b, text.data, (size_t)text.len);
  b[text.len] = 0;
  unsigned char a[16];
  static const unsigned char v4_in_v6[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
  memset(out, 0, 9);
  if (inet_pton(AF_INET, b, a) == 1) return out[0] = 4, memcpy(out + 1, a, 4), true;
  if (inet_pton(AF_INET6, b, a) != 1) return false;
  if (!memcmp(a, v4_in_v6, 12)) return out[0] = 4, memcpy(out + 1, a + 12, 4), true;
  out[0] = 6;
  memcpy(out + 1, a, 8);
  return true;
}

// The address of the visitor, or false when it is not known. Behind a proxy that was not set in
// `proxies`, all visitors have the address of the proxy; limits on it would lock out everyone.
static bool an_auth_address(const an_auth_visit *v, unsigned char out[9]) {
  if (!v->request) return false;
  int total = 0, wanted = -1, proxies = v->auth->set.proxies;
  const an_http_parser *p = v->request->parser;
  an_view text = {0}, part;
  for (int pass = 0; pass < 2; pass++) {
    int at = 0;
    for (int i = 0; i < p->count; i++) {
      if (!an_view_is(an_http_header_name(p, i), "x-forwarded-for")) continue;
      for (an_view rest = an_http_header_value(p, i); an_view_next(&rest, ',', &part); at++)
        if (at == wanted) text = part;
    }
    total = at;
    wanted = total - proxies; // each trusted server added one at the end. What is before that can be a lie
  }
  if (proxies) return total >= proxies && an_auth_read_address(text, out);
  an_view address = an_view_of(v->request->address);
  bool here = an_view_is(address, "127.0.0.1") || an_view_is(address, "::1") || an_view_is(address, "::ffff:127.0.0.1");
  if (here && (total || an_auth_count_header(v->request, "forwarded"))) return false;
  return an_auth_read_address(address, out);
}

// A key for the limits: what it is about, and one or two parts.
static bool an_limit_make(const an_auth *a, an_limit_key *k, an_limit_kind kind, const void *one, size_t one_len, const void *two, size_t two_len) {
  unsigned char b[2 + 2 * AN_HASH] = {(unsigned char)kind, (unsigned char)one_len};
  k->kind = kind;
  if (one_len + two_len > 2 * AN_HASH) return false;
  memcpy(b + 2, one, one_len);
  if (two_len) memcpy(b + 2 + one_len, two, two_len);
#ifdef AN_SERVERS_H
  if (an_servers.on) return an_hmac(an_servers.key, AN_HASH, b, 2 + one_len + two_len, k->key); // the same name on all servers
#endif
  return an_hmac(an_limit_all(a->limiter)->secret, AN_HASH, b, 2 + one_len + two_len, k->key);
}

// ---------- Passwords ----------

static bool an_auth_too_many(an_auth_error *e, int64_t wait_ms) {
  int64_t minutes = (wait_ms + 59999) / 60000;
  char b[100];
  snprintf(b, sizeof b, "Too many tries. Please wait %lld minute%s and try again", (long long)minutes, minutes == 1 ? "" : "s");
  an_auth_fail(e, AN_AUTH_PUBLIC, b);
  e->wait = (int)((wait_ms + 999) / 1000);
  return false;
}

static void an_auth_fill_job(const an_auth *a, an_password_job *j, const an_str *password) {
  j->cost = a->set.cost;
  j->len = (size_t)password->len;
  memcpy(j->password, password->data, j->len < sizeof j->password ? j->len : sizeof j->password);
}

// auth.hash: gives a new text to save in the database. It waits for a worker.
static bool an_auth_hash(an_auth_visit *v, const an_str *password, an_str **out, an_auth_error *e) {
  unsigned char address[9];
  an_limit_key k;
  if (!password->len) return an_auth_fail(e, AN_AUTH_PUBLIC, "The password is empty");
  if (password->len > AN_PASSWORD_MOST) return an_auth_fail(e, AN_AUTH_PUBLIC, "The password is too long");
  if (an_auth_address(v, address)) {
    if (!an_limit_make(v->auth, &k, AN_LIMIT_WORK, address, sizeof address, NULL, 0)) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
    int64_t wait = an_limit_take(v->auth->limiter, &k, v->auth->set.clock());
    if (wait) return an_auth_too_many(e, wait);
  }
  an_password_job j = {0};
  an_auth_fill_job(v->auth, &j, password);
  AN_OFF_THREAD(an_password_work, &j);
  if (j.result != AN_PASSWORD_RIGHT) return an_auth_fail(e, AN_AUTH_SERVER, "The password could not be hashed. The computer may be out of memory");
  *out = an_from_c(j.stored);
  return true;
}

// The account that someone tries to enter, as 32 bytes. False when it is not known.
// Letters are made small, so `Ali@x.pk` and `ali@x.pk` do not get separate tries.
static bool an_auth_account(const an_str *login, const an_str *stored, unsigned char out[AN_HASH], bool *known) {
  char b[321];
  *known = login || stored;
  if (!*known) return true;
  if (!login) return b[0] = 'h', an_sha256(stored->data, (size_t)stored->len, out);
  an_view t = an_view_trim(an_str_view(login));
  if (t.len > 320) return an_sha256(t.data, (size_t)t.len, out);
  b[0] = 'l';
  for (int64_t i = 0; i < t.len; i++) b[i + 1] = an_lower(t.data[i]);
  return an_sha256(b, (size_t)t.len + 1, out);
}

#define AN_DEVICE_ID 16
#define AN_DEVICE (AN_DEVICE_ID + AN_HASH)

static bool an_auth_device_mac(const an_auth *a, const unsigned char id[AN_DEVICE_ID], const unsigned char account[AN_HASH], unsigned char out[AN_HASH]) {
  unsigned char b[AN_DEVICE];
  memcpy(b, id, AN_DEVICE_ID);
  memcpy(b + AN_DEVICE_ID, account, AN_HASH);
  return an_hmac(a->key, AN_HASH, b, sizeof b, out);
}

// Has this browser signed in to this account before?
static bool an_auth_known_device(const an_auth_visit *v, const unsigned char account[AN_HASH], unsigned char id[AN_DEVICE_ID]) {
  unsigned char all[AN_DEVICE], want[AN_HASH];
  an_str *text = v->request ? an_http_cookie(v->request, an_auth_cookie_name(v->auth, true)) : NULL;
  if (!text) return false;
  bool ok = an_from_base64(text->data, (size_t)text->len, true, all, sizeof all) && an_auth_device_mac(v->auth, all, account, want) && an_same_secret(want, all + AN_DEVICE_ID, AN_HASH);
  an_release(text);
  if (ok) memcpy(id, all, AN_DEVICE_ID);
  return ok;
}

// This cookie does not sign anyone in. It only gives the browser its own number of tries, so
// that strangers who guess passwords cannot lock out the real owner.
static void an_auth_remember_device(const an_auth_visit *v, const unsigned char account[AN_HASH]) {
  unsigned char all[AN_DEVICE];
  char text[AN_BASE64_SIZE(AN_DEVICE) + 1];
  if (!v->response || !an_random(all, AN_DEVICE_ID) || !an_auth_device_mac(v->auth, all, account, all + AN_DEVICE_ID)) return;
  an_to_base64(all, sizeof all, true, text);
  an_auth_set_cookie(v, true, text); // without it, signing in still works
}

// auth.check. `stored` is NULL when there is no such account; it then takes the same time.
// `login` is what the visitor typed as email or name. Then too many tries give a PUBLIC error,
// the same for accounts that exist and that do not. Without it (NULL) the account is known only
// when it exists, so too many tries on it look like a wrong password.
// False means there is no answer, and *right is false too.
static bool an_auth_check(an_auth_visit *v, const an_str *login, const an_str *password, const an_str *stored, bool *right, an_auth_error *e) {
  unsigned char address[9], account[AN_HASH], device[AN_DEVICE_ID];
  an_limit_key keys[4];
  int count = 0, taken = 0;
  bool known, have_address = an_auth_address(v, address), silent = false;
  an_limiter *l = v->auth->limiter;
  *right = false;
  bool ok = an_auth_account(login, stored, account, &known);
  bool own_device = ok && known && an_auth_known_device(v, account, device);
  if (own_device) ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_DEVICE, device, sizeof device, NULL, 0);
  else {
    if (ok && have_address)
      ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_WORK, address, sizeof address, NULL, 0) && an_limit_make(v->auth, &keys[count++], AN_LIMIT_ADDRESS, address, sizeof address, NULL, 0);
    if (ok && have_address && known) ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_PAIR, address, sizeof address, account, sizeof account);
    if (ok && known) ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_STRANGERS, account, sizeof account, NULL, 0);
  }
  if (!ok) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);

  // Counted before the slow part, so that many tries at the same moment do not all get in.
  for (int64_t now = v->auth->set.clock(); taken < count; taken++) {
    int64_t wait = an_limit_take(l, &keys[taken], now);
    if (!wait) continue;
    silent = !login && keys[taken].kind >= AN_LIMIT_PAIR;
    if (silent) break; // the tries stay counted, as they do for an account that does not exist
    for (int i = 0; i < taken; i++) if (keys[i].kind != AN_LIMIT_WORK) an_limit_give_back(l, &keys[i]);
    return an_auth_too_many(e, wait);
  }

  an_password_job j = {.check = true, .has_stored = stored && stored->len < AN_PASSWORD_TEXT};
  an_auth_fill_job(v->auth, &j, password);
  if (j.has_stored) memcpy(j.stored, stored->data, j.stored_len = (size_t)stored->len);
  AN_OFF_THREAD(an_password_work, &j);
  an_wipe(j.stored, sizeof j.stored);
  if (silent) return true;
  if (j.result == AN_PASSWORD_WRONG) return true;
  for (int i = 0; i < count; i++) if (keys[i].kind != AN_LIMIT_WORK && keys[i].kind != AN_LIMIT_DEVICE) an_limit_give_back(l, &keys[i]);
  if (j.result == AN_PASSWORD_NO_ANSWER) return an_auth_fail(e, AN_AUTH_SERVER, "The password could not be checked. The computer may be out of memory");
  if (!own_device) an_auth_remember_device(v, account);
  return *right = true;
}

// After a correct sign-in: should the program save a new hash, because this one is weaker than new ones?
static bool an_auth_hash_is_old(const an_auth *a, const an_str *stored) { return an_password_is_old(stored->data, (size_t)stored->len, &a->set.cost); }

// ---------- Helpers for sign up ----------

// Only the shape: one @, a name before it and a site with a dot after it. Whether the address
// is real can only be learned by sending a message to it.
static bool an_auth_email_ok(const an_str *email) {
  an_view all = an_str_view(email), name, site = all;
  if (!all.len || all.len > 254 || !an_utf8_ok(all.data, all.len) || !an_view_next(&site, '@', &name) || !site.data) return false;
  if (!name.len || name.len > 64 || site.len < 3 || memchr(site.data, '@', (size_t)site.len) || !memchr(site.data, '.', (size_t)site.len)) return false;
  for (int64_t i = 0; i < all.len; i++)
    if ((unsigned char)all.data[i] <= ' ' || all.data[i] == 0x7F || strchr("\"(),:;<>[]\\", all.data[i])) return false;
  for (an_view rest = site, part; an_view_next(&rest, '.', &part);)
    if (!part.len || part.len > 63 || part.data[0] == '-' || part.data[part.len - 1] == '-') return false;
  return true;
}

// What is wrong with a new password, as text for the visitor, or NULL when it is fine. `login`
// may be NULL. Length matters most, so there are no rules about capitals or signs.
static const char *an_auth_password_problem(const an_str *password, const an_str *login, int least) {
  static const char *const common[] = {"password", "123456789", "qwertyuiop", "asdfghjkl", "iloveyou", "administrator", "welcome", "letmein", "pakistan", "football", "1q2w3e4r", "abc123"};
  if (!an_utf8_ok(password->data, password->len)) return "The password has characters that are not correct";
  if (password->len > AN_PASSWORD_MOST) return "The password is too long";
  if (an_db_letters(password) < least) return "The password is too short";
  bool same = true, row = true, back = true;
  for (int64_t i = 1; i < password->len; i++) {
    int step = password->data[i] - password->data[i - 1];
    same = same && !step;
    row = row && (step == 1 || step == -9);
    back = back && (step == -1 || step == 9);
  }
  char b[AN_PASSWORD_MOST + 1];
  for (int64_t i = 0; i < password->len; i++) b[i] = password->data[i] ? an_lower(password->data[i]) : ' ';
  b[password->len] = 0;
  bool easy = same || row || back;
  for (size_t i = 0; i < sizeof common / sizeof *common && !easy; i++) {
    const char *found = strstr(b, common[i]);
    easy = found && password->len - (int64_t)strlen(common[i]) < 6; // a common word with only a little added
  }
  if (login && login->len >= 3 && !easy) {
    an_view rest = an_str_view(login), name;
    an_view_next(&rest, '@', &name);
    easy = an_view_same(an_str_view(password), an_str_view(login)) || (name.len >= 3 && an_view_same((an_view){password->data, name.len < password->len ? name.len : password->len}, name) && password->len - name.len < 6);
  }
  an_wipe(b, sizeof b);
  return easy ? "This password is too easy to guess" : NULL;
}

// ---------- Tokens for other programs ----------

// A new token such as an_4fG...; it can be shown only now, because just its hash is saved.
// `days` 0 means that it does not expire. `mark` can be NULL; an_auth_token_user gives it back.
static bool an_auth_token_make(an_auth_visit *v, int64_t user_id, an_str *name, int days, const unsigned char mark[AN_HASH], an_str **out, an_auth_error *e) {
  unsigned char token[AN_TOKEN], hash[AN_HASH];
  if (user_id < 1 || days < 0 || days > 36500) return an_auth_fail(e, AN_AUTH_BAD_INPUT, "This token needs an account, and 0 to 36500 days");
  if (!an_random(token, sizeof token) || !an_sha256(token, sizeof token, hash)) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  int64_t now = v->auth->set.clock();
  an_str *key = an_db_copy((char *)hash, AN_HASH), *saved = mark ? an_db_copy((const char *)mark, AN_HASH) : NULL;
  an_db_error problem = {0};
  bool ok = an_auth_db_insert(v->db, &an_auth_tables[1], 6, (int[]){1, 2, 3, 4, 6, 7},
                         (an_db_value[]){an_db_bytes(key), an_db_int(user_id), an_db_text(name), an_db_int(now), days ? an_db_int(now + days * AN_DAY) : an_db_null(), saved ? an_db_bytes(saved) : an_db_null()}, NULL, &problem);
  an_release(key);
  if (saved) an_release(saved);
  if (ok) {
    char text[3 + AN_TOKEN_TEXT + 1] = "an_";
    an_to_base64(token, sizeof token, true, text + 3);
    *out = an_from_c(text);
    an_wipe(text, sizeof text);
  } else an_auth_fail_db(e, &problem);
  an_wipe(token, sizeof token);
  if (ok && now >= v->auth->next_token_cleaning && !an_auth_in_transaction(v->db)) {
    an_auth_error later;
    v->auth->next_token_cleaning = now + 3600000;
    an_auth_do(v->db, NULL, NULL, &later, "delete from asaan_user_tokens where expires <= ?", AN_AUTH_VALUES(an_db_int(now)));
  }
  return ok;
}

// The hash of the token in the Authorization header. *found is false when there is none, or it is not one of ours.
static bool an_auth_token_hash(const an_auth_visit *v, unsigned char hash[AN_HASH], bool *found, an_auth_error *e) {
  unsigned char token[AN_TOKEN];
  an_view value, scheme;
  *found = false;
  if (!v->request || an_auth_count_header(v->request, "authorization") != 1 || !an_http_header(v->request, "authorization", &value)) return true;
  an_view_next(&value, ' ', &scheme);
  value = an_view_trim(value);
  if (!an_view_is(scheme, "bearer") || value.len != 3 + AN_TOKEN_TEXT || memcmp(value.data, "an_", 3) || !an_from_base64(value.data + 3, AN_TOKEN_TEXT, true, token, AN_TOKEN)) return true;
  bool ok = an_sha256(token, sizeof token, hash);
  an_wipe(token, sizeof token);
  return (*found = ok) || an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
}

// For an `api`: whose token is in the Authorization header? Gives 0 when there is none, or it is wrong, removed
// or expired. Cookies are not used here, so another site cannot make a browser do this. `mark` can be NULL.
static bool an_auth_token_user(an_auth_visit *v, int64_t *user_id, unsigned char mark[AN_HASH], an_auth_error *e) {
  unsigned char hash[AN_HASH];
  bool found;
  *user_id = 0;
  if (mark) memset(mark, 0, AN_HASH);
  if (!an_auth_token_hash(v, hash, &found, e)) return false;
  if (!found) return true;
  an_str *key = an_db_copy((char *)hash, AN_HASH);
  an_db_rows rows;
  bool ok = an_auth_do(v->db, &rows, NULL, e, "select id, user_id, seen, expires, mark from asaan_user_tokens where token_hash = ?", AN_AUTH_VALUES(an_db_bytes(key)));
  an_release(key);
  if (!ok) return false;
  int64_t id = 0, user = 0, seen = 0, expires = INT64_MAX, now = v->auth->set.clock();
  an_db_error problem = {0};
  if (rows.count)
    ok = an_db_read_int(&rows, 0, 0, &id, &problem) && an_db_read_int(&rows, 0, 1, &user, &problem) && (an_db_is_null(&rows, 0, 2) || an_db_read_int(&rows, 0, 2, &seen, &problem)) &&
         (an_db_is_null(&rows, 0, 3) || an_db_read_int(&rows, 0, 3, &expires, &problem));
  if (ok && rows.count && mark && !an_db_is_null(&rows, 0, 4)) {
    an_str *saved = NULL;
    ok = an_db_read_bytes(&rows, 0, 4, &saved, &problem);
    if (ok && saved->len == AN_HASH) memcpy(mark, saved->data, AN_HASH);
    if (saved) an_release(saved);
  }
  an_db_rows_free(&rows);
  if (!ok) return an_auth_fail_db(e, &problem);
  if (!id || now >= expires) return true;
  *user_id = user;
  if (now - seen >= 3600000 && !an_auth_in_transaction(v->db)) {
    an_auth_error later; // only shows when the token was used, so an error does not matter
    an_auth_do(v->db, NULL, NULL, &later, "update asaan_user_tokens set seen = ? where id = ?", AN_AUTH_VALUES(an_db_int(now), an_db_int(id)));
  }
  return true;
}

// Ends the token of this request.
static bool an_auth_token_end(const an_auth_visit *v, an_auth_error *e) {
  unsigned char hash[AN_HASH];
  bool found;
  if (!an_auth_token_hash(v, hash, &found, e)) return false;
  if (!found) return true;
  an_str *key = an_db_copy((char *)hash, AN_HASH);
  bool ok = an_auth_do(v->db, NULL, NULL, e, "delete from asaan_user_tokens where token_hash = ?", AN_AUTH_VALUES(an_db_bytes(key)));
  an_release(key);
  return ok;
}

// The tokens of a user: id, name, created, seen, expires. Free with an_db_rows_free.
static bool an_auth_token_list(an_db *db, int64_t user_id, an_db_rows *out, an_auth_error *e) {
  return an_auth_do(db, out, NULL, e, "select id, name, created, seen, expires from asaan_user_tokens where user_id = ? order by id", AN_AUTH_VALUES(an_db_int(user_id)));
}

// `user_id` makes sure that people can only remove their own.
static bool an_auth_token_remove(an_db *db, int64_t user_id, int64_t id, bool *found, an_auth_error *e) {
  int64_t changed = 0;
  bool ok = an_auth_do(db, NULL, &changed, e, "delete from asaan_user_tokens where user_id = ? and id = ?", AN_AUTH_VALUES(an_db_int(user_id), an_db_int(id)));
  *found = changed > 0;
  return ok;
}

static bool an_auth_token_remove_all(an_db *db, int64_t user_id, an_auth_error *e) {
  return an_auth_do(db, NULL, NULL, e, "delete from asaan_user_tokens where user_id = ?", AN_AUTH_VALUES(an_db_int(user_id)));
}

#pragma GCC diagnostic pop
#endif
