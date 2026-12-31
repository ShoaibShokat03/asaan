// WebP pictures: writing them. For image.h, with the tables and the guesses of webp.h.
// With a loss, each square of 16 x 16 dots is guessed from its neighbours in several ways, and the way that costs least is taken.
#ifndef AN_WEBP_WRITE_H
#define AN_WEBP_WRITE_H
#include "webp.h"
#include "gif.h"
#include <math.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_WEBP_MOST 16383 // dots on one side
#ifndef AN_WP_PRICE
#define AN_WP_PRICE 3 // small: more bits for less error
#endif

typedef struct { uint8_t *data; int64_t len, room; bool failed; } an_wp_bytes;
static void an_wp_put(an_wp_bytes *b, const void *data, int64_t n) {
  if (b->len + n > b->room) {
    int64_t room = b->room * 2 > b->len + n ? b->room * 2 : b->len + n + 1024;
    uint8_t *bigger = b->failed ? NULL : realloc(b->data, (size_t)room);
    if (!bigger) { b->failed = true; return; }
    b->data = bigger, b->room = room;
  }
  memcpy(b->data + b->len, data, (size_t)n);
  b->len += n;
}
static inline void an_wp_put1(an_wp_bytes *b, int v) {
  uint8_t c = (uint8_t)v;
  if (b->len < b->room) b->data[b->len++] = c;
  else an_wp_put(b, &c, 1);
}
static void an_wp_put4(an_wp_bytes *b, uint32_t v) { uint8_t c[4] = {(uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24)}; an_wp_put(b, c, 4); }

// ---------- Exact: words for signs ----------

typedef struct { an_wp_bytes *to; uint64_t v; int bits; } an_wp_ink;
static inline void an_wp_write(an_wp_ink *k, uint32_t v, int n) {
  k->v |= (uint64_t)v << k->bits, k->bits += n;
  while (k->bits >= 8) an_wp_put1(k->to, (int)(k->v & 255)), k->v >>= 8, k->bits -= 8;
}
static void an_wp_write_end(an_wp_ink *k) { if (k->bits) an_wp_put1(k->to, (int)(k->v & 255)), k->v = 0, k->bits = 0; }

typedef struct { uint8_t size[280]; uint16_t code[280]; int used, last; } an_wp_book;

// Often used signs get short words, at most `most` bits long.
static void an_wp_book_make(an_wp_book *b, const uint32_t *often, int n, int most) {
  memset(b, 0, sizeof *b);
  for (int i = 0; i < n; i++) if (often[i]) b->used++, b->last = i;
  if (b->used < 2) { if (b->used) b->size[b->last] = 1; return; }
  for (uint32_t least = 1;; least *= 2) {
    struct { uint64_t weight; int up; } t[560];
    int order[280], leaves = 0, made = 0, a = 0, c = 0, deepest = 0;
    for (int i = 0; i < n; i++) if (often[i]) t[i].weight = often[i] > least ? often[i] : least, order[leaves++] = i;
    for (int gap = leaves / 2; gap; gap /= 2) for (int i = gap; i < leaves; i++) { // sorted by weight
      int v = order[i], k = i;
      for (; k >= gap && t[order[k - gap]].weight > t[v].weight; k -= gap) order[k] = order[k - gap];
      order[k] = v;
    }
    for (int k = 0; k < leaves - 1; k++, made++) { // the two lightest ones become one
      int two[2];
      for (int j = 0; j < 2; j++) two[j] = a < leaves && (c >= made || t[order[a]].weight <= t[280 + c].weight) ? order[a++] : 280 + c++;
      t[280 + made].weight = t[two[0]].weight + t[two[1]].weight, t[two[0]].up = t[two[1]].up = 280 + made;
    }
    int depth[280];
    depth[made - 1] = 0;
    for (int k = made - 1; k--;) depth[k] = depth[t[280 + k].up - 280] + 1;
    for (int k = 0; k < leaves; k++) {
      int d = depth[t[order[k]].up - 280] + 1;
      b->size[order[k]] = (uint8_t)(d > 255 ? 255 : d);
      if (d > deepest) deepest = d;
    }
    if (deepest <= most) break;
  }
  int code = 0;
  for (int k = 1; k <= 15; k++, code <<= 1) for (int i = 0; i < n; i++) if (b->size[i] == k) {
    int turned = 0;
    for (int c = 0; c < k; c++) turned |= (code >> c & 1) << (k - 1 - c);
    b->code[i] = (uint16_t)turned, code++;
  }
}
static inline void an_wp_say(an_wp_ink *k, const an_wp_book *b, int sign) { if (b->used > 1) an_wp_write(k, b->code[sign], b->size[sign]); }

static void an_wp_book_write(an_wp_ink *k, const an_wp_book *b, int n) {
  if (b->used <= 2 && b->last < 256) {
    int first = b->last;
    if (b->used == 2) for (int i = 0; i < b->last; i++) if (b->size[i]) first = i;
    an_wp_write(k, 1, 1), an_wp_write(k, b->used == 2, 1), an_wp_write(k, first > 1, 1), an_wp_write(k, (uint32_t)first, first > 1 ? 8 : 1);
    if (b->used == 2) an_wp_write(k, (uint32_t)b->last, 8);
    return;
  }
  static const uint8_t order[19] = {17, 18, 0, 1, 2, 3, 4, 5, 16, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15};
  uint8_t sign[280], more[280];
  uint32_t often[19] = {0};
  int count = 0, before = 8;
  for (int i = 0; i < n;) { // the sizes of the words, with short ways to say the same one again
    int same = 1;
    while (i + same < n && b->size[i + same] == b->size[i]) same++;
    i += same;
    int size = b->size[i - 1];
    if (size && size != before) sign[count] = (uint8_t)size, more[count++] = 0, same--;
    while (same) {
      int now = !size ? (same > 138 ? 138 : same) : same > 6 ? 6 : same;
      if (now < 3) { sign[count] = (uint8_t)size, more[count++] = 0, same--; continue; }
      if (size) sign[count] = 16, more[count++] = (uint8_t)(now - 3);
      else if (now < 11) sign[count] = 17, more[count++] = (uint8_t)(now - 3);
      else sign[count] = 18, more[count++] = (uint8_t)(now - 11);
      same -= now;
    }
    if (size) before = size;
  }
  for (int i = 0; i < count; i++) often[sign[i]]++;
  an_wp_book sizer;
  an_wp_book_make(&sizer, often, 19, 7);
  int last = 19;
  while (last > 4 && !sizer.size[order[last - 1]]) last--;
  an_wp_write(k, 0, 1), an_wp_write(k, (uint32_t)last - 4, 4);
  for (int i = 0; i < last; i++) an_wp_write(k, sizer.size[order[i]], 3);
  an_wp_write(k, 0, 1);
  for (int i = 0; i < count; i++) {
    an_wp_say(k, &sizer, sign[i]);
    if (sign[i] >= 16) an_wp_write(k, more[i], sign[i] == 16 ? 2 : sign[i] == 17 ? 3 : 7);
  }
}

