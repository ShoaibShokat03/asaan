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

// Whole groups of mistakes, for a message that is not above. One code has several parts of messages, in small letters. The first one that fits counts.
static const Mistake groups[] = {
  {"A129", "already exists", "names", "Something stands here two times, or the name is taken. Keep one of them, or choose another name."},
  {"A129", "is written two times", "", ""},
  {"A129", "is written twice", "", ""},
  {"A129", "was already chosen", "", ""},
  {"A129", "is there twice", "", ""},
  {"A129", "are written twice", "", ""},
  {"A129", "is handled twice", "", ""},
  {"A129", "have the name", "", ""},
  {"A129", "there are two", "", ""},
  {"A129", "two different parts", "", ""},
  {"A129", "already has", "", ""},
  {"A129", "can have only one", "", ""},
  {"A129", "more than once", "", ""},
  {"A129", "already part of the language", "", ""},
  {"A129", "is already", "", ""},
  {"A130", "cannot be used here", "words", "The word is right, but not in this place. The help says where it belongs: in a page, in an event, in a function, or at the top of the file."},
  {"A130", "cannot be used in", "", ""},
  {"A130", "cannot be used inside", "", ""},
  {"A130", "cannot be inside", "", ""},
  {"A130", "cannot be in ", "", ""},
  {"A130", "cannot be used directly", "", ""},
  {"A130", "cannot stand", "", ""},
  {"A130", "can only be used", "", ""},
  {"A130", "can only be in", "", ""},
  {"A130", "works only in", "", ""},
  {"A130", "belongs directly into", "", ""},
  {"A130", "must be at the top", "", ""},
  {"A130", "only works in", "", ""},
  {"A130", "is not used here", "", ""},
  {"A130", "stands in the wrong place", "", ""},
  {"A130", "cannot be used while", "", ""},
  {"A131", "must be a number from", "types", "A value or a count is outside its limits. The message shows the limit."},
  {"A131", "must be from", "", ""},
  {"A131", "must be between", "", ""},
  {"A131", "is too large", "", ""},
  {"A131", "is too big", "", ""},
  {"A131", "is too long", "", ""},
  {"A131", "is too little", "", ""},
  {"A131", "is too much", "", ""},
  {"A131", "at most", "", ""},
  {"A131", "at least", "", ""},
  {"A131", "too many", "", ""},
  {"A131", "the smallest is", "", ""},
  {"A131", "the largest is", "", ""},
  {"A132", "must be a plain text", "text", "Asaan must know this value before the program starts. Write it directly in the code, without { } and without a variable."},
  {"A132", "must be a fixed", "", ""},
  {"A132", "must be written in quotes", "", ""},
  {"A132", "needs a plain text", "", ""},
  {"A132", "plain text", "", ""},
  {"A132", "fixed value", "", ""},
  {"A132", "must be known", "", ""},
  {"A133", "needs both sides", "types", "Both sides of a sign need the same type, and a condition needs true or false. Convert first: float(n), decimal(n), or write x != null."},
  {"A133", "cannot be compared", "", ""},
  {"A133", "cannot compare", "", ""},
  {"A133", "is only for numbers", "", ""},
  {"A133", "this must be a condition", "", ""},
  {"A133", "must be a condition", "", ""},
  {"A134", "works in the browser", "live-screens", "A page has two sides. The server has the database, the files and the secrets. The browser has state and events. To go from the browser to the server, call a `server fn`."},
  {"A134", "works only on the server", "", ""},
  {"A134", "runs in the browser", "", ""},
  {"A134", "on the server", "", ""},
  {"A134", "in the browser", "", ""},
  {"A134", "between the browser and the server", "", ""},
  {"A135", "another core", "parallel", "Parts of a program that run at the same time cannot change the same value. Give each part its own, or use `shared`."},
  {"A135", "all cores", "", ""},
  {"A135", "use the same", "", ""},
  {"A135", "at the same time", "", ""},
  {"A136", "cannot use this", "logins", "It is about who may open or call this. `allow public` is everybody, `allow user` is a signed-in person, and `allow role(\"admin\")` is only that role."},
  {"A136", "can use this", "", ""},
  {"A136", "who can", "", ""},
  {"A136", "with `allow`", "", ""},
  {"A136", "`allow user`", "", ""},
  {"A136", "is not signed in", "", ""},
  {"A136", "everybody can", "", ""},
  {"A137", "has no field", "classes", "The name after the dot or before the `:` is not in this class, function or table. Look at the help for the right names, and at small and big letters."},
  {"A137", "has no input called", "", ""},
  {"A137", "has no column", "", ""},
  {"A137", "there is no field", "", ""},
  {"A138", "has no table", "database", "It is about a table or a question to the database. A table takes its columns from the fields of its class."},
  {"A138", "the table", "", ""},
  {"A138", "the database", "", ""},
  {"A138", "a database", "", ""},
  {"A138", "`db.", "", ""},
  {"A139", "must give back", "functions", "The type after the `:` says what the function gives back. Every way through the function must give such a value."},
  {"A139", "gives nothing", "", ""},
  {"A139", "does not give", "", ""},
  {"A139", "gives more than one", "", ""},
  {"A139", "must return", "", ""},
  {"A139", "not every way", "", ""},
  {"A139", "needs a result", "", ""},
  {"A140", "does not compile", "functions", "A name of a type, a group or a function is not a value by itself. Call it with ( ), or use what it gives back."},
  {"A140", "is made outside all functions", "", ""},
  {"A140", "is not a value", "", ""},
  {"A140", "not a value", "", ""},
  {"A140", "this value is not used", "", ""},
  {"A141", "in a screen", "phone-apps", "Phones, windows and websites do not have all the same parts and words. The help shows what works here."},
  {"A141", "windows apps", "", ""},
  {"A141", "on a phone", "", ""},
  {"A141", "phone apps", "", ""},
  {"A141", "in a window", "", ""},
  {"A142", "cannot be private", "classes", "`private` can only be used inside the same file or class. Use `export`, or a function that gives the value."},
  {"A142", "is private", "", ""},
  {"A143", ".an`", "imports", "It is about a file or an import. Paths begin at the file that you are in, and big and small letters count."},
  {"A143", "no such file", "", ""},
  {"A143", "import", "", ""},
  {"A144", "a form", "forms", "It is about a form. A form and its `server fn` need the same names: each field sends one input."},
  {"A144", "field of this form", "", ""},
  {"A144", "this form", "", ""},
  {"A145", "`ai.", "ai", "It is about the AI part of the app. Its settings stand in `ai.config` or `ai.models`, at the top of the main file."},
  {"A145", "an agent", "", ""},
  {"A146", "cannot change", "names", "This value is only for reading here. Make a new one, or change the original."},
  {"A146", "can never change", "", ""},
  {"A146", "only for reading", "", ""},
  {"A146", "cannot be set", "", ""},
  {"A146", "would do nothing", "", ""},
  {"A147", "expected ", "words", "Asaan waited for something else at this place. Look also at the end of the line before."},
  {"A148", "cannot be null", "async", "A word such as `await`, `try`, `catch` or `?` is not needed, or not possible, here."},
  {"A148", "is never null", "", ""},
  {"A148", "nothing to wait", "", ""},
  {"A148", "does not take time", "", ""},
  {"A148", "cannot fail", "", ""},
  {"A148", "cannot wait", "", ""},
  {"A149", "must take", "functions", "Something is missing in this line. The help shows the complete form."},
  {"A149", "takes ", "", ""},
  {"A149", "needs one input", "", ""},
  {"A149", "without inputs", "", ""},
  {"A149", "needs the", "", ""},
  {"A149", "needs a", "", ""},
  {"A149", "needs an", "", ""},
  {"A149", "needs `", "", ""},
  {"A149", "needs its", "", ""},
  {"A150", "must be `", "types", "The value is of another kind than this place needs. The help shows one that fits."},
  {"A150", "must be a", "", ""},
  {"A150", "must be the", "", ""},
  {"A150", "must be one", "", ""},
  {"A151", "is only for", "words", "This belongs to another part of the language. The help says what to use here."},
  {"A151", "are only for", "", ""},
  {"A151", "only for", "", ""},
  {"A152", "there is no", "names", "The name was not found. Look at the spelling, and at small and big letters. The help shows the nearest one."},
  {"A153", "cannot be", "words", "Asaan does not allow this, mostly because it would be wrong or unsafe later. The help shows another way."},
  {"A153", "cannot have", "", ""},
  {"A153", "cannot use", "", ""},
  {"A153", "cannot send", "", ""},
  {"A153", "cannot ", "", ""},
  {"A154", "write it like", "words", "The idea is right, but it is written in another way. Copy the form from the help."},
  {"A154", "write: ", "", ""},
  {"A154", "write `", "", ""},
  {"A155", "did you mean", "names", "The name has a small mistake. The message shows the right one."},
  {"A199", "", "mistakes", "This mistake is rare, so it has no page of its own. The message says what is wrong, and the help line says what to write."}, // fits everything, so it stays the last one
};

static bool has_part(const char *message, const char *part) {
  size_t n = strlen(part);
  for (; *message; message++) if (!strncasecmp(message, part, n)) return true;
  return false;
}

const Mistake *mistake_of(const char *message) {
  for (size_t i = 0; i < sizeof mistakes / sizeof *mistakes; i++) if (strstr(message, mistakes[i].part)) return &mistakes[i];
  for (size_t i = 0; i < sizeof groups / sizeof *groups; i++) if (has_part(message, groups[i].part)) return mistake_called(groups[i].code);
  return NULL;
}

const Mistake *mistake_called(const char *code) {
  for (size_t i = 0; i < sizeof mistakes / sizeof *mistakes; i++)
    if ((code[0] == 'a' || code[0] == 'A') && !strcmp(code + 1, mistakes[i].code + 1)) return &mistakes[i];
  for (size_t i = 0; i < sizeof groups / sizeof *groups; i++)
    if ((code[0] == 'a' || code[0] == 'A') && !strcmp(code + 1, groups[i].code + 1)) return &groups[i]; // the first one has the text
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
