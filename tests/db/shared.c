// Everything that needs no database: the address, the command text, table SQL and numbers.
#include "check.h"

static an_db_address a;
static bool parse(const char *url) { clear(); return an_db_parse_address(T(url), NULL, &a, &err); }

static void addresses(void) {
  CHECK(parse("sqlite:app.db") && a.kind == AN_DB_SQLITE && !strcmp(a.path, "app.db"));
  CHECK(parse("postgres://ali@db.example.com/app") && a.kind == AN_DB_POSTGRES && a.port == 5432 && !a.local && !strcmp(a.host, "db.example.com") && !strcmp(a.name, "app"));
  CHECK(parse("mysql://ali@localhost:3307/app") && a.kind == AN_DB_MYSQL && a.port == 3307 && a.local);
  CHECK(parse("postgresql://a%40b:p%3Aw%2F%40@[::1]:99/my%20db?ca=C:/x/ca.pem") && !strcmp(a.user, "a@b") && !strcmp(a.password, "p:w/@") && !strcmp(a.host, "::1") && a.local && a.port == 99 && !strcmp(a.name, "my db") && !strcmp(a.ca, "C:/x/ca.pem"));
  CHECK(parse("mysql://u@127.0.0.1/app") && a.local);
  // Not this computer, whatever they look like.
  CHECK(parse("mysql://u@localhost.evil.com/app") && !a.local);
  CHECK(parse("mysql://u@127.0.0.10/app") && !a.local);
  static const char *const bad[] = {"", "sqlite:", "sqlite://app.db", "app.db", "oracle://hunter2@h/d", "postgres:", "postgres://", "postgres://h/d", "postgres://@h/d",
    "postgres://:hunter2@h/d", "postgres://u:hunter2@/d", "postgres://u:hunter2@h", "postgres://u:hunter2@h/", "postgres://u:hunter2@h:0/d", "postgres://u:hunter2@h:65536/d",
    "postgres://u:hunter2@h:/d", "postgres://u:hunter2@h:99999999999/d", "postgres://u:hunter2@@h/d", "postgres://u:hunter2/x@h/d", "postgres://u:hunter2#x@h/d",
    "postgres://u:hunter2%@h/d", "postgres://u:hunter2%zz@h/d", "postgres://u:hunter2%00@h/d", "postgres://u:hunter2@localhost,evil.com/d", "postgres://u:hunter2@%2Ftmp/d",
    "postgres://u:hunter2@h/d?sslmode=disable", "postgres://u:hunter2@h/d?ca=x&sslmode=disable", "postgres://u:hunter2@h/d?ca=", "postgres://u:hunter2@h/d/e", "postgres://u:hunter2@[::1/d", "postgres://u:hunter2@[::1]x/d"};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    bool ok = parse(bad[i]);
    if (ok) printf("  accepted: %s\n", bad[i]);
    CHECK(!ok && err.kind == AN_DB_BAD_USE && !has("hunter2"));
  }
  clear();
  CHECK(!an_db_parse_address(T("mysql://u:one@h/d"), T("two"), &a, &err) && has("twice"));
  clear();
  CHECK(an_db_parse_address(T("mysql://u@h/d"), T("p@ss/w%rd"), &a, &err) && !strcmp(a.password, "p@ss/w%rd"));
}

static an_str *build(an_db_kind kind, const an_query *q) {
  char word[16];
  clear();
  an_str *s = an_db_sql(kind, q, word, &err);
  return s ? add(s) : NULL;
}

static void commands(void) {
  CHECK(is(build(AN_DB_SQLITE, Q("select * from t where a = {} and b = {}", an_db_int(1), V("x"))), "select * from t where a =  ?  and b =  ? "));
  CHECK(is(build(AN_DB_POSTGRES, Q("select * from t where a = {} and b = {}", an_db_int(1), V("x"))), "select * from t where a =  $1  and b =  $2 "));
  CHECK(is(build(AN_DB_POSTGRES, Q("select {}5", an_db_int(1))), "select  $1 5"));
  an_str *s = build(AN_DB_MYSQL, Q("select {}", V("'; drop table users; --")));
  CHECK(s && !strstr(s->data, "drop"));
  CHECK(build(AN_DB_SQLITE, Q("(select 'it''s; -- fine', \"a;b\" /* ; */) -- end;")));
  CHECK(build(AN_DB_SQLITE, Q("select 1 ; -- end")));
  CHECK(!build(AN_DB_SQLITE, Q("select 1; delete from users")) && has("Only one command"));
  CHECK(!build(AN_DB_SQLITE, Q("select 1; {}", an_db_int(1))) && has("Only one command"));
  CHECK(!build(AN_DB_SQLITE, Q("select '%{}%'", V("x"))) && has("quotes"));
  CHECK(!build(AN_DB_SQLITE, Q("select 1 -- {}", V("x"))) && has("comment"));
  CHECK(!build(AN_DB_SQLITE, Q("select 'a")) && has("not closed"));
  CHECK(!build(AN_DB_SQLITE, Q("  /* nothing */ ")) && has("empty"));
  an_query only = *Q("select 1");
  only.only = 1 + AN_DB_POSTGRES;
  CHECK(build(AN_DB_POSTGRES, &only));
  CHECK(!build(AN_DB_SQLITE, &only) && has("another database"));
}

