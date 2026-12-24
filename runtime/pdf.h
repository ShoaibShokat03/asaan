// Pdf("title"): simple PDF files of A4 pages, with the fonts Helvetica and Helvetica-Bold that every PDF reader has.
// Text with other letters, and text after doc.font(...), goes the longer way of pdf_letters.h: parts of real fonts get into the file.
// All pages are written one after the other into `content`; `starts` keeps where each page begins. The first problem,
// such as a letter that these fonts do not have, is kept in the document. save, toBytes and sendPdf then fail with it.
#ifndef AN_PDF_H
#define AN_PDF_H
#include "std.h"
#include "gzip.h"
#include <math.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { // the same as the class in src/pdf_check.h
  an_head head;
  an_str *title, *content, *starts, *problem; // content and starts are longer than what is used
  int64_t used, pages, line;                  // `line`: where the problem is
  double y;                                   // how far down the page is filled, from the top
  an_list *files;                             // the fonts that the program gave: an an_font, and then the file
  an_str *slots, *signs, *index, *letters;    // which fonts and glyphs are used, see "Fonts in the file"
  int64_t own, ownBold, slotCount, signCount, letterCount; // own: which of `files` is used now, + 1
} an_pdf;

#define AN_PDF_PAGES 2000
#define AN_PDF_WIDTH 595.28
#define AN_PDF_HEIGHT 841.89
#define AN_PDF_MARGIN 56.69 // 20 mm
#define AN_PDF_INSIDE (AN_PDF_WIDTH - 2 * AN_PDF_MARGIN)
#define AN_PDF_BOTTOM (AN_PDF_HEIGHT - AN_PDF_MARGIN)
#define AN_PDF_CELL 10.0 // the size of the letters in a table
#define AN_PDF_PAD 5.0

// The widths of the letters 32 to 255 in WinAnsiEncoding, in thousandths of the size.
static const short an_pdf_widths[2][224] = {
  {278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,
   1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,
   333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584,350,
   556,350,222,556,333,1000,556,556,333,1000,667,333,1000,350,611,350,350,222,222,333,333,350,556,1000,333,1000,500,333,944,350,500,667,
   278,333,556,556,556,556,260,556,333,737,370,556,584,333,737,333,400,584,333,333,333,556,537,278,333,333,365,556,834,834,834,611,
   667,667,667,667,667,667,1000,722,667,667,667,667,278,278,278,278,722,722,778,778,778,778,778,584,778,722,722,722,722,667,667,611,
   556,556,556,556,556,556,889,500,556,556,556,556,278,278,278,278,556,556,556,556,556,556,556,584,611,556,556,556,556,500,556,500},
  {278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,
   975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,
   333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,611,611,389,556,333,611,556,778,556,556,500,389,280,389,584,350,
   556,350,278,556,500,1000,556,556,333,1000,667,333,1000,350,611,350,350,278,278,500,500,350,556,1000,333,1000,556,333,944,350,500,667,
   278,333,556,556,556,556,280,556,333,737,370,556,584,333,737,333,400,584,333,333,333,611,556,278,333,333,365,556,834,834,834,611,
   722,722,722,722,722,722,1000,722,667,667,667,667,278,278,278,278,722,722,778,778,778,778,778,584,778,722,722,722,722,667,667,611,
   556,556,556,556,556,556,889,556,556,556,556,556,278,278,278,278,611,611,611,611,611,611,611,584,611,611,611,611,611,556,611,556}};

static void an_pdf_problem(an_pdf *d, int line, const char *message) {
  if (d->problem) return;
  d->problem = an_from_c(message);
  d->line = line;
}

// ---------- Pages ----------

// Makes room in `*place`, a text of which only this document may have a hold.
static void an_pdf_room(an_str **place, int64_t used, int64_t more) {
  an_str *old = *place;
  if (old && old->count == 1 && old->len - used >= more) return;
  an_str *s = an_new_text((used + more) * 2 + 256);
  memset(s->data, 0, (size_t)s->len);
  if (used) memcpy(s->data, old->data, (size_t)used);
  if (old) an_release(old);
  *place = s;
}

static void an_pdf_put(an_pdf *d, const char *s, int64_t len) {
  an_pdf_room(&d->content, d->used, len);
  memcpy(d->content->data + d->used, s, (size_t)len);
  d->used += len;
}

static bool an_pdf_page(an_pdf *d, int line) {
  if (d->problem) return false;
  if (d->pages >= AN_PDF_PAGES) return an_pdf_problem(d, line, "This PDF is too long. A PDF can have 2000 pages. Make more than one file"), false;
  int64_t at = d->pages * (int64_t)sizeof(int64_t);
  an_pdf_room(&d->starts, at, sizeof(int64_t));
  memcpy(d->starts->data + at, &d->used, sizeof(int64_t));
  d->pages++;
  d->y = AN_PDF_MARGIN;
  return true;
}

// Goes to a new page when `height` does not fit any more.
static bool an_pdf_fits(an_pdf *d, double height, int line) {
  if (d->problem) return false;
  return d->y + height <= AN_PDF_BOTTOM + 0.01 || d->y <= AN_PDF_MARGIN + 0.01 || an_pdf_page(d, line);
}

static an_head *an_pdf_new(const an_type *type, const an_type *texts, an_str *title, int line) {
  an_pdf *d = an_new(type, sizeof *d);
  d->files = an_new_list(texts, 0);
  d->title = an_keep(title);
  an_pdf_page(d, line);
  return &d->head;
}

// ---------- Letters ----------

// Reads one letter of UTF-8 text.
static unsigned an_pdf_letter(const an_str *s, int64_t *at) {
  unsigned c = (unsigned char)s->data[(*at)++];
  int more = c < 0xC0 ? 0 : c < 0xE0 ? 1 : c < 0xF0 ? 2 : 3;
  if (more) c &= 0x3Fu >> more;
  while (more-- && *at < s->len) c = c << 6 | ((unsigned char)s->data[(*at)++] & 0x3F);
  return c;
}

