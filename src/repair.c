// Mistakes that repair themselves: asaan check --fix. Also the exact repair in check --json, and in editors.
// Everything is worked out from a finished error: its message, its help and the code at its place. So the compiler itself
// knows nothing of repairs. `sure`: the program can only have meant this. All others are only shown.
// A repair never adds or removes a line, a `catch`, an `allow` or a check.
#include "asaan.h"
#include "tools.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static bool letter(char c) { return isalnum((unsigned char)c) || c == '_'; }

static const char *word_at(int pos, int end) {
  int n = 0;
  while (pos + n < end && letter(source.text[pos + n])) n++;
  return text_copy(source.text + pos, (size_t)n);
}

static bool starts(const char *text, const char *with) { return !strncmp(text, with, strlen(with)); }
static bool one_of(const char *word, const char *const *list) {
  for (; *list; list++) if (!strcmp(*list, word)) return true;
  return false;
}

// One letter too many, too few or wrong, or two that changed places.
static bool almost(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b), i = 0;
  if (la < 4 || lb < 4) return false;
  while (a[i] && a[i] == b[i]) i++;
  if (la == lb) return !strcmp(a + i + 1, b + i + 1) || (a[i] == b[i + 1] && a[i + 1] == b[i] && !strcmp(a + i + 2, b + i + 2));
  const char *longer = la > lb ? a : b, *shorter = la > lb ? b : a;
  return strlen(longer) == strlen(shorter) + 1 && !strcmp(longer + i + 1, shorter + i) && !(longer[i] == 's' && !longer[i + 1]); // `item` and `items` are two names
}

static bool give(CodeRepair *r, int pos, int len, const char *text, bool sure) {
  *r = (CodeRepair){.loc = {pos, len}, .text = text, .sure = sure};
  return true;
}

// 'text' and `text ${name}`
static bool give_quotes(CodeRepair *r, int pos, int end) {
  char quote = source.text[pos];
  Buf b = {0};
  buf_text(&b, "\"");
  int i = pos + 1;
  for (; i < end && source.text[i] != quote; i++) {
    char c = source.text[i];
    if (c == '\n' || c == '\r' || c == '"' || c == '\\') return false;
    if (quote == '`' && c == '$' && i + 1 < end && source.text[i + 1] == '{') {
      while (i + 1 < end && source.text[i + 1] != '}') {
        if (strchr("\n\"'`", source.text[++i])) return false;
        buf_add(&b, source.text + i, 1);
      }
      buf_text(&b, "}"), i++;
      continue;
    }
    if (c == '{' || c == '}') buf_text(&b, "\\");
    buf_add(&b, &c, 1);
  }
  if (i >= end) return false;
  buf_text(&b, "\"");
  return give(r, pos, i + 1 - pos, b.data, true);
}

// "Write: list.add(item)", for a word after a point. In the list: words that mean the same and take the same.
static bool give_member(CodeRepair *r, int pos, int end, const char *word, const char *help) {
  static const char *const same[] = {"push", "append", "concat", "extend", "size", "len", "count", "toUpperCase", "toLowerCase", "strtoupper", "strtolower", "includes", "has", "contains",
    "substring", "trimLeft", "trimRight", "ltrim", "rtrim", "ucfirst", "some", "every", "toSorted", "toReversed", "empty", "avg", "mean", "distinct", "flatten", "delete", "containsKey",
    "hasOwnProperty", "union", "intersection", "difference", "strip", "gzip", "deflate", "warning", NULL};
  const char *dot = strchr(help, '.'), *to;
  if (!one_of(word, same) || !dot || strstr(help, "or: ") || strstr(help, " or ")) return false;
  size_t n = 0;
  while (letter(dot[1 + n])) n++;
  if (!n) return false;
  to = text_copy(dot + 1, n);
  int len = (int)strlen(word), after = pos + len;
  bool called = after < end && source.text[after] == '(', calls = dot[1 + n] == '(';
  if (!calls && called) { // list.size() is list.length
    if (after + 1 >= end || source.text[after + 1] != ')') return false;
    len += 2;
  } else if (calls && !called) return false;
  return give(r, pos, len, to, true);
}

