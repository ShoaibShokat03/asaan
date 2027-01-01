// Excel files (.xlsx): excel.read, excel.from, excel.rows, excel.sheets, excel.write and excel.toBytes.
// Such a file is a ZIP file with XML in it. A formula is never worked out here: its last result is in the file.
#ifndef AN_EXCEL_H
#define AN_EXCEL_H
#include "xml.h"
#include <math.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_EXCEL_COLUMNS 16384 // the most that Excel has
#define AN_EXCEL_ROWS 1048576
#define AN_EXCEL_CELLS 5000000 // that are kept in memory
#define AN_EXCEL_1970 25569    // its days start at the end of 1899

typedef enum { AN_CELL_TEXT, AN_CELL_NUMBER, AN_CELL_BOOL, AN_CELL_WRONG } an_cell_kind; // WRONG: such as #DIV/0!
typedef struct { int column; an_cell_kind kind; bool date; an_str *text; } an_cell; // text: also of a number, as it is written

typedef struct {
  an_zip z;
  int64_t left; // bytes that may still be opened
  an_str **shared; // texts that more cells use
  int shared_count, style_count, row, count, room; // row: its number in Excel. count: of `cells`
  bool *dates; // for each style: is a number with it a date?
  bool from_1904; // the days of old Macs start later
  an_str *name, *sheet; // `sheet`: its XML
  an_xml x;
  an_cell *cells; // of this row, only those with something in it
} an_excel;

static bool an_excel_bad(an_std_error *e) { return an_std_fail(e, AN_STD_BAD_INPUT, "This Excel file is broken or not complete", NULL); }

static void an_excel_clear(an_excel *b) {
  for (int i = 0; i < b->count; i++) an_release(b->cells[i].text);
  b->count = 0;
}

static void an_excel_free(an_excel *b) {
  an_excel_clear(b);
  free(b->cells);
  for (int i = 0; i < b->shared_count; i++) an_release(b->shared[i]);
  free(b->shared);
  free(b->dates);
  if (b->name) an_release(b->name);
  if (b->sheet) an_release(b->sheet);
  an_zip_free(&b->z);
}

// ---------- The parts around a sheet ----------

static int64_t an_excel_number(const an_xml *x, const char *name, int64_t other) { // a whole number in an attribute
  an_str *s = an_xml_attribute(x, name);
  int64_t n = 0;
  if (!s) return other;
  for (int64_t i = 0; n >= 0 && i < s->len; i++) n = s->data[i] >= '0' && s->data[i] <= '9' && n < 100000000 ? n * 10 + s->data[i] - '0' : -1;
  an_release(s);
  return n;
}

static bool an_excel_ends(const an_str *s, const char *end) {
  int64_t n = (int64_t)strlen(end);
  return s && s->len >= n && !memcmp(s->data + s->len - n, end, (size_t)n);
}

// `target` is written from the folder xl, or with a / from the top.
static an_str *an_excel_part(an_excel *b, const char *target, int64_t len, an_std_error *e) {
  bool top = len && *target == '/';
  an_buf name = {0};
  an_put_c(&name, top ? "" : "xl/");
  an_put(&name, target + top, len - top);
  const an_zip_file *f = an_zip_find(&b->z, name.data, name.len);
  free(name.data);
  if (!f) return an_excel_bad(e), NULL;
  return an_zip_unpack(&b->z, f, &b->left, e);
}

// Adds the text of <t> parts to `text`, up to the end of the part that was opened last. What helps to pronounce it is left out.
static bool an_excel_text(an_xml *x, an_bytes *text) {
  int depth = x->depth, inside = 0;
  while (x->depth >= depth) {
    an_xml_kind k = an_xml_next(x);
    if (k == AN_XML_END || k == AN_XML_BROKEN) return false;
    if (k == AN_XML_OPEN && an_xml_is(x, "rPh")) { if (!an_xml_skip(x)) return false; }
    else if (k == AN_XML_OPEN && an_xml_is(x, "t")) inside = x->depth;
    else if (k == AN_XML_CLOSE && inside && x->depth < inside) inside = 0;
    else if (k == AN_XML_TEXT && inside && !an_xml_add(text, x->text, x->text_len, x->plain)) return false;
  }
  return true;
}

static bool an_excel_shared(an_excel *b, const an_str *xml, an_std_error *e) {
  an_xml x;
  an_xml_kind k;
  an_bytes text = {0};
  int room = 0;
  bool ok = true;
  an_xml_start(&x, xml);
  while (ok && (k = an_xml_next(&x)) != AN_XML_END) {
    ok = k != AN_XML_BROKEN;
    if (k != AN_XML_OPEN || !an_xml_is(&x, "si")) continue;
    if (b->shared_count == room) b->shared = an_grow(b->shared, (size_t)(room = room ? room * 2 : 256), sizeof *b->shared);
    ok = an_excel_text(&x, &text) && b->shared_count < AN_EXCEL_CELLS;
    if (ok) b->shared[b->shared_count++] = an_xml_taken(&text);
  }
  an_grow_free(&text);
  return ok || an_excel_bad(e);
}

