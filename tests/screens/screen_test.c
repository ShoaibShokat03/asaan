// Tests screen.h and style.h, and writes a file with results that the tests in node compare with.
// screen_test            the checks
// screen_test write FILE the results of the server: numbers, texts and colors
#include "../json/memory.h"
#include "../../runtime/runtime.h"
#include "../../runtime/screen.h"
#include <math.h>

static FILE *file;

static const char *const attacks[] = {
    "plain", "", "<script>alert(1)</script>", "\"><img src=x onerror=alert(1)>", "' onmouseover='alert(1)", "</script><script>alert(1)</script>", "<!--", "--><b>", "<!--]-->",
    "&lt;b&gt; &amp;", "javascript:alert(1)", " javascript:alert(1)", "java\tscript:alert(1)", "JAVASCRIPT:alert(1)", "data:text/html,<script>alert(1)</script>", "vbscript:x", "//evil.example/x",
    "/\\evil.example", "/\t/evil.example", "/notes/5?a=1&b=2#c", "/", "#part", "https://example.com/?q=\"x\"&y='z'", "HTTPS://Example.com", "http://example.com", "mailto:a@example.com", "https:evil",
    "#b42318", "#FFF", "#ffcc00", "#12345", "red;background:url(https://evil.example)", "#fff;}*{display:none", "expression(alert(1))", "12px", "-1.5rem", "50%", "1e9px", "12px;color:red", "url(x)",
    "\xE2\x80\xA8line\xE2\x80\xA9", "\xC3\xA9t\xC3\xA9 \xF0\x9F\x98\x80 \xD8\xB3\xD9\x84\xD8\xA7\xD9\x85", "a\nb\r\nc\rd\te", "</main></body>", "</title><script>1</script>", "{\"a\":1}", "]]>", "${x}`"};
#define ATTACKS ((int)(sizeof attacks / sizeof *attacks))

// ---------- Writing results ----------

static void line_text(an_json_out *o, const char *s) {
  an_str *t = an_from_c(s);
  an_json_put_text(o, t);
  an_release(t);
}
static void line_start(an_json_out *o, const char *name) {
  *o = (an_json_out){0};
  an_json_open(o, '[');
  line_text(o, name);
}
static void line_end(an_json_out *o) {
  const char *reason;
  an_json_close(o, ']');
  an_str *s = an_json_done(o, &reason);
  if (!s) printf("FAIL: %s\n", reason), exit(1);
  fwrite(s->data, 1, (size_t)s->len, file);
  fputc('\n', file);
  an_release(s);
}
static void put_own(an_json_out *o, an_str *s) { an_json_put_text(o, s); an_release(s); }