static int an_wp_length_sign(uint32_t v, int *bits, uint32_t *more) {
  uint32_t d = v - 1;
  if (d < 4) return *bits = 0, *more = 0, (int)d;
  int high = 31 - __builtin_clz(d);
  *bits = high - 1, *more = d & ((1u << (high - 1)) - 1);
  return 2 * high + (int)(d >> (high - 1) & 1);
}

// Dots, or numbers that are kept as dots. What was there before is only pointed at.
static bool an_wp_write_dots(an_wp_ink *k, const uint32_t *dots, int w, int h, bool whole) {
  int64_t total = (int64_t)w * h, count = 0;
  int32_t *head = malloc(sizeof *head << 16), *chain = malloc((size_t)total * sizeof *chain);
  typedef struct { uint32_t a, n; } word; // n 0: the dot `a`. Else: n dots from `a` before
  word *words = malloc((size_t)total * sizeof *words);
  uint32_t *often = calloc(5 * 280, sizeof *often);
  uint8_t beside[128] = {0};
  if (!head || !chain || !words || !often) return free(head), free(chain), free(words), free(often), false;
  for (int i = 0; i < 120; i++) beside[an_wp_near[i]] = (uint8_t)(i + 1);
  memset(head, 255, sizeof *head << 16);
#define HASH(i) ((dots[i] * 0x9E3779B1u ^ dots[(i) + 1] * 0x85EBCA6Bu) >> 16)
  for (int64_t i = 0; i < total;) {
    int64_t best = 0, from = 0, most = total - i < 4096 ? total - i : 4096;
    if (most > 2) {
      int64_t at = head[HASH(i)];
      for (int look = 40; look-- && at >= 0 && i - at < (1 << 20) - 120; at = chain[at]) {
        if (best && dots[at + best] != dots[i + best]) continue;
        int64_t n = 0;
        while (n < most && dots[at + n] == dots[i + n]) n++;
        if (n > best) best = n, from = at;
        if (best == most) break;
      }
    }
    int64_t step = best > 2 ? best : 1;
    if (step > 1) {
      int64_t away = i - from, y = away / w, x = away % w;
      int place = x <= 8 && y < 8 ? beside[y << 4 | (8 - x)] : x > w - 8 && y < 7 ? beside[(y + 1) << 4 | (8 + w - x)] : 0, bits;
      uint32_t more, a = place ? (uint32_t)place : (uint32_t)away + 120;
      words[count++] = (word){a, (uint32_t)best};
      often[256 + an_wp_length_sign((uint32_t)best, &bits, &more)]++, often[4 * 280 + an_wp_length_sign(a, &bits, &more)]++;
    } else {
      uint32_t c = dots[i];
      words[count++] = (word){c, 0};
      often[c >> 8 & 255]++, often[280 + (c >> 16 & 255)]++, often[560 + (c & 255)]++, often[840 + (c >> 24)]++;
    }
    for (int64_t n = i + step; i < n; i++) if (i + 1 < total) chain[i] = head[HASH(i)], head[HASH(i)] = (int32_t)i;
  }
#undef HASH
  an_wp_book *books = malloc(5 * sizeof *books);
  if (books) {
    an_wp_write(k, 0, 1); // no cache of colours
    if (whole) an_wp_write(k, 0, 1); // the same words everywhere
    for (int i = 0; i < 5; i++) an_wp_book_make(&books[i], often + 280 * i, i == 0 ? 280 : i == 4 ? 40 : 256, 15), an_wp_book_write(k, &books[i], i == 0 ? 280 : i == 4 ? 40 : 256);
    for (int64_t i = 0; i < count; i++) {
      word c = words[i];
      if (!c.n) { an_wp_say(k, &books[0], c.a >> 8 & 255), an_wp_say(k, &books[1], c.a >> 16 & 255), an_wp_say(k, &books[2], c.a & 255), an_wp_say(k, &books[3], (int)(c.a >> 24)); continue; }
      int bits;
      uint32_t more;
      an_wp_say(k, &books[0], 256 + an_wp_length_sign(c.n, &bits, &more)), an_wp_write(k, more, bits);
      an_wp_say(k, &books[4], an_wp_length_sign(c.a, &bits, &more)), an_wp_write(k, more, bits);
    }
  }
  bool ok = books;
  free(books), free(head), free(chain), free(words), free(often);
  return ok;
}

static inline uint32_t an_wp_minus(uint32_t a, uint32_t b) { return (((a | 0xFF00FFu) - (b & 0xFF00FF00u)) & 0xFF00FF00u) | (((a | 0xFF00FF00u) - (b & 0xFF00FFu)) & 0xFF00FFu); }
static inline int an_wp_weight(uint32_t v) { int n = 0; for (int k = 0; k < 32; k += 8) n += abs((int8_t)(v >> k)); return n; }

static int an_wp_color_order(const void *a, const void *b) { uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b; return (x > y) - (x < y); }

