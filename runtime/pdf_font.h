// Font files for pdf.h: reads a TrueType font (.ttf, .ttc), chooses and places its letters with its own OpenType tables
// (GSUB joins letters, GPOS places marks), and writes a small font with only the letters that a document uses.
//
// A font file may come from anyone, so nothing in it is trusted. All reading goes through an_f8, an_f16 and an_f32, which
// give 0 outside of the file. All loops have a limit, and `work` ends the shaping when a broken font asks for too much.
#ifndef AN_PDF_FONT_H
#define AN_PDF_FONT_H
#include "std.h"
#include "pdf_unicode.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_FONT_MOST ((int64_t)64 << 20) // bytes of a font file

typedef struct {
  const unsigned char *data; // of the whole file; someone else keeps it
  int64_t len;
  int64_t glyf, glyf_len, loca, hmtx, head, hhea, maxp, cmap, gsub, gpos, kern; // places in the file. 0: not there
  int64_t classes, mark_classes, mark_sets;                               // from the table GDEF
  int glyphs, metrics, units, up, down;                                   // up and down: how far letters reach from their line
  bool long_loca, whole, wide_cmap;                                       // whole: its maker does not allow to leave letters out
  char name[64];
} an_font;

// ---------- Reading ----------

static inline unsigned an_f8(const an_font *f, int64_t at) { return at >= 0 && at < f->len ? f->data[at] : 0; }
static inline unsigned an_f16(const an_font *f, int64_t at) { return at >= 0 && at <= f->len - 2 ? (unsigned)f->data[at] << 8 | f->data[at + 1] : 0; }
static inline int an_fs16(const an_font *f, int64_t at) { return (int16_t)an_f16(f, at); }
static inline uint32_t an_f32(const an_font *f, int64_t at) { return (uint32_t)an_f16(f, at) << 16 | an_f16(f, at + 2); }

// The glyph of a letter, or 0.
static unsigned an_font_glyph(const an_font *f, unsigned c) {
  unsigned g = 0;
  int64_t t = f->cmap;
  if (f->wide_cmap) {
    int64_t low = 0, high = an_f32(f, t + 12);
    while (low < high) {
      int64_t mid = (low + high) / 2, at = t + 16 + mid * 12;
      if (at > f->len) { high = mid; continue; }
      if (c < an_f32(f, at)) high = mid;
      else if (c > an_f32(f, at + 4)) low = mid + 1;
      else { uint32_t n = an_f32(f, at + 8) + (c - an_f32(f, at)); g = n > 0xFFFF ? 0 : n; break; }
    }
  } else if (c <= 0xFFFF) {
    int count = (int)an_f16(f, t + 6) / 2, low = 0, high = count;
    while (low < high) {
      int mid = (low + high) / 2;
      if (c > an_f16(f, t + 14 + 2 * mid)) low = mid + 1;
      else high = mid;
    }
    int64_t start = t + 16 + 2 * (int64_t)count + 2 * low, delta = start + 2 * count, range = delta + 2 * count;
    if (low < count && c >= an_f16(f, start)) {
      unsigned to = an_f16(f, range);
      g = !to ? c + an_f16(f, delta) : an_f16(f, range + to + 2 * (int64_t)(c - an_f16(f, start)));
      if (to && g) g += an_f16(f, delta);
      g &= 0xFFFF;
    }
  }
  return g < (unsigned)f->glyphs ? g : 0;
}

static int an_font_wide(const an_font *f, unsigned g) { return (int)an_f16(f, f->hmtx + 4 * (int64_t)(g < (unsigned)f->metrics ? (int)g : f->metrics - 1)); }

// Where the drawing of a glyph is in the file. Gives its length, 0 for an empty one.
static int64_t an_font_drawing(const an_font *f, unsigned g, int64_t *at) {
  if (g >= (unsigned)f->glyphs) return 0;
  int64_t from = f->long_loca ? an_f32(f, f->loca + 4 * (int64_t)g) : 2 * (int64_t)an_f16(f, f->loca + 2 * (int64_t)g);
  int64_t to = f->long_loca ? an_f32(f, f->loca + 4 * (int64_t)g + 4) : 2 * (int64_t)an_f16(f, f->loca + 2 * (int64_t)g + 2);
  *at = f->glyf + from;
  return from < to && to <= f->glyf_len && to - from >= 12 ? to - from : 0;
}

static void an_font_read_name(an_font *f, int64_t t) {
  int64_t texts = t + an_f16(f, t + 4);
  int count = (int)an_f16(f, t + 2), n = 0;
  for (int i = 0; t && i < count && !n; i++) {
    int64_t r = t + 6 + 12 * (int64_t)i, from = texts + an_f16(f, r + 10);
    bool wide = an_f16(f, r) != 1;
    if (an_f16(f, r + 6) != 6) continue; // 6: the name for PostScript and PDF
    for (int k = wide; k < (int)an_f16(f, r + 8) && n < 60; k += 1 + wide) {
      unsigned c = an_f8(f, from + k);
      if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-') f->name[n++] = (char)c;
    }
  }
  if (!n) strcpy(f->name, "Font");
  else f->name[n] = 0;
}

// Looks at the file. Gives NULL, or what is wrong with it.
static const char *an_font_open(an_font *f, const void *data, int64_t len) {
  static const char broken[] = "is broken";
  memset(f, 0, sizeof *f);
  f->data = data, f->len = len;
  int64_t at = 0, os2 = 0, gdef = 0, name = 0, loca_len = 0, hmtx_len = 0;
  uint32_t kind = an_f32(f, 0);
  if (kind == 0x74746366) at = an_f32(f, 12), kind = an_f32(f, at); // ttcf: more fonts in one file. The first one is used
  if (kind == 0x4F54544F) return "has letters of the kind CFF. A PDF needs a TrueType font, a file that ends with .ttf"; // OTTO
  if (kind == 0x774F4646 || kind == 0x774F4632) return "is packed for websites. Use the same font as a .ttf file"; // wOFF, wOF2
  if (kind != 0x00010000 && kind != 0x74727565) return "is not a TrueType font (.ttf)";
  int tables = (int)an_f16(f, at + 4);
  for (int i = 0; i < tables; i++) {
    int64_t r = at + 12 + 16 * (int64_t)i, from = an_f32(f, r + 8), size = an_f32(f, r + 12);
    if (r + 16 > len) return broken;
    int64_t *place = NULL, *room = NULL, least = 4;
    switch (an_f32(f, r)) {
      case 0x676C7966: place = &f->glyf, room = &f->glyf_len, least = 0; break;
      case 0x6C6F6361: place = &f->loca, room = &loca_len; break;
      case 0x686D7478: place = &f->hmtx, room = &hmtx_len; break;
      case 0x68656164: place = &f->head, least = 54; break;
      case 0x68686561: place = &f->hhea, least = 36; break;
      case 0x6D617870: place = &f->maxp, least = 32; break;
      case 0x636D6170: place = &f->cmap; break;
      case 0x4F532F32: place = &os2, least = 68; break;
      case 0x47535542: place = &f->gsub, least = 10; break;
      case 0x47504F53: place = &f->gpos, least = 10; break;
      case 0x6B65726E: place = &f->kern; break;
      case 0x47444546: place = &gdef, least = 12; break;
      case 0x6E616D65: place = &name, least = 6; break;
      default: continue;
    }
    if (from < 12 || from > len || size > len - from || size < least) return broken;
    *place = from;
    if (room) *room = size;
  }
  if (!f->glyf || !f->loca || !f->hmtx || !f->head || !f->hhea || !f->maxp || !f->cmap || an_f32(f, f->head + 12) != 0x5F0F3CF5) return broken;
  f->units = (int)an_f16(f, f->head + 18), f->long_loca = an_f16(f, f->head + 50) != 0;
  f->glyphs = (int)an_f16(f, f->maxp + 4), f->metrics = (int)an_f16(f, f->hhea + 34);
  if (f->units < 16 || f->units > 16384 || !f->glyphs || !f->metrics || f->metrics > f->glyphs) return broken;
  if (loca_len < ((int64_t)f->glyphs + 1) * (f->long_loca ? 4 : 2) || hmtx_len < (int64_t)f->metrics * 4) return broken;
  f->up = an_fs16(f, f->hhea + 4), f->down = -an_fs16(f, f->hhea + 6);
  if (f->up < 0 || f->up > 4 * f->units) f->up = f->units;
  if (f->down < 0 || f->down > 4 * f->units) f->down = f->units / 4;
  if (os2) { // the licence, as its maker wrote it in the font
    unsigned allowed = an_f16(f, os2 + 8);
    if ((allowed & 0xF) == 2 || allowed & 0x200) return "does not allow to be put inside a PDF. Its maker wrote that in the font. Use another font";
    f->whole = allowed & 0x100;
  }
  int64_t cmap = f->cmap;
  int best = 0, maps = (int)an_f16(f, cmap + 2);
  for (int i = 0; i < maps; i++) {
    int64_t r = cmap + 4 + 8 * (int64_t)i, sub = cmap + an_f32(f, r + 4);
    unsigned system = an_f16(f, r), code = an_f16(f, r + 2), format = an_f16(f, sub);
    bool letters = system == 0 || (system == 3 && (code == 1 || code == 10));
    int good = !letters ? 0 : format == 12 ? 2 : format == 4 ? 1 : 0;
    if (good > best) best = good, f->cmap = sub;
  }
  if (!best) return "does not say which letters it has";
  f->wide_cmap = best == 2;
  if (gdef) {
    unsigned classes = an_f16(f, gdef + 4), marks = an_f16(f, gdef + 10), sets = an_f16(f, gdef + 2) >= 2 ? an_f16(f, gdef + 12) : 0;
    if (classes) f->classes = gdef + classes;
    if (marks) f->mark_classes = gdef + marks;
    if (sets) f->mark_sets = gdef + sets;
  }
  if (an_f16(f, f->gsub) != 1) f->gsub = 0;
  if (an_f16(f, f->gpos) != 1) f->gpos = 0;
  an_font_read_name(f, name);
  return NULL;
}

