// The icons of icons.h as short straight lines, for apps on a phone and for the phone on the computer.
#ifndef AN_WINDOW_ICON_H
#define AN_WINDOW_ICON_H
#include <math.h>
#include "icons.h"

typedef void an_icon_point(void *to, float x, float y, bool start); // start: the pen moves there without drawing

static int an_icon_find(const an_str *name) { // -1: none
  for (int i = 0; name && i < AN_ICON_COUNT; i++)
    if (strlen(an_icons[i].name) == (size_t)name->len && !memcmp(an_icons[i].name, name->data, (size_t)name->len)) return i;
  return -1;
}

// "-.5.7" are two numbers.
static float an_icon_number(const char **at) {
  const char *c = *at;
  float value = 0, part = 1;
  while (*c == ' ' || *c == ',') c++;
  bool minus = *c == '-';
  c += minus;
  for (; *c >= '0' && *c <= '9'; c++) value = value * 10 + (float)(*c - '0');
  if (*c == '.') for (c++; *c >= '0' && *c <= '9'; c++) value += (float)(*c - '0') * (part /= 10);
  *at = c;
  return minus ? -value : value;
}

static void an_icon_curve(an_icon_point *point, void *to, const float *p) { // p: 4 points
  for (int i = 1; i <= 10; i++) {
    float t = (float)i / 10, s = 1 - t, a = s * s * s, b = 3 * s * s * t, c = 3 * s * t * t, d = t * t * t;
    point(to, a * p[0] + b * p[2] + c * p[4] + d * p[6], a * p[1] + b * p[3] + c * p[5] + d * p[7], false);
  }
}

static void an_icon_arc(an_icon_point *point, void *to, float x0, float y0, float r, bool large, bool sweep, float x1, float y1) { // part of a circle
  float dx = (x1 - x0) / 2, dy = (y1 - y0) / 2, half = dx * dx + dy * dy;
  if (half <= 0) return;
  if (r * r < half) r = sqrtf(half);
  float far_ = sqrtf((r * r - half) / half) * (large == sweep ? -1.f : 1.f), mx = x0 + dx - far_ * dy, my = y0 + dy + far_ * dx;
  float from = atan2f(y0 - my, x0 - mx), turn = atan2f(y1 - my, x1 - mx) - from;
  if (sweep && turn < 0) turn += 6.2831853f;
  if (!sweep && turn > 0) turn -= 6.2831853f;
  int steps = (int)(fabsf(turn) / 0.25f) + 1;
  for (int i = 1; i <= steps; i++) point(to, mx + r * cosf(from + turn * (float)i / (float)steps), my + r * sinf(from + turn * (float)i / (float)steps), false);
}

static void an_icon_lines(int icon, an_icon_point *point, void *to) {
  const char *c = an_icons[icon].path;
  float x = 0, y = 0, sx = 0, sy = 0, hx = 0, hy = 0; // now, the start of this line, and the last handle of a curve
  char what = 0;
  while (*c) {
    while (*c == ' ' || *c == ',') c++;
    if (!*c) break;
    if ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z')) what = *c++;
    bool own = what >= 'a'; // from the place of the pen
    float ox = own ? x : 0, oy = own ? y : 0;
    switch (what & ~32) {
      case 'Z': point(to, sx, sy, false), x = sx, y = sy; break;
      case 'M':
        x = sx = ox + an_icon_number(&c), y = sy = oy + an_icon_number(&c);
        point(to, x, y, true);
        what = own ? 'l' : 'L';
        break;
      case 'L': x = ox + an_icon_number(&c), y = oy + an_icon_number(&c), point(to, x, y, false); break;
      case 'H': x = ox + an_icon_number(&c), point(to, x, y, false); break;
      case 'V': y = oy + an_icon_number(&c), point(to, x, y, false); break;
      case 'A': {
        float r = an_icon_number(&c);
        an_icon_number(&c), an_icon_number(&c);
        bool large = an_icon_number(&c) != 0, sweep = an_icon_number(&c) != 0;
        float nx = ox + an_icon_number(&c), ny = oy + an_icon_number(&c);
        an_icon_arc(point, to, x, y, r, large, sweep, nx, ny);
        x = nx, y = ny;
        break;
      }
      case 'C': case 'S': {
        bool smooth = (what & ~32) == 'S';
        float p[8] = {x, y, smooth ? 2 * x - hx : 0, smooth ? 2 * y - hy : 0};
        for (int i = smooth ? 4 : 2; i < 8; i += 2) p[i] = ox + an_icon_number(&c), p[i + 1] = oy + an_icon_number(&c);
        an_icon_curve(point, to, p);
        hx = p[4], hy = p[5], x = p[6], y = p[7];
        continue;
      }
      default: return;
    }
    hx = x, hy = y;
  }
}
#endif
