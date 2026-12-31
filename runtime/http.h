// An HTTP/1.1 and HTTP/2 server. One thread waits for all connections at once, and every request runs in its own
// task, so slow visitors and slow handlers do not hold up the others. HTTPS is in tls.h, and HTTP/2 in http2.h.
// Programs that use this must be linked with -lws2_32.
#ifndef AN_HTTP_H
#define AN_HTTP_H
#ifndef AN_JSON_H // already there when the compiler joins the files into one
#include "json.h"
#endif
#ifndef AN_TASK_H
#include "task.h"
#endif
#include "gzip.h"
#include "tls.h"
#include <ctype.h>
#include <time.h>
#ifdef _WIN32
__declspec(dllimport) int __cdecl rand_s(unsigned *); // only declared by Windows' own headers on request
#endif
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
  an_limits work;       // for each handler
} an_http_limits;
static const an_http_limits an_http_normal = {8192, 100, 32768, 1 << 20, 1000, 256 << 20, 10000, 20000, 20000, 15000, {.memory = 128 << 20, .time_ms = 30000, .run_ms = 5000}};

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
  // For fetch.h, which reads answers with the same code:
  bool answer, no_body, until_closed;
  int answer_status;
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
  bool answer = p->answer, no_body = p->no_body;
  an_http_parser_start(p, &p->limits);
  p->answer = answer;
  p->no_body = no_body;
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

static bool an_http_status_line(an_http_parser *p, an_view line) {
  const char *s = line.data;
  bool ok = line.len >= 12 && !memcmp(s, "HTTP/1.", 7) && (s[7] == '0' || s[7] == '1') && s[8] == ' ' && (line.len == 12 || s[12] == ' ') && an_http_is_value(line);
  int status = 0;
  for (int i = 9; ok && i < 12; i++) {
    ok = s[i] >= '0' && s[i] <= '9';
    status = status * 10 + (s[i] - '0');
  }
  if (!ok || status < 100 || status > 599) return an_http_bad(p, 400, "The first line is not correct");
  p->answer_status = status;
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
    } else if (an_view_is(name, "expect") && !p->answer) {
      if (!an_view_is(value, "100-continue")) return an_http_bad(p, 417, "The Expect header asks for something unknown");
      p->expects_continue = !p->old_version;
    }
  }
  if (!hosts && !p->old_version && !p->answer) return an_http_bad(p, 400, "The Host header is missing");
  if (codings && (lengths || p->old_version)) return an_http_bad(p, 400, "The length of the body is not clear");
  if (codings && !chunked) return an_http_bad(p, 501, "Only the chunked Transfer-Encoding works here");
  if (p->answer && (p->no_body || p->answer_status < 200 || p->answer_status == 204 || p->answer_status == 304)) {
    p->state = AN_HTTP_DONE;
    return true;
  }
  if (p->answer && !codings && !lengths) {
    p->until_closed = true;
    p->left = p->limits.max_body + 1;
    p->state = AN_HTTP_BODY;
    return true;
  }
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
    if (line.len && p->answer) an_http_status_line(p, line);
    else if (line.len) an_http_first_line(p, line);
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
      if (!p->left && p->until_closed) an_http_bad(p, 413, "The answer is too big");
      else if (!p->left) p->state = p->state == AN_HTTP_BODY ? AN_HTTP_DONE : AN_HTTP_CHUNK_END;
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
  bool secure;            // came over HTTPS to this program itself
  const an_str *yes;      // from a talk, see talk.h: the yes of the person for an action
  void *shown;            // from a talk: here come the parts of `show`
  struct an_work_step *work; // from the queue: this step of a task. See work.h
  int64_t as;             // with `work`, or from an agent: the number of the user who this is for
  bool looks;             // from a talk with `files` or `programs`: a tool that does not ask can change nothing
} an_http_request;

