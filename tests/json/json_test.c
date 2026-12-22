// Tests for runtime/json.h. Usage: json_test, or json_test fuzz seconds seed
#include "memory.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#include "../../runtime/json.h"
#include <time.h>

#define NOTHING_LEFT() CHECK(live_blocks == 0 && an_live_texts == 0)

static bool parse(const char *text, int64_t len, const an_json_limits *limits, an_json *v, an_json_error *e) {
  char *at = edge_end() - len;
  memcpy(at, text, (size_t)len);
  return an_json_parse_bytes(at, len, limits, v, e);
}

static bool is(const an_str *s, const char *want, int64_t len) { return s && s->len == len && !memcmp(s->data, want, (size_t)len); }

// Reads `in` and writes it back. It must become `want`.
#define SAME(in, want) back(__LINE__, in, sizeof in - 1, want)
static void back(int line, const char *in, int64_t len, const char *want) {
  an_json v;
  an_json_error e;
  const char *why;
  checks++;
  if (!parse(in, len, NULL, &v, &e)) {
    failures++;
    printf("FAIL line %d: %s at %d:%d\n", line, e.reason, e.line, e.column);
    return;
  }
  an_str *s = an_json_text(&v, &why);
  if (!is(s, want, (int64_t)strlen(want))) failures++, printf("FAIL line %d: got %.*s\n", line, s ? (int)s->len : 0, s ? s->data : "");
  if (s) an_release(s);
  an_json_free(&v);
  NOTHING_LEFT();
}

#define BAD(in, at_line, at_column, part) bad(__LINE__, in, sizeof in - 1, at_line, at_column, part, NULL)
static void bad(int line, const char *in, int64_t len, int at_line, int at_column, const char *part, const an_json_limits *limits) {
  an_json v;
  an_json_error e;
  checks++;
  bool ok = parse(in, len, limits, &v, &e);
  if (ok || e.line != at_line || e.column != at_column || !strstr(e.reason, part)) {
    failures++;
    printf("FAIL line %d: ok=%d %d:%d %s\n", line, ok, e.line, e.column, ok ? "" : e.reason);
  }
  if (ok) an_json_free(&v);
  NOTHING_LEFT();
}

static void test_reading(void) {
  SAME("null", "null");
  SAME(" \t\r\n[ true , false,null ]\n", "[true,false,null]");
  SAME("{}", "{}");
  SAME("[]", "[]");
  SAME("[[],{},[[]]]", "[[],{},[[]]]");
  SAME("{\"b\":1,\"a\":{\"c\":[1,2]},\"\":0}", "{\"b\":1,\"a\":{\"c\":[1,2]},\"\":0}");
  SAME("[9223372036854775807,-9223372036854775808,0,-1]", "[9223372036854775807,-9223372036854775808,0,-1]");
  SAME("[9223372036854775808,-9223372036854775809]", "[9223372036854775808,-9223372036854775809]");
  SAME("[0.1,19.99,-0.0,1e5,1E+2,2.5e-3,123456789012345678901234567890]", "[0.1,19.99,-0.0,1e5,1E+2,2.5e-3,123456789012345678901234567890]");
  SAME("\"\\\"\\\\\\/\\b\\f\\n\\r\\t\"", "\"\\\"\\\\/\\u0008\\u000c\\n\\r\\t\"");
  SAME("\"\\u0041\\u00e9\\u20AC\\uD83D\\ude00\"", "\"A\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80\"");
  SAME("\"\\u0000x\\u007f\"", "\"\\u0000x\\u007f\"");
  SAME("\"\xC3\xA9\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF\"", "\"\xC3\xA9\xF0\x9F\x98\x80\xF4\x8F\xBF\xBF\"");
  SAME("\"</script><!-- & \xE2\x80\xA8\xE2\x80\xA9\xE2\x80\xAA\"", "\"\\u003c/script\\u003e\\u003c!-- \\u0026 \\u2028\\u2029\xE2\x80\xAA\"");
  SAME("{\"</script>\":1}", "{\"\\u003c/script\\u003e\":1}");
}

