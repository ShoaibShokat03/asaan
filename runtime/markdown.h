// Markdown to HTML, for runtime/markdown.an. All text of the writer goes through an_web_escape, and all addresses through
// an_web_put_link. So tags and scripts in the text are only shown as text: it can come from a visitor.
#ifndef AN_MARKDOWN_H
#define AN_MARKDOWN_H
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_MARK_DEEP 12 // lists in lists, and bold in links in lists

static void an_mark_blocks(an_buf *b, const an_view *lines, int count, int depth, bool tight);
static void an_mark_line(an_buf *b, an_view s, int depth, bool in_link);

static bool an_mark_letter(char c) { return (c & 0x80) || (c >= '0' && c <= '9') || (an_lower(c) >= 'a' && an_lower(c) <= 'z'); }
static bool an_mark_sign(char c) { return c > ' ' && c < 0x7F && !an_mark_letter(c); }
static an_view an_mark_cut(an_view s, int64_t from, int64_t to) { return (an_view){s.data + from, to - from}; }
static bool an_mark_starts(an_view s, const char *with) { int64_t n = (int64_t)strlen(with); return s.len >= n && !memcmp(s.data, with, (size_t)n); }
static an_view an_mark_trim(an_view s) {
  while (s.len && (*s.data == ' ' || *s.data == '\t')) s.data++, s.len--;
  while (s.len && (s.data[s.len - 1] == ' ' || s.data[s.len - 1] == '\t')) s.len--;
  return s;
}

// ---------- Inside a line ----------

// A heading has the id h-its-text, and [text](#its-text) goes there. So no text can take an id of the page itself.
static void an_mark_id(an_buf *b, an_view s) {
  an_put_c(b, "h-");
  bool gap = false;
  int64_t start = b->len;
  for (int64_t i = 0; i < s.len; i++) {
    char c = an_lower(s.data[i]);
    if (!an_mark_letter(c)) { gap = c == ' ' || c == '-' || gap; continue; }
    if (gap && b->len > start) an_put(b, "-", 1);
    gap = false;
    an_put(b, &c, 1);
  }
}

static void an_mark_address(an_buf *b, an_view address) {
  if (address.len > 1 && *address.data == '#') return an_put_c(b, "#"), an_mark_id(b, an_mark_cut(address, 1, address.len));
  an_str *s = an_new_text(address.len);
  memcpy(s->data, address.data, (size_t)address.len);
  an_web_put_link(b, s);
  an_release(s);
}

static void an_mark_link(an_buf *b, an_view address, an_view text) {
  an_put_c(b, "<a href=\"");
  an_mark_address(b, address);
  an_put_c(b, "\">");
  an_web_escape(b, text.data, text.len);
  an_put_c(b, "</a>");
}

// [text](address "title") or ![text](address). `at` is at the `[`. Gives the place after it, or 0.
static int64_t an_mark_bracket(an_buf *b, an_view s, int64_t at, bool picture, int depth) {
  int64_t end = at + 1, most = at + 600 < s.len ? at + 600 : s.len;
  int open = 1;
  for (; end < most; end++) {
    if (s.data[end] == '\\') { end++; continue; }
    if (s.data[end] == '[' && ++open > 5) return 0;
    if (s.data[end] == ']' && !--open) break;
  }
  if (end + 1 >= most || s.data[end + 1] != '(') return 0;
  int64_t from = end + 2, stop = from;
  most = from + 2000 < s.len ? from + 2000 : s.len;
  for (open = 1; stop < most && s.data[stop] != '\n'; stop++) {
    if (s.data[stop] == '(') open++;
    if (s.data[stop] == ')' && !--open) break;
  }
  if (stop >= most || s.data[stop] != ')') return 0;
  an_view text = an_mark_cut(s, at + 1, end), address = an_mark_trim(an_mark_cut(s, from, stop)), title = {0};
  for (int64_t i = 0; i < address.len; i++) {
    if (address.data[i] != ' ') continue;
    title = an_mark_trim(an_mark_cut(address, i, address.len));
    if (title.len < 2 || (*title.data != '"' && *title.data != '\'') || title.data[title.len - 1] != *title.data) return 0;
    title = an_mark_cut(title, 1, title.len - 1);
    address.len = i;
  }
  if (address.len > 1 && *address.data == '<' && address.data[address.len - 1] == '>') address = an_mark_cut(address, 1, address.len - 1);
  an_put_c(b, picture ? "<img loading=\"lazy\" src=\"" : "<a href=\"");
  an_mark_address(b, address);
  if (picture) an_put_c(b, "\" alt=\""), an_web_escape(b, text.data, text.len);
  if (title.len) an_put_c(b, "\" title=\""), an_web_escape(b, title.data, title.len);
  an_put_c(b, "\">");
  if (!picture) an_mark_line(b, text, depth + 1, true), an_put_c(b, "</a>");
  return stop + 1;
}

