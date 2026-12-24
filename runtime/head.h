// meta(...) and headLink(...): own lines in the <head> of a page. src/check_head.h allows only safe names,
// which are written in the program. The values can come from anywhere. A part of web.h.
#ifndef AN_HEAD_H
#define AN_HEAD_H

static bool an_head_starts(const char *s, const char *start) { return !strncmp(s, start, strlen(start)); }

// False when the page has this one already, and the layout gives it again: then the page counts.
static bool an_head_new(const char *name) {
  an_site_head *h = &an_web_now->head;
  if (an_web_now->route->special == AN_WEB_LAYOUT && an_site_said(h, name, h->page_names)) return false;
  if (!h->names.len) an_put_c(&h->names, "\n");
  an_put_c(&h->names, name);
  an_put_c(&h->names, "\n");
  return true;
}

// Pictures and pages for other websites need the whole address.
static void an_head_address(an_buf *b, const an_str *s, bool whole) {
  if (whole && s->len && *s->data == '/' && !(s->len > 1 && s->data[1] == '/')) an_put_c(b, an_site_url);
  an_web_escape(b, s->data, s->len);
}

static bool an_head_is_address(const char *name) {
  static const char *const all[] = {"og:image", "og:image:url", "og:image:secure_url", "og:url", "og:video", "og:video:url", "og:video:secure_url", "og:audio", "og:audio:url", "og:audio:secure_url", "twitter:image"};
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (!strcmp(all[i], name)) return true;
  return false;
}

static void an_web_meta(const char *name, const an_str *content) {
  static const char *const properties[] = {"og:", "fb:", "article:", "book:", "profile:", "product:", "music:", "video:"};
  bool property = false, address = an_head_is_address(name);
  if ((address && !an_web_link_ok(content)) || !an_head_new(name)) return;
  for (size_t i = 0; i < sizeof properties / sizeof *properties; i++) property |= an_head_starts(name, properties[i]);
  an_buf *b = &an_web_now->head.own;
  an_put_c(b, property ? "<meta property=\"" : "<meta name=\"");
  an_put_c(b, name);
  an_put_c(b, "\" content=\"");
  an_head_address(b, content, address);
  an_put_c(b, "\">\n");
}

static void an_web_head_link(const char *rel, const an_str *to, const an_str *type, const an_str *language, const an_str *sizes, const an_str *title, const an_str *media) {
  const struct { const char *name; const an_str *value; } more[] = {{"type", type}, {"hreflang", language}, {"sizes", sizes}, {"title", title}, {"media", media}};
  an_buf line = {0}, name = {0};
  if (!an_web_link_ok(to)) return;
  an_put_c(&name, "link ");
  an_put_c(&name, rel);
  an_put_c(&line, "<link rel=\"");
  an_put_c(&line, rel);
  an_put_c(&line, "\" href=\"");
  an_head_address(&line, to, !strcmp(rel, "alternate") || !strcmp(rel, "next") || !strcmp(rel, "prev"));
  an_put_c(&line, "\"");
  for (size_t i = 0; i < sizeof more / sizeof *more; i++) {
    if (!more[i].value) continue;
    an_put_c(&line, " ");
    an_put_c(&line, more[i].name);
    an_put_c(&line, "=\"");
    an_web_escape(&line, more[i].value->data, more[i].value->len);
    an_put_c(&line, "\"");
    if (strcmp(more[i].name, "title")) { // two languages, or two sizes of an icon, are two links
      an_put_c(&name, " ");
      an_web_put_part(&name, more[i].value);
    }
  }
  an_put_c(&line, ">\n");
  an_put(&name, "", 1);
  // The automatic icon goes away as soon as the page has any own icon.
  if (an_head_new(name.data)) {
    if (!strcmp(rel, "icon")) an_put_c(&an_web_now->head.names, "link icon\n");
    an_put(&an_web_now->head.own, line.data, line.len);
  }
  free(line.data);
  free(name.data);
}

#endif
