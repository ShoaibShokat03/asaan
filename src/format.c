// `asaan format`: one style for all code. It only changes the spaces and lines between the parts
// of a program, and then checks that the parts are still the same.
#include "asaan.h"
#include <string.h>

typedef enum { PLAIN, BEFORE_VALUE, TYPE_OPEN, TYPE_CLOSE, CHOICE } Role; // BEFORE_VALUE: the - of -5. CHOICE: the ? and : of  a ? b : c

static Token *tokens;
static Role *roles;
static bool *empty_map; // is this { } a value?
static int count;
static bool move_text; // may text with many lines move with the code around it?

static bool is_word(int i, const char *word) {
  return i >= 0 && i < count && (tokens[i].kind == T_NAME || tokens[i].kind == T_KEYWORD) && !strcmp(tokens[i].text, word);
}

static int kind_at(int i) { return i >= 0 && i < count ? tokens[i].kind : T_EOF; }
static int end_of(int i) { return tokens[i].loc.pos + tokens[i].loc.len; }
static bool is_open(int kind) { return kind == '(' || kind == '[' || kind == '{'; }
static bool is_close(int kind) { return kind == ')' || kind == ']' || kind == '}'; }
static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; }

// The `...` of [...first, ...second]. It is compared by its text.
static bool is_spread(int i) { return i >= 0 && i < count && tokens[i].loc.len == 3 && !strncmp(source.text + tokens[i].loc.pos, "...", 3); }

static bool ends_value(int i) {
  switch (kind_at(i)) {
    case T_NAME: case T_INT: case T_FLOAT: case T_STRING: case ')': case ']': case '}': case '?': return true;
    case T_KEYWORD: return is_word(i, "true") || is_word(i, "false") || is_word(i, "null") || is_word(i, "this");
    default: return false;
  }
}

// Does the code go on after this, on the next line?
static bool goes_on(int i) {
  switch (kind_at(i)) {
    case T_EQ: case T_NE: case T_LE: case T_GE: case T_AND: case T_OR: case T_ADD_SET: case T_SUB_SET: case T_MUL_SET:
    case T_DIV_SET: case T_RANGE: case T_DEFAULT: case T_SAFE: case T_ARROW:
    case '+': case '-': case '*': case '/': case '<': case '>': case '=': case '.': case ':': case '|': case '&': case '^': case T_SHL: return true;
    case '?': return roles[i] == CHOICE;
    default: return false;
  }
}

// yield [1, 2]
static bool is_yield(int i) {
  int before = kind_at(i - 1), after = kind_at(i + 1);
  return is_word(i, "yield") && (before == T_NEWLINE || before == T_EOF || before == '{' || before == '}') &&
         (after == T_NAME || after == T_KEYWORD || after == T_INT || after == T_FLOAT || after == T_STRING || after == '-' || after == '!' || after == '~' || is_open(after));
}

// The `step` of: for i in 0..100 step 5. Other words with a value or a type after them: `x is [int]`, `: each [int]`, `yield [1]`
static bool is_step(int i) {
  return (is_word(i, "step") && ends_value(i - 1)) || (is_word(i, "is") && ends_value(i - 1) && kind_at(i + 1) == '[') ||
         (is_word(i, "each") && kind_at(i - 1) == ':' && kind_at(i - 2) == ')' && is_open(kind_at(i + 1))) || is_yield(i);
}

static bool is_capital(int i) { return tokens[i].text[0] >= 'A' && tokens[i].text[0] <= 'Z'; }

static bool is_basic_type(int i) {
  static const char *const names[] = {"int", "float", "decimal", "bool", "string", "time", "html", "bytes"};
  for (size_t k = 0; k < sizeof names / sizeof *names; k++) if (is_word(i, names[k])) return true;
  return false;
}

