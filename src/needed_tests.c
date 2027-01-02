// `asaan test` leaves out a test when it passed before and nothing that it can reach has changed. When that is not sure, the test runs.
// Only words are compared, also the ones in texts and notes, so a test can run too often, and never too seldom: a part of the program is
// reached when its name stands in the test, or in another part that is reached.
#include "asaan.h"
#include <stdlib.h>
#include <string.h>

typedef enum { HAS_NAME, FOR_ALL, FOR_NONE } PartUse; // FOR_ALL: a setting. FOR_NONE: a page, and code that no test starts
typedef struct { int from, to; PartUse use; bool unsure, reached, *known; int *next, next_count, next_cap; } Part;
typedef struct Word { const char *text; int len, part, last; struct Word *more; } Word; // last: the last part that has this word in it
enum { PLACES = 1 << 14 };

static Part *parts;
static int part_count, part_cap;
const char *tests_before; // the marks of the tests that passed, one in each line, or NULL: all tests run
int tests_left_out;
static unsigned long long *marks; // of the tests that run now
static int mark_count, mark_cap;

void forget_parts(void) { parts = NULL, part_count = part_cap = 0; } // the memory of an earlier check is gone, as in `asaan dev` and in an editor

void add_top_part(int from, int to) { LIST_ADD(parts, part_count, part_cap, ((Part){.from = from, .to = to})); }

