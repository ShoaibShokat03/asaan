// PostgreSQL 10 or newer. Asaan speaks to the server itself, so no library is needed. Only included by db.h.
// The network and TLS are in db_wire.h. The words of the server are in the manual of PostgreSQL ("Frontend/Backend Protocol").
//
// Values are always sent apart from the command, so text can never act as SQL.
// Signing in: scram-sha-256 (normal since PostgreSQL 14), md5, and a plain password over a safe connection.

typedef struct {
  an_wire wire;
  an_wire_bytes out, in;
  int64_t start; // of the message that is being made in `out`
  int version;
} an_pg;

#define AN_PG_VALUES 65535 // most values in one command

static bool an_pg_lost(an_db *db, an_db_error *e) {
  db->lost = true;
  return an_db_fail_known(e, AN_DB_LOST);
}

// ---------- Messages ----------

static void an_pg_begin(an_pg *p, char kind) {
  if (kind) an_wire_add(&p->out, &kind, 1);
  p->start = p->out.len;
  an_wire_high(&p->out, 0, 4);
}
static void an_pg_end(an_pg *p) { // now the length is known
  uint64_t len = (uint64_t)(p->out.len - p->start);
  for (int i = 0; i < 4; i++) p->out.data[p->start + i] = (char)(len >> (24 - i * 8));
}
static bool an_pg_send(an_pg *p) {
  bool ok = an_wire_send(&p->wire, p->out.data, p->out.len);
  an_wipe(p->out.data, (size_t)p->out.len); // it can have a password in it
  p->out.len = 0;
  if (p->out.room > 1 << 20) an_wire_drop(&p->out);
  return ok;
}

// The next message that is an answer. News that the server sends by itself is left out.
static bool an_pg_read(an_pg *p, char *kind, an_wire_view *v) {
  if (p->in.room > 1 << 20) an_wire_drop(&p->in);
  do {
    unsigned char head[5];
    if (!an_wire_read(&p->wire, head, 5)) return false;
    int64_t len = ((int64_t)head[1] << 24 | head[2] << 16 | head[3] << 8 | head[4]) - 4;
    if (len < 0 || len > AN_WIRE_MOST) return false;
    p->in.len = 0;
    if (!an_wire_read(&p->wire, an_wire_space(&p->in, len), len)) return false;
    *kind = (char)head[0];
    *v = (an_wire_view){(unsigned char *)p->in.data, (unsigned char *)p->in.data + len, false};
    if (*kind == 'S') { // a setting of the server
      an_wire_view one = *v;
      if (!strcmp(an_wire_get_text0(&one), "server_version")) p->version = atoi(an_wire_get_text0(&one));
    }
  } while (*kind == 'N' || *kind == 'S' || *kind == 'A');
  return true;
}

// Every PostgreSQL error has a code of 5 letters. It never changes with the language of the server.
static void an_pg_read_error(an_wire_view *v, const char **code, const char **message) {
  *code = "", *message = "no answer";
  for (char field; (field = (char)an_wire_get_low(v, 1)) && !v->bad; ) {
    const char *text = an_wire_get_text0(v);
    if (field == 'C') *code = text;
    if (field == 'M') *message = text;
  }
}

static bool an_pg_error(an_db *db, an_wire_view *v, an_db_error *e) {
  const char *code, *message;
  an_pg_read_error(v, &code, &message);
  if (!strncmp(code, "08", 2) || !strncmp(code, "57P", 3)) return an_pg_lost(db, e);
  static const struct { const char *code; an_db_problem kind; } known[] = {
    {"23505", AN_DB_UNIQUE}, {"23503", AN_DB_REFERENCE}, {"23001", AN_DB_REFERENCE}, {"23502", AN_DB_REQUIRED}, {"23514", AN_DB_REFUSED},
    {"22001", AN_DB_REFUSED}, {"40001", AN_DB_BUSY}, {"40P01", AN_DB_BUSY}, {"55P03", AN_DB_BUSY}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++)
    if (!strcmp(code, known[i].code)) return an_db_fail_known(e, known[i].kind);
  if (!strcmp(code, "3D000")) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: this database does not exist. Make it first, for example in pgAdmin"); // comes after signing in
  // Class 22 messages repeat the value, which can be private.
  if (!strncmp(code, "22", 2)) return an_db_fail(e, AN_DB_FAILED, "PostgreSQL could not use one of the values (error %s)", code);
  return an_db_fail(e, AN_DB_FAILED, "PostgreSQL: %s (error %s)", message, *code ? code : "unknown");
}