bool repair_of(const Problem *p, CodeRepair *r) {
  static const char *const values[] = {"True", "False", "TRUE", "FALSE", "None", "NULL", "nil", "undefined", "self", NULL};
  static const char *const makes_fn[] = {"function", "func", "def", "fun", NULL};
  static const char *const shows[] = {"println", "puts", NULL}; // printf puts values in another way, and alert opens a window
  int file = file_of(p->loc.pos), pos = p->loc.pos, end = files[file].end, stop = pos + p->loc.len;
  const char *help = p->help, *code = source.text + pos, *to;
  if (p->is_warning || !help || pos >= end || !p->loc.len) return false;
  const char *word = word_at(pos, end);
  int len = (int)strlen(word);
  if (starts(help, "Did you mean `") && len) {
    const char *from = help + 14, *close = strchr(from, '`');
    if (!close || !strstr(p->message, text_format("`%s`", word))) return false;
    to = text_copy(from, (size_t)(close - from));
    for (const char *c = to; *c; c++) if (!letter(*c)) return false;
    return give(r, pos, len, to, p->only_one && almost(word, to));
  }
  if (strstr(p->message, "takes time, so it needs `await`")) {
    if (starts(word, "await")) return false;
    bool more = stop < end && (source.text[stop] == '.' || source.text[stop] == '[' || (source.text[stop] == '?' && source.text[stop + 1] == '.'));
    return give(r, pos, p->loc.len, text_format(more ? "(await %.*s)" : "await %.*s", p->loc.len, code), true);
  }
  if (starts(p->message, "Semicolons are not used")) {
    int i = pos + 1;
    while (i < end && (source.text[i] == ' ' || source.text[i] == '\t')) i++;
    return give(r, pos, 1, "", i >= end || source.text[i] == '\n' || source.text[i] == '\r' || source.text[i] == '}' || starts(source.text + i, "//"));
  }
  if (starts(p->message, "Text uses double quotes")) return give_quotes(r, pos, end);
  if (starts(p->message, "This language has no `===`")) return give(r, pos, 3, *code == '=' ? "==" : "!=", true);
  if (starts(p->message, "`#` does not start a comment")) return give(r, pos, 1, "//", true);
  if (starts(p->message, "Names do not start with $")) return give(r, pos, 1, "", true);
  if (starts(p->message, "`::` is not used here")) return give(r, pos, 2, ".", true);
  if (starts(p->message, "`->` is not used here") && starts(help, "Write the result type")) {
    int from = pos, to_end = pos + 2;
    while (from > files[file].start && source.text[from - 1] == ' ') from--;
    while (to_end < end && source.text[to_end] == ' ') to_end++;
    return give(r, from, to_end - from, ": ", true);
  }
  if (!strcmp(word, "const") && starts(help, "Use `let` here")) return give(r, pos, len, "let", true);
  if (one_of(word, makes_fn) && starts(help, "Use `fn` to make")) return give(r, pos, len, "fn", true);
  if ((!strcmp(word, "elif") || !strcmp(word, "elseif")) && strstr(help, "`else if`")) return give(r, pos, len, "else if", true);
  if (!strcmp(word, "and") && starts(help, "Write &&")) return give(r, pos, len, "&&", true);
  if (!strcmp(word, "or") && starts(help, "Write ||")) return give(r, pos, len, "||", true);
  if (!strcmp(word, "struct") && starts(help, "Use `class`")) return give(r, pos, len, "class", true);
  if (!strcmp(word, "new") && starts(help, "Leave it out") && code[len] == ' ') return give(r, pos, len + 1, "", true);
  if (!strcmp(word, "console") && starts(code, "console.log(")) return give(r, pos, 11, "print", true);
  if (one_of(word, shows) && starts(help, "Use print(")) return give(r, pos, len, "print", true);
  if (!strcmp(word, "throw") && starts(code, "throw new Error(\"")) { // throw new Error("No stock") is fail "No stock"
    int i = pos + 17;
    while (i < end && source.text[i] != '"' && source.text[i] != '\n' && source.text[i] != '\\') i++;
    if (i + 1 >= end || source.text[i] != '"' || source.text[i + 1] != ')') return false;
    return give(r, pos, i + 2 - pos, text_format("fail %.*s", i + 1 - (pos + 16), source.text + pos + 16), true);
  }
  if (starts(help, "Use `var` instead of `let` on line ")) { // perhaps the change is the mistake, so it is not sure
    int line = atoi(help + 35);
    if (line < 1 || line > files[file].line_count) return false;
    int i = files[file].lines[line - 1];
    while (i < end && (source.text[i] == ' ' || source.text[i] == '\t')) i++;
    return starts(source.text + i, "let ") && give(r, i, 3, "var", false);
  }
  if ((starts(help, "Write: ") || starts(help, "Write `")) && len) {
    to = help + 7;
    size_t n = 0;
    while (letter(to[n])) n++;
    bool alone = n && (!to[n] || !strcmp(to + n, "`."));
    if (alone && (one_of(word, values) || (help_for_type(word) && !strcmp(help_for_type(word), help)))) return give(r, pos, len, text_copy(to, n), true);
    if (pos && source.text[pos - 1] == '.' && starts(help, "Write: ")) return give_member(r, pos, end, word, help + 7);
  }
  return false;
}