// Up to `most` different colours, sorted. 0: there are more.
static int an_wp_colors(const uint32_t *dots, int64_t total, uint32_t *colors, int most) {
  uint32_t table[1024];
  uint8_t used[1024] = {0};
  int n = 0;
  for (int64_t i = 0; i < total; i++) {
    if (i && dots[i] == dots[i - 1]) continue;
    unsigned at = dots[i] * 0x9E3779B1u >> 22;
    while (used[at] && table[at] != dots[i]) at = (at + 1) & 1023;
    if (used[at]) continue;
    if (n == most) return 0;
    used[at] = 1, colors[n++] = table[at] = dots[i];
  }
  qsort(colors, (size_t)n, sizeof *colors, an_wp_color_order);
  return n;
}

// Writes the part after the head. `dots` is changed. alone: only the green counts, for the transparency.
static bool an_wp_write_exact(an_wp_bytes *to, uint32_t *dots, int w, int h, bool alone) {
  an_wp_ink k = {.to = to};
  int64_t total = (int64_t)w * h;
  uint32_t colors[256];
  int n = an_wp_colors(dots, total, colors, alone ? 16 : 256);
  bool ok = true;
  if (n) { // few colours: only their numbers, and several in one dot
    int bits = n > 16 ? 0 : n > 4 ? 1 : n > 2 ? 2 : 3, each = 8 >> bits, in_w = (w + (1 << bits) - 1) >> bits;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x += 1 << bits) {
      uint32_t v = 0;
      for (int i = 0; i < 1 << bits && x + i < w; i++) {
        uint32_t c = dots[(int64_t)y * w + x + i];
        int low = 0, high = n - 1;
        while (low < high) { int mid = (low + high) / 2; if (colors[mid] < c) low = mid + 1; else high = mid; }
        v |= (uint32_t)low << (each * i);
      }
      dots[(int64_t)y * in_w + (x >> bits)] = 0xFF000000u | v << 8;
    }
    for (int i = n; --i;) colors[i] = an_wp_minus(colors[i], colors[i - 1]);
    an_wp_write(&k, 1, 1), an_wp_write(&k, 3, 2), an_wp_write(&k, (uint32_t)n - 1, 8);
    ok = an_wp_write_dots(&k, colors, n, 1, false);
    an_wp_write(&k, 0, 1);
    ok = ok && an_wp_write_dots(&k, dots, in_w, h, true);
  } else {
    int tiles = (w + 15) >> 4, down = (h + 15) >> 4;
    uint32_t *how = malloc((size_t)tiles * (size_t)down * 4), *left = malloc((size_t)total * 4);
    ok = how && left;
    if (ok && !alone) {
      for (int64_t i = 0; i < total; i++) { uint32_t g = dots[i] >> 8 & 255; dots[i] = an_wp_minus(dots[i], g << 16 | g); }
      an_wp_write(&k, 1, 1), an_wp_write(&k, 2, 2);
    }
    for (int ty = 0; ok && ty < down; ty++) for (int tx = 0; tx < tiles; tx++) {
      int x0 = tx << 4, y0 = ty << 4, x1 = x0 + 16 < w ? x0 + 16 : w, y1 = y0 + 16 < h ? y0 + 16 : h, best = 0;
      int64_t least = INT64_MAX;
      for (int m = 1; m < 14; m++) {
        int64_t sum = 0;
        for (int y = y0 ? y0 : 1; y < y1 && sum < least; y++) for (int x = x0 ? x0 : 1; x < x1; x++) {
          const uint32_t *d = dots + (int64_t)y * w + x;
          sum += an_wp_weight(an_wp_minus(*d, an_wp_guess(m, d[-1], d[-w], d[1 - w], d[-w - 1])));
        }
        if (sum < least) least = sum, best = m;
      }
      how[ty * tiles + tx] = 0xFF000000u | (uint32_t)best << 8;
      for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) {
        const uint32_t *d = dots + (int64_t)y * w + x;
        left[(int64_t)y * w + x] = an_wp_minus(*d, !y ? (x ? d[-1] : 0xFF000000u) : !x ? d[-w] : an_wp_guess(best, d[-1], d[-w], d[1 - w], d[-w - 1]));
      }
    }
    if (ok) {
      an_wp_write(&k, 1, 1), an_wp_write(&k, 0, 2), an_wp_write(&k, 2, 3);
      ok = an_wp_write_dots(&k, how, tiles, down, false);
      an_wp_write(&k, 0, 1);
      ok = ok && an_wp_write_dots(&k, left, w, h, true);
    }
    free(how), free(left);
  }
  an_wp_write_end(&k);
  return ok && !to->failed;
}

// ---------- With a loss: bits with a chance ----------

typedef struct { an_wp_bytes *to; int range, value, run, bits; } an_wp_pen;

static void an_wp_pen_out(an_wp_pen *k) {
  int s = 8 + k->bits, v = k->value >> s;
  k->value -= v << s, k->bits -= 8;
  if ((v & 255) == 255) { k->run++; return; } // perhaps one is still added to these
  if ((v & 256) && k->to->len && !k->to->failed) k->to->data[k->to->len - 1]++;
  for (; k->run; k->run--) an_wp_put1(k->to, v & 256 ? 0 : 255);
  an_wp_put1(k->to, v & 255);
}
static int an_wp_pen_bit(an_wp_pen *k, int bit, int chance) {
  int split = (k->range * chance) >> 8;
  if (bit) k->value += split + 1, k->range -= split + 1;
  else k->range = split;
  if (k->range < 127) {
    int shift = __builtin_clz((unsigned)k->range + 1) - 24;
    k->range = ((k->range + 1) << shift) - 1, k->value <<= shift, k->bits += shift;
    if (k->bits > 0) an_wp_pen_out(k);
  }
  return bit;
}
static void an_wp_pen_value(an_wp_pen *k, int v, int n) { while (n--) an_wp_pen_bit(k, v >> n & 1, 128); }
static void an_wp_pen_end(an_wp_pen *k) { an_wp_pen_value(k, 0, 9 - k->bits), k->bits = 0, an_wp_pen_out(k); }

// ---------- With a loss: waves ----------

