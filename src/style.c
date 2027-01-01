// The look of pages: the ready parts of the screen, `style`, `theme`, and the CSS for them.
#include "asaan.h"
#include "tools.h"
#include "packages.h"
#include "../runtime/icons.h"
#include "../runtime/style.h"
#include <stdlib.h>
#include <string.h>

const char *style_css_text = "", *look_js_text = "", *table_js_text = "", *form_js_text = "", *form_more_js_text = "", *chat_js_text = "", *voice_js_text = "", *work_js_text = "", *docs_js_text = "", *docs_css_text = "";

// ---------- The parts ----------
// parts.h has functions with the same names, which make the HTML. The inputs go to them in this order.

#define TEXT(name) {name, PART_TEXT, false, NULL, NULL, false}
#define NEEDED(name, kind) {name, kind, true, NULL, NULL, false}
#define NORMAL(name, kind, normal) {name, kind, false, normal, NULL, false}
#define CHOICE(name, list) {name, PART_CHOICE, false, NULL, list, false}
#define FLAG(name) NORMAL(name, PART_BOOL, "false")
#define MORE(name, kind) {name, kind, false, NULL, NULL, true} // see src/form_check.h and an_more in screen.h
#define FIELD MORE("message", PART_TEXT), MORE("hint", PART_TEXT), MORE("rules_", PART_TEXT)
#define WRITTEN MORE("before", PART_TEXT), MORE("after", PART_TEXT), MORE("readOnly", PART_BOOL), MORE("showCount", PART_BOOL), MORE("clear", PART_BOOL), {"fill", PART_TEXT, false, NULL, NULL, true}, {"keyboard", PART_TEXT, false, NULL, NULL, true}, {"focus", PART_BOOL, false, NULL, NULL, true}
#define BIND {"bind", PART_BIND, false, NULL, NULL, false}
#define KEY {"onKey", PART_KEY, false, NULL, NULL, false}
#define MOODS "info;good;warning;bad;"

