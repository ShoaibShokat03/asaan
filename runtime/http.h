// An HTTP/1.1 server. One thread waits for all connections at once, so a slow visitor
// does not hold up the others. HTTPS is not included: put a trusted HTTPS server in front.
// Programs that use this must be linked with -lws2_32.
#ifndef AN_HTTP_H
#define AN_HTTP_H
#ifndef AN_JSON_H // already there when the compiler joins the files into one
#include "json.h"
#endif
#include <time.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { const char *data; int64_t len; } an_view; // part of someone else's memory

typedef struct {
  int max_line;         // the first line, and each header line
  int max_headers;
  int max_header_bytes; // all header lines together
  int64_t max_body;
  int max_connections;
  int64_t max_memory;   // for requests and answers of all connections together
  int header_ms;        // the whole first line and headers must arrive in this time
  int body_ms, send_ms; // plus one second for every 4 KB that was really moved
  int idle_ms;          // how long an unused connection stays open
} an_http_limits;
static const an_http_limits an_http_normal = {8192, 100, 32768, 1 << 20, 1000, 256 << 20, 10000, 20000, 20000, 15000};

// ---------- Small helpers ----------

static an_view an_view_of(const char *s) { return (an_view){s, (int64_t)strlen(s)}; }

// Text for the program, or NULL when it is not valid UTF-8.
static an_str *an_view_text(an_view v) {
  if (!an_utf8_ok(v.data, v.len)) return NULL;
  an_str *s = an_new_text(v.len);
  if (v.len) memcpy(s->data, v.data, (size_t)v.len);
  return s;
}

static char an_lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool an_view_same(an_view a, an_view b) { // ignores upper and lower case
  if (a.len != b.len) return false;
  for (int64_t i = 0; i < a.len; i++)
    if (an_lower(a.data[i]) != an_lower(b.data[i])) return false;
  return true;
}

static bool an_view_is(an_view v, const char *word) { return an_view_same(v, an_view_of(word)); }

static an_view an_view_trim(an_view v) {
  while (v.len && (*v.data == ' ' || *v.data == '\t')) v.data++, v.len--;
  while (v.len && (v.data[v.len - 1] == ' ' || v.data[v.len - 1] == '\t')) v.len--;
  return v;
}

// Takes the part before `mark` off the front of `rest`. False when nothing is left.
static bool an_view_next(an_view *rest, char mark, an_view *part) {
  if (!rest->data) return false;
  const char *found = rest->len ? memchr(rest->data, mark, (size_t)rest->len) : NULL;
  *part = (an_view){rest->data, found ? found - rest->data : rest->len};
  *rest = found ? (an_view){found + 1, rest->len - part->len - 1} : (an_view){0};
  return true;
}

static bool an_http_is_name(an_view v) { // the letters allowed in header names, cookie names and methods
  for (int64_t i = 0; i < v.len; i++) {
    char c = v.data[i], low = an_lower(c);
    if (!((low >= 'a' && low <= 'z') || (c >= '0' && c <= '9') || (c && strchr("!#$%&'*+-.^_`|~", c)))) return false;
  }
  return v.len > 0;
}

static bool an_http_is_value(an_view v) { // no line breaks or other control characters
  for (int64_t i = 0; i < v.len; i++)
    if (((unsigned char)v.data[i] < 0x20 && v.data[i] != '\t') || v.data[i] == 0x7F) return false;
  return true;
}

// Turns %41 into A. NULL if a code is wrong or the result is not valid UTF-8.
static an_str *an_http_decode(an_view v, bool plus_is_space) {
  int64_t len = v.len;
  for (int64_t i = 0; i < v.len; i++)
    if (v.data[i] == '%') {
      if (v.len - i < 3 || an_hex_digit(v.data[i + 1]) < 0 || an_hex_digit(v.data[i + 2]) < 0) return NULL;
      len -= 2;
      i += 2;
    }
  an_str *s = an_new_text(len);
  char *to = s->data;
  for (int64_t i = 0; i < v.len; i++) {
    char c = v.data[i];
    if (c == '%') c = (char)(an_hex_digit(v.data[i + 1]) * 16 + an_hex_digit(v.data[i + 2])), i += 2;
    else if (c == '+' && plus_is_space) c = ' ';
    *to++ = c;
  }
  if (an_utf8_ok(s->data, len)) return s;
  an_release(s);
  return NULL;
}

// ---------- Names with values: queries and forms ----------

#define AN_HTTP_MOST_PAIRS 1000
typedef struct { an_str *name, *value; } an_http_pair;
typedef struct { an_http_pair *items; int count, room; } an_http_pairs;

static void an_http_pairs_free(an_http_pairs *p) {
  for (int i = 0; i < p->count; i++) {
    an_release(p->items[i].name);
    an_release(p->items[i].value);
  }
  free(p->items);
  *p = (an_http_pairs){0};
}

// Takes over both texts, also when it fails.
static bool an_http_pairs_add(an_http_pairs *p, an_str *name, an_str *value) {
  if (name && value && p->count == p->room) {
    int room = p->room ? p->room * 2 : 8;
    an_http_pair *items = realloc(p->items, (size_t)room * sizeof *items);
    if (items) p->items = items, p->room = room;
  }
  if (name && value && p->count < p->room) {
    p->items[p->count++] = (an_http_pair){name, value};
    return true;
  }
  if (name) an_release(name);
  if (value) an_release(value);
  return false;
}

