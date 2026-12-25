// Turns source text into tokens.
#include "asaan.h"
#include <string.h>

static const char *const keywords[] = {
  "let", "var", "fn", "if", "else", "while", "for", "in", "break", "continue", "return",
  "true", "false", "null", "class", "interface", "enum", "match", "try", "catch", "fail",
  "async", "await", "import", "export", "this", "super", NULL
};

static char at(int i) { return i >= 0 && i < source.len ? source.text[i] : 0; }
static bool is_digit(char c) { return c >= '0' && c <= '9'; }
static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool is_triple(int i) { return at(i) == '"' && at(i + 1) == '"' && at(i + 2) == '"'; }

// Is the word before the quote at `i` this one? Then the text has a special meaning.
static bool has_word(int i, const char *word) {
  int len = (int)strlen(word);
  return i >= len && !strncmp(source.text + i - len, word, (size_t)len) && !is_letter(at(i - len - 1)) && !is_digit(at(i - len - 1));
}

static bool is_code(int i) { return has_word(i, "css") || has_word(i, "js"); }

static bool is_tag(int i, const char *tag) {
  for (; *tag; tag++, i++) if ((at(i) | 32) != (*tag | 32)) return false;
  return !is_letter(at(i)) && !is_digit(at(i)) && at(i) != '-';
}

typedef struct { int from, to; } Part;

// `i` is at a `<` in html"...". Finds what is between <script> and </script>, or <style> and </style>.
// It is read as it is, so that a page from somewhere else can be pasted. Both are 0 when there is none.
static Part code_part(int i, int end, bool triple) {
  bool script = is_tag(i, "<script");
  char quote = 0;
  Part none = {0, 0}, p = {0, 0};
  if (!script && !is_tag(i, "<style")) return none;
  for (; i < end; i++) {
    char c = at(i);
    if (triple ? is_triple(i) : c == '"' || c == '\n') return none;
    if (p.from ? is_tag(i, script ? "</script" : "</style") : false) return p.to = i, p;
    if (c == '\\' && !triple) c = at(++i); // \" in a short text
    if (p.from) continue;
    if (quote) quote = c == quote ? 0 : quote;
    else if (c == '"' || c == '\'') quote = c;
    else if (c == '>') p.from = i + 1;
  }
  return none;
}

// `i` is at a `<`. The place after a comment, or `i` when there is none.
static int after_comment(int i, int end) {
  if (at(i + 1) != '!' || at(i + 2) != '-' || at(i + 3) != '-') return i;
  for (int k = i + 4; k + 2 < end && !is_triple(k); k++) if (at(k) == '-' && at(k + 1) == '-' && at(k + 2) == '>') return k + 3;
  return i;
}

static int limit; // where the text that is being read ends
static int skip_string(int i, int depth);

// `i` is just after `{`. Returns the place of the matching `}`.
static int skip_braces(int i, int depth, bool many_lines) {
  int open = i - 1, level = 0;
  for (; i < limit; i++) {
    char c = source.text[i];
    if (c == '/' && at(i + 1) == '/') {
      while (i < limit && at(i) != '\n') i++;
      if (!many_lines) break;
      continue;
    }
    if (c == '/' && at(i + 1) == '*') {
      int start = i;
      for (i += 2; i + 1 < limit && !(at(i) == '*' && at(i + 1) == '/'); i++) {}
      if (i + 1 >= limit) fatal_at((Loc){start, 2}, "Add */ at the end.", "This comment never ends");
      i++;
      continue;
    }
    if (c == '"') {
      int close = i + 1;
      while (close < limit && at(close) != '"' && at(close) != '\n') close++;
      if (!many_lines && at(close) != '"') break; // this quote ends the text, so the bracket is the mistake
      i = skip_string(i, depth + 1) - 1;
    }
    else if (c == '{') level++;
    else if (c == '}' && level-- == 0) return i;
    else if (c == '\n' && !many_lines) break;
  }
  fatal_at((Loc){open, 1}, "To write a real bracket in text, use \\{. For a value on many lines, start and end the text with \"\"\"", "This `{` inside text has no matching `}` on the same line");
}

