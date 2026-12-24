// MySQL and MariaDB, through MariaDB Connector/C 3 (libmariadb.dll) or MySQL 8 (libmysql.dll).
// Only included by db.h. The declarations follow mysql.h and mariadb_stmt.h of
// Connector/C 3.3, and mysql.h of MySQL 8.0. The two libraries use different numbers for the
// same options, so the library is recognized first.
//
// TLS: for another computer, MariaDB's library gets "enforce TLS" and "verify the server
// certificate"; MySQL's gets the mode VERIFY_IDENTITY, which also needs ?ca=FILE. After
// connecting, we also ask the library if TLS is really used.

typedef struct { // MYSQL_BIND. `long` has 4 bytes on Windows
  unsigned long *length;
  char *is_null;
  void *buffer;
  char *error;
  unsigned char *row;
  void (*private_functions[3])(void);
  unsigned long buffer_length, offset, length_value;
  unsigned flags, pack_length;
  int buffer_type;
  char error_value, is_unsigned, long_data_used, is_null_value;
  void *extension;
} an_my_bind;
#ifdef _WIN32
_Static_assert(sizeof(an_my_bind) == 104 && offsetof(an_my_bind, buffer_length) == 64 && offsetof(an_my_bind, buffer_type) == 84 && offsetof(an_my_bind, extension) == 96, "MYSQL_BIND");
#else // there, `long` has 8 bytes
_Static_assert(sizeof(an_my_bind) == 112 && offsetof(an_my_bind, buffer_length) == 64 && offsetof(an_my_bind, buffer_type) == 96 && offsetof(an_my_bind, extension) == 104, "MYSQL_BIND");
#endif

typedef struct { // MYSQL_FIELD
  char *name, *org_name, *table, *org_table, *db, *catalog, *def;
  unsigned long length, max_length;
  unsigned name_length, org_name_length, table_length, org_table_length, db_length, catalog_length, def_length;
  unsigned flags, decimals, charsetnr;
  int type;
  void *extension;
} an_my_field;
#ifdef _WIN32
_Static_assert(sizeof(an_my_field) == 120 && offsetof(an_my_field, flags) == 92 && offsetof(an_my_field, type) == 104, "MYSQL_FIELD");
#else
_Static_assert(sizeof(an_my_field) == 128 && offsetof(an_my_field, flags) == 100 && offsetof(an_my_field, type) == 112, "MYSQL_FIELD");
#endif

#define AN_MY_FUNCTIONS(X) \
  X(void *, init, (void *)) \
  X(int, options, (void *, int, const void *)) \
  X(void *, real_connect, (void *, const char *, const char *, const char *, const char *, unsigned, const char *, unsigned long)) \
  X(void, close, (void *)) \
  X(unsigned long, get_client_version, (void)) \
  X(unsigned long, get_server_version, (void *)) \
  X(const char *, get_ssl_cipher, (void *)) \
  X(unsigned, errno, (void *)) \
  X(const char *, error, (void *)) \
  X(int, real_query, (void *, const char *, unsigned long)) \
  X(unsigned, num_fields, (void *)) \
  X(an_my_field *, fetch_fields, (void *)) \
  X(void, free_result, (void *)) \
  X(void *, stmt_init, (void *)) \
  X(int, stmt_prepare, (void *, const char *, unsigned long)) \
  X(unsigned long, stmt_param_count, (void *)) \
  X(char, stmt_bind_param, (void *, an_my_bind *)) \
  X(int, stmt_execute, (void *)) \
  X(void *, stmt_result_metadata, (void *)) \
  X(char, stmt_bind_result, (void *, an_my_bind *)) \
  X(int, stmt_fetch, (void *)) \
  X(int, stmt_fetch_column, (void *, an_my_bind *, unsigned, unsigned long)) \
  X(char, stmt_free_result, (void *)) \
  X(int, stmt_next_result, (void *)) \
  X(uint64_t, stmt_affected_rows, (void *)) \
  X(uint64_t, stmt_insert_id, (void *)) \
  X(unsigned, stmt_errno, (void *)) \
  X(const char *, stmt_error, (void *)) \
  X(char, stmt_close, (void *))