// `i` is at the `<` of db.all<Note>(...), fn first<T>(...), class Page<T> or Page<string>. Returns the place of its
// `>`, or 0 when it compares numbers.
static int type_end(int i) {
  if (kind_at(i - 1) != T_NAME) return 0;
  bool after_dot = kind_at(i - 2) == '.', is_made = is_word(i - 2, "fn") || is_word(i - 2, "class");
  int level = 0;
  for (int k = i; k < count; k++) {
    int kind = tokens[k].kind;
    if (kind == '<') {
      if (k > i && (kind_at(k - 1) != T_NAME || !is_capital(k - 1))) return 0;
      level++;
    } else if (kind == '>') {
      if (k == i + 1) return 0;
      if (--level) continue;
      return kind_at(k + 1) == '(' || is_made || (!after_dot && is_capital(i - 1)) ? k : 0;
    } else if (kind == T_NAME) {
      if (!after_dot && !is_capital(k) && !is_basic_type(k)) return 0;
    } else if (kind != '[' && kind != ']' && kind != '{' && kind != '}' && kind != ':' && kind != '?' && kind != ',' && kind != '|' && !is_word(k, "null")) return 0;
  }
  return 0;
}

// `i` is at a `?`. Gives the place of its `:` in  a ? b : c, or 0 for a type such as int?
static int other_choice(int i) {
  int after = kind_at(i + 1), level = 0, inner = 0;
  if (after == ')' || after == ',' || after == '=' || after == ']' || after == '}' || after == '|' || after == '>' || after == ':' || after == '?') return 0;
  for (int k = i + 1; k < count; k++) {
    int kind = tokens[k].kind;
    if (is_open(kind)) level++;
    else if (is_close(kind)) {
      if (!level--) return 0;
    } else if (level) continue;
    else if (kind == ',' || kind == ';' || (kind == T_NEWLINE && kind_at(k + 1) != ':' && kind_at(k + 1) != '?')) return 0;
    else if (kind == '?') inner++;
    else if (kind == ':' && !inner--) return k;
  }
  return 0;
}

// The `else` of an `if`, and not the last line of a `match`.
static bool is_else_of_if(const Token *t) { return t->kind == T_KEYWORD && !strcmp(t->text, "else") && t[1].kind != T_ARROW; }

static void find_roles(void) {
  int *open = mem(sizeof *open * (size_t)(count + 1)), level = 0;
  roles = mem(sizeof *roles * (size_t)(count + 1));
  empty_map = mem((size_t)count + 1);
  for (int i = 0; i < count; i++) {
    int kind = tokens[i].kind, before = kind_at(i - 1);
    if (kind == '?' && !roles[i]) {
      int other = other_choice(i);
      if (other) roles[i] = roles[other] = CHOICE;
    }
    if (kind == '~') roles[i] = BEFORE_VALUE;
    if ((kind == '-' || kind == '!') && (!ends_value(i - 1) || is_step(i - 1) || roles[i - 1] == CHOICE)) roles[i] = BEFORE_VALUE;
    if (kind == '<' && !roles[i]) {
      int end = type_end(i);
      if (end) roles[i] = TYPE_OPEN, roles[end] = TYPE_CLOSE;
    }
    if (is_open(kind)) {
      if (level == 200) fatal_at(tokens[i].loc, "Split it into smaller functions.", "This code is nested too deeply");
      open[level++] = i;
    }
    if (kind == '{') {
      // {string: int} is a type, and { name: 5 } is a value.
      bool type = kind_at(i + 1) == T_NAME && kind_at(i + 2) == ':' && kind_at(i + 3) != T_NEWLINE &&
                  (is_word(i + 1, "string") || is_word(i + 1, "int") || is_word(i + 1, "bool") || (tokens[i + 1].text[0] >= 'A' && tokens[i + 1].text[0] <= 'Z'));
      if (type) roles[i] = TYPE_OPEN;
      empty_map[i] = kind_at(i + 1) == '}' && (is_open(before) || before == '=' || before == ',' || before == ':' || before == T_DEFAULT || is_word(i - 1, "return") || (i && roles[i - 1] == CHOICE));
    }
    if (is_close(kind)) {
      int start = level ? open[--level] : -1, wanted = kind == ')' ? '(' : kind == ']' ? '[' : '{';
      if (start < 0 || tokens[start].kind != wanted) fatal_at(tokens[i].loc, NULL, "This `%c` does not match an open bracket", kind);
      if (kind == '}' && roles[start] == TYPE_OPEN) roles[i] = TYPE_CLOSE;
    }
  }
  if (level) fatal_at(tokens[open[level - 1]].loc, "Close it first.", "This `%c` is never closed", tokens[open[level - 1]].kind);
}

