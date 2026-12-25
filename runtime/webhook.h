// Webhooks: messages from the systems of other companies. A part of web.h.
//
// Nothing of a message is read before its signature is right. Then its row in asaan_webhooks makes sure that
// a message that comes twice does its work once. While the work runs, the row is only reserved for some time, so
// after a mistake or a power cut the sender can try again.
#ifndef AN_WEBHOOK_H
#define AN_WEBHOOK_H

static const an_db_field an_webhook_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true},
  {.name = "message", .type = AN_DB_TEXT, .unique = true, .max = 64}, // SHA-256 of the address and the message
  {.name = "ends_at", .type = AN_DB_INT, .index = true},               // milliseconds since 1970: then the row may go
  {.name = "done", .type = AN_DB_INT},
};
static const an_db_table an_webhook_table = {.name = "asaan_webhooks", .count = 4, .fields = an_webhook_fields};

#define AN_WEBHOOK_KEEP (30 * 86400000LL) // how long a finished message is remembered
#define AN_WEBHOOK_OLD 300                // seconds: a signed time may not differ more than this

// The signature as 64 letters of hex or as base64, with or without `sha256=` before it.
static bool an_webhook_same(an_view given, const unsigned char right[AN_HASH]) {
  unsigned char bytes[AN_HASH];
  given = an_view_trim(given);
  if (given.len > 7 && an_view_is((an_view){given.data, 7}, "sha256=")) given.data += 7, given.len -= 7;
  if (given.len == 2 * AN_HASH) {
    for (int i = 0; i < AN_HASH; i++) {
      int a = an_hex_digit(given.data[2 * i]), b = an_hex_digit(given.data[2 * i + 1]);
      if (a < 0 || b < 0) return false;
      bytes[i] = (unsigned char)(a << 4 | b);
    }
  } else {
    while (given.len && given.data[given.len - 1] == '=') given.len--;
    if (!an_from_base64(given.data, (size_t)given.len, false, bytes, sizeof bytes)) return false;
  }
  return an_same_secret(bytes, right, AN_HASH);
}

// Is this time, in seconds since 1970, close to now? An old message with a right signature may be a copy.
static bool an_webhook_is_now(an_view time) {
  int64_t t = 0;
  if (time.len < 1 || time.len > 12) return false;
  for (int64_t i = 0; i < time.len; i++) {
    if (time.data[i] < '0' || time.data[i] > '9') return false;
    t = t * 10 + (time.data[i] - '0');
  }
  int64_t now = an_data_now(AN_DB_INT).i / 1000;
  return t >= now - AN_WEBHOOK_OLD && t <= now + AN_WEBHOOK_OLD;
}

// The signature of: before, a point, and the body.
static bool an_webhook_sign(an_view key, an_view before, an_view body, unsigned char out[AN_HASH]) {
  an_buf b = {0};
  an_put(&b, before.data, before.len);
  an_put(&b, ".", 1);
  an_put(&b, body.data, body.len);
  bool ok = an_hmac(key.data, (size_t)key.len, b.data, (size_t)b.len, out);
  free(b.data);
  return ok;
}

// Stripe-Signature: t=1700000000,v1=<hex>,v1=<hex>
static bool an_webhook_stripe(const an_http_request *r, an_view key) {
  an_view header, rest, part, time = {0};
  unsigned char right[AN_HASH];
  if (!an_http_header(r, "stripe-signature", &header)) return false;
  for (rest = header; an_view_next(&rest, ',', &part);) {
    part = an_view_trim(part);
    if (part.len > 2 && !memcmp(part.data, "t=", 2)) time = (an_view){part.data + 2, part.len - 2};
  }
  if (!an_webhook_is_now(time) || !an_webhook_sign(key, time, r->body, right)) return false;
  bool ok = false;
  for (rest = header; an_view_next(&rest, ',', &part);) {
    part = an_view_trim(part);
    if (part.len > 3 && !memcmp(part.data, "v1=", 3)) ok |= an_webhook_same((an_view){part.data + 3, part.len - 3}, right);
  }
  return ok;
}

// The Standard Webhooks way: webhook-id, webhook-timestamp, and webhook-signature: v1,<base64> v1,<base64>
static bool an_webhook_standard(const an_http_request *r, an_view key, an_view *id) {
  an_view time, header, part;
  unsigned char right[AN_HASH], bytes[128];
  if (!an_http_header(r, "webhook-timestamp", &time) || !an_http_header(r, "webhook-signature", &header) || !id->len || !an_webhook_is_now(time)) return false;
  if (key.len > 6 && !memcmp(key.data, "whsec_", 6)) {
    an_view text = {key.data + 6, key.len - 6};
    while (text.len && text.data[text.len - 1] == '=') text.len--;
    size_t size = (size_t)text.len * 6 / 8;
    if (!size || size > sizeof bytes || !an_from_base64(text.data, (size_t)text.len, false, bytes, size)) return false;
    key = (an_view){(const char *)bytes, (int64_t)size};
  }
  an_buf before = {0};
  an_put(&before, id->data, id->len);
  an_put(&before, ".", 1);
  an_put(&before, time.data, time.len);
  bool ok = false, made = an_webhook_sign(key, (an_view){before.data, before.len}, r->body, right);
  free(before.data);
  an_wipe(bytes, sizeof bytes);
  while (made && an_view_next(&header, ' ', &part)) if (part.len > 3 && !memcmp(part.data, "v1,", 3)) ok |= an_webhook_same((an_view){part.data + 3, part.len - 3}, right);
  return ok;
}