// `errno` is a macro in C, so the names here get a letter in front.
static struct {
#define X(result, name, inputs) result (*m_##name) inputs;
  AN_MY_FUNCTIONS(X)
#undef X
} an_my;
static bool an_my_loaded, an_my_is_mariadb;

static bool an_my_load(an_db_error *e) {
  static const an_db_symbol symbols[] = {
#define X(result, name, inputs) {"mysql_" #name, offsetof(__typeof__(an_my), m_##name)},
    AN_MY_FUNCTIONS(X)
#undef X
  };
#ifdef _WIN32
#define AN_MY_WHAT "MySQL library (libmariadb.dll or libmysql.dll)"
  static const wchar_t *const names[] = {L"libmariadb.dll", L"libmysql.dll", NULL};
#else
#define AN_MY_WHAT "MySQL library (libmariadb3 on Ubuntu and Debian)"
  static const char *const *names = an_db_mysql_names;
#endif
  if (an_my_loaded) return true;
  void *lib = an_db_load(names, AN_DB_NAME("AN_LIBMYSQL"), AN_MY_WHAT, e);
  if (!lib) return false;
  bool ok = an_db_find_all(lib, &an_my, symbols, sizeof symbols / sizeof *symbols, "The MySQL library", e);
  if (ok) {
    an_my_is_mariadb = an_db_win_find(lib, "mysql_optionsv") != NULL; // only MariaDB's library has this
    unsigned long version = an_my.m_get_client_version();
    if (an_my_is_mariadb ? version < 30000 : version < 80000 || version >= 100000)
      ok = an_db_fail(e, AN_DB_BAD_USE, "This version of the MySQL library is not supported. Use MariaDB Connector/C 3, or libmysql 8");
  }
  if (!ok) an_db_win_free(lib);
  return an_my_loaded = ok;
}

static bool an_my_error(an_db *db, unsigned code, const char *message, an_db_error *e) {
  an_db_problem kind = AN_DB_FAILED;
  switch (code) {
    case 1062: case 1586: kind = AN_DB_UNIQUE; break;
    case 1216: case 1217: case 1451: case 1452: kind = AN_DB_REFERENCE; break;
    case 1048: case 1364: kind = AN_DB_REQUIRED; break;
    case 1406: case 1264: case 3819: case 4025: kind = AN_DB_REFUSED; break;
    case 1205: case 1213: case 1020: kind = AN_DB_BUSY; break;
    case 1053: case 1927: case 2006: case 2013: case 2055: case 4031: kind = AN_DB_LOST; break;
    // These messages repeat the value, which can be private.
    case 1292: case 1366: case 1367: case 1411: return an_db_fail(e, kind, "MySQL could not use one of the values (error %u)", code);
  }
  if (kind == AN_DB_LOST) db->lost = true;
  if (kind != AN_DB_FAILED) return an_db_fail_known(e, kind);
  return an_db_fail(e, kind, "MySQL: %s (error %u)", message && *message ? message : "no answer", code);
}

static void an_my_close(an_db *db) {
  an_my.m_close(db->handle);
  db->handle = NULL;
  an_live_dbs--;
}

static bool an_my_exec(an_db *db, const char *sql, an_db_error *e) {
  return !an_my.m_real_query(db->handle, sql, (unsigned long)strlen(sql)) || an_my_error(db, an_my.m_errno(db->handle), an_my.m_error(db->handle), e);
}

enum { AN_MY_TINY = 1, AN_MY_DOUBLE = 5, AN_MY_NULL = 6, AN_MY_LONGLONG = 8, AN_MY_NEWDECIMAL = 246, AN_MY_BLOB = 252, AN_MY_STRING = 254 };