// Is this a format for a date or a time, such as dd/mm/yyyy?
static bool an_excel_date_format(const an_str *s) {
  for (int64_t i = 0; i < s->len; i++) {
    char c = s->data[i], end = c == '"' ? '"' : c == '[' ? ']' : 0;
    if (c == '[' && i + 2 < s->len && strchr("hHmMsS", s->data[i + 1]) && (s->data[i + 2] == ']' || s->data[i + 2] == s->data[i + 1])) return true; // [h]:mm
    if (c == '\\' || c == '_' || c == '*') i++;
    else if (end) for (i++; i < s->len && s->data[i] != end;) i++;
    else if (c && strchr("yYmMdDhHsS", c)) return true;
  }
  return false;
}

static bool an_excel_styles(an_excel *b, const an_str *xml, an_std_error *e) {
  enum { OWN = 5000, MOST = 65536 };
  struct { int64_t id; bool date; } *own = an_get(OWN * sizeof *own);
  an_xml x;
  an_xml_kind k;
  int owns = 0, inside = 0;
  an_xml_start(&x, xml);
  b->dates = an_get(MOST);
  while ((k = an_xml_next(&x)) != AN_XML_END && k != AN_XML_BROKEN) {
    if (k == AN_XML_CLOSE && x.depth < inside) inside = 0;
    if (k != AN_XML_OPEN) continue;
    if (an_xml_is(&x, "cellXfs")) inside = x.depth;
    else if (an_xml_is(&x, "numFmt") && owns < OWN) {
      an_str *format = an_xml_attribute(&x, "formatCode");
      own[owns].id = an_excel_number(&x, "numFmtId", -1), own[owns++].date = format && an_excel_date_format(format);
      if (format) an_release(format);
    } else if (inside && an_xml_is(&x, "xf") && b->style_count < MOST) {
      int64_t id = an_excel_number(&x, "numFmtId", 0);
      bool date = (id >= 14 && id <= 22) || (id >= 27 && id <= 36) || (id >= 45 && id <= 47) || (id >= 50 && id <= 58);
      for (int i = 0; i < owns; i++) if (own[i].id == id) { date = own[i].date; break; }
      b->dates[b->style_count++] = date;
    }
  }
  free(own);
  return k == AN_XML_END || an_excel_bad(e);
}

// Reads xl/workbook.xml: which sheet is it, or the names of all sheets.
static bool an_excel_book(an_excel *b, const an_str *sheet, an_list *names, an_str **id, an_std_error *e) {
  an_str *xml = an_excel_part(b, "workbook.xml", 12, e);
  if (!xml) return false;
  an_xml x;
  an_xml_kind k;
  an_buf all = {0};
  bool ok = true;
  an_xml_start(&x, xml);
  while (ok && (k = an_xml_next(&x)) != AN_XML_END) {
    ok = k != AN_XML_BROKEN;
    if (k != AN_XML_OPEN) continue;
    if (an_xml_is(&x, "workbookPr")) {
      an_str *old = an_xml_attribute(&x, "date1904");
      b->from_1904 = old && old->len && (old->data[0] == '1' || old->data[0] == 't');
      if (old) an_release(old);
    }
    if (!an_xml_is(&x, "sheet")) continue;
    an_str *name = an_xml_attribute(&x, "name");
    if (!(ok = name != NULL)) break;
    if (names) {
      if (names->len == names->cap) names->data = an_grow(names->data, (size_t)(names->cap = names->cap * 2 + 8), sizeof name);
      ((an_str **)names->data)[names->len++] = name;
      continue;
    }
    if (!b->name && (!sheet->len || (name->len == sheet->len && !_strnicmp(name->data, sheet->data, (size_t)name->len)))) b->name = an_keep(name), *id = an_xml_attribute(&x, "id");
    if (all.len < 200) an_put_c(&all, all.len ? ", " : ""), an_put(&all, name->data, name->len);
    an_release(name);
  }
  an_release(xml);
  if (!ok) an_excel_bad(e);
  else if (!names && !*id) {
    an_str *have = an_new_text(all.len);
    if (all.len) memcpy(have->data, all.data, (size_t)all.len);
    ok = sheet->len ? an_std_fail(e, AN_STD_BAD_INPUT, "The Excel file has no sheet with that name. It has: %", have) : an_excel_bad(e);
    an_release(have);
  }
  free(all.data);
  return ok;
}