static void test_mistakes(void) {
  BAD("", 1, 1, "too early");
  BAD("  ", 1, 3, "too early");
  BAD("[1,\n 2,\n  x]", 3, 3, "Expected a value");
  BAD("[1 2]", 1, 4, "`,` or `]`");
  BAD("[1,]", 1, 4, "Expected a value");
  BAD("[,1]", 1, 2, "Expected a value");
  BAD("[1", 1, 3, "too early");
  BAD("{\"a\"}", 1, 5, "`:`");
  BAD("{\"a\":1,}", 1, 8, "name");
  BAD("{a:1}", 1, 2, "name");
  BAD("{'a':1}", 1, 2, "name");
  BAD("{\"a\":1", 1, 7, "too early");
  BAD("{\"a\":1 \"b\":2}", 1, 8, "`,` or `}`");
  BAD("{\"a\":1,\"b\":2,\n\"a\":3}", 2, 1, "already used");
  BAD("{\"a\":1,\"\\u0061\":3}", 1, 8, "already used");
  BAD("1 2", 1, 3, "extra text");
  BAD("[]]", 1, 3, "extra text");
  BAD("// no\n1", 1, 1, "Expected a value");
  BAD("nul", 1, 1, "Expected a value");
  BAD("nullx", 1, 5, "extra text");
  BAD("True", 1, 1, "Expected a value");
  BAD("NaN", 1, 1, "Expected a value");
  BAD("-Infinity", 1, 2, "digit");
  BAD("+1", 1, 1, "Expected a value");
  BAD("01", 1, 1, "extra 0");
  BAD("-01", 1, 2, "extra 0");
  BAD(".5", 1, 1, "Expected a value");
  BAD("1.", 1, 3, "after the point");
  BAD("1.e5", 1, 3, "after the point");
  BAD("1e", 1, 3, "after `e`");
  BAD("1e+", 1, 4, "after `e`");
  BAD("0x10", 1, 2, "extra text");
  BAD("1e999", 1, 1, "too big");
  BAD("\"abc", 1, 5, "closing quote");
  BAD("\"abc\\", 1, 6, "closing quote");
  BAD("\"a\nb\"", 1, 3, "control characters");
  BAD("\"a\0b\"", 1, 3, "control characters");
  BAD("\"\\x41\"", 1, 2, "\\ code");
  BAD("\"\\\0\"", 1, 2, "\\ code");
  BAD("\"\\u12g4\"", 1, 2, "4 digits");
  BAD("\"\\u12", 1, 2, "4 digits");
  BAD("\"\\ud83d\"", 1, 2, "half");
  BAD("\"\\ud83dx\"", 1, 2, "half");
  BAD("\"\\ud83d\\u0041\"", 1, 2, "half");
  BAD("\"\\ude00\\ud83d\"", 1, 2, "half");
  BAD("\"\xC3\xA9\xC3\xA9\xFF\"", 1, 4, "UTF-8"); // columns count characters
  BAD("\"\xC0\x80\"", 1, 2, "UTF-8");
  BAD("\"\xE0\x80\x80\"", 1, 2, "UTF-8");
  BAD("\"\xED\xA0\x80\"", 1, 2, "UTF-8");
  BAD("\"\xF4\x90\x80\x80\"", 1, 2, "UTF-8");
  BAD("\"\xF0\x9F\x98\"", 1, 2, "UTF-8");
  BAD("\"\x80\"", 1, 2, "UTF-8");
  BAD("\"\xE2\x82", 1, 2, "UTF-8");
  BAD("\xEF\xBB\xBF{}", 1, 1, "BOM");
}

static void test_limits(void) {
  static char deep[20000];
  memset(deep, '[', 10000);
  memset(deep + 10000, ']', 10000);
  bad(__LINE__, deep, 20000, 1, 101, "levels", NULL);
  an_json_limits l = {1 << 20, INT_MAX, 1000000};
  bad(__LINE__, deep, 20000, 1, AN_JSON_DEEPEST + 1, "levels", &l);
  an_json v;
  an_json_error e;
  const char *why;
  CHECK(parse(deep + 9000, 2000, &l, &v, &e));
  an_str *s = an_json_text(&v, &why);
  CHECK(is(s, deep + 9000, 2000));
  an_release(s);
  an_json_free(&v);
  l = (an_json_limits){5, 100, 100};
  bad(__LINE__, "[1,22]", 6, 1, 1, "too long", &l);
  l = (an_json_limits){100, 100, 3};
  bad(__LINE__, "[1,2,3]", 7, 1, 6, "too many values", &l);
  CHECK(parse("[1,2]", 5, &l, &v, &e));
  an_json_free(&v);
  static char digits[2000];
  memset(digits, '7', sizeof digits);
  bad(__LINE__, digits, sizeof digits, 1, 1, "too many digits", NULL);
  s = an_from_c("[1,\n?]");
  CHECK(!an_json_parse(s, NULL, &v, &e));
  an_str *m = an_json_error_text(&e);
  CHECK(!strncmp(m->data, "Line 2, column 1: Expected a value", 34));
  an_release(m);
  an_release(s);
  NOTHING_LEFT();
}