// Reads a=1&b=2. False when something in it is wrong; then `out` is empty.
static bool an_http_read_pairs(an_view text, an_http_pairs *out) {
  an_view part;
  *out = (an_http_pairs){0};
  while (an_view_next(&text, '&', &part)) {
    if (!part.len) continue;
    an_view name, value = part;
    an_view_next(&value, '=', &name);
    if (!value.data) value = (an_view){"", 0};
    if (out->count == AN_HTTP_MOST_PAIRS || !an_http_pairs_add(out, an_http_decode(name, true), an_http_decode(value, true))) {
      an_http_pairs_free(out);
      return false;
    }
  }
  return true;
}

// The first value with this name, or NULL. It still belongs to `p`.
static an_str *an_http_pairs_get(const an_http_pairs *p, const char *name) {
  size_t len = strlen(name);
  for (int i = 0; i < p->count; i++)
    if (p->items[i].name->len == (int64_t)len && !memcmp(p->items[i].name->data, name, len)) return p->items[i].value;
  return NULL;
}

// ---------- Reading a request, in pieces of any size ----------

typedef enum {
  AN_HTTP_FIRST_LINE, AN_HTTP_HEADERS, AN_HTTP_BODY, AN_HTTP_CHUNK_SIZE, AN_HTTP_CHUNK, AN_HTTP_CHUNK_END, AN_HTTP_TRAILERS,
  AN_HTTP_DONE, AN_HTTP_BAD
} an_http_state;

typedef struct { int name, name_len, value, value_len; } an_http_place; // positions in `head`

typedef struct {
  an_http_limits limits;
  an_http_state state;
  int status;         // for AN_HTTP_BAD: the answer to send, and why
  const char *reason;
  an_bytes head;       // the lines so far, without their line breaks
  int line;           // where the current line starts in `head`
  int header_bytes, trailers;
  bool skipped_empty, old_version, keep_alive, expects_continue;
  int method_len, target_len;
  an_str *path;       // decoded
  an_http_pairs query;
  an_http_place *headers;
  int count, room;
  an_bytes body;
  int64_t left;       // of the body, or of this chunk
} an_http_parser;

static void an_http_parser_start(an_http_parser *p, const an_http_limits *limits) {
  *p = (an_http_parser){.limits = limits ? *limits : an_http_normal};
}

static void an_http_parser_free(an_http_parser *p) {
  an_grow_free(&p->head);
  an_grow_free(&p->body);
  if (p->path) an_release(p->path);
  an_http_pairs_free(&p->query);
  free(p->headers);
  an_http_parser_start(p, &p->limits);
}

static bool an_http_bad(an_http_parser *p, int status, const char *reason) {
  p->state = AN_HTTP_BAD;
  p->status = status;
  p->reason = reason;
  return false;
}

static bool an_http_no_memory(an_http_parser *p) { return an_http_bad(p, 503, "The server is busy"); }

static an_view an_http_header_name(const an_http_parser *p, int i) { return (an_view){p->head.data + p->headers[i].name, p->headers[i].name_len}; }
static an_view an_http_header_value(const an_http_parser *p, int i) { return (an_view){p->head.data + p->headers[i].value, p->headers[i].value_len}; }

// A decoded path must mean the same to everyone who reads it: no hidden `/`, `..` or control characters.
static bool an_http_path_ok(an_view raw, const an_str *path) {
  int64_t slashes = 0;
  for (int64_t i = 0; i < raw.len; i++) slashes += raw.data[i] == '/';
  for (int64_t i = 0; i < path->len; i++) {
    unsigned char c = (unsigned char)path->data[i];
    if (c < 0x20 || c == 0x7F || c == '\\') return false;
    slashes -= c == '/';
  }
  an_view rest = {path->data, path->len}, part;
  while (an_view_next(&rest, '/', &part))
    if (an_view_is(part, ".") || an_view_is(part, "..")) return false;
  return !slashes && !(path->len > 1 && path->data[1] == '/');
}

static bool an_http_first_line(an_http_parser *p, an_view line) {
  an_view method, target;
  an_view_next(&line, ' ', &method);
  if (!an_http_is_name(method) || method.len > 32 || !an_view_next(&line, ' ', &target) || !line.data) return an_http_bad(p, 400, "The first line is not correct");
  if (line.len != 8 || memcmp(line.data, "HTTP/", 5) || line.data[6] != '.' || line.data[5] < '0' || line.data[5] > '9' || line.data[7] < '0' || line.data[7] > '9')
    return an_http_bad(p, 400, "The first line is not correct");
  if (line.data[5] != '1') return an_http_bad(p, 505, "Only HTTP/1.1 and HTTP/1.0 work here");
  p->old_version = line.data[7] == '0';
  if (method.len == 7 && !memcmp(method.data, "CONNECT", 7)) return an_http_bad(p, 501, "This server is not a proxy");
  for (int64_t i = 0; i < target.len; i++)
    if (target.data[i] < 0x21 || target.data[i] > 0x7E || target.data[i] == '#') return an_http_bad(p, 400, "The address has a character that is not allowed");
  bool star = target.len == 1 && *target.data == '*' && method.len == 7 && !memcmp(method.data, "OPTIONS", 7);
  if (!star && (!target.len || *target.data != '/')) return an_http_bad(p, 400, "The address must start with /");
  p->method_len = (int)method.len;
  p->target_len = (int)target.len;
  an_view query = target, path;
  an_view_next(&query, '?', &path);
  p->path = an_http_decode(path, false);
  if (!p->path || !an_http_path_ok(path, p->path)) return an_http_bad(p, 400, "The address is not correct");
  if (!an_http_read_pairs(query, &p->query)) return an_http_bad(p, 400, "The part of the address after ? is not correct");
  p->state = AN_HTTP_HEADERS;
  return true;
}