static uint64_t big(void) {
  uint64_t n = 0;
  for (int i = 0; i < 4; i++) n = n << 16 | pick(1 << 16); // step by step: C may work out parts in any order
  return n;
}
static int64_t some_int(void) {
  static const int64_t edges[] = {0, 1, -1, 2, -2, 3, 7, 10, 9007199254740991, -9007199254740991, 9007199254740990, 4503599627370496, 94906265, 94906266, -94906267, 1000000000000};
  if (!pick(3)) return edges[pick(16)];
  uint64_t u = big();
  int64_t n = (int64_t)(u >> (11 + pick(53)));
  return pick(2) ? -n : n;
}
static an_dec some_dec(void) {
  an_big n = big();
  n = n << 64 | big();
  n >>= 1 + pick(127);
  switch (pick(8)) {
    case 0: n = ~(an_big)0 >> 1; n -= pick(3); break;
    case 1: n = (an_big)pick(1000) * AN_ONE; break;
    case 2: n = (an_big)pick(1000) * (AN_ONE / 2); break;
    case 3: n = pick(10); break;
    default: break;
  }
  return pick(2) ? -(an_dec)n : (an_dec)n;
}
static double some_float(void) {
  static const double edges[] = {0, 0.1, 0.5, 1.5, 2.5, 1e21, 1e20, 1e-6, 1e-7, 123456789.125, 1e26, 1.7014118346046923e26, 1.7e26, 1e-12, 5e-13, 4.9e-13, 1.5e-12, 5e-324, 1.7976931348623157e308, 9007199254740991.0, 0.30000000000000004};
  double x;
  if (pick(3)) {
    uint64_t bits = big();
    if (pick(2)) bits = (bits & 0x000FFFFFFFFFFFFFu) | (uint64_t)(1023 - 50 + pick(140)) << 52;
    memcpy(&x, &bits, sizeof x);
    if (!isfinite(x)) x = 0.25;
  } else x = edges[pick(21)];
  return pick(2) ? -x : x;
}
static an_str *some_text(void) {
  static const char *const parts[] = {"a", "B", "z", " ", "\t", "\n", "\r", "\v", ",", "ab", "1", "-", ".", "0", "\"", "\\", "\xC3\x9F", "\xC3\xA9", "\xC3\x89", "\xC3\xBF", "\xC4\xB0", "\xC4\xB1", "\xCF\x82", "\xCE\xA3", "\xCF\x83", "\xD0\xAF", "\xD1\x8F",
                                      "\xD1\x91", "\xC5\x81", "\xF0\x9F\x98\x80", "\xEE\x80\x80", "\xEF\xBF\xBD", "\xE1\xBA\x9E", "\xC2\xA0", "\xD5\xB4", "\xCE\xAC", "\xC3\x97", "\xC3\xB7", "\xDF\xBF", "\xC2\xB5"};
  an_buf b = {0};
  an_put(&b, "", 0);
  for (unsigned n = pick(9); n; n--) an_put_c(&b, parts[pick(40)]);
  return an_buf_text(&b);
}
static an_str *some_number_text(void) {
  static const char *const parts[] = {"1", "0", "9", "00", "123456789", "999999999999", ".", "-", "e", "E", "+", "5", " ", "x", "\xC3\xA9", "\xF0\x9F\x98\x80"};
  static const char *const whole[] = {"9007199254740991", "9007199254740992", "-9007199254740991", "170141183460469231731687303.715884105727", "170141183460469231731687303.715884105728", "1.0000000000000", "1.0000000000001", "-0", "-0.0", "1e999", "1e-999", "0.1", "", "-", "1e5", "007.50"};
  if (!pick(3)) return an_from_c(whole[pick(16)]);
  an_buf b = {0};
  an_put(&b, "", 0);
  for (unsigned n = 1 + pick(8); n; n--) an_put_c(&b, parts[pick(pick(4) ? 7 : 16)]);
  return an_buf_text(&b);
}

// Runs a calculation that may stop. `stopped` is read after a jump, so it is volatile.
#define TRY(o, code)                                    \
  do {                                                  \
    if (!__builtin_setjmp(an_test_end)) { code; }       \
    else an_json_put_null(o);                           \
  } while (0)

