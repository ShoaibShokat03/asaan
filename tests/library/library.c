// Tries the ready functions with many random values. Built with checks for undefined behaviour.
#include "../../runtime/runtime.h"
#include "../../runtime/library.h"
#include "../../runtime/values.h"
#include "../../runtime/std.h"
#include "../../runtime/library_std.h"

static uint64_t state = 1;
static int pick(int n) {
  state = state * 6364136223846793005u + 1442695040888963407u;
  return (int)((state >> 33) % (uint64_t)n);
}
static int problems;
#define CHECK(x) ((x) ? (void)0 : (void)(problems++, printf("FAIL line %d: %s\n", __LINE__, #x)))

static const an_type ints = {.kind = AN_LIST, .size = sizeof(void *), .item = &(const an_type){.kind = AN_INT, .size = 8}};
static const an_type floats = {.kind = AN_LIST, .size = sizeof(void *), .item = &(const an_type){.kind = AN_FLOAT, .size = 8}};
static const an_type text_item = {.kind = AN_TEXT, .size = sizeof(void *)};
static const an_type texts = {.kind = AN_LIST, .size = sizeof(void *), .item = &text_item};
static const an_type rows = {.kind = AN_LIST, .size = sizeof(void *), .item = &texts};

static an_str *random_text(const char *const *parts, int count, int most) {
  an_buf b = {0};
  for (int n = pick(most + 1); n; n--) an_put_c(&b, parts[pick(count)]);
  return an_buf_text(&b);
}

