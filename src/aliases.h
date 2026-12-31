// type UserId = int: another name for a type. Part of parser.c.
// A type can be used above the line that makes its name, and in a file that is read earlier. So the first use of a name
// looks through the tokens of its file for the line, and reads the type there.

typedef struct { const char *name; Loc loc; int file, at; bool is_busy; Type *type; } OtherName;
static OtherName *other_names;
static int other_count, other_cap;
typedef struct { Token *tokens; int count; bool is_scanned; } Scan;
static Scan *scans; // for each file
static int scan_count;

static void forget_aliases(void) {
  other_names = NULL;
  scans = NULL;
  other_count = other_cap = scan_count = 0;
}

static Scan *scan(int number) {
  if (number >= scan_count) {
    Scan *more = mem(sizeof *more * (size_t)(file_count + 8));
    if (scan_count) memcpy(more, scans, sizeof *more * (size_t)scan_count);
    scans = more;
    scan_count = file_count + 8;
  }
  Scan *s = &scans[number];
  if (s->is_scanned) return s;
  s->is_scanned = true;
  s->tokens = lex(files[number].start, files[number].end, false, &s->count);
  int level = 0;
  for (int i = 0; i + 2 < s->count; i++) {
    const Token *t = &s->tokens[i];
    if (t->kind == '{' || t->kind == '(' || t->kind == '[') level++;
    if (t->kind == '}' || t->kind == ')' || t->kind == ']') level--;
    if (level || !is_word(t, "type") || t[1].kind != T_NAME || t[2].kind != '=' || (i && t[-1].kind != T_NEWLINE && !is_word(&t[-1], "export"))) continue;
    LIST_ADD(other_names, other_count, other_cap, ((OtherName){.name = t[1].text, .loc = t[1].loc, .file = number, .at = i + 3}));
  }
  return s;
}

// Does this file make its own type with this name, such as `Json`?
static bool makes_type(const Token *t, int count, const char *name) {
  for (int i = 1; i < count; i++)
    if (is_word(&t[i], name) && (is_word(&t[i - 1], "class") || is_word(&t[i - 1], "enum") || is_word(&t[i - 1], "interface") || is_word(&t[i - 1], "error") || is_word(&t[i - 1], "type"))) return true;
  return false;
}

// export { Star } from "./parts/star.an": the file that really has the name. `own` becomes the name that it has there.
static int follow_export(int from, const char **own) {
  for (int tries = 0; tries < 50; tries++) {
    const Scan s = *scan(from);
    int next_file = -1;
    for (int i = 0; next_file < 0 && i + 1 < s.count; i++) {
      if (!is_word(&s.tokens[i], "export") || s.tokens[i + 1].kind != '{' || (i && s.tokens[i - 1].kind != T_NEWLINE)) continue;
      const char *found = NULL;
      for (i += 2; i < s.count && s.tokens[i].kind != T_STRING && s.tokens[i].kind != '}'; i++) {
        const Token *t = &s.tokens[i];
        if (t->kind != T_NAME) continue;
        if (i + 2 < s.count && is_word(&t[1], "as")) i += 2;
        if (is_word(&s.tokens[i], *own)) found = t->text;
      }
      if (!found || i + 2 >= s.count || s.tokens[i + 2].kind != T_STRING) continue;
      int outer = file;
      file = from;
      next_file = find_file(import_name(&s.tokens[i + 2]), s.tokens[i + 2].loc);
      file = outer;
      *own = found;
    }
    if (next_file < 0) break;
    from = next_file;
  }
  return from;
}

