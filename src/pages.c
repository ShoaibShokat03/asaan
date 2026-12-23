// css"..." and js"...": finds mistakes, and turns each value into a name, so that a value can never become code.
#include "asaan.h"
#include <string.h>

static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

Program *program_now;

static uint64_t hash(const char *s) {
  uint64_t h = 14695981039346656037u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 1099511628211u;
  return h;
}

// The same code gets the same name, and changed code gets a new one, so browsers can keep the file for ever.
const char *add_code_file(const char *text, const char *ending) {
  Program *p = program_now;
  const char *name = text_format("%016llx.%s", (unsigned long long)hash(text), ending);
  for (int i = 0; i < p->code_count; i++)
    if (!strcmp(p->codes[i].name, name)) return name;
  LIST_ADD(p->codes, p->code_count, p->code_cap, ((__typeof__(*p->codes)){name, text}));
  return name;
}

// The two :not make it as strong as a style attribute, against every rule of the page. Scripts can still change it.
const char *add_style(const char *css) {
  const char *name = text_format("%016llx", (unsigned long long)hash(css));
  if (!program_now->html_styles.len || !strstr(program_now->html_styles.data, name)) buf_format(&program_now->html_styles, "[data-an-style=\"%s\"]:not(#_):not(#_){%s}\n", name, css);
  return name;
}

void finish_styles(void) {
  if (program_now->html_styles.len) program_now->style_file = add_code_file(program_now->html_styles.data, "css");
}

static void name_file(Node *n, Buf *code, const char *ending) { n->name = add_code_file(code->len ? code->data : "", ending); }

typedef struct { char open[200]; int count; } Brackets;

static bool bracket(Brackets *b, char c, Node *n) {
  if (strchr("([{", c)) {
    if (b->count == (int)sizeof b->open) return error_at(n->loc, NULL, "The brackets in this code are too deep"), false;
    b->open[b->count++] = c;
  } else if (strchr(")]}", c)) {
    char want = c == ')' ? '(' : c == ']' ? '[' : '{';
    if (!b->count || b->open[b->count - 1] != want) return error_at(n->loc, NULL, "This code has a `%c` too much, or a bracket before it is not closed", c), false;
    b->count--;
  }
  return true;
}

static bool all_closed(const Brackets *b, Node *n) {
  if (b->count) error_at(n->loc, NULL, "A `%c` in this code is not closed", b->open[b->count - 1]);
  return !b->count;
}

// Moves over a comment. False when there is none here.
static bool skip_comment(const char **p, bool lines, char *in) {
  const char *s = *p;
  if (s[0] != '/' || (s[1] != '*' && !(lines && s[1] == '/'))) return false;
  const char *end = strstr(s + 2, s[1] == '*' ? "*/" : "\n");
  if (!end) *in = s[1] == '*' ? '*' : 0;
  *p = end ? end + (s[1] == '*' ? 2 : 0) : s + strlen(s);
  return true;
}

static const char quote_help[] = "Write the value outside the quotes.";

// A value becomes var(--x1). It can only be a whole word of a declaration: `color: {{color}}`.
void check_css(Node *n, bool *is_number) {
  Buf code = {0};
  Brackets open = {0};
  char in = 0, last = ';'; // in: a quote, * for a comment, u for url( ). last: the last letter that matters
  bool declaration = false, has_value = false;
  n->op = program_now->css_values + 1; // the number of its first value
  const char *unit_at = NULL; // text after a value that is already used as its unit
  for (int i = 0, k = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind != N_TEXT) {
      if (in) return error_at(part->loc, quote_help, "A value cannot be used inside quotes, url( ) or a comment of css");
      if (!declaration || !open.count) return error_at(part->loc, "Values can go after the `:`, like: css\".note { color: {{color}} }\"", "A value cannot be used in this place of css");
      if (!strchr(" \t\r\n:(,*/+", last)) return error_at(part->loc, "Put a space before it.", "A value in css must be a whole word");
      const char *after = i + 1 < n->item_count && n->items[i + 1]->kind == N_TEXT ? n->items[i + 1]->name : "";
      int unit = 0;
      while (is_letter(after[unit])) unit++;
      if (!unit && *after == '%') unit = 1;
      if (unit > 8 || (after[unit] && !strchr(" \t\r\n;,)}*/+!", after[unit])) || (!*after && i + 1 < n->item_count)) return error_at(part->loc, "Put a space or `;` after it. Only a unit can follow directly, like: {{width}}px", "A value in css must be a whole word");
      buf_format(&code, unit == 0 ? "var(--x%d)" : *after == '%' ? "calc(var(--x%d)*1%%)" : "calc(var(--x%d)*1%.*s)", ++program_now->css_values, unit, after);
      is_number[k++] = unit > 0;
      unit_at = unit ? after + unit : NULL;
      has_value = true;
      last = 'v';
      continue;
    }
    for (const char *p = unit_at ? unit_at : part->name; *p;) {
      const char *from = p;
      if (in == '*') {
        const char *end = strstr(p, "*/");
        p = end ? end + 2 : p + strlen(p);
        if (end) in = 0;
      } else if (in) {
        if (*p == '\\' && p[1]) p++;
        else if (*p == (in == 'u' ? ')' : in)) {
          if (in == 'u') open.count--;
          in = 0;
        } else if (*p == '\n' && in != 'u') return error_at(n->loc, NULL, "This css has a quote that is not closed");
        p++;
      } else if (!skip_comment(&p, false, &in)) {
        char c = *p++;
        if (c == '"' || c == '\'') in = c;
        if (!bracket(&open, c, n)) return;
        if (c == '(' && p - part->name >= 4 && !strncmp(p - 4, "url", 3)) {
          const char *q = p;
          while (is_space(*q)) q++;
          if (*q != '"' && *q != '\'') in = 'u';
        }
        if (c == '{' && has_value) return error_at(n->loc, "Values can go after the `:`, like: css\".note { color: {{color}} }\"", "A value cannot be used in the part before a `{` in css");
        if (c == ':') declaration = true;
        if (strchr(";{}", c)) declaration = has_value = false;
        last = c;
      }
      buf_add(&code, from, (size_t)(p - from));
    }
    unit_at = NULL;
  }
  if (in) return error_at(n->loc, NULL, "This css has a quote, url( ) or comment that is not closed");
  if (all_closed(&open, n)) name_file(n, &code, "css");
}

