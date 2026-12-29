// For `asaan profile`: which lines take the time, wait, and ask for memory. Each line of the program writes its place
// into an_debug_top, and a second thread looks there about 1,000 times in a second. Shown when the program ends.
#ifndef AN_PROFILE_H
#define AN_PROFILE_H
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { int place; const char *name; } an_profile_place; // a line, and the function that it is in
typedef struct { int64_t time, wait, waits, bytes, pieces; const char *name; int place; } an_profile_row;

static struct {
  an_profile_row **files; // [file][line]
  int *lines, file_count;
  int64_t began, idle, other;   // `other`: work outside the lines of the program
  volatile bool on;
} an_profile;

static an_profile_row *an_profile_at(void *top) {
  int place = (int)(intptr_t)top, file = place >> 21, line = place & ((1 << 21) - 1);
  return top && file < an_profile.file_count && line <= an_profile.lines[file] ? &an_profile.files[file][line] : NULL;
}

static void an_profile_memory(size_t size) {
  an_profile_row *r = an_profile.on ? an_profile_at(an_debug_top) : NULL;
  if (r && an_on_main()) r->bytes += (int64_t)size, r->pieces++;
}

static void an_profile_wait(void *top, int64_t us) {
  an_profile_row *r = an_profile.on ? an_profile_at(top) : NULL;
  if (r) r->wait += us, r->waits++;
}

static void an_profile_idle(int64_t us) { an_profile.idle += an_profile.on ? us : 0; }

typedef struct { void *before; } an_profile_mark;
static inline void an_profile_leave(an_profile_mark *m) { *(void *volatile *)&an_debug_top = m->before; }
#define AN_PROFILE_ENTER(place) an_profile_mark dbg __attribute__((cleanup(an_profile_leave), unused)) = {an_debug_top}; AN_PROFILE_LINE(place)
#define AN_PROFILE_LINE(place) (*(void *volatile *)&an_debug_top = (void *)(intptr_t)(place))

static unsigned __stdcall an_profile_look(void *unused) {
  (void)unused;
  for (int64_t last = an_net_us(), now; an_profile.on; last = now) {
    Sleep(1);
    now = an_net_us();
    void *top = *(void *volatile *)&an_debug_top;
    an_profile_row *r = an_profile_at(top);
    int64_t passed = now - last < 3000 ? now - last : 3000; // this thread can wake up late, and then it does not know what happened
    if (r) r->time += passed;
    else if (top) an_profile.other += passed; // the program works, but not in one of its lines
  }
  return 0;
}

static int64_t an_profile_value(const an_profile_row *r, int kind) { return kind == 0 ? r->time : kind == 1 ? r->wait : r->bytes; }

// The words of this line, to know it again.
static void an_profile_words(int place, char *out, int most) {
  int line = place;
  const char *name = an_file_at(&line);
  *out = 0;
#ifdef _WIN32
  wchar_t wide[1024];
  FILE *f = MultiByteToWideChar(CP_UTF8, 0, name, -1, wide, 1024) ? _wfopen(wide, L"rb") : NULL;
#else
  FILE *f = fopen(name, "rb");
#endif
  if (!f) return;
  for (int c; line > 1 && (c = fgetc(f)) != EOF;) line -= c == '\n';
  int n = 0, c;
  while ((c = fgetc(f)) != EOF && c != '\n' && c != '\r') if ((n || (c != ' ' && c != '\t')) && n < most - 1) out[n++] = (char)c;
  if (n == most - 1) while (n && ((unsigned char)out[n - 1] & 0xC0) == 0x80) n--; // not half a letter at the end
  out[n] = 0;
  fclose(f);
}

static void an_profile_amount(char *b, size_t room, int64_t n, bool bytes) {
  if (bytes) snprintf(b, room, n >= 10 << 20 ? "%.0f MB" : n >= 1 << 20 ? "%.1f MB" : "%.0f KB", n >= 1 << 20 ? (double)n / (1 << 20) : (double)n / 1024);
  else snprintf(b, room, n >= 1000000 ? "%.2f s" : "%.0f ms", n >= 1000000 ? (double)n / 1e6 : (double)n / 1e3);
}

