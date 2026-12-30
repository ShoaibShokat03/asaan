// test "..." (orders: random [Order]) { }: runs the test many times with other values, and looks for the smallest
// values with which it fails. Only in `asaan test`.
//
// Every value is made from a row of numbers. A smaller number gives a simpler value, and a shorter row a shorter list.
// So to make a case smaller, only the row is made smaller, and all types and rules (see an_rules) work by themselves.
#ifndef AN_TRIES_H
#define AN_TRIES_H
#include "values.h"
#include <time.h>

enum { AN_TRY_CASES = 100, AN_TRY_ROW = 20000, AN_TRY_SHRINKS = 2000, AN_TRY_MS = 5000, AN_TRY_VALUES = 20 };

static struct {
  uint64_t *row, *used; // the numbers to use, and those that were asked for
  int count, at;
  uint64_t state;
  bool fresh; // new numbers when the row ends. Else 0
  struct { const char *name; char *text; } values[AN_TRY_VALUES];
  int value_count;
} an_try;

// 0 to `most`
static uint64_t an_try_draw(uint64_t most) {
  uint64_t v = 0;
  if (an_try.at >= AN_TRY_ROW) return 0;
  if (an_try.at < an_try.count) v = an_try.row[an_try.at];
  else if (an_try.fresh) {
    v = an_try.state += 0x9E3779B97F4A7C15;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9;
    v = (v ^ (v >> 27)) * 0x94D049BB133111EB;
    v ^= v >> 31;
  }
  if (most != UINT64_MAX) v %= most + 1;
  return an_try.used[an_try.at++] = v;
}

// A whole number. The first ones are near 0 (or near the number of the rules that is nearest to 0).
static int64_t an_try_whole(int64_t low, int64_t high) {
  int64_t from = low > 0 ? low : high < 0 ? high : 0;
  uint64_t up = (uint64_t)high - (uint64_t)from, down = (uint64_t)from - (uint64_t)low;
  uint64_t how = an_try_draw(9);
  bool minus = down && (!up || an_try_draw(1));
  uint64_t room = minus ? down : up, most = how < 5 ? 10 : how < 8 ? 1000 : room;
  bool is_new = an_try.fresh && an_try.at >= an_try.count && an_try.at < AN_TRY_ROW;
  uint64_t n = an_try_draw(most < room ? most : room);
  if (how == 9 && is_new) n = an_try.used[an_try.at - 1] = room; // the lowest or the highest one
  return (int64_t)(minus ? (uint64_t)from - n : (uint64_t)from + n);
}

// Not the largest `int`: then every sum would stop the program.
#define AN_TRY_BIG 1000000000

static an_dec an_try_part(const an_rules *r, bool only_whole) {
  an_dec low = -(an_dec)AN_TRY_BIG * AN_ONE, high = (an_dec)AN_TRY_BIG * AN_ONE;
  if (r && r->has_min) low = r->min, high = high > low ? high : low + high;
  if (r && r->has_max) {
    high = r->max;
    if (!r->has_min && low > high) low = high - (an_dec)AN_TRY_BIG * AN_ONE;
  }
  if (only_whole) {
    an_dec from = low / AN_ONE, to = high / AN_ONE;
    from += low > 0 && low % AN_ONE, to -= high < 0 && high % AN_ONE;
    if (from < INT64_MIN) from = INT64_MIN;
    if (to > INT64_MAX) to = INT64_MAX;
    return (an_dec)an_try_whole((int64_t)from, (int64_t)to) * AN_ONE;
  }
  an_dec step = AN_ONE / 100;
  while (step > 1 && (high - low) / step < 100) step /= 10;
  an_dec from = low / step + (low > 0 && low % step), to = high / step - (high < 0 && high % step);
  if (from < INT64_MIN) from = INT64_MIN;
  if (to > INT64_MAX) to = INT64_MAX;
  if (!an_try_draw(1) && step == AN_ONE / 100 && high - low >= 2 * AN_ONE) { // a number without a part, when the rules let it
    an_dec whole = (an_dec)an_try_whole((int64_t)(from / 100 + (from > 0 && from % 100)), (int64_t)(to / 100 - (to < 0 && to % 100)));
    return whole * AN_ONE;
  }
  return (an_dec)an_try_whole((int64_t)from, (int64_t)to) * step;
}

