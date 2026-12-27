// Makes the dark and light squares of a QR code. For the second step of a login, and for qr("...") in phone apps.
#ifndef AN_QR_H
#define AN_QR_H

// Byte mode, level M (15% may be damaged), versions 1 to 10.
#define AN_QR_MOST 57
typedef struct { int size; unsigned char dark[AN_QR_MOST][AN_QR_MOST], fixed[AN_QR_MOST][AN_QR_MOST]; } an_qr;
static const struct { short all, ec, blocks, align; } an_qr_kinds[11] = {{0}, {26, 10, 1, 0}, {44, 16, 1, 18}, {70, 26, 1, 22}, {100, 18, 2, 26}, {134, 24, 2, 30}, {172, 16, 4, 34}, {196, 18, 4, 22}, {242, 22, 4, 24}, {292, 22, 5, 26}, {346, 26, 5, 28}};
#define AN_QR_BYTES 213 // the most that fits

static void an_qr_set(an_qr *q, int x, int y, bool dark) {
  if (x < 0 || y < 0 || x >= q->size || y >= q->size) return;
  q->dark[y][x] = dark;
  q->fixed[y][x] = 1;
}

static unsigned char an_qr_times(unsigned a, unsigned b) {
  unsigned r = 0;
  for (; b; b >>= 1) {
    if (b & 1) r ^= a;
    a = a << 1 ^ (a & 0x80 ? 0x11D : 0);
  }
  return (unsigned char)r;
}

static void an_qr_format(an_qr *q, int mask) {
  int rest = mask << 10; // level M is 00
  for (int i = 14; i >= 10; i--) if (rest >> i & 1) rest ^= 0x537 << (i - 10);
  int bits = (mask << 10 | rest) ^ 0x5412, n = q->size;
  for (int i = 0; i < 15; i++) {
    bool on = bits >> i & 1;
    an_qr_set(q, 8, i < 6 ? i : i < 8 ? i + 1 : n - 15 + i, on);
    an_qr_set(q, i < 8 ? n - 1 - i : i == 8 ? 7 : 14 - i, 8, on);
  }
  an_qr_set(q, 8, n - 8, true);
}

static bool an_qr_masked(int mask, int x, int y) {
  switch (mask) {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
  }
}

static void an_qr_mask(an_qr *q, int mask) {
  for (int y = 0; y < q->size; y++)
    for (int x = 0; x < q->size; x++) if (!q->fixed[y][x]) q->dark[y][x] ^= an_qr_masked(mask, x, y);
}

// How hard it is to read, by the four rules of the standard.
static int an_qr_badness(const an_qr *q) {
  int n = q->size, bad = 0, dark = 0;
  for (int turn = 0; turn < 2; turn++)
    for (int y = 0; y < n; y++) {
      int run = 0, before = -1;
      unsigned last = 0;
      for (int x = 0; x < n; x++) {
        int d = turn ? q->dark[x][y] : q->dark[y][x];
        run = d == before ? run + 1 : 1;
        before = d;
        bad += run == 5 ? 3 : run > 5;
        last = (last << 1 | (unsigned)d) & 0x7FF;
        if (x >= 10 && (last == 0x5D0 || last == 0x05D)) bad += 40;
        if (!turn) dark += d;
      }
    }
  for (int y = 1; y < n; y++)
    for (int x = 1; x < n; x++) {
      int sum = q->dark[y][x] + q->dark[y - 1][x] + q->dark[y][x - 1] + q->dark[y - 1][x - 1];
      if (sum == 0 || sum == 4) bad += 3;
    }
  int away = dark * 20 - n * n * 10;
  return bad + (away < 0 ? -away : away) / (n * n) * 10;
}