const ScreenPart screen_parts[] = {
  // Places
  {"column", "column(gap: 2) { }", 2, 0, NULL, {{0}}},
  {"row", "row(gap: 2) { }", 2, 0, NULL, {{0}}},
  {"box", "box(padding: 4) { }", 2, 0, NULL, {{"draggable", PART_DRAG, false, NULL, NULL, false}, {"onDrop", PART_DROP, false, NULL, NULL, false}, KEY}},
  {"grid", "grid(columns: 3) { }", 2, 0, NULL, {NORMAL("columns", PART_INT, "3")}},
  {"section", "section(\"Our menu\") { }", 2, 1, NULL, {TEXT("title"), TEXT("text"), TEXT("id")}},
  {"card", "card(\"Tea\") { text(\"Hot and fresh\") }", 2, 1, NULL, {TEXT("title"), TEXT("image"), TEXT("label")}},
  {"hero", "hero(\"Fresh bread\", text: \"Every morning\") { link(\"Order\", to: \"/order\", kind: \"main\") }", 1, 1, NULL,
   {NEEDED("title", PART_TEXT), TEXT("text"), TEXT("image"), TEXT("label")}},
  {"menu", "menu(\"My shop\") { link(\"Prices\", to: \"/prices\") }", 2, 1, NULL, {NEEDED("name", PART_TEXT), TEXT("to")}},
  {"footer", "footer { text(\"My shop, Lahore\") }", 2, 0, NULL, {{0}}},
  {"tabs", "tabs { tab(\"First\") { } }", 2, 0, NULL, {{0}}},
  {"tab", "tab(\"First\") { }", 2, 1, "tabs", {NEEDED("title", PART_TEXT)}},
  {"accordion", "accordion(\"A question\") { text(\"The answer\") }", 2, 1, NULL, {NEEDED("title", PART_TEXT), FLAG("open")}},
  {"dialog", "dialog(\"Read more\") { text(\"More\") }", 2, 1, NULL, {NEEDED("button", PART_TEXT), TEXT("title")}},
  {"dropdown", "dropdown(\"Options\") { link(\"Settings\", to: \"/settings\") }", 2, 1, NULL, {NEEDED("title", PART_TEXT)}},
  {"tooltip", "tooltip(\"Remove it\") { icon(\"trash\") }", 2, 1, NULL, {NEEDED("text", PART_TEXT), FLAG("focus")}}, // focus: made by the checker
  {"empty", "empty(\"No orders yet\", icon: \"cart\") { link(\"Show the menu\", to: \"/menu\") }", 1, 1, NULL, {NEEDED("title", PART_TEXT), TEXT("text"), {"icon", PART_ICON, false, NULL, NULL, false}}},
  {"form", "form(save) { }, with your `server fn`, or: form(to: \"/add\") { }", 2, 0, NULL, {TEXT("to"), CHOICE("method", "post;get;"), TEXT("tool"), {"onSubmit", PART_EVENT, false, NULL, NULL, false}, {"draft", PART_BOOL, false, NULL, NULL, true}, {"askToLeave", PART_BOOL, false, NULL, NULL, true}, MORE("done", PART_TEXT), MORE("onDone", PART_EVENT), MORE("rules_", PART_TEXT)}},
  {"rows", "rows(\"items\") { input(label: \"Name\", name: \"name\") }", 2, 1, NULL,
   {NEEDED("name", PART_TEXT), TEXT("label"), NORMAL("min", PART_INT, "1"), NORMAL("max", PART_INT, "50"), TEXT("add"), {"values", PART_LIST, false, NULL, NULL, false}}},
  {"showWhen", "showWhen(\"kind\", is: \"company\") { input(label: \"Company\", name: \"company\") }", 2, 1, NULL, {NEEDED("field", PART_TEXT), TEXT("is")}},
  {"step", "form(save) { step(\"Your name\") { } step(\"Address\") { } button(\"Send\") }", 2, 1, "form", {NEEDED("title", PART_TEXT), TEXT("text")}},
  // Content
  {"heading", "heading(\"Notes\", level: 2)", 0, 1, NULL, {NEEDED("text", PART_TEXT), NORMAL("level", PART_INT, "1")}},
  {"text", "text(\"Hello\")", 0, 1, NULL, {NEEDED("text", PART_TEXT)}},
  {"link", "link(\"Home\", to: \"/\")", 0, 2, NULL, {NEEDED("text", PART_TEXT), NEEDED("to", PART_TEXT), CHOICE("kind", "main;button;")}},
  {"button", "button(\"Save\")", 0, 1, NULL, {NEEDED("text", PART_TEXT), CHOICE("kind", "main;plain;danger;"), FLAG("disabled"), {"onClick", PART_EVENT, false, NULL, NULL, false}}},
  {"image", "image(\"/tea.jpg\", label: \"A cup of tea\")", 0, 1, NULL, {NEEDED("src", PART_TEXT), NEEDED("label", PART_TEXT), FLAG("first"), {"from", PART_TEXT, false, NULL, NULL, 2}, {"sizes", PART_SIZES, false, NULL, NULL, 2}}},
  {"video", "video(\"/film.mp4\", label: \"How we bake\")", 0, 1, NULL, {NEEDED("src", PART_TEXT), NEEDED("label", PART_TEXT)}},
  {"icon", "icon(\"cart\")", 0, 1, NULL, {NEEDED("name", PART_ICON), TEXT("label")}},
  {"badge", "badge(\"New\", kind: \"good\")", 0, 1, NULL, {NEEDED("text", PART_TEXT), CHOICE("kind", MOODS)}},
  {"alert", "alert(\"Saved\", kind: \"good\")", 0, 1, NULL, {NEEDED("text", PART_TEXT), CHOICE("kind", MOODS)}},
  {"avatar", "avatar(\"Sara Khan\")", 0, 1, NULL, {NEEDED("name", PART_TEXT), TEXT("image")}},
  {"loading", "loading(\"One moment\")", 0, 1, NULL, {NEEDED("text", PART_TEXT)}},
  {"progress", "progress(40, label: \"Done\")", 0, 1, NULL, {NEEDED("value", PART_FLOAT), NEEDED("label", PART_TEXT), NORMAL("max", PART_FLOAT, "100")}},
  {"table", "table([\"Name\", \"Price\"], [[\"Tea\", \"50\"]])", 0, 2, NULL, {NEEDED("columns", PART_TEXTS), NEEDED("rows", PART_ROWS), TEXT("label")}},
  {"chart", "chart([\"May\", \"June\"], [120, 150], label: \"Sales\")", 0, 2, NULL,
   {NEEDED("names", PART_TEXTS), NEEDED("values", PART_NUMBERS), NEEDED("label", PART_TEXT), CHOICE("kind", "bar;line;")}},
  {"dataTable", "dataTable<Product>(columns: [\"name\", \"price\"], search: [\"name\"], size: 20)", 0, 0, NULL, // see table_check.h
   {{"columns", PART_TEXTS, false, NULL, NULL, false}, TEXT("titles"), TEXT("cells"), TEXT("search"), TEXT("filter"), TEXT("between"), TEXT("show"), TEXT("sortable"), TEXT("hideable"), TEXT("sort"), TEXT("size"), TEXT("choose"), FLAG("csv"), TEXT("label"), TEXT("empty"), TEXT("name"), FLAG("anyUser"), FLAG("anyCompany")}},
  {"pager", "pager(page: page, size: 20, count: count)", 0, 0, NULL, {NEEDED("page", PART_INT), NEEDED("size", PART_INT), NEEDED("count", PART_INT), TEXT("name")}},
  // Inputs
  {"input", "input(label: \"Email\", name: \"email\", type: \"email\")", 0, 1, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), CHOICE("type", "text;email;password;search;tel;url;number;date;time;color;range;month;week;datetime;file;hidden;code;money;phone;"), TEXT("value"), TEXT("placeholder"), FLAG("required"), FLAG("disabled"), BIND, KEY, FIELD, WRITTEN, MORE("show", PART_BOOL), {"country", PART_TEXT, false, NULL, NULL, true}}},
  {"textarea", "textarea(label: \"Message\", name: \"message\")", 0, 1, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), TEXT("value"), TEXT("placeholder"), NORMAL("rows", PART_INT, "4"), FLAG("required"), FLAG("disabled"), BIND, KEY, FIELD, WRITTEN, MORE("maxRows", PART_INT)}},
  {"select", "select(label: \"Size\", name: \"size\", options: [\"Small\", \"Big\"])", 0, 0, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), NEEDED("options", PART_TEXTS), TEXT("value"), FLAG("required"), FLAG("disabled"), BIND, FIELD, MORE("placeholder", PART_TEXT), MORE("search", PART_BOOL), MORE("many", PART_BOOL), MORE("add", PART_BOOL), MORE("values", PART_TEXTS), MORE("valueText", PART_TEXT), MORE("packed_", PART_BOOL)}},
  {"radio", "radio(label: \"Size\", name: \"size\", options: [\"Small\", \"Big\"])", 0, 0, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), NEEDED("options", PART_TEXTS), TEXT("value"), FLAG("required"), FLAG("disabled"), BIND, FIELD}},
  {"checkboxes", "checkboxes(label: \"With\", name: \"extras\", options: [\"Milk\", \"Sugar\"])", 0, 0, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), NEEDED("options", PART_TEXTS), {"values", PART_TEXTS, false, NULL, NULL, false}, FLAG("disabled"), BIND, FIELD}},
  {"dateRange", "dateRange(label: \"Your stay\", name: \"stay\")", 0, 0, NULL,
   {NEEDED("label", PART_TEXT), TEXT("name"), TEXT("from"), TEXT("to"), {"values", PART_TEXTS, false, NULL, NULL, false}, TEXT("min"), TEXT("max"), FLAG("required"), FLAG("disabled"), BIND, FIELD}},
  {"checkbox", "checkbox(label: \"I agree\", name: \"agree\")", 0, 0, NULL, {NEEDED("label", PART_TEXT), TEXT("name"), FLAG("checked"), FLAG("required"), FLAG("disabled"), BIND, FIELD}},
  {"switch", "switch(label: \"Send me news\", name: \"news\")", 0, 0, NULL, {NEEDED("label", PART_TEXT), TEXT("name"), FLAG("checked"), FLAG("disabled"), BIND, FIELD}},
  // The page
  {"darkMode", "darkMode()", 0, 0, NULL, {TEXT("label")}},
  {"language", "language(\"ur\")", 0, 1, NULL, {NEEDED("code", PART_TEXT)}},
  // Only in Windows apps, see window_parts.h
  {"list", "list(names), or: list(notes, row: (note) => note.title)", 0, 1, NULL, {{0}}},
  {"item", "item(\"Ali\", text: \"Lahore\", icon: \"user\", onClick: open)", 0, 1, NULL, // only on phones
   {NEEDED("title", PART_TEXT), TEXT("text"), {"icon", PART_ICON, false, NULL, NULL, false}, TEXT("image"), {"onClick", PART_EVENT, false, NULL, NULL, false}}},
  {"divider", "menu(\"File\") { divider() }", 0, 0, "menu", {{0}}},
  // Only on phones too
  {"stat", "stat(\"Sales\", \"1,250\", change: 12)", 0, 2, NULL, {NEEDED("label", PART_TEXT), NEEDED("value", PART_TEXT), {"change", PART_FLOAT, false, NULL, NULL, false}}},
  {"shimmer", "shimmer { item(\"Name\", text: \"City\") }", 2, 0, NULL, {{0}}},
  {"tour", "tour([[\"New\", \"Press it to write a note\"]])", 0, 1, NULL, {NEEDED("steps", PART_ROWS)}},
  {"slider", "slider(label: \"Volume\", max: 100, bind: volume)", 0, 0, NULL, {NEEDED("label", PART_TEXT), NORMAL("min", PART_INT, "0"), NORMAL("max", PART_INT, "100"), NORMAL("step", PART_INT, "1"), FLAG("disabled"), BIND}},
  {"stepper", "stepper(label: \"Cups\", min: 1, max: 9, bind: cups)", 0, 0, NULL, {NEEDED("label", PART_TEXT), NORMAL("min", PART_INT, "0"), NORMAL("max", PART_INT, "1000000"), NORMAL("step", PART_INT, "1"), FLAG("disabled"), BIND}},
  {"rating", "rating(label: \"How was it?\", bind: stars)", 0, 0, NULL, {NEEDED("label", PART_TEXT), NORMAL("max", PART_INT, "5"), FLAG("disabled"), BIND}},
  {"signature", "signature(label: \"Sign here\", bind: sign)", 0, 0, NULL, {NEEDED("label", PART_TEXT), FLAG("disabled"), BIND}},
  {"choice", "choice(label: \"Size\", options: [\"Small\", \"Big\"], bind: size)", 0, 0, NULL, {NEEDED("label", PART_TEXT), NEEDED("options", PART_TEXTS), FLAG("disabled"), BIND}},
  {"chips", "chips(label: \"With\", options: [\"Milk\", \"Sugar\"], bind: extras)", 0, 0, NULL, {NEEDED("label", PART_TEXT), NEEDED("options", PART_TEXTS), FLAG("disabled"), BIND}},
  {"tags", "tags(label: \"Words\", bind: words)", 0, 0, NULL, {NEEDED("label", PART_TEXT), FLAG("disabled"), BIND}},
  {"like", "like(label: \"I like it\", bind: liked)", 0, 0, NULL, {NEEDED("label", PART_TEXT), FLAG("disabled"), BIND}},
  {"slideTo", "slideTo(\"Slide to pay\", onClick: pay)", 0, 1, NULL, {NEEDED("text", PART_TEXT), FLAG("disabled"), {"onClick", PART_EVENT, true, NULL, NULL, false}}},
  {"ring", "ring(70, label: \"Steps\")", 0, 1, NULL, {NEEDED("value", PART_FLOAT), NEEDED("label", PART_TEXT), NORMAL("max", PART_FLOAT, "100")}},
  {"counter", "counter(1250, label: \"Visitors\")", 0, 1, NULL, {NEEDED("value", PART_INT), TEXT("label")}},
  {"done", "done(\"Order sent\")", 0, 1, NULL, {NEEDED("text", PART_TEXT)}},
  {"ticker", "ticker(\"Sale today\")", 0, 1, NULL, {NEEDED("text", PART_TEXT)}},
  {"spark", "spark([3, 5, 4, 8], label: \"This week\")", 0, 1, NULL, {NEEDED("values", PART_NUMBERS), NEEDED("label", PART_TEXT)}},
  {"heat", "heat([0, 2, 5, 1], label: \"This month\")", 0, 1, NULL, {NEEDED("values", PART_NUMBERS), NEEDED("label", PART_TEXT)}},
  {"qr", "qr(\"https://example.com\", label: \"Our website\")", 0, 1, NULL, {NEEDED("text", PART_TEXT), NEEDED("label", PART_TEXT)}},
  {"avatars", "avatars([\"Sara Khan\", \"Ali\"])", 0, 1, NULL, {NEEDED("names", PART_TEXTS)}},
  {"bubble", "bubble(\"Hello\", mine: true)", 0, 1, NULL, {NEEDED("text", PART_TEXT), FLAG("mine")}},
  {"steps", "steps([\"Cart\", \"Address\", \"Pay\"], at: 1)", 0, 1, NULL, {NEEDED("names", PART_TEXTS), NEEDED("at", PART_INT)}},
  {"refresh", "refresh(reload)", 0, 1, NULL, {{"onClick", PART_EVENT, true, NULL, NULL, false}}},
  {"sensor", "sensor(\"steps\", bind: steps)", 0, 1, NULL, {{"kind", PART_CHOICE, true, NULL, "steps;shake;light;near;tilt;turn;compass;", false}, BIND}},
  {"shelf", "shelf { card(\"Tea\") { } }", 2, 0, NULL, {{0}}},
  {"drawer", "drawer(\"My shop\") { tab(\"Home\") { } }", 2, 1, NULL, {NEEDED("title", PART_TEXT), TEXT("text")}},
  {"banner", "banner(\"Your trial ends\", text: \"3 days left\", button: \"Renew\", onClick: renew)", 0, 1, NULL,
   {NEEDED("title", PART_TEXT), TEXT("text"), TEXT("button"), {"icon", PART_ICON, false, NULL, NULL, false}, FLAG("disabled"), {"onClick", PART_EVENT, false, NULL, NULL, false}}},
  {"calendar", "calendar(label: \"Day\", bind: day)", 0, 0, NULL, {NEEDED("label", PART_TEXT), {"marks", PART_TEXTS, false, NULL, NULL, false}, FLAG("disabled"), BIND}},
  {"timeline", "timeline([\"Ordered\", \"Packed\"], times: [\"09:00\", \"10:30\"])", 0, 1, NULL, {NEEDED("names", PART_TEXTS), {"times", PART_TEXTS, false, NULL, NULL, false}}},
  {"gallery", "gallery([\"one.jpg\", \"two.jpg\"], label: \"Our trip\")", 0, 1, NULL, {NEEDED("photos", PART_TEXTS), NEEDED("label", PART_TEXT)}},
  {"player", "player(\"song.mp3\", label: \"Morning song\")", 0, 1, NULL, {NEEDED("src", PART_TEXT), NEEDED("label", PART_TEXT), FLAG("disabled")}},
  {"countdown", "countdown(time.tomorrow, label: \"The sale ends in\")", 0, 1, NULL, {NEEDED("until", PART_TIME), TEXT("label")}},
  {"range", "range(label: \"Price\", max: 500, bind: price), with: state price = [0, 500]", 0, 0, NULL, {NEEDED("label", PART_TEXT), NORMAL("min", PART_INT, "0"), NORMAL("max", PART_INT, "100"), NORMAL("step", PART_INT, "1"), FLAG("disabled"), BIND}},
  {"compare", "compare(\"before.jpg\", \"after.jpg\", label: \"Our kitchen\")", 0, 2, NULL, {NEEDED("before", PART_TEXT), NEEDED("after", PART_TEXT), NEEDED("label", PART_TEXT)}},
  {"cover", "cover(\"tea.jpg\", label: \"A cup of tea\", title: \"Tea\")", 0, 1, NULL, {NEEDED("src", PART_TEXT), NEEDED("label", PART_TEXT), TEXT("title"), TEXT("text")}},
  {"sheet", "sheet(\"Filter\", bind: open) { }", 2, 1, NULL, {TEXT("title"), BIND}},
  {0},
};
#define PART_COUNT (int)(sizeof screen_parts / sizeof *screen_parts - 1)