static void an_profile_table(const char *title, int kind) {
  int64_t all = kind ? 0 : an_profile.other, last = INT64_MAX;
  for (int f = 0; f < an_profile.file_count; f++) for (int i = 0; i <= an_profile.lines[f]; i++) all += an_profile_value(&an_profile.files[f][i], kind);
  if (!all) return;
  char amount[40];
  an_profile_amount(amount, sizeof amount, all, kind == 2);
  fprintf(stderr, "\n%s: %s\n", title, amount);
  const an_profile_row *before = NULL;
  for (int shown = 0; shown < 8; shown++) {
    const an_profile_row *best = NULL;
    bool passed = false;
    for (int f = 0; f < an_profile.file_count; f++)
      for (int i = 0; i <= an_profile.lines[f]; i++) {
        const an_profile_row *r = &an_profile.files[f][i];
        int64_t v = an_profile_value(r, kind);
        if (r == before) { passed = true; continue; }
        if (v > 0 && (v < last || (v == last && passed)) && (!best || v > an_profile_value(best, kind))) best = r;
      }
    if (!best) break;
    before = best, last = an_profile_value(best, kind);
    double part = 100.0 * (double)last / (double)all;
    if (part < 1 && shown) break;
    int line = best->place;
    const char *file = an_file_at(&line);
    char words[80];
    an_profile_words(best->place, words, sizeof words);
    an_profile_amount(amount, sizeof amount, last, kind == 2);
    fprintf(stderr, "  %3.0f%%  %8s  %s, line %d  %s", part, amount, file, line, best->name ? best->name : "");
    if (kind == 1) fprintf(stderr, "  %lld time%s", (long long)best->waits, best->waits == 1 ? "" : "s");
    if (kind == 2) fprintf(stderr, "  %lld pieces", (long long)best->pieces);
    fprintf(stderr, "\n                    %s\n", words);
  }
  if (!kind && an_profile.other * 100 > all) {
    an_profile_amount(amount, sizeof amount, an_profile.other, false);
    fprintf(stderr, "  %3.0f%%  %8s  outside your lines\n", 100.0 * (double)an_profile.other / (double)all, amount);
  }
}

static void an_profile_show(void) {
  an_profile.on = false;
  fflush(stdout);
  int64_t ran = an_net_us() - an_profile.began, seen = an_profile.other;
  for (int f = 0; f < an_profile.file_count; f++) for (int i = 0; i <= an_profile.lines[f]; i++) seen += an_profile.files[f][i].time;
  double real = seen ? (double)(ran - an_profile.idle) / (double)seen : 0; // the time that it did not wait is shared as it was seen
  an_profile.other = (int64_t)((double)an_profile.other * real);
  for (int f = 0; f < an_profile.file_count; f++) for (int i = 0; i <= an_profile.lines[f]; i++) an_profile.files[f][i].time = (int64_t)((double)an_profile.files[f][i].time * real);
  char amount[40];
  an_profile_amount(amount, sizeof amount, ran, false);
  fprintf(stderr, "\n---------- asaan profile ----------\nThe program ran for %s\n", amount);
  an_profile_table("Work, by line", 0);
  an_profile_table("Waiting for files, the database, the internet or timers", 1);
  an_profile_table("Memory asked for. Most of it was given back at once", 2);
}

static void an_profile_start(const an_profile_place *places, int file_count) {
  an_owner *owner = an_owner_use(NULL);
  an_profile.file_count = file_count;
  an_profile.lines = an_get((size_t)file_count * sizeof(int));
  an_profile.files = an_get((size_t)file_count * sizeof *an_profile.files);
  for (const an_profile_place *p = places; p->name; p++) {
    int line = p->place & ((1 << 21) - 1), *most = &an_profile.lines[p->place >> 21];
    if (line > *most) *most = line;
  }
  for (int i = 0; i < file_count; i++) an_profile.files[i] = an_get((size_t)(an_profile.lines[i] + 1) * sizeof(an_profile_row));
  for (const an_profile_place *p = places; p->name; p++) {
    an_profile_row *r = &an_profile.files[p->place >> 21][p->place & ((1 << 21) - 1)];
    r->name = p->name, r->place = p->place;
  }
  an_owner_use(owner);
#ifdef _WIN32
  HMODULE sound = LoadLibraryExW(L"winmm.dll", NULL, 0x800); // a finer clock for Sleep
  unsigned(__stdcall *finer)(unsigned) = sound ? (unsigned(__stdcall *)(unsigned))(void *)GetProcAddress(sound, "timeBeginPeriod") : NULL;
  if (finer) finer(1);
#endif
  an_check_memory = false;
  an_profile.on = true;
  an_profile.began = an_net_us();
  atexit(an_profile_show);
  an_thread thread;
  if (!an_thread_start(&thread, an_profile_look)) an_stop(0, "The profiler could not start");
}
#pragma GCC diagnostic pop
#endif