// The end of `code`, *text*, **text** or ~~text~~: the place of the same signs again, or 0.
static int64_t an_mark_end(an_view s, int64_t from, char sign, int many) {
  for (int64_t i = from; i < s.len; i++) {
    if (s.data[i] == '\\' && sign != '`') { i++; continue; }
    if (s.data[i] != sign) continue;
    int64_t to = i;
    while (to < s.len && s.data[to] == sign) to++;
    bool fits = sign == '`' ? to - i == many : to - i >= many && (many > 1 || to - i != 2) && i > from && s.data[i - 1] != ' ' && s.data[i - 1] != '\n' && (sign != '_' || to == s.len || !an_mark_letter(s.data[to]));
    if (fits) return sign == '`' ? i : to - many; // ***both***: the last ones are of the outer part
    i = to - 1;
  }
  return 0;
}

static void an_mark_line(an_buf *b, an_view s, int depth, bool in_link) {
  if (depth > AN_MARK_DEEP) return an_web_escape(b, s.data, s.len);
  int64_t plain = 0, i = 0;
  bool none[128][3] = {{0}}; // there is no end for these signs, so do not look again
  while (i < s.len) {
    char c = s.data[i], next = i + 1 < s.len ? s.data[i + 1] : 0;
    int64_t start = i, after = 0;
    #define AN_MARK_PLAIN() an_web_escape(b, s.data + plain, start - plain)
    if (c == '\\' && an_mark_sign(next)) {
      AN_MARK_PLAIN();
      plain = i + 1, i += 2;
      continue;
    }
    if (c == '\n') {
      int64_t end = i;
      while (end > plain && s.data[end - 1] == ' ') end--;
      bool cut = end > plain && s.data[end - 1] == '\\';
      an_web_escape(b, s.data + plain, end - cut - plain);
      an_put_c(b, cut || i - end >= 2 ? "<br>\n" : "\n");
      after = i + 1;
    } else if (c == '`') {
      int many = 1;
      while (i + many < s.len && s.data[i + many] == '`') many++;
      int64_t end = many < 3 && !none['`'][many] ? an_mark_end(s, i + many, '`', many) : 0;
      if (end) {
        an_view code = an_mark_cut(s, i + many, end);
        AN_MARK_PLAIN();
        an_put_c(b, "<code>");
        if (code.len > 2 && *code.data == ' ' && code.data[code.len - 1] == ' ') code = an_mark_cut(code, 1, code.len - 1);
        an_web_escape(b, code.data, code.len);
        an_put_c(b, "</code>");
        after = end + many;
      } else {
        if (many < 3) none['`'][many] = true;
        i += many;
        continue;
      }
    } else if ((c == '*' || c == '_' || (c == '~' && next == '~')) && next && next != ' ' && next != '\n' && (c != '_' || !i || !an_mark_letter(s.data[i - 1]))) {
      int many = next == c ? 2 : 1;
      int64_t end = none[(int)c][many] ? 0 : an_mark_end(s, i + many, c, many);
      if (end) {
        const char *name = c == '~' ? "del" : many == 2 ? "strong" : "em";
        AN_MARK_PLAIN();
        an_put_c(b, "<"), an_put_c(b, name), an_put_c(b, ">");
        an_mark_line(b, an_mark_cut(s, i + many, end), depth + 1, in_link);
        an_put_c(b, "</"), an_put_c(b, name), an_put_c(b, ">");
        after = end + many;
      } else {
        none[(int)c][many] = true;
        i += many;
        continue;
      }
    } else if ((c == '[' && !in_link) || (c == '!' && next == '[')) {
      an_buf made = {0};
      after = an_mark_bracket(&made, s, c == '!' ? i + 1 : i, c == '!', depth);
      if (after) AN_MARK_PLAIN(), an_put(b, made.data, made.len);
      free(made.data);
    } else if (!in_link && (c == '<' || c == 'h') && (c == '<' || !i || !an_mark_letter(s.data[i - 1]))) { // <https://asaan.dev> or https://asaan.dev
      an_view rest = an_mark_cut(s, i + (c == '<'), s.len);
      if (an_mark_starts(rest, "https://") || an_mark_starts(rest, "http://") || (c == '<' && an_mark_starts(rest, "mailto:"))) {
        int64_t end = 0;
        while (end < rest.len && !strchr(" \t\n<>\"", rest.data[end])) end++;
        if (c == '<' && (end == rest.len || rest.data[end] != '>')) end = 0;
        while (c == 'h' && end && strchr(".,;:!?)'*_~", rest.data[end - 1])) end--;
        rest.len = end;
        if (end > 8) {
          AN_MARK_PLAIN();
          an_mark_link(b, rest, an_mark_starts(rest, "mailto:") ? an_mark_cut(rest, 7, rest.len) : rest);
          after = i + end + (c == '<' ? 2 : 0);
        }
      }
    }
    if (after) plain = i = after; else i++;
  }
  an_web_escape(b, s.data + plain, s.len - plain);
  #undef AN_MARK_PLAIN
}

