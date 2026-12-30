// asaan learn: opens the website of Asaan (the folder `website`) in the browser, see learn_server.c. Needs no internet.
// With --to it makes simple web pages of the guide and the tutorials (docs/*.md) as files.
// Knows only the Markdown that these pages use: headings, lists, tables, quotes, code, links, bold and italics.
#include "editor.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>

extern const char learn_css[], learn_js[]; // made by tools/embed.c

typedef struct {
  const char *path;  // from the folder with docs, such as docs/guide/loops.md
  const char *text, *url, *title;
  Buf body, inside, index; // the page, its list of headings, and the same for the search
  int headings;
} Page;

typedef struct { const char *section, *title, *note; Page *page; bool tutorial, below; } Entry;
typedef struct { const char *at; size_t len; } Line;

static Page **pages;
static int page_count, page_cap, entry_count, entry_cap;
static Entry *entries;
static const char *home;

static const char *read_page(const char *path) {
  FILE *f = open_file(text_format("%s/%s", home, path), "rb");
  if (!f) return NULL;
  Buf b = {0};
  char part[8192];
  for (size_t n; (n = fread(part, 1, sizeof part, f)) > 0;)
    for (size_t i = 0; i < n; i++) if (part[i] != '\r') buf_add(&b, &part[i], 1);
  fclose(f);
  return b.data ? b.data : "";
}

// docs/guide/loops.md becomes guide-loops.html.
static const char *url_of(const char *path) {
  static const struct { const char *path, *url; } known[] = {{"docs/guide/README.md", "guide"}, {"docs/tutorials/README.md", "tutorials"}, {"GUIDE.md", "start"}};
  for (size_t i = 0; i < sizeof known / sizeof *known; i++) if (!strcmp(path, known[i].path)) return text_format("%s.html", known[i].url);
  const char *name = strrchr(path, '/') ? strrchr(path, '/') + 1 : path;
  const char *kind = !strncmp(path, "docs/guide/", 11) ? "guide" : !strncmp(path, "docs/tutorials/", 15) ? "tutorial" : !strncmp(path, "docs/", 5) ? "more" : "about";
  return text_format("%s-%.*s.html", kind, (int)(strlen(name) - 3), name);
}

static Page *find_page(const char *path) {
  for (int i = 0; i < page_count; i++) if (!strcmp(pages[i]->path, path)) return pages[i];
  const char *text = read_page(path);
  if (!text) return NULL;
  Page *p = mem(sizeof *p);
  *p = (Page){.path = path, .text = text, .url = url_of(path)};
  p->title = p->url;
  if (text[0] == '#' && text[1] == ' ') p->title = text_copy(text + 2, strcspn(text + 2, "\n"));
  LIST_ADD(pages, page_count, page_cap, p);
  return p;
}

// The page behind a link such as ../tutorials/9-logins.md#roles, seen from `from`. NULL when there is none.
static Page *linked(const Page *from, const char *link, size_t len) {
  if (len < 4 || memcmp(link + len - 3, ".md", 3) || memchr(link, ':', len) || link[0] == '/') return NULL;
  const char *slash = strrchr(from->path, '/');
  size_t folder = slash ? (size_t)(slash - from->path) : 0;
  while (len > 2 && (!memcmp(link, "./", 2) || !memcmp(link, "../", 3))) {
    if (link[1] == '/') { link += 2, len -= 2; continue; }
    if (!folder) return NULL;
    while (folder && from->path[folder - 1] != '/') folder--;
    if (folder) folder--;
    link += 3, len -= 3;
  }
  for (size_t i = 0; i + 1 < len; i++) if (link[i] == '.' && link[i + 1] == '.') return NULL;
  return find_page(folder ? text_format("%.*s/%.*s", (int)folder, from->path, (int)len, link) : text_copy(link, len));
}

static void safe(Buf *b, const char *s, size_t len) {
  for (size_t i = 0; i < len; i++)
    if (s[i] == '<') buf_text(b, "&lt;");
    else if (s[i] == '>') buf_text(b, "&gt;");
    else if (s[i] == '&') buf_text(b, "&amp;");
    else if (s[i] == '"') buf_text(b, "&quot;");
    else buf_add(b, s + i, 1);
}

