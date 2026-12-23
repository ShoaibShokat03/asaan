// PostgreSQL and MySQL with FALSE client libraries, written here. This tests our side only:
// what we send, how we read answers, errors and freeing. It does NOT prove that a real
// server works.
#include "check.h"

static const an_db_field f[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "name", .type = AN_DB_TEXT}, {.name = "price", .type = AN_DB_DECIMAL, .nullable = true}};
static const an_db_table items = {.name = "items", .count = 3, .fields = f};
static char last_sql[1000];
static int connection_status, open_things; // results and statements that were not freed
static an_db_rows r;

// ---------- libpq ----------

static struct { int status; const char *code, *message, *command, *changed; int columns, rows; unsigned types[8]; const char *cells[8]; } pg;
static char settings[2000], sent[1000];
static int pg_version = 160002, pg_tls = 1;
static const char *pg_exec_answer;

static void *pg_connect(const char *const *k, const char *const *v, int expand) {
  settings[0] = 0;
  CHECK(expand == 0);
  for (; *k; k++, v++) strcat(strcat(strcat(strcat(settings, *k), "="), *v), ";");
  open_things++;
  return &pg;
}
static void pg_finish(void *c) { (void)c; open_things--; }
static int pg_status(const void *c) { (void)c; return connection_status; }
static char *pg_message(const void *c) { (void)c; return "no entry for user, password hunter2\n"; }
static int pg_ssl(void *c) { (void)c; return pg_tls; }
static int pg_lib(void) { return pg_version; }
static int pg_server(const void *c) { (void)c; return 160000; }
static void *pg_notice(void *c, void (*p)(void *, const char *), void *x) { (void)c; (void)p; (void)x; return NULL; }
static bool simple;
static void *pg_exec(void *c, const char *sql) { (void)c; strcpy(last_sql, sql); simple = true; open_things++; return &pg; }
static void *pg_params(void *c, const char *sql, int n, const unsigned *types, const char *const *v, const int *len, const int *raw, int result) {
  (void)c; (void)result;
  simple = false;
  strcpy(last_sql, sql);
  sent[0] = 0;
  for (int i = 0; i < n; i++) sprintf(sent + strlen(sent), "%u:%.*s;", types[i], v[i] ? raw[i] ? len[i] : 99 : 4, v[i] ? v[i] : "NULL");
  open_things++;
  return &pg;
}
static int pg_result(const void *x) { (void)x; return simple ? 1 : pg.status; }
static char *pg_field(const void *x, int k) { (void)x; return (char *)(k == 'C' ? pg.code : k == 'M' ? pg.message : NULL); }
static char *pg_command(void *x) { (void)x; return (char *)(simple ? pg_exec_answer ? pg_exec_answer : "COMMIT" : pg.command); }
static char *pg_changed(void *x) { (void)x; return (char *)pg.changed; }
static int pg_rows(const void *x) { (void)x; return pg.rows; }
static int pg_columns(const void *x) { (void)x; return pg.columns; }
static char *pg_name(const void *x, int i) { static char n[2] = "a"; (void)x; n[0] = (char)('a' + i); return n; }
static unsigned pg_type(const void *x, int i) { (void)x; return pg.types[i]; }
static char *pg_value(const void *x, int row, int i) { (void)x; (void)row; return (char *)(pg.cells[i] ? pg.cells[i] : ""); }
static int pg_length(const void *x, int row, int i) { return (int)strlen(pg_value(x, row, i)); }
static int pg_null(const void *x, int row, int i) { (void)x; (void)row; return !pg.cells[i]; }
static void pg_clear(void *x) { (void)x; open_things--; }

