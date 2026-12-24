// Compresses many texts with runtime/gzip.h, and reads them back with a small reader of its own (RFC 1951).
// test.sh makes it with several settings of the C compiler, because one of them once made a wrong program on ARM.
#include "../../runtime/gzip.h"
#include <stdio.h>
#include <stdlib.h>

typedef struct { const unsigned char *in; int64_t len, at; uint32_t bits; int count; const char *problem; } reader;
typedef struct { int many[16], symbols[288]; } codes;

static int take(reader *r, int n) {
  int value = 0;
  for (int i = 0; i < n; i++) {
    if (!r->count) {
      if (r->at >= r->len) { r->problem = "it ends too early"; return 0; }
      r->bits = r->in[r->at++], r->count = 8;
    }
    value |= (int)(r->bits & 1) << i;
    r->bits >>= 1, r->count--;
  }
  return value;
}

static void make(codes *c, const int *size, int n) {
  int place[16] = {0};
  memset(c, 0, sizeof *c);
  for (int i = 0; i < n; i++) c->many[size[i]]++;
  c->many[0] = 0;
  for (int i = 1; i < 16; i++) place[i] = place[i - 1] + c->many[i - 1];
  for (int i = 0; i < n; i++) if (size[i]) c->symbols[place[size[i]]++] = i;
}

static int symbol(reader *r, const codes *c) {
  int code = 0, first = 0, index = 0;
  for (int i = 1; i < 16 && !r->problem; i++) {
    code |= take(r, 1);
    if (code - c->many[i] < first) return c->symbols[index + code - first];
    index += c->many[i], first = (first + c->many[i]) << 1, code <<= 1;
  }
  if (!r->problem) r->problem = "a code that does not exist";
  return 0;
}

// The size of the text, or -1 with a problem.
static int64_t unpack(reader *r, unsigned char *out, int64_t room) {
  static const int order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  int64_t n = 0;
  for (int last = 0; !last && !r->problem;) {
    last = take(r, 1);
    int kind = take(r, 2), size[320] = {0};
    codes lit, dist;
    if (kind == 0) {
      r->count = 0;
      int len = take(r, 16), other = take(r, 16);
      if ((len ^ other) != 0xFFFF) r->problem = "the size of a plain block";
      for (; len && !r->problem; len--) if (n < room) out[n++] = (unsigned char)take(r, 8); else r->problem = "too long";
      continue;
    }
    if (kind == 3) { r->problem = "the kind of a block"; break; }
    if (kind == 1) {
      for (int i = 0; i < 288; i++) size[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      make(&lit, size, 288);
      for (int i = 0; i < 30; i++) size[i] = 5;
      make(&dist, size, 30);
    } else {
      int lits = take(r, 5) + 257, dists = take(r, 5) + 1, smalls = take(r, 4) + 4, small[19] = {0};
      codes c;
      for (int i = 0; i < smalls; i++) small[order[i]] = take(r, 3);
      make(&c, small, 19);
      for (int i = 0; i < lits + dists && !r->problem;) {
        int what = symbol(r, &c), again = 1, value = what;
        if (what == 16) value = i ? size[i - 1] : 0, again = 3 + take(r, 2);
        if (what == 17) value = 0, again = 3 + take(r, 3);
        if (what == 18) value = 0, again = 11 + take(r, 7);
        if (i + again > lits + dists) { r->problem = "the sizes of the codes are too many"; break; }
        while (again--) size[i++] = value;
      }
      if (!size[256] && !r->problem) r->problem = "no code for the end of a block";
      make(&lit, size, lits);
      make(&dist, size + lits, dists);
    }
    while (!r->problem) {
      int s = symbol(r, &lit);
      if (s == 256) break;
      if (s < 256) { if (n < room) out[n++] = (unsigned char)s; else r->problem = "too long"; continue; }
      s -= 257;
      int len = s < 8 ? 3 + s : s == 28 ? 258 : 3 + ((4 + (s & 3)) << (s / 4 - 1)) + take(r, s / 4 - 1);
      int d = symbol(r, &dist), far = d < 4 ? 1 + d : 1 + ((2 + (d & 1)) << (d / 2 - 1)) + take(r, d / 2 - 1);
      if (s > 28 || d > 29 || far > n || n + len > room) { r->problem = "a copy from a wrong place"; break; }
      for (; len; len--, n++) out[n] = out[n - far];
    }
  }
  return r->problem ? -1 : n;
}

static uint32_t crc_of(const unsigned char *b, int64_t len) {
  uint32_t crc = ~0u;
  for (int64_t i = 0; i < len; i++) {
    crc ^= b[i];
    for (int k = 0; k < 8; k++) crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1)));
  }
  return ~crc;
}

static uint64_t state = 1;
static unsigned pick(unsigned n) {
  state = state * 6364136223846793005u + 1442695040888963407u;
  return (unsigned)(state >> 33) % n;
}

enum { MOST = 300000 };
int main(void) {
  unsigned char *text = malloc(MOST), *small = malloc(MOST + 1000), *back = malloc(MOST);
  an_gzip *z = malloc(sizeof *z);
  int bad = 0, tests = 0;
  if (!text || !small || !back || !z) return 1;
  for (int k = 0; k < 400; k++) {
    int kind = k % 8, n = 0, len = k < 40 ? 1 + k * 50 : 1 + (int)pick(k % 40 ? 9000 : MOST - 1);
    char piece[64];
    while (n < len) {
      int m = 0;
      if (kind == 0) m = snprintf(piece, sizeof piece, "[job a %u]", pick(20)); // as in the test of a whole website
      else if (kind == 1) m = snprintf(piece, sizeof piece, "<li class=\"item\">Number %u</li>\n", pick(100000));
      else if (kind == 2) piece[m++] = 'a';
      else if (kind == 3) piece[m++] = (char)pick(256);
      else if (kind == 4) piece[m++] = (char)('a' + pick(4));
      else if (kind == 5) piece[m++] = (char)(pick(100) ? ' ' : pick(256));
      else if (kind == 6) for (unsigned c = pick(3) ? pick(30) : pick(200) + 30; m < 40;) piece[m++] = (char)c;
      else for (m = 1 + (int)pick(60), memset(piece, 'x', 64); pick(3);) piece[pick(64)] = (char)pick(200);
      if (m > len - n) m = len - n;
      memcpy(text + n, piece, (size_t)m), n += m;
    }
    int64_t size = an_gzip_run(z, text, len, small, MOST + 1000);
    reader r = {.in = small, .len = size - 8, .at = 10};
    int64_t got = size > 18 ? unpack(&r, back, MOST) : -1;
    const unsigned char *end = small + size - 8;
    if (!r.problem && size <= 18) r.problem = "nothing came out";
    if (!r.problem && (got != len || memcmp(text, back, (size_t)len))) r.problem = "another text";
    if (!r.problem && r.at != r.len) r.problem = "something is left at the end";
    if (!r.problem && ((uint32_t)end[0] | (uint32_t)end[1] << 8 | (uint32_t)end[2] << 16 | (uint32_t)end[3] << 24) != crc_of(text, len)) r.problem = "the sum at the end";
    tests++;
    if (!r.problem) continue;
    if (++bad > 6) continue;
    printf("FAIL text %d, kind %d, %d bytes: %s. The start:", k, kind, len, r.problem);
    for (int i = 10; i < 34 && i < size; i++) printf(" %02x", small[i]);
    puts("");
  }
  printf("gzip: %d texts, %d failed\n", tests, bad);
  return bad > 0;
}
