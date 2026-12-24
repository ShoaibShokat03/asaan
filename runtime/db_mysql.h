// MySQL and MariaDB. Asaan speaks to the server itself, so no library is needed. Only included by db.h.
// The network and TLS are in db_wire.h. The words of the server are in the manual of MySQL ("Client/Server Protocol").
//
// Values are always sent apart from the command (a prepared statement), so text can never act as SQL.
// Signing in: mysql_native_password, caching_sha2_password (normal since MySQL 8) and sha256_password.

typedef struct {
  an_wire wire;
  an_wire_bytes out, in; // one message each
  unsigned char number;  // each message of a question has the next number
} an_my;

enum { AN_MY_TINY = 1, AN_MY_DOUBLE = 5, AN_MY_NULL = 6, AN_MY_LONGLONG = 8, AN_MY_NEWDECIMAL = 246, AN_MY_BLOB = 252, AN_MY_STRING = 254 };
#define AN_MY_PIECE 0xFFFFFF // the longest part of a message

static bool an_my_lost(an_db *db, an_db_error *e) {
  db->lost = true;
  return an_db_fail_known(e, AN_DB_LOST);
}

static bool an_my_error(an_db *db, unsigned code, const char *message, int len, an_db_error *e) {
  an_db_problem kind = AN_DB_FAILED;
  switch (code) {
    case 1062: case 1586: kind = AN_DB_UNIQUE; break;
    case 1216: case 1217: case 1451: case 1452: kind = AN_DB_REFERENCE; break;
    case 1048: case 1364: kind = AN_DB_REQUIRED; break;
    case 1406: case 1264: case 3819: case 4025: kind = AN_DB_REFUSED; break;
    case 1205: case 1213: case 1020: kind = AN_DB_BUSY; break;
    case 1053: case 1927: case 4031: kind = AN_DB_LOST; break;
    // These messages repeat the value, which can be private.
    case 1292: case 1366: case 1367: case 1411: return an_db_fail(e, kind, "MySQL could not use one of the values (error %u)", code);
    case 1153: db->lost = true; return an_db_fail(e, AN_DB_REFUSED, "This is more than the MySQL server takes at once. Its setting `max_allowed_packet` must be larger");
  }
  if (kind == AN_DB_LOST) db->lost = true;
  if (kind != AN_DB_FAILED) return an_db_fail_known(e, kind);
  return an_db_fail(e, kind, "MySQL: %.*s (error %u)", len > 0 ? len : 9, len > 0 ? message : "no answer", code);
}

// ---------- Messages ----------

static bool an_my_send(an_my *m) {
  int64_t at = 0;
  for (bool more = true; more; ) { // a message that fills its last part is followed by an empty one
    int64_t n = m->out.len - at < AN_MY_PIECE ? m->out.len - at : AN_MY_PIECE;
    unsigned char head[4] = {(unsigned char)n, (unsigned char)(n >> 8), (unsigned char)(n >> 16), m->number++};
    if (n + 4 <= 1400) { // together, so that it goes out in one piece
      char both[1400];
      memcpy(both, head, 4);
      if (n) memcpy(both + 4, m->out.data + at, (size_t)n);
      bool ok = an_wire_send(&m->wire, both, n + 4);
      an_wipe(both, sizeof both);
      if (!ok) return false;
    } else if (!an_wire_send(&m->wire, head, 4) || !an_wire_send(&m->wire, m->out.data + at, n)) return false;
    at += n;
    more = n == AN_MY_PIECE;
  }
  return true;
}

static bool an_my_read(an_my *m, an_wire_view *v) {
  m->in.len = 0;
  if (m->in.room > 1 << 20) an_wire_drop(&m->in);
  for (int64_t n = AN_MY_PIECE; n == AN_MY_PIECE; ) {
    unsigned char head[4];
    if (!an_wire_read(&m->wire, head, 4) || head[3] != m->number) return false;
    m->number++;
    n = head[0] | head[1] << 8 | head[2] << 16;
    if (m->in.len + n > AN_WIRE_MOST || !an_wire_read(&m->wire, an_wire_space(&m->in, n), n)) return false;
  }
  *v = (an_wire_view){(unsigned char *)m->in.data, (unsigned char *)m->in.data + m->in.len, false};
  return true;
}

