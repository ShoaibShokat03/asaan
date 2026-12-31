// What a website can ask of its visitors, and say in its answer: exact inputs and rules, mistakes next to
// the fields of a form, status, headers, cookies, limits, CSV, other websites, and the request log.
// A part of web.h, which includes it in the middle.
#ifndef AN_SERVER_H
#define AN_SERVER_H

static bool an_web_testing; // `visit` in a test, which has values of its own

// ---------- Settings ----------

static struct {
  an_str *proxies; // TRUSTED_PROXY
  bool log;        // LOG_REQUESTS
  bool save;       // SAVE_LOGS
  int64_t max_body;  // of a request without files
  bool has_key;
  unsigned char key[AN_HASH]; // signs cookies, and hides addresses in the table of limits
} an_web_setup;

static int64_t an_web_setting_number(const char *name, int64_t normal, int64_t least, int64_t most) {
  an_str *s = an_web_setting(name);
  if (!s) return normal;
  int64_t n = 0;
  bool ok = s->len <= 9;
  for (int64_t i = 0; i < s->len && ok; i++) ok = s->data[i] >= '0' && s->data[i] <= '9', n = n * 10 + (s->data[i] - '0');
  an_release(s);
  if (ok && n >= least && n <= most) return n;
  char b[200];
  snprintf(b, sizeof b, "The setting %s must be a number from %lld to %lld", name, (long long)least, (long long)most);
  an_stop(0, b);
}

static void an_web_make_key(void) {
  if (an_web_setup.has_key) return;
  an_str *secret = an_web_setting("SECRET_KEY");
  if (secret && secret->len < 16) an_stop(0, "The setting SECRET_KEY is too short. Use at least 16 letters that nobody can guess");
  bool ok = secret ? an_hmac("asaan web", 9, secret->data, (size_t)secret->len, an_web_setup.key) : an_random(an_web_setup.key, sizeof an_web_setup.key);
  if (secret) an_wipe(secret->data, (size_t)secret->len), an_release(secret);
  if (!ok) an_stop(0, AN_SYSTEM " gives no random numbers, so the website cannot be safe");
  an_web_setup.has_key = true;
}

static void an_web_setup_start(void) {
  an_web_setup.proxies = an_web_setting("TRUSTED_PROXY");
  an_str *log = an_web_setting("LOG_REQUESTS");
  an_web_setup.log = log && (an_view_is(an_str_view(log), "on") || an_view_is(an_str_view(log), "true") || an_view_is(an_str_view(log), "1"));
  if (log) an_release(log);
  an_str *save = an_web_setting("SAVE_LOGS");
  an_web_setup.save = !save || !(an_view_is(an_str_view(save), "off") || an_view_is(an_str_view(save), "false") || an_view_is(an_str_view(save), "0"));
  if (save) an_release(save);
  an_web_setup.max_body = an_web_setting_number("MAX_BODY_MB", 1, 1, 1000) << 20;
  an_web_make_key();
}

// ---------- Mistakes in inputs ----------

// `what` is the end of a sentence, such as: is missing. A field shows "This is missing".
static void an_web_wrong(an_web_call *c, const char *name, const char *what) {
  char b[300];
  if (c->mistake_text.len) an_put_c(&c->mistake_text, ". ");
  snprintf(b, sizeof b, "`%.100s` %s", name, what);
  an_put_c(&c->mistake_text, b);
  snprintf(b, sizeof b, "This %s", what);
  an_http_pairs_add(&c->mistakes, an_from_c(name), an_from_c(b));
  if (!c->status) c->status = 400;
}

// Keeps the message as it is. Takes over `message`.
static void an_web_wrong_text(an_web_call *c, const char *name, an_str *message) {
  if (c->mistake_text.len) an_put_c(&c->mistake_text, ". ");
  an_put(&c->mistake_text, message->data, message->len);
  int64_t n = (int64_t)strlen(name);
  if (message->len > n + 3 && message->data[0] == '`' && !memcmp(message->data + 1, name, (size_t)n) && message->data[n + 1] == '`' && message->data[n + 2] == ' ') { // at the field: This must ...
    char b[400];
    snprintf(b, sizeof b, "This%s", message->data + n + 2);
    an_release(message), message = an_from_c(b);
  }
  an_http_pairs_add(&c->mistakes, an_from_c(name), message);
  if (!c->status) c->status = 400;
}

static an_str *an_form_words(const an_web_call *c, const an_str *text);

// Adds the "fields" of a JSON problem: {"error": "...", "fields": {"title": "This is missing"}}
static void an_web_put_mistakes(an_json_out *o, const an_web_call *c) {
  bool any = false;
  for (int i = 0; i < c->mistakes.count; i++) {
    const an_str *name = c->mistakes.items[i].name;
    bool again = !name->len;
    for (int k = 0; k < i; k++) again |= an_same(c->mistakes.items[k].name, name);
    if (again) continue;
    if (!any) an_json_put_name(o, "fields", 6), an_json_open(o, '{');
    any = true;
    an_json_put_name(o, name->data, name->len);
    an_str *say = c->by_form ? an_form_words(c, c->mistakes.items[i].value) : NULL;
    an_json_put_text(o, say ? say : c->mistakes.items[i].value);
    if (say) an_release(say);
  }
  if (any) an_json_close(o, '}');
  if (!c->by_form || !any) return;
  an_json_put_name(o, "rules", 5), an_json_open(o, '['); // of these fields, so the page may say it in its own words
  for (int i = 0; i < c->mistakes.count; i++) {
    an_str *say = c->mistakes.items[i].name->len ? an_form_words(c, c->mistakes.items[i].value) : NULL;
    if (say) an_json_put_text(o, c->mistakes.items[i].name), an_release(say);
  }
  an_json_close(o, ']');
}

// ---------- Rules ----------

static const an_json *an_web_json_value(const an_web_call *c, const char *name);
static const an_http_pairs *an_web_pairs(const an_web_call *c);
static an_str *an_web_next_value(const an_http_pairs *p, const char *name, int *at);

static bool an_form_is_rows(const an_type *t);
static bool an_form_read_rows(an_web_call *c, const an_web_input *in, void *place);

static bool an_web_rules_ok(an_web_call *c, const an_web_input *in, const void *place) {
  const an_type *t = in->type;
  char b[400];
  if (in->rules && in->rules->same && !an_is_null(t, place)) { // both passwords
    int at = 0;
    const an_str *mine = *(an_str *const *)an_inside(t, place), *other = NULL;
    const an_json *v = an_web_json_value(c, in->rules->same);
    if (!c->has_json) other = an_web_next_value(an_web_pairs(c), in->rules->same, &at);
    else if (v && v->kind == AN_JSON_TEXT) other = v->text;
    if (!other || !an_same(mine, other)) return snprintf(b, sizeof b, "must be the same as \"%.100s\"", in->rules->same_title), an_web_wrong(c, in->name, b), false;
  }
  if (!an_rules_ok(in->rules, t, place, b, sizeof b) || !an_rules_ok(t->rules, t, place, b, sizeof b)) return an_web_wrong(c, in->name, b), false;
  const an_list *l = t->kind == AN_LIST && t->item->rules && !an_is_null(t, place) ? *(an_list *const *)place : NULL;
  for (int64_t i = 0; l && i < l->len; i++)
    if (!an_rules_ok(t->item->rules, t->item, (const char *)l->data + (size_t)i * t->item->size, b, sizeof b)) return an_web_wrong(c, in->name, b), false;
  return true;
}

// ---------- Reading inputs ----------