static void an_try_words(an_buf *b, const an_rules *r) {
  static const char *const special[] = {" ", "سلام دنیا", "Größe 漢字", "😀", "\"quoted\" 'text'", "a\nb", "<b>x</b>", "0", "null", "-1"};
  int64_t least = r && r->has_min ? (int64_t)(r->min / AN_ONE) + (r->min % AN_ONE > 0) : 0, most = r && r->has_max ? (int64_t)(r->max / AN_ONE) : 300, n = 0;
  if (r && r->email) {
    static const char end[] = "@example.com", tiny[] = "@b.co";
    int64_t ends = most < 14 ? 5 : 12;
    do an_put_c(b, (char[]){(char)('a' + an_try_draw(25)), 0}), n++; while ((n + ends < least || an_try_draw(3)) && n + ends < most && n < 60);
    an_put_c(b, ends == 5 ? tiny : end);
    return;
  }
  if (r && r->text) {
    char one[600];
    an_rule_make(r->text, r->words, r->from, r->until, least, r->has_max ? most : 0, an_try_draw(1000000), one, sizeof one);
    return an_put_c(b, one);
  }
  uint64_t how = an_try_draw(11);
  if (how == 10 && !(r && (r->has_min || r->has_max))) return an_put_c(b, special[an_try_draw(sizeof special / sizeof *special - 1)]);
  if (how == 11 && most < 100000) least = most; // the longest one
  while (n < least || (n < most && an_try_draw(4))) {
    uint64_t letter = an_try_draw(29);
    an_put_c(b, letter < 26 ? (char[]){(char)('a' + letter), 0} : letter == 26 ? "Z" : letter == 27 ? "7" : letter == 28 ? "é" : n ? "-" : "ے"), n++;
  }
  if (least > 0) b->data[0] = b->data[0] == ' ' ? 'a' : b->data[0];
}

static bool an_try_goes_on(const an_type *t) { return t->kind == AN_OBJECT || t->kind == AN_ENUM; }

