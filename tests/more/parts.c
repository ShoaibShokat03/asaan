#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parts.h"
struct Doc { char name[40]; };
static int open_count;
Point point_add(Point a, Point b) { return (Point){a.x + b.x, a.y + b.y}; }
int point_size(const Point *p) { return p ? p->x * p->y : -1; }
void point_move(Point *p, int by) { p->x += by, p->y += by; }
bool item_make(Item *item, int number) {
  if (number < 0) return false;
  *item = (Item){.kind = 'a', .at = {1.5f, 2.5f, -3}, .weight = number / 4.0, .place = {number, -number}, .name = "box", .wide = {0x41, 0xE9, 0x20AC, 0}, .id = {1, 2, 254, 255}, .on = true, .small = 200, .big = INT64_MIN, .note = "made in C"};
  return true;
}
double item_weight(const Item *item) { return item->weight + item->at[0] + item->at[2] + item->place.x + item->small + item->id[3] + item->on + (double)strlen(item->name); }
int item_note(const Item *item) { return item->note ? (int)strlen(item->note) : -1; }
int layout(void) { return (int)(offsetof(Item, big) * 1000 + sizeof(Item)); }
int divide(int a, int b, int *rest) { return *rest = a % b, a / b; }
int name_of(int number, char *name, int room) { return snprintf(name, (size_t)room, "number %d", number); }
int count_up(int *value) { return (*value)++; }
void flip(unsigned char *data, int64_t length) { for (int64_t i = 0; i < length; i++) data[i] = (unsigned char)~data[i]; }
float sum_floats(const float *numbers, int count) { float all = 0; for (int i = 0; i < count; i++) all += numbers[i]; return all; }
void doubled(int32_t *numbers, int count) { for (int i = 0; i < count; i++) numbers[i] *= 2; }
void squares(int64_t *numbers, int count) { for (int i = 0; i < count; i++) numbers[i] = (int64_t)i * i; }
static Each kept;
int each_number(int count, Each each, void *user) {
  static const char *const names[] = {"zero", "one", "two", "three"};
  int done = 0;
  for (int i = 0; i < count; i++, done++) if (!each(i, i < 4 ? names[i] : NULL, user)) break;
  if (count == 0) kept = each;
  return done;
}
int call_late(void) { return kept(0, "late", NULL); } // breaks the rule on purpose
int sum_points(int count, int (*of)(const Point *p)) { int all = 0; for (int i = 0; i < count; i++) all += of(&(Point){i, i + 1}); return all; }
int wide_length(const uint16_t *text) { int n = 0; while (text[n]) n++; return n; }
const uint16_t *wide_text(void) { static const uint16_t text[] = {0x41, 0xD83D, 0xDE00, 0xD800, 0}; return text; }
const unsigned char *raw_data(int *length) { static const unsigned char data[] = {9, 8, 0, 7}; return *length = 4, data; }
Doc *doc_open(const char *name) {
  if (!*name) return NULL;
  Doc *d = calloc(1, sizeof *d);
  strncpy(d->name, name, 39);
  open_count++;
  return d;
}
int doc_make(const char *name, Doc **doc) { return *doc = doc_open(name), *doc != NULL; }
Doc *doc_same(Doc *doc) { return doc; }
const char *doc_name(const Doc *doc) { return doc->name; }
void doc_close(Doc *doc) { free(doc), open_count--; }
int docs_open(void) { return open_count; }
int log_line(const char *format, ...) { return (int)strlen(format); }
