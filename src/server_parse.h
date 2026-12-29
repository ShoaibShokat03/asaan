// Part of parser.c: rules of inputs, and what a route says after `allow`.

#include <stdlib.h>

#define RULE_HELP "The rules are: min 3, max 100, email. For example: name: string min 3 max 100. For a file: photo: Upload max 5 mb only \".jpg .png\""

static const char *file_ends(void);
static int parse_seconds(const char *help);

static const char *rule_number(bool *minus, Loc *loc) {
  *minus = take('-');
  Token *t = peek();
  if (t->kind != T_INT && t->kind != T_FLOAT) fatal_at(t->loc, RULE_HELP, "Expected a number, but found %s", describe(t));
  *loc = next()->loc;
  return t->text;
}

// title: string min 3 max 100, or email: string email
static Rules *parse_rules(void) {
  Rules r = {.loc = peek()->loc};
  bool any = false;
  for (;; any = true) {
    Token *t = peek();
    bool min = is_word(t, "min"), max = is_word(t, "max"), email = is_word(t, "email"), only = is_word(t, "only");
    if (!min && !max && !email && !only) break;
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