bool is_html_tag(const char *name) {
  static const char *const all = " a abbr address article aside audio b bdi bdo blockquote br button caption cite code col colgroup data datalist dd del details dfn div dl dt em fieldset figcaption figure footer form h1 h2 h3 h4 h5 h6 header hgroup hr i img input ins kbd label legend li main mark menu meter nav ol optgroup option output p picture pre progress q s samp search section select small source span strong sub summary sup table tbody td textarea tfoot th thead time tr track u ul video wbr ";
  size_t n = strlen(name);
  for (const char *at = all; (at = strstr(at, name)); at++) if (at[-1] == ' ' && at[n] == ' ') return true;
  return false;
}

bool is_only_in_windows(const char *name) { return strstr(" list divider item stat shimmer tour slider stepper rating choice chips tags like slideTo ring counter done ticker spark heat qr avatars bubble steps refresh sensor shelf sheet drawer banner calendar timeline gallery player countdown range compare cover ", text_format(" %s ", name)); }

int find_screen_part(const char *name) {
  for (int i = 0; i < PART_COUNT; i++)
    if (!strcmp(screen_parts[i].name, name)) return uses_window || !is_only_in_windows(name) ? i : -1;
  return -1;
}

// ---------- While checking ----------

static Program *program;
static bool used[PART_COUNT];
static const Node *around[250]; // the parts around the one that is checked now
static int around_count;
static const char **looks; // the CSS of the classes c1, c2, ...
static int look_count, look_cap;
static bool words_used[sizeof an_style_words / sizeof *an_style_words]; // of the look
static Buf style_rules;

