// Text for pdf.h that needs more than the letters of Western Europe, such as Urdu and Arabic. Part of pdf.h.
// The way of a text: letters > a font for each letter > its direction (the bidi rules of Unicode, UAX 9) > how each letter
// joins > how wide it is > lines > glyphs from left to right (`signs`), which an_pdf_show_signs writes on the page.
#ifndef AN_PDF_LETTERS_H
#define AN_PDF_LETTERS_H
#include "pdf_font.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

enum { AN_PDF_OWN_FONT, AN_PDF_LIKE_HELVETICA, AN_PDF_HELVETICA, AN_PDF_CHOICES = 2 + AN_SYSTEM_FONTS }; // the order in which fonts are tried

typedef struct { // a glyph on a line, from left to right. Sizes are in thousandths of the size of the text
  uint16_t glyph;
  uint8_t font;
  int text, letters; // which letters it shows, in `shown`
  int word, word_end; // the letters of its word, when the word is written from right to left
  double wide, x, y;
} an_pdf_sign;

typedef struct {
  unsigned *c, *shown;
  uint32_t *script;
  uint8_t *class, *level, *font, *form;
  bool *mark, *stuck; // stuck: a line cannot end before this letter
  double *wide;
  int n, sign_count, sign_room, shown_count, shown_room;
  an_pdf_sign *signs;
  const an_font *fonts[AN_PDF_CHOICES];
  bool bold, urdu;
} an_pdf_rich;

static void an_pdf_rich_free(an_pdf_rich *r) {
  if (!r) return;
  free(r->c), free(r->shown), free(r->script), free(r->class), free(r->level), free(r->font), free(r->form), free(r->mark), free(r->stuck), free(r->wide), free(r->signs), free(r);
}

// ---------- What Unicode says about a letter ----------

static uint8_t an_uni_class(unsigned c) {
  int low = 0, high = sizeof an_uni_bidi / sizeof *an_uni_bidi;
  while (low < high) {
    int mid = (low + high) / 2;
    if (an_uni_bidi[mid] >> 5 <= c) low = mid + 1;
    else high = mid;
  }
  return (uint8_t)(an_uni_bidi[low - 1] & 31);
}

// The other one of two brackets, such as ( and ), or the same letter.
static unsigned an_uni_mirror(unsigned c, bool *opens) {
  static const uint16_t pairs[] = {'(', ')', '[', ']', '{', '}', 0x2045, 0x2046, 0x207D, 0x207E, 0x208D, 0x208E, 0x2308, 0x2309, 0x230A, 0x230B, 0x2329, 0x232A,
    0x2768, 0x2769, 0x276A, 0x276B, 0x276C, 0x276D, 0x276E, 0x276F, 0x2770, 0x2771, 0x2772, 0x2773, 0x2774, 0x2775, 0x27C5, 0x27C6, 0x27E6, 0x27E7, 0x27E8, 0x27E9, 0x27EA, 0x27EB,
    0x27EC, 0x27ED, 0x27EE, 0x27EF, 0x2983, 0x2984, 0x2985, 0x2986, 0x2987, 0x2988, 0x2989, 0x298A, 0x298B, 0x298C, 0x2991, 0x2992, 0x2993, 0x2994, 0x2995, 0x2996, 0x2997, 0x2998,
    0x29FC, 0x29FD, 0x2E22, 0x2E23, 0x2E24, 0x2E25, 0x2E26, 0x2E27, 0x2E28, 0x2E29, 0x3008, 0x3009, 0x300A, 0x300B, 0x300C, 0x300D, 0x300E, 0x300F, 0x3010, 0x3011, 0x3014, 0x3015,
    0x3016, 0x3017, 0x3018, 0x3019, 0x301A, 0x301B, 0xFE59, 0xFE5A, 0xFE5B, 0xFE5C, 0xFE5D, 0xFE5E, 0xFF08, 0xFF09, 0xFF3B, 0xFF3D, 0xFF5B, 0xFF5D, 0xFF5F, 0xFF60, 0xFF62, 0xFF63,
    0, 0, // these only turn around, but are not brackets:
    '<', '>', 0xAB, 0xBB, 0x2039, 0x203A, 0x2208, 0x220B, 0x2209, 0x220C, 0x220A, 0x220D, 0x223C, 0x223D, 0x2243, 0x22CD, 0x2252, 0x2253, 0x2254, 0x2255, 0x2264, 0x2265, 0x2266, 0x2267,
    0x2268, 0x2269, 0x226A, 0x226B, 0x226E, 0x226F, 0x2270, 0x2271, 0x2272, 0x2273, 0x2274, 0x2275, 0x2276, 0x2277, 0x2278, 0x2279, 0x227A, 0x227B, 0x2282, 0x2283, 0x2284, 0x2285,
    0x2286, 0x2287, 0x2288, 0x2289, 0x228A, 0x228B, 0x228F, 0x2290, 0x2291, 0x2292, 0x22A2, 0x22A3, 0x22C9, 0x22CA, 0x22D6, 0x22D7, 0x22D8, 0x22D9, 0x22DA, 0x22DB, 0x2A7D, 0x2A7E,
    0x2A85, 0x2A86, 0xFE64, 0xFE65, 0xFF1C, 0xFF1E};
  bool brackets = true;
  if (c > 0xFFFF || (c > 0x7D && c < 0xAB) || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) return c;
  for (size_t i = 0; i < sizeof pairs / sizeof *pairs; i++) {
    if (!pairs[i]) brackets = false;
    else if (pairs[i] == c) {
      if (opens) *opens = !(i & 1);
      return opens && !brackets ? c : pairs[i ^ 1];
    }
  }
  return c;
}