static void an_try_make(an_json_out *o, const an_type *t, int depth) {
  if (depth > 60) an_stop(0, "`random` cannot make this type, because it goes on without an end");
  if (t->maybe && (depth > 4 || !an_try_draw(3))) return an_json_put_null(o);
  switch (t->kind) {
    case AN_BOOL: return an_json_put_bool(o, an_try_draw(1));
    case AN_INT: {
      an_dec n = an_try_part(t->rules, true) / AN_ONE;
      if (t->small) n = strstr(t->name, "uint") ? (n < 0 ? -n : n) % 128 : n % 128;
      return an_json_put_int(o, (int64_t)n);
    }
    case AN_FLOAT: case AN_DECIMAL: return an_json_put_own(o, an_text_dec(an_try_part(t->rules, false)));
    case AN_TIME: {
      char b[40];
      int64_t days = an_try_whole(-20000, 20000), minutes = (int64_t)an_try_draw(1439);
      int64_t z = days + 20454 + 719468, era = (z >= 0 ? z : z - 146096) / 146097, d = z - era * 146097; // days after 1 January 2026
      int64_t y = (d - d / 1460 + d / 36524 - d / 146096) / 365, left = d - (365 * y + y / 4 - y / 100), m = (5 * left + 2) / 153;
      snprintf(b, sizeof b, "%04d-%02d-%02dT%02d:%02d:00Z", (int)(y + era * 400 + (m >= 10)), (int)(m < 10 ? m + 3 : m - 9), (int)(left - (153 * m + 2) / 5 + 1), (int)(minutes / 60), (int)(minutes % 60));
      an_str *s = an_from_c(b);
      an_json_put_text(o, s);
      return an_release(s);
    }
    case AN_TEXT: {
      an_buf b = {0};
      an_try_words(&b, t->rules);
      an_str *s = an_buf_text(&b);
      an_json_put_text(o, s);
      return an_release(s);
    }
    case AN_LIST:
      an_json_open(o, '[');
      for (int n = 0; depth < 6 && n < 50 && an_try_draw(4); n++) an_try_make(o, t->item, depth + 1);
      return an_json_close(o, ']');
    case AN_MAP: {
      if (t->is_set) {
        an_json_open(o, '[');
        for (int n = 0; depth < 6 && n < 50 && an_try_draw(4); n++) an_try_make(o, t->key, depth + 1);
        return an_json_close(o, ']');
      }
      an_str *keys[20];
      int count = 0;
      an_json_open(o, '{');
      for (int n = 0; depth < 6 && n < 20 && an_try_draw(4); n++) {
        an_buf b = {0};
        const an_type *k = t->key;
        if (k->kind == AN_TEXT) an_try_words(&b, k->rules);
        else if (k->kind == AN_BOOL) an_put_c(&b, an_try_draw(1) ? "true" : "false");
        else if (k->kind == AN_ENUM) an_put_c(&b, k->choices[an_try_draw((uint64_t)k->field_count - 1)].name);
        else {
          char number[30];
          snprintf(number, sizeof number, "%lld", (long long)(an_try_part(k->rules, true) / AN_ONE));
          an_put_c(&b, number);
        }
        an_str *name = an_buf_text(&b);
        bool known = false;
        for (int i = 0; i < count; i++) known |= keys[i]->len == name->len && !memcmp(keys[i]->data, name->data, (size_t)name->len);
        if (known) { an_release(name); continue; }
        keys[count++] = name;
        an_json_put_name(o, name->data, name->len);
        an_try_make(o, t->item, depth + 1);
      }
      while (count) an_release(keys[--count]);
      return an_json_close(o, '}');
    }
    case AN_OBJECT:
      an_json_open(o, '{');
      for (int i = 0; i < t->field_count; i++) if (!t->fields[i].is_private) {
        an_json_put_name(o, t->fields[i].name, (int64_t)strlen(t->fields[i].name));
        an_try_make(o, t->fields[i].type, depth + 1);
      }
      return an_json_close(o, '}');
    case AN_ENUM: {
      int at = (int)an_try_draw((uint64_t)t->field_count - 1);
      for (int i = 0; depth > 5 && i < t->field_count; i++) { // a tree must end some time
        bool goes_on = false;
        for (int k = 0; k < t->choices[i].field_count; k++) goes_on |= an_try_goes_on(t->choices[i].fields[k].type);
        if (!goes_on) { at = i; break; }
      }
      const an_choice *c = &t->choices[at];
      if (t->is_union) return an_try_make(o, c->fields[0].type, depth + 1);
      if (!c->field_count) {
        an_str *s = an_from_c(c->name);
        an_json_put_text(o, s);
        return an_release(s);
      }
      an_json_open(o, '{');
      an_json_put_name(o, c->name, (int64_t)strlen(c->name));
      an_json_open(o, '{');
      for (int i = 0; i < c->field_count; i++) {
        an_json_put_name(o, c->fields[i].name, (int64_t)strlen(c->fields[i].name));
        an_try_make(o, c->fields[i].type, depth + 1);
      }
      an_json_close(o, '}');
      return an_json_close(o, '}');
    }
    default: an_stop(0, "`random` cannot make this type");
  }
}

// orders: random [Order]
static void an_try_value(const an_type *t, const char *name, void *place, int line) {
  an_json_out o = {0};
  const char *reason = "";
  an_try_make(&o, t, 0);
  an_str *text = an_json_done(&o, &reason);
  if (!text) an_stop(line, reason);
  if (an_try.value_count < AN_TRY_VALUES) {
    an_owner *owner = an_owner_use(NULL); // it lives longer than the task of this try
    char *copy = malloc((size_t)text->len + 1);
    an_owner_use(owner);
    if (copy) memcpy(copy, text->data, (size_t)text->len), copy[text->len] = 0;
    an_try.values[an_try.value_count].name = name;
    an_try.values[an_try.value_count++].text = copy;
  }
  an_value_from_json(t, text, place, line);
  an_release(text);
}

typedef void (*an_try_test)(void (*test)(void), void (*before)(void));

// One run. True when the test failed.
static bool an_try_once(void (*test)(void), void (*before)(void), an_try_test run) {
  while (an_try.value_count) free(an_try.values[--an_try.value_count].text);
  an_try.at = 0;
  run(test, before);
  return an_failed_checks > 0;
}

// The numbers that were used are the best row until now.
static void an_try_keep(void) {
  memcpy(an_try.row, an_try.used, (size_t)an_try.at * sizeof *an_try.row);
  an_try.count = an_try.at;
}