static const char *const color_names[] = {"background", "surface", "text", "muted", "primary", "danger", "border"};
#define COLOR_COUNT (int)(sizeof color_names / sizeof *color_names)
static an_rgb colors[COLOR_COUNT]; // of the theme

void screen_need(const char *part) { used[find_screen_part(part)] = true; }
static bool toast_used;
void screen_need_toast(void) { toast_used = true; }
bool screen_uses(const char *part) { return used[find_screen_part(part)]; }
bool screen_uses_word(const char *word) { return words_used[an_style_find(word) - an_style_words]; }

bool screen_part_inside(const char *name) {
  for (int i = 0; i < around_count; i++)
    if (!strcmp(around[i]->name, name)) return true;
  return false;
}

void screen_enter(const Node *n) {
  if (around_count == (int)(sizeof around / sizeof *around)) fatal_at(n->loc, "Split it into smaller pages.", "This screen is nested too deeply");
  around[around_count++] = n;
}
void screen_leave(void) { around_count--; }

// The plain text of a value, or NULL when it is worked out later.
static const char *fixed_text(const Node *n) {
  if (n->kind == N_CONVERT) n = n->a;
  if (n->kind != N_STRING || n->item_count > 1 || (n->item_count && n->items[0]->kind != N_TEXT)) return NULL;
  return n->item_count ? n->items[0]->name : "";
}

static bool fixed_number(const Node *n, double *out) {
  if (n->kind != N_INT && n->kind != N_FLOAT) return false;
  *out = strtod(n->name, NULL);
  return true;
}

// Is `name` in a list such as "post;get;" or "start=flex-start;"?
static bool in_choices(const char *list, const char *name, const char **best) {
  int limit = 3;
  *best = NULL;
  for (const char *p = list; *p; p = strchr(p, ';') + 1) {
    const char *one = text_copy(p, strcspn(p, "=;"));
    if (!strcmp(one, name)) return true;
    closer(name, one, best, &limit);
  }
  return false;
}

static const char *choices_text(const char *list) {
  Buf b = {0};
  for (const char *p = list; *p; p = strchr(p, ';') + 1) buf_format(&b, "%s\"%.*s\"", b.len ? ", " : "", (int)strcspn(p, "=;"), p);
  return text_format("The choices are: %s", b.data);
}

static const char *choice_help(const char *list, const char *text) {
  const char *best;
  in_choices(list, text, &best);
  return best ? text_format("Did you mean \"%s\"?", best) : choices_text(list);
}

// ---------- One look value ----------

static double contrast(an_rgb a, an_rgb b) {
  double x = an_color_light(a), y = an_color_light(b);
  return x > y ? (x + 0.05) / (y + 0.05) : (y + 0.05) / (x + 0.05);
}

static const char *hex(an_rgb c) { return text_format("#%02x%02x%02x", (unsigned)c.r, (unsigned)c.g, (unsigned)c.b); }

static bool read_color(const Node *n, an_rgb *out) {
  const char *s = fixed_text(n);
  return s && an_color_read(s, (long long)strlen(s), out);
}

// The color of theme.name. False when there is no such color.
static bool theme_color(const char *name, an_rgb *out) {
  for (int i = 0; i < COLOR_COUNT; i++)
    if (!strcmp(color_names[i], name)) return *out = colors[i], true;
  for (int i = 0; i < program->theme_count; i++)
    if (!strcmp(program->theme[i].name, name)) return read_color(program->theme[i].value, out);
  return false;
}

typedef struct { bool has_ink, has_behind, has_to, has_color, exact; an_rgb ink, behind, to; } Colors; // of one group of look values. exact: in dark { }, where a color stays as it is written

#define COLOR_HELP "Write it like \"#2456e6\", or use one of the theme, like theme.primary."

static void add_css(Buf *css, const char *value) { buf_format(css, "%s%s", css->len ? ";" : "", value); }

static bool is_flag(const an_style_word *w) { return w->choices && !strncmp(w->choices, "true=", 5); } // underline: true

// What a number can be. NULL: a size
static const char *number_help(const an_style_word *w) {
  switch (w->kind) {
    case AN_STYLE_SHADOW: return "`%s` must be 0, 1, 2 or 3";
    case AN_STYLE_LINE: return "`%s` must be from 0.5 to 10, such as 1.5";
    case AN_STYLE_SPACING: return "`%s` must be from -10 to 100. It is a part of the size of the letters";
    case AN_STYLE_LINES: return "`%s` must be a whole number from 1 to 100";
    case AN_STYLE_PART: return "`%s` must be from 0 to 100";
    case AN_STYLE_TIME: return "`%s` must be a whole number from 0 to 10000. It is in milliseconds, so 1000 is one second";
    default: return NULL;
  }
}

static const char *font_file(const Node *n, const char *file);

// var(--an-d,#a) var(--an-l,#b) becomes #a
static void only_day(char *css) {
  char *from = strstr(css, "var(--an-d,"), *night = from ? strstr(from, ") var(--an-l,") : NULL;
  if (!night) return;
  char *after = strchr(night + 1 + strlen(" var(--an-l,"), ')') + 1;
  size_t len = (size_t)(night - from) - strlen("var(--an-d,");
  memmove(from, from + strlen("var(--an-d,"), len);
  memmove(from + len, after, strlen(after) + 1);
}

