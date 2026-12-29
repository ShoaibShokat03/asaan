// Word files (.docx): word.read gives the text, and word.fill puts values in the place of {name}.
#ifndef AN_WORD_H
#define AN_WORD_H
#include "xml.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static bool an_word_bad(an_std_error *e) { return an_std_fail(e, AN_STD_BAD_INPUT, "This Word file is broken or not complete", NULL); }

static an_str *an_word_open(const an_str *path, an_zip *z, int line) { // NULL after an error
  an_std_error e;
  an_str *data = an_std_read_bytes(path, line);
  if (!data || an_office_look(z, data, "word/document.xml", "This is not a Word file (.docx)", "This is an old Word file (.doc), or it has a password. Open it in Word, and save it as .docx without a password", &e)) return data;
  an_release(data);
  an_std_failed(&e, line);
  return NULL;
}

// ---------- Reading ----------

// Each paragraph becomes a line. In a table, each row becomes a line, with a tab between its cells.
static bool an_word_text(const an_str *xml, an_bytes *out) {
  an_xml x;
  an_xml_kind k;
  int inside = 0;
  an_xml_start(&x, xml);
  while ((k = an_xml_next(&x)) != AN_XML_END) {
    if (k == AN_XML_BROKEN) return false;
    if (k == AN_XML_TEXT) { if (inside && !an_xml_add(out, x.text, x.text_len, x.plain)) return false; }
    else if (k == AN_XML_OPEN) {
      if (an_xml_is(&x, "pPr") || an_xml_is(&x, "Fallback")) { if (!an_xml_skip(&x)) return false; } // Fallback: the same again, for old programs
      else if (an_xml_is(&x, "t")) inside = x.depth;
      else if (an_xml_is(&x, "tab")) an_xml_put_c(out, "\t");
      else if (an_xml_is(&x, "br") || an_xml_is(&x, "cr")) an_xml_put_c(out, "\n");
    } else {
      if (inside && x.depth < inside) inside = 0;
      bool line = out->len && !out->failed && out->data[out->len - 1] == '\n', tab = out->len && !out->failed && out->data[out->len - 1] == '\t';
      if (an_xml_is(&x, "p")) an_xml_put_c(out, "\n");
      else if (an_xml_is(&x, "tc")) { if (line) out->data[out->len - 1] = '\t'; }
      else if (an_xml_is(&x, "tr") && tab) out->data[out->len - 1] = '\n';
    }
  }
  return true;
}

static an_str *an_word_read(const an_str *path, const an_str *max, int line) {
  an_std_error e;
  an_zip z;
  int64_t left = an_size_of_text(max, line);
  an_str *data = an_word_open(path, &z, line);
  if (!data) return NULL;
  an_str *xml = an_zip_unpack(&z, an_zip_find(&z, "word/document.xml", 17), &left, &e), *text = NULL;
  an_bytes out = {0};
  if (xml && !an_word_text(xml, &out)) an_word_bad(&e);
  else if (xml) {
    while (!out.failed && out.len && out.data[out.len - 1] == '\n') out.len--;
    text = an_xml_taken(&out);
  }
  an_grow_free(&out);
  if (xml) an_release(xml);
  an_zip_free(&z);
  an_release(data);
  if (!text) an_std_failed(&e, line);
  return text;
}

// ---------- Filling in ----------

// Word often cuts one word into more pieces, such as `{na` and `me}`. So the pieces of a paragraph are looked at together.
typedef struct { const char *start, *end, *name; int64_t name_len, from, to; } an_word_piece; // in the XML, and in the text of the paragraph
typedef struct { int64_t from, to; const an_str *value; } an_word_place;
typedef struct {
  const an_map *values;
  const char *copied; // up to here, the XML is in `out`
  an_bytes out, text;
  an_word_piece *pieces;
  an_word_place *places;
  int count, room, place_count, place_room;
} an_word_filler;

static bool an_word_places(an_word_filler *w, an_std_error *e) {
  const char *s = w->text.data;
  w->place_count = 0;
  for (int64_t i = 0, to; i < w->text.len; i++) {
    if (s[i] != '{') continue;
    bool plain = true;
    for (to = i + 1; to < w->text.len && to - i <= 100 && s[to] != '}' && s[to] != '{'; to++) plain &= s[to] == '_' || an_hex_digit(s[to]) >= 0 || (s[to] >= 'a' && s[to] <= 'z') || (s[to] >= 'A' && s[to] <= 'Z');
    if (to == w->text.len || s[to] != '}' || to == i + 1) continue;
    an_str *name = an_new_text(to - i - 1);
    memcpy(name->data, s + i + 1, (size_t)name->len);
    an_str *const *value = an_map_get(w->values, (an_key){.s = name});
    if (!value && plain) an_std_fail(e, AN_STD_BAD_INPUT, "The Word file has {%}, but there is no value with this name", name);
    an_release(name);
    if (!value && plain) return false;
    if (!value) continue; // just text in brackets
    if (w->place_count == w->place_room) w->places = an_grow(w->places, (size_t)(w->place_room = w->place_room * 2 + 16), sizeof *w->places);
    w->places[w->place_count++] = (an_word_place){i, to + 1, *value};
    i = to;
  }
  return true;
}

