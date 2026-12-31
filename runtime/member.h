// People in several companies, invitations, and the company of an address. A part of login.h. The compiler fills `an_members`.
//
// User.companyId says which company the user has chosen. Each time an account is read, that is checked again with the table of
// members. Who is not (or no longer) a member gets 0 there, and 0 has no rows. So nothing else has to know about members.

typedef struct {
  const an_db_table *table, *companies;             // table: of the members, or NULL
  const an_type *type, *company, *company_list;
  int user, in, role;                               // fields of a member. role: -1 without one
  int users_company, users_email, address;          // fields of User and Company, or -1
  const char *base;                                 // app.companyAddress, or NULL
} an_members_of;
static an_members_of an_members;

#define AN_INVITE_MS (7 * 86400000LL)
#define AN_INVITE_TEXT AN_BASE64_SIZE(AN_TOKEN)

static bool an_member_failed(an_db_error *e, int line) { return an_data_fail(&an_db_main, e, line), false; }
static const char *an_member_field(int i) { return an_members.table->fields[i].name; }
static const char *an_company_field(int i) { return an_members.companies->fields[i].name; }
static int an_company_id_field(void) {
  int i = 0;
  while (!an_members.companies->fields[i].automatic) i++;
  return i;
}

// ---------- The company of an address ----------

// The part of the address that says the company: `ali` of ali.myapp.com, or shop.com. Empty at the address of the website itself.
static int64_t an_company_name_of(an_view host, char out[256]) {
  int64_t n = host.len;
  if (n && host.data[0] == '[') return 0;
  for (int64_t i = 0; i < n; i++) if (host.data[i] == ':') n = i;
  while (n && host.data[n - 1] == '.') n--;
  if (!n || n > 253) return 0;
  bool number = true;
  for (int64_t i = 0; i < n; i++) {
    char c = host.data[i];
    out[i] = c >= 'A' && c <= 'Z' ? (char)(c + 32) : c;
    number &= (c >= '0' && c <= '9') || c == '.';
  }
  out[n] = 0;
  if (number) return 0;
  const char *const ends[] = {an_members.base, "localhost"}; // ali.localhost works on the own computer
  for (int i = 0; i < 2; i++) {
    int64_t m = (int64_t)strlen(ends[i]);
    if (n == m && !memcmp(out, ends[i], (size_t)m)) return 0;
    if (n <= m + 1 || out[n - m - 1] != '.' || memcmp(out + n - m, ends[i], (size_t)m)) continue;
    n -= m + 1, out[n] = 0;
    return !strcmp(out, "www") ? 0 : n;
  }
  return n;
}

// 0: the address says nothing. -1: it is below the own address, but no company has it.
static int64_t an_company_at(int line) {
  an_web_call *c = an_web_now;
  an_view host;
  char name[256];
  if (!an_members.base || !c || !c->request) return 0;
  if (c->company_known) return c->company;
  if (!an_http_header(c->request, "host", &host)) return 0;
  int64_t n = an_company_name_of(host, name), found = 0;
  if (n) {
    an_db_rows rows = {0};
    an_db_error e = {0};
    an_str *text = an_db_copy(name, n);
    an_db_value v = an_sql_text(text);
    bool ok = an_data_do_in(&an_db_main, &rows, NULL, &e, "select %n from %n where %n = {}", an_company_field(an_company_id_field()), an_members.companies->name, an_company_field(an_members.address), &v);
    an_release(text);
    if (!ok) return an_member_failed(&e, line), 0;
    bool below = (int64_t)strlen(name) == n && !memchr(name, '.', (size_t)n); // ali, and not shop.com
    found = rows.count ? rows.cells[0].i : below ? -1 : 0;
    an_db_rows_free(&rows);
  }
  c->company = found, c->company_known = true;
  return found;
}

// ---------- Members ----------