static __attribute__((noinline)) void int_line(int op, int64_t a, int64_t b) {
  static const char *const names[] = {"addInt", "subInt", "mulInt", "restInt", "div", "divideFloat", "intToDec"};
  an_json_out o;
  line_start(&o, names[op]);
  put_own(&o, an_text_int(a));
  put_own(&o, an_text_int(b));
  TRY(&o, {
    an_str *r = op == 0 ? an_text_int(an_add_int(a, b, 1)) : op == 1 ? an_text_int(an_sub_int(a, b, 1)) : op == 2 ? an_text_int(an_mul_int(a, b, 1)) : op == 3 ? an_text_int(an_rest_int(a, b, 1))
              : op == 4 ? an_text_int(an_div(a, b, 1)) : op == 5 ? an_text_float(an_divide_float((double)a, (double)b, 1)) : an_text_dec(an_int_to_dec(a, 1));
    put_own(&o, r);
  });
  line_end(&o);
}
static __attribute__((noinline)) void dec_line(int op, an_dec a, an_dec b) {
  static const char *const names[] = {"addDec", "subDec", "mulDec", "divideDec", "decToInt", "decToFloat", "compareDec"};
  an_json_out o;
  line_start(&o, names[op]);
  put_own(&o, an_text_dec(a));
  put_own(&o, an_text_dec(b));
  TRY(&o, {
    an_str *r = op == 0 ? an_text_dec(an_add_dec(a, b, 1)) : op == 1 ? an_text_dec(an_sub_dec(a, b, 1)) : op == 2 ? an_text_dec(an_mul_dec(a, b, 1)) : op == 3 ? an_text_dec(an_divide_dec(a, b, 1))
              : op == 4 ? an_text_int(an_dec_to_int(a, 1)) : op == 5 ? an_text_float(an_dec_to_float(a, 1)) : an_text_int((a > b) - (a < b));
    put_own(&o, r);
  });
  line_end(&o);
}
static __attribute__((noinline)) void float_line(int op, double a, double b) {
  static const char *const names[] = {"addFloat", "subFloat", "mulFloat", "divideFloat", "floatToInt", "floatToDec"};
  an_json_out o;
  line_start(&o, names[op]);
  put_own(&o, an_text_float(a));
  put_own(&o, an_text_float(b));
  TRY(&o, {
    an_str *r = op == 0 ? an_text_float(an_add_float(a, b, 1)) : op == 1 ? an_text_float(an_sub_float(a, b, 1)) : op == 2 ? an_text_float(an_mul_float(a, b, 1)) : op == 3 ? an_text_float(an_divide_float(a, b, 1))
              : op == 4 ? an_text_int(an_float_to_int(a, 1)) : an_text_dec(an_float_to_dec(a, 1));
    put_own(&o, r);
  });
  line_end(&o);
}

static const an_type text_type = {.name = "string", .kind = AN_TEXT, .size = sizeof(an_str *)};
static const an_type texts_type = {.name = "[string]", .kind = AN_LIST, .size = sizeof(an_list *), .item = &text_type};

static void text_lines(void) {
  an_json_out o;
  an_str *a = some_text(), *b = some_text(), *c = some_text();
  if (pick(2) && a->len) { // a part that is really there
    an_release(b);
    b = an_from_c(",");
  }
  line_start(&o, "text");
  an_json_put_text(&o, a);
  an_json_put_text(&o, b);
  an_json_put_text(&o, c);
  an_json_put_int(&o, an_text_length(a));
  put_own(&o, an_trim(a));
  put_own(&o, an_change_case(a, true));
  put_own(&o, an_change_case(a, false));
  put_own(&o, an_replace(a, b, c));
  an_list *l = an_split(&texts_type, a, b);
  put_own(&o, an_text_of(&texts_type, &l));
  an_drop(l);
  an_json_put_bool(&o, an_contains(a, b));
  an_json_put_bool(&o, an_starts_with(a, b));
  an_json_put_bool(&o, an_ends_with(a, b));
  an_json_put_int(&o, an_compare(&text_type, (char *)&a, (char *)&b));
  line_end(&o);
  an_release(a);
  an_release(b);
  an_release(c);
  a = some_number_text();
  for (int op = 0; op < 3; op++) {
    static const char *const names[] = {"parseInt", "parseFloat", "parseDec"};
    line_start(&o, names[op]);
    an_json_put_text(&o, a);
    an_str *r = op == 0 ? an_text_int(an_parse_int(a, 1)) : op == 1 ? an_text_float(an_parse_float(a, 1)) : an_text_dec(an_parse_dec(a, 1));
    an_json_put_bool(&o, an_failure == NULL);
    if (an_failure) an_release(r), r = an_take_failure();
    put_own(&o, r);
    line_end(&o);
  }
  an_release(a);
}