static void tables(void) {
  static const an_db_field f[] = {
    {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "email", .type = AN_DB_TEXT, .unique = true, .max = 255},
    {.name = "user_id", .type = AN_DB_INT, .references = "users"}, {.name = "price", .type = AN_DB_DECIMAL, .nullable = true},
    {.name = "done", .type = AN_DB_BOOL}, {.name = "order", .type = AN_DB_FLOAT}, {.name = "a\"b`c", .type = AN_DB_TEXT, .max = 5000}, {.name = "photo", .type = AN_DB_BYTES}};
  an_db_table t = {.name = "notes", .count = 8, .fields = f};
  static const char *const want[3] = {
    "create table \"notes\" (\n  \"id\" integer primary key autoincrement,\n  \"email\" text not null unique check (length(\"email\") <= 255),\n  \"user_id\" integer not null,\n"
    "  \"price\" text collate an_decimal,\n  \"done\" integer not null check (\"done\" in (0, 1)),\n  \"order\" real not null,\n  \"a\"\"b`c\" text not null check (length(\"a\"\"b`c\") <= 5000),\n"
    "  \"photo\" blob not null,\n  foreign key (\"user_id\") references \"users\" (\"id\")\n)",
    "create table `notes` (\n  `id` bigint not null auto_increment primary key,\n  `email` varchar(255) character set utf8mb4 collate utf8mb4_bin not null unique,\n  `user_id` bigint not null,\n"
    "  `price` decimal(39,12),\n  `done` boolean not null,\n  `order` double not null,\n  `a\"b``c` longtext character set utf8mb4 collate utf8mb4_bin not null check (char_length(`a\"b``c`) <= 5000),\n"
    "  `photo` longblob not null,\n  foreign key (`user_id`) references `users` (`id`)\n) engine=InnoDB default character set utf8mb4 collate utf8mb4_bin",
    "create table \"notes\" (\n  \"id\" bigint generated always as identity primary key,\n  \"email\" text not null unique check (char_length(\"email\") <= 255),\n  \"user_id\" bigint not null,\n"
    "  \"price\" numeric(39,12),\n  \"done\" boolean not null,\n  \"order\" double precision not null,\n  \"a\"\"b`c\" text not null check (char_length(\"a\"\"b`c\") <= 5000),\n"
    "  \"photo\" bytea not null,\n  foreign key (\"user_id\") references \"users\" (\"id\")\n)"};
  for (int k = 0; k < 3; k++) {
    an_str *s = an_db_table_sql((an_db_kind)k, &t, &err);
    CHECK(s && is(s, want[k]));
    if (s && !is(s, want[k])) printf("%s\n", s->data);
    if (s) add(s);
  }
  static const struct { an_db_field f; const char *say; } bad[] = {
    {{.name = "", .type = AN_DB_INT}, "1 to 63"}, {{.name = "a\nb", .type = AN_DB_INT}, "not allowed"}, {{.name = "ID", .type = AN_DB_INT}, "two fields"},
    {{.name = "x", .type = AN_DB_TEXT, .unique = true}, "needs a `max`"}, {{.name = "x", .type = AN_DB_INT, .max = 5}, "`max`"}, {{.name = "x", .type = AN_DB_TEXT, .references = "users"}, "must be an `int`"},
    {{.name = "x", .type = AN_DB_INT, .automatic = true}, "two `auto`"}, {{.name = "x"}, "no type"}, {{.name = "sqlite_x", .type = AN_DB_INT}, "sqlite_"}};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) {
    clear();
    an_db_field two[] = {f[0], bad[i].f};
    CHECK(!an_db_table_sql(AN_DB_MYSQL, &(an_db_table){.name = "t", .count = 2, .fields = two}, &err) && has(bad[i].say));
  }
  clear();
  CHECK(!an_db_table_sql(AN_DB_MYSQL, &(an_db_table){.name = "t", .count = 1, .fields = f + 1}, &err) && has("needs one `auto`"));
  clear();
}

static bool reads_as(const char *text, bool round, const char *want) {
  an_dec d;
  if (!an_db_parse_dec(text, (int64_t)strlen(text), round, &d)) return !want;
  return want && is(add(an_text_dec(d)), want);
}

