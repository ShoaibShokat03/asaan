// Part of parser.c: rules of inputs, and what a route says after `allow`.

#include <stdlib.h>

#define RULE_HELP "The rules are: min 3, max 100, length 8, step 5, email, url, phone, letters, digits, date, time, like \"AAA-0000\", one of [\"a\", \"b\"], same as other, check myRule. For example: name: string min 3 max 100. For a file: photo: Upload max 5 mb only \".jpg .png\""

static const char *file_ends(void);
static int parse_seconds(const char *help);

static const char *rule_number(bool *minus, Loc *loc) {
  *minus = take('-');
  Token *t = peek();
  if (t->kind != T_INT && t->kind != T_FLOAT) fatal_at(t->loc, RULE_HELP, "Expected a number, but found %s", describe(t));
  *loc = next()->loc;
  return t->text;
}

static const char *rule_text(const char *after) {
  Token *t = peek();
  const char *s = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  if (!s || !*s || strchr(s, '\n')) fatal_at(t->loc, RULE_HELP, "Expected a text in quotes after `%s`, but found %s", after, describe(t));
  next();
  return s;
}

static const char *rule_day(const char *after, int text, Loc *loc) {
  *loc = peek()->loc;
  const char *s = rule_text(after);
  int64_t len = (int64_t)strlen(s);
  if (text == AN_RULE_DATE ? strcmp(s, "today") && !an_rule_is_date(s, len) : !an_rule_is_time(s, len)) fatal_at(*loc, text == AN_RULE_DATE ? "Write it like: from \"2026-12-31\", or: from \"today\"" : "Write it like: from \"09:00\"", "This is not a %s", text == AN_RULE_DATE ? "date" : "time");
  return s;
}

const char *const text_rules[] = {[AN_RULE_URL] = "url", [AN_RULE_PHONE] = "phone", [AN_RULE_LETTERS] = "letters", [AN_RULE_DIGITS] = "digits", [AN_RULE_LIKE] = "like", [AN_RULE_DATE] = "date", [AN_RULE_TIME] = "time", [AN_RULE_ONE] = "one"};

static int text_rule(const Token *t) {
  for (int i = 1; i <= AN_RULE_ONE; i++) if (is_word(t, text_rules[i])) return i;
  return 0;
}

// title: string min 3 max 100, or email: string email
static Rules *parse_rules(void) {
  Rules r = {.loc = peek()->loc};
  bool any = false;
  for (;; any = true) {
    Token *t = peek();
    bool min = is_word(t, "min"), max = is_word(t, "max"), email = is_word(t, "email"), only = is_word(t, "only"), length = is_word(t, "length"), step = is_word(t, "step"), same = is_word(t, "same"), check = is_word(t, "check"), from = r.text >= AN_RULE_DATE && r.text <= AN_RULE_TIME && is_word(t, "from"), until = r.text >= AN_RULE_DATE && r.text <= AN_RULE_TIME && is_word(t, "until");
    int text = text_rule(t);
    if (text) {
      if (r.text || r.email) fatal_at(t->loc, "Keep one of them.", "A text can have only one of the rules email, url, phone, letters, digits, like, date, time and one of");
      next();
      r.text = text;
      if (text == AN_RULE_LIKE) r.words = rule_text("like");
      if (text != AN_RULE_ONE) continue;
      if (!take_word("of") || !take('[')) fatal_at(t->loc, "Write it like: size: string one of [\"Small\", \"Big\"]", "`one` is not used correctly");
      Buf all = {0};
      do buf_format(&all, "%s%s", all.len ? "\n" : "", rule_text("one of")); while (take(',') && !is(']'));
      expect_token(']', "`,` or `]`", NULL);
      r.words = all.data;
      continue;
    }
    if (check) {
      if (r.check) fatal_at(t->loc, "Call both in one function.", "`check` is written twice");
      next();
      Token *name = expect_name("the name of a function");
      r.check = name->text, r.check_loc = name->loc;
      continue;
    }
    if (length || step || same || from || until) {
      next();
      if (length ? r.min || r.max : step ? r.step != NULL : same ? r.same != NULL : from ? r.from != NULL : r.until != NULL) fatal_at(t->loc, length ? "`length 8` is the same as: min 8 max 8" : NULL, "`%s` is written twice", t->text);
      bool minus = false;
      Loc loc;
      if (length) r.min = r.max = rule_number(&minus, &r.min_loc), r.max_loc = r.min_loc;
      else if (step) r.step = rule_number(&minus, &loc);
      else if (from) r.from = rule_day("from", r.text, &loc);
      else if (until) r.until = rule_day("until", r.text, &loc);
      else {
        if (!take_word("as")) fatal_at(t->loc, "Write it like: again: string same as password", "`same` is not used correctly");
        r.same = expect_name("the name of the other input")->text;
      }
      if (minus || (step && strspn(r.step, "0.") == strlen(r.step))) fatal_at(t->loc, NULL, "`%s` must be more than 0", t->text);
      continue;
    }
    if (!min && !max && !email && !only) break;
    if (email && r.text) fatal_at(t->loc, "Keep one of them.", "A text can have only one of the rules email, url, phone, letters, digits, like, date, time and one of");
    if (min ? r.min != NULL : email ? r.email : only && r.only) fatal_at(t->loc, NULL, "`%s` is written twice", t->text);
    next();
    if (min) r.min = rule_number(&r.min_minus, &r.min_loc);
    else if (max) {
      bool minus;
      Loc loc;
      const char *digits = rule_number(&minus, &loc);
      int unit = is_word(peek(), "mb") ? 1 << 20 : is_word(peek(), "kb") ? 1 << 10 : 0;
      if (unit ? r.max_bytes : r.max != NULL) fatal_at(t->loc, NULL, "`max` is written twice");
      if (!unit) { r.max = digits, r.max_minus = minus, r.max_loc = loc; continue; }
      next();
      int number = strlen(digits) > 4 || minus || strchr(digits, '.') ? 0 : atoi(digits);
      if (number < 1 || (long long)number * unit > 1000LL << 20) fatal_at(loc, NULL, "The size of a file must be a whole number, from 1 kb to 1000 mb");
      r.max_bytes = (long long)number * unit;
    } else if (only) r.only = file_ends();
    else r.email = true;
  }
  if (!any) {
    if (is(T_NAME)) fatal_at(peek()->loc, RULE_HELP, "`%s` is not a rule for an input", peek()->text);
    return NULL;
  }
  Rules *copy = mem(sizeof *copy);
  *copy = r;
  return copy;
}