// ---------- Code with colours ----------

static bool an_mark_is_word(an_view w) {
  static const char *const words = " abstract allow any api as async await base bool boolean break case catch char class const continue def default defer delete do double each elif else enum export extends "
    "fail fails false final finally float fn for foreach from func function go if impl implements import in int interface is job let long match mut namespace new nil none None not null of or and override page "
    "package pass private protected pub public raise return select static string struct super switch table test this throw true True False try type typeof use user using var view void when where while with yield "
    "SELECT FROM WHERE INSERT INTO VALUES UPDATE SET DELETE CREATE TABLE JOIN LEFT ON AND OR NOT NULL ORDER BY GROUP LIMIT AS insert into values update join order group limit echo ";
  char find[24];
  if (w.len > 20) return false;
  snprintf(find, sizeof find, " %.*s ", (int)w.len, w.data);
  return strstr(words, find) != NULL;
}

static void an_mark_code(an_buf *b, an_view s, an_view language) {
  char name[24];
  snprintf(name, sizeof name, " %.*s ", (int)(language.len > 20 ? 20 : language.len), language.data);
  for (char *c = name; *c; c++) *c = an_lower(*c);
  bool hash = strstr(" python py sh bash shell ruby rb yaml yml toml ini env dockerfile make r perl ", name), dash = strstr(" sql lua haskell ", name);
  if (!language.len || strstr(" text txt plain output html xml svg markdown md diff ", name)) return an_web_escape(b, s.data, s.len);
  int64_t plain = 0, i = 0;
  while (i < s.len) {
    char c = s.data[i], next = i + 1 < s.len ? s.data[i + 1] : 0;
    int64_t end = i;
    const char *kind = NULL;
    if ((c == '#' && hash) || (c == '-' && next == '-' && dash) || (c == '/' && next == '/' && !hash && !dash)) {
      while (end < s.len && s.data[end] != '\n') end++;
      kind = "note";
    } else if (c == '/' && next == '*' && !hash) {
      for (end += 2; end < s.len && !(s.data[end - 1] == '*' && s.data[end] == '/' && end > i + 2); end++) {}
      if (end < s.len) end++;
      kind = "note";
    } else if (c == '"' || c == '\'' || c == '`') {
      for (end++; end < s.len && s.data[end] != c && (s.data[end] != '\n' || c == '`'); end++) if (s.data[end] == '\\' && end + 1 < s.len) end++;
      if (end < s.len && s.data[end] == c) end++, kind = "text"; // else it is a quote in a word, such as: don't
      else end = i + 1;
    } else if (an_mark_letter(c) || c == '_') {
      while (end < s.len && (an_mark_letter(s.data[end]) || s.data[end] == '_' || (s.data[end] == '.' && c <= '9' && end + 1 < s.len && s.data[end + 1] >= '0' && s.data[end + 1] <= '9'))) end++;
      if (c >= '0' && c <= '9') kind = "number";
      else if (an_mark_is_word(an_mark_cut(s, i, end)) && (!i || s.data[i - 1] != '.')) kind = "word";
    }
    if (kind) {
      an_web_escape(b, s.data + plain, i - plain);
      an_put_c(b, "<span class=\"an-code-"), an_put_c(b, kind), an_put_c(b, "\">");
      an_web_escape(b, s.data + i, end - i);
      an_put_c(b, "</span>");
      plain = end;
    }
    i = end > i ? end : i + 1;
  }
  an_web_escape(b, s.data + plain, s.len - plain);
}