// ---------- Answers ----------

// Bytes arrive as text such as \x00ff.
static an_str *an_pg_bytes(const char *p, int64_t len) {
  if (len < 2 || len % 2 || p[0] != '\\' || p[1] != 'x') return NULL;
  for (int64_t i = 2; i < len; i++) if (an_db_hex(p[i]) < 0) return NULL;
  an_str *s = an_db_own(NULL, len / 2 - 1);
  for (int64_t i = 0; i < s->len; i++) s->data[i] = (char)(an_db_hex(p[2 + i * 2]) * 16 + an_db_hex(p[3 + i * 2]));
  return s;
}

static bool an_pg_cell(an_db_rows *rows, unsigned type, const char *p, int64_t len, an_db_error *e) { // NULL: no value
  if (!an_db_fits(rows, p ? len : 0, e)) return false;
  an_db_value v = an_db_null();
  if (!p) { an_db_add(rows, v); return true; }
  char number[64] = "";
  if (len < (int64_t)sizeof number) memcpy(number, p, (size_t)len);
  switch (type) { // these are fixed in PostgreSQL
    case 16: v = an_db_bool(*number == 't'); break;
    case 20: case 21: case 23: case 26: v = an_db_int(strtoll(number, NULL, 10)); break;
    case 700: case 701: v = an_db_float(strtod(number, NULL)); break;
    case 1700: {
      an_dec d;
      // A calculated number can have more digits than we keep. NaN and huge numbers stay text.
      if (an_db_parse_dec(p, len, true, &d)) v = an_db_decimal(d);
      break;
    }
    case 17: {
      an_str *s = an_pg_bytes(p, len);
      if (!s) return an_db_fail(e, AN_DB_FAILED, "PostgreSQL sent bytes in a form that is not known");
      v = an_db_bytes(s);
    }
  }
  if (v.type == AN_DB_NULL) v = an_db_text(an_db_own(p, len));
  an_db_add(rows, v);
  return true;
}

// Everything that the server answers to one command, up to the message that it is ready again. After a mistake the
// rest is still read, so that the connection can be used again. `tag` gets what was done, such as UPDATE 3.
static bool an_pg_answer(an_db *db, an_db_rows *rows, char tag[80], an_db_error *e) {
  an_pg *p = db->handle;
  bool ok = true;
  unsigned *types = NULL;
  int columns = 0;
  tag[0] = 0;
  for (;;) {
    char kind;
    an_wire_view v;
    if (!an_pg_read(p, &kind, &v)) { if (ok || !db->lost) an_pg_lost(db, e); ok = false; break; }
    if (kind == 'Z') break;
    if (kind == 'E') {
      if (ok) ok = an_pg_error(db, &v, e);
      if (db->lost) break;
    } else if (kind == 'G' || kind == 'H' || kind == 'W') { // it now waits for file data, so it cannot be used any more
      db->lost = true;
      ok = an_db_fail(e, AN_DB_BAD_USE, "`copy` is not supported");
      break;
    } else if (kind == 'I') {
      if (ok) ok = an_db_fail(e, AN_DB_BAD_USE, "This command is empty");
    } else if (kind == 'C') snprintf(tag, 80, "%s", an_wire_get_text0(&v));
    else if (kind == 'T' && rows && !types) {
      columns = (int)an_wire_get_high(&v, 2);
      types = an_db_zeroed(columns, sizeof *types);
      an_db_set_columns(rows, columns);
      for (int i = 0; i < columns; i++) {
        an_db_set_name(rows, i, an_wire_get_text0(&v));
        an_wire_get_high(&v, 6);
        types[i] = (unsigned)an_wire_get_high(&v, 4);
        an_wire_get_high(&v, 8);
      }
    } else if (kind == 'D' && rows && ok) {
      if ((int)an_wire_get_high(&v, 2) != columns) v.bad = true;
      ok = !v.bad && an_db_new_row(rows, e);
      for (int i = 0; ok && i < columns; i++) {
        int64_t len = (int32_t)an_wire_get_high(&v, 4);
        const char *data = len < 0 ? NULL : (const char *)an_wire_take(&v, len);
        ok = !v.bad && an_pg_cell(rows, types[i], data, len, e);
      }
    }
    if (v.bad) { ok = an_pg_lost(db, e); break; }
  }
  free(types);
  return ok;
}