static size_t find_end(const char *s, size_t from, size_t len, const char *mark) { // skips `code`
  size_t n = strlen(mark);
  for (size_t i = from; i + n <= len; i++) {
    if (s[i] == '\\') { i++; continue; }
    if (!memcmp(s + i, mark, n)) return i;
    if (s[i] == '`') {
      const char *end = memchr(s + i + 1, '`', len - i - 1);
      if (end) i = (size_t)(end - s);
    }
  }
  return 0;
}

// Text with `code`, **bold**, *slanted* and [links](page.md).
static void words(Buf *b, const Page *page, const char *s, size_t len) {
  for (size_t i = 0, end; i < len; i++) {
    if (s[i] == '\\' && i + 1 < len && strchr("\\`*_[]()|<>#-", s[i + 1])) { safe(b, s + ++i, 1); continue; }
    if (s[i] == '`') {
      size_t ticks = 1;
      while (i + ticks < len && s[i + ticks] == '`') ticks++;
      for (end = i + ticks; end + ticks <= len && memcmp(s + end, s + i, ticks); end++) {}
      if (end + ticks <= len) {
        size_t from = i + ticks, to = end;
        if (ticks > 1 && to - from > 2 && s[from] == ' ' && s[to - 1] == ' ') from++, to--;
        buf_text(b, "<code>");
        safe(b, s + from, to - from);
        buf_text(b, "</code>");
        i = end + ticks - 1;
        continue;
      }
    }
    bool bold = s[i] == '*' && i + 1 < len && s[i + 1] == '*';
    if (s[i] == '*' && i + 2 < len && s[i + 1 + bold] != ' ' && (end = find_end(s, i + 1 + bold, len, bold ? "**" : "*"))) {
      buf_text(b, bold ? "<strong>" : "<em>");
      words(b, page, s + i + 1 + bold, end - i - 1 - bold);
      buf_text(b, bold ? "</strong>" : "</em>");
      i = end + bold;
      continue;
    }
    size_t close;
    if (s[i] == '[' && (end = find_end(s, i + 1, len, "](")) && (close = find_end(s, end + 2, len, ")"))) {
      const char *to = s + end + 2;
      size_t all = close - end - 2, name = 0;
      while (name < all && to[name] != '#') name++;
      const Page *other = name ? linked(page, to, name) : page;
      bool web = all > 8 && (!memcmp(to, "https://", 8) || !memcmp(to, "http://", 7));
      if (web) {
        buf_text(b, "<a href=\"");
        safe(b, to, all);
        buf_text(b, "\" target=\"_blank\" rel=\"noopener\">");
      } else if (other) {
        buf_format(b, "<a href=\"%s", name ? other->url : "");
        safe(b, to + name, all - name);
        buf_text(b, "\">");
      }
      words(b, page, s + i + 1, end - i - 1);
      if (web || other) buf_text(b, "</a>");
      i = close;
      continue;
    }
    safe(b, s + i, 1);
  }
}

static const char *plain_words(const char *s, size_t len) { // for the search and the title
  Buf b = {0};
  buf_text(&b, "");
  for (size_t i = 0; i < len; i++) if (s[i] != '`' && s[i] != '*' && s[i] != '\\') buf_add(&b, s + i, 1);
  return b.len ? b.data : "";
}

// The same names as GitHub gives, see tests/check-guide.mjs.
static const char *anchor(const char *s, size_t len) {
  Buf b = {0};
  for (size_t i = 0; i < len; i++) {
    char c = s[i];
    if (c >= 'A' && c <= 'Z') c = (char)(c + 32);
    if (c == ' ') c = '-';
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '-' || (unsigned char)c >= 0x80) buf_add(&b, &c, 1);
  }
  return b.len ? b.data : "part";
}

static size_t spaces(Line l) { size_t n = 0; while (n < l.len && l.at[n] == ' ') n++; return n; }
static bool is_empty(Line l) { return spaces(l) == l.len; }

// The width of `- ` or `12. ` with the spaces before it. 0 when this is no item of a list.
static size_t item_width(Line l, bool *numbers) {
  size_t at = spaces(l), from = at;
  if (at + 1 < l.len && l.at[at] == '-' && l.at[at + 1] == ' ') return *numbers = false, at + 2;
  while (at < l.len && l.at[at] >= '0' && l.at[at] <= '9') at++;
  if (at == from || at + 1 >= l.len || l.at[at] != '.' || l.at[at + 1] != ' ') return 0;
  return *numbers = true, at + 2;
}

