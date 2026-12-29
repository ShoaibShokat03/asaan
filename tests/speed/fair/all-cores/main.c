// Finds the prime numbers up to 2 million on several cores, in 40 parts. The first word says how many cores, 4 without it.
// C has no simple threads that work with every compiler here, so this uses the ones of Windows.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
typedef long long i64;
enum { PARTS = 40, PART_SIZE = 50000 };

static volatile LONG last_part = -1;
static i64 counts[PARTS], sums[PARTS];

static void work(int part) {
  i64 count = 0, sum = 0;
  for (i64 n = (i64)part * PART_SIZE + 1; n <= (i64)(part + 1) * PART_SIZE; n++) {
    int is_prime = n > 1;
    for (i64 d = 2; d * d <= n; d++) if (n % d == 0) { is_prime = 0; break; }
    if (is_prime) { count++; sum += n; }
  }
  counts[part] = count;
  sums[part] = sum;
}
static DWORD WINAPI worker(void *unused) {
  (void)unused;
  for (int part; (part = (int)InterlockedIncrement(&last_part)) < PARTS;) work(part);
  return 0;
}

int main(int argc, char **argv) {
  int cores = argc > 1 ? atoi(argv[1]) : 4;
  if (cores < 1 || cores > 64) return 1;
  HANDLE threads[64];
  for (int i = 0; i < cores; i++) if (!(threads[i] = CreateThread(NULL, 0, worker, NULL, 0, NULL))) return 1;
  for (int i = 0; i < cores; i++) { WaitForSingleObject(threads[i], INFINITE); CloseHandle(threads[i]); }
  i64 count = 0, sum = 0;
  for (int i = 0; i < PARTS; i++) { count += counts[i]; sum += sums[i]; }
  printf("%lld %lld\n", count, sum);
}