// Splits `Name: value`. A space before the colon makes the name wrong, which is on purpose:
// servers that disagree about such lines can be tricked into seeing different requests.
static bool an_http_split_header(an_http_parser *p, an_view line, an_view *name, an_view *value) {
  *value = line;
  an_view_next(value, ':', name);
  if (!value->data || !an_http_is_name(*name)) return an_http_bad(p, 400, "A header line is not correct");
  *value = an_view_trim(*value);
  return an_http_is_value(*value) || an_http_bad(p, 400, "A header has a character that is not allowed");
}

static bool an_http_header_line(an_http_parser *p, an_view line) {
  an_view name, value;
  if (!an_http_split_header(p, line, &name, &value)) return false;
  if (p->count >= p->limits.max_headers) return an_http_bad(p, 431, "There are too many headers");
  if (p->count == p->room) {
    int room = p->room ? p->room * 2 : 16;
    an_http_place *headers = realloc(p->headers, (size_t)room * sizeof *headers);
    if (!headers) return an_http_no_memory(p);
    p->headers = headers;
    p->room = room;
  }
  const char *start = p->head.data;
  p->headers[p->count++] = (an_http_place){(int)(name.data - start), (int)name.len, (int)(value.data - start), (int)value.len};
  return true;
}

static bool an_http_length(an_view v, int64_t *out) { // only digits, and no extra 0 in front
  if (!v.len || v.len > 18 || (v.len > 1 && *v.data == '0')) return false;
  *out = 0;
  for (int64_t i = 0; i < v.len; i++) {
    if (v.data[i] < '0' || v.data[i] > '9') return false;
    *out = *out * 10 + (v.data[i] - '0');
  }
  return true;
}

static bool an_http_host_ok(an_view v) {
  for (int64_t i = 0; i < v.len; i++) {
    char low = an_lower(v.data[i]);
    if (!((low >= 'a' && low <= 'z') || (low >= '0' && low <= '9') || strchr(".-_:[]", low))) return false;
  }
  return true;
}

// All headers are here. Decides how long the body is; any doubt is an error.
static bool an_http_headers_done(an_http_parser *p) {
  int hosts = 0, lengths = 0, codings = 0;
  bool chunked = false;
  int64_t length = 0;
  p->keep_alive = !p->old_version;
  for (int i = 0; i < p->count; i++) {
    an_view name = an_http_header_name(p, i), value = an_http_header_value(p, i), word;
    if (an_view_is(name, "host")) {
      if (hosts++ || !an_http_host_ok(value)) return an_http_bad(p, 400, "The Host header is not correct");
    } else if (an_view_is(name, "content-length")) {
      if (lengths++ || !an_http_length(value, &length)) return an_http_bad(p, 400, "The Content-Length header is not correct");
    } else if (an_view_is(name, "transfer-encoding")) {
      if (codings++) return an_http_bad(p, 400, "The Transfer-Encoding header is not correct");
      chunked = an_view_is(value, "chunked");
    } else if (an_view_is(name, "connection")) {
      while (an_view_next(&value, ',', &word))
        if (an_view_is(an_view_trim(word), "close")) p->keep_alive = false;
    } else if (an_view_is(name, "expect")) {
      if (!an_view_is(value, "100-continue")) return an_http_bad(p, 417, "The Expect header asks for something unknown");
      p->expects_continue = !p->old_version;
    }
  }
  if (!hosts && !p->old_version) return an_http_bad(p, 400, "The Host header is missing");
  if (codings && (lengths || p->old_version)) return an_http_bad(p, 400, "The length of the body is not clear");
  if (codings && !chunked) return an_http_bad(p, 501, "Only the chunked Transfer-Encoding works here");
  if (length > p->limits.max_body) return an_http_bad(p, 413, "The request is too big");
  p->left = length;
  p->state = codings ? AN_HTTP_CHUNK_SIZE : length ? AN_HTTP_BODY : AN_HTTP_DONE;
  return true;
}

static bool an_http_chunk_size(an_http_parser *p, an_view line) {
  uint64_t size = 0;
  int64_t i = 0;
  for (; i < line.len && an_hex_digit(line.data[i]) >= 0; i++) {
    if (i == 16) return an_http_bad(p, 400, "A chunk size is not correct");
    size = size * 16 + (uint64_t)an_hex_digit(line.data[i]);
  }
  an_view extra = {line.data + i, line.len - i}; // allowed by the standard, and ignored
  if (!i || (extra.len && *extra.data != ';') || !an_http_is_value(extra)) return an_http_bad(p, 400, "A chunk size is not correct");
  if (size > (uint64_t)(p->limits.max_body - p->body.len)) return an_http_bad(p, 413, "The request is too big");
  p->left = (int64_t)size;
  p->state = size ? AN_HTTP_CHUNK : AN_HTTP_TRAILERS;
  return true;
}

static void an_http_line(an_http_parser *p) {
  an_view line = {p->head.data + p->line, p->head.len - p->line}, name, value;
  if (p->state == AN_HTTP_FIRST_LINE) {
    if (line.len) an_http_first_line(p, line);
    else if (p->skipped_empty) an_http_bad(p, 400, "The first line is empty");
    else p->skipped_empty = true;
  } else if (p->state == AN_HTTP_HEADERS) {
    if (line.len) an_http_header_line(p, line);
    else an_http_headers_done(p);
  } else {
    if (p->state == AN_HTTP_CHUNK_SIZE) an_http_chunk_size(p, line);
    else if (p->state == AN_HTTP_CHUNK_END) {
      if (line.len) an_http_bad(p, 400, "A chunk is longer than its size");
      else p->state = AN_HTTP_CHUNK_SIZE;
    } else if (!line.len) p->state = AN_HTTP_DONE;
    else if (++p->trailers > p->limits.max_headers) an_http_bad(p, 431, "There are too many headers");
    else an_http_split_header(p, line, &name, &value); // checked, but not used
    p->head.len = p->line; // these lines are not kept
  }
  p->line = (int)p->head.len;
}

