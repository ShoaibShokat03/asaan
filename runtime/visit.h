// visit("/shop") in a test: one visit of this website, without a network. A part of web.h.
//
// It goes the same way as a real visit: the address, the rules of `allow`, the form, the layout. Cookies stay for the
// whole test, so a test can sign in like a person. Like a browser, it goes on after a `goTo`.
#ifndef AN_VISIT_H
#define AN_VISIT_H

typedef struct {
  const an_str *path, *method; // NULL: GET, or POST when something is sent
  const an_map *form;          // or NULL
  const an_str *json, *token;  // or NULL
  an_head *user;               // or NULL
  const an_str *yes;           // or NULL. For an action, see ai.h
} an_visit_how;

static an_http_pairs an_visit_cookies;
static bool an_visit_ready;
static void (*an_visit_sign_in)(an_head *user, an_str *go_to); // set when the program has logins

static void an_visit_new(void) { // before each test
  an_http_pairs_free(&an_visit_cookies);
  an_visit_cookies = (an_http_pairs){0};
}

static void an_visit_end(void) {
  an_visit_new();
  if (an_visit_ready) an_web_setup_end();
}

static void an_visit_keep_cookies(const an_http_response *out) {
  for (int i = 0; i < out->headers.count; i++) {
    if (!an_view_is(an_str_view(out->headers.items[i].name), "set-cookie")) continue;
    an_view rest = an_str_view(out->headers.items[i].value), pair, name;
    bool gone = an_http_find(rest, an_view_of("Max-Age=0"));
    an_view_next(&rest, ';', &pair);
    an_view_next(&pair, '=', &name);
    int kept = 0;
    for (int k = 0; k < an_visit_cookies.count; k++) {
      an_http_pair p = an_visit_cookies.items[k];
      if (an_view_same(an_str_view(p.name), name)) an_release(p.name), an_release(p.value);
      else an_visit_cookies.items[kept++] = p;
    }
    an_visit_cookies.count = kept;
    if (gone) continue;
    an_owner *test = an_owner_use(NULL); // they stay after this visit
    an_str *n = an_new_text(name.len), *v = an_new_text(pair.len);
    memcpy(n->data, name.data, (size_t)name.len);
    memcpy(v->data, pair.data, (size_t)pair.len);
    an_http_pairs_add(&an_visit_cookies, n, v);
    an_owner_use(test);
  }
}

static void an_visit_put(an_buf *b, const char *name, const an_str *value) {
  an_put_c(b, name);
  for (int64_t i = 0; i < value->len; i++) if ((unsigned char)value->data[i] >= 0x20) an_put(b, &value->data[i], 1);
  an_put_c(b, "\r\n");
}