// `i` is at the first quote. Returns the place just after the last quote.
static int skip_raw(int i);
static int skip_string(int i, int depth) {
  int open = i, comment = 0;
  bool html = has_word(i, "html");
  if (is_code(i)) return skip_raw(i);
  if (depth > 20) fatal_at((Loc){i, 1}, "Put some of it in a `let` first.", "Text inside text is nested too deeply");
  bool triple = is_triple(i);
  i += triple ? 3 : 1;
  while (i < limit) {
    char c = source.text[i];
    if (triple ? is_triple(i) && i + 3 <= limit : c == '"') return i + (triple ? 3 : 1);
    if (c == '\n' && !triple) break;
    if (html && c == '<' && i >= comment) {
      Part code = code_part(i, limit, triple);
      comment = after_comment(i, limit);
      if (code.to) {
        while (i < code.from) i = at(i) == '{' ? skip_braces(i + 1, depth, triple) + 1 : i + 1;
        if (i < code.to) i = code.to;
        continue;
      }
    }
    if (c == '\\' && at(i + 1) != '\n') i += 2;
    else if (c == '{') i = skip_braces(i + 1, depth, triple) + 1;
    else i++;
  }
  fatal_at((Loc){open, triple ? 3 : 1},
           triple ? "Add \"\"\" at the end." : "Add \" at the end. For many lines of text, start and end with \"\"\"",
           "This text has no closing quote");
}

// css"..." and js"..." are read as they are, so that code can be pasted: only {{name}} is a value.
static bool is_value(int i) { return at(i) == '{' && at(i + 1) == '{'; }

// `i` is just after `{{`. Returns the place of the matching `}}`.
static int skip_value(int i, bool triple) {
  int close = skip_braces(i, 0, triple);
  if (at(close + 1) != '}') fatal_at((Loc){i - 2, 2}, "Write a value like {{color}}. For two real brackets, put a space between them: { {", "This `{{` has no matching `}}`");
  return close;
}

static int skip_raw(int i) {
  int open = i;
  bool triple = is_triple(i);
  i += triple ? 3 : 1;
  while (i < limit) {
    if (triple ? is_triple(i) && i + 3 <= limit : at(i) == '"') return i + (triple ? 3 : 1);
    if (at(i) == '\n' && !triple) break;
    if (is_value(i)) i = skip_value(i + 2, triple) + 2;
    else i += !triple && at(i) == '\\' && at(i + 1) != '\n' ? 2 : 1;
  }
  fatal_at((Loc){open, triple ? 3 : 1}, triple ? "Add \"\"\" at the end." : "Add \" at the end. For many lines, start and end with \"\"\"", "This text has no closing quote");
}

static int hex_value(char c) {
  if (is_digit(c)) return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  return -1;
}

// `i` is at the backslash. Returns the place after the special letter.
static int read_escape(int i, Buf *out) {
  char c = at(i + 1);
  switch (c) {
    case 'n': buf_add(out, "\n", 1); return i + 2;
    case 't': buf_add(out, "\t", 1); return i + 2;
    case 'r': buf_add(out, "\r", 1); return i + 2;
    case '\\': case '"': case '{': case '}': buf_add(out, &c, 1); return i + 2;
    case 'u': break;
    default:
      fatal_at((Loc){i, 2}, "Use \\n, \\t, \\r, \\\", \\\\, \\{, \\} or \\u{1F600}. For a real backslash, write \\\\",
               "Unknown special letter in text");
  }
  unsigned code = 0;
  int k = i + 3, digits = 0;
  if (at(i + 2) == '{')
    for (; digits < 7 && hex_value(at(k)) >= 0; k++, digits++) code = code * 16 + (unsigned)hex_value(at(k));
  if (at(i + 2) != '{' || at(k) != '}' || !digits || !code || code > 0x10FFFF || (code >= 0xD800 && code < 0xE000))
    fatal_at((Loc){i, 2}, "Write it like \\u{1F600}", "This is not a valid character code");
  char b[4];
  int n = 0;
  if (code < 0x80) b[n++] = (char)code;
  else if (code < 0x800) b[n++] = (char)(0xC0 | code >> 6);
  else if (code < 0x10000) b[n++] = (char)(0xE0 | code >> 12), b[n++] = (char)(0x80 | (code >> 6 & 63));
  else b[n++] = (char)(0xF0 | code >> 18), b[n++] = (char)(0x80 | (code >> 12 & 63)), b[n++] = (char)(0x80 | (code >> 6 & 63));
  if (code >= 0x80) b[n++] = (char)(0x80 | (code & 63));
  buf_add(out, b, (size_t)n);
  return k + 1;
}