static bool starts_block(Line l) {
  bool numbers;
  return is_empty(l) || l.at[0] == '#' || l.at[0] == '|' || l.at[0] == '>' || (l.len >= 3 && !memcmp(l.at, "```", 3)) || item_width(l, &numbers);
}

static Line without(Line l, size_t n) {
  size_t have = spaces(l);
  if (n > have) n = have;
  return (Line){l.at + n, l.len - n};
}

static bool has_word(Line l, const char *word) {
  size_t n = strlen(word);
  for (size_t i = 0; i + n <= l.len; i++) if (!memcmp(l.at + i, word, n) && (!i || l.at[i - 1] == ' ') && (i + n == l.len || l.at[i + n] == ' ')) return true;
  return false;
}

static int code_block(Buf *b, const Line *lines, int count) {
  static const struct { const char *kind, *label; } results[] = {{"output", "Result"}, {"error", "Asaan says"}, {"check", "asaan check says"}, {"tests", "asaan test says"}, {"visit", "In the browser"}};
  Line info = {lines[0].at + 3, lines[0].len - 3};
  int end = 1;
  while (end < count && !(lines[end].len >= 3 && !memcmp(lines[end].at, "```", 3))) end++;
  size_t kind = 0;
  while (kind < info.len && info.at[kind] != ' ') kind++;
  const char *label = NULL;
  for (size_t i = 0; i < sizeof results / sizeof *results; i++) if (strlen(results[i].kind) == kind && !memcmp(results[i].kind, info.at, kind)) label = results[i].label;
  bool code = kind == 2 && !memcmp(info.at, "js", 2);
  buf_format(b, "<div class=\"%s\">", label ? has_word(info, "error") ? "box out bad" : "box out" : code ? "box code" : "box");
  if (label) buf_format(b, "<span class=\"label\">%s</span>", label);
  else if (has_word(info, "file")) {
    size_t at = info.len;
    while (at && info.at[at - 1] != ' ') at--;
    buf_text(b, "<span class=\"label file\">");
    safe(b, info.at + at, info.len - at);
    buf_text(b, "</span>");
  }
  buf_text(b, code ? "<pre data-asaan>" : "<pre>");
  for (int i = 1; i < end; i++) safe(b, lines[i].at, lines[i].len), buf_text(b, i + 1 < end ? "\n" : "");
  buf_text(b, "</pre></div>\n");
  return end < count ? end + 1 : end;
}

static void table_row(Buf *b, const Page *page, Line l, const char *tag) {
  size_t from = 1;
  buf_text(b, "<tr>");
  for (size_t i = 1; i < l.len; i++) {
    if (l.at[i] == '\\' && i + 1 < l.len) { i++; continue; }
    if (l.at[i] != '|') continue;
    Buf cell = {0};
    buf_text(&cell, "");
    for (size_t k = from; k < i; k++) if (!(l.at[k] == '\\' && k + 1 < i && l.at[k + 1] == '|')) buf_add(&cell, l.at + k, 1); // `a \| b`
    const char *s = cell.len ? cell.data : "";
    size_t len = cell.len;
    while (len && *s == ' ') s++, len--;
    while (len && s[len - 1] == ' ') len--;
    buf_format(b, "<%s>", tag);
    words(b, page, s, len);
    buf_format(b, "</%s>", tag);
    from = i + 1;
  }
  buf_text(b, "</tr>\n");
}