// ---------- Lines ----------

static int an_mark_in(an_view s) { // how far it is moved in
  int n = 0;
  for (int64_t i = 0; i < s.len && (s.data[i] == ' ' || s.data[i] == '\t'); i++) n += s.data[i] == '\t' ? 4 : 1;
  return n;
}
static an_view an_mark_out(an_view s, int by) {
  while (s.len && by > 0 && (*s.data == ' ' || *s.data == '\t')) by -= *s.data == '\t' ? 4 : 1, s.data++, s.len--;
  return s;
}
static bool an_mark_blank(an_view s) { return !an_mark_trim(s).len; }

static int an_mark_heading(an_view s) {
  int n = 0;
  s = an_mark_trim(s);
  while (n < s.len && s.data[n] == '#') n++;
  return n && n < 7 && (n == s.len || s.data[n] == ' ') ? n : 0;
}

static bool an_mark_rule(an_view s) { // ---
  int n = 0;
  s = an_mark_trim(s);
  for (int64_t i = 0; i < s.len; i++) if (s.data[i] == *s.data) n++; else if (s.data[i] != ' ') return false;
  return n > 2 && strchr("-*_", *s.data);
}

// ``` or ~~~: how many
static int an_mark_fence(an_view s) {
  int n = 0;
  s = an_mark_trim(s);
  while (n < s.len && s.data[n] == *s.data) n++;
  return n > 2 && (*s.data == '~' || (*s.data == '`' && !memchr(s.data + n, '`', (size_t)(s.len - n)))) ? n : 0;
}

// `- text` or `1. text`: how long the sign and its spaces are, or 0. `kind` is the sign.
static int an_mark_item(an_view s, char *kind, int *number) {
  int in = an_mark_in(s), n = 0;
  an_view t = an_mark_out(s, in);
  if (an_mark_rule(s)) return 0;
  if (t.len && strchr("-*+", *t.data)) n = 1, *kind = *t.data;
  else {
    *number = 0;
    while (n < t.len && n < 9 && t.data[n] >= '0' && t.data[n] <= '9') *number = *number * 10 + t.data[n++] - '0';
    if (!n || n >= t.len || (t.data[n] != '.' && t.data[n] != ')')) return 0;
    *kind = t.data[n++];
  }
  if (n < t.len && t.data[n] != ' ' && t.data[n] != '\t') return 0;
  int gap = an_mark_in(an_mark_cut(t, n, t.len));
  return in + n + (gap < 1 || gap > 4 || an_mark_blank(an_mark_cut(t, n, t.len)) ? 1 : gap);
}

// The parts of | a | b |. Gives how many. At most 64.
static int an_mark_cells(an_view s, an_view cells[64]) {
  int n = 0;
  s = an_mark_trim(s);
  if (s.len && *s.data == '|') s = an_mark_cut(s, 1, s.len);
  if (s.len && s.data[s.len - 1] == '|' && (s.len < 2 || s.data[s.len - 2] != '\\')) s.len--;
  int64_t from = 0;
  for (int64_t i = 0; i <= s.len && n < 64; i++) {
    if (i < s.len && s.data[i] == '\\') { i++; continue; }
    if (i < s.len && s.data[i] != '|') continue;
    cells[n++] = an_mark_trim(an_mark_cut(s, from, i));
    from = i + 1;
  }
  return n;
}

// Is it the line under the head of a table? | --- | :---: | ---: |
static int an_mark_under(an_view s, an_view cells[64]) {
  if (!memchr(s.data, '-', (size_t)s.len) || !memchr(s.data, '|', (size_t)s.len)) return 0;
  int n = an_mark_cells(s, cells);
  for (int i = 0; i < n; i++) {
    int64_t line = 0;
    for (int64_t k = 0; k < cells[i].len; k++) if (cells[i].data[k] == '-') line++; else if (cells[i].data[k] != ':') return 0;
    if (!line) return 0;
  }
  return n;
}