// Can a / after this be the start of a pattern, such as /ab+c/ ? Otherwise it divides.
static bool before_pattern(const char *start, const char *p) {
  static const char *const words[] = {"return", "typeof", "case", "in", "of", "delete", "void", "else", "do", "await", "yield", NULL};
  while (p > start && is_space(p[-1])) p--;
  if (p == start) return true;
  if (strchr(")]}", p[-1]) || p[-1] == '"' || p[-1] == '\'' || p[-1] == '`') return false;
  const char *end = p;
  while (p > start && (is_letter(p[-1]) || is_digit(p[-1]) || p[-1] == '_' || p[-1] == '$')) p--;
  if (p == end) return true;
  for (int i = 0; words[i]; i++)
    if ((size_t)(end - p) == strlen(words[i]) && !strncmp(p, words[i], (size_t)(end - p))) return true;
  return false;
}

// Moves over /ab[/]c/. Stays when it does not end on this line; then it was not a pattern.
static const char *skip_pattern(const char *p) {
  bool list = false;
  for (const char *q = p + 1; *q && *q != '\n'; q++) {
    if (*q == '\\' && q[1] && q[1] != '\n') q++;
    else if (*q == '[') list = true;
    else if (*q == ']') list = false;
    else if (*q == '/' && !list) return q + 1;
  }
  return p + 1;
}

static bool is_word_at(const char *p, const char *word) {
  size_t len = strlen(word);
  return !strncmp(p, word, len) && !is_letter(p[len]) && !is_digit(p[len]) && p[len] != '_' && p[len] != '$';
}

// A value becomes the name of an input of the function around the code. The page gives it as JSON.
void check_js(Node *n) {
  Buf code = {0};
  Brackets open = {0};
  int count = 0, inside[20], depth = 0; // the ${ } inside `...`, and how many brackets were open there
  char in = 0;
  for (int i = 0; i < n->item_count; i++) count += n->items[i]->kind != N_TEXT;
  buf_text(&code, "(async (");
  for (int i = 0; i < count; i++) buf_format(&code, "%s$an%d", i ? ", " : "", i + 1);
  buf_text(&code, ") => {\n");
  count = 0;
  for (int i = 0; i < n->item_count; i++) {
    Node *part = n->items[i];
    if (part->kind != N_TEXT) {
      if (in) return error_at(part->loc, in == '`' ? "Write it like: `Hello ${ {{name}} }`" : quote_help, "A value cannot be used inside quotes or a comment of js. It brings its own quotes");
      buf_format(&code, " $an%d ", ++count);
      continue;
    }
    for (const char *p = part->name; *p;) {
      const char *from = p;
      if (in == '*') {
        const char *end = strstr(p, "*/");
        p = end ? end + 2 : p + strlen(p);
        if (end) in = 0;
      } else if (in) {
        char c = *p++;
        if (c == '\\' && *p) p++;
        else if (c == in) in = 0;
        else if (c == '\n' && in != '`') return error_at(n->loc, NULL, "This js has a quote that is not closed");
        else if (c == '$' && in == '`' && *p == '{') {
          if (depth == 20) return error_at(n->loc, NULL, "The text in this js is too deep");
          if (!bracket(&open, '{', n)) return;
          inside[depth++] = open.count;
          in = 0;
          p++;
        }
      } else if (skip_comment(&p, true, &in)) {
      } else if (*p == '/' && before_pattern(part->name, p)) p = skip_pattern(p);
      else {
        if ((p == part->name || p[-1] == '\n') && !open.count) {
          const char *q = p;
          while (*q == ' ' || *q == '\t') q++;
          if ((is_word_at(q, "import") && q[6 + strspn(q + 6, " \t")] != '(') || is_word_at(q, "export"))
            return error_at(n->loc, "Put the code in a file in the folder `public`, and use: raw(html\"<script type='module' src='/app.js'></script>\")", "`import` and `export` cannot be used in js\"...\"");
        }
        char c = *p++;
        if (c == '"' || c == '\'' || c == '`') in = c;
        else if (c == '}' && depth && inside[depth - 1] == open.count) depth--, open.count--, in = '`';
        else if (!bracket(&open, c, n)) return;
      }
      buf_add(&code, from, (size_t)(p - from));
    }
  }
  if (in) return error_at(n->loc, NULL, "This js has a quote or comment that is not closed");
  if (!all_closed(&open, n)) return;
  buf_text(&code, count ? "\n})(...JSON.parse(document.currentScript.dataset.values));\n" : "\n})();\n");
  name_file(n, &code, "js");
}