// ---------- The two small tables that OpenType uses everywhere ----------

// The number of the glyph in a list of glyphs, or -1.
static int an_font_covered(const an_font *f, int64_t t, unsigned g) {
  int low = 0, high = (int)an_f16(f, t + 2);
  unsigned format = an_f16(f, t);
  while (low < high) {
    int mid = (low + high) / 2;
    int64_t at = t + 4 + (format == 1 ? 2 : 6) * (int64_t)mid;
    unsigned first = an_f16(f, at), last = format == 1 ? first : an_f16(f, at + 2);
    if (g < first) high = mid;
    else if (g > last) low = mid + 1;
    else return format == 1 ? mid : format == 2 ? (int)(an_f16(f, at + 4) + g - first) : -1;
  }
  return -1;
}

static unsigned an_font_class(const an_font *f, int64_t t, unsigned g) {
  unsigned format = an_f16(f, t);
  if (format == 1) {
    unsigned first = an_f16(f, t + 2);
    return g >= first && g - first < an_f16(f, t + 4) ? an_f16(f, t + 6 + 2 * (int64_t)(g - first)) : 0;
  }
  int low = 0, high = format == 2 ? (int)an_f16(f, t + 2) : 0;
  while (low < high) {
    int mid = (low + high) / 2;
    int64_t at = t + 4 + 6 * (int64_t)mid;
    if (g < an_f16(f, at)) high = mid;
    else if (g > an_f16(f, at + 2)) low = mid + 1;
    else return an_f16(f, at + 4);
  }
  return 0;
}

// ---------- Shaping: from letters to placed glyphs ----------

enum { AN_FORM_ALONE = 1, AN_FORM_END = 2, AN_FORM_MIDDLE = 4, AN_FORM_START = 8, AN_FORM_ALL = 128 };
enum { AN_GLYPH_BASE = 1, AN_GLYPH_LIGATURE, AN_GLYPH_MARK, AN_GLYPH_PART };
enum { AN_SHAPE_ROOM = 64, AN_SHAPE_DEEP = 6 };

typedef struct {
  uint16_t glyph, ligature;             // ligature: a number that a joined glyph and its marks have in common
  uint8_t kind, forms, parts, part;     // parts: letters in this ligature. part: on which of them a mark stands
  bool split, no_joiner;                // split: one of the glyphs that were made from one. no_joiner: the letter U+200C
  uint8_t tied;                         // 0, or how it moves with the glyph at + `to`: AN_TIED_...
  int from;                             // the letter that this glyph stands for (with the letters joined to it), or -1
  int wide, x, y, to;
} an_glyph;
enum { AN_TIED_MARK = 1, AN_TIED_ROW };

typedef struct {
  const an_font *f;
  an_glyph *g;
  int *into; // for each letter: the letter whose glyph shows it
  int count, room, letters, next, depth, most;
  int64_t work, table, lookups; // the table GSUB or GPOS, and its list of lookups
  unsigned flags, set;          // of the lookup that works now: what it does not see
  uint8_t mask;
  uint16_t last_ligature;
  bool rtl, placing, too_much, marks_placed;
} an_shape;

static bool an_shape_spend(an_shape *s) {
  if (--s->work < 0) s->too_much = true;
  return !s->too_much;
}

static uint8_t an_shape_kind(const an_shape *s, unsigned glyph, uint8_t normal) {
  unsigned k = s->f->classes ? an_font_class(s->f, s->f->classes, glyph) : 0;
  return s->f->classes ? (uint8_t)(k > 4 ? 0 : k) : normal;
}

// Does the lookup that works now not see this glyph?
static bool an_shape_unseen(const an_shape *s, const an_glyph *g) {
  if (g->kind == AN_GLYPH_BASE) return s->flags & 2;
  if (g->kind == AN_GLYPH_LIGATURE) return s->flags & 4;
  if (g->kind != AN_GLYPH_MARK) return false;
  if (s->flags & 8) return true;
  const an_font *f = s->f;
  if (s->flags & 16) return !f->mark_sets || s->set >= an_f16(f, f->mark_sets + 2) || an_font_covered(f, f->mark_sets + an_f32(f, f->mark_sets + 4 + 4 * (int64_t)s->set), g->glyph) < 0;
  return s->flags >> 8 && (!f->mark_classes || an_font_class(f, f->mark_classes, g->glyph) != s->flags >> 8);
}

enum { AN_MATCH_GLYPH, AN_MATCH_CLASS, AN_MATCH_LIST };

static bool an_shape_is(const an_shape *s, const an_glyph *g, int how, int64_t base, unsigned want) {
  if (how == AN_MATCH_GLYPH) return g->glyph == want;
  if (how == AN_MATCH_CLASS) return an_font_class(s->f, base, g->glyph) == want;
  return an_font_covered(s->f, base + want, g->glyph) >= 0;
}

// Compares `count` glyphs after `at` (or before it, when `step` is -1) with the list at `wants`. Gives the last place, or -1.
static int an_shape_match(an_shape *s, int at, int step, int count, int how, int64_t base, int64_t wants, bool around, int *places) {
  for (int i = 0; i < count; i++) {
    unsigned want = an_f16(s->f, wants + 2 * (int64_t)i);
    for (;;) {
      at += step;
      if (at < 0 || at >= s->count || !an_shape_spend(s)) return -1;
      const an_glyph *g = &s->g[at];
      if (an_shape_unseen(s, g)) continue;
      bool seen = around || s->placing || g->forms & s->mask;
      if (seen && an_shape_is(s, g, how, base, want)) break;
      if (!(g->no_joiner && (around || s->placing))) return -1;
    }
    if (places) places[i] = at;
  }
  return at;
}

static void an_shape_room(an_shape *s, int more) {
  if (s->count + more <= s->room) return;
  s->room = (s->count + more) * 2;
  s->g = an_grow(s->g, (size_t)s->room, sizeof *s->g);
}

static void an_shape_change(an_shape *s, an_glyph *g, unsigned glyph, uint8_t normal) {
  g->glyph = glyph < (unsigned)s->f->glyphs ? (uint16_t)glyph : 0;
  g->kind = an_shape_kind(s, g->glyph, normal);
}

// The letters of glyph `from` are shown by glyph `to` from now on.
static void an_shape_give(an_shape *s, int from, int to) {
  int letter = s->g[from].from;
  if (letter < 0) return;
  if (s->g[to].from < 0) s->g[to].from = letter;
  else if (s->g[to].from != letter) s->into[letter] = s->g[to].from;
}