// ---------- Codes ----------

// The most common mistakes. A code never changes and is never used again for something else. Add new ones at the end.
static const Mistake mistakes[] = {
  {"A101", "does not exist here", "names", "This name was never made, or it was made in other { } brackets, in another function or in another file. A `fn` sees only its inputs and `const`."},
  {"A102", "There is no function called", "functions", "Make it with `fn`, or import it: import { total } from \"./shop\". Asaan does not have the ready functions of other languages."},
  {"A103", "has nothing called", "ready-functions", "This type does not have such a field or function. The page of the type lists them all, such as: asaan guide lists"},
  {"A104", "cannot change", "names", "`let` never changes. Use `var` for a name that gets a new value. Inputs of a function never change: copy them first."},
  {"A105", "is not a type", "types", "The types are: string, int, decimal (money), float, bool, bytes, [T], {string: T}, T? and your own classes and enums."},
  {"A106", "This must be `", "types", "The value has another type. Types never change by themselves: write \"{n}\", int(text, 0), decimal(n) or float(n)."},
  {"A107", "can fail, and that is not handled here", "errors", "Write `catch` after it to handle the error here, or `try` before it to pass the error on. Then the function says `fails`."},
  {"A108", "passes an error on, so", "errors", "Only a function that says `fails` can pass an error on: fn load(): string fails { }"},
  {"A109", "takes time, so it needs `await`", "async", "Files, other servers and the database take time. Write `await` before the call: try await file.read(\"a.txt\")"},
  {"A110", "can be `null`", "null", "Look first: if x != null { }, or give a value for it: x ?? \"nothing\""},
  {"A111", "Semicolons are not used", "names", "Each statement goes on its own line, without `;`."},
  {"A112", "Text uses double quotes", "text", "Text is only \"text\". Values go inside: \"Hello {name}\"."},
  {"A113", "`+` is only for numbers", "text", "Put values inside the text: \"{first} {last}\". Make a long text from a list: list.join(\"\")"},
  {"A114", "has no `===`", "choices", "Write `==` and `!=`. They never convert types."},
  {"A115", "needs a type", "types", "An input of a function always has a type: fn add(a: int, b: int): int { }"},
  {"A116", "alone does not say what", "null", "Write the type: let name: string? = null"},
  {"A117", "is never used", "names", "Remove it, or start its name with `_`."},
  {"A118", "is not a word of this language", "words", "The word comes from another language. The page `words` shows the words side by side."},
  {"A119", "is not used like this", "words", "The word comes from another language, or stands in the wrong place."},
  {"A120", "must say who may", "logins", "Each page and api says who may open it: `allow public`, `allow user` or `allow admin`."},
  {"A121", "The package `", "packages", "See which packages you have: asaan packages. What one may use: asaan allow shop files"},
  {"A122", "Expected `", "words", "The code is not complete here, or a sign is wrong. Look also at the end of the line before."},
  {"A123", "has no matching", "names", "A bracket or quote was opened and not closed."},
  {"A124", "This line never runs", "functions", "The code before it always leaves, with `return`, `fail`, `break` or `continue`."},
  {"A125", "is not used correctly", "ready-functions", "The call has too many inputs, too few, or a wrong one. The help shows the right form."},
  {"A126", "needs two names", "maps", "for key, value in map { }"},
  {"A127", "is there already", "names", "Two things have the same name. Choose another name for one of them."},
  {"A128", "There is no table", "database", "Make a table in the code: table notes: Note. Then it is there by itself."},
};

