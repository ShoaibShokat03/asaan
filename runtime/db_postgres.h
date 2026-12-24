// PostgreSQL, through its official library libpq (version 9.5 or newer).
// Only included by db.h. The declarations follow libpq-fe.h of PostgreSQL 16.
//
// TLS: for another computer, sslmode is `verify-full`: the connection must be encrypted, and
// the certificate must be real and belong to that server name. After connecting, we also ask
// libpq if TLS is really used. The certificate is checked with ?ca=FILE, or, from libpq 16,
// with the certificates that the TLS library trusts.

#define AN_PG_FUNCTIONS(X) \
  X(void *, PQconnectdbParams, (const char *const *, const char *const *, int)) \
  X(void, PQfinish, (void *)) \
  X(int, PQstatus, (const void *)) \
  X(char *, PQerrorMessage, (const void *)) \
  X(int, PQsslInUse, (void *)) \
  X(int, PQlibVersion, (void)) \
  X(int, PQserverVersion, (const void *)) \
  X(void *, PQsetNoticeProcessor, (void *, void (*)(void *, const char *), void *)) \
  X(void *, PQexec, (void *, const char *)) \
  X(void *, PQexecParams, (void *, const char *, int, const unsigned *, const char *const *, const int *, const int *, int)) \
  X(int, PQresultStatus, (const void *)) \
  X(char *, PQresultErrorField, (const void *, int)) \
  X(char *, PQcmdStatus, (void *)) \
  X(char *, PQcmdTuples, (void *)) \
  X(int, PQntuples, (const void *)) \
  X(int, PQnfields, (const void *)) \
  X(char *, PQfname, (const void *, int)) \
  X(unsigned, PQftype, (const void *, int)) \
  X(char *, PQgetvalue, (const void *, int, int)) \
  X(int, PQgetlength, (const void *, int, int)) \
  X(int, PQgetisnull, (const void *, int, int)) \
  X(void, PQclear, (void *))

static struct {
#define X(result, name, inputs) result (*name) inputs;
  AN_PG_FUNCTIONS(X)
#undef X
} an_pg;
static bool an_pg_loaded;

static bool an_pg_load(an_db_error *e) {
  static const an_db_symbol symbols[] = {
#define X(result, name, inputs) {#name, offsetof(__typeof__(an_pg), name)},
    AN_PG_FUNCTIONS(X)
#undef X
  };
#ifdef _WIN32
#define AN_PG_WHAT "PostgreSQL library (libpq.dll)"
  static const wchar_t *const names[] = {L"libpq.dll", NULL};
#else
#define AN_PG_WHAT "PostgreSQL library (libpq5 on Ubuntu and Debian)"
  static const char *const *names = an_db_postgres_names;
#endif
  if (an_pg_loaded) return true;
  void *lib = an_db_load(names, AN_DB_NAME("AN_LIBPQ"), AN_PG_WHAT, e);
  if (!lib) return false;
  if (an_db_find_all(lib, &an_pg, symbols, sizeof symbols / sizeof *symbols, "The PostgreSQL library", e)) return an_pg_loaded = true;
  an_db_win_free(lib);
  return false;
}

static void an_pg_quiet(void *unused, const char *message) { (void)unused; (void)message; }

// Every PostgreSQL error has a code of 5 letters. It never changes with the language of the server.
static bool an_pg_error(an_db *db, const void *result, an_db_error *e) {
  const char *code = result ? an_pg.PQresultErrorField(result, 'C') : NULL;
  if (!code) code = "";
  if (an_pg.PQstatus(db->handle) != 0 || !strncmp(code, "08", 2) || !strncmp(code, "57P", 3)) {
    db->lost = true;
    return an_db_fail_known(e, AN_DB_LOST);
  }
  static const struct { const char *code; an_db_problem kind; } known[] = {
    {"23505", AN_DB_UNIQUE}, {"23503", AN_DB_REFERENCE}, {"23001", AN_DB_REFERENCE}, {"23502", AN_DB_REQUIRED}, {"23514", AN_DB_REFUSED},
    {"22001", AN_DB_REFUSED}, {"40001", AN_DB_BUSY}, {"40P01", AN_DB_BUSY}, {"55P03", AN_DB_BUSY}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++)
    if (!strcmp(code, known[i].code)) return an_db_fail_known(e, known[i].kind);
  // Class 22 messages repeat the value, which can be private.
  if (!strncmp(code, "22", 2)) return an_db_fail(e, AN_DB_FAILED, "PostgreSQL could not use one of the values (error %s)", code);
  const char *message = result ? an_pg.PQresultErrorField(result, 'M') : NULL;
  return an_db_fail(e, AN_DB_FAILED, "PostgreSQL: %s (error %s)", message ? message : "no answer", *code ? code : "unknown");
}