// ---------- Commands ----------

static bool an_pg_exec(an_db *db, const char *sql, an_db_error *e) {
  an_pg *p = db->handle;
  char tag[80];
  an_pg_begin(p, 'Q');
  an_wire_text0(&p->out, sql);
  an_pg_end(p);
  if (!an_pg_send(p)) return an_pg_lost(db, e);
  if (!an_pg_answer(db, NULL, tag, e)) return false;
  // PostgreSQL answers `commit` with a friendly ROLLBACK when the transaction had failed.
  if (!strcmp(sql, "commit") && strcmp(tag, "COMMIT")) return an_db_fail(e, AN_DB_FAILED, "PostgreSQL did not save the transaction");
  return true;
}

// Text can also go into a column of another type, such as a date or a uuid of an old table. PostgreSQL finds that type by itself
// when we do not name one. This is only safe where a column stands beside the value: `x = $1`, and the values of an `insert`.
// In other places, such as concat($1), it could not find any type.
static bool an_pg_is_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c & 0x80) || c == '_' || c == '$'; }
static void an_pg_beside_column(const char *p, int count, bool *beside) {
  bool in_values = false;
  int depth = 0;
  char before = 0; // the last sign, without spaces
  while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
  bool is_insert = !_strnicmp(p, "insert", 6);
  for (; *p; p++) {
    if (*p == '\'' || *p == '"') { // text and names
      char quote = *p++;
      while (*p && *p != quote) p++;
      if (!*p) return;
      before = quote;
    } else if (*p == '$' && p[1] >= '1' && p[1] <= '9') {
      char *end;
      long n = strtol(p + 1, &end, 10);
      const char *next = end;
      while (*next == ' ' || *next == '\n' || *next == '\r' || *next == '\t') next++;
      bool is_whole = !*next || *next == ',' || *next == ')' || an_pg_is_word(*next); // not a part of a calculation
      if (n <= count && is_whole) beside[n - 1] = before == '=' || before == '<' || before == '>' || (in_values && depth == 1 && (before == '(' || before == ','));
      p = end - 1;
      before = '$';
    } else if (an_pg_is_word(*p)) {
      const char *from = p;
      while (an_pg_is_word(p[1])) p++;
      if (is_insert && !depth) in_values = p - from == 5 && !_strnicmp(from, "values", 6);
      before = 'a';
    } else if (*p != ' ' && *p != '\n' && *p != '\r' && *p != '\t') {
      depth += (*p == '(') - (*p == ')');
      before = *p;
    }
  }
}