static void test_using(void) {
  an_json v;
  an_json_error e;
  int64_t n;
  double x;
  bool b;
  an_str *s = NULL;
  const char in[] = "{\"name\":\"Ali\",\"age\":30,\"price\":19.99,\"ok\":true,\"none\":null,\"big\":18446744073709551616}";
  CHECK(parse(in, sizeof in - 1, NULL, &v, &e));
#define GET(name) an_json_find(&v, name, sizeof name - 1)
  CHECK(an_json_to_text(GET("name"), &s) && is(s, "Ali", 3));
  CHECK(an_json_to_int(GET("age"), &n) && n == 30);
  CHECK(an_json_to_float(GET("age"), &x) && x == 30);
  CHECK(an_json_to_float(GET("price"), &x) && x == 19.99);
  CHECK(!an_json_to_int(GET("price"), &n) && !an_json_to_int(GET("big"), &n) && !an_json_to_int(GET("name"), &n));
  CHECK(an_json_to_bool(GET("ok"), &b) && b && !an_json_to_bool(GET("age"), &b));
  CHECK(GET("none")->kind == AN_JSON_NULL && !GET("nam") && !GET("names") && !GET(""));
  CHECK(!strcmp(an_json_kind_name(GET("age")), "a whole number"));
  an_json_free(&v);
  CHECK(is(s, "Ali", 3)); // the program's own copy stays
  an_release(s);
  NOTHING_LEFT();

  static const struct { const char *in, *out; } decimals[] = {
      {"19.99", "19.99"}, {"0.000000000001", "0.000000000001"}, {"0.0000000000001", NULL}, {"-1.50000000000000000", "-1.5"}, {"1.25e2", "125"},
      {"125e-2", "1.25"}, {"1e-13", NULL}, {"0e-99999999999", "0"}, {"1e40", NULL}, {"100200300.004", "100200300.004"},
      {"1e26", "100000000000000000000000000"}, {"170141183460469231731687303.715884105727", "170141183460469231731687303.715884105727"},
      {"170141183460469231731687303.715884105728", NULL}, {"10", "10"}, {"9223372036854775807", "9223372036854775807"}, {"1e-99999999999999", NULL},
      // The same as text, which is how Asaan writes them.
      {"\"19.99\"", "19.99"}, {"\"-0.5\"", "-0.5"}, {"\"0\"", "0"}, {"\"170141183460469231731687303.715884105727\"", "170141183460469231731687303.715884105727"},
      {"\"\"", NULL}, {"\"-\"", NULL}, {"\".5\"", NULL}, {"\"5.\"", NULL}, {"\"+5\"", NULL}, {"\" 5\"", NULL}, {"\"5 \"", NULL}, {"\"1e2\"", NULL}, {"\"007\"", NULL}, {"\"1.2.3\"", NULL}, {"\"0x10\"", NULL}, {"\"170141183460469231731687303.715884105728\"", NULL}};
  for (size_t i = 0; i < sizeof decimals / sizeof *decimals; i++) {
    an_dec d;
    CHECK(parse(decimals[i].in, (int64_t)strlen(decimals[i].in), NULL, &v, &e));
    bool ok = an_json_to_dec(&v, &d);
    s = ok ? an_text_dec(d) : NULL;
    if (decimals[i].out ? !is(s, decimals[i].out, (int64_t)strlen(decimals[i].out)) : ok) failures++, printf("FAIL decimal %s\n", decimals[i].in);
    checks++;
    if (s) an_release(s);
    an_json_free(&v);
  }

  // Many names, in an order that is bad for simple sorting.
  static char many[400000];
  int len = 0;
  for (int i = 0; i < 20000; i++) len += sprintf(many + len, "%c\"n%d\":%d", i ? ',' : '{', i % 2 ? i : 40000 - i, i);
  many[len++] = '}';
  CHECK(parse(many, len, NULL, &v, &e) && v.count == 20000);
  bool all = true;
  for (int i = 0; i < v.count; i++) {
    const an_json *f = an_json_find(&v, v.fields[i].name->data, v.fields[i].name->len);
    all = all && f && f->kind == AN_JSON_INT && f->whole == i;
  }
  CHECK(all);
  an_json_free(&v);
  NOTHING_LEFT();
}

static void test_writing(void) {
  an_json_out o = {0};
  const char *why;
  an_json_open(&o, '{');
  an_json_put_name(&o, "a", 1);
  an_json_open(&o, '[');
  an_json_put_int(&o, INT64_MIN);
  an_json_put_float(&o, 1.5);
  an_json_put_float(&o, 1e300);
  an_json_put_dec(&o, (an_dec)AN_ONE * 5 / 2);
  an_json_put_bool(&o, false);
  an_json_put_null(&o);
  an_json_close(&o, ']');
  an_json_put_name(&o, "b", 1);
  an_json_open(&o, '{');
  an_json_close(&o, '}');
  an_json_close(&o, '}');
  an_str *s = an_json_done(&o, &why);
  static const char want[] = "{\"a\":[-9223372036854775808,1.5,1e+300,\"2.5\",false,null],\"b\":{}}";
  CHECK(is(s, want, sizeof want - 1));
  if (s) an_release(s);

  an_json_put_float(&o, INFINITY);
  CHECK(!an_json_done(&o, &why) && strstr(why, "infinite"));
  s = an_from_c("a\xFF");
  an_json_put_text(&o, s);
  CHECK(!an_json_done(&o, &why) && strstr(why, "UTF-8"));
  an_release(s);
  NOTHING_LEFT();
}