// The place of a letter in WinAnsiEncoding, or 0.
static int an_pdf_code(unsigned c) {
  static const unsigned short high[32] = {0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0,
                                          0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178};
  if ((c >= 32 && c < 127) || (c >= 160 && c < 256) || c == '\n') return (int)c;
  for (int i = 0; c > 255 && i < 32; i++) if (high[i] == c) return 128 + i;
  return 0;
}

static double an_pdf_wide(const char *s, int64_t len, double size, bool bold) {
  int64_t sum = 0;
  for (int64_t i = 0; i < len; i++) sum += (unsigned char)s[i] < 32 ? 0 : an_pdf_widths[bold][(unsigned char)s[i] - 32];
  return (double)sum * size / 1000;
}

#include "pdf_letters.h"

typedef struct { int64_t from, len; double wide; bool rtl; } an_pdf_line; // in `text`, or in the signs of `rich`. `wide` only for rich
typedef struct {
  an_buf text;       // in WinAnsiEncoding,
  an_pdf_rich *rich; // or a text that needs more than that
  an_pdf_line *lines;
  int64_t count, cap;
  double up, line; // how high the letters reach, and how high a line is: 1 is the size of the text
} an_pdf_text;

// Reads the text. Gives false, and keeps the problem, for a letter that cannot be shown.
static bool an_pdf_letters(an_pdf *d, const an_str *s, an_pdf_text *t, bool bold, int line) {
  t->up = 1, t->line = 1.4;
  bool plain = !d->own;
  for (int64_t i = 0; i < s->len && !d->problem && plain;) {
    unsigned c = an_pdf_letter(s, &i);
    if (c == '\r') continue;
    if (c == '\t') { an_put(&t->text, "    ", 4); continue; }
    char code = (char)an_pdf_code(c);
    if (code) an_put(&t->text, &code, 1);
    else if (c < 160) an_pdf_no_letter(d, c, "A PDF cannot show the letter ", "", line);
    else plain = false;
  }
  if (d->problem || plain) return !d->problem;
  t->rich = an_pdf_rich_new(d, s, bold, line);
  double down = 0.4;
  for (int k = 0; k < AN_PDF_CHOICES && !d->problem; k++) {
    const an_font *f = t->rich->fonts[k];
    if (!f || !t->rich->n || !memchr(t->rich->font, k, (size_t)t->rich->n)) continue;
    if ((double)f->up / f->units > t->up) t->up = (double)f->up / f->units;
    if ((double)f->down / f->units > down) down = (double)f->down / f->units;
  }
  t->line = t->up + down;
  return !d->problem;
}

// Lines for a text with signs.
static void an_pdf_wrap_rich(an_pdf *d, an_pdf_text *t, double width, double size, int line) {
  an_pdf_rich *r = t->rich;
  int from = 0, end = -1; // end: the last place where this line can end
  double wide = 0;
  bool begins = true, rtl = false;
  for (int i = 0; i <= r->n && !d->problem; i++) {
    bool stop = i == r->n || r->c[i] == '\n';
    int cut = -1;
    if (begins) { // of a part that ends with a new line. Each has its own direction
      int to = i;
      while (to < r->n && r->c[to] != '\n') to++;
      rtl = an_bidi_base(r->class + i, to - i, false) == 1;
    }
    begins = stop;
    if (stop) cut = i;
    else if (r->c[i] == ' ' || r->c[i] == 0x200B) end = i;
    else {
      if (i > from && !r->stuck[i] && an_uni_break(r->c[i - 1], r->c[i])) end = i;
      if (wide + r->wide[i] * size / 1000 > width + 0.001 && i > from) {
        cut = end > from ? end : i;
        while (cut > from && r->stuck[cut]) cut--;
        if (cut == from) cut = -1;
      }
    }
    if (cut >= 0) {
      int last = cut;
      while (last > from && r->c[last - 1] == ' ') last--;
      if (t->count == t->cap) t->cap = t->cap * 2 + 4, t->lines = an_grow(t->lines, (size_t)t->cap, sizeof *t->lines);
      int first = r->sign_count;
      double all = an_pdf_line_signs(d, r, from, last, line);
      t->lines[t->count++] = (an_pdf_line){first, r->sign_count - first, all, rtl};
      from = stop ? cut + 1 : cut, end = -1, wide = 0;
      if (!stop) while (from < i && (r->c[from] == ' ' || r->c[from] == 0x200B)) from++;
      for (int k = from; k < i; k++) wide += r->wide[k] * size / 1000;
    }
    if (!stop) wide += r->wide[i] * size / 1000;
  }
}

static void an_pdf_add_line(an_pdf_text *t, int64_t from, int64_t end) {
  while (end > from && t->text.data[end - 1] == ' ') end--;
  if (t->count == t->cap) t->cap = t->cap * 2 + 4, t->lines = an_grow(t->lines, (size_t)t->cap, sizeof *t->lines);
  t->lines[t->count++] = (an_pdf_line){.from = from, .len = end - from};
}

// Cuts the text into lines of at most `width`: at a space, or inside a word that is too long for one line.
static void an_pdf_wrap(an_pdf *d, an_pdf_text *t, double width, double size, bool bold, int line) {
  if (t->rich) { an_pdf_wrap_rich(d, t, width, size, line); return; }
  const char *s = t->text.data;
  int64_t from = 0, space = -1;
  double wide = 0;
  for (int64_t i = 0; i < t->text.len; i++) {
    if (s[i] == '\n') {
      an_pdf_add_line(t, from, i);
      from = i + 1, space = -1, wide = 0;
      continue;
    }
    double letter = an_pdf_wide(s + i, 1, size, bold);
    if (s[i] == ' ') space = i; // spaces at the end of a line may stand outside
    else if (wide + letter > width + 0.001 && i > from) {
      int64_t end = space > from ? space : i;
      an_pdf_add_line(t, from, end);
      from = end;
      if (end == space) while (s[from] == ' ') from++;
      space = -1;
      wide = an_pdf_wide(s + from, i - from, size, bold);
    }
    wide += letter;
  }
  an_pdf_add_line(t, from, t->text.len);
}

