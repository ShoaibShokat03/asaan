// Opens a .tar.gz in memory, and makes SHA-256. No calls to the system. Part of tools.c.
// Nothing in an archive is trusted: every length is checked, and all that is unusual stops it.
#include <stdint.h>

// ---------- SHA-256 ----------

typedef struct { uint32_t h[8]; uint64_t len; unsigned char part[64]; } Sha;

static uint32_t turn(uint32_t x, int n) { return x >> n | x << (32 - n); }

static void sha_block(Sha *s, const unsigned char *p) {
  static const uint32_t k[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t w[64], v[8];
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
  for (int i = 16; i < 64; i++)
    w[i] = w[i - 16] + (turn(w[i - 15], 7) ^ turn(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (turn(w[i - 2], 17) ^ turn(w[i - 2], 19) ^ w[i - 2] >> 10);
  memcpy(v, s->h, sizeof v);
  for (int i = 0; i < 64; i++) {
    uint32_t a = v[7] + (turn(v[4], 6) ^ turn(v[4], 11) ^ turn(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + k[i] + w[i];
    uint32_t b = (turn(v[0], 2) ^ turn(v[0], 13) ^ turn(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
    memmove(v + 1, v, 7 * sizeof *v);
    v[4] += a;
    v[0] = a + b;
  }
  for (int i = 0; i < 8; i++) s->h[i] += v[i];
}

static void sha_add(Sha *s, const void *data, size_t len) {
  const unsigned char *p = data;
  if (!s->len && !s->h[0]) memcpy(s->h, (const uint32_t[8]){0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, sizeof s->h);
  size_t have = s->len % 64;
  s->len += len;
  if (have) {
    size_t n = len < 64 - have ? len : 64 - have;
    memcpy(s->part + have, p, n);
    p += n, len -= n;
    if (have + n < 64) return;
    sha_block(s, s->part);
  }
  for (; len >= 64; p += 64, len -= 64) sha_block(s, p);
  if (len) memcpy(s->part, p, len);
}

static const char *sha_text(Sha *s) {
  uint64_t bits = s->len * 8;
  unsigned char end[72] = {0x80};
  size_t n = (s->len % 64 < 56 ? 56 : 120) - s->len % 64;
  for (int i = 0; i < 8; i++) end[n + (size_t)i] = (unsigned char)(bits >> (56 - i * 8));
  sha_add(s, end, n + 8);
  char *text = mem(65);
  for (int i = 0; i < 8; i++) snprintf(text + i * 8, 9, "%08x", (unsigned)s->h[i]);
  return text;
}

// ---------- gzip ----------

typedef struct {
  const unsigned char *in;
  size_t len, at;
  uint32_t bits;
  int have;
  unsigned char *out;
  size_t size, room, most;
  const char *problem;
} Unzip;

static unsigned take_bits(Unzip *u, int count) {
  while (u->have < count) {
    if (u->at >= u->len) {
      u->problem = "the archive is cut short";
      return 0;
    }
    u->bits |= (uint32_t)u->in[u->at++] << u->have;
    u->have += 8;
  }
  unsigned value = u->bits & ((1u << count) - 1);
  u->bits >>= count;
  u->have -= count;
  return value;
}

static bool make_room(Unzip *u, size_t more) {
  if (more > u->most - u->size) return u->problem = "the archive is too big when it is opened", false;
  if (u->size + more <= u->room) return true;
  size_t room = u->room ? u->room * 2 : 1 << 16;
  while (room < u->size + more) room *= 2;
  unsigned char *out = realloc(u->out, room);
  if (!out) return u->problem = "the computer is out of memory", false;
  u->out = out;
  u->room = room;
  return true;
}

typedef struct { short count[16], symbol[288]; } Codes;

// Gives how many codes are missing. Below 0: there are too many.
static int make_codes(Codes *c, const unsigned char *lengths, int n) {
  int left = 1;
  short from[16] = {0};
  memset(c, 0, sizeof *c);
  for (int i = 0; i < n; i++) c->count[lengths[i]]++;
  if (c->count[0] == n) return 0;
  for (int i = 1; i < 16; i++)
    if ((left = left * 2 - c->count[i]) < 0) return left;
  for (int i = 1; i < 15; i++) from[i + 1] = (short)(from[i] + c->count[i]);
  for (int i = 0; i < n; i++) if (lengths[i]) c->symbol[from[lengths[i]]++] = (short)i;
  return left;
}

static int take_code(Unzip *u, const Codes *c) {
  int code = 0, first = 0, at = 0;
  for (int i = 1; i < 16; i++) {
    code |= (int)take_bits(u, 1);
    if (u->problem) return -1;
    if (code - c->count[i] < first) return c->symbol[at + code - first];
    at += c->count[i];
    first = (first + c->count[i]) * 2;
    code *= 2;
  }
  return -1;
}

#define BROKEN_GZIP "the archive is broken"

static bool open_block(Unzip *u, const Codes *letters, const Codes *distances) {
  static const short sizes[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};
  static const char size_bits[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};
  static const short steps[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};
  for (;;) {
    int code = take_code(u, letters);
    if (code < 0) return false;
    if (code == 256) return true;
    if (code < 256) {
      if (!make_room(u, 1)) return false;
      u->out[u->size++] = (unsigned char)code;
      continue;
    }
    if ((code -= 257) >= 29) return false;
    size_t size = (size_t)sizes[code] + take_bits(u, size_bits[code]);
    int step_code = take_code(u, distances);
    if (step_code < 0 || step_code >= 30) return false;
    size_t step = (size_t)steps[step_code] + take_bits(u, step_code < 4 ? 0 : step_code / 2 - 1);
    if (u->problem || step > u->size || !make_room(u, size)) return false;
    for (; size; size--, u->size++) u->out[u->size] = u->out[u->size - step];
  }
}

static bool inflate_all(Unzip *u) {
  static const unsigned char order[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};
  for (bool last = false; !last;) {
    unsigned char lengths[320] = {0};
    Codes letters, distances;
    last = take_bits(u, 1);
    unsigned kind = take_bits(u, 2);
    if (u->problem || kind == 3) return false;
    if (!kind) {
      u->bits = 0, u->have = 0;
      if (u->len - u->at < 4) return u->problem = "the archive is cut short", false;
      size_t n = u->in[u->at] | (size_t)u->in[u->at + 1] << 8, check = u->in[u->at + 2] | (size_t)u->in[u->at + 3] << 8;
      u->at += 4;
      if (n != (~check & 0xFFFF)) return false;
      if (u->len - u->at < n) return u->problem = "the archive is cut short", false;
      if (!make_room(u, n)) return false;
      if (n) memcpy(u->out + u->size, u->in + u->at, n);
      u->size += n, u->at += n;
      continue;
    }
    if (kind == 1) {
      for (int i = 0; i < 288; i++) lengths[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      make_codes(&letters, lengths, 288);
      memset(lengths, 5, 30);
      make_codes(&distances, lengths, 30);
    } else {
      int letter_count = (int)take_bits(u, 5) + 257, distance_count = (int)take_bits(u, 5) + 1, count = (int)take_bits(u, 4) + 4;
      if (letter_count > 286 || distance_count > 30) return false;
      for (int i = 0; i < count; i++) lengths[order[i]] = (unsigned char)take_bits(u, 3);
      if (u->problem || make_codes(&letters, lengths, 19)) return false;
      memset(lengths, 0, sizeof lengths);
      for (int i = 0; i < letter_count + distance_count;) {
        int code = take_code(u, &letters), repeat, value = 0;
        if (code < 0) return false;
        if (code < 16) { lengths[i++] = (unsigned char)code; continue; }
        if (code == 16 && !i) return false;
        if (code == 16) value = lengths[i - 1], repeat = 3 + (int)take_bits(u, 2);
        else repeat = code == 17 ? 3 + (int)take_bits(u, 3) : 11 + (int)take_bits(u, 7);
        if (u->problem || i + repeat > letter_count + distance_count) return false;
        while (repeat--) lengths[i++] = (unsigned char)value;
      }
      if (!lengths[256]) return false;
      int left = make_codes(&letters, lengths, letter_count);
      if (left && (left < 0 || letter_count != letters.count[0] + letters.count[1])) return false;
      left = make_codes(&distances, lengths + letter_count, distance_count);
      if (left && (left < 0 || distance_count != distances.count[0] + distances.count[1])) return false;
    }
    if (!open_block(u, &letters, &distances)) return false;
  }
  return true;
}

static uint32_t crc_of(const unsigned char *data, size_t len) {
  uint32_t table[256], crc = ~0u;
  for (uint32_t i = 0; i < 256; i++) {
    table[i] = i;
    for (int k = 0; k < 8; k++) table[i] = table[i] >> 1 ^ (table[i] & 1 ? 0xEDB88320u : 0);
  }
  for (size_t i = 0; i < len; i++) crc = crc >> 8 ^ table[(crc ^ data[i]) & 255];
  return ~crc;
}

// Gives a problem, or NULL. `out` must be freed, also after a problem.
static const char *open_gzip(const unsigned char *in, size_t len, size_t most, unsigned char **out, size_t *size) {
  Unzip u = {.in = in, .len = len, .at = 10, .most = most};
  *out = NULL;
  *size = 0;
  if (len < 18) return "the archive is cut short";
  if (in[0] != 0x1F || in[1] != 0x8B || in[2] != 8 || (in[3] & 0xE0)) return "this is not a .tar.gz archive";
  if (in[3] & 4) u.at += 2 + (size_t)(in[10] | in[11] << 8);
  for (int part = 8; part <= 16; part *= 2) // a name and a note
    if (in[3] & part) while (u.at < len && in[u.at++]) {}
  if (in[3] & 2) u.at += 2;
  bool ok = u.at < len && inflate_all(&u);
  *out = u.out;
  *size = u.size;
  if (!ok) return u.problem ? u.problem : BROKEN_GZIP;
  if (len - u.at < 8) return "the archive is cut short";
  const unsigned char *end = in + u.at;
  uint32_t crc = end[0] | (uint32_t)end[1] << 8 | (uint32_t)end[2] << 16 | (uint32_t)end[3] << 24, total = end[4] | (uint32_t)end[5] << 8 | (uint32_t)end[6] << 16 | (uint32_t)end[7] << 24;
  if (len - u.at != 8 || total != (uint32_t)u.size || crc != crc_of(u.out, u.size)) return BROKEN_GZIP;
  return NULL;
}

// ---------- tar ----------

// A number in base 8, with spaces or a zero at its end. -1: it is wrong.
static int64_t tar_number(const unsigned char *s, int len) {
  int64_t value = 0;
  int i = 0;
  while (i < len && s[i] == ' ') i++;
  if (i == len || s[i] < '0' || s[i] > '7') return s[i < len ? i : 0] ? -1 : 0;
  for (; i < len && s[i] >= '0' && s[i] <= '7'; i++) value = value * 8 + (s[i] - '0');
  return i < len && s[i] && s[i] != ' ' ? -1 : value;
}

// Gets each file and folder. Returns a problem, or NULL. A folder has no data.
typedef const char *(*TarEntry)(void *with, const char *path, bool is_folder, const unsigned char *data, size_t len);

static const char *read_tar(const unsigned char *in, size_t len, TarEntry entry, void *with) {
  const char *long_name = NULL;
  int count = 0;
  for (size_t at = 0; ; ) {
    if (len - at < 512) return "the archive is cut short";
    const unsigned char *h = in + at;
    bool empty = true;
    for (int i = 0; empty && i < 512; i++) empty = !h[i];
    if (empty) return long_name ? "the archive is broken" : NULL;
    int64_t sum = 0, size = tar_number(h + 124, 12);
    for (int i = 0; i < 512; i++) sum += i >= 148 && i < 156 ? ' ' : h[i];
    if (sum != tar_number(h + 148, 8) || size < 0) return "the archive is broken";
    at += 512;
    if ((uint64_t)size > len - at) return "the archive is cut short";
    if (++count > 20000) return "the archive has too many files";
    const unsigned char *data = in + at;
    size_t used = ((size_t)size + 511) / 512 * 512;
    char kind = (char)h[156];
    const char *path;
    if (long_name && kind != 'x' && kind != 'g' && kind != 'L') path = long_name, long_name = NULL;
    else {
      path = text_copy((const char *)h, strnlen((const char *)h, 100));
      if (!memcmp(h + 257, "ustar", 5) && !memcmp(h + 262, "\0" "00", 3) && h[345]) path = text_format("%s/%s", text_copy((const char *)h + 345, strnlen((const char *)h + 345, 155)), path);
    }
    if (kind == 'L') {
      if (!size || size > 4096 || strnlen((const char *)data, (size_t)size) + 1 < (size_t)size) return "the archive is broken";
      long_name = text_copy((const char *)data, (size_t)size);
    } else if (kind == 'x') { // lines such as: 30 path=a very long name
      for (size_t i = 0; i < (size_t)size;) {
        size_t n = 0, start = i;
        while (i < (size_t)size && data[i] >= '0' && data[i] <= '9' && n < 100000) n = n * 10 + (size_t)(data[i++] - '0');
        if (i >= (size_t)size || data[i] != ' ' || n > (size_t)size - start || n < i - start + 3 || data[start + n - 1] != '\n') return "the archive is broken";
        const char *line = text_copy((const char *)data + i + 1, start + n - 1 - (i + 1));
        if (strlen(line) != start + n - 1 - (i + 1)) return "the archive has a name with a zero in it";
        if (!strncmp(line, "path=", 5)) long_name = line + 5;
        if (!strncmp(line, "size=", 5) || !strncmp(line, "GNU.sparse", 10)) return "the archive is made in a way that is not supported";
        i = start + n;
      }
    } else if (kind == '1' || kind == '2') return text_format("`%s` is a link", path);
    else if (kind == '0' || !kind || kind == '5') {
      const char *problem = entry(with, path, kind == '5' || (*path && path[strlen(path) - 1] == '/'), data, (size_t)size);
      if (problem) return problem;
    } else if (kind != 'g') return text_format("`%s` is not a normal file", path);
    if (used > len - at) return "the archive is cut short";
    at += used;
  }
}