// How an Arabic letter joins: D on both sides, R only with the one before it, C makes others join, T is not there (marks), U never.
static char an_uni_joins(unsigned c, bool mark) {
  if (mark) return 'T';
  if (c == 0x200D || c == 0x640 || (c >= 0x883 && c <= 0x885)) return 'C';
  if (c >= 0x620 && c <= 0x6FF) {
    if (c == 0x621 || c == 0x674 || c == 0x6D4 || c == 0x6DD || c == 0x6DE || c == 0x6E9 || c == 0x6FD || c == 0x6FE || (c >= 0x660 && c <= 0x66D) || (c >= 0x6F0 && c <= 0x6F9)) return 'U';
    if ((c >= 0x622 && c <= 0x625) || c == 0x627 || c == 0x629 || (c >= 0x62F && c <= 0x632) || c == 0x648 || (c >= 0x671 && c <= 0x677 && c != 0x674) || (c >= 0x688 && c <= 0x699) || c == 0x6C0 ||
        (c >= 0x6C3 && c <= 0x6CB) || c == 0x6CD || c == 0x6CF || (c >= 0x6D2 && c <= 0x6D5) || c == 0x6EE || c == 0x6EF) return 'R';
    return c == 0x6E5 || c == 0x6E6 ? 'U' : 'D';
  }
  if (c >= 0x750 && c <= 0x77F) return (c >= 0x759 && c <= 0x75B) || c == 0x76B || c == 0x76C || c == 0x771 || c == 0x773 || c == 0x774 || c == 0x778 || c == 0x779 ? 'R' : 'D';
  if (c >= 0x870 && c <= 0x88E) return c <= 0x882 || c == 0x88E ? 'R' : c == 0x887 || c == 0x888 ? 'U' : 'D';
  if (c >= 0x8A0 && c <= 0x8C8) return (c >= 0x8AA && c <= 0x8AC) || c == 0x8AE || c == 0x8B1 || c == 0x8B2 || c == 0x8B9 ? 'R' : c == 0x8AD ? 'U' : 'D';
  return 'U';
}

// The way of writing, by its name in a font. 0: used in more than one, as spaces and points.
static uint32_t an_uni_script(unsigned c, uint8_t class) {
  static const struct { unsigned from, to; char name[5]; } list[] = {
    {0x41, 0x24F, "latn"}, {0x250, 0x2AF, "latn"}, {0x370, 0x3FF, "grek"}, {0x400, 0x52F, "cyrl"}, {0x531, 0x58F, "armn"}, {0x591, 0x5FF, "hebr"}, {0x600, 0x6FF, "arab"},
    {0x750, 0x77F, "arab"}, {0x780, 0x7BF, "thaa"}, {0x870, 0x8FF, "arab"}, {0xE00, 0xE7F, "thai"}, {0xE80, 0xEFF, "lao "}, {0x10A0, 0x10FF, "geor"}, {0x1200, 0x139F, "ethi"},
    {0x13A0, 0x13FF, "cher"}, {0x1C80, 0x1C8F, "cyrl"}, {0x1C90, 0x1CBF, "geor"}, {0x1E00, 0x1EFF, "latn"}, {0x1F00, 0x1FFF, "grek"}, {0x2C60, 0x2C7F, "latn"}, {0x2D00, 0x2D2F, "geor"},
    {0x2D30, 0x2D7F, "tfng"}, {0x2D80, 0x2DDF, "ethi"}, {0x2DE0, 0x2DFF, "cyrl"}, {0x2E80, 0x2FDF, "hani"}, {0x3041, 0x30FF, "kana"}, {0x3131, 0x318E, "hang"}, {0x31F0, 0x31FF, "kana"},
    {0x3400, 0x9FFF, "hani"}, {0xA000, 0xA4CF, "yi  "}, {0xA640, 0xA69F, "cyrl"}, {0xA720, 0xA7FF, "latn"}, {0xAC00, 0xD7A3, "hang"}, {0xF900, 0xFAFF, "hani"}, {0xFB00, 0xFB06, "latn"},
    {0xFB1D, 0xFB4F, "hebr"}, {0xFB50, 0xFDFF, "arab"}, {0xFE70, 0xFEFC, "arab"}, {0x1EE00, 0x1EEFF, "arab"}, {0x20000, 0x323AF, "hani"}};
  bool strong = class == AN_BIDI_L || class == AN_BIDI_R || class == AN_BIDI_AL || (c >= 0x60C && c <= 0x6FF && class != AN_BIDI_NSM); // Arabic commas and numbers too
  if (!strong || c == 0xD7 || c == 0xF7) return 0;
  for (size_t i = 0; i < sizeof list / sizeof *list; i++) {
    const unsigned char *n = (const unsigned char *)list[i].name;
    if (c >= list[i].from && c <= list[i].to) return (uint32_t)n[0] << 24 | (uint32_t)n[1] << 16 | (uint32_t)n[2] << 8 | n[3];
  }
  return 0;
}