// Reads from `data` until the request is complete or wrong. Gives how much it used;
// the rest belongs to the next request.
static int64_t an_http_feed(an_http_parser *p, const char *data, int64_t len) {
  int64_t i = 0;
  while (i < len && p->state < AN_HTTP_DONE) {
    if (p->state == AN_HTTP_BODY || p->state == AN_HTTP_CHUNK) {
      int64_t n = len - i < p->left ? len - i : p->left;
      if (!an_grow_add(&p->body, data + i, n)) { an_http_no_memory(p); break; }
      i += n;
      p->left -= n;
      if (!p->left) p->state = p->state == AN_HTTP_BODY ? AN_HTTP_DONE : AN_HTTP_CHUNK_END;
      continue;
    }
    char c = data[i++];
    int64_t length = p->head.len - p->line;
    bool after_return = length && p->head.data[p->head.len - 1] == '\r';
    bool first = p->state == AN_HTTP_FIRST_LINE, header = p->state == AN_HTTP_HEADERS || p->state == AN_HTTP_TRAILERS;
    int most = first || header ? p->limits.max_line : 256;
    if (after_return != (c == '\n')) an_http_bad(p, 400, "Lines must end with \\r\\n");
    else if (c == '\n') {
      p->head.len--;
      an_http_line(p);
    } else if (!c) an_http_bad(p, 400, "The request has a character that is not allowed");
    else if (length + (c != '\r') > most) {
      if (first) an_http_bad(p, 414, "The address is too long");
      else if (header) an_http_bad(p, 431, "A header is too long");
      else an_http_bad(p, 400, "A chunk size is not correct");
    } else if (header && ++p->header_bytes > p->limits.max_header_bytes) an_http_bad(p, 431, "The headers are too big");
    else if (!an_grow_add(&p->head, &c, 1)) an_http_no_memory(p);
  }
  return i;
}

// ---------- The request, as the program sees it ----------

// Everything here is only valid until the handler returns.
typedef struct {
  an_view method, target; // as sent
  an_str *path;           // decoded, always starts with / (or is * for OPTIONS)
  const an_http_pairs *query;
  an_view body;
  const char *address;    // of the visitor
  const an_http_parser *parser;
} an_http_request;

static an_http_request an_http_request_of(const an_http_parser *p, const char *address) {
  const char *head = p->head.data;
  return (an_http_request){{head, p->method_len}, {head + p->method_len + 1, p->target_len}, p->path, &p->query, {p->body.data ? p->body.data : "", p->body.len}, address, p};
}

// The first header with this name. False when there is none.
static bool an_http_header(const an_http_request *r, const char *name, an_view *value) {
  for (int i = 0; i < r->parser->count; i++)
    if (an_view_is(an_http_header_name(r->parser, i), name)) return *value = an_http_header_value(r->parser, i), true;
  return false;
}

// A new text, or NULL. Cookies that are not written correctly are skipped.
static an_str *an_http_cookie(const an_http_request *r, const char *want) {
  for (int i = 0; i < r->parser->count; i++) {
    if (!an_view_is(an_http_header_name(r->parser, i), "cookie")) continue;
    an_view rest = an_http_header_value(r->parser, i), part, name;
    while (an_view_next(&rest, ';', &part)) {
      an_view value = part;
      an_view_next(&value, '=', &name);
      name = an_view_trim(name);
      if (!value.data || name.len != (int64_t)strlen(want) || !name.len || memcmp(name.data, want, (size_t)name.len)) continue;
      an_str *text = an_view_text(an_view_trim(value));
      if (text) return text;
    }
  }
  return NULL;
}

// Reads a normal form. False when the body is something else, or is not correct.
static bool an_http_form(const an_http_request *r, an_http_pairs *out) {
  an_view type, first;
  *out = (an_http_pairs){0};
  if (!an_http_header(r, "content-type", &type)) return false;
  an_view_next(&type, ';', &first);
  return an_view_is(an_view_trim(first), "application/x-www-form-urlencoded") && an_http_read_pairs(r->body, out);
}

// ---------- The answer ----------

typedef struct {
  int status;
  an_http_pairs headers;
  an_bytes body;
} an_http_response;

static void an_http_response_free(an_http_response *r) {
  an_http_pairs_free(&r->headers);
  an_grow_free(&r->body);
}

static an_view an_str_view(const an_str *s) { return (an_view){s->data, s->len}; }

static bool an_http_add_header(an_http_response *r, an_view name, an_view value) {
  static const char *const ours[] = {"content-length", "transfer-encoding", "connection", "date", "keep-alive", "trailer", "upgrade"};
  if (!an_http_is_name(name) || !an_http_is_value(value)) return false;
  for (size_t i = 0; i < sizeof ours / sizeof *ours; i++)
    if (an_view_is(name, ours[i])) return false;
  an_str *text = an_view_text(value);
  return text && an_http_pairs_add(&r->headers, an_view_text(name), text);
}

// Sets a header, replacing an older or default one. An empty value means: do not send it.
// False for a line break or other control character, and for headers that the server sets itself.
static bool an_http_set_header(an_http_response *r, an_view name, an_view value) {
  int before = r->headers.count;
  if (!an_http_add_header(r, name, value)) return false;
  an_http_pair *h = r->headers.items;
  int kept = 0;
  for (int i = 0; i <= before; i++) {
    if (i < before && an_view_same(an_str_view(h[i].name), name)) {
      an_release(h[i].name);
      an_release(h[i].value);
    } else h[kept++] = h[i];
  }
  r->headers.count = kept;
  return true;
}