static void postgres(void) {
  an_pg = (__typeof__(an_pg)){pg_connect, pg_finish, pg_status, pg_message, pg_ssl, pg_lib, pg_server, pg_notice, pg_exec, pg_params, pg_result, pg_field, pg_command, pg_changed, pg_rows, pg_columns, pg_name, pg_type, pg_value, pg_length, pg_null, pg_clear};
  an_pg_loaded = true;
  an_db *db = an_db_open(T("postgres://u:pw@db.example.com/app"), NULL, &err);
  CHECK(db && strstr(settings, "sslmode=verify-full;") && strstr(settings, "sslrootcert=system;") && strstr(settings, "host=db.example.com;port=5432;user=u;dbname=app;password=pw;") && !strstr(settings, "hostaddr"));
  an_db_close(db);
  db = an_db_open(T("postgres://u@db.example.com/app?ca=C:/ca.pem"), NULL, &err);
  CHECK(db && strstr(settings, "sslrootcert=C:/ca.pem;"));
  an_db_close(db);
  pg_tls = 0;
  FAILS(an_db_open(T("postgres://u@db.example.com/app"), NULL, &err), AN_DB_LOST); CHECK(has("not encrypted"));
  pg_version = 150000;
  FAILS(an_db_open(T("postgres://u@db.example.com/app"), NULL, &err), AN_DB_BAD_USE); CHECK(has("?ca="));
  connection_status = 1;
  FAILS(an_db_open(T("postgres://u:hunter2@localhost/app"), NULL, &err), AN_DB_LOST); CHECK(!has("hunter2") && has("hidden"));
  connection_status = 0;
  db = an_db_open(T("postgres://u@localhost/app"), NULL, &err);
  CHECK(db && strstr(settings, "sslmode=prefer;hostaddr=127.0.0.1;"));
  if (!db) return;

  __typeof__(pg) id = {.status = 2, .command = "INSERT 0 1", .changed = "1", .columns = 1, .rows = 1, .types = {20}, .cells = {"42"}};
  pg = id;
  WORKS(an_db_insert(db, &items, 2, (int[]){1, 2}, (an_db_value[]){V("'; drop table x; --"), an_db_decimal(D("9.99"))}, &r, &err));
  CHECK(!strcmp(last_sql, "insert into \"items\" (\"name\", \"price\") values ( $1 , $2 ) returning \"id\"") && !strcmp(sent, "25:'; drop table x; --;1700:9.99;"));
  CHECK(r.cells && r.cells[0].i == 42 && r.cells[2].d == D("9.99"));
  an_db_rows_free(&r);
  pg = (__typeof__(pg)){.status = 2, .command = "SELECT 1", .changed = "1", .columns = 8, .rows = 1, .types = {16, 23, 701, 1700, 17, 25, 1700, 20}, .cells = {"t", "-7", "0.1", "3.33333333333333333", "\\x00ff", "h\xC3\xA9", "NaN", NULL}};
  WORKS(an_db_one(db, Q("select {}, {}, {}, {}", an_db_null(), an_db_bool(true), an_db_float(0.1), an_db_bytes(T("ab"))), &r, &err));
  CHECK(!strcmp(sent, "0:NULL;16:t;701:0.10000000000000001;17:ab;"));
  CHECK(r.cells[0].b && r.cells[1].i == -7 && r.cells[2].f == 0.1 && r.cells[3].d == D("3.333333333333") && r.cells[4].s->len == 2 && r.cells[4].s->data[1] == '\xFF' && is(r.cells[5].s, "h\xC3\xA9") && an_db_is_null(&r, 0, 7));
  an_dec d;
  FAILS(an_db_read_decimal(&r, 0, 6, &d, &err), AN_DB_BAD_USE); // NaN
  an_db_rows_free(&r);
  int64_t changed;
  pg.status = 1; pg.command = "UPDATE 3"; pg.changed = "3";
  WORKS(an_db_run(db, Q("update x set a = 1"), &changed, &err)); CHECK(changed == 3);

  static const struct { const char *code; an_db_problem kind; } errors[] = {{"23505", AN_DB_UNIQUE}, {"23503", AN_DB_REFERENCE}, {"23502", AN_DB_REQUIRED}, {"23514", AN_DB_REFUSED}, {"40P01", AN_DB_BUSY}, {"22P02", AN_DB_FAILED}, {"42601", AN_DB_FAILED}};
  for (size_t i = 0; i < sizeof errors / sizeof *errors; i++) {
    pg.status = 7; pg.code = errors[i].code; pg.message = i < 6 ? "secret value" : "syntax error";
    FAILS(an_db_run(db, Q("select 1"), NULL, &err), errors[i].kind); CHECK(!has("secret value"));
  }
  WORKS(an_db_begin(db, &err));
  pg_exec_answer = "ROLLBACK";
  FAILS(an_db_commit(db, &err), AN_DB_FAILED); CHECK(has("did not save"));
  pg_exec_answer = NULL;
  connection_status = 1;
  FAILS(an_db_run(db, Q("select 1"), NULL, &err), AN_DB_LOST);
  connection_status = 0;
  FAILS(an_db_run(db, Q("select 1"), NULL, &err), AN_DB_LOST); // it stays unusable
  an_db_close(db);
  clear();
  CHECK(open_things == 0);
}