// Adds the CSS of one value to `css`. Gives LOOK_LATER when it is only known when the program runs.
static int look_value(Buf *css, const char *name, Node *n, bool on_button, bool may_wait, Colors *all) {
  char out[AN_STYLE_ROOM];
  const an_style_word *word = an_style_find(on_button && !strcmp(name, "color") ? "fill" : name);
  const char *text = n->kind == N_BOOL ? n->flag ? "true" : "false" : fixed_text(n);
  double number = 0;
  words_used[word - an_style_words] = true;
  an_rgb color = {0};
  bool is_color = word->kind >= AN_STYLE_COLOR && word->kind <= AN_STYLE_FILL, is_number = !is_color && word->kind != AN_STYLE_CHOICE, known = false, flag = is_flag(word);
  if (n->kind == N_FIELD && n->a->kind == N_NAME && !strcmp(n->a->name, "theme")) {
    if (!is_color) error_at(n->loc, NULL, "`%s` needs %s, but `theme.%s` is a color", name, is_number ? "a number" : flag ? "true or false" : "one of its choices", n->name);
    else if ((known = theme_color(n->name, &color)) && an_style_theme(out, word, n->name)) add_css(css, out);
    else {
      const char *best = NULL;
      int limit = 3;
      for (int i = 0; i < COLOR_COUNT; i++) closer(n->name, color_names[i], &best, &limit);
      for (int i = 0; i < program->theme_count; i++) closer(n->name, program->theme[i].name, &best, &limit);
      error_at(n->loc, best ? text_format("Did you mean `theme.%s`?", best) : text_format("Add it to the theme: theme { %s: \"#2456e6\" }", n->name), "The theme has no color called `%s`", n->name);
    }
  } else if (is_number) {
    bool negative = n->kind == N_NEGATE && fixed_number(n->a, &number);
    if (negative || fixed_number(n, &number)) {
      if (an_style_number(out, word, negative ? -number : number)) add_css(css, out);
      else if (number_help(word)) error_at(n->loc, NULL, number_help(word), name);
      else error_at(n->loc, NULL, "`%s` must be from 0 to 10000", name);
    } else if (text && an_style_text(out, word, text, (long long)strlen(text))) add_css(css, out); // "50%"
    else if (text) {
      size_t digits = strspn(text, "0123456789");
      bool pixels = digits && digits < 6 && !strcmp(text + digits, "px");
      error_at(n->loc, pixels ? text_format("Write it like: %s: %g", name, strtod(text, NULL) / 4) : text_format("Write only the number, like: %s: 2", name), "`%s` needs a number%s", name, number_help(word) ? "" : ". One step is 4 pixels");
    } else if (may_wait) {
      check_as(n, NULL);
      bool share = n->type->kind == TY_STRING && an_style_text(out, word, "50%", 3); // if wide { "50%" } else { "100%" }
      if (n->type->kind != TY_INT && n->type->kind != TY_FLOAT && !share && !has_error(n->type)) error_at(n->loc, NULL, "`%s` needs a number, but this is `%s`", name, n->type->name);
      return LOOK_LATER;
    } else error_at(n->loc, text_format("Write it like: %s: 2", name), "`%s` needs a number that is written here", name);
  } else if (text) {
    if (an_style_text(out, word, text, (long long)strlen(text))) {
      if (all->exact) only_day(out);
      add_css(css, out);
      known = is_color && read_color(n, &color);
    } else if (is_color) error_at(n->loc, COLOR_HELP, "\"%s\" is not a color", text);
    else if (flag) error_at(n->loc, text_format("Write it like: %s: true", name), "`%s` needs true or false", name);
    else if (!strcmp(name, "font") && *text == '/') {
      const char *file = font_file(n, text);
      if (file) add_css(css, text_format("font-family:%s", file));
    }
    else error_at(n->loc, choice_help(word->choices, text), "`%s` cannot be \"%s\"", name, text);
  } else if (n->kind == N_INT || n->kind == N_FLOAT || !may_wait || !strcmp(name, "font")) {
    error_at(n->loc, is_color ? COLOR_HELP : flag ? text_format("Write it like: %s: true", name) : choices_text(word->choices), "`%s` needs %s", name, is_color ? "a color" : flag ? "true or false" : "one of its choices");
  } else {
    check_as(n, flag ? &type_bool : &type_string);
    return LOOK_LATER;
  }
  if (known && word->kind == AN_STYLE_COLOR) all->has_ink = true, all->ink = color;
  if (known && word->kind == AN_STYLE_BEHIND) all->has_behind = true, all->behind = color;
  if (known && word->kind == AN_STYLE_FADE) all->has_to = true, all->to = color;
  return LOOK_FIXED;
}

// Letters must stay easy to read. Without a `color`, a background gets letters that fit it.
static void finish_colors(Buf *css, const Colors *all, Loc loc) {
  if (!all->has_behind) return;
  bool dark = an_color_light(all->behind) > 0.179;
  an_rgb ink = all->has_ink ? all->ink : dark ? (an_rgb){23, 26, 33} : (an_rgb){255, 255, 255};
  if (!all->has_color) add_css(css, !dark ? "color:#fff;--t-primary:currentColor;--t-muted:currentColor" : all->exact ? "color:#171a21" : "color:var(--t-text)");
  if (!all->has_color || all->has_ink) {
    if (all->has_color && contrast(ink, all->behind) < 3) error_at(loc, "Make one lighter or the other darker. Without `color`, you get letters that fit the background.", "The letters are hard to read: `color` and `background` are too much alike");
    else if (all->has_to && contrast(ink, all->to) < 3) error_at(loc, "Take two colors that are both light or both dark, or choose another `color`.", "The letters are hard to read on `backgroundTo`");
  }
}

static const char *look_help(const char *name) {
  static const char *const others[][2] = {
    {"backgroundColor", "background"}, {"bg", "background"}, {"borderRadius", "radius"}, {"rounded", "radius"}, {"textColor", "color"}, {"size", "fontSize"}, {"fontWeight", "weight"},
    {"boxShadow", "shadow"}, {"alignItems", "align"}, {"justifyContent", "justify"}, {"aspectRatio", "ratio"}, {"space", "gap"}, {"spacing", "gap"}, {"flex", "grow"}, {"fontFamily", "font"}, {"fontStyle", "italic"}, {"textDecoration", "underline"}, {"position", "sticky"}, {"gradient", "backgroundTo"},
    {"borderLeft", "borderStart"}, {"borderRight", "borderEnd"}, {"animation", "animate"}, {"transition", "soft"}, {"duration", "time"},
  };
  const char *best = NULL;
  int limit = strlen(name) <= 3 ? 2 : 3;
  for (size_t i = 0; i < sizeof others / sizeof *others; i++)
    if (!strcmp(others[i][0], name)) return text_format("Here it is called `%s`.", others[i][1]);
  for (size_t i = 0; i < sizeof an_style_words / sizeof *an_style_words; i++)
    if (strcmp(an_style_words[i].name, "fill")) closer(name, an_style_words[i].name, &best, &limit);
  if (best) return text_format("Did you mean `%s`?", best);
  Buf all = {0};
  for (size_t i = 0; i < sizeof an_style_words / sizeof *an_style_words; i++)
    if (strcmp(an_style_words[i].name, "fill")) buf_format(&all, "%s%s", all.len ? ", " : "", an_style_words[i].name);
  return text_format("The words for the look are: %s.", all.data);
}

static bool is_look(const char *name) { return an_style_find(name) && strcmp(name, "fill"); }

// ---------- style and theme ----------

#include "style_rules.h"