static void an_pdf_text_free(an_pdf_text *t) { an_pdf_rich_free(t->rich), free(t->text.data), free(t->lines); }
// ---------- Fonts in the file ----------
// `slots` has the fonts that are used, `signs` the glyphs that are used of them. A glyph that stands for different letters
// (in Nastaliq many letters share one, and their points are others) is there more than once, so that copying and searching
// find the right letters. The number of a sign in its font (its CID) begins with 1.

typedef struct { const an_font *f; int64_t count; } an_pdf_slot;
typedef struct { int slot, glyph, number, letters; int64_t text; } an_pdf_used; // letters: how many UTF-16 parts, at `text` in d->letters

static int an_pdf_slot_of(an_pdf *d, const an_font *f, int line) {
  an_pdf_slot *all = d->slots ? (an_pdf_slot *)d->slots->data : NULL, new = {f, 0};
  for (int i = 0; i < d->slotCount; i++) if (all[i].f == f) return i;
  if (d->slotCount == 100) return an_pdf_problem(d, line, "A PDF can have at most 100 fonts"), 0;
  an_pdf_room(&d->slots, d->slotCount * (int64_t)sizeof new, sizeof new);
  memcpy(d->slots->data + d->slotCount * (int64_t)sizeof new, &new, sizeof new);
  return (int)d->slotCount++;
}

static uint64_t an_pdf_used_hash(int slot, int glyph, const char *text, int letters) {
  uint64_t h = ((uint64_t)slot << 20 ^ (uint64_t)glyph) * 0x9E3779B97F4A7C15u;
  for (int i = 0; i < letters * 2; i++) h = (h ^ (unsigned char)text[i]) * 0x100000001B3u;
  return h ^ h >> 29;
}

// The number of this glyph in its font. `text` is UTF-16.
static int an_pdf_number(an_pdf *d, int slot, int glyph, const uint16_t *text, int letters, int line) {
  int64_t room = d->index ? d->index->len / 4 : 0;
  if (d->signCount * 2 >= room) { // a bigger index. Its places are the numbers in `signs`, + 1
    int64_t more = room ? room * 2 : 256;
    an_str *index = an_new_text(more * 4);
    memset(index->data, 0, (size_t)index->len);
    for (int64_t i = 0; i < d->signCount; i++) {
      const an_pdf_used *u = (const an_pdf_used *)d->signs->data + i;
      uint64_t at = an_pdf_used_hash(u->slot, u->glyph, d->letters ? d->letters->data + u->text * 2 : NULL, u->letters) & (uint64_t)(more - 1);
      while (((int *)index->data)[at]) at = (at + 1) & (uint64_t)(more - 1);
      ((int *)index->data)[at] = (int)i + 1;
    }
    if (d->index) an_release(d->index);
    d->index = index, room = more;
  }
  uint64_t at = an_pdf_used_hash(slot, glyph, (const char *)text, letters) & (uint64_t)(room - 1);
  for (int i; (i = ((int *)d->index->data)[at]); at = (at + 1) & (uint64_t)(room - 1)) {
    const an_pdf_used *u = (const an_pdf_used *)d->signs->data + i - 1;
    if (u->slot == slot && u->glyph == glyph && u->letters == letters && (!letters || !memcmp(d->letters->data + u->text * 2, text, (size_t)letters * 2))) return u->number;
  }
  an_pdf_slot *s = (an_pdf_slot *)d->slots->data + slot;
  if (s->count >= 65000) return an_pdf_problem(d, line, "This PDF uses too many different letters. Make more than one file"), 0;
  an_pdf_used new = {slot, glyph, (int)++s->count, letters, d->letterCount};
  an_pdf_room(&d->signs, d->signCount * (int64_t)sizeof new, sizeof new);
  memcpy(d->signs->data + d->signCount++ * (int64_t)sizeof new, &new, sizeof new);
  if (letters) {
    an_pdf_room(&d->letters, d->letterCount * 2, letters * 2);
    memcpy(d->letters->data + d->letterCount * 2, text, (size_t)letters * 2);
    d->letterCount += letters;
  }
  ((int *)d->index->data)[at] = (int)d->signCount;
  return new.number;
}

// One line of signs, from left to right.
static int an_pdf_halves(unsigned c, uint16_t *out) { // a letter as UTF-16
  if (c < 0x10000) return out[0] = (uint16_t)c, 1;
  out[0] = (uint16_t)(0xD800 + ((c - 0x10000) >> 10)), out[1] = (uint16_t)(0xDC00 + ((c - 0x10000) & 0x3FF));
  return 2;
}