static void an_shape_remove(an_shape *s, int at) {
  memmove(s->g + at, s->g + at + 1, (size_t)(s->count - at - 1) * sizeof *s->g);
  s->count--;
}

static bool an_shape_split(an_shape *s, int at, int64_t t) { // one glyph becomes many
  int n = (int)an_f16(s->f, t);
  if (!n) {
    if (s->count > 1) an_shape_give(s, at, at ? at - 1 : 1);
    an_shape_remove(s, at);
    s->next = at;
    return true;
  }
  if (s->count + n > s->most) return s->too_much = true, false;
  an_shape_room(s, n);
  memmove(s->g + at + n, s->g + at + 1, (size_t)(s->count - at - 1) * sizeof *s->g);
  s->count += n - 1;
  an_glyph old = s->g[at];
  for (int i = 0; i < n; i++) {
    an_glyph *g = &s->g[at + i];
    *g = old;
    if (i) g->from = -1;
    an_shape_change(s, g, an_f16(s->f, t + 2 + 2 * (int64_t)i), old.kind == AN_GLYPH_LIGATURE ? AN_GLYPH_BASE : old.kind);
    if (n > 1) {
      g->split = true;
      if (!g->ligature) g->part = (uint8_t)(i < 255 ? i : 255), g->parts = 0;
    }
  }
  s->next = at + n;
  return true;
}

static bool an_shape_join(an_shape *s, int at, int64_t t) { // many glyphs become one
  int n = (int)an_f16(s->f, t + 2), places[AN_SHAPE_ROOM];
  if (n < 1 || n > AN_SHAPE_ROOM) return false;
  places[0] = at;
  if (an_shape_match(s, at, 1, n - 1, AN_MATCH_GLYPH, 0, t + 4, false, places + 1) < 0) return false;
  an_glyph *first = &s->g[at];
  bool rest_marks = true;
  for (int i = 1; i < n; i++) {
    const an_glyph *g = &s->g[places[i]];
    rest_marks &= g->kind == AN_GLYPH_MARK;
    bool same = g->ligature == first->ligature; // marks may only join when they stand on the same part
    if (first->ligature && first->part ? !same || g->part != first->part : g->ligature && g->part && !same) return false;
  }
  bool marks = rest_marks && first->kind == AN_GLYPH_MARK, plain = rest_marks && (marks || first->kind == AN_GLYPH_BASE); // plain: not a real joined letter
  if (n == 1) {
    an_shape_change(s, first, an_f16(s->f, t), first->kind);
    s->next = at + 1;
    return true;
  }
  uint16_t old = first->ligature, new = plain ? 0 : ++s->last_ligature ? s->last_ligature : ++s->last_ligature;
  int old_parts = first->parts ? first->parts : 1, before = old_parts;
  for (int i = 1; i < n; i++) {
    for (int k = places[i - 1] + 1; !plain && k < places[i]; k++) { // marks between the letters keep their part
      an_glyph *g = &s->g[k];
      int part = g->part && g->ligature == old ? g->part : old_parts;
      if (part > old_parts) part = old_parts;
      part += before - old_parts;
      g->ligature = new, g->part = (uint8_t)(part > 255 ? 255 : part);
    }
    old = s->g[places[i]].ligature;
    old_parts = s->g[places[i]].parts ? s->g[places[i]].parts : 1;
    before += old_parts;
  }
  for (int k = places[n - 1] + 1; !marks && old && k < s->count && s->g[k].kind == AN_GLYPH_MARK && s->g[k].ligature == old && s->g[k].part; k++) {
    int part = s->g[k].part > old_parts ? old_parts : s->g[k].part;
    part += before - old_parts;
    s->g[k].ligature = new, s->g[k].part = (uint8_t)(part > 255 ? 255 : part);
  }
  for (int i = n - 1; i > 0; i--) an_shape_give(s, places[i], at);
  for (int i = n - 1; i > 0; i--) an_shape_remove(s, places[i]);
  first = &s->g[at];
  if (!plain) first->ligature = new, first->part = 0, first->parts = (uint8_t)(before > 255 ? 255 : before), first->split = false;
  an_shape_change(s, first, an_f16(s->f, t), plain ? first->kind : AN_GLYPH_LIGATURE);
  s->next = at + 1;
  return true;
}

static bool an_shape_lookup(an_shape *s, unsigned index, int at);

// The glyphs from places[0] on fit a rule: now do the lookups that it names, at the places that it names.
static bool an_shape_rule(an_shape *s, int *places, int count, int records, int64_t t) {
  int end = places[count - 1] + 1;
  for (int r = 0; r < records && !s->too_much; r++) {
    int which = (int)an_f16(s->f, t + 4 * (int64_t)r), before = s->count;
    if (which >= count || places[which] >= s->count) continue;
    if (!an_shape_lookup(s, an_f16(s->f, t + 4 * (int64_t)r + 2), places[which])) continue;
    int more = s->count - before;
    if (!more) continue;
    end += more;
    if (end < places[which]) more += places[which] - end, end = places[which];
    int next = which + 1;
    if (more > 0) { if (more + count > AN_SHAPE_ROOM) break; }
    else {
      if (more < next - count) more = next - count;
      next -= more;
    }
    memmove(places + next + more, places + next, (size_t)(count - next) * sizeof *places);
    next += more, count += more;
    for (int k = which + 1; k < next; k++) places[k] = places[k - 1] + 1;
    for (; next < count; next++) places[next] += more;
  }
  s->next = end;
  return true;
}

// `counts` and `lists`: the glyphs before, the glyphs themselves (without the first one), and the glyphs after.
static bool an_shape_fits(an_shape *s, int at, int how, const int64_t bases[3], const int counts[3], const int64_t lists[3], int records, int64_t t) {
  int places[AN_SHAPE_ROOM], last = at;
  if (counts[1] < 0 || counts[1] >= AN_SHAPE_ROOM) return false;
  places[0] = at;
  if (counts[1] && (last = an_shape_match(s, at, 1, counts[1], how, bases[1], lists[1], false, places + 1)) < 0) return false;
  if (counts[0] && an_shape_match(s, at, -1, counts[0], how, bases[0], lists[0], true, NULL) < 0) return false;
  if (counts[2] && an_shape_match(s, last, 1, counts[2], how, bases[2], lists[2], true, NULL) < 0) return false;
  return an_shape_rule(s, places, counts[1] + 1, records, t);
}

static bool an_shape_context(an_shape *s, int at, int64_t t, bool chain) {
  const an_font *f = s->f;
  unsigned format = an_f16(f, t), glyph = s->g[at].glyph;
  int64_t bases[3] = {t, t, t}, lists[3] = {0}, r = t + 2;
  int counts[3] = {0};
  if (format == 3) {
    if (!chain) {
      counts[1] = (int)an_f16(f, t + 2) - 1, lists[1] = t + 8;
      if (an_font_covered(f, t + an_f16(f, t + 6), glyph) < 0) return false;
      return an_shape_fits(s, at, AN_MATCH_LIST, bases, counts, lists, (int)an_f16(f, t + 4), t + 8 + 2 * (int64_t)counts[1]);
    }
    for (int k = 0; k < 3; k++) counts[k] = (int)an_f16(f, r), lists[k] = r + 2, r += 2 + 2 * (int64_t)counts[k];
    if (!counts[1] || an_font_covered(f, t + an_f16(f, lists[1]), glyph) < 0) return false;
    counts[1]--, lists[1] += 2;
    return an_shape_fits(s, at, AN_MATCH_LIST, bases, counts, lists, (int)an_f16(f, r), r + 2);
  }
  int which = format == 1 || format == 2 ? an_font_covered(f, t + an_f16(f, t + 2), glyph) : -1;
  int64_t sets = t + 4;
  if (which < 0) return false;
  if (format == 2) {
    for (int k = 0; k < 3; k++) bases[k] = t + an_f16(f, t + 4 + (chain ? 2 * k : 0));
    sets += chain ? 6 : 2;
    which = (int)an_font_class(f, bases[1], glyph);
  }
  if (which >= (int)an_f16(f, sets) || !an_f16(f, sets + 2 + 2 * (int64_t)which)) return false;
  int64_t set = t + an_f16(f, sets + 2 + 2 * (int64_t)which);
  int rules = (int)an_f16(f, set);
  for (int i = 0; i < rules && an_shape_spend(s); i++) {
    int records;
    r = set + an_f16(f, set + 2 + 2 * (int64_t)i);
    if (chain) {
      for (int k = 0; k < 3; k++) counts[k] = (int)an_f16(f, r) - (k == 1), lists[k] = r + 2, r += 2 + 2 * (int64_t)(counts[k] < 0 ? 0 : counts[k]);
      records = (int)an_f16(f, r), r += 2;
    } else counts[1] = (int)an_f16(f, r) - 1, records = (int)an_f16(f, r + 2), lists[1] = r + 4, r += 4 + 2 * (int64_t)(counts[1] < 0 ? 0 : counts[1]);
    if (an_shape_fits(s, at, format == 1 ? AN_MATCH_GLYPH : AN_MATCH_CLASS, bases, counts, lists, records, r)) return true;
  }
  return false;
}