static void an_try_smaller(void (*test)(void), void (*before)(void), an_try_test run) {
  int64_t until = (int64_t)GetTickCount64() + AN_TRY_MS;
  uint64_t *best = malloc(AN_TRY_ROW * sizeof *best);
  int tries = 0, count = an_try.count;
  if (!best) return;
  memcpy(best, an_try.row, (size_t)count * sizeof *best);
#define AN_TRY_AGAIN(is_shorter) (tries++, an_try_once(test, before, run) && ((is_shorter) || an_try.at <= count) ? (an_try_keep(), count = an_try.count, memcpy(best, an_try.row, (size_t)count * sizeof *best), true) : false)
#define AN_TRY_TIME (tries < AN_TRY_SHRINKS && (int64_t)GetTickCount64() < until)
  for (bool better = true; better && AN_TRY_TIME;) {
    better = false;
    for (int size = count > 16 ? count / 2 : 8; size; size /= 2) // leave out a part of the row
      for (int from = count - size; from >= 0 && AN_TRY_TIME; from--) {
        if (from + size > count) continue;
        memcpy(an_try.row, best, (size_t)from * sizeof *best);
        memcpy(an_try.row + from, best + from + size, (size_t)(count - from - size) * sizeof *best);
        an_try.count = count - size;
        int was = count;
        if (an_try_once(test, before, run) && an_try.at < was) an_try_keep(), count = an_try.count, memcpy(best, an_try.row, (size_t)count * sizeof *best), better = true;
        tries++;
      }
    for (int i = 0; i < count && AN_TRY_TIME; i++) { // make one number smaller: 0, or the smallest one that still fails
      if (!best[i]) continue;
      uint64_t low = 0, high = best[i];
      memcpy(an_try.row, best, (size_t)count * sizeof *best);
      an_try.count = count;
      an_try.row[i] = 0;
      if (AN_TRY_AGAIN(false)) { better = true; continue; }
      while (high - low > 1 && i < count && AN_TRY_TIME) {
        uint64_t middle = low + (high - low) / 2;
        memcpy(an_try.row, best, (size_t)count * sizeof *best);
        an_try.count = count;
        an_try.row[i] = middle;
        if (AN_TRY_AGAIN(false)) high = middle, better = true;
        else low = middle;
      }
    }
  }
  memcpy(an_try.row, best, (size_t)count * sizeof *best);
  an_try.count = count;
  free(best);
}

static void an_run_tries(const char *name, void (*test)(void), void (*before)(void), an_try_test run) {
  const char *again = getenv("ASAAN_AGAIN");
  uint64_t base = (uint64_t)time(NULL) * 1000 + (uint64_t)GetTickCount64() % 1000;
  int64_t until = (int64_t)GetTickCount64() + AN_TRY_MS;
  int done = 0;
  uint64_t number = 0;
  bool failed = false;
  if (!an_try.row) an_try.row = malloc(AN_TRY_ROW * sizeof *an_try.row), an_try.used = malloc(AN_TRY_ROW * sizeof *an_try.used);
  if (!an_try.row || !an_try.used) an_stop(0, "The computer is out of memory");
  an_test_quiet = true;
  while (!failed && done < (again ? 1 : AN_TRY_CASES) && (done < 2 || (int64_t)GetTickCount64() < until)) {
    number = again ? strtoull(again, NULL, 10) : done ? 1 + (base + (uint64_t)done * 7919) % 999999 : 0; // number 0: all values are empty or 0
    an_try.state = number * 0x2545F4914F6CDD1D;
    an_try.fresh = number > 0;
    an_try.count = 0;
    done++;
    failed = an_try_once(test, before, run);
  }
  an_try.fresh = false;
  if (failed) {
    an_try_keep();
    an_try_smaller(test, before, run);
  }
  an_test_quiet = false;
  if (failed && !an_try_once(test, before, run)) {
    an_failed_checks++;
    printf("  This failed once, but not again with the same values. It may use the clock, `random`, or something that an earlier try left behind.\n");
  }
  if (failed) {
    printf("  The smallest values with which it fails:\n");
    for (int i = 0; i < an_try.value_count; i++) printf("    %s: %.2000s\n", an_try.values[i].name, an_try.values[i].text ? an_try.values[i].text : "?");
    printf("  Try it again: asaan test %s --again %llu\n", an_file, (unsigned long long)number);
  }
  while (an_try.value_count) free(an_try.values[--an_try.value_count].text);
  char title[300];
  snprintf(title, sizeof title, "%.240s, with %d random case%s", name, done, done == 1 ? "" : "s");
  an_test_done(failed ? name : title);
}

#endif
