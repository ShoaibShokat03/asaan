// The guide in the terminal: asaan guide, asaan guide forms, asaan guide "send email", asaan guide A104. Also asaan ai setup.
// It is the normal guide, put into the program by tools/embed.c. A topic is shown short: the rule, one example and the tables.
#include "asaan.h"
#include "tools.h"
#include <ctype.h>
#include <string.h>

#define MOST_SHORT 6000 // letters in a short topic, about 1,500 tokens

static bool starts(const char *text, const char *with) { return !strncmp(text, with, strlen(with)); }

static const char *small(const char *text) {
  char *s = text_copy(text, strlen(text));
  for (char *c = s; *c; c++) *c = (char)tolower((unsigned char)*c);
  return s;
}

static const char *next_line(const char *s) {
  const char *end = strchr(s, '\n');
  return end ? end + 1 : s + strlen(s);
}

// Without links and pictures: [Lists](lists.md#an-empty-list) is Lists
static void add_line(Buf *b, const char *s, const char *end) {
  for (; s < end; s++) {
    const char *close, *to;
    if (*s == '[' && (close = memchr(s, ']', (size_t)(end - s))) && close + 1 < end && close[1] == '(' && (to = memchr(close, ')', (size_t)(end - close)))) {
      add_line(b, s + 1, close);
      s = to;
    } else buf_add(b, s, 1);
  }
}

static bool is_code_mark(const char *s) { return starts(s, "```"); }
static bool is_program(const char *s) { return starts(s, "```js") || starts(s, "```text"); }

// One part of a page, from its heading to the next one. `whole`: with all examples.
static const char *add_part(Buf *b, const char *s, bool whole, bool only_name) {
  int programs = 0;
  bool first = true, empty = false;
  while (*s && (first || !starts(s, "## "))) {
    const char *next = next_line(s);
    if (is_code_mark(s)) {
      const char *end = next;
      while (*end && !is_code_mark(end)) end = next_line(end);
      end = next_line(end);
      bool shows = whole || (is_program(s) && !programs++) || (starts(s, "```error") && programs == 1);
      if (!only_name && shows) {
        if (empty) buf_text(b, "\n");
        buf_add(b, s, (size_t)(end - s)), empty = false;
      }
      s = end;
    } else {
      bool blank = *s == '\n' || *s == '\r';
      if (first || !only_name) {
        if (!blank && empty) buf_text(b, "\n");
        if (!blank) add_line(b, s, next);
        empty = blank && b->len;
      }
      s = next;
    }
    first = false;
  }
  buf_text(b, only_name ? "" : "\n");
  return s;
}

static const GuidePage *page_called(const char *name) {
  const char *word = small(name);
  for (const GuidePage *p = guide_pages; p->name; p++) if (!strcmp(p->name, word)) return p;
  for (const GuidePage *p = guide_pages; p->name; p++) if (!strcmp(small(p->title), word)) return p;
  for (int i = 0; i < 2; i++) { // form is forms, and lists could be list
    size_t n = strlen(word);
    const char *other = i ? text_format("%ss", word) : n > 3 && word[n - 1] == 's' ? text_copy(word, n - 1) : "";
    for (const GuidePage *p = guide_pages; p->name; p++) if (!strcmp(p->name, other)) return p;
  }
  return NULL;
}

static void show_page(const GuidePage *p, bool whole) {
  Buf b = {0};
  bool names = false;
  for (const char *s = p->text; *s;) {
    if (!whole && !names && b.len > MOST_SHORT) names = true, buf_format(&b, "More on this page. To see one part: " LANG " guide %s \"its name\"\n", p->name);
    s = add_part(&b, s, whole, names);
  }
  fputs(b.data, stdout);
  if (!whole) printf("%sThe whole page: " LANG " guide %s --all\n", names ? "\n" : "", p->name);
}

static int list_topics(void) {
  Buf b = {0};
  const char *group = "";
  buf_text(&b, "The guide of " LANG " " LANG_VERSION ". One topic: " LANG " guide lists. Or search: " LANG " guide \"send email\"\n");
  for (const GuidePage *p = guide_pages; p->name; p++) {
    if (strcmp(group, p->group)) buf_format(&b, "\n%s:", group = p->group);
    else buf_text(&b, ",");
    buf_format(&b, " %s", p->name);
    if (*p->note) buf_text(&b, " ("), add_line(&b, p->note, p->note + strlen(p->note)), buf_text(&b, ")");
    if (p[1].name && strcmp(group, p[1].group)) buf_text(&b, "\n");
  }
  printf("%s\n", b.data);
  return 0;
}

typedef struct { const GuidePage *page; const char *part, *title; int points; } Found;

static int find_words(const char *text, size_t len, const char *word) {
  int count = 0;
  size_t n = strlen(word);
  for (size_t i = 0; i + n <= len; i++)
    if ((unsigned char)(text[i] | 32) == (unsigned char)(word[0] | 32) && (!i || !isalnum((unsigned char)text[i - 1]))) {
      size_t k = 1;
      while (k < n && tolower((unsigned char)text[i + k]) == word[k]) k++;
      if (k == n) count++;
    }
  return count;
}