// One table of GSUB, at one glyph.
static bool an_shape_replace(an_shape *s, unsigned type, int at, int64_t t) {
  const an_font *f = s->f;
  unsigned format = an_f16(f, t), glyph = s->g[at].glyph;
  if (type == 5 || type == 6) return an_shape_context(s, at, t, type == 6);
  int which = an_font_covered(f, t + an_f16(f, t + 2), glyph);
  if (which < 0) return false;
  int64_t set = t + an_f16(f, t + 6 + 2 * (int64_t)which);
  s->next = at + 1;
  if (type == 1) {
    if (format == 2 && which >= (int)an_f16(f, t + 4)) return false;
    unsigned to = format == 1 ? (glyph + an_f16(f, t + 4)) & 0xFFFF : an_f16(f, t + 6 + 2 * (int64_t)which);
    return an_shape_change(s, &s->g[at], to, s->g[at].kind), true;
  }
  if (type == 8) { // looks around, and goes from the end to the start
    int64_t r = t + 4, lists[2];
    int counts[2];
    for (int k = 0; k < 2; k++) counts[k] = (int)an_f16(f, r), lists[k] = r + 2, r += 2 + 2 * (int64_t)counts[k];
    if (which >= (int)an_f16(f, r)) return false;
    if (counts[0] && an_shape_match(s, at, -1, counts[0], AN_MATCH_LIST, t, lists[0], true, NULL) < 0) return false;
    if (counts[1] && an_shape_match(s, at, 1, counts[1], AN_MATCH_LIST, t, lists[1], true, NULL) < 0) return false;
    return an_shape_change(s, &s->g[at], an_f16(f, r + 2 + 2 * (int64_t)which), s->g[at].kind), true;
  }
  if (format != 1 || which >= (int)an_f16(f, t + 4)) return false;
  if (type == 2) return an_shape_split(s, at, set);
  if (type == 3) return an_f16(f, set) && (an_shape_change(s, &s->g[at], an_f16(f, set + 2), s->g[at].kind), true);
  int n = type == 4 ? (int)an_f16(f, set) : 0;
  for (int i = 0; i < n && an_shape_spend(s); i++)
    if (an_shape_join(s, at, set + an_f16(f, set + 2 + 2 * (int64_t)i))) return true;
  return false;
}

// ---------- Placing ----------

static void an_shape_move(const an_shape *s, an_glyph *g, int64_t t, unsigned format) {
  if (format & 1) g->x += an_fs16(s->f, t), t += 2;
  if (format & 2) g->y += an_fs16(s->f, t), t += 2;
  if (format & 4) g->wide += an_fs16(s->f, t);
}

static bool an_shape_anchor(const an_shape *s, int64_t t, int64_t offset_at, int *x, int *y) {
  unsigned to = an_f16(s->f, offset_at);
  *x = an_fs16(s->f, t + to + 2), *y = an_fs16(s->f, t + to + 4);
  return to != 0;
}

static bool an_shape_pair(an_shape *s, int at, int64_t t) {
  const an_font *f = s->f;
  unsigned format = an_f16(f, t), first = an_f16(f, t + 4), second = an_f16(f, t + 6);
  int size1 = 2 * __builtin_popcount(first), size2 = 2 * __builtin_popcount(second), other = at;
  do {
    if (++other >= s->count || !an_shape_spend(s)) return false;
  } while (an_shape_unseen(s, &s->g[other]) || s->g[other].no_joiner);
  int64_t found = 0;
  if (format == 1) {
    int which = an_font_covered(f, t + an_f16(f, t + 2), s->g[at].glyph);
    if (which < 0 || which >= (int)an_f16(f, t + 8)) return false;
    int64_t set = t + an_f16(f, t + 10 + 2 * (int64_t)which);
    int low = 0, high = (int)an_f16(f, set);
    while (low < high && !found) {
      int mid = (low + high) / 2;
      int64_t r = set + 2 + (int64_t)mid * (2 + size1 + size2);
      unsigned g = an_f16(f, r);
      if (s->g[other].glyph < g) high = mid;
      else if (s->g[other].glyph > g) low = mid + 1;
      else found = r + 2;
    }
  } else if (format == 2) {
    unsigned a = an_font_class(f, t + an_f16(f, t + 8), s->g[at].glyph), b = an_font_class(f, t + an_f16(f, t + 10), s->g[other].glyph), many = an_f16(f, t + 14);
    if (a < an_f16(f, t + 12) && b < many) found = t + 16 + ((int64_t)a * many + b) * (size1 + size2);
  }
  if (!found) return false;
  an_shape_move(s, &s->g[at], found, first);
  an_shape_move(s, &s->g[other], found + size1, second);
  s->next = second ? other + 1 : other;
  return true;
}

// Letters that hang on each other in a falling row, as in Nastaliq.
static bool an_shape_row(an_shape *s, int at, int64_t t) {
  const an_font *f = s->f;
  int which = an_font_covered(f, t + an_f16(f, t + 2), s->g[at].glyph), before = at, in_x, in_y, out_x, out_y;
  if (which < 0 || which >= (int)an_f16(f, t + 4) || !an_shape_anchor(s, t, t + 6 + 4 * (int64_t)which, &in_x, &in_y)) return false;
  do {
    if (--before < 0 || !an_shape_spend(s)) return false;
  } while (an_shape_unseen(s, &s->g[before]) || s->g[before].no_joiner);
  which = an_font_covered(f, t + an_f16(f, t + 2), s->g[before].glyph);
  if (which < 0 || which >= (int)an_f16(f, t + 4) || !an_shape_anchor(s, t, t + 8 + 4 * (int64_t)which, &out_x, &out_y)) return false;
  an_glyph *i = &s->g[before], *j = &s->g[at];
  if (s->rtl) {
    int d = out_x + i->x;
    i->wide -= d, i->x -= d;
    j->wide = in_x + j->x;
  } else {
    i->wide = out_x + i->x;
    int d = in_x + j->x;
    j->wide -= d, j->x -= d;
  }
  int child = before, parent = at, y = in_y - out_y;
  if (!(s->flags & 1)) child = at, parent = before, y = -y;
  // The child may hang on another one already. Then turn that row around.
  int k = child, to = s->g[k].tied == AN_TIED_ROW ? s->g[k].to : 0, up = s->g[k].y;
  if (to) s->g[k].to = 0, s->g[k].tied = 0;
  while (to) {
    int next = k + to;
    if (next == parent || next < 0 || next >= s->count || !an_shape_spend(s)) break;
    an_glyph *n = &s->g[next];
    int next_to = n->tied == AN_TIED_ROW ? n->to : 0, next_up = n->y;
    n->y = -up, n->to = -to, n->tied = AN_TIED_ROW;
    k = next, to = next_to, up = next_up;
  }
  s->g[child].tied = AN_TIED_ROW, s->g[child].to = parent - child, s->g[child].y = y;
  if (s->g[parent].tied == AN_TIED_ROW && parent + s->g[parent].to == child) s->g[parent].to = 0, s->g[parent].tied = 0, s->g[parent].y = 0;
  s->next = at + 1;
  return true;
}