static void an_pg_close(an_db *db) {
  an_pg.PQfinish(db->handle);
  db->handle = NULL;
  an_live_dbs--;
}

static bool an_pg_exec(an_db *db, const char *sql, an_db_error *e) {
  void *r = an_pg.PQexec(db->handle, sql);
  if (r) an_live_statements++;
  bool ok = r && an_pg.PQresultStatus(r) == 1; // 1: done, without rows
  // PostgreSQL answers `commit` with a friendly ROLLBACK when the transaction had failed.
  if (ok && !strcmp(sql, "commit") && strcmp(an_pg.PQcmdStatus(r), "COMMIT")) ok = an_db_fail(e, AN_DB_FAILED, "PostgreSQL did not save the transaction");
  else if (!ok) an_pg_error(db, r, e);
  if (r) an_pg.PQclear(r), an_live_statements--;
  return ok;
}

// Bytes arrive as text such as \x00ff.
static an_str *an_pg_bytes(const char *p, int len) {
  if (len < 2 || len % 2 || p[0] != '\\' || p[1] != 'x') return NULL;
  for (int i = 2; i < len; i++) if (an_db_hex(p[i]) < 0) return NULL;
  an_str *s = an_db_own(NULL, len / 2 - 1);
  for (int i = 0; i < s->len; i++) s->data[i] = (char)(an_db_hex(p[2 + i * 2]) * 16 + an_db_hex(p[3 + i * 2]));
  return s;
}

