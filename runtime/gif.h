// GIF pictures: reading them, for image.h. Of a moving picture, only the first one. The same on every computer.
// The file can come from a visitor: every size and place in it is checked.
#ifndef AN_GIF_H
#define AN_GIF_H
#include "webp.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct {
  const uint8_t *p, *colors; // colors: three bytes for each
  int64_t len, at;           // at: of the first piece with dots
  int w, h;                  // of the whole picture
  int left, top, wide, high; // of the part that has dots
  int count, clear;          // clear: the color that is not there, or -1
  bool in_turns;             // the lines come in four rounds
} an_gif;

static bool an_gif_is(const uint8_t *p, int64_t len) { return len >= 6 && (!memcmp(p, "GIF87a", 6) || !memcmp(p, "GIF89a", 6)); }

static bool an_gif_look(const uint8_t *p, int64_t len, an_gif *g) {
  *g = (an_gif){.p = p, .len = len, .clear = -1};
  if (len < 13) return false;
  g->w = p[6] | p[7] << 8, g->h = p[8] | p[9] << 8;
  int64_t at = 13;
  if (p[10] & 0x80) g->colors = p + at, g->count = 2 << (p[10] & 7), at += g->count * 3;
  while (at < len) {
    int kind = p[at++];
    if (kind == 0x21) {
      if (at + 6 < len && p[at] == 0xF9 && p[at + 1] == 4 && p[at + 2] & 1) g->clear = p[at + 5];
      at++;
      while (at < len && p[at]) at += p[at] + 1;
      at++;
    } else if (kind == 0x2C) {
      if (len - at < 9) return false;
      g->left = p[at] | p[at + 1] << 8, g->top = p[at + 2] | p[at + 3] << 8, g->wide = p[at + 4] | p[at + 5] << 8, g->high = p[at + 6] | p[at + 7] << 8;
      int flags = p[at + 8];
      at += 9;
      if (flags & 0x80) g->colors = p + at, g->count = 2 << (flags & 7), at += g->count * 3;
      g->in_turns = flags & 0x40;
      g->at = at;
      return g->colors && at < len && g->wide && g->high;
    } else return false;
  }
  return false;
}

// `out` has w x h dots: blue, green, red, and how much each covers.
static an_wp_result an_gif_read(const an_gif *g, uint32_t *out) {
  int first = g->p[g->at];
  if (first < 1 || first > 8) return AN_WP_BROKEN; // before any calculation with it
  typedef struct { uint16_t before[4096]; uint8_t last[4096], stack[4097]; } words;
  words *t = malloc(sizeof *t);
  if (!t) return AN_WP_MEMORY;
  memset(out, 0, (size_t)g->w * g->h * 4);
  const uint8_t *p = g->p + g->at + 1, *end = g->p + g->len;
  int size = first + 1, next = (1 << first) + 2, old = -1, piece = 0, bits = 0, top = 0, start = 0;
  uint32_t kept = 0;
  int64_t left = (int64_t)g->wide * g->high;
  int x = 0, y = 0, round = 0;
  bool ok = true;
  for (int i = 0; ok && i < 1 << first; i++) t->last[i] = (uint8_t)i;
  while (ok && left) {
    while (ok && bits < size) {
      if (!piece) ok = p < end && *p, piece = ok ? *p++ : 0;
      if (ok && p < end) kept |= (uint32_t)*p++ << bits, bits += 8, piece--; else ok = false;
    }
    if (!ok) break;
    int code = (int)(kept & ((1u << size) - 1));
    kept >>= size, bits -= size;
    if (code == 1 << first) { size = first + 1, next = (1 << first) + 2, old = -1; continue; }
    if (code == (1 << first) + 1 || code > next || (code == next && (old < 0 || next == 4096)) || (old < 0 && code > 1 << first)) { ok = false; break; }
    int word = code;
    if (code == next) t->stack[top++] = (uint8_t)start, word = old;
    for (; word >= 1 << first; word = t->before[word]) t->stack[top++] = t->last[word];
    start = t->last[word], t->stack[top++] = (uint8_t)start;
    if (old >= 0 && next < 4096) {
      t->before[next] = (uint16_t)old, t->last[next++] = (uint8_t)start;
      if (next == 1 << size && size < 12) size++;
    }
    old = code;
    for (; top && left; left--) {
      int color = t->stack[--top], cx = g->left + x, cy = g->top + y;
      if (color < g->count && color != g->clear && cx < g->w && cy < g->h && g->colors + color * 3 + 3 <= g->p + g->len) {
        const uint8_t *c = g->colors + color * 3;
        out[(int64_t)cy * g->w + cx] = 0xFF000000u | (uint32_t)c[0] << 16 | (uint32_t)c[1] << 8 | c[2];
      }
      if (++x < g->wide) continue;
      static const int begin[] = {0, 4, 2, 1}, step[] = {8, 8, 4, 2};
      x = 0, y += g->in_turns ? step[round] : 1;
      while (g->in_turns && y >= g->high && round < 3) y = begin[++round];
    }
    top = 0;
  }
  free(t);
  return ok ? AN_WP_GOOD : AN_WP_BROKEN;
}
#pragma GCC diagnostic pop
#endif
