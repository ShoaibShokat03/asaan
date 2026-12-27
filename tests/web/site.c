// The web layer, used in the way the compiler uses it. Started by run.ps1, which visits it.
#include "../../runtime/web.h"

typedef struct { an_head head; int64_t id; an_str *text; an_maybe_dec price; an_str *secret; } note;
static const an_type t_int = {.name = "int", .kind = AN_INT, .size = 8}, t_text = {.name = "string", .kind = AN_TEXT, .size = sizeof(an_str *)};
static const an_type t_bool = {.name = "bool", .kind = AN_BOOL, .size = 1};
static const an_type t_price = {.name = "decimal", .kind = AN_DECIMAL, .maybe = true, .size = sizeof(an_maybe_dec)};
static const an_field note_fields[] = {{"id", &t_int, offsetof(note, id), false}, {"text", &t_text, offsetof(note, text), false},
  {"price", &t_price, offsetof(note, price), false}, {"adminHint", &t_text, offsetof(note, secret), true}};
static const an_type t_note = {.name = "Note", .kind = AN_OBJECT, .size = sizeof(void *), .id = 1, .field_count = 4, .fields = note_fields};
static const an_type t_notes = {.name = "[Note]", .kind = AN_LIST, .size = sizeof(void *), .item = &t_note};
static const an_db_field columns[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "text", .type = AN_DB_TEXT, .max = 20},
  {.name = "price", .type = AN_DB_DECIMAL, .nullable = true}, {.name = "admin_hint", .type = AN_DB_TEXT}};
static const an_db_table notes = {"notes", 4, columns};
static const an_db_table *const tables[] = {&notes};

static an_query ask(const char *a, const char *b, an_db_value *v, an_str **pieces) {
  pieces[0] = an_from_c(a), pieces[1] = an_from_c(b);
  return (an_query){1, pieces, v, 0};
}

static void add(an_web_call *c) {
  AN_TEXT_NAME an_str *text = NULL;
  an_maybe_dec price;
  if (!an_web_read(c, 0, &text) || !an_web_read(c, 1, &price)) return;
  AN_TEXT_NAME an_str *hint = an_from_c("hidden");
  int fields[] = {1, 2, 3};
  an_db_value values[] = {an_sql_value(&t_text, &text), an_sql_value(&t_price, &price), an_sql_value(&t_text, &hint)};
  AN_NAME note *n = an_data_insert(&an_db_main, &t_note, &notes, 3, fields, values, 40);
  if (!an_failure) an_web_answer(c, &t_note, &n);
}

static void one(an_web_call *c) {
  int64_t id;
  if (!an_web_read(c, 0, &id)) return;
  an_str *p[2];
  an_db_value v = an_sql_value(&t_int, &id);
  an_query q = ask("select * from notes where id = ", "", &v, p);
  AN_NAME note *n = an_data_one(&an_db_main, &t_note, NULL, &q, NULL, NULL, 50);
  an_release(p[0]), an_release(p[1]);
  if (!an_failure && !n) an_fail(an_from_c("No <note>"), true, 51);
  if (!an_failure) an_web_answer(c, &t_note, &n);
}

static void home(an_web_call *c) {
  AN_TEXT_NAME an_str *search = an_web_has(c, 0) ? NULL : an_from_c("");
  if (!search && !an_web_read(c, 0, &search)) return;
  AN_TEXT_NAME an_str *h = an_from_c("My notes & more"), *like = an_join(1, &search);
  an_part_heading(an_ui, NULL, h, 1);
  an_str *p[2];
  an_db_value v = an_sql_value(&t_text, &like);
  an_query q = ask("select * from notes where ", " = '' or 1 = 1 order by id", &v, p);
  AN_NAME an_list *all = an_data_all(&an_db_main, &t_notes, NULL, &q, NULL, NULL, 60);
  an_release(p[0]), an_release(p[1]);
  if (an_failure) return;
  for (int64_t i = 0; i < all->len; i++) {
    note *n = ((note **)all->data)[i];
    an_str *pieces[] = {an_from_c("<li title=\""), an_from_c("\"><a href=\"/x?q="), an_from_c("\">"), an_from_c("</a> <a href=\""), an_from_c("\">go</a></li>")};
    an_str *values[] = {n->text, n->text, n->text, n->text};
    an_str *html = an_html(4, pieces, "aptu", values);
    an_web_raw(html);
    an_release(html);
    for (int k = 0; k < 5; k++) an_release(pieces[k]);
  }
  an_part_link(an_ui, NULL, search, search, NULL);
}

static void crash(an_web_call *c) { (void)c; an_div(1, 0, 77); }
static void slow(an_web_call *c) { (void)c; an_sleep(2000); AN_TEXT_NAME an_str *s = an_from_c("waited"); an_part_heading(an_ui, NULL, s, 1); }
static void forever(an_web_call *c) { (void)c; for (;;) an_tick(90); }
#pragma GCC diagnostic ignored "-Winfinite-recursion" // on purpose: the limits must stop it
static int64_t deep(int64_t n) { an_enter(91); volatile char room[1000]; room[n % 1000] = 1; return deep(n + 1) + room[0]; }
static void deep_page(an_web_call *c) { (void)c; deep(0); }
static void memory(an_web_call *c) { (void)c; for (;;) an_new_text(1 << 20); }
static void broken(an_web_call *c) { (void)c; an_fail(an_from_c("private detail"), false, 78); }
static void newest(an_web_call *c) { bool b; if (an_web_read(c, 0, &b)) an_web_answer(c, &t_bool, &b); }
static void leave(an_web_call *c) { (void)c; AN_TEXT_NAME an_str *s = an_from_c("/notes"); an_web_go_to(s, false, 80); }

int main(void) {
  static const an_web_input add_in[] = {{"text", &t_text}, {"price", &t_price}}, one_in[] = {{"id", &t_int}}, home_in[] = {{"search", &t_text}}, flag_in[] = {{"yes", &t_bool}};
  static const an_web_route routes[] = {{"POST", "/api/notes", false, 2, add_in, add, 0, false, false}, {"GET", "/api/notes/{id}", false, 1, one_in, one, 0, false, false},
    {"GET", "/api/notes/new", false, 1, flag_in, newest, 0, false, false}, {"GET", "/", true, 1, home_in, home, 0, false, false}, {"GET", "/crash", true, 0, NULL, crash, 0, false, false},
    {"GET", "/broken", false, 0, NULL, broken, 0, false, false}, {"POST", "/leave", false, 0, NULL, leave, 0, false, false},
    {"GET", "/slow", true, 0, NULL, slow, 0, false, false}, {"GET", "/forever", true, 0, NULL, forever, 0, false, false}, {"GET", "/deep", true, 0, NULL, deep_page, 0, false, false}, {"GET", "/memory", true, 0, NULL, memory, 0, false, false}};
  an_start("site.an");
  an_data_start(tables, 1, NULL, 0, false);
  an_web_serve(routes, getenv("ONLY_SAFE") ? 4 : 11);
  an_data_end();
  return an_finish();
}