static bool an_pg_query(an_db *db, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  (void)new_id; // an_db_insert uses `returning`
  static const unsigned types[] = {[AN_DB_NULL] = 0 /* the server works it out */, [AN_DB_BOOL] = 16, [AN_DB_INT] = 20, [AN_DB_FLOAT] = 701, [AN_DB_DECIMAL] = 1700, [AN_DB_TEXT] = 25, [AN_DB_BYTES] = 17};
  an_pg *p = db->handle;
  an_wire_bytes *b = &p->out;
  if (count > AN_PG_VALUES) return an_db_fail(e, AN_DB_BAD_USE, "One command can have at most %d values", AN_PG_VALUES);

  bool *beside = an_db_zeroed((size_t)count + 1, sizeof *beside);
  an_pg_beside_column(sql->data, count, beside);
  an_pg_begin(p, 'P'); // the command, without a name
  an_wire_low(b, 0, 1);
  an_wire_text0(b, sql->data);
  an_wire_high(b, (uint64_t)count, 2);
  for (int i = 0; i < count; i++) an_wire_high(b, values[i].type == AN_DB_TEXT && beside[i] ? 0 : types[values[i].type], 4);
  an_pg_end(p);

  an_pg_begin(p, 'B'); // the values. Text and bytes go as they are, with a length; the others as text
  an_wire_low(b, 0, 2);
  an_wire_high(b, (uint64_t)count, 2);
  for (int i = 0; i < count; i++) an_wire_high(b, an_db_has_text(&values[i]) && !(values[i].type == AN_DB_TEXT && beside[i]), 2); // 1: bytes as they are. 0: text, for a type that we do not know
  free(beside);
  an_wire_high(b, (uint64_t)count, 2);
  for (int i = 0; i < count; i++) {
    const an_db_value *v = &values[i];
    char number[48];
    int n = 0;
    switch (v->type) {
      case AN_DB_NULL: an_wire_high(b, 0xFFFFFFFF, 4); continue;
      case AN_DB_TEXT: case AN_DB_BYTES: an_wire_high(b, (uint64_t)v->s->len, 4); an_wire_add(b, v->s->data, v->s->len); continue;
      case AN_DB_BOOL: n = snprintf(number, sizeof number, "%s", v->b ? "t" : "f"); break;
      case AN_DB_INT: n = snprintf(number, sizeof number, "%lld", (long long)v->i); break;
      case AN_DB_FLOAT: n = snprintf(number, sizeof number, "%.17g", v->f); break;
      case AN_DB_DECIMAL: { an_str *t = an_db_dec_text(v->d); n = (int)t->len; memcpy(number, t->data, (size_t)n); an_db_disown(t); }
    }
    an_wire_high(b, (uint64_t)n, 4);
    an_wire_add(b, number, n);
  }
  an_wire_high(b, 0, 2); // the answers come as text
  an_pg_end(p);

  an_pg_begin(p, 'D'), an_wire_add(b, "P", 2), an_pg_end(p); // which columns?
  an_pg_begin(p, 'E'), an_wire_low(b, 0, 5), an_pg_end(p);   // do it, and give all rows
  an_pg_begin(p, 'S'), an_pg_end(p);                          // the end of this question
  if (!an_pg_send(p)) return an_pg_lost(db, e);

  char tag[80];
  an_live_statements++;
  bool ok = an_pg_answer(db, rows, tag, e);
  an_live_statements--;
  const char *last = strrchr(tag, ' ');
  if (ok && changed && strncmp(tag, "SELECT", 6)) *changed = last ? strtoll(last, NULL, 10) : 0; // SELECT counts rows, but changes nothing
  return ok;
}

// ---------- Signing in ----------

static void an_pg_base64(const void *data, size_t len, char *out) { // with `=` at the end
  an_to_base64(data, len, false, out);
  size_t n = strlen(out);
  while (n % 4) out[n++] = '=';
  out[n] = 0;
}

// One part of a SCRAM message, such as r=...; the parts have commas between them.
static bool an_pg_part(const char *text, char name, char *out, size_t room) {
  for (const char *p = text; p; p = strchr(p, ','), p = p ? p + 1 : NULL)
    if (p[0] == name && p[1] == '=') {
      size_t n = strcspn(p + 2, ",");
      if (n >= room) return false;
      memcpy(out, p + 2, n);
      out[n] = 0;
      return true;
    }
  return false;
}

static bool an_pg_auth(an_pg *p, uint32_t *what, an_wire_view *v, an_db_error *e) { // the next step that the server wants
  char kind;
  if (!an_pg_read(p, &kind, v)) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: the connection broke while signing in");
  if (kind == 'E') {
    const char *code, *message;
    an_pg_read_error(v, &code, &message);
    if (!strcmp(code, "28P01")) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: the user name or the password is wrong");
    if (!strcmp(code, "3D000")) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: this database does not exist. Make it first, for example in pgAdmin");
    return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: %s (error %s)", message, *code ? code : "unknown");
  }
  *what = (uint32_t)an_wire_get_high(v, 4);
  if (kind != 'R' || v->bad) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: its answer is not correct");
  return true;
}

