// Makes any system call fail on purpose. Include this before the runtime.
// try_all_failures(x): runs `x` again and again, each time with one more call working.
#include <stdbool.h>
#include <stdint.h>
static int fail_in = -1, fail_hits;
static bool fail_now(void) {
  if (fail_in < 0 || fail_in--) return false;
  fail_hits++;
  return true;
}
#define AN_SYS(call, failure) (fail_now() ? (SetLastError(31), (failure)) : (call))

static uint64_t random_state = 1;
static unsigned pick(unsigned n) {
  random_state = random_state * 6364136223846793005u + 1442695040888963407u;
  return (unsigned)((random_state >> 33) % n);
}

// Makes a few small changes in `text`. Gives the new length, at most `room`.
static int change_text(char *text, int len, int room, const char *letters) {
  int many = (int)strlen(letters);
  for (unsigned k = 1 + pick(4); k; k--) {
    int at = (int)pick((unsigned)len + 1);
    unsigned what = pick(5);
    char c = what & 1 ? letters[pick((unsigned)many)] : (char)pick(256);
    if (what < 2 && at < len) text[at] = c;
    else if (what == 2 && at < len) memmove(text + at, text + at + 1, (size_t)(len - at - 1)), len--;
    else if (what == 3) len = at;
    else if (len < room) memmove(text + at + 1, text + at, (size_t)(len - at)), text[at] = c, len++;
  }
  return len;
}
