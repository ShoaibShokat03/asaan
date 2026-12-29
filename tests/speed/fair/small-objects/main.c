// Makes 10 million small objects. A list keeps the last ones, so each new object takes the place of an old one.
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { PLACES = 1000, COUNT = 10000000 };

typedef struct { i64 x, y; } Point;
static Point *point(i64 x, i64 y) {
  Point *p = malloc(sizeof *p);
  if (!p) exit(1);
  *p = (Point){x, y};
  return p;
}

int main(void) {
  static Point *places[PLACES];
  for (int i = 0; i < PLACES; i++) places[i] = point(i, 0);
  i64 x = 42, sum = 0;
  for (int i = 1; i <= COUNT; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    i64 at = (x >> 16) % PLACES;
    Point *old = places[at];
    sum += old->x - old->y;
    free(old);
    places[at] = point(i, x % 1000);
  }
  printf("%lld\n", sum);
  for (int i = 0; i < PLACES; i++) free(places[i]);
}
