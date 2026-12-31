// Makes JSON text from 200,000 orders, reads it, keeps the paid ones with tea and a high total, and makes JSON text from those.
// C has no JSON in its standard library, so a small reader and writer for this kind of record are here.
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;

static void *need(void *p) { if (!p) exit(1); return p; }
typedef struct { char **all; size_t count, room; } Items;
typedef struct { i64 id; char *customer, *city; i64 total; bool paid; Items items; } Order;
typedef struct { Order *all; size_t count, room; } Orders;
#define ADD(list, value) do { \
  if ((list)->count == (list)->room) (list)->all = need(realloc((list)->all, ((list)->room = (list)->room ? (list)->room * 2 : 4) * sizeof *(list)->all)); \
  (list)->all[(list)->count++] = (value); \
} while (0)
static char *copy(const char *s) { size_t n = strlen(s) + 1; return memcpy(need(malloc(n)), s, n); }
static void free_orders(Orders *o) {
  for (size_t i = 0; i < o->count; i++) {
    for (size_t k = 0; k < o->all[i].items.count; k++) free(o->all[i].items.all[k]);
    free(o->all[i].items.all);
    free(o->all[i].customer);
    free(o->all[i].city);
  }
  free(o->all);
}

static Orders make_orders(void) {
  static const char *const cities[] = {"Lahore", "Karachi", "Quetta", "Multan", "Peshawar"};
  static const char *const goods[] = {"tea", "bread", "milk", "rice", "sugar", "salt", "eggs", "soap"};
  Orders orders = {0};
  i64 x = 42;
  for (int i = 1; i <= 200000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    i64 r = x >> 8;
    char name[32];
    snprintf(name, sizeof name, "Customer %lld", r % 1000);
    Order o = {i, copy(name), copy(cities[r % 5]), r % 100000, r % 3 != 0, {0}};
    for (i64 k = 0; k <= r % 4; k++) ADD(&o.items, copy(goods[(r / 4 + k * 3) % 8]));
    ADD(&orders, o);
  }
  return orders;
}

typedef struct { char *data; size_t length, room; } Text; // always with a 0 at its end
static void add(Text *t, const char *part, size_t length) {
  if (t->length + length + 1 > t->room) {
    t->room = (t->length + length + 1) * 2;
    t->data = need(realloc(t->data, t->room));
  }
  memcpy(t->data + t->length, part, length);
  t->data[t->length += length] = 0;
}
#define PUT(t, s) add(t, s, sizeof(s) - 1)
static void add_number(Text *t, i64 n) {
  char digits[24], *at = digits + sizeof digits;
  unsigned long long left = n < 0 ? 0 - (unsigned long long)n : (unsigned long long)n;
  do *--at = (char)('0' + left % 10); while (left /= 10);
  if (n < 0) *--at = '-';
  add(t, at, (size_t)(digits + sizeof digits - at));
}
static void add_text(Text *t, const char *s) {
  PUT(t, "\"");
  while (*s) {
    const char *from = s;
    while (*s && *s != '"' && *s != '\\' && (unsigned char)*s >= ' ') s++;
    add(t, from, (size_t)(s - from));
    if (!*s) break;
    if (*s == '"') PUT(t, "\\\"");
    else if (*s == '\\') PUT(t, "\\\\");
    else if (*s == '\n') PUT(t, "\\n");
    else { char code[8]; add(t, code, (size_t)snprintf(code, sizeof code, "\\u%04x", *s)); }
    s++;
  }
  PUT(t, "\"");
}
static void add_order(Text *t, const Order *o) {
  if (t->length > 1) PUT(t, ",");
  PUT(t, "{\"id\":");
  add_number(t, o->id);
  PUT(t, ",\"customer\":");
  add_text(t, o->customer);
  PUT(t, ",\"city\":");
  add_text(t, o->city);
  PUT(t, ",\"total\":");
  add_number(t, o->total);
  if (o->paid) PUT(t, ",\"paid\":true,\"items\":["); else PUT(t, ",\"paid\":false,\"items\":[");
  for (size_t k = 0; k < o->items.count; k++) {
    if (k) PUT(t, ",");
    add_text(t, o->items.all[k]);
  }
  PUT(t, "]}");
}

