// The commands that store.h makes for MySQL and PostgreSQL, with a FALSE driver that only writes them down.
// It does NOT prove that a real server accepts them.
#include "check.h"
#include "../../runtime/task.h"
#include "../../runtime/store.h"

static char seen[20000];
static struct { const char *when; int columns, rows; const char *cells[12]; } answers[4]; // cells: text, or #1 for a number

static bool fake_exec(an_db *db, const char *sql, an_db_error *e) { (void)db; (void)e; strcat(strcat(seen, sql), ";\n"); return true; }
static bool fake_query(an_db *db, const an_str *sql, int count, const an_db_value *v, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  (void)db;
  strcat(seen, sql->data);
  for (int i = 0; i < count; i++) {
    if (v[i].type == AN_DB_INT) sprintf(seen + strlen(seen), " [%lld]", (long long)v[i].i);
    else if (v[i].type == AN_DB_TEXT) sprintf(seen + strlen(seen), " [%.*s]", (int)v[i].s->len, v[i].s->data);
    else strcat(seen, " [?]");
  }
  strcat(seen, ";\n");
  if (changed) *changed = 3;
  if (new_id) *new_id = 7;
  if (!rows) return true;
  for (int a = 0; a < 4; a++) {
    if (!answers[a].when || !strstr(sql->data, answers[a].when)) continue;
    an_db_set_columns(rows, answers[a].columns);
    for (int c = 0; c < answers[a].columns; c++) an_db_set_name(rows, c, "x");
    for (int r = 0; r < answers[a].rows; r++) {
      if (!an_db_new_row(rows, e)) return false;
      for (int c = 0; c < answers[a].columns; c++) {
        const char *t = answers[a].cells[r * answers[a].columns + c];
        an_db_add(rows, *t == '#' ? an_db_int(atoi(t + 1)) : an_db_text(an_db_own(t, (int64_t)strlen(t))));
      }
    }
    return true;
  }
  an_db_set_columns(rows, 1);
  an_db_set_name(rows, 0, "x");
  return true;
}
static void fake_close(an_db *db) { db->handle = NULL; }
static const an_db_driver driver = {NULL, fake_close, "begin", fake_exec, fake_query, NULL};

static void use(an_db_kind kind) {
  an_data = an_db_zeroed(1, sizeof *an_data);
  *an_data = (an_db){.kind = kind, .driver = &driver, .handle = (void *)&driver};
  an_data_kind = kind;
  memset(answers, 0, sizeof answers);
  seen[0] = 0;
}
#define SAW(text) do { checks++; if (!strstr(seen, text)) { failures++; printf("FAIL %s:%d: %s\n  in: %s\n", __FILE__, __LINE__, text, seen); } } while (0)

static an_db_value five(void) { return an_db_int(5); }
static const an_db_field fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "body", .type = AN_DB_TEXT, .max = 50, .was = "text"},
  {.name = "user_id", .type = AN_DB_INT, .references = "users", .nullable = true}, {.name = "size", .type = AN_DB_INT, .fallback = five}};
static const an_db_index both[] = {{true, 2, (const int[]){1, 2}}};
static const char *const removed[] = {"old"};
static const an_db_table notes = {.name = "notes", .count = 4, .fields = fields, .index_count = 1, .indexes = both, .removed_count = 1, .removed = removed};

static void commands(an_db_kind kind) {
  bool my = kind == AN_DB_MYSQL;
  use(kind);
  int64_t n = 0;
  an_data_view view = {.sort = T("-size"), .count = 2, .can = (const char *[]){"body", "size"}, .columns = (const char *[]){"body", "size"}, .id = "id", .paged = true, .page = 3, .size = 20};
  static const an_type number = {.name = "int", .kind = AN_INT, .size = 8}, numbers = {.name = "[int]", .kind = AN_LIST, .size = 8, .item = &number};
  an_list *some = an_new_list(&numbers, 2), *none = an_new_list(&numbers, 0);
  ((int64_t *)some->data)[0] = 8, ((int64_t *)some->data)[1] = 9, some->len = 2;
  an_data_sql s = {0};
  an_data_put_query(&s, Q("select * from notes where id in {} and size > {}", an_sql_list(&numbers, some), an_db_int(1)));
  an_data_put_view(&s, &view);
  WORKS(an_data_go(&s, NULL, 0, NULL, &err));
  SAW(my ? "id in ( ? , ? ) and size >  ? \norder by `size` desc, `id`\nlimit  ?  offset  ?  [8] [9] [1] [20] [40]" : "id in ( $1 , $2 ) and size >  $3 \norder by \"size\" desc, \"id\"\nlimit  $4  offset  $5  [8] [9] [1] [20] [40]");
  an_data_total(&an_db_main, &notes, -1, &(an_data_which){.where = Q("id not in {}", an_sql_list(&numbers, none))}, &n, 1);
  SAW(my ? "select count(*) from `notes` where (id not in (select null from dual where 1 = 0)\n)" : "select count(*) from \"notes\" where (id not in (select null::bigint where false)\n)");
  if (an_failure) an_release(an_take_failure());
  CHECK(an_data_update(&an_db_main, &notes, &(an_data_which){.by_id = true, .id = 4, .owner = "user_id", .user = 6}, 1, (int[]){1}, (an_db_value[]){V("hi")}, 1) == 3 && !an_failure);
  SAW(my ? "update `notes` set `body` =  ?  where `id` =  ?  and `user_id` =  ?  [hi] [4] [6]" : "update \"notes\" set \"body\" =  $1  where \"id\" =  $2  and \"user_id\" =  $3  [hi] [4] [6]");
  CHECK(an_data_delete(&an_db_main, &notes, &(an_data_which){.where = Q("size = {}", an_db_int(2))}, 1) == 3 && !an_failure);
  SAW(my ? "delete from `notes` where (size =  ? \n) [2]" : "delete from \"notes\" where (size =  $1 \n) [2]");
  an_drop(some), an_drop(none);
  an_db_close(an_data), an_data = NULL;
}