// Is this message really from the sender? `id` gets the number of the message, when it is signed too.
static bool an_webhook_signed(const an_http_request *r, const an_webhook *h, an_view key, an_view *id) {
  an_view header;
  unsigned char right[AN_HASH];
  *id = (an_view){0};
  if (h->kind == AN_WEBHOOK_STRIPE) return an_webhook_stripe(r, key);
  if (h->kind == AN_WEBHOOK_ANY && an_http_header(r, "webhook-id", id)) return an_webhook_standard(r, key, id);
  const char *name = h->kind == AN_WEBHOOK_GITHUB ? "x-hub-signature-256" : h->header ? h->header : "x-signature";
  return an_http_header(r, name, &header) && an_hmac(key.data, (size_t)key.len, r->body.data ? r->body.data : "", (size_t)r->body.len, right) && an_webhook_same(header, right);
}

// NULL when it is missing. An empty secret is no secret: everybody could sign with it.
static an_str *an_webhook_secret(const an_webhook *h) {
  an_str *s = an_web_setting(h->secret);
  if (!s || an_view_trim(an_str_view(s)).len) return s;
  an_release(s);
  return NULL;
}

static void an_webhook_problem(const an_web_call *c, const char *what, an_db_error *e) {
  fprintf(stderr, "Error in webhook \"%s\": %s%s%.*s\n", c->route->path, what, e && e->message ? " " : "", e && e->message ? (int)(e->message->len > 500 ? 500 : e->message->len) : 0, e && e->message ? e->message->data : "");
  if (e) an_db_error_free(e);
}

// Reserves the message for this visit, or finds out that it was handled before.
static void an_webhook_take(an_web_call *c, an_view id) {
  static int64_t cleaned;
  unsigned char hash[AN_HASH];
  char hex[2 * AN_HASH + 1];
  an_buf b = {0};
  an_db_error e = {0};
  an_db_rows rows;
  an_put(&b, c->route->path, (int64_t)strlen(c->route->path));
  an_put(&b, id.len ? "\nid\n" : "\nbody\n", id.len ? 4 : 6);
  if (id.len) an_put(&b, id.data, id.len); else an_put(&b, c->request->body.data ? c->request->body.data : "", c->request->body.len);
  bool ok = an_sha256(b.data, (size_t)b.len, hash);
  free(b.data);
  if (!ok) return an_webhook_problem(c, "The computer could not make a hash.", NULL), an_web_refuse(c, 503, "Try again later");
  for (int i = 0; i < AN_HASH; i++) snprintf(hex + 2 * i, 3, "%02x", hash[i]);

  int64_t now = an_data_now(AN_DB_INT).i, until = now + an_web_server->limits.work.time_ms + 60000; // longer than this visit can take
  if (now - cleaned > 3600000) {
    cleaned = now;
    an_db_value old = an_db_int(now);
    if (!an_data_do(NULL, NULL, &e, "delete from asaan_webhooks where ends_at < {}", &old)) an_webhook_problem(c, "Old messages could not be removed.", &e);
  }
  static const int fields[] = {1, 2, 3};
  c->hook_message = an_from_c(hex);
  c->hook_until = until;
  an_db_value key = an_db_text(c->hook_message), ends = an_db_int(until);
  const an_db_value values[] = {key, ends, an_db_int(0)};
  if (an_data_add(&an_db_main, &an_webhook_table, 3, fields, values, NULL, &e)) { c->hook_taken = true; return; }
  if (e.kind != AN_DB_UNIQUE) return an_webhook_problem(c, "The message could not be saved.", &e), an_web_refuse(c, 503, "Try again later");
  an_db_error_free(&e);
  int64_t was = 0, done = 0, changed = 0, found = 0;
  ok = an_data_do(&rows, NULL, &e, "select ends_at, done from asaan_webhooks where message = {}", &key);
  if (ok) {
    found = rows.count;
    ok = !found || (an_db_read_int(&rows, 0, 0, &was, &e) && an_db_read_int(&rows, 0, 1, &done, &e));
    an_db_rows_free(&rows);
  }
  if (ok && done) {
    c->hook_repeated = true;
    fprintf(stderr, "Webhook \"%s\": the same message came again, so its code did not run\n", c->route->path);
    return;
  }
  if (ok && found && was <= now) { // the visit that had it never finished
    an_db_value old = an_db_int(was);
    ok = an_data_do(NULL, &changed, &e, "update asaan_webhooks set ends_at = {} where message = {} and ends_at = {} and done = 0", &ends, &key, &old);
  }
  if (!ok) an_webhook_problem(c, "The message could not be found.", &e);
  if (ok && changed == 1) c->hook_taken = true;
  else an_web_refuse(c, ok ? 409 : 503, ok ? "This message is being handled right now. Try again later" : "Try again later");
}