static void an_mark_row(an_buf *b, an_view line, const an_view *under, int count, const char *tag, int depth) {
  an_view cells[64];
  int n = an_mark_cells(line, cells);
  an_put_c(b, "<tr>");
  for (int i = 0; i < count; i++) {
    bool left = *under[i].data == ':', right = under[i].data[under[i].len - 1] == ':';
    an_put_c(b, "<"), an_put_c(b, tag);
    an_put_c(b, right ? left ? " class=\"an-mark-middle\">" : " class=\"an-mark-end\">" : ">");
    if (i < n) an_mark_line(b, cells[i], depth + 1, false);
    an_put_c(b, "</"), an_put_c(b, tag), an_put_c(b, ">");
  }
  an_put_c(b, "</tr>\n");
}

static bool an_mark_new_part(const an_view *lines, int count, int i) { // does a paragraph end here?
  an_view s = lines[i], cells[64];
  char kind;
  int number = 1;
  return an_mark_blank(s) || an_mark_heading(s) || an_mark_fence(s) || an_mark_rule(s) || *an_mark_trim(s).data == '>' || (an_mark_item(s, &kind, &number) && (strchr("-*+", kind) || number == 1)) ||
         (i + 1 < count && memchr(s.data, '|', (size_t)s.len) && an_mark_under(lines[i + 1], cells));
}

static void an_mark_add(an_buf *lines, an_view s) { an_put(lines, (const char *)&s, sizeof s); }
#define AN_MARK_LINES(b) (const an_view *)(void *)(b).data, (int)((b).len / (int64_t)sizeof(an_view))

static int an_mark_list(an_buf *b, const an_view *lines, int count, int i, int depth) {
  char kind, other;
  int number = 1, unused, width = an_mark_item(lines[i], &kind, &number);
  bool dots = strchr("-*+", kind), loose = false;
  int end = i;
  bool gap = false;
  for (int in = width; end < count; end++) { // first: where does it end, and are there empty lines between the items?
    an_view s = lines[end];
    if (an_mark_blank(s)) { gap = true; continue; }
    int w = an_mark_item(s, &other, &unused);
    if (an_mark_in(s) >= in && end > i) { loose |= gap && !w; gap = false; continue; }
    if (w && other == kind) { loose |= gap && end > i; in = w; gap = false; continue; }
    if (gap || an_mark_new_part(lines, count, end)) break;
  }
  char head[40];
  snprintf(head, sizeof head, dots ? "<ul>\n" : number == 1 ? "<ol>\n" : "<ol start=\"%d\">\n", number);
  an_put_c(b, head);
  while (i < end) {
    an_buf item = {0};
    int in = an_mark_item(lines[i], &other, &unused);
    an_view first = lines[i++];
    int64_t from = 0;
    for (int n = in; n > 0 && from < first.len; from++) n -= first.data[from] == '\t' ? 4 : 1;
    first = an_mark_cut(first, from, first.len);
    const char *box = an_mark_starts(first, "[ ] ") ? "" : an_mark_starts(first, "[x] ") || an_mark_starts(first, "[X] ") ? " checked" : NULL;
    if (box) first = an_mark_cut(first, 4, first.len);
    an_mark_add(&item, first);
    for (; i < end; i++) {
      if (!an_mark_blank(lines[i]) && an_mark_in(lines[i]) < in && an_mark_item(lines[i], &other, &unused)) break;
      an_mark_add(&item, an_mark_out(lines[i], in));
    }
    an_put_c(b, box ? "<li class=\"an-mark-task\"><input type=\"checkbox\" disabled" : "<li>");
    if (box) an_put_c(b, box), an_put_c(b, "> ");
    an_mark_blocks(b, AN_MARK_LINES(item), depth + 1, !loose);
    an_put_c(b, "</li>\n");
    free(item.data);
  }
  an_put_c(b, dots ? "</ul>\n" : "</ol>\n");
  return end;
}

