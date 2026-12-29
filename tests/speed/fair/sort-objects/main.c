// Sorts 400,000 people by a number, and then the first list again by a text. qsort of C calls a function for each step,
// so a small quicksort is here, made once for each order.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef long long i64;
enum { SIZE = 400000 };

typedef struct { i64 id, score; char name[16]; } Person;

#define SORT(NAME, IS_BEFORE) \
  static void NAME(Person *a, i64 n) { \
    while (n > 20) { \
      Person x = a[0], y = a[n / 2], z = a[n - 1], middle; \
      if (IS_BEFORE(x, y)) middle = IS_BEFORE(y, z) ? y : IS_BEFORE(x, z) ? z : x; \
      else middle = IS_BEFORE(x, z) ? x : IS_BEFORE(y, z) ? z : y; \
      i64 i = -1, j = n; \
      while (1) { \
        do i++; while (IS_BEFORE(a[i], middle)); \
        do j--; while (IS_BEFORE(middle, a[j])); \
        if (i >= j) break; \
        Person swap = a[i]; a[i] = a[j]; a[j] = swap; \
      } \
      i64 left = j + 1; \
      if (left < n - left) { NAME(a, left); a += left; n -= left; } \
      else { NAME(a + left, n - left); n = left; } \
    } \
    for (i64 i = 1; i < n; i++) { \
      Person item = a[i]; \
      i64 at = i; \
      for (; at > 0 && IS_BEFORE(item, a[at - 1]); at--) a[at] = a[at - 1]; \
      a[at] = item; \
    } \
  }
#define SCORE_BEFORE(x, y) ((x).score < (y).score)
#define NAME_BEFORE(x, y) (strcmp((x).name, (y).name) < 0)
SORT(sort_by_score, SCORE_BEFORE)
SORT(sort_by_name, NAME_BEFORE)

static Person *copy_of(const Person *from) {
  Person *to = malloc(SIZE * sizeof *to);
  if (!to) exit(1);
  return memcpy(to, from, SIZE * sizeof *to);
}
static i64 check(const Person *list) {
  i64 sum = 0;
  for (int i = 0; i < SIZE; i++) sum += list[i].id % 1000 * (i % 1000);
  return sum;
}

int main(void) {
  Person *people = malloc(SIZE * sizeof *people);
  if (!people) return 1;
  i64 x = 42;
  for (int i = 0; i < SIZE; i++) {
    x = (x * 1103515245 + 12345) % 2147483648;
    people[i].id = i;
    people[i].score = x;
    snprintf(people[i].name, sizeof people[i].name, "n%lld", x);
  }
  Person *by_score = copy_of(people), *by_name = copy_of(people);
  sort_by_score(by_score, SIZE);
  sort_by_name(by_name, SIZE);
  printf("%lld %s %lld %s\n", check(by_score), by_score[0].name, check(by_name), by_name[0].name);
  free(people); free(by_score); free(by_name);
}