// SCRAM-SHA-256: both sides show that they know the password, and nobody sends it.
static bool an_pg_scram(an_pg *p, const char *password, an_db_error *e) {
  static const char wrong[] = "Could not connect to PostgreSQL: its answer while signing in is not correct";
  unsigned char random[18], salt[256], salted[32], key[32], stored[32], sign[32];
  char nonce[40], first[1024], last[1024], all[2600], theirs[400], text[400], proof[64];
  an_wire_view v;
  uint32_t what;
  if (!an_random(random, sizeof random)) return an_db_fail(e, AN_DB_FAILED, "The system gave no random bytes");
  an_pg_base64(random, sizeof random, nonce);

  an_pg_begin(p, 'p');
  an_wire_text0(&p->out, "SCRAM-SHA-256");
  int n = snprintf(first, sizeof first, "n,,n=,r=%s", nonce);
  an_wire_high(&p->out, (uint64_t)n, 4);
  an_wire_add(&p->out, first, n);
  an_pg_end(p);
  if (!an_pg_send(p)) return an_db_fail(e, AN_DB_LOST, wrong);

  if (!an_pg_auth(p, &what, &v, e)) return false;
  n = snprintf(first, sizeof first, "%.*s", (int)(v.end - v.at < 2000 ? v.end - v.at : 2000), (const char *)v.at);
  if (what != 11 || n >= (int)sizeof first || !an_pg_part(first, 'r', theirs, sizeof theirs) || strncmp(theirs, nonce, strlen(nonce)) ||
      !an_pg_part(first, 's', text, sizeof text)) return an_db_fail(e, AN_DB_LOST, wrong);
  size_t salt_len = strcspn(text, "=");
  size_t salt_size = salt_len * 3 / 4;
  if (!salt_len || salt_size > sizeof salt || !an_from_base64(text, salt_len, false, salt, salt_size) || !an_pg_part(first, 'i', text, sizeof text)) return an_db_fail(e, AN_DB_LOST, wrong);
  long rounds = strtol(text, NULL, 10);
  if (rounds < 1 || rounds > 10000000) return an_db_fail(e, AN_DB_LOST, wrong); // a false server could keep us busy

  snprintf(last, sizeof last, "c=biws,r=%s", theirs);
  n = snprintf(all, sizeof all, "n=,r=%s,%s,%s", nonce, first, last);
  bool ok = an_pbkdf2(password, strlen(password), salt, salt_size, (uint64_t)rounds, salted, 32) && an_hmac(salted, 32, "Client Key", 10, key) &&
            an_sha256(key, 32, stored) && an_hmac(stored, 32, all, (size_t)n, sign);
  for (int i = 0; i < 32; i++) key[i] ^= sign[i];
  an_pg_base64(key, 32, proof);
  ok = ok && an_hmac(salted, 32, "Server Key", 10, key) && an_hmac(key, 32, all, (size_t)n, sign);
  an_wipe(salted, 32), an_wipe(key, 32), an_wipe(stored, 32);
  if (!ok) return an_db_fail(e, AN_DB_FAILED, "The system could not make the proof of the password");
  an_pg_begin(p, 'p');
  an_wire_add(&p->out, last, (int64_t)strlen(last));
  an_wire_add(&p->out, ",p=", 3);
  an_wire_add(&p->out, proof, (int64_t)strlen(proof));
  an_pg_end(p);
  if (!an_pg_send(p)) return an_db_fail(e, AN_DB_LOST, wrong);

  if (!an_pg_auth(p, &what, &v, e)) return false;
  snprintf(first, sizeof first, "%.*s", (int)(v.end - v.at < 1000 ? v.end - v.at : 1000), (const char *)v.at);
  an_pg_base64(sign, 32, proof);
  if (what != 12 || !an_pg_part(first, 'v', text, sizeof text) || strlen(text) != strlen(proof) || !an_same_secret(text, proof, strlen(proof)))
    return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: the server does not know the password itself, so it may be a false one");
  return true;
}

