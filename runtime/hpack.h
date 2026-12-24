// HPACK (RFC 7541): the short way in which HTTP/2 writes headers. A part of http2.h.
// Both sides remember the last headers, so that the next request can name them with one byte.
#ifndef AN_HPACK_H
#define AN_HPACK_H

#define AN_HPACK_ROOM 4096 // bytes to remember, each header counts 32 more. The normal size, and never more
#define AN_HPACK_MOST (AN_HPACK_ROOM / 32)
#define AN_HPACK_FIXED 61

typedef struct { int name_len, value_len; char text[]; } an_hpack_entry;
typedef struct {
  an_hpack_entry *entries[AN_HPACK_MOST]; // a ring. `newest` is the place of the last one
  int newest, count;
  int size, limit;
  bool changed;    // only for sending: the limit is new, and the other side does not know yet
  int lowest;      // the smallest limit since then
  an_bytes a, b;   // for reading
} an_hpack;

static const char *const an_hpack_fixed[AN_HPACK_FIXED][2] = {
    {":authority", ""}, {":method", "GET"}, {":method", "POST"}, {":path", "/"}, {":path", "/index.html"}, {":scheme", "http"}, {":scheme", "https"},
    {":status", "200"}, {":status", "204"}, {":status", "206"}, {":status", "304"}, {":status", "400"}, {":status", "404"}, {":status", "500"},
    {"accept-charset", ""}, {"accept-encoding", "gzip, deflate"}, {"accept-language", ""}, {"accept-ranges", ""}, {"accept", ""}, {"access-control-allow-origin", ""},
    {"age", ""}, {"allow", ""}, {"authorization", ""}, {"cache-control", ""}, {"content-disposition", ""}, {"content-encoding", ""}, {"content-language", ""},
    {"content-length", ""}, {"content-location", ""}, {"content-range", ""}, {"content-type", ""}, {"cookie", ""}, {"date", ""}, {"etag", ""}, {"expect", ""},
    {"expires", ""}, {"from", ""}, {"host", ""}, {"if-match", ""}, {"if-modified-since", ""}, {"if-none-match", ""}, {"if-range", ""}, {"if-unmodified-since", ""},
    {"last-modified", ""}, {"link", ""}, {"location", ""}, {"max-forwards", ""}, {"proxy-authenticate", ""}, {"proxy-authorization", ""}, {"range", ""}, {"referer", ""},
    {"refresh", ""}, {"retry-after", ""}, {"server", ""}, {"set-cookie", ""}, {"strict-transport-security", ""}, {"transfer-encoding", ""}, {"user-agent", ""},
    {"vary", ""}, {"via", ""}, {"www-authenticate", ""}};

// ---------- Huffman codes ----------
// Only the length of each code is needed: codes of the same length follow each other, and longer ones come after
// shorter ones. Number 256 is the end, which must never be sent.

static const unsigned char an_huffman_bits[257] = {
    13, 23, 28, 28, 28, 28, 28, 28, 28, 24, 30, 28, 28, 30, 28, 28, 28, 28, 28, 28, 28, 28, 30, 28, 28, 28, 28, 28, 28, 28, 28, 28,
    6,  10, 10, 12, 13, 6,  8,  11, 10, 10, 8,  11, 8,  6,  6,  6,  5,  5,  5,  6,  6,  6,  6,  6,  6,  6,  7,  8,  15, 6,  12, 10,
    13, 6,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  7,  8,  7,  8,  13, 19, 13, 14, 6,
    15, 5,  6,  5,  6,  5,  6,  6,  6,  5,  7,  7,  6,  6,  6,  5,  6,  7,  6,  5,  5,  6,  7,  7,  7,  7,  7,  15, 11, 14, 13, 28,
    20, 22, 20, 20, 22, 22, 22, 23, 22, 23, 23, 23, 23, 23, 24, 23, 24, 24, 22, 23, 24, 23, 23, 23, 23, 21, 22, 23, 22, 23, 23, 24,
    22, 21, 20, 22, 22, 23, 23, 21, 23, 22, 22, 24, 21, 22, 23, 23, 21, 21, 22, 21, 23, 22, 23, 23, 20, 22, 22, 22, 23, 22, 22, 23,
    26, 26, 20, 19, 22, 23, 22, 25, 26, 26, 26, 27, 27, 26, 24, 25, 19, 21, 26, 27, 27, 26, 27, 24, 21, 21, 26, 26, 28, 27, 27, 27,
    20, 24, 20, 21, 22, 21, 21, 23, 22, 22, 25, 25, 24, 24, 26, 23, 26, 27, 26, 26, 27, 27, 27, 27, 27, 28, 27, 27, 27, 27, 27, 26, 30};