// A mark on a letter (type 4), on a part of a joined letter (5), or on another mark (6).
static bool an_shape_mark(an_shape *s, unsigned type, int at, int64_t t) {
  const an_font *f = s->f;
  an_glyph *mark = &s->g[at];
  int which = an_font_covered(f, t + an_f16(f, t + 2), mark->glyph), base = at;
  if (which < 0) return false;
  if (type == 6) {
    unsigned old = s->flags;
    s->flags &= ~14u;
    do base--;
    while (base >= 0 && an_shape_spend(s) && (an_shape_unseen(s, &s->g[base]) || s->g[base].no_joiner));
    s->flags = old;
    if (base < 0 || s->too_much || s->g[base].kind != AN_GLYPH_MARK) return false;
    const an_glyph *b = &s->g[base];
    if (mark->ligature == b->ligature ? mark->ligature && mark->part != b->part : !((mark->ligature && !mark->part) || (b->ligature && !b->part))) return false;
  } else {
    for (base--; base >= 0 && an_shape_spend(s); base--) {
      const an_glyph *b = &s->g[base];
      if (b->kind == AN_GLYPH_MARK || b->no_joiner) continue;
      if (!b->split || !b->part || an_font_covered(f, t + an_f16(f, t + 4), b->glyph) >= 0) break;
      // The later ones of a split glyph often have no place for marks: look further back, as browsers do.
      const an_glyph *p = b - 1;
      if (type == 4 && (!base || p->kind == AN_GLYPH_MARK || !p->split || p->ligature != b->ligature || p->part + 1 != b->part)) break;
    }
    if (base < 0 || s->too_much) return false;
  }
  const an_glyph *b = &s->g[base];
  int row = an_font_covered(f, t + an_f16(f, t + 4), b->glyph);
  int64_t marks = t + an_f16(f, t + 8), bases = t + an_f16(f, t + 10), columns = an_f16(f, t + 6);
  if (row < 0 || row >= (int)an_f16(f, bases) || which >= (int)an_f16(f, marks)) return false;
  unsigned class = an_f16(f, marks + 2 + 4 * (int64_t)which);
  if (class >= columns) return false;
  if (type == 5) {
    bases += an_f16(f, bases + 2 + 2 * (int64_t)row);
    int parts = (int)an_f16(f, bases);
    if (!parts) return false;
    row = b->ligature && b->ligature == mark->ligature && mark->part ? (mark->part < parts ? mark->part : parts) - 1 : parts - 1;
  }
  int x, y, to_x, to_y;
  if (!an_shape_anchor(s, marks, marks + 4 + 4 * (int64_t)which, &x, &y)) return false;
  if (!an_shape_anchor(s, bases, bases + 2 + 2 * ((int64_t)row * columns + class), &to_x, &to_y)) return false;
  mark->x = to_x - x, mark->y = to_y - y, mark->to = base - at, mark->tied = AN_TIED_MARK;
  s->next = at + 1;
  return true;
}

static bool an_shape_place(an_shape *s, unsigned type, int at, int64_t t) { // one table of GPOS, at one glyph
  const an_font *f = s->f;
  if (type == 2) return an_shape_pair(s, at, t);
  if (type == 3) return an_f16(f, t) == 1 && an_shape_row(s, at, t);
  if (type >= 4 && type <= 6) return an_f16(f, t) == 1 && an_shape_mark(s, type, at, t);
  if (type == 7 || type == 8) return an_shape_context(s, at, t, type == 8);
  if (type != 1) return false;
  int which = an_font_covered(f, t + an_f16(f, t + 2), s->g[at].glyph);
  unsigned format = an_f16(f, t), values = an_f16(f, t + 4);
  if (which < 0 || (format == 2 && which >= (int)an_f16(f, t + 6))) return false;
  an_shape_move(s, &s->g[at], format == 2 ? t + 8 + 2 * (int64_t)which * __builtin_popcount(values) : t + 6, values);
  s->next = at + 1;
  return true;
}

// ---------- Which lookups, and in which order ----------

static unsigned an_shape_type(const an_shape *s, unsigned index) {
  if (index >= an_f16(s->f, s->lookups)) return 0;
  int64_t t = s->lookups + an_f16(s->f, s->lookups + 2 + 2 * (int64_t)index);
  unsigned type = an_f16(s->f, t);
  return type == (s->placing ? 9u : 7u) ? an_f16(s->f, t + an_f16(s->f, t + 6) + 2) : type;
}

// Uses this lookup for the glyph at `at`: the first of its tables that fits.
static bool an_shape_lookup(an_shape *s, unsigned index, int at) {
  const an_font *f = s->f;
  if (index >= an_f16(f, s->lookups) || s->depth >= AN_SHAPE_DEEP) return false;
  int64_t t = s->lookups + an_f16(f, s->lookups + 2 + 2 * (int64_t)index);
  unsigned type = an_f16(f, t), old_flags = s->flags, old_set = s->set;
  int tables = (int)an_f16(f, t + 4);
  bool done = false;
  s->flags = an_f16(f, t + 2), s->set = an_f16(f, t + 6 + 2 * (int64_t)tables);
  s->depth++;
  for (int i = 0; i < tables && !done && an_shape_spend(s); i++) {
    int64_t sub = t + an_f16(f, t + 6 + 2 * (int64_t)i);
    unsigned real = type;
    if (type == (s->placing ? 9u : 7u)) real = an_f16(f, sub + 2), sub += an_f32(f, sub + 4);
    done = s->placing ? an_shape_place(s, real, at, sub) : an_shape_replace(s, real, at, sub);
  }
  s->depth--;
  s->flags = old_flags, s->set = old_set;
  return done && !s->too_much;
}

static void an_shape_all(an_shape *s, unsigned index) {
  int64_t t = s->lookups + an_f16(s->f, s->lookups + 2 + 2 * (int64_t)index);
  unsigned flags = an_f16(s->f, t + 2), set = an_f16(s->f, t + 6 + 2 * (int64_t)an_f16(s->f, t + 4));
  bool back = !s->placing && an_shape_type(s, index) == 8;
  for (int i = back ? s->count - 1 : 0; i >= 0 && i < s->count && !s->too_much;) {
    an_glyph *g = &s->g[i];
    int before = s->count;
    s->flags = flags, s->set = set;
    bool did = g->forms & s->mask && !g->no_joiner && !an_shape_unseen(s, g) && an_shape_lookup(s, index, i);
    if (back) i--;
    else if (did && (s->next > i || s->count < before)) i = s->next > i ? s->next : i;
    else i++;
  }
}

static int64_t an_shape_find(const an_font *f, int64_t t, uint32_t tag) { // in a list of names with places
  int n = (int)an_f16(f, t);
  for (int i = 0; i < n; i++)
    if (an_f32(f, t + 2 + 6 * (int64_t)i) == tag) return t + an_f16(f, t + 6 + 6 * (int64_t)i);
  return 0;
}

// The list of features of `table` for this way of writing, or 0.
static int64_t an_shape_language(const an_font *f, int64_t table, uint32_t script, bool urdu) {
  if (!table) return 0;
  int64_t scripts = table + an_f16(f, table + 4), t = an_shape_find(f, scripts, script);
  if (!t) t = an_shape_find(f, scripts, 0x44464C54); // DFLT
  if (!t) t = an_shape_find(f, scripts, 0x6C61746E); // latn
  if (!t) return 0;
  int64_t own = urdu ? an_shape_find(f, t + 2, 0x55524420) : 0; // URD
  if (own) return own - 2; // these places count from the start of the script
  return an_f16(f, t) ? t + an_f16(f, t) : 0;
}

typedef struct { char name[5]; uint8_t mask; } an_shape_feature;

static uint8_t an_shape_wants(const an_font *f, int64_t table, unsigned index, const an_shape_feature *list, int64_t *at) {
  int64_t features = table + an_f16(f, table + 6), r = features + 2 + 6 * (int64_t)index;
  if (index >= an_f16(f, features)) return 0;
  uint32_t tag = an_f32(f, r);
  *at = features + an_f16(f, r + 4);
  for (; list->mask; list++) {
    const unsigned char *n = (const unsigned char *)list->name;
    if (tag == ((uint32_t)n[0] << 24 | (uint32_t)n[1] << 16 | (uint32_t)n[2] << 8 | n[3])) return list->mask;
  }
  return 0;
}

