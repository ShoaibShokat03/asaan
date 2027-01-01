// Small pieces of memory. Programs ask for very many of them, and the system needs longer for each one. So they are
// cut from pages of 64 KB, and each page has pieces of one size. A piece that is given back is used again.
// Only the main thread takes pieces here. Everything else, and everything bigger, comes from the system.
#ifndef AN_BLOCKS_H
#define AN_BLOCKS_H

#ifdef __APPLE__
#include <mach/mach.h>
#include <malloc/malloc.h>
#include <sys/sysctl.h>
// Free now, with what the system can take back at once. 0: it does not say.
static __attribute__((unused)) uint64_t an_apple_free_memory(void) {
  vm_statistics64_data_t all;
  mach_msg_type_number_t count = HOST_VM_INFO64_COUNT;
  if (host_statistics64(mach_host_self(), HOST_VM_INFO64, (host_info64_t)&all, &count) != KERN_SUCCESS) return 0;
  return ((uint64_t)all.free_count + all.inactive_count + all.purgeable_count) * (uint64_t)sysconf(_SC_PAGESIZE);
}
#endif

// app.memory(most: "64 mb") on Linux and a Mac. The limits of the system count addresses that nobody uses, such as the
// stacks of tasks, or do nothing. So we look at the memory that this program really uses, but only when it could be too much.
#ifdef _WIN32
#define an_memory_full(more) false // Windows has a real limit, see memory.h
#else
static uint64_t an_memory_top, an_memory_seen, an_memory_since; // the limit or 0, used at the last look, asked for since then
#ifdef __GLIBC__
#include <malloc.h>
#endif
// Memory that was given back can stay with the C library, and then it still counts. This really gives it to the system.
static void an_memory_give_back(void) {
#ifdef __APPLE__
  malloc_zone_pressure_relief(NULL, 0);
#elif defined __GLIBC__
  malloc_trim(0);
#endif
}
static uint64_t an_memory_now(void) {
#ifdef __APPLE__
  task_vm_info_data_t own;
  mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
  return task_info(mach_task_self(), TASK_VM_INFO, (task_info_t)&own, &count) == KERN_SUCCESS ? (uint64_t)own.phys_footprint : 0;
#else
  unsigned long long all = 0, here = 0, files = 0; // in pages. files: programs and others, which other programs can share
  char text[128];
  int file = open("/proc/self/statm", O_RDONLY | O_CLOEXEC);
  ssize_t got = file < 0 ? 0 : read(file, text, sizeof text - 1);
  if (file >= 0) close(file);
  text[got > 0 ? got : 0] = 0;
  return sscanf(text, "%llu %llu %llu", &all, &here, &files) == 3 && here > files ? (here - files) * (uint64_t)sysconf(_SC_PAGESIZE) : 0;
#endif
}
static __attribute__((noinline)) bool an_memory_look(uint64_t more) {
  uint64_t since = __atomic_add_fetch(&an_memory_since, more, __ATOMIC_RELAXED);
  if (__atomic_load_n(&an_memory_seen, __ATOMIC_RELAXED) + since <= an_memory_top) return false;
  uint64_t now = an_memory_now();
  if (now + more > an_memory_top) an_memory_give_back(), now = an_memory_now();
  bool full = now + more > an_memory_top;
  __atomic_store_n(&an_memory_seen, now, __ATOMIC_RELAXED);
  __atomic_store_n(&an_memory_since, full ? 0 : more, __ATOMIC_RELAXED);
  return full;
}
static inline bool an_memory_full(uint64_t more) { return an_memory_top && an_memory_look(more); }
#endif

// ---------- Large pieces ----------
// Windows refuses a piece that has no room. Linux gives it, and ends the whole program later, without a word. So before each large
// piece we look there how much is free. And in both, the message can say how much was needed.
#define AN_LARGE (64 << 20)
static uint64_t an_large_asked; // the last large piece that was refused

// 1.2 GB, 3 GB, 512 MB
static __attribute__((unused)) void an_memory_words(char out[24], uint64_t bytes) {
  const char *unit = bytes >= 1 << 30 ? "GB" : "MB";
  uint64_t size = bytes >= 1 << 30 ? 1 << 30 : 1 << 20, tenths = bytes / size * 10 + (bytes % size * 10 + size / 2) / size;
  if (tenths % 10 && tenths < 100) snprintf(out, 24, "%d.%d %s", (int)(tenths / 10), (int)(tenths % 10), unit);
  else snprintf(out, 24, "%llu %s", (unsigned long long)((tenths + 5) / 10), unit);
}