static struct {
  bool ready;
  uint32_t code[257];
  uint32_t first[31]; // the first code of each length
  short start[31], count[31], symbol[257]; // the symbols, sorted by length
} an_huffman;

static void an_huffman_start(void) {
  if (an_huffman.ready) return;
  uint32_t code = 0;
  int at = 0;
  for (int bits = 1; bits <= 30; bits++) {
    code <<= 1;
    an_huffman.first[bits] = code;
    an_huffman.start[bits] = (short)at;
    for (int i = 0; i < 257; i++)
      if (an_huffman_bits[i] == bits) an_huffman.code[i] = code++, an_huffman.symbol[at++] = (short)i, an_huffman.count[bits]++;
  }
  an_huffman.ready = true;
}

// False when it is not correct: the end inside the text, or a rest that is too long or not all ones.
static bool an_huffman_read(const unsigned char *p, int64_t len, an_bytes *out) {
  uint32_t code = 0;
  int bits = 0;
  bool ones = true;
  char b[256];
  int n = 0;
  for (int64_t i = 0; i < len; i++)
    for (int k = 7; k >= 0; k--) {
      int bit = p[i] >> k & 1;
      code = code << 1 | (uint32_t)bit;
      ones = ones && bit;
      if (++bits > 30) return false;
      uint32_t place = code - an_huffman.first[bits];
      if (code < an_huffman.first[bits] || place >= (uint32_t)an_huffman.count[bits]) continue;
      int symbol = an_huffman.symbol[an_huffman.start[bits] + (int)place];
      if (symbol == 256) return false;
      b[n++] = (char)symbol;
      if (n == sizeof b && !an_grow_add(out, b, n)) return false;
      if (n == sizeof b) n = 0;
      code = 0, bits = 0, ones = true;
    }
  return bits < 8 && ones && an_grow_add(out, b, n);
}

static int64_t an_huffman_size(an_view v) {
  int64_t bits = 0;
  for (int64_t i = 0; i < v.len; i++) bits += an_huffman_bits[(unsigned char)v.data[i]];
  return (bits + 7) / 8;
}

static void an_huffman_write(an_bytes *out, an_view v) {
  uint64_t held = 0;
  int bits = 0;
  for (int64_t i = 0; i < v.len; i++) {
    unsigned char c = (unsigned char)v.data[i];
    held = held << an_huffman_bits[c] | an_huffman.code[c];
    for (bits += an_huffman_bits[c]; bits >= 8; bits -= 8) an_grow_add(out, &(char){(char)(held >> (bits - 8))}, 1);
  }
  if (bits) an_grow_add(out, &(char){(char)(held << (8 - bits) | 0xFF >> bits)}, 1);
}

// ---------- What was sent before ----------

static void an_hpack_start(an_hpack *t) {
  *t = (an_hpack){.limit = AN_HPACK_ROOM};
  an_huffman_start();
}