// The role of this user in this company, or NULL. A class without a role gives "".
static an_str *an_member_role(int64_t user, int64_t company, int line) {
  an_db_rows rows = {0};
  an_db_error e = {0};
  an_db_value u = an_db_int(user), c = an_db_int(company);
  if (company < 1) return NULL;
  if (!an_data_do_in(&an_db_main, &rows, NULL, &e, "select %n from %n where %n = {} and %n = {}", an_member_field(an_members.role < 0 ? an_members.user : an_members.role), an_members.table->name, an_member_field(an_members.user), &u, an_member_field(an_members.in), &c))
    return an_member_failed(&e, line), NULL;
  an_str *role = !rows.count ? NULL : an_members.role < 0 || !an_db_has_text(&rows.cells[0]) ? an_from_c("") : an_db_copy(rows.cells[0].s->data, rows.cells[0].s->len); // the rows give their own texts back
  an_db_rows_free(&rows);
  return role;
}

// Writes into the account the company where the user may work now, or 0. False after an error.
static bool an_member_fit(void *user, int line) {
  if (!an_members.companies) return true;
  int64_t *in = (int64_t *)(void *)((char *)user + an_login_users.type->fields[an_members.users_company].offset), at = an_company_at(line);
  if (an_failure) return false;
  if (!an_members.table) return at && at != *in ? *in = 0, true : true; // a login of one company says nothing at the address of another
  int64_t want = at ? at : *in;
  an_str *role = an_member_role(an_login_id(user), want, line);
  if (an_failure) return false;
  *in = role ? want : 0;
  if (role) an_release(role);
  return true;
}

// allow member, allow member("admin")
static bool an_member_may(const void *user, const char *role, int line) {
  if (!an_members.table) return false;
  an_str *has = an_member_role(an_login_id(user), *(const int64_t *)an_login_field(user, an_members.users_company), line);
  bool may = has && (!*role || ((size_t)has->len == strlen(role) && !memcmp(has->data, role, (size_t)has->len)));
  if (has) an_release(has);
  return may;
}

// The same for the visitor, for the lists of what they can use
static bool an_member_visits(const char *role) {
  void *user = an_login_now(0);
  bool may = user && an_member_may(user, role, 0);
  if (user) an_drop(user);
  if (an_failure) an_release(an_take_failure()), may = false;
  return may;
}

static void an_member_columns(an_db_buf *b, const an_db_table *t) {
  an_db_puts(b, "select ");
  for (int i = 0; i < t->count; i++) {
    if (i) an_db_puts(b, ", ");
    an_db_put_name(b, an_data_kind, t->fields[i].name);
  }
  an_db_puts(b, " from ");
  an_db_put_name(b, an_data_kind, t->name);
  an_db_puts(b, " where ");
}

// The visitor of auth.member and the others. NULL when nobody is signed in: then the call fails, if it needs one.
static void *an_member_visitor(bool needed, int line) {
  void *user = an_login_now(line);
  if (!user && !an_failure && needed) an_fail(an_from_c("Please sign in first"), true, line);
  return user;
}

static an_list *an_login_companies(void) {
  int line = an_login_line;
  void *user = an_member_visitor(false, line);
  if (an_failure) return NULL;
  an_db_buf b = {0}, end = {0};
  const char *id = an_company_field(an_company_id_field());
  an_member_columns(&b, an_members.companies);
  an_db_put_name(&b, an_data_kind, id), an_db_puts(&b, " in (select "), an_db_put_name(&b, an_data_kind, an_member_field(an_members.in)), an_db_puts(&b, " from ");
  an_db_put_name(&b, an_data_kind, an_members.table->name), an_db_puts(&b, " where "), an_db_put_name(&b, an_data_kind, an_member_field(an_members.user)), an_db_puts(&b, " = ");
  an_db_puts(&end, ") order by "), an_db_put_name(&end, an_data_kind, id);
  an_str *pieces[] = {an_db_finish(&b), an_db_finish(&end)};
  an_db_value who = an_db_int(user ? an_login_id(user) : 0);
  an_list *all = an_data_all(&an_db_main, an_members.company_list, NULL, &(an_query){1, pieces, &who, 0}, NULL, NULL, line);
  an_release(pieces[0]), an_release(pieces[1]);
  if (user) an_drop(user);
  return all;
}