#ifdef _WIN32
int __stdcall an_memory_status(void *) __asm__("GlobalMemoryStatusEx");
// What this program can still get, with the part of the disk that Windows uses as memory. 0: the system does not say.
static __attribute__((unused)) uint64_t an_memory_left(void) {
  uint64_t all[8] = {sizeof all};
  return an_memory_status(all) ? all[4] : 0;
}
#define an_large_full(size) false
#elif defined __APPLE__ // it makes room by itself, by pressing memory together and with files. So a program can use more than what is free
static __attribute__((unused)) uint64_t an_memory_left(void) { return an_apple_free_memory(); }
// But it also gives a piece that can never fit, and ends the program when it is used.
static __attribute__((noinline)) bool an_large_look(uint64_t size) {
  uint64_t all = 0;
  size_t len = sizeof all;
  return !sysctlbyname("hw.memsize", &all, &len, NULL, 0) && all && size / 2 > all;
}
static inline bool an_large_full(uint64_t size) { return size >= AN_LARGE && an_large_look(size); }
#else
static uint64_t an_memory_line(const char *path, const char *name, uint64_t none) { // the number after `name` in a small file of the system
  char text[4096];
  int file = open(path, O_RDONLY | O_CLOEXEC);
  ssize_t got = file < 0 ? 0 : read(file, text, sizeof text - 1);
  if (file >= 0) close(file);
  if (got <= 0) return none;
  text[got] = 0;
  size_t len = strlen(name);
  for (const char *at = text; at; at = strchr(at, '\n'), at = at ? at + 1 : NULL) {
    if (strncmp(at, name, len)) continue;
    at += len;
    while (*at == ' ') at++;
    return *at >= '0' && *at <= '9' ? strtoull(at, NULL, 10) : none;
  }
  return none;
}

static uint64_t an_memory_left(void) {
  uint64_t left = an_memory_line("/proc/meminfo", "MemAvailable:", 0) << 10;
  if (!left) return 0;
  left += an_memory_line("/proc/meminfo", "SwapFree:", 0) << 10;
  char group[600] = "", path[700]; // a container or a service can have less than the computer
  int file = open("/proc/self/cgroup", O_RDONLY | O_CLOEXEC);
  ssize_t got = file < 0 ? 0 : read(file, group, sizeof group - 1);
  if (file >= 0) close(file);
  group[got > 0 ? got : 0] = 0;
  char *own = strncmp(group, "0::/", 4) ? NULL : group + 3;
  if (!own) return left;
  own[strcspn(own, "\n")] = 0;
  if (!own[1]) *own = 0;
  snprintf(path, sizeof path, "/sys/fs/cgroup%s/memory.max", own);
  uint64_t most = an_memory_line(path, "", UINT64_MAX);
  if (most == UINT64_MAX) return left;
  snprintf(path, sizeof path, "/sys/fs/cgroup%s/memory.current", own);
  uint64_t used = an_memory_line(path, "", 0);
  snprintf(path, sizeof path, "/sys/fs/cgroup%s/memory.stat", own);
  uint64_t files = an_memory_line(path, "file ", 0); // the system gives these back
  used -= files < used ? files : used;
  uint64_t room = most > used ? most - used : 1;
  return room < left ? room : left;
}
static __attribute__((noinline)) bool an_large_look(uint64_t size) {
  uint64_t left = an_memory_left();
  return left && size > left;
}
static inline bool an_large_full(uint64_t size) { return size >= AN_LARGE && an_large_look(size); }
#endif

static inline void *an_large_note(void *p, uint64_t size) {
  if (__builtin_expect(!p, 0) && size >= AN_LARGE) an_large_asked = size;
  return p;
}