static void an_pdf_show_signs(an_pdf *d, const an_pdf_rich *r, int64_t from, int64_t count, double x, double down, double size, int line) {
  char b[160];
  double pen = 0, at = 0, up = 0; // the reader is at `pen`, and the next sign belongs at `at`
  int font = -1, slot = 0;
  bool open = false, thick = false;
  bool hidden = false; // the signs of this word have no text of their own
  int word = 0; // the end of the word that is being written
  if (!count) return;
#define SAY(...) an_pdf_put(d, b, snprintf(b, sizeof b, __VA_ARGS__))
#define CLOSE() (SAY(">] TJ%s", hidden ? " EMC" : ""), open = false)
  SAY("BT %.2f %.2f Td", x, AN_PDF_HEIGHT - down);
  for (int64_t i = from; i < from + count && !d->problem; i++) {
    const an_pdf_sign *g = &r->signs[i];
    const an_font *f = r->fonts[g->font];
    if (g->font != font) {
      bool fake = false;
      if (open) CLOSE();
      font = g->font;
      if (f) an_pdf_font_of(d, font, r->bold, &fake), slot = an_pdf_slot_of(d, f, line), SAY(" /F%d %.2f Tf", slot + 3, size);
      else SAY(" /F%d %.2f Tf", r->bold ? 2 : 1, size);
      if (fake != thick) { if (fake) SAY(" 2 Tr %.2f w", size * 0.03); else SAY(" 0 Tr"); }
      thick = fake;
    }
    if (g->word_end != word && hidden) {
      if (open) CLOSE();
      hidden = false;
    }
    if (g->word_end && g->word_end != word) { // a new word: is it one that readers would mix up?
      double wide = 0;
      int letters = 0;
      bool mixed = false;
      for (int64_t k = i; k < from + count && r->signs[k].word_end == g->word_end && r->signs[k].font == font; k++) wide += r->signs[k].wide, mixed |= r->signs[k].letters != 1 || r->signs[k].y != 0;
      for (int k = g->word; k < g->word_end; k++) letters += !an_uni_unseen(r->c[k]) || r->c[k] == 0x200C;
      int blank = f ? an_font_glyph(f, ' ') : 0;
      double each = blank ? an_font_wide(f, blank) * 1000.0 / f->units : 0;
      if (mixed && each > 0 && wide > 0) { // the letters go over the word as spaces that have a text, and the signs that one sees have none
        if (open) CLOSE();
        hidden = true;
        if (up != 0) SAY(" 0 Ts"), up = 0;
        SAY(" %.2f Tz [", wide * 100 / (letters * each));
        if (fabs(at - pen) > 0.05) SAY("%.1f ", (pen - at) * letters * each / wide);
        SAY("<");
        for (int k = g->word_end; k-- > g->word;) {
          uint16_t half[2];
          if (!an_uni_unseen(r->c[k]) || r->c[k] == 0x200C) SAY("%04X", an_pdf_number(d, slot, (uint16_t)blank, half, an_pdf_halves(r->c[k], half), line));
        }
        SAY(">] TJ 100 Tz");
        pen = at + wide;
      }
    }
    word = g->word_end;
    double move = at + g->x - pen;
    if (fabs(g->y - up) > 0.05) {
      if (open) CLOSE();
      SAY(" %.2f Ts", g->y * size / 1000), up = g->y;
    }
    if (!open) SAY("%s [<", hidden ? " /Span /E BDC" : ""), open = true; // E: a text of nothing
    if (fabs(move) > 0.05) SAY("> %.1f <", -move), pen += move;
    if (f) {
      uint16_t text[64];
      int letters = 0;
      if (hidden) text[letters++] = ' '; // some readers make letters out of the numbers of signs with no text
      else for (int k = 0; k < g->letters && letters < 62; k++) letters += an_pdf_halves(r->shown[g->text + k], text + letters);
      SAY("%04X", an_pdf_number(d, slot, g->glyph, text, letters, line));
      pen += an_font_wide(f, g->glyph) * 1000.0 / f->units;
    } else SAY("%02X", g->glyph), pen += g->wide;
    at += g->wide;
  }
  if (open) CLOSE();
  if (up != 0) SAY(" 0 Ts");
  if (thick) SAY(" 0 Tr");
  SAY(" ET\n");
#undef SAY
#undef CLOSE
}

// Chooses a font file for the text that comes after this. Gives an error that can be caught when the file cannot be used.
static int64_t an_pdf_read_font(an_pdf *d, const an_str *path, int line) {
  an_str *file = an_std_read_bytes(path, line);
  if (!file) return 0;
  const char *wrong = "is too big. A font can have 64 MB";
  an_str *kept = NULL;
  if (file->len <= AN_FONT_MOST) {
    kept = an_new_text((int64_t)sizeof(an_font) + file->len);
    memcpy(kept->data + sizeof(an_font), file->data, (size_t)file->len);
    wrong = an_font_open((an_font *)kept->data, kept->data + sizeof(an_font), file->len);
  }
  an_release(file);
  if (wrong) {
    an_buf b = {0};
    an_put_c(&b, "The font `"), an_put(&b, path->data, path->len), an_put_c(&b, "` "), an_put_c(&b, wrong);
    an_fail_as("badInput", an_buf_text(&b), line);
    if (kept) an_release(kept);
    return 0;
  }
  an_list_add(&d->files, &kept);
  return d->files->len;
}

static void an_pdf_font(an_head *h, const an_str *path, const an_str *bold, int line) {
  an_pdf *d = (an_pdf *)h;
  if (d->files->len >= 98) { an_fail_as("badInput", an_from_c("A PDF can have at most 100 fonts"), line); return; }
  int64_t own = an_pdf_read_font(d, path, line), own_bold = own && bold ? an_pdf_read_font(d, bold, line) : 0;
  if (own && (!bold || own_bold)) d->own = own, d->ownBold = own_bold;
}

static void an_pdf_zip(an_buf *b, const char *more, an_buf *data) { // a stream, made smaller when that helps
  char s[200];
  const unsigned char *in = (const unsigned char *)data->data;
  int64_t room = data->len + 64, len = 0;
  unsigned char *out = an_get((size_t)room);
  an_gzip *z = an_get(sizeof *z);
  if (data->len) len = an_gzip_run(z, in, data->len, out, room); // 10 bytes in front and 8 at the end are of gzip. PDF has 2 and 4
  free(z);
  if (len > 18) {
    uint32_t one = 1, two = 0;
    for (int64_t i = 0; i < data->len; i++) one = (one + in[i]) % 65521, two = (two + one) % 65521;
    out[8] = 0x78, out[9] = 0x9C;
    len -= 8;
    out[len++] = (unsigned char)(two >> 8), out[len++] = (unsigned char)two, out[len++] = (unsigned char)(one >> 8), out[len++] = (unsigned char)one;
    an_put(b, s, snprintf(s, sizeof s, "<< /Length %lld /Filter /FlateDecode%s >>\nstream\n", (long long)len - 8, more));
    an_put(b, (const char *)out + 8, len - 8);
  } else {
    an_put(b, s, snprintf(s, sizeof s, "<< /Length %lld%s >>\nstream\n", (long long)data->len, more));
    if (data->len) an_put(b, data->data, data->len);
  }
  an_put_c(b, "\nendstream\nendobj\n");
  free(out);
  free(data->data);
}

#define AN_PDF_FONT_PARTS 6