typedef struct {
  int64_t max_age;       // in seconds. 0: until the browser closes. -1: delete the cookie
  bool also_over_http;   // normally only sent over HTTPS (and to localhost)
  bool scripts_can_read; // normally hidden from scripts
  bool same_site_only;   // not even sent when someone follows a link from another site
} an_http_cookie_rules;

// `rules` can be NULL for the safe ones. False when the name or value has a letter that cookies cannot hold.
static bool an_http_set_cookie(an_http_response *r, an_view name, an_view value, const an_http_cookie_rules *rules) {
  static const an_http_cookie_rules normal;
  if (!rules) rules = &normal;
  if (!an_http_is_name(name)) return false;
  for (int64_t i = 0; i < value.len; i++)
    if (value.data[i] < 0x21 || value.data[i] > 0x7E || strchr("\",;\\", value.data[i])) return false;
  an_bytes g = {0};
  char age[48] = "";
  if (rules->max_age) snprintf(age, sizeof age, "; Max-Age=%lld", (long long)(rules->max_age < 0 ? 0 : rules->max_age));
  an_grow_add(&g, name.data, name.len);
  an_grow_add(&g, "=", 1);
  an_grow_add(&g, value.data, value.len);
  const char *parts[] = {"; Path=/", age, rules->also_over_http ? "" : "; Secure", rules->scripts_can_read ? "" : "; HttpOnly", rules->same_site_only ? "; SameSite=Strict" : "; SameSite=Lax"};
  for (int i = 0; i < 5; i++) an_grow_add(&g, parts[i], (int64_t)strlen(parts[i]));
  bool ok = !g.failed && an_http_add_header(r, an_view_of("Set-Cookie"), (an_view){g.data, g.len});
  an_grow_free(&g);
  return ok;
}

static bool an_http_write(an_http_response *r, an_view text) { return an_grow_add(&r->body, text.data, text.len); }

// Replaces the body. `type` is for example "text/html; charset=utf-8".
static bool an_http_send(an_http_response *r, int status, const char *type, an_view body) {
  r->status = status;
  an_grow_free(&r->body);
  return an_http_set_header(r, an_view_of("Content-Type"), an_view_of(type)) && an_http_write(r, body);
}

// Sends the visitor to another page of this site. False for other sites, so that a link
// like /login?next=//bad.example cannot lead people away.
static bool an_http_go_to(an_http_response *r, an_view to) {
  if (!to.len || *to.data != '/' || (to.len > 1 && (to.data[1] == '/' || to.data[1] == '\\'))) return false;
  an_bytes g = {0};
  for (int64_t i = 0; i < to.len; i++) {
    unsigned char c = (unsigned char)to.data[i];
    char b[4];
    if (c < 0x20 || c == 0x7F) return an_grow_free(&g), false;
    snprintf(b, sizeof b, c == ' ' || c > 0x7F ? "%%%02X" : "%c", c);
    an_grow_add(&g, b, (int64_t)strlen(b));
  }
  bool ok = !g.failed && an_http_set_header(r, an_view_of("Location"), (an_view){g.data, g.len});
  an_grow_free(&g);
  if (ok) r->status = 303;
  return ok;
}

static const char *an_http_status_name(int status) {
  static const struct { int status; const char *name; } names[] = {
      {200, "OK"}, {201, "Created"}, {202, "Accepted"}, {204, "No Content"}, {206, "Partial Content"}, {301, "Moved Permanently"}, {302, "Found"}, {303, "See Other"},
      {304, "Not Modified"}, {307, "Temporary Redirect"}, {308, "Permanent Redirect"}, {400, "Bad Request"}, {401, "Unauthorized"}, {403, "Forbidden"},
      {404, "Not Found"}, {405, "Method Not Allowed"}, {408, "Request Timeout"}, {409, "Conflict"}, {410, "Gone"}, {413, "Content Too Large"}, {414, "URI Too Long"},
      {415, "Unsupported Media Type"}, {417, "Expectation Failed"}, {422, "Unprocessable Content"}, {429, "Too Many Requests"},
      {431, "Request Header Fields Too Large"}, {500, "Internal Server Error"}, {501, "Not Implemented"}, {503, "Service Unavailable"}, {505, "HTTP Version Not Supported"}};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    if (names[i].status == status) return names[i].name;
  return "Other";
}

static void an_http_put_header(an_bytes *out, const char *name, const char *value) {
  an_grow_add(out, name, (int64_t)strlen(name));
  an_grow_add(out, ": ", 2);
  an_grow_add(out, value, (int64_t)strlen(value));
  an_grow_add(out, "\r\n", 2);
}