static bool is_blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static void read_string(int open, int after, bool raw, Token *token) {
  bool triple = is_triple(open);
  int i = open + (triple ? 3 : 1), end = after - (triple ? 3 : 1), indent = 0;
  if (triple) {
    int k = i;
    while (k < end && is_blank(at(k))) k++;
    if (k < end && at(k) == '\n') i = k + 1;
    k = end;
    while (k > i && is_blank(at(k - 1))) k--;
    if (at(k - 1) == '\n') {
      indent = end - k;
      end = k > i ? k - 1 : i;
      if (end > i && at(end - 1) == '\r') end--;
    }
  }
  int cap = 0, comment = 0;
  Buf text = {0};
  Part code = {0, 0};
  bool line_start = triple, html = has_word(open, "html");
  while (i < end) {
    if (line_start) {
      for (int k = 0; k < indent && i < end && (at(i) == ' ' || at(i) == '\t'); k++) i++;
      line_start = false;
      continue;
    }
    char c = at(i);
    if (html && c == '<' && i >= comment && i >= code.to) code = code_part(i, end, triple), comment = after_comment(i, end);
    bool plain = i >= code.from && i < code.to; // inside <script> or <style>
    if (plain && c == '\\' ? at(i + 1) == '{' || at(i + 1) == '}' || (at(i + 1) == '"' && !triple) : raw ? !triple && c == '\\' && at(i + 1) && strchr("\"{}", at(i + 1)) : c == '\\') {
      i = read_escape(i, &text);
    } else if ((plain || (raw && !triple)) && c == '\\' && at(i + 1) != '\n' && at(i + 1) != '\r') {
      buf_add(&text, source.text + i, 2);
      i += 2;
    } else if (raw ? is_value(i) : c == '{' && !plain) {
      if (raw) i++;
      int close = raw ? skip_value(i + 1, triple) : skip_braces(i + 1, 0, triple), k = i + 1;
      while (k < close && (is_blank(at(k)) || at(k) == '\n')) k++;
      if (k == close) fatal_at((Loc){i, close - i + 1}, "Put a value inside, or write \\{ for a real bracket.", "There is nothing inside these brackets");
      if (text.len) LIST_ADD(token->parts, token->part_count, cap, ((StrPart){text.data, 0, 0}));
      text = (Buf){0};
      LIST_ADD(token->parts, token->part_count, cap, ((StrPart){NULL, i + 1, close}));
      i = close + 1 + raw;
    } else {
      if (!(c == '\r' && at(i + 1) == '\n')) buf_add(&text, &c, 1);
      line_start = triple && c == '\n';
      i++;
    }
  }
  if (text.len || !token->part_count)
    LIST_ADD(token->parts, token->part_count, cap, ((StrPart){text.len ? text.data : "", 0, 0}));
}

static const struct { const char *text; int kind; } symbols[] = {
  {"==", T_EQ}, {"!=", T_NE}, {"<=", T_LE}, {">=", T_GE}, {"&&", T_AND}, {"||", T_OR},
  {"+=", T_ADD_SET}, {"-=", T_SUB_SET}, {"*=", T_MUL_SET}, {"/=", T_DIV_SET}, {"..", T_RANGE},
  {"??", T_DEFAULT}, {"?.", T_SAFE}, {"=>", T_ARROW}, {"++", T_ADD_ONE}, {"--", T_SUB_ONE}, {"<<", T_SHL},
};

// Goes past the digits of a number, such as 1_000_000.
static int skip_digits(int k) {
  while (is_digit(at(k)) || (at(k) == '_' && !((at(k + 1) | 32) >= 'a' && (at(k + 1) | 32) <= 'z'))) {
    if (at(k) == '_' && !is_digit(at(k + 1))) fatal_at((Loc){k, 1}, "Write it like: 1_000_000", "In a number, `_` can only be between two digits");
    k++;
  }
  return k;
}

static const char *without_lines(const char *s, int len) {
  Buf b = {0};
  for (int i = 0; i < len; i++) if (s[i] != '_') buf_add(&b, s + i, 1);
  return b.data;
}