// Ways of writing whose letters change their order or join by other rules than here, such as Hindi. Not drawing them is
// better than drawing them wrong.
static bool an_uni_other_rules(unsigned c) {
  static const unsigned ranges[][2] = {{0x700, 0x74F}, {0x7C0, 0x7FF}, {0x840, 0x86F}, {0x900, 0xDFF}, {0xF00, 0x109F}, {0x1100, 0x11FF}, {0x1700, 0x18AF}, {0x1900, 0x1C4F}, {0x1CC0, 0x1CFF},
    {0xA800, 0xA8FF}, {0xA900, 0xAADF}, {0xAAE0, 0xAAFF}, {0xABC0, 0xABFF}, {0xD7B0, 0xD7FF}, {0x10A00, 0x10A5F}, {0x10AC0, 0x10AFF}, {0x10B80, 0x10BAF}, {0x10D00, 0x10D3F}, {0x10F30, 0x10FDF},
    {0x11000, 0x11FFF}, {0x16100, 0x1613F}, {0x1E900, 0x1E95F}};
  for (size_t i = 0; i < sizeof ranges / sizeof *ranges; i++) if (c >= ranges[i][0] && c <= ranges[i][1]) return true;
  return false;
}

static bool an_uni_unseen(unsigned c) { // letters that only steer the others
  return (c >= 0x200B && c <= 0x200F) || (c >= 0x202A && c <= 0x202E) || (c >= 0x2060 && c <= 0x206F) || c == 0x61C || c == 0xFEFF || (c >= 0xFE00 && c <= 0xFE0F);
}

static bool an_uni_wide(unsigned c) { return (c >= 0x2E80 && c <= 0x9FFF) || (c >= 0xA000 && c <= 0xA4CF) || (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFF60) || c >= 0x20000; }

// May a line end between these two letters, without a space? As in Chinese, Japanese and Thai.
static bool an_uni_break(unsigned a, unsigned b) {
  static const unsigned not_first[] = {0x3001, 0x3002, 0x300D, 0x300F, 0x3009, 0x300B, 0x3011, 0x3015, 0x30FC, 0x30FB, 0xFF01, 0xFF09, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0xFF1F, 0x3005, 0x3063, 0x30C3,
    0x3083, 0x3085, 0x3087, 0x30E3, 0x30E5, 0x30E7, '.', ',', ')', '!', '?', ':', ';', ']', 0x201D, 0x2019};
  static const unsigned not_last[] = {0x300C, 0x300E, 0x3008, 0x300A, 0x3010, 0x3014, 0xFF08, '(', '[', 0x201C, 0x2018, 0xE40, 0xE41, 0xE42, 0xE43, 0xE44};
  bool thai = (a >= 0xE01 && a <= 0xEFF) && (b >= 0xE01 && b <= 0xE2E);
  if (!thai && !an_uni_wide(a) && !an_uni_wide(b)) return false;
  for (size_t i = 0; i < sizeof not_first / sizeof *not_first; i++) if (b == not_first[i]) return false;
  for (size_t i = 0; i < sizeof not_last / sizeof *not_last; i++) if (a == not_last[i]) return false;
  return a != ' ' && a != 0xA0 && b != 0xA0;
}

// The order in which marks on one letter are drawn: Unicode's, but in Arabic shadda comes before the vowels.
static unsigned an_uni_mark_order(unsigned c) {
  static const uint8_t hebrew[16] = {22, 15, 16, 17, 23, 18, 19, 20, 21, 14, 24, 12, 25, 13, 10, 11}; // for the classes 10 to 25
  unsigned k = an_uni_order_of(c);
  if (c == 0x654 || c == 0x655 || c == 0x658 || c == 0x6DC || c == 0x6E3 || c == 0x6E7 || c == 0x6E8) return 1;
  return k >= 10 && k <= 25 ? hebrew[k - 10] : k == 33 ? 27 : k >= 27 && k <= 32 ? k + 1 : k;
}

// Puts marks in their order, and makes one letter of a letter and a mark where Unicode has it. Gives the new length.
static int an_uni_compose(unsigned *c, int n) {
  for (int pass = 0, out = 0; pass < 2; pass++, out = 0) {
    for (int i = 1; i < n; i++) {
      unsigned k = pass ? an_uni_mark_order(c[i]) : an_uni_order_of(c[i]), v = c[i];
      int j = i;
      for (; k && j; j--) {
        unsigned before = pass ? an_uni_mark_order(c[j - 1]) : an_uni_order_of(c[j - 1]);
        if (before <= k) break;
        c[j] = c[j - 1];
      }
      c[j] = v;
    }
    if (pass) break;
    int start = -1;
    unsigned last = 0; // the class of the last mark that stayed
    for (int i = 0; i < n; i++) {
      unsigned k = an_uni_order_of(c[i]), one = 0;
      if (start >= 0 && (out == start + 1 || (last && last < k))) {
        unsigned a = c[start], b = c[i];
        int low = 0, high = sizeof an_uni_pairs / sizeof *an_uni_pairs / 3;
        while (low < high && !one) {
          int mid = (low + high) / 2;
          const uint16_t *p = an_uni_pairs + 3 * mid;
          if (a < p[0] || (a == p[0] && b < p[1])) high = mid;
          else if (a > p[0] || b > p[1]) low = mid + 1;
          else one = p[2];
        }
        if (a >= 0x1100 && a < 0x1113 && b >= 0x1161 && b < 0x1176) one = 0xAC00 + ((a - 0x1100) * 21 + b - 0x1161) * 28; // Korean
        if (a >= 0xAC00 && a < 0xD7A4 && !((a - 0xAC00) % 28) && b > 0x11A7 && b < 0x11C3) one = a + b - 0x11A7;
      }
      if (one) { c[start] = one; continue; }
      if (!k) start = out;
      last = k;
      c[out++] = c[i];
    }
    n = out;
  }
  return n;
}

