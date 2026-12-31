// Login tokens, for apps and other programs: auth.token, auth.endToken and `allow token`. A part of login.h.
//
// A token is sent in the header `Authorization: Bearer an_...`. Browsers never add that by themselves, so another
// website cannot misuse it. The cookie of a signed-in browser is never looked at here.
#ifndef AN_TOKEN_H
#define AN_TOKEN_H

// app.tokens(ownerOf): the tokens of another service, such as Supabase. The function of the program says whose it is, or NULL.
// It often asks over the internet, so the answer counts for a minute. The account itself is read again each time.
static an_head *(*an_login_token_owner)(an_str *);
static struct { unsigned char hash[AN_HASH]; int64_t id, until, asked; } an_login_owners[256];
#define AN_LOGIN_OTHER_TOKEN 8192

static void *an_login_other_token(const an_http_request *q, int line) {
  an_view value, scheme;
  unsigned char hash[AN_HASH];
  if (an_auth_count_header(q, "authorization") != 1 || !an_http_header(q, "authorization", &value)) return NULL;
  an_view_next(&value, ' ', &scheme);
  value = an_view_trim(value);
  if (!an_view_is(scheme, "bearer") || !value.len || value.len > AN_LOGIN_OTHER_TOKEN || !an_utf8_ok(value.data, value.len) || !an_sha256(value.data, (size_t)value.len, hash)) return NULL;
  typeof(*an_login_owners) *o = &an_login_owners[hash[0]];
  // An app often sends many requests at once. The first one asks, and the others wait for its answer, at most 10 seconds.
  for (int64_t start = an_net_ms(); an_same_secret(o->hash, hash, AN_HASH) && o->asked && an_net_ms() < start + 10000;) an_sleep(20);
  if (!an_same_secret(o->hash, hash, AN_HASH) || o->until <= an_net_ms()) {
    memcpy(o->hash, hash, AN_HASH);
    o->id = o->until = 0;
    int64_t mine = o->asked = an_net_ms() + 1; // never 0
    an_str *ticket = an_db_copy(value.data, value.len);
    an_head *user = an_login_token_owner(ticket);
    an_release(ticket);
    int64_t id = user && !an_failure ? an_login_id(user) : 0;
    if (user) an_drop(user);
    bool still = an_same_secret(o->hash, hash, AN_HASH) && o->asked == mine; // or another token took this place
    if (still) o->id = id, o->until = id ? an_net_ms() + 60000 : 0, o->asked = 0;
    return id ? an_login_load(id, line) : NULL;
  }
  void *user = an_login_load(o->id, line);
  if (!user) o->until = 0; // the account was removed
  return user;
}

// Whose token came with this request? NULL for nobody, or with an_failure.
static void *an_login_token_now(int line) {
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  unsigned char mark[AN_HASH], saved[AN_HASH];
  int64_t id;
  if (!v->request) return NULL;
  if (!an_auth_token_user(v, &id, saved, &e)) return an_login_fail(&e, line), NULL;
  if (!id) return an_login_token_owner ? an_login_other_token(v->request, line) : NULL;
  void *user = an_login_load(id, line);
  if (an_failure) return NULL;
  if (user && an_login_mark(user, "token", 0, mark) && an_same_secret(mark, saved, AN_HASH)) return user;
  if (user) an_drop(user);
  an_auth_error later; // the account was removed, or its password changed. The token does not work, also when it stays
  an_auth_token_end(v, &later);
  return NULL;
}

// `allow token`. Gives the user, or NULL when the visit must stop here: the answer is then ready.
static void *an_login_need_token(an_web_call *c, int line) {
  void *user = an_login_token_now(line);
  if (user || an_failure) return user;
  if (c->response) an_http_set_header(c->response, an_view_of("WWW-Authenticate"), an_view_of("Bearer"));
  an_web_refuse(c, 401, "This needs a token that still works, in the header: Authorization: Bearer ...");
  return NULL;
}

// The account with this email, as it was typed or else in small letters. One command, so that an account that does
// not exist takes the same time as one that does.
static void *an_login_of_email(const an_str *email, int line) {
  const an_db_table *t = an_login_users.table;
  const char *name = t->fields[an_login_users.email].name;
  an_view given = an_view_trim(an_str_view(email));
  an_str *typed = an_db_copy(given.data, given.len), *small = an_db_copy(given.data, given.len);
  for (int64_t i = 0; i < small->len; i++) small->data[i] = an_lower(small->data[i]);
  an_str *pieces[4];
  static const char *const parts[] = {" = ", " or ", " then 0 else 1 end limit 1"};
  for (int i = 0; i < 4; i++) {
    an_db_buf b = {0};
    if (!i) {
      an_db_puts(&b, "select ");
      for (int k = 0; k < t->count; k++) {
        if (k) an_db_puts(&b, ", ");
        an_db_put_name(&b, an_data_kind, t->fields[k].name);
      }
      an_db_puts(&b, " from ");
      an_db_put_name(&b, an_data_kind, t->name);
      an_db_puts(&b, " where ");
    } else an_db_puts(&b, i == 1 ? parts[1] : i == 2 ? " order by case when " : parts[2]);
    if (i < 3) an_db_put_name(&b, an_data_kind, name), an_db_puts(&b, parts[0]);
    pieces[i] = an_db_finish(&b);
  }
  an_db_value values[] = {an_db_text(typed), an_db_text(small), an_db_text(typed)};
  void *user = an_data_one(&an_db_main, an_login_users.type, NULL, &(an_query){3, pieces, values, 0}, NULL, NULL, line);
  for (int i = 0; i < 4; i++) an_release(pieces[i]);
  an_release(typed);
  an_release(small);
  return user;
}

static an_str *an_login_token(an_str *email, an_str *password, int64_t days) {
  int line = an_login_line;
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  if (days < 1 || days > 366) return an_fail(an_from_c("A token can work for 1 to 366 days"), false, line), NULL;
  if (email->len > 320 || memchr(email->data, 0, (size_t)email->len)) return an_fail(an_from_c("Wrong email or password"), true, line), NULL;
  void *user = an_login_of_email(email, line);
  if (an_failure) return NULL;
  const an_str *stored = user ? *(an_str *const *)an_login_field(user, an_login_users.password) : NULL;
  bool right = false, ok = an_auth_check(v, email, password, stored, &right, &e); // does the same work without an account
  an_str *out = NULL;
  unsigned char mark[AN_HASH];
  if (!ok) an_login_fail(&e, line);
  else if (!right || !user) an_fail(an_from_c("Wrong email or password"), true, line);
  else {
    an_str *name = an_new_text(0);
    ok = an_login_mark(user, "token", 0, mark) || an_auth_fail(&e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
    ok = ok && an_auth_token_make(v, an_login_id(user), name, (int)days, mark, &out, &e);
    an_release(name);
    if (!ok) an_login_fail(&e, line);
  }
  if (user) an_drop(user);
  return out;
}

static void an_login_end_token(void) {
  an_auth_error e = {0};
  int line = an_login_line;
  unsigned char hash[AN_HASH];
  bool own = true;
  if (an_login_token_owner && an_auth_token_hash(an_login_visit(), hash, &own, &e) && !own) return an_fail(an_from_c("This token comes from another service, so it can only be ended there"), false, line);
  if (!an_auth_token_end(an_login_visit(), &e)) an_login_fail(&e, line);
}

#endif