static const an_http_pairs *an_web_pairs(const an_web_call *c) { return !an_web_reads_body(c) ? c->request->query : c->has_form ? &c->form : NULL; }

// The next value with this name, from position *at. NULL when there are no more.
static an_str *an_web_next_value(const an_http_pairs *p, const char *name, int *at) {
  int64_t len = (int64_t)strlen(name);
  while (p && *at < p->count) {
    const an_http_pair *pair = &p->items[(*at)++];
    if (pair->name->len == len && !memcmp(pair->name->data, name, (size_t)len)) return pair->value;
  }
  return NULL;
}

static const an_json *an_web_json_value(const an_web_call *c, const char *name) { return c->has_json ? an_json_find(&c->json, name, (int64_t)strlen(name)) : NULL; }

static bool an_web_has_file(const an_web_call *c, const char *name);
static bool an_web_read_files(an_web_call *c, const an_web_input *in, void *place);

// False: this input was not sent. A form sends empty text for a field that was left empty.
static bool an_web_has(an_web_call *c, int input) {
  const an_web_input *in = &c->route->inputs[input];
  an_view value;
  int at = 0;
  if (c->route->special) return true;
  if (an_web_path_value(c, in->name, &value)) return true;
  if (c->has_json) {
    const an_json *v = an_web_json_value(c, in->name);
    return v && (v->kind != AN_JSON_NULL || in->type->maybe);
  }
  if (in->rules && in->rules->only) return an_web_has_file(c, in->name);
  const an_str *s = an_web_next_value(an_web_pairs(c), in->name, &at);
  while (s && !s->len && in->type->kind == AN_LIST) s = an_web_next_value(an_web_pairs(c), in->name, &at); // tag=&tag=5
  return s && (s->len || (in->type->kind == AN_TEXT && !in->type->maybe));
}

// Before the inputs are read: a name that nobody asked for is a typing mistake, or an attack.
static bool an_web_start(an_web_call *c) {
  if (c->route->special || c->route->hook) return true;
  for (int i = 0; c->has_json && i < c->json.count; i++) {
    const an_str *name = c->json.fields[i].name;
    bool known = c->route->is_call && an_web_site_look->offline && an_is_name(name, "an-offline");
    for (int k = 0; k < c->route->input_count && !known; k++) known = an_is_name(name, c->route->inputs[k].name);
    if (known) continue;
    char b[100];
    int64_t n = name->len > 60 ? 60 : name->len;
    while (n && !an_utf8_ok(name->data, n)) n--;
    snprintf(b, sizeof b, "%.*s", (int)n, name->data);
    an_web_wrong(c, b, "is not an input of this address");
    if (c->mistakes.count == 20) break;
  }
  return !c->mistakes.count;
}

// One value that is written as text, in a form or an address.
static bool an_web_read_one(const an_type *t, const an_str *s, void *place) {
  if (t->kind != AN_ENUM) return an_web_read_text(t, s, place);
  an_key key;
  if (!an_read_key(t, s, &key)) return false;
  *(void **)place = key.h;
  return true;
}

static const char *an_web_wanted(const an_type *t, char *b, size_t size) {
  static const char *const wanted[] = {"must be true or false", "must be a whole number", "must be a number", "must be a number", "must be a date such as 2026-12-31", "must be text"};
  if (t->kind != AN_ENUM) return wanted[t->kind];
  int n = snprintf(b, size, "must be one of:");
  for (int i = 0; i < t->field_count && n < (int)size - 80; i++) n += snprintf(b + n, size - (size_t)n, "%s %.60s", i ? "," : "", t->choices[i].name);
  return b;
}

// Gives the program its own value. False when it is missing or wrong; then the mistake is noted.
static bool an_web_read(an_web_call *c, int input, void *place) {
  const an_web_input *in = &c->route->inputs[input];
  const an_type *t = in->type;
  char b[200];
  an_view part;
  memset(place, 0, t->size);
  if (c->route->hook) return an_webhook_read(c, in, place);
  if (c->route->special) { // layout (content: html, title: string, path: string), page 404 (message: string)
    an_str *s = *in->name == 'c' ? an_keep(c->content) : *in->name == 't' && c->head.title ? an_keep(c->head.title) : *in->name == 'p' ? an_keep(c->request->path) : NULL;
    if (!s) s = an_new_text(*in->name == 'm' ? c->message_len : 0);
    if (*in->name == 'm' && c->message_len) memcpy(s->data, c->message, (size_t)c->message_len);
    *(an_str **)place = s;
    return true;
  }
  if (in->rules && in->rules->only) return an_web_read_files(c, in, place);
  bool from_path = an_web_path_value(c, in->name, &part), is_list = !from_path && !c->has_json && t->kind == AN_LIST && (t->item->kind <= AN_TEXT || t->item->kind == AN_ENUM);
  if (c->by_form && !from_path && an_form_is_rows(t)) return an_form_read_rows(c, in, place);
  if (!an_web_has(c, input) && !(is_list && !t->maybe && an_web_pairs(c))) {
    if (c->by_form && t->kind == AN_BOOL) return true; // a box without its mark is not sent
    if (!t->maybe) an_web_wrong(c, in->name, "is missing");
    return t->maybe;
  }
  void *inside = (void *)an_inside(t, place);
  if (from_path) {
    an_str *s = an_new_text(part.len);
    memcpy(s->data, part.data, (size_t)part.len);
    bool ok = an_web_read_one(t, s, inside);
    an_release(s);
    if (!ok) {
      memset(place, 0, t->size);
      c->status = 404;
      snprintf(c->problem, sizeof c->problem, "This page does not exist");
      return false;
    }
  } else if (c->has_json) {
    an_step step = {NULL, in->name, (int64_t)strlen(in->name), 0};
    an_read_exact = !c->route->is_call; // our own JavaScript sends every field
    bool ok = an_read_value(t, an_web_json_value(c, in->name), place, &step, 0);
    an_read_exact = false;
    if (!ok) return an_web_wrong_text(c, in->name, an_take_failure()), false;
    return an_web_rules_ok(c, in, place);
  } else if (is_list) { // name=a&name=b
    an_list *l = an_new_list(t, 0);
    int at = 0;
    for (an_str *s; (s = an_web_next_value(an_web_pairs(c), in->name, &at));) {
      _Alignas(16) char item[32] = {0};
      if (!s->len && t->item->kind != AN_TEXT) continue; // left empty, such as the first line of a <select>
      if (!an_web_read_one(t->item, s, (void *)an_inside(t->item, item))) {
        an_drop(l);
        an_web_wrong(c, in->name, an_web_wanted(t->item, b, sizeof b));
        return false;
      }
      if (t->item->maybe && t->item->kind < AN_TEXT) *(bool *)item = true;
      an_list_add(&l, item);
    }
    *(an_list **)place = l;
    return an_web_rules_ok(c, in, place);
  } else {
    int at = 0;
    const an_str *s = an_web_next_value(an_web_pairs(c), in->name, &at);
    bool plain = t->kind <= AN_TEXT || (t->kind == AN_ENUM && !t->is_union);
    if (!plain || !an_web_read_one(t, s, inside)) {
      memset(place, 0, t->size);
      an_web_wrong(c, in->name, plain ? an_web_wanted(t, b, sizeof b) : "must be sent as JSON");
      return false;
    }
  }
  if (t->maybe && t->kind < AN_TEXT) *(bool *)place = true;
  return an_web_rules_ok(c, in, place);
}

// ---------- Who the visitor is ----------

