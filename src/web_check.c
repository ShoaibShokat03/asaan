// asaan check site.an --web: what makes a page slow, or hard to use for people who hear it, for search engines
// and for AI assistants. With --fix, it writes the sizes of pictures into html"...". It never makes up a text.
#include "tools.h"
#include "../runtime/picture_size.h"
#include "own_js.h"
#include <stdlib.h>

typedef struct { int level, mains; bool has_title, has_description, no_index, has_parts; } Page; // level: of the last heading, or 0
typedef struct { int file, from; const char *start; char quote; int wide, high; } Repair;

static Page page;
static const Fn *inside[16]; // the functions that are looked at now
static int inside_count, steps;
static const Node **seen;
static int seen_count, seen_cap;
static struct Told { int pos; const char *what; } *told; // a view on ten pages is told once
static int told_count, told_cap;
static Repair *repairs;
static int repair_count, repair_cap;

static bool is_new(Loc loc, const char *what) {
  for (int i = 0; i < told_count; i++) if (told[i].pos == loc.pos && !strcmp(told[i].what, what)) return false;
  LIST_ADD(told, told_count, told_cap, ((struct Told){loc.pos, what}));
  return true;
}
#define TELL(loc, help, ...) do { const char *what_ = text_format(__VA_ARGS__); if (is_new(loc, what_)) warn_at(loc, help, "%s", what_); } while (0)

// ---------- html"..." ----------

#define VALUE '\x01' // stands for a {value}, which is only known later