// ---------- Pieces of the system ----------
// A Mac keeps large pieces that were given back, and they still count as used. With a limit, such a program would be refused
// although it has room. So there, a large piece comes straight from the system and goes back to it at once. Without a limit
// nothing changes. tests/memory/maps.c tries this part everywhere.
#if defined __APPLE__ || defined AN_TRY_MAPS
#ifdef __APPLE__
#define an_map_new(size) mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0)
#define an_map_none MAP_FAILED
#define an_map_end(p, size) munmap(p, size)
#define an_malloc_room(p) malloc_size(p)
#endif
#define AN_MAP_LEAST (1 << 20)
#define AN_MAPS 4096
static struct { void *p; size_t size; } an_maps[AN_MAPS]; // all large pieces of now
static int an_map_count; // up to here the list can have pieces
static char an_maps_busy;
static void an_maps_lock(void) { while (__atomic_test_and_set(&an_maps_busy, __ATOMIC_ACQUIRE)) {} }
static void an_maps_open(void) { __atomic_clear(&an_maps_busy, __ATOMIC_RELEASE); }

static void *an_map_take(size_t size) { // filled with 0. NULL: take it from malloc
  if (!an_memory_top || size < AN_MAP_LEAST) return NULL;
  void *p = an_map_new(size);
  if (p == an_map_none) return NULL;
  an_maps_lock();
  int i = 0;
  while (i < an_map_count && an_maps[i].p) i++;
  bool fits = i < AN_MAPS;
  if (fits) {
    an_maps[i].p = p, an_maps[i].size = size;
    if (i == an_map_count) __atomic_store_n(&an_map_count, i + 1, __ATOMIC_RELEASE);
  }
  an_maps_open();
  if (!fits) return an_map_end(p, size), NULL;
  return p;
}
static size_t an_map_size(void *p, bool forget) { // 0: it is not from here
  if (((uintptr_t)p & 4095) || !__atomic_load_n(&an_map_count, __ATOMIC_ACQUIRE)) return 0; // a map starts at a page
  size_t size = 0;
  an_maps_lock();
  for (int i = 0; i < an_map_count && !size; i++) {
    if (an_maps[i].p != p) continue;
    size = an_maps[i].size;
    if (forget) an_maps[i].p = NULL;
  }
  an_maps_open();
  return size;
}
static void *an_system_new(size_t size) {
  void *p = an_map_take(size);
  return p ? p : malloc(size);
}
static void *an_system_zero(size_t count, size_t size) { // the caller knows that count * size fits
  void *p = an_map_take(count * size);
  return p ? p : calloc(count, size);
}
static void an_system_free(void *p) {
  size_t size = p ? an_map_size(p, true) : 0;
  if (size) an_map_end(p, size);
  else free(p);
}
static void *an_system_again(void *old, size_t size) {
  size_t had = an_map_size(old, false);
  if (!had && (!an_memory_top || size < AN_MAP_LEAST)) return realloc(old, size);
  if (!had) had = an_malloc_room(old);
  void *p = an_system_new(size);
  if (!p) return NULL;
  memcpy(p, old, size < had ? size : had);
  an_system_free(old);
  return p;
}
#else
#define an_system_new(size) malloc(size)
#define an_system_zero(count, size) calloc(count, size)
#define an_system_again(old, size) realloc(old, size)
#define an_system_free(old) free(old)
#endif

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
    if (an_memory_full(more) || !an_blocks_use(an_blocks.base + an_blocks.ready, more)) return NULL;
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
  if (size > AN_PIECE_MOST || !an_on_main()) return an_large_note(an_memory_full(size) || an_large_full(size) ? NULL : an_system_new(size), size);
  an_piece *p = an_blocks.sizes[steps].free;
  if (p) return an_blocks.sizes[steps].free = p->next, p;
  char *at = an_blocks.sizes[steps].at;
  if (at != an_blocks.sizes[steps].end) return an_blocks.sizes[steps].at = at + steps * 16, at;
  void *more = an_piece_more(steps);
  return more ? more : an_memory_full(size) ? NULL : malloc(size);
}

static inline void an_piece_free(void *memory) {
  if (!an_is_piece(memory)) return an_system_free(memory);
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
  if (all > AN_PIECE_MOST) return an_large_note(an_memory_full(all) || an_large_full(all) ? NULL : an_system_zero(count, size), all);
  void *p = an_piece_new(all);
  return p ? memset(p, 0, all) : NULL;
}

static void *an_piece_again(void *old, size_t size) {
  if (!old) return an_piece_new(size);
  if (!an_is_piece(old)) return an_large_note(an_memory_full(size) || an_large_full(size) ? NULL : an_system_again(old, size ? size : 1), size);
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