// ---------- MySQL ----------

static unsigned my_code, my_options_seen;
static const char *my_cipher;
static an_my_bind *my_out;
static int my_row, my_verify, my_enforce, my_mode;
static bool my_has_rows;
static char my_name[] = "x";
static an_my_field my_fields[7] = {{.name = my_name, .type = 8}, {.name = my_name, .type = 8, .flags = 32}, {.name = my_name, .type = 246, .charsetnr = 63}, {.name = my_name, .type = 253, .charsetnr = 45}, {.name = my_name, .type = 252, .charsetnr = 63}, {.name = my_name, .type = 5}, {.name = my_name, .type = 253, .charsetnr = 45}};
static const char *const my_text[7] = {NULL, NULL, "-12.500000000000", "it's", "\xFF\x01", NULL, ""};

static void *my_init(void *x) { (void)x; open_things++; return &my_code; }
static int my_options(void *h, int k, const void *v) {
  (void)h; my_options_seen++;
  if (k == 38) my_enforce = *(const char *)v;
  if (k == 21 && an_my_is_mariadb) my_verify = *(const char *)v;
  if (k == 35) my_mode = *(const int *)v;
  return 0;
}
static void *my_connect(void *h, const char *a, const char *b, const char *c, const char *d, unsigned p, const char *s, unsigned long flags) { (void)a; (void)b; (void)c; (void)d; (void)p; (void)s; CHECK(flags == 2); return h; }
static void my_close(void *h) { (void)h; open_things--; }
static unsigned long my_client(void) { return 30308; }
static unsigned long my_server(void *h) { (void)h; return 101100; }
static const char *my_get_cipher(void *h) { (void)h; return my_cipher; }
static unsigned my_errno(void *h) { (void)h; return my_code; }
static const char *my_error(void *h) { (void)h; return my_code == 1064 ? "syntax" : "secret value"; }
static int my_query(void *h, const char *q, unsigned long n) { (void)h; (void)n; strcpy(last_sql, q); return 0; }
static unsigned my_num(void *m) { (void)m; return 7; }
static an_my_field *my_get_fields(void *m) { (void)m; return my_fields; }
static void my_free(void *m) { (void)m; open_things--; }
static int my_prepare(void *s, const char *q, unsigned long n) { (void)s; (void)n; strcpy(last_sql, q); return 0; }
static unsigned long my_params(void *s) { unsigned long n = 0; (void)s; for (char *p = last_sql; *p; p++) n += *p == '?'; return n; }
static char my_bind(void *s, an_my_bind *b) {
  (void)s; sent[0] = 0;
  for (unsigned long i = 0; i < my_params(NULL); i++) {
    if (b[i].buffer_type == 8) sprintf(sent + strlen(sent), "8:%lld;", *(long long *)b[i].buffer);
    else sprintf(sent + strlen(sent), "%d:%.*s;", b[i].buffer_type, (int)*b[i].length, b[i].buffer_type == 6 ? "" : (char *)b[i].buffer);
  }
  return 0;
}
static int my_execute(void *s) { (void)s; my_row = 0; return my_code != 0; }
static void *my_meta(void *s) { (void)s; if (!my_has_rows) return NULL; open_things++; return &my_row; }
static char my_bind_out(void *s, an_my_bind *b) { (void)s; static an_my_bind keep[7]; memcpy(keep, b, sizeof keep); my_out = keep; return 0; }
static int my_fetch(void *s) {
  (void)s;
  if (my_row++) return 100;
  *(int64_t *)my_out[0].buffer = -5;
  *(uint64_t *)my_out[1].buffer = UINT64_MAX;
  *(double *)my_out[5].buffer = 0.25;
  for (int i = 0; i < 7; i++) if (my_text[i]) *my_out[i].length = (unsigned long)strlen(my_text[i]);
  return 101;
}
static int my_fetch_one(void *s, an_my_bind *b, unsigned c, unsigned long at) { (void)s; (void)at; *b->length = (unsigned long)strlen(my_text[c]); CHECK(b->buffer_length == *b->length); memcpy(b->buffer, my_text[c], b->buffer_length); return 0; }
static char my_done(void *s) { (void)s; return 0; }
static int my_next(void *s) { (void)s; return -1; }
static uint64_t my_affected(void *s) { (void)s; return 3; }
static uint64_t my_insert_id(void *s) { (void)s; return 77; }
static char my_stmt_close(void *s) { (void)s; open_things--; return 0; }

