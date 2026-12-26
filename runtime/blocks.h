// Small pieces of memory. Programs ask for very many of them, and the system needs longer for each one. So they are
// cut from pages of 64 KB, and each page has pieces of one size. A piece that is given back is used again.
// Only the main thread takes pieces here. Everything else, and everything bigger, comes from the system.
#ifndef AN_BLOCKS_H
#define AN_BLOCKS_H

#ifdef AN_SYSTEM_MEMORY // for tests that count every block and find writes past its end
#define an_piece_new(size) malloc(size)
#define an_piece_zero(count, size) calloc(count, size)
#define an_piece_again(old, size) realloc(old, size)
#define an_piece_free(old) free(old)
#else
#define AN_PIECE_MOST 512
#define AN_PAGE_BITS 16
#define AN_PAGES (1 << 17) // 8 GB of addresses. They cost nothing until they are used

typedef struct an_piece { struct an_piece *next; } an_piece;
static struct {
  char *base;       // of the addresses
  size_t used;      // bytes that were cut into pages
  size_t ready;     // bytes that are real memory
  size_t step;      // so much more becomes real at the next time
  bool none;        // the system gives no addresses
  struct { an_piece *free; char *at, *end; } sizes[AN_PIECE_MOST / 16 + 1];
  an_piece *others; // given back by other threads
} an_blocks;
static unsigned char an_page_sizes[AN_PAGES]; // of the pieces in each page, in steps of 16 bytes

#ifdef _WIN32
__declspec(dllimport) void *__stdcall VirtualAlloc(void *, size_t, unsigned long, unsigned long);
static char *an_blocks_reserve(size_t size) { return VirtualAlloc(NULL, size, 0x2000, 1); }                    // MEM_RESERVE, PAGE_NOACCESS
static bool an_blocks_use(char *at, size_t size) { return VirtualAlloc(at, size, 0x1000, 4) != NULL; }         // MEM_COMMIT, PAGE_READWRITE
#else
static char *an_blocks_reserve(size_t size) {
  void *p = mmap(NULL, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
  return p == MAP_FAILED ? NULL : p;
}
static bool an_blocks_use(char *at, size_t size) { return !mprotect(at, size, PROT_READ | PROT_WRITE); }
#endif

static inline size_t an_piece_page(const void *p) { return (size_t)((uintptr_t)p - (uintptr_t)an_blocks.base) >> AN_PAGE_BITS; }
static inline bool an_is_piece(const void *p) { return (uintptr_t)p - (uintptr_t)an_blocks.base < an_blocks.used; } // `used` is 0 at the start

// No piece of this size is free. NULL: ask the system.
static __attribute__((noinline)) void *an_piece_more(size_t steps) {
  if (an_blocks.others) {
    an_piece *p = __atomic_exchange_n(&an_blocks.others, NULL, __ATOMIC_ACQUIRE);
    for (an_piece *next; p; p = next) {
      next = p->next;
      size_t own = an_page_sizes[an_piece_page(p)];
      p->next = an_blocks.sizes[own].free;
      an_blocks.sizes[own].free = p;
    }
    if ((p = an_blocks.sizes[steps].free)) return an_blocks.sizes[steps].free = p->next, p;
  }
  size_t page = (size_t)1 << AN_PAGE_BITS, all = (size_t)AN_PAGES << AN_PAGE_BITS;
  if (sizeof(void *) < 8 || an_blocks.none) return NULL;
  if (!an_blocks.base && !(an_blocks.base = an_blocks_reserve(all))) return an_blocks.none = true, NULL;
  if (an_blocks.used == all) return NULL;
  if (an_blocks.used == an_blocks.ready) {
    size_t more = an_blocks.step ? an_blocks.step : page;
    if (!an_blocks_use(an_blocks.base + an_blocks.ready, more)) return NULL;
    an_blocks.ready += more;
    if (an_blocks.ready >= 16 * more && more < 16 * page) more *= 2; // a small program stays small
    an_blocks.step = more < all - an_blocks.ready ? more : all - an_blocks.ready;
  }
  char *at = an_blocks.base + an_blocks.used;
  an_page_sizes[an_blocks.used >> AN_PAGE_BITS] = (unsigned char)steps;
  __atomic_store_n(&an_blocks.used, an_blocks.used + page, __ATOMIC_RELEASE);
  size_t size = steps * 16;
  an_blocks.sizes[steps].at = at + size;
  an_blocks.sizes[steps].end = at + page / size * size;
  return at;
}

static inline void *an_piece_new(size_t size) {
  size_t steps = size ? (size + 15) / 16 : 1;
  if (size > AN_PIECE_MOST || !an_on_main()) return malloc(size);
  an_piece *p = an_blocks.sizes[steps].free;
  if (p) return an_blocks.sizes[steps].free = p->next, p;
  char *at = an_blocks.sizes[steps].at;
  if (at != an_blocks.sizes[steps].end) return an_blocks.sizes[steps].at = at + steps * 16, at;
  void *more = an_piece_more(steps);
  return more ? more : malloc(size);
}

static inline void an_piece_free(void *memory) {
  if (!an_is_piece(memory)) return free(memory);
  an_piece *p = memory;
  if (an_on_main()) {
    size_t steps = an_page_sizes[an_piece_page(p)];
    p->next = an_blocks.sizes[steps].free;
    an_blocks.sizes[steps].free = p;
    return;
  }
  p->next = __atomic_load_n(&an_blocks.others, __ATOMIC_RELAXED);
  while (!__atomic_compare_exchange_n(&an_blocks.others, &p->next, p, true, __ATOMIC_RELEASE, __ATOMIC_RELAXED)) {}
}

static void *an_piece_zero(size_t count, size_t size) {
  size_t all;
  if (__builtin_mul_overflow(count, size, &all)) return NULL;
  if (all > AN_PIECE_MOST) return calloc(count, size);
  void *p = an_piece_new(all);
  return p ? memset(p, 0, all) : NULL;
}

static void *an_piece_again(void *old, size_t size) {
  if (!old) return an_piece_new(size);
  if (!an_is_piece(old)) return realloc(old, size ? size : 1);
  size_t room = (size_t)an_page_sizes[an_piece_page(old)] * 16;
  if (size <= room && size * 2 > room) return old;
  void *p = an_piece_new(size);
  if (!p) return NULL;
  memcpy(p, old, size < room ? size : room);
  an_piece_free(old);
  return p;
}
#endif
#endif
