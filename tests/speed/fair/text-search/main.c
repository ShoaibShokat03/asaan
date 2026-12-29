// 400,000 lines of 10 words: looks for "w77 " in each line, then splits the line and looks at each word.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;
enum { WORDS = 4000000 };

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
  i64 x = 42;
  for (int i = 0; i < WORDS; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    if (i) add(&text, i % 10 ? " " : "\n", 1);
    add(&text, "w", 1);
    add_number(&text, (x >> 16) % 1000);
  }
  size_t length = text.length;
  add(&text, "", 1); // the 0 at the end

  i64 lines = 0, hits = 0, places = 0, words = 0, letters = 0, starts = 0;
  for (char *line = text.data; line;) {
    char *end = strchr(line, '\n');
    if (end) *end = 0;
    lines++;
    const char *hit = strstr(line, "w77 ");
    if (hit) { hits++; places += hit - line; }
    for (const char *word = line; word;) {
      const char *space = strchr(word, ' ');
      words++;
      letters += (i64)(space ? (size_t)(space - word) : strlen(word));
      if (!strncmp(word, "w1", 2)) starts++;
      word = space ? space + 1 : NULL;
    }
    line = end ? end + 1 : NULL;
  }
  printf("%zu %lld %lld %lld %lld %lld %lld\n", length, lines, hits, places, words, letters, starts);
  free(text.data);
}