// For the editor.
const char *style_name(int i, const char **usage) {
  static const char *const moments[][2] = {{"hover", "hover { shadow: 2 }, when the mouse is on it"}, {"press", "press { opacity: 80 }, while it is pressed"}, {"focus", "focus { border: theme.primary }, when the keyboard is in it"}, {"disabled", "disabled { opacity: 50 }"}, {"first", "first { }, the first one of its place"}, {"last", "last { }, the last one of its place"}, {"even", "even { }, every second one"}, {"dark", "dark { background: \"#102030\" }, only in dark mode"}, {"when", "when width < 600 { padding: 2 }"}};
  size_t k = (size_t)i, words = sizeof an_style_words / sizeof *an_style_words, count = sizeof moments / sizeof *moments;
  if (k < count) return *usage = moments[k][1], moments[k][0];
  if ((k -= count) < words) return *usage = "a value of a style", an_style_words[k].name;
  if ((k -= words) < PIECE_COUNT) return *usage = text_format("%s { }, a piece of `%s`", pieces[k].name, pieces[k].part), pieces[k].name;
  return NULL;
}

// A light main color, such as yellow, is fine for buttons. As letters it must be darker, or
// lighter on a dark page.
static void readable_letters(Buf *css, int i) {
  an_rgb c = colors[i], n = c;
  int to = an_color_light(colors[0]) <= 0.179 ? 255 : 0;
  for (int k = 1; k <= 64 && (contrast(n, colors[0]) < 4.6 || contrast(n, colors[1]) < 4.6); k++) n = (an_rgb){c.r + (to - c.r) * k / 64, c.g + (to - c.g) * k / 64, c.b + (to - c.b) * k / 64};
  buf_format(css, "--t-%s:var(--an-d,%s) var(--an-l,%s);", color_names[i], hex(n), hex(an_color_dark(c, AN_INK)));
}

// At night, the page is darker than what lies on it, and both have the tint of the theme.
static void night(Buf *css, int i, double most) {
  an_rgb c = colors[0], n = c;
  if (an_color_light(c) <= 0.179) return; // the theme is always dark
  for (int k = 63; k >= 0 && an_color_light(n) > most; k--) n = (an_rgb){c.r * k / 64, c.g * k / 64, c.b * k / 64};
  buf_format(css, "--t-%s-behind:var(--an-d,%s) var(--an-l,%s);", color_names[i], hex(colors[i]), hex(n));
}

static void check_theme(void) {
  static const char *const normal[COLOR_COUNT] = {"#f6f7f9", "#ffffff", "#171a21", "#5b6473", "#2456e6", "#b42318", "#d5d9e0"};
  for (int i = 0; i < COLOR_COUNT; i++) an_color_read(normal[i], 7, &colors[i]);
  if (!program->theme_loc.len) return;
  Buf css = {0};
  int errors_before = error_count;
  bool given[COLOR_COUNT] = {0};
  for (int i = 0; i < program->theme_count; i++) {
    const Arg *a = &program->theme[i];
    const char *text = fixed_text(a->value), *best;
    double number = -1;
    char out[512];
    an_rgb color;
    for (int k = 0; k < i; k++)
      if (!strcmp(program->theme[k].name, a->name)) error_at(a->loc, "Remove one of them.", "`%s` is given twice", a->name);
    if (!strcmp(a->name, "radius")) {
      if (!fixed_number(a->value, &number) || number > 8) error_at(a->value->loc, "Write it like: radius: 3. One step is 4 pixels.", "`radius` of a theme must be a number from 0 to 8");
      else buf_format(&css, "--an-radius:%gpx;", number * 4);
    } else if (!strcmp(a->name, "font")) {
      const char *file = text && *text == '/' ? font_file(a->value, text) : NULL;
      if (file) buf_format(&css, "--an-font:%s;", file);
      else if (text && *text == '/') continue;
      else if (!text || !in_choices(AN_FONTS, text, &best)) error_at(a->value->loc, text ? choice_help(AN_FONTS, text) : choices_text(AN_FONTS), "This is not a font of the theme");
      else if (an_style_text(out, an_style_find("font"), text, (long long)strlen(text))) buf_format(&css, "--an-font:%s;", strchr(out, ':') + 1);
    } else if (!read_color(a->value, &color)) {
      if (text) error_at(a->value->loc, "Write it like \"#2456e6\".", "\"%s\" is not a color", text);
      else error_at(a->value->loc, "Write it like \"#2456e6\".", "`%s` needs a color that is written here", a->name);
    } else if (!an_theme_color(out, a->name, text, (long long)strlen(text))) {
      error_at(a->loc, "Use at most 40 letters.", "This name is too long");
    } else {
      buf_format(&css, "%s;", out);
      for (int k = 0; k < COLOR_COUNT; k++)
        if (!strcmp(color_names[k], a->name)) colors[k] = color, given[k] = true;
    }
  }
  for (int i = 2; i <= 3; i++)
    for (int k = 0; k <= 1; k++)
      if (error_count == errors_before && contrast(colors[i], colors[k]) < 4.5)
        error_at(program->theme_loc, text_format("Set both in the theme, so that one is light and the other dark. Now they are %s and %s.", hex(colors[i]), hex(colors[k])), "Letters in the color `%s` are hard to read on `%s`", color_names[i], color_names[k]);
  if (given[0]) night(&css, 0, 0.0065);
  if (given[0] && !given[1]) night(&css, 1, 0.012);
  readable_letters(&css, 4);
  readable_letters(&css, 5);
  buf_format(&style_rules, ":root{%s}\n", css.data);
}

void screen_start(Program *p) {
  program = p;
  memset(used, 0, sizeof used);
  toast_used = false;
  memset(words_used, 0, sizeof words_used);
  font_count = font_cap = mixed_count = mixed_cap = 0, fonts = NULL, mixed = NULL;
  around_count = look_count = look_cap = 0;
  looks = NULL;
  style_rules = (Buf){0};
  check_theme();
  for (int i = 0; i < p->style_count; i++) check_style(p->styles[i]);
}

// ---------- Checking a part ----------

static Type *input_type(PartKind kind) {
  switch (kind) {
    case PART_BOOL: return &type_bool;
    case PART_INT: return &type_int;
    case PART_FLOAT: return &type_float;
    case PART_TEXTS: return list_of(&type_string);
    case PART_LIST: return NULL;
    case PART_ROWS: return list_of(list_of(&type_string));
    case PART_NUMBERS: return list_of(&type_float);
    case PART_SIZES: return map_of(&type_int, &type_string);
    case PART_TIME: return &type_time;
    default: return &type_string;
  }
}

int color_number(const char *text) {
  an_rgb c;
  return an_color_read(text, (long long)strlen(text), &c) ? c.r << 16 | c.g << 8 | c.b : -1;
}

const char *icon_name(int i) { return i < AN_ICON_COUNT ? an_icons[i].name : NULL; }

const char *icon_path(const char *name) {
  for (int i = 0; i < AN_ICON_COUNT; i++)
    if (!strcmp(an_icons[i].name, name)) return an_icons[i].path;
  return NULL;
}

static const char *icon_choices(void) {
  Buf b = {0};
  for (int i = 0; i < AN_ICON_COUNT; i++) buf_format(&b, "%s;", an_icons[i].name);
  return b.data;
}

