// A screen that calls a `server fn`: sends its inputs to the server, and reads the answer. The server part is in web.h.
// POST <server>/_an/call/<name> with a JSON object. Answer: {"ok":value} or {"fail":{"kind":"public","message":"..."}}.
// Nothing is ever sent twice: only the program knows if that does harm.
#ifndef AN_CALLS_H
#define AN_CALLS_H

typedef struct { const char *name; const an_type *type; } an_call_input;

static const char *an_call_home = ""; // app.server("https://myshop.com")

#define AN_CALL_MS 60000

#ifdef _WIN32
// ---------- The phone in a window on the computer ----------

// The login lives only as long as this program. (malloc): it does not belong to one task.
typedef struct an_call_cookie { struct an_call_cookie *next; size_t name; char text[]; } an_call_cookie; // text: name=value
static an_call_cookie *an_call_cookies;

static bool an_call_starts(const char *text, const char *word) {
  while (*word && an_lower(*text) == *word) text++, word++;
  return !*word;
}

static void an_call_keep_cookie(const an_str *given) { // name=value; Path=/; Max-Age=100
  if (given->len > 8000) return;
  char text[8001]; // a text does not end with a 0
  memcpy(text, given->data, (size_t)given->len), text[given->len] = 0;
  size_t len = strcspn(text, ";"), name = strcspn(text, "=");
  if (!name || name >= len) return;
  bool gone = name + 1 == len;
  for (const char *part = text + len; *part == ';'; part += strcspn(part, ";")) {
    part++;
    part += strspn(part, " ");
    if (an_call_starts(part, "max-age=") && strtoll(part + 8, NULL, 10) <= 0) gone = true;
  }
  for (an_call_cookie **at = &an_call_cookies, *c; (c = *at);)
    if (c->name == name && !memcmp(c->text, text, name)) *at = c->next, (free)(c);
    else at = &c->next;
  if (gone) return;
  an_call_cookie *c = (malloc)(sizeof *c + len + 1);
  if (!c) an_no_memory();
  memcpy(c->text, text, len);
  c->text[len] = 0, c->name = name, c->next = an_call_cookies, an_call_cookies = c;
  if (name >= 13 && !memcmp(text + name - 13, "asaan-session", 13)) an_wins.signed_in = true;
}

// `asaan run` and `asaan dev` start the server too. It writes its address in this file when it is ready.
static bool an_call_place(char *to, size_t size) {
  const wchar_t *file = _wgetenv(L"ASAAN_SERVER_FILE");
  for (int i = 0; file && *file && i < 200; i++) {
    FILE *f = _wfopen(file, L"rb");
    bool ok = f && fgets(to, (int)size, f) && strchr(to, '\n');
    if (f) fclose(f);
    if (ok) return to[strcspn(to, "\n")] = 0, true;
    an_sleep(100);
  }
  snprintf(to, size, "%s", an_call_home);
  return *to;
}

// The status, or 0 when there was no answer.
// `seen`: of a `live` line, see window_live.h. Or NULL.
static int an_call_send(const char *name, const char *seen, const an_str *body, an_str **answer) {
  char place[300], url[1700];
  if (!an_call_place(place, sizeof place)) return 0;
  snprintf(url, sizeof url, "%s/_an/call/%s%s%s", place, name, seen ? "?live=" : "", seen ? seen : "");
  an_http_pairs headers = {0};
  an_http_pairs_add(&headers, an_from_c("content-type"), an_from_c("application/json"));
  an_http_pairs_add(&headers, an_from_c("x-an-home"), an_from_c("app"));
  if (an_call_cookies) {
    an_buf all = {0};
    for (const an_call_cookie *c = an_call_cookies; c; c = c->next) an_put_c(&all, c->text), an_put_c(&all, c->next ? "; " : "");
    an_http_pairs_add(&headers, an_from_c("cookie"), an_buf_text(&all));
  }
  an_fetch_options how = {.method = "POST", .body = an_str_view(body), .headers = &headers, .time_ms = AN_CALL_MS, .redirects = -1};
  an_fetch_answer got;
  an_fetch_error e;
  bool ok = an_fetch(an_view_of(url), &how, &got, &e);
  an_http_pairs_free(&headers);
  if (!ok) return 0;
  int status = got.status;
  for (int i = 0; i < got.headers.count; i++)
    if (an_view_is(an_str_view(got.headers.items[i].name), "set-cookie")) an_call_keep_cookie(got.headers.items[i].value);
  if (an_utf8_ok(got.body.data, got.body.len)) {
    *answer = an_new_text(got.body.len);
    if (got.body.len) memcpy((*answer)->data, got.body.data, (size_t)got.body.len);
  }
  an_fetch_answer_free(&got);
  return status;
}