// Finds the sheet, and opens what is needed to read it. With `names`, only the names of all sheets are read.
static bool an_excel_open(an_excel *b, const an_str *data, const an_str *sheet, int64_t max, an_list *names, an_std_error *e) {
  *b = (an_excel){.left = max};
  if (!an_office_look(&b->z, data, "xl/workbook.xml", "This is not an Excel file (.xlsx)", "This is an old Excel file (.xls), or it has a password. Open it in Excel, and save it as .xlsx without a password", e)) return false;
  an_str *id = NULL, *links = NULL, *paths[3] = {0}; // the sheet, the shared texts and the styles
  if (!an_excel_book(b, sheet, names, &id, e)) { if (id) an_release(id); return false; }
  if (names) return true;
  bool ok = (links = an_excel_part(b, "_rels/workbook.xml.rels", 23, e)) != NULL;
  if (ok) {
    an_xml x;
    an_xml_kind k;
    an_xml_start(&x, links);
    while ((k = an_xml_next(&x)) != AN_XML_END && k != AN_XML_BROKEN) {
      if (k != AN_XML_OPEN || !an_xml_is(&x, "Relationship")) continue;
      an_str *own = an_xml_attribute(&x, "Id"), *type = an_xml_attribute(&x, "Type"), *path = an_xml_attribute(&x, "Target");
      int at = own && an_same(own, id) ? 0 : an_excel_ends(type, "/sharedStrings") ? 1 : an_excel_ends(type, "/styles") ? 2 : -1;
      if (at >= 0 && path && !paths[at]) paths[at] = an_keep(path);
      if (own) an_release(own);
      if (type) an_release(type);
      if (path) an_release(path);
    }
    ok = (k == AN_XML_END && paths[0]) || an_excel_bad(e);
  }
  for (int i = 2; ok && i >= 0; i--) {
    an_str *xml = paths[i] ? an_excel_part(b, paths[i]->data, paths[i]->len, e) : NULL;
    if (!paths[i]) continue;
    if (!i) b->sheet = xml, ok = xml != NULL;
    else {
      ok = xml && (i == 1 ? an_excel_shared(b, xml, e) : an_excel_styles(b, xml, e));
      if (xml) an_release(xml);
    }
  }
  an_release(id);
  if (links) an_release(links);
  for (int i = 0; i < 3; i++) if (paths[i]) an_release(paths[i]);
  if (ok) an_xml_start(&b->x, b->sheet);
  return ok;
}

// ---------- The rows of a sheet ----------

// The column of a place such as AB12, counted from 0. -1: wrong.
static int an_excel_column(const an_str *place) {
  int n = 0;
  for (int64_t i = 0; i < place->len && place->data[i] >= 'A' && place->data[i] <= 'Z' && n <= AN_EXCEL_COLUMNS; i++) n = n * 26 + place->data[i] - 'A' + 1;
  return n > AN_EXCEL_COLUMNS ? -1 : n - 1;
}

// Reads one <c>. A cell with nothing in it is not kept.
static bool an_excel_cell(an_excel *b, int *last) {
  an_xml *x = &b->x;
  an_str *place = an_xml_attribute(x, "r"), *type = an_xml_attribute(x, "t"), *text = NULL;
  int64_t style = an_excel_number(x, "s", 0);
  int column = place ? an_excel_column(place) : *last + 1, depth = x->depth;
  char kind = !type || !type->len ? 'n' : an_excel_ends(type, "str") ? 't' : type->data[0]; // n, s (shared), t (text), i (text in the sheet), b, e or d
  if (place) an_release(place);
  if (type) an_release(type);
  if (column <= *last || column >= AN_EXCEL_COLUMNS) return false;
  *last = column;
  an_bytes value = {0};
  bool ok = true;
  while (ok && x->depth >= depth) {
    an_xml_kind k = an_xml_next(x);
    ok = k != AN_XML_END && k != AN_XML_BROKEN;
    if (k != AN_XML_OPEN) continue;
    if (an_xml_is(x, "is")) ok = an_excel_text(x, &value);
    else if (!an_xml_is(x, "v")) ok = an_xml_skip(x); // such as the formula
    else for (int inside = x->depth; ok && x->depth >= inside;) {
      k = an_xml_next(x);
      ok = k == AN_XML_CLOSE || (k == AN_XML_TEXT && an_xml_add(&value, x->text, x->text_len, x->plain));
    }
  }
  if (value.failed) an_no_memory();
  if (ok && value.len && kind == 's') {
    int64_t at = 0;
    for (int64_t i = 0; at >= 0 && i < value.len; i++) at = value.data[i] >= '0' && value.data[i] <= '9' && at < 100000000 ? at * 10 + value.data[i] - '0' : -1;
    ok = at >= 0 && at < b->shared_count;
    if (ok && b->shared[at]->len) text = an_keep(b->shared[at]);
  } else if (ok && value.len) text = an_xml_taken(&value);
  an_grow_free(&value);
  if (!text) return ok;
  if (b->count == b->room) b->cells = an_grow(b->cells, (size_t)(b->room = b->room ? b->room * 2 : 16), sizeof *b->cells);
  b->cells[b->count++] = (an_cell){column, kind == 'n' ? AN_CELL_NUMBER : kind == 'b' ? AN_CELL_BOOL : kind == 'e' ? AN_CELL_WRONG : AN_CELL_TEXT, kind == 'n' && style >= 0 && style < b->style_count && b->dates[style], text};
  return true;
}

