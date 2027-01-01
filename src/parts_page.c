// asaan parts site.an: a page with every own and ready part, its settings, and the code to copy.
//
// The page is a small website in Asaan. It is written behind the code of the program, so it has the same theme and styles.
// Then parts_only leaves out everything that the program itself would do: its pages, jobs, settings and databases.
#include "asaan.h"
#include "tools.h"
#include "packages.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int parts_from; // where the page starts in the main file. 0: this is a normal program

// What the ready parts need before they show something. The others show the example of their help
static const struct { const char *name, *code; } examples[] = {
  {"column", "column(gap: 2) {\n  text(\"First\")\n  text(\"Second\")\n}"},
  {"row", "row(gap: 2) {\n  button(\"Yes\")\n  button(\"No\", kind: \"plain\")\n}"},
  {"box", "box(padding: 4, border: \"#999\", radius: 2) {\n  text(\"In a box\")\n}"},
  {"grid", "grid(columns: 3) {\n  text(\"One\")\n  text(\"Two\")\n  text(\"Three\")\n}"},
  {"section", "section(\"Our menu\") {\n  text(\"Tea and cake\")\n}"},
  {"hero", "hero(\"Fresh bread\", text: \"Every morning\") {\n  link(\"Order\", to: \"/\", kind: \"main\")\n}"},
  {"menu", "menu(\"My shop\") {\n  link(\"Prices\", to: \"/\")\n}"},
  {"tabs", "tabs {\n  tab(\"First\") { text(\"One\") }\n  tab(\"Second\") { text(\"Two\") }\n}"},
  {"dropdown", "dropdown(\"Options\") {\n  link(\"Settings\", to: \"/\")\n}"},
  {"empty", "empty(\"No orders yet\", icon: \"cart\") {\n  link(\"Show the menu\", to: \"/\")\n}"},
  {"form", "form(to: \"/\") {\n  input(label: \"Name\", name: \"name\")\n  button(\"Send\")\n}"},
  {"step", "form(to: \"/\") {\n  step(\"Your name\") { input(label: \"Name\", name: \"name\") }\n  step(\"Address\") { input(label: \"City\", name: \"city\") }\n  button(\"Send\")\n}"},
  {"showWhen", "form(to: \"/\") {\n  select(label: \"Kind\", name: \"kind\", options: [\"person\", \"company\"])\n  showWhen(\"kind\", is: \"company\") { input(label: \"Company\", name: \"company\") }\n  button(\"Send\")\n}"},
  {"rows", NULL}, // a server fn
  {"image", NULL}, {"video", NULL}, {"tab", NULL}, {"dataTable", NULL}, {"language", NULL}, // these need a file, a table, or the page
  {"pager", "pager(page: 2, size: 20, count: 90)"},
  {"avatar", "avatar(\"Sara Khan\")"},
};

static void quoted(Buf *b, const char *s) { // as a text in Asaan
  buf_text(b, "\"");
  for (; *s; s++) {
    if (*s == '\n') buf_text(b, "\\n");
    else {
      if (strchr("\"\\{}", *s)) buf_text(b, "\\");
      buf_format(b, "%c", *s);
    }
  }
  buf_text(b, "\"");
}

static const char *example_of(const ScreenPart *part) {
  for (size_t i = 0; i < sizeof examples / sizeof *examples; i++) if (!strcmp(examples[i].name, part->name)) return examples[i].code;
  return part->usage;
}

static const char *kind_of(const PartInput *in) {
  static const char *const names[] = {[PART_TEXT] = "text", [PART_INT] = "a whole number", [PART_FLOAT] = "a number", [PART_BOOL] = "true or false", [PART_TEXTS] = "a list of texts",
    [PART_ROWS] = "a list of rows", [PART_LIST] = "a list of objects", [PART_NUMBERS] = "a list of numbers", [PART_SIZES] = "a width and an address for each size", [PART_TIME] = "a time", [PART_ICON] = "the name of an icon", [PART_EVENT] = "what happens: () => ...", [PART_KEY] = "what happens with a key",
    [PART_BIND] = "a `state` that it changes", [PART_DRAG] = "what is moved", [PART_DROP] = "what happens when something is dropped"};
  if (in->kind != PART_CHOICE) return (size_t)in->kind < sizeof names / sizeof *names && names[in->kind] ? names[in->kind] : "";
  Buf b = {0};
  for (const char *c = in->choices; *c; c++) buf_format(&b, *c == ';' ? c[1] ? ", " : "" : "%c", *c);
  return b.data;
}

