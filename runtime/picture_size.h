// How wide and high a picture is, from the start of its file: PNG, JPEG, GIF and WebP.
// The compiler uses it too, for `asaan check --web`.
#ifndef AN_PICTURE_SIZE_H
#define AN_PICTURE_SIZE_H
#include <stdbool.h>
#include <stddef.h>
#include <string.h>

#define AN_PICTURE_START 262144 // bytes. A JPEG can have a small picture and colors before its size

// A photo from a phone can say that it must be turned. Then the browser shows it so. `p` is what is after "Exif\0\0".
static inline bool an_picture_turned(const unsigned char *p, size_t n) {
  if (n < 14) return false;
  bool small = p[0] == 'I'; // the smallest byte first
#define AN_TWO(at) ((size_t)(small ? p[(at) + 1] << 8 | p[at] : p[at] << 8 | p[(at) + 1]))
  size_t at = small ? (size_t)p[7] << 24 | (size_t)p[6] << 16 | AN_TWO(4) : (size_t)p[4] << 24 | (size_t)p[5] << 16 | AN_TWO(6);
  if (at > n - 2) return false;
  for (size_t count = AN_TWO(at), i = 0, one = at + 2; i < count && n - one >= 12 && one < n; i++, one += 12)
    if (AN_TWO(one) == 0x0112) return AN_TWO(one + 8) >= 5 && AN_TWO(one + 8) <= 8;
#undef AN_TWO
  return false;
}

static inline bool an_picture_size(const unsigned char *p, size_t n, int *wide, int *high) {
  long long w = 0, h = 0;
  if (n >= 24 && !memcmp(p, "\x89PNG\r\n\x1a\n", 8) && !memcmp(p + 12, "IHDR", 4)) {
    w = (long long)p[16] << 24 | p[17] << 16 | p[18] << 8 | p[19];
    h = (long long)p[20] << 24 | p[21] << 16 | p[22] << 8 | p[23];
  } else if (n >= 10 && (!memcmp(p, "GIF87a", 6) || !memcmp(p, "GIF89a", 6))) w = p[7] << 8 | p[6], h = p[9] << 8 | p[8];
  else if (n >= 30 && !memcmp(p, "RIFF", 4) && !memcmp(p + 8, "WEBPVP8", 7)) {
    if (p[15] == 'X') w = 1 + (p[26] << 16 | p[25] << 8 | p[24]), h = 1 + (p[29] << 16 | p[28] << 8 | p[27]);
    else if (p[15] == 'L' && p[20] == 0x2F) w = 1 + ((p[22] & 0x3F) << 8 | p[21]), h = 1 + ((p[24] & 0x0F) << 10 | p[23] << 2 | p[22] >> 6);
    else if (p[15] == ' ' && p[23] == 0x9D && p[24] == 1 && p[25] == 0x2A) w = (p[27] & 0x3F) << 8 | p[26], h = (p[29] & 0x3F) << 8 | p[28];
  } else if (n >= 4 && p[0] == 0xFF && p[1] == 0xD8) {
    bool turned = false;
    for (size_t at = 2; at + 9 <= n && p[at] == 0xFF;) {
      int kind = p[at + 1];
      if (kind == 0xFF) { at++; continue; }
      size_t len = (size_t)(p[at + 2] << 8 | p[at + 3]);
      if (kind == 0xD9 || kind == 0xDA || len < 2) return false;
      if (kind >= 0xC0 && kind <= 0xCF && kind != 0xC4 && kind != 0xC8 && kind != 0xCC) {
        h = p[at + 5] << 8 | p[at + 6], w = p[at + 7] << 8 | p[at + 8];
        break;
      }
      if (kind == 0xE1 && len > 8 && at + 2 + len <= n && !memcmp(p + at + 4, "Exif\0\0", 6)) turned = an_picture_turned(p + at + 10, len - 8);
      at += 2 + len;
    }
    if (turned) { long long other = w; w = h, h = other; }
  }
  if (w < 1 || h < 1 || w > 100000 || h > 100000) return false;
  *wide = (int)w, *high = (int)h;
  return true;
}
#endif