static bool an_qr_make(an_qr *q, const unsigned char *data, int len) {
  int version = 1;
  while (version <= 10 && len + (version > 9 ? 3 : 2) > an_qr_kinds[version].all - an_qr_kinds[version].ec * an_qr_kinds[version].blocks) version++;
  if (version > 10) return false;
  int all = an_qr_kinds[version].all, ec = an_qr_kinds[version].ec, blocks = an_qr_kinds[version].blocks, room = all - ec * blocks;
  unsigned char bytes[346] = {0}, out[346], check[5][26] = {{0}}, factor[27] = {1};
  // 4 bits for the mode, 8 or 16 for the length, the data, 4 bits of nothing, and then padding.
  int half = 0;
#define AN_QR_HALF(v) (bytes[half / 2] |= (unsigned char)(((v) & 15) << (half % 2 ? 0 : 4)), half++)
  AN_QR_HALF(4);
  if (version > 9) AN_QR_HALF(len >> 12), AN_QR_HALF(len >> 8);
  AN_QR_HALF(len >> 4), AN_QR_HALF(len);
  for (int i = 0; i < len; i++) AN_QR_HALF(data[i] >> 4), AN_QR_HALF(data[i]);
  AN_QR_HALF(0);
#undef AN_QR_HALF
  for (int i = half / 2, k = 0; i < room; i++, k++) bytes[i] = k % 2 ? 0x11 : 0xEC;
  // Reed-Solomon: factor[0] is the highest power.
  for (int i = 0, root = 1; i < ec; i++, root = an_qr_times((unsigned)root, 2))
    for (int k = i + 1; k > 0; k--) factor[k] ^= an_qr_times(factor[k - 1], (unsigned)root);
  int least_size = room / blocks, longer = room % blocks, at = 0, start[5], size[5];
  for (int b = 0; b < blocks; b++) {
    start[b] = at;
    size[b] = least_size + (b >= blocks - longer);
    for (int i = 0; i < size[b]; i++) {
      unsigned char lead = bytes[at++] ^ check[b][0];
      memmove(check[b], check[b] + 1, (size_t)ec - 1);
      check[b][ec - 1] = 0;
      for (int k = 0; k < ec; k++) check[b][k] ^= an_qr_times(factor[k + 1], lead);
    }
  }
  at = 0;
  for (int i = 0; i <= least_size; i++) for (int b = 0; b < blocks; b++) if (i < size[b]) out[at++] = bytes[start[b] + i];
  for (int i = 0; i < ec; i++) for (int b = 0; b < blocks; b++) out[at++] = check[b][i];

  *q = (an_qr){.size = 17 + 4 * version};
  int n = q->size;
  for (int i = 0; i < n; i++) an_qr_set(q, 6, i, i % 2 == 0), an_qr_set(q, i, 6, i % 2 == 0);
  for (int corner = 0; corner < 3; corner++)
    for (int y = -4; y <= 4; y++)
      for (int x = -4; x <= 4; x++) {
        int edge = abs(x) > abs(y) ? abs(x) : abs(y);
        an_qr_set(q, (corner == 1 ? n - 4 : 3) + x, (corner == 2 ? n - 4 : 3) + y, edge != 2 && edge != 4);
      }
  int places[3] = {6, an_qr_kinds[version].align, n - 7}, many = version == 1 ? 0 : version < 7 ? 2 : 3;
  if (many == 2) places[1] = n - 7;
  for (int a = 0; a < many; a++)
    for (int b = 0; b < many; b++) {
      if ((!a && !b) || (!a && b == many - 1) || (a == many - 1 && !b)) continue;
      for (int y = -2; y <= 2; y++) for (int x = -2; x <= 2; x++) an_qr_set(q, places[a] + x, places[b] + y, (abs(x) > abs(y) ? abs(x) : abs(y)) != 1);
    }
  if (version >= 7) {
    int rest = version << 12;
    for (int i = 17; i >= 12; i--) if (rest >> i & 1) rest ^= 0x1F25 << (i - 12);
    for (int i = 0, bits = version << 12 | rest; i < 18; i++) an_qr_set(q, n - 11 + i % 3, i / 3, bits >> i & 1), an_qr_set(q, i / 3, n - 11 + i % 3, bits >> i & 1);
  }
  an_qr_format(q, 0);
  for (int right = n - 1, bit = 0; right > 0; right -= 2) {
    if (right == 6) right = 5;
    bool up = ((right + 1) & 2) == 0;
    for (int i = 0; i < n; i++)
      for (int x = right; x >= right - 1; x--) {
        int y = up ? n - 1 - i : i;
        if (q->fixed[y][x] || bit >= all * 8) continue;
        q->dark[y][x] = out[bit / 8] >> (7 - bit % 8) & 1;
        bit++;
      }
  }
  int best = 0, least = INT32_MAX;
  for (int mask = 0; mask < 8; mask++) {
    an_qr_mask(q, mask);
    an_qr_format(q, mask);
    int bad = an_qr_badness(q);
    if (bad < least) least = bad, best = mask;
    an_qr_mask(q, mask); // off again
  }
  an_qr_mask(q, best);
  an_qr_format(q, best);
  for (size_t i = 0; i < sizeof bytes; i++) ((volatile unsigned char *)bytes)[i] = 0;
  for (size_t i = 0; i < sizeof out; i++) ((volatile unsigned char *)out)[i] = 0;
  return true;
}
#endif
