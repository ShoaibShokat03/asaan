// Reads the XML inside Excel and Word files, one piece after the other, in the text itself. It never looks at other files:
// a document type, which can bring in files and make endless text, is refused.
#ifndef AN_XML_H
#define AN_XML_H
#include "zip.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_XML_DEEPEST 200

typedef enum { AN_XML_END, AN_XML_OPEN, AN_XML_CLOSE, AN_XML_TEXT, AN_XML_BROKEN } an_xml_kind;
typedef struct {
  const char *at, *end;
  const char *start, *name, *inside, *text; // of the last piece: where it starts, its name, its attributes, its text
  int64_t name_len, inside_len, text_len;
  bool plain, closes; // plain: text as it is, from a CDATA. closes: <a/>, so its end comes next
  int depth;
  const char *open[AN_XML_DEEPEST];
  int64_t open_len[AN_XML_DEEPEST];
} an_xml;

static void an_xml_start(an_xml *x, const an_str *s) {
  *x = (an_xml){.at = s->data, .end = s->data + s->len};
  if (s->len >= 3 && !memcmp(s->data, "\xEF\xBB\xBF", 3)) x->at += 3;
  if (!an_utf8_ok(s->data, s->len)) x->end = NULL;
}

static const char *an_xml_find(const char *p, const char *end, const char *what) {
  int64_t n = (int64_t)strlen(what);
  for (; end - p >= n; p++) {
    p = memchr(p, *what, (size_t)(end - p - n + 1));
    if (!p) return NULL;
    if (!memcmp(p, what, (size_t)n)) return p;
  }
  return NULL;
}

// Is the last piece called this? What stands before a `:` does not matter.
static bool an_xml_is(const an_xml *x, const char *name) {
  int64_t n = (int64_t)strlen(name), more = x->name_len - n;
  return more >= 0 && !memcmp(x->name + more, name, (size_t)n) && (!more || x->name[more - 1] == ':');
}

static an_xml_kind an_xml_next(an_xml *x) {
  if (!x->end) return AN_XML_BROKEN;
  if (x->closes) return x->closes = false, x->depth--, AN_XML_CLOSE;
  while (x->at < x->end) {
    const char *p = x->at, *stop;
    int64_t left = x->end - p;
    x->start = p;
    if (*p != '<') {
      stop = memchr(p, '<', (size_t)left);
      x->text = p, x->text_len = (stop ? stop : x->end) - p, x->plain = false;
      x->at = p + x->text_len;
      return AN_XML_TEXT;
    }
    if (left > 3 && !memcmp(p, "<!--", 4)) {
      if (!(stop = an_xml_find(p + 4, x->end, "-->"))) return AN_XML_BROKEN;
      x->at = stop + 3;
      continue;
    }
    if (left > 1 && p[1] == '?') {
      if (!(stop = an_xml_find(p, x->end, "?>"))) return AN_XML_BROKEN;
      x->at = stop + 2;
      continue;
    }
    if (left > 8 && !memcmp(p, "<![CDATA[", 9)) {
      if (!(stop = an_xml_find(p + 9, x->end, "]]>"))) return AN_XML_BROKEN;
      x->text = p + 9, x->text_len = stop - p - 9, x->plain = true;
      x->at = stop + 3;
      return AN_XML_TEXT;
    }
    if (left > 1 && p[1] == '!') return AN_XML_BROKEN; // a document type
    bool close = left > 1 && p[1] == '/';
    x->name = p += close ? 2 : 1;
    while (p < x->end && !strchr(" \t\r\n/>", *p)) p++;
    x->name_len = p - x->name, x->inside = p;
    for (char quote = 0; p < x->end && (quote || *p != '>'); p++) {
      if (quote ? *p == quote : *p == '"' || *p == '\'') quote = quote ? 0 : *p;
      else if (!quote && *p == '<') return AN_XML_BROKEN;
    }
    if (p == x->end || !x->name_len) return AN_XML_BROKEN;
    x->at = p + 1;
    x->inside_len = p - x->inside;
    if (close) {
      int i = --x->depth;
      if (i < 0 || x->open_len[i] != x->name_len || memcmp(x->open[i], x->name, (size_t)x->name_len)) return AN_XML_BROKEN;
      return AN_XML_CLOSE;
    }
    if (x->depth == AN_XML_DEEPEST) return AN_XML_BROKEN;
    x->open[x->depth] = x->name, x->open_len[x->depth++] = x->name_len;
    if (x->inside_len && p[-1] == '/') x->closes = true, x->inside_len--;
    return AN_XML_OPEN;
  }
  return x->depth ? AN_XML_BROKEN : AN_XML_END;
}

// Goes to the end of the part that was opened last.
static bool an_xml_skip(an_xml *x) {
  for (int depth = x->depth; x->depth >= depth;) {
    an_xml_kind k = an_xml_next(x);
    if (k == AN_XML_END || k == AN_XML_BROKEN) return false;
  }
  return true;
}

