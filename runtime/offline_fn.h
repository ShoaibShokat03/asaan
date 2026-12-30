// offline fn save(note: Note) fails allow user { }: a `server fn` whose change the browser keeps when there is no internet.
// The change can come twice, hours later, and after somebody else changed the same row. So everything is one transaction:
// first the number of the change goes into asaan_webhooks, which is the list of messages that came, then the row is compared
// with the one that the visitor saw, and then the program runs. If one of them fails, nothing is saved. A part of web.h.
#ifndef AN_OFFLINE_FN_H
#define AN_OFFLINE_FN_H

static void an_web_answer(an_web_call *c, const an_type *t, const void *place);

#define AN_OFFLINE_KEEP (40 * 86400000LL) // browser.js does not send a change that is older than 30 days

static int64_t (*an_web_who)(void); // who is signed in, set by login.h

// A name for the visitor that says nothing: the changes of one person must not be sent for another one.
static void an_offline_who(const an_web_call *c, char out[33]) {
  void *before = an_now->visit;
  an_now->visit = (an_web_call *)c; // the page is written after its code has run
  int64_t user = an_web_who ? an_web_who() : 0;
  an_now->visit = before;
  unsigned char hash[AN_HASH];
  char text[60];
  out[0] = 0;
  if (!user) return;
  int n = snprintf(text, sizeof text, "asaan offline %lld", (long long)user);
  if (an_sha256(text, (size_t)n, hash)) for (int i = 0; i < 16; i++) snprintf(out + 2 * i, 3, "%02x", hash[i]);
}

static const an_json *an_offline_part(const an_web_call *c, const char *name) {
  const an_json *all = c->has_json ? an_json_find(&c->json, "an-offline", 10) : NULL;
  return all && all->kind == AN_JSON_OBJECT ? an_json_find(all, name, (int64_t)strlen(name)) : NULL;
}

// Before the program runs. False: it must not run, because it did already, or because something is wrong.
// After true, a transaction is open. `an_offline_close` ends it.
static bool an_offline_open(an_web_call *c, bool for_user, int line) {
  const an_json *id = an_offline_part(c, "id"), *who = an_offline_part(c, "who");
  if (!id) return an_data_begin(&an_db_main, line), !an_failure; // from a form or an app, which do not send anything twice
  if (id->kind != AN_JSON_TEXT || id->text->len < 16 || id->text->len > 64) return an_web_refuse(c, 400, "This change has no number"), false;
  char now[33];
  an_offline_who(c, now);
  if (for_user && (!who || who->kind != AN_JSON_TEXT || !an_view_is(an_str_view(who->text), now))) return an_web_refuse(c, 401, "Another person made this change"), false;
  static int64_t cleaned;
  unsigned char hash[AN_HASH];
  char hex[2 * AN_HASH + 1];
  int64_t time = an_data_now(AN_DB_INT).i;
  an_db_error e = {0};
  if (time - cleaned > 3600000) {
    cleaned = time;
    an_db_value old = an_db_int(time);
    if (!an_data_do(NULL, NULL, &e, "delete from asaan_webhooks where ends_at < {}", &old)) an_db_error_free(&e);
  }
  an_buf b = {0};
  an_put_c(&b, "offline\n"), an_put_c(&b, c->route->path), an_put_c(&b, "\n"), an_put_c(&b, for_user ? now : ""), an_put_c(&b, "\n");
  an_put(&b, id->text->data, id->text->len);
  bool ok = an_sha256(b.data, (size_t)b.len, hash);
  free(b.data);
  if (!ok) return an_web_refuse(c, 503, "Try again later"), false;
  for (int i = 0; i < AN_HASH; i++) snprintf(hex + 2 * i, 3, "%02x", hash[i]);
  an_data_begin(&an_db_main, line);
  if (an_failure) return false;
  static const int fields[] = {1, 2, 3};
  an_str *key = an_from_c(hex);
  const an_db_value values[] = {an_db_text(key), an_db_int(time + AN_OFFLINE_KEEP), an_db_int(1)};
  ok = an_data_add(&an_db_main, &an_webhook_table, 3, fields, values, NULL, &e);
  an_release(key);
  if (ok) return true;
  an_data_undo(&an_db_main);
  if (e.kind != AN_DB_UNIQUE) an_web_refuse(c, 503, "Try again later"), fprintf(stderr, "Error in an `offline fn`: the change could not be saved. %.*s\n", e.message ? (int)(e.message->len > 500 ? 500 : e.message->len) : 0, e.message ? e.message->data : "");
  an_db_error_free(&e);
  return false; // with status 0: this change is there already, and the browser may forget it
}