// Uses all lookups of these features, in the order of the font. Gives false when the font has none of them.
static bool an_shape_stage(an_shape *s, int64_t language, const an_shape_feature *list) {
  const an_font *f = s->f;
  if (!language || s->too_much) return false;
  s->lookups = s->table + an_f16(f, s->table + 8);
  int count = (int)an_f16(f, s->lookups), features = (int)an_f16(f, language + 4);
  uint8_t *masks = NULL;
  bool begins = !strcmp(list->name, "ccmp") || s->placing;
  for (int i = begins ? -1 : 0; i < features; i++) { // -1: the one feature that this language always needs
    int64_t at = 0;
    unsigned which_feature = an_f16(f, i < 0 ? language + 2 : language + 6 + 2 * (int64_t)i);
    uint8_t mask = an_shape_wants(f, s->table, which_feature, list, &at);
    if (i < 0 && at) mask = AN_FORM_ALL;
    if (!mask) continue;
    if (!masks) masks = an_get((size_t)count + 1);
    int n = (int)an_f16(f, at + 2);
    for (int k = 0; k < n; k++) {
      int which = (int)an_f16(f, at + 4 + 2 * (int64_t)k);
      if (which < count) masks[which] |= mask;
    }
  }
  if (!masks) return false;
  for (int i = 0; i < count && !s->too_much; i++)
    if (masks[i]) s->mask = masks[i], an_shape_all(s, (unsigned)i);
  free(masks);
  return true;
}

// Can this font join Arabic letters with its own tables?
static bool an_font_joins(const an_font *f) {
  static const an_shape_feature join[] = {{"init", 1}, {"medi", 1}, {"fina", 1}, {"", 0}};
  int64_t language = an_shape_language(f, f->gsub, 0x61726162, false), at; // arab
  int n = language ? (int)an_f16(f, language + 4) : 0;
  for (int i = 0; i < n; i++) if (an_shape_wants(f, f->gsub, an_f16(f, language + 6 + 2 * (int64_t)i), join, &at)) return true;
  return false;
}

// The ready form (as in U+FE80 to U+FEFC) of an Arabic letter, or 0. An old font without own rules has glyphs for these.
static unsigned an_letter_form(unsigned c, unsigned form) {
  for (size_t i = 0; i < sizeof an_uni_forms / sizeof *an_uni_forms; i += 5)
    if (an_uni_forms[i] == c) return an_uni_forms[i + (form & AN_FORM_ALONE ? 1 : form & AN_FORM_END ? 2 : form & AN_FORM_START ? 3 : 4)];
  return 0;
}

static unsigned an_uni_order_of(unsigned c) { // the class of a mark, 0 for other letters
  int low = 0, high = sizeof an_uni_order / sizeof *an_uni_order;
  while (low < high) {
    int mid = (low + high) / 2;
    if (an_uni_order[mid] >> 8 <= c) low = mid + 1;
    else high = mid;
  }
  return low ? an_uni_order[low - 1] & 255 : 0;
}

static void an_shape_box(const an_font *f, unsigned g, int box[4]) { // left, bottom, right, top
  int64_t at, len = an_font_drawing(f, g, &at);
  for (int i = 0; i < 4; i++) box[i] = len ? an_fs16(f, at + 2 + 2 * i) : 0;
}

// For a font without rules for marks: puts them in the middle, above or below what is there.
static void an_shape_marks(an_shape *s, const unsigned *c) {
  int base[4] = {0}, wide = 0;
  for (int i = 0; i < s->count; i++) {
    an_glyph *g = &s->g[i];
    int box[4];
    an_shape_box(s->f, g->glyph, box);
    if (g->kind != AN_GLYPH_MARK) { memcpy(base, box, sizeof base), wide = g->wide; continue; }
    unsigned class = g->from >= 0 ? an_uni_order_of(c[g->from]) : 230;
    g->wide = 0;
    if (!i) continue;
    g->x = (base[0] + base[2] - box[0] - box[2]) / 2 - (s->rtl ? 0 : wide);
    int gap = s->f->units / 24;
    if (class == 220 || class == 29 || class == 32) {
      if (box[3] > base[1] - gap) g->y = base[1] - gap - box[3];
      base[1] = box[1] + g->y;
    } else {
      if (box[1] < base[3] + gap) g->y = base[3] + gap - box[1];
      base[3] = box[3] + g->y;
    }
  }
}

// An older font has the distances between two letters, such as A and V, in a table of its own.
static void an_shape_kern(an_shape *s) {
  const an_font *f = s->f;
  int64_t t = f->kern + 4;
  int tables = an_f16(f, f->kern) ? 0 : (int)an_f16(f, f->kern + 2);
  for (int k = 0; k < tables && k < 8; k++, t += an_f16(f, t + 2)) {
    if ((an_f16(f, t + 4) & 0xFF07) != 1) continue; // only the simplest kind: two glyphs and a distance
    for (int i = 0, last = -1; i < s->count; i++) {
      if (s->g[i].kind == AN_GLYPH_MARK || s->g[i].no_joiner) continue;
      int low = 0, high = last < 0 ? 0 : (int)an_f16(f, t + 6);
      uint32_t want = last < 0 ? 0 : (uint32_t)s->g[last].glyph << 16 | s->g[i].glyph;
      while (low < high) {
        int mid = (low + high) / 2;
        uint32_t pair = an_f32(f, t + 14 + 6 * (int64_t)mid);
        if (want < pair) high = mid;
        else if (want > pair) low = mid + 1;
        else { s->g[last].wide += an_fs16(f, t + 18 + 6 * (int64_t)mid); break; }
      }
      last = i;
    }
  }
}

// What a glyph hangs on moves it too.
static void an_shape_follow(an_shape *s) {
  int *row = an_get((size_t)s->count * sizeof *row);
  for (int i = 0; i < s->count; i++) {
    int n = 0, k = i;
    while (s->g[k].tied && s->g[k].to && n < s->count) {
      int next = k + s->g[k].to;
      if (next < 0 || next >= s->count) break;
      row[n++] = k, k = next;
    }
    while (n--) {
      an_glyph *g = &s->g[row[n]], *on = g + g->to;
      int from = row[n], to = from + g->to;
      g->y += on->y;
      if (g->tied == AN_TIED_MARK) {
        g->x += on->x;
        if (to < from) for (int m = s->rtl ? to + 1 : to; m < from + s->rtl; m++) g->x += s->rtl ? s->g[m].wide : -s->g[m].wide;
      }
      g->tied = 0, g->to = 0;
    }
  }
  free(row);
}

static void an_shape_free(an_shape *s) { free(s->g), free(s->into); }