static bool an_pg_cell(an_db_rows *rows, const void *r, int row, int c, an_db_error *e) {
  const char *p = an_pg.PQgetvalue(r, row, c);
  int len = an_pg.PQgetlength(r, row, c);
  bool null = an_pg.PQgetisnull(r, row, c);
  if (!an_db_fits(rows, null ? 0 : len, e)) return false;
  an_db_value v = an_db_null();
  char *stop;
  if (null) { an_db_add(rows, v); return true; }
  switch (an_pg.PQftype(r, c)) { // the numbers are fixed type ids in PostgreSQL
    case 16: v = an_db_bool(*p == 't'); break;
    case 20: case 21: case 23: case 26: v = an_db_int(strtoll(p, &stop, 10)); break;
    case 700: case 701: v = an_db_float(strtod(p, &stop)); break;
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

static bool an_pg_query(an_db *db, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  (void)new_id; // an_db_insert uses `returning`
  unsigned *types = an_db_zeroed(count, sizeof *types);
  const char **data = an_db_zeroed(count, sizeof *data);
  int *lengths = an_db_zeroed(count, sizeof *lengths), *raw = an_db_zeroed(count, sizeof *raw);
  char (*numbers)[48] = an_db_zeroed(count, sizeof *numbers);
  for (int i = 0; i < count; i++) {
    const an_db_value *v = &values[i];
    data[i] = numbers[i];
    switch (v->type) {
      case AN_DB_NULL: data[i] = NULL; break; // type 0: the server works it out
      case AN_DB_BOOL: types[i] = 16; strcpy(numbers[i], v->b ? "t" : "f"); break;
      case AN_DB_INT: types[i] = 20; snprintf(numbers[i], sizeof *numbers, "%lld", (long long)v->i); break;
      case AN_DB_FLOAT: types[i] = 701; snprintf(numbers[i], sizeof *numbers, "%.17g", v->f); break;
      case AN_DB_DECIMAL: {
        an_str *t = an_db_dec_text(v->d);
        types[i] = 1700;
        memcpy(numbers[i], t->data, (size_t)t->len);
        an_db_disown(t);
        break;
      }
      // Sent as raw bytes with a length, so nothing in them can have a special meaning.
      case AN_DB_TEXT: case AN_DB_BYTES:
        types[i] = v->type == AN_DB_TEXT ? 25 : 17;
        data[i] = v->s->data;
        lengths[i] = (int)v->s->len;
        raw[i] = 1;
    }
  }
  void *r = an_pg.PQexecParams(db->handle, sql->data, count, types, data, lengths, raw, 0);
  if (r) an_live_statements++;
  free(types); free(data); free(lengths); free(raw); free(numbers);

  int status = r ? an_pg.PQresultStatus(r) : 7;
  bool ok = status == 1 || status == 2; // done, or done with rows
  if (status == 3 || status == 4 || status == 8) {
    db->lost = true; // the connection now waits for file data, so it cannot be used any more
    an_db_fail(e, AN_DB_BAD_USE, "`copy` is not supported");
  } else if (status == 0) an_db_fail(e, AN_DB_BAD_USE, "This command is empty");
  else if (!ok) an_pg_error(db, r, e);
  if (ok && changed) {
    // Also filled in for `select`, where nothing was changed.
    if (strncmp(an_pg.PQcmdStatus(r), "SELECT", 6)) *changed = strtoll(an_pg.PQcmdTuples(r), NULL, 10);
  }
  if (ok && rows) {
    int columns = an_pg.PQnfields(r), n = an_pg.PQntuples(r);
    an_db_set_columns(rows, columns);
    for (int c = 0; c < columns; c++) an_db_set_name(rows, c, an_pg.PQfname(r, c));
    for (int i = 0; ok && i < n; i++) {
      ok = an_db_new_row(rows, e);
      for (int c = 0; ok && c < columns; c++) ok = an_pg_cell(rows, r, i, c, e);
    }
  }
  if (r) an_pg.PQclear(r), an_live_statements--;
  return ok;
}

static bool an_pg_open(an_db *db, const an_db_address *a, an_db_error *e) {
  if (!an_pg_load(e)) return false;
  bool system_certificates = an_pg.PQlibVersion() >= 160000;
  if (!a->local && !a->ca[0] && !system_certificates)
    return an_db_fail(e, AN_DB_BAD_USE, "Add ?ca=FILE to DATABASE_URL, with the certificate file of the server. This libpq needs it for a safe connection");
  char port[8];
  snprintf(port, sizeof port, "%d", a->port);
  // libpq also reads settings such as PGHOSTADDR and PGSSLMODE from the computer.
  // Everything that matters for safety is set here, so those cannot change it.
  const char *names[] = {"host", "port", "user", "dbname", "password", "connect_timeout", "client_encoding", "gssencmode", "sslmode",
    a->local ? "hostaddr" : "sslrootcert", NULL};
  const char *values[] = {a->host, port, a->user, a->name, a->password, "10", "UTF8", "disable", a->local ? "prefer" : "verify-full",
    a->local ? (strcmp(a->host, "::1") ? "127.0.0.1" : "::1") : a->ca[0] ? a->ca : "system", NULL};
  if (an_pg.PQlibVersion() < 120000) names[7] = "application_name", values[7] = "asaan"; // gssencmode is new in 12
  db->handle = an_pg.PQconnectdbParams(names, values, 0); // 0: a database name is never read as settings
  if (!db->handle) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: out of memory");
  an_live_dbs++;
  if (an_pg.PQstatus(db->handle) != 0) return an_db_fail(e, AN_DB_LOST, "Could not connect to PostgreSQL: %s", an_pg.PQerrorMessage(db->handle));
  if (!a->local && !an_pg.PQsslInUse(db->handle)) return an_db_fail(e, AN_DB_LOST, "The connection to PostgreSQL is not encrypted, so it was closed");
  if (an_pg.PQserverVersion(db->handle) < 100000) return an_db_fail(e, AN_DB_FAILED, "This PostgreSQL server is too old. Version 10 or newer is needed");
  an_pg.PQsetNoticeProcessor(db->handle, an_pg_quiet, NULL);
  return an_pg_exec(db, "set standard_conforming_strings = on", e)
    && an_pg_exec(db, "set bytea_output = 'hex'", e)
    && an_pg_exec(db, "set extra_float_digits = 3", e)
    && an_pg_exec(db, "set default_transaction_isolation = 'read committed'", e)
    && an_pg_exec(db, "set time zone 'UTC'", e);
}

static const an_db_driver an_postgres_driver = {an_pg_open, an_pg_close, "begin", an_pg_exec, an_pg_query};