static void style_lines(void) {
  an_json_out o;
  char css[AN_STYLE_ROOM];
  static const char *const texts[] = {"start", "center", "end", "stretch", "between", "normal", "medium", "bold", "", "=", "center;", "start=flex-start", "#ggg", "#1234", "constructor"};
  for (size_t i = 0; i < sizeof an_style_words / sizeof *an_style_words; i++) {
    const an_style_word *w = &an_style_words[i];
    if (!strcmp(w->name, "font")) continue; // always known when the program is compiled, so the browser never gets it
    double n = pick(4) ? some_float() : pick(5);
    if (pick(2)) n /= 1e9;
    if (pick(2)) n = pick(4000) / 8.0;
    line_start(&o, "styleNumber");
    line_text(&o, w->name);
    put_own(&o, an_text_float(n));
    an_style_number(css, w, n);
    line_text(&o, css);
    line_end(&o);
    char text[32];
    if (pick(2)) snprintf(text, sizeof text, "%s", texts[pick(15)]);
    else if (pick(4)) snprintf(text, sizeof text, "#%06x", pick(1 << 24));
    else snprintf(text, sizeof text, "#%03X", pick(1 << 12));
    line_start(&o, "styleText");
    line_text(&o, w->name);
    line_text(&o, text);
    an_style_text(css, w, text, (long long)strlen(text));
    line_text(&o, css);
    line_end(&o);
  }
}

static void write_results(const char *path) {
  file = fopen(path, "wb");
  if (!file) printf("FAIL: cannot write %s\n", path), exit(1);
  an_in_test = true;
  random_state = 12345;
  for (int i = 0; i < 150; i++)
    for (int op = 0; op < 7; op++) {
      int64_t a = some_int(), b = some_int();
      int_line(op, a, b);
    }
  for (int i = 0; i < 250; i++)
    for (int op = 0; op < 7; op++) {
      an_dec a = some_dec(), b = some_dec();
      dec_line(op, a, b);
    }
  for (int i = 0; i < 150; i++)
    for (int op = 0; op < 6; op++) {
      double a = some_float(), b = some_float();
      float_line(op, a, b);
    }
  for (int i = 0; i < 200; i++) text_lines();
  for (int i = 0; i < 30; i++) style_lines();
  an_json_out o;
  for (int i = 0; i < ATTACKS; i++) {
    an_bytes g = {0};
    line_start(&o, "safe");
    line_text(&o, attacks[i]);
    an_page_safe(&g, attacks[i], (int64_t)strlen(attacks[i]));
    an_grow_add(&g, "", 1);
    line_text(&o, g.data);
    an_grow_free(&g);
    line_end(&o);
  }
  fclose(file);
  an_in_test = false;
}

// ---------- The checks ----------

static bool has(const char *body, const char *part) { return strstr(body, part) != NULL; }
static char *safe_copy(const char *s, int64_t len) {
  an_bytes g = {0};
  an_page_safe(&g, s, len);
  an_grow_add(&g, "", 1);
  return g.data;
}
#define SAFE(in, len, want) do { char *t = safe_copy(in, len); CHECK(!strcmp(t, want)); free(t); } while (0)

static void check_safe(void) {
  SAFE("<a href=\"x\" id='y'>&", 20, "&lt;a href=&quot;x&quot; id=&#39;y&#39;&gt;&amp;");
  SAFE("a\0b", 3, "a\xEF\xBF\xBD" "b");
  SAFE("\xC3(\xFF<", 4, "\xEF\xBF\xBD(\xEF\xBF\xBD&lt;"); // broken UTF-8 cannot swallow the next letter
  SAFE("\xED\xA0\x80", 3, "\xEF\xBF\xBD\xEF\xBF\xBD\xEF\xBF\xBD");
  SAFE("\r\n", 2, "&#13;\n");
  SAFE("", 0, "");
}