// Writes the whole answer. False when there is not enough memory.
static bool an_http_answer_bytes(const an_http_response *r, bool only_headers, bool keep_alive, an_bytes *out) {
  static const char *const safe[][2] = {
      {"Content-Type", "text/plain; charset=utf-8"},
      {"Cache-Control", "no-store"},
      {"X-Content-Type-Options", "nosniff"},
      {"X-Frame-Options", "SAMEORIGIN"},
      {"Referrer-Policy", "same-origin"},
      {"Content-Security-Policy", "object-src 'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'self'"}};
  static const char days[] = "SunMonTueWedThuFriSat", months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char b[128];
  if (r->body.failed) return false;
  an_grow_add(out, b, snprintf(b, sizeof b, "HTTP/1.1 %d %s\r\n", r->status, an_http_status_name(r->status)));
  time_t now = time(NULL);
  struct tm *t = gmtime(&now);
  if (t) {
    snprintf(b, sizeof b, "%.3s, %02d %.3s %d %02d:%02d:%02d GMT", days + 3 * t->tm_wday, t->tm_mday, months + 3 * t->tm_mon, 1900 + t->tm_year, t->tm_hour, t->tm_min, t->tm_sec);
    an_http_put_header(out, "Date", b);
  }
  bool no_body = r->status == 204 || r->status == 304;
  if (!no_body) {
    snprintf(b, sizeof b, "%lld", (long long)r->body.len);
    an_http_put_header(out, "Content-Length", b);
  }
  an_http_put_header(out, "Connection", keep_alive ? "keep-alive" : "close");
  for (size_t i = 0; i < sizeof safe / sizeof *safe; i++) {
    bool replaced = no_body && !i;
    for (int k = 0; k < r->headers.count && !replaced; k++) replaced = an_view_is(an_str_view(r->headers.items[k].name), safe[i][0]);
    if (!replaced) an_http_put_header(out, safe[i][0], safe[i][1]);
  }
  for (int i = 0; i < r->headers.count; i++) {
    const an_http_pair *h = &r->headers.items[i];
    if (!h->value->len) continue;
    an_grow_add(out, h->name->data, h->name->len);
    an_grow_add(out, ": ", 2);
    an_grow_add(out, h->value->data, h->value->len);
    an_grow_add(out, "\r\n", 2);
  }
  an_grow_add(out, "\r\n", 2);
  if (!only_headers && !no_body) an_grow_add(out, r->body.data, r->body.len);
  return !out->failed;
}

// ---------- Sockets: the only part that knows the operating system ----------

#ifdef _WIN32
// runtime.h declares this one in its own way, so hide the official one.
#define SetUnhandledExceptionFilter an_hidden_SetUnhandledExceptionFilter
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#undef SetUnhandledExceptionFilter
#ifndef WSA_FLAG_NO_HANDLE_INHERIT
#define WSA_FLAG_NO_HANDLE_INHERIT 0x80
#endif

typedef SOCKET an_net;
typedef WSAPOLLFD an_net_wait; // .fd, .events and .revents, as on Linux
#define AN_NO_NET INVALID_SOCKET
#define AN_NET_LATER (-2) // nothing can be moved right now

static int64_t an_net_ms(void) { return (int64_t)GetTickCount64(); }
static void an_net_close(an_net s) { closesocket(s); }
static void an_net_end(an_net s) { shutdown(s, SD_SEND); } // says that nothing more will be sent

static int an_net_read(an_net s, char *to, int len) {
  int n = recv(s, to, len, 0);
  return n >= 0 ? n : WSAGetLastError() == WSAEWOULDBLOCK ? AN_NET_LATER : -1;
}

static int an_net_write(an_net s, const char *from, int64_t len) {
  int n = send(s, from, len > 65536 ? 65536 : (int)len, 0);
  return n >= 0 ? n : WSAGetLastError() == WSAEWOULDBLOCK ? AN_NET_LATER : -1;
}

static void an_net_poll(an_net_wait *list, int count, int ms) {
  bool any = false;
  for (int i = 0; i < count; i++) any = any || list[i].fd != AN_NO_NET;
  if (!any) Sleep((DWORD)ms); // WSAPoll refuses to wait for nothing
  else if (WSAPoll(list, (ULONG)count, ms) < 0) {
    for (int i = 0; i < count; i++) list[i].revents = 0;
    Sleep(10);
  }
}

static an_net an_net_accept(an_net listener, char address[46]) {
  struct sockaddr_storage from;
  int size = sizeof from;
  u_long on = 1;
  an_net s = accept(listener, (struct sockaddr *)&from, &size);
  if (s == AN_NO_NET) return s;
  BOOL yes = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
  if (ioctlsocket(s, FIONBIO, &on) || getnameinfo((struct sockaddr *)&from, size, address, 46, NULL, 0, NI_NUMERICHOST)) {
    closesocket(s);
    return AN_NO_NET;
  }
  return s;
}

// Port 0 picks a free one; *port then says which.
static an_net an_net_listen(const char *address, int *port, const char **reason) {
  static bool started;
  WSADATA data;
  if (!started && WSAStartup(MAKEWORD(2, 2), &data)) return *reason = "The network does not work on this computer", AN_NO_NET;
  started = true;
  char number[16];
  snprintf(number, sizeof number, "%d", *port);
  struct addrinfo hints = {.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV, .ai_socktype = SOCK_STREAM}, *found;
  if (*port < 0 || *port > 65535 || getaddrinfo(address, number, &hints, &found)) return *reason = "This address or port is not correct", AN_NO_NET;
  an_net s;
  bool ok, exclusive = true;
  int code;
  // With "exclusive", no other program on this computer can take over the port. But then a port
  // with old, closed connections is refused for some minutes, so a stopped website could not start
  // again. The normal way allows that, and still refuses a port that is really in use.
again:
  s = WSASocketW(found->ai_family, SOCK_STREAM, IPPROTO_TCP, NULL, 0, WSA_FLAG_OVERLAPPED | WSA_FLAG_NO_HANDLE_INHERIT);
  BOOL yes = 1;
  u_long on = 1;
  struct sockaddr_storage at;
  int size = sizeof at;
  ok = s != AN_NO_NET && (!exclusive || !setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&yes, sizeof yes)) && !ioctlsocket(s, FIONBIO, &on) &&
       !bind(s, found->ai_addr, (int)found->ai_addrlen) && !listen(s, SOMAXCONN) && !getsockname(s, (struct sockaddr *)&at, &size);
  code = ok ? 0 : WSAGetLastError();
  if (code == WSAEADDRINUSE && exclusive) {
    closesocket(s);
    exclusive = false;
    goto again;
  }
  freeaddrinfo(found);
  if (ok) {
    *port = ntohs(at.ss_family == AF_INET6 ? ((struct sockaddr_in6 *)&at)->sin6_port : ((struct sockaddr_in *)&at)->sin_port);
    return s;
  }
  *reason = code == WSAEADDRINUSE || code == WSAEACCES ? "Another program already uses this port, or it is not allowed" : "The server could not start on this address";
  if (s != AN_NO_NET) closesocket(s);
  return AN_NO_NET;
}
#else
#error "Add the socket calls for this system here"
#endif