// ---------- Values for the own parts ----------

static const char *sample(const Type *t, const char *name, int deep);

static const char *new_object(const Class *c, int deep) {
  Buf b = {0};
  buf_format(&b, "%s(", c->name);
  bool any = false;
  for (int i = 0; i < c->make.input_count; i++) {
    const Input *in = &c->make.inputs[i];
    if (in->fallback) continue;
    const char *v = sample(in->type, in->name, deep + 1);
    if (!v) return NULL;
    buf_format(&b, "%s%s: %s", any ? ", " : "", in->name, v), any = true;
  }
  buf_text(&b, ")");
  return b.data;
}

// A value of this type as code. NULL: there is none that is always possible
static const char *sample(const Type *t, const char *name, int deep) {
  static const char *const texts[][2] = {{"name", "Sara Khan"}, {"title", "A title"}, {"email", "sara@example.com"}, {"phone", "0300 1234567"}, {"city", "Lahore"}, {"to", "/"}, {"link", "/"},
    {"url", "/"}, {"color", "#c2410c"}, {"icon", "star"}, {"label", "A label"}};
  if (deep > 4) return NULL;
  switch (t->kind) {
    case TY_INT: return !strcmp(name, "id") ? "1" : "12";
    case TY_FLOAT: case TY_DECIMAL: return "2.5";
    case TY_BOOL: return "true";
    case TY_TIME: return "time.now()";
    case TY_HTML: return "html\"<b>Some text</b>\"";
    case TY_STRING:
      for (size_t i = 0; i < sizeof texts / sizeof *texts; i++) if (!strcmp(texts[i][0], name)) return text_format("\"%s\"", texts[i][1]);
      return "\"Some text\"";
    case TY_OPTIONAL: { const char *v = sample(t->item, name, deep); return v ? v : "null"; }
    case TY_LIST: { const char *v = sample(t->item, name, deep + 1); return v ? text_format("[%s, %s]", v, v) : "[]"; }
    case TY_FN: return t->input_count ? t->input_count == 1 ? "(value) => { }" : NULL : "() => { }"; // an event
    case TY_CLASS: return t->class->is_interface ? NULL : new_object(t->class, deep);
    case TY_ENUM:
      for (int i = 0; i < t->choices->choice_count; i++) if (!t->choices->choices[i].make.input_count) return text_format("%s.%s", t->name, t->choices->choices[i].name);
      return NULL;
    default: return NULL;
  }
}

typedef struct { const char *name, *code, *problem; const Fn *fn; int file; } OwnPart;

static const char *example_of_own(const Fn *fn, const char *name) {
  Buf b = {0};
  const char *place = NULL;
  bool any = false;
  buf_format(&b, "%s(", name);
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    if (in->is_look || in->fallback) continue;
    const Type *t = in->type;
    if (t->kind == TY_FN && t->is_parts) { place = "{\n  text(\"What you write between the brackets\")\n}"; continue; }
    if (t->kind == TY_OPTIONAL) continue;
    const char *v = in->choices ? text_format("\"%.*s\"", (int)strcspn(in->choices, ";"), in->choices) : sample(t, in->name, 0);
    if (!v) return NULL;
    buf_format(&b, "%s%s: %s", any ? ", " : "", in->name, v), any = true;
  }
  buf_text(&b, ")");
  if (place) buf_format(&b, " %s", place);
  return b.data;
}

// ---------- The page ----------

static void indent(Buf *b, const char *code) {
  buf_text(b, "  ");
  for (; *code; code++) buf_format(b, *code == '\n' ? "\n  " : "%c", *code);
  buf_text(b, "\n");
}

static void html_code(Buf *b, const char *code) {
  buf_text(b, "  asaanCode(");
  quoted(b, code);
  buf_text(b, ")\n");
}

