// The real SQLite in Windows. Usage: sqlite.exe FOLDER
#define AN_DB_MAX_ROWS 1000
#define AN_DB_MAX_RESULT (8 << 20)
#include "check.h"

static const an_db_field user_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "email", .type = AN_DB_TEXT, .unique = true, .max = 255},
  {.name = "password_hash", .type = AN_DB_TEXT}, {.name = "age", .type = AN_DB_INT, .nullable = true}, {.name = "score", .type = AN_DB_FLOAT, .nullable = true},
  {.name = "balance", .type = AN_DB_DECIMAL, .nullable = true}, {.name = "active", .type = AN_DB_BOOL, .nullable = true}, {.name = "photo", .type = AN_DB_BYTES, .nullable = true}};
static const an_db_table users = {.name = "users", .count = 8, .fields = user_fields};
static const an_db_field note_fields[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "user_id", .type = AN_DB_INT, .references = "users"}, {.name = "text", .type = AN_DB_TEXT}};
static const an_db_table notes = {.name = "notes", .count = 3, .fields = note_fields};
static const an_db_field odd_fields[] = {{.name = "select", .type = AN_DB_INT, .automatic = true}, {.name = "a\"b; drop table users; --", .type = AN_DB_TEXT}, {.name = "naïve ação", .type = AN_DB_DECIMAL, .unique = true}};
static const an_db_table odd = {.name = "order \"x\" ' ` ;", .count = 3, .fields = odd_fields};
static const an_db_field only_id[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}};

static an_db *db;
static an_db_rows r;
static char folder[512];

static an_str *path_url(const char *file) { char b[700]; snprintf(b, sizeof b, "sqlite:%s\\%s", folder, file); return T(b); }
static void done(void) { an_db_rows_free(&r); clear(); }

static bool create(const an_db_table *t) {
  an_str *sql = an_db_table_sql(AN_DB_SQLITE, t, &err);
  if (!sql) return false;
  an_query q = {0, &sql, NULL, 0};
  bool ok = an_db_run(db, &q, NULL, &err);
  an_release(sql);
  return ok;
}

static bool add_user(const char *email) { return an_db_insert(db, &users, 2, (int[]){1, 2}, (an_db_value[]){V(email), V("hash")}, NULL, &err); }

static int64_t count(const char *sql) {
  an_db_rows n;
  int64_t out = -1;
  if (an_db_one(db, Q(sql), &n, &err) && n.count == 1) an_db_read_int(&n, 0, 0, &out, &err);
  an_db_rows_free(&n);
  return out;
}

static void every_type(void) {
  an_str *photo = add(an_db_copy("\0\xFF'\n\0", 5));
  an_db_value v[] = {V("ali@example.com"), V("hash"), an_db_int(INT64_MIN), an_db_float(0.1), an_db_decimal(D("170141183460469231731687303.715884105727")), an_db_bool(true), an_db_bytes(photo)};
  WORKS(an_db_insert(db, &users, 7, (int[]){1, 2, 3, 4, 5, 6, 7}, v, &r, &err));
  CHECK(r.count == 1 && r.columns == 8 && r.cells[0].i == 1 && an_db_column(&r, "password_hash") == 2);
  done();
  WORKS(an_db_one(db, Q("select * from users where email = {}", V("ali@example.com")), &r, &err));
  int64_t i = 0; double f = 0; an_dec d = 0; bool b = false; an_str *s = NULL;
  WORKS(an_db_read_int(&r, 0, an_db_column(&r, "age"), &i, &err)); CHECK(i == INT64_MIN);
  WORKS(an_db_read_float(&r, 0, 4, &f, &err)); CHECK(f == 0.1);
  WORKS(an_db_read_decimal(&r, 0, 5, &d, &err)); CHECK(d == D("170141183460469231731687303.715884105727"));
  WORKS(an_db_read_bool(&r, 0, 6, &b, &err)); CHECK(b);
  WORKS(an_db_read_bytes(&r, 0, 7, &s, &err)); CHECK(s && an_same(s, photo));
  if (s) an_release(s);
  FAILS(an_db_read_int(&r, 0, 1, &i, &err), AN_DB_BAD_USE); CHECK(has("`email` is string"));
  FAILS(an_db_read_int(&r, 0, an_db_column(&r, "nothing"), &i, &err), AN_DB_BAD_USE);
  FAILS(an_db_read_int(&r, 1, 0, &i, &err), AN_DB_BAD_USE);
  done();
  // Nulls, and a row that is not there.
  WORKS(an_db_insert(db, &users, 3, (int[]){2, 1, 3}, (an_db_value[]){V("h"), V("null@x"), an_db_null()}, &r, &err));
  CHECK(an_db_is_null(&r, 0, 3) && r.cells[0].i == 2);
  FAILS(an_db_read_int(&r, 0, 3, &i, &err), AN_DB_BAD_USE); CHECK(has("null"));
  done();
  CHECK(count("select count(*) from users where age is null and balance is null and photo is null") == 1);
  WORKS(an_db_one(db, Q("select * from users where id = {}", an_db_int(999)), &r, &err)); CHECK(r.count == 0);
  done();
}

