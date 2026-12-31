// app.start(apiDocs: "/docs"): a page with the apis of the website, where they can also be tried. A part of web.h.
// Each visitor sees only the apis that they can use, and nothing says that there are more. docs.json is OpenAPI 3.1,
// which many other programs can read. The compiler writes docs_js and docs_css only when a program uses this.

static const char *an_docs_js, *an_docs_css;
static char an_docs_path[200]; // "" for none
static bool (*an_docs_who)(an_str **role); // login.h: is somebody signed in, and with which role? NULL without logins
static bool (*an_docs_member)(const char *role); // member.h: is the visitor a member of the company, with this role?

// `role` is that of the account, and `wanted` that of the address. "member admin" is a role in the company of the visitor
static bool an_docs_is(const an_str *role, const char *wanted) {
  if (!wanted) return true;
  if (!strncmp(wanted, "member ", 7)) return an_docs_member && an_docs_member(wanted + 7);
  return role && role->len == (int64_t)strlen(wanted) && !memcmp(role->data, wanted, (size_t)role->len);
}

static void an_docs_run(an_web_call *c);
static const an_web_route an_docs_route = {"GET", an_docs_path, .no_index = true, .run = an_docs_run};

static void an_docs_start(const char *js, const char *css) {
  an_str *path = an_web_setting("API_DOCS");
  if (path && !an_view_is(an_str_view(path), "off")) {
    bool ok = path->len > 1 && path->len < 150 && *path->data == '/';
    for (int64_t i = 0; ok && i < path->len; i++) ok = isalnum((unsigned char)path->data[i]) || strchr("/-_.", path->data[i]);
    if (!ok) an_stop(0, "`apiDocs` must be an address such as \"/docs\", with letters, numbers, / - _ and points");
    snprintf(an_docs_path, sizeof an_docs_path, "%.*s", (int)path->len, path->data);
    an_docs_js = js, an_docs_css = css;
  }
  if (path) an_release(path);
}

// The rest of the address after /docs, or NULL when it is another page.
static const char *an_docs_rest(const an_http_request *r) {
  size_t n = strlen(an_docs_path);
  if (!n || (size_t)r->path->len < n || memcmp(r->path->data, an_docs_path, n)) return NULL;
  static const char *const all[] = {"", "/docs.json", "/docs.js", "/docs.css"};
  for (int i = 0; i < 4; i++) if (an_view_is((an_view){r->path->data + n, r->path->len - (int64_t)n}, all[i])) return all[i];
  return NULL;
}

static void an_docs_input(an_json_out *o, const an_web_input *in) {
  if (in->rules && in->rules->only) an_json_open(o, '{'), an_mcp_word(o, "type", "string"), an_mcp_word(o, "format", "binary"), an_json_close(o, '}');
  else an_mcp_schema(o, in->type, in->rules, 0);
}

static bool an_docs_in_path(const an_web_route *r, const char *name) {
  size_t n = strlen(name);
  for (const char *p = r->path; (p = strchr(p, '{')); p++) if (!strncmp(p + 1, name, n) && !isalnum((unsigned char)p[1 + n]) && p[1 + n] != '_') return true;
  return false;
}

static void an_docs_api(an_json_out *o, const an_web_route *r) {
  bool body = strcmp(r->method, "GET") != 0, files = false, any = false;
  char method[16];
  size_t n = 0;
  for (; r->method[n] && n < sizeof method - 1; n++) method[n] = (char)tolower((unsigned char)r->method[n]);
  method[n] = 0;
  an_mcp_open(o, method, '{');
  an_mcp_open(o, "parameters", '[');
  for (int i = 0; i < r->input_count; i++) {
    const an_web_input *in = &r->inputs[i];
    bool here = an_docs_in_path(r, in->name);
    if (body && !here) { any = true, files |= in->rules && in->rules->only; continue; }
    an_json_open(o, '{');
    an_mcp_word(o, "name", in->name);
    an_mcp_word(o, "in", here ? "path" : "query");
    an_json_put_name(o, "required", 8), an_json_put_bool(o, here || (r->needed >> i & 1));
    an_json_put_name(o, "schema", 6), an_docs_input(o, in);
    an_json_close(o, '}');
  }
  an_json_close(o, ']');
  if (any) {
    an_mcp_open(o, "requestBody", '{');
    an_mcp_open(o, "content", '{');
    an_mcp_open(o, files ? "multipart/form-data" : "application/json", '{');
    an_mcp_open(o, "schema", '{');
    an_mcp_word(o, "type", "object");
    an_mcp_open(o, "properties", '{');
    for (int i = 0; i < r->input_count; i++)
      if (!an_docs_in_path(r, r->inputs[i].name)) an_json_put_name(o, r->inputs[i].name, (int64_t)strlen(r->inputs[i].name)), an_docs_input(o, &r->inputs[i]);
    an_json_close(o, '}');
    an_mcp_open(o, "required", '[');
    for (int i = 0; i < r->input_count; i++)
      if ((r->needed >> i & 1) && !an_docs_in_path(r, r->inputs[i].name)) an_mcp_text(o, an_from_c(r->inputs[i].name));
    an_json_close(o, ']');
    for (int i = 0; i < 4; i++) an_json_close(o, '}');
  }
  an_mcp_open(o, "responses", '{');
  an_mcp_open(o, r->result ? "200" : "default", '{');
  an_mcp_word(o, "description", "The answer");
  if (r->result) {
    an_mcp_open(o, "content", '{');
    an_mcp_open(o, "application/json", '{');
    an_json_put_name(o, "schema", 6), an_mcp_schema(o, r->result, NULL, 0);
    an_json_close(o, '}');
    an_json_close(o, '}');
  }
  an_json_close(o, '}');
  an_json_close(o, '}');
  if (r->needs_user) {
    an_mcp_open(o, "security", '[');
    an_json_open(o, '{');
    an_mcp_open(o, r->by_token ? "token" : "login", '[');
    an_json_close(o, ']');
    an_json_close(o, '}');
    an_json_close(o, ']');
    if (r->role) an_mcp_word(o, "x-role", r->role);
  }
  an_json_close(o, '}');
}