// Letters to glyphs, in the order of reading. `forms` says how each letter joins, `script` is a name such as `arab`.
// Gives -1, -2 when the font asks for too much work, or the place of a letter for which it has no joined form.
static int an_shape_run(an_shape *s, const an_font *f, const unsigned *c, const uint8_t *forms, const bool *marks, int n, bool rtl, uint32_t script, bool urdu) {
  static const an_shape_feature first[] = {{"ccmp", AN_FORM_ALL}, {"locl", AN_FORM_ALL}, {"", 0}}, joined[][2] = {{{"isol", AN_FORM_ALONE}, {"", 0}}, {{"fina", AN_FORM_END}, {"", 0}},
    {{"medi", AN_FORM_MIDDLE}, {"", 0}}, {{"init", AN_FORM_START}, {"", 0}}, {{"rlig", AN_FORM_ALL}, {"", 0}}, {{"calt", AN_FORM_ALL}, {"", 0}}},
    last[] = {{"rclt", AN_FORM_ALL}, {"liga", AN_FORM_ALL}, {"clig", AN_FORM_ALL}, {"mset", AN_FORM_ALL}, {"", 0}},
    simple[] = {{"ccmp", AN_FORM_ALL}, {"locl", AN_FORM_ALL}, {"rlig", AN_FORM_ALL}, {"calt", AN_FORM_ALL}, {"rclt", AN_FORM_ALL}, {"liga", AN_FORM_ALL}, {"clig", AN_FORM_ALL}, {"", 0}},
    place[] = {{"kern", AN_FORM_ALL}, {"mark", AN_FORM_ALL}, {"mkmk", AN_FORM_ALL}, {"curs", AN_FORM_ALL}, {"dist", AN_FORM_ALL}, {"abvm", AN_FORM_ALL}, {"blwm", AN_FORM_ALL}, {"", 0}},
    mark_only[] = {{"mark", AN_FORM_ALL}, {"", 0}}, kern_only[] = {{"kern", AN_FORM_ALL}, {"", 0}};
  bool arabic = script == 0x61726162, ready = arabic && !an_font_joins(f);
  memset(s, 0, sizeof *s);
  s->f = f, s->rtl = rtl, s->letters = n, s->most = n * 40 + 200;
  s->work = 2000000 + (int64_t)n * 40000;
  s->into = an_get(sizeof *s->into * (size_t)(n + 1));
  an_shape_room(s, n + 1);
  for (int i = 0; i < n; i++) s->into[i] = i;
  for (int i = 0; i < n; i++) {
    unsigned letter = c[i], glyph = 0;
    if (s->into[i] != i) continue;
    bool gone = (letter >= 0x200B && letter <= 0x200F && letter != 0x200C) || (letter >= 0x202A && letter <= 0x202E) || (letter >= 0x2060 && letter <= 0x206F) || letter == 0x61C || letter == 0xFEFF || (letter >= 0xFE00 && letter <= 0xFE0F);
    if (gone) { // nothing to see
      if (s->count) s->into[i] = s->g[s->count - 1].from;
      continue;
    }
    if (ready && !(forms[i] & AN_FORM_ALONE) && letter == 0x644 && forms[i] & (AN_FORM_START | AN_FORM_MIDDLE)) { // lam and alef are one glyph
      int k = i + 1;
      while (k < n && marks[k]) k++;
      unsigned pair = k == n ? 0 : c[k] == 0x622 ? 0xFEF5 : c[k] == 0x623 ? 0xFEF7 : c[k] == 0x625 ? 0xFEF9 : c[k] == 0x627 ? 0xFEFB : 0;
      if (pair) glyph = an_font_glyph(f, pair + (forms[i] & AN_FORM_MIDDLE ? 1 : 0));
      if (glyph) s->into[k] = i;
    }
    if (ready && !glyph && forms[i] && letter != 0x640) {
      unsigned form = an_letter_form(letter, forms[i]);
      glyph = form ? an_font_glyph(f, form) : 0;
      if (!glyph && !(forms[i] & AN_FORM_ALONE)) return i;
    }
    if (!glyph) glyph = an_font_glyph(f, letter);
    an_glyph *g = &s->g[s->count++];
    *g = (an_glyph){.glyph = (uint16_t)glyph, .forms = (uint8_t)(forms[i] | AN_FORM_ALL), .from = i, .no_joiner = letter == 0x200C};
    g->kind = an_shape_kind(s, glyph, marks[i] ? AN_GLYPH_MARK : AN_GLYPH_BASE);
  }
  s->table = f->gsub;
  int64_t language = an_shape_language(f, f->gsub, script, urdu);
  if (arabic) {
    an_shape_stage(s, language, first);
    for (int i = 0; i < 6; i++) if (i > 3 || !ready) an_shape_stage(s, language, joined[i]);
    an_shape_stage(s, language, last);
  } else an_shape_stage(s, language, simple);

  for (int i = 0; i < s->count; i++) s->g[i].wide = s->g[i].no_joiner ? 0 : an_font_wide(f, s->g[i].glyph);
  s->table = f->gpos, s->placing = true;
  language = an_shape_language(f, f->gpos, script, urdu);
  bool has_marks = false, has_kern = false;
  int features = language ? (int)an_f16(f, language + 4) : 0;
  int64_t at;
  for (int i = 0; i < features; i++) {
    unsigned which = an_f16(f, language + 6 + 2 * (int64_t)i);
    has_marks |= an_shape_wants(f, f->gpos, which, mark_only, &at) != 0, has_kern |= an_shape_wants(f, f->gpos, which, kern_only, &at) != 0;
  }
  an_shape_stage(s, language, place);
  if (!has_kern && !rtl && f->kern) an_shape_kern(s);
  if (s->too_much) return -2;
  if (has_marks) for (int i = 0; i < s->count; i++) { if (s->g[i].kind == AN_GLYPH_MARK) s->g[i].wide = 0; }
  else an_shape_marks(s, c);
  an_shape_follow(s);
  for (int i = 0; i < n; i++) { // every letter knows its glyph directly
    int k = i, steps = 0;
    while (k >= 0 && s->into[k] != k && steps++ < n) k = s->into[k];
    s->into[i] = k < 0 ? i : k;
  }
  return -1;
}

// ---------- A small font with only the glyphs that are used ----------

static void an_font_put16(an_buf *b, unsigned v) { char s[2] = {(char)(v >> 8), (char)v}; an_put(b, s, 2); }
static void an_font_put32(an_buf *b, uint32_t v) { an_font_put16(b, v >> 16), an_font_put16(b, v & 0xFFFF); }
static void an_font_copy(an_buf *b, const an_font *f, int64_t at, int64_t len) { an_put(b, (const char *)f->data + at, len); } // checked before
static void an_font_set16(an_buf *b, int64_t at, unsigned v) { b->data[at] = (char)(v >> 8), b->data[at + 1] = (char)v; }

// Copies a drawing without its small programs (for old screens), and gives the glyphs in it their new numbers.
static void an_font_put_drawing(const an_font *f, unsigned glyph, an_buf *b, uint16_t *numbers, uint16_t *list, int *count) {
  int64_t at, len = an_font_drawing(f, glyph, &at);
  if (!len) return;
  int contours = an_fs16(f, at);
  if (contours >= 0) {
    int64_t head = 10 + 2 * (int64_t)contours, skip = head + 2 + an_f16(f, at + head);
    if (!contours || skip >= len) return;
    an_font_copy(b, f, at, head);
    an_font_put16(b, 0);
    an_font_copy(b, f, at + skip, len - skip);
  } else {
    int64_t start = b->len, p = 10;
    unsigned flags;
    do {
      flags = an_f16(f, at + p);
      p += 4 + (flags & 1 ? 4 : 2) + (flags & 8 ? 2 : flags & 0x40 ? 4 : flags & 0x80 ? 8 : 0);
    } while (flags & 0x20 && p + 6 <= len);
    if (p > len || flags & 0x20) return;
    an_font_copy(b, f, at, p);
    for (p = 10;;) {
      unsigned part = an_f16(f, at + p + 2);
      flags = an_f16(f, at + p);
      if (part >= (unsigned)f->glyphs) part = 0;
      if (part && !numbers[part]) numbers[part] = (uint16_t)*count, list[(*count)++] = (uint16_t)part;
      an_font_set16(b, start + p, flags & ~0x100u);
      an_font_set16(b, start + p + 2, numbers[part]);
      p += 4 + (flags & 1 ? 4 : 2) + (flags & 8 ? 2 : flags & 0x40 ? 4 : flags & 0x80 ? 8 : 0);
      if (!(flags & 0x20)) break;
    }
  }
  while (b->len & 3) an_put(b, "", 1);
}

static uint32_t an_font_sum(const an_buf *b, int64_t from, int64_t to) {
  uint32_t sum = 0;
  for (int64_t i = from; i < to; i++) sum += (uint32_t)(unsigned char)b->data[i] << (24 - 8 * ((i - from) & 3));
  return sum;
}