// Reads 1.2.3.4 or 2001:db8::1. IPv4 gets the form that it has inside IPv6.
static bool an_web_ip(an_view text, unsigned char out[16]) {
  char b[46];
  if (text.len < 2 || text.len > 45) return false;
  for (int64_t i = 0; i < text.len; i++)
    if (an_hex_digit(text.data[i]) < 0 && text.data[i] != '.' && text.data[i] != ':') return false;
  memcpy(b, text.data, (size_t)text.len);
  b[text.len] = 0;
  struct addrinfo hints = {.ai_flags = AI_NUMERICHOST, .ai_socktype = SOCK_STREAM}, *found;
  if (getaddrinfo(b, NULL, &hints, &found)) return false;
  memset(out, 0, 16);
  if (found->ai_family == AF_INET6) memcpy(out, &((struct sockaddr_in6 *)found->ai_addr)->sin6_addr, 16);
  else out[10] = out[11] = 0xFF, memcpy(out + 12, &((struct sockaddr_in *)found->ai_addr)->sin_addr, 4);
  freeaddrinfo(found);
  return true;
}

static bool an_web_is_proxy(const char *address) {
  unsigned char here[16], proxy[16];
  if (!an_web_setup.proxies || !an_web_ip(an_view_of(address), here)) return false;
  an_view rest = an_str_view(an_web_setup.proxies), part;
  while (an_view_next(&rest, ',', &part))
    if (an_web_ip(an_view_trim(part), proxy) && !memcmp(here, proxy, 16)) return true;
  return false;
}

// Anyone can write X-Forwarded-For, so it only counts when it comes from a proxy that the owner named.
// Only its last part was written by that proxy itself.
static void an_web_find_address(an_web_call *c) {
  const an_http_request *r = c->request;
  an_view last = {0}, value, part;
  snprintf(c->address, sizeof c->address, "%s", r->address);
  if (!an_web_is_proxy(r->address)) return;
  for (int i = 0; i < r->parser->count; i++)
    if (an_view_is(an_http_header_name(r->parser, i), "x-forwarded-for")) last = an_http_header_value(r->parser, i);
  value = last;
  while (an_view_next(&value, ',', &part)) last = part;
  last = an_view_trim(last);
  unsigned char ip[16];
  if (an_web_ip(last, ip)) snprintf(c->address, sizeof c->address, "%.*s", (int)last.len, last.data);
}

// ---------- limit 10 per minute ----------

static an_web_count an_web_own_counts[AN_WEB_COUNTS];

// Gives 0, or the seconds that this visitor must wait. A home with IPv6 has very many addresses, so
// only the first half of those counts.
static int an_web_over_one(const an_web_call *c, int route, int limit, int seconds) {
  unsigned char in[20] = {0}, hash[AN_HASH];
  int64_t now = an_net_ms();
  if (!limit) return 0;
  if (!an_web_ip(an_view_of(c->address), in)) snprintf((char *)in, 16, "%.15s", c->address);
  else if (memcmp(in, "\0\0\0\0\0\0\0\0\0\0\xFF\xFF", 12)) memset(in + 8, 0, 8);
  memcpy(in + 16, &route, 4);
  uint64_t who;
  if (!an_hmac(an_web_setup.key, sizeof an_web_setup.key, in, sizeof in, hash)) return 1;
  memcpy(&who, hash, sizeof who);
  an_web_count *best = NULL, *an_web_counts = an_cores ? an_cores->counts : an_web_own_counts;
  int wait = 0;
  if (an_cores) an_cores_lock();
  for (int i = 0; i < 8; i++) {
    an_web_count *n = &an_web_counts[(who + (uint64_t)i) % AN_WEB_COUNTS];
    if (n->until > now && n->who == who) { best = n; break; }
    int64_t worth = n->until > now ? n->count : 0, least = best && best->until > now ? best->count : best ? 0 : INT64_MAX;
    if (worth < least) best = n;
  }
  if (best->until <= now || best->who != who) *best = (an_web_count){who, 0, now + (int64_t)seconds * 1000};
  if (best->count >= limit) wait = (int)((best->until - now + 999) / 1000);
  else best->count++;
  if (an_cores) an_cores_unlock();
  if (!wait && an_servers.up) { // on all servers together
    char name[96];
    unsigned char id[AN_HASH + 8];
    memcpy(id, hash, AN_HASH), memcpy(id + AN_HASH, &an_servers.routes, 8);
    wait = (int)((an_servers_count(an_servers_name(name, "limit", id, sizeof id), limit, (int64_t)seconds * 1000) + 999) / 1000);
  }
  return wait;
}

// Also the limits of its groups, which count all visits to the group together.
static int an_web_over_limit(const an_web_call *c, int route) {
  int wait = an_web_over_one(c, route, c->route->limit, c->route->limit_seconds);
  for (const an_web_limit *l = c->route->shared; l && l->number && !wait; l++) wait = an_web_over_one(c, -l->number, l->limit, l->seconds);
  return wait;
}

// ---------- Other websites: from "https://..." ----------

// Notes in the answer that the other website may read it. False when it may not.
static bool an_web_allow_other(an_web_call *c, const char *from, an_http_response *out) {
  an_view origin, part;
  if (!from || !an_http_header(c->request, "origin", &origin)) return false;
  bool any = !strcmp(from, "*");
  an_view rest = an_view_of(from);
  bool found = any;
  while (!found && an_view_next(&rest, ' ', &part)) found = an_view_same(part, origin);
  if (!any) an_http_set_header(out, an_view_of("Vary"), an_view_of("Origin"));
  return found && an_http_set_header(out, an_view_of("Access-Control-Allow-Origin"), any ? an_view_of("*") : origin);
}

// ---------- Cookies ----------

// Browsers do not send `Secure` cookies over plain HTTP, which is normal while you make a website.
static bool an_web_is_home(const an_http_request *r) {
  an_view host;
  if (!an_http_header(r, "host", &host)) return true;
  an_view name = host;
  if (host.len && *host.data == '[') return host.len > 4 && !memcmp(host.data, "[::1]", 5);
  an_view_next(&name, ':', &host);
  if (an_view_is(host, "localhost")) return true;
  int a, b, d, e;
  char text[20], more;
  if (host.len > 15) return false;
  snprintf(text, sizeof text, "%.*s", (int)host.len, host.data);
  return sscanf(text, "%d.%d.%d.%d%c", &a, &b, &d, &e, &more) == 4 && (a == 127 || a == 10 || (a == 192 && b == 168) || (a == 172 && b >= 16 && b < 32));
}

static bool an_web_cookie_over_http(const an_http_request *r); // see https.h

static bool an_web_put_cookie(const char *name, int64_t name_len, an_view value, int64_t max_age) {
  an_http_cookie_rules rules = {.max_age = max_age, .also_over_http = an_web_cookie_over_http(an_web_now->request)};
  an_view n = {name, name_len};
  // A second value for the same cookie takes the place of the first.
  an_http_pairs *h = &an_web_now->response->headers;
  int kept = 0;
  for (int i = 0; i < h->count; i++) {
    const an_str *v = h->items[i].value;
    if (an_view_is(an_str_view(h->items[i].name), "set-cookie") && v->len > name_len && !memcmp(v->data, name, (size_t)name_len) && v->data[name_len] == '=') {
      an_release(h->items[i].name);
      an_release(h->items[i].value);
    } else h->items[kept++] = h->items[i];
  }
  h->count = kept;
  return an_http_set_cookie(an_web_now->response, n, value, &rules);
}