#else
// ---------- A real phone: Server.java asks, and keeps the login ----------

static int an_call_send(const char *name, const char *seen, const an_str *body, an_str **answer) {
  an_buf place = {0};
  an_put_c(&place, an_call_home), an_put_c(&place, "/_an/call/"), an_put_c(&place, name);
  if (seen) an_put_c(&place, "?live="), an_put_c(&place, seen);
  an_str *address = an_buf_text(&place);
  int status = an_java_ask('H', "", (const an_str *[]){address, body}, 2, AN_CALL_MS + 20000, answer);
  an_release(address);
  return status;
}
#endif

// ---------- One call ----------

// What went wrong, in the words of the server or in ours.
static void an_call_failed(int status, const an_json *fail, int line) {
  static const char *const kinds[] = {"public", "badInput", "signedOut", "notAllowed", "server"};
  const an_json *kind = fail ? an_json_find(fail, "kind", 4) : NULL, *message = fail ? an_json_find(fail, "message", 7) : NULL;
  if (kind && message && kind->kind == AN_JSON_TEXT && message->kind == AN_JSON_TEXT)
    for (int i = 0; i < 5; i++) {
      if (kind->text->len != (int64_t)strlen(kinds[i]) || memcmp(kind->text->data, kinds[i], strlen(kinds[i]))) continue;
      if (!i) an_fail(an_keep(message->text), true, line);
      else an_fail_as(kinds[i], an_keep(message->text), line);
      return;
    }
  if (status == 401) an_fail_as("signedOut", an_from_c("Please sign in first"), line);
  else if (status == 404 || status == 409) an_fail_as("server", an_from_c("The server does not know this. Perhaps the app is old: please update it"), line);
  else if (status >= 400 && status < 500 && status != 408) an_fail_as("badInput", an_from_c("This could not be sent"), line);
  else an_fail_as("network", an_from_c("There was no answer from the server. Check your connection, and see if it worked before you try again"), line);
}

// `place` is empty, and gets the answer. After a mistake it stays empty, and an_failure says why.
static void an_call_server(const char *name, const an_call_input *inputs, const void *const *values, int count, const an_type *result, void *place, int line) {
  an_json_out o = {0};
  const char *reason;
  bool ok = true;
  an_browser_line = line;
  an_json_open(&o, '{');
  for (int i = 0; ok && i < count; i++) {
    an_json_put_name(&o, inputs[i].name, (int64_t)strlen(inputs[i].name));
    ok = an_web_json(&o, inputs[i].type, values[i], 0);
  }
  an_json_close(&o, '}');
  an_browser_line = 0;
  an_str *body = an_json_done(&o, &reason), *answer = NULL;
  if (!ok || !body) {
    if (body) an_release(body);
    an_fail_as("badInput", an_from_c("This cannot be sent: it is too deep, or it leads back to itself"), line);
    return;
  }
  an_win_live *live = an_win_live_now();
  int64_t began = an_net_ms();
  bool waits = live && !live->calls++ && live->had <= 1; // a line with more calls cannot wait for all of them
  char had[sizeof live->seen];
  if (waits) memcpy(had, live->seen, sizeof had);
  int status = an_call_send(name, waits ? had : NULL, body, &answer);
  an_release(body);
  an_json tree;
  an_json_error bad;
  bool read = answer && an_json_parse(answer, NULL, &tree, &bad);
  if (answer) an_release(answer);
  if (live && live->tick->gone) { // the screen is closed, or wants something else now
    if (read) an_json_free(&tree);
    an_fail_as("network", an_from_c("This answer is too old"), line);
    return;
  }
  const an_json *seen = waits && read ? an_json_find(&tree, "seen", 4) : NULL;
  if (waits) {
    bool fits = seen && seen->kind == AN_JSON_TEXT && seen->text->len < (int64_t)sizeof live->seen && !memchr(seen->text->data, '&', (size_t)seen->text->len);
    if (fits) memcpy(live->seen, seen->text->data, (size_t)seen->text->len), live->seen[seen->text->len] = 0;
    else live->seen[0] = 0;
    live->quick = !fits || (!strcmp(had, live->seen) && an_net_ms() - began < 20000);
  }
  const an_json *good = read && status == 200 ? an_json_find(&tree, "ok", 2) : NULL;
  if (!good) an_call_failed(status, read ? an_json_find(&tree, "fail", 4) : NULL, line);
  else if (result) {
    an_browser_line = line;
    ok = an_read_value(result, good, place, NULL, line);
    an_browser_line = 0;
    if (!ok) an_release(an_take_failure()), an_fail_as("server", an_from_c("The answer of the server is not what this app knows. Perhaps the app is old: please update it"), line);
  }
  if (read) an_json_free(&tree);
}
#endif