static void mysql(void) {
  an_my = (__typeof__(an_my)){my_init, my_options, my_connect, my_close, my_client, my_server, my_get_cipher, my_errno, my_error, my_query, my_num, my_get_fields, my_free,
    my_init, my_prepare, my_params, my_bind, my_execute, my_meta, my_bind_out, my_fetch, my_fetch_one, my_done, my_next, my_affected, my_insert_id, my_errno, my_error, my_stmt_close};
  an_my_loaded = an_my_is_mariadb = true;
  FAILS(an_db_open(T("mysql://u@db.example.com/app"), NULL, &err), AN_DB_LOST); CHECK(has("not encrypted") && my_enforce == 1 && my_verify == 1);
  my_cipher = "TLS_AES_256_GCM_SHA384";
  an_db *db = an_db_open(T("mysql://u@db.example.com/app"), NULL, &err);
  CHECK(db); an_db_close(db);
  an_my_is_mariadb = false;
  FAILS(an_db_open(T("mysql://u@db.example.com/app"), NULL, &err), AN_DB_BAD_USE); CHECK(has("?ca="));
  db = an_db_open(T("mysql://u@db.example.com/app?ca=C:/ca.pem"), NULL, &err);
  CHECK(db && my_mode == 5); an_db_close(db);
  my_cipher = NULL;
  db = an_db_open(T("mysql://u@localhost/app"), NULL, &err);
  CHECK(db && my_mode == 2);
  if (!db) return;

  WORKS(an_db_insert(db, &items, 2, (int[]){1, 2}, (an_db_value[]){V("'; drop table x; --"), an_db_decimal(D("9.99"))}, &r, &err));
  CHECK(!strcmp(last_sql, "insert into `items` (`name`, `price`) values ( ? , ? )") && !strcmp(sent, "254:'; drop table x; --;246:9.99;"));
  CHECK(r.cells && r.cells[0].i == 77);
  an_db_rows_free(&r);
  my_has_rows = true;
  WORKS(an_db_one(db, Q("select {}, {}", an_db_int(-9), an_db_null()), &r, &err));
  CHECK(!strcmp(sent, "8:-9;6:;"));
  CHECK(r.cells[0].i == -5 && r.cells[1].type == AN_DB_DECIMAL && r.cells[1].d == (an_dec)UINT64_MAX * AN_ONE && r.cells[2].d == D("-12.5") && is(r.cells[3].s, "it's")
    && r.cells[4].type == AN_DB_BYTES && r.cells[4].s->len == 2 && r.cells[5].f == 0.25 && is(r.cells[6].s, ""));
  int64_t i;
  FAILS(an_db_read_int(&r, 0, 1, &i, &err), AN_DB_BAD_USE); // too big for int, so an error and not a wrong number
  an_db_rows_free(&r);
  my_has_rows = false;
  WORKS(an_db_begin(db, &err)); CHECK(!strcmp(last_sql, "start transaction"));
  FAILS(an_db_run(db, Q("drop table x"), NULL, &err), AN_DB_BAD_USE); CHECK(has("cannot undo"));
  WORKS(an_db_rollback(db, &err));
  static const struct { unsigned code; an_db_problem kind; } errors[] = {{1062, AN_DB_UNIQUE}, {1452, AN_DB_REFERENCE}, {1048, AN_DB_REQUIRED}, {1406, AN_DB_REFUSED}, {1213, AN_DB_BUSY}, {1366, AN_DB_FAILED}, {1064, AN_DB_FAILED}, {2013, AN_DB_LOST}};
  for (size_t k = 0; k < sizeof errors / sizeof *errors; k++) {
    my_code = errors[k].code;
    FAILS(an_db_run(db, Q("select 1"), NULL, &err), errors[k].kind); CHECK(!has("secret value"));
  }
  my_code = 0;
  FAILS(an_db_run(db, Q("select 1"), NULL, &err), AN_DB_LOST);
  an_db_close(db);
  clear();
  CHECK(open_things == 0);
}

int main(void) {
  an_start("fake.c");
  postgres();
  mysql();
  return finish("fake PostgreSQL and MySQL (not real servers)");
}