static void an_wp_forth(const uint8_t *from, int row, const uint8_t *guess, int16_t *out) { // from the dots that the guess did not find, to waves
  int t[16];
  for (int i = 0; i < 4; i++, from += row, guess += AN_WP_ROW) {
    int d0 = from[0] - guess[0], d1 = from[1] - guess[1], d2 = from[2] - guess[2], d3 = from[3] - guess[3], a = d0 + d3, b = d1 + d2, c = d1 - d2, d = d0 - d3;
    t[4 * i] = (a + b) * 8, t[4 * i + 1] = (c * 2217 + d * 5352 + 1812) >> 9, t[4 * i + 2] = (a - b) * 8, t[4 * i + 3] = (d * 2217 - c * 5352 + 937) >> 9;
  }
  for (int i = 0; i < 4; i++) {
    int a = t[i] + t[12 + i], b = t[4 + i] + t[8 + i], c = t[4 + i] - t[8 + i], d = t[i] - t[12 + i];
    out[i] = (int16_t)((a + b + 7) >> 4), out[4 + i] = (int16_t)(((c * 2217 + d * 5352 + 12000) >> 16) + (d != 0)), out[8 + i] = (int16_t)((a - b + 7) >> 4), out[12 + i] = (int16_t)((d * 2217 - c * 5352 + 51000) >> 16);
  }
}

static void an_wp_forth_means(const int16_t *in, int16_t *out) {
  int t[16];
  for (int i = 0; i < 4; i++, in += 64) {
    int a = in[0] + in[32], b = in[16] + in[48], c = in[16] - in[48], d = in[0] - in[32];
    t[4 * i] = a + b, t[4 * i + 1] = d + c, t[4 * i + 2] = d - c, t[4 * i + 3] = a - b;
  }
  for (int i = 0; i < 4; i++) {
    int a = t[i] + t[8 + i], b = t[4 + i] + t[12 + i], c = t[4 + i] - t[12 + i], d = t[i] - t[8 + i];
    out[i] = (int16_t)((a + b) >> 1), out[4 + i] = (int16_t)((d + c) >> 1), out[8 + i] = (int16_t)((d - c) >> 1), out[12 + i] = (int16_t)((a - b) >> 1);
  }
}

typedef struct { int step[2], many[2], add[2]; } an_wp_rough; // how waves become small numbers
static an_wp_rough an_wp_rough_of(const int *step, int first, int others) { // of 256: how early a number goes up
  return (an_wp_rough){{step[0], step[1]}, {(1 << 17) / step[0], (1 << 17) / step[1]}, {first << 9, others << 9}};
}
// `levels` are in the order of the file. `waves` become what the reader will see. Gives the place after the last number.
static int an_wp_small_numbers(int16_t *waves, int16_t *levels, int from, const an_wp_rough *r) {
  int last = 0;
  for (int n = from; n < 16; n++) {
    int at = an_wp_zigzag[n], i = n > 0, v = waves[at], size = abs(v), level = (int)(((int64_t)size * r->many[i] + r->add[i]) >> 17);
    if (level > 2047) level = 2047;
    levels[n] = (int16_t)(v < 0 ? -level : level), waves[at] = (int16_t)(levels[n] * r->step[i]);
    if (level) last = n + 1;
  }
  return last;
}

// ---------- With a loss: a picture ----------

typedef struct { uint8_t blocks, how_y, how_c, skip, how[16]; } an_wp_plan;
typedef struct {
  uint16_t cost[257]; // of a bit with this chance, in 1/256 bits
  an_wp_bytes list;   // for each bit: 2 bytes
  uint32_t (*seen)[2]; // for each of the 1056 chances: how often 0 and 1
  bool keep;          // else only the cost counts
  int sum;
} an_wp_teller;

static inline int an_wp_tell(an_wp_teller *t, int bit, int place) { // place: of a chance in the table, or 2048 + a chance that never changes
  int chance = place < 2048 ? ((const uint8_t *)an_wp_coeffs)[place] : place - 2048;
  t->sum += t->cost[bit ? 256 - chance : chance];
  if (t->keep) {
    if (place < 2048) t->seen[place][bit]++;
    an_wp_put1(&t->list, place & 255), an_wp_put1(&t->list, place >> 8 | bit << 7);
  }
  return bit;
}

static bool an_wp_tell_waves(an_wp_teller *t, int kind, int beside, int n, const int16_t *levels, int last) {
#define PLACE(n, beside) (kind * 264 + an_wp_bands[n] * 33 + (beside) * 11)
  int p = PLACE(n, beside);
  if (!an_wp_tell(t, last > n, p)) return false;
  while (n < 16) {
    int c = levels[n++], v = abs(c);
    if (!an_wp_tell(t, v != 0, p + 1)) { p = PLACE(n, 0); continue; }
    if (!an_wp_tell(t, v > 1, p + 2)) p = PLACE(n, 1);
    else {
      if (!an_wp_tell(t, v > 4, p + 3)) { if (an_wp_tell(t, v != 2, p + 4)) an_wp_tell(t, v == 4, p + 5); }
      else if (!an_wp_tell(t, v > 10, p + 6)) {
        if (!an_wp_tell(t, v > 6, p + 7)) an_wp_tell(t, v == 6, 2048 + 159);
        else an_wp_tell(t, v >= 9, 2048 + 165), an_wp_tell(t, !(v & 1), 2048 + 145);
      } else {
        int group = v < 3 + (8 << 1) ? 0 : v < 3 + (8 << 2) ? 1 : v < 3 + (8 << 3) ? 2 : 3, bit = group == 3 ? 10 : group + 2;
        an_wp_tell(t, group >> 1, p + 8), an_wp_tell(t, group & 1, p + 9 + (group >> 1));
        v -= 3 + (8 << group);
        for (const uint8_t *chance = an_wp_cats[group]; *chance; chance++, bit--) an_wp_tell(t, v >> bit & 1, 2048 + *chance);
      }
      p = PLACE(n, 2);
    }
    an_wp_tell(t, c < 0, 2048 + 128);
    if (n == 16 || !an_wp_tell(t, n < last, p)) return true;
  }
#undef PLACE
  return true;
}

static int an_wp_differs(const uint8_t *a, int row, const uint8_t *b, int n) { // the sum of the squares
  int sum = 0;
  for (int y = 0; y < n; y++, a += row, b += AN_WP_ROW) for (int x = 0; x < n; x++) sum += (a[x] - b[x]) * (a[x] - b[x]);
  return sum;
}