static void an_web_cookie_name(const an_str *name, int line) {
  if (!an_http_is_name(an_str_view(name)) || name->len > 100) an_stop(line, "A cookie name can only have letters, digits, - and _");
  for (int64_t i = 0; i + 5 <= name->len; i++)
    if (!_strnicmp(name->data + i, "asaan", 5)) an_stop(line, "Cookie names with `asaan` are used by Asaan itself, for example for logins");
}

// The signature covers the name and the last moment too, so a value cannot move to another cookie, or
// live longer.
static bool an_web_sign(const an_str *name, int64_t until, const char *data, size_t len, unsigned char out[AN_HASH]) {
  an_buf b = {0};
  char number[32];
  snprintf(number, sizeof number, "%lld", (long long)until);
  an_put_c(&b, "cookie ");
  an_put(&b, name->data, name->len);
  an_put_c(&b, " ");
  an_put_c(&b, number);
  an_put_c(&b, " ");
  an_put(&b, data, (int64_t)len);
  bool ok = an_hmac(an_web_setup.key, sizeof an_web_setup.key, b.data, (size_t)b.len, out);
  free(b.data);
  return ok;
}

static void an_server_cookie_set(const an_str *name, const an_str *value, int64_t days, int line) {
  an_web_cookie_name(name, line);
  if (days < 0 || days > 400) an_stop(line, "`days` must be from 0 to 400, because browsers keep a cookie no longer. To remove it, use cookie.remove");
  if (value->len > 2800) an_stop(line, "A cookie can hold about 2800 letters. Keep more than that in the database");
  char out[4000], sign[AN_BASE64_SIZE(AN_HASH) + 1];
  unsigned char hash[AN_HASH];
  int64_t until = days ? (int64_t)time(NULL) + days * 86400 : 0;
  size_t n = AN_BASE64_SIZE((size_t)value->len);
  if (!an_web_sign(name, until, value->data, (size_t)value->len, hash)) an_stop(line, "The cookie could not be signed");
  an_to_base64(hash, sizeof hash, true, sign);
  an_to_base64(value->data, (size_t)value->len, true, out);
  snprintf(out + n, sizeof out - n, ".%lld.%s", (long long)until, sign);
  if (!an_web_put_cookie(name->data, name->len, an_view_of(out), days * 86400)) an_stop(line, "This cookie cannot be sent");
}

// NULL when it is missing, too old, or changed by someone else than this program.
static an_str *an_server_cookie_get(const an_str *name, int line) {
  an_web_cookie_name(name, line);
  if (an_web_now->from_other) return NULL;
  char want[101];
  snprintf(want, sizeof want, "%.*s", (int)name->len, name->data);
  an_str *cookie = an_http_cookie(an_web_now->request, want), *result = NULL;
  if (!cookie) return NULL;
  an_view rest = an_str_view(cookie), data, until_text;
  unsigned char hash[AN_HASH], given[AN_HASH];
  int64_t until;
  if (an_view_next(&rest, '.', &data) && an_view_next(&rest, '.', &until_text) && rest.data && data.len <= 4000 && data.len % 4 != 1 && an_http_length(until_text, &until) &&
      an_from_base64(rest.data, (size_t)rest.len, true, given, sizeof given)) {
    result = an_new_text(data.len * 3 / 4);
    if (!an_from_base64(data.data, (size_t)data.len, true, result->data, (size_t)result->len) || !an_web_sign(name, until, result->data, (size_t)result->len, hash) ||
        !an_same_secret(hash, given, sizeof hash) || (until && until < (int64_t)time(NULL)) || !an_utf8_ok(result->data, result->len))
      an_release(result), result = NULL;
  }
  an_release(cookie);
  return result;
}

static void an_server_cookie_remove(const an_str *name, int line) {
  an_web_cookie_name(name, line);
  an_web_put_cookie(name->data, name->len, an_view_of(""), -1);
}

// ---------- A form that comes back with its mistakes ----------

// After a wrong form, the visitor goes back to the page with the form. What was typed, and what was
// wrong, waits here for that one visit. Only a random number goes to the browser.
typedef struct an_web_form_note {
  char id[33]; // empty: free
  int64_t until;
  an_http_pairs mistakes, sent;
} an_web_form_note;
#define AN_WEB_NOTES 256
static an_web_form_note an_web_notes[AN_WEB_NOTES];

// Texts belong to a visit or to the whole program, so they are copied on the way from one to the other.
static an_str *an_copy_text(const an_str *s) {
  an_str *copy = an_new_text(s->len);
  if (s->len) memcpy(copy->data, s->data, (size_t)s->len);
  return copy;
}

static void an_web_note_free(an_web_form_note *n) {
  an_http_pairs_free(&n->mistakes);
  an_http_pairs_free(&n->sent);
  *n = (an_web_form_note){0};
}

static bool an_web_is_private(const an_str *name) { // is not sent back to the page
  static const char *const words[] = {"pass", "secret", "token", "cvc", "card"};
  for (size_t k = 0; k < sizeof words / sizeof *words; k++)
    for (int64_t i = 0, n = (int64_t)strlen(words[k]); i + n <= name->len; i++)
      if (!_strnicmp(name->data + i, words[k], (size_t)n)) return true;
  return false;
}


// The page of this site that has the form, when it shows mistakes. Gives its path with the part after `?`.
static bool an_web_form_page(const an_web_call *c, an_view *path) {
  an_view from, host;
  if (!c->has_form || !c->wants_page || c->route->is_page || !an_http_header(c->request, "referer", &from) || !an_http_header(c->request, "host", &host)) return false;
  int64_t skip = from.len > 8 && !_strnicmp(from.data, "https://", 8) ? 8 : from.len > 7 && !_strnicmp(from.data, "http://", 7) ? 7 : 0;
  if (!skip || from.len < skip + host.len || !an_view_same((an_view){from.data + skip, host.len}, host)) return false;
  *path = (an_view){from.data + skip + host.len, from.len - skip - host.len};
  if (!path->len || *path->data != '/') return false;
  an_view rest = *path, only;
  an_view_next(&rest, '?', &only);
  an_str *decoded = an_http_decode(only, false);
  const an_web_route *best = NULL;
  for (int i = 0; decoded && i < c->site->count; i++) {
    const an_web_route *r = &c->site->routes[i];
    if (!strcmp(r->method, "GET") && an_web_matches(r, an_str_view(decoded)) && (!best || an_web_better(r, best))) best = r;
  }
  if (decoded) an_release(decoded);
  return best && (c->by_form ? best->is_page && !best->fixed : best->shows_mistakes);
}

// With more copies of the website, the next visit can come to another one. So the note goes into the memory of all.
static void an_web_note_pack(an_cores_note *to, const an_web_form_note *n) {
  to->len = 0;
  for (int part = 0; part < 2; part++) {
    const an_http_pairs *p = part ? &n->sent : &n->mistakes;
    for (int i = 0; i < p->count; i++) {
      const an_str *name = p->items[i].name, *value = p->items[i].value;
      int64_t head[3] = {part, name->len, value->len};
      if ((int64_t)sizeof head + name->len + value->len > AN_CORES_NOTE - to->len) continue; // too long: this field is empty again
      memcpy(to->data + to->len, head, sizeof head), to->len += (int)sizeof head;
      memcpy(to->data + to->len, name->data, (size_t)name->len), to->len += (int)name->len;
      memcpy(to->data + to->len, value->data, (size_t)value->len), to->len += (int)value->len;
    }
  }
  memcpy(to->id, n->id, sizeof to->id);
  to->until = n->until;
}

static void an_web_note_share(const an_web_form_note *n) {
  an_cores_lock();
  int64_t now = an_net_ms();
  an_cores_note *to = &an_cores->notes[0];
  for (int i = 0; i < AN_CORES_NOTES && to->until > now; i++) if (an_cores->notes[i].until < to->until) to = &an_cores->notes[i];
  an_web_note_pack(to, n);
  an_cores_unlock();
}

