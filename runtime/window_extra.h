// Parts of a phone that are made of other parts, and words for a field. The same for a real phone and for the phone on a
// computer: part of window.h and window_android.h.

#include "qr.h"

static void an_pane_card(int site, const an_str *title, int64_t gap);

// stat("Sales", "1,250", change: 12): a card with a name, a large number, and how much it changed.
static void an_pane_stat(int site, const an_str *label, const an_str *value, bool changed, double change) {
  an_pane_card(site, NULL, 1);
  an_pane_text(site, label, 7, 0); // 7: quiet, 8: good, 9: bad
  an_pane_text(site, value, 1, 0);
  if (changed) {
    char text[60];
    if (change > 1e9) change = 1e9;
    if (!(change > -1e9)) change = -1e9;
    snprintf(text, sizeof text, "%s%.10g%%", change > 0 ? "+" : change < 0 ? "\u2212" : "", change < 0 ? -change : change);
    an_str *s = an_new_text((int64_t)strlen(text));
    memcpy(s->data, text, strlen(text));
    an_pane_text(site, s, change > 0 ? 8 : change < 0 ? 9 : 7, 0);
    an_release(s);
  }
  an_pane_leave();
}

// input(suggest: cities): the first few that go with what was written. Capital letters do not matter from A to Z.
// Those that start with it come first, then those with a word that starts with it.
#define AN_SUGGEST_MOST 6
static int an_suggest_letter(char c) { return c >= 'A' && c <= 'Z' ? c + 32 : (unsigned char)c; }

static bool an_starts(const an_str *s, int64_t at, const an_str *with) {
  if (s->len - at < with->len) return false;
  for (int64_t i = 0; i < with->len; i++) if (an_suggest_letter(s->data[at + i]) != an_suggest_letter(with->data[i])) return false;
  return true;
}

static int an_suggest(const an_list *all, const an_str *text, const an_str **found) {
  int count = 0;
  if (!all || !text->len) return 0;
  for (int64_t i = 0; i < all->len; i++) if (an_same(((an_str **)all->data)[i], text)) return 0; // it is written already
  for (int round = 0; round < 2; round++)
    for (int64_t i = 0; i < all->len && count < AN_SUGGEST_MOST; i++) {
      const an_str *s = ((an_str **)all->data)[i];
      bool first = an_starts(s, 0, text), later = false;
      for (int64_t k = 1; round && !first && !later && k < s->len; k++) later = s->data[k - 1] == ' ' && an_starts(s, k, text);
      if (round ? later : first) found[count++] = s;
    }
  return count;
}

// ---------- More parts of a phone ----------
// The compiler gives all of them in the same way. A real phone draws them, see Own in Main.java. The phone on a computer
// shows them with simple parts, see window_more.h.

typedef struct {
  const char *name;
  const an_str *text, *label, *kind, *image;
  double value, min, max, step;
  const an_list *texts, *numbers;
  bool disabled, on;
  char set;        // what `place` holds. i: a whole number, b: true or false, s: a text, l: a list of texts, 0: nothing
  an_head *event, *object;
  void *place;
} an_more;

// The person chose something: the state gets it. In a list, a text that is there goes away, and another one is added.
static void an_more_put(char set, void *place, int64_t number, const an_str *text) {
  if (set == 'i') *(int64_t *)place = number;
  else if (set == 'b') *(bool *)place = number != 0;
  else if (set == 's') {
    an_str *old = *(an_str **)place;
    *(an_str **)place = an_keep((an_str *)text);
    an_release(old);
  } else if (set == 'l') {
    an_list **list = place;
    for (int64_t i = 0; i < (*list)->len; i++)
      if (an_same(((an_str **)(*list)->data)[i], text)) {
        an_list_remove(list, i, 0);
        return;
      }
    an_str *one = an_keep((an_str *)text);
    an_list_add(list, &one);
  }
}

static bool an_more_has(const an_list *list, const an_str *text) {
  for (int64_t i = 0; i < list->len; i++) if (an_same(((an_str **)list->data)[i], text)) return true;
  return false;
}