// The objects first..first + 5 for one font.
static bool an_pdf_put_font(const an_pdf *d, int slot, an_buf *b, int64_t *places, int64_t first) {
  const an_pdf_slot *own = (const an_pdf_slot *)d->slots->data + slot;
  const an_pdf_used *used = (const an_pdf_used *)d->signs->data;
  const an_font *f = own->f;
  char s[400], name[80];
  double k = 1000.0 / f->units;
  uint16_t *list = an_get(((size_t)f->glyphs + 1) * sizeof *list), *numbers = an_get(((size_t)f->glyphs + 1) * sizeof *numbers);
  int count = 1;
  uint32_t mix = 2166136261u;
  an_buf small = {0}, map = {0}, names = {0}, widths = {0};
#define PUT(to, ...) an_put(to, s, snprintf(s, sizeof s, __VA_ARGS__))
#define OBJECT(n) (places[first + (n)] = b->len, PUT(b, "%lld 0 obj\n", (long long)(first + (n))))
  if (f->whole) for (count = 0; count < f->glyphs; count++) list[count] = (uint16_t)count, numbers[count] = (uint16_t)count;
  for (int64_t i = 0; i < d->signCount; i++) {
    if (used[i].slot != slot) continue;
    if (used[i].glyph && !numbers[used[i].glyph]) numbers[used[i].glyph] = (uint16_t)count, list[count++] = (uint16_t)used[i].glyph;
    mix = (mix ^ (uint32_t)used[i].glyph) * 16777619u;
  }
  an_font_put16(&map, 0);
  an_put_c(&names, "/CIDInit /ProcSet findresource begin\n12 dict begin\nbegincmap\n/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
                   "/CMapName /Adobe-Identity-UCS def\n/CMapType 2 def\n1 begincodespacerange\n<0000> <FFFF>\nendcodespacerange\n");
  int open = 0;
  an_buf lines = {0};
  for (int64_t i = 0; i < d->signCount; i++) {
    const an_pdf_used *u = &used[i];
    if (u->slot != slot) continue;
    an_font_put16(&map, numbers[u->glyph]);
    PUT(&widths, "%.2f ", an_font_wide(f, (unsigned)u->glyph) * k);
    if (u->letters) {
      PUT(&lines, "<%04X> <", u->number);
      for (int c = 0; c < u->letters; c++) PUT(&lines, "%04X", ((const uint16_t *)d->letters->data)[u->text + c]);
      an_put_c(&lines, ">\n"), open++;
    }
    if (open == 100) PUT(&names, "%d beginbfchar\n", open), an_put(&names, lines.data, lines.len), an_put_c(&names, "endbfchar\n"), lines.len = open = 0;
  }
  if (open) PUT(&names, "%d beginbfchar\n", open), an_put(&names, lines.data, lines.len), an_put_c(&names, "endbfchar\n");
  free(lines.data);
  an_put_c(&names, "endcmap\nCMapName currentdict /CMap defineresource pop\nend\nend\n");
  bool good = an_font_small(f, list, count, numbers, &small);
  for (int i = 0; i < 6; i++, mix /= 26) name[i] = (char)('A' + mix % 26);
  snprintf(name + 6, sizeof name - 6, "+%s", f->name);
  OBJECT(0);
  PUT(b, "<< /Type /Font /Subtype /Type0 /BaseFont /%s /Encoding /Identity-H /DescendantFonts [%lld 0 R] /ToUnicode %lld 0 R >>\nendobj\n", name, (long long)first + 1, (long long)first + 5);
  OBJECT(1);
  PUT(b, "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /%s /CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor %lld 0 R /CIDToGIDMap %lld 0 R /DW 0 /W [1 [", name,
      (long long)first + 2, (long long)first + 4);
  if (widths.len) an_put(b, widths.data, widths.len);
  an_put_c(b, "]] >>\nendobj\n");
  free(widths.data);
  OBJECT(2);
  PUT(b, "<< /Type /FontDescriptor /FontName /%s /Flags 4 /FontBBox [%.0f %.0f %.0f %.0f] /ItalicAngle 0 /Ascent %.0f /Descent %.0f /CapHeight %.0f /StemV 80 /FontFile2 %lld 0 R >>\nendobj\n", name,
      an_fs16(f, f->head + 36) * k, an_fs16(f, f->head + 38) * k, an_fs16(f, f->head + 40) * k, an_fs16(f, f->head + 42) * k, f->up * k, -f->down * k, f->up * k * 0.8, (long long)first + 3);
  OBJECT(3);
  char length[40];
  snprintf(length, sizeof length, " /Length1 %lld", (long long)small.len);
  an_pdf_zip(b, length, &small);
  OBJECT(4);
  an_pdf_zip(b, "", &map);
  OBJECT(5);
  an_pdf_zip(b, "", &names);
#undef OBJECT
#undef PUT
  free(list), free(numbers);
  return good;
}


// One line of text in WinAnsiEncoding. `down` is where the letters stand, from the top of the page.
static void an_pdf_show(an_pdf *d, const char *s, int64_t len, double x, double down, double size, bool bold) {
  char b[120];
  if (!len) return;
  an_pdf_put(d, b, snprintf(b, sizeof b, "BT /F%d %.2f Tf %.2f %.2f Td (", bold ? 2 : 1, size, x, AN_PDF_HEIGHT - down));
  for (int64_t i = 0; i < len; i++) {
    if (s[i] == '(' || s[i] == ')' || s[i] == '\\') an_pdf_put(d, "\\", 1);
    an_pdf_put(d, s + i, 1);
  }
  an_pdf_put(d, ") Tj ET\n", 8);
}

static double an_pdf_line_wide(const an_pdf_text *t, int64_t i, double size, bool bold) {
  return t->rich ? t->lines[i].wide * size / 1000 : an_pdf_wide(t->text.data + t->lines[i].from, t->lines[i].len, size, bold);
}

static void an_pdf_show_line(an_pdf *d, const an_pdf_text *t, int64_t i, double x, double down, double size, bool bold, int line) {
  if (t->rich) an_pdf_show_signs(d, t->rich, t->lines[i].from, t->lines[i].len, x, down, size, line);
  else an_pdf_show(d, t->text.data + t->lines[i].from, t->lines[i].len, x, down, size, bold);
}

static void an_pdf_rule(an_pdf *d, double x1, double y1, double x2, double y2) {
  char b[120];
  an_pdf_put(d, b, snprintf(b, sizeof b, "0.5 w 0.6 G %.2f %.2f m %.2f %.2f l S\n", x1, AN_PDF_HEIGHT - y1, x2, AN_PDF_HEIGHT - y2));
}