// The file that a name in `file` comes from, when its imports are not read yet. `name` becomes the name that it has there.
static int scanned_file(const char **own) {
  const char *name = *own;
  Scan s = *scan(file);
  for (int i = 0; i < s.count; i++) {
    bool passes = is_word(&s.tokens[i], "export") && i + 1 < s.count && s.tokens[i + 1].kind == '{';
    if ((!passes && !is_word(&s.tokens[i], "import")) || (i && s.tokens[i - 1].kind != T_NEWLINE)) continue;
    const char *found = NULL;
    for (i++; i < s.count && s.tokens[i].kind != T_STRING && s.tokens[i].kind != '}'; i++) {
      const Token *t = &s.tokens[i];
      if (t->kind != T_NAME) continue;
      if (i + 2 < s.count && is_word(&t[1], "as")) i += 2; // total as shopTotal
      if (is_word(&s.tokens[i], name)) found = t->text;
    }
    if (found) *own = found;
    if (found && i + 2 < s.count && s.tokens[i + 2].kind == T_STRING) return follow_export(find_file(import_name(&s.tokens[i + 2]), s.tokens[i + 2].loc), own);
  }
  if ((!strcmp(name, "Json") || !strcmp(name, "Pdf") || !strcmp(name, "ProgramResult") || !strcmp(name, "Database") || !strcmp(name, "DatabaseStatus") || !strcmp(name, "Shared") || !strcmp(name, "Background")) && !makes_type(s.tokens, s.count, name)) return JSON_FILE;
  if (!strcmp(name, "Picture") && !makes_type(s.tokens, s.count, "Picture")) return PICTURE_FILE;
  return !strcmp(name, "Error") || !strcmp(name, "HttpReply") || !strcmp(name, "Upload") ? 0 : file;
}

static Rules *parse_rules(void);
static int text_rule(const Token *t);
static bool starts_rules(void) { return is_word(peek(), "min") || is_word(peek(), "max") || is_word(peek(), "email") || is_word(peek(), "only") || is_word(peek(), "length") || is_word(peek(), "step") || is_word(peek(), "same") || is_word(peek(), "check") || text_rule(peek()); }

static Type *alias_called(const char *name, Loc loc) {
  int from = file_with(&name), i = 0;
  if (from < 0) return NULL; // `Json`
  scan(from);
  while (i < other_count && (other_names[i].file != from || strcmp(other_names[i].name, name))) i++;
  if (i == other_count) return NULL;
  if (other_names[i].type) return other_names[i].type;
  if (other_names[i].is_busy) fatal_at(loc, NULL, "The type `%s` needs itself, so it can never be worked out", name);
  other_names[i].is_busy = true;
  Token *outer_tokens = tokens;
  int outer_count = token_count, outer_now = now, outer_file = file, outer_params = param_count;
  const char *outer_from = imported_from;
  tokens = scan(from)->tokens;
  token_count = scan(from)->count;
  now = other_names[i].at;
  file = from;
  param_count = 0;
  imported_from = name;
  Type *type = parse_type();
  if (starts_rules()) { // type Percent = int min 0 max 100
    static const char *const help = "Write it like: type Percent = int min 0 max 100, or: type Name = string min 1 max 50";
    Token *first = peek();
    const Rules *rules = parse_rules();
    if (type->kind != TY_INT && type->kind != TY_FLOAT && type->kind != TY_DECIMAL && type->kind != TY_STRING) fatal_at(first->loc, help, "Rules are for `int`, `float`, `decimal` and `string`, but this is `%s`", type->name);
    if (type->rules) fatal_at(first->loc, text_format("Start from `%s`, and write all rules here.", type->bare->name), "`%s` already has rules", type->name);
    if (rules->only || rules->max_bytes) fatal_at(first->loc, help, "%s is only for an `Upload`", rules->only ? "`only`" : "A size in mb or kb");
    if (rules->same || rules->check) fatal_at(first->loc, rules->same ? "Write it at the input: again: string same as password" : "Write it at the input: plate: string check goodPlate", "`%s` is only for an input", rules->same ? "same as" : "check");
    type = ruled_type(other_names[i].name, type, rules);
  }
  imported_from = outer_from;
  tokens = outer_tokens;
  token_count = outer_count;
  now = outer_now;
  file = outer_file;
  param_count = outer_params;
  return other_names[i].type = type;
}

static Alias *parse_alias(void) {
  next();
  Token *name = next();
  Alias *alias = mem(sizeof *alias);
  *alias = (Alias){.name = name->text, .loc = name->loc};
  next(); // =
  if (!alias_called(name->text, name->loc)) fatal_at(name->loc, "Choose another name.", "`%s` cannot be the name of a type", name->text);
  alias->type = alias_called(name->text, name->loc);
  parse_type(); // the same type again, to go on after it
  if (starts_rules()) parse_rules();
  return alias;
}
