// http.get, http.post and the others: what the program sees of fetch.h.
#ifndef AN_CLIENT_H
#define AN_CLIENT_H
#include "values.h"
#include "fetch.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct {
  const char *method;
  an_str *url, *body;    // `body` is NULL for GET and DELETE
  bool is_json;          // the body, else it is plain text
  bool is_bytes;         // the body, or any kind of data
  bool any_answer;       // the program reads reply.bytes, so the answer may be a picture. Its text is then empty
  bool known_host;       // the name of the server is written in the code, so no visitor can choose it
  const an_map *query, *headers; // from text to text, or NULL
  int64_t timeout_ms;
} an_ask;

static void an_ask_put_part(an_bytes *b, const an_str *s) { // everything special becomes %XX
  for (int64_t i = 0; i < s->len; i++) {
    unsigned char c = (unsigned char)s->data[i];
    char code[4];
    bool plain = (c >= '0' && c <= '9') || (an_lower((char)c) >= 'a' && an_lower((char)c) <= 'z') || (c && strchr("-_.~", c));
    an_grow_add(b, code, snprintf(code, sizeof code, plain ? "%c" : "%%%02X", c));
  }
}

static void an_ask_url(an_bytes *b, const an_ask *a) {
  const char *hash = a->url->len ? memchr(a->url->data, '#', (size_t)a->url->len) : NULL;
  int64_t len = hash ? hash - a->url->data : a->url->len;
  bool more = len && memchr(a->url->data, '?', (size_t)len);
  an_grow_add(b, a->url->data, len);
  for (int64_t i = 0; a->query && i < a->query->used; i++) {
    if (!a->query->hashes[i]) continue;
    an_grow_add(b, more ? "&" : "?", 1);
    more = true;
    an_ask_put_part(b, a->query->keys[i].s);
    an_grow_add(b, "=", 1);
    an_ask_put_part(b, ((an_str **)a->query->values)[i]);
  }
}

// Names in small letters. When a name comes more than once, its values are joined with a comma.
static an_map *an_ask_headers(const an_http_pairs *from, const an_type *type) {
  an_map *m = an_new_map(type);
  for (int i = 0; i < from->count; i++) {
    an_key key = {.s = an_change_case(from->items[i].name, false)};
    an_str **old = an_map_get(m, key), *comma = an_from_c(", ");
    an_str *value = old ? an_join(3, (an_str *[]){*old, comma, from->items[i].value}) : an_keep(from->items[i].value);
    an_release(comma);
    an_map_set(&m, key, &value);
  }
  return m;
}

// Every complete answer is good, also with status 404 or 500. After a failure nothing is given.
static void an_ask_server(const an_ask *a, int64_t *status, an_str **text, an_str **bytes, an_map **headers, const an_type *map, int line) {
  an_http_pairs sent = {0};
  an_bytes url = {0};
  an_fetch_answer answer = {0};
  an_fetch_error e = {0};
  bool ok = true, has_type = false;
  if (a->timeout_ms < 1 || a->timeout_ms > 86400000) an_stop(line, "timeoutMs must be from 1 to 86400000 (one day)");
  for (int64_t i = 0; a->headers && i < a->headers->used; i++) {
    if (!a->headers->hashes[i]) continue;
    an_str *name = a->headers->keys[i].s;
    has_type |= an_view_is(an_str_view(name), "content-type");
    ok &= an_http_pairs_add(&sent, an_keep(name), an_keep(((an_str **)a->headers->values)[i]));
  }
  if (a->body && !has_type) ok &= an_http_pairs_add(&sent, an_from_c("Content-Type"), an_from_c(a->is_json ? "application/json" : a->is_bytes ? "application/octet-stream" : "text/plain; charset=utf-8"));
  an_ask_url(&url, a);
  ok &= !url.failed;
  if (!ok) an_no_memory();
  an_fetch_options o = {.method = a->method, .headers = &sent, .time_ms = (int)a->timeout_ms, .public_only = an_visiting, .known_server = a->known_host};
  if (a->body) o.body = an_str_view(a->body);
  ok = an_fetch((an_view){url.data, url.len}, &o, &answer, &e);
  const char *problem = e.message, *kind = e.kind == AN_FETCH_BAD_INPUT ? "badInput" : e.kind == AN_FETCH_NOT_ALLOWED ? "notAllowed" : "network";
  if (ok && !(*text = an_view_text((an_view){answer.body.data, answer.body.len})) && a->any_answer) {
    *text = an_new_text(0), *bytes = an_new_text(answer.body.len);
    memcpy((*bytes)->data, answer.body.data, (size_t)answer.body.len);
  } else if (ok && *text) *bytes = an_keep(*text);
  else if (ok) ok = false, problem = "The answer of the other server is not text";
  if (ok) *status = answer.status, *headers = an_ask_headers(&answer.headers, map);
  else an_fail_as(kind, an_from_c(problem), line);
  an_fetch_answer_free(&answer);
  an_http_pairs_free(&sent);
  an_grow_free(&url);
}

#pragma GCC diagnostic pop
#endif