// ---------- What a program can write ----------

static bool an_pdf_is(const an_str *s, const char *word) { return s->len == (int64_t)strlen(word) && !memcmp(s->data, word, (size_t)s->len); }

static void an_pdf_write(an_pdf *d, const an_str *s, double size, bool bold, const an_str *align, int line) {
  int side = !align || an_pdf_is(align, "left") ? 0 : an_pdf_is(align, "center") ? 1 : an_pdf_is(align, "right") ? 2 : -1;
  if (d->problem) return;
  if (side < 0) { an_pdf_problem(d, line, "The `align` of a text in a PDF must be \"left\", \"center\" or \"right\""); return; }
  if (!(size >= 4 && size <= 200)) { an_pdf_problem(d, line, "The `size` of a text in a PDF must be from 4 to 200"); return; }
  an_pdf_text t = {0};
  if (an_pdf_letters(d, s, &t, bold, line)) {
    an_pdf_wrap(d, &t, AN_PDF_INSIDE, size, bold, line);
    for (int64_t i = 0; i < t.count && an_pdf_fits(d, size * t.line, line); i++) {
      double left = AN_PDF_INSIDE - an_pdf_line_wide(&t, i, size, bold);
      int at = !align && t.lines[i].rtl ? 2 : side; // Urdu and Arabic begin at the right
      an_pdf_show_line(d, &t, i, AN_PDF_MARGIN + left * at / 2, d->y + size * t.up, size, bold, line);
      d->y += size * t.line;
    }
  }
  an_pdf_text_free(&t);
}

static void an_pdf_text_of(an_head *h, const an_str *s, double size, bool bold, const an_str *align, int line) { an_pdf_write((an_pdf *)h, s, size, bold, align, line); }

static void an_pdf_heading(an_head *h, const an_str *s, double size, const an_str *align, int line) {
  an_pdf *d = (an_pdf *)h;
  if (d->y > AN_PDF_MARGIN + 0.01) {
    d->y += size * 0.5;
    an_pdf_fits(d, size * 1.4 + 40, line); // not alone at the end of a page
  }
  an_pdf_write(d, s, size, true, align, line);
  d->y += size * 0.3;
}

static void an_pdf_line_across(an_head *h, int line) {
  an_pdf *d = (an_pdf *)h;
  if (!an_pdf_fits(d, 12, line)) return;
  an_pdf_rule(d, AN_PDF_MARGIN, d->y + 6, AN_PDF_WIDTH - AN_PDF_MARGIN, d->y + 6);
  d->y += 12;
}

static void an_pdf_space(an_head *h, double points, int line) {
  an_pdf *d = (an_pdf *)h;
  if (!(points >= 0 && points <= AN_PDF_HEIGHT)) an_pdf_problem(d, line, "The space in a PDF must be from 0 to 841 points");
  else if (!d->problem) d->y += points; // at the end of a page the rest is left out
}

static void an_pdf_new_page(an_head *h, int line) { an_pdf_page((an_pdf *)h, line); }

typedef struct { an_pdf_text *cells; int64_t lines; double up, step; } an_pdf_row; // up and step: in points

static bool an_pdf_is_rtl(const an_str *s) { // does the text begin with a letter of a way of writing from right to left?
  for (int64_t i = 0; i < s->len;) {
    uint8_t k = an_uni_class(an_pdf_letter(s, &i));
    if (k == AN_BIDI_L || k == AN_BIDI_R || k == AN_BIDI_AL) return k != AN_BIDI_L;
  }
  return false;
}

static bool an_pdf_has_direction(const an_str *s) {
  for (int64_t i = 0; i < s->len;) {
    uint8_t k = an_uni_class(an_pdf_letter(s, &i));
    if (k == AN_BIDI_L || k == AN_BIDI_R || k == AN_BIDI_AL) return true;
  }
  return false;
}

static an_pdf_row an_pdf_row_of(an_pdf *d, const an_list *cells, const double *widths, bool bold, bool rtl, int line) {
  an_pdf_row r = {an_get(sizeof *r.cells * (size_t)cells->len), 1, AN_PDF_CELL, AN_PDF_CELL * 1.35};
  for (int64_t c = 0; c < cells->len && an_pdf_letters(d, ((an_str *const *)cells->data)[c], &r.cells[c], bold, line); c++) {
    an_pdf_text *t = &r.cells[c];
    an_pdf_wrap(d, t, widths[c] - 2 * AN_PDF_PAD, AN_PDF_CELL, bold, line);
    if (rtl && !an_pdf_has_direction(((an_str *const *)cells->data)[c])) for (int64_t i = 0; i < t->count; i++) t->lines[i].rtl = true; // numbers follow the table
    if (t->rich && t->up * AN_PDF_CELL > r.up) r.up = t->up * AN_PDF_CELL;
    if (r.cells[c].count > r.lines) r.lines = r.cells[c].count;
  }
  for (int64_t c = 0; c < cells->len; c++) { // all cells of a row stand on the same lines
    double step = r.up + (r.cells[c].line - r.cells[c].up) * AN_PDF_CELL;
    if (r.cells[c].rich && step > r.step) r.step = step;
  }
  return r;
}

static void an_pdf_row_free(an_pdf_row *r, int64_t columns) {
  for (int64_t c = 0; c < columns; c++) an_pdf_text_free(&r->cells[c]);
  free(r->cells);
}

static double an_pdf_row_height(const an_pdf_row *r, int64_t lines) { return (double)lines * r->step + 2 * AN_PDF_PAD; }