static void blocks(Buf *b, Page *page, const Line *lines, int count) {
  for (int i = 0; i < count;) {
    Line l = lines[i];
    bool numbers;
    if (is_empty(l)) { i++; continue; }
    if (l.len >= 3 && !memcmp(l.at, "```", 3)) { i += code_block(b, lines + i, count - i); continue; }
    if (l.at[0] == '#') {
      size_t level = 0;
      while (level < l.len && l.at[level] == '#') level++;
      const char *s = l.at + level;
      size_t len = l.len - level;
      while (len && *s == ' ') s++, len--;
      const char *id = anchor(s, len);
      buf_format(b, "<h%d id=\"%s\">", (int)level, id);
      words(b, page, s, len);
      if (level > 1) buf_format(b, "<a class=\"anchor\" href=\"#%s\" aria-label=\"Link to this part\">#</a>", id);
      buf_format(b, "</h%d>\n", (int)level);
      if (level == 2) {
        buf_format(&page->inside, "<a href=\"#%s\">", id);
        const char *plain = plain_words(s, len);
        safe(&page->inside, plain, strlen(plain));
        buf_text(&page->inside, "</a>");
        page->headings++;
      }
      if (level > 1) {
        const char *plain = plain_words(s, len);
        buf_text(&page->index, page->index.len ? ",[" : "[");
        buf_json(&page->index, id, strlen(id));
        buf_text(&page->index, ",");
        buf_json(&page->index, plain, strlen(plain));
        buf_text(&page->index, "]");
      }
      i++;
    } else if (l.at[0] == '|') {
      bool head = i + 1 < count && lines[i + 1].len > 2 && lines[i + 1].at[0] == '|' && strchr("-: ", lines[i + 1].at[1]) && lines[i + 1].at[2] == '-';
      buf_text(b, "<div class=\"wide\"><table>\n");
      if (head) buf_text(b, "<thead>"), table_row(b, page, l, "th"), buf_text(b, "</thead>\n"), i += 2;
      buf_text(b, "<tbody>\n");
      for (; i < count && lines[i].len && lines[i].at[0] == '|'; i++) table_row(b, page, lines[i], "td");
      buf_text(b, "</tbody></table></div>\n");
    } else if (l.at[0] == '>') {
      Line *inner = mem(sizeof *inner * (size_t)(count - i));
      int n = 0;
      for (; i < count && lines[i].len && lines[i].at[0] == '>'; i++) {
        size_t skip = lines[i].len > 1 && lines[i].at[1] == ' ' ? 2 : 1;
        inner[n++] = (Line){lines[i].at + skip, lines[i].len - skip};
      }
      buf_text(b, "<blockquote>");
      blocks(b, page, inner, n);
      buf_text(b, "</blockquote>\n");
    } else if (item_width(l, &numbers)) {
      size_t margin = spaces(l);
      bool ordered = numbers;
      buf_text(b, ordered ? "<ol>\n" : "<ul>\n");
      while (i < count && item_width(lines[i], &numbers) && spaces(lines[i]) <= margin && numbers == ordered) {
        size_t width = item_width(lines[i], &numbers);
        Line *inner = mem(sizeof *inner * (size_t)(count - i));
        int n = 0;
        inner[n++] = (Line){lines[i].at + width, lines[i].len - width};
        for (i++; i < count; i++) {
          if (is_empty(lines[i])) {
            if (i + 1 >= count || is_empty(lines[i + 1]) || spaces(lines[i + 1]) <= margin) break;
          } else if (spaces(lines[i]) <= margin && starts_block(lines[i])) break;
          inner[n++] = without(lines[i], width);
        }
        while (i < count && is_empty(lines[i]) && i + 1 < count && item_width(lines[i + 1], &numbers) && spaces(lines[i + 1]) == margin) i++;
        Buf text = {0};
        int k = 0;
        for (; k < n && (!k || !starts_block(inner[k])); k++) buf_add(&text, k ? " " : "", k ? 1 : 0), buf_add(&text, inner[k].at, inner[k].len);
        buf_text(b, "<li>");
        words(b, page, text.data ? text.data : "", text.len);
        blocks(b, page, inner + k, n - k);
        buf_text(b, "</li>\n");
      }
      buf_text(b, ordered ? "</ol>\n" : "</ul>\n");
    } else {
      Buf text = {0};
      for (int from = i; i < count && (i == from || !starts_block(lines[i])); i++) {
        if (i > from) buf_text(&text, " ");
        buf_add(&text, lines[i].at, lines[i].len);
      }
      buf_text(b, "<p>");
      words(b, page, text.data, text.len);
      buf_text(b, "</p>\n");
    }
  }
}

static Line *lines_of(const char *text, int *count) {
  int cap = 0;
  Line *lines = NULL;
  *count = 0;
  while (*text) {
    size_t n = strcspn(text, "\n");
    LIST_ADD(lines, *count, cap, ((Line){text, n}));
    text += n + (text[n] == '\n');
  }
  return lines;
}

static bool in_entries(const Page *p) {
  for (int i = 0; i < entry_count; i++) if (entries[i].page == p) return true;
  return false;
}