// The next visit can also come to another server.
static void an_web_note_to_servers(const an_web_form_note *n) {
  if (!an_servers.up) return;
  an_cores_note *b = malloc(sizeof *b + AN_HASH);
  char name[96], ms[24];
  if (!b) return;
  an_web_note_pack(b, n);
  size_t len = offsetof(an_cores_note, data) + (size_t)b->len;
  an_view words[] = {an_view_of("SET"), an_servers_name(name, "form", n->id, 32), {(char *)b, (int64_t)len + AN_HASH}, an_view_of("PX"), an_servers_digits(ms, n->until - an_net_ms())};
  if (an_hmac(an_servers.key, AN_HASH, b, len, (unsigned char *)b + len)) an_servers_ask(5, words, NULL, NULL); // it must be there before the browser comes back
  an_wipe(b, len);
  free(b);
}

// Takes it away there. `to` is NULL when it was found here.
static bool an_web_note_from_servers(const char *id, an_cores_note *to) {
  static const char script[] = "local v=redis.call('GET',KEYS[1]) redis.call('DEL',KEYS[1]) return v";
  char name[96];
  if (!an_servers.up) return false;
  an_view words[] = {an_view_of("EVAL"), an_view_of(script), an_view_of("1"), an_servers_name(name, "form", id, 32)};
  if (!to) return an_servers_send(4, words), false;
  an_str *found;
  unsigned char mark[AN_HASH];
  if (!an_servers_ask(4, words, NULL, &found) || !found) return false;
  int64_t len = found->len - AN_HASH;
  bool ok = len >= (int64_t)offsetof(an_cores_note, data) && len <= (int64_t)sizeof *to && an_hmac(an_servers.key, AN_HASH, found->data, (size_t)len, mark) &&
            an_same_secret((const char *)mark, found->data + len, AN_HASH);
  if (ok) memcpy(to, found->data, (size_t)len);
  an_release(found);
  return ok && !memcmp(to->id, id, 32);
}

static an_web_form_note *an_web_note_take(const char *id) {
  an_web_form_note *mine = calloc(1, sizeof *mine);
  an_cores_note *copy = malloc(sizeof *copy); // texts are made without the lock, because that can stop this visit
  bool found = false;
  if (mine && copy && an_cores) {
    an_cores_lock();
    for (int i = 0; i < AN_CORES_NOTES && !found; i++) {
      an_cores_note *n = &an_cores->notes[i];
      if (!*n->id || n->until <= an_net_ms() || !an_same_secret(n->id, id, 32)) continue;
      *copy = *n;
      n->until = 0, *n->id = 0;
      an_wipe(n->data, (size_t)n->len);
      found = true;
    }
    an_cores_unlock();
  }
  if (mine && copy && found) an_web_note_from_servers(id, NULL);
  else if (mine && copy) found = an_web_note_from_servers(id, copy);
  for (int at = 0; found && at < copy->len;) {
    int64_t head[3];
    memcpy(head, copy->data + at, sizeof head), at += (int)sizeof head;
    an_str *name = an_new_text(head[1]), *value = an_new_text(head[2]);
    memcpy(name->data, copy->data + at, (size_t)head[1]), at += (int)head[1];
    memcpy(value->data, copy->data + at, (size_t)head[2]), at += (int)head[2];
    an_http_pairs_add(head[0] ? &mine->sent : &mine->mistakes, name, value);
  }
  free(copy);
  if (!found) free(mine);
  return found ? mine : NULL;
}

// A free place for a note, and its number. When all are used, the oldest is lost.
static an_web_form_note *an_web_note_new(const unsigned char random[16]) {
  an_web_form_note *n = &an_web_notes[0];
  int64_t now = an_net_ms();
  for (int i = 0; i < AN_WEB_NOTES; i++) {
    if (an_web_notes[i].until <= now) an_web_note_free(&an_web_notes[i]);
    if (an_web_notes[i].until < n->until) n = &an_web_notes[i];
  }
  an_web_note_free(n);
  n->until = now + 600000;
  for (int i = 0; i < 16; i++) snprintf(n->id + i * 2, 3, "%02x", random[i]);
  return n;
}

// The note is complete. The browser gets its number.
static void an_web_note_done(an_web_call *c, an_web_form_note *n, const char *cookie) {
  an_web_note_to_servers(n);
  if (an_cores) an_web_note_share(n);
  void *before = an_now->visit;
  an_now->visit = c;
  an_web_put_cookie(cookie, (int64_t)strlen(cookie), an_view_of(n->id), 600);
  an_now->visit = before;
  if (an_cores) an_web_note_free(n);
}

// Takes the note with this number away, or gives NULL. It must be freed with an_web_note_free and free.
static an_web_form_note *an_web_note_find(const an_str *id) {
  if (id->len != 32) return NULL;
  if (an_cores) return an_web_note_take(id->data);
  for (int i = 0; i < AN_WEB_NOTES; i++) {
    an_web_form_note *n = &an_web_notes[i];
    if (!*n->id || n->until <= an_net_ms() || !an_same_secret(n->id, id->data, 32)) continue;
    an_web_form_note *mine = calloc(1, sizeof *mine);
    if (!mine) return NULL;
    for (int k = 0; k < n->mistakes.count; k++) an_http_pairs_add(&mine->mistakes, an_copy_text(n->mistakes.items[k].name), an_copy_text(n->mistakes.items[k].value));
    for (int k = 0; k < n->sent.count; k++) an_http_pairs_add(&mine->sent, an_copy_text(n->sent.items[k].name), an_copy_text(n->sent.items[k].value));
    an_web_note_free(n);
    an_web_note_from_servers(id->data, NULL);
    return mine;
  }
  return an_servers.up ? an_web_note_take(id->data) : NULL;
}

// True when the visitor goes back to the form.
static bool an_web_send_back(an_web_call *c, an_http_response *out) {
  an_view page;
  unsigned char random[16];
  if (!c->mistakes.count || !an_web_form_page(c, &page) || !an_random(random, sizeof random) || !an_http_go_to(out, page)) return false;
  an_web_form_note *n = an_web_note_new(random);
  int64_t size = 0;
  an_owner *visit = an_owner_use(NULL); // this lives longer than the visit
  if (c->by_form) an_http_pairs_add(&n->sent, an_from_c("-form"), an_from_c(c->route->path));
  for (int i = 0; i < c->mistakes.count; i++) an_http_pairs_add(&n->mistakes, an_copy_text(c->mistakes.items[i].name), an_copy_text(c->mistakes.items[i].value));
  for (int i = 0; i < c->form.count; i++) {
    const an_http_pair *p = &c->form.items[i];
    size += p->name->len + p->value->len + 100;
    if (size > 65536) break;
    if (!an_web_is_private(p->name)) an_http_pairs_add(&n->sent, an_copy_text(p->name), an_copy_text(p->value));
  }
  an_owner_use(visit);
  an_web_note_done(c, n, "asaan_form");
  return true;
}

#include "form.h"

static const an_web_form_note *an_web_note_now(void) {
  static const an_web_form_note none;
  an_web_call *c = an_web_now;
  if (c->note) return c->note;
  c->note = &none;
  an_str *id = an_http_cookie(c->request, "asaan_form");
  if (!id) return c->note;
  an_web_form_note *mine = an_web_note_find(id);
  if (mine) c->note = c->note_now = mine;
  an_release(id);
  an_web_put_cookie("asaan_form", 10, an_view_of(""), -1);
  return c->note;
}