// The lines from..from + lines of a row, with a box around each cell. With `rtl` the first cell is at the right.
static void an_pdf_row_show(an_pdf *d, const an_pdf_row *r, int64_t from, int64_t lines, const double *widths, int64_t columns, bool bold, bool rtl, int line) {
  double height = an_pdf_row_height(r, lines), x = AN_PDF_MARGIN;
  if (bold) {
    char b[120];
    an_pdf_put(d, b, snprintf(b, sizeof b, "0.93 g %.2f %.2f %.2f %.2f re f 0 g\n", x, AN_PDF_HEIGHT - d->y - height, AN_PDF_INSIDE, height));
  }
  for (int64_t k = 0; k < columns; k++) {
    int64_t c = rtl ? columns - 1 - k : k;
    const an_pdf_text *t = &r->cells[c];
    for (int64_t i = from; i < from + lines && i < t->count; i++) {
      double left = t->lines[i].rtl ? widths[c] - 2 * AN_PDF_PAD - an_pdf_line_wide(t, i, AN_PDF_CELL, bold) : 0;
      an_pdf_show_line(d, t, i, x + AN_PDF_PAD + left, d->y + AN_PDF_PAD + (double)(i - from) * r->step + r->up, AN_PDF_CELL, bold, line);
    }
    an_pdf_rule(d, x, d->y, x, d->y + height);
    x += widths[c];
  }
  an_pdf_rule(d, x, d->y, x, d->y + height);
  an_pdf_rule(d, AN_PDF_MARGIN, d->y, x, d->y);
  an_pdf_rule(d, AN_PDF_MARGIN, d->y + height, x, d->y + height);
  d->y += height;
}

// Columns with short text stay as narrow as their text; the others share what is left.
static void an_pdf_columns(double *widths, int64_t columns) {
  double left = AN_PDF_INSIDE, sum = 0;
  int64_t open = columns;
  for (int64_t c = 0; c < columns; c++) sum += widths[c];
  if (sum <= AN_PDF_INSIDE) {
    for (int64_t c = 0; c < columns; c++) widths[c] += (AN_PDF_INSIDE - sum) / (double)columns;
    return;
  }
  bool *done = an_get((size_t)columns);
  for (bool more = true; more && open;) {
    more = false;
    double share = left / (double)open;
    for (int64_t c = 0; c < columns; c++)
      if (!done[c] && widths[c] <= share) done[c] = more = true, left -= widths[c], open--;
  }
  for (int64_t c = 0; c < columns; c++) if (!done[c]) widths[c] = left / (double)open;
  free(done);
}

static void an_pdf_natural(an_pdf *d, const an_list *cells, double *widths, bool bold, int line) {
  for (int64_t c = 0; c < cells->len; c++) {
    an_pdf_text t = {0};
    if (an_pdf_letters(d, ((an_str *const *)cells->data)[c], &t, bold, line)) {
      const an_pdf_rich *r = t.rich;
      double all = 0;
      for (int64_t from = 0, i = 0, len = r ? r->n : t.text.len; i <= len; i++) {
        if (i < len && (r ? r->c[i] != '\n' : t.text.data[i] != '\n')) { if (r) all += r->wide[i] * AN_PDF_CELL / 1000; continue; }
        double wide = i > from ? (r ? all : an_pdf_wide(t.text.data + from, i - from, AN_PDF_CELL, bold)) + 2 * AN_PDF_PAD + 0.01 : 0;
        if (wide > widths[c]) widths[c] = wide;
        from = i + 1, all = 0;
      }
    }
    an_pdf_text_free(&t);
    if (d->problem) return;
  }
}

static void an_pdf_table(an_head *h, const an_list *header, const an_list *rows, int line) {
  an_pdf *d = (an_pdf *)h;
  int64_t columns = header->len;
  char message[160];
  if (d->problem) return;
  if (columns < 1 || columns > 20) { an_pdf_problem(d, line, "A table in a PDF must have from 1 to 20 columns"); return; }
  const an_list *const *list = (const an_list *const *)rows->data;
  for (int64_t r = 0; r < rows->len; r++) {
    if (list[r]->len == columns) continue;
    snprintf(message, sizeof message, "Row %lld of this table has %lld cells, but the table has %lld columns", (long long)r + 1, (long long)list[r]->len, (long long)columns);
    an_pdf_problem(d, line, message);
    return;
  }
  double *widths = an_get(sizeof *widths * (size_t)columns);
  for (int64_t c = 0; c < columns; c++) widths[c] = 2 * AN_PDF_PAD + AN_PDF_CELL;
  an_pdf_natural(d, header, widths, true, line);
  for (int64_t r = 0; r < rows->len && !d->problem; r++) an_pdf_natural(d, list[r], widths, false, line);
  if (d->problem) { free(widths); return; }
  an_pdf_columns(widths, columns);
  bool rtl = false, clear = false; // the first name of a column that has letters says where the table begins
  for (int64_t c = 0; c < columns && !clear; c++) clear = an_pdf_has_direction(((an_str *const *)header->data)[c]), rtl = clear && an_pdf_is_rtl(((an_str *const *)header->data)[c]);

  an_pdf_row top = an_pdf_row_of(d, header, widths, true, rtl, line);
  double full = AN_PDF_BOTTOM - AN_PDF_MARGIN, top_height = an_pdf_row_height(&top, top.lines);
  bool again = top_height < full / 2; // a very high header is not repeated
  if (top_height > full) an_pdf_problem(d, line, "The header of this table is higher than a page. Use shorter names for the columns");
  else if (an_pdf_fits(d, top_height + (again && rows->len ? AN_PDF_CELL * 1.35 + 2 * AN_PDF_PAD : 0), line)) an_pdf_row_show(d, &top, 0, top.lines, widths, columns, true, rtl, line);
  for (int64_t r = 0; r < rows->len && !d->problem; r++) {
    an_pdf_row row = an_pdf_row_of(d, list[r], widths, false, rtl, line);
    double whole = full - (again ? top_height : 0);
    for (int64_t from = 0; from < row.lines && !d->problem;) {
      int64_t lines = row.lines - from, room = (int64_t)((AN_PDF_BOTTOM - d->y - 2 * AN_PDF_PAD) / row.step + 0.001);
      if (lines > room && (room < 1 || (!from && an_pdf_row_height(&row, lines) <= whole))) { // to the next page
        if (an_pdf_page(d, line) && again) an_pdf_row_show(d, &top, 0, top.lines, widths, columns, true, rtl, line);
        continue;
      }
      if (lines > room) lines = room; // a row that is higher than a page
      an_pdf_row_show(d, &row, from, lines, widths, columns, false, rtl, line);
      from += lines;
    }
    an_pdf_row_free(&row, columns);
  }
  an_pdf_row_free(&top, columns);
  free(widths);
  d->y += 8;
}

