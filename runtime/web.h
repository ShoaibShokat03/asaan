// Websites: connects a program to the web server, JSON and the database.
// The compiler writes the list of routes and tables, and calls the functions here.
#ifndef AN_WEB_H
#define AN_WEB_H
#include "runtime.h"
#include "values.h"
#include "task.h"
#include "std.h"
#include "http.h"
#include "db.h"
#include "store.h"
#include "screen.h"
#ifdef AN_DEV // only with `asaan dev`
#include "dev.h"
#endif

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Safe HTML ----------

static void an_web_escape(an_buf *b, const char *s, int64_t len) {
  int64_t from = 0;
  for (int64_t i = 0; i < len; i++) {
    const char *safe = s[i] == '&' ? "&amp;" : s[i] == '<' ? "&lt;" : s[i] == '>' ? "&gt;" : s[i] == '"' ? "&quot;" : s[i] == '\'' ? "&#39;" : s[i] == '\r' ? "&#13;" : !s[i] ? "\xEF\xBF\xBD" : NULL;
    if (!safe) continue;
    an_put(b, s + from, i - from);
    an_put_c(b, safe);
    from = i + 1;
  }
  an_put(b, s + from, len - from);
}

// A page of this site, or a normal link. Not javascript: or data:, which can run code.
static bool an_web_link_ok(const an_str *s) {
  static const char *const starts[] = {"http://", "https://", "mailto:", "tel:"};
  for (int64_t i = 0; i < s->len; i++)
    if ((unsigned char)s->data[i] < 0x20 || s->data[i] == 0x7F) return false;
  if (s->len && s->data[0] == ' ') return false;
  for (size_t k = 0; k < sizeof starts / sizeof *starts; k++) {
    int64_t n = (int64_t)strlen(starts[k]), i = 0;
    while (i < n && i < s->len && an_lower(s->data[i]) == starts[k][i]) i++;
    if (i == n) return true;
  }
  for (int64_t i = 0; i < s->len && !strchr("/?#", s->data[i]); i++)
    if (s->data[i] == ':') return false;
  return true;
}

static void an_web_put_link(an_buf *b, const an_str *s) {
  if (an_web_link_ok(s)) an_web_escape(b, s->data, s->len);
  else an_put_c(b, "#");
}

static void an_web_put_part(an_buf *b, const an_str *s) { // of an address: everything special becomes %XX
  for (int64_t i = 0; i < s->len; i++) {
    unsigned char c = (unsigned char)s->data[i];
    char code[4];
    bool plain = (c >= '0' && c <= '9') || (an_lower((char)c) >= 'a' && an_lower((char)c) <= 'z') || (c && strchr("-_.~", c));
    snprintf(code, sizeof code, plain ? "%c" : "%%%02X", c);
    an_put_c(b, code);
  }
}

// Takes the ` name=` of an attribute away from the end, with one space.
static void an_web_leave_out(an_buf *b) {
  const char *stop = "\t\n\f\r \"'";
  while (b->len && strchr("= \t\n\r\f", b->data[b->len - 1])) b->len--;
  while (b->len && !strchr(stop, b->data[b->len - 1])) b->len--;
  if (b->len && strchr(stop, b->data[b->len - 1]) && b->data[b->len - 1] != '"' && b->data[b->len - 1] != '\'') b->len--;
}

// html"..." with n values between n + 1 pieces. The compiler found the place of each value.
static an_str *an_html(int n, an_str *const *pieces, const char *places, an_str *const *values) {
  an_buf b = {0};
  for (int i = 0; i <= n; i++) {
    an_put(&b, pieces[i]->data, pieces[i]->len);
    if (i == n) break;
    if (places[i] <= 'Z') { // attr={value}: the whole attribute
      if (!values[i]) { an_web_leave_out(&b); continue; }
      an_put_c(&b, "\"");
      if (places[i] == 'U') an_web_put_link(&b, values[i]);
      else an_web_escape(&b, values[i]->data, values[i]->len);
      an_put_c(&b, "\"");
    } else if (places[i] == 'h') an_put(&b, values[i]->data, values[i]->len);
    else if (places[i] == 'u') an_web_put_link(&b, values[i]);
    else if (places[i] == 'p') an_web_put_part(&b, values[i]);
    else an_web_escape(&b, values[i]->data, values[i]->len);
  }
  return an_buf_text(&b);
}

// ---------- One visit ----------

#include "pages.h"

typedef struct an_web_call an_web_call;
typedef an_rules an_web_rules;
typedef struct { const char *name; const an_type *type; const an_web_rules *rules; } an_web_input;

typedef enum { AN_WEBHOOK_ANY, AN_WEBHOOK_STRIPE, AN_WEBHOOK_GITHUB } an_webhook_kind;
typedef struct {
  an_webhook_kind kind;
  const char *header; // that has the signature, or NULL
  const char *secret; // the name of the setting
} an_webhook;

typedef struct an_work_step {
  const char *task;
  int step;
  int64_t seen; // of a team: how many members were done when the lead began to wait
  bool rest;
  bool asks, sure, done, more, is_public; // sure: the yes for its question was used
  int64_t id, size;
  an_json kept;           // what the steps before have made: the name, and its JSON as text
  an_json_out out;        // the same, for the next step
  const an_str *approved; // the question that got a yes, or "". With `amount` also the sum, on the next line
  an_str *sum;            // of the question that waits, or NULL
  an_str *question, *problem;
} an_work_step;

typedef struct { int number, limit, seconds; } an_web_limit;
typedef struct {
  const char *method, *path; // the path can have parts such as {id}
  bool is_page;
  int input_count;
  const an_web_input *inputs;
  void (*run)(an_web_call *call);
  int special;   // not for visitors: AN_WEB_LAYOUT, AN_WEB_SITEMAP, or the status of an error page
  bool no_index; // not in the sitemap
  bool shows_mistakes; // a page with a form
  int limit, limit_seconds;
  const char *from; // other websites that may use it
  bool is_call; // a `server fn`, for the JavaScript of a page
  bool is_form; // and a form goes to it too: form(save)
  const an_webhook *hook; // or NULL
  bool by_token;  // `allow token`: the cookie does not count here
  bool is_stream; // see stream.h
  int64_t file_bytes; // the most that request.file(...) takes
  const struct an_web_socket *socket; // see socket.h, or NULL
  const char *task;         // the steps of a task: only the queue visits them. See work.h
  const char *const *task_steps; // their names. The last one is NULL
  int retries;              // of a task
  const char *second, *second_above; // approve by role("boss") above 50000: the role, and the sum or ""
  bool is_second;           // the hidden task of an action with `approve`
  int turns;                // of an agent: how often it may ask the AI
  const char *tool, *about; // for AI programs: its name, and what it does. See mcp.h
  bool action, asks;        // see ai.h. asks: the person must say yes first
  bool only_talk;           // an `ai.config` without a page: only for `asaan talk`. Or a tool that only the AI of this program has, see knows.an
  uint64_t needed;          // of a tool: a bit for each input that must be given
  bool needs_user;          // this and the next two are only for the documents, see docs.h
  const char *role;
  const an_type *result;
  bool fixed; // static page, see static_page.h
  int renew;  // the seconds of `every`, or 0
  const an_web_limit *shared; // those of its groups, or NULL. The last one has number 0
  const int *steps; // of its groups without an address, see steps.h. The last one is -1
} an_web_route;
typedef struct { const an_web_route *routes; int count; } an_web_site;
static an_web_site an_web_all;
enum { AN_WEB_LAYOUT = 1, AN_WEB_SITEMAP };