static void changes(an_db_kind kind) {
  bool my = kind == AN_DB_MYSQL;
  use(kind);
  __typeof__(answers[0]) old = {"information_schema.columns", 3, 4, {"id", "bigint", "#1", "text", my ? "varchar" : "text", "#0", "old", "bigint", "#1", "user_id", "bigint", "#1"}};
  answers[0] = old;
  WORKS(an_data_fit(&notes, &err));
  if (my) {
    SAW("alter table `notes` drop column `old`");
    SAW("alter table `notes` rename column `text` to `body`");
    SAW("alter table `notes` modify column `body` varchar(50) character set utf8mb4 collate utf8mb4_bin not null");
    SAW("alter table `notes` modify column `user_id` bigint;");
    SAW("alter table `notes` add column `size` bigint;\nupdate `notes` set `size` =  ?  where `size` is null [5];\nalter table `notes` modify column `size` bigint not null");
    SAW("create unique index `an_unique_notes_body_user_id` on `notes` (`body`, `user_id`)");
    CHECK(!strstr(seen, "an_index_notes_user_id"));
  } else {
    SAW("alter table \"notes\" drop column \"old\"");
    SAW("alter table \"notes\" rename column \"text\" to \"body\"");
    SAW("alter table \"notes\" alter column \"body\" set not null");
    SAW("alter table \"notes\" alter column \"user_id\" drop not null");
    SAW("alter table \"notes\" add column \"size\" bigint;\nupdate \"notes\" set \"size\" =  $1  where \"size\" is null [5];\nalter table \"notes\" alter column \"size\" set not null");
    SAW("create index \"an_index_notes_user_id\" on \"notes\" (\"user_id\")");
    SAW("create unique index \"an_unique_notes_body_user_id\" on \"notes\" (\"body\", \"user_id\")");
  }
  answers[0].cells[7] = "json"; // user_id... `old` may have any type, because it is removed
  WORKS(an_data_fit(&notes, &err));
  answers[0].cells[10] = "json";
  FAILS(an_data_fit(&notes, &err), AN_DB_BAD_USE);
  CHECK(has("another type"));
  answers[0] = old;
  answers[0].cells[6] = "price";
  FAILS(an_data_fit(&notes, &err), AN_DB_BAD_USE);
  CHECK(has("price: removed"));
  memset(answers, 0, sizeof answers);
  seen[0] = 0;
  WORKS(an_data_fit(&notes, &err));
  SAW(my ? "create table `notes` (" : "create table \"notes\" (");
  an_db_close(an_data), an_data = NULL;
}

// A lost connection is opened again, but never in the middle of a transaction.
static void lost(const char *folder) {
  char path[600];
  snprintf(path, sizeof path, "sqlite:%s/lost.db", folder);
  an_db_main.url = an_db_own(path, (int64_t)strlen(path));
  an_data_kind = AN_DB_SQLITE;
  an_data_run(&an_db_main, Q0("create table if not exists t (a integer)"), 1);
  an_data_begin(&an_db_main, 1);
  an_data_run(&an_db_main, Q0("insert into t values (1)"), 1);
  an_data->lost = true;
  an_data_run(&an_db_main, Q0("insert into t values (2)"), 1);
  CHECK(an_failure != NULL);
  if (an_failure) an_release(an_take_failure());
  an_data_undo(&an_db_main);
  an_data_run(&an_db_main, Q0("insert into t values (3)"), 1);
  CHECK(an_failure == NULL);
  an_db_rows rows;
  WORKS(an_data_do(&rows, NULL, &err, "select a from t"));
  CHECK(rows.count == 1);
  an_db_rows_free(&rows);
  an_data_end();
}

int main(int argc, char **argv) {
  for (int kind = AN_DB_MYSQL; kind <= AN_DB_POSTGRES; kind++) commands(kind), changes(kind);
  lost(argc > 1 ? argv[1] : ".");
  return finish("commands for MySQL and PostgreSQL (no real servers)");
}