static void decimals(void) {
  CHECK(reads_as("12.50", false, "12.5"));
  CHECK(reads_as("-0.000000000001", false, "-0.000000000001"));
  CHECK(reads_as("170141183460469231731687303.715884105727", false, "170141183460469231731687303.715884105727"));
  CHECK(reads_as("170141183460469231731687303.715884105728", false, NULL));
  CHECK(reads_as("1.0000000000000", false, "1"));
  CHECK(reads_as("1.0000000000001", false, NULL));
  CHECK(reads_as("3.3333333333333333", true, "3.333333333333"));
  CHECK(reads_as("0.0000000000005", true, "0"));       // exact half goes to the even digit
  CHECK(reads_as("0.0000000000015", true, "0.000000000002"));
  CHECK(reads_as("0.00000000000050001", true, "0.000000000001"));
  CHECK(reads_as("0.0000000000025", true, "0.000000000002"));
  static const char *const bad[] = {"", "-", ".", "1e5", "NaN", "Infinity", "1.2.3", " 1", "1 ", "--1", "99999999999999999999999999999999999999999999"};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(reads_as(bad[i], true, NULL));
  CHECK(!an_db_utf8("\xC0\x80", 2) && !an_db_utf8("\xED\xA0\x80", 3) && !an_db_utf8("\xF4\x90\x80\x80", 4) && !an_db_utf8("\xE2\x82", 2) && an_db_utf8("\xF0\x9F\x98\x80", 4));
}

// Random input must never crash. This program is built with overflow checks on.
static void random_input(void) {
  static const char letters[] = "postgres://u:p@h:1/d?ca=%40[]'\"`-*/;.0123 \n\\\xE2\x82\xAC\xFF";
  uint32_t seed = 12345;
  for (int round = 0; round < 200000; round++) {
    char b[64];
    int n = 0, start = round % 3;
    if (start == 1) n = (int)strlen(strcpy(b, "postgres://"));
    if (start == 2) n = (int)strlen(strcpy(b, "mysql://u:p@"));
    int len = n + (int)((seed >> 8) % 40);
    for (; n < len; n++) { seed = seed * 1664525 + 1013904223; b[n] = letters[(seed >> 16) % (sizeof letters)]; }
    seed = seed * 1664525 + 1013904223;
    an_str *s = an_db_copy(b, n);
    an_db_parse_address(s, NULL, &a, &err);
    an_dec d;
    an_db_parse_dec(b, n, round & 1, &d);
    char word[16];
    an_str *sql = an_db_sql(AN_DB_POSTGRES, &(an_query){1, (an_str *[]){s, s}, (an_db_value[]){{0}}, 0}, word, &err);
    if (sql) an_release(sql);
    an_release(s);
  }
  clear();
  CHECK(true);
}

static void missing_libraries(void) {
  _wputenv(L"AN_LIBPQ=");
  _wputenv(L"AN_LIBMYSQL=");
  FAILS(an_db_open(T("postgres://u:hunter2@h/d"), NULL, &err), AN_DB_BAD_USE);
  CHECK(has("libpq.dll") && has("AN_LIBPQ") && !has("hunter2"));
  FAILS(an_db_open(T("mysql://u:hunter2@h/d"), NULL, &err), AN_DB_BAD_USE);
  CHECK(has("libmariadb.dll") && !has("hunter2"));
  _wputenv(L"AN_LIBPQ=libpq.dll");
  CHECK(!an_db_open(T("postgres://u@h/d"), NULL, &err) && has("full path"));
  _wputenv(L"AN_LIBPQ=C:\\nothing\\libpq.dll");
  CHECK(!an_db_open(T("postgres://u@h/d"), NULL, &err) && has("could not be loaded"));
  // A library that is not libpq.
  _wputenv(L"AN_LIBPQ=C:\\Windows\\System32\\winsqlite3.dll");
  CHECK(!an_db_open(T("postgres://u@h/d"), NULL, &err) && has("PQ"));
  _wputenv(L"AN_LIBPQ=");
}

// A real libpq, if the computer has one. No server is needed: port 1 is closed.
static void real_libpq(void) {
  const wchar_t *path = _wgetenv(L"AN_TEST_LIBPQ");
  if (!path || !*path) { printf("skip  no libpq.dll to load\n"); return; }
  wchar_t setting[600];
  if (wcslen(path) > 500) return;
  wcscpy(wcscpy(setting, L"AN_LIBPQ=") + 9, path);
  _wputenv(setting);
  FAILS(an_db_open(T("postgres://u:hunter2@127.0.0.1:1/d"), NULL, &err), AN_DB_LOST);
  CHECK(an_pg_loaded && !has("hunter2"));
  if (an_pg_loaded) printf("libpq %d loaded, and answered: %.*s\n", an_pg.PQlibVersion(), (int)err.message->len, err.message->data);
  clear();
}

int main(void) {
  an_start("shared.c");
  addresses(); commands(); tables(); decimals(); random_input(); missing_libraries(); real_libpq();
  return finish("shared");
}