// ---------- Direction: the bidi rules of Unicode ----------

static bool an_bidi_isolate(uint8_t k) { return k == AN_BIDI_LRI || k == AN_BIDI_RLI || k == AN_BIDI_FSI; }
static bool an_bidi_gone(uint8_t k) { return k == AN_BIDI_BN || (k >= AN_BIDI_LRE && k <= AN_BIDI_PDF); }

// The level that the first letter with a direction gives: 0 left to right, 1 right to left, -1 there is none (P2, P3).
static int an_bidi_base(const uint8_t *k, int n, bool in_isolate) {
  int deep = 0;
  for (int i = 0; i < n; i++) {
    if (an_bidi_isolate(k[i])) deep++;
    else if (k[i] == AN_BIDI_PDI) { if (!deep-- && in_isolate) return -1; if (deep < 0) deep = 0; }
    else if (!deep && (k[i] == AN_BIDI_L || k[i] == AN_BIDI_R || k[i] == AN_BIDI_AL)) return k[i] != AN_BIDI_L;
  }
  return -1;
}

// One row of letters with the same level (it may go on after an isolate): gives them their real level (W, N and I).
static void an_bidi_resolve(const unsigned *c, const uint8_t *first, uint8_t *k, uint8_t *level, uint8_t own, const int *row, int n, uint8_t start, uint8_t end) {
  uint8_t strong = start, way = own & 1 ? AN_BIDI_R : AN_BIDI_L;
#define K(i) k[row[i]]
  for (int i = 0; i < n; i++) { // W1
    uint8_t before = i ? K(i - 1) : start;
    if (K(i) == AN_BIDI_NSM) K(i) = an_bidi_isolate(before) || before == AN_BIDI_PDI ? AN_BIDI_ON : before;
  }
  for (int i = 0; i < n; i++) { // W2
    if (K(i) == AN_BIDI_L || K(i) == AN_BIDI_R || K(i) == AN_BIDI_AL) strong = K(i);
    else if (K(i) == AN_BIDI_EN && strong == AN_BIDI_AL) K(i) = AN_BIDI_AN;
  }
  for (int i = 0; i < n; i++) if (K(i) == AN_BIDI_AL) K(i) = AN_BIDI_R; // W3
  for (int i = 1; i + 1 < n; i++) { // W4
    uint8_t a = K(i - 1), b = K(i + 1);
    if (a == b && ((K(i) == AN_BIDI_ES && a == AN_BIDI_EN) || (K(i) == AN_BIDI_CS && (a == AN_BIDI_EN || a == AN_BIDI_AN)))) K(i) = a;
  }
  for (int i = 0; i < n; i++) { // W5, W6
    if (K(i) == AN_BIDI_ET) {
      int to = i;
      while (to < n && K(to) == AN_BIDI_ET) to++;
      bool number = (i && K(i - 1) == AN_BIDI_EN) || (to < n && K(to) == AN_BIDI_EN);
      for (; i < to; i++) K(i) = number ? AN_BIDI_EN : AN_BIDI_ON;
      i--;
    } else if (K(i) == AN_BIDI_ES || K(i) == AN_BIDI_CS) K(i) = AN_BIDI_ON;
  }
  strong = start;
  for (int i = 0; i < n; i++) { // W7
    if (K(i) == AN_BIDI_L || K(i) == AN_BIDI_R) strong = K(i);
    else if (K(i) == AN_BIDI_EN && strong == AN_BIDI_L) K(i) = AN_BIDI_L;
  }
  // N0: brackets take the direction of what is in them, or before them.
  struct { unsigned close; int at; } open[63];
  int deep = 0, *closed = NULL;
  for (int i = 0; i < n; i++) {
    bool opens = false;
    if (K(i) != AN_BIDI_ON) continue;
    unsigned other = an_uni_mirror(c[row[i]], &opens);
    if (other == c[row[i]]) continue;
    if (opens) {
      if (deep == 63) break;
      open[deep].close = other, open[deep++].at = i;
    } else for (int o = deep - 1; o >= 0; o--) {
      if (open[o].close != c[row[i]]) continue;
      if (!closed) closed = an_get((size_t)n * sizeof *closed);
      closed[open[o].at] = i, deep = o;
      break;
    }
  }
  strong = start;
  for (int i = 0; closed && i < n; i++) {
    uint8_t t = K(i) == AN_BIDI_EN || K(i) == AN_BIDI_AN ? AN_BIDI_R : K(i), set = 0;
    if (closed[i]) {
      bool same = false, against = false;
      for (int j = i + 1; j < closed[i] && !same; j++) {
        uint8_t in = K(j) == AN_BIDI_EN || K(j) == AN_BIDI_AN ? AN_BIDI_R : K(j);
        if (in == way) same = true;
        else if (in == AN_BIDI_L || in == AN_BIDI_R) against = true;
      }
      set = same || (against && strong == way) ? way + 1 : against ? strong + 1 : 0;
      if (set) {
        int both[2] = {i, closed[i]};
        for (int b = 0; b < 2; b++) {
          K(both[b]) = t = (uint8_t)(set - 1);
          for (int j = both[b] + 1; j < n && first[row[j]] == AN_BIDI_NSM; j++) K(j) = t;
        }
      }
    }
    if (t == AN_BIDI_L || t == AN_BIDI_R) strong = t;
  }
  free(closed);
  for (int i = 0; i < n; i++) { // N1, N2
    uint8_t t = K(i);
    if (t == AN_BIDI_L || t == AN_BIDI_R || t == AN_BIDI_EN || t == AN_BIDI_AN) continue;
    int to = i;
    while (to < n && K(to) != AN_BIDI_L && K(to) != AN_BIDI_R && K(to) != AN_BIDI_EN && K(to) != AN_BIDI_AN) to++;
    uint8_t before = !i ? start : K(i - 1) == AN_BIDI_L ? AN_BIDI_L : AN_BIDI_R, after = to == n ? end : K(to) == AN_BIDI_L ? AN_BIDI_L : AN_BIDI_R;
    for (; i < to; i++) K(i) = before == after ? before : way;
    i--;
  }
  for (int i = 0; i < n; i++) level[row[i]] = (uint8_t)(own + (own & 1 ? K(i) != AN_BIDI_R : K(i) == AN_BIDI_R ? 1 : K(i) == AN_BIDI_L ? 0 : 2)); // I1, I2
#undef K
}

