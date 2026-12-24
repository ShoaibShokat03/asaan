// Reads JSON. See json_read.h.
#include "json_read.h"
#include <stdlib.h>
#include <string.h>

static const char *in, *in_end;

static void skip_blank(void) { while (in < in_end && (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n')) in++; }

static int hex4(void) {
  int value = 0;
  if (in_end - in < 4) return -1;
  for (int i = 0; i < 4; i++, in++) {
    int digit = *in >= '0' && *in <= '9' ? *in - '0' : (*in | 32) >= 'a' && (*in | 32) <= 'f' ? (*in | 32) - 'a' + 10 : -1;
    if (digit < 0) return -1;
    value = value * 16 + digit;
  }
  return value;
}

static void put_letter(char *out, size_t *n, int code) {
  if (code < 0x80) out[(*n)++] = (char)code;
  else if (code < 0x800) out[(*n)++] = (char)(0xC0 | code >> 6), out[(*n)++] = (char)(0x80 | (code & 63));
  else if (code < 0x10000) out[(*n)++] = (char)(0xE0 | code >> 12), out[(*n)++] = (char)(0x80 | (code >> 6 & 63)), out[(*n)++] = (char)(0x80 | (code & 63));
  else out[(*n)++] = (char)(0xF0 | code >> 18), out[(*n)++] = (char)(0x80 | (code >> 12 & 63)), out[(*n)++] = (char)(0x80 | (code >> 6 & 63)), out[(*n)++] = (char)(0x80 | (code & 63));
}

// `in` is just after the first quote.
static bool read_json_text(const char **text, size_t *len) {
  const char *end = in;
  while (end < in_end && *end != '"') end += *end == '\\' ? 2 : 1;
  if (end >= in_end) return false;
  char *out = mem((size_t)(end - in) + 1); // never longer than it was written
  size_t n = 0;
  while (*in != '"') {
    if (*in != '\\') {
      out[n++] = *in++;
      continue;
    }
    in++;
    char c = *in++;
    static const char from[] = "\"\\/bfnrt", to[] = "\"\\/\b\f\n\r\t";
    const char *at = c ? strchr(from, c) : NULL;
    if (at) out[n++] = to[at - from];
    else if (c == 'u') {
      int code = hex4();
      if (code < 0) return false;
      if (code >= 0xD800 && code < 0xDC00 && in_end - in > 6 && in[0] == '\\' && in[1] == 'u') {
        const char *back = in;
        in += 2;
        int second = hex4();
        if (second >= 0xDC00 && second < 0xE000) code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
        else in = back;
      }
      put_letter(out, &n, code >= 0xD800 && code < 0xE000 ? 0xFFFD : code);
    } else return false;
  }
  in++;
  *text = out;
  *len = n;
  return true;
}

static Json *read_json(int depth) {
  Json *j = mem(sizeof *j);
  skip_blank();
  if (in >= in_end || depth > 64) return NULL;
  char c = *in;
  if (c == '"') {
    in++;
    j->kind = J_TEXT;
    return read_json_text(&j->text, &j->len) ? j : NULL;
  }
  if (c == '{' || c == '[') {
    Json **last = &j->first;
    char close = c == '{' ? '}' : ']';
    j->kind = c == '{' ? J_OBJECT : J_LIST;
    in++;
    skip_blank();
    if (in < in_end && *in == close) return in++, j;
    for (;;) {
      const char *name = NULL;
      size_t len;
      if (c == '{') {
        skip_blank();
        if (in >= in_end || *in++ != '"' || !read_json_text(&name, &len)) return NULL;
        skip_blank();
        if (in >= in_end || *in++ != ':') return NULL;
      }
      Json *item = read_json(depth + 1);
      if (!item) return NULL;
      item->name = name;
      *last = item;
      last = &item->next;
      skip_blank();
      if (in >= in_end) return NULL;
      if (*in == close) return in++, j;
      if (*in++ != ',') return NULL;
    }
  }
  static const char *const words[] = {[J_NULL] = "null", [J_FALSE] = "false", [J_TRUE] = "true"};
  for (int i = J_NULL; i <= J_TRUE; i++) {
    size_t n = strlen(words[i]);
    if ((size_t)(in_end - in) >= n && !memcmp(in, words[i], n)) return in += n, j->kind = (JsonKind)i, j;
  }
  const char *start = in;
  while (in < in_end && ((*in >= '0' && *in <= '9') || (*in && strchr("+-.eE", *in)))) in++;
  if (in == start || in - start > 60) return NULL;
  char *end;
  j->kind = J_NUMBER;
  j->text = text_copy(start, j->len = (size_t)(in - start));
  j->number = strtod(j->text, &end);
  return *end || end == j->text ? NULL : j;
}

const Json *json_get(const Json *j, const char *name) {
  if (j && j->kind == J_OBJECT)
    for (const Json *i = j->first; i; i = i->next)
      if (!strcmp(i->name, name)) return i;
  return NULL;
}

const Json *json_get_text(const Json *j, const char *name) {
  const Json *t = json_get(j, name);
  return t && t->kind == J_TEXT ? t : NULL;
}

const Json *json_read(const char *text, size_t len) {
  in = text;
  in_end = text + len;
  const Json *j = read_json(0);
  skip_blank();
  return j && in == in_end ? j : NULL;
}
