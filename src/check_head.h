// Part of check.c: meta(...) and headLink(...), which add own lines to the <head> of a page.
// Their names are written in the program, so a visitor can never choose what a line does.

static const char *head_text(const Node *n) {
  return n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT ? n->items[0]->name : NULL;
}

static bool same_word(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if ((*a >= 'A' && *a <= 'Z' ? *a + 32 : *a) != *b) return false;
  return *a == *b;
}

// Is `word` between the spaces of `all`?
static bool is_one_of(const char *all, const char *word) {
  for (const char *p = all; *p;) {
    size_t n = strcspn(p, " ");
    if (same_word(word, text_copy(p, n))) return true;
    p += n + (p[n] == ' ');
  }
  return false;
}

static void check_meta_name(const Node *n, const char *name, const char *content) {
  static const struct { const char *name, *help; } others[] = {
    {"description", "Write: description(\"Good shoes for children\")"}, {"title", "Write: title(\"Shoes\")"}, {"canonical", "Write: canonical(\"/shoes\")"},
    {"viewport", "Remove it. Asaan writes it by itself."}, {"charset", "Remove it. Asaan writes it by itself."}, {"content-type", "Remove it. Asaan writes it by itself."},
    {"content-language", "Write: language(\"ur\")"}, {"refresh", "To open another page, write: goTo(\"/new\")"}, {"set-cookie", "Write: cookie.set(\"color\", \"blue\")"},
  };
  for (size_t i = 0; i < sizeof others / sizeof *others; i++)
    if (same_word(name, others[i].name)) { error_at(n->loc, others[i].help, "`meta` cannot set `%s`", name); return; }
  if (is_one_of("content-security-policy content-security-policy-report-only referrer x-ua-compatible default-style permissions-policy x-dns-prefetch-control http-equiv", name)) {
    error_at(n->loc, "Remove it. Asaan sends the safe settings of a page by itself.", "`meta` cannot set `%s`, because that changes how safe the page is", name);
    return;
  }
  bool good = *name && strlen(name) <= 100;
  for (const char *p = name; *p; p++) good &= (*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || strchr(":._-", *p) != NULL;
  if (!good) error_at(n->loc, "Write it like: meta(\"author\", \"Sara Khan\")", "This is not a name for `meta`");
  else if (same_word(name, "robots") && content && strstr(content, "noindex")) error_at(n->loc, "Write: noIndex(). Then the page is also not in the sitemap.", "`meta` cannot keep a page out of Google");
}

static void check_link_kind(const Node *n, const char *rel) {
  static const char *const good = "alternate icon apple-touch-icon mask-icon manifest next prev author license me help search preconnect dns-prefetch";
  if (same_word(rel, "stylesheet")) error_at(n->loc, "Write: stylesheet(\"/site.css\")", "`headLink` cannot load a style");
  else if (same_word(rel, "canonical")) error_at(n->loc, "Write: canonical(\"/shoes\")", "`headLink` cannot set the main address of a page");
  else if (!is_one_of(good, rel) || strchr(rel, ' ')) error_at(n->loc, text_format("It can be: %s.", good), "`headLink` cannot have the kind \"%s\"", rel);
  else for (const char *p = rel; *p; p++)
    if (*p >= 'A' && *p <= 'Z') { error_at(n->loc, "Write it with small letters.", "`headLink` cannot have the kind \"%s\"", rel); return; }
}

// False: it is not used correctly.
static bool check_head(Node *n) {
  static const char *const inputs[2][HEAD_LINK_INPUTS] = {{"name", "content"}, {"rel", "to", "type", "language", "sizes", "title", "media"}};
  bool link = n->builtin == B_HEAD_LINK, right = true;
  int most = link ? HEAD_LINK_INPUTS : 2;
  Node **given = mem(sizeof *given * HEAD_LINK_INPUTS);
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    int at = a->name ? 0 : i < 2 ? i : most;
    while (a->name && at < most && strcmp(inputs[link][at], a->name)) at++;
    if (at == most || given[at]) right = false;
    else given[at] = a->value;
  }
  if (!right || !given[0] || !given[1]) return check_args_only(n), false;
  const char *kind = head_text(given[0]);
  for (int i = 0; i < most; i++) {
    if (!given[i]) continue;
    check_needed(given[i], &type_string);
    require(given[i], &type_string);
  }
  if (!kind) error_at(given[0]->loc, link ? "Write it like: headLink(\"alternate\", to: \"/ur\", language: \"ur\")" : "Write it like: meta(\"author\", name)", "The first input of `%s` must be plain text, without values in it", n->name);
  else if (link) check_link_kind(given[0], kind);
  else check_meta_name(given[0], kind, head_text(given[1]));
  n->items = given; // for generate.c
  return true;
}