// ---------- The server ----------

typedef void (*an_http_handler)(const an_http_request *request, an_http_response *response, void *data);

typedef enum { AN_CONN_READING, AN_CONN_SENDING, AN_CONN_ENDING } an_conn_state;

typedef struct {
  an_net net;
  an_conn_state state;
  an_http_parser parser;
  char *input;       // received, but not read yet
  int input_at, input_len;
  an_bytes output;
  int64_t sent, since, not_before, memory;
  int answers;
  bool busy;         // a request has started to arrive
  bool in_body, said_continue, keep, dead;
  char address[46];
} an_http_conn;

typedef struct {
  an_http_limits limits;
  an_http_handler handler;
  void *data;
  int port;
  volatile bool stopping;
  an_net listener;
  an_net_wait *waits;
  an_http_conn **conns;
  int count;
  int64_t memory;
  char buffer[16384];
} an_http_server;

static void an_http_reply(an_http_server *s, an_http_conn *c, const an_http_response *r, bool only_headers, bool keep) {
  c->keep = keep && !s->stopping;
  if (!an_http_answer_bytes(r, only_headers, c->keep, &c->output)) {
    c->dead = true;
    return;
  }
  an_http_parser_free(&c->parser);
  c->state = AN_CONN_SENDING;
  c->sent = 0;
  c->since = an_net_ms();
}

static void an_http_reply_error(an_http_server *s, an_http_conn *c, int status, const char *reason) {
  an_http_response r = {0};
  an_http_send(&r, status, "text/plain; charset=utf-8", an_view_of(reason));
  an_http_reply(s, c, &r, false, false);
  an_http_response_free(&r);
}

static void an_http_run_handler(an_http_server *s, an_http_conn *c) {
  an_http_request request = an_http_request_of(&c->parser, c->address);
  an_http_response r = {.status = 200};
  s->handler(&request, &r, s->data);
  bool head = request.method.len == 4 && !memcmp(request.method.data, "HEAD", 4);
  if (r.status < 200 || r.status > 599 || r.body.failed) {
    an_http_response_free(&r);
    r = (an_http_response){0};
    an_http_send(&r, 500, "text/plain; charset=utf-8", an_view_of("Something went wrong"));
  }
  an_http_reply(s, c, &r, head, c->parser.keep_alive);
  an_http_response_free(&r);
}

// Moves a connection as far as it can go without waiting.
static void an_conn_go(an_http_server *s, an_http_conn *c) {
  while (!c->dead) {
    if (c->state == AN_CONN_SENDING) {
      for (int i = 0; i < 16 && c->sent < c->output.len; i++) { // at most 1 MB, then others get a turn
        int n = an_net_write(c->net, c->output.data + c->sent, c->output.len - c->sent);
        if (n == AN_NET_LATER) return;
        if (n < 0) c->dead = true;
        if (n < 0) return;
        c->sent += n;
      }
      if (c->sent < c->output.len) return;
      an_grow_free(&c->output);
      c->answers++;
      c->since = an_net_ms();
      c->busy = c->in_body = c->said_continue = false;
      c->state = c->keep ? AN_CONN_READING : AN_CONN_ENDING;
      // Closing at once could destroy the answer before the visitor has read it.
      if (!c->keep) an_net_end(c->net);
    }
    if (c->state == AN_CONN_ENDING || !c->input_len) return;
    if (!c->busy && c->answers) c->since = an_net_ms();
    c->busy = true;
    int used = (int)an_http_feed(&c->parser, c->input + c->input_at, c->input_len);
    c->input_at += used;
    c->input_len -= used;
    if (!c->input_len) {
      free(c->input);
      c->input = NULL;
      c->input_at = 0;
    }
    an_http_parser *p = &c->parser;
    if (p->state == AN_HTTP_BAD) an_http_reply_error(s, c, p->status, p->reason);
    else if (p->state == AN_HTTP_DONE) an_http_run_handler(s, c);
    else {
      if (p->state > AN_HTTP_HEADERS && !c->in_body) c->in_body = true, c->since = an_net_ms();
      if (c->in_body && p->expects_continue && !c->said_continue) {
        static const char go_on[] = "HTTP/1.1 100 Continue\r\n\r\n";
        c->said_continue = true;
        if (!p->body.len && an_net_write(c->net, go_on, sizeof go_on - 1) != sizeof go_on - 1) c->dead = true;
      }
    }
  }
}

static void an_conn_read(an_http_server *s, an_http_conn *c) {
  int n = an_net_read(c->net, s->buffer, sizeof s->buffer);
  if (n == AN_NET_LATER) return;
  if (n <= 0) c->dead = true;
  else if (c->state == AN_CONN_READING) {
    c->input = malloc((size_t)n);
    if (!c->input) { c->dead = true; return; }
    memcpy(c->input, s->buffer, (size_t)n);
    c->input_at = 0;
    c->input_len = n;
    an_conn_go(s, c);
  }
}

static void an_conn_count_memory(an_http_server *s, an_http_conn *c) {
  int64_t now = c->input_at + c->input_len + c->parser.head.room + c->parser.body.room + c->output.room;
  s->memory += now - c->memory;
  c->memory = now;
}

static int64_t an_conn_deadline(const an_http_server *s, const an_http_conn *c) {
  const an_http_limits *l = &s->limits;
  if (c->state == AN_CONN_ENDING) return c->since + 2000;
  if (c->state == AN_CONN_SENDING) return c->since + l->send_ms + c->sent / 4;
  if (c->in_body) return c->since + l->body_ms + c->parser.body.len / 4;
  return c->since + (c->busy || !c->answers ? l->header_ms : l->idle_ms);
}