static void injection(void) {
  static const char *const attacks[] = {"'; drop table users; --", "' or '1'='1", "\" or \"\"=\"", "x'); delete from users; --", "\\'; drop table users; #", "?1 $1 :a @b", "%_", "/*", "\xE2\x80\x99 or 1=1", ""};
  int64_t before = count("select count(*) from users");
  int n = sizeof attacks / sizeof *attacks;
  for (int i = 0; i < n; i++) {
    WORKS(an_db_insert(db, &notes, 2, (int[]){1, 2}, (an_db_value[]){an_db_int(1), V(attacks[i])}, NULL, &err));
    WORKS(an_db_all(db, Q("select text from notes where text = {}", V(attacks[i])), &r, &err));
    CHECK(r.count == 1 && is(r.cells[0].s, attacks[i]));
    done();
    WORKS(an_db_all(db, Q("select id from users where email = {}", V(attacks[i])), &r, &err)); CHECK(r.count == 0);
    done();
  }
  CHECK(count("select count(*) from users") == before && count("select count(*) from notes") == n);
  FAILS(an_db_run(db, Q("select 1; drop table users"), NULL, &err), AN_DB_BAD_USE);
  FAILS(an_db_run(db, Q("select ?"), NULL, &err), AN_DB_BAD_USE);
  FAILS(an_db_run(db, Q("begin"), NULL, &err), AN_DB_BAD_USE);
  // "x" must be a name. Old SQLite rules would read it as text.
  FAILS(an_db_all(db, Q("select id from users where email = \"nobody\""), &r, &err), AN_DB_FAILED);
  clear();
}

static void names_and_text(void) {
  WORKS(create(&odd));
  WORKS(an_db_insert(db, &odd, 2, (int[]){1, 2}, (an_db_value[]){V("hello"), an_db_decimal(D("1.5"))}, &r, &err));
  CHECK(an_db_column(&r, "a\"b; drop table users; --") == 1 && is(r.cells[1].s, "hello"));
  done();
  // The same number written in another way is still the same number.
  FAILS(an_db_run(db, Q("insert into \"order \"\"x\"\" ' ` ;\" (\"a\"\"b; drop table users; --\", \"naïve ação\") values ('x', '1.50')"), NULL, &err), AN_DB_UNIQUE);
  static const an_db_table empty = {.name = "empty", .count = 1, .fields = only_id};
  WORKS(create(&empty));
  WORKS(an_db_insert(db, &empty, 0, NULL, NULL, &r, &err)); CHECK(r.cells && r.cells[0].i == 1);
  done();

  int64_t len = 5 << 20;
  an_str *big = add(an_new_text(len));
  for (int64_t i = 0; i < len; i++) big->data[i] = (char)('a' + i % 26);
  WORKS(an_db_insert(db, &notes, 2, (int[]){1, 2}, (an_db_value[]){an_db_int(1), an_db_text(big)}, NULL, &err));
  WORKS(an_db_one(db, Q("select text from notes where length(text) > 1000000"), &r, &err));
  CHECK(r.count == 1 && an_same(r.cells[0].s, big));
  done();
  FAILS(an_db_all(db, Q("select a.text, b.text from notes a, notes b where length(a.text) > 1000000 and length(b.text) > 1000000"), &r, &err), AN_DB_BAD_USE); CHECK(has("bigger than 8 MB"));
  WORKS(an_db_run(db, Q("delete from notes where length(text) > 1000000"), NULL, &err));

  char email[300];
  memset(email, 'e', 256); email[256] = 0;
  FAILS(add_user(email), AN_DB_REFUSED); CHECK(has("at most 255"));
  FAILS(an_db_run(db, Q("update users set email = {} where id = 2", V(email)), NULL, &err), AN_DB_REFUSED);
  strcpy(email, ""); for (int i = 0; i < 100; i++) strcat(email, "é"); // 100 letters, 200 bytes
  WORKS(add_user(email));
  FAILS(an_db_insert(db, &notes, 2, (int[]){1, 2}, (an_db_value[]){an_db_int(1), an_db_text(add(an_db_copy("a\0b", 3)))}, NULL, &err), AN_DB_REFUSED);
  FAILS(an_db_insert(db, &notes, 2, (int[]){1, 2}, (an_db_value[]){an_db_int(1), V("\xFF")}, NULL, &err), AN_DB_REFUSED);
  FAILS(an_db_run(db, Q("select {}", an_db_float(strtod("nan", NULL))), NULL, &err), AN_DB_BAD_USE);
  WORKS(an_db_one(db, Q("select cast(x'ff41' as text)"), &r, &err)); // bad text put there by another program
  an_str *s = NULL;
  FAILS(an_db_read_text(&r, 0, 0, &s, &err), AN_DB_FAILED);
  done();
}

