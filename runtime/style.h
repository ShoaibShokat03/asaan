// Turns the words of `style` and `theme` into CSS. The compiler uses it for values that are written
// in the code, and screen.h uses it for values that are only known when the page is made.
// browser.js has the same rules, so that the server and the browser make the same CSS.
#ifndef AN_STYLE_H
#define AN_STYLE_H
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Colors ----------
// A color is written once, for light mode. The dark one is made from it. What it becomes depends on
// its job: letters must become light, what is behind them must become dark, and edges stay in between.

typedef struct { int r, g, b; } an_rgb;
typedef enum { AN_INK, AN_BEHIND, AN_EDGE } an_color_job;

static int an_color_digit(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

// Only #abc and #aabbcc.
static bool an_color_read(const char *s, long long len, an_rgb *out) {
  int d[6];
  if ((len != 4 && len != 7) || s[0] != '#') return false;
  for (int i = 0; i < len - 1; i++)
    if ((d[i] = an_color_digit(s[i + 1])) < 0) return false;
  *out = len == 4 ? (an_rgb){d[0] * 17, d[1] * 17, d[2] * 17} : (an_rgb){d[0] * 16 + d[1], d[2] * 16 + d[3], d[4] * 16 + d[5]};
  return true;
}

// How bright a color looks, from 0 to 1. Only uses + * and /, which give the same result in JavaScript.
static double an_color_part(int c) {
  double x = c / 255.0;
  return x * (x * (x * 0.305306011 + 0.682171111) + 0.012522878);
}
static double an_color_light(an_rgb c) { return 0.2126 * an_color_part(c.r) + 0.7152 * an_color_part(c.g) + 0.0722 * an_color_part(c.b); }

static an_rgb an_color_dark(an_rgb c, an_color_job job) {
  an_rgb n = c;
  double light = an_color_light(c);
  if (job == AN_INK || (job == AN_EDGE && light <= 0.179)) {
    for (int k = 1; k <= 16 && an_color_light(n) < (job == AN_INK ? 0.32 : 0.12); k++) n = (an_rgb){c.r + (255 - c.r) * k / 16, c.g + (255 - c.g) * k / 16, c.b + (255 - c.b) * k / 16};
    return n;
  }
  if (light <= 0.179) return c; // already dark
  double most = job == AN_BEHIND ? 0.015 : 0.06;
  for (int k = 63; k >= 0 && an_color_light(n) > most; k--) n = (an_rgb){c.r * k / 64, c.g * k / 64, c.b * k / 64};
  return n;
}

// The letters on a filled button: black or white, whichever is easier to read.
static const char *an_color_on(an_rgb c) { return an_color_light(c) > 0.179 ? "#000000" : "#ffffff"; }

// Both colors in one value. style.css switches between them: in light mode --an-d has no value, so the
// color after its comma is used, and --an-l is empty. In dark mode it is the other way around.
static void an_color_both(char out[64], an_rgb c, an_color_job job) {
  an_rgb d = an_color_dark(c, job);
  if (d.r == c.r && d.g == c.g && d.b == c.b) snprintf(out, 64, "#%02x%02x%02x", (unsigned)c.r & 255, (unsigned)c.g & 255, (unsigned)c.b & 255);
  else snprintf(out, 64, "var(--an-d,#%02x%02x%02x) var(--an-l,#%02x%02x%02x)", (unsigned)c.r & 255, (unsigned)c.g & 255, (unsigned)c.b & 255, (unsigned)d.r & 255, (unsigned)d.g & 255, (unsigned)d.b & 255);
}

// ---------- The style words ----------

typedef enum { AN_STYLE_SIZE, AN_STYLE_LETTERS, AN_STYLE_COLOR, AN_STYLE_EDGE, AN_STYLE_BEHIND, AN_STYLE_FADE, AN_STYLE_FILL, AN_STYLE_SHADOW, AN_STYLE_CHOICE,
  AN_STYLE_LINE, AN_STYLE_SPACING, AN_STYLE_LINES, AN_STYLE_PART, AN_STYLE_TIME } an_style_kind;
typedef struct { const char *name, *css; an_style_kind kind; const char *choices; } an_style_word;

#define AN_FONTS "system=system-ui,-apple-system,\"Segoe UI\",Roboto,\"Noto Sans\",Arial,sans-serif;" \
                 "serif=ui-serif,Georgia,Cambria,\"Noto Serif\",\"Times New Roman\",serif;" \
                 "rounded=ui-rounded,Nunito,\"Arial Rounded MT Bold\",\"Segoe UI\",system-ui,sans-serif;" \
                 "mono=ui-monospace,Consolas,Menlo,\"DejaVu Sans Mono\",monospace;"
// The time is that of `time: 300`.
#define AN_MOVES(after) "fade=an-fade " after ";up=an-up " after ";down=an-down " after ";start=an-start " after ";end=an-end " after ";grow=an-grow " after ";"

static const an_style_word an_style_words[] = {
    {"padding", "padding", AN_STYLE_SIZE, NULL},
    {"paddingX", "padding-inline", AN_STYLE_SIZE, NULL},
    {"paddingY", "padding-block", AN_STYLE_SIZE, NULL},
    {"margin", "margin", AN_STYLE_SIZE, NULL},
    {"gap", "gap", AN_STYLE_SIZE, NULL},
    {"radius", "border-radius", AN_STYLE_SIZE, NULL},
    {"width", "width", AN_STYLE_SIZE, NULL},
    {"minWidth", "min-width", AN_STYLE_SIZE, NULL},
    {"maxWidth", "max-width", AN_STYLE_SIZE, NULL},
    {"height", "height", AN_STYLE_SIZE, NULL},
    {"minHeight", "min-height", AN_STYLE_SIZE, NULL},
    {"maxHeight", "max-height", AN_STYLE_SIZE, NULL},
    {"fontSize", "font-size", AN_STYLE_LETTERS, NULL},
    {"color", "color", AN_STYLE_COLOR, NULL},
    {"background", "background-color", AN_STYLE_BEHIND, NULL},
    {"border", "border", AN_STYLE_EDGE, NULL},
    {"fill", "background-color", AN_STYLE_FILL, NULL}, // what `color` means on a button
    {"shadow", "box-shadow", AN_STYLE_SHADOW, NULL},
    {"align", "align-items", AN_STYLE_CHOICE, "start=flex-start;center=center;end=flex-end;stretch=stretch;"},
    {"justify", "justify-content", AN_STYLE_CHOICE, "start=flex-start;center=center;end=flex-end;between=space-between;"},
    {"textAlign", "text-align", AN_STYLE_CHOICE, "start=start;center=center;end=end;"},
    {"weight", "font-weight", AN_STYLE_CHOICE, "normal=400;medium=500;bold=700;"},
    {"lineHeight", "line-height", AN_STYLE_LINE, NULL},
    {"letterSpacing", "letter-spacing", AN_STYLE_SPACING, NULL},
    {"lines", "-webkit-line-clamp", AN_STYLE_LINES, NULL},
    {"opacity", "opacity", AN_STYLE_PART, NULL},
    {"backgroundTo", "background-image", AN_STYLE_FADE, NULL},
    {"borderTop", "border-top", AN_STYLE_EDGE, NULL},
    {"borderBottom", "border-bottom", AN_STYLE_EDGE, NULL},
    {"borderStart", "border-inline-start", AN_STYLE_EDGE, NULL},
    {"borderEnd", "border-inline-end", AN_STYLE_EDGE, NULL},
    {"radiusTopStart", "border-start-start-radius", AN_STYLE_SIZE, NULL},
    {"radiusTopEnd", "border-start-end-radius", AN_STYLE_SIZE, NULL},
    {"radiusBottomStart", "border-end-start-radius", AN_STYLE_SIZE, NULL},
    {"radiusBottomEnd", "border-end-end-radius", AN_STYLE_SIZE, NULL},
    // A `|` starts the next line of CSS. Words with true and false: underline: true
    {"font", "font-family", AN_STYLE_CHOICE, AN_FONTS},
    {"underline", "text-decoration", AN_STYLE_CHOICE, "true=underline;false=none;"},
    {"italic", "font-style", AN_STYLE_CHOICE, "true=italic;false=normal;"},
    {"grow", "flex", AN_STYLE_CHOICE, "true=1 1 0|min-width:0;false=none;"},
    {"sticky", "position", AN_STYLE_CHOICE, "true=sticky|top:0|z-index:10;false=static;"},
    {"over", "position", AN_STYLE_CHOICE, "topStart=absolute|z-index:1|inset-block:8px auto|inset-inline:8px auto;topEnd=absolute|z-index:1|inset-block:8px auto|inset-inline:auto 8px;"
     "bottomStart=absolute|z-index:1|inset-block:auto 8px|inset-inline:8px auto;bottomEnd=absolute|z-index:1|inset-block:auto 8px|inset-inline:auto 8px;"
     "center=absolute|z-index:1|inset:0|margin:auto|width:fit-content|height:fit-content;all=absolute|z-index:1|inset:0;"},
    {"animate", "animation", AN_STYLE_CHOICE, AN_MOVES("var(--an-time,.35s) ease-out backwards") "shake=an-shake var(--an-time,.35s) ease-in-out;"},
    {"appear", "animation", AN_STYLE_CHOICE, AN_MOVES("linear backwards|animation-timeline:view()|animation-range:entry 0% entry 70%")},
    {"time", "--an-time", AN_STYLE_TIME, NULL},
    {"soft", "transition", AN_STYLE_CHOICE, "true=all var(--an-time,.2s) ease;false=none;"},
    {"ratio", "aspect-ratio", AN_STYLE_CHOICE, "1:1=1/1;4:3=4/3;3:2=3/2;16:9=16/9;21:9=21/9;3:4=3/4;2:3=2/3;9:16=9/16;"}, // the shape of an image or video
};

static const an_style_word *an_style_find(const char *name) {
  for (size_t i = 0; i < sizeof an_style_words / sizeof *an_style_words; i++)
    if (!strcmp(an_style_words[i].name, name)) return &an_style_words[i];
  return NULL;
}

#define AN_STYLE_ROOM 256 // enough for one word and its value

// These write `property:value`, or give false when the value is not possible. Then `out` is "".

// 1500 is "1.5"
static void an_style_digits(char out[24], int thousandths) {
  int part = thousandths < 0 ? -thousandths : thousandths;
  int len = snprintf(out, 24, "%s%d", thousandths < 0 ? "-" : "", part / 1000);
  if (!(part % 1000)) return;
  snprintf(out + len, (size_t)(24 - len), ".%03d", part % 1000);
  for (size_t i = strlen(out) - 1; out[i] == '0'; i--) out[i] = 0;
}

static bool an_style_number(char out[AN_STYLE_ROOM], const an_style_word *w, double n) {
  char digits[24];
  out[0] = 0;
  if (w->kind == AN_STYLE_SPACING) { // hundredths of the letter size. Joined letters, as in Arabic, have none
    if (!(n >= -10 && n <= 100)) return false;
    an_style_digits(digits, (int)(n * 10 + (n < 0 ? -0.5 : 0.5)));
    snprintf(out, AN_STYLE_ROOM, "letter-spacing:calc(var(--an-spacing,1)*%sem)", digits);
    return true;
  }
  if (!(n >= 0 && n <= 10000)) return false;
  if (w->kind >= AN_STYLE_LINE) {
    if (w->kind == AN_STYLE_LINE ? n < 0.5 || n > 10 : w->kind == AN_STYLE_PART ? n > 100 : n != (int)n) return false;
    if (w->kind == AN_STYLE_LINES && (n < 1 || n > 100)) return false;
    an_style_digits(digits, (int)(n * (w->kind == AN_STYLE_PART ? 10 : 1000) + 0.5));
    if (w->kind == AN_STYLE_LINES) snprintf(out, AN_STYLE_ROOM, "-webkit-line-clamp:%s;display:-webkit-box;-webkit-box-orient:vertical;overflow:hidden", digits);
    else snprintf(out, AN_STYLE_ROOM, "%s:%s%s", w->css, digits, w->kind == AN_STYLE_TIME ? "ms" : "");
    return true;
  }
  if (w->kind == AN_STYLE_SHADOW) {
    if (n != 0 && n != 1 && n != 2 && n != 3) return false;
    snprintf(out, AN_STYLE_ROOM, "box-shadow:var(--an-shadow-%d)", (int)n);
    return true;
  }
  if (w->kind != AN_STYLE_SIZE && w->kind != AN_STYLE_LETTERS) return false;
  // One step is 4 pixels. Letters use rem (1rem is normally 16 pixels), so that they also follow
  // the letter size that a visitor picked in the browser.
  bool letters = w->kind == AN_STYLE_LETTERS;
  an_style_digits(digits, (int)(n * (letters ? 250 : 4000) + 0.5));
  snprintf(out, AN_STYLE_ROOM, "%s:%s%s", w->css, digits, letters ? "rem" : "px");
  return true;
}

// width: "50%"
static bool an_style_share(char out[AN_STYLE_ROOM], const an_style_word *w, const char *s, long long len) {
  int n = 0;
  if (w->kind != AN_STYLE_SIZE || (!strstr(w->css, "width") && !strstr(w->css, "height")) || len < 2 || len > 4 || s[len - 1] != '%') return false;
  for (int i = 0; i < len - 1; i++) {
    if (s[i] < '0' || s[i] > '9') return false;
    n = n * 10 + s[i] - '0';
  }
  if (n > 100) return false;
  snprintf(out, AN_STYLE_ROOM, "%s:%d%%", w->css, n);
  return true;
}

static bool an_style_text(char out[AN_STYLE_ROOM], const an_style_word *w, const char *s, long long len) {
  an_rgb c;
  char both[64];
  out[0] = 0;
  if (an_style_share(out, w, s, len)) return true;
  if (w->kind == AN_STYLE_CHOICE) {
    for (const char *p = w->choices; *p; p = strchr(p, ';') + 1) {
      const char *is = strchr(p, '=');
      if (is - p != len || memcmp(p, s, (size_t)len)) continue;
      snprintf(out, AN_STYLE_ROOM, "%s:%.*s", w->css, (int)(strchr(is, ';') - is - 1), is + 1);
      for (char *q = out; *q; q++) if (*q == '|') *q = ';';
      return true;
    }
    return false;
  }
  if (w->kind < AN_STYLE_COLOR || w->kind > AN_STYLE_FILL || !an_color_read(s, len, &c)) return false;
  if (w->kind == AN_STYLE_FILL) {
    snprintf(both, sizeof both, "#%02x%02x%02x", (unsigned)c.r & 255, (unsigned)c.g & 255, (unsigned)c.b & 255);
    snprintf(out, AN_STYLE_ROOM, "background-color:%s;border-color:%s;color:%s", both, both, an_color_on(c));
    return true;
  }
  an_color_both(both, c, w->kind == AN_STYLE_COLOR ? AN_INK : w->kind == AN_STYLE_EDGE ? AN_EDGE : AN_BEHIND);
  if (w->kind == AN_STYLE_FADE) return snprintf(out, AN_STYLE_ROOM, "background-image:linear-gradient(transparent,%s)", both), true; // over `background`
  snprintf(out, AN_STYLE_ROOM, "%s:%s%s", w->css, w->kind == AN_STYLE_EDGE ? "1px solid " : "", both);
  return true;
}

// ---------- The theme ----------

static bool an_theme_name(const char *name) {
  size_t len = strlen(name);
  for (size_t i = 0; i < len; i++)
    if (!((name[i] >= 'a' && name[i] <= 'z') || (name[i] >= 'A' && name[i] <= 'Z') || (name[i] >= '0' && name[i] <= '9') || name[i] == '_')) return false;
  return len > 0 && len <= 40;
}

// `theme.name` as the value of a style word.
static bool an_style_theme(char out[AN_STYLE_ROOM], const an_style_word *w, const char *name) {
  out[0] = 0;
  if (!an_theme_name(name)) return false;
  if (w->kind == AN_STYLE_COLOR) snprintf(out, AN_STYLE_ROOM, "color:var(--t-%s)", name);
  else if (w->kind == AN_STYLE_BEHIND) snprintf(out, AN_STYLE_ROOM, "background-color:var(--t-%s-behind)", name);
  else if (w->kind == AN_STYLE_EDGE) snprintf(out, AN_STYLE_ROOM, "%s:1px solid var(--t-%s-edge)", w->css, name);
  else if (w->kind == AN_STYLE_FADE) snprintf(out, AN_STYLE_ROOM, "background-image:linear-gradient(transparent,var(--t-%s-behind))", name);
  else if (w->kind == AN_STYLE_FILL) snprintf(out, AN_STYLE_ROOM, "background-color:var(--t-%s-fill);border-color:var(--t-%s-fill);color:var(--t-%s-on)", name, name, name);
  else return false;
  return true;
}

// One color of `theme { }`, as CSS variables that belong inside `:root{ }`: one for each job.
static bool an_theme_color(char out[512], const char *name, const char *s, long long len) {
  an_rgb c;
  char ink[64], behind[64], edge[64];
  out[0] = 0;
  if (!an_theme_name(name) || !an_color_read(s, len, &c)) return false;
  an_color_both(ink, c, AN_INK);
  an_color_both(behind, c, AN_BEHIND);
  an_color_both(edge, c, AN_EDGE);
  snprintf(out, 512, "--t-%s:%s;--t-%s-behind:%s;--t-%s-edge:%s;--t-%s-fill:#%02x%02x%02x;--t-%s-on:%s", name, ink, name, behind, name, edge, name, (unsigned)c.r & 255, (unsigned)c.g & 255,
           (unsigned)c.b & 255, name, an_color_on(c));
  return true;
}

// `when width < 600` as the condition of an @media rule. `op` is "<", "<=", ">" or ">=".
static bool an_style_when(char out[AN_STYLE_ROOM], const char *op, double pixels) {
  out[0] = 0;
  bool less = op[0] == '<', equal = op[0] && op[1] == '=';
  if ((!less && op[0] != '>') || !(pixels >= 0 && pixels <= 100000) || pixels != (int)pixels) return false;
  // Browsers without the short form (width < 600px) still understand min and max.
  if (equal) snprintf(out, AN_STYLE_ROOM, "(%s-width:%dpx)", less ? "max" : "min", (int)pixels);
  else snprintf(out, AN_STYLE_ROOM, "%s(%s-width:%dpx)", "not all and ", less ? "min" : "max", (int)pixels);
  return true;
}

#pragma GCC diagnostic pop
#endif