// The next row that has something in it. False at the end, and after an error: then `*bad`.
static bool an_excel_next(an_excel *b, bool *bad, an_std_error *e) {
  an_xml *x = &b->x;
  an_excel_clear(b);
  for (an_xml_kind k; (k = an_xml_next(x)) != AN_XML_END;) {
    if (k == AN_XML_BROKEN) return *bad = true, an_excel_bad(e);
    if (k != AN_XML_OPEN || !an_xml_is(x, "row")) continue;
    int64_t row = an_excel_number(x, "r", b->row + 1);
    int depth = x->depth, last = -1;
    if (row <= b->row || row > AN_EXCEL_ROWS) return *bad = true, an_excel_bad(e);
    b->row = (int)row;
    while (x->depth >= depth) {
      k = an_xml_next(x);
      if (k == AN_XML_END || k == AN_XML_BROKEN || (k == AN_XML_OPEN && !(an_xml_is(x, "c") ? an_excel_cell(b, &last) : an_xml_skip(x)))) return *bad = true, an_excel_bad(e);
    }
    if (b->count) return true;
  }
  return false;
}

// ---------- The value of a cell ----------

static bool an_excel_float(const an_str *text, double *out) {
  *out = an_parse_float(text, 0);
  if (!an_failure) return true;
  an_release(an_take_failure());
  return false;
}

static bool an_excel_time(const an_excel *b, const an_cell *c, int64_t *out) {
  double days;
  if (!c->date || !an_excel_float(c->text, &days)) return false;
  if (b->from_1904) days += 1462;
  else if (days < 60) days++; // Excel believes that 1900 had a 29 February
  if (days < 0 || days >= 2958466) return false; // the year 9999
  *out = (int64_t)floor(days * AN_TIME_DAY + 0.5) - (int64_t)AN_EXCEL_1970 * AN_TIME_DAY;
  return true;
}

// The text of a cell, as a person would write it.
static an_str *an_excel_shown(const an_excel *b, const an_cell *c) {
  int64_t t;
  double number;
  char out[64];
  if (c->kind == AN_CELL_BOOL) return an_text_bool(c->text->data[0] == '1' || c->text->data[0] == 't');
  if (c->kind != AN_CELL_NUMBER) return an_keep(c->text);
  if (an_excel_time(b, c, &t)) {
    an_time_write(t, out);
    if (t % AN_TIME_DAY == 0) out[10] = 0;
    return an_from_c(out);
  }
  if (an_looks_like_number(c->text, false, false) || !an_excel_float(c->text, &number)) return an_keep(c->text);
  snprintf(out, sizeof out, "%.15g", number); // Excel shows 0.3, but keeps 0.30000000000000004
  return strchr(out, 'e') ? an_text_float(number) : an_from_c(out);
}

static an_str *an_excel_trimmed(an_str *s) { // takes over `s`
  int64_t from = 0, to = s->len;
  while (from < to && strchr(" \t\r\n", s->data[from])) from++;
  while (to > from && strchr(" \t\r\n", s->data[to - 1])) to--;
  if (!from && to == s->len) return s;
  an_str *made = an_new_text(to - from);
  if (made->len) memcpy(made->data, s->data + from, (size_t)made->len);
  an_release(s);
  return made;
}

// Puts the cell in a field. NULL, or what it must be. `s` is what the cell shows.
static const char *an_excel_read_field(const an_excel *b, const an_cell *c, const an_type *t, an_str *s, void *place) {
  const char *wrong = NULL;
  double number;
  char out[64];
  void *inside = (void *)an_inside(t, place);
  switch (t->kind) {
    case AN_TEXT: *(an_str **)place = an_keep(s); return NULL;
    case AN_BOOL: {
      bool yes = s->len == 4 && !_strnicmp(s->data, "true", 4);
      if (!yes && !(s->len == 5 && !_strnicmp(s->data, "false", 5))) wrong = "true or false";
      *(bool *)inside = yes;
      break;
    }
    case AN_INT:
      if (c->date) return "a whole number";
      *(int64_t *)inside = an_parse_int(s, 0);
      if (an_failure) wrong = "a whole number";
      break;
    case AN_FLOAT:
      if (c->date || !an_excel_float(s, &number)) return "a number";
      *(double *)inside = number;
      break;
    case AN_DECIMAL:
      if (c->date) return "a number";
      *(an_dec *)inside = an_parse_dec(s, 0);
      if (!an_failure) break;
      an_release(an_take_failure()); // too many digits after the point, or such as 1e-7
      if (c->kind != AN_CELL_NUMBER || !an_excel_float(s, &number) || fabs(number) > 1e24) return "a number";
      snprintf(out, sizeof out, "%.12f", number);
      an_str *round = an_from_c(out);
      *(an_dec *)inside = an_parse_dec(round, 0);
      an_release(round);
      if (an_failure) wrong = "a number";
      break;
    case AN_TIME:
      if (!(c->kind == AN_CELL_NUMBER ? an_excel_time(b, c, inside) : an_time_read(s->data, s->len, inside))) return "a date";
      break;
    case AN_ENUM:
      for (int i = 0; i < t->field_count; i++) if (an_is_name(s, t->choices[i].name)) return *(void **)place = t->choices[i].only, NULL;
      return "one of the choices";
    default: return "something else";
  }
  if (an_failure) an_release(an_take_failure());
  if (!wrong && t->maybe) *(bool *)place = true;
  return wrong;
}