// How one result column is read: as int, float, decimal, string or bytes.
static an_db_type an_my_column_type(const an_my_field *f) {
  switch (f->type) {
    case 1: case 2: case 3: case 8: case 9: case 13: return AN_DB_INT;
    case 4: case 5: return AN_DB_FLOAT;
    case 0: case 246: return AN_DB_DECIMAL;
    case 16: case 255: return AN_DB_BYTES;
    // Character set 63 means raw bytes.
    case 15: case 249: case 250: case 251: case 252: case 253: case 254: return f->charsetnr == 63 ? AN_DB_BYTES : AN_DB_TEXT;
  }
  return AN_DB_TEXT; // dates, times and JSON
}

typedef struct { union { int64_t i; double f; char small[8]; }; unsigned long length; char null, error; } an_my_cell;

static bool an_my_read_rows(an_db *db, void *s, void *meta, an_db_rows *rows, an_db_error *e) {
  int columns = (int)an_my.m_num_fields(meta);
  const an_my_field *fields = an_my.m_fetch_fields(meta);
  an_db_set_columns(rows, columns);
  for (int c = 0; c < columns; c++) an_db_set_name(rows, c, fields[c].name);
  an_my_bind *binds = an_db_zeroed(columns, sizeof *binds);
  an_my_cell *cells = an_db_zeroed(columns, sizeof *cells);
  for (int c = 0; c < columns; c++) {
    an_db_type type = an_my_column_type(&fields[c]);
    binds[c] = (an_my_bind){.buffer = &cells[c], .length = &cells[c].length, .is_null = &cells[c].null, .error = &cells[c].error,
      .buffer_type = type == AN_DB_INT ? AN_MY_LONGLONG : type == AN_DB_FLOAT ? AN_MY_DOUBLE : type == AN_DB_BYTES ? AN_MY_BLOB : AN_MY_STRING,
      .is_unsigned = type == AN_DB_INT && (fields[c].flags & 32)};
    // Texts have no space here: the first read only tells their length, the second one reads them.
    if (type == AN_DB_INT || type == AN_DB_FLOAT) binds[c].buffer_length = 8;
  }
  bool ok = !an_my.m_stmt_bind_result(s, binds);
  if (!ok) an_my_error(db, an_my.m_stmt_errno(s), an_my.m_stmt_error(s), e);
  while (ok) {
    int r = an_my.m_stmt_fetch(s);
    if (r == 100) break;                                       // no more rows
    if (r && r != 101) { ok = an_my_error(db, an_my.m_stmt_errno(s), an_my.m_stmt_error(s), e); break; } // 101: a text did not fit
    ok = an_db_new_row(rows, e);
    for (int c = 0; ok && c < columns; c++) {
      an_db_type type = an_my_column_type(&fields[c]);
      bool sized = type != AN_DB_INT && type != AN_DB_FLOAT;
      unsigned long len = cells[c].null || !sized ? 0 : cells[c].length;
      if (len > INT32_MAX) { ok = an_db_fail(e, AN_DB_FAILED, "MySQL sent a value that is too big"); break; }
      if (!(ok = an_db_fits(rows, (int64_t)len, e))) break;
      if (cells[c].null) { an_db_add(rows, an_db_null()); continue; }
      if (type == AN_DB_FLOAT) { an_db_add(rows, an_db_float(cells[c].f)); continue; }
      if (type == AN_DB_INT) {
        // MySQL has whole numbers that are too big for `int`. As a decimal they stay correct.
        an_db_add(rows, binds[c].is_unsigned && cells[c].i < 0 ? an_db_decimal((an_dec)(uint64_t)cells[c].i * AN_ONE) : an_db_int(cells[c].i));
        continue;
      }
      an_str *t = an_db_own(NULL, (int64_t)len);
      if (len) {
        unsigned long got = 0;
        char null = 0, error = 0;
        an_my_bind one = {.buffer = t->data, .buffer_length = len, .length = &got, .is_null = &null, .error = &error, .buffer_type = binds[c].buffer_type};
        if (an_my.m_stmt_fetch_column(s, &one, (unsigned)c, 0) || got != len) {
          an_db_disown(t);
          ok = an_db_fail(e, AN_DB_FAILED, "MySQL did not send a whole value");
          break;
        }
      }
      an_dec d;
      if (type == AN_DB_DECIMAL && an_db_parse_dec(t->data, t->len, true, &d)) {
        an_db_disown(t);
        an_db_add(rows, an_db_decimal(d));
      } else an_db_add(rows, type == AN_DB_BYTES ? an_db_bytes(t) : an_db_text(t));
    }
  }
  free(binds);
  free(cells);
  return ok;
}