int main(void) {
  an_file = "library.c";
  static const char *const parts[] = {"a", "b", "Z", " ", ",", "\"", "\n", "é", "ہ", "😀", "\xC2\xA0", "0", "-", "="};
  for (int round = 0; round < 3000; round++) {
    // Sorting: in order, and equal keys keep their order.
    int64_t n = pick(100);
    an_list *l = an_new_list(&ints, 0), *f = an_new_list(&floats, 0), *t = an_new_list(&texts, 0);
    for (int64_t i = 0; i < n; i++) {
      int64_t x = pick(20) - 10;
      double y = pick(3) ? (pick(20) - 10) / 4.0 : -0.0;
      an_str *s = random_text(parts, 3, 12);
      an_list_add(&l, &x), an_list_add(&f, &y), an_list_add(&t, &s);
    }
    an_list *places = an_new_list(&ints, 0);
    for (int64_t i = 0; i < n; i++) an_list_add(&places, &i);
    an_list *keys[] = {l, f, t};
    for (int k = 0; k < 3; k++)
      for (int down = 0; down < 2; down++) {
        an_list *sorted = an_sort(places, keys[k], down, 1);
        const an_type *kind = keys[k]->head.type->item;
        for (int64_t i = 1; i < n; i++) {
          int64_t a = ((int64_t *)sorted->data)[i - 1], b = ((int64_t *)sorted->data)[i];
          int c = an_compare(kind, keys[k]->data + (size_t)a * kind->size, keys[k]->data + (size_t)b * kind->size);
          CHECK(down ? c > 0 || (!c && a < b) : c < 0 || (!c && a < b));
        }
        an_drop(sorted);
      }
    an_list *u = an_unique(t, t);
    for (int64_t i = 0; i < u->len; i++) CHECK(an_list_index(u, u->data + (size_t)i * 8).v == i);
    for (int64_t i = 0; i < n; i++) CHECK(an_list_index(u, t->data + (size_t)i * 8).has);
    an_drop(u), an_drop(places), an_drop(l), an_drop(f), an_drop(t);

    // Text that goes there and back.
    an_str *s = random_text(parts, 14, 10), *line = random_text(parts, 14, 3);
    an_str *a = an_base64_encode(s), *b = an_base64_decode(a, 1), *c = an_url_encode(s), *d = an_url_decode(c, 1);
    CHECK(an_equal(&text_item, &s, &b) && an_equal(&text_item, &s, &d));
    an_release(a), an_release(b), an_release(c), an_release(d);
    an_str *comma = an_from_c(",");
    an_list *row = an_new_list(&texts, 0), *all = an_new_list(&rows, 0);
    bool formula = an_csv_formula(s) || an_csv_formula(line);
    an_list_add(&row, &s), an_list_add(&row, &line), an_list_add(&all, &row);
    a = an_csv_write(all, comma, 1);
    an_list *read = an_csv_read(&rows, a, comma, 1);
    CHECK(read && (formula || an_equal(&rows, &read, &all)));
    an_drop(read);
    an_release(a);

    // Slices never leave the text, and the parts together are the text.
    int64_t at = pick(20), length = an_text_length(s);
    a = an_text_slice(s, 0, (an_maybe_int){true, at}), b = an_text_slice(s, at, (an_maybe_int){0});
    c = an_join(2, (an_str *[]){a, b});
    CHECK(an_equal(&text_item, &s, &c));
    CHECK(an_text_length(a) == (at < length ? at : length));
    an_release(a), an_release(b), an_release(c);
    int64_t edges[] = {INT64_MIN, INT64_MAX, -1, 0};
    for (int i = 0; i < 16; i++) an_release(an_text_slice(s, edges[i / 4], (an_maybe_int){true, edges[i % 4]}));
    an_release(an_pad_start(s, INT64_MIN, comma, 1));
    an_release(an_slug(s)), an_drop(an_lines(&texts, s));
    an_drop(all), an_release(comma);
  }

  // Patterns. Wrong ones stop a program, so here they are only read.
  static const char *const signs[] = {"a", "b", ".", "*", "+", "?", "(", ")", "[", "]", "|", "^", "$", "\\", "{2}", "{1,3}", "{0}", "{", "-", "d", "é"};
  long good = 0;
  for (int round = 0; round < 100000; round++) {
    an_str *text = random_text(signs, 21, 10), *s = random_text(parts, 3, 12);
    an_pattern p = {.at = text->data, .end = text->data + text->len};
    an_p_either(&p);
    if (!p.problem && p.at < p.end) p.problem = "x";
    an_p_add(&p, AN_P_DONE, 0, 0);
    if (!p.problem) {
      good++;
      an_p_run r;
      int64_t start = 0, end = 0;
      an_p_begin(&r, &p);
      if (an_p_find(&r, s, 0, false, &start, &end, 1)) CHECK(start >= 0 && start <= end && end <= s->len);
      an_p_finish(&r);
    }
    free(p.steps), free(p.ranges), an_release(text), an_release(s);
  }
  CHECK(good > 10000);

  // Numbers.
  double numbers[] = {0, -0.0, 5e-324, 1.7976931348623157e308, 0.1, 999.9995, -1e-7, 123456789012345680.0, 1e21};
  for (size_t i = 0; i < sizeof numbers / sizeof *numbers; i++)
    for (int decimals = 0; decimals <= 20; decimals++) {
      an_release(an_format_float(numbers[i], decimals, 1)), an_release(an_percent_float(numbers[i], decimals, 1));
      an_release(an_format_int(i ? INT64_MIN : INT64_MAX, decimals, 1));
      if (i < 8 && i != 3) CHECK(fabs(an_round_float(numbers[i], decimals, 1) - numbers[i]) <= 0.5 * pow(10, -decimals) * 1.0001);
    }

  // Every time can be written and read again, also with a pattern.
  an_str *pattern = an_from_c("EEEE, d MMMM yyyy 'at' hh:mm:ss.SSS a"), *local = an_from_c("local"), *utc = an_from_c("utc");
  for (int round = 0; round < 20000; round++) {
    int64_t t = AN_TIME_FIRST + (int64_t)((double)(AN_TIME_LAST - AN_TIME_FIRST) / 2147483648.0 * pick(2147483647)), back;
    an_str *s = an_time_show(t, pattern, utc, 1);
    back = an_time_parse(s, pattern, utc, 1);
    CHECK(back == t);
    an_release(s);
    an_time_hour(t, local, 1), an_start_of_day(t < AN_TIME_FIRST + AN_TIME_DAY ? t + 2 * AN_TIME_DAY : t, utc, 1);
  }
  int64_t to = 0;
  CHECK(!an_time_add(0, INT64_MIN, AN_TIME_DAY, &to) && !an_time_add(0, INT64_MAX, 1000, &to) && !an_time_add_months(0, INT64_MIN, &to) && !an_time_add_months(0, INT64_MAX, &to));
  an_release(pattern), an_release(local), an_release(utc);

  // Random numbers reach the whole range, and no value is much more likely.
  int seen[6] = {0};
  for (int i = 0; i < 60000; i++) seen[an_random_int(1, 6, 1) - 1]++;
  for (int i = 0; i < 6; i++) CHECK(seen[i] > 9400 && seen[i] < 10600);
  an_random_int(INT64_MIN, INT64_MAX, 1);
  if (problems) return printf("%d problems\n", problems), 1;
  printf("library: all random tests passed\n");
  return 0;
}