static void an_bidi(const unsigned *c, const uint8_t *first, uint8_t *level, int n, int base) {
  struct { uint8_t level, turn; bool isolate; } stack[127] = {{(uint8_t)base, 0, false}};
  int deep = 0, too_deep_isolates = 0, too_deep = 0, isolates = 0, count = 0;
  uint8_t *k = an_get((size_t)n + 1);
  int *match = an_get(((size_t)n + 1) * sizeof *match), *open = an_get(((size_t)n + 1) * sizeof *open), *row = an_get(((size_t)n + 1) * sizeof *row);
  bool *done = an_get((size_t)n + 1);
  if (n) memcpy(k, first, (size_t)n);
  for (int i = 0; i < n; i++) { // which isolate ends where. 0: nowhere
    if (an_bidi_isolate(k[i])) open[count++] = i;
    else if (k[i] == AN_BIDI_PDI && count) match[open[--count]] = i, match[i] = -1;
  }
  for (int i = 0; i < n; i++) { // X1 to X8
    uint8_t t = k[i], now = stack[deep].level;
    bool isolate = an_bidi_isolate(t);
    if (t == AN_BIDI_PDI) {
      if (too_deep_isolates) too_deep_isolates--;
      else if (isolates) {
        too_deep = 0;
        while (!stack[deep].isolate) deep--;
        deep--, isolates--;
      }
      now = stack[deep].level;
    }
    level[i] = now;
    if (isolate || (t >= AN_BIDI_LRE && t <= AN_BIDI_RLO)) {
      bool right = t == AN_BIDI_RLE || t == AN_BIDI_RLO || t == AN_BIDI_RLI || (t == AN_BIDI_FSI && an_bidi_base(first + i + 1, n - i - 1, true) == 1);
      int next = right ? (now + 1) | 1 : (now + 2) & ~1;
      if (isolate && stack[deep].turn) k[i] = (uint8_t)(stack[deep].turn - 1);
      if (next <= 125 && !too_deep_isolates && !too_deep) {
        deep++, isolates += isolate;
        stack[deep].level = (uint8_t)next, stack[deep].isolate = isolate;
        stack[deep].turn = t == AN_BIDI_LRO ? AN_BIDI_L + 1 : t == AN_BIDI_RLO ? AN_BIDI_R + 1 : 0;
      } else if (isolate) too_deep_isolates++;
      else if (!too_deep_isolates) too_deep++;
    } else if (t == AN_BIDI_PDF) {
      if (too_deep_isolates) continue;
      if (too_deep) too_deep--;
      else if (!stack[deep].isolate && deep) deep--;
    } else if (t != AN_BIDI_BN && stack[deep].turn) k[i] = (uint8_t)(stack[deep].turn - 1);
  }
  uint8_t *result = an_get((size_t)n + 1);
  for (int i = 0; i < n; i++) { // X10: a row is all of one level, and goes on after an isolate in it
    if (done[i] || an_bidi_gone(first[i])) continue;
    int len = 0, at = i, end = i, before = i - 1;
    uint8_t own = level[i];
    for (;;) {
      for (; at < n && (an_bidi_gone(first[at]) || (level[at] == own && !done[at])); at++)
        if (!an_bidi_gone(first[at])) row[len++] = end = at, done[at] = true;
      if (!an_bidi_isolate(first[end]) || match[end] <= 0 || done[match[end]]) break;
      at = match[end];
    }
    int next = end + 1;
    while (next < n && an_bidi_gone(first[next])) next++;
    while (before >= 0 && an_bidi_gone(first[before])) before--;
    int left = before >= 0 ? level[before] : base, right = next < n && !an_bidi_isolate(first[end]) ? level[next] : base;
    an_bidi_resolve(c, first, k, result, own, row, len, (left > own ? left : own) & 1 ? AN_BIDI_R : AN_BIDI_L, (right > own ? right : own) & 1 ? AN_BIDI_R : AN_BIDI_L);
  }
  if (n) memcpy(level, result, (size_t)n);
  free(result);
  for (int i = 0; i < n; i++) if (an_bidi_gone(first[i])) level[i] = i ? level[i - 1] : (uint8_t)base;
  free(k), free(match), free(open), free(row), free(done);
}

// ---------- Fonts for the letters ----------