// Adds text with &amp; and the others changed back. False for one that is not known.
static bool an_xml_add(an_bytes *b, const char *p, int64_t len, bool plain) {
  if (plain) return an_grow_add(b, p, len);
  static const char *const names[] = {"&amp;", "&lt;", "&gt;", "&quot;", "&apos;"};
  for (const char *end = p + len; p < end;) {
    const char *and = memchr(p, '&', (size_t)(end - p));
    if (!and) return an_grow_add(b, p, end - p);
    an_grow_add(b, p, and - p);
    int found = 0;
    for (; found < 5; found++) if (end - and >= (int64_t)strlen(names[found]) && !memcmp(and, names[found], strlen(names[found]))) break;
    if (found < 5) {
      an_grow_add(b, &"&<>\"'"[found], 1);
      p = and + strlen(names[found]);
      continue;
    }
    if (end - and < 4 || and[1] != '#') return false;
    uint32_t c = 0;
    bool hex = and[2] == 'x';
    for (p = and + 2 + hex; p < end && *p != ';'; p++) {
      int digit = an_hex_digit(*p);
      if (digit < 0 || (!hex && digit > 9) || c > 0x10FFFF) return false;
      c = c * (hex ? 16 : 10) + (uint32_t)digit;
    }
    if (p == end || p == and + 2 + hex || c > 0x10FFFF || (c >= 0xD800 && c < 0xE000)) return false;
    p++;
    if (!c) continue;
    char s[4] = {(char)c};
    int n = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
    if (n > 1) {
      s[0] = (char)((n == 2 ? 0xC0 : n == 3 ? 0xE0 : 0xF0) | c >> 6 * (n - 1));
      for (int i = 1; i < n; i++) s[i] = (char)(0x80 | (c >> 6 * (n - 1 - i) & 63));
    }
    an_grow_add(b, s, n);
  }
  return true;
}

static an_str *an_xml_taken(an_bytes *b) { // the text in `b`, which is empty after it
  if (b->failed) an_no_memory();
  an_str *s = an_new_text(b->len);
  if (b->len) memcpy(s->data, b->data, (size_t)b->len);
  b->len = 0;
  return s;
}

// An attribute of the last piece as text, or NULL.
static an_str *an_xml_attribute(const an_xml *x, const char *name) {
  size_t n = strlen(name);
  for (const char *p = x->inside, *end = p + x->inside_len; p < end;) {
    while (p < end && strchr(" \t\r\n/", *p)) p++;
    const char *own = p, *own_end;
    while (p < end && !strchr("= \t\r\n", *p)) p++;
    own_end = p;
    while (p < end && *p != '"' && *p != '\'') p++;
    if (p == end) return NULL;
    char quote = *p++;
    const char *stop = memchr(p, quote, (size_t)(end - p));
    if (!stop) return NULL;
    if ((size_t)(own_end - own) >= n && !memcmp(own_end - n, name, n) && ((size_t)(own_end - own) == n || own_end[-(int64_t)n - 1] == ':')) {
      an_bytes b = {0};
      an_xml_add(&b, p, stop - p, false);
      an_str *s = an_xml_taken(&b);
      an_grow_free(&b);
      return s;
    }
    p = stop + 1;
  }
  return NULL;
}

// Text for a new file. Signs that XML cannot have are left out.
static void an_xml_put(an_bytes *b, const char *p, int64_t len) {
  for (int64_t i = 0, from = 0; i <= len; i++) {
    unsigned char c = i < len ? (unsigned char)p[i] : 0;
    const char *as = c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : c < 32 && c != '\t' && c != '\n' ? "" : NULL;
    if (!as) continue;
    an_grow_add(b, p + from, i - from);
    an_grow_add(b, as, (int64_t)strlen(as));
    from = i + 1;
  }
}

static void an_xml_put_c(an_bytes *b, const char *s) { an_grow_add(b, s, (int64_t)strlen(s)); }

// ---------- Files of Office ----------

// Looks into an Excel or Word file. `part` is the file that must be in it.
static bool an_office_look(an_zip *z, const an_str *data, const char *part, const char *wrong, const char *old, an_std_error *e) {
  *z = (an_zip){0};
  if (data->len >= 4 && !memcmp(data->data, "\xD0\xCF\x11\xE0", 4)) return an_std_fail(e, AN_STD_BAD_INPUT, old, NULL);
  if (data->len < 4 || memcmp(data->data, "PK", 2)) return an_std_fail(e, AN_STD_BAD_INPUT, wrong, NULL);
  if (!an_zip_look(z, data, e)) return false;
  if (an_zip_find(z, part, (int64_t)strlen(part))) return true;
  an_zip_free(z);
  return an_std_fail(e, AN_STD_BAD_INPUT, wrong, NULL);
}

#pragma GCC diagnostic pop
#endif