static bool an_my_query(an_db *db, const an_str *sql, int count, const an_db_value *values, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  void *s = an_my.m_stmt_init(db->handle);
  if (!s) return an_my_error(db, an_my.m_errno(db->handle), an_my.m_error(db->handle), e);
  an_live_statements++;
  an_my_bind *binds = an_db_zeroed(count, sizeof *binds);
  an_my_cell *cells = an_db_zeroed(count, sizeof *cells);
  an_str **texts = an_db_zeroed(count, sizeof *texts); // decimals as text
  bool ok = !an_my.m_stmt_prepare(s, sql->data, (unsigned long)sql->len);
  if (ok && an_my.m_stmt_param_count(s) != (unsigned long)count) ok = an_db_fail(e, AN_DB_BAD_USE, "Do not write ? in SQL. Put the value in { }");
  else if (!ok) an_my_error(db, an_my.m_stmt_errno(s), an_my.m_stmt_error(s), e);
  for (int i = 0; ok && i < count; i++) {
    const an_db_value *v = &values[i];
    an_my_bind *b = &binds[i];
    an_str *t = NULL;
    b->buffer = &cells[i];
    b->length = &cells[i].length;
    switch (v->type) {
      case AN_DB_NULL: b->buffer_type = AN_MY_NULL; break;
      case AN_DB_BOOL: b->buffer_type = AN_MY_TINY; cells[i].small[0] = v->b; break;
      case AN_DB_INT: b->buffer_type = AN_MY_LONGLONG; cells[i].i = v->i; break;
      case AN_DB_FLOAT: b->buffer_type = AN_MY_DOUBLE; cells[i].f = v->f; break;
      // Sent as a decimal, not as text: MySQL compares a number with text as floats.
      case AN_DB_DECIMAL: b->buffer_type = AN_MY_NEWDECIMAL; t = texts[i] = an_db_dec_text(v->d); break;
      case AN_DB_TEXT: b->buffer_type = AN_MY_STRING; t = v->s; break;
      case AN_DB_BYTES: b->buffer_type = AN_MY_BLOB; t = v->s;
    }
    if (t) b->buffer = t->data, b->buffer_length = cells[i].length = (unsigned long)t->len;
  }
  if (ok && ((count && an_my.m_stmt_bind_param(s, binds)) || an_my.m_stmt_execute(s))) ok = an_my_error(db, an_my.m_stmt_errno(s), an_my.m_stmt_error(s), e);
  if (ok) {
    void *meta = an_my.m_stmt_result_metadata(s);
    if (meta) {
      if (rows) ok = an_my_read_rows(db, s, meta, rows, e);
      an_my.m_free_result(meta);
    } else if (an_my.m_stmt_errno(s)) ok = an_my_error(db, an_my.m_stmt_errno(s), an_my.m_stmt_error(s), e);
    else {
      if (changed) *changed = (int64_t)an_my.m_stmt_affected_rows(s);
      if (new_id) *new_id = (int64_t)an_my.m_stmt_insert_id(s);
    }
    // A stored procedure can send more results. They must be read before the next command.
    an_my.m_stmt_free_result(s);
    while (!db->lost && an_my.m_stmt_next_result(s) == 0) an_my.m_stmt_free_result(s);
  }
  an_my.m_stmt_close(s);
  an_live_statements--;
  for (int i = 0; i < count; i++) if (texts[i]) an_db_disown(texts[i]);
  free(texts);
  free(binds);
  free(cells);
  return ok;
}