// Before the program runs.
static void an_webhook_open(an_web_call *c) {
  const an_webhook *h = c->route->hook;
  const an_http_request *r = c->request;
  an_view id;
  an_str *secret = an_webhook_secret(h);
  if (r->body.len > an_web_setup.max_body) return an_web_refuse(c, 413, "The request is too big");
  if (!secret) {
    char b[300];
    snprintf(b, sizeof b, "The setting %s is missing, so every message is refused. Put it in the file .env", h->secret);
    an_webhook_problem(c, b, NULL);
    return an_web_refuse(c, 503, "This webhook is not ready");
  }
  bool ok = an_webhook_signed(r, h, an_str_view(secret), &id);
  an_wipe(secret->data, (size_t)secret->len);
  an_release(secret);
  if (!ok) return an_web_refuse(c, 401, "The signature is not correct");
  bool wants_text = c->route->input_count && c->route->inputs[0].type->kind == AN_TEXT;
  if (h->kind == AN_WEBHOOK_STRIPE || (c->route->input_count && !wants_text)) {
    an_json_error e;
    c->has_json = an_json_parse_bytes(r->body.data ? r->body.data : "", r->body.len, NULL, &c->json, &e);
    if (!c->has_json) return an_web_refuse(c, 400, "The JSON is not correct in line %d: %s", e.line, e.reason);
  }
  if (h->kind == AN_WEBHOOK_STRIPE && c->json.kind == AN_JSON_OBJECT) {
    const an_json *number = an_json_find(&c->json, "id", 2);
    if (number && number->kind == AN_JSON_TEXT) id = an_str_view(number->text);
  }
  an_webhook_take(c, id);
}

// The one input of a webhook is the whole message. Fields that the class does not have are left out.
static bool an_webhook_read(an_web_call *c, const an_web_input *in, void *place) {
  an_view body = c->request->body;
  if (in->type->kind == AN_TEXT) {
    if (body.len && !an_utf8_ok(body.data, body.len)) return an_web_refuse(c, 400, "The message is not UTF-8 text"), false;
    *(an_str **)place = an_db_copy(body.data ? body.data : "", body.len);
    return true;
  }
  if (an_read_value(in->type, &c->json, place, NULL, 0)) return true;
  an_str *m = an_take_failure();
  char b[420];
  snprintf(b, sizeof b, "The message does not fit `%s`. %.*s", in->type->name, (int)(m->len > 300 ? 300 : m->len), m->data);
  an_webhook_problem(c, b, NULL);
  an_release(m);
  an_web_refuse(c, 400, "The message does not have the right fields");
  return false;
}

// After the program has run. When it failed, the sender may send the message again.
static void an_webhook_close(an_web_call *c, bool worked) {
  if (c->hook_taken) {
    bool was = an_task_now->ending;
    an_task_now->ending = true; // the work is done, so this must be saved even when the sender is gone
    an_db_error e = {0};
    an_db_value key = an_db_text(c->hook_message), mine = an_db_int(c->hook_until), keep = an_db_int(an_data_now(AN_DB_INT).i + AN_WEBHOOK_KEEP);
    bool ok = worked ? an_data_do(NULL, NULL, &e, "update asaan_webhooks set done = 1, ends_at = {} where message = {} and ends_at = {}", &keep, &key, &mine)
                     : an_data_do(NULL, NULL, &e, "delete from asaan_webhooks where message = {} and ends_at = {} and done = 0", &key, &mine);
    if (!ok) an_webhook_problem(c, "The result could not be saved.", &e);
    an_task_now->ending = was;
  }
  if (c->hook_message) an_release(c->hook_message);
  c->hook_message = NULL;
  c->hook_taken = false;
}

// At the start of the program.
static void an_webhook_look(const an_web_site *site) {
  for (int i = 0; i < site->count; i++) {
    const an_webhook *h = site->routes[i].hook;
    if (!h) continue;
    an_str *secret = an_webhook_secret(h);
    if (secret) an_wipe(secret->data, (size_t)secret->len), an_release(secret);
    else fprintf(stderr, "Warning: webhook \"%s\" refuses every message until the setting %s is in the file .env\n", site->routes[i].path, h->secret);
  }
}

#endif