static const char *const examples[] = {
    "{\"name\":\"Ali\",\"visits\":12,\"tags\":[\"a\",\"\\u00e9\",\"\\uD83D\\uDE00\"],\"price\":19.99,\"more\":{\"x\":null,\"y\":true}}",
    "[1,-2,3.5e10,9223372036854775807,-9223372036854775808,18446744073709551616,0.000001]",
    "{\"a\":{\"b\":{\"c\":[[[{\"d\":[]}]]]}},\"\\n\":\"</script>\",\"\xE2\x80\xA8\":\"\xF0\x9F\x98\x80\"}",
    "[{\"id\":1,\"text\":\"one\"},{\"id\":2,\"text\":\"two\"},{\"id\":3,\"text\":\"three\"}]"};

// Every request for memory fails once. The result must be an error, with nothing left behind.
static void test_no_memory(void) {
  for (size_t k = 0; k < sizeof examples / sizeof *examples; k++) {
    bool ok = false;
    for (long n = 0; !ok && n < 1000; n++) {
      an_json v;
      an_json_error e;
      const char *why = "";
      fail_in = n;
      an_str *s = NULL;
      if (parse(examples[k], (int64_t)strlen(examples[k]), NULL, &v, &e)) {
        s = an_json_text(&v, &why);
        an_json_free(&v);
      } else why = e.reason;
      ok = fail_in >= 0;
      fail_in = -1;
      CHECK(ok ? s != NULL : !s && strstr(why, "memory"));
      if (s) an_release(s);
      NOTHING_LEFT();
    }
    CHECK(ok);
  }
}

static int fuzz(int seconds, uint64_t seed) {
  static const char *const pieces[] = {"{", "}", "[", "]", ",", ":", "\"", "\\", "\\u", "\\uD83D", "\\uDE00", "\\u0000", "null", "true", "-", "0", "1e", "1e308",
                                       ".5", "9223372036854775807", "\"a\":", "\"a\"", "\xC3", "\xE2\x80\xA8", "\xF0\x9F", "\n", " ", "[[[[[[[[", "{\"a\":{\"b\":"};
  random_state = seed;
  time_t end = time(NULL) + seconds;
  long tries = 0, good = 0;
  while (time(NULL) < end) {
    for (int k = 0; k < 500; k++, tries++) {
      static char text[4096];
      const char *from = examples[pick(4)];
      int len = (int)strlen(from);
      memcpy(text, from, (size_t)len);
      len = change(text, len, sizeof text, pieces, sizeof pieces / sizeof *pieces);
      an_json v;
      an_json_error e;
      const char *why;
      if (parse(text, len, NULL, &v, &e)) {
        good++;
        // What we write must read back, and become exactly the same text again.
        an_str *one = an_json_text(&v, &why), *two = NULL;
        an_dec d;
        double x;
        for (int i = 0; v.kind == AN_JSON_LIST && i < v.count; i++) an_json_to_dec(&v.items[i], &d), an_json_to_float(&v.items[i], &x);
        an_json_free(&v);
        if (one && parse(one->data, one->len, NULL, &v, &e)) two = an_json_text(&v, &why), an_json_free(&v);
        bool safe = one && !memchr(one->data, '<', (size_t)one->len);
        if (!two || !an_same(one, two) || !safe) return printf("FAIL fuzz: does not read back. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
        an_release(one);
        an_release(two);
      } else if (!e.reason || e.line < 1 || e.column < 1) return printf("FAIL fuzz: no reason. Seed %llu\n", (unsigned long long)seed), 1;
      if (live_blocks || an_live_texts) return printf("FAIL fuzz: memory left. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
    }
  }
  printf("json fuzz: %ld texts, %ld were valid, no crash\n", tries, good);
  return 0;
}

int main(int argc, char **argv) {
  an_start("json_test.c");
  if (argc == 4 && !strcmp(argv[1], "fuzz")) return fuzz(atoi(argv[2]), strtoull(argv[3], NULL, 10));
  test_reading();
  test_mistakes();
  test_limits();
  test_using();
  test_writing();
  test_no_memory();
  printf("json: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