static void an_my_ask(an_my *m, unsigned char command) { // starts a new question
  m->number = 0;
  m->out.len = 0;
  if (m->out.room > 1 << 20) an_wire_drop(&m->out);
  an_wire_low(&m->out, command, 1);
}

static uint64_t an_my_length(an_wire_view *v) {
  uint64_t n = an_wire_get_low(v, 1);
  if (n < 251) return n;
  if (n == 252 || n == 253 || n == 254) return an_wire_get_low(v, n == 252 ? 2 : n == 253 ? 3 : 8);
  v->bad = true;
  return 0;
}
static const char *an_my_text(an_wire_view *v, int64_t *len) {
  uint64_t n = an_my_length(v);
  const unsigned char *p = an_wire_take(v, n > INT32_MAX ? -1 : (int64_t)n);
  *len = p ? (int64_t)n : 0;
  return (const char *)p;
}
static void an_my_put_text(an_wire_bytes *b, const char *data, int64_t len) {
  if (len < 251) an_wire_low(b, (uint64_t)len, 1);
  else if (len < 1 << 16) an_wire_low(b, 252, 1), an_wire_low(b, (uint64_t)len, 2);
  else if (len < 1 << 24) an_wire_low(b, 253, 1), an_wire_low(b, (uint64_t)len, 3);
  else an_wire_low(b, 254, 1), an_wire_low(b, (uint64_t)len, 8);
  an_wire_add(b, data, len);
}

static bool an_my_is_error(const an_wire_view *v) { return v->at < v->end && *v->at == 0xFF; }
static bool an_my_is_end(const an_wire_view *v) { return v->at < v->end && *v->at == 0xFE && v->end - v->at < 9; }

static unsigned an_my_read_error(an_wire_view *v, const char **message, int *len) {
  an_wire_get_low(v, 1);
  unsigned code = (unsigned)an_wire_get_low(v, 2);
  if (v->end - v->at >= 6 && *v->at == '#') v->at += 6; // the code of the SQL standard
  *message = (const char *)v->at;
  *len = (int)(v->end - v->at < 400 ? v->end - v->at : 400);
  return code;
}
static bool an_my_refused(an_db *db, an_wire_view *v, an_db_error *e) {
  const char *message;
  int len;
  unsigned code = an_my_read_error(v, &message, &len);
  return an_my_error(db, code, message, len, e);
}

// ---------- Answers ----------

typedef struct { unsigned char type, digits; unsigned charset, flags; } an_my_column;

// How one result column is read: as int, float, decimal, string or bytes.
static an_db_type an_my_column_type(const an_my_column *c) {
  switch (c->type) {
    case 1: case 2: case 3: case 8: case 9: case 13: return AN_DB_INT;
    case 4: case 5: return AN_DB_FLOAT;
    case 0: case 246: return AN_DB_DECIMAL;
    case 16: case 255: return AN_DB_BYTES;
    // Character set 63 means raw bytes.
    case 15: case 249: case 250: case 251: case 252: case 253: case 254: return c->charset == 63 ? AN_DB_BYTES : AN_DB_TEXT;
  }
  return AN_DB_TEXT; // dates, times and JSON
}