static void decimals(void) {
  static const an_db_field f[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "price", .type = AN_DB_DECIMAL, .nullable = true}};
  static const an_db_table items = {.name = "items", .count = 2, .fields = f};
  WORKS(create(&items));
  static const char *const in[] = {"10", "9.5", "-3", "0.1", "0.2", "100000000000000000000.000000000001", "-20.25", "100000000000000000000"};
  static const char *const sorted[] = {"-20.25", "-3", "0.1", "0.2", "9.5", "10", "100000000000000000000", "100000000000000000000.000000000001"};
  for (int i = 0; i < 8; i++) WORKS(an_db_insert(db, &items, 1, (int[]){1}, (an_db_value[]){an_db_decimal(D(in[i]))}, NULL, &err));
  WORKS(an_db_all(db, Q("select price from items order by price"), &r, &err));
  CHECK(r.count == 8);
  for (int i = 0; i < r.count; i++) CHECK(is(r.cells[i].s, sorted[i]));
  done();
  an_dec d = 0;
  WORKS(an_db_one(db, Q("select max(price), min(price) from items where price < {}", an_db_decimal(D("100000000000000000000"))), &r, &err));
  WORKS(an_db_read_decimal(&r, 0, 0, &d, &err)); CHECK(d == D("10"));
  WORKS(an_db_read_decimal(&r, 0, 1, &d, &err)); CHECK(d == D("-20.25"));
  done();
  CHECK(count("select count(*) from items where price > 9") == 4 && count("select count(*) from items where price = 10.0") == 1);
  CHECK(count("select count(*) from items where price between 0.1 and 0.2") == 2);
  // SQLite's own sum is a float, so it is refused. decimal_sum is exact.
  WORKS(an_db_one(db, Q("select sum(price), decimal_sum(price) from items"), &r, &err));
  FAILS(an_db_read_decimal(&r, 0, 0, &d, &err), AN_DB_BAD_USE); CHECK(has("not an exact decimal"));
  WORKS(an_db_read_decimal(&r, 0, 1, &d, &err)); CHECK(d == D("199999999999999999996.550000000001"));
  done();
  WORKS(an_db_one(db, Q("select decimal_sum(price) from items where id < 0"), &r, &err)); CHECK(an_db_is_null(&r, 0, 0));
  done();
  FAILS(an_db_one(db, Q("select decimal_sum(email) from users"), &r, &err), AN_DB_FAILED); CHECK(has("not a decimal"));
  WORKS(an_db_run(db, Q("update items set price = {} where id < 3", an_db_decimal(D("170141183460469231731687303"))), NULL, &err));
  FAILS(an_db_one(db, Q("select decimal_sum(price) from items"), &r, &err), AN_DB_FAILED); CHECK(has("too big"));
}

static void problems(void) {
  FAILS(add_user("ali@example.com"), AN_DB_UNIQUE); CHECK(!has("ali@"));
  FAILS(an_db_insert(db, &notes, 2, (int[]){1, 2}, (an_db_value[]){an_db_int(12345), V("x")}, NULL, &err), AN_DB_REFERENCE);
  FAILS(an_db_run(db, Q("delete from users where id = 1"), NULL, &err), AN_DB_REFERENCE);
  FAILS(an_db_insert(db, &users, 1, (int[]){1}, (an_db_value[]){V("x")}, NULL, &err), AN_DB_REQUIRED); CHECK(has("password_hash"));
  FAILS(an_db_run(db, Q("insert into users (email) values ('z')"), NULL, &err), AN_DB_REQUIRED);
  FAILS(an_db_insert(db, &users, 1, (int[]){0}, (an_db_value[]){an_db_int(7)}, NULL, &err), AN_DB_BAD_USE);
  FAILS(an_db_insert(db, &users, 2, (int[]){1, 1}, (an_db_value[]){V("x"), V("y")}, NULL, &err), AN_DB_BAD_USE);
  FAILS(an_db_insert(db, &users, 2, (int[]){1, 2}, (an_db_value[]){V("x"), an_db_int(1)}, NULL, &err), AN_DB_BAD_USE);
  FAILS(an_db_run(db, Q("selekt 1"), NULL, &err), AN_DB_FAILED); CHECK(has("syntax"));
  FAILS(an_db_one(db, Q("select id from users"), &r, &err), AN_DB_BAD_USE); CHECK(has("more than one row"));
  FAILS(an_db_all(db, Q("with recursive n(x) as (select 1 union all select x + 1 from n) select x from n"), &r, &err), AN_DB_BAD_USE); CHECK(has("more than 1000"));
  int64_t changed = -1;
  WORKS(an_db_run(db, Q("update users set age = 5 where id < {}", an_db_int(3)), &changed, &err)); CHECK(changed == 2);
  WORKS(an_db_run(db, Q("select 1"), &changed, &err)); CHECK(changed == 0);
}