// Is there a space between these two parts of a line?
static bool has_space(int a, int b) {
  int p = tokens[a].kind, c = tokens[b].kind;
  bool apart = end_of(a) < tokens[b].loc.pos;
  char last = source.text[end_of(a) - 1], next = source.text[tokens[b].loc.pos];
  if (apart && ((last == '?' && (next == '?' || next == '.')) || (last == '.' && next == '.') || ((last == '!' || last == '-') && next == '=') || (last == '-' && next == '-'))) return true; // together they mean something else
  if (apart && p != T_RANGE && c != T_RANGE && ((last == '.' && next >= '0' && next <= '9') || (p == T_INT && next == '.'))) return true; // 2. 5 is not 2.5
  if (c == T_STRING && p == T_NAME && !apart) return false; // sql"..." stays together, and so does yield"a"
  if (roles[a] == CHOICE || roles[b] == CHOICE) return true;
  if (p == T_ADD_ONE || p == T_SUB_ONE) return c == '{' || (ends_value(a - 1) && c != ')' && c != ',' && c != ';');
  if (c == T_ADD_ONE || c == T_SUB_ONE) return !ends_value(a) && p != '(' && p != '[';
  if (c == ';') return false;
  if (p == ';') return c != ')';
  if (c == '(' && is_word(a, "foreach")) return true;
  if (c == '(' && (is_word(a, "before") || is_word(a, "after")) && is_word(b + 1, "request") && kind_at(b + 2) == ')' && kind_at(b + 3) == '{') return true;
  if (roles[a] == BEFORE_VALUE || roles[a] == TYPE_OPEN || roles[b] == TYPE_CLOSE) return false;
  if (p == '>' && c == '>' && roles[a] != TYPE_CLOSE) return apart; // flags >> 2
  if (p == '{' && c == '}') return !empty_map[a];
  if (is_spread(a)) return false;
  if (is_step(a)) return true;
  if (p == '(' || p == '[' || c == ')' || c == ']' || c == ',' || c == ':' || c == '?') return false;
  if (p == '.' || c == '.' || p == T_SAFE || c == T_SAFE || p == T_RANGE || c == T_RANGE) return false;
  if (roles[b] == TYPE_OPEN && c == '<') return false;
  if (c == '%' && (kind_at(b + 1) == T_NEWLINE || kind_at(b + 1) == T_EOF || kind_at(b + 1) == ',' || kind_at(b + 1) == ')' || kind_at(b + 1) == '}')) return apart; // 50%
  if (c == '(' && is_word(a - 1, "fn")) return false; // fn +(other: Money)
  if (c == '(') return p != T_NAME && p != ')' && p != ']' && roles[a] != TYPE_CLOSE && !is_word(a, "fn");
  if (c == '[') return p != T_NAME && p != ')' && p != ']' && p != T_STRING && !is_word(a, "this");
  if (c == T_STRING && p == T_NAME) return apart; // sql"..."
  if (p < T_EOF && !strchr("(){}[]+-*/%<>=!,:.?|&^~", p)) return apart;
  return true;
}

// ---------- Writing ----------

static Buf out;
static int line_level; // how far the line that is being written is moved in

static void put_line(int level) {
  buf_text(&out, "\n");
  line_level = level;
  for (int i = 0; i < level; i++) buf_text(&out, "  ");
}

// Moves the lines after the first one, when all of them start with `old` spaces.
static bool put_moved(int from, int to, int old, int level) {
  const char *s = source.text;
  for (int i = from; i < to; i++) {
    if (s[i] != '\n') continue;
    int k = i + 1;
    while (k < to && k < i + 1 + old && (s[k] == ' ' || s[k] == '\t')) k++;
    if (k < i + 1 + old && (k == to || (s[k] != '\n' && s[k] != '\r'))) return false;
  }
  for (int i = from; i < to; i++) {
    buf_add(&out, s + i, 1);
    if (s[i] != '\n') continue;
    int k = i + 1;
    while (k < to && k < i + 1 + old && (s[k] == ' ' || s[k] == '\t')) k++;
    if (k < to && s[k] != '\n' && s[k] != '\r')
      for (int n = 0; n < level; n++) buf_text(&out, "  ");
    i = k - 1;
  }
  return true;
}