// A choice such as kind: "good", also inside `if`.
void check_choice(const Node *n, const char *name, const char *choices) {
  const char *text = fixed_text(n), *best;
  if (text && !in_choices(choices, text, &best)) error_at(n->loc, choice_help(choices, text), "`%s` cannot be \"%s\"", name, text);
  if (n->kind != N_IF) return;
  for (int i = 0; i < 2; i++) {
    const Node *block = i ? n->c : n->b, *last = block && block->item_count ? block->items[block->item_count - 1] : NULL;
    if (last && last->kind == N_EXPR) check_choice(last->a, name, choices);
  }
}

// The names for `attributes:`. screen.h and browser.js have the same list.
static bool attribute_ok(const char *name) {
  static const char *const list = " title role lang dir tabindex translate hidden inputmode autocomplete enterkeyhint spellcheck ";
  if ((!strncmp(name, "data-", 5) || !strncmp(name, "aria-", 5)) && name[5]) return strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789-") == strlen(name);
  return *name && !strchr(name, ' ') && strstr(list, text_format(" %s ", name));
}

#include "style_names.h"

static int find_input(const ScreenPart *part, const char *name) {
  for (int i = 0; part->inputs[i].name; i++)
    if (!strcmp(part->inputs[i].name, name)) return i;
  return -1;
}

#include "events.h"

static bool has_input(const ScreenPart *part, const bool *given, const char *name) {
  int i = find_input(part, name);
  return i >= 0 && given[i];
}

// The type that the function of `onDrop` asks for: string or int. (id) => move(id) asks for what `move` takes.
static Type *drop_type(const Node *f, Type *dragged) {
  if (f->kind == N_LAMBDA && f->fn->input_count != 1) return &type_string; // the error says how many it needs
  const Input *in = f->kind == N_LAMBDA ? &f->fn->inputs[0] : NULL;
  Type *found = in ? in->type ? in->type : asked_type(f->fn->body, in->name) : f->kind == N_NAME ? input_type_of(f->name, NULL, 0) : NULL;
  return found ? found : dragged;
}

static void check_drop(Node *f, Type *dragged) {
  static const char *const help = "Say it, like: onDrop: (id: int) => move(id)";
  Type *t = drop_type(f, dragged);
  if (!t) {
    f->type = &type_error;
    error_at(f->loc, help, "It is not known here what is dropped");
    return;
  }
  if (t->kind != TY_INT && t->kind != TY_STRING && t != &type_error) error_at(f->loc, "Give the id of the item, and find the item with it.", "`onDrop` gets a `string` or an `int`, not `%s`", t->name);
  Type **inputs = mem(sizeof *inputs);
  *inputs = t;
  check_event(f, fn_type(inputs, 1, &type_nothing, false));
}

static void check_input(const PartInput *in, Arg *a, Type *bound) {
  if (in->kind == PART_KEY) {
    check_event_values(a->value, "th");
    return;
  }
  if (in->kind == PART_DROP) return; // after `draggable`
  if (in->kind == PART_DRAG) {
    check_as(a->value, NULL);
    Type *t = a->value->type;
    if (t && t != &type_error && t->kind != TY_INT && t->kind != TY_STRING) error_at(a->value->loc, "Give the id of the item, like: draggable: item.id", "`draggable` needs a `string` or an `int`, not `%s`", t->name);
    return;
  }
  if (in->kind == PART_EVENT) {
    check_event(a->value, fn_type(NULL, 0, &type_nothing, false));
    return;
  }
  if (in->kind == PART_BIND) {
    check_bind(a->value, bound);
    return;
  }
  check_as(a->value, input_type(in->kind));
  if (in->kind == PART_CHOICE) check_choice(a->value, in->name, in->choices);
  if (in->kind == PART_ICON) check_choice(a->value, "icon", icon_choices());
}

// Can something in a tooltip have the focus? Else the tooltip itself gets it, so that it also works without a mouse.
static bool has_focus(const Node *block) {
  for (int i = 0; block && i < block->item_count; i++) {
    const Node *n = block->items[i]->kind == N_EXPR ? block->items[i]->a : block->items[i];
    if (n->kind != N_CALL) return true; // not known
    int part = find_screen_part(n->name);
    if (part < 0 || find_input(&screen_parts[part], "disabled") >= 0 || strstr(" link button menu tabs accordion dialog dropdown form video pager darkMode ", text_format(" %s ", n->name)) || has_focus(n->b)) return true;
  }
  return false;
}

static void check_place(const Node *n, const ScreenPart *part) {
  const char *parent = around_count ? around[around_count - 1]->name : "", *usage = text_format("Use it like: %s", part->usage);
  if (part->block == 2 && !n->b) error_at(n->loc, usage, "`%s` needs { } with what is inside", part->name);
  if (!part->block && n->b) error_at(n->b->loc, usage, "`%s` cannot have { } after it", part->name);
  if (part->inside && strcmp(parent, part->inside) && !(program->is_phone && (!strcmp(part->name, "divider") || (!strcmp(part->name, "tab") && !strcmp(parent, "drawer"))))) error_at(n->loc, text_format("Use it like: %s", screen_parts[find_screen_part(part->inside)].usage), "`%s` can only be used directly inside `%s`", part->name, part->inside);
  if (!strcmp(parent, "tabs") && strcmp(part->name, "tab")) error_at(n->loc, "Put it inside a tab, like: tab(\"First\") { }", "Only `tab` can be used directly inside `tabs`");
  if (!strcmp(part->name, "form") && screen_part_inside("form")) error_at(n->loc, "Close the first form before this one.", "A `form` cannot be inside another `form`");
}

#include "window_parts.h"