// "Unit price", "unit_price" and "unitPrice" are the same column.
static bool an_excel_same_name(const an_str *title, const char *name) {
  int64_t i = 0;
  for (;; i++, name++) {
    while (i < title->len && strchr(" _-.\r\n\t", title->data[i])) i++;
    while (*name == '_') name++;
    if (i == title->len || !*name) return i == title->len && !*name;
    char a = title->data[i], b = *name;
    if ((a >= 'A' && a <= 'Z' ? a + 32 : a) != (b >= 'A' && b <= 'Z' ? b + 32 : b)) return false;
  }
}

// ---------- Reading ----------

static bool an_excel_wrong(const an_excel *b, const char *field, const char *must, const an_str *is, int line) {
  an_buf m = {0};
  char start[64];
  snprintf(start, sizeof start, "Row %d of the sheet `", b->row);
  an_put_c(&m, start), an_put(&m, b->name->data, b->name->len), an_put_c(&m, "`: `"), an_put_c(&m, field);
  if (!is) an_put_c(&m, "` is empty");
  else {
    int64_t n = is->len > 60 ? 60 : is->len;
    while (n && !an_utf8_ok(is->data, n)) n--;
    an_put_c(&m, !strncmp(must, "must ", 5) || !strncmp(must, "is ", 3) ? "` " : "` must be "), an_put_c(&m, must), an_put_c(&m, ", but it is `"), an_put(&m, is->data, n), an_put_c(&m, "`");
  }
  an_fail_as("badInput", an_buf_text(&m), line);
  return false;
}

static void *an_excel_object(const an_excel *b, const an_type *t, const int *columns, const int *where, int line) {
  void *object = an_new(t, an_object_size(t));
  for (int i = 0; i < t->field_count; i++) {
    const an_field *f = &t->fields[i];
    void *place = (char *)object + f->offset;
    const an_cell *c = columns[i] >= 0 && where[columns[i]] ? &b->cells[where[columns[i]] - 1] : NULL;
    an_str *s = c ? an_excel_shown(b, c) : NULL;
    if (s && f->type->kind != AN_TEXT) s = an_excel_trimmed(s);
    const char *must = s && s->len ? c->kind == AN_CELL_WRONG ? "a value" : an_excel_read_field(b, c, f->type, s, place) : NULL;
    char rule[160];
    if (!must && s && s->len && !an_rules_ok(f->type->rules, f->type, place, rule, sizeof rule)) must = rule; // type Percent = int max 100
    bool ok = !must || an_excel_wrong(b, f->name, must, s, line);
    if ((!s || !s->len) && !(t->missing && t->missing(object, i)) && !f->type->maybe) { // an empty cell
      if (columns[i] < 0) {
        an_str *name = an_from_c(f->name);
        an_std_error e;
        an_std_fail(&e, AN_STD_BAD_INPUT, "The Excel file has no column `%`. The first row must have the names of the columns", name);
        an_release(name);
        an_std_failed(&e, line);
        ok = false;
      } else if (f->type->kind == AN_TEXT) {
        *(an_str **)place = an_new_text(0);
        if (!an_rules_ok(f->type->rules, f->type, place, rule, sizeof rule)) ok = an_excel_wrong(b, f->name, NULL, NULL, line);
      } else ok = an_excel_wrong(b, f->name, NULL, NULL, line);
    }
    if (s) an_release(s);
    if (!ok) return an_drop(object), NULL;
  }
  return object;
}