static bool an_offline_alike(const an_json *a, const an_json *b, int depth) {
  bool numbers = (a->kind == AN_JSON_INT || a->kind == AN_JSON_FLOAT) && (b->kind == AN_JSON_INT || b->kind == AN_JSON_FLOAT);
  if (depth > 100) return false;
  if (numbers) {
    double x = a->kind == AN_JSON_INT ? (double)a->whole : strtod(a->text->data, NULL), y = b->kind == AN_JSON_INT ? (double)b->whole : strtod(b->text->data, NULL);
    return a->kind == AN_JSON_INT && b->kind == AN_JSON_INT ? a->whole == b->whole : x == y; // 1 and 1.0
  }
  if (a->kind != b->kind) return false;
  switch (a->kind) {
    case AN_JSON_BOOL: return a->yes == b->yes;
    case AN_JSON_TEXT: return an_view_same(an_str_view(a->text), an_str_view(b->text));
    case AN_JSON_LIST:
      if (a->count != b->count) return false;
      for (int i = 0; i < a->count; i++) if (!an_offline_alike(&a->items[i], &b->items[i], depth + 1)) return false;
      return true;
    case AN_JSON_OBJECT:
      if (a->count != b->count) return false;
      for (int i = 0; i < a->count; i++) {
        const an_json *other = an_json_find(b, a->fields[i].name->data, a->fields[i].name->len);
        if (!other || !an_offline_alike(&a->fields[i].value, other, depth + 1)) return false;
      }
      return true;
    default: return true; // null
  }
}

// The row as it is now, for the browser. NULL when it is gone.
static void an_offline_row(an_web_call *c, const an_type *t, const void *place) {
  an_web_answer(c, t, place);
  if (c->offline_row) an_release(c->offline_row);
  c->offline_row = c->answer, c->answer = NULL;
}

// Is the row still as the visitor saw it?
static bool an_offline_same(an_web_call *c, const an_type *t, const void *place) {
  const an_json *was = an_offline_part(c, "was");
  if (!was || was->kind == AN_JSON_NULL) return true; // a new row, or the person said that this one counts
  an_offline_row(c, t, place);
  if (an_failure || !c->offline_row) return false;
  an_json now;
  an_json_error e;
  if (!an_json_parse_bytes(c->offline_row->data, c->offline_row->len, NULL, &now, &e)) return false;
  bool same = an_offline_alike(was, &now, 0);
  an_json_free(&now);
  c->offline_conflict = !same;
  return same;
}

static void an_offline_close(an_web_call *c, int line) {
  if (an_failure || c->status || c->offline_conflict) an_data_undo(&an_db_main);
  else an_data_commit(&an_db_main, line);
}

// {"ok":null,"row":{...}}, or: {"fail":{"kind":"conflict","message":"..."},"row":{...}}
static bool an_offline_send(const an_web_call *c, an_http_response *out) {
  if (!c->offline_row) return false;
  an_buf b = {0};
  an_put_c(&b, c->offline_conflict ? "{\"fail\":{\"kind\":\"conflict\",\"message\":\"Somebody else changed this too\"},\"row\":" : "{\"ok\":null,\"row\":");
  an_put(&b, c->offline_row->data, c->offline_row->len);
  an_put_c(&b, "}");
  an_http_send(out, c->offline_conflict ? 409 : 200, "application/json; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
  return true;
}
#endif