static void an_mark_blocks(an_buf *b, const an_view *lines, int count, int depth, bool tight) {
  for (int i = 0; i < count;) {
    an_view s = lines[i], cells[64];
    char kind, tag[24];
    int n, number;
    if (an_mark_blank(s)) i++;
    else if ((n = an_mark_heading(s))) {
      an_view text = an_mark_trim(s);
      text = an_mark_trim(an_mark_cut(text, n, text.len));
      int64_t end = text.len;
      while (end && text.data[end - 1] == '#') end--; // ## Text ##
      if (end < text.len && (!end || text.data[end - 1] == ' ')) text = an_mark_trim(an_mark_cut(text, 0, end));
      snprintf(tag, sizeof tag, "<h%d id=\"", n);
      an_put_c(b, tag), an_mark_id(b, text), an_put_c(b, "\">");
      an_mark_line(b, text, depth, false);
      snprintf(tag, sizeof tag, "</h%d>\n", n);
      an_put_c(b, tag);
      i++;
    } else if ((n = an_mark_fence(s))) {
      an_view head = an_mark_trim(s), language = an_mark_trim(an_mark_cut(head, n, head.len));
      int in = an_mark_in(s);
      an_buf code = {0};
      for (int64_t k = 0; k < language.len; k++) if (language.data[k] == ' ') language.len = k;
      for (i++; i < count; i++) {
        an_view line = an_mark_trim(lines[i]);
        if (an_mark_fence(lines[i]) >= n && *line.data == *head.data && an_mark_trim(an_mark_cut(line, an_mark_fence(lines[i]), line.len)).len == 0) { i++; break; }
        line = an_mark_out(lines[i], in);
        an_put(&code, line.data, line.len), an_put_c(&code, "\n");
      }
      an_put_c(b, "<pre><code>");
      an_mark_code(b, (an_view){code.data ? code.data : "", code.len}, language);
      an_put_c(b, "</code></pre>\n");
      free(code.data);
    } else if (an_mark_rule(s)) an_put_c(b, "<hr>\n"), i++;
    else if (depth < AN_MARK_DEEP && *an_mark_trim(s).data == '>') {
      an_buf inside = {0};
      for (; i < count && !an_mark_blank(lines[i]); i++) {
        an_view line = an_mark_trim(lines[i]);
        if (*line.data != '>' && an_mark_new_part(lines, count, i)) break;
        an_mark_add(&inside, *line.data == '>' ? an_mark_out(an_mark_cut(line, 1, line.len), 1) : line);
      }
      an_put_c(b, "<blockquote>\n");
      an_mark_blocks(b, AN_MARK_LINES(inside), depth + 1, false);
      an_put_c(b, "</blockquote>\n");
      free(inside.data);
    } else if (depth < AN_MARK_DEEP && an_mark_item(s, &kind, &number)) i = an_mark_list(b, lines, count, i, depth);
    else if (i + 1 < count && memchr(s.data, '|', (size_t)s.len) && (n = an_mark_under(lines[i + 1], cells))) {
      an_put_c(b, "<table>\n<thead>\n");
      an_mark_row(b, s, cells, n, "th", depth);
      an_put_c(b, "</thead>\n<tbody>\n");
      for (i += 2; i < count && !an_mark_blank(lines[i]) && memchr(lines[i].data, '|', (size_t)lines[i].len); i++) an_mark_row(b, lines[i], cells, n, "td", depth);
      an_put_c(b, "</tbody>\n</table>\n");
    } else {
      an_buf text = {0};
      int from = i;
      for (; i < count && (i == from || !an_mark_new_part(lines, count, i)); i++) {
        an_view line = an_mark_out(lines[i], 1000);
        if (i > from) an_put_c(&text, "\n");
        an_put(&text, line.data, line.len);
      }
      while (text.len && (text.data[text.len - 1] == ' ' || text.data[text.len - 1] == '\\')) text.len--;
      if (!tight) an_put_c(b, "<p>");
      an_mark_line(b, (an_view){text.data ? text.data : "", text.len}, depth, false);
      an_put_c(b, tight ? "\n" : "</p>\n");
      free(text.data);
    }
  }
}

static an_str *an_mark_html(const an_str *text) {
  an_buf lines = {0}, b = {0};
  an_view rest = an_str_view(text), one;
  while (an_view_next(&rest, '\n', &one)) {
    if (one.len && one.data[one.len - 1] == '\r') one.len--;
    an_mark_add(&lines, one);
  }
  an_mark_blocks(&b, AN_MARK_LINES(lines), 0, false);
  free(lines.data);
  return an_buf_text(&b);
}

// The visitor asked for a file that does not exist: a page answers 404.
static void an_mark_missing(int line) {
  an_fail(an_from_c("This page does not exist"), true, line);
  an_failure_about = "missing";
}

#pragma GCC diagnostic pop
#endif