void check_screen_part(Node *n) {
  if (program->window_count) {
    check_window_part(n);
    return;
  }
  const ScreenPart *part = &screen_parts[n->op];
  const char *usage = text_format("Use it like: %s", part->usage);
  bool given[32] = {0};
  Buf classes = {0}, css = {0};
  if (!strcmp(part->name, "tooltip") && !has_focus(n->b)) {
    Node *yes = mem(sizeof *yes);
    *yes = (Node){.kind = N_BOOL, .loc = n->loc, .flag = true};
    Arg *args = mem(sizeof *args * (size_t)(n->arg_count + 1));
    if (n->arg_count) memcpy(args, n->args, sizeof *args * (size_t)n->arg_count);
    args[n->arg_count++] = (Arg){.name = "focus", .loc = n->loc, .value = yes};
    n->args = args;
  }
  Colors all = {0};
  int errors_before = error_count;
  used[n->op] = true;

  for (int i = 0; i < n->arg_count; i++) {
    Arg *a = &n->args[i];
    int at = a->name ? find_input(part, a->name) : i < part->in_order ? i : -1;
    a->input = LOOK_FIXED;
    if (!a->name && at < 0) {
      check_as(a->value, NULL);
      error_at(a->value->loc, usage, "`%s` is not used correctly", part->name);
      continue;
    }
    bool twice = at >= 0 && given[at];
    for (int k = 0; k < i && a->name; k++) twice |= n->args[k].name && !strcmp(n->args[k].name, a->name);
    if (twice) error_at(a->loc, "Remove one of them.", "`%s` is given twice", a->name ? a->name : part->inputs[at].name);
    if (at >= 0) {
      a->input = at;
      given[at] = true;
      check_input(&part->inputs[at], a, find_input(part, "checked") >= 0 ? &type_bool : find_input(part, "values") >= 0 && strcmp(part->name, "select") ? list_of(&type_string) : &type_string);
      for (int k = 0; part->inputs[at].kind == PART_BIND && !strcmp(part->name, "select") && k < n->arg_count; k++)
        if (n->args[k].name && !strcmp(n->args[k].name, "many")) error_at(a->loc, "For several choices that follow a `state`, use `checkboxes`.", "`bind` is for one choice, so it does not work together with `many`");
    } else if (!strcmp(a->name, "as")) { // see part_names.h
      a->input = LOOK_EVENT;
      if (a->value->kind == N_NAME) a->value->type = &type_bool; else a->value->type = &type_error;
    } else if (is_event_word(a->name)) {
      check_part_event(n, part, a);
    } else if (!strcmp(a->name, "style") && (a->value = split_styles(a->value))->kind == N_IF) {
      style_choice(a->value, &n->op, 1, false);
      check_as(a->value, &type_string);
      a->input = LOOK_CLASS;
    } else if (!strcmp(a->name, "class") || !strcmp(a->name, "look_")) { // look_: from check_view.h
      check_as(a->value, &type_string);
      a->input = LOOK_CLASS;
    } else if (!strcmp(a->name, "attributes")) {
      check_as(a->value, map_of(&type_string, &type_string));
      const Node *map = a->value->kind == N_CONVERT ? a->value->a : a->value;
      for (int k = 0; map->kind == N_MAP && k < map->item_count; k += 2) {
        const char *name = fixed_text(map->items[k]);
        if (name && !attribute_ok(name)) error_at(map->items[k]->loc, "Possible are names with `data-` or `aria-` before them, in small letters, and: title, role, lang, dir, tabindex, translate, hidden, inputmode, autocomplete, enterkeyhint, spellcheck.", "`attributes` cannot set `%s`", name);
      }
      a->input = LOOK_ATTRIBUTES;
    } else if (!strcmp(a->name, "style")) {
      check_style_name(&classes, a->value, &n->op, 1, false);
    } else if (is_look(a->name)) {
      all.has_color |= !strcmp(a->name, "color");
      a->input = look_value(&css, a->name, a->value, !strcmp(part->name, "button"), true, &all);
    } else {
      const char *best = NULL;
      int limit = strlen(a->name) <= 3 ? 2 : 3;
      for (int k = 0; part->inputs[k].name; k++) closer(a->name, part->inputs[k].name, &best, &limit);
      if (a->value->kind == N_LAMBDA) a->value->type = &type_error; // one message is enough
      else check_as(a->value, NULL);
      error_at(a->loc, event_help(a->name) ? event_help(a->name) : best ? text_format("Did you mean `%s`?", best) : look_help(a->name), "`%s` has nothing called `%s`", part->name, a->name);
    }
  }
  Type *dragged = NULL;
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].input >= 0 && part->inputs[n->args[i].input].kind == PART_DRAG) dragged = n->args[i].value->type;
  for (int i = 0; i < n->arg_count; i++)
    if (n->args[i].input >= 0 && part->inputs[n->args[i].input].kind == PART_DROP) check_drop(n->args[i].value, dragged);
  for (int i = 0; part->inputs[i].name && errors_before == error_count; i++)
    if (part->inputs[i].needed && !given[i]) error_at(n->loc, usage, "`%s` needs `%s`", part->name, part->inputs[i].name);
  if (!uses_window && (!strcmp(part->name, "image") || has_input(part, given, "image")) && strcmp(part->name, "avatar")) uses_image = shrinks_uploads = uses_task = uses_std = true; // for the small copies, see runtime/pages.h
  if (errors_before == error_count) {
    if (has_input(part, given, "image") && find_input(part, "label") >= 0 && !has_input(part, given, "label"))
      error_at(n->loc, "Say what is on it, for people who cannot see it: label: \"A cup of tea\". Write label: \"\" when it is only decoration.", "The image needs a `label`");
    if (find_input(part, "bind") >= 0 && !has_input(part, given, "bind") && !has_input(part, given, "name"))
      error_at(n->loc, usage, "`%s` needs a `name`. The program gets the value with that name", part->name);
    if (!strcmp(part->name, "form") && !has_input(part, given, "to") && !has_input(part, given, "onSubmit"))
      error_at(n->loc, usage, "`form` needs `to`: the address that gets what the visitor writes");
  }
  check_place(n, part);

  needs_background(n->args, n->arg_count);
  finish_colors(&css, &all, n->loc);
  if (css.len) {
    int i = 0;
    while (i < look_count && strcmp(looks[i], css.data)) i++;
    if (i == look_count) LIST_ADD(looks, look_count, look_cap, css.data);
    buf_format(&classes, "%sc%d", classes.len ? " " : "", i + 1);
  }
  n->look = classes.len ? classes.data : NULL;
}

// ---------- The CSS files ----------

// Is one of the names in `/*= card grid */` used? With no names, it is always needed.
static bool is_wanted(const char *names) {
  bool any = false;
  for (;;) {
    names += strspn(names, " ");
    size_t len = strcspn(names, " *\n");
    if (!len) return !any;
    const an_style_word *word = *names == '+' ? an_style_find(text_copy(names + 1, len - 1)) : NULL; // +over: a word of the look
    int i = word ? -1 : find_screen_part(text_copy(names, len));
    if (toast_used && len == 5 && !strncmp(names, "toast", 5)) return true;
    if (word ? words_used[word - an_style_words] : i >= 0 && used[i]) return true;
    if (!word && uses_chat && len == 4 && !memcmp(names, "chat", 4)) return true;
    if (!word && uses_work && len == 4 && !memcmp(names, "work", 4)) return true;
    if (!word && uses_markdown && len == 8 && !memcmp(names, "markdown", 8)) return true;
    any = true;
    names += len;
  }
}

// style.css has lines such as /*= card grid */. What follows is only sent when one of them is used.
void screen_css(Buf *style, Buf *app) {
  bool wanted = true;
  for (const char *line = style_css_text; *line;) {
    size_t len = strcspn(line, "\n");
    len += line[len] == '\n';
    if (!strncmp(line, "/*=", 3)) wanted = is_wanted(line + 3);
    else if (wanted) buf_add(style, line, len);
    line += len;
  }
  for (int i = 0; i < font_count; i++) buf_format(app, "@font-face{font-family:an-f%d;src:url(\"%s\");font-display:swap}\n", i + 1, fonts[i]);
  if (style_rules.len) buf_add(app, style_rules.data, style_rules.len);
  for (int i = 0; i < look_count; i++) buf_format(app, ".c%d{%s}\n", i + 1, looks[i]);
  put_pieces(app);
}