static bool an_docs_shows(const an_web_route *r, bool signed_in, const an_str *role) {
  if (r->is_page || r->special || r->is_call || r->socket || r->hook || r->tool || r->task || !strcmp(r->path, "/ai/-work")) return false;
  return !r->needs_user || (signed_in && an_docs_is(role, r->role));
}

static void an_docs_run(an_web_call *c) {
  const char *rest = an_docs_rest(c->request);
  an_http_response *out = c->response;
  an_http_set_header(out, an_view_of("X-Robots-Tag"), an_view_of("noindex"));
  if (!rest) return;
  if (!strcmp(rest, "/docs.js") || !strcmp(rest, "/docs.css")) {
    bool js = rest[6] == 'j';
    an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-cache"));
    an_http_send(out, 200, js ? "text/javascript; charset=utf-8" : "text/css; charset=utf-8", an_view_of(js ? an_docs_js : an_docs_css));
    return;
  }
  an_str *name = an_web_setting("APP_NAME");
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store")); // it can be different for each visitor
  if (!*rest) {
    an_buf b = {0};
    an_put_c(&b, "<!doctype html>\n<html lang=\"en\">\n<head>\n<meta charset=\"utf-8\">\n<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">\n<title>Apis</title>\n<link rel=\"stylesheet\" href=\"");
    an_put_c(&b, an_docs_path), an_put_c(&b, "/docs.css\">\n<script type=\"module\" src=\"");
    an_put_c(&b, an_docs_path), an_put_c(&b, "/docs.js\"></script>\n</head>\n<body>\n<header>\n<h1>");
    if (name) an_web_escape(&b, name->data, name->len), an_put_c(&b, ": ");
    an_put_c(&b, "apis</h1>\n<p class=\"soft\">You see the apis that you can use now. Trying one is real: it can change data. For other programs: <a href=\"");
    an_put_c(&b, an_docs_path), an_put_c(&b, "/docs.json\">docs.json</a></p>\n<div class=\"top\">\n<label>Find <input id=\"find\" type=\"search\"></label>\n"
      "<label id=\"with-token\" hidden>Your token. It stays in this page and is not saved <input id=\"token\" type=\"password\" autocomplete=\"off\"></label>\n"
      "</div>\n</header>\n<main id=\"apis\"><p aria-busy=\"true\">Loading...</p></main>\n<noscript>This page needs JavaScript.</noscript>\n</body>\n</html>\n");
    an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; img-src 'self'; form-action 'none'; base-uri 'none'; frame-ancestors 'none'"));
    an_http_send(out, 200, "text/html; charset=utf-8", (an_view){b.data, b.len});
    free(b.data);
    if (name) an_release(name);
    return;
  }
  an_str *role = NULL;
  bool signed_in = an_docs_who && an_docs_who(&role);
  an_json_out o = {0};
  an_json_open(&o, '{');
  an_mcp_word(&o, "openapi", "3.1.0");
  an_mcp_open(&o, "info", '{');
  an_json_put_name(&o, "title", 5);
  if (name) an_json_put_text(&o, name); else an_mcp_text(&o, an_from_c("Apis"));
  an_mcp_word(&o, "version", "1");
  an_json_close(&o, '}');
  an_mcp_open(&o, "paths", '{');
  bool token = false, login = false;
  an_mcp_exact = true;
  for (int i = 0; i < an_web_all.count; i++) {
    const an_web_route *r = &an_web_all.routes[i];
    if (!an_docs_shows(r, signed_in, role)) continue;
    bool before = false;
    for (int k = 0; k < i && !before; k++) before = !strcmp(an_web_all.routes[k].path, r->path) && an_docs_shows(&an_web_all.routes[k], signed_in, role);
    if (before) continue; // the same address with another method stands with the first
    an_mcp_open(&o, r->path, '{');
    for (int k = i; k < an_web_all.count; k++) {
      const an_web_route *one = &an_web_all.routes[k];
      if (strcmp(one->path, r->path) || !an_docs_shows(one, signed_in, role)) continue;
      an_docs_api(&o, one);
      token |= one->by_token, login |= one->needs_user && !one->by_token;
    }
    an_json_close(&o, '}');
  }
  an_json_close(&o, '}');
  an_mcp_exact = false;
  if (token || login) {
    an_mcp_open(&o, "components", '{');
    an_mcp_open(&o, "securitySchemes", '{');
    if (token) an_mcp_open(&o, "token", '{'), an_mcp_word(&o, "type", "http"), an_mcp_word(&o, "scheme", "bearer"), an_json_close(&o, '}');
    if (login) an_mcp_open(&o, "login", '{'), an_mcp_word(&o, "type", "apiKey"), an_mcp_word(&o, "in", "cookie"), an_mcp_word(&o, "name", "__Host-asaan-session"), an_json_close(&o, '}');
    an_json_close(&o, '}');
    an_json_close(&o, '}');
  }
  an_json_close(&o, '}');
  const char *reason = NULL;
  an_str *text = an_json_done(&o, &reason);
  if (text) an_http_send(out, 200, "application/json; charset=utf-8", an_str_view(text)), an_release(text);
  if (role) an_release(role);
  if (name) an_release(name);
}