// type: a list of a class. The first row has the names of the fields.
static an_list *an_excel_from(const an_type *type, const an_str *data, const an_str *sheet, const an_str *max, int line) {
  an_std_error e;
  an_excel b;
  const an_type *t = type->item;
  bool bad = !an_excel_open(&b, data, sheet, an_size_of_text(max, line), NULL, &e);
  an_list *list = an_new_list(type, 0);
  int *columns = an_get((size_t)(t->field_count + 1) * sizeof *columns), *where = an_get(AN_EXCEL_COLUMNS * sizeof *where); // where: the place in `cells` of each column, + 1
  for (int i = 0; i < t->field_count; i++) columns[i] = -1;
  if (!bad && an_excel_next(&b, &bad, &e))
    for (int k = 0; !bad && k < b.count; k++) {
      an_str *title = an_excel_shown(&b, &b.cells[k]);
      for (int i = 0; !bad && i < t->field_count; i++) {
        if (t->fields[i].is_private || !an_excel_same_name(title, t->fields[i].name)) continue;
        if (columns[i] >= 0) bad = !an_std_fail(&e, AN_STD_BAD_INPUT, "The Excel file has two columns with the name `%`", title);
        columns[i] = b.cells[k].column;
      }
      an_release(title);
    }
  while (!bad && !an_failure && an_excel_next(&b, &bad, &e)) {
    for (int k = 0; k < b.count; k++) where[b.cells[k].column] = k + 1;
    void *object = an_excel_object(&b, t, columns, where, line);
    for (int k = 0; k < b.count; k++) where[b.cells[k].column] = 0;
    if (!object) break;
    if (list->len == list->cap) list->data = an_grow(list->data, (size_t)(list->cap = list->cap * 2 + 16), sizeof object);
    ((void **)list->data)[list->len++] = object;
  }
  free(columns);
  free(where);
  an_excel_free(&b);
  if (bad) an_std_failed(&e, line);
  if (!an_failure) return list;
  an_drop(list);
  return NULL;
}

static an_list *an_excel_read(const an_type *type, const an_str *path, const an_str *sheet, const an_str *max, int line) {
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return NULL;
  an_list *list = an_excel_from(type, data, sheet, max, line);
  an_release(data);
  return list;
}

static an_list *an_excel_sheets(const an_type *type, const an_str *path, int line) {
  an_std_error e;
  an_excel b;
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return NULL;
  an_list *names = an_new_list(type, 0);
  bool ok = an_excel_open(&b, data, NULL, 100 << 20, names, &e);
  an_excel_free(&b);
  an_release(data);
  if (ok) return names;
  an_drop(names);
  an_std_failed(&e, line);
  return NULL;
}

// All rows as text, without the empty ones.
static an_list *an_excel_rows(const an_type *type, const an_str *path, const an_str *sheet, const an_str *max, int line) {
  an_std_error e;
  an_excel b;
  int64_t most = an_size_of_text(max, line), cells = 0;
  an_str *data = an_std_read_bytes(path, line);
  if (!data) return NULL;
  bool bad = !an_excel_open(&b, data, sheet, most, NULL, &e);
  an_list *rows = an_new_list(type, 0);
  while (!bad && an_excel_next(&b, &bad, &e)) {
    int wide = b.cells[b.count - 1].column + 1;
    if ((cells += wide) > AN_EXCEL_CELLS) { bad = !an_std_fail(&e, AN_STD_BAD_INPUT, "This Excel file has too many cells. The limit is 5 million", NULL); break; }
    an_list *row = an_new_list(type->item, wide);
    for (int k = 0; row->len < wide; row->len++) ((an_str **)row->data)[row->len] = b.cells[k].column == row->len ? an_excel_shown(&b, &b.cells[k++]) : an_new_text(0);
    if (rows->len == rows->cap) rows->data = an_grow(rows->data, (size_t)(rows->cap = rows->cap * 2 + 16), sizeof row);
    ((an_list **)rows->data)[rows->len++] = row;
  }
  an_excel_free(&b);
  an_release(data);
  if (!bad) return rows;
  an_drop(rows);
  an_std_failed(&e, line);
  return NULL;
}

// ---------- Writing ----------

typedef struct { const char *name; const an_type *type; const an_list *rows; } an_excel_sheet; // type: a list of a class, or of lists

// "unitPrice" becomes "Unit price", and "userID" becomes "User ID".
static an_str *an_excel_title(const char *name) {
  an_buf b = {0};
  for (const char *p = name; *p; p++) {
    char c = *p;
    bool big = c >= 'A' && c <= 'Z', after = p > name && !(p[-1] >= 'A' && p[-1] <= 'Z') && p[-1] != '_';
    if (c == '_') c = ' ';
    if (big && after) an_put_c(&b, " ");
    if (big && after && !(p[1] >= 'A' && p[1] <= 'Z')) c += 32;
    if (p == name && c >= 'a' && c <= 'z') c -= 32;
    an_put(&b, &c, 1);
  }
  return an_buf_text(&b);
}

static void an_excel_place(int column, int64_t row, char out[32]) {
  char letters[8], *p = letters + 7;
  *p = 0;
  for (int n = column + 1; n; n = (n - 1) / 26) *--p = (char)('A' + (n - 1) % 26);
  snprintf(out, 32, "%s%lld", p, (long long)row);
}

