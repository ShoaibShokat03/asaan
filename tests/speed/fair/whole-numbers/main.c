// Collatz: which start up to a million needs the most steps to reach 1?
#include <stdio.h>
typedef long long i64;

int main(void) {
  i64 best = 0, most = 0;
  for (i64 start = 1; start <= 1000000; start++) {
    i64 n = start, steps = 0;
    while (n != 1) {
      n = n % 2 == 0 ? n / 2 : n * 3 + 1;
      steps++;
    }
    if (steps > most) { most = steps; best = start; }
  }
  printf("%lld %lld\n", best, most);
}
