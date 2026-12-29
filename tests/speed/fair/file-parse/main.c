// Writes a file of a million lines such as "17,name42,1234", reads it back, splits it and adds up the numbers.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;

static void *need(void *p) { if (!p) exit(1); return p; }
typedef struct { char *data; size_t length, room; } Text;
static void add(Text *t, const char *part, size_t length) {
  if (t->length + length > t->room) {
    t->room = (t->length + length) * 2;
    t->data = need(realloc(t->data, t->room));
  }
  memcpy(t->data + t->length, part, length);
  t->length += length;
}
static void add_number(Text *t, i64 n) { // snprintf is slow for this
  char digits[24], *at = digits + sizeof digits;
  do *--at = (char)('0' + n % 10); while (n /= 10);
  add(t, at, (size_t)(digits + sizeof digits - at));
}

static i64 number(const char **at, char end) { // stops the program when it is not a number up to `end`
  char *after;
  i64 n = strtoll(*at, &after, 10);
  if (after == *at || *after != end) exit(1);
  *at = after + (end != 0);
  return n;
}

int main(void) {
  Text text = {0};
  i64 x = 42;
  for (int i = 1; i <= 1000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    if (i > 1) add(&text, "\n", 1);
    add_number(&text, i);
    add(&text, ",name", 5);
    add_number(&text, x % 1000);
    add(&text, ",", 1);
    add_number(&text, (x >> 8) % 100000);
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

  i64 lines = 0, ids = 0, names = 0, total = 0;
  for (char *line = data; line;) {
    char *end = strchr(line, '\n');
    if (end) *end = 0;
    const char *at = line;
    i64 id = number(&at, ',');
    const char *comma = need(strchr(at, ','));
    names += comma - at;
    at = comma + 1;
    total += number(&at, 0) * (id % 10);
    ids += id;
    lines++;
    line = end ? end + 1 : NULL;
  }
  printf("%lld %lld %lld %lld\n", lines, ids, names, total);
  free(data);
}