// The styles in the file: 1 is bold, 2 a date, 3 a date with a time, and 4 a number for money.
static bool an_excel_put(an_bytes *b, int *wide, int column, int64_t row, const an_type *t, const void *place, bool bold) {
  char at[32], out[160];
  const char *number = NULL;
  an_str *text = NULL;
  int style = bold;
  int64_t shown = 0;
  if (an_is_null(t, place)) return true;
  place = an_inside(t, place);
  an_excel_place(column, row, at);
  switch (t->kind) {
    case AN_BOOL: snprintf(out, sizeof out, "<c r=\"%s\" t=\"b\"><v>%d</v></c>", at, *(const bool *)place), an_xml_put_c(b, out); break;
    case AN_TEXT: text = an_keep(*(an_str *const *)place); break;
    case AN_ENUM: text = an_from_c(t->choices[(*(const an_enum *const *)place)->choice].name); break;
    case AN_INT: text = an_text_int(*(const int64_t *)place), number = ""; break;
    case AN_FLOAT: text = an_text_float(*(const double *)place), number = ""; break;
    case AN_DECIMAL: text = an_text_dec(*(const an_dec *)place), number = "", style = 4; break;
    case AN_TIME: {
      int64_t ms = *(const int64_t *)place;
      double days = (double)(ms + (int64_t)AN_EXCEL_1970 * AN_TIME_DAY) / AN_TIME_DAY;
      style = ms % AN_TIME_DAY ? 3 : 2, shown = style == 2 ? 10 : 16;
      if (days >= 61) snprintf(out, sizeof out, "<c r=\"%s\" s=\"%d\"><v>%.15g</v></c>", at, style, days), an_xml_put_c(b, out);
      else an_time_write(ms, out), text = an_from_c(out), style = 0; // Excel has no dates before 1900
      break;
    }
    default: return false;
  }
  if (text) {
    int digits = 0;
    for (int64_t i = 0; i < text->len; i++) shown += ((unsigned char)text->data[i] & 0xC0) != 0x80, digits += text->data[i] >= '0' && text->data[i] <= '9';
    if (shown > 32767) return an_release(text), false;
    if (number && t->kind != AN_FLOAT && digits > 15) number = NULL, style = bold; // Excel would change the last digits
    snprintf(out, sizeof out, number ? "<c r=\"%s\" s=\"%d\"><v>" : "<c r=\"%s\" s=\"%d\" t=\"inlineStr\"><is><t xml:space=\"preserve\">", at, style);
    an_xml_put_c(b, out);
    an_xml_put(b, text->data, text->len);
    an_xml_put_c(b, number ? "</v></c>" : "</t></is></c>");
    an_release(text);
  }
  if (shown > wide[column]) wide[column] = shown > 60 ? 60 : (int)shown;
  return true;
}

static const char an_excel_one_type[] = "<Override PartName=\"/xl/worksheets/sheet%d.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
#define AN_XML_HEAD "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
#define AN_XML_SHEET "http://schemas.openxmlformats.org/spreadsheetml/2006/main"
#define AN_XML_LINKS "http://schemas.openxmlformats.org/officeDocument/2006/relationships"

static void an_excel_file(an_zip_out *o, const char *name, an_bytes *b, bool wait) {
  if (b->failed) an_no_memory();
  an_str *s = an_from_c(name);
  an_zip_add(o, s, b->data, b->len, wait);
  an_release(s);
  an_grow_free(b);
}

// NULL, or why it does not fit in Excel.
static const char *an_excel_put_sheet(an_bytes *out, const an_excel_sheet *s, const an_list *widths) {
  static const an_type text = {.name = "string", .kind = AN_TEXT, .size = sizeof(an_str *)};
  const an_type *t = s->type->item;
  an_bytes b = {0};
  const char *wrong = s->rows->len >= AN_EXCEL_ROWS ? "One sheet can have at most 1048575 rows" : NULL;
  int *wide = an_get(AN_EXCEL_COLUMNS * sizeof *wide), most = 0;
  char part[128];
  for (int64_t r = t->kind == AN_LIST ? 0 : -1, row = 1; !wrong && r < s->rows->len; r++, row++) {
    const char *item = r < 0 ? NULL : ((char *const *)s->rows->data)[r];
    const an_list *cells = t->kind == AN_LIST ? (const an_list *)item : NULL;
    int64_t count = cells ? cells->len : t->field_count, column = 0;
    snprintf(part, sizeof part, "<row r=\"%lld\">", (long long)row);
    an_xml_put_c(&b, part);
    for (int64_t i = 0; !wrong && i < count; i++) {
      bool ok = true;
      if (column >= AN_EXCEL_COLUMNS) wrong = "One sheet can have at most 16384 columns";
      else if (cells) ok = an_excel_put(&b, wide, (int)column++, row, t->item, cells->data + (size_t)i * t->item->size, row == 1);
      else if (!t->fields[i].is_private) {
        an_str *title = item ? NULL : an_excel_title(t->fields[i].name);
        ok = title ? an_excel_put(&b, wide, (int)column++, row, &text, &title, true) : an_excel_put(&b, wide, (int)column++, row, t->fields[i].type, item + t->fields[i].offset, false);
        if (title) an_release(title);
      }
      if (!ok) wrong = "A text is too long for one cell of Excel. The limit is 32767 letters";
    }
    if (column > most) most = (int)column;
    an_xml_put_c(&b, "</row>");
  }
  an_xml_put_c(out, AN_XML_HEAD "<worksheet xmlns=\"" AN_XML_SHEET "\">");
  if (most) an_xml_put_c(out, "<cols>");
  for (int i = 0; i < most; i++) {
    int64_t own = widths && i < widths->len ? ((const int64_t *)widths->data)[i] : 0; // widths: [8, 30]. 0: as wide as the longest text
    if (own < 0 || own > 255) wrong = "The width of a column is a number from 0 to 255";
    snprintf(part, sizeof part, "<col min=\"%d\" max=\"%d\" width=\"%d\" customWidth=\"1\"/>", i + 1, i + 1, own > 0 && own < 256 ? (int)own : (wide[i] < 6 ? 6 : wide[i]) + 3);
    an_xml_put_c(out, part);
  }
  an_xml_put_c(out, most ? "</cols><sheetData>" : "<sheetData>");
  if (b.len) an_grow_add(out, b.data, b.len);
  an_xml_put_c(out, "</sheetData></worksheet>");
  if (b.failed) an_no_memory();
  an_grow_free(&b);
  free(wide);
  return wrong;
}