static void an_hpack_shrink(an_hpack *t, int most) { // forgets the oldest ones
  while (t->size > most) {
    int at = (t->newest - t->count + 1 + 2 * AN_HPACK_MOST) % AN_HPACK_MOST;
    t->size -= t->entries[at]->name_len + t->entries[at]->value_len + 32;
    free(t->entries[at]);
    t->entries[at] = NULL;
    t->count--;
  }
}

static void an_hpack_free(an_hpack *t) {
  an_hpack_shrink(t, 0);
  an_grow_free(&t->a);
  an_grow_free(&t->b);
}

static bool an_hpack_remember(an_hpack *t, an_view name, an_view value) {
  int64_t size = name.len + value.len + 32;
  if (size > t->limit) return an_hpack_shrink(t, 0), true;
  an_hpack_entry *e = malloc(sizeof *e + (size_t)(name.len + value.len)); // before the old ones go: `name` can be in one
  if (!e) return false;
  *e = (an_hpack_entry){.name_len = (int)name.len, .value_len = (int)value.len};
  if (name.len) memcpy(e->text, name.data, (size_t)name.len);
  if (value.len) memcpy(e->text + name.len, value.data, (size_t)value.len);
  an_hpack_shrink(t, t->limit - (int)size);
  t->newest = (t->newest + 1) % AN_HPACK_MOST;
  t->entries[t->newest] = e;
  t->count++;
  t->size += (int)size;
  return true;
}

static bool an_hpack_get(const an_hpack *t, uint64_t number, an_view *name, an_view *value) {
  if (!number || number > (uint64_t)(AN_HPACK_FIXED + t->count)) return false;
  if (number <= AN_HPACK_FIXED) {
    *name = an_view_of(an_hpack_fixed[number - 1][0]);
    *value = an_view_of(an_hpack_fixed[number - 1][1]);
    return true;
  }
  const an_hpack_entry *e = t->entries[(t->newest - (int)(number - AN_HPACK_FIXED - 1) + AN_HPACK_MOST) % AN_HPACK_MOST];
  *name = (an_view){e->text, e->name_len};
  *value = (an_view){e->text + e->name_len, e->value_len};
  return true;
}

// ---------- Reading ----------

static bool an_hpack_number(const unsigned char **p, const unsigned char *end, int bits, uint64_t *out) {
  uint64_t most = (1u << bits) - 1;
  if (*p >= end) return false;
  *out = *(*p)++ & most;
  if (*out < most) return true;
  for (int shift = 0; shift <= 21; shift += 7) { // nothing here needs more than 28 bits
    if (*p >= end) return false;
    unsigned char c = *(*p)++;
    *out += (uint64_t)(c & 127) << shift;
    if (!(c & 128)) return true;
  }
  return false;
}

static bool an_hpack_text(const unsigned char **p, const unsigned char *end, an_bytes *room, an_view *out) {
  uint64_t len;
  bool coded = *p < end && (**p & 128);
  if (!an_hpack_number(p, end, 7, &len) || len > (uint64_t)(end - *p)) return false;
  *out = (an_view){(const char *)*p, (int64_t)len};
  *p += len;
  if (!coded) return true;
  room->len = 0;
  if (!an_huffman_read((const unsigned char *)out->data, out->len, room)) return false;
  *out = (an_view){room->data ? room->data : "", room->len};
  return true;
}

// Calls `each` for every header. False when the block is not correct: then the whole connection must end, because
// both sides do not remember the same any more.
static bool an_hpack_read(an_hpack *t, const unsigned char *p, int64_t len, void (*each)(void *data, an_view name, an_view value), void *data) {
  const unsigned char *end = p + len;
  bool first = true; // a new size may only come at the start
  while (p < end) {
    unsigned char c = *p;
    uint64_t number;
    an_view name, value;
    if ((c & 0xE0) == 0x20) {
      if (!first || !an_hpack_number(&p, end, 5, &number) || number > AN_HPACK_ROOM) return false;
      t->limit = (int)number;
      an_hpack_shrink(t, t->limit);
      continue;
    }
    first = false;
    if (c & 0x80) {
      if (!an_hpack_number(&p, end, 7, &number) || !an_hpack_get(t, number, &name, &value)) return false;
      each(data, name, value);
      continue;
    }
    bool keep = c & 0x40;
    if (!an_hpack_number(&p, end, keep ? 6 : 4, &number)) return false;
    if (number ? !an_hpack_get(t, number, &name, &value) : !an_hpack_text(&p, end, &t->a, &name)) return false;
    if (!an_hpack_text(&p, end, &t->b, &value)) return false;
    each(data, name, value);
    if (keep && !an_hpack_remember(t, name, value)) return false;
  }
  return true;
}