static an_db_value an_my_when(an_wire_view *v, const an_my_column *c) { // a date or a time, as text
  char b[64];
  int size = (int)an_wire_get_low(v, 1), n = 0;
  an_wire_view p = {v->at, v->at, false};
  if (!an_wire_take(v, size)) return an_db_null();
  p.end = v->at;
  unsigned micro = 0;
  if (c->type == 11) { // a time can be longer than a day, and less than zero
    bool minus = size && an_wire_get_low(&p, 1);
    unsigned days = size ? (unsigned)an_wire_get_low(&p, 4) : 0, h = size ? (unsigned)an_wire_get_low(&p, 1) : 0, m = size ? (unsigned)an_wire_get_low(&p, 1) : 0, s = size ? (unsigned)an_wire_get_low(&p, 1) : 0;
    if (size > 8) micro = (unsigned)an_wire_get_low(&p, 4);
    n = snprintf(b, sizeof b, "%s%02u:%02u:%02u", minus ? "-" : "", days * 24 + h, m, s);
  } else {
    unsigned year = size ? (unsigned)an_wire_get_low(&p, 2) : 0, month = size ? (unsigned)an_wire_get_low(&p, 1) : 0, day = size ? (unsigned)an_wire_get_low(&p, 1) : 0;
    n = snprintf(b, sizeof b, "%04u-%02u-%02u", year, month, day);
    if (c->type != 10) {
      unsigned h = size > 4 ? (unsigned)an_wire_get_low(&p, 1) : 0, m = size > 4 ? (unsigned)an_wire_get_low(&p, 1) : 0, s = size > 4 ? (unsigned)an_wire_get_low(&p, 1) : 0;
      if (size > 7) micro = (unsigned)an_wire_get_low(&p, 4);
      n += snprintf(b + n, sizeof b - (size_t)n, " %02u:%02u:%02u", h, m, s);
    }
  }
  int digits = c->type == 10 ? 0 : c->digits <= 6 ? c->digits : micro ? 6 : 0;
  if (digits && micro < 1000000) {
    char part[8];
    snprintf(part, sizeof part, "%06u", micro);
    n += snprintf(b + n, sizeof b - (size_t)n, ".%.*s", digits, part);
  }
  return an_db_text(an_db_own(b, n));
}

static bool an_my_cell(an_db_rows *rows, an_wire_view *v, const an_my_column *c, an_db_error *e) {
  an_db_type type = an_my_column_type(c);
  an_db_value value = an_db_null();
  if (type == AN_DB_INT) {
    int size = c->type == 1 ? 1 : c->type == 2 || c->type == 13 ? 2 : c->type == 8 ? 8 : 4;
    uint64_t n = an_wire_get_low(v, size);
    bool positive = c->flags & 32;
    if (!positive && size < 8) n = (uint64_t)((int64_t)(n << (64 - size * 8)) >> (64 - size * 8));
    // MySQL has whole numbers that are too big for `int`. As a decimal they stay correct.
    value = positive && n > INT64_MAX ? an_db_decimal((an_dec)n * AN_ONE) : an_db_int((int64_t)n);
  } else if (type == AN_DB_FLOAT) {
    uint64_t n = an_wire_get_low(v, c->type == 4 ? 4 : 8);
    uint32_t small = (uint32_t)n;
    float f;
    double d;
    memcpy(&f, &small, 4), memcpy(&d, &n, 8);
    value = an_db_float(c->type == 4 ? f : d);
  } else if (c->type == 7 || c->type == 10 || c->type == 11 || c->type == 12) value = an_my_when(v, c);
  else {
    int64_t len;
    const char *p = an_my_text(v, &len);
    an_dec d;
    if (v->bad) return false;
    if (!an_db_fits(rows, len, e)) return false;
    if (type == AN_DB_DECIMAL && an_db_parse_dec(p, len, true, &d)) value = an_db_decimal(d);
    else value = type == AN_DB_BYTES ? an_db_bytes(an_db_own(p, len)) : an_db_text(an_db_own(p, len));
    an_db_add(rows, value);
    return true;
  }
  if (v->bad || !an_db_fits(rows, 0, e)) { an_db_value_free(&value); return false; }
  an_db_add(rows, value);
  return true;
}

