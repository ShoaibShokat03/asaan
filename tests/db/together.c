// Many visitors use the database at the same time, on an SQLite file. Needs runtime/task.h.
#include "../../runtime/runtime.h"
#include "../../runtime/task.h"
#include "../../runtime/db.h"
#include "../../runtime/store.h"

static int failures, checks, stopped, ended, readers, before;
static bool writer_done;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

static void run(const char *sql, int64_t n) {
  an_str *a = an_from_c(sql), *b = an_from_c("");
  an_data_run(&an_db_main, &(an_query){1, (an_str *[]){a, b}, (an_db_value[]){an_db_int(n)}, 0}, 1);
  an_release(a), an_release(b);
  if (an_failure) printf("  problem: %.*s\n", (int)an_failure->len, an_failure->data), an_release(an_take_failure()), failures++;
}
static int64_t number(const char *sql) {
  an_db_rows rows;
  an_db_error e = {0};
  int64_t n = -1;
  if (!an_data_do(&rows, NULL, &e, sql)) { failures++; an_db_error_free(&e); return -1; }
  an_db_read_int(&rows, 0, 0, &n, &e);
  an_db_rows_free(&rows);
  return n;
}

static bool child(void *data) { run("insert into t select ", *(int *)data); return true; }

// 0: saved. 1: stops with a mistake in the block. 2: a block in a block, with two children. 3: undone.
static bool visitor(void *data) {
  int kind = (int)(intptr_t)data % 4;
  an_data_begin(&an_db_main, 1);
  if (an_failure) { printf("  problem: %.*s\n", (int)an_failure->len, an_failure->data); failures++; an_release(an_take_failure()); return false; }
  run("insert into t select ", kind);
  an_sleep(3);
  if (kind == 1) an_stop(1, "a mistake");
  if (kind == 2) {
    int two = 2;
    an_data_begin(&an_db_main, 1);
    an_job jobs[] = {{child, &two, 0}, {child, &two, 0}};
    CHECK(an_all(2, jobs) == -1);
    an_data_commit(&an_db_main, 1);
  }
  if (kind == 3) an_data_undo(&an_db_main); else an_data_commit(&an_db_main, 1);
  CHECK(!an_failure);
  return true;
}
static void visitor_done(an_root *r, void *data) { (void)data; stopped += r->stopped; ended++; }

static bool writer(void *data) {
  (void)data;
  an_data_begin(&an_db_main, 1);
  run("insert into t select ", 9);
  an_sleep(400);
  an_data_commit(&an_db_main, 1);
  writer_done = true;
  return true;
}
static bool reader(void *data) {
  (void)data;
  for (int i = 0; i < 20; i++) CHECK(number("select count(*) from t where a = 9") == 0);
  before += !writer_done;
  readers++;
  return true;
}
// Stops while its command is on the worker.
static bool slow(void *data) {
  (void)data;
  number("with recursive c(x) as (select 1 union all select x + 1 from c where x < 3000000) select max(x) from c");
  CHECK(!"this line is never reached");
  return true;
}

int main(int argc, char **argv) {
  char url[600];
  an_start("together");
  snprintf(url, sizeof url, "DATABASE_URL=sqlite:%s/together.db", argc > 1 ? argv[1] : ".");
  _putenv(url);
  an_data_start(NULL, 0, NULL, 0, false);
  an_db_error e = {0};
  CHECK(an_data_do(NULL, NULL, &e, "create table t (a integer)"));
  for (int i = 0; i < 80; i++) CHECK(an_root_start(NULL, visitor, (void *)(intptr_t)i, visitor_done) != NULL);
  while (an_loop.tasks) an_loop_step(100);
  CHECK(ended == 80 && stopped == 20);
  CHECK(number("select count(*) from t where a = 0") == 20);
  CHECK(number("select count(*) from t where a = 1") == 0);
  CHECK(number("select count(*) from t where a = 2") == 60);
  CHECK(number("select count(*) from t where a = 3") == 0);

  an_root_start(NULL, writer, NULL, NULL);
  for (int i = 0; i < 5; i++) an_loop_step(5);
  for (int i = 0; i < 10; i++) an_root_start(NULL, reader, NULL, NULL);
  while (an_loop.tasks) an_loop_step(100);
  CHECK(readers == 10 && before == 10);
  CHECK(number("select count(*) from t where a = 9") == 1);

  an_root *r = an_root_start(NULL, slow, NULL, NULL);
  for (int i = 0; i < 5; i++) an_loop_step(5);
  an_cancel(r->task);
  while (an_loop.tasks) an_loop_step(100);
  for (int i = 0; i < AN_DATA_SEATS; i++) CHECK(!an_data_seats[i].busy && !an_data_seats[i].depth && !an_data_seats[i].task);
  CHECK(an_loop_end(1000));
  an_data_end();
  CHECK(!an_live_owned && !an_live_dbs && !an_live_statements);
  printf("%s many visitors at the same time: %d checks, %d failures\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures != 0;
}