static an_str *an_web_note_text(const an_http_pairs *p, const an_str *name) {
  for (int i = 0; i < p->count; i++)
    if (name ? an_same(p->items[i].name, name) : !p->items[i].name->len) return an_keep(p->items[i].value);
  return NULL;
}

// mistake("title"): what was wrong with this field. mistake(): what was wrong with the whole form.
static an_str *an_server_mistake(const an_str *input, int line) { (void)line; return an_web_note_text(&an_web_note_now()->mistakes, input); }
// sentAll("colors"): everything that was sent with this name, such as the checked boxes.
static an_list *an_server_sent_all(const an_type *t, const an_str *input, int line) {
  (void)line;
  const an_http_pairs *p = &an_web_note_now()->sent;
  an_list *l = an_new_list(t, 0);
  for (int i = 0; i < p->count; i++) {
    if (!an_same(p->items[i].name, input)) continue;
    an_str *s = an_keep(p->items[i].value);
    an_list_add(&l, &s);
  }
  return l;
}
static an_str *an_server_sent(const an_str *input, int line) { (void)line; return an_web_note_text(&an_web_note_now()->sent, input); }

// fail PublicError("...", field: "email")
static struct { const an_str *message, *field; int line; } an_web_failed;
static void an_web_fail_at(an_str *message, const an_str *field, int line) {
  an_web_failed.message = message;
  an_web_failed.field = field;
  an_web_failed.line = line;
  an_fail(message, true, line);
}

// ---------- The answer ----------

// The first `send` of a stream also sends the status and the headers.
static void an_web_not_started(int line) {
  const an_http_conn *conn = an_web_now->response->conn;
  if (an_web_now->ending) return; // in `after`: what is sent already stays as it is
  if (an_web_now->route->is_stream && conn && conn->streaming) an_stop(line, "The answer has already started. Do this before the first `send`");
}

// The type of an answer, such as text/calendar. `b` gets it with small letters.
static void an_web_read_type(const an_str *type, char b[100], int line) {
  if (type->len > 60 || !type->len || !an_http_is_value(an_str_view(type)) || !memchr(type->data, '/', (size_t)type->len)) an_stop(line, "This type is not correct. Write it like: \"text/calendar\"");
  for (int64_t i = 0; i < type->len; i++) b[i] = an_lower(type->data[i]), b[i + 1] = 0;
  if (strstr(b, "html") || strstr(b, "script")) an_stop(line, "An `api` cannot send HTML or JavaScript, because a value in it could be harmful code. Use a page");
  if (!strncmp(b, "text/", 5) && !strchr(b, ';')) strcat(b, "; charset=utf-8");
}

static void an_server_status(int64_t code, int line) {
  an_web_not_started(line);
  if (code >= 300 && code < 400) an_stop(line, "To send the visitor to another page, use goTo");
  if (code < 200 || code > 599) an_stop(line, "A status is a number from 200 to 599");
  an_web_now->answer_status = (int)code;
}

// Only for asaan/login: to the login page of Google and others. The address comes from Asaan or from the program, never from a visitor.
static void an_server_go_outside(const an_str *address, int line) {
  an_web_not_started(line);
  if (!an_http_is_value(an_str_view(address)) || !an_http_set_header(an_web_now->response, an_view_of("Location"), an_str_view(address))) an_stop(line, "This address cannot be used");
  an_http_set_header(an_web_now->response, an_view_of("Cache-Control"), an_view_of("no-store"));
  an_web_now->answer_status = 302;
}

static void an_server_header(const an_str *name, const an_str *value, int line) {
  static const struct { const char *name, *help; } others[] = {
    {"set-cookie", "To set a cookie, use cookie.set"}, {"location", "To send the visitor to another page, use goTo"},
    {"content-type", "An answer has its own type. For other text, use sendText(text, type: \"...\")"},
    {"access-control-allow-origin", "To allow another website, write after `allow`: from \"https://example.com\""},
    {"access-control-allow-credentials", "Other websites cannot use the cookies of this one"},
  };
  an_web_not_started(line);
  if (an_web_now->route->is_stream && an_view_is(an_str_view(name), "content-type")) {
    char b[100];
    an_web_read_type(value, b, line);
    an_http_set_header(an_web_now->response, an_view_of("Content-Type"), an_view_of(b));
    return;
  }
  for (size_t i = 0; i < sizeof others / sizeof *others; i++)
    if (an_view_is(an_str_view(name), others[i].name)) an_stop(line, others[i].help);
  if (!an_http_is_value(an_str_view(value))) an_stop(line, "The value of a header cannot have a line break or another control character");
  if (!an_http_set_header(an_web_now->response, an_str_view(name), an_str_view(value))) an_stop(line, "This header has a wrong name, or the server sets it itself");
}

static an_str *an_server_visitor_address(int line) { (void)line; return an_from_c(an_web_now->address); }

static an_str *an_server_visitor_header(const an_str *name, int line) {
  char want[101];
  an_view value;
  if (an_view_is(an_str_view(name), "cookie")) an_stop(line, "To read a cookie, use cookie.get");
  if (name->len > 100) return NULL;
  snprintf(want, sizeof want, "%.*s", (int)name->len, name->data);
  return an_http_header(an_web_now->request, want, &value) ? an_view_text(value) : NULL;
}

static bool an_server_visitor_is_secure(int line) { (void)line; return an_web_now->request->secure || !strncmp(an_site_url, "https://", 8); }
static an_str *an_server_visitor_method(int line) { (void)line; return an_view_text(an_web_now->request->method); }
static an_str *an_server_visitor_path(int line) { (void)line; return an_keep(an_web_now->request->path); }

static an_str *an_server_visitor_query(int line) { // as it was sent
  (void)line;
  an_view all = an_web_now->request->target;
  const char *at = memchr(all.data, '?', (size_t)all.len);
  an_str *s = at ? an_view_text((an_view){at + 1, all.data + all.len - at - 1}) : NULL;
  return s ? s : an_from_c("");
}

static an_str *an_server_visitor_host(int line) {
  (void)line;
  an_view host;
  an_str *s = an_http_header(an_web_now->request, "host", &host) ? an_view_text(host) : NULL;
  return s ? s : an_from_c("");
}

static an_str *an_server_visitor_url(int line) {
  (void)line;
  an_buf b = {0};
  an_site_put_home(&b, an_web_now->request);
  an_put(&b, an_web_now->request->target.data, an_web_now->request->target.len);
  return an_buf_text(&b);
}

// The first language that the browser asks for, such as ur-PK.
static an_str *an_server_visitor_language(int line) {
  (void)line;
  an_view all;
  if (!an_http_header(an_web_now->request, "accept-language", &all)) return NULL;
  int64_t n = 0;
  while (n < all.len && n < 20 && ((all.data[n] | 32) >= 'a' && (all.data[n] | 32) <= 'z' ? true : all.data[n] == '-' || (all.data[n] >= '0' && all.data[n] <= '9'))) n++;
  return n ? an_view_text((an_view){all.data, n}) : NULL;
}

// What the browser says about itself. Anyone can write anything there.
static bool an_visitor_says(const char *what) {
  an_view who;
  return an_http_header(an_web_now->request, "user-agent", &who) && an_http_find(who, an_view_of(what));
}

static bool an_server_visitor_is_phone(int line) {
  (void)line;
  an_view says;
  if (an_http_header(an_web_now->request, "sec-ch-ua-mobile", &says)) return an_view_is(says, "?1");
  return an_visitor_says("iPhone") || an_visitor_says("iPod") || (an_visitor_says("Android") && an_visitor_says("Mobile")) || an_visitor_says("Windows Phone") || an_visitor_says("Opera Mini");
}