static an_head *an_login_member(void) {
  int line = an_login_line;
  void *user = an_member_visitor(false, line);
  if (!user) return NULL;
  an_db_buf b = {0}, mid = {0};
  an_member_columns(&b, an_members.table);
  an_db_put_name(&b, an_data_kind, an_member_field(an_members.user)), an_db_puts(&b, " = ");
  an_db_puts(&mid, " and "), an_db_put_name(&mid, an_data_kind, an_member_field(an_members.in)), an_db_puts(&mid, " = ");
  an_str *pieces[] = {an_db_finish(&b), an_db_finish(&mid), an_from_c("")};
  an_db_value values[] = {an_db_int(an_login_id(user)), an_db_int(*(const int64_t *)an_login_field(user, an_members.users_company))};
  void *member = an_data_one(&an_db_main, an_members.type, NULL, &(an_query){2, pieces, values, 0}, NULL, NULL, line);
  for (int i = 0; i < 3; i++) an_release(pieces[i]);
  an_drop(user);
  return member;
}

static bool an_member_choose(int64_t user, int64_t company, int line) {
  an_db_error e = {0};
  an_db_value c = an_db_int(company), u = an_db_int(user);
  const an_db_table *t = an_login_users.table;
  return an_data_do_in(&an_db_main, NULL, NULL, &e, "update %n set %n = {} where %n = {}", t->name, t->fields[an_members.users_company].name, &c, t->fields[an_login_users.id].name, &u) || an_member_failed(&e, line);
}

static void an_login_switch(int64_t company) {
  int line = an_login_line;
  void *user = an_member_visitor(true, line);
  if (!user) return;
  int64_t id = an_login_id(user);
  an_drop(user);
  an_str *role = an_member_role(id, company, line);
  if (role) an_release(role), an_member_choose(id, company, line);
  else if (!an_failure) an_fail(an_from_c("You are not a member of this company"), true, line);
}

static an_head *an_login_company_of_address(void) {
  int line = an_login_line;
  int64_t id = an_company_at(line);
  if (an_failure || id < 1) return NULL;
  an_db_buf b = {0};
  an_member_columns(&b, an_members.companies);
  an_db_put_name(&b, an_data_kind, an_company_field(an_company_id_field())), an_db_puts(&b, " = ");
  an_str *pieces[] = {an_db_finish(&b), an_from_c("")};
  an_db_value value = an_db_int(id);
  void *company = an_data_one(&an_db_main, an_members.company, NULL, &(an_query){1, pieces, &value, 0}, NULL, NULL, line);
  an_release(pieces[0]), an_release(pieces[1]);
  return company;
}

// ---------- Invitations ----------
// Only the hash of a code is saved. It works once, for one email address, and for 7 days.