static void an_pdf_no_letter(an_pdf *d, unsigned c, const char *before, const char *after, int line) {
  char message[300], letter[5] = {0};
  if (c < 0x80) letter[0] = (char)c;
  else if (c < 0x800) letter[0] = (char)(0xC0 | c >> 6), letter[1] = (char)(0x80 | (c & 63));
  else if (c < 0x10000) letter[0] = (char)(0xE0 | c >> 12), letter[1] = (char)(0x80 | (c >> 6 & 63)), letter[2] = (char)(0x80 | (c & 63));
  else letter[0] = (char)(0xF0 | c >> 18), letter[1] = (char)(0x80 | (c >> 12 & 63)), letter[2] = (char)(0x80 | (c >> 6 & 63)), letter[3] = (char)(0x80 | (c & 63));
  bool shown = c >= 160;
  snprintf(message, sizeof message, "%s%s%s%s(U+%04X)%s", before, shown ? "`" : "", shown ? letter : "", shown ? "` " : "", c, after);
  an_pdf_problem(d, line, message);
}

// The font for this choice, or NULL. `*fake`: it is not bold, so its letters must be made thicker.
static const an_font *an_pdf_font_of(const an_pdf *d, int choice, bool bold, bool *fake) {
  *fake = false;
  if (choice == AN_PDF_HELVETICA) return NULL;
  if (choice == AN_PDF_OWN_FONT) {
    if (!d->own) return NULL;
    *fake = bold && !d->ownBold;
    return (const an_font *)((an_str *const *)d->files->data)[(bold && d->ownBold ? d->ownBold : d->own) - 1]->data;
  }
  int which = choice == AN_PDF_LIKE_HELVETICA ? 0 : choice - 2;
  const an_font *f = an_system_font(which, bold);
  if (!f && bold) f = an_system_font(which, false), *fake = f != NULL;
  return f;
}

static bool an_pdf_has(an_pdf *d, an_pdf_rich *r, int choice, unsigned c) {
  bool fake;
  if (choice == AN_PDF_HELVETICA) return an_pdf_code(c) != 0;
  if (!r->fonts[choice]) r->fonts[choice] = an_pdf_font_of(d, choice, r->bold, &fake);
  return r->fonts[choice] && an_font_glyph(r->fonts[choice], c);
}

// The font that the program gave is used for all letters that it has. Without it: one font for the whole text when there is
// one that has all its letters. Else each letter gets the first font that has it,
// and spaces, points, numbers and marks stay with the letters before them.
static bool an_pdf_choose(an_pdf *d, an_pdf_rich *r, int line) {
  for (int k = 0; k < (d->own ? 1 : AN_PDF_CHOICES); k++) {
    int i = 0;
    while (i < r->n && (r->c[i] == '\n' || an_uni_unseen(r->c[i]) || an_pdf_has(d, r, k, r->c[i]))) i++;
    if (i == r->n) { memset(r->font, k, (size_t)r->n); return true; }
  }
  int now = -1, open = 0;
  for (int i = 0; i < r->n; i++) {
    unsigned c = r->c[i];
    bool weak = c == '\n' || an_uni_unseen(c), common = r->mark[i] || (r->class[i] != AN_BIDI_L && r->class[i] != AN_BIDI_R && r->class[i] != AN_BIDI_AL);
    if (common && !weak && now < 0) { // waits for the first real letter
      bool letter_follows = false;
      for (int k = i + 1; k < r->n && !letter_follows; k++) letter_follows = r->class[k] == AN_BIDI_L || r->class[k] == AN_BIDI_R || r->class[k] == AN_BIDI_AL;
      if (letter_follows) continue;
    }
    if (weak) { r->font[i] = (uint8_t)(now < 0 ? 0 : now); continue; }
    int k = 0;
    if (common && now >= 0 && an_pdf_has(d, r, now, c)) k = now;
    else while (k < AN_PDF_CHOICES && !an_pdf_has(d, r, k, c)) k++;
    if (k == AN_PDF_CHOICES) return an_pdf_no_letter(d, c, "No font on this computer has the letter ", ". Give a font that has it, such as: try await doc.font(\"fonts/My.ttf\")", line), false;
    if (!common) {
      if (now < 0) for (; open < i; open++) { // those that waited
        int o = k;
        if (r->c[open] == '\n' || an_uni_unseen(r->c[open])) { r->font[open] = (uint8_t)k; continue; }
        if (!an_pdf_has(d, r, o, r->c[open])) for (o = 0; o < AN_PDF_CHOICES && !an_pdf_has(d, r, o, r->c[open]); o++) {}
        if (o == AN_PDF_CHOICES) return an_pdf_no_letter(d, r->c[open], "No font on this computer has the letter ", ". Give a font that has it, such as: try await doc.font(\"fonts/My.ttf\")", line), false;
        r->font[open] = (uint8_t)o;
      }
      now = k;
    }
    r->font[i] = (uint8_t)k;
  }
  return true;
}

// ---------- From letters to signs ----------

static bool an_pdf_shape(an_pdf *d, an_pdf_rich *r, an_shape *s, const unsigned *c, int from, int n, bool rtl, int line) {
  int bad = an_shape_run(s, r->fonts[r->font[from]], c, r->form + from, r->mark + from, n, rtl, r->script[from] ? r->script[from] : 0x44464C54, r->urdu);
  if (bad >= 0) an_pdf_no_letter(d, c[bad], "This font cannot join the letter ", ". Use another font for this text", line);
  if (bad == -2) an_pdf_problem(d, line, "A font of this PDF is broken, or its rules are too long. Use another font");
  return bad == -1;
}