static void an_word_put_value(an_word_filler *w, const an_word_piece *p, const an_str *value) {
  bool word = p->name_len == 3 && !memcmp(p->name, "w:t", 3);
  for (int64_t i = 0, from = 0; i <= value->len; i++) {
    if (i < value->len && value->data[i] != '\n') continue;
    an_xml_put(&w->out, value->data + from, i - from);
    if (i < value->len) an_xml_put_c(&w->out, word ? "</w:t><w:br/><w:t xml:space=\"preserve\">" : " ");
    from = i + 1;
  }
}

static bool an_word_flush(an_word_filler *w, an_std_error *e) { // the paragraph ends
  if (w->text.failed) an_no_memory();
  if (!an_word_places(w, e)) return false;
  for (int i = 0, k = 0; w->place_count && i < w->count; i++) {
    const an_word_piece *p = &w->pieces[i];
    while (k < w->place_count && w->places[k].to <= p->from) k++;
    if (k == w->place_count) break;
    if (w->places[k].from >= p->to) continue; // nothing in this piece
    an_grow_add(&w->out, w->copied, p->start - w->copied);
    an_xml_put_c(&w->out, "<"), an_grow_add(&w->out, p->name, p->name_len);
    an_xml_put_c(&w->out, p->name_len == 3 && !memcmp(p->name, "w:t", 3) ? " xml:space=\"preserve\">" : ">");
    int64_t at = p->from;
    for (int m = k; at < p->to; m++) {
      const an_word_place *next = m < w->place_count && w->places[m].from < p->to ? &w->places[m] : NULL;
      int64_t stop = next ? next->from : p->to;
      if (stop > at) an_xml_put(&w->out, w->text.data + at, stop - at);
      if (!next) break;
      if (next->from >= p->from) an_word_put_value(w, p, next->value);
      at = next->to;
    }
    an_xml_put_c(&w->out, "</"), an_grow_add(&w->out, p->name, p->name_len), an_xml_put_c(&w->out, ">");
    w->copied = p->end;
  }
  w->count = 0, w->text.len = 0;
  return true;
}

static bool an_word_fill_part(an_word_filler *w, const an_str *xml, an_std_error *e) {
  an_xml x;
  an_xml_kind k;
  int inside = 0;
  an_word_piece now = {0};
  w->copied = xml->data, w->out.len = w->text.len = 0, w->count = 0;
  an_xml_start(&x, xml);
  while ((k = an_xml_next(&x)) != AN_XML_END) {
    if (k == AN_XML_BROKEN) return an_word_bad(e);
    if (k == AN_XML_TEXT) { if (inside && !an_xml_add(&w->text, x.text, x.text_len, x.plain)) return an_word_bad(e); }
    else if (k == AN_XML_OPEN) {
      if (an_xml_is(&x, "p") && !an_word_flush(w, e)) return false;
      if (inside || !an_xml_is(&x, "t")) continue;
      now = (an_word_piece){.start = x.start, .name = x.name, .name_len = x.name_len, .from = w->text.len};
      inside = x.depth;
    } else {
      if (inside && x.depth < inside) {
        inside = 0;
        now.end = x.at, now.to = w->text.len;
        if (w->count == w->room) w->pieces = an_grow(w->pieces, (size_t)(w->room = w->room * 2 + 16), sizeof *w->pieces);
        w->pieces[w->count++] = now;
      }
      if (an_xml_is(&x, "p") && !an_word_flush(w, e)) return false;
    }
  }
  if (!an_word_flush(w, e)) return false;
  an_grow_add(&w->out, w->copied, xml->data + xml->len - w->copied);
  if (w->out.failed) an_no_memory();
  return true;
}

// The letter itself, and what stands above and below each page.
static bool an_word_has_text(const an_str *name) {
  static const char *const parts[] = {"document", "header", "footer", "footnotes", "endnotes"};
  if (name->len < 9 || memcmp(name->data, "word/", 5) || memchr(name->data + 5, '/', (size_t)name->len - 5) || memcmp(name->data + name->len - 4, ".xml", 4)) return false;
  for (int i = 0; i < 5; i++) if (name->len - 5 > (int64_t)strlen(parts[i]) && !memcmp(name->data + 5, parts[i], strlen(parts[i]))) return true;
  return false;
}

static void an_word_fill(const an_str *path, const an_map *values, const an_str *to, const an_str *max, int line) {
  an_std_error e;
  an_zip z;
  an_zip_out o = {0};
  an_word_filler w = {.values = values};
  int64_t left = an_size_of_text(max, line);
  an_str *data = an_word_open(path, &z, line);
  if (!data) return;
  bool ok = true;
  for (int i = 0; ok && i < z.count; i++) {
    const an_zip_file *f = &z.files[i];
    if (!an_word_has_text(f->name)) { // as it was
      an_zip_add_packed(&o, f->name, f->method, f->crc, z.data + f->at, f->packed, f->size);
      continue;
    }
    an_str *xml = an_zip_unpack(&z, f, &left, &e);
    ok = xml && an_word_fill_part(&w, xml, &e);
    if (ok) an_zip_add(&o, f->name, w.out.data, w.out.len, true);
    if (xml) an_release(xml);
  }
  an_grow_free(&w.out);
  an_grow_free(&w.text);
  free(w.pieces);
  free(w.places);
  an_zip_free(&z);
  an_release(data);
  if (!ok) {
    an_zip_drop(&o);
    an_std_failed(&e, line);
    return;
  }
  an_str *made = an_zip_end(&o);
  an_std_save(AN_FILE_WRITE, to, made, line);
  an_release(made);
}

#pragma GCC diagnostic pop
#endif