static void transactions(void) {
  int64_t n = count("select count(*) from users");
  FAILS(an_db_commit(db, &err), AN_DB_BAD_USE);
  FAILS(an_db_rollback(db, &err), AN_DB_BAD_USE);
  WORKS(an_db_begin(db, &err)); WORKS(add_user("t1")); WORKS(an_db_rollback(db, &err));
  CHECK(count("select count(*) from users") == n);
  WORKS(an_db_begin(db, &err)); WORKS(add_user("t2")); WORKS(add_user("t3"));
  FAILS(an_db_begin(db, &err), AN_DB_BAD_USE);
  WORKS(an_db_commit(db, &err));
  CHECK(count("select count(*) from users") == n + 2);
  // One failure means that nothing is saved, even if the program tries to go on.
  WORKS(an_db_begin(db, &err)); WORKS(add_user("t4")); FAILS(add_user("t2"), AN_DB_UNIQUE);
  FAILS(add_user("t5"), AN_DB_BAD_USE); FAILS(an_db_commit(db, &err), AN_DB_BAD_USE);
  CHECK(!db->in_transaction && count("select count(*) from users") == n + 2);
  WORKS(an_db_begin(db, &err)); WORKS(add_user("t4"));
  FAILS(an_db_run(db, Q("update users set email = 't2' where id = 1"), NULL, &err), AN_DB_UNIQUE);
  FAILS(an_db_commit(db, &err), AN_DB_BAD_USE);
  CHECK(count("select count(*) from users") == n + 2);

  an_db *other = an_db_open(path_url("test.db"), NULL, &err);
  CHECK(other);
  if (!other) return;
  an_sqlite.busy_timeout(other->handle, 50);
  WORKS(an_db_begin(db, &err)); WORKS(add_user("t6"));
  FAILS(an_db_begin(other, &err), AN_DB_BUSY);
  // Reading still works, and does not see the unsaved row.
  an_db *mine = db;
  db = other; CHECK(count("select count(*) from users") == n + 2); db = mine;
  WORKS(an_db_commit(db, &err));
  db = other; CHECK(count("select count(*) from users") == n + 3); db = mine;
  // Closing in the middle of a transaction undoes it.
  WORKS(an_db_begin(other, &err));
  WORKS(an_db_run(other, Q("delete from notes"), NULL, &err));
  an_db_close(other);
  CHECK(count("select count(*) from notes") > 0);
}

static void files(void) {
  FAILS(an_db_open(path_url("no-such-folder\\x.db"), NULL, &err), AN_DB_FAILED);
  char name[700];
  snprintf(name, sizeof name, "%s\\not-a-database.db", folder);
  FILE *f = fopen(name, "wb");
  for (int i = 0; f && i < 5000; i++) fputc('x', f);
  if (f) fclose(f);
  FAILS(an_db_open(path_url("not-a-database.db"), NULL, &err), AN_DB_FAILED);
  an_db *m = an_db_open(path_url("café-ملف.db"), NULL, &err);
  CHECK(m); an_db_close(m); clear();
  m = an_db_open(T("sqlite::memory:"), NULL, &err);
  CHECK(m); an_db_close(m); clear();
  _wputenv(L"DATABASE_URL=sqlite::memory:");
  m = an_db_open_env(&err);
  CHECK(m); an_db_close(m); clear();
  _wputenv(L"DATABASE_URL=");
  FAILS(an_db_open_env(&err), AN_DB_BAD_USE);
}

int main(int argc, char **argv) {
  an_start("sqlite.c");
  if (argc != 2 || strlen(argv[1]) > 400) an_stop(0, "Give the folder for the test files");
  strcpy(folder, argv[1]);
  db = an_db_open(path_url("test.db"), NULL, &err);
  if (!db) { printf("FAIL %.*s\n", err.message ? (int)err.message->len : 0, err.message ? err.message->data : ""); return 1; }
  printf("SQLite %d\n", an_sqlite.libversion_number());
  WORKS(create(&users));
  WORKS(create(&notes));
  every_type(); injection(); names_and_text(); decimals(); problems(); transactions(); files();
  // The data is still there after closing.
  int64_t n = count("select count(*) from users");
  an_db_close(db);
  db = an_db_open(path_url("test.db"), NULL, &err);
  CHECK(db && count("select count(*) from users") == n && n > 0);
  an_db_close(db);
  return finish("sqlite");
}