// ---------- Writing ----------

static void an_hpack_put_number(an_bytes *out, int start, int bits, uint64_t n) {
  uint64_t most = (1u << bits) - 1;
  if (n < most) { an_grow_add(out, &(char){(char)((uint64_t)start | n)}, 1); return; }
  an_grow_add(out, &(char){(char)((uint64_t)start | most)}, 1);
  for (n -= most; n >= 128; n >>= 7) an_grow_add(out, &(char){(char)(n | 128)}, 1);
  an_grow_add(out, &(char){(char)n}, 1);
}

static void an_hpack_put_text(an_bytes *out, an_view v) {
  int64_t coded = an_huffman_size(v);
  bool shorter = coded < v.len;
  an_hpack_put_number(out, shorter ? 0x80 : 0, 7, (uint64_t)(shorter ? coded : v.len));
  if (shorter) an_huffman_write(out, v);
  else an_grow_add(out, v.data, v.len);
}

// The other side remembers only so much. It hears about the change in the next headers.
static void an_hpack_set_limit(an_hpack *t, uint32_t most) {
  int limit = most < AN_HPACK_ROOM ? (int)most : AN_HPACK_ROOM;
  if (limit == t->limit) return;
  if (!t->changed || limit < t->lowest) t->lowest = limit;
  t->changed = true;
  t->limit = limit;
  an_hpack_shrink(t, limit);
}

static void an_hpack_begin(an_hpack *t, an_bytes *out) { // before the first header of an answer
  if (!t->changed) return;
  if (t->lowest < t->limit) an_hpack_put_number(out, 0x20, 5, (uint64_t)t->lowest);
  an_hpack_put_number(out, 0x20, 5, (uint64_t)t->limit);
  t->changed = false;
}

// `name` has small letters. Values that are secret, or different every time, are not remembered.
static void an_hpack_put(an_hpack *t, an_bytes *out, an_view name, an_view value) {
  static const char *const changing[] = {"date", "content-length", "content-range", "etag", "last-modified", "location", "retry-after"};
  int same_name = 0;
  bool secret = an_view_is(name, "set-cookie"), keep = !secret && name.len + value.len < 1000;
  for (int i = 1; i <= AN_HPACK_FIXED + t->count; i++) {
    an_view n, v;
    an_hpack_get(t, (uint64_t)i, &n, &v);
    if (n.len != name.len || memcmp(n.data, name.data, (size_t)n.len)) continue;
    if (!secret && v.len == value.len && !memcmp(v.data, value.data, (size_t)v.len)) {
      an_hpack_put_number(out, 0x80, 7, (uint64_t)i);
      return;
    }
    if (!same_name) same_name = i;
  }
  for (size_t i = 0; i < sizeof changing / sizeof *changing; i++) keep = keep && !an_view_is(name, changing[i]);
  if (keep) an_hpack_put_number(out, 0x40, 6, (uint64_t)same_name);
  else an_hpack_put_number(out, secret ? 0x10 : 0, 4, (uint64_t)same_name);
  if (!same_name) an_hpack_put_text(out, name);
  an_hpack_put_text(out, value);
  if (keep && !an_hpack_remember(t, name, value)) out->failed = true;
}

#endif