static void an_conn_free(an_http_server *s, int i) {
  an_http_conn *c = s->conns[i];
  an_net_close(c->net);
  s->memory -= c->memory;
  an_http_parser_free(&c->parser);
  an_grow_free(&c->output);
  free(c->input);
  free(c);
  s->conns[i] = s->conns[--s->count];
}

// The unused connection that has waited longest, or -1.
static int an_http_oldest_unused(const an_http_server *s) {
  int best = -1;
  int64_t before = an_net_ms() - 1000;
  for (int i = 0; i < s->count; i++) {
    const an_http_conn *c = s->conns[i];
    if (c->state != AN_CONN_READING || c->busy || (!c->answers && c->since > before)) continue;
    if (best < 0 || c->since < s->conns[best]->since) best = i;
  }
  return best;
}

static void an_http_accept_all(an_http_server *s) {
  for (int i = 0; i < 64; i++) {
    int unused = s->count < s->limits.max_connections ? -1 : an_http_oldest_unused(s);
    if (s->count >= s->limits.max_connections && unused < 0) return;
    char address[46];
    an_net net = an_net_accept(s->listener, address);
    if (net == AN_NO_NET) return;
    if (unused >= 0) an_conn_free(s, unused);
    an_http_conn *c = malloc(sizeof *c);
    if (!c) { an_net_close(net); return; }
    *c = (an_http_conn){.net = net, .since = an_net_ms()};
    memcpy(c->address, address, sizeof address);
    an_http_parser_start(&c->parser, &s->limits);
    s->conns[s->count++] = c;
  }
}

// Waits up to `ms` for something to happen, and handles it.
static void an_http_step(an_http_server *s, int ms) {
  int64_t now = an_net_ms(), until = now + ms;
  int count = s->count;
  bool room = count < s->limits.max_connections || an_http_oldest_unused(s) >= 0;
  s->waits[count] = (an_net_wait){.fd = room ? s->listener : AN_NO_NET, .events = POLLIN};
  for (int i = 0; i < count; i++) {
    an_http_conn *c = s->conns[i];
    bool rest = c->not_before > now;
    s->waits[i] = (an_net_wait){.fd = rest ? AN_NO_NET : c->net, .events = c->state == AN_CONN_SENDING ? POLLOUT : POLLIN};
    int64_t next = rest ? c->not_before : an_conn_deadline(s, c);
    if (next < until) until = next;
  }
  an_net_poll(s->waits, count + 1, until > now ? (int)(until - now) : 0);
  now = an_net_ms();
  for (int i = count - 1; i >= 0; i--) { // backwards, because removing one moves the last one here
    an_http_conn *c = s->conns[i];
    int seen = s->waits[i].revents;
    if (seen && c->state == AN_CONN_SENDING) {
      an_conn_go(s, c);
      // The visitor stopped sending but still reads. Without a rest, this would use a whole core.
      if (c->state == AN_CONN_SENDING && !(seen & POLLOUT)) c->not_before = now + 20;
    } else if (seen) an_conn_read(s, c);
    an_conn_count_memory(s, c);
    if (!c->dead && c->state == AN_CONN_READING && c->busy) {
      if (s->memory > s->limits.max_memory) an_http_reply_error(s, c, 503, "The server is busy");
      else if (now >= an_conn_deadline(s, c)) an_http_reply_error(s, c, 408, "The request took too long");
      if (c->state == AN_CONN_SENDING) {
        // What is left of this request must not be read as a new one.
        c->input_len = 0;
        an_conn_go(s, c);
      }
    } else if (now >= an_conn_deadline(s, c) || (s->stopping && c->state == AN_CONN_READING)) c->dead = true;
    an_conn_count_memory(s, c);
    if (c->dead) an_conn_free(s, i);
  }
  if (s->waits[count].revents) an_http_accept_all(s);
}

// Gives a server that is ready for an_http_run, or NULL and a reason. `address` and `limits` can be
// NULL: then only programs on this computer can connect. Port 0 picks a free port, see `port`.
static an_http_server *an_http_listen(const char *address, int port, const an_http_limits *limits, an_http_handler handler, void *data, const char **reason) {
  *reason = "There is not enough memory to start the server";
  an_http_server *s = malloc(sizeof *s);
  if (!s) return NULL;
  memset(s, 0, sizeof *s);
  s->limits = limits ? *limits : an_http_normal;
  s->handler = handler;
  s->data = data;
  s->port = port;
  s->waits = malloc(((size_t)s->limits.max_connections + 1) * sizeof *s->waits);
  s->conns = malloc((size_t)s->limits.max_connections * sizeof *s->conns);
  s->listener = s->waits && s->conns ? an_net_listen(address ? address : "127.0.0.1", &s->port, reason) : AN_NO_NET;
  if (s->listener != AN_NO_NET) return s;
  free(s->waits);
  free(s->conns);
  free(s);
  return NULL;
}

// Works until an_http_stop is called, gives open requests 5 seconds to finish, and frees the server.
static void an_http_run(an_http_server *s) {
  while (!s->stopping) an_http_step(s, 250);
  an_net_close(s->listener);
  s->listener = AN_NO_NET;
  for (int64_t end = an_net_ms() + 5000; s->count && an_net_ms() < end;) an_http_step(s, 50);
  while (s->count) an_conn_free(s, s->count - 1);
  free(s->waits);
  free(s->conns);
  free(s);
}

static void an_http_stop(an_http_server *s) { s->stopping = true; } // also from another thread

#pragma GCC diagnostic pop
#endif