static void check_style(void) {
  char css[AN_STYLE_ROOM], theme[512];
  CHECK(an_style_number(css, an_style_find("padding"), 4) && !strcmp(css, "padding:16px"));
  CHECK(an_style_number(css, an_style_find("gap"), 0.375) && !strcmp(css, "gap:1.5px"));
  CHECK(an_style_number(css, an_style_find("fontSize"), 4) && !strcmp(css, "font-size:1rem"));
  CHECK(an_style_number(css, an_style_find("shadow"), 2) && !strcmp(css, "box-shadow:var(--an-shadow-2)"));
  CHECK(!an_style_number(css, an_style_find("shadow"), 4) && !an_style_number(css, an_style_find("shadow"), 1.5) && !an_style_number(css, an_style_find("padding"), -1));
  CHECK(!an_style_number(css, an_style_find("padding"), NAN) && !an_style_number(css, an_style_find("color"), 1) && !an_style_number(css, an_style_find("padding"), INFINITY));
  CHECK(an_style_text(css, an_style_find("justify"), "between", 7) && !strcmp(css, "justify-content:space-between"));
  CHECK(!an_style_text(css, an_style_find("justify"), "betwee", 6) && !an_style_text(css, an_style_find("color"), "red", 3) && !*css);
  CHECK(an_style_text(css, an_style_find("color"), "#b42318", 7) && !strcmp(css, "color:var(--an-d,#b42318) var(--an-l,#d9918b)"));
  CHECK(an_style_theme(css, an_style_find("background"), "surface") && !strcmp(css, "background-color:var(--t-surface-behind)"));
  CHECK(!an_style_theme(css, an_style_find("color"), "a;b") && !an_style_theme(css, an_style_find("padding"), "surface") && !an_style_find("nothing"));
  CHECK(an_theme_color(theme, "surface", "#ffffff", 7) && has(theme, "--t-surface-behind:var(--an-d,#ffffff) var(--an-l,#1f1f1f)"));
  CHECK(!an_theme_color(theme, "x", "#ff", 3) && !an_theme_color(theme, "a}b", "#ffffff", 7) && !*theme);
  CHECK(an_style_when(css, "<", 600) && !strcmp(css, "not all and (min-width:600px)") && an_style_when(css, "<=", 600) && !strcmp(css, "(max-width:600px)"));
  CHECK(an_style_when(css, ">", 600) && !strcmp(css, "not all and (max-width:600px)") && an_style_when(css, ">=", 600) && !strcmp(css, "(min-width:600px)") && !an_style_when(css, "=", 1) && !an_style_when(css, "<", 1.5));
}

static void check_requests(void) {
  an_http_response r = {0};
  an_str *m = an_from_c("</script> \"x\"");
  an_call_fail(&r, AN_FAIL_PUBLIC, m);
  an_grow_add(&r.body, "", 1);
  CHECK(r.status == 422 && !strcmp(r.body.data, "{\"fail\":{\"kind\":\"public\",\"message\":\"\\u003c/script\\u003e \\\"x\\\"\"}}"));
  an_http_response_free(&r);
  r = (an_http_response){0};
  an_call_fail(&r, AN_FAIL_SERVER, m); // the real reason stays on the server
  an_grow_add(&r.body, "", 1);
  CHECK(r.status == 500 && !strcmp(r.body.data, "{\"fail\":{\"kind\":\"server\",\"message\":\"Something went wrong\"}}"));
  an_http_response_free(&r);
  an_release(m);
}

// Makes each request for memory fail once.
static void check_memory(void) {
  int tries = 0;
  for (long at = 0;; at++, tries++) {
    an_http_response r = {0};
    fail_in = at;
    an_call_fail(&r, AN_FAIL_NOT_ALLOWED, NULL);
    bool reached = fail_in < 0;
    fail_in = -1;
    an_http_response_free(&r);
    if (!reached) break;
  }
  printf("memory: %d places failed on purpose\n", tries);
}

int main(int argc, char **argv) {
  an_start("test.an");
  long before = live_blocks;
  int64_t texts = an_live_texts;
  if (argc == 3 && !strcmp(argv[1], "write")) write_results(argv[2]);
  else {
    check_safe();
    check_style();
    check_requests();
    check_memory();
  }
  CHECK(an_live_texts == texts && live_blocks == before);
  for (int i = 0; i < AN_KINDS; i++) CHECK(!an_live[i]);
  printf("screen: %d checks, %d failed\n", checks, failures);
  return failures > 0;
}