// The order of the pages stands in the two README files: lists in the guide, and a table in the tutorials.
static void read_order(const Page *list, bool tutorial) {
  int count;
  Line *lines = lines_of(list->text, &count);
  const char *section = "";
  for (int i = 0; i < count; i++) {
    Line l = lines[i];
    bool numbers;
    if (l.len > 3 && !memcmp(l.at, "## ", 3)) section = text_copy(l.at + 3, l.len - 3);
    size_t at = 0;
    if (tutorial) {
      if (l.len < 5 || l.at[0] != '|') continue;
      while (at < l.len && l.at[at] != '[') at++;
    } else if (!(at = item_width(l, &numbers))) continue;
    if (at >= l.len || l.at[at] != '[') continue;
    size_t end = find_end(l.at, at + 1, l.len, "]("), close = end ? find_end(l.at, end + 2, l.len, ")") : 0;
    Page *page = close ? linked(list, l.at + end + 2, close - end - 2) : NULL;
    if (!page || in_entries(page)) continue;
    Buf title = {0}, note = {0};
    buf_text(&note, "");
    words(&title, list, l.at + at + 1, end - at - 1);
    size_t from = close + 1, to = l.len;
    while (from < to && strchr(" :,|", l.at[from])) from++;
    while (to > from && strchr(" |", l.at[to - 1])) to--;
    words(&note, list, l.at + from, to - from);
    LIST_ADD(entries, entry_count, entry_cap, ((Entry){section, title.data, note.len ? note.data : "", page, tutorial, spaces(l) > 0}));
  }
}

static void write_page(const char *folder, const char *name, const Buf *b) {
  const char *path = text_format("%s/%s", folder, name);
  FILE *f = open_file(path, "wb");
  if (!f || fwrite(b->data, 1, b->len, f) != b->len || fclose(f)) stop("Cannot write the file ", path);
}

static void page_start(Buf *b, const char *title, const char *kind) {
  buf_text(b, "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>");
  safe(b, title, strlen(title));
  buf_format(b, "</title>\n<link rel=\"stylesheet\" href=\"learn.css\">\n"
                "<script>try { const t = localStorage.getItem('asaan-theme'); if (t) document.documentElement.dataset.theme = t } catch { }</script>\n"
                "<script src=\"pages.js\" defer></script>\n<script src=\"learn.js\" defer></script>\n</head>\n<body class=\"%s%s\">\n"
                "<a class=\"skip\" href=\"#content\">Go to the text</a>\n<header class=\"top\"><div class=\"bar\">\n%s<a class=\"brand\" href=\"index.html\"><span class=\"mark\" aria-hidden=\"true\">A</span><b>Asaan</b></a>\n"
                "<nav class=\"tracks\" aria-label=\"Main\"><a href=\"tutorials.html\"%s>Tutorials</a><a href=\"guide.html\"%s>Guide</a></nav>\n"
                "<button class=\"look\" type=\"button\" aria-label=\"Find\"></button>\n"
                "<div class=\"find\"><input type=\"search\" placeholder=\"Find a word, like loops\" aria-label=\"Find in the guide\" autocomplete=\"off\" spellcheck=\"false\"><div class=\"found\" hidden></div></div>\n"
                "<button class=\"theme\" type=\"button\" aria-label=\"Light or dark\"></button>\n</div></header>\n",
             kind, !strcmp(kind, "home") ? "" : " with-menu", !strcmp(kind, "home") ? "" : "<button class=\"menu\" type=\"button\" aria-label=\"All pages\" aria-expanded=\"false\" aria-controls=\"pages\"><i></i></button>\n", !strcmp(kind, "tutorial") ? " class=\"on\"" : "", !strcmp(kind, "guide") ? " class=\"on\"" : "");
}

static void page_list(Buf *b, const Page *now, bool tutorial) {
  const char *section = NULL;
  int number = 0;
  for (int i = 0; i < entry_count; i++) {
    const Entry *e = &entries[i];
    if (e->tutorial != tutorial) continue;
    if (!section || strcmp(section, e->section)) {
      if (section) buf_text(b, "</div></div>\n");
      section = e->section;
      buf_text(b, "<div class=\"group\">");
      buf_text(b, *section ? "<h2>" : "");
      safe(b, section, strlen(section));
      buf_text(b, *section ? "</h2>" : "");
      buf_text(b, "<div class=\"links\">");
    }
    buf_format(b, "<a href=\"%s\"%s%s>", e->page->url, e->below ? " class=\"below\"" : "", e->page == now ? " aria-current=\"page\"" : "");
    if (tutorial) buf_format(b, "<i>%d</i>", ++number);
    buf_format(b, "<span>%s</span></a>\n", e->title);
  }
  if (section) buf_text(b, "</div></div>\n");
}

