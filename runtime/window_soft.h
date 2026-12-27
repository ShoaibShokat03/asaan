// Soft shapes for the phone on the computer: round corners and icons without steps at their edges, which GDI cannot draw.
// Part of window.h. A piece of the screen is copied, drawn on, and put back.

typedef struct { HDC to, from; HBITMAP map; HGDIOBJ old; unsigned char *dots; int x, y, w, h; } an_soft;

static bool an_soft_start(an_soft *s, HDC dc, RECT r) {
  *s = (an_soft){.to = dc, .x = r.left, .y = r.top, .w = r.right - r.left, .h = r.bottom - r.top};
  if (s->w < 1 || s->h < 1 || s->w > 4000 || s->h > 4000) return false;
  BITMAPINFO info = {.bmiHeader = {.biSize = sizeof info.bmiHeader, .biWidth = s->w, .biHeight = -s->h, .biPlanes = 1, .biBitCount = 32}};
  void *dots = NULL;
  s->map = an_wins.bitmap(NULL, &info, DIB_RGB_COLORS, &dots, NULL, 0);
  if (!s->map) return false;
  s->dots = dots;
  s->from = an_wins.memory(dc);
  s->old = an_wins.use(s->from, s->map);
  an_wins.copy(s->from, 0, 0, s->w, s->h, dc, s->x, s->y, SRCCOPY);
  return true;
}

static void an_soft_end(an_soft *s) {
  an_wins.copy(s->to, s->x, s->y, s->w, s->h, s->from, 0, 0, SRCCOPY);
  an_wins.use(s->from, s->old);
  an_wins.drop(s->map);
  an_wins.end(s->from);
}

static void an_soft_dot(an_soft *s, int x, int y, float part, COLORREF c) {
  if (part <= 0 || x < 0 || y < 0 || x >= s->w || y >= s->h) return;
  if (part > 1) part = 1;
  unsigned char *d = s->dots + ((size_t)y * (size_t)s->w + (size_t)x) * 4;
  const int want[] = {GetBValue(c), GetGValue(c), GetRValue(c)};
  for (int i = 0; i < 3; i++) d[i] = (unsigned char)((float)d[i] + ((float)want[i] - (float)d[i]) * part + 0.5f);
}

// A box with round corners. line 0: full, otherwise only its edge, that wide. The place is from the start of the piece.
static void an_soft_box(an_soft *s, float x, float y, float w, float h, float round, float line, COLORREF c) {
  if (round > h / 2) round = h / 2;
  if (round > w / 2) round = w / 2;
  for (int py = (int)y - 1; py <= (int)(y + h) + 1; py++)
    for (int px = (int)x - 1; px <= (int)(x + w) + 1; px++) {
      float dx = fabsf((float)px + 0.5f - x - w / 2) - w / 2 + round, dy = fabsf((float)py + 0.5f - y - h / 2) - h / 2 + round;
      float out = (dx > 0 && dy > 0 ? sqrtf(dx * dx + dy * dy) : dx > dy ? dx : dy) - round;
      an_soft_dot(s, px, py, line > 0 ? line / 2 + 0.5f - fabsf(out + line / 2) : 0.5f - out, c);
    }
}

typedef struct { float all[4 * 256]; int count; float x, y, size; bool dot; } an_soft_lines;

static void an_soft_point(void *to, float x, float y, bool start) {
  an_soft_lines *l = to;
  if (!start && l->count < 256) {
    float *p = l->all + 4 * l->count++;
    p[0] = l->x, p[1] = l->y, p[2] = x, p[3] = y;
  }
  l->x = x, l->y = y;
}

static void an_soft_icon(an_soft *s, int icon, float x, float y, float size, COLORREF c) {
  if (icon < 0) return;
  an_soft_lines l = {.count = 0};
  an_icon_lines(icon, an_soft_point, &l);
  float scale = size / 24, half = 0.9f * scale;
  for (int py = (int)y; py <= (int)(y + size); py++)
    for (int px = (int)x; px <= (int)(x + size); px++) {
      float fx = ((float)px + 0.5f - x) / scale, fy = ((float)py + 0.5f - y) / scale, best = 1e9f;
      for (int i = 0; i < l.count; i++) {
        const float *p = l.all + 4 * i;
        float vx = p[2] - p[0], vy = p[3] - p[1], len = vx * vx + vy * vy, t = len > 0 ? ((fx - p[0]) * vx + (fy - p[1]) * vy) / len : 0;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        float dx = p[0] + t * vx - fx, dy = p[1] + t * vy - fy, d = dx * dx + dy * dy;
        if (d < best) best = d;
      }
      an_soft_dot(s, px, py, half + 0.5f - sqrtf(best) * scale, c);
    }
}

// ---------- The colors of a phone app ----------

typedef enum { AN_PH_MAIN, AN_PH_ON, AN_PH_PAGE, AN_PH_QUIET, AN_PH_INK, AN_PH_SOFT, AN_PH_LINE, AN_PH_FIELD, AN_PH_BAD } an_phone_color;

static COLORREF an_rgb_mix(COLORREF a, COLORREF b, int part) { // part of a, in hundredths
  return RGB((GetRValue(a) * part + GetRValue(b) * (100 - part)) / 100, (GetGValue(a) * part + GetGValue(b) * (100 - part)) / 100, (GetBValue(a) * part + GetBValue(b) * (100 - part)) / 100);
}

static COLORREF an_ph(const an_win *w, an_phone_color which) {
  static const COLORREF light[] = {0, 0, RGB(255, 255, 255), RGB(244, 246, 245), RGB(20, 25, 26), RGB(75, 86, 84), RGB(223, 229, 227), RGB(173, 178, 177), RGB(143, 29, 20)};
  static const COLORREF dark[] = {0, 0, RGB(16, 20, 19), RGB(27, 34, 32), RGB(238, 242, 241), RGB(170, 181, 178), RGB(44, 53, 50), RGB(85, 92, 91), RGB(255, 179, 170)};
  if (which == AN_PH_MAIN) return w->dark ? an_wins.dark_color : an_wins.color;
  if (which == AN_PH_ON) return an_color_light(an_rgb_of(an_ph(w, AN_PH_MAIN))) > 0.179 ? an_ph(w, AN_PH_MAIN) == RGB(111, 220, 192) ? RGB(6, 35, 28) : RGB(20, 25, 26) : RGB(255, 255, 255);
  return w->dark ? dark[which] : light[which];
}
