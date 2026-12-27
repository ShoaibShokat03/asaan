// The short ways of runtime.h against the long ones, with random values: numbers to text and back, and the store of small pieces.
#define AN_NO_OWNERS
#include "../../runtime/runtime.h"
#define SetUnhandledExceptionFilter hidden // runtime.h has its own
#include <windows.h>
#undef SetUnhandledExceptionFilter
#include <process.h>

static uint64_t state = 88172645463325252u;
static uint64_t next(void) { state ^= state << 13; state ^= state >> 7; return state ^= state << 17; }
static long bad;
static void wrong(const char *what, double x) { if (bad++ < 9) printf("FAIL %s: %.17g\n", what, x); }

static int slow_digits(double x, char digits[20], int *before) {
  char b[40];
  for (int count = x < 1e-300 ? 1 : 15; count <= 17; count++) {
    snprintf(b, sizeof b, "%.*e", count - 1, x);
    if (strtod(b, NULL) == x) break;
  }
  int n = 0;
  *before = atoi(strchr(b, 'e') + 1) + 1;
  for (char *c = b; *c != 'e'; c++) if (*c != '.') digits[n++] = *c;
  while (n > 1 && digits[n - 1] == '0') n--;
  return n;
}

static void test_numbers(int count) {
  for (int i = 0; i < count; i++) {
    uint64_t k = next();
    double x;
    switch (i % 6) {
      case 0: memcpy(&x, &k, sizeof x); break; // any float
      case 1: x = (double)(k % 1000000) / 100; break;
      case 2: x = (double)(k >> 12) / an_tens[next() % 23]; break;
      case 3: x = (double)(k % 100000000000) / an_tens[next() % 12]; break;
      case 4: x = (double)(k % 1000) * 0.1 + 0.2; break;
      default: x = (double)(k % 2000000000000000) / an_tens[next() % 8];
    }
    if (x < 0) x = -x;
    if (!(x > 0 && x < 1e308)) continue;
    char a[20], b[20], text[80];
    int a_before, b_before, a_count = an_digits(x, a, &a_before), b_count = slow_digits(x, b, &b_before);
    if (a_count != b_count || a_before != b_before || memcmp(a, b, (size_t)a_count)) wrong("digits", x);
    if (i % 4 == 0) snprintf(text, sizeof text, "%.17g", x);
    else if (i % 4 == 1) snprintf(text, sizeof text, "-%.*f", (int)(k >> 40) % 12, x < 1e20 ? x : 1.5);
    else if (i % 4 == 2) snprintf(text, sizeof text, "%u.%0*u", (unsigned)(next() % 100000), (int)(k >> 50) % 18 + 1, (unsigned)(next() % 100));
    else snprintf(text, sizeof text, "%g", x);
    double fast = an_read_float(text), slow = strtod(text, NULL);
    if (memcmp(&fast, &slow, sizeof fast)) wrong(text, slow);
  }
}

typedef struct { unsigned char *data; size_t size; unsigned char mark; } Piece;
static Piece all[5000];
static void check(const Piece *p, size_t size) { for (size_t i = 0; i < size; i++) if (p->data[i] != p->mark) { wrong("a piece was changed", (double)size); return; } }
static unsigned __stdcall give_back(void *unused) { // another thread
  (void)unused;
  for (int i = 0; i < 5000; i += 2) free(all[i].data), all[i] = (Piece){0};
  return 0;
}
static void test_pieces(int count) {
  for (int i = 0; i < count; i++) {
    Piece *p = &all[next() % 5000];
    size_t size = next() % 3 ? next() % 200 : next() % 1500;
    check(p, p->size);
    if (p->data && next() % 3 == 0) {
      p->data = realloc(p->data, size + 1);
      check(p, size < p->size ? size : p->size);
    } else {
      free(p->data);
      p->data = next() & 1 ? malloc(size + 1) : calloc(size + 1, 1);
    }
    if ((uintptr_t)p->data & 15) wrong("a place that is not even", (double)size);
    p->size = size;
    p->mark = (unsigned char)i;
    memset(p->data, p->mark, size);
    if (i % 300000 == 0) {
      HANDLE t = (HANDLE)_beginthreadex(NULL, 0, give_back, NULL, 0, NULL);
      WaitForSingleObject(t, 0xFFFFFFFF);
      CloseHandle(t);
    }
  }
}

int main(void) {
  an_main_thread = GetCurrentThreadId();
#ifdef __x86_64__
  an_main_place = an_thread_place();
#endif
  test_numbers(300000);
  test_pieces(1500000);
  printf("numbers: %s\n", bad ? "failed" : "all good");
  return bad != 0;
}