static const char *at; // where the reader is
static char next(void) { while (*at == ' ' || *at == '\n' || *at == '\r' || *at == '\t') at++; return *at; }
static bool takes(char sign) { if (next() != sign) return false; at++; return true; }
static void expect(char sign) { if (!takes(sign)) exit(1); }
static char *read_text(void) {
  expect('"');
  size_t most = 0; // so long without its signs
  for (const char *p = at; *p != '"'; p++) { if (*p == '\\') p++, most++; if (!*p) exit(1); most++; }
  char *out = need(malloc(most * 3 + 1)), *to = out;
  while (*at != '"') {
    if (*at != '\\') { *to++ = *at++; continue; }
    at++;
    char sign = *at++;
    if (sign == 'n') *to++ = '\n';
    else if (sign == 't') *to++ = '\t';
    else if (sign == 'r') *to++ = '\r';
    else if (sign == 'u') {
      unsigned code = 0;
      for (int i = 0; i < 4; i++, at++) {
        const char *digit = *at ? strchr("0123456789abcdef", *at | 32) : NULL;
        if (!digit) exit(1);
        code = code * 16 + (unsigned)(digit - "0123456789abcdef");
      }
      if (code < 0x80) *to++ = (char)code;
      else if (code < 0x800) *to++ = (char)(0xC0 | code >> 6), *to++ = (char)(0x80 | (code & 63));
      else *to++ = (char)(0xE0 | code >> 12), *to++ = (char)(0x80 | (code >> 6 & 63)), *to++ = (char)(0x80 | (code & 63));
    } else *to++ = sign;
  }
  at++;
  *to = 0;
  return out;
}
static i64 read_number(void) {
  bool less = takes('-');
  if (next() < '0' || *at > '9') exit(1);
  i64 n = 0;
  for (; *at >= '0' && *at <= '9'; at++) n = n * 10 + (*at - '0');
  return less ? -n : n;
}
static bool read_true(void) {
  next();
  if (!strncmp(at, "true", 4)) { at += 4; return true; }
  if (strncmp(at, "false", 5)) exit(1);
  at += 5;
  return false;
}
static Order read_order(void) {
  Order o = {0};
  int seen = 0;
  expect('{');
  do {
    char *key = read_text();
    expect(':');
    if (!strcmp(key, "id")) o.id = read_number();
    else if (!strcmp(key, "customer")) o.customer = read_text();
    else if (!strcmp(key, "city")) o.city = read_text();
    else if (!strcmp(key, "total")) o.total = read_number();
    else if (!strcmp(key, "paid")) o.paid = read_true();
    else if (!strcmp(key, "items")) {
      expect('[');
      if (!takes(']')) {
        do ADD(&o.items, read_text()); while (takes(','));
        expect(']');
      }
    } else exit(1);
    free(key);
    seen++;
  } while (takes(','));
  expect('}');
  if (seen != 6) exit(1);
  return o;
}

int main(void) {
  Text text = {0}, result = {0};
  Orders made = make_orders();
  PUT(&text, "[");
  for (size_t i = 0; i < made.count; i++) add_order(&text, &made.all[i]);
  PUT(&text, "]");
  free_orders(&made);

  Orders orders = {0};
  at = text.data;
  expect('[');
  if (!takes(']')) {
    do ADD(&orders, read_order()); while (takes(','));
    expect(']');
  }
  i64 chosen = 0, total = 0;
  PUT(&result, "[");
  for (size_t i = 0; i < orders.count; i++) {
    const Order *o = &orders.all[i];
    bool tea = false;
    for (size_t k = 0; k < o->items.count && !tea; k++) tea = !strcmp(o->items.all[k], "tea");
    if (!o->paid || o->total < 50000 || !tea) continue;
    chosen++;
    total += o->total;
    add_order(&result, o);
  }
  PUT(&result, "]");
  printf("%zu %zu %lld %lld %zu\n", text.length, orders.count, chosen, total, result.length);
  free_orders(&orders);
  free(text.data);
  free(result.data);
}