static an_http_request an_http_request_of(const an_http_parser *p, const char *address) {
  const char *head = p->head.data;
  return (an_http_request){{head, p->method_len}, {head + p->method_len + 1, p->target_len}, p->path, &p->query, {p->body.data ? p->body.data : "", p->body.len}, address, p, .secure = false};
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

// ---------- File uploads: multipart forms ----------

typedef struct {
  an_str *name;
  an_str *filename; // NULL for a normal field. Safe to use as a file name; empty when no file was chosen
  an_view type;     // what the visitor says it is, which proves nothing
  an_view data;     // inside the body of the request
} an_http_part;
typedef struct { an_http_part *items; int count, room; } an_http_parts;
typedef struct { int max_parts, max_files; int64_t max_file; } an_http_upload_limits;
static const an_http_upload_limits an_http_upload_normal = {100, 20, 10 << 20}; // `max_body` also counts

static void an_http_parts_free(an_http_parts *p) {
  for (int i = 0; i < p->count; i++) {
    an_release(p->items[i].name);
    if (p->items[i].filename) an_release(p->items[i].filename);
  }
  free(p->items);
  *p = (an_http_parts){0};
}

// Takes one `; name=value` or `; name="value"` off the front of `rest`. 1: found, 0: nothing left, -1: wrong.
static int an_http_param(an_view *rest, an_view *name, an_view *value) {
  an_view v = an_view_trim(*rest);
  if (!v.len) return 0;
  if (*v.data != ';') return -1;
  v = an_view_trim((an_view){v.data + 1, v.len - 1});
  const char *equal = v.len ? memchr(v.data, '=', (size_t)v.len) : NULL;
  if (!equal) return -1;
  *name = (an_view){v.data, equal - v.data};
  v = (an_view){equal + 1, v.len - name->len - 1};
  if (!an_http_is_name(*name)) return -1;
  bool quoted = v.len && *v.data == '"';
  if (quoted) v.data++, v.len--;
  const char *end = v.len ? memchr(v.data, quoted ? '"' : ';', (size_t)v.len) : NULL;
  if (quoted && !end) return -1;
  *value = (an_view){v.data, end ? end - v.data : v.len};
  if (!quoted) *value = an_view_trim(*value);
  if (!quoted && !an_http_is_name(*value)) return -1;
  int64_t used = end ? end - v.data + quoted : v.len;
  *rest = (an_view){v.data + used, v.len - used};
  return 1;
}

// Browsers write a quote and line breaks in names as %22, %0D and %0A, and nothing else.
static an_str *an_http_part_name(an_view v) {
  an_str *s = an_view_text(v);
  if (!s) return NULL;
  int64_t to = 0;
  for (int64_t i = 0; i < s->len; i++) {
    const char *c = s->data + i;
    bool code = *c == '%' && s->len - i >= 3;
    if (code && !memcmp(c, "%22", 3)) s->data[to++] = '"', i += 2;
    else if (code && (!memcmp(c, "%0D", 3) || !memcmp(c, "%0A", 3))) s->data[to++] = c[2] == 'D' ? '\r' : '\n', i += 2;
    else s->data[to++] = *c;
  }
  s->len = to;
  return s;
}

// Keeps the last part of a path, without letters and names that mean something special to Windows.
static an_str *an_http_safe_filename(an_view v) {
  static const char *const devices[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};
  for (int64_t i = v.len; i--;)
    if (v.data[i] == '/' || v.data[i] == '\\') { v = (an_view){v.data + i + 1, v.len - i - 1}; break; }
  while (v.len && (*v.data == '.' || *v.data == ' ')) v.data++, v.len--;
  while (v.len && (v.data[v.len - 1] == '.' || v.data[v.len - 1] == ' ')) v.len--;
  an_view base = v;
  an_view_next(&base, '.', &base);
  const char *dot = v.len ? memchr(v.data, '.', (size_t)v.len) : NULL;
  base = an_view_trim((an_view){v.data, dot ? dot - v.data : v.len});
  bool device = false;
  for (size_t i = 0; i < sizeof devices / sizeof *devices; i++) device = device || an_view_is(base, devices[i]);
  // COM1 and LPT1; also with the small raised digits, which Windows treats the same.
  device = device || (base.len > 3 && (an_view_is((an_view){base.data, 3}, "com") || an_view_is((an_view){base.data, 3}, "lpt")) && base.len < 6);
  if (!v.len) return an_from_c("file");
  an_str *s = an_new_text(v.len + device);
  char *to = s->data;
  if (device) *to++ = '_';
  for (int64_t i = 0; i < v.len; i++) {
    unsigned char c = (unsigned char)v.data[i];
    *to++ = c < 0x20 || c == 0x7F || strchr("<>:\"|?*", c) ? '_' : (char)c;
  }
  return s;
}

// Reads the header lines of one part. NULL when they are right, otherwise what is wrong.
static const char *an_http_part_headers(an_view head, an_http_part *part) {
  static const char wrong[] = "A header in the form is not correct";
  bool found = false;
  for (int lines = 0; head.len; lines++) {
    const char *end = memchr(head.data, '\r', (size_t)head.len); // `head` ends with \r\n
    if (lines == 10 || !end || end == head.data || end + 1 == head.data + head.len || end[1] != '\n') return wrong;
    an_view value = {head.data, end - head.data}, name, key, text;
    head = (an_view){end + 2, head.len - value.len - 2};
    an_view_next(&value, ':', &name);
    if (!value.data || !an_http_is_name(name) || !an_http_is_value(value)) return wrong;
    value = an_view_trim(value);
    if (an_view_is(name, "content-type")) part->type = value;
    if (an_view_is(name, "content-transfer-encoding") && !an_view_is(value, "binary") && !an_view_is(value, "8bit") && !an_view_is(value, "7bit")) return wrong;
    if (!an_view_is(name, "content-disposition")) continue;
    if (found || value.len < 9 || !an_view_is((an_view){value.data, 9}, "form-data")) return wrong;
    found = true;
    value = (an_view){value.data + 9, value.len - 9};
    for (int more; (more = an_http_param(&value, &key, &text));) {
      if (more < 0 || text.len > 255) return wrong;
      if (an_view_is(key, "name") && !part->name) {
        if (!(part->name = an_http_part_name(text))) return wrong;
      } else if (an_view_is(key, "filename") && !part->filename) {
        an_str *plain = an_http_part_name(text);
        if (!plain) return wrong;
        part->filename = text.len ? an_http_safe_filename((an_view){plain->data, plain->len}) : an_from_c("");
        an_release(plain);
      } else return wrong; // also `filename*`, which forms may not use
    }
  }
  return part->name ? NULL : "A part of the form has no name";
}

// Where `line` starts in `from`, or NULL.
static const char *an_http_find(an_view from, an_view line) {
  while (from.len >= line.len) {
    const char *at = memchr(from.data, *line.data, (size_t)(from.len - line.len + 1));
    if (!at) return NULL;
    if (!memcmp(at, line.data, (size_t)line.len)) return at;
    from = (an_view){at + 1, from.len - (at + 1 - from.data)};
  }
  return NULL;
}

static const char *an_http_parts_read(an_view body, an_view boundary, const an_http_upload_limits *limits, an_http_parts *out) {
  static const char cut[] = "The form is not complete, or not correct";
  char mark[80]; // the line between two parts
  int64_t len = 4 + boundary.len;
  if (!boundary.len || boundary.len > 70) return cut;
  for (int64_t i = 0; i < boundary.len; i++)
    if (!an_http_is_name((an_view){boundary.data + i, 1}) && !strchr("(),/:=? ", boundary.data[i])) return cut;
  memcpy(mark, "\r\n--", 4);
  memcpy(mark + 4, boundary.data, (size_t)boundary.len);
  if (body.len < len - 2 || memcmp(body.data, mark + 2, (size_t)len - 2)) return cut;
  body = (an_view){body.data + len - 2, body.len - len + 2};
  int files = 0;
  for (;;) { // `body` is just after a boundary
    if (body.len >= 2 && !memcmp(body.data, "--", 2)) return body.len == 2 || (body.len == 4 && !memcmp(body.data + 2, "\r\n", 2)) ? NULL : cut;
    if (body.len < 2 || memcmp(body.data, "\r\n", 2)) return cut;
    if (out->count == limits->max_parts) return "The form has too many parts";
    if (out->count == out->room) {
      int room = out->room ? out->room * 2 : 8;
      an_http_part *items = realloc(out->items, (size_t)room * sizeof *items);
      if (!items) return "The server is busy";
      out->items = items;
      out->room = room;
    }
    // The headers end at the first empty line. Its own \r\n belongs to the last header.
    an_view head = {body.data, body.len < 4096 ? body.len : 4096};
    const char *end = an_http_find(head, (an_view){"\r\n\r\n", 4});
    if (!end) return cut;
    an_http_part part = {.type = {"text/plain", 10}};
    const char *problem = an_http_part_headers((an_view){body.data + 2, end - body.data}, &part);
    if (problem || !part.name) {
      if (part.name) an_release(part.name);
      if (part.filename) an_release(part.filename);
      return problem ? problem : cut;
    }
    out->items[out->count] = part;
    out->count++;
    body = (an_view){end + 4, body.len - (end + 4 - body.data)};
    end = an_http_find(body, (an_view){mark, len});
    if (!end) return cut;
    out->items[out->count - 1].data = (an_view){body.data, end - body.data};
    if (part.filename && end - body.data > limits->max_file) return "A file is too big";
    if (part.filename && part.filename->len && ++files > limits->max_files) return "There are too many files";
    body = (an_view){end + len, body.len - (end + len - body.data)};
  }
}

// Reads a form with files. NULL when it is right; otherwise what to tell the visitor, with status 400.
// `limits` can be NULL. The parts are only valid as long as the request; free them with an_http_parts_free.
static const char *an_http_multipart(const an_http_request *r, const an_http_upload_limits *limits, an_http_parts *out) {
  an_view type, name, value, boundary = {0};
  *out = (an_http_parts){0};
  if (!an_http_header(r, "content-type", &type) || type.len < 19 || !an_view_is((an_view){type.data, 19}, "multipart/form-data")) return "This is not a form with files";
  type = (an_view){type.data + 19, type.len - 19};
  for (int more; (more = an_http_param(&type, &name, &value));) {
    if (more < 0 || (an_view_is(name, "boundary") && boundary.data)) return "The Content-Type header is not correct";
    if (an_view_is(name, "boundary")) boundary = value;
  }
  const char *problem = an_http_parts_read(r->body, boundary, limits ? limits : &an_http_upload_normal, out);
  if (problem) an_http_parts_free(out);
  return problem;
}

// The first part with this name, or NULL.
static const an_http_part *an_http_parts_get(const an_http_parts *p, const char *name) {
  for (int i = 0; i < p->count; i++)
    if (p->items[i].name->len == (int64_t)strlen(name) && !memcmp(p->items[i].name->data, name, strlen(name))) return &p->items[i];
  return NULL;
}

// ---------- The answer ----------

typedef struct {
  int status;
  an_http_pairs headers;
  an_bytes body;
  bool as_is;                // never compress it: HEAD gets the size of the file
  struct an_http_conn *conn; // for answers in pieces
  char note[160];            // see `nicer` in an_http_server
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
      {415, "Unsupported Media Type"}, {417, "Expectation Failed"}, {422, "Unprocessable Content"}, {426, "Upgrade Required"}, {429, "Too Many Requests"},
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

enum { AN_HTTP_IN_CHUNKS = -1, AN_HTTP_UNTIL_CLOSED = -2 }; // when the length is not known

// Writes the status and headers. False when there is not enough memory.
static bool an_http_head_bytes(const an_http_response *r, int64_t length, bool keep_alive, an_bytes *out) {
  static const char *const safe[][2] = {
      {"Content-Type", "text/plain; charset=utf-8"},
      {"Cache-Control", "no-store"},
      {"X-Content-Type-Options", "nosniff"},
      {"X-Frame-Options", "SAMEORIGIN"},
      {"Referrer-Policy", "same-origin"},
      {"Content-Security-Policy", "object-src 'none'; base-uri 'self'; form-action 'self'; frame-ancestors 'self'"}};
  static const char days[] = "SunMonTueWedThuFriSat", months[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  char b[128];
  an_grow_room(out, 1000 + (length > 0 && length < 65536 ? length : 0)); // most answers fit
  if (r->status == 200) an_grow_add(out, "HTTP/1.1 200 OK\r\n", 17);
  else an_grow_add(out, b, snprintf(b, sizeof b, "HTTP/1.1 %d %s\r\n", r->status, an_http_status_name(r->status)));
  static time_t last; // many answers go out in the same second
  static char date[128];
  time_t now = time(NULL);
  struct tm *t = now == last ? NULL : gmtime(&now);
  if (now == last) an_http_put_header(out, "Date", date);
  else if (t) {
    snprintf(date, sizeof date, "%.3s, %02d %.3s %d %02d:%02d:%02d GMT", days + 3 * t->tm_wday, t->tm_mday, months + 3 * t->tm_mon, 1900 + t->tm_year, t->tm_hour, t->tm_min, t->tm_sec);
    last = now;
    an_http_put_header(out, "Date", date);
  }
  bool no_body = r->status == 204 || r->status == 304;
  if (!no_body && length >= 0) {
    an_http_put_header(out, "Content-Length", an_write_int(length, b));
  } else if (!no_body && length == AN_HTTP_IN_CHUNKS) an_http_put_header(out, "Transfer-Encoding", "chunked");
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
  return an_grow_add(out, "\r\n", 2);
}

// Writes the whole answer. False when there is not enough memory.
static bool an_http_answer_bytes(const an_http_response *r, bool only_headers, bool keep_alive, an_bytes *out) {
  if (r->body.failed || !an_http_head_bytes(r, r->body.len, keep_alive, out)) return false;
  return only_headers || r->status == 204 || r->status == 304 || an_grow_add(out, r->body.data, r->body.len);
}

// ---------- Sockets that visitors connect to ----------

#ifdef _WIN32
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
  if (!an_net_start()) return *reason = "The network does not work on this computer", AN_NO_NET;
  char number[16];
  snprintf(number, sizeof number, "%d", *port);
  struct addrinfo hints = {.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV, .ai_socktype = SOCK_STREAM}, *found;
  if (*port < 0 || *port > 65535 || getaddrinfo(address, number, &hints, &found)) return *reason = "This address or port is not correct", AN_NO_NET;
  BOOL yes = 1;
  struct sockaddr_storage at;
  int size = sizeof at, code;
  an_net s;
  bool ok, exclusive = true;
  // With "exclusive", no other program on this computer can take over the port. But then a port
  // with old, closed connections is refused for some minutes, so a stopped website could not start
  // again. The normal way allows that, and still refuses a port that is really in use.
again:
  s = an_net_new(found->ai_family, SOCK_STREAM);
  ok = s != AN_NO_NET && (!exclusive || !setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&yes, sizeof yes)) &&
       !bind(s, found->ai_addr, (int)found->ai_addrlen) && !listen(s, -1000) && !getsockname(s, (struct sockaddr *)&at, &size);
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
#include "posix_http.h"
#endif

// ---------- The server ----------

// Runs in its own task, so it may wait. A mistake in it ends only this request.
typedef void (*an_http_handler)(const an_http_request *request, an_http_response *response, void *data);

// Makes the answer after a mistake, and writes the reason down for the owner of the site. Does not wait.
typedef void (*an_http_mistake)(const an_http_request *request, an_http_response *response, void *data, int status, const char *reason, int line);

typedef enum { AN_CONN_READING, AN_CONN_WORKING, AN_CONN_SENDING, AN_CONN_ENDING, AN_CONN_GREETING } an_conn_state;

// Also one request of an HTTP/2 connection: then `stream` is set, and `net` and `tls` are not.
typedef struct an_http_conn {
  struct an_http_server *server;
  an_net net;
  an_tls *tls;                 // NULL without HTTPS
  struct an_h2 *two;           // this connection speaks HTTP/2, see http2.h
  struct an_h2_stream *stream;
  an_conn_state state;
  an_http_parser parser;
  char *input;       // received, but not read yet
  int input_at, input_len;
  an_bytes output;
  int64_t sent, since, not_before, memory;
  int answers;
  bool busy;         // a request has started to arrive
  bool in_body, said_continue, keep, dead;
  int seen;          // what the last wait found
  int greeting;      // what the start of HTTPS waits for
  an_root *task;     // the handler, while it runs
  an_http_request request;
  an_http_response response;
  an_http_response plain; // from `mistake`, while `nicer` runs
  bool nicer;
  bool only_headers, streaming, chunked;
  int64_t stream_left; // -1: not known
  char address[46];
} an_http_conn;

typedef struct an_http_server {
  an_source source; // must be first
  an_http_limits limits;
  an_http_handler handler;
  an_http_mistake mistake;
  an_http_handler nicer; // can be NULL. Runs in a task when `mistake` left a note, for a better answer that may fail too
  void *data;
  int port;
  volatile bool stopping;
  int64_t stop_at;  // when open requests are cancelled
  an_task *runner;  // waits in an_http_run
  an_net listener;
  an_http_conn **conns;
  int count;
  int64_t memory;
  int streams;      // of all HTTP/2 connections together
  an_tls_keys *keys; // NULL: no HTTPS. New connections use these
  int64_t keys_seen; // when the files of the certificate were looked at
  an_root *keys_task;
  char buffer[16384];
} an_http_server;

// ---------- With or without HTTPS ----------

static int an_conn_in(an_http_conn *c, char *to, int len) { return c->tls ? an_tls_read(c->tls, to, len) : an_net_read(c->net, to, len); }
static int an_conn_out(an_http_conn *c, const char *from, int64_t len) { return c->tls ? an_tls_write(c->tls, from, len) : an_net_write(c->net, from, len); }

// Something is here already, so the network must not be waited for.
static bool an_conn_has(const an_http_conn *c) { return c->tls && an_tls_has(c->tls); }

// Nothing more will be sent.
static void an_conn_bye(an_http_conn *c) {
  if (c->tls) an_tls_end(c->tls);
  an_net_end(c->net);
}

// See http2.h.
static void an_h2_reply(an_http_conn *c, const an_http_response *r, bool only_headers);
static bool an_h2_head(an_http_conn *c, const an_http_response *r);
static bool an_h2_put(an_http_conn *c, const char *data, int64_t len);
static void an_h2_go(an_http_conn *c);

static void an_http_reply(an_http_server *s, an_http_conn *c, const an_http_response *r, bool only_headers, bool keep) {
  c->keep = keep && !s->stopping;
  if (c->stream) {
    an_h2_reply(c, r, only_headers);
    return;
  }
  if (!an_http_answer_bytes(r, only_headers, c->keep, &c->output)) {
    c->dead = true;
    return;
  }
  an_http_parser_free(&c->parser);
  c->state = AN_CONN_SENDING;
  c->sent = c->not_before = 0;
  c->since = an_net_ms();
}

static void an_http_reply_error(an_http_server *s, an_http_conn *c, int status, const char *reason) {
  an_http_response r = {0};
  an_http_send(&r, status, "text/plain; charset=utf-8", an_view_of(reason));
  an_http_reply(s, c, &r, false, false);
  an_http_response_free(&r);
}

// ---------- When something goes wrong ----------

// Where the reasons go, one line each. A program can put its own function here.
static void an_http_log_normal(const char *line) { fprintf(stderr, "%s\n", line), fflush(stderr); }
static void (*an_http_log)(const char *line) = an_http_log_normal;

// The visitor only sees that something went wrong, and an id. The log has the same id and the reason.
static void an_http_went_wrong(const an_http_request *q, an_http_response *r, void *data, int status, const char *reason, int line) {
  (void)data;
  const char *file = an_file_at(&line);
  unsigned a = 0, b = 0;
  char id[20], text[700], where[300] = "";
  rand_s(&a), rand_s(&b);
  snprintf(id, sizeof id, "%08x%08x", a, b);
  time_t now = time(NULL);
  struct tm *t = gmtime(&now);
  if (line) snprintf(where, sizeof where, " in %.200s, line %d", file, line);
  an_view target = q->target, path = {0}; // what comes after ? can be secret
  an_view_next(&target, '?', &path);
  int len = t ? (int)strftime(text, sizeof text, "%Y-%m-%d %H:%M:%SZ ", t) : 0;
  snprintf(text + len, sizeof text - (size_t)len, "error %s: %.200s%s (%.*s %.*s)", id, reason, where, (int)q->method.len, q->method.data, (int)(path.len < 200 ? path.len : 200), path.data);
  for (char *c = text; *c; c++)
    if ((unsigned char)*c < 0x20 || *c == 0x7F) *c = ' '; // one line each, also with strange reasons
  an_http_log(text);
  an_view accept;
  bool html = an_http_header(q, "accept", &accept) && an_http_find(accept, an_view_of("text/html"));
  snprintf(text, sizeof text, html ? "<!doctype html>\n<html lang=\"en\"><meta charset=\"utf-8\"><title>Something went wrong</title>\n<h1>Something went wrong</h1>\n<p>Error id: %s</p>\n</html>\n"
                                   : "Something went wrong\nError id: %s\n", id);
  an_http_pairs_free(&r->headers);
  an_http_send(r, status, html ? "text/html; charset=utf-8" : "text/plain; charset=utf-8", an_view_of(text));
}

// ---------- Answers that are sent in pieces, while the handler works ----------

// Sends everything, and lets other tasks work meanwhile. Too slow visitors are cut off, as with other answers.
static bool an_conn_put(an_http_conn *c, const char *data, int64_t len) {
  int64_t start = an_net_ms();
  if (c->stream) return an_h2_put(c, data, len);
  for (int64_t sent = 0; sent < len && !c->dead;) {
    int64_t until = start + c->server->limits.send_ms + sent / 4;
    int n = an_conn_out(c, data + sent, len - sent);
    if (n >= 0) sent += n;
    else if (n != AN_NET_LATER || an_net_ms() >= until) c->dead = true;
    // The visitor stopped sending but still reads. Without a rest, this would use a whole core.
    else if ((n = an_wait_net(c->net, POLLOUT, until)) && !(n & POLLOUT)) an_sleep(20);
  }
  return !c->dead;
}

// Sends the status and headers now. After this, only an_http_stream_write adds to the answer. `length` is
// the size of all pieces together, or -1. A mistake after this cannot show an error page any more: the
// connection just breaks, so that the visitor knows that the answer is not complete.
static bool an_http_stream(an_http_response *r, int64_t length) {
  an_http_conn *c = r->conn;
  if (!c || c->streaming || r->status < 200 || r->status > 599) return false;
  bool no_body = r->status == 204 || r->status == 304;
  c->chunked = length < 0 && !c->parser.old_version && !c->stream;
  c->keep = c->parser.keep_alive && (length >= 0 || c->chunked) && !c->server->stopping;
  c->only_headers = c->only_headers || no_body;
  c->stream_left = length < 0 ? -1 : length;
  if (c->stream) return an_h2_head(c, r);
  an_bytes head = {0};
  bool ok = an_http_head_bytes(r, length >= 0 ? length : c->chunked ? AN_HTTP_IN_CHUNKS : AN_HTTP_UNTIL_CLOSED, c->keep, &head);
  if (ok) c->streaming = true;
  else r->status = 0; // so that the visitor gets an error, and not an empty answer
  ok = ok && an_conn_put(c, head.data, head.len);
  an_grow_free(&head);
  return ok;
}

// Sends one piece. False when the visitor is gone: then the handler can stop.
static bool an_http_stream_write(an_http_response *r, an_view piece) {
  an_http_conn *c = r->conn;
  if (!c || !c->streaming || c->dead) return false;
  if (c->stream_left >= 0) {
    if (piece.len > c->stream_left) return c->dead = true, false; // more than was promised
    c->stream_left -= piece.len;
  }
  if (c->only_headers || !piece.len) return true;
  an_give_way();
  if (c->dead) return false;
  if (!c->chunked) return an_conn_put(c, piece.data, piece.len);
  char size[24];
  an_bytes g = {0};
  an_grow_add(&g, size, snprintf(size, sizeof size, "%llx\r\n", (unsigned long long)piece.len));
  an_grow_add(&g, piece.data, piece.len);
  an_grow_add(&g, "\r\n", 2);
  if (g.failed) c->dead = true;
  bool ok = !g.failed && an_conn_put(c, g.data, g.len);
  an_grow_free(&g);
  return ok;
}

// ---------- Running the handler ----------

// ---------- Smaller answers ----------

// Does the visitor take gzip? Accept-Encoding: gzip;q=0 means no, and * stands for all that are not named.
static bool an_http_takes_gzip(const an_http_request *q) {
  int named = -1, any = -1;
  for (int i = 0; i < q->parser->count; i++) {
    if (!an_view_is(an_http_header_name(q->parser, i), "accept-encoding")) continue;
    an_view rest = an_http_header_value(q->parser, i), part, name;
    while (an_view_next(&rest, ',', &part)) {
      bool yes = true;
      an_view_next(&part, ';', &name);
      an_view weight = part.data ? an_view_trim(part) : (an_view){0};
      if (weight.len) {
        yes = false;
        for (int64_t k = 0; k < weight.len; k++) yes |= weight.data[k] >= '1' && weight.data[k] <= '9';
      }
      name = an_view_trim(name);
      if (an_view_is(name, "gzip") || an_view_is(name, "x-gzip")) named = yes;
      else if (an_view_is(name, "*")) any = yes;
    }
  }
  return named >= 0 ? named : any > 0;
}

static bool an_http_gzip_type(an_view type) {
  static const char *const good[] = {"text/html", "text/css", "text/javascript", "application/javascript", "application/json", "application/manifest+json", "image/svg+xml", "application/xml", "text/xml", "text/plain", "text/csv"};
  an_view name;
  an_view_next(&type, ';', &name);
  name = an_view_trim(name);
  for (size_t i = 0; i < sizeof good / sizeof *good; i++) if (an_view_is(name, good[i])) return true;
  return false;
}

// Compresses on any thread. `out` comes from HeapAlloc; NULL when it would not be smaller.
typedef struct { HANDLE file; const char *data; int64_t len; char *out; int64_t out_len; } an_gzip_job;
static void an_gzip_work(void *data) {
  an_gzip_job *j = data;
  HANDLE heap = GetProcessHeap();
  an_gzip *z = HeapAlloc(heap, 0, sizeof *z);
  char *read = j->data ? NULL : HeapAlloc(heap, 0, (size_t)j->len);
  const char *in = j->data ? j->data : read;
  DWORD n = 0;
  if (read && (!ReadFile(j->file, read, (DWORD)j->len, &n, NULL) || n != j->len)) in = NULL;
  if (z && in) j->out = HeapAlloc(heap, 0, (size_t)j->len);
  if (j->out && !(j->out_len = an_gzip_run(z, in, j->len, j->out, j->len - j->len / 16))) HeapFree(heap, 0, j->out), j->out = NULL;
  if (z) HeapFree(heap, 0, z);
  if (read) HeapFree(heap, 0, read);
}

static void an_gzip_job_end(void *data) {
  an_gzip_job *j = data;
  if (j->file != INVALID_HANDLE_VALUE) CloseHandle(j->file);
  if (j->out) HeapFree(GetProcessHeap(), 0, j->out);
  free(j);
}

// The BREACH attack: another website makes a signed-in browser open a page again and again with changing text in the
// address, and learns from the size of the compressed answer whether that text is also in the secret part of the page.
// Asaan writes no form token into pages, but a page can show private data or a secret of the program itself. Such an
// answer needs a cookie or a login header. So with those, only the files that are the same for everyone are compressed.
// The cookie an-lang, with only the chosen language, is not private.
static bool an_http_private(const an_http_request *q, const an_http_response *r) {
  for (int i = 0; i < r->headers.count; i++) if (an_view_is(an_str_view(r->headers.items[i].name), "set-cookie")) return true;
  for (int i = 0; i < q->parser->count; i++) {
    an_view name = an_http_header_name(q->parser, i), rest = an_http_header_value(q->parser, i), part;
    if (an_view_is(name, "authorization")) return true;
    if (!an_view_is(name, "cookie")) continue;
    while (an_view_next(&rest, ';', &part)) {
      part = an_view_trim(part);
      if (part.len && (part.len < 8 || memcmp(part.data, "an-lang=", 8))) return true;
    }
  }
  return false;
}

// An answer that is complete, just before it is sent. Files of the website have done this already, see pages.h.
static void an_http_gzip(const an_http_request *q, an_http_response *r) {
  an_view type = {0}, tag = {0};
  if (r->as_is || r->status < 200 || r->status == 204 || r->status == 206 || r->status == 304 || r->body.failed || r->body.len < AN_GZIP_LEAST || r->body.len > AN_GZIP_MOST) return;
  for (int i = 0; i < r->headers.count; i++) {
    an_view name = an_str_view(r->headers.items[i].name);
    if (an_view_is(name, "content-type")) type = an_str_view(r->headers.items[i].value);
    if (an_view_is(name, "etag")) tag = an_str_view(r->headers.items[i].value);
    if (an_view_is(name, "content-encoding") || an_view_is(name, "accept-ranges") || an_view_is(name, "content-range")) return;
  }
  if (!type.data || !an_http_gzip_type(type) || !an_http_add_header(r, an_view_of("Vary"), an_view_of("Accept-Encoding"))) return;
  char weak[80]; // the same page, but not always the same bytes
  if (tag.len && *tag.data == '"') {
    int n = snprintf(weak, sizeof weak, "W/%.*s", (int)(tag.len < 200 ? tag.len : 200), tag.data);
    an_http_set_header(r, an_view_of("ETag"), n < (int)sizeof weak ? an_view_of(weak) : (an_view){0});
  }
  if (!an_http_takes_gzip(q) || an_http_private(q, r)) return;
  an_gzip_job *j = malloc(sizeof *j);
  if (!j) return;
  *j = (an_gzip_job){.file = INVALID_HANDLE_VALUE, .data = r->body.data, .len = r->body.len};
  an_end *end = an_on_end(an_gzip_job_end, j);
  if (!end) { free(j); return; }
  if (j->len > 65536) an_off_thread(an_gzip_work, j); // 100 KB takes about 5 ms
  else an_gzip_work(j);
  if (j->out && an_http_set_header(r, an_view_of("Content-Encoding"), an_view_of("gzip"))) {
    memcpy(r->body.data, j->out, (size_t)j->out_len); // always smaller
    r->body.len = j->out_len;
  }
  an_end_done(end, true);
}

static bool an_http_task(void *data) {
  an_http_conn *c = data;
  (c->nicer ? c->server->nicer : c->server->handler)(&c->request, &c->response, c->server->data);
  if (!c->streaming) return an_http_gzip(&c->request, &c->response), true;
  if (c->stream_left > 0 && !c->only_headers) c->dead = true;
  return !c->chunked || c->only_headers || an_conn_put(c, "0\r\n\r\n", 5);
}

// The handler may have kept these texts, and a mistake then never gives them back.
static void an_http_take_back(an_http_parser *p) {
  p->path->count = 1;
  for (int i = 0; i < p->query.count; i++) p->query.items[i].name->count = p->query.items[i].value->count = 1;
}

static void an_conn_go(an_http_server *s, an_http_conn *c);

static void an_http_task_done(an_root *task, void *data) {
  an_http_conn *c = data;
  an_http_server *s = c->server;
  an_http_response r = c->response; // belongs to the task, and is gone after this function
  c->task = NULL;
  c->response = (an_http_response){0};
  an_http_take_back(&c->parser);
  bool ok = task->job.state == AN_JOB_OK && !c->dead;
  if (c->streaming && ok) {
    c->streaming = false;
    an_http_parser_free(&c->parser);
    c->state = AN_CONN_SENDING; // with nothing left to send, or with HTTP/2 the last pieces
    if (!c->stream) c->sent = c->not_before = 0;
  } else if (c->streaming || c->dead) {
    if (task->stopped) {
      an_http_response none = {0}; // only for the log
      s->mistake(&c->request, &none, s->data, 500, task->message, task->line);
      an_http_response_free(&none);
    }
    c->dead = true;
    return;
  } else {
    bool wrong = r.status < 200 || r.status > 599 || r.body.failed;
    if (!ok || wrong) {
      if (ok) an_http_response_free(&r);
      r = (an_http_response){0};
      s->mistake(&c->request, &r, s->data, task->late ? 503 : 500, task->stopped ? task->message : ok ? "The answer is not correct, or too big" : "The request was cancelled", task->line);
      if (c->nicer) {
        an_http_response_free(&r);
        r = c->plain;
        c->plain = (an_http_response){0};
      } else if (s->nicer && *r.note && !s->stopping) {
        c->plain = r;
        c->nicer = true;
        c->response = (an_http_response){.status = 200, .conn = c};
        c->task = an_root_start(&s->limits.work, an_http_task, c, an_http_task_done);
        if (c->task) return;
        c->plain = (an_http_response){0};
      }
    }
    c->nicer = false;
    an_http_response_free(&c->plain);
    c->plain = (an_http_response){0};
    an_http_reply(s, c, &r, c->only_headers, c->parser.keep_alive);
    an_http_response_free(&r);
  }
  an_conn_go(s, c);
}

static void an_http_run_handler(an_http_server *s, an_http_conn *c) {
  c->request = an_http_request_of(&c->parser, c->address);
  c->request.secure = c->tls || c->stream;
  c->response = (an_http_response){.status = 200, .conn = c};
  an_view method = c->request.method;
  c->only_headers = method.len == 4 && !memcmp(method.data, "HEAD", 4);
  c->streaming = c->chunked = false;
  c->state = AN_CONN_WORKING;
  c->not_before = 0;
  c->task = an_root_start(&s->limits.work, an_http_task, c, an_http_task_done);
  if (!c->task) an_http_reply_error(s, c, 503, "The server is busy");
}

// ---------- Connections ----------

// Moves a connection as far as it can go without waiting.
static void an_conn_go(an_http_server *s, an_http_conn *c) {
  if (c->stream) {
    an_h2_go(c);
    return;
  }
  while (!c->dead) {
    if (c->state == AN_CONN_SENDING) {
      for (int i = 0; i < 16 && c->sent < c->output.len; i++) { // at most 1 MB, then others get a turn
        int n = an_conn_out(c, c->output.data + c->sent, c->output.len - c->sent);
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
      if (!c->keep) an_conn_bye(c);
    }
    if (c->state != AN_CONN_READING || !c->input_len) return;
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
        if (!p->body.len && an_conn_out(c, go_on, sizeof go_on - 1) != sizeof go_on - 1) c->dead = true;
      }
    }
  }
}

// ---------- The start of a connection with HTTPS ----------

static void an_conn_greet_step(void *data) { // on a worker
  an_http_conn *c = data;
  c->greeting = an_tls_greet(c->tls);
}

static bool an_conn_greet(void *data) { // in its own task
  an_http_conn *c = data;
  for (;;) {
    an_off_thread(an_conn_greet_step, c);
    int want = c->greeting;
    if (want == AN_TLS_DONE || want < 0) return want == AN_TLS_DONE;
    an_wait_net(c->net, want, 0);
  }
}

static bool an_h2_start(an_http_conn *c);

static void an_conn_greeted(an_root *task, void *data) {
  an_http_conn *c = data;
  c->task = NULL;
  if (task->job.state != AN_JOB_OK) c->dead = true;
  if (c->dead) return;
  c->state = AN_CONN_READING;
  c->since = an_net_ms();
  if (an_tls_two(c->tls) && !an_h2_start(c)) c->dead = true;
}

static bool an_conn_secure(an_http_server *s, an_http_conn *c) {
  c->tls = an_tls_new(s->keys, c->net);
  if (!c->tls) return false;
  c->state = AN_CONN_GREETING;
  c->task = an_root_start(&(an_limits){.memory = 1 << 20, .time_ms = s->limits.header_ms}, an_conn_greet, c, an_conn_greeted);
  return c->task;
}

// ---------- New files of the certificate ----------

typedef struct { an_http_server *server; an_tls_keys *old, *fresh; char why[300]; } an_http_new_keys;

static void an_http_look_keys(void *data) { // on a worker
  an_http_new_keys *n = data;
  if (an_tls_look(n->old)) n->fresh = an_tls_load(&n->old->files, n->why);
}

static bool an_http_keys_task(void *data) {
  an_off_thread(an_http_look_keys, data);
  return true;
}

static void an_http_keys_done(an_root *task, void *data) {
  static char said[300]; // the same problem is only written once
  an_http_new_keys *n = data;
  an_http_server *s = n->server;
  char line[400];
  (void)task;
  s->keys_task = NULL;
  s->keys_seen = an_net_ms();
  if (n->fresh) {
    s->keys = n->fresh; // open connections still use the old ones
    *said = 0;
    an_http_log(*n->fresh->note ? n->fresh->note : "The new certificate for https is in use now");
    an_tls_leave(n->old);
  } else if (*n->why && strcmp(said, n->why)) { // perhaps only one of the two files is new until now
    snprintf(said, sizeof said, "%s", n->why);
    snprintf(line, sizeof line, "The files of the certificate have changed, but the old one stays in use: %s", n->why);
    an_http_log(line);
  }
  free(n);
}

static void an_http_check_keys(an_http_server *s, int64_t now) {
  if (!s->keys || s->keys_task || s->stopping || now - s->keys_seen < (an_check_memory ? 500 : 30000)) return;
  s->keys_seen = now;
  an_http_new_keys *n = calloc(1, sizeof *n);
  if (!n) return;
  *n = (an_http_new_keys){.server = s, .old = s->keys};
  s->keys_task = an_root_start(NULL, an_http_keys_task, n, an_http_keys_done);
  if (!s->keys_task) free(n);
}

static void an_h2_read(an_http_conn *c);

static void an_conn_read(an_http_server *s, an_http_conn *c) {
  if (c->two && c->state == AN_CONN_READING) {
    an_h2_read(c);
    return;
  }
  int n = c->state == AN_CONN_ENDING ? an_net_read(c->net, s->buffer, sizeof s->buffer) : an_conn_in(c, s->buffer, sizeof s->buffer);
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
  int64_t now = c->input_at + c->input_len + c->parser.head.room + c->parser.body.room + c->output.room + (c->task ? c->task->memory.bytes : 0);
  s->memory += now - c->memory;
  c->memory = now;
}

static int64_t an_conn_deadline(const an_http_server *s, const an_http_conn *c) {
  const an_http_limits *l = &s->limits;
  if (c->state == AN_CONN_WORKING || c->state == AN_CONN_GREETING) return INT64_MAX; // the task has its own limit
  if (c->state == AN_CONN_ENDING) return c->since + 2000;
  if (c->state == AN_CONN_SENDING) return c->since + l->send_ms + c->sent / 4;
  if (c->in_body) return c->since + l->body_ms + c->parser.body.len / 4;
  return c->since + (c->busy || !c->answers ? l->header_ms : l->idle_ms);
}

static void an_h2_free(an_http_conn *c);

static void an_conn_free(an_http_server *s, int i) { // never while its handler runs
  an_http_conn *c = s->conns[i];
  if (c->two) an_h2_free(c);
  an_tls_free(c->tls);
  an_net_close(c->net);
  s->memory -= c->memory;
  an_http_parser_free(&c->parser);
  an_http_response_free(&c->plain);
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

static an_net an_http_door = AN_NO_NET; // another copy of this program listens already, see cores.h
static bool an_http_together;           // more copies take visitors, so each takes few at once

static void (*an_http_alone)(bool on); // on Windows, a copy that is too late for a visitor waits for the next one, so only one may take them

static void an_http_accept_all(an_http_server *s) {
  for (int i = 0; i < (an_http_together ? 2 : 64); i++) {
    int unused = s->count < s->limits.max_connections ? -1 : an_http_oldest_unused(s);
    if (s->count >= s->limits.max_connections && unused < 0) return;
    char address[46];
    if (an_http_alone) an_http_alone(true);
    an_net net = an_net_accept(s->listener, address);
    if (an_http_alone) an_http_alone(false);
    if (net == AN_NO_NET) return;
    if (unused >= 0) an_conn_free(s, unused); // nothing of HTTP/2 runs in it
    an_http_conn *c = malloc(sizeof *c);
    if (!c) { an_net_close(net); return; }
    *c = (an_http_conn){.server = s, .net = net, .since = an_net_ms()};
    memcpy(c->address, address, sizeof address);
    an_http_parser_start(&c->parser, &s->limits);
    s->conns[s->count++] = c;
    if (s->keys && !an_conn_secure(s, c)) c->dead = true;
  }
}

// When all places are taken, those who are slow with the start of HTTPS lose theirs.
static void an_http_drop_slow(an_http_server *s, int64_t now) {
  if (!s->keys || s->count < s->limits.max_connections) return;
  for (int i = 0; i < s->count; i++)
    if (s->conns[i]->state == AN_CONN_GREETING && s->conns[i]->since < now - 2000) s->conns[i]->dead = true;
}

static short an_h2_events(const an_http_conn *c, int64_t *until);
static bool an_h2_seen(an_http_conn *c, int64_t now, bool cut);

// Tells the loop what this server waits for.
static int an_http_fill(an_source *source, an_net_wait *list, int64_t now, int64_t *until) {
  an_http_server *s = (an_http_server *)source;
  int count = s->count;
  bool room = !s->stopping && (count < s->limits.max_connections || an_http_oldest_unused(s) >= 0);
  if (s->stopping && (!s->stop_at || !count)) *until = now;
  else if (s->stopping && s->stop_at < *until) *until = s->stop_at;
  list[0] = (an_net_wait){.fd = room ? s->listener : AN_NO_NET, .events = POLLIN};
  for (int i = 0; i < count; i++) {
    an_http_conn *c = s->conns[i];
    if (c->two && c->state == AN_CONN_READING) {
      list[1 + i] = (an_net_wait){.fd = c->dead ? AN_NO_NET : c->net, .events = an_h2_events(c, until)};
      if ((list[1 + i].events & POLLIN) && an_conn_has(c)) *until = now;
      continue;
    }
    if (c->state == AN_CONN_READING && an_conn_has(c)) *until = now;
    bool rest = c->not_before > now, skip = rest || c->dead || c->streaming || c->state == AN_CONN_GREETING; // these tasks wait themselves
    short events = c->state == AN_CONN_WORKING ? 0 : c->state == AN_CONN_SENDING ? POLLOUT : POLLIN; // 0: only errors
    list[1 + i] = (an_net_wait){.fd = skip ? AN_NO_NET : c->net, .events = events};
    int64_t next = c->dead && !c->task ? now : rest ? c->not_before : an_conn_deadline(s, c);
    if (next < *until) *until = next;
  }
  return 1 + count;
}

static void an_conn_seen(an_http_server *s, int i, int64_t now, bool cut) {
  an_http_conn *c = s->conns[i];
  if (c->two && c->state == AN_CONN_READING) {
    if (an_h2_seen(c, now, cut)) an_conn_free(s, i);
    return;
  }
  if (c->task) {
    if (c->seen & (POLLERR | POLLNVAL)) c->dead = true;
    else if (c->seen) c->not_before = now + 200; // no more requests will come, but the visitor may still read
    if (cut || (s->stopping && c->state == AN_CONN_GREETING)) c->dead = true;
    if (c->dead) an_cancel(c->task->task); // nobody needs the answer
    an_conn_count_memory(s, c);
    return;
  }
  if (c->seen && !c->dead && c->state == AN_CONN_SENDING) {
    an_conn_go(s, c);
    // The visitor stopped sending but still reads. Without a rest, this would use a whole core.
    if (c->state == AN_CONN_SENDING && !(c->seen & POLLOUT)) c->not_before = now + 20;
  } else if (c->seen && !c->dead) an_conn_read(s, c);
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
  if ((c->dead || cut) && !c->task) an_conn_free(s, i);
}

static void an_http_seen(an_source *source, const an_net_wait *list, int count) {
  an_http_server *s = (an_http_server *)source;
  bool visitors = list[0].revents;
  for (int i = 0; i < s->count; i++) s->conns[i]->seen = (i + 1 < count ? list[1 + i].revents : 0) | (s->conns[i]->state == AN_CONN_READING && an_conn_has(s->conns[i]) ? POLLIN : 0);
  int64_t now = an_net_ms();
  an_http_check_keys(s, now);
  an_http_drop_slow(s, now);
  if (s->stopping && !s->stop_at) {
    s->stop_at = now + 5000;
    an_net_close(s->listener);
    s->listener = AN_NO_NET;
  }
  for (int i = s->count - 1; i >= 0; i--) an_conn_seen(s, i, now, s->stopping && now >= s->stop_at); // backwards, because removing one moves the last one here
  if (visitors && !s->stopping) an_http_accept_all(s);
  if (s->stop_at && !s->count && s->runner) an_wake(s->runner);
}

#include "http2.h"

// Waits up to `ms` for something to happen, and handles it. Not for use inside a task.
static void an_http_step(an_http_server *s, int ms) {
  (void)s;
  an_loop_step(ms);
}

// Gives a server that is ready for an_http_run, or NULL and a reason. `address` and `limits` can be
// NULL: then only programs on this computer can connect. Port 0 picks a free port, see `port`.
static an_http_server *an_http_listen(const char *address, int port, const an_http_limits *limits, an_http_handler handler, void *data, const char **reason) {
  *reason = "There is not enough memory to start the server";
  an_http_server *s = an_shared_realloc(NULL, sizeof *s); // it can live longer than the task that starts it
  if (!s) return NULL;
  memset(s, 0, sizeof *s);
  s->limits = limits ? *limits : an_http_normal;
  if (!s->limits.work.memory) s->limits.work = an_limits_normal;
  s->handler = handler;
  s->mistake = an_http_went_wrong;
  s->data = data;
  s->port = port;
  s->source = (an_source){.most = 1 + s->limits.max_connections, .fill = an_http_fill, .seen = an_http_seen};
  s->conns = an_shared_realloc(NULL, (size_t)s->limits.max_connections * sizeof *s->conns);
  s->listener = !s->conns ? AN_NO_NET : an_http_door != AN_NO_NET ? an_http_door : an_net_listen(address ? address : "127.0.0.1", &s->port, reason);
  if (s->listener != AN_NO_NET && an_source_add(&s->source)) return s;
  if (s->listener != AN_NO_NET) an_net_close(s->listener);
  free(s->conns);
  free(s);
  if (!an_task_now && !an_loop.tasks && !an_loop.sources) an_loop_end(0);
  return NULL;
}

// ---------- Stopping ----------

static an_lock an_http_console_lock;
static an_http_server *an_http_console; // the server that Ctrl+C stops
static volatile int an_http_signalled;  // `kill` on Linux and macOS, see cores.h

// Also from another thread. Open requests get 5 seconds to finish; then they are cancelled.
static void an_http_stop(an_http_server *s) {
  s->stopping = true;
  an_ring();
}

#ifndef _WIN32
// The same for `kill` and for closing the terminal. Only the main thread gets these, see an_thread_start.
static void an_http_on_signal(int number) {
  an_http_signalled = number;
  int code = errno;
  an_http_server *s = __atomic_load_n(&an_http_console, __ATOMIC_ACQUIRE);
  if (s) an_http_stop(s);
  errno = code;
}
static bool an_http_signals(bool on) {
  static const int numbers[] = {SIGINT, SIGTERM, SIGHUP};
  struct sigaction action = {.sa_handler = on ? an_http_on_signal : SIG_DFL, .sa_flags = SA_RESTART}, old;
  for (int i = 0; i < 3; i++)
    if (!sigaction(numbers[i], NULL, &old) && old.sa_handler != SIG_IGN) sigaction(numbers[i], &action, NULL); // `nohup` ignores one of them
  return true;
}
#define SetConsoleCtrlHandler(unused, on) an_http_signals(on)
#else
static BOOL WINAPI an_http_on_console(DWORD what) {
  an_lock_take(&an_http_console_lock);
  bool ours = an_http_console;
  if (ours) an_http_stop(an_http_console);
  an_lock_give(&an_http_console_lock);
  // When the window closes, Windows ends the program as soon as this function returns.
  if (ours && what != CTRL_C_EVENT && what != CTRL_BREAK_EVENT) Sleep(10000);
  return ours;
}
#endif

// Ctrl+C and closing the window then stop this server cleanly.
static bool an_http_stop_on_ctrl_c(an_http_server *s) {
  an_lock_take(&an_http_console_lock);
  an_http_console = s;
  an_lock_give(&an_http_console_lock);
  return SetConsoleCtrlHandler(an_http_on_console, TRUE);
}

// Works until an_http_stop is called, waits for the open requests, and frees the server. In a task, other
// tasks go on meanwhile.
static void an_http_run(an_http_server *s) {
  s->runner = an_task_now;
  while (!s->stop_at || s->count || s->keys_task) {
    if (!s->runner) { an_loop_step(1000); continue; }
    if (s->runner->cancelled && !s->runner->ending) s->stopping = true;
    an_park(an_net_ms() + 1000, false);
  }
  an_lock_take(&an_http_console_lock);
  if (an_http_console == s) an_http_console = NULL, SetConsoleCtrlHandler(an_http_on_console, FALSE);
  an_lock_give(&an_http_console_lock);
  an_source_remove(&s->source);
  an_tls_leave(s->keys);
  free(s->conns);
  free(s);
  if (an_task_now) an_stop_if_cancelled();
  else if (!an_loop.tasks && !an_loop.sources) an_loop_end(0);
}

// ---------- A folder of files for everyone ----------

#ifdef _WIN32
#define AN_FILE_ROOM 1200
typedef struct {
  wchar_t folder[AN_FILE_ROOM], path[AN_FILE_ROOM], real[AN_FILE_ROOM + 4];
  HANDLE file;
  int64_t size;
  uint64_t changed;
  int got;
  char buffer[65536];
} an_http_open_file;

// On a worker. Names are joined to the real name of the folder, which starts with \\?\ : then Windows
// does not read anything special into them. The result must be exactly the name that was asked for, so
// links, junctions and short names like PROGRA~1 lead nowhere.
static void an_http_file_open(void *data) {
  an_http_open_file *f = data;
  BY_HANDLE_FILE_INFORMATION info;
  wchar_t *full = f->real, name[AN_FILE_ROOM];
  HANDLE folder = CreateFileW(f->folder, 0, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
  if (folder == INVALID_HANDLE_VALUE) return;
  DWORD len = GetFinalPathNameByHandleW(folder, name, AN_FILE_ROOM, FILE_NAME_NORMALIZED);
  CloseHandle(folder);
  size_t more = wcslen(f->path);
  if (!len || len + more + 2 > AN_FILE_ROOM) return;
  if (name[len - 1] == L'\\') len--; // a whole disk
  memcpy(full, name, len * sizeof *name);
  full[len] = L'\\';
  memcpy(full + len + 1, f->path, (more + 1) * sizeof *name);
  HANDLE file = CreateFileW(full, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, NULL);
  if (file == INVALID_HANDLE_VALUE) return;
  len = GetFinalPathNameByHandleW(file, name, AN_FILE_ROOM, FILE_NAME_NORMALIZED);
  if (len && len < AN_FILE_ROOM && CompareStringOrdinal(name, -1, full, -1, TRUE) == CSTR_EQUAL && GetFileType(file) == FILE_TYPE_DISK &&
      GetFileInformationByHandle(file, &info) && !(info.dwFileAttributes & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM))) {
    f->size = (int64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow;
    f->changed = (uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime;
    f->file = file;
  } else CloseHandle(file);
}

static void an_http_file_read(void *data) {
  an_http_open_file *f = data;
  DWORD n = 0;
  f->got = ReadFile(f->file, f->buffer, sizeof f->buffer, &n, NULL) ? (int)n : -1;
}

static void an_http_file_close(void *data) {
  an_http_open_file *f = data;
  if (f->file != INVALID_HANDLE_VALUE) CloseHandle(f->file);
  free(f);
}
#else
#define AN_FILE_ROOM 1200
typedef struct {
  const char *folder;
  char path[AN_FILE_ROOM];
  HANDLE file;
  int64_t size;
  uint64_t changed;
  int got;
  char buffer[65536];
} an_http_open_file;

static void an_http_file_open(void *data) { // on a worker
  an_http_open_file *f = data;
  struct stat info;
  f->file = an_file_for_visitors(f->folder, f->path, &info);
  if (f->file != INVALID_HANDLE_VALUE) f->size = info.st_size, f->changed = an_file_changed(&info);
}

static void an_http_file_read(void *data) {
  an_http_open_file *f = data;
  DWORD n = 0;
  f->got = ReadFile(f->file, f->buffer, sizeof f->buffer, &n, NULL) ? (int)n : -1;
}

static void an_http_file_close(void *data) {
  an_http_open_file *f = data;
  if (f->file != INVALID_HANDLE_VALUE) CloseHandle(f->file);
  free(f);
}
#endif

static const char *an_http_type_of(an_view name) {
  static const char *const types[][2] = {
      {"html", "text/html; charset=utf-8"}, {"htm", "text/html; charset=utf-8"}, {"css", "text/css; charset=utf-8"}, {"js", "text/javascript; charset=utf-8"},
      {"mjs", "text/javascript; charset=utf-8"}, {"json", "application/json"}, {"map", "application/json"}, {"txt", "text/plain; charset=utf-8"},
      {"md", "text/plain; charset=utf-8"}, {"csv", "text/csv; charset=utf-8"}, {"xml", "application/xml"}, {"svg", "image/svg+xml"}, {"png", "image/png"},
      {"jpg", "image/jpeg"}, {"jpeg", "image/jpeg"}, {"gif", "image/gif"}, {"webp", "image/webp"}, {"avif", "image/avif"}, {"ico", "image/x-icon"},
      {"woff", "font/woff"}, {"woff2", "font/woff2"}, {"ttf", "font/ttf"}, {"otf", "font/otf"}, {"pdf", "application/pdf"}, {"wasm", "application/wasm"},
      {"mp3", "audio/mpeg"}, {"wav", "audio/wav"}, {"ogg", "audio/ogg"}, {"mp4", "video/mp4"}, {"webm", "video/webm"}, {"webmanifest", "application/manifest+json"}};
  int64_t dot = name.len;
  while (dot && name.data[dot - 1] != '.' && name.data[dot - 1] != '/') dot--;
  an_view end = {name.data + dot, name.len - dot};
  for (size_t i = 0; dot && name.data[dot - 1] == '.' && i < sizeof types / sizeof *types; i++)
    if (an_view_is(end, types[i][0])) return types[i][1];
  return "application/octet-stream"; // browsers then save it, and do not guess
}

// Only plain names. Names that start with a dot, like .env and .git, are never given.
static bool an_http_file_path_ok(an_view path) {
  an_view part;
  for (int64_t i = 0; i < path.len; i++)
    if ((unsigned char)path.data[i] < 0x20 || strchr("\\:*?\"<>|", path.data[i])) return false;
  for (bool first = true; an_view_next(&path, '/', &part); first = false)
    if (!part.len || (*part.data == '.' && !(first && an_view_is(part, ".well-known")))) return false;
  return true;
}

// The file `name` in `folder`, or NULL: there is none, or visitors may not have it. Close it with an_http_file_close.
static an_http_open_file *an_http_open_in(const char *folder, an_view name) {
  if (!name.len || name.len > 1000 || !an_http_file_path_ok(name)) return NULL;
  an_http_open_file *f = malloc(sizeof *f);
  if (!f) return NULL;
  f->file = INVALID_HANDLE_VALUE;
#ifdef _WIN32
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data, (int)name.len, f->path, AN_FILE_ROOM - 1);
  bool ok = n > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, folder, -1, f->folder, AN_FILE_ROOM);
  if (ok) f->path[n] = 0;
  for (wchar_t *c = f->path; ok && *c; c++) if (*c == L'/') *c = L'\\';
#else
  bool ok = true;
  memcpy(f->path, name.data, (size_t)name.len), f->path[name.len] = 0, f->folder = folder;
#endif
  if (ok) an_http_file_open(f);
  return f->file == INVALID_HANDLE_VALUE ? free(f), NULL : f;
}

static bool an_http_same_etag(an_view list, an_view tag) {
  an_view one;
  while (an_view_next(&list, ',', &one)) {
    one = an_view_trim(one);
    if (one.len > 2 && !memcmp(one.data, "W/", 2)) one.data += 2, one.len -= 2;
    if (an_view_is(one, "*") || (one.len == tag.len && !memcmp(one.data, tag.data, (size_t)tag.len))) return true;
  }
  return false;
}

// Answers with the file `path` in `folder`: "" and "a/" mean index.html. False when there is no such file,
// or the request is not GET or HEAD; then the answer is not changed. `path` has no / in front.
static bool an_http_file(const an_http_request *q, an_http_response *r, const char *folder, an_view path) {
  bool head = an_view_is(q->method, "HEAD");
  if ((!head && !an_view_is(q->method, "GET")) || path.len > 1000) return false;
  char name[1020];
  memcpy(name, path.data, (size_t)path.len);
  if (!path.len || path.data[path.len - 1] == '/') memcpy(name + path.len, "index.html", 10), path.len += 10;
  path.data = name;
  if (!an_http_file_path_ok(path)) return false;
  an_http_open_file *f = malloc(sizeof *f);
  if (!f) return false;
  f->file = INVALID_HANDLE_VALUE;
#ifndef _WIN32
  int n = (int)path.len; // shorter than the room
  bool ok = true;
  memcpy(f->path, name, (size_t)n);
  f->folder = folder;
#else
  int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name, (int)path.len, f->path, AN_FILE_ROOM - 1);
  bool ok = n > 0 && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, folder, -1, f->folder, AN_FILE_ROOM);
#endif
  an_end *close = ok ? an_on_end(an_http_file_close, f) : NULL;
  if (!close) return free(f), false;
  f->path[n] = 0;
#ifdef _WIN32
  for (wchar_t *c = f->path; *c; c++) if (*c == L'/') *c = L'\\';
#endif
  an_off_thread(an_http_file_open, f);
  if (f->file == INVALID_HANDLE_VALUE) return an_end_done(close, true), false;

  char tag[48];
  an_view known, etag = {tag, snprintf(tag, sizeof tag, "\"%llx-%llx\"", (unsigned long long)f->size, (unsigned long long)f->changed)};
  r->status = 200;
  r->as_is = true;
  an_grow_free(&r->body);
  ok = an_http_set_header(r, an_view_of("ETag"), etag) && an_http_set_header(r, an_view_of("Cache-Control"), an_view_of("no-cache")) && // keep it, but ask every time
       an_http_set_header(r, an_view_of("Content-Type"), an_view_of(an_http_type_of(path)));
  if (ok && an_http_header(q, "if-none-match", &known) && an_http_same_etag(known, etag)) r->status = 304;
  else if (ok) {
    bool pieces = head || f->size > 262144;
    int64_t left = head ? 0 : f->size;
    if (pieces) ok = an_http_stream(r, f->size);
    for (; ok && left; left -= f->got) {
      an_off_thread(an_http_file_read, f);
      ok = f->got > 0 && f->got <= left;
      if (ok) ok = pieces ? an_http_stream_write(r, (an_view){f->buffer, f->got}) : an_http_write(r, (an_view){f->buffer, f->got});
    }
  }
  an_end_done(close, true);
  if (!ok && r->conn && !r->conn->streaming) r->conn->server->mistake(q, r, r->conn->server->data, 500, "A file could not be read", 0);
  return true;
}

#pragma GCC diagnostic pop
#endif