static bool an_pg_sign_in(an_pg *p, const an_db_address *a, an_db_error *e) {
  uint32_t what;
  an_wire_view v;
  for (bool proved = false; ; proved = true) {
    if (!an_pg_auth(p, &what, &v, e)) return false;
    if (what == 0) return true;
    if (proved) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: its answer while signing in is not correct");
    if (what != 3 && what != 5 && what != 10) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: this user signs in in a way that Asaan does not know. Use `scram-sha-256` in pg_hba.conf");
    if (!a->password[0]) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: this user needs a password. Write it in the file .env");
    if (what == 10) {
      bool found = false;
      while (!v.bad && v.at < v.end && *v.at) found |= !strcmp(an_wire_get_text0(&v), "SCRAM-SHA-256");
      if (!found) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: this server does not have `scram-sha-256`");
      if (!an_pg_scram(p, a->password, e)) return false;
      continue;
    }
    char one[36] = "md5", all[1400];
    const char *send = a->password;
    if (what == 5) { // md5(md5(password + user) + salt)
      const unsigned char *salt = an_wire_take(&v, 4);
      if (!salt) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: its answer is not correct");
      int n = snprintf(all, sizeof all, "%s%s", a->password, a->user);
      an_wire_md5(all, (size_t)n, one + 3);
      memcpy(all, one + 3, 32);
      memcpy(all + 32, salt, 4);
      an_wire_md5(all, 36, one + 3);
      an_wipe(all, sizeof all);
      send = one;
    }
    an_pg_begin(p, 'p');
    an_wire_text0(&p->out, send);
    an_pg_end(p);
    if (!an_pg_send(p)) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: the connection broke while signing in");
  }
}

static void an_pg_close(an_db *db) {
  an_pg *p = db->handle;
  if (!db->lost) p->out.len = 0, an_pg_begin(p, 'X'), an_pg_end(p), an_pg_send(p);
  an_wire_close(&p->wire);
  an_wire_drop(&p->out);
  an_wire_drop(&p->in);
  free(p);
  db->handle = NULL;
  an_live_dbs--;
}

static bool an_pg_open(an_db *db, const an_db_address *a, an_db_error *e) {
  an_pg *p = db->handle = an_db_zeroed(1, sizeof *p);
  char tag[80];
  p->wire.net = AN_WIRE_NONE;
  db->lost = true; // until it is ready, so that closing does not say goodbye
  an_live_dbs++;
  if (!an_wire_open(&p->wire, a, e)) return false;
  if (!a->local) { // may we go on in TLS? Without a yes, nothing private is sent
    char yes = 0;
    an_pg_begin(p, 0);
    an_wire_high(&p->out, 80877103, 4);
    an_pg_end(p);
    if (!an_pg_send(p) || !an_wire_read(&p->wire, &yes, 1)) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: something else answers on port %d", a->port);
    if (yes != 'S') return an_db_fail(e, AN_DB_LOST, "This PostgreSQL server has no safe connections (TLS), so the connection was closed. Switch them on in the server");
    if (!an_wire_tls(&p->wire, a, e)) return false;
  }
  an_pg_begin(p, 0);
  an_wire_high(&p->out, 3 << 16, 4);
  const char *const words[] = {"user", a->user, "database", a->name, "client_encoding", "UTF8", "application_name", "asaan"};
  for (int i = 0; i < 8; i++) an_wire_text0(&p->out, words[i]);
  an_wire_low(&p->out, 0, 1);
  an_pg_end(p);
  if (!an_pg_send(p)) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: the connection broke");
  if (!an_pg_sign_in(p, a, e) || !an_pg_answer(db, NULL, tag, e)) return false; // then its settings, up to `ready`
  if (p->version < 10) return an_db_fail(e, AN_DB_FAILED, "This PostgreSQL server is too old. Version 10 or newer is needed");
  an_wire_wait_most(&p->wire, 0);
  db->lost = false;
  return an_pg_exec(db, "set standard_conforming_strings = on", e)
    && an_pg_exec(db, "set bytea_output = 'hex'", e)
    && an_pg_exec(db, "set extra_float_digits = 3", e)
    && an_pg_exec(db, "set default_transaction_isolation = 'read committed'", e)
    && an_pg_exec(db, "set time zone 'UTC'", e);
}

static bool an_pg_gone(an_db *db) { return an_wire_gone(&((an_pg *)db->handle)->wire); }

static const an_db_driver an_postgres_driver = {an_pg_open, an_pg_close, "begin", an_pg_exec, an_pg_query, an_pg_gone};