typedef struct { int16_t mean[16], y[16][16], c[8][16]; int mean_last, y_last[16], c_last[8]; } an_wp_levels;

typedef struct {
  int w, h, wide, high;
  uint8_t *from, *made; // the picture as light and two colours, and what a reader will see
  size_t dots;
  an_wp_plan *plans;
  an_wp_teller t;
  an_wp_rough y1, y2, uv;
  int64_t price; // of 1/256 bit, against 1/256 of the error
} an_wp_maker;

// The way to each guess in the tree: the place of the chance * 2 + the bit
static const uint8_t an_wp_ways[10][8] = {{0, 99}, {1, 2, 99}, {1, 3, 4, 99}, {1, 3, 5, 6, 8, 99}, {1, 3, 5, 6, 9, 10, 99}, {1, 3, 5, 6, 9, 11, 99}, {1, 3, 5, 7, 12, 99}, {1, 3, 5, 7, 13, 14, 99}, {1, 3, 5, 7, 13, 15, 16, 99}, {1, 3, 5, 7, 13, 15, 17, 99}};
static const uint8_t an_wp_colors_ways[4][4] = {{0, 99}, {1, 3, 5, 99}, {1, 2, 99}, {1, 3, 4, 99}}, an_wp_colors_chances[3] = {142, 114, 183};
static const uint8_t an_wp_square_ways[4][5] = {{1, 2, 6, 99}, {1, 3, 5, 99}, {1, 2, 7, 99}, {1, 3, 4, 99}}, an_wp_square_chances[4] = {145, 156, 128, 163};

static int an_wp_way_cost(const an_wp_teller *t, const uint8_t *way, const uint8_t *chances) {
  int sum = 0;
  for (; *way != 99; way++) sum += t->cost[*way & 1 ? 256 - chances[*way >> 1] : chances[*way >> 1]];
  return sum;
}
static void an_wp_way_write(an_wp_pen *k, const uint8_t *way, const uint8_t *chances) { for (; *way != 99; way++) an_wp_pen_bit(k, *way & 1, chances[*way >> 1]); }

#define BLOCK(d, i, row) ((d) + ((i) >> 2) * 4 * (row) + ((i) & 3) * 4)

// The whole square in one way. Gives the cost, and the dots in d.
static int64_t an_wp_try_square(an_wp_maker *m, const uint8_t *from, int row, uint8_t *d, int how, int mx, int my, const an_wp_near_waves *up, const an_wp_near_waves *left, an_wp_levels *o) {
  int16_t waves[16 * 16], means[16];
  uint8_t t[4], l[4];
  memcpy(t, up->y, 4), memcpy(l, left->y, 4);
  an_wp_square(d, 16, how, mx, my);
  for (int i = 0; i < 16; i++) an_wp_forth(BLOCK(from, i, row), row, BLOCK(d, i, AN_WP_ROW), waves + 16 * i);
  an_wp_forth_means(waves, means);
  o->mean_last = an_wp_small_numbers(means, o->mean, 0, &m->y2);
  m->t.sum = an_wp_way_cost(&m->t, an_wp_square_ways[how], an_wp_square_chances);
  an_wp_tell_waves(&m->t, 1, up->mean + left->mean, 0, o->mean, o->mean_last);
  for (int i = 0; i < 16; i++) {
    o->y_last[i] = an_wp_small_numbers(waves + 16 * i, o->y[i], 1, &m->y1);
    t[i & 3] = l[i >> 2] = an_wp_tell_waves(&m->t, 0, t[i & 3] + l[i >> 2], 1, o->y[i], o->y_last[i]);
  }
  an_wp_back_means(means, waves);
  for (int i = 0; i < 16; i++) an_wp_back(waves + 16 * i, BLOCK(d, i, AN_WP_ROW));
  return (int64_t)an_wp_differs(from, row, d, 16) * 256 + m->price * m->t.sum;
}

// Each of the 16 blocks in its own way. It stops when it costs more than the best so away.
static int64_t an_wp_try_blocks(an_wp_maker *m, const uint8_t *from, int row, uint8_t *d, uint8_t *how, const an_wp_near_waves *up, const an_wp_near_waves *left, const uint8_t *up_modes, const uint8_t *left_modes, int64_t least, an_wp_levels *o) {
  uint8_t t[4], l[4], tm[4], lm[4];
  memcpy(t, up->y, 4), memcpy(l, left->y, 4), memcpy(tm, up_modes, 4), memcpy(lm, left_modes, 4);
  for (int i = 1; i < 4; i++) memcpy(d + (4 * i - 1) * AN_WP_ROW + 16, d - AN_WP_ROW + 16, 4);
  int64_t sum = m->price * m->t.cost[145];
  for (int i = 0; i < 16 && sum < least; i++) {
    uint8_t *b = BLOCK(d, i, AN_WP_ROW), dots[16] = {0};
    const uint8_t *f = BLOCK(from, i, row), *chances = an_wp_parts[tm[i & 3]][lm[i >> 2]];
    int64_t first[3] = {INT64_MAX, INT64_MAX, INT64_MAX}, best = INT64_MAX;
    int pick[3] = {0}, said[10];
    for (int k = 0; k < 10; k++) { // the three best guesses are looked at closely
      an_wp_small(b, k);
      said[k] = an_wp_way_cost(&m->t, an_wp_ways[k], chances);
      int64_t score = (int64_t)an_wp_differs(f, row, b, 4) * 256 + 4 * m->price * said[k];
      int now = k;
      for (int j = 0; j < 3; j++) if (score < first[j]) {
        int64_t s = first[j];
        int p = pick[j];
        first[j] = score, pick[j] = now, score = s, now = p;
      }
    }
    for (int j = 0; j < 3; j++) {
      int16_t waves[16], levels[16] = {0};
      an_wp_small(b, pick[j]);
      an_wp_forth(f, row, b, waves);
      int last = an_wp_small_numbers(waves, levels, 0, &m->y1);
      m->t.sum = said[pick[j]];
      an_wp_tell_waves(&m->t, 3, t[i & 3] + l[i >> 2], 0, levels, last);
      if (last) an_wp_back(waves, b);
      int64_t score = (int64_t)an_wp_differs(f, row, b, 4) * 256 + m->price * m->t.sum;
      if (score >= best) continue;
      best = score, how[i] = (uint8_t)pick[j], o->y_last[i] = last;
      memcpy(o->y[i], levels, sizeof levels);
      for (int y = 0; y < 4; y++) memcpy(dots + 4 * y, b + y * AN_WP_ROW, 4);
    }
    for (int y = 0; y < 4; y++) memcpy(b + y * AN_WP_ROW, dots + 4 * y, 4);
    t[i & 3] = l[i >> 2] = o->y_last[i] > 0, tm[i & 3] = lm[i >> 2] = how[i];
    sum += best;
  }
  return sum;
}