static an_str *an_login_invite(an_str *email, an_str *role) {
  int line = an_login_line;
  an_auth_error e = {0};
  unsigned char code[AN_TOKEN], hash[AN_HASH];
  char text[AN_INVITE_TEXT + 1];
  void *user = an_member_visitor(true, line);
  if (!user) return NULL;
  int64_t company = *(const int64_t *)an_login_field(user, an_members.users_company), now = an_auth_clock();
  an_drop(user);
  if (company < 1) return an_fail(an_from_c("You are in no company now, so you cannot invite somebody"), true, line), NULL;
  if (email->len < 3 || email->len > 255 || !memchr(email->data, '@', (size_t)email->len)) return an_fail(an_from_c("This is not an email address"), true, line), NULL;
  if (role->len > 100) return an_fail(an_from_c("The name of a role can have at most 100 letters"), false, line), NULL;
  if (!an_random(code, sizeof code) || !an_sha256(code, sizeof code, hash)) return an_fail(an_from_c(AN_AUTH_NO_CRYPTO), false, line), NULL;
  an_str *key = an_db_copy((const char *)hash, AN_HASH);
  an_db_error problem = {0};
  bool ok = an_auth_do(an_data, NULL, NULL, &e, "delete from asaan_invites where until_ms < ? or (company_id = ? and email = ?)", AN_AUTH_VALUES(an_db_int(now), an_db_int(company), an_sql_text(email)));
  if (ok && !an_auth_db_insert(an_data, &an_auth_tables[AN_AUTH_INVITES], 5, (int[]){1, 2, 3, 4, 5}, (an_db_value[]){an_db_bytes(key), an_db_int(company), an_sql_text(email), an_sql_text(role), an_db_int(now + AN_INVITE_MS)}, NULL, &problem)) ok = an_auth_fail_db(&e, &problem);
  an_release(key);
  if (!ok) return an_login_fail(&e, line), NULL;
  an_to_base64(code, sizeof code, true, text);
  an_wipe(code, sizeof code);
  return an_from_c(text);
}

static bool an_member_same_email(const an_str *a, const an_str *b) {
  return a->len == b->len && !_strnicmp(a->data, b->data, (size_t)a->len);
}

static void an_login_join(an_str *text) {
  int line = an_login_line;
  static const char wrong[] = "This invitation is not valid any more. Ask for a new one";
  an_auth_error e = {0};
  an_db_error problem = {0};
  an_db_rows rows = {0};
  unsigned char code[AN_TOKEN], hash[AN_HASH];
  void *user = an_member_visitor(true, line);
  if (!user) return;
  int64_t id = an_login_id(user), taken = 0;
  an_str *email = an_keep(*(an_str *const *)an_login_field(user, an_members.users_email));
  an_drop(user);
  if (text->len != (int64_t)AN_INVITE_TEXT || !an_from_base64(text->data, (size_t)text->len, true, code, sizeof code) || !an_sha256(code, sizeof code, hash)) {
    an_release(email);
    an_fail(an_from_c(wrong), true, line);
    return;
  }
  an_str *key = an_db_copy((const char *)hash, AN_HASH);
  if (!an_auth_do(an_data, &rows, NULL, &e, "select company_id, email, role from asaan_invites where code_key = ? and until_ms >= ?", AN_AUTH_VALUES(an_db_bytes(key), an_db_int(an_auth_clock())))) an_login_fail(&e, line);
  else if (!rows.count) an_fail(an_from_c(wrong), true, line);
  else if (!an_member_same_email(rows.cells[1].s, email)) an_fail(an_from_c("This invitation is for another email address"), true, line);
  else {
    int64_t company = rows.cells[0].i;
    an_str *already = an_member_role(id, company, line);
    int fields[] = {an_members.user, an_members.in, an_members.role};
    an_db_value values[] = {an_db_int(id), an_db_int(company), rows.cells[2]};
    if (!an_failure && !already) an_data_limit(&an_db_main, an_members.table, company, 1, line); // first, so that the invitation can be used later
    if (!an_failure && !an_auth_do(an_data, NULL, &taken, &e, "delete from asaan_invites where code_key = ?", AN_AUTH_VALUES(an_db_bytes(key)))) an_login_fail(&e, line);
    if (!an_failure && !taken) an_fail(an_from_c(wrong), true, line); // two visits at the same moment
    if (!an_failure && !already) {
      an_head *member = an_data_insert(&an_db_main, an_members.type, an_members.table, an_members.role < 0 ? 2 : 3, fields, values, line);
      if (member) an_drop(member);
    }
    if (already) an_release(already);
    if (!an_failure) an_member_choose(id, company, line);
  }
  an_db_error_free(&problem);
  an_db_rows_free(&rows);
  an_release(key);
  an_release(email);
}