// Every word must be there, or the start of one. A word in a heading counts more.
static int search(const char *what, const GuidePage *only) {
  enum { SHOWN = 6 };
  Found best[SHOWN] = {0};
  char *copy = text_copy(small(what), strlen(what)), *words[10];
  int count = 0;
  for (char *w = strtok(copy, " ,.?!\"`()"); w && count < 10; w = strtok(NULL, " ,.?!\"`()"))
    if (!strstr(" a an the to of in is how do i for with and ", text_format(" %s ", w))) words[count++] = w;
  if (!count) return list_topics();
  for (const GuidePage *p = guide_pages; p->name; p++) {
    if (only && p != only) continue;
    for (const char *s = p->text; *s;) {
      Buf skip = {0};
      const char *end = add_part(&skip, s, true, true), *line = next_line(s);
      int points = 0, there = 0;
      for (int i = 0; i < count; i++) {
        int in_title = find_words(s, (size_t)(line - s), words[i]) + find_words(p->title, strlen(p->title), words[i]) + find_words(p->name, strlen(p->name), words[i]);
        int in_text = find_words(line, (size_t)(end - line), words[i]);
        there += in_title || in_text;
        points += (in_title ? 12 : 0) + (in_text > 6 ? 6 : in_text);
      }
      if (there == count || (count > 2 && there == count - 1 && (points /= 3))) {
        Found f = {p, s, s[1] == '#' ? text_copy(s + 3, strcspn(s + 3, "\r\n")) : "", points};
        for (int i = 0; i < SHOWN; i++) if (f.points > best[i].points) { Found old = best[i]; best[i] = f; f = old; }
      }
      s = end;
    }
  }
  if (!best[0].page) {
    printf("The guide has nothing about \"%s\". All topics: " LANG " guide\n", what);
    return 1;
  }
  Buf b = {0};
  add_part(&b, best[0].part, only != NULL, false);
  if (!only) printf("From the page `%s`:\n\n", best[0].page->name);
  fputs(b.data, stdout);
  if (only) return 0;
  puts("Also:");
  for (int i = 0; i < SHOWN && best[i].page; i++)
    if (*best[i].title) printf("  " LANG " guide %s \"%s\"\n", best[i].page->name, best[i].title);
    else printf("  " LANG " guide %s\n", best[i].page->name);
  return 0;
}

int guide(int count, char **words) {
  bool whole = count > 1 && !strcmp(words[count - 1], "--all");
  if (whole) count--;
  if (!count) return list_topics();
  const Mistake *m = count == 1 ? mistake_called(words[0]) : NULL;
  if (m) {
    printf(strcmp(m->code, "A128") > 0 ? "%s\n\n" : "%s: ...%s...\n\n", m->code, m->part);
    printf("%s\n\nMore: " LANG " guide %s\n", m->why, m->topic);
    return 0;
  }
  const GuidePage *page = page_called(words[0]);
  if (page && count == 1) return show_page(page, whole), 0;
  Buf all = {0};
  for (int i = page ? 1 : 0; i < count; i++) buf_format(&all, "%s%s", all.len ? " " : "", words[i]);
  return search(all.data, page);
}

// ---------- asaan ai setup ----------

extern const char agents_text[]; // templates/agents.md
#define POINTER "@AGENTS.md\n"   // for a tool that reads its own file, such as Claude Code

static unsigned sum_of(const char *text) { // without the last line, which has this number, and with any line endings
  unsigned h = 2166136261u;
  for (; *text; text++) if (*text != '\r') h = (h ^ (unsigned char)*text) * 16777619u;
  return h;
}

#define MARK "\n<!-- Made by " LANG " ai setup. Remove this line when you change the file: "

static const char *read_small(const char *path) {
  int len = 0;
  const char *problem = NULL, *text = file_exists(path) ? read_from("", path, &len, &problem) : NULL;
  file_tip = NULL;
  return text;
}

// 0: written, 1: it is right already, 2: a person has changed it
static int write_agents(const char *folder) {
  const char *path = text_format("%sAGENTS.md", folder), *old = read_small(path);
  size_t len = strlen(agents_text);
  while (len && agents_text[len - 1] == '\n') len--;
  const char *text = text_format("%.*s\n", (int)len, agents_text);
  Buf b = {0};
  buf_format(&b, "%s" MARK "%08x -->\n", text, sum_of(text));
  if (old) {
    const char *mark = strstr(old, MARK);
    if (!mark) mark = strstr(old, "\r" MARK);
    unsigned sum = 0;
    if (!mark || sscanf(strrchr(mark, ':') + 1, "%8x", &sum) != 1 || sum_of(text_copy(old, (size_t)(mark - old))) != sum) return 2;
    if (sum == sum_of(text)) return 1;
  } else if (file_exists(path)) return 2; // it cannot be read
  if (!replace_file(path, &b)) stop("Cannot write the file ", path);
  return 0;
}

void new_agents(const char *folder) { // for `asaan new`
  Buf b = {0};
  write_agents(folder);
  buf_text(&b, POINTER);
  replace_file(text_format("%sCLAUDE.md", folder), &b);
}

int ai_setup(void) {
  static const char *const told[] = {"Wrote AGENTS.md. AI tools read it, and then know how to write Asaan.", "AGENTS.md is already right.",
    "AGENTS.md is there already, and it is your own. Nothing was changed. Write this line in it:\n\n  This project is written in Asaan. Run `" LANG " guide` before you write code, and `" LANG " check` after each change.\n"};
  int what = write_agents("");
  puts(told[what]);
  if (what == 2) return 1;
  const char *own = read_small("CLAUDE.md");
  if (own && strstr(own, "AGENTS.md")) return 0;
  if (own || file_exists("CLAUDE.md")) return puts("CLAUDE.md is your own, so it was not changed. Add this line to it: @AGENTS.md"), 0;
  Buf b = {0};
  buf_text(&b, POINTER);
  if (!replace_file("CLAUDE.md", &b)) stop("Cannot write the file ", "CLAUDE.md");
  puts("Wrote CLAUDE.md, with one line that points to it.");
  return 0;
}