static void an_wp_tell_square(an_wp_maker *m, an_wp_plan *plan, an_wp_near_waves *up, an_wp_near_waves *left, const an_wp_levels *o) {
  int any = plan->blocks ? 0 : o->mean_last;
  for (int i = 0; i < 16; i++) any |= o->y_last[i];
  for (int i = 0; i < 8; i++) any |= o->c_last[i];
  plan->skip = !any;
  if (!any) {
    uint8_t up_mean = up->mean, left_mean = left->mean;
    *up = *left = (an_wp_near_waves){0};
    if (plan->blocks) up->mean = up_mean, left->mean = left_mean;
    return;
  }
  m->t.keep = true;
  if (!plan->blocks) up->mean = left->mean = an_wp_tell_waves(&m->t, 1, up->mean + left->mean, 0, o->mean, o->mean_last);
  for (int i = 0; i < 16; i++) up->y[i & 3] = left->y[i >> 2] = an_wp_tell_waves(&m->t, plan->blocks ? 3 : 0, up->y[i & 3] + left->y[i >> 2], !plan->blocks, o->y[i], o->y_last[i]);
  for (int i = 0; i < 8; i++) {
    uint8_t *t = i < 4 ? up->u : up->v, *l = i < 4 ? left->u : left->v;
    t[i & 1] = l[i >> 1 & 1] = an_wp_tell_waves(&m->t, 2, t[i & 1] + l[i >> 1 & 1], 0, o->c[i], o->c_last[i]);
  }
  m->t.keep = false;
}

static void an_wp_squares(an_wp_maker *m, bool plain) { // finds the plan for each square, and tells its waves
  int row_y = m->wide * 16, row_c = m->wide * 8;
  uint8_t tiny[2][AN_WP_ROW * 27], *modes = calloc((size_t)m->wide, 4);
  an_wp_near_waves *above = calloc((size_t)m->wide, sizeof *above);
  if (!modes || !above) m->t.list.failed = true;
  const int start_y = AN_WP_ROW + 8, start_u = 18 * AN_WP_ROW + 4;
  for (int my = 0; my < m->high && !m->t.list.failed; my++) {
    an_wp_near_waves left = {0};
    uint8_t left_modes[4] = {0};
    for (int mx = 0; mx < m->wide; mx++) {
      size_t at_y = (size_t)my * 16 * (size_t)row_y + (size_t)mx * 16, at_u = m->dots + (size_t)my * 8 * (size_t)row_c + (size_t)mx * 8, at_v = at_u + m->dots / 4;
      an_wp_plan *plan = &m->plans[my * m->wide + mx];
      an_wp_levels sets[2] = {0};
      int best = 0; // which of the two is the best so away
      an_wp_around(tiny[0] + start_y, tiny[0] + start_u, tiny[0] + start_u + 16, m->made + at_y, m->made + at_u, m->made + at_v, row_y, row_c, mx, my, mx == m->wide - 1);
      memcpy(tiny[1], tiny[0], sizeof tiny[0]);
      int64_t least = INT64_MAX;
      plan->blocks = false;
      for (int how = 0; how < 4; how++) {
        int64_t score = an_wp_try_square(m, m->from + at_y, row_y, tiny[!best] + start_y, how, mx, my, &above[mx], &left, &sets[!best]);
        if (score < least) least = score, best = !best, plan->how_y = (uint8_t)how;
      }
      if (!plain) {
        uint8_t how[16];
        int64_t score = an_wp_try_blocks(m, m->from + at_y, row_y, tiny[!best] + start_y, how, &above[mx], &left, modes + 4 * mx, left_modes, least, &sets[!best]);
        if (score < least) best = !best, plan->blocks = true, memcpy(plan->how, how, 16);
      }
      for (int i = 0; i < 4; i++) modes[4 * mx + i] = plan->blocks ? plan->how[12 + i] : plan->how_y, left_modes[i] = plan->blocks ? plan->how[4 * i + 3] : plan->how_y;
      an_wp_levels *o = &sets[best];
      uint8_t colors[8 * 16];
      least = INT64_MAX;
      for (int how = 0; how < 4; how++) {
        an_wp_levels now;
        an_wp_near_waves t = above[mx], l = left;
        int64_t error = 0;
        m->t.sum = an_wp_way_cost(&m->t, an_wp_colors_ways[how], an_wp_colors_chances);
        for (int c = 0; c < 2; c++) {
          uint8_t *d = tiny[0] + start_u + 16 * c, *tn = c ? t.v : t.u, *ln = c ? l.v : l.u;
          const uint8_t *from = m->from + (c ? at_v : at_u);
          an_wp_square(d, 8, how, mx, my);
          for (int i = 0; i < 4; i++) {
            int16_t waves[16];
            uint8_t *b = d + (i >> 1) * 4 * AN_WP_ROW + (i & 1) * 4;
            int k = 4 * c + i;
            an_wp_forth(from + (i >> 1) * 4 * row_c + (i & 1) * 4, row_c, b, waves);
            now.c_last[k] = an_wp_small_numbers(waves, now.c[k], 0, &m->uv);
            tn[i & 1] = ln[i >> 1] = an_wp_tell_waves(&m->t, 2, tn[i & 1] + ln[i >> 1], 0, now.c[k], now.c_last[k]);
            if (now.c_last[k]) an_wp_back(waves, b);
          }
          error += an_wp_differs(from, row_c, d, 8);
        }
        int64_t score = error * 256 + m->price * m->t.sum;
        if (score >= least) continue;
        least = score, plan->how_c = (uint8_t)how;
        memcpy(o->c, now.c, sizeof o->c), memcpy(o->c_last, now.c_last, sizeof o->c_last);
        for (int y = 0; y < 8; y++) memcpy(colors + 16 * y, tiny[0] + start_u + y * AN_WP_ROW, 8), memcpy(colors + 16 * y + 8, tiny[0] + start_u + 16 + y * AN_WP_ROW, 8);
      }
      for (int y = 0; y < 16; y++) memcpy(m->made + at_y + (size_t)y * (size_t)row_y, tiny[best] + start_y + y * AN_WP_ROW, 16);
      for (int y = 0; y < 8; y++) memcpy(m->made + at_u + (size_t)y * (size_t)row_c, colors + 16 * y, 8), memcpy(m->made + at_v + (size_t)y * (size_t)row_c, colors + 16 * y + 8, 8);
      an_wp_tell_square(m, plan, &above[mx], &left, o);
    }
  }
  free(modes), free(above);
}
#undef BLOCK