// The columns and rows after the first message of a result. After a mistake in the program (too many rows), the rest is
// still read, so that the connection can be used again. `more` says that another result follows.
static bool an_my_read_rows(an_db *db, int64_t count, an_db_rows *rows, bool *more, an_db_error *e) {
  an_my *m = db->handle;
  an_wire_view v;
  if (count < 1 || count > 4096) return an_my_lost(db, e);
  an_my_column *columns = an_db_zeroed(count, sizeof *columns);
  bool ok = true;
  if (rows) an_db_set_columns(rows, (int)count);
  for (int64_t i = 0; i < count; i++) {
    int64_t len = 0;
    if (!an_my_read(m, &v)) { free(columns); return an_my_lost(db, e); }
    for (int skip = 0; skip < 4; skip++) an_my_text(&v, &len); // catalog, database, table and its real name
    const char *name = an_my_text(&v, &len);
    if (rows) rows->names[i] = an_db_own(name ? name : "", len);
    an_my_text(&v, &len);
    an_my_length(&v);
    columns[i].charset = (unsigned)an_wire_get_low(&v, 2);
    an_wire_get_low(&v, 4);
    columns[i].type = (unsigned char)an_wire_get_low(&v, 1);
    columns[i].flags = (unsigned)an_wire_get_low(&v, 2);
    columns[i].digits = (unsigned char)an_wire_get_low(&v, 1);
    if (v.bad) { free(columns); return an_my_lost(db, e); }
  }
  if (!an_my_read(m, &v) || !an_my_is_end(&v)) { free(columns); return an_my_lost(db, e); }
  for (;;) {
    if (!an_my_read(m, &v)) { ok = an_my_lost(db, e); break; }
    if (an_my_is_error(&v)) { if (ok) ok = an_my_refused(db, &v, e); *more = false; break; }
    if (an_my_is_end(&v)) {
      an_wire_get_low(&v, 3);
      *more = an_wire_get_low(&v, 2) & 8;
      break;
    }
    if (!ok || !rows) continue;
    an_wire_get_low(&v, 1);
    const unsigned char *nulls = an_wire_take(&v, (count + 9) / 8);
    if (!nulls) { ok = an_my_lost(db, e); break; }
    ok = an_db_new_row(rows, e);
    for (int64_t i = 0; ok && i < count; i++) {
      if (nulls[(i + 2) / 8] >> (i + 2) % 8 & 1) {
        if ((ok = an_db_fits(rows, 0, e))) an_db_add(rows, an_db_null());
      } else ok = an_my_cell(rows, &v, &columns[i], e);
    }
    if (v.bad) { ok = an_my_lost(db, e); break; }
  }
  free(columns);
  return ok;
}

// Everything that the server answers to one command.
static bool an_my_answer(an_db *db, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  an_my *m = db->handle;
  bool ok = true, more = true;
  an_db_error next = {0}; // only the first problem is told
  for (bool first = true; more; first = false) { // a stored procedure can send more results
    an_wire_view v;
    more = false;
    if (!an_my_read(m, &v) || v.at == v.end) return an_my_lost(db, e);
    if (an_my_is_error(&v)) return ok ? an_my_refused(db, &v, e) : false;
    if (*v.at == 0xFB) { db->lost = true; return an_db_fail(e, AN_DB_BAD_USE, "`load data local` is not supported"); }
    if (*v.at == 0) {
      an_wire_get_low(&v, 1);
      uint64_t count = an_my_length(&v), id = an_my_length(&v);
      more = an_wire_get_low(&v, 2) & 8;
      if (v.bad) return an_my_lost(db, e);
      if (first && changed) *changed = (int64_t)count;
      if (first && new_id) *new_id = (int64_t)id;
      continue;
    }
    if (!an_my_read_rows(db, (int64_t)an_my_length(&v), first ? rows : NULL, &more, ok ? e : &next)) ok = false;
    an_db_error_free(&next);
    if (db->lost) return ok ? an_db_fail_known(e, AN_DB_LOST) : false;
  }
  return ok;
}

// ---------- Commands ----------

static bool an_my_exec(an_db *db, const char *sql, an_db_error *e) {
  an_my *m = db->handle;
  an_my_ask(m, 3); // COM_QUERY
  an_wire_add(&m->out, sql, (int64_t)strlen(sql));
  return an_my_send(m) ? an_my_answer(db, NULL, NULL, NULL, e) : an_my_lost(db, e);
}