// ---------- The file ----------

static void an_pdf_title(an_buf *b, const an_str *s) {
  char hex[12];
  bool plain = true;
  for (int64_t i = 0; i < s->len; i++) plain &= s->data[i] >= 32 && s->data[i] < 127;
  an_put_c(b, plain ? "(" : "<FEFF");
  for (int64_t i = 0; i < s->len;) {
    if (plain) {
      if (strchr("()\\", s->data[i])) an_put_c(b, "\\");
      an_put(b, s->data + i++, 1);
      continue;
    }
    unsigned c = an_pdf_letter(s, &i);
    if (c > 0xFFFF) snprintf(hex, sizeof hex, "%04X%04X", (0xD800 + ((c - 0x10000) >> 10)) & 0xFFFF, 0xDC00 + ((c - 0x10000) & 0x3FF));
    else snprintf(hex, sizeof hex, "%04X", c);
    an_put_c(b, hex);
  }
  an_put_c(b, plain ? ")" : ">");
}

// Gives NULL, with an error that can be caught, when something in the document was wrong.
static an_str *an_pdf_bytes(an_head *h) {
  const an_pdf *d = (const an_pdf *)h;
  if (d->problem) return an_fail_as("badInput", an_keep(d->problem), (int)d->line), NULL;
  int64_t fonts = 6 + 2 * d->pages, count = fonts - 1 + AN_PDF_FONT_PARTS * d->slotCount, *places = an_get(sizeof *places * (size_t)(count + 1));
  an_buf b = {0};
  char s[300];
#define PUT(...) an_put(&b, s, snprintf(s, sizeof s, __VA_ARGS__))
#define OBJECT(n) (places[n] = b.len, PUT("%lld 0 obj\n", (long long)(n)))
  an_put_c(&b, "%PDF-1.4\n%\xE2\xE3\xCF\xD3\n");
  OBJECT(1);
  an_put_c(&b, "<< /Type /Catalog /Pages 2 0 R /ViewerPreferences << /DisplayDocTitle true >> >>\nendobj\n");
  OBJECT(2);
  an_put_c(&b, "<< /Type /Pages /Kids [");
  for (int64_t i = 0; i < d->pages; i++) PUT("%lld 0 R ", (long long)(6 + 2 * i));
  PUT("] /Count %lld >>\nendobj\n", (long long)d->pages);
  for (int f = 0; f < 2; f++) {
    OBJECT(3 + f);
    PUT("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica%s /Encoding /WinAnsiEncoding /FirstChar 32 /LastChar 255 /Widths [", f ? "-Bold" : "");
    for (int i = 0; i < 224; i++) PUT("%d ", an_pdf_widths[f][i]);
    an_put_c(&b, "] >>\nendobj\n");
  }
  OBJECT(5);
  an_put_c(&b, "<< /Title ");
  an_pdf_title(&b, d->title);
  an_put_c(&b, " /Producer (Asaan) >>\nendobj\n");
  for (int64_t i = 0; i < d->pages; i++) {
    int64_t from, end = d->used;
    memcpy(&from, d->starts->data + i * 8, 8);
    if (i + 1 < d->pages) memcpy(&end, d->starts->data + (i + 1) * 8, 8);
    OBJECT(6 + 2 * i);
    PUT("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.2f %.2f] /Resources << /Font << /F1 3 0 R /F2 4 0 R ", AN_PDF_WIDTH, AN_PDF_HEIGHT);
    for (int64_t f = 0; f < d->slotCount; f++) PUT("/F%lld %lld 0 R ", (long long)f + 3, (long long)(fonts + AN_PDF_FONT_PARTS * f));
    PUT(">> %s>> /Contents %lld 0 R >>\nendobj\n", d->slotCount ? "/Properties << /E << /ActualText <FEFF> >> >> " : "", (long long)(7 + 2 * i));
    OBJECT(7 + 2 * i);
    if (d->slotCount) { // plain text stays as it is
      an_buf page = {0}; // an_pdf_zip frees it
      if (end > from) an_put(&page, d->content->data + from, end - from);
      an_pdf_zip(&b, "", &page);
      continue;
    }
    PUT("<< /Length %lld >>\nstream\n", (long long)(end - from));
    if (end > from) an_put(&b, d->content->data + from, end - from);
    an_put_c(&b, "\nendstream\nendobj\n");
  }
  for (int f = 0; f < d->slotCount; f++) {
    if (an_pdf_put_font(d, f, &b, places, fonts + AN_PDF_FONT_PARTS * f)) continue;
    free(places), free(b.data);
    return an_fail_as("badInput", an_from_c("A font of this PDF is broken. Use another font"), (int)d->line), NULL;
  }
  int64_t xref = b.len;
  PUT("xref\n0 %lld\n0000000000 65535 f \n", (long long)count + 1);
  for (int64_t i = 1; i <= count; i++) PUT("%010lld 00000 n \n", (long long)places[i]);
  PUT("trailer\n<< /Size %lld /Root 1 0 R /Info 5 0 R >>\nstartxref\n%lld\n%%%%EOF\n", (long long)count + 1, (long long)xref);
#undef OBJECT
#undef PUT
  free(places);
  return an_buf_text(&b);
}

static void an_pdf_save(an_head *h, const an_str *path, int line) {
  an_str *data = an_pdf_bytes(h);
  if (!data) return;
  an_std_write(path, data, line);
  an_release(data);
}

#ifdef AN_WEB_H
// sendPdf(doc, name: "invoice.pdf") in an api
static void an_server_send_pdf(an_head *h, const an_str *name, int line) {
  (void)line;
  an_str *data = an_pdf_bytes(h), *normal = name ? NULL : an_from_c("document.pdf");
  if (data) {
    an_web_download_name(name ? name : normal);
    an_web_send_own(data, "application/pdf");
  }
  if (normal) an_release(normal);
}
#endif

#pragma GCC diagnostic pop
#endif