static an_str *an_visitor_first(const char *const (*all)[2], int count) {
  for (int i = 0; i < count; i++) if (an_visitor_says(all[i][0])) return an_from_c(all[i][1]);
  return NULL;
}

// Most browsers also write the names of others, so the special ones come first.
static an_str *an_server_visitor_browser(int line) {
  static const char *const all[][2] = {{"Edg/", "Edge"}, {"EdgA/", "Edge"}, {"EdgiOS/", "Edge"}, {"OPR/", "Opera"}, {"Opera", "Opera"}, {"SamsungBrowser/", "Samsung Internet"}, {"Firefox/", "Firefox"}, {"FxiOS/", "Firefox"}, {"CriOS/", "Chrome"}, {"Chrome/", "Chrome"}, {"Safari/", "Safari"}};
  (void)line;
  return an_visitor_first(all, sizeof all / sizeof *all);
}

static an_str *an_server_visitor_system(int line) {
  static const char *const all[][2] = {{"iPhone", "iOS"}, {"iPad", "iOS"}, {"iPod", "iOS"}, {"Android", "Android"}, {"CrOS", "ChromeOS"}, {"Windows", "Windows"}, {"Mac OS X", "macOS"}, {"Macintosh", "macOS"}, {"Linux", "Linux"}};
  (void)line;
  return an_visitor_first(all, sizeof all / sizeof *all);
}

// The page where the visitor followed a link. NULL when the browser does not say it.
static an_str *an_server_visitor_came_from(int line) {
  (void)line;
  an_view from;
  if (!an_http_header(an_web_now->request, "referer", &from) || !from.len || !an_utf8_ok(from.data, from.len)) return NULL;
  return an_view_text(from);
}

// Every program says itself who it is, so this can be wrong. Never use it to keep something safe.
static bool an_server_visitor_is_ai(int line) {
  (void)line;
  an_view who;
  if (!an_http_header(an_web_now->request, "user-agent", &who)) return false;
  for (size_t i = 0; i < sizeof an_site_ai / sizeof *an_site_ai; i++) {
    int64_t n = (int64_t)strlen(an_site_ai[i]);
    for (int64_t k = 0; k + n <= who.len; k++) if (an_view_same((an_view){who.data + k, n}, an_view_of(an_site_ai[i]))) return true;
  }
  return false;
}

// "name: value" of every header, without the ones that hold a login.
static an_list *an_server_visitor_headers(const an_type *t, int line) {
  (void)line;
  an_list *l = an_new_list(t, 0);
  const an_http_parser *p = an_web_now->request->parser;
  for (int i = 0; p && i < p->count; i++) {
    an_view name = an_http_header_name(p, i), value = an_http_header_value(p, i);
    if (an_view_same(name, an_view_of("cookie")) || an_view_same(name, an_view_of("authorization"))) continue;
    an_buf b = {0};
    an_put(&b, name.data, name.len);
    an_put_c(&b, ": ");
    an_put(&b, value.data, value.len);
    if (!an_utf8_ok(b.data, b.len)) { free(b.data); continue; }
    an_str *s = an_buf_text(&b);
    an_list_add(&l, &s);
  }
  return l;
}

// ---------- The program itself ----------

#ifdef _WIN32
#define AN_WEB_SYSTEM "Windows"
#elif defined(__APPLE__)
#define AN_WEB_SYSTEM "macOS"
#else
#define AN_WEB_SYSTEM "Linux"
#endif
static const char *an_lang_version = ""; // the compiler gives it

static int64_t an_web_began, an_web_visits;
static int64_t an_web_open(void) {
  int64_t open = an_web_server ? an_web_server->count : 0;
  for (int k = 0; an_cores && k < an_cores->count; k++) if (k != an_core) open += an_cores->open[k];
  return open;
}
static int64_t an_web_port(void) { return an_web_server ? an_web_server->port : 0; }
static int64_t an_server_server_port(int line) { (void)line; return an_web_port(); }
static int64_t an_server_server_uptime(int line) { (void)line; return an_web_began ? (an_net_ms() - an_web_began) / 1000 : 0; }
static int64_t an_server_server_visits(int line) { (void)line; return an_cores ? __atomic_load_n(&an_cores->visits, __ATOMIC_RELAXED) : an_web_visits; }
static int64_t an_server_server_connections(int line) { (void)line; return an_web_open(); }
static an_str *an_server_server_system(int line) { (void)line; return an_from_c(AN_WEB_SYSTEM); }
static an_str *an_server_server_version(int line) { (void)line; return an_from_c(an_lang_version); }

static void an_web_send_own(an_str *text, const char *type) {
  if (an_web_now->sent) an_release(an_web_now->sent);
  an_web_now->sent = text;
  snprintf(an_web_now->sent_type, sizeof an_web_now->sent_type, "%s", type);
}

static void an_server_send_text(an_str *text, const an_str *type, int line) {
  char b[100] = "text/plain; charset=utf-8";
  if (type) an_web_read_type(type, b, line);
  an_web_send_own(an_keep(text), b);
}

// Tells the browser to save the answer as a file. Only the last part of a path is used as its name.
static void an_web_download_name(const an_str *name) {
  an_buf plain = {0}, full = {0};
  int64_t from = 0;
  for (int64_t i = 0; i < name->len; i++) if (strchr("/\\", name->data[i]) && name->data[i]) from = i + 1;
  an_put_c(&plain, "attachment; filename=\"");
  for (int64_t i = from; i < name->len; i++) {
    unsigned char ch = (unsigned char)name->data[i];
    char code[4];
    bool safe = (ch >= '0' && ch <= '9') || (an_lower((char)ch) >= 'a' && an_lower((char)ch) <= 'z') || (ch && strchr("-_.", ch));
    if ((ch & 0xC0) != 0x80) an_put(&plain, safe || ch == ' ' ? (char *)&ch : "_", 1);
    snprintf(code, sizeof code, safe ? "%c" : "%%%02X", ch);
    an_put_c(&full, code);
  }
  an_put_c(&plain, "\"; filename*=UTF-8''");
  if (full.len) an_put(&plain, full.data, full.len);
  an_http_set_header(an_web_now->response, an_view_of("Content-Disposition"), (an_view){plain.data, plain.len});
  free(plain.data);
  free(full.data);
}

// Excel runs a cell that starts with = + - or @ as a formula. A ' in front stops that. Numbers and
// phone numbers stay as they are.
static void an_web_put_cell(an_buf *b, const an_str *s) {
  bool formula = s->len && strchr("=+-@\t\r", s->data[0]) && s->data[0], quote = false, number = s->len && s->data[0] != '=' && s->data[0] != '@';
  for (int64_t i = 0; i < s->len; i++) {
    char ch = s->data[i];
    quote |= ch == ',' || ch == '"' || ch == '\n' || ch == '\r' || ch == ';' || ch == '\t';
    number &= (ch >= '0' && ch <= '9') || ch == ' ' || ch == '.' || (!i && (ch == '+' || ch == '-'));
  }
  if (quote) an_put_c(b, "\"");
  if (formula && !number) an_put_c(b, "'");
  for (int64_t i = 0; i < s->len; i++) {
    if (s->data[i] == '"') an_put_c(b, "\"");
    an_put(b, s->data + i, 1);
  }
  if (quote) an_put_c(b, "\"");
}

