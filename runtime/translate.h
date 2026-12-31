// The language of a visitor, for t"Welcome". The program gives the languages of its `translate` parts.
#ifndef AN_TRANSLATE_H
#define AN_TRANSLATE_H

#define AN_LANGUAGE_COOKIE "an-lang"

static const char *const *an_languages; // such as {"ur", "ar"}
static int an_language_count;

static bool an_language_ok(an_view v) {
  bool ok = v.len >= 2 && v.len <= 12;
  for (int64_t i = 0; i < v.len && ok; i++) {
    char c = v.data[i];
    ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (i > 1 && ((c >= '0' && c <= '9') || c == '-'));
  }
  return ok;
}

static an_view an_language_base(an_view v) { // en of en-GB
  const char *mark = v.len ? memchr(v.data, '-', (size_t)v.len) : NULL;
  return (an_view){v.data, mark ? mark - v.data : v.len};
}

// The place of this language, or -1. ur-PK can use ur, and pt can use pt-BR.
static int an_language_find(an_view want) {
  for (int i = 0; i < an_language_count; i++)
    if (an_view_is(want, an_languages[i])) return i;
  for (int i = 0; i < an_language_count; i++)
    if (an_view_same(an_language_base(want), an_language_base(an_view_of(an_languages[i])))) return i;
  return -1;
}

// q=0.8 becomes 800
static int an_language_weight(an_view v) {
  v = an_view_trim(v);
  if (v.len < 3 || (v.data[0] != 'q' && v.data[0] != 'Q') || v.data[1] != '=') return 1000;
  if (v.data[2] == '1') return 1000;
  int weight = 0;
  for (int64_t i = 4, part = 100; i < v.len && part && v.data[i] >= '0' && v.data[i] <= '9'; i++, part /= 10) weight += (v.data[i] - '0') * (int)part;
  return weight;
}

// What the visitor chose with setLanguage, else what the browser asks for, else the text in the code.
static void an_language_choose(an_web_call *c) {
  int chosen = -1, best = 0;
  if (!an_language_count) return;
  an_str *cookie = an_http_cookie(c->request, AN_LANGUAGE_COOKIE);
  bool has_chosen = cookie && an_language_ok(an_str_view(cookie));
  if (has_chosen) chosen = an_language_find(an_str_view(cookie));
  if (cookie) an_release(cookie);
  c->language_chosen = has_chosen;
  an_view rest, part, code;
  if (!has_chosen && an_http_header(c->request, "accept-language", &rest)) {
    while (an_view_next(&rest, ',', &part)) {
      an_view more = part;
      an_view_next(&more, ';', &code);
      code = an_view_trim(code);
      if (!an_language_ok(code)) continue;
      int found = an_language_find(code), weight = more.data ? an_language_weight(more) : 1000;
      if (found < 0 && !an_view_is(an_language_base(code), "en")) continue; // the text in the code is most often English
      if (weight > best) best = weight, chosen = found;
    }
  }
  if (chosen < 0) return;
  c->translated = chosen + 1;
  snprintf(c->language, sizeof c->language, "%s", an_languages[chosen]);
}

// `all` has the text in each language, or NULL. \1A is the place of the first value, \1B of the second.
static an_str *an_translated_in(int language, const char *text, const char *const *all, an_str *const *values) { // 0: as it is in the code
  if (language && all && all[language - 1]) text = all[language - 1];
  int64_t len = 0;
  for (const char *s = text; *s; s++) {
    if (*s == '\1') len += values[*++s - 'A']->len; else len++;
  }
  an_str *out = an_new_text(len);
  char *to = out->data;
  for (const char *s = text; *s; s++) {
    if (*s != '\1') { *to++ = *s; continue; }
    const an_str *v = values[*++s - 'A'];
    if (v->len) memcpy(to, v->data, (size_t)v->len);
    to += v->len;
  }
  return out;
}

static an_str *an_translated(const char *text, const char *const *all, an_str *const *values) {
  return an_translated_in(an_web_now ? an_web_now->translated : 0, text, all, values);
}

// setLanguage("ur") in an api. Scripts can read and change this cookie, because events use it too.
static void an_server_set_language(const an_str *code, int line) {
  if (!an_language_ok(an_str_view(code))) an_stop(line, "setLanguage needs the short code of a language, such as setLanguage(\"ur\")");
  an_http_cookie_rules rules = {.max_age = 365 * 86400, .also_over_http = an_web_cookie_over_http(an_web_now->request), .scripts_can_read = true};
  if (!an_http_set_cookie(an_web_now->response, an_view_of(AN_LANGUAGE_COOKIE), an_str_view(code), &rules)) an_stop(line, "The language could not be saved");
}

#endif