static void make_page(const char *folder, const Page *p) {
  int at = -1;
  for (int i = 0; i < entry_count; i++) if (entries[i].page == p) at = i;
  bool tutorial = !strncmp(p->path, "docs/tutorials/", 15);
  Buf b = {0};
  page_start(&b, text_format("%s - Asaan", plain_words(p->title, strlen(p->title))), tutorial ? "tutorial" : "guide");
  buf_text(&b, "<div class=\"frame\">\n<nav class=\"side\" id=\"pages\" aria-label=\"Pages\">\n");
  page_list(&b, p, tutorial);
  buf_text(&b, "</nav>\n<div class=\"shade\"></div>\n");
  if (p->headings > 1) {
    buf_text(&b, "<details class=\"inside\" open><summary>On this page</summary><nav aria-label=\"On this page\">");
    buf_add(&b, p->inside.data, p->inside.len);
    buf_text(&b, "</nav></details>\n<script>if (matchMedia('(max-width: 1179px)').matches) document.querySelector('.inside').open = false</script>\n");
  }
  buf_text(&b, "<main id=\"content\">\n<article>\n");
  if (at >= 0 && *entries[at].section) buf_text(&b, "<p class=\"where\">"), safe(&b, entries[at].section, strlen(entries[at].section)), buf_text(&b, "</p>\n");
  buf_add(&b, p->body.data ? p->body.data : "", p->body.len);
  buf_text(&b, "</article>\n");
  const Entry *before = at > 0 && entries[at - 1].tutorial == tutorial ? &entries[at - 1] : NULL, *next = at >= 0 && at + 1 < entry_count && entries[at + 1].tutorial == tutorial ? &entries[at + 1] : NULL;
  if (before || next) {
    buf_text(&b, "<nav class=\"turn\" aria-label=\"Next page\">");
    if (before) buf_format(&b, "<a href=\"%s\"><small>Before</small>%s</a>", before->page->url, before->title);
    if (next) buf_format(&b, "<a class=\"next\" href=\"%s\"><small>Next</small>%s</a>", next->page->url, next->title);
    buf_text(&b, "</nav>\n");
  }
  buf_text(&b, "</main>\n");
  buf_text(&b, "</div>\n</body>\n</html>\n");
  write_page(folder, p->url, &b);
}

static void make_first_page(const char *folder) {
  Buf b = {0};
  const Entry *first = NULL;
  for (int i = entry_count - 1; i >= 0; i--) if (entries[i].tutorial) first = &entries[i];
  page_start(&b, "Learn Asaan", "home");
  buf_text(&b, "<main id=\"content\" class=\"home\">\n<section class=\"hello\"><div><h1>Learn Asaan</h1>\n"
               "<p>A simple, typed language for programs and websites. Start with hello world, go on to the end of the language, and then make real things.</p>\n<p class=\"go\">");
  if (first) buf_format(&b, "<a class=\"button\" href=\"%s\">Start with hello world</a>", first->page->url);
  buf_text(&b, "<a href=\"guide-words.html\">I know PHP or JavaScript</a></p></div>\n"
               "<div class=\"box code\"><span class=\"label file\">hello.an</span><pre data-asaan>page &quot;/&quot; (name: string = &quot;friend&quot;) allow public {\n  state count = 0\n\n  heading(&quot;Hello {name}&quot;)\n"
               "  button(&quot;Clicked {count} times&quot;, onClick: () =&gt; count++)\n}</pre></div></section>\n<h2>Tutorials</h2>\n<p class=\"small\">First the language, from the first line to the end. Then real things, step by step.</p>\n<ol class=\"steps\">\n");
  for (int i = 0, n = 0; i < entry_count; i++)
    if (entries[i].tutorial) buf_format(&b, "<li><a href=\"%s\"><i>%d</i><span><strong>%s</strong><small>%s</small></span></a></li>\n", entries[i].page->url, ++n, entries[i].title, entries[i].note);
  buf_text(&b, "</ol>\n<h2>Guide</h2>\n<p class=\"small\">One page for each subject.</p>\n<div class=\"subjects\">\n");
  page_list(&b, NULL, false);
  buf_format(&b, "</div>\n<footer>Asaan " LANG_VERSION " <a href=\"guide-whats-new.html\">What is new</a></footer>\n</main>\n</body>\n</html>\n");
  write_page(folder, "index.html", &b);
}