struct an_web_call {
  const an_http_request *request;
  const an_web_route *route;
  an_http_pairs form;    // from a normal form
  an_json json;          // or from a JSON body
  bool has_form, has_json, wants_page;
  int status;            // 0 while everything is fine
  char problem[400];     // for the visitor, when `status` is set
  an_str *go_to, *answer;
  bool go_for_ever;
  an_str *flash;         // for goTo, as JSON
  bool flash_read;       // this page has its own `flash` input
  an_site_head head;
  an_buf body;
  an_page parts;         // see parts.h
  char language[24];     // such as "ur", or empty
  bool language_chosen;  // by the visitor, with setLanguage
  int translated;        // the number of the language for t"...", from 1. 0: the text in the code
  bool styled;           // has a style value that was not known before
  int ids;               // how many parts got an id
  bool has_picture;      // the first one on a page is not lazy
  int live;              // the number of a page with JavaScript, or 0
  an_json_out data;      // the values that its JavaScript needs
  an_str *data_text;     // the same, when they are ready to send
  struct { const char *name; int64_t from, to; } lives[16]; // see live.h
  int live_count;
  int around;            // the number of a `layout` that changes in the browser, or 0
  struct an_live_run *rerun; // the page runs only for its `live` values
  char *seen;                // the answer for a `live` line of an app, see an_live_call
  int tabs[8], tab_depth; // the ids of the `tabs` around this place. Negative: it has a first tab
  an_str *content;    // for `layout`: the page itself
  const char *message; // for `page 404`
  int64_t message_len;
  an_http_response *response; // for cookies
  void *login;                // see login.h
  bool company_known;
  int64_t company;            // of the address, see member.h
  bool who_known;
  int64_t who;                // the signed-in user, for the history of a table
  // For server.h:
  const an_web_site *site;
  char address[46];
  bool from_other;       // another website asks, and it may
  int answer_status;     // what the program chose
  an_http_pairs mistakes; // the input, and what is wrong with it
  an_buf mistake_text;
  an_str *sent;          // sendText and others
  char sent_type[100];
  const struct an_web_form_note *note;
  void *note_now;
  an_http_parts files;
  an_str *folder, *file; // sendFile
  void *zip;             // sendZip, see send_zip.h
  void (*zip_free)(void *), (*zip_answer)(struct an_web_call *);
  an_str *room;          // messages.listen
  an_http_pairs row_mistakes; // see server_rows.h
  an_str *row_message;   // only to compare
  int row_line;
  an_str *hook_message;  // see webhook.h
  int64_t hook_until;
  bool hook_taken, hook_repeated;
  an_str *offline_row;   // see offline_fn.h
  bool offline_conflict;
  struct an_kept_visit *keeping; // see static_page.h
  struct an_socket *socket; // see socket.h
  // For steps.h:
  an_http_pairs given;   // request.give
  bool loose;            // it is not for a page or api
  bool guarded;          // a `before` ran
  bool ending;           // `after` runs
  bool paused;           // see pause.h
  // For ai.h:
  bool said_yes;
  bool talked;           // this is the address of an `ai.config`
  int ask_status;
  an_str *asked_sum;     // `amount` of the question that got a yes, or NULL
  an_str *ask_answer;    // the question of an action, as JSON
  // For talk.h:
  void *talk;
  void *ground;           // the lock of system.h
  an_buf said;           // in a test: what the page would get
  // For table.h:
  void *tables;
  void (*free_tables)(void *);
  char form_now[128];       // the form that is being written now: the address of its `server fn`
  an_str *form_done;     // form(save, done: "Saved")
  bool by_form;          // this visit is a form that was sent to a `server fn`
  bool has_form_part;    // the page needs form.js
  bool has_table, sends_file; // sends_file: this page answers with a CSV file
};
static bool an_webhook_read(an_web_call *c, const an_web_input *in, void *place);

// `home` is the folder of style.css, app.js and others. It changes when they change.
typedef struct { const char *home; bool can_switch, single, styled, table, chat, form; const int *apart; bool offline; } an_web_look; // apart: these pages have a file page-3.js, and 0 at the end. table: some page has a `dataTable`. single: app.singlePage(). styled: app.css is not empty
static const an_web_look *an_web_site_look = &(an_web_look){.home = "/_an/"};

static bool an_talk_here;                       // `asaan talk`: in the terminal
static void (*an_web_talk_over)(void *talk);     // set by talk.h
#define an_web_now ((an_web_call *)(an_now ? an_now->visit : NULL)) // each visit has its own

#ifdef _WIN32
#define AN_WEB_PORT_EXAMPLE "$env:PORT = 8081"
#else
#define AN_WEB_PORT_EXAMPLE "export PORT=8081"
#endif

static __attribute__((format(gnu_printf, 3, 4))) void an_web_refuse(an_web_call *c, int status, const char *format, ...) {
  va_list args;
  if (c->status) return; // the first problem is the one to show
  c->status = status;
  va_start(args, format);
  __mingw_vsnprintf(c->problem, sizeof c->problem, format, args);
  va_end(args);
}

// Takes the next part of a path such as /notes/5. False at the end.
static bool an_web_part(an_view *path, an_view *part) {
  if (!path->len) return false;
  path->data++, path->len--; // the /
  const char *end = path->len ? memchr(path->data, '/', (size_t)path->len) : NULL;
  *part = (an_view){path->data, end ? end - path->data : path->len};
  *path = (an_view){path->data + part->len, path->len - part->len};
  return true;
}

static bool an_web_is_input(an_view part) { return part.len > 2 && part.data[0] == '{'; }

static bool an_web_matches(const an_web_route *r, an_view path) {
  an_view want = an_view_of(r->path), a, b;
  for (;;) {
    bool more = an_web_part(&want, &a), has = an_web_part(&path, &b);
    if (more != has) return false;
    if (!more) return true;
    if (an_web_is_input(a) ? !b.len : a.len != b.len || memcmp(a.data, b.data, (size_t)a.len)) return false;
  }
}

// /notes/new is chosen before /notes/{id}.
static bool an_web_better(const an_web_route *r, const an_web_route *than) {
  an_view x = an_view_of(r->path), y = an_view_of(than->path), a, b;
  while (an_web_part(&x, &a) && an_web_part(&y, &b))
    if (an_web_is_input(a) != an_web_is_input(b)) return an_web_is_input(b);
  return false;
}

static bool an_web_path_value(const an_web_call *c, const char *name, an_view *value) {
  an_view want = an_view_of(c->route->path), path = an_str_view(c->request->path), a, b;
  while (an_web_part(&want, &a) && an_web_part(&path, &b))
    if (an_web_is_input(a) && a.len - 2 == (int64_t)strlen(name) && !memcmp(a.data + 1, name, (size_t)a.len - 2)) return *value = b, true;
  return false;
}

static bool an_web_reads_body(const an_web_call *c) { return !c->route->socket && strcmp(c->route->method, "GET") != 0; }

static bool an_web_is_word(const an_str *s, const char *a, const char *b, const char *c) {
  an_view v = an_view_trim(an_str_view(s));
  return an_view_is(v, a) || an_view_is(v, b) || an_view_is(v, c);
}

static bool an_web_read_text(const an_type *t, const an_str *s, void *place) {
  if (t->kind == AN_TEXT) {
    an_str *copy = an_new_text(s->len);
    memcpy(copy->data, s->data, (size_t)s->len);
    *(an_str **)place = copy;
    return true;
  }
  if (t->kind == AN_TIME) return an_time_read(s->data, s->len, place);
  if (t->kind == AN_BOOL) {
    *(bool *)place = an_web_is_word(s, "true", "on", "1");
    return *(bool *)place || an_web_is_word(s, "false", "off", "0");
  }
  an_str *number = an_trim(s);
  if (t->kind == AN_INT) *(int64_t *)place = an_parse_int(number, 0);
  else if (t->kind == AN_FLOAT) *(double *)place = an_parse_float(number, 0);
  else *(an_dec *)place = an_parse_dec(number, 0);
  an_release(number);
  if (!an_failure) return true;
  an_release(an_take_failure());
  return false;
}

#include "cores.h"
#include "servers.h"
// A copy with a 0 behind it, for the names of files and folders: a text of Asaan has none.
static an_str *an_web_ended(an_view v) {
  an_str *s = an_new_text(v.len + 1);
  memcpy(s->data, v.data, (size_t)v.len);
  s->data[s->len = v.len] = 0;
  return s;
}
#include "server.h"
#include "https.h"
#include "flash.h"
#include "pause.h"
#include "server_more.h"
#include "translate.h"
#include "offline.h"
#include "server_rows.h"
#include "queue.h"
#include "user_language.h"
#include "webhook.h"
#include "offline_fn.h"

// ---------- What a program does during a visit ----------

static void an_web_answer(an_web_call *c, const an_type *t, const void *place) {
  if (!t) return; // this address only does something
  if (c->route->special == AN_WEB_SITEMAP) {
    const an_list *l = *(an_list *const *)place;
    for (int64_t i = 0; i < l->len; i++) an_site_put_address(&c->body, c->request, an_str_view(((an_str **)l->data)[i]));
    return;
  }
  an_json_out o = {0};
  const char *reason;
  bool ok = an_web_json(&o, t, place, 0);
  an_str *text = an_json_done(&o, &reason);
  if (ok && text) {
    if (c->answer) an_release(c->answer);
    c->answer = text;
    return;
  }
  if (text) an_release(text);
  if (!an_failure) an_fail(an_from_c(ok ? reason : "This answer leads back to itself, or it is too deep, so it cannot be sent"), false, 0);
}

static void an_web_title(an_str *s) { an_site_set(&an_web_now->head.title, s); }
static void an_web_description(an_str *s) { an_site_set(&an_web_now->head.description, s); }
static void an_web_canonical(an_str *s) { an_site_set(&an_web_now->head.canonical, s); }
static void an_web_share_image(an_str *s) { an_site_set(&an_web_now->head.image, s); }
#include "head.h"
static void an_web_no_index(void) { an_web_now->head.hidden = true; }
static void an_web_stylesheet(const an_str *address) { an_site_put_file(&an_web_now->head.css, "<link rel=\"stylesheet\" href=\"", address, "\">\n"); }
static void an_web_script_file(const an_str *address) { an_site_put_file(&an_web_now->head.code, "<script defer src=\"", address, "\"></script>\n"); }

// A value that is not a number, size or color is left out. Then the browser uses its normal look.
static void an_web_css_value(int number, const an_str *value) {
  char name[20];
  if (!an_site_css_ok(value->data, value->len)) return;
  snprintf(name, sizeof name, "%sx%d=", an_web_now->head.values.len ? "&" : "", number);
  an_put_c(&an_web_now->head.values, name);
  an_web_put_part(&an_web_now->head.values, value);
}

static an_str *an_web_value_json(const an_type *t, const void *place, int line) {
  an_json_out o = {0};
  const char *reason;
  bool ok = an_web_json(&o, t, place, 0);
  an_str *text = an_json_done(&o, &reason);
  if (ok && text) return text;
  if (text) an_release(text);
  an_stop(line, ok ? reason : "This value leads back to itself, or it is too deep, so it cannot be sent");
}