static const char *web_address(void) {
  static const char *const help = "Write only the start of the address, like: from \"https://shop.example.com\"";
  Token *t = peek();
  const char *s = t->kind == T_STRING && t->part_count == 1 ? t->parts[0].text : NULL;
  if (!s) fatal_at(t->loc, "Write it like: from \"https://shop.example.com\", or: from any", "Expected the address of a website, but found %s", describe(t));
  next();
  const char *host = !strncmp(s, "https://", 8) ? s + 8 : !strncmp(s, "http://", 7) ? s + 7 : "";
  if (!*host) fatal_at(t->loc, help, "This address is not correct");
  for (const char *c = host; *c; c++)
    if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || strchr(".-:", *c))) fatal_at(t->loc, help, "This address is not correct");
  return s;
}

// limit 10 per minute
static void parse_limit(Route *r) {
  static const struct { const char *name; int seconds; } times[] = {{"second", 1}, {"minute", 60}, {"hour", 3600}, {"day", 86400}};
  static const char *const help = "Write it like: limit 10 per minute";
  next();
  Token *t = peek();
  expect_token(T_INT, "a number", help);
  for (const char *c = t->text; *c && r->limit < 1000000; c++) r->limit = r->limit * 10 + (*c - '0');
  if (r->limit < 1 || r->limit > 1000000) fatal_at(t->loc, NULL, "`limit` must be from 1 to 1000000");
  if (!take_word("per")) fatal_at(peek()->loc, help, "Expected `per`, but found %s", describe(peek()));
  for (size_t i = 0; i < sizeof times / sizeof *times; i++)
    if (is_word(peek(), times[i].name)) r->limit_seconds = times[i].seconds;
  if (!r->limit_seconds) fatal_at(peek()->loc, help, "Expected second, minute, hour or day, but found %s", describe(peek()));
  next();
}

static const char *from_of_group(Loc *loc) {
  for (const Group *g = group; g; g = g->outer) if (g->from) return *loc = g->allow.loc, g->from;
  return NULL;
}

// allow public limit 10 per minute from "https://shop.example.com"
static void parse_route_options(Route *r) {
  Loc unused;
  const char *shared = from_of_group(&unused);
  if (shared && !r->fn->is_page) {
    if (is_word(peek(), "from")) fatal_at(peek()->loc, "Remove it here.", "The group already says which websites can use this");
    if (r->fn->needs_user && !r->fn->needs_token) fatal_at(r->fn->allow_loc, "Another website never gets the login of your visitors. Put this part outside the group.", "A group with `from` cannot have a part with a login");
  }
  for (;;) {
    Token *word = peek();
    if (is_word(word, "limit") && !r->limit) parse_limit(r);
    else if (is_word(word, "every") && r->fn->is_page && !r->renew) {
      if (!r->is_fixed) fatal_at(word->loc, "Write: static page. Or remove `every`: a normal page is made for each visit.", "`every` is only for a `static page`");
      next();
      r->renew = parse_seconds("Write it like: static page \"/prices\" () allow public every \"10 minutes\" { }");
    }
    else if (is_word(word, "from") && !r->from) {
      if (r->fn->is_page) fatal_at(word->loc, "Remove it. Everybody can already open a page.", "`from` is only for an `api`");
      if (r->fn->needs_user && !r->fn->needs_token) fatal_at(word->loc, "Another website never gets the login of your visitors. Use `allow public`.", "`from` cannot be used with a login");
      next();
      if (take_word("any")) r->from = "*";
      else {
        Buf all = {0};
        do buf_format(&all, "%s%s", all.len ? " " : "", web_address()); while (take(','));
        r->from = all.data;
      }
      if (shared) fatal_at(word->loc, "Remove it here.", "The group already says which websites can use this");
    } else break;
  }
  if (shared && !r->fn->is_page) r->from = shared;
}

// The result of an api: a type, or `json` for an object that is written at once.
static void parse_answer_type(Route *r) {
  Fn *fn = r->fn;
  Token *t = peek();
  bool is_type = is('[') || (is(T_NAME) && !is_word(t, "fails") && !is_word(t, "allow") && !(group && (is_word(t, "limit") || is_word(t, "from"))));
  if (is_type && fn->is_api) {
    const char *name = is('[') ? "[...]" : t->text;
    fatal_at(t->loc, text_format("Write it like: api %s \"%s\" (...): %s allow public { }", r->method, r->path, name), "The `:` before the result type is missing");
  }
  if (!take(':')) return;
  if (is_word(peek(), "json")) {
    next();
    if (is('?')) fatal_at(peek()->loc, "Remove the `?`.", "`json` can already be `null`");
    fn->gives_json = true;
    fn->result = &type_string;
  } else if (is_word(peek(), "stream") && (is_word(peek_after(), "allow") || is_word(peek_after(), "fails") || peek_after()->kind == '{')) {
    next();
    fn->gives_stream = true; // await send(...)
  } else fn->result = parse_type();
}
