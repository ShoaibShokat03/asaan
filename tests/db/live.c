// A real server: live.exe mysql://root@127.0.0.1/asaan_try. It makes and removes its own table `asaan_live`,
// so give it a database of its own.
#include "check.h"

static an_db *db;
static an_db_rows r;
static bool run(const an_query *q) { an_db_rows_free(&r); return an_db_all(db, q, &r, &err); }

static const char *word(int i) { static char b[20]; snprintf(b, sizeof b, "n%d", i); return b; }

int main(int count, char **args) {
  an_start("live.c");
  unsigned char sha[20];
  char md[33];
  an_wire_sha1("abc", 3, sha);
  CHECK(!memcmp(sha, "\xa9\x99\x3e\x36\x47\x06\x81\x6a\xba\x3e\x25\x71\x78\x50\xc2\x6c\x9c\xd0\xd8\x9d", 20));
  an_wire_md5("message digest", 14, md);
  CHECK(!strcmp(md, "f96b697d7cb7938d525a2f31aaf161d0"));
  an_wire_md5("12345678901234567890123456789012345678901234567890123456789012345678901234567890", 80, md);
  CHECK(!strcmp(md, "57edf4a22be3c955ac49da2e2107b67a"));
  if (count < 2) return finish("hashes only");
  db = an_db_open(T(args[1]), count > 2 ? T(args[2]) : NULL, &err);
  if (!db) { printf("FAIL %.*s\n", (int)err.message->len, err.message->data); clear(); return 1; }
  bool my = db->kind == AN_DB_MYSQL;
  int64_t changed;
  WORKS(an_db_exec(db, "drop table if exists asaan_live", &err));
  WORKS(an_db_exec(db, my ? "create table asaan_live (id bigint auto_increment primary key, name varchar(100) unique, price decimal(30,12), ok boolean, size double, raw longblob, big longtext, made datetime(3))"
                          : "create table asaan_live (id bigserial primary key, name varchar(100) unique, price numeric(30,12), ok boolean, size float8, raw bytea, big text, made timestamp(3))", &err));
  an_str *raw = add(an_db_copy("\0\xFF'\\\n", 5)), *big;
  char *zeros = an_db_zeroed(17 << 20, 1);
  big = add(an_db_copy(zeros, 17 << 20));
  free(zeros);
  memset(big->data, 'x', (size_t)big->len);
  static const char name[] = "O'Neil \\ \"; drop -- \xF0\x9F\x98\x80";
  WORKS(an_db_run(db, Q("insert into asaan_live (name, price, ok, size, raw, big, made) values ({}, {}, {}, {}, {}, {}, {})", V(name), an_db_decimal(D("-12.500000000001")),
    an_db_bool(true), an_db_float(0.1), an_db_bytes(raw), an_db_null(), V("2026-12-24 18:30:05.250")), &changed, &err));
  CHECK(changed == 1);
  WORKS(run(Q("select * from asaan_live where name = {}", V(name))));
  if (r.count == 1) {
    int64_t n = 0; an_dec d = 0; bool b = false; double f = 0; an_str *s = NULL;
    WORKS(an_db_read_int(&r, 0, 0, &n, &err)); CHECK(n == 1);
    WORKS(an_db_read_text(&r, 0, 1, &s, &err)); CHECK(is(s, name)); an_release(s);
    WORKS(an_db_read_decimal(&r, 0, 2, &d, &err)); CHECK(d == D("-12.500000000001"));
    WORKS(an_db_read_bool(&r, 0, 3, &b, &err)); CHECK(b);
    WORKS(an_db_read_float(&r, 0, 4, &f, &err)); CHECK(f == 0.1);
    CHECK(r.cells[5].type == AN_DB_BYTES && r.cells[5].s->len == 5 && !memcmp(r.cells[5].s->data, raw->data, 5));
    CHECK(an_db_is_null(&r, 0, 6));
    WORKS(an_db_read_text(&r, 0, 7, &s, &err)); CHECK(!strncmp(s->data, "2026-12-24 18:30:05.25", 22)); an_release(s);
  } else CHECK(!"one row");
  FAILS(an_db_run(db, Q("insert into asaan_live (name) values ({})", V(name)), NULL, &err), AN_DB_UNIQUE);
  clear();
  WORKS(an_db_run(db, Q("update asaan_live set ok = {} where id > {}", an_db_bool(true), an_db_int(0)), &changed, &err));
  CHECK(changed == 1); // found, though nothing is different
  FAILS(an_db_run(db, Q0("selekt 1"), NULL, &err), AN_DB_FAILED);
  printf("said: %.*s\n", (int)err.message->len, err.message->data);
  clear();
  FAILS(run(Q0("select ? from asaan_live")), my ? AN_DB_BAD_USE : AN_DB_FAILED);
  clear();
  // Longer than one part of a MySQL message. A server can say no to it; then a new connection must work.
  if (an_db_run(db, Q("update asaan_live set big = {}", V(big->data)), NULL, &err)) {
    WORKS(run(Q0("select big from asaan_live")));
    CHECK(r.count == 1 && r.cells[0].s->len == big->len && !memcmp(r.cells[0].s->data, big->data, (size_t)big->len));
    printf("17 MB went there and back\n");
  } else {
    printf("17 MB: %.*s\n", (int)err.message->len, err.message->data);
    clear();
    an_db_close(db);
    db = an_db_open(T(args[1]), count > 2 ? T(args[2]) : NULL, &err);
    CHECK(db);
    if (!db) return finish("live");
  }
  WORKS(an_db_begin(db, &err));
  for (int i = 0; i < 1000; i++) WORKS(an_db_run(db, Q("insert into asaan_live (name, size) values ({}, {})", V(word(i)), an_db_float(i)), NULL, &err));
  WORKS(an_db_commit(db, &err));
  WORKS(run(Q0("select count(*), sum(size) from asaan_live")));
  CHECK(r.cells[0].i == 1001);
  WORKS(run(Q0("select id, name, size from asaan_live order by id")));
  CHECK(r.count == 1001 && r.cells[1000 * 3 + 2].f == 999);
  WORKS(an_db_begin(db, &err));
  WORKS(an_db_run(db, Q0("delete from asaan_live"), &changed, &err)); CHECK(changed == 1001);
  WORKS(an_db_rollback(db, &err));
  WORKS(run(Q0("select count(*) from asaan_live"))); CHECK(r.cells[0].i == 1001);
  WORKS(an_db_exec(db, "drop table asaan_live", &err));
  CHECK(db->driver->gone(db) == false);
  an_db_rows_free(&r);
  an_db_close(db);
  return finish("live");
}