// The values of js"..." wait in an attribute as JSON, so they are never read as code.
static void an_web_script(const an_str *address, int count, const an_type *const *types, const void *const *places, int line) {
  an_buf *b = &an_web_now->head.code;
  if (!count) {
    an_web_script_file(address);
    return;
  }
  an_put_c(b, "<script defer src=\"");
  an_put(b, address->data, address->len);
  an_put_c(b, "\" data-values=\"[");
  for (int i = 0; i < count; i++) {
    an_str *text = an_web_value_json(types[i], places[i], line);
    if (i) an_put_c(b, ",");
    an_web_escape(b, text->data, text->len);
    an_release(text);
  }
  an_put_c(b, "]\"></script>\n");
}

// For search engines. A field called `type` becomes @type, because a name cannot have an @.
static void an_web_json_ld(const an_type *t, const void *place, int line) {
  static const char key[] = "\"type\":";
  an_buf *b = &an_web_now->head.code;
  an_str *text = an_web_value_json(t, place, line);
  const char *s = text->data, *end = s + text->len;
  an_put_c(b, "<script type=\"application/ld+json\">{\"@context\":\"https://schema.org\"");
  if (text->len > 2) an_put_c(b, ",");
  for (s++; s < end; s++) {
    // A quote inside a text always has a \ before it, so this can only be a name.
    if (*s == '"' && (s[-1] == '{' || s[-1] == ',') && end - s >= 7 && !memcmp(s, key, 7)) an_put_c(b, "\"@type\":"), s += 6;
    else if (*s == '<' || *s == '>' || *s == '&') an_put_c(b, *s == '<' ? "\\u003c" : *s == '>' ? "\\u003e" : "\\u0026");
    else an_put(b, s, 1);
  }
  an_put_c(b, "</script>\n");
  an_release(text);
}

static void an_web_put_tag(const char *open, const an_str *s, const char *close) {
  an_put_c(&an_web_now->body, open);
  an_web_escape(&an_web_now->body, s->data, s->len);
  an_put_c(&an_web_now->body, close);
}

static void an_web_raw(an_str *html) {
  bool alone = an_web_now->route->special == AN_WEB_LAYOUT && !an_web_now->live; // a layout is the page itself, with nothing around it
  bool page = an_web_now->content && html->data == an_web_now->content->data;    // raw(content) between parts that change: browser.js leaves it alone
  if (!alone) an_put_c(&an_web_now->body, page ? "<div class=\"an-page\">" : "<div class=\"an-raw\">");
  an_put(&an_web_now->body, html->data, html->len);
  an_put_c(&an_web_now->body, alone ? "\n" : "</div>\n");
}

static void an_web_go_to(an_str *path, bool for_ever, int line) {
  an_http_response r = {0};
  bool ok = an_http_go_to(&r, an_str_view(path));
  an_http_response_free(&r);
  if (!ok) an_stop(line, "goTo needs a page of this site, such as \"/notes\"");
  if (an_web_now->go_to) an_release(an_web_now->go_to);
  an_web_now->go_to = an_keep(path);
  an_web_now->go_for_ever = for_ever;
  if (an_web_now->flash) an_release(an_web_now->flash), an_web_now->flash = NULL;
}

// ---------- Pages with JavaScript ----------

static void an_live_start(int page) {
  an_json_out *o = &an_web_now->data;
  an_web_now->live = page;
  an_json_open(o, '{');
  an_json_put_name(o, "page", 4);
  an_json_put_int(o, page);
  an_json_put_name(o, "home", 4);
  an_web_put_name(o, an_web_site_look->home);
  an_json_put_name(o, "values", 6);
  an_json_open(o, '{');
}

static void an_live_send(const char *name, const an_type *t, const void *place, int line) {
  an_json_put_name(&an_web_now->data, name, (int64_t)strlen(name));
  an_browser_line = line;
  bool ok = an_web_json(&an_web_now->data, t, place, 0);
  an_browser_line = 0;
  if (!ok) an_stop(line, "This value leads back to itself, or it is too deep, so it cannot go to the browser");
}

// A `layout` with parts that change in the browser. It has values of its own, and the page inside has already written its values.
static void an_around_start(int number) {
  an_web_now->data = (an_json_out){0};
  an_web_now->live_count = 0;
  an_live_start(number);
  an_web_now->around = number;
  an_web_now->live = 0; // until the first such part
}
static void an_around_open(int part) {
  char s[80];
  an_put(&an_web_now->body, s, snprintf(s, sizeof s, "<div class=\"an-around\" data-an-around=\"%d\">\n", part));
  an_web_now->live = an_web_now->around;
}
static void an_around_close(void) { an_put_c(&an_web_now->body, "</div>\n"), an_web_now->live = 0; }

// Around everything that comes and goes: `if`, `match`, `for`, and each item of a `for`.
static void an_live_open(void) { if (an_web_now->live) an_put_c(&an_web_now->body, "<!--[-->"); }
static void an_live_close(void) { if (an_web_now->live) an_put_c(&an_web_now->body, "<!--]-->"); }

// A call to a `server fn`. Only our own JavaScript sends this header: a browser asks before another
// website may send it, and the answer is always no. The value shows that the page is not an old one.
// A phone app has no page, so it says "app" instead. A browser cannot say that from another website, and it always adds where
// its page came from, so a call that has one of those is never from an app. See runtime/calls.h.
static bool an_web_from_app(const an_web_call *c) {
  an_view home, other;
  return c->route->is_call && an_http_header(c->request, "x-an-home", &home) && an_view_is(home, "app") && !an_http_header(c->request, "origin", &other) && !an_http_header(c->request, "sec-fetch-site", &other);
}

static void an_web_check_call(an_web_call *c) {
  an_view home;
  if (c->by_form) return an_form_check(c);
  if (!an_http_header(c->request, "x-an-home", &home)) an_web_refuse(c, 403, "This can only be used by the pages of this website");
  else if (!an_web_from_app(c) && !an_view_same(home, an_view_of(an_web_site_look->home))) an_web_refuse(c, 409, "This page is old");
  else if (!c->has_json) an_web_refuse(c, 400, "Send JSON");
}

