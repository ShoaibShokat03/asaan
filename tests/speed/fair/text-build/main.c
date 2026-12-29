// Builds one text of 2 million lines, about 40 MB, and adds up its bytes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;

typedef struct { char *data; size_t length, room; } Text;
static void add(Text *t, const char *part, size_t length) {
  if (t->length + length > t->room) {
    t->room = (t->length + length) * 2;
    t->data = realloc(t->data, t->room);
    if (!t->data) exit(1);
  }
  memcpy(t->data + t->length, part, length);
  t->length += length;
}
static void add_number(Text *t, i64 n) { // snprintf is slow for this
  char digits[24], *at = digits + sizeof digits;
  do *--at = (char)('0' + n % 10); while (n /= 10);
  add(t, at, (size_t)(digits + sizeof digits - at));
}

int main(void) {
  Text text = {0};
  i64 x = 42, sum = 0;
  for (int i = 1; i <= 2000000; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    add(&text, "item ", 5);
    add_number(&text, i);
    add(&text, ": ", 2);
    add_number(&text, x % 100000);
    add(&text, "\n", 1);
  }
  for (size_t i = 0; i < text.length; i++) sum += (unsigned char)text.data[i];
  printf("%zu %lld\n", text.length, sum);
  free(text.data);
}