static void start_part(Buf *b, const char *name) {
  buf_format(b, "  raw(html\"<hr id='part-%s'>\")\n  heading(", name);
  quoted(b, name);
  buf_text(b, ", level: 3)\n");
}

static void ready_part(Buf *b, const ScreenPart *part) {
  const char *code = example_of(part);
  bool rows = false;
  start_part(b, part->name);
  if (code) indent(b, code);
  else buf_text(b, "  text(\"This part needs a file, a table or a function of your own, so it is not shown here.\", color: \"#777777\")\n");
  html_code(b, code ? code : part->usage);
  for (const PartInput *in = part->inputs; in->name; in++) {
    buf_text(b, rows ? ", [" : "  table([\"Setting\", \"What you give\", \"Without it\"], [[");
    rows = true;
    quoted(b, in->name), buf_text(b, ", "), quoted(b, kind_of(in)), buf_text(b, ", ");
    quoted(b, in->needed ? "it is needed" : in->normal ? in->normal : ""), buf_text(b, "]");
  }
  if (rows) buf_text(b, "], label: \"Settings\")\n");
}

static const char *type_text(const Input *in) {
  if (!in->choices) return in->type->kind == TY_FN && in->type->is_parts ? "parts, between { }" : in->type->name;
  Buf b = {0};
  for (const char *c = in->choices; *c; c++) buf_format(&b, *c == ';' ? c[1] ? ", " : "" : "%c", *c);
  return b.data;
}

static void own_part(Buf *b, const OwnPart *own, int number) {
  bool rows = false;
  start_part(b, own->name);
  if (own->code && !own->problem) {
    buf_format(b, "  raw(html\"<iframe class='asaan-own' src='/own/%d' title='%s'></iframe>\")\n", number, own->name);
    html_code(b, own->code);
  } else {
    buf_text(b, "  text(");
    quoted(b, own->problem ? text_format("It cannot be shown alone: %s", own->problem) : "Asaan cannot make up a value for one of its inputs, so it is not shown.");
    buf_text(b, ", color: \"#777777\")\n");
  }
  for (int i = 0; i < own->fn->input_count; i++) {
    const Input *in = &own->fn->inputs[i];
    if (in->is_look) continue;
    buf_text(b, rows ? ", [" : "  table([\"Input\", \"What you give\", \"\"], [[");
    rows = true;
    quoted(b, in->name), buf_text(b, ", "), quoted(b, type_text(in)), buf_text(b, ", ");
    quoted(b, in->fallback || in->type->kind == TY_OPTIONAL ? "can be left out" : "it is needed"), buf_text(b, "]");
  }
  if (rows) buf_text(b, "], label: \"Inputs\")\n");
}

static bool on_websites(const ScreenPart *part) { return part->name && strcmp(part->name, "list"); } // from `list` on, they are only for windows and phones

static const char page_start[] =
  "\nview asaanCode(code: string) {\n"
  "  raw(html\"<div class='asaan-code'><button type='button'>Copy</button><pre><code>{code}</code></pre></div>\")\n"
  "}\n"
  "page \"/\" () allow public {\n"
  "  stylesheet(css\"\"\"\n"
  ".asaan-code { position: relative; margin: 1rem 0 }\n"
  ".asaan-code pre { margin: 0; padding: 1rem; overflow-x: auto; border: 1px solid #8886; border-radius: .5rem }\n"
  ".asaan-code button { position: absolute; top: .5rem; right: .5rem; padding: .25rem .6rem; font-size: .8rem }\n"
  ".asaan-list { display: flex; flex-wrap: wrap; gap: .25rem 1rem; line-height: 2 }\n"
  ".asaan-own { width: 100%; height: 6rem; border: 0 }\n"
  "\"\"\")\n"
  "  script(js\"\"\"\n"
  "document.addEventListener('click', async e => {\n"
  "  const button = e.target.closest('.asaan-code button')\n"
  "  if (!button) return\n"
  "  await navigator.clipboard.writeText(button.parentElement.querySelector('code').textContent)\n"
  "  button.textContent = 'Copied'\n"
  "  setTimeout(() => button.textContent = 'Copy', 1500)\n"
  "})\n"
  "const fit = frame => {\n"
  "  const body = frame.contentDocument?.body\n"
  "  if (!body?.firstElementChild) return\n"
  "  if (body.querySelector('h1')?.textContent !== 'Internal Server Error') return void (frame.style.height = body.scrollHeight + 16 + 'px')\n"
  "  const text = document.createElement('p')\n"
  "  text.textContent = 'This part has a problem with these values. The terminal says more.'\n"
  "  frame.replaceWith(text)\n"
  "}\n"
  "setInterval(() => document.querySelectorAll('.asaan-own').forEach(fit), 400)\n"
  "\"\"\")\n";