static void an_server_send_csv(const an_type *t, const an_list *rows, const an_str *name, int line) {
  (void)line;
  an_buf b = {0};
  const an_type *row = t->item;
  an_put_c(&b, "\xEF\xBB\xBF"); // without this mark, Excel does not know that it is UTF-8
  for (int64_t r = -1; r < rows->len; r++) {
    const char *object = r < 0 ? NULL : ((char *const *)rows->data)[r];
    bool first = true;
    for (int i = 0; i < row->field_count; i++) {
      const an_field *f = &row->fields[i];
      if (f->is_private) continue;
      if (!first) an_put_c(&b, ",");
      first = false;
      if (!object) { an_put_c(&b, f->name); continue; }
      const void *place = object + f->offset;
      if (an_is_null(f->type, place)) continue;
      place = an_inside(f->type, place);
      if (f->type->kind == AN_TEXT) an_web_put_cell(&b, *(an_str *const *)place);
      else {
        an_str *s = f->type->kind == AN_BOOL ? an_text_bool(*(const bool *)place) : f->type->kind == AN_INT ? an_text_int(*(const int64_t *)place)
                  : f->type->kind == AN_FLOAT ? an_text_float(*(const double *)place) : an_text_dec(*(const an_dec *)place);
        an_put(&b, s->data, s->len);
        an_release(s);
      }
    }
    an_put_c(&b, "\r\n");
  }
  an_str *normal = name ? NULL : an_from_c("table.csv");
  an_web_download_name(name ? name : normal);
  if (normal) an_release(normal);
  an_web_send_own(an_buf_text(&b), "text/csv; charset=utf-8");
}

// sendBytes(data, name: "orders.xlsx"). The browser saves it, and never shows it as a page.
static void an_server_send_bytes(const an_str *data, const an_str *name, int line) {
  (void)line;
  an_str *normal = name ? NULL : an_from_c("file");
  an_web_download_name(name ? name : normal);
  if (normal) an_release(normal);
  an_web_send_own(an_keep((an_str *)data), "application/octet-stream");
}

// ---------- Log ----------

// One line for each request. Without what comes after `?`, because that can be private.
#define AN_WEB_LOG_FILE "app.log"
#define AN_WEB_LOG_MOST (1 << 20) // bytes. Then the file becomes app.log.old, and a new one starts
#define AN_WEB_SLOW 1000          // milliseconds

// The `fail` lines of the program, with only their fixed words. The last one has the place 0.
typedef struct { int place; const char *text; } an_web_fail_text;
static const an_web_fail_text *an_web_fail_texts;

// One line of app.log, for `asaan logs`. The address is the one in the code, such as /orders/{id}. Values of visitors
// are left out: those in a `fail`, and what stands in quotes or in =( ) in a message of Asaan or of the database.
static void an_web_save_log(const char *kind, const an_web_route *route, int at, int64_t ms, const char *message, int64_t len) {
  if (!an_web_setup.save || !route || an_web_testing) return;
  int line = at;
  const char *file = an_file_at(&line);
  bool is_fail = false;
  for (const an_web_fail_text *f = an_web_fail_texts; at && f && f->place; f++) {
    if (f->place != at) continue;
    is_fail = true;
    message = f->text ? f->text : "This `fail` has a text that is made while the program runs, so it is not saved here";
    len = (int64_t)strlen(message);
    break;
  }
  an_buf b = {0};
  char head[80], place[400] = "";
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  strftime(head, sizeof head, "%Y-%m-%d %H:%M:%S", t ? t : &(struct tm){.tm_mday = 1});
  if (line > 0) snprintf(place, sizeof place, "%.300s, line %d", file, line);
  an_put_c(&b, head);
  an_put_c(&b, "\t"), an_put_c(&b, kind);
  an_put_c(&b, "\t"), an_put_c(&b, route->method), an_put_c(&b, " "), an_put_c(&b, route->path);
  an_put_c(&b, "\t"), an_put_c(&b, place);
  snprintf(head, sizeof head, "\t%lld\t", (long long)ms);
  an_put_c(&b, head);
  char quote = 0;
  if (is_fail) for (int64_t i = 0; i < len && i < 1000; i++) an_put(&b, (unsigned char)message[i] < 0x20 ? " " : &message[i], 1);
  else for (int64_t i = 0; i < len && i < 1000; i++) {
    char c = message[i];
    if (quote) {
      if (c == quote) quote = 0, an_put(&b, &c, 1);
      continue;
    }
    bool starts = c == '"' || (c == '\'' && (!i || !isalnum((unsigned char)message[i - 1]))); // not the one in: doesn't
    if (c == '(' && i && message[i - 1] == '=') quote = ')', an_put(&b, "(...", 4); // PostgreSQL: Key (email)=(a@b.c) is there already
    else if (starts && memchr(message + i + 1, c, (size_t)(len - i - 1))) quote = c, an_put(&b, &c, 1), an_put_c(&b, "...");
    else an_put(&b, (unsigned char)c < 0x20 ? " " : &c, 1);
  }
  an_put_c(&b, "\n");
  if (an_cores) an_cores_lock();
  FILE *f = fopen(AN_WEB_LOG_FILE, "ab");
  if (f) {
    fseek(f, 0, SEEK_END);
    if (ftell(f) > AN_WEB_LOG_MOST) {
      fclose(f);
      remove(AN_WEB_LOG_FILE ".old");
      rename(AN_WEB_LOG_FILE, AN_WEB_LOG_FILE ".old");
      f = fopen(AN_WEB_LOG_FILE, "ab");
    }
    if (f) fwrite(b.data, 1, (size_t)b.len, f), fclose(f);
  }
  if (an_cores) an_cores_unlock();
  free(b.data);
}

static void an_numbers_count(const an_web_call *c, int status, int64_t ms); // see numbers.h
static void an_numbers_start(void);
static void an_web_log(const an_web_call *c, int status, int64_t started) {
  int64_t took = an_net_ms() - started;
  bool stays = c->route && (c->route->is_stream || c->route->socket || c->room);
  an_numbers_count(c, status, stays ? 0 : took);
  if (took >= AN_WEB_SLOW && !stays) an_web_save_log("slow", c->route, 0, took, "", 0);
  if (!an_web_setup.log) return;
  const an_http_request *r = c->request;
  an_view rest = r->target, path;
  an_view_next(&rest, '?', &path);
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  fprintf(stderr, "%02d:%02d:%02d %s %.*s %.*s %d %lld ms\n", t ? t->tm_hour : 0, t ? t->tm_min : 0, t ? t->tm_sec : 0, c->address, (int)r->method.len, r->method.data,
          (int)(path.len > 300 ? 300 : path.len), path.data, status, (long long)(an_net_ms() - started));
}

// Frees what this file keeps for one visit, or at the end for the whole program.
static void an_web_free_visit(an_web_call *c) {
  an_http_pairs_free(&c->mistakes);
  an_http_pairs_free(&c->row_mistakes);
  an_http_pairs_free(&c->given);
  free(c->mistake_text.data);
  if (c->sent) an_release(c->sent);
  if (c->folder) an_release(c->folder), an_release(c->file);
  if (c->zip) c->zip_free(c->zip);
  if (c->room) an_release(c->room);
  an_http_parts_free(&c->files);
  if (c->note_now) an_web_note_free(c->note_now), free(c->note_now);
}

static void an_web_setup_end(void) {
  for (int i = 0; i < AN_WEB_NOTES; i++) an_web_note_free(&an_web_notes[i]);
  if (an_web_setup.proxies) an_release(an_web_setup.proxies);
  an_wipe(&an_web_setup, sizeof an_web_setup);
}

#endif
