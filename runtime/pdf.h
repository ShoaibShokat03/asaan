// Pdf("title"): simple PDF files of A4 pages, with the fonts Helvetica and Helvetica-Bold that every PDF reader has.
// All pages are written one after the other into `content`; `starts` keeps where each page begins. The first problem,
// such as a letter that these fonts do not have, is kept in the document. save, toBytes and sendPdf then fail with it.
#ifndef AN_PDF_H
#define AN_PDF_H
#include "std.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { // the same as the class in src/pdf_check.h
  an_head head;
  an_str *title, *content, *starts, *problem; // content and starts are longer than what is used
  int64_t used, pages, line;                  // `line`: where the problem is
  double y;                                   // how far down the page is filled, from the top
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

static an_head *an_pdf_new(const an_type *type, an_str *title, int line) {
  an_pdf *d = an_new(type, sizeof *d);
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

// The text in WinAnsiEncoding. Gives false, and keeps the problem, for a letter that is not in it.
static bool an_pdf_letters(an_pdf *d, const an_str *s, an_buf *to, int line) {
  for (int64_t i = 0; i < s->len && !d->problem;) {
    int64_t from = i;
    unsigned c = an_pdf_letter(s, &i);
    if (c == '\r') continue;
    if (c == '\t') { an_put(to, "    ", 4); continue; }
    char code = (char)an_pdf_code(c), message[250];
    if (code) { an_put(to, &code, 1); continue; }
    bool shown = c >= 160;
    snprintf(message, sizeof message, "A PDF cannot show the letter %s%.*s%s(U+%04X) yet. It can show English and the other letters of Western Europe",
             shown ? "`" : "", shown ? (int)(i - from) : 0, s->data + from, shown ? "` " : "", c);
    an_pdf_problem(d, line, message);
  }
  return !d->problem;
}

static double an_pdf_wide(const char *s, int64_t len, double size, bool bold) {
  int64_t sum = 0;
  for (int64_t i = 0; i < len; i++) sum += (unsigned char)s[i] < 32 ? 0 : an_pdf_widths[bold][(unsigned char)s[i] - 32];
  return (double)sum * size / 1000;
}

typedef struct { int64_t from, len; } an_pdf_line;
typedef struct { an_buf text; an_pdf_line *lines; int64_t count, cap; } an_pdf_text;

static void an_pdf_add_line(an_pdf_text *t, int64_t from, int64_t end) {
  while (end > from && t->text.data[end - 1] == ' ') end--;
  if (t->count == t->cap) t->cap = t->cap * 2 + 4, t->lines = an_grow(t->lines, (size_t)t->cap, sizeof *t->lines);
  t->lines[t->count++] = (an_pdf_line){from, end - from};
}

// Cuts the text into lines of at most `width`: at a space, or inside a word that is too long for one line.
static void an_pdf_wrap(an_pdf_text *t, double width, double size, bool bold) {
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

static void an_pdf_text_free(an_pdf_text *t) { free(t->text.data), free(t->lines); }

// One line of text. `down` is where the letters stand, from the top of the page.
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
  if (an_pdf_letters(d, s, &t.text, line)) {
    an_pdf_wrap(&t, AN_PDF_INSIDE, size, bold);
    for (int64_t i = 0; i < t.count && an_pdf_fits(d, size * 1.4, line); i++) {
      const char *from = t.text.data + t.lines[i].from;
      double left = AN_PDF_INSIDE - an_pdf_wide(from, t.lines[i].len, size, bold);
      an_pdf_show(d, from, t.lines[i].len, AN_PDF_MARGIN + left * side / 2, d->y + size, size, bold);
      d->y += size * 1.4;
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

typedef struct { an_pdf_text *cells; int64_t lines; } an_pdf_row;

static an_pdf_row an_pdf_row_of(an_pdf *d, const an_list *cells, const double *widths, bool bold, int line) {
  an_pdf_row r = {an_get(sizeof *r.cells * (size_t)cells->len), 1};
  for (int64_t c = 0; c < cells->len && an_pdf_letters(d, ((an_str *const *)cells->data)[c], &r.cells[c].text, line); c++) {
    an_pdf_wrap(&r.cells[c], widths[c] - 2 * AN_PDF_PAD, AN_PDF_CELL, bold);
    if (r.cells[c].count > r.lines) r.lines = r.cells[c].count;
  }
  return r;
}

static void an_pdf_row_free(an_pdf_row *r, int64_t columns) {
  for (int64_t c = 0; c < columns; c++) an_pdf_text_free(&r->cells[c]);
  free(r->cells);
}

#define AN_PDF_STEP (AN_PDF_CELL * 1.35)
static double an_pdf_row_height(int64_t lines) { return (double)lines * AN_PDF_STEP + 2 * AN_PDF_PAD; }

// The lines from..from + lines of a row, with a box around each cell.
static void an_pdf_row_show(an_pdf *d, const an_pdf_row *r, int64_t from, int64_t lines, const double *widths, int64_t columns, bool bold) {
  double height = an_pdf_row_height(lines), x = AN_PDF_MARGIN;
  if (bold) {
    char b[120];
    an_pdf_put(d, b, snprintf(b, sizeof b, "0.93 g %.2f %.2f %.2f %.2f re f 0 g\n", x, AN_PDF_HEIGHT - d->y - height, AN_PDF_INSIDE, height));
  }
  for (int64_t c = 0; c < columns; c++) {
    const an_pdf_text *t = &r->cells[c];
    for (int64_t i = from; i < from + lines && i < t->count; i++)
      an_pdf_show(d, t->text.data + t->lines[i].from, t->lines[i].len, x + AN_PDF_PAD, d->y + AN_PDF_PAD + (double)(i - from) * AN_PDF_STEP + AN_PDF_CELL, AN_PDF_CELL, bold);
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
    an_buf b = {0};
    if (!an_pdf_letters(d, ((an_str *const *)cells->data)[c], &b, line)) { free(b.data); return; }
    for (int64_t from = 0, i = 0; i <= b.len; i++) {
      if (i < b.len && b.data[i] != '\n') continue;
      double wide = i > from ? an_pdf_wide(b.data + from, i - from, AN_PDF_CELL, bold) + 2 * AN_PDF_PAD + 0.01 : 0;
      if (wide > widths[c]) widths[c] = wide;
      from = i + 1;
    }
    free(b.data);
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

  an_pdf_row top = an_pdf_row_of(d, header, widths, true, line);
  double full = AN_PDF_BOTTOM - AN_PDF_MARGIN, top_height = an_pdf_row_height(top.lines);
  bool again = top_height < full / 2; // a very high header is not repeated
  if (top_height > full) an_pdf_problem(d, line, "The header of this table is higher than a page. Use shorter names for the columns");
  else if (an_pdf_fits(d, top_height + (again && rows->len ? an_pdf_row_height(1) : 0), line)) an_pdf_row_show(d, &top, 0, top.lines, widths, columns, true);
  for (int64_t r = 0; r < rows->len && !d->problem; r++) {
    an_pdf_row row = an_pdf_row_of(d, list[r], widths, false, line);
    double whole = full - (again ? top_height : 0);
    for (int64_t from = 0; from < row.lines && !d->problem;) {
      int64_t lines = row.lines - from, room = (int64_t)((AN_PDF_BOTTOM - d->y - 2 * AN_PDF_PAD) / AN_PDF_STEP + 0.001);
      if (lines > room && (room < 1 || (!from && an_pdf_row_height(lines) <= whole))) { // to the next page
        if (an_pdf_page(d, line) && again) an_pdf_row_show(d, &top, 0, top.lines, widths, columns, true);
        continue;
      }
      if (lines > room) lines = room; // a row that is higher than a page
      an_pdf_row_show(d, &row, from, lines, widths, columns, false);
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
  int64_t count = 5 + 2 * d->pages, *places = an_get(sizeof *places * (size_t)(count + 1));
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
    PUT("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 %.2f %.2f] /Resources << /Font << /F1 3 0 R /F2 4 0 R >> >> /Contents %lld 0 R >>\nendobj\n", AN_PDF_WIDTH, AN_PDF_HEIGHT, (long long)(7 + 2 * i));
    OBJECT(7 + 2 * i);
    PUT("<< /Length %lld >>\nstream\n", (long long)(end - from));
    if (end > from) an_put(&b, d->content->data + from, end - from);
    an_put_c(&b, "\nendstream\nendobj\n");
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