static bool in_word(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' || (c & 0x80); }

// The next word from *at, or a length of 0
static int word_at(int *at, int end) {
  while (*at < end && !in_word(source.text[*at])) ++*at;
  int n = 0;
  while (*at + n < end && in_word(source.text[*at + n])) n++;
  return n;
}

static bool one_of(const char *word, int len, const char *all) { // all: " page api "
  for (const char *at = all; (at = strchr(at, ' ')) && at[1]; at++) if (!strncmp(at + 1, word, (size_t)len) && at[1 + len] == ' ') return true;
  return false;
}

static Word **slot_of(Word **names, const char *word, int len) {
  unsigned h = 2166136261u;
  for (int i = 0; i < len; i++) h = (h ^ (unsigned char)word[i]) * 16777619u;
  return &names[h % PLACES];
}

static bool has_word(int at, int to, const char *word) {
  for (int len; (len = word_at(&at, to)); at += len) if (len == (int)strlen(word) && !memcmp(source.text + at, word, (size_t)len)) return true;
  return false;
}

static Part *part_of(int pos) {
  for (int i = 0; i < part_count; i++) if (parts[i].from <= pos && pos < parts[i].to) return &parts[i];
  return NULL;
}

static void find_names(Word **names) {
  for (int p = 0; p < part_count; p++) {
    Part *part = &parts[p];
    const char *first = source.text + part->from;
    int at = part->from, len = word_at(&at, part->to), head = part->to;
    if (one_of(first, len, " export ")) at += len, len = word_at(&at, part->to);
    const char *kind = source.text + at;
    part->use = one_of(kind, len, " app Ai ai translate db state saved ") ? FOR_ALL : FOR_NONE;
    if (one_of(kind, len, " class interface error ")) for (head = at; head < part->to && source.text[head] != '{'; ) head++; // class Dog is Animal: who reaches Animal reaches Dog
    else head = one_of(kind, len, " import ") && has_word(part->from, part->to, "as") ? part->to : part->from; // import { a as b }: who uses b reaches a
    bool after = false, test = one_of(kind, len, " test ");
    for (at = part->from; !test && (len = word_at(&at, part->to)); at += len) {
      const char *word = source.text + at;
      const bool type = after && source.text[at + len] == '.' && *word >= 'a'; // `string` of: fn string.shout(). Its name is shout
      if ((after && !type) || at < head) {
        Word *name = mem(sizeof *name), **place = slot_of(names, word, len);
        *name = (Word){word, len, p, -1, *place};
        *place = name;
        if (after) part->use = part->use == FOR_ALL ? FOR_ALL : HAS_NAME;
      }
      if (after && source.text[at + len] == '.') continue;
      after = one_of(word, len, " fn get set class interface error enum const type view table event on job task action tool agent step database db ");
    }
  }
}

static void find_ways(Word **names) {
  for (int p = 0; p < part_count; p++) {
    Part *part = &parts[p];
    for (int at = part->from, len; (len = word_at(&at, part->to)); at += len) {
      const char *word = source.text + at;
      // All that is outside the program: files, the internet, the database, the time and random values.
      if (one_of(word, len, " await async use random parallel testData visit unsafe ")) part->unsure = true;
      const bool own = at > part->from + 3 && (word[-1] == '.' || !strncmp(word - 3, "fn ", 3)); // dog.sound(), and fn sound()
      if (source.text[at + len] == '.' || (source.text[at + len] == '(' && !own)) {
        const char *text = text_copy(word, (size_t)len);
        if (is_outside_word(text) && !one_of(word, len, " math base64 url hash csv Json bytes ")) part->unsure = true;
      }
      for (Word *name = *slot_of(names, word, len); name; name = name->more) {
        if (name->last == p || name->part == p || name->len != len || memcmp(name->text, word, (size_t)len)) continue;
        name->last = p;
        LIST_ADD(part->next, part->next_count, part->next_cap, name->part);
      }
    }
  }
}

static bool mark_of(Part *test, unsigned long long *mark) {
  int *todo = NULL, cap = 0;
  int count = 0;
  for (int i = 0; i < part_count; i++) parts[i].reached = false;
  for (int i = 0; i < part_count; i++) if (parts[i].use == FOR_ALL || &parts[i] == test) { parts[i].reached = true; LIST_ADD(todo, count, cap, i); }
  bool sure = true;
  for (int i = 0; i < count; i++) {
    const Part *part = &parts[todo[i]];
    if (part->use != FOR_ALL || part == test) sure &= !part->unsure;
    for (int k = 0; k < part->next_count; k++)
      if (!parts[part->next[k]].reached) { parts[part->next[k]].reached = true; LIST_ADD(todo, count, cap, part->next[k]); }
  }
  for (int i = 0; i < part_count; i++) if (parts[i].reached) *mark = text_mark(parts[i].from, parts[i].to, *mark + (unsigned)(&parts[i] == test));
  return sure;
}

void leave_out_tests(Program *p) {
  marks = NULL, tests_left_out = mark_count = mark_cap = 0;
  Word **names = mem(sizeof *names * PLACES);
  find_names(names);
  find_ways(names);
  int kept = 0;
  unsigned long long *own = mem(sizeof *own * (size_t)(p->test_count + 1)); // of the ones that run
  for (int i = 0; i < p->test_count; i++) {
    Part *part = part_of(p->tests[i]->loc.pos);
    unsigned long long mark = strlen(LANG_VERSION);
    bool sure = part && !p->library_count && !p->tests[i]->is_random && mark_of(part, &mark);
    if (!sure) mark = 0;
    if (sure && tests_before && strstr(tests_before, text_format("%016llx\n", mark))) { tests_left_out++; LIST_ADD(marks, mark_count, mark_cap, mark); continue; }
    own[kept] = mark;
    p->tests[kept++] = p->tests[i];
  }
  p->test_count = kept;
  // First the ones that were left out, and then the ones that run, in their order
  for (int i = 0; i < kept; i++) LIST_ADD(marks, mark_count, mark_cap, own[i]);
}

// passed: one letter for each test that did run, 1 or 0
const char *tests_to_keep(const char *passed) {
  Buf b = {0};
  bool whole = (int)strlen(passed) == mark_count - tests_left_out;
  for (int i = 0; i < mark_count; i++) if (marks[i] && (i < tests_left_out || (whole && passed[i - tests_left_out] == '1'))) buf_format(&b, "%016llx\n", marks[i]);
  return b.data ? b.data : "";
}