static const char *write_page(const char *text, int len, const char *imports, const OwnPart *own, int own_count) {
  Buf b = {0};
  buf_format(&b, "%s%.*s\n", imports, len, text);
  parts_from = b.len;
  buf_text(&b, page_start);
  buf_text(&b, "  heading(\"Parts\")\n  text(\"Every part that a page can use, with the code to copy. Your theme and your styles are in use here.\")\n");
  buf_text(&b, "  raw(html\"<nav class='asaan-list'>");
  for (int i = 0; i < own_count; i++) buf_format(&b, "<a href='#part-%s'>%s</a>", own[i].name, own[i].name);
  for (const ScreenPart *part = screen_parts; on_websites(part); part++) buf_format(&b, "<a href='#part-%s'>%s</a>", part->name, part->name);
  buf_text(&b, "</nav>\")\n");
  if (own_count) buf_text(&b, "  heading(\"Your own parts\", level: 2)\n");
  for (int i = 0; i < own_count; i++) own_part(&b, &own[i], i + 1);
  buf_text(&b, "  heading(\"Ready parts\", level: 2)\n");
  for (const ScreenPart *part = screen_parts; on_websites(part); part++) ready_part(&b, part);
  buf_text(&b, "}\n");
  for (int i = 0; i < own_count; i++) {
    if (!own[i].code || own[i].problem) continue;
    buf_format(&b, "page \"/own/%d\" () allow public {\n", i + 1);
    indent(&b, own[i].code);
    buf_text(&b, "}\n");
  }
  return b.data;
}

// Does the text of the main file use this word?
static bool word_in_main(const char *word) {
  size_t len = strlen(word);
  #define IS_LETTER(c) (((c) | 32) >= 'a' && ((c) | 32) <= 'z') || ((c) >= '0' && (c) <= '9') || (c) == '_'
  for (int i = files[0].start; i + (int)len <= files[0].end; i++) {
    char before = i > files[0].start ? source.text[i - 1] : ' ', after = i + (int)len < files[0].end ? source.text[i + (int)len] : ' ';
    if (!strncmp(source.text + i, word, len) && !(IS_LETTER(before)) && !(IS_LETTER(after))) return true;
  }
  #undef IS_LETTER
  return false;
}

// The components of the packages that the program itself uses. A name that is taken gets the one of the package before it: KitPanel
static void package_parts(OwnPart *all, int *count, Buf *imports) {
  const Program *p = last_program;
  for (int m = 0; m < used_package_count; m++) {
    int door = 0;
    bool direct = false;
    for (int i = 1; i < file_count; i++) if (!strcmp(files[i].name, used_mains[m])) door = i;
    for (int i = 0; i < p->import_count; i++) direct |= p->imports[i].door == door && !in_package(p->imports[i].file);
    if (!door || !direct) continue;
    for (int i = 0; i < p->view_count; i++) {
      const Fn *fn = p->views[i];
      int from = file_of(fn->loc.pos);
      const char *shared = from == door && fn->is_exported ? fn->name : NULL;
      bool known = false;
      for (int k = 0; k < p->import_count; k++) {
        const Import *one = &p->imports[k];
        if (one->from != from || strcmp(one->own, fn->name)) continue;
        known |= !one->file; // the main file has it, so own_parts did it
        if (one->file == door && one->passes) shared = one->name;
      }
      if (!shared || known || fn->is_window || fn->is_place || fn->is_local) continue;
      const char *name = shared;
      bool taken = word_in_main(name);
      for (int k = 0; k < *count; k++) taken |= !strcmp(all[k].name, name);
      if (taken) {
        Buf b = {0};
        bool big = true;
        for (const char *c = used_packages[m]; *c; c++) {
          if (*c == '-' || *c == '_') big = true;
          else buf_format(&b, "%c", big && *c >= 'a' && *c <= 'z' ? *c - 32 : *c), big = false;
        }
        name = text_format("%s%s", b.data, shared);
        for (int k = 0; k < *count; k++) if (!strcmp(all[k].name, name)) name = NULL, k = *count;
        if (!name || word_in_main(name)) continue;
      }
      buf_format(imports, name == shared ? "import { %s } from \"%s\"\n" : "import { %s as %s } from \"%s\"\n", shared, name == shared ? used_packages[m] : name, used_packages[m]);
      all[(*count)++] = (OwnPart){.name = name, .code = example_of_own(fn, name), .fn = fn, .file = from};
    }
  }
}