static int an_pdf_run_end(const an_pdf_rich *r, int from, int to) { // as long as the font, the direction and the way of writing are the same
  int i = from + 1;
  while (i < to && r->level[i] == r->level[from] && r->font[i] == r->font[from] && r->script[i] == r->script[from]) i++;
  return i;
}

// Finds the direction, the form and the width of each letter of the lines from..to.
static bool an_pdf_measure(an_pdf *d, an_pdf_rich *r, int from, int to, int line) {
  int base = an_bidi_base(r->class + from, to - from, false), before = -1;
  an_bidi(r->c + from, r->class + from, r->level + from, to - from, base == 1);
  for (int i = from; i < to; i++) {
    char how = an_uni_joins(r->c[i], r->mark[i]);
    bool joins = false;
    if (how == 'T' || (how == 'U' && an_uni_unseen(r->c[i]) && r->c[i] != 0x200C)) continue;
    if (before >= 0 && how != 'U') {
      char last = an_uni_joins(r->c[before], false);
      joins = last == 'D' || last == 'C';
    }
    if (joins) r->form[before] = r->form[before] & AN_FORM_ALONE ? AN_FORM_START : r->form[before] & AN_FORM_END ? AN_FORM_MIDDLE : r->form[before];
    if (how == 'R' || how == 'D' || (how == 'U' && r->script[i] == 0x61726162)) r->form[i] = joins ? AN_FORM_END : AN_FORM_ALONE;
    before = i;
  }
  uint32_t script = 0;
  for (int i = from; i < to && !script; i++) script = r->script[i];
  for (int i = from; i < to; i++) if (r->script[i]) script = r->script[i]; else r->script[i] = script;
  for (int i = from, end; i < to; i = end) {
    end = an_pdf_run_end(r, i, to);
    if (r->font[i] == AN_PDF_HELVETICA) {
      for (int k = i; k < end; k++) { int code = an_pdf_code(r->c[k]); r->wide[k] = code < 32 ? 0 : an_pdf_widths[r->bold][code - 32]; }
      continue;
    }
    an_shape s;
    bool ok = an_pdf_shape(d, r, &s, r->c + i, i, end - i, r->level[i] & 1, line);
    for (int k = 0, last = 0; ok && k < s.count; k++) {
      if (s.g[k].from >= 0) last = s.into[s.g[k].from];
      r->wide[i + last] += s.g[k].wide * 1000.0 / s.f->units;
    }
    for (int k = i; ok && k < end; k++) r->stuck[k] = r->mark[k] || s.into[k - i] != k - i;
    an_shape_free(&s);
    if (!ok) return false;
  }
  return true;
}

static an_pdf_sign *an_pdf_add_sign(an_pdf_rich *r) {
  if (r->sign_count == r->sign_room) r->sign_room = r->sign_room * 2 + 32, r->signs = an_grow(r->signs, (size_t)r->sign_room, sizeof *r->signs);
  an_pdf_sign *g = &r->signs[r->sign_count++];
  *g = (an_pdf_sign){.text = r->shown_count};
  return g;
}

static void an_pdf_add_shown(an_pdf_rich *r, unsigned c) {
  if (r->shown_count == r->shown_room) r->shown_room = r->shown_room * 2 + 32, r->shown = an_grow(r->shown, (size_t)r->shown_room, sizeof *r->shown);
  r->shown[r->shown_count++] = c;
  r->signs[r->sign_count - 1].letters++;
}

// Readers mix up the letters of a joined word when signs hang over each other, so each word also has its text as it is read.
static void an_pdf_word(const an_pdf_rich *r, an_pdf_sign *g, int from, int to, int at) {
  if (r->c[at] == ' ') return;
  g->word = at, g->word_end = at + 1;
  while (g->word > from && r->c[g->word - 1] != ' ') g->word--;
  while (g->word_end < to && r->c[g->word_end] != ' ') g->word_end++;
}