static an_str *an_excel_make(const an_excel_sheet *sheets, int count, const an_list *widths, bool wait, int line) {
  static const char styles[] = AN_XML_HEAD "<styleSheet xmlns=\"" AN_XML_SHEET "\"><numFmts count=\"3\"><numFmt numFmtId=\"164\" formatCode=\"yyyy\\-mm\\-dd\"/><numFmt numFmtId=\"165\" formatCode=\"yyyy\\-mm\\-dd\\ hh:mm\"/>"
    "<numFmt numFmtId=\"166\" formatCode=\"#,##0.00##########\"/></numFmts><fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font><font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts>"
    "<fills count=\"2\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill></fills><borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
    "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs><cellXfs count=\"5\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\"/>"
    "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyFont=\"1\"/><xf numFmtId=\"164\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/>"
    "<xf numFmtId=\"165\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/><xf numFmtId=\"166\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"/></cellXfs>"
    "<cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>";
  an_zip_out o = {0};
  an_bytes types = {0}, top = {0}, book = {0}, links = {0}, look = {0};
  char part[400];
  const char *wrong = NULL;
  an_xml_put_c(&types, AN_XML_HEAD "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/>"
    "<Default Extension=\"xml\" ContentType=\"application/xml\"/><Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
    "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>");
  an_xml_put_c(&top, AN_XML_HEAD "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"" AN_XML_LINKS "/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>");
  an_xml_put_c(&book, AN_XML_HEAD "<workbook xmlns=\"" AN_XML_SHEET "\" xmlns:r=\"" AN_XML_LINKS "\"><sheets>");
  an_xml_put_c(&links, AN_XML_HEAD "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId0\" Type=\"" AN_XML_LINKS "/styles\" Target=\"styles.xml\"/>");
  an_xml_put_c(&look, styles);
  for (int i = 1; i <= count; i++) {
    snprintf(part, sizeof part, an_excel_one_type, i), an_xml_put_c(&types, part);
    snprintf(part, sizeof part, "<sheet name=\"%.31s\" sheetId=\"%d\" r:id=\"rId%d\"/>", sheets[i - 1].name, i, i), an_xml_put_c(&book, part);
    snprintf(part, sizeof part, "<Relationship Id=\"rId%d\" Type=\"" AN_XML_LINKS "/worksheet\" Target=\"worksheets/sheet%d.xml\"/>", i, i), an_xml_put_c(&links, part);
  }
  an_xml_put_c(&types, "</Types>"), an_xml_put_c(&book, "</sheets></workbook>"), an_xml_put_c(&links, "</Relationships>");
  an_excel_file(&o, "[Content_Types].xml", &types, wait);
  an_excel_file(&o, "_rels/.rels", &top, wait);
  an_excel_file(&o, "xl/workbook.xml", &book, wait);
  an_excel_file(&o, "xl/_rels/workbook.xml.rels", &links, wait);
  an_excel_file(&o, "xl/styles.xml", &look, wait);
  for (int i = 1; !wrong && i <= count; i++) {
    an_bytes sheet = {0};
    wrong = an_excel_put_sheet(&sheet, &sheets[i - 1], widths);
    if (!wrong && sheet.len > AN_EXPAND_MOST) wrong = "This is too much for one Excel file";
    snprintf(part, sizeof part, "xl/worksheets/sheet%d.xml", i);
    if (!wrong) an_excel_file(&o, part, &sheet, wait);
    else an_grow_free(&sheet);
  }
  if (!wrong) return an_zip_end(&o);
  an_zip_drop(&o);
  an_fail_as("badInput", an_from_c(wrong), line);
  return NULL;
}

static void an_excel_write(const an_str *path, const an_excel_sheet *sheets, int count, const an_list *widths, int line) {
  an_str *made = an_excel_make(sheets, count, widths, true, line);
  if (!made) return;
  an_std_save(AN_FILE_WRITE, path, made, line);
  an_release(made);
}

#pragma GCC diagnostic pop
#endif