const Mistake *mistake_of(const char *message) {
  for (size_t i = 0; i < sizeof mistakes / sizeof *mistakes; i++) if (strstr(message, mistakes[i].part)) return &mistakes[i];
  return NULL;
}

const Mistake *mistake_called(const char *code) {
  for (size_t i = 0; i < sizeof mistakes / sizeof *mistakes; i++)
    if ((code[0] == 'a' || code[0] == 'A') && !strcmp(code + 1, mistakes[i].code + 1)) return &mistakes[i];
  return NULL;
}

// ---------- asaan check --fix ----------

typedef struct { const char *name, *path; Buf text; bool changed; } Changed; // name NULL: the main file
static Changed *changed;
static int changed_count, changed_cap;
static const char *(*read_disk)(const char *name, int *len, const char **problem);

static Changed *changed_called(const char *name) {
  for (int i = 0; i < changed_count; i++) if (changed[i].name && !strcmp(changed[i].name, name)) return &changed[i];
  return NULL;
}

static const char *read_changed(const char *name, int *len, const char **problem) {
  const Changed *c = changed_called(name);
  if (!c) return read_disk(name, len, problem);
  *len = (int)c->text.len;
  return c->text.data;
}

int check_and_fix(const char *path) {
  int len, repaired = 0;
  Buf none = {0}, told = {0};
  const char *text = read_main_file(path, &len), *last = NULL;
  read_disk = read_import;
  read_import = read_changed;
  changed = NULL;
  changed_count = changed_cap = 0;
  LIST_ADD(changed, changed_count, changed_cap, ((Changed){.path = path}));
  buf_add(&changed[0].text, text, (size_t)len);
  bool ok = false;
  for (int round = 0; round < 1000; round++) {
    none.len = 0;
    ok = compile(path, changed[0].text.data ? changed[0].text.data : "", (int)changed[0].text.len, MODE_CHECK, &none);
    if (ok) break;
    const Problem *p = NULL;
    CodeRepair r;
    for (int i = 0; i < problem_count && !p; i++) {
      int file = file_of(problems[i].loc.pos);
      if (is_own_file(file) || in_package(file) || !repair_of(&problems[i], &r) || !r.sure) continue;
      p = &problems[i];
    }
    if (!p) break;
    int file = file_of(r.loc.pos), at = r.loc.pos - files[file].start;
    const char *place = text_format("%d %d %s", file, at, r.text);
    if (last && !strcmp(last, place)) break; // it did not help
    last = place;
    Changed *c = file ? changed_called(files[file].name) : &changed[0];
    if (!c) {
      LIST_ADD(changed, changed_count, changed_cap, ((Changed){.name = files[file].name, .path = files[file].path}));
      c = &changed[changed_count - 1];
      buf_add(&c->text, source.text + files[file].start, (size_t)(files[file].end - files[file].start));
    }
    if (at < 0 || (size_t)(at + r.loc.len) > c->text.len || memcmp(c->text.data + at, source.text + r.loc.pos, (size_t)r.loc.len)) break;
    buf_format(&told, "  %s, line %d: %.*s%s\n", c->path, line_of(r.loc.pos), r.loc.len, source.text + r.loc.pos, *r.text ? text_format(" -> %s", r.text) : " removed");
    Buf next = {0};
    buf_add(&next, c->text.data, (size_t)at);
    buf_text(&next, r.text);
    buf_add(&next, c->text.data + at + r.loc.len, c->text.len - (size_t)(at + r.loc.len));
    c->text = next;
    c->changed = true;
    repaired++;
  }
  for (int i = 0; i < changed_count; i++)
    if (changed[i].changed && !replace_file(changed[i].path, &changed[i].text)) return fprintf(stderr, "Cannot write the file %s\n", changed[i].path), 2;
  if (repaired) printf("%s%s repaired\n", told.data, repaired == 1 ? "1 mistake" : text_format("%d mistakes", repaired));
  else puts(ok ? "There is nothing to repair" : "Nothing can be repaired for sure");
  if (ok) return puts(warning_text.data ? text_format("\n%s\nNo errors found", warning_text.data) : "No errors found"), 0;
  fflush(stdout);
  fprintf(stderr, "\n%d left:\n\n%s", error_count, error_text.data);
  return 1;
}