static void an_web_send_result(const an_web_call *c, an_http_response *out) {
  if (an_offline_send(c, out)) return;
  an_buf b = {0};
  if (c->go_to) { // browser.js opens the page
    an_json_out o = {0};
    const char *reason;
    an_flash_send(c);
    an_json_open(&o, '{'), an_json_put_name(&o, "go", 2), an_json_put_text(&o, c->go_to), an_json_close(&o, '}');
    an_str *json = an_json_done(&o, &reason);
    if (json) an_http_send(out, 200, "application/json; charset=utf-8", an_str_view(json)), an_release(json);
    return;
  }
  an_put_c(&b, "{\"ok\":");
  if (c->answer) an_put(&b, c->answer->data, c->answer->len);
  else an_put_c(&b, "null");
  if (c->seen) an_put_c(&b, ",\"seen\":\""), an_put_c(&b, c->seen), an_put_c(&b, "\"");
  an_put_c(&b, "}");
  an_http_send(out, 200, "application/json; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
}

// ---------- Answering ----------

// tool findTeas ... show TeaCard: one card for each row, for the talk that asked
static void an_talk_card(an_web_call *c, bool open) { an_put_c(&c->body, open ? "<div class=\"an-chat-card\">" : "</div>"); }
static void an_talk_cards(an_web_call *c) {
  if (c->body.len) an_put(c->request->shown, c->body.data, c->body.len);
}

static void an_web_put_file(an_buf *b, const char *open, const char *name, const char *close) {
  an_put_c(b, open);
  an_put_c(b, an_web_site_look->home);
  an_put_c(b, name);
  an_put_c(b, close);
}

// The place that browser.js works in, with the values that it needs.
static void an_web_put_main(an_web_call *c, bool alone) {
  an_buf b = {0};
  if (an_web_site_look->single && !c->data_text) { // a page without `state`. Its number is 0
    char data[200];
    snprintf(data, sizeof data, "{\"page\":0,\"home\":\"%s\",\"values\":{}}", an_web_site_look->home);
    c->data_text = an_from_c(data);
  }
  an_flash_show(c, &b);
  an_put_c(&b, alone ? "<main id=\"an\"" : "<div id=\"an\""); // a layout has its own <main>
  if (c->translated) an_put_c(&b, " data-language=\""), an_put_c(&b, c->language), an_put_c(&b, "\""); // for browser.js
  if (an_web_site_look->offline) {
    char who[33];
    an_offline_who(c, who);
    an_put_c(&b, " data-who=\""), an_put_c(&b, who), an_put_c(&b, "\"");
    if (an_web_who) c->head.personal = true; // another one for the next visitor
  }
  an_put_c(&b, c->data_text ? " tabindex=\"-1\">\n" : ">\n");
  an_put(&b, c->body.data, c->body.len);
  an_put_c(&b, alone ? "</main>\n" : "</div>\n");
  if (c->data_text) {
    an_put_c(&b, "<script type=\"application/json\" id=\"an-data\">");
    an_put(&b, c->data_text->data, c->data_text->len); // json.h writes < > and & as \\u codes
    an_put_c(&b, "</script>\n");
  }
  free(c->body.data);
  c->body = b;
}

static void an_web_send_page(an_web_call *c, an_http_response *out, int status) {
  an_buf *b = &c->head.start;
  if (c->login || c->note_now) c->head.personal = true; // the page or its layout
  an_web_put_file(b, "<link rel=\"stylesheet\" href=\"", "style.css", "\">\n");
  if (an_web_site_look->styled) an_web_put_file(b, "<link rel=\"stylesheet\" href=\"", "app.css", "\">\n");
  // Before the page is drawn, so that it does not flash in the other color.
  if (an_web_site_look->can_switch) an_web_put_file(b, "<script src=\"", "look.js", "\"></script>\n");
  if (c->data_text) {
    an_web_put_file(b, "<script type=\"module\" src=\"", "app.js", "\"></script>\n");
    an_web_put_file(b, "<link rel=\"modulepreload\" href=\"", "browser.js", "\">\n"); // app.js needs it, and the browser would see that only later
    for (const int *n = an_web_site_look->apart; n && *n; n++) {
      char name[24], data[24];
      snprintf(name, sizeof name, "page-%d.js", *n), snprintf(data, sizeof data, "{\"page\":%d,", *n);
      if (!strncmp(c->data_text->data, data, strlen(data))) an_web_put_file(b, "<link rel=\"modulepreload\" href=\"", name, "\">\n");
    }
  }
  if (c->has_table || (an_web_site_look->single && an_web_site_look->table)) an_web_put_file(b, "<script defer src=\"", "table.js", "\"></script>\n");
  if (c->has_form_part || (an_web_site_look->form && (an_web_site_look->single || c->data_text))) an_web_put_file(b, "<script defer src=\"", "form.js", "\"></script>\n");
  if (an_web_site_look->chat && (an_web_site_look->single || (c->body.len && an_http_find((an_view){c->body.data, c->body.len}, an_view_of("class=\"an-chat\""))) || (c->body.len && an_http_find((an_view){c->body.data, c->body.len}, an_view_of("class=\"an-work\""))))) an_web_put_file(b, "<script defer src=\"", "chat.js", "\"></script>\n");
  if (an_offline_count) an_web_put_file(b, "<script defer src=\"", "offline.js", "\"></script>\n");
  an_site_send_page(c->request, out, status, &c->head, &c->body, c->language, c->styled);
}

static void an_web_send_go_to(an_web_call *c, an_http_response *out) {
  if (!an_http_go_to(out, an_str_view(c->go_to))) return;
  if (c->go_for_ever) out->status = 301;
  an_flash_send(c);
}

// The visitor sees a number, and the full problem goes to the program's window.
static an_web_call an_web_find(const an_http_request *r, const an_web_site *site, char allowed[200]);
static void an_web_free(an_web_call *c);
static unsigned long long an_web_log_mistake(const an_http_request *r, int line, const char *message, int64_t len) {
  static unsigned count;
  unsigned long long id = (unsigned long long)time(NULL) * 1000 + ++count % 1000;
  char allowed[200];
  an_web_call found = an_web_find(r, &an_web_all, allowed);
  an_web_save_log("error", found.route, line, 0, message, len);
  an_web_free(&found);
  if (an_task_now) an_task_now->root->trace.problem = id;
  else an_trace.problem = id;
  const char *file = an_file_at(&line);
  fflush(stdout);
  fprintf(stderr, "Error %llu: %.*s\n  in %s", id, (int)(len > 2000 ? 2000 : len), message, file);
  if (line) fprintf(stderr, ", line %d", line);
  fprintf(stderr, ", for %.*s %.*s\n", (int)r->method.len, r->method.data, (int)(r->target.len > 200 ? 200 : r->target.len), r->target.data);
  return id;
}

static void an_web_note(char out[160], unsigned long long id) {
  snprintf(out, 160, "Something went wrong. The number of this problem is %llu.", id);
}

#include "stream.h"
#include "socket.h"

static void an_web_run(an_web_call *c, const an_web_route *route) {
  c->route = route;
  an_now->visit = c;
  route->run(c);
  an_now->visit = NULL;
}

static const an_web_route *an_web_special(int special) {
  for (int i = 0; i < an_web_all.count; i++)
    if (an_web_all.routes[i].special == special) return &an_web_all.routes[i];
  return NULL;
}

// Runs a `layout`, `sitemap` or `page 404`. A mistake in it is only for the log.
static bool an_web_run_special(an_web_call *c, int special) {
  const an_web_route *before = c->route, *route = an_web_special(special);
  if (!route) return false;
  an_web_run(c, route);
  bool ok = !an_failure;
  if (!ok) {
    int line = an_failure_line;
    an_str *m = an_take_failure();
    an_web_log_mistake(c->request, line, m->data, m->len);
    an_release(m);
  }
  c->route = before;
  return ok;
}

static void an_web_clear(an_web_call *c) {
  if (c->offline_row) an_release(c->offline_row), c->offline_row = NULL;
  if (c->ask_answer) an_release(c->ask_answer);
  free(c->said.data);
  c->said = (an_buf){0};
  c->ask_answer = NULL;
  if (c->asked_sum) an_release(c->asked_sum);
  c->asked_sum = NULL;
  an_site_head_free(&c->head);
  free(c->body.data);
  c->body = (an_buf){0};
  an_grow_free(&c->parts.body);
  an_grow_free(&c->parts.style);
  an_grow_free(&c->parts.more);
  an_grow_free(&c->parts.look);
  if (c->live) an_grow_free(&c->data.bytes); // not sent, because of an error or goTo
  c->live = 0;
  if (c->data_text) an_release(c->data_text);
  c->data_text = NULL;
  c->styled = false;
}

// Puts the page inside the layout. False when that went wrong.
static void an_live_close_data(an_web_call *c);
static bool an_web_put_layout(an_web_call *c) {
  bool alone = !an_web_special(AN_WEB_LAYOUT);
  an_web_put_main(c, alone);
  if (alone) return true;
  an_str *go_to = c->go_to;
  c->go_to = NULL; // a layout cannot send people away
  c->content = an_buf_text(&c->body);
  c->head.page_names = c->head.names.len;
  c->body = (an_buf){0};
  c->around = 0;
  bool ok = an_web_run_special(c, AN_WEB_LAYOUT);
  c->live = 0;
  if (c->around) {
    const char *reason;
    an_live_close_data(c);
    an_str *data = an_json_done(&c->data, &reason);
    an_put_c(&c->body, "<script type=\"application/json\" id=\"an-around\">");
    if (data) an_put(&c->body, data->data, data->len), an_release(data);
    else ok = false;
    an_put_c(&c->body, "</script>\n");
  }
  an_release(c->content);
  c->content = NULL;
  if (c->go_to) an_release(c->go_to);
  c->go_to = go_to;
  return ok;
}

static void an_web_plain_problem(an_web_call *c, int status, const char *message, int64_t len) {
  an_web_clear(c);
  c->head.title = an_from_c(c->paused ? "Back soon" : an_http_status_name(status));
  an_put_c(&c->body, "<h1 class=\"an-heading\">");
  an_put(&c->body, c->head.title->data, c->head.title->len);
  an_put_c(&c->body, "</h1>\n<p class=\"an-text\">");
  an_web_escape(&c->body, message, len);
  an_put_c(&c->body, c->paused ? "</p>\n" : "</p>\n<a class=\"an-link\" href=\"/\">Home</a>\n");
}

// First the page of the program for this status, then a simple one, and without the layout when that is broken.
static void an_web_send_problem(an_web_call *c, an_http_response *out, int status, const char *message, int64_t len) {
  if (c->route && c->route->is_call && !c->by_form) {
    an_str *text = an_new_text(len);
    if (len) memcpy(text->data, message, (size_t)len);
    an_call_fail(out, status == 401 ? AN_FAIL_SIGNED_OUT : status == 409 ? AN_FAIL_OLD_PAGE : status == 403 ? AN_FAIL_NOT_ALLOWED : status == 500 ? AN_FAIL_SERVER : c->status ? AN_FAIL_BAD_INPUT : AN_FAIL_PUBLIC, text);
    an_release(text);
    return;
  }
  if (c->wants_page) {
    an_web_clear(c);
    if (c->go_to) an_release(c->go_to), c->go_to = NULL;
    c->message = message, c->message_len = len;
    bool own = an_web_run_special(c, status) || (status == 503 && !c->paused && an_web_run_special(c, 500));
    if (own && c->go_to) {
      an_web_send_go_to(c, out);
      return;
    }
    if (!own) an_web_plain_problem(c, status, message, len);
    if (!an_web_put_layout(c)) an_web_plain_problem(c, status, message, len), an_web_put_main(c, true);
    an_web_send_page(c, out, status);
    return;
  }
  an_json_out o = {0};
  const char *reason;
  an_str *text = an_new_text(len);
  if (len) memcpy(text->data, message, (size_t)len);
  an_json_open(&o, '{');
  an_json_put_name(&o, "error", 5);
  an_json_put_text(&o, text);
  an_release(text);
  an_web_put_mistakes(&o, c);
  an_json_close(&o, '}');
  an_str *json = an_json_done(&o, &reason);
  if (json) an_http_send(out, status, "application/json; charset=utf-8", an_str_view(json)), an_release(json);
  else out->status = 500;
}

// The answer after a mistake in the program, without running any code of the program.
static void an_web_send_plain(an_web_call *c, an_http_response *out, int status, const char *message, int64_t len) {
  if (!c->wants_page) return an_web_send_problem(c, out, status, message, len);
  an_web_plain_problem(c, status, message, len);
  an_web_put_main(c, true);
  an_web_send_page(c, out, status);
}

static void an_web_send_mistake(an_web_call *c, an_http_response *out, int line, const char *message, int64_t len) {
  char b[160];
  an_web_note(b, an_web_log_mistake(c->request, line, message, len));
  an_web_send_problem(c, out, 500, b, (int64_t)strlen(b));
}

// Pages without inputs, and what the `sitemap` of the program adds. A page can be left out with noIndex().
static void an_web_send_sitemap(an_web_call *c, an_http_response *out) {
  an_put_c(&c->body, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n");
  for (int i = 0; i < an_web_all.count; i++) {
    const an_web_route *r = &an_web_all.routes[i];
    if (r->is_page && !r->special && !r->no_index && !strchr(r->path, '{')) an_site_put_address(&c->body, c->request, an_view_of(r->path));
  }
  an_web_run_special(c, AN_WEB_SITEMAP);
  an_put_c(&c->body, "</urlset>\n");
  an_http_send(out, 200, "application/xml; charset=utf-8", (an_view){c->body.data, c->body.len});
}

// Puts the addresses that `sitemap` gives into llms.txt: <url><loc>address</loc></url> becomes - [guide/loops](address)
static void an_web_put_llms_more(an_web_call *c, const an_http_request *r) {
  an_buf before = c->body, home = {0};
  c->body = (an_buf){0};
  an_web_run_special(c, AN_WEB_SITEMAP);
  an_buf more = c->body;
  c->body = before;
  an_site_put_home(&home, r);
  static const char start[] = "<loc>", end[] = "</loc>";
  const int64_t s = sizeof start - 1, e = sizeof end - 1;
  for (int64_t i = 0, count = 0; i + s <= more.len && count < 5000; i++) {
    if (memcmp(more.data + i, start, (size_t)s)) continue;
    int64_t from = i + s, to = from;
    while (to + e <= more.len && memcmp(more.data + to, end, (size_t)e)) to++;
    if (to + e > more.len) break;
    int64_t name = to - from > home.len + 1 && !memcmp(more.data + from, home.data, (size_t)home.len) ? from + home.len + 1 : from;
    an_put_c(&c->body, "- [");
    for (int64_t k = name; k < to; k++) an_put(&c->body, more.data[k] == '[' || more.data[k] == ']' ? " " : more.data + k, 1);
    an_put_c(&c->body, "](");
    for (int64_t k = from; k < to; k++) { // in XML an & is &amp;
      an_put(&c->body, more.data + k, 1);
      if (more.data[k] == '&' && to - k > 4 && !memcmp(more.data + k, "&amp;", 5)) k += 4;
    }
    an_put_c(&c->body, ")\n");
    i = to, count++;
  }
  free(more.data), free(home.data);
}

// llms.txt tells AI assistants what the website is, and which pages it has. The same pages as in the sitemap.
static void an_web_send_llms(an_web_call *c, an_http_response *out) {
  an_str *name = an_web_setting("APP_NAME"), *about = an_web_setting("APP_ABOUT");
  an_view host = {0};
  an_put_c(&c->body, "# ");
  if (name) an_site_put_line(&c->body, name);
  else if (an_http_header(c->request, "host", &host)) an_web_escape(&c->body, host.data, host.len);
  if (about) an_put_c(&c->body, "\n\n> "), an_site_put_line(&c->body, about);
  an_put_c(&c->body, "\n\n## Pages\n\n");
  for (int i = 0; i < an_web_all.count; i++) {
    const an_web_route *r = &an_web_all.routes[i];
    if (!r->is_page || r->special || r->no_index || strchr(r->path, '{')) continue;
    an_put_c(&c->body, "- [");
    an_put_c(&c->body, strcmp(r->path, "/") ? r->path + 1 : "Home");
    an_put_c(&c->body, "](");
    an_site_put_home(&c->body, c->request);
    an_put_c(&c->body, r->path);
    an_put_c(&c->body, ")\n");
  }
  an_web_put_llms_more(c, c->request);
  an_put_c(&c->body, "\n## More\n\n- [All addresses](");
  an_site_put_home(&c->body, c->request);
  an_put_c(&c->body, "/sitemap.xml)\n");
  if (name) an_release(name);
  if (about) an_release(about);
  an_http_send(out, 200, "text/plain; charset=utf-8", (an_view){c->body.data, c->body.len});
}

// Addresses that no page has: automatic files, and /about/ for /about.
static bool an_web_send_extra(an_web_call *c, an_http_response *out) {
  const an_str *path = c->request->path;
  if (an_view_is(an_str_view(path), "/robots.txt")) return an_site_send_robots(c->request, out), true;
  if (an_view_is(an_str_view(path), "/llms.txt") && an_site_for_ai) return an_web_send_llms(c, out), true;
  if (an_view_is(an_str_view(path), "/sitemap.xml")) return an_web_send_sitemap(c, out), true;
  if (path->len < 2 || path->data[path->len - 1] != '/') return false;
  for (int i = 0; i < an_web_all.count; i++) {
    const an_web_route *r = &an_web_all.routes[i];
    if (strcmp(r->method, "GET") || !an_web_matches(r, (an_view){path->data, path->len - 1})) continue;
    const char *end = memchr(c->request->target.data, '?', (size_t)c->request->target.len);
    int64_t len = end ? end - c->request->target.data : c->request->target.len;
    if (c->request->target.data[len - 1] != '/') return false;
    return an_site_moved(c->request, out, c->request->target.data, len - 1), true;
  }
  return false;
}

// A form or script on another website may not change anything here.
static bool an_web_from_elsewhere(const an_http_request *r) {
  an_view origin, host, site;
  if (an_http_header(r, "origin", &origin)) {
    const char *at = origin.len > 3 ? strstr(origin.data, "://") : NULL;
    if (!at || at + 3 > origin.data + origin.len || !an_http_header(r, "host", &host)) return true;
    if (r->secure && at - origin.data != 5) return true; // http://: someone on the way could have written that page
    return !an_view_same((an_view){at + 3, origin.data + origin.len - at - 3}, host);
  }
  return an_http_header(r, "sec-fetch-site", &site) && !an_view_is(site, "same-origin") && !an_view_is(site, "none");
}

static void an_web_read_body(an_web_call *c) {
  an_view type = {0}, first = {0};
  if (!an_web_reads_body(c)) return;
  if (an_http_header(c->request, "content-type", &type)) an_view_next(&type, ';', &first), first = an_view_trim(first);
  if (!c->request->body.len) { // a form can be empty, such as one with only checkboxes
    c->has_form = an_view_is(first, "application/x-www-form-urlencoded");
    return;
  }
  bool files = c->route->file_bytes > 0;
  for (int i = 0; i < c->route->input_count; i++) files |= c->route->inputs[i].rules && c->route->inputs[i].rules->only;
  if (!files && !c->request->work && c->request->body.len > an_web_setup.max_body) {
    an_web_refuse(c, 413, "The request is too big");
    return;
  }
  if (an_view_is(first, "application/json") || c->request->work) {
    an_json_error e;
    c->has_json = an_json_parse_bytes(c->request->body.data, c->request->body.len, NULL, &c->json, &e);
    if (!c->has_json) an_web_refuse(c, 400, "The JSON is not correct in line %d: %s", e.line, e.reason);
    else if (c->json.kind != AN_JSON_OBJECT) an_web_refuse(c, 400, "The JSON must be an object, such as {\"name\": \"Ali\"}");
  } else if (an_view_is(first, "application/x-www-form-urlencoded")) {
    c->has_form = an_http_form(c->request, &c->form);
    if (!c->has_form) an_web_refuse(c, 400, "The form is not correct");
  } else if (an_view_is(first, "multipart/form-data")) {
    const char *problem = an_http_multipart(c->request, &(an_http_upload_limits){200, 50, INT64_MAX}, &c->files); // max_body is the limit
    if (problem) an_web_refuse(c, 400, "%s", problem);
    else c->has_form = an_web_form_of_parts(c);
  } else an_web_refuse(c, 415, "Send a form or JSON");
}

static void an_web_free(an_web_call *c) {
  an_web_clear(c);
  if (c->go_to) an_release(c->go_to);
  if (c->flash) an_release(c->flash);
  if (c->form_done) an_release(c->form_done);
  if (c->answer) an_release(c->answer);
  free(c->login);
  if (c->talk) an_web_talk_over(c->talk);
  if (c->tables) c->free_tables(c->tables);
  an_http_pairs_free(&c->form);
  if (c->has_json) an_json_free(&c->json);
  an_web_free_visit(c);
}

// Finds the route. When there is none, `allowed` gets the methods that this address does have.
static an_web_call an_web_find(const an_http_request *r, const an_web_site *site, char allowed[200]) {
  an_web_call c = {.request = r, .site = site};
  an_web_find_address(&c);
  an_view accept, method = r->method;
  *allowed = 0;
  if (an_view_is(method, "HEAD")) method = an_view_of("GET");
  if (an_http_header(r, "accept", &accept)) c.wants_page = an_http_find(accept, an_view_of("text/html"));
  for (int i = 0; i < site->count; i++) {
    const an_web_route *route = &site->routes[i];
    if (route->socket && !an_view_is(method, "SOCKET")) continue; // a page can have the same address
    if (!an_web_matches(route, an_str_view(r->path))) continue;
    if (method.len != (int64_t)strlen(route->method) || memcmp(method.data, route->method, (size_t)method.len)) {
      size_t n = strlen(allowed);
      if (!strstr(allowed, route->method)) snprintf(allowed + n, 200 - n, "%s%s", n ? ", " : "", route->method);
    } else if (!c.route || an_web_better(route, c.route)) c.route = route;
  }
  c.wants_page |= c.route && c.route->is_page;
  return c;
}

// A visit was stopped by a mistake, such as dividing by zero. All that it was using is freed already.
// The answer is a simple page. When the program has its own page for this, an_web_nicer makes that one.
static void an_web_mistake(const an_http_request *r, an_http_response *out, void *data, int status, const char *reason, int line) {
  char allowed[200], note[160];
  an_https_mark(r, out);
  an_web_call c = an_web_find(r, data, allowed);
  an_web_note(note, an_web_log_mistake(r, line, reason, (int64_t)strlen(reason)));
  if (c.wants_page && (an_web_special(500) || an_web_special(AN_WEB_LAYOUT))) memcpy(out->note, note, sizeof note);
  if (c.route) an_web_allow_other(&c, c.route->from, out);
  an_web_send_plain(&c, out, status, note, (int64_t)strlen(note));
  an_web_log(&c, status, an_net_ms());
  an_web_free(&c);
}

// In a new task. When a mistake stops this too, the visitor gets the simple page.
static void an_web_nicer(const an_http_request *r, an_http_response *out, void *data) {
  char allowed[200];
  an_web_call c = an_web_find(r, data, allowed);
  const an_http_response *plain = &out->conn->plain;
  c.response = out;
  an_https_mark(r, out);
  an_web_send_problem(&c, out, plain->status, plain->note, (int64_t)strlen(plain->note));
  an_web_free(&c);
  an_check_owner(2 * out->headers.count);
}

// The browser asks if another website may use this address.
static void an_web_answer_question(an_web_call *c, an_http_response *out) {
  if (!c->from_other) { out->status = 403; return; }
  an_http_set_header(out, an_view_of("Access-Control-Allow-Methods"), an_view_of(c->route->method));
  an_http_set_header(out, an_view_of("Access-Control-Allow-Headers"), an_view_of("Content-Type, Authorization"));
  an_http_set_header(out, an_view_of("Access-Control-Max-Age"), an_view_of("600"));
  out->status = 204;
}

static void (*an_web_work_over)(an_web_call *c); // set by work.h
static void (*an_action_over)(const an_web_call *c, bool worked); // set by ai.h
static void an_web_answer_failure(an_web_call *c, an_http_response *out) {
  if (c->ask_answer) { // the person must say yes first
    an_release(an_take_failure());
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
    an_http_send(out, c->ask_status, "application/json; charset=utf-8", an_str_view(c->ask_answer));
    return;
  }
  bool is_public = an_failure_public;
  int line = an_failure_line;
  an_str *m = an_take_failure();
  if (is_public && !strcmp(an_failure_about, "missing") && c->answer_status < 400) c->answer_status = 404; // see markdown.h
  if (is_public && c->route->is_call && !c->by_form) an_web_send_problem(c, out, 400, m->data, m->len); // before a mistake sets the status
  else if (is_public) {
    bool at_field = an_web_failed.message == m && an_web_failed.line == line;
    char field[101] = "";
    if (at_field) snprintf(field, sizeof field, "%.*s", (int)an_web_failed.field->len, an_web_failed.field->data);
    if (c->row_message == m && c->row_line == line) {
      for (int i = 0; i < c->row_mistakes.count; i++) an_http_pairs_add(&c->mistakes, an_keep(c->row_mistakes.items[i].name), an_keep(c->row_mistakes.items[i].value));
    } else an_web_wrong_text(c, field, an_keep(m));
    if (!an_web_send_back(c, out)) an_web_send_problem(c, out, c->answer_status >= 400 ? c->answer_status : 400, m->data, m->len);
  } else { // nothing that the program said about its answer counts now
    an_http_pairs_free(&out->headers);
    an_web_allow_other(c, c->route->from, out);
    an_web_send_mistake(c, out, line, m->data, m->len);
  }
  an_release(m);
}

#include "send_zip.h"
#include "picture_sizes.h"
#include "steps.h"
#include "mcp.h"
#include "docs.h"
#include "live.h"
#include "static_page.h"
#include "numbers.h"

// The files in the folder public stay, because the own page of the website can use them. But not its pages.
static bool an_pause_shows(const an_http_request *r) {
  an_view end = an_web_name_end(an_str_view(r->path));
  return end.len && memchr(r->path->data, '.', (size_t)r->path->len) && !an_view_is(end, "html") && !an_view_is(end, "htm") && an_site_is_public(r);
}

// True when the visitor has the answer.
static bool an_pause_answer(an_web_call *c, an_http_response *out) {
  const an_http_request *r = c->request;
  an_view path = an_str_view(r->path);
  int64_t start = (int64_t)strlen(AN_PAUSE_PATH);
  if (path.len > start && !memcmp(path.data, AN_PAUSE_PATH, (size_t)start) && an_pause_same((an_view){path.data + start, path.len - start})) {
    an_now->visit = c;
    an_web_put_cookie(AN_PAUSE_COOKIE, (int64_t)strlen(AN_PAUSE_COOKIE), an_view_of(an_pause.secret), 7 * 86400);
    an_now->visit = NULL;
    c->go_to = an_from_c("/");
    an_web_send_go_to(c, out);
    return true;
  }
  if (an_pause_may_look(r) || an_pause_shows(r)) return false;
  c->paused = true;
  an_http_set_header(out, an_view_of("Retry-After"), an_view_of("120"));
  an_web_send_problem(c, out, 503, an_pause.text, (int64_t)strlen(an_pause.text));
  return true;
}

// Open connections end now. Their browsers try again until the website is back.
static void an_pause_began(void) {
  for (an_web_listener *l = an_web_listeners; l; l = l->next) l->lost = true, an_wake(l->task);
}

// Runs in its own task, so other visitors go on while this one waits.
static void an_web_handle(const an_http_request *r, an_http_response *out, void *data) {
  const an_web_site *site = data;
  int64_t started = an_net_ms();
  an_web_visits++;
  if (an_cores) __atomic_add_fetch(&an_cores->visits, 1, __ATOMIC_RELAXED);
  char allowed[200];
  an_https_mark(r, out);
  if (an_https_proof(r, out)) return;
  if (an_numbers_answer(r, out)) return;
  bool paused = an_paused();
  if (!paused && an_mcp_handle(r, out, site)) return;
  an_http_request asked = *r;
  bool question = an_view_is(r->method, "OPTIONS") && an_http_header(r, "access-control-request-method", &asked.method);
  bool socket = an_socket_asked(r) && an_socket_is_at(site, r);
  if (socket) asked.method = an_view_of("SOCKET");
  else if (an_view_is(r->method, "SOCKET")) asked.method = an_view_of("-"); // only this server says that
  an_web_call c = an_web_find(&asked, site, allowed);
  c.request = r;
  c.response = out;
  if (c.route && c.route->only_talk && !r->shown && !an_talk_here && !(an_web_testing && !c.route->tool)) c.route = NULL, *allowed = 0;
  if (c.route && c.route->task && !r->work) c.route = NULL, *allowed = 0;
  if (an_trace.open && c.route && !c.route->socket && !c.route->is_stream) an_trace.open('s', c.route->method, c.route->path, r); // not for connections that stay open
  an_language_choose(&c);
#ifdef AN_DEV
  if (an_dev_answer(r, out)) return;
#endif
  if (an_check_memory && an_view_is(an_str_view(r->path), "/-stop")) an_http_stop(an_web_server); // only for our own tests
  bool get = an_view_is(r->method, "GET") || an_view_is(r->method, "HEAD"), exact = c.route && !strchr(c.route->path, '{');
  bool health = !c.route && !*allowed && an_view_is(r->method, "GET") && an_view_is(an_str_view(r->path), "/-health");
  if (get && (an_site_send_code(r, out) || an_offline_answer(r, out))) return;
  if (paused && !health && an_pause_answer(&c, out)) {
    if (c.paused) an_web_log(&c, out->status, started); // the other address has the secret
    return an_web_free(&c);
  }
  if (paused && an_mcp_handle(r, out, site)) return an_web_free(&c);
  // An answer without a page or api. For those, the steps run later, after `limit` and the form.
  if (an_web_steps && !question && !health && (!c.route || (get && !exact && (an_docs_rest(r) || (an_install_icon && an_view_is(an_str_view(r->path), AN_INSTALL_ADDRESS)) || an_site_is_public(r)))) && !an_web_before(&c, out, true)) return an_web_done(&c, out, started);
  if (get && *an_docs_path && !exact && an_docs_rest(r)) {
    an_web_run(&c, &an_docs_route);
    if (an_failure) an_web_answer_failure(&c, out);
    return an_web_done(&c, out, started);
  }
  if (get && an_install_icon && !exact && an_install_answer(r, out)) return an_web_done(&c, out, started);
  // A file is chosen before a page such as /{name}, but after a page with exactly this address.
  if (get && !exact && an_site_send_public(r, out, c.guarded)) return an_web_done(&c, out, started);
  if (get && !c.route && !*allowed && an_web_send_extra(&c, out)) return an_web_done(&c, out, started);
  if (!c.route) {
    if (health) {
      an_http_send(out, 200, "text/plain; charset=utf-8", an_view_of("ok"));
      return;
    }
    if (*allowed) an_http_set_header(out, an_view_of("Allow"), an_view_of(allowed));
    bool only_socket = !*allowed && an_socket_is_at(site, r);
    const char *m = *allowed ? "This address cannot be used in this way" : only_socket ? "This address is only for a WebSocket" : "This page does not exist";
    an_web_send_problem(&c, out, *allowed ? 405 : only_socket ? 400 : 404, m, (int64_t)strlen(m));
    return an_web_done(&c, out, started);
  }
  an_view own;
  c.by_form = c.route->is_form && !question && !an_http_header(r, "x-an-home", &own);
  c.from_other = an_web_allow_other(&c, c.route->from, out);
  if (question) {
    an_web_answer_question(&c, out);
    an_web_log(&c, out->status, started);
    an_web_free(&c);
    return;
  }
  int wait = an_web_over_limit(&c, (int)(c.route - site->routes));
  if (wait) {
    char seconds[16];
    snprintf(seconds, sizeof seconds, "%d", wait);
    an_http_set_header(out, an_view_of("Retry-After"), an_view_of(seconds));
    an_web_refuse(&c, 429, "Too many requests. Try again in %d second%s", wait, wait == 1 ? "" : "s");
  }
  if (!c.route->hook && !c.route->by_token && (c.route->socket || an_web_reads_body(&c)) && !c.from_other && an_web_from_elsewhere(r)) an_web_refuse(&c, 403, "This request came from another website");
  if (!c.status && !c.route->hook) an_web_read_body(&c);
  if (c.route->is_call && !c.status) an_web_check_call(&c);
  an_live_run follow = {0};
  int64_t versions[AN_DATA_TABLES + 1];
  bool lives = c.route->is_call && !c.status && an_web_from_app(&c) && an_live_call(&c, &follow, versions);
  an_view follows;
  if (c.route->is_page && !c.status && get && an_http_header(r, "x-an-live", &follows)) {
    if (an_web_from_elsewhere(r)) an_web_refuse(&c, 403, "This request came from another website");
    else an_live_serve(&c, follows);
    if (c.status) an_web_send_problem(&c, out, c.status, c.problem, (int64_t)strlen(c.problem));
    return an_web_done(&c, out, started);
  }
  if (an_web_steps && !c.status && !an_web_before(&c, out, false)) return an_web_done(&c, out, started);
  if (!c.status && c.route->hook) an_webhook_open(&c);
  if (c.route->is_stream && !c.status) an_web_hold(&c);
  an_browser_line = 0;

  struct an_kept_visit kept;
  kept.on = false;
  if (c.route->fixed && !c.status && an_kept_start(&c, out, &kept)) {
    an_web_done(&c, out, started);
    if (!an_web_testing) an_check_owner(2 * out->headers.count);
    return;
  }

  if (!c.status && !c.hook_repeated) an_web_run(&c, c.route);
  bool worked = !an_failure && !c.status;
  if (r->work && an_web_work_over) an_web_work_over(&c);
  if (c.route->action && an_action_over && !c.status) an_action_over(&c, worked);
  int status = c.answer_status ? c.answer_status : 200;
  bool sent = false; // a page without a mistake
  if (c.route->socket && an_stream_started(&c)) {} // it has said everything
  else if ((c.route->is_stream || (c.talked && an_stream_started(&c))) && !c.go_to && an_stream_end(&c)) {}
  else if (an_failure) an_web_answer_failure(&c, out);
  else if (c.status == 400 && c.mistakes.count) {
    if ((c.route->is_call && !c.by_form) || !an_web_send_back(&c, out)) an_web_send_problem(&c, out, 400, c.mistake_text.data, c.mistake_text.len);
  } else if (c.status) an_web_send_problem(&c, out, c.status, c.problem, (int64_t)strlen(c.problem));
  else if (c.by_form) an_form_answer(&c, out);
  else if (c.go_to && !c.route->is_call) an_web_send_go_to(&c, out);
  else if (c.route->is_call) {
    char seen[1100];
    if (lives) an_live_call_seen(&follow, versions, seen, sizeof seen), c.seen = seen;
    an_web_send_result(&c, out);
    c.seen = NULL;
  } else if (c.route->is_page && c.sends_file) {
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
    an_web_answer_own(&c, out, status);
  } else if (c.route->is_page) {
    const char *reason = NULL;
    if (c.live) an_live_close_data(&c), c.data_text = an_json_done(&c.data, &reason), c.live = 0;
    if (reason) an_web_send_mistake(&c, out, 0, reason, (int64_t)strlen(reason));
    else if (an_web_put_layout(&c)) an_web_send_page(&c, out, status), sent = true;
    else an_web_send_problem(&c, out, 500, "Something went wrong", 20);
  }
  else if (c.room) an_web_answer_live(&c);
  else if (an_web_answer_own(&c, out, status)) {}
  else if (c.said.len) an_http_send(out, status, "application/x-ndjson; charset=utf-8", (an_view){c.said.data, c.said.len});
  else if (c.answer) an_http_send(out, status, "application/json; charset=utf-8", an_str_view(c.answer));
  else out->status = c.answer_status ? c.answer_status : 204;
  if (kept.on) an_kept_end(&c, out, &kept, sent);
  if (c.route->hook) an_webhook_close(&c, worked && out->status < 300);
  bool is_inside = c.route->tool || r->work; // the message around a tool, and the work around a step, still have their own values
  an_web_done(&c, out, started);
  if (!is_inside && !an_web_testing) an_check_owner(2 * out->headers.count);
}

// ---------- The server ----------

#ifdef AN_PARTS_PAGE // asaan parts
#ifdef _WIN32
__declspec(dllimport) HINSTANCE WINAPI ShellExecuteA(HWND, LPCSTR, LPCSTR, LPCSTR, LPCSTR, INT); // shellapi.h is not in the small gcc of the setup
#endif
static void an_web_show(long port) { // in the browser
  char address[60];
  if (getenv("ASAAN_NO_BROWSER")) return; // for the tests
  snprintf(address, sizeof address, "http://localhost:%ld", port);
#ifdef _WIN32
  ShellExecuteA(NULL, "open", address, NULL, NULL, SW_SHOWNORMAL);
#else
#ifdef __APPLE__
  const char *program = "open";
#else
  const char *program = "xdg-open";
  if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return;
#endif
  if (!fork()) {
    if (freopen("/dev/null", "w", stderr) && freopen("/dev/null", "w", stdout)) execlp(program, program, address, (char *)NULL);
    _exit(1);
  }
#endif
}
#endif

static void an_web_serve(const an_web_route *routes, int count) {
  an_web_all = (an_web_site){routes, count};
  const char *reason;
  char message[300], host[100];
  bool is_copy = an_cores_begin();
  if (an_cores) an_data_versions = an_cores->data;
  if (is_copy) memcpy(an_web_setup.key, an_cores->key, sizeof an_web_setup.key), an_web_setup.has_key = true;
  an_web_setup_start();
  an_numbers_start();
  if (an_cores && !is_copy) memcpy(an_cores->key, an_web_setup.key, sizeof an_cores->key);
  uint64_t shape = 1; // of this version of the program
  for (int i = 0; i < count; i++) shape = an_site_hash(routes[i].path, (int64_t)strlen(routes[i].path)) ^ shape * 1099511628211u;
  an_servers_start(an_web_setup.key, shape);
  an_https_start();
  long port = (long)an_web_setting_number("PORT", an_https.keys ? 443 : 8080, 1, 65535);
  an_str *host_text = an_web_setting("HOST");
  snprintf(host, sizeof host, "%.*s", host_text ? (int)host_text->len : 0, host_text ? host_text->data : "");
  if (host_text) an_release(host_text);
  an_http_limits limits = an_http_normal;
  limits.max_connections = (int)an_web_setting_number("MAX_CONNECTIONS", limits.max_connections, 10, 50000);
  an_web_most_listeners = limits.max_connections / 5 * 4;
  an_web_most_held = (int)an_web_setting_number("CONNECTIONS_PER_VISITOR", 50, 1, 50000);
  an_socket_most_frames = (int)an_web_setting_number("SOCKET_MESSAGES", 50, 1, 1000);
  an_socket_most_bytes = an_web_setting_number("SOCKET_KB", 64, 1, 1000) << 10;
  limits.max_body = an_web_most_body(&an_web_all);
  if (limits.max_memory < limits.max_body * 2) limits.max_memory = limits.max_body * 2;
  limits.work.time_ms = (int)an_web_setting_number("MAX_SECONDS", 30, 1, 3600) * 1000;
  if (limits.work.memory < limits.max_body * 3) limits.work.memory = limits.max_body * 3;
  an_site_start();
#ifdef AN_DEV
  an_str *port_text = an_web_setting("PORT");
  bool is_chosen = port_text != NULL;
  if (port_text) an_release(port_text);
  if (!is_chosen) an_web_server = an_dev_listen(*host ? host : NULL, &port, &limits, an_web_handle, &an_web_all, &reason);
  else
#endif
  if (is_copy) an_http_door = an_cores_door(), port = an_cores->port;
  an_http_together = an_cores;
#ifdef _WIN32
  if (an_cores) an_http_alone = an_cores_alone;
#endif
  if (!an_web_server) an_web_server = is_copy && an_http_door == AN_NO_NET ? NULL : an_http_listen(*host ? host : NULL, (int)port, &limits, an_web_handle, &an_web_all, &reason);
  an_http_door = AN_NO_NET;
  if (!an_web_server && is_copy) an_stop(0, "This copy of the website got no connection to its visitors");
  if (!an_web_server) {
    snprintf(message, sizeof message, "The website could not start on port %lld: %s\nTo use another port, write app.start(port: 8081) in the program, or set PORT. For example: " AN_WEB_PORT_EXAMPLE, (long long)port, reason);
    an_stop(0, message);
  }
  bool https = an_https.keys;
  an_https_begin(an_web_server, *host ? host : NULL, port);
  an_web_server->mistake = an_web_mistake;
  an_web_server->nicer = an_web_nicer;
  an_http_stop_on_ctrl_c(an_web_server);
  an_web_jobs_end = false;
  an_webhook_look(&an_web_all);
  if (an_trace.start) an_trace.start();
  an_queue_start();
  an_cores_go(an_web_server);
  an_servers_go();
  char shown[20] = "";
  if (!https || port != 443) snprintf(shown, sizeof shown, ":%ld", port);
#ifdef _WIN32
  const wchar_t *place = is_copy ? NULL : _wgetenv(L"ASAAN_SERVER_FILE"); // the screens of the same program wait for it
  FILE *to = place && *place ? _wfopen(place, L"wb") : NULL;
  if (to) fprintf(to, "%s://%s%s\n", https ? "https" : "http", *host && strcmp(host, "0.0.0.0") && !strchr(host, ':') ? host : "localhost", shown), fclose(to);
#endif
  if (!is_copy) printf("Your website is ready: %s://localhost%s\n", https ? "https" : "http", shown);
  if (an_cores && !is_copy) printf("It uses %d cores.\n", an_cores->count);
  if (an_https.own && !is_copy) puts("Only this computer made its certificate, so your browser warns you once. Choose to go on.");
  if (an_paused() && !is_copy) puts("It is paused, so visitors see one page. To open it: asaan resume");
#ifdef AN_PARTS_PAGE
  an_web_show(port);
#endif
  if (!is_copy) puts("Press Ctrl+C to stop it.");
  fflush(stdout);
  an_print_at_once = true;
  an_web_began = an_net_ms();
  if (!is_copy) an_web_jobs_start(); // with more copies, only the first does this
  an_http_run(an_web_server);
  an_web_server = NULL;
  an_https_end();
  an_web_jobs_end = true;
  an_servers_let_go();
  if (an_trace.last) an_trace.last();
  if (!an_loop_end(10000)) an_stop(0, "Some work did not stop in time");
  if (an_trace.end) an_trace.end();
  an_queue_end();
  an_cores_end();
  an_web_setup_end();
}

#include "visit.h"

// Who changes something, and where: for the history of a table.
static int64_t an_web_who_changes(char *place, size_t room) {
  an_web_call *c = an_web_now;
  if (!c) return an_now && an_now->work ? snprintf(place, room, "job %s", an_now->work) : 0, 0;
  if (c->route) snprintf(place, room, "%s %s", c->route->method, c->route->path);
  if (!c->who_known && an_web_who) c->who = an_web_who(), c->who_known = c->who != 0;
  return c->who;
}

// What another copy of this website said.
static void an_cores_heard(int kind, an_view one, an_view two) {
  if (kind == AN_CORES_ROOM) an_web_message_here(one, two);
  if (kind == AN_CORES_SOCKET) an_rooms_heard(one, two, an_cores_at);
  if (kind == AN_CORES_CACHE && an_cores_cache) an_cores_cache(one);
  if (kind == AN_CORES_MISSED) an_cores_missed();
}

// Too many messages came at once. These visitors connect again, and nothing old stays in the cache.
static void an_cores_missed(void) {
  for (an_web_listener *l = an_web_listeners; l; l = l->next) l->lost = true, an_wake(l->task);
  an_rooms_missed(an_cores_at);
  if (an_cores_cache) an_cores_cache((an_view){"", 0});
}

// Another copy ended by mistake, so nobody is connected to it any more.
static void an_cores_lost(int copy) { an_rooms_tell((an_rooms_head){.what = AN_ROOMS_GONE, .lines = copy}, (an_view){0}, (an_view){0}, (an_view){0}); }
static void an_cores_new(void) { an_rooms_ask(); }

// ---------- What other servers said ----------

static void an_servers_give(int kind, an_view one, an_view two) { // to all copies here
  if (an_cores) an_cores_put(kind, one, two, -1), an_cores_read(false);
  else an_cores_at = ++an_socket_number, an_cores_heard(kind, one, two);
}

// Every copy of another server gets a number after those of this server. -1: unknown, or there are too many.
static int an_servers_copy(uint64_t server, int core, bool make) {
  int free = -1;
  for (int i = 0; i < AN_SERVERS_COPIES; i++) {
    if (an_servers.copies[i].server == server && an_servers.copies[i].core == core) return (an_cores ? an_cores->count : 1) + i;
    if (!an_servers.copies[i].server && free < 0) free = i;
  }
  static bool said;
  if (make && free < 0 && !said) said = true, fprintf(stderr, "Warning: the other servers have more than %d copies together, so `online` does not count all visitors\n", AN_SERVERS_COPIES);
  if (!make || free < 0) return -1;
  an_servers.copies[free].server = server, an_servers.copies[free].core = core, an_servers.copies[free].heard = an_net_ms();
  return (an_cores ? an_cores->count : 1) + free;
}

static void an_servers_look(bool all) {
  for (int i = 0; i < AN_SERVERS_COPIES; i++) {
    if (!an_servers.copies[i].server || (!all && an_net_ms() - an_servers.copies[i].heard < AN_SERVERS_GONE_MS)) continue;
    an_servers.copies[i].server = 0;
    an_rooms_head gone = {.what = AN_ROOMS_GONE, .core = -1, .lines = (an_cores ? an_cores->count : 1) + i};
    an_servers_give(AN_CORES_SOCKET, (an_view){(char *)&gone, sizeof gone}, an_view_of(""));
  }
}

// The connection is there. `again`: nobody knows what was said in the meantime.
static void an_servers_joined(bool again) {
  if (!again) { an_rooms_ask(); return; }
  for (int i = 0; i <= AN_DATA_TABLES; i++) __atomic_add_fetch(&an_data_versions[i], 1, __ATOMIC_SEQ_CST);
  for (int i = 0; i < AN_REMAKES; i++) __atomic_add_fetch(&an_kept_remade()[i], 1, __ATOMIC_SEQ_CST);
  an_servers_look(true);
  an_servers_give(AN_CORES_MISSED, an_view_of(""), an_view_of(""));
}

static void an_servers_news(const an_servers_head *h, an_view one, an_view two) {
  for (int i = 0; i < AN_SERVERS_COPIES; i++) if (an_servers.copies[i].server == h->server) an_servers.copies[i].heard = an_net_ms();
  if (h->kind == AN_CORES_ROOM || h->kind == AN_CORES_CACHE) an_servers_give(h->kind, one, two);
  if (h->kind == AN_SERVERS_MISSED) an_servers_joined(true);
  if (h->kind == AN_SERVERS_CHANGED && one.len == AN_DATA_TABLES + 1 && two.len == AN_REMAKES) {
    for (int i = 0; i <= AN_DATA_TABLES; i++) if (one.data[i]) __atomic_add_fetch(&an_data_versions[i], 1, __ATOMIC_SEQ_CST);
    for (int i = 0; i < AN_REMAKES && h->routes == an_servers.routes; i++) if (two.data[i]) __atomic_add_fetch(&an_kept_remade()[i], 1, __ATOMIC_SEQ_CST);
  }
  an_rooms_head in;
  if (h->kind != AN_CORES_SOCKET || h->routes != an_servers.routes || one.len < (int64_t)sizeof in || one.len > (int64_t)sizeof in + 2 * AN_ROOM_NAME + 2) return;
  char b[sizeof in + 2 * AN_ROOM_NAME + 2];
  memcpy(b, one.data, (size_t)one.len), memcpy(&in, b, sizeof in);
  in.except = 0; // the numbers of connections count on each server from the start
  if (in.what == AN_ROOMS_GONE && (in.lines = an_servers_copy(h->server, in.lines, false)) < 0) return;
  in.core = an_servers_copy(h->server, in.core, in.what == AN_ROOMS_HERE);
  if (in.what == AN_ROOMS_HERE && in.core < 0) return;
  memcpy(b, &in, sizeof in);
  an_servers_give(AN_CORES_SOCKET, (an_view){b, one.len}, two);
}

#include "parts.h"

#pragma GCC diagnostic pop
#endif