// The words that a person sees: no tags, no code, and one space between them.
static an_str *an_visit_words(const char *s, int64_t len) {
  static const char *const inside = " a abbr b bdi code em i mark s small span strong sub sup u wbr ", *const hidden = " head script style template ";
  static const struct { const char *code; char letter; } letters[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&#39;", '\''}, {"&nbsp;", ' '}, {"&#13;", ' '}};
  an_buf b = {0};
  bool space = false;
  for (int64_t i = 0; i < len;) {
    if (s[i] == '<') {
      if (len - i >= 4 && !memcmp(s + i, "<!--", 4)) {
        const char *end = strstr(s + i, "-->");
        i = end ? end + 3 - s : len;
        continue;
      }
      if (i + 1 < len && s[i + 1] == '!') { // <!doctype html>
        while (i < len && s[i] != '>') i++;
        i++;
        continue;
      }
      char name[24] = " ";
      int n = 1;
      int64_t at = i + 1;
      bool close = at < len && s[at] == '/';
      for (at += close; at < len && n < 20 && (isalnum((unsigned char)s[at])); at++) name[n++] = an_lower(s[at]);
      name[n++] = ' ', name[n] = 0;
      if (n < 3) { an_put(&b, s + i++, 1); continue; } // only a sign
      if (!strstr(inside, name)) space = true;
      for (char quote = 0; at < len && (quote || s[at] != '>'); at++) quote = quote ? (s[at] == quote ? 0 : quote) : s[at] == '"' || s[at] == '\'' ? s[at] : 0;
      i = at < len ? at + 1 : len;
      if (close || !strstr(hidden, name)) continue;
      char end[24];
      snprintf(end, sizeof end, "</%.*s", n - 2, name + 1);
      const char *next = strstr(s + i, end);
      i = next ? next - s : len;
      continue;
    }
    if (s[i] == ' ' || (s[i] >= '\t' && s[i] <= '\r')) { space = true, i++; continue; }
    if (space && b.len) an_put_c(&b, " ");
    space = false;
    bool found = false;
    for (size_t k = 0; s[i] == '&' && k < sizeof letters / sizeof *letters && !found; k++) {
      size_t n = strlen(letters[k].code);
      if ((int64_t)n <= len - i && !memcmp(s + i, letters[k].code, n)) an_put(&b, &letters[k].letter, 1), i += (int64_t)n, found = true;
    }
    if (!found) an_put(&b, s + i++, 1);
  }
  return an_buf_text(&b);
}

static an_str *an_visit_bytes(an_view v) {
  an_str *s = an_new_text(v.len);
  if (v.len) memcpy(s->data, v.data, (size_t)v.len);
  return s;
}

static void an_web_visit(const an_visit_how *v, int64_t *status, an_str **text, an_str **html, an_str **path, int line) {
  static const an_http_limits limits = {.max_line = 65536, .max_headers = 100, .max_header_bytes = 262144, .max_body = INT64_MAX / 4};
  if (!an_visit_ready) an_web_setup_start(), an_site_start(), an_visit_ready = true;
  if (an_now->visit) an_stop(line, "`visit` can only be used in a test");
  bool sends = v->form || v->json;
  an_str *to = an_visit_bytes(an_str_view(v->path)), *method = v->method ? an_visit_bytes(an_str_view(v->method)) : an_from_c(sends ? "POST" : "GET");
  for (int turn = 0;; turn++) {
    if (!to->len || *to->data != '/') an_stop(line, "An address for `visit` starts with /, such as \"/shop\"");
    an_buf b = {0}, body = {0};
    if (v->form && !turn) {
      const an_map *m = v->form;
      for (int64_t i = 0; i < m->used; i++) {
        if (!m->hashes[i]) continue;
        if (body.len) an_put_c(&body, "&");
        an_web_put_part(&body, m->keys[i].s);
        an_put_c(&body, "=");
        an_web_put_part(&body, *(an_str **)(m->values + (size_t)i * sizeof(an_str *)));
      }
    } else if (v->json && !turn) an_put(&body, v->json->data, v->json->len);
    an_put(&b, method->data, method->len);
    an_put_c(&b, " ");
    for (int64_t i = 0; i < to->len && to->data[i] != '#'; i++) { // letters that an address cannot have
      unsigned char c = (unsigned char)to->data[i];
      char code[4];
      snprintf(code, sizeof code, c <= 0x20 || c >= 0x7F || strchr("\"<>\\`{}|^", c) ? "%%%02X" : "%c", c);
      an_put_c(&b, code);
    }
    an_put_c(&b, " HTTP/1.1\r\nHost: localhost\r\nOrigin: http://localhost\r\n");
    an_put_c(&b, v->json && !turn ? "Accept: application/json\r\n" : "Accept: text/html\r\n");
    if (v->token) an_visit_put(&b, "Authorization: Bearer ", v->token);
    if (v->yes) an_visit_put(&b, "Asaan-Yes: ", v->yes);
    if (sends && !turn) {
      char size[80];
      snprintf(size, sizeof size, "Content-Length: %lld\r\nContent-Type: ", (long long)body.len);
      an_put_c(&b, size);
      an_put_c(&b, v->json ? "application/json\r\n" : "application/x-www-form-urlencoded\r\n");
    }
    size_t cookies = (size_t)b.len;
    if (v->user && !turn) { // a new visitor, who is signed in already
      an_visit_new();
      if (!an_visit_sign_in) an_stop(line, "This program has no logins");
    }
    for (int pass = v->user && !turn ? 0 : 1; pass < 2; pass++) { // first only signs in
      b.len = (int64_t)cookies;
      for (int i = 0; i < an_visit_cookies.count; i++) {
        an_put_c(&b, i ? "; " : "Cookie: ");
        an_put(&b, an_visit_cookies.items[i].name->data, an_visit_cookies.items[i].name->len);
        an_put_c(&b, "=");
        an_put(&b, an_visit_cookies.items[i].value->data, an_visit_cookies.items[i].value->len);
      }
      if (an_visit_cookies.count) an_put_c(&b, "\r\n");
      an_put_c(&b, "\r\n");
      an_put(&b, body.len ? body.data : "", body.len);
      an_http_parser p;
      an_http_parser_start(&p, &limits);
      an_http_feed(&p, b.data, b.len);
      if (p.state != AN_HTTP_DONE) an_stop(line, p.reason ? p.reason : "`visit` cannot use this address or method");
      an_http_request r = an_http_request_of(&p, "127.0.0.1");
      an_http_response out = {0};
      if (!pass) {
        char allowed[200];
        an_web_call c = an_web_find(&r, &an_web_all, allowed);
        c.response = &out;
        an_now->visit = &c;
        an_visit_sign_in(v->user, NULL);
        an_now->visit = NULL;
        an_web_free(&c);
        an_visit_keep_cookies(&out);
        an_http_response_free(&out);
        an_http_parser_free(&p);
        if (!an_failure) continue;
        free(b.data), free(body.data), an_release(to), an_release(method);
        return;
      }
      char allowed[200];
      an_web_call find = an_web_find(&r, &an_web_all, allowed);
      bool open = find.route && (find.route->is_stream || find.route->socket);
      an_web_free(&find);
      if (open) an_stop(line, "`visit` cannot open an address that stays open");
      an_web_testing = true;
      an_web_handle(&r, &out, &an_web_all);
      an_web_testing = false;
      an_visit_keep_cookies(&out);
      *status = out.status ? out.status : 200;
      an_str *next = NULL;
      const char *type = "";
      for (int i = 0; i < out.headers.count; i++) {
        if (an_view_is(an_str_view(out.headers.items[i].name), "location") && *status >= 300 && *status < 400) next = an_keep(out.headers.items[i].value);
        if (an_view_is(an_str_view(out.headers.items[i].name), "content-type")) type = out.headers.items[i].value->data;
      }
      if (!next || turn == 10) {
        *html = an_visit_bytes((an_view){out.body.data ? out.body.data : "", out.body.len});
        *text = strstr(type, "text/html") ? an_visit_words((*html)->data, (*html)->len) : an_keep(*html);
        *path = to;
        to = NULL;
        if (next) an_release(next);
        next = NULL;
      }
      an_http_response_free(&out);
      an_http_parser_free(&p);
      if (to) an_release(to);
      to = next;
    }
    free(b.data);
    free(body.data);
    an_release(method);
    if (!to) return;
    method = an_from_c("GET");
  }
}
#endif