static void put_token(int i) {
  int from = tokens[i].loc.pos, to = end_of(i);
  if (tokens[i].kind == T_STRING && move_text && to - from >= 6 && source.text[from + 1] == '"' && source.text[from + 2] == '"') {
    int k = to - 3;
    while (k > from && (source.text[k - 1] == ' ' || source.text[k - 1] == '\t')) k--;
    if (source.text[k - 1] == '\n' && put_moved(from, to, to - 3 - k, line_level + 1)) return;
  }
  buf_add(&out, source.text + from, (size_t)(to - from));
}

// Writes the comments between two parts, and the space or new lines before the second one.
// `closing` is the level of the second part when it is a bracket that closes.
static void put_gap(int from, int to, int a, int b, int inside, int closing) {
  const char *s = source.text;
  int lines = 0, i = from;
  bool after_comment = false, first = a < 0, line_comment = false;
  int more = (a >= 0 && goes_on(a) && roles[a] != TYPE_CLOSE) || (b < count && roles[b] == CHOICE) ? 1 : 0;
  int level = inside + more;
  for (;;) {
    int spaces = 0;
    for (; i < to && is_space(s[i]); i++) spaces++, lines += s[i] == '\n';
    bool is_comment = i < to;
    if (!is_comment && b >= count) return;
    if (!is_comment && is_else_of_if(&tokens[b]) && kind_at(a) == '}' && !after_comment) lines = 0;
    if (line_comment && !lines) lines = 1;
    if (lines) {
      bool opens = a >= 0 && !after_comment && is_open(tokens[a].kind);
      if (!first) {
        if (lines > 1 && !opens && (is_comment || !is_close(tokens[b].kind))) buf_text(&out, "\n");
        put_line(is_comment || !is_close(tokens[b].kind) ? level : closing);
      }
    } else if (!first) {
      if (is_comment) for (int n = 0; n < (s[i + 1] == '/' && spaces ? spaces : a >= 0 && !after_comment && (tokens[a].kind == '(' || tokens[a].kind == '[') ? 0 : 1); n++) buf_text(&out, " ");
      else if (after_comment ? tokens[b].kind != ')' && tokens[b].kind != ']' && tokens[b].kind != ',' : has_space(a, b)) buf_text(&out, " ");
    }
    if (!is_comment) return;
    int end = i + 2, start = i;
    line_comment = s[i + 1] == '/';
    if (line_comment) {
      while (end < to && s[end] != '\n') end++;
      i = end;
      while (is_space(s[end - 1])) end--;
      buf_add(&out, s + start, (size_t)(end - start));
    } else {
      while (!(s[end] == '*' && s[end + 1] == '/')) end++;
      i = end += 2;
      int old = start;
      while (old > 0 && (s[old - 1] == ' ' || s[old - 1] == '\t')) old--;
      if ((old && s[old - 1] != '\n') || !put_moved(start, end, start - old, line_level)) buf_add(&out, s + start, (size_t)(end - start));
    }
    after_comment = true;
    first = false;
    lines = 0;
  }
}