// 0xFF and 0b1010. The text of the token becomes 255 and 10, so the rest of the compiler only knows normal numbers.
static int read_bits(int i, Token *t) {
  bool hex = at(i + 1) == 'x';
  static const char *const helps[] = {"Write it like: 0b1010", "Write it like: 0xFF"};
  int k = i + 2, digits = 0;
  unsigned long long n = 0;
  if (at(i + 1) == 'X' || at(i + 1) == 'B') fatal_at((Loc){i, 2}, text_format("Write a small letter: 0%c", at(i + 1) | 32), "This number is not correct");
  if (at(i + 1) == 'o' || at(i + 1) == 'O') fatal_at((Loc){i, 2}, "Write a normal number, like 8, or one with 0x, like 0xFF, or with 0b, like 0b1010.", "Numbers with `0o` are not used here");
  for (; hex_value(at(k)) >= 0 || at(k) == '_'; k++) {
    if (at(k) == '_') {
      if (!digits || hex_value(at(k + 1)) < 0) fatal_at((Loc){k, 1}, hex ? "Write it like: 0xFF_FF" : "Write it like: 0b1010_1010", "In a number, `_` can only be between two digits");
      continue;
    }
    int digit = hex_value(at(k));
    if (!hex && digit > 1) fatal_at((Loc){k, 1}, helps[0], "After `0b`, a number has only the digits 0 and 1");
    if (n > (unsigned long long)INT64_MAX >> (hex ? 4 : 1)) fatal_at((Loc){i, k - i + 1}, hex ? "The biggest one is 0x7FFF_FFFF_FFFF_FFFF." : "The biggest one has 63 digits.", "This number is too big for `int`");
    n = n * (hex ? 16 : 2) + (unsigned)digit;
    digits++;
  }
  if (!digits) fatal_at((Loc){i, 2}, helps[hex], "There are no digits after `0%c`", at(i + 1));
  if (is_letter(at(k)) || (at(k) == '.' && is_digit(at(k + 1)))) fatal_at((Loc){i, k - i + 1}, hex ? "After `0x`, use 0 to 9 and A to F, like: 0xFF" : helps[0], "This number is not correct");
  t->text = text_format("%llu", n);
  return k;
}

static void explain_symbol(int i, bool in_brackets) {
  Loc one = {i, 1}, two = {i, 2};
  switch (at(i)) {
    case ';':
      if (in_brackets) fatal_at(one, "Use `,` between values.", "`;` cannot be used here");
      fatal_at(one, "Remove it. Each statement goes on its own line.", "Semicolons are not used in this language");
    case '\'': fatal_at(one, "Use double quotes: \"text\"", "Text uses double quotes, not single quotes");
    case '`': fatal_at(one, "Use double quotes: \"Hello {name}\"", "Text uses double quotes, not back quotes");
    case '$':
      while (one.pos && at(one.pos - 1) != '\n') one.pos--;
      while (at(one.pos) == ' ' || at(one.pos) == '\t') one.pos++;
      if (!strncmp(source.text + one.pos, "foreach", 7)) fatal_at((Loc){i, 1}, "Remove the $, like: foreach (names as name) { ... }", "Names do not start with $");
      one.pos = i;
      fatal_at(one, "Remove the $. Create a name with `let` or `var`.", "Names do not start with $");
    case '#': fatal_at(one, "Start a comment with //", "`#` does not start a comment here");
  }
  if ((at(i) == '=' && at(i + 1) == '=' && at(i + 2) == '=') || (at(i) == '!' && at(i + 1) == '=' && at(i + 2) == '='))
    fatal_at((Loc){i, 3}, "Use == or != instead. They never convert types by themselves.", "This language has no `===` or `!==`");
  if (at(i) == '<' && at(i + 1) == '?') fatal_at(two, "Remove it. Everything in the file is code.", "`<?` is not used here");
  if (at(i) == ':' && at(i + 1) == ':') fatal_at(two, "Use a dot, like: Color.red", "`::` is not used here");
  if (at(i) == '*' && at(i + 1) == '*') fatal_at(two, "Multiply the value by itself.", "This language has no `**`");
}