// `numbers` has a place for each glyph of the font. It gets the new number of each glyph in `list`, which begins with
// glyph 0 and has room for all glyphs of the font. False: the font is broken, its drawings lie over each other.
static bool an_font_small(const an_font *f, uint16_t *list, int count, uint16_t *numbers, an_buf *out) {
  static const uint32_t tags[6] = {0x676C7966, 0x68656164, 0x68686561, 0x686D7478, 0x6C6F6361, 0x6D617870}; // glyf head hhea hmtx loca maxp
  an_buf t[6] = {{0}};
  for (int i = 0; i < count; i++) numbers[list[i]] = (uint16_t)i;
  for (int i = 0; i < count; i++) { // `count` grows when a drawing uses others
    an_font_put32(&t[4], (uint32_t)t[0].len);
    an_font_put_drawing(f, list[i], &t[0], numbers, list, &count);
    if (t[0].len > 2 * f->glyf_len + 1000) {
      for (int k = 0; k < 6; k++) free(t[k].data);
      return false;
    }
    int g = list[i];
    int64_t left = g < f->metrics ? f->hmtx + 4 * (int64_t)g + 2 : f->hmtx + 4 * (int64_t)f->metrics + 2 * (int64_t)(g - f->metrics);
    an_font_put16(&t[3], (unsigned)an_font_wide(f, (unsigned)g));
    an_font_put16(&t[3], an_f16(f, left));
  }
  an_font_put32(&t[4], (uint32_t)t[0].len);
  if (!t[0].len) an_font_put32(&t[0], 0);
  an_font_copy(&t[1], f, f->head, 54), an_font_set16(&t[1], 8, 0), an_font_set16(&t[1], 10, 0), an_font_set16(&t[1], 50, 1);
  an_font_copy(&t[2], f, f->hhea, 36), an_font_set16(&t[2], 34, (unsigned)count);
  an_font_copy(&t[5], f, f->maxp, 32), an_font_set16(&t[5], 4, (unsigned)count), an_font_set16(&t[5], 26, 0);
  int64_t at = 12 + 6 * 16, whole = out->len;
  an_font_put32(out, 0x00010000), an_font_put16(out, 6), an_font_put16(out, 64), an_font_put16(out, 2), an_font_put16(out, 32);
  for (int i = 0; i < 6; i++) {
    int64_t len = t[i].len;
    while (t[i].len & 3) an_put(&t[i], "", 1);
    an_font_put32(out, tags[i]), an_font_put32(out, an_font_sum(&t[i], 0, t[i].len)), an_font_put32(out, (uint32_t)at), an_font_put32(out, (uint32_t)len);
    at += t[i].len;
  }
  int64_t head = out->len + t[0].len;
  for (int i = 0; i < 6; i++) an_put(out, t[i].data, t[i].len), free(t[i].data);
  uint32_t check = 0xB1B0AFBAu - an_font_sum(out, whole, out->len);
  an_font_set16(out, head + 8, check >> 16), an_font_set16(out, head + 10, check & 0xFFFF);
  return true;
}

// ---------- The fonts of this computer: the only part that knows the operating system ----------

// Used when a text has letters that Helvetica does not have, and the program gave no font. They are tried in this order, so
// put fonts that look like Helvetica first. Each line has the normal font and the bold one (NULL: made from the normal one).
// A file is opened when it is needed for the first time, and stays open until the program ends: PDF files share it.
#ifdef _WIN32
static const char *const an_system_fonts[][2] = { // in the folder Fonts of Windows
  {"arial.ttf", "arialbd.ttf"}, {"segoeui.ttf", "segoeuib.ttf"}, {"tahoma.ttf", "tahomabd.ttf"}, {"times.ttf", "timesbd.ttf"}, {"seguisym.ttf", NULL},
  {"msyh.ttc", "msyhbd.ttc"}, {"YuGothR.ttc", "YuGothB.ttc"}, {"msgothic.ttc", NULL}, {"malgun.ttf", "malgunbd.ttf"}, {"simsun.ttc", NULL}, {"msjh.ttc", "msjhbd.ttc"},
  {"ebrima.ttf", "ebrimabd.ttf"}, {"gadugi.ttf", "gadugib.ttf"}, {"mvboli.ttf", NULL}, {"msyi.ttf", NULL}, {"seguiemj.ttf", NULL}, {"seguihis.ttf", NULL}, {"simsunb.ttf", NULL}};

static const void *an_system_font_open(const char *name, int64_t *len) {
  wchar_t path[MAX_PATH + 64];
  UINT n = GetWindowsDirectoryW(path, MAX_PATH);
  if (!n || n >= MAX_PATH) return NULL;
  _snwprintf(path + n, 63, L"\\Fonts\\%hs", name);
  path[n + 63] = 0;
  HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL), map = NULL;
  LARGE_INTEGER size;
  if (file == INVALID_HANDLE_VALUE) return NULL;
  if (GetFileSizeEx(file, &size) && size.QuadPart > 0 && size.QuadPart <= AN_FONT_MOST) map = CreateFileMappingW(file, NULL, PAGE_READONLY, 0, 0, NULL);
  const void *data = map ? MapViewOfFile(map, FILE_MAP_READ, 0, 0, 0) : NULL; // only the used parts get into memory
  if (map) CloseHandle(map);
  CloseHandle(file);
  *len = size.QuadPart;
  return data;
}
#else // Linux and macOS
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __APPLE__
static const char *const an_system_fonts[][2] = {
  {"Arial.ttf", "Arial Bold.ttf"}, {"Tahoma.ttf", "Tahoma Bold.ttf"}, {"Times New Roman.ttf", "Times New Roman Bold.ttf"}, {"Arial Unicode.ttf", NULL}, {"Apple Symbols.ttf", NULL}};
#else
static const char *const an_system_fonts[][2] = {
  {"LiberationSans-Regular.ttf", "LiberationSans-Bold.ttf"}, {"Arial.ttf", "Arial_Bold.ttf"}, {"DejaVuSans.ttf", "DejaVuSans-Bold.ttf"}, {"NotoSans-Regular.ttf", "NotoSans-Bold.ttf"},
  {"NotoNaskhArabic-Regular.ttf", "NotoNaskhArabic-Bold.ttf"}, {"NotoSansArabic-Regular.ttf", "NotoSansArabic-Bold.ttf"}, {"NotoSansHebrew-Regular.ttf", "NotoSansHebrew-Bold.ttf"},
  {"FreeSans.ttf", "FreeSansBold.ttf"}, {"DroidSansFallbackFull.ttf", NULL}, {"wqy-microhei.ttc", NULL}, {"NotoSansSymbols-Regular.ttf", "NotoSansSymbols-Bold.ttf"}, {"NotoSansSymbols2-Regular.ttf", NULL}};
#endif

static const void *an_system_font_open(const char *name, int64_t *len) {
  static const char *const folders[] = {"/usr/share/fonts/truetype/liberation", "/usr/share/fonts/truetype/liberation2", "/usr/share/fonts/truetype/msttcorefonts", "/usr/share/fonts/truetype/dejavu",
    "/usr/share/fonts/truetype/noto", "/usr/share/fonts/truetype/freefont", "/usr/share/fonts/truetype/droid", "/usr/share/fonts/truetype/wqy", "/usr/share/fonts/TTF", "/usr/share/fonts/noto",
    "/usr/share/fonts/liberation", "/usr/share/fonts/liberation-sans", "/usr/share/fonts/dejavu", "/usr/share/fonts/dejavu-sans-fonts", "/usr/share/fonts/google-noto", "/usr/share/fonts", "/usr/local/share/fonts",
    "/System/Library/Fonts/Supplemental", "/System/Library/Fonts", "/Library/Fonts"}; // these three are of macOS
  char path[300];
  for (size_t i = 0; i < sizeof folders / sizeof *folders; i++) {
    struct stat about;
    snprintf(path, sizeof path, "%s/%s", folders[i], name);
    int file = open(path, O_RDONLY | O_CLOEXEC);
    if (file < 0) continue;
    void *data = MAP_FAILED;
    if (!fstat(file, &about) && about.st_size > 0 && about.st_size <= AN_FONT_MOST) data = mmap(NULL, (size_t)about.st_size, PROT_READ, MAP_PRIVATE, file, 0);
    close(file);
    *len = (int64_t)about.st_size;
    if (data != MAP_FAILED) return data;
  }
  return NULL;
}
#endif

enum { AN_SYSTEM_FONTS = sizeof an_system_fonts / sizeof *an_system_fonts };

// Gives NULL when this computer does not have that font.
static const an_font *an_system_font(int which, bool bold) {
  static an_font fonts[AN_SYSTEM_FONTS][2];
  static signed char state[AN_SYSTEM_FONTS][2]; // 0: not tried yet, 1: ready, -1: not there
  const char *name = an_system_fonts[which][bold];
  if (!state[which][bold]) {
    int64_t len = 0;
    const void *data = name ? an_system_font_open(name, &len) : NULL;
    state[which][bold] = data && !an_font_open(&fonts[which][bold], data, len) ? 1 : -1;
  }
  return state[which][bold] > 0 ? &fonts[which][bold] : NULL;
}

#pragma GCC diagnostic pop
#endif
