// goTo("/shop", tag: ["red"], page: 2) and goTo("/", flash: "Saved"). A part of web.h, after server.h.
//
// What goes with `flash` waits on the server for one visit of one page. The browser gets only a random number, in a
// cookie whose name belongs to that page. So two open tabs do not take it from each other.
#ifndef AN_FLASH_H
#define AN_FLASH_H

#define AN_FLASH_MOST 12000 // letters. It must fit into the note that all copies of a website see

// One value of an address. A list is written as tag=red&tag=blue, and `null` is left out.
static void an_web_put_query(an_buf *b, const char *name, const an_type *t, const void *place, int line) {
  if (an_is_null(t, place)) return;
  const void *in = an_inside(t, place);
  if (t->kind == AN_LIST) {
    const an_list *l = *(an_list *const *)in;
    for (int64_t i = 0; i < l->len; i++) an_web_put_query(b, name, t->item, l->data + (size_t)i * t->item->size, line);
    return;
  }
  an_str *text;
  if (t->kind == AN_TEXT) text = an_keep(*(an_str *const *)in);
  else {
    text = an_value_to_json(t, place, line);
    if (text->len > 1 && *text->data == '"') { // a time, or the name of a choice
      an_str *inner = an_new_text(text->len - 2);
      memcpy(inner->data, text->data + 1, (size_t)inner->len);
      an_release(text);
      text = inner;
    }
  }
  an_put_c(b, memchr(b->data, '?', (size_t)b->len) ? "&" : "?");
  an_str *label = an_from_c(name);
  an_web_put_part(b, label);
  an_put_c(b, "=");
  an_web_put_part(b, text);
  an_release(label);
  an_release(text);
}

static an_str *an_web_address(const an_str *path, int count, const char *const *names, const an_type *const *types, const void *const *places, int line) {
  an_buf b = {0};
  const char *end = path->len ? memchr(path->data, '#', (size_t)path->len) : NULL;
  int64_t len = end ? end - path->data : path->len;
  an_put(&b, path->data, len);
  for (int i = 0; i < count; i++) an_web_put_query(&b, names[i], types[i], places[i], line);
  an_put(&b, path->data + len, path->len - len);
  return an_buf_text(&b);
}

static void an_flash_cookie(char name[32], an_view path) {
  uint32_t h = 2166136261u;
  for (int64_t i = 0; i < path.len; i++) h = (h ^ (unsigned char)path.data[i]) * 16777619u;
  snprintf(name, 32, "asaan_flash_%08x", h);
}

// After an_web_go_to.
static void an_web_go_flash(const an_type *t, const void *place, int line) {
  if (an_is_null(t, place)) return;
  an_str *json = an_value_to_json(t, place, line);
  if (json->len > AN_FLASH_MOST) an_stop(line, "`flash` can keep about 12000 letters. Save the rest in the database, and send its id");
  an_web_now->flash = json;
}

// When the visitor really goes there.
static void an_flash_send(an_web_call *c) {
  unsigned char random[16];
  char name[32];
  an_view rest = an_str_view(c->go_to), path;
  if (!c->flash || !an_random(random, sizeof random)) return;
  an_view_next(&rest, '#', &path);
  rest = path;
  an_view_next(&rest, '?', &path);
  an_str *decoded = an_http_decode(path, false);
  if (!decoded) return;
  an_flash_cookie(name, an_str_view(decoded));
  an_release(decoded);
  an_web_form_note *n = an_web_note_new(random);
  an_owner *visit = an_owner_use(NULL); // this lives longer than the visit
  an_http_pairs_add(&n->sent, an_from_c("flash"), an_copy_text(c->flash));
  an_owner_use(visit);
  an_web_note_done(c, n, name);
}

static bool an_flash_used; // the program has goTo(..., flash: ...)

// NULL: nothing waits for this visitor on this page.
static an_str *an_flash_take(an_web_call *c) {
  char name[32];
  an_view how;
  if (!an_view_is(c->request->method, "GET")) return NULL; // a HEAD is only a question
  if (an_http_header(c->request, "sec-purpose", &how) && an_http_find(how, an_view_of("prefetch"))) return NULL; // nobody sees this page yet
  an_flash_cookie(name, an_str_view(c->request->path));
  an_str *id = an_http_cookie(c->request, name), *text = NULL;
  if (!id) return NULL;
  an_web_form_note *n = an_web_note_find(id);
  if (n) {
    if (n->sent.count) text = an_keep(n->sent.items[0].value);
    an_web_note_free(n);
    free(n);
  }
  an_release(id);
  void *before = an_now->visit;
  an_now->visit = c;
  an_web_put_cookie(name, (int64_t)strlen(name), an_view_of(""), -1);
  an_now->visit = before;
  c->head.personal = true;
  return text;
}

// page "/thanks" (flash order: Order?)
static void an_web_flash(an_web_call *c, const an_type *t, void *place) {
  c->flash_read = true;
  memset(place, 0, t->size);
  an_str *text = an_flash_take(c);
  if (!text) return;
  an_value_from_json(t, text, place, 0);
  an_release(text);
  if (!an_failure) return;
  an_release(an_take_failure()); // it was meant for another kind of page
  memset(place, 0, t->size);
}

// A page without a `flash` input shows a text by itself, before the page.
static void an_flash_show(an_web_call *c, an_buf *b) {
  static const an_type text_type = {.name = "string", .kind = AN_TEXT, .size = sizeof(an_str *)};
  if (!an_flash_used || c->flash_read) return;
  an_str *json = an_flash_take(c), *text = NULL;
  if (!json) return;
  if (json->len && *json->data == '"') an_value_from_json(&text_type, json, &text, 0);
  an_release(json);
  if (an_failure) an_release(an_take_failure()), text = NULL;
  if (!text) return;
  an_put_c(b, "<div class=\"an-flash\"><div class=\"an-alert an-info\" role=\"status\"><span>");
  an_web_escape(b, text->data, text->len);
  an_put_c(b, "</span></div></div>\n");
  an_release(text);
}
#endif