Token *lex(int start, int end, bool in_brackets, int *count) {
  Token *tokens = NULL;
  int n = 0, cap = 0, i = start;
  limit = end;
  // Remembers which brackets are open. Newlines only matter outside ( and [.
  char *open = NULL;
  int open_count = 0, open_cap = 0;
  LIST_ADD(open, open_count, open_cap, in_brackets ? '(' : '{');
  int count_loop = 0; // how many brackets are open inside the ( ) of: for (let i = 0; i < 3; i++)

  while (i < end) {
    char c = at(i);
    Token t = {0};
    t.loc = (Loc){i, 1};
    if (is_blank(c)) { i++; continue; }
    if (c == '/' && at(i + 1) == '/') {
      while (i < end && at(i) != '\n') i++;
      continue;
    }
    if (c == '/' && at(i + 1) == '*') {
      int k = i + 2;
      while (k + 1 < end && !(at(k) == '*' && at(k + 1) == '/')) k++;
      if (k + 1 >= end) fatal_at((Loc){i, 2}, "Add */ at the end.", "This comment never ends");
      i = k + 2;
      continue;
    }
    if (c == '\n') {
      i++;
      if (open[open_count - 1] != '{' || (n && tokens[n - 1].kind == T_NEWLINE)) continue;
      t.kind = T_NEWLINE;
    } else if (is_letter(c)) {
      int k = i;
      while (k < end && (is_letter(at(k)) || is_digit(at(k)))) k++;
      t.kind = T_NAME;
      t.text = text_copy(source.text + i, (size_t)(k - i));
      for (int w = 0; keywords[w]; w++)
        if (!strcmp(keywords[w], t.text)) t.kind = T_KEYWORD;
      t.loc.len = k - i;
      i = k;
    } else if (c == '0' && at(i + 1) && strchr("xXbBoO", at(i + 1))) {
      int k = read_bits(i, &t);
      t.kind = T_INT;
      t.loc.len = k - i;
      i = k;
    } else if (is_digit(c)) {
      int k = skip_digits(i);
      t.kind = T_INT;
      if (at(k) == '.' && at(k + 1) == '_') skip_digits(k + 1), fatal_at((Loc){k + 1, 1}, "Write it like: 0.000_001", "In a number, `_` can only be between two digits");
      if (at(k) == '.' && is_digit(at(k + 1))) {
        t.kind = T_FLOAT;
        k = skip_digits(k + 1);
      }
      if (is_letter(at(k))) fatal_at((Loc){i, k - i + 1}, "Write a number with only digits, like: 1000. A name cannot start with a digit.", "This number has letters in it");
      t.text = without_lines(source.text + i, k - i);
      t.loc.len = k - i;
      i = k;
    } else if (c == '"') {
      bool raw = is_code(i);
      int after = skip_string(i, 0);
      t.kind = T_STRING;
      read_string(i, after, raw, &t);
      t.loc.len = after - i;
      i = after;
    } else {
      if (c == ';' && count_loop && open_count == count_loop) t.kind = c;
      else explain_symbol(i, n && open[open_count - 1] == '(' && open_count > 1);
      if (c == '.' && at(i + 1) == '.' && at(i + 2) == '.') t.kind = T_SPREAD, t.loc.len = 3;
      for (size_t s = 0; !t.kind && s < sizeof symbols / sizeof *symbols; s++)
        if (c == symbols[s].text[0] && at(i + 1) == symbols[s].text[1]) t.kind = symbols[s].kind, t.loc.len = 2;
      if (!t.kind) {
        if (!strchr("(){}[]+-*/%<>=!,:.?|&^~", c)) {
          if ((unsigned char)c >= 0x80) fatal_at(t.loc, "Names use English letters, digits and _. Other letters are fine inside text.", "This character cannot be used here");
          fatal_at(t.loc, NULL, "`%c` cannot be used here", c);
        }
        t.kind = c;
      }
      if (c == '(' || c == '[' || c == '{') LIST_ADD(open, open_count, open_cap, c);
      if (c == '(' && n && tokens[n - 1].text && !strcmp(tokens[n - 1].text, "for")) count_loop = open_count;
      if ((c == ')' || c == ']' || c == '}') && open_count > 1) open_count--;
      if (open_count < count_loop) count_loop = 0;
      i += t.loc.len;
    }
    LIST_ADD(tokens, n, cap, t);
  }
  Token last = {.kind = T_EOF, .loc = {end, 1}};
  LIST_ADD(tokens, n, cap, last);
  *count = n;
  return tokens;
}