static bool is_word_end(char c) { return !c || strchr(" \t\r\n/>=", c) != NULL; }
static char small(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool begins(const char *s, const char *word) {
  for (; *word; s++, word++) if (small(*s) != *word) return false;
  return is_word_end(*s);
}

// The end of a tag: its `>`, but not one inside quotes.
static const char *tag_end(const char *s) {
  char quote = 0;
  for (; *s; s++) {
    if (quote) { if (*s == quote) quote = 0; }
    else if (*s == '"' || *s == '\'') quote = *s;
    else if (*s == '>') return s;
  }
  return s;
}

// The value of an attribute, "" for one without a value, and NULL when the tag does not have it.
static const char *attribute(const char *tag, const char *end, const char *name, const char **after) {
  for (const char *s = tag + 1; s < end;) {
    while (s < end && !strchr(" \t\r\n", *s)) s++;
    while (s < end && strchr(" \t\r\n/", *s)) s++;
    if (s >= end) break;
    const char *start = s;
    while (s < end && !is_word_end(*s)) s++;
    const char *value = s, *stop = s;
    if (*s == '=') {
      char quote = s[1] == '"' || s[1] == '\'' ? s[1] : 0;
      value = s + 1 + (quote != 0);
      for (stop = value; stop < end && (quote ? *stop != quote : !strchr(" \t\r\n", *stop));) stop++;
      s = stop + (quote != 0);
    }
    if (begins(start, name)) {
      if (after) *after = s;
      return text_copy(value, (size_t)(stop - value));
    }
    if (s < end && !strchr(" \t\r\n", *s)) s--; // no space after the quote
    if (s <= start) s = start + 1;
  }
  return NULL;
}
static bool says(const char *tag, const char *end, const char *name) {
  const char *v = attribute(tag, end, name, NULL);
  return v && v[strspn(v, " \t\r\n")];
}

// Is there something to read between `s` and the end tag? A picture with a text for `alt` also counts.
static bool has_name(const char *s, const char *name) {
  const char *end = text_format("</%s", name);
  for (; *s; s++) {
    if (*s != '<') { if (!strchr(" \t\r\n", *s)) return true; continue; }
    const char *stop = tag_end(s);
    if (begins(s, end) || !*stop) return false;
    if (says(s, stop, "aria-label") || (begins(s, "<img") && says(s, stop, "alt"))) return true;
    if (begins(s, "<svg")) { // its own <title> is a name
      const char *close = strstr(s, "</svg"), *title = strstr(s, "<title");
      if (title && close && title < close) return true;
      if (close) stop = tag_end(close);
    }
    s = stop;
  }
  return false;
}

static bool picture_file(const char *src, int *wide, int *high) {
  size_t n = strcspn(src, "?#");
  if (*src != '/' || src[1] == '/' || strstr(src, "..") || strpbrk(src, "%\\:\x01")) return false;
  static unsigned char start[AN_PICTURE_START];
  int got = read_start(text_format("%spublic%.*s", main_folder ? main_folder : "", (int)n, src), start, sizeof start);
  return got > 0 && an_picture_size(start, (size_t)got, wide, high);
}

static void check_picture(const Node *n, const char *tag, const char *end) {
  const char *after = NULL, *src = attribute(tag, end, "src", &after), *shown = src && *src && !strchr(src, VALUE) ? src : "in this html";
  if (!attribute(tag, end, "alt", NULL)) TELL(n->loc, "Say what is on it: alt='A cup of tea'. Write alt='' when it is only decoration.", "The picture %s has no `alt`", shown);
  if ((attribute(tag, end, "width", NULL) && attribute(tag, end, "height", NULL)) || attribute(tag, end, "style", NULL)) return;
  int wide, high;
  if (!src || !picture_file(src, &wide, &high)) {
    TELL(n->loc, "Add the size of the picture, such as: width='800' height='600'. Then the browser keeps its place free.", "The page jumps when the picture %s comes, because it has no size", shown);
    return;
  }
  bool can_repair = !attribute(tag, end, "class", NULL) && !attribute(tag, end, "width", NULL) && !attribute(tag, end, "height", NULL) && after && (after[-1] == '"' || after[-1] == '\'');
  TELL(n->loc, text_format("Add: width='%d' height='%d'.%s", wide, high, can_repair ? " Or let Asaan do it, with --fix." : " When your css sets only its height, also write there: width: auto."),
       "The page jumps when the picture %s comes, because it has no size", shown);
  if (can_repair) LIST_ADD(repairs, repair_count, repair_cap, ((Repair){file_of(n->loc.pos), n->loc.pos - files[file_of(n->loc.pos)].start, text_copy(tag, (size_t)(after - tag)), after[-1], wide, high}));
}

static void check_input(const Node *n, const char *all, const char *tag, const char *end) {
  const char *type = attribute(tag, end, "type", NULL), *id = attribute(tag, end, "id", NULL), *name = attribute(tag, end, "name", NULL);
  if (type && (strchr(type, VALUE) || begins(type, "hidden") || begins(type, "submit") || begins(type, "button") || begins(type, "reset") || begins(type, "image"))) return;
  if (id || says(tag, end, "aria-label") || attribute(tag, end, "aria-labelledby", NULL) || says(tag, end, "title")) return; // its label can be in another part of the page
  int open = 0;
  for (const char *s = all; s < tag; s++) open += begins(s, "<label") ? 1 : begins(s, "</label") ? -1 : 0;
  if (open <= 0) TELL(n->loc, "Put it inside a label: <label>Your name <input name='name'></label>", "The input %s has no label, so nobody hears what to write there", name && *name && !strchr(name, VALUE) ? text_format("`%s`", name) : "in this html");
}

static void check_tags(const Node *n) {
  Buf b = {0};
  for (int i = 0; i < n->item_count; i++) buf_text(&b, n->items[i]->kind == N_TEXT ? n->items[i]->name : "\x01");
  const char *all = b.len ? b.data : "";
  for (const char *s = all; *s; s++) {
    if (*s != '<') continue;
    if (!strncmp(s, "<!--", 4)) {
      const char *stop = strstr(s, "-->");
      if (!stop) return;
      s = stop + 2;
      continue;
    }
    const char *end = tag_end(s);
    if (!*end) return;
    if (begins(s, "<img")) check_picture(n, s, end);
    else if (begins(s, "<input") || begins(s, "<select") || begins(s, "<textarea")) check_input(n, all, s, end);
    else if (begins(s, "<button") || (begins(s, "<a") && attribute(s, end, "href", NULL))) {
      bool link = begins(s, "<a");
      if (!says(s, end, "aria-label") && !attribute(s, end, "aria-labelledby", NULL) && !says(s, end, "title") && !has_name(end + 1, link ? "a" : "button"))
        TELL(n->loc, "Write a word inside it, or say what it does: aria-label='Close'", "A %s in this html has no name, so nobody hears what it does", link ? "link" : "button");
    }
    s = end;
  }
}

// ---------- One page ----------

static void look_js(const Node *n) {
  const char *js = own_js(n), *word = js ? asaan_for_js(js) : NULL;
  if (js) TELL(n->loc, word ? text_format("In Asaan: %s", word) : "It stays allowed. There is no Asaan word for this one.", "This is JavaScript of your own");
}

static void look(const Node *n);

static void heading(const Node *n, int level) {
  if (level == 1 && page.mains++) TELL(n->loc, "Use a smaller one for the parts of a page, such as: heading(\"Prices\", level: 2)", "This page has more than one main heading");
  if (level > 1 && page.level && level > page.level + 1) TELL(n->loc, text_format("Use level %d here. For a smaller text, use the look: fontSize: 4", page.level + 1), "This heading has level %d, but the one before it has level %d", level, page.level);
  page.level = level;
}

static bool leaves(const Node *n) { // return, fail or goTo at the end
  if (!n) return false;
  if (n->kind == N_BLOCK) return n->item_count && leaves(n->items[n->item_count - 1]);
  return n->kind == N_RETURN || n->kind == N_FAIL || (n->kind == N_EXPR && leaves(n->a)) || (n->kind == N_CALL && n->builtin == B_GO_TO);
}

// Only one of the branches is shown, so the page gets the most that one of them has.
static void branch(const Node *n, const Page *before, Page *most) {
  page = *before;
  look(n);
  if (leaves(n)) return;
  most->level = page.level > most->level ? page.level : most->level;
  most->mains = page.mains > most->mains ? page.mains : most->mains;
  most->has_title |= page.has_title, most->has_description |= page.has_description, most->no_index |= page.no_index, most->has_parts |= page.has_parts;
}

static void look_html(const Node *n) {
  page.has_parts = true;
  bool first = true;
  for (int i = 0; i < seen_count; i++) first &= seen[i] != n;
  if (first) {
    LIST_ADD(seen, seen_count, seen_cap, n);
    check_tags(n);
    look_js(n);
  }
  for (int i = 0; i < n->item_count; i++) {
    if (n->items[i]->kind != N_TEXT) { look(n->items[i]); continue; }
    for (const char *s = n->items[i]->name; *s; s++)
      if (*s == '<' && small(s[1]) == 'h' && s[2] >= '1' && s[2] <= '6' && is_word_end(s[3])) heading(n, s[2] - '0');
  }
}

static void look_part(const Node *n) {
  const ScreenPart *part = &screen_parts[n->op];
  page.has_parts = true;
  if (!strcmp(part->name, "hero")) page.has_title = true, heading(n, 1);
  else if (!strcmp(part->name, "section")) page.level = page.level > 2 ? page.level : 2;
  else if (!strcmp(part->name, "card")) page.level = page.level > 3 ? page.level : 3;
  else if (!strcmp(part->name, "heading")) {
    int level = 1;
    for (int i = 0; i < n->arg_count; i++)
      if (n->args[i].input >= 0 && !strcmp(part->inputs[n->args[i].input].name, "level")) level = n->args[i].value->kind == N_INT ? atoi(n->args[i].value->name) : 0;
    page.has_title = true;
    if (level) heading(n, level); else page.level = 6; // only known later
  }
}

static bool look_fn(const Fn *fn) {
  if (!fn || !fn->body || inside_count == 16) return false;
  for (int i = 0; i < inside_count; i++) if (inside[i] == fn) return false;
  inside[inside_count++] = fn;
  look(fn->body);
  inside_count--;
  return true;
}

// What is in the { } of a view is looked at where the view shows it: content().
static struct { const Var *var; const Fn *fn; } places[32];
static int place_count;
static const Fn *place_of_arg(const Arg *arg) {
  const Node *v = arg->value && arg->value->kind == N_CONVERT ? arg->value->a : arg->value;
  return v && v->kind == N_LAMBDA && v->fn->is_place ? v->fn : NULL;
}
static void look_view(const Node *n) {
  int before = place_count;
  for (int i = 0; i < n->arg_count; i++) {
    const Fn *fn = place_of_arg(&n->args[i]);
    if (fn && place_count < 32) places[place_count].var = n->fn->inputs[n->args[i].input].var, places[place_count++].fn = fn;
  }
  bool looked = look_fn(n->fn);
  for (int i = 0; i < n->arg_count && !looked; i++) look_fn(place_of_arg(&n->args[i])); // a view in itself
  place_count = before;
}
static void look_place(const Var *var) {
  for (int i = place_count; i--;) if (places[i].var == var) { look_fn(places[i].fn); return; }
}

static void look(const Node *n) {
  if (!n || ++steps > 1000000) return;
  if (n->kind == N_HTML) { look_html(n); return; }
  if (n->kind == N_IF || n->kind == N_MATCH || n->kind == N_CATCH || n->kind == N_TRY_BLOCK) {
    if (n->kind != N_TRY_BLOCK) look(n->a);
    Page before = page, most = page;
    if (n->kind == N_CATCH) branch(n->b, &before, &most);
    else if (n->kind != N_MATCH) branch(n->b, &before, &most), branch(n->c, &before, &most);
    for (int i = 0; i < n->arm_count; i++) branch(n->arms[i].body, &before, &most);
    page = most;
    return;
  }
  if (n->kind == N_CALL) {
    if (n->builtin == B_PART) look_part(n);
    if (n->builtin == B_SCRIPT) look_js(n);
    page.has_title |= n->builtin == B_TITLE, page.has_description |= n->builtin == B_DESCRIPTION, page.no_index |= n->builtin == B_NO_INDEX;
  }
  look(n->a);
  for (int i = 0; i < n->item_count; i++) look(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) if (!place_of_arg(&n->args[i])) look(n->args[i].value);
  look(n->b), look(n->c);
  if (n->kind == N_CALL && n->builtin == B_CONTENT) look_place(n->var);
  if (n->kind == N_CALL && n->fn && n->fn->is_view) { look_view(n); return; }
  if (n->fn && (n->kind == N_LAMBDA || ((n->kind == N_CALL || n->kind == N_METHOD) && (n->fn->is_view || (n->fn->result && n->fn->result->kind == TY_HTML))))) look_fn(n->fn);
}

void check_web(const Program *p) {
  const Fn *layout = NULL;
  for (int i = 0; i < p->route_count; i++) if (p->routes[i]->special == ROUTE_LAYOUT) layout = p->routes[i]->fn;
  for (int i = 0; i < p->route_count; i++) {
    const Route *r = p->routes[i];
    if (!r->fn->is_page || r->special == ROUTE_LAYOUT || r->special == ROUTE_SITEMAP) continue;
    page = (Page){0}, steps = inside_count = 0;
    look_fn(r->fn);
    if (!page.has_parts) continue; // it only goes to another page
    look_fn(layout); // it can give a title too
    if (!page.has_title) TELL(r->loc, "Write at the top of the page: title(\"Our prices\")", "This page has no title");
    if (!page.has_description && !page.no_index && !r->fn->needs_user && !r->special)
      TELL(r->loc, "Write one or two sentences for Google, such as: description(\"Fresh bread in Lahore, every morning\"). Or write noIndex() when it should not be found.", "This page has no description");
  }
}

// ---------- --fix ----------

// Gives how many pictures got their size.
int repair_web(void) {
  int done = 0;
  for (int file = 0; file < file_count; file++) {
    int len, count = 0;
    bool any = false;
    for (int i = 0; i < repair_count; i++) any |= repairs[i].file == file;
    if (!any || in_package(file)) continue;
    const char *path = files[file].path, *text = read_main_file(path, &len);
    Buf b = {0};
    int from = 0;
    for (int at = 0; at < len; at++) {
      if (text[at] != '<') continue;
      for (int i = 0; i < repair_count; i++) { // the same text gets the same size, so it does not matter which one it is
        const Repair *r = &repairs[i];
        size_t n = strlen(r->start);
        if (r->file != file || at < r->from || n > (size_t)(len - at) || memcmp(text + at, r->start, n)) continue;
        const char *tag = text_copy(text + at, (size_t)(len - at)), *end = tag_end(tag);
        if (attribute(tag, end, "width", NULL) || attribute(tag, end, "height", NULL) || attribute(tag, end, "class", NULL) || attribute(tag, end, "style", NULL)) break;
        buf_add(&b, text + from, (size_t)(at - from) + n);
        buf_format(&b, " width=%c%d%c height=%c%d%c", r->quote, r->wide, r->quote, r->quote, r->high, r->quote);
        from = at + (int)n;
        at = from - 1, count++;
        break;
      }
    }
    if (!count) continue;
    buf_add(&b, text + from, (size_t)(len - from));
    if (!replace_file(path, &b)) stop("Cannot write the file ", path);
    printf("%s: %d picture%s got a size\n", path, count, count == 1 ? "" : "s");
    done += count;
  }
  return done;
}