static bool an_my_open(an_db *db, const an_db_address *a, an_db_error *e) {
  if (!an_my_load(e)) return false;
  if (!a->local && !a->ca[0] && !an_my_is_mariadb)
    return an_db_fail(e, AN_DB_BAD_USE, "Add ?ca=FILE to DATABASE_URL, with the certificate file of the server. libmysql needs it for a safe connection");
  void *h = db->handle = an_my.m_init(NULL);
  if (!h) return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: out of memory");
  an_live_dbs++;
  unsigned seconds = 10, off = 0, tcp = 1, mode = a->local ? 2 : 5; // 2: TLS if possible. 5: VERIFY_IDENTITY
  char yes = 1, strict = !a->local;
  // Same numbers in both libraries: 0 connect timeout, 7 character set, 8 `load data local`, 9 protocol.
  bool ok = !an_my.m_options(h, 0, &seconds) && !an_my.m_options(h, 7, "utf8mb4") && !an_my.m_options(h, 8, &off) && !an_my.m_options(h, 9, &tcp);
  // MariaDB: 38 enforce TLS, 21 verify the certificate, 27 certificate file.
  if (ok && an_my_is_mariadb) ok = !an_my.m_options(h, 38, &strict) && !an_my.m_options(h, 21, &strict) && (!a->ca[0] || !an_my.m_options(h, 27, a->ca));
  // MySQL: 35 TLS mode, 21 certificate file, 36 allow the server's key on this computer, for its normal way to sign in.
  else if (ok) ok = !an_my.m_options(h, 35, &mode) && (!a->ca[0] || !an_my.m_options(h, 21, a->ca)) && (!a->local || !an_my.m_options(h, 36, &yes));
  if (!ok) return an_db_fail(e, AN_DB_FAILED, "The MySQL library did not accept the settings for a safe connection");
  // 2: an update counts the rows it found, as in the other databases.
  if (!an_my.m_real_connect(h, a->host, a->user, a->password, a->name, (unsigned)a->port, NULL, 2))
    return an_db_fail(e, AN_DB_LOST, "Could not connect to MySQL: %s (error %u)", an_my.m_error(h), an_my.m_errno(h));
  const char *cipher = an_my.m_get_ssl_cipher(h);
  if (!a->local && (!cipher || !*cipher)) return an_db_fail(e, AN_DB_LOST, "The connection to MySQL is not encrypted, so it was closed");
  // Older servers read `check` in a table but ignore it.
  unsigned long version = an_my.m_get_server_version(h);
  if (version < 80016 || (version >= 100000 && version < 100300)) return an_db_fail(e, AN_DB_FAILED, "This server is too old. MySQL 8.0.16 or MariaDB 10.3 or newer is needed");
  return an_my_exec(db, "set session sql_mode = 'ANSI_QUOTES,PIPES_AS_CONCAT,NO_BACKSLASH_ESCAPES,STRICT_ALL_TABLES,ONLY_FULL_GROUP_BY,"
      "NO_ZERO_DATE,NO_ZERO_IN_DATE,ERROR_FOR_DIVISION_BY_ZERO,NO_ENGINE_SUBSTITUTION'", e)
    && an_my_exec(db, "set session time_zone = '+00:00'", e)
    && an_my_exec(db, "set session transaction isolation level read committed", e);
}

static const an_db_driver an_mysql_driver = {an_my_open, an_my_close, "start transaction", an_my_exec, an_my_query};
