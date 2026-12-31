// The language of each user, for notify(user.id, title: t"Your order is ready") and inLanguage(user.id, t"Welcome"). A part of web.h.
//
// Who sends a message has another language than who gets it. So the table asaan_languages keeps the last language of everybody who
// was signed in. What a user chose with setLanguage counts more than what a browser asks for: the phone of the same user can ask
// for another one.
#ifndef AN_USER_LANGUAGE_H
#define AN_USER_LANGUAGE_H

static const an_db_field an_user_language_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true},
  {.name = "person", .type = AN_DB_INT, .unique = true},
  {.name = "language", .type = AN_DB_TEXT, .max = 20}, // "": the texts as they are in the code
  {.name = "chosen", .type = AN_DB_INT},               // 1: with setLanguage
};
static const an_db_table an_user_language_table = {.name = "asaan_languages", .count = 4, .fields = an_user_language_fields};

#define AN_USER_LANGUAGES 1024       // so many users are remembered, so not every page asks the database
#define AN_USER_LANGUAGE_MS 600000   // and so long, because another server can have changed it

static bool an_user_language_keep; // this program needs it

static void an_user_language_problem(an_db_error *e) { // the page or the message goes on without it
  static int64_t said;
  if (!said || an_net_ms() - said > 60000) said = an_net_ms(), fprintf(stderr, "Warning: the language of a user is not known. %.*s\n", e->message ? (int)e->message->len : 0, e->message ? e->message->data : "");
  an_db_error_free(e);
}

// What stands in the table. `there`: it has a row
static bool an_user_language_read(int64_t person, char language[20], bool *chosen, bool *there, an_db_error *e) {
  an_db_value who = an_db_int(person);
  an_db_rows rows;
  if (!an_data_do_in(&an_db_main, &rows, NULL, e, "select language, chosen from asaan_languages where person = {}", &who)) return false;
  an_str *text = NULL;
  int64_t how = 0;
  bool ok = true;
  *there = rows.count > 0;
  if (*there) ok = an_db_read_text(&rows, 0, 0, &text, e) && an_db_read_int(&rows, 0, 1, &how, e);
  if (ok && *there) snprintf(language, 20, "%.*s", (int)text->len, text->data), *chosen = how == 1;
  if (text) an_release(text);
  an_db_rows_free(&rows);
  return ok;
}

// This user is here now.
static void an_user_language_seen(int64_t person) {
  static struct { int64_t person, until; int language; } known[AN_USER_LANGUAGES];
  const an_web_call *c = an_web_now;
  an_view asks;
  if (!an_user_language_keep || !c || !c->request || (!c->language_chosen && !an_http_header(c->request, "accept-language", &asks))) return; // a program that says nothing
  int now = c->translated * 2 + c->language_chosen, at = (int)((uint64_t)person % AN_USER_LANGUAGES);
  if (known[at].person == person && known[at].language == now && known[at].until > an_net_ms()) return;
  char old[20] = "";
  bool chosen = false, there = false;
  an_db_error e = {0};
  an_str *text = an_from_c(c->translated ? an_languages[c->translated - 1] : "");
  an_db_value language = an_db_text(text), how = an_db_int(c->language_chosen), who = an_db_int(person);
  bool ok = an_user_language_read(person, old, &chosen, &there, &e);
  if (ok && !there) {
    ok = an_data_do_in(&an_db_main, NULL, NULL, &e, "insert into asaan_languages (person, language, chosen) values ({}, {}, {})", &who, &language, &how);
    if (!ok && e.kind == AN_DB_UNIQUE) an_db_error_free(&e), ok = true; // another page of this user was faster
  } else if (ok && (c->language_chosen || !chosen) && (strcmp(old, text->data) || chosen != c->language_chosen))
    ok = an_data_do_in(&an_db_main, NULL, NULL, &e, "update asaan_languages set language = {}, chosen = {} where person = {}", &language, &how, &who);
  an_release(text);
  if (!ok) an_user_language_problem(&e);
  known[at].person = person, known[at].language = now, known[at].until = an_net_ms() + (ok ? AN_USER_LANGUAGE_MS : 10000);
}

static int an_language_number(an_view code) { return an_language_find(code) + 1; } // 0: the texts as they are in the code

static int an_user_language(int64_t person) {
  char language[20] = "";
  bool chosen, there;
  an_db_error e = {0};
  if (!an_user_language_read(person, language, &chosen, &there, &e)) return an_user_language_problem(&e), 0;
  return *language ? an_language_number(an_view_of(language)) : 0;
}

static int an_language_of_code(const an_str *code, int line) {
  if (!an_language_ok(an_str_view(code)) && code->len) an_stop(line, "inLanguage needs the short code of a language, such as inLanguage(\"ur\", t\"Welcome\"), or the id of a user");
  return code->len ? an_language_number(an_str_view(code)) : 0;
}

#endif