// Finds the own parts of the program that was checked last. `imports` gets a line for those of other files.
static OwnPart *own_parts(int *count, Buf *imports) {
  const Program *p = last_program;
  OwnPart *all = mem(sizeof *all * (size_t)(p->view_count + 1));
  for (int i = 0; i < p->view_count; i++) {
    const Fn *fn = p->views[i];
    int from = file_of(fn->loc.pos);
    const char *name = from ? NULL : fn->name;
    if (fn->is_window || fn->is_place || fn->is_local || is_own_file(from)) continue;
    for (int k = 0; k < p->import_count && !name; k++) if (!p->imports[k].file && p->imports[k].from == from && !strcmp(p->imports[k].own, fn->name)) name = p->imports[k].name;
    if (!name) {
      if (!fn->is_exported || strstr(files[from].name, "packages/") || strstr(files[from].name, "../")) continue; // nobody else can use it
      name = fn->name;
      buf_format(imports, "import { %s } from \"./%s\"\n", name, files[from].name);
    }
    all[(*count)++] = (OwnPart){.name = name, .code = example_of_own(fn, name), .fn = fn, .file = from};
  }
  package_parts(all, count, imports);
  return all;
}

// Gives the code of the program with the page. The program was compiled before, without a mistake.
const char *parts_program(const char *path, const char *text, int len) {
  int count = 0;
  Buf imports = {0}, none = {0};
  OwnPart *own = own_parts(&count, &imports);
  const char *before = imports.len ? imports.data : "", *code = write_page(text, len, before, own, count);
  if (compile(path, code, (int)strlen(code), MODE_CHECK, &none)) return code;
  for (int i = 0; i < count; i++) { // one of them cannot stand alone. Which?
    if (!own[i].code) continue;
    code = write_page(text, len, before, &own[i], 1);
    if (compile(path, code, (int)strlen(code), MODE_CHECK, &none)) continue;
    const char *start = strstr(error_text.data, "Error: ");
    own[i].problem = start ? text_format("%.*s", (int)strcspn(start + 7, "\r\n"), start + 7) : "it has a mistake";
  }
  return write_page(text, len, before, own, count);
}

static bool is_ours(Loc loc) { return loc.pos >= parts_from && !file_of(loc.pos); }

// Called between reading and checking the program.
void parts_only(Program *p) {
  int kept = 0;
  for (int i = 0; i < p->route_count; i++) if (p->routes[i]->fn && is_ours(p->routes[i]->fn->loc)) p->routes[kept++] = p->routes[i];
  p->route_count = kept;
  p->step_count = p->timed_count = p->app_count = p->offline_count = 0;
  p->single_page = p->has_app = p->app_memory = p->traces = false;
  p->app_install = NULL;
  p->single_page_loc.len = p->app_memory_loc.len = p->app_install_loc.len = 0;
  for (int i = 0; i < p->fn_count; i++) if (!strcmp(p->fns[i]->name, "main") && !p->fns[i]->owner && p->fns[i]->body) p->fns[i]->body->item_count = 0;
}