static void an_wp_to_light(an_wp_maker *m, const uint32_t *dots) { // light for each dot, and colours for each 2 x 2
  int row_y = m->wide * 16, row_c = m->wide * 8;
  for (int y = 0; y < m->high * 16; y++) for (int x = 0; x < row_y; x++) {
    uint32_t c = dots[(int64_t)(y < m->h ? y : m->h - 1) * m->w + (x < m->w ? x : m->w - 1)];
    m->from[(size_t)y * (size_t)row_y + (size_t)x] = (uint8_t)((16839 * (int)(c >> 16 & 255) + 33059 * (int)(c >> 8 & 255) + 6420 * (int)(c & 255) + (1 << 15) + (16 << 16)) >> 16);
  }
  uint8_t *u = m->from + m->dots, *v = u + m->dots / 4;
  for (int y = 0; y < m->high * 8; y++) for (int x = 0; x < row_c; x++) {
    int r = 0, g = 0, b = 0, all = 0;
    for (int turn = 0; turn < 2 && !all; turn++) for (int i = 0; i < 4; i++) { // what cannot be seen does not count
      int sx = 2 * x + (i & 1), sy = 2 * y + (i >> 1);
      uint32_t c = dots[(int64_t)(sy < m->h ? sy : m->h - 1) * m->w + (sx < m->w ? sx : m->w - 1)];
      int much = turn ? 1 : (int)(c >> 24);
      r += much * (int)(c >> 16 & 255), g += much * (int)(c >> 8 & 255), b += much * (int)(c & 255), all += much;
    }
    r = (4 * r + all / 2) / all, g = (4 * g + all / 2) / all, b = (4 * b + all / 2) / all;
    u[(size_t)y * (size_t)row_c + (size_t)x] = an_wp_byte((-9719 * r - 19081 * g + 28800 * b + (128 << 18) + (1 << 17)) >> 18);
    v[(size_t)y * (size_t)row_c + (size_t)x] = an_wp_byte((28800 * r - 24116 * g - 4684 * b + (128 << 18) + (1 << 17)) >> 18);
  }
}

