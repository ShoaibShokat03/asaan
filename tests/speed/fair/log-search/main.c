// Writes a log of 800,000 lines, reads it back, finds the errors and one address, and says which services had the most errors.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;

static void *need(void *p) { if (!p) exit(1); return p; }
typedef struct { char *data; size_t length, room; } Text;
static void add(Text *t, const char *part) {
  size_t length = strlen(part);
  if (t->length + length > t->room) {
    t->room = (t->length + length) * 2;
    t->data = need(realloc(t->data, t->room));
  }
  memcpy(t->data + t->length, part, length);
  t->length += length;
}
static void add_number(Text *t, i64 n) { // snprintf is slow for this
  char digits[24], *at = digits + sizeof digits - 1;
  *at = 0;
  do *--at = (char)('0' + n % 10); while (n /= 10);
  add(t, at);
}

typedef struct { char name[24]; i64 count; } Service;
static int by_count(const void *a, const void *b) {
  const Service *x = a, *y = b;
  return x->count != y->count ? (x->count < y->count ? 1 : -1) : strcmp(x->name, y->name);
}

int main(void) {
  Text text = {0};
  i64 x = 42;
  for (int i = 1; i <= 800000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    i64 r = x >> 8;
    if (i > 1) add(&text, "\n");
    add_number(&text, i);
    add(&text, r % 100 < 3 ? " ERROR service" : r % 100 < 10 ? " WARN service" : " INFO service");
    add_number(&text, (r >> 3) % 20);
    add(&text, " GET /items/");
    add_number(&text, r % 5000);
    add(&text, " took ");
    add_number(&text, (r >> 5) % 900);
    add(&text, " ms");
  }
  FILE *f = need(fopen("fair-data.txt", "wb"));
  if (fwrite(text.data, 1, text.length, f) != text.length || fclose(f)) return 1;
  free(text.data);

  f = need(fopen("fair-data.txt", "rb"));
  fseek(f, 0, SEEK_END);
  size_t length = (size_t)ftell(f);
  rewind(f);
  char *data = need(malloc(length + 1));
  if (fread(data, 1, length, f) != length) return 1;
  fclose(f);
  data[length] = 0;

  i64 lines = 0, found = 0, errors = 0, time = 0;
  Service services[64] = {0}; // C has no map. For 20 names, looking at each one is fine
  int used = 0;
  for (char *line = data; line;) {
    char *end = strchr(line, '\n');
    if (end) *end = 0;
    lines++;
    if (strstr(line, "/items/777 ")) found++;
    if (strstr(line, " ERROR ")) {
      char *parts[8];
      int count = 0;
      for (char *at = line; at && count < 8;) {
        parts[count++] = at;
        at = strchr(at, ' ');
        if (at) *at++ = 0;
      }
      if (count < 8) return 1;
      char *after;
      errors++;
      time += strtoll(parts[6], &after, 10);
      if (after == parts[6] || *after) return 1;
      int s = 0;
      while (s < used && strcmp(services[s].name, parts[2])) s++;
      if (s == used) {
        if (used == 64 || strlen(parts[2]) >= sizeof services[s].name) return 1;
        strcpy(services[used++].name, parts[2]);
      }
      services[s].count++;
    }
    line = end ? end + 1 : NULL;
  }
  qsort(services, (size_t)used, sizeof *services, by_count);
  printf("%lld %lld %lld %lld", lines, found, errors, time);
  for (int i = 0; i < 3; i++) printf(" %s:%lld", services[i].name, services[i].count);
  puts("");
  free(data);
}