static void make_missing_page(const char *folder) {
  Buf b = {0};
  page_start(&b, "Page not found - Asaan", "home");
  buf_text(&b, "<main id=\"content\" class=\"home\">\n<h1>There is no such page</h1>\n<p>Look for it with the search at the top, or start at the <a href=\"index.html\">first page</a>.</p>\n</main>\n</body>\n</html>\n");
  write_page(folder, "404.html", &b);
}

static bool contains(const char *s, const char *word) { // big and small letters are the same
  size_t n = strlen(word);
  for (; strlen(s) >= n; s++) {
    size_t i = 0;
    while (i < n && (s[i] >= 'A' && s[i] <= 'Z' ? s[i] | 32 : s[i]) == (word[i] >= 'A' && word[i] <= 'Z' ? word[i] | 32 : word[i])) i++;
    if (i == n) return true;
  }
  return false;
}

// The page for `asaan learn loops`: first by its name, then by its title, then by its headings.
static const Page *page_about(const char *word) {
  for (int way = 0; way < 4; way++)
    for (int i = 0; i < entry_count; i++) {
      const Page *p = entries[i].page;
      if (way == 0 ? !strcmp(p->url, text_format("guide-%s.html", word)) : contains(way == 1 ? p->title : way == 2 ? p->url : p->index.data ? p->index.data : "", word)) return p;
    }
  return NULL;
}

// The address of a page on the website, as addressOf in website/parts/markdown.an.
static const char *site_address(const char *path) {
  if (!strcmp(path, "GUIDE.md")) return "/start";
  int len = (int)strlen(path) - 3;
  if (!strncmp(path, "docs/guide/", 11) || !strncmp(path, "docs/tutorials/", 15)) return text_format("%.*s", len - 4, path + 4);
  return !strncmp(path, "docs/", 5) ? text_format("/more/%.*s", len - 5, path + 5) : "/";
}

int learn(const char *word, const char *to, int port) {
  static const char *const places[] = {"", "/.."}; // next to the program, and in the repository above build
  const char *own = own_folder();
  for (size_t i = 0; own && !home && i < sizeof places / sizeof *places; i++)
    if (file_exists(text_format("%s%s/docs/guide/README.md", own, places[i]))) home = text_format("%s%s", own, places[i]);
  if (!home) stop("The guide is not on this computer. Read it here: ", "https://github.com/ShoaibShokat03/asaan/tree/main/docs/guide");
  if (!to && !word) return learn_serve(home, "/", port);
  if (to) make_folder(to);

  Page *guide = find_page("docs/guide/README.md"), *tutorials = find_page("docs/tutorials/README.md");
  if (tutorials) read_order(tutorials, true);
  read_order(guide, false);
  find_page("GUIDE.md");
  for (int i = 0; i < page_count; i++) { // a link in a page can add more pages at the end
    int count;
    Line *lines = lines_of(pages[i]->text, &count);
    blocks(&pages[i]->body, pages[i], lines, count);
  }
  if (!to) {
    const Page *page = page_about(word);
    if (!page) return fprintf(stderr, "There is no page about \"%s\". To see all pages, write: " LANG " learn\n", word), 1;
    return learn_serve(home, site_address(page->path), port);
  }
  Buf index = {0};
  buf_text(&index, "const PAGES = [\n");
  for (int i = 0; i < page_count; i++) {
    const Page *p = pages[i];
    const char *title = plain_words(p->title, strlen(p->title));
    make_page(to, p);
    buf_text(&index, "[");
    buf_json(&index, p->url, strlen(p->url));
    buf_text(&index, ",");
    buf_json(&index, title, strlen(title));
    buf_format(&index, ",%d,[", in_entries(p) ? 1 : 0);
    buf_add(&index, p->index.data ? p->index.data : "", p->index.len);
    buf_text(&index, "]],\n");
  }
  buf_text(&index, "]\n");
  write_page(to, "pages.js", &index);
  Buf css = {0}, js = {0};
  buf_text(&css, learn_css);
  buf_text(&js, learn_js);
  write_page(to, "learn.css", &css);
  write_page(to, "learn.js", &js);
  make_first_page(to);
  make_missing_page(to);

  return printf("Made %d pages. Open this one in your browser: %s/index.html\n", page_count + 1, to), 0;
}