static bool an_my_query(an_db *db, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  an_my *m = db->handle;
  an_wire_view v;
  an_my_ask(m, 0x16); // COM_STMT_PREPARE
  an_wire_add(&m->out, sql->data, sql->len);
  if (!an_my_send(m) || !an_my_read(m, &v)) return an_my_lost(db, e);
  if (an_my_is_error(&v)) return an_my_refused(db, &v, e);
  an_wire_get_low(&v, 1);
  uint32_t id = (uint32_t)an_wire_get_low(&v, 4);
  int columns = (int)an_wire_get_low(&v, 2), wanted = (int)an_wire_get_low(&v, 2);
  if (v.bad) return an_my_lost(db, e);
  // What the values and columns will be is not needed: the answer says it again.
  for (int skip = (wanted ? wanted + 1 : 0) + (columns ? columns + 1 : 0); skip; skip--) if (!an_my_read(m, &v)) return an_my_lost(db, e);
  an_live_statements++;

  bool ok = wanted == count || an_db_fail(e, AN_DB_BAD_USE, "Do not write ? in SQL. Put the value in { }");
  if (ok) {
    an_wire_bytes *b = &m->out;
    an_my_ask(m, 0x17); // COM_STMT_EXECUTE
    an_wire_low(b, id, 4);
    an_wire_low(b, 0, 1);
    an_wire_low(b, 1, 4);
    if (count) {
      int64_t nulls = b->len;
      memset(an_wire_space(b, (count + 7) / 8), 0, (size_t)(count + 7) / 8);
      an_wire_low(b, 1, 1);
      for (int i = 0; i < count; i++) {
        static const unsigned char types[] = {[AN_DB_NULL] = AN_MY_NULL, [AN_DB_BOOL] = AN_MY_TINY, [AN_DB_INT] = AN_MY_LONGLONG, [AN_DB_FLOAT] = AN_MY_DOUBLE,
          // Sent as a decimal, not as text: MySQL compares a number with text as floats.
          [AN_DB_DECIMAL] = AN_MY_NEWDECIMAL, [AN_DB_TEXT] = AN_MY_STRING, [AN_DB_BYTES] = AN_MY_BLOB};
        an_wire_low(b, types[values[i].type], 2);
        if (values[i].type == AN_DB_NULL) b->data[nulls + i / 8] |= (char)(1 << i % 8);
      }
      for (int i = 0; i < count; i++) {
        const an_db_value *one = &values[i];
        uint64_t n;
        switch (one->type) {
          case AN_DB_NULL: break;
          case AN_DB_BOOL: an_wire_low(b, one->b, 1); break;
          case AN_DB_INT: an_wire_low(b, (uint64_t)one->i, 8); break;
          case AN_DB_FLOAT: memcpy(&n, &one->f, 8); an_wire_low(b, n, 8); break;
          case AN_DB_DECIMAL: { an_str *t = an_db_dec_text(one->d); an_my_put_text(b, t->data, t->len); an_db_disown(t); break; }
          case AN_DB_TEXT: case AN_DB_BYTES: an_my_put_text(b, one->s->data, one->s->len);
        }
      }
    }
    int64_t size = b->len;
    ok = an_my_send(m) ? an_my_answer(db, rows, changed, new_id, e) : an_my_lost(db, e);
    // A server that gets too much ends the connection at once, often before it can say why.
    if (db->lost && size >= 1 << 20) an_my_error(db, 1153, NULL, 0, e);
  }
  an_live_statements--;
  if (db->lost) return ok;
  an_my_ask(m, 0x19); // COM_STMT_CLOSE has no answer
  an_wire_low(&m->out, id, 4);
  if (!an_my_send(m)) db->lost = true; // the command itself has worked
  return ok;
}

// ---------- Signing in ----------

// The password itself is never sent, only a proof that is good for one time.
static bool an_my_proof(const char *way, const char *password, const unsigned char *salt, unsigned char out[32], int *len) {
  size_t n = strlen(password);
  *len = 0;
  if (!strcmp(way, "mysql_native_password")) {
    if (!n) return true;
    unsigned char one[20], both[40], mix[20]; // sha1(password) ^ sha1(salt + sha1(sha1(password)))
    an_wire_sha1(password, n, one);
    memcpy(both, salt, 20);
    an_wire_sha1(one, 20, both + 20);
    an_wire_sha1(both, 40, mix);
    for (int i = 0; i < 20; i++) out[i] = one[i] ^ mix[i];
    an_wipe(one, 20), an_wipe(both, 40);
    *len = 20;
    return true;
  }
  if (!strcmp(way, "caching_sha2_password")) {
    if (!n) return true;
    unsigned char one[32], both[52], mix[32]; // sha256(password) ^ sha256(sha256(sha256(password)) + salt)
    if (!an_sha256(password, n, one) || !an_sha256(one, 32, both)) return false;
    memcpy(both + 32, salt, 20);
    if (!an_sha256(both, 52, mix)) return false;
    for (int i = 0; i < 32; i++) out[i] = one[i] ^ mix[i];
    an_wipe(one, 32), an_wipe(both, 52);
    *len = 32;
    return true;
  }
  return !strcmp(way, "sha256_password"); // asks for the password later
}