// The signs for the letters from..to, which are one line. Gives how wide they are.
static double an_pdf_line_signs(an_pdf *d, an_pdf_rich *r, int from, int to, int line) {
  typedef struct { int from, to, level; } part;
  int count = 0, highest = 0, lowest = 127;
  double wide = 0;
  if (from >= to) return 0;
  for (int i = from; i < to; i = an_pdf_run_end(r, i, to)) count++;
  part *parts = an_get((size_t)count * sizeof *parts);
  count = 0;
  for (int i = from; i < to; i = parts[count++].to) {
    parts[count] = (part){i, an_pdf_run_end(r, i, to), r->level[i]};
    if (r->level[i] > highest) highest = r->level[i];
    if (r->level[i] & 1 && r->level[i] < lowest) lowest = r->level[i];
  }
  for (int level = highest; level >= lowest; level--) // L2
    for (int i = 0; i < count; i++) {
      if (parts[i].level < level) continue;
      int end = i;
      while (end < count && parts[end].level >= level) end++;
      for (int a = i, b = end - 1; a < b; a++, b--) { part p = parts[a]; parts[a] = parts[b], parts[b] = p; }
      i = end;
    }
  for (int p = 0; p < count && !d->problem; p++) {
    int start = parts[p].from, n = parts[p].to - start;
    bool rtl = parts[p].level & 1;
    uint8_t font = r->font[start];
    unsigned *c = an_get((size_t)n * sizeof *c);
    for (int i = 0; i < n; i++) {
      unsigned other = rtl ? an_uni_mirror(r->c[start + i], NULL) : r->c[start + i];
      c[i] = an_pdf_has(d, r, font, other) ? other : r->c[start + i];
    }
    if (font == AN_PDF_HELVETICA) {
      for (int k = 0; k < n; k++) {
        int i = rtl ? n - 1 - k : k, code = an_pdf_code(c[i]);
        if (code < 32) continue;
        an_pdf_sign *g = an_pdf_add_sign(r);
        g->glyph = (uint16_t)code, g->font = font, g->wide = an_pdf_widths[r->bold][code - 32];
        wide += g->wide;
      }
      free(c);
      continue;
    }
    an_shape s;
    if (an_pdf_shape(d, r, &s, c, start, n, rtl, line)) {
      int *first = an_get((size_t)n * sizeof *first), *next = an_get((size_t)n * sizeof *next); // the letters of each glyph, + 1
      for (int i = n - 1; i >= 0; i--) next[i] = first[s.into[i]], first[s.into[i]] = i + 1;
      double k = 1000.0 / s.f->units;
      for (int j = 0; j < s.count; j++) {
        const an_glyph *from_shape = &s.g[rtl ? s.count - 1 - j : j];
        an_pdf_sign *g = an_pdf_add_sign(r);
        g->glyph = from_shape->no_joiner ? (uint16_t)an_font_glyph(s.f, ' ') : from_shape->glyph;
        g->font = font, g->wide = from_shape->wide * k, g->x = from_shape->x * k, g->y = from_shape->y * k;
        wide += g->wide;
        const an_glyph *owner = from_shape; // a glyph that came from no letter belongs to the one before it
        while (owner->from < 0 && owner > s.g) owner--;
        if (rtl && owner->from >= 0) an_pdf_word(r, g, start, start + n, start + owner->from);
        if (from_shape->from >= 0 && s.into[from_shape->from] == from_shape->from)
          for (int i = first[from_shape->from]; i; i = next[i - 1]) if (!an_uni_unseen(c[i - 1]) || from_shape->no_joiner) an_pdf_add_shown(r, c[i - 1]);
      }
      free(first), free(next);
    }
    an_shape_free(&s);
    free(c);
  }
  free(parts);
  return wide;
}

// Reads a text: its letters, a font for each of them, and all that is needed to cut it into lines.
static an_pdf_rich *an_pdf_rich_new(an_pdf *d, const an_str *text, bool bold, int line) {
  an_pdf_rich *r = an_get(sizeof *r);
  size_t most = (size_t)text->len * 4 + 1;
  if (text->len > 20000000) return an_pdf_problem(d, line, "This text is too long for one text in a PDF"), r;
  r->bold = bold;
  r->c = an_get(most * sizeof *r->c);
  for (int64_t i = 0; i < text->len;) {
    unsigned c = an_pdf_letter(text, &i);
    if (c == '\r') continue;
    if (c == '\t') { for (int k = 0; k < 4; k++) r->c[r->n++] = ' '; continue; }
    if (c == 0xE33) { // Thai: sara am is a ring over the letter, and under its tone mark, and then sara aa
      int at = r->n;
      while (at && r->c[at - 1] >= 0xE48 && r->c[at - 1] <= 0xE4B) at--;
      memmove(r->c + at + 1, r->c + at, (size_t)(r->n++ - at) * sizeof *r->c);
      r->c[at] = 0xE4D, c = 0xE32;
    }
    r->c[r->n++] = c;
  }
  r->n = an_uni_compose(r->c, r->n);
  for (int i = 0; d->own && i < r->n; i++) { // a font may have a letter only as two parts, such as waw and hamza
    unsigned first = 0, second = 0;
    if (an_pdf_has(d, r, AN_PDF_OWN_FONT, r->c[i])) continue;
    for (size_t k = 0; k < sizeof an_uni_pairs / sizeof *an_uni_pairs; k += 3) if (an_uni_pairs[k + 2] == r->c[i]) first = an_uni_pairs[k], second = an_uni_pairs[k + 1];
    if (!first || !an_pdf_has(d, r, AN_PDF_OWN_FONT, first) || !an_pdf_has(d, r, AN_PDF_OWN_FONT, second)) continue;
    memmove(r->c + i + 1, r->c + i, (size_t)(r->n++ - i) * sizeof *r->c);
    r->c[i++] = first, r->c[i] = second;
  }
  size_t n = (size_t)r->n + 1;
  r->script = an_get(n * sizeof *r->script), r->class = an_get(n), r->level = an_get(n), r->font = an_get(n), r->form = an_get(n);
  r->mark = an_get(n * sizeof *r->mark), r->stuck = an_get(n * sizeof *r->stuck), r->wide = an_get(n * sizeof *r->wide);
  for (int i = 0; i < r->n; i++) {
    unsigned c = r->c[i];
    if (an_uni_other_rules(c)) return an_pdf_no_letter(d, c, "A PDF cannot show the letter ", " yet: this way of writing has rules of its own", line), r;
    r->class[i] = an_uni_class(c), r->mark[i] = r->class[i] == AN_BIDI_NSM, r->script[i] = an_uni_script(c, r->class[i]);
    r->urdu |= c == 0x679 || c == 0x688 || c == 0x691 || c == 0x6BA || c == 0x6D2 || c == 0x6D3 || c == 0x6C1; // letters that Persian and Arabic do not have
  }
  if (!an_pdf_choose(d, r, line)) return r;
  for (int from = 0, i = 0; i <= r->n; i++) {
    if (i < r->n && r->c[i] != '\n') continue;
    if (!an_pdf_measure(d, r, from, i, line)) return r;
    from = i + 1;
  }
  return r;
}

#pragma GCC diagnostic pop
#endif