static void write_all(const SourceFile *f) {
  int *levels = mem(sizeof *levels * (size_t)(count + 1)), *kinds = mem(sizeof *kinds * (size_t)(count + 1)), open = 0, last = -1, end = f->start;
  out = (Buf){0};
  line_level = 0;
  for (int i = 0; i <= count; i++) {
    if (i < count && tokens[i].kind == T_NEWLINE) continue;
    int kind = i < count ? tokens[i].kind : T_EOF;
    int inside = open ? levels[open - 1] + 1 : 0;
    // Inside ( ) and [ ], the lines are already moved in.
    bool plain = !open || kinds[open - 1] == '{';
    if (is_close(kind)) open--;
    put_gap(end, i < count ? tokens[i].loc.pos : f->end, last, i, plain || last < 0 || !(goes_on(last) || (i < count && roles[i] == CHOICE)) ? inside : inside - 1, levels[open]);
    if (i == count) break;
    if (is_open(kind)) levels[open] = line_level, kinds[open++] = kind;
    put_token(i);
    last = i;
    end = end_of(i);
  }
  while (out.len && is_space(out.data[out.len - 1])) out.len--;
  if (out.len) buf_text(&out, "\n");
  size_t n = 0;
  for (size_t i = 0; i < out.len; i++)
    if (out.data[i] != '\r' || i + 1 == out.len || out.data[i + 1] != '\n' || (n && out.data[n - 1] == '\r')) out.data[n++] = out.data[i];
  if (out.data) out.data[out.len = n] = 0;
}

// ---------- Checking ----------

// A new line at the end, or between `}` and `else`, means nothing.
static bool is_empty_line(const Token *t, int i) {
  return t[i].kind == T_NEWLINE && (t[i + 1].kind == T_EOF || (i && t[i - 1].kind == '}' && is_else_of_if(&t[i + 1])));
}

static bool same_code(Token *a, int a_count, Token *b, int b_count) {
  int i = 0, k = 0;
  while (i < a_count && a[i].kind == T_NEWLINE) i++;
  while (k < b_count && b[k].kind == T_NEWLINE) k++;
  for (;; i++, k++) {
    i += is_empty_line(a, i);
    k += is_empty_line(b, k);
    if (a[i].kind != b[k].kind || a[i].part_count != b[k].part_count) return false;
    if (a[i].kind == T_EOF) return true;
    if (a[i].text && strcmp(a[i].text, b[k].text)) return false;
    if (a[i].kind == T_STRING && i && k && (a[i - 1].loc.pos + a[i - 1].loc.len == a[i].loc.pos) != (b[k - 1].loc.pos + b[k - 1].loc.len == b[k].loc.pos)) {
      if (a[i - 1].kind == T_NAME) return false;
    }
    for (int p = 0; p < a[i].part_count; p++) {
      StrPart *x = &a[i].parts[p], *y = &b[k].parts[p];
      if (!x->text != !y->text || (x->text && strcmp(x->text, y->text))) return false;
      if (x->text) continue;
      int xn, yn;
      Token *xt = lex(x->start, x->end, true, &xn), *yt = lex(y->start, y->end, true, &yn);
      if (!same_code(xt, xn, yt, yn)) return false;
    }
  }
}

static bool same_letters(const SourceFile *f, const Buf *b) {
  size_t k = 0;
  for (int i = f->start; i < f->end; i++) {
    if (is_space(source.text[i])) continue;
    while (k < b->len && is_space(b->data[k])) k++;
    if (k == b->len || b->data[k++] != source.text[i]) return false;
  }
  while (k < b->len && is_space(b->data[k])) k++;
  return k == b->len;
}

// Writes the first file in one style.
void format(Buf *result) {
  int all, next_count;
  Token *first = lex(files[0].start, files[0].end, false, &all);
  bool windows_lines = false;
  for (int i = files[0].start; i < files[0].end && !windows_lines && source.text[i] != '\n'; i++) windows_lines = source.text[i] == '\r';
  for (int turn = 0; turn < 2; turn++) {
    move_text = !turn;
    tokens = first;
    count = all - 1; // without the end
    find_roles();
    write_all(&files[0]);
    int next = add_file(files[0].path, "", out.data ? out.data : "", (int)out.len);
    Token *again = lex(files[next].start, files[next].end, false, &next_count);
    if (!same_letters(&files[0], &out) || !same_code(first, all, again, next_count)) continue;
    for (size_t i = 0; i < out.len; i++) {
      if (windows_lines && out.data[i] == '\n' && !(i && out.data[i - 1] == '\r')) buf_text(result, "\r");
      buf_add(result, out.data + i, 1);
    }
    if (!result->data) buf_text(result, "");
    return;
  }
  fatal_at((Loc){0, 1}, "This is a mistake in the " LANG " compiler. Your file was not changed.", "This file could not be formatted");
}