static bool an_my_no(an_wire_view *v, an_db_error *e) { // the server refuses the connection
  const char *message;
  int len;
  unsigned code = an_my_read_error(v, &message, &len);
  if (code == 1045) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: the user name or the password is wrong");
  if (code == 1049) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: this database does not exist. Make it first, for example in phpMyAdmin");
  return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: %.*s (error %u)", len, message, code);
}

static void an_my_close(an_db *db) {
  an_my *m = db->handle;
  if (!db->lost && m->wire.net != AN_WIRE_NONE) an_my_ask(m, 1), an_my_send(m); // COM_QUIT
  an_wire_close(&m->wire);
  an_wire_drop(&m->out);
  an_wire_drop(&m->in);
  free(m);
  db->handle = NULL;
  an_live_dbs--;
}

static bool an_my_open(an_db *db, const an_db_address *a, an_db_error *e) {
  static const char broke[] = "Could not connect to MySQL: the connection broke while signing in";
  an_my *m = db->handle = an_db_zeroed(1, sizeof *m);
  m->wire.net = AN_WIRE_NONE;
  db->lost = true; // until it is ready, so that closing does not say goodbye
  an_live_dbs++;
  an_wire_view v;
  if (!an_wire_open(&m->wire, a, e)) return false;
  if (!an_my_read(m, &v)) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: something else answers on port %d, or the server is still starting", a->port);
  if (an_my_is_error(&v)) return an_my_no(&v, e);
  if (an_wire_get_low(&v, 1) != 10) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: this server speaks another language");

  // The greeting: the version, what the server can do, and the salt for this sign-in.
  const char *name = an_wire_get_text0(&v);
  bool maria = strstr(name, "MariaDB") != NULL;
  if (!strncmp(name, "5.5.5-", 6)) name += 6; // MariaDB writes this in front, for old programs
  int one = 0, two = 0, three = 0;
  sscanf(name, "%d.%d.%d", &one, &two, &three);
  int version = one * 10000 + two * 100 + three;
  unsigned char salt[21] = {0};
  an_wire_get_low(&v, 4);
  const unsigned char *part = an_wire_take(&v, 8);
  if (part) memcpy(salt, part, 8);
  an_wire_get_low(&v, 1);
  uint32_t can = (uint32_t)an_wire_get_low(&v, 2);
  an_wire_get_low(&v, 3);
  can |= (uint32_t)an_wire_get_low(&v, 2) << 16;
  an_wire_take(&v, 11);
  part = an_wire_take(&v, 12);
  if (part) memcpy(salt + 8, part, 12);
  if (v.bad) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: its greeting is not correct");
  // Older servers read `check` in a table but ignore it.
  if (maria ? version < 100300 : version < 80016) return an_db_fail(e, AN_DB_FAILED, "This server is too old. MySQL 8.0.16 or MariaDB 10.3 or newer is needed");
  char way[64] = "mysql_native_password";
  an_wire_take(&v, v.end > v.at && *v.at == 0);
  if (v.at < v.end) snprintf(way, sizeof way, "%.*s", (int)(v.end - v.at), (const char *)v.at);

  // Found rows (an update counts the rows it found, as in the other databases), a database name, the newer
  // messages, transactions, safe passwords, more results, and the name of the way to sign in.
  uint32_t want = 1 | 2 | 4 | 8 | 0x200 | 0x2000 | 0x8000 | 0x20000 | 0x40000 | 0x80000;
  bool tls = can & 0x800;
  if (!a->local && !tls) return an_db_fail(e, AN_DB_LOST, "This MySQL server has no safe connections (TLS), so the connection was closed. Switch them on in the server");
  if (tls) want |= 0x800;
  for (int step = tls ? 0 : 1; step < 2; step++) { // with TLS, the first part goes alone, before the greeting of TLS
    m->out.len = 0;
    an_wire_low(&m->out, want, 4);
    an_wire_low(&m->out, 1 << 30, 4);
    an_wire_low(&m->out, 45, 1); // utf8mb4
    memset(an_wire_space(&m->out, 23), 0, 23);
    if (step) break;
    if (!an_my_send(m)) return an_db_fail(e, AN_DB_LOST, broke);
    if (!an_wire_tls(&m->wire, a, e)) return false;
  }
  unsigned char proof[32];
  int proof_len;
  bool known = an_my_proof(way, a->password, salt, proof, &proof_len);
  if (!known) strcpy(way, "mysql_native_password"), an_my_proof(way, a->password, salt, proof, &proof_len); // the server then names the way of this user
  an_wire_text0(&m->out, a->user);
  an_wire_low(&m->out, (uint64_t)proof_len, 1);
  an_wire_add(&m->out, proof, proof_len);
  an_wire_text0(&m->out, a->name);
  an_wire_text0(&m->out, way);
  if (!an_my_send(m)) return an_db_fail(e, AN_DB_LOST, broke);

  for (int turn = 0; ; turn++) {
    if (turn == 6 || !an_my_read(m, &v) || v.at == v.end) return an_db_fail(e, AN_DB_LOST, broke);
    if (an_my_is_error(&v)) return an_my_no(&v, e);
    unsigned char what = (unsigned char)an_wire_get_low(&v, 1);
    if (what == 0) break;
    bool whole = false; // the server needs the password itself
    if (what == 0xFE) { // this user signs in in another way
      snprintf(way, sizeof way, "%s", v.at < v.end ? an_wire_get_text0(&v) : "an old password");
      if (v.end - v.at >= 20) memcpy(salt, v.at, 20);
      if (!an_my_proof(way, a->password, salt, proof, &proof_len))
        return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: this user signs in with `%s`, which Asaan does not know. Use a user with `caching_sha2_password` or `mysql_native_password`", way);
      if (!strcmp(way, "sha256_password")) whole = true;
    } else if (what == 1 && v.at < v.end) {
      if (*v.at == 3) continue; // it knows this password already. The next message is the last one
      if (*v.at != 4) return an_db_fail(e, AN_DB_LOST, broke);
      whole = true;
    } else return an_db_fail(e, AN_DB_LOST, broke);
    m->out.len = 0;
    if (whole && a->password[0] && !an_wire_safe(&m->wire))
      return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: this user needs a safe connection (TLS), and the server has none. Switch it on, or use a user with `mysql_native_password`");
    if (whole) an_wire_text0(&m->out, a->password);
    else an_wire_add(&m->out, proof, proof_len);
    bool sent = an_my_send(m);
    an_wipe(m->out.data, (size_t)m->out.len);
    if (!sent) return an_db_fail(e, AN_DB_LOST, broke);
  }
  an_wire_wait_most(&m->wire, 0);
  db->lost = false;
  return an_my_exec(db, "set session sql_mode = 'ANSI_QUOTES,PIPES_AS_CONCAT,NO_BACKSLASH_ESCAPES,STRICT_ALL_TABLES,ONLY_FULL_GROUP_BY,"
      "NO_ZERO_DATE,NO_ZERO_IN_DATE,ERROR_FOR_DIVISION_BY_ZERO,NO_ENGINE_SUBSTITUTION'", e)
    && an_my_exec(db, "set session time_zone = '+00:00'", e)
    && an_my_exec(db, "set session transaction isolation level read committed", e);
}

static bool an_my_gone(an_db *db) { return an_wire_gone(&((an_my *)db->handle)->wire); }

static const an_db_driver an_mysql_driver = {an_my_open, an_my_close, "start transaction", an_my_exec, an_my_query, an_my_gone};