static bool an_wp_write_loss(an_wp_bytes *to, const uint32_t *dots, int w, int h, int quality) {
  an_wp_maker *m = calloc(1, sizeof *m);
  if (!m) return false;
  double part = quality / 100.0;
  int q = an_wp_clip((int)(127 * (1 - pow(part < 0.75 ? part * 2 / 3 : 2 * part - 1, 1.0 / 3)) + 0.5), 127);
  m->w = w, m->h = h, m->wide = (w + 15) / 16, m->high = (h + 15) / 16, m->dots = (size_t)m->wide * 16 * (size_t)m->high * 16;
  m->from = malloc(m->dots + m->dots / 2), m->made = malloc(m->dots + m->dots / 2), m->plans = calloc((size_t)m->wide * (size_t)m->high, sizeof *m->plans), m->t.seen = calloc(1056, sizeof *m->t.seen);
  bool ok = m->from && m->made && m->plans && m->t.seen;
  an_wp_bytes head = {0};
  an_wp_pen k = {0};
  for (int plain = 0; ok && plain < 2; plain++) {
    if (!plain) {
      static const int8_t none[5] = {0};
      an_wp_steps s = an_wp_steps_of(q, none);
      m->y1 = an_wp_rough_of(s.y1, 96, 110), m->y2 = an_wp_rough_of(s.y2, 96, 108), m->uv = an_wp_rough_of(s.uv, 110, 115);
      m->price = 1 + s.y1[1] * s.y1[1] * AN_WP_PRICE / 128;
      m->t.cost[0] = 4096;
      for (int i = 1; i < 257; i++) m->t.cost[i] = (uint16_t)(-log(i / 256.0) / log(2) * 256 + 0.5);
      an_wp_to_light(m, dots);
    }
    m->t.list.len = head.len = 0;
    memset(m->t.seen, 0, 1056 * sizeof *m->t.seen);
    an_wp_squares(m, plain);
    if ((ok = !m->t.list.failed) == false) break;
    // the head: how to read the rest
    uint8_t chances[1056];
    int skips = 0, count = m->wide * m->high, soft = an_wp_clip((an_wp_ac[q] >> 2) * 300 / 306, 63);
    for (int i = 0; i < count; i++) skips += m->plans[i].skip;
    k = (an_wp_pen){.to = &head, .range = 254, .bits = -8};
    an_wp_pen_value(&k, 0, 3); // no zones
    an_wp_pen_value(&k, 0, 1), an_wp_pen_value(&k, soft < 2 ? 0 : soft, 6), an_wp_pen_value(&k, 0, 3 + 1 + 2); // the soft lines, and one part
    an_wp_pen_value(&k, q, 7), an_wp_pen_value(&k, 0, 5 + 1);
    for (int i = 0; i < 1056; i++) {
      int old = ((const uint8_t *)an_wp_coeffs)[i], change = ((const uint8_t *)an_wp_updates)[i];
      int64_t zeros = m->t.seen[i][0], ones = m->t.seen[i][1];
      int fresh = ones ? an_wp_clip((int)(255 - ones * 255 / (zeros + ones)), 255) : 255;
      if (!fresh) fresh = 1;
      int64_t win = zeros * m->t.cost[old] + ones * m->t.cost[256 - old] + m->t.cost[change] - zeros * m->t.cost[fresh] - ones * m->t.cost[256 - fresh] - m->t.cost[256 - change] - 8 * 256;
      chances[i] = (uint8_t)(win > 0 ? fresh : old);
      if (an_wp_pen_bit(&k, win > 0, change)) an_wp_pen_value(&k, fresh, 8);
    }
    int skip_chance = an_wp_clip((int)((int64_t)(count - skips) * 255 / count), 255);
    if (!skip_chance) skip_chance = 1;
    an_wp_pen_value(&k, skips > 0, 1);
    if (skips) an_wp_pen_value(&k, skip_chance, 8);
    uint8_t *up = calloc((size_t)m->wide, 4);
    if (!up) { ok = false; break; }
    for (int my = 0, i = 0; my < m->high; my++) {
      uint8_t left[4] = {0};
      for (int mx = 0; mx < m->wide; mx++, i++) {
        const an_wp_plan *p = &m->plans[i];
        uint8_t *top = up + 4 * mx;
        if (skips) an_wp_pen_bit(&k, p->skip, skip_chance);
        if (p->blocks) {
          an_wp_pen_bit(&k, 0, 145);
          for (int b = 0; b < 16; b++) an_wp_way_write(&k, an_wp_ways[p->how[b]], an_wp_parts[top[b & 3]][left[b >> 2]]), top[b & 3] = left[b >> 2] = p->how[b];
        } else an_wp_way_write(&k, an_wp_square_ways[p->how_y], an_wp_square_chances), memset(top, p->how_y, 4), memset(left, p->how_y, 4);
        an_wp_way_write(&k, an_wp_colors_ways[p->how_c], an_wp_colors_chances);
      }
    }
    free(up);
    an_wp_pen_end(&k);
    if ((ok = !head.failed) == false) break;
    if (head.len >= 1 << 19) { // this part has a limit. Without the small blocks it is short
      ok = !plain;
      continue;
    }
    uint32_t tag = 1 << 4 | (uint32_t)head.len << 5;
    uint8_t start[10] = {(uint8_t)tag, (uint8_t)(tag >> 8), (uint8_t)(tag >> 16), 0x9D, 1, 0x2A, (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8)};
    an_wp_put(to, start, 10), an_wp_put(to, head.data, head.len);
    k = (an_wp_pen){.to = to, .range = 254, .bits = -8};
    for (int64_t i = 0; i < m->t.list.len; i += 2) {
      int v = m->t.list.data[i] | m->t.list.data[i + 1] << 8, place = v & 0x7FFF;
      an_wp_pen_bit(&k, v >> 15, place < 2048 ? chances[place] : place - 2048);
    }
    an_wp_pen_end(&k);
    break;
  }
  free(m->from), free(m->made), free(m->plans), free(m->t.seen), free(m->t.list.data), free(head.data), free(m);
  return ok && !to->failed;
}

// ---------- The file ----------

static void an_wp_part(an_wp_bytes *b, int64_t start) { // fills in the size of the part that began here
  uint32_t size = (uint32_t)(b->len - start - 8);
  if (size & 1) an_wp_put1(b, 0);
  if (!b->failed) for (int i = 0; i < 4; i++) b->data[start + 4 + i] = (uint8_t)(size >> 8 * i);
}

// Each dot is blue, green, red and how much it covers, from the lowest byte on. `dots` is changed. quality: 1 to 99, or 100 for exact.
static bool an_webp_write(uint32_t *dots, int w, int h, int quality, uint8_t **data, int64_t *len) {
  an_wp_bytes b = {0};
  int64_t total = (int64_t)w * h, start;
  bool clear = false, ok = w > 0 && h > 0 && w <= AN_WEBP_MOST && h <= AN_WEBP_MOST;
  for (int64_t i = 0; i < total && !clear; i++) clear = dots[i] >> 24 != 255;
  an_wp_put(&b, "RIFF\0\0\0\0WEBP", 12);
  if (ok && quality == 100) {
    for (int64_t i = 0; i < total; i++) if (!(dots[i] >> 24)) dots[i] = 0;
    uint32_t v = (uint32_t)(w - 1) | (uint32_t)(h - 1) << 14 | (uint32_t)clear << 28;
    start = b.len, an_wp_put(&b, "VP8L\0\0\0\0\x2F", 9), an_wp_put4(&b, v);
    ok = an_wp_write_exact(&b, dots, w, h, false);
    an_wp_part(&b, start);
  } else if (ok) {
    if (clear) {
      uint32_t *alone = malloc((size_t)total * 4);
      uint8_t size[10] = {0x10, 0, 0, 0, (uint8_t)(w - 1), (uint8_t)((w - 1) >> 8), 0, (uint8_t)(h - 1), (uint8_t)((h - 1) >> 8), 0};
      for (int64_t i = 0; alone && i < total; i++) alone[i] = 0xFF000000u | dots[i] >> 24 << 8;
      an_wp_put(&b, "VP8X\x0A\0\0\0", 8), an_wp_put(&b, size, 10);
      start = b.len, an_wp_put(&b, "ALPH\0\0\0\0\x01", 9);
      ok = alone && an_wp_write_exact(&b, alone, w, h, true);
      an_wp_part(&b, start);
      free(alone);
    }
    start = b.len, an_wp_put(&b, "VP8 \0\0\0\0", 8);
    ok = ok && an_wp_write_loss(&b, dots, w, h, quality);
    an_wp_part(&b, start);
  }
  ok = ok && !b.failed;
  if (!ok) return free(b.data), false;
  uint32_t size = (uint32_t)(b.len - 8);
  for (int i = 0; i < 4; i++) b.data[4 + i] = (uint8_t)(size >> 8 * i);
  return *data = b.data, *len = b.len, true;
}

#pragma GCC diagnostic pop
#endif
