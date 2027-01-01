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
  const an_list *texts, *numbers, *also; // also: a second list of texts
  bool disabled, on;
  char set;        // what `place` holds. r: a list of two whole numbers, i: a whole number, b: true or false, s: a text, l: a list of texts, 0: nothing
  an_head *event, *object;
  void *place;
} an_pane_much;

// The person chose something: the state gets it. In a list, a text that is there goes away, and another one is added.
static void an_more_put(char set, void *place, int64_t number, const an_str *text) {
  if (set == 'i') *(int64_t *)place = number;
  else if (set == 'b') *(bool *)place = number != 0;
  else if (set == 's') {
    an_str *old = *(an_str **)place;
    *(an_str **)place = an_keep((an_str *)text);
    an_release(old);
  } else if (set == 'r') { // "10,50"
    an_list **list = place;
    long long both[2] = {0};
    char words[60];
    snprintf(words, sizeof words, "%.*s", (int)(text->len < 50 ? text->len : 50), text->data);
    if (sscanf(words, "%lld,%lld", &both[0], &both[1]) != 2) return;
    while ((*list)->len) an_list_remove(list, (*list)->len - 1, 0);
    for (int i = 0; i < 2; i++) an_list_add(list, &(int64_t){both[i]});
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

// The two numbers of a range(...). A list that has not two gives the whole range.
static void an_more_both(const an_pane_much *m, int64_t both[2]) {
  const an_list *l = *(an_list **)m->place;
  for (int i = 0; i < 2; i++) {
    both[i] = l->len == 2 ? ((const int64_t *)l->data)[i] : (int64_t)(i ? m->max : m->min);
    if (both[i] < (int64_t)m->min) both[i] = (int64_t)m->min;
    if (both[i] > (int64_t)m->max) both[i] = (int64_t)m->max;
  }
  if (both[0] > both[1]) both[0] = both[1];
}

static bool an_more_has(const an_list *list, const an_str *text) {
  for (int64_t i = 0; i < list->len; i++) if (an_same(((an_str **)list->data)[i], text)) return true;
  return false;
}

// every 15 minutes on phone { }. A real phone starts it, also when the app is closed. On the computer, F7 does.
typedef struct { void (*run)(void); int64_t seconds; } an_phone_job;
static const an_phone_job *an_phone_jobs;
static int an_phone_job_count;
static void an_phone_worked(int which); // it is done

static void an_phone_job_run(int which) { // in a task of its own
  if (which < 0) return an_app_looks();
  an_phone_jobs[which].run();
  if (an_failure) { // nobody looks at the app now, so this is for the log
    int line = an_failure_line;
    const char *file = an_file_at(&line);
    an_str *m = an_take_failure();
    fprintf(stderr, "Error in `every`: %.*s\n  in %s, line %d\n", (int)m->len, m->data, file, line);
    an_release(m);
  }
  an_phone_worked(which);
}
static void an_phone_job_start(int which) {
  if (which >= 0 && which < an_phone_job_count) an_win_start(NULL, NULL, NULL, false)->phone_job = which + 1;
}

// toast("Deleted", undo: putBack): the function waits here until the text is gone.
static an_head *an_undo_event;
static void an_undo_forget(void) {
  an_head *old = an_undo_event;
  an_undo_event = NULL;
  an_drop(old);
}
static void an_undo_now(void) { // the person pressed it
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  if (an_undo_event) an_win_start(NULL, an_undo_event, NULL, false), an_undo_forget(), an_wins.dirty = true;
  an_owner_use(owner);
}

// ---------- What a tap on a notification opens ----------
// The app can be closed until then, so `open: Details(3, "tea")` is kept as text: Details:is:1:3,3:tea,

typedef struct {
  const an_str *name, *title, *text, *open, *kind, *image, *reply;
  an_list *buttons;
  int64_t progress; // -1: none
  bool quiet;
} an_notice;

typedef struct { int64_t number; const an_str *text; } an_open_part;
typedef struct { const char *data, *answer; int64_t len, answer_len; } an_open_from;
static void (*an_open_screen)(const an_open_from *from);

// The letters of `kinds`: i, b and t are numbers, s is text, a is the text that the person chooses or writes on the notification.
static an_str *an_open_make(const char *screen, const char *kinds, const an_open_part *parts) {
  char number[40], *all = NULL;
  size_t len = 0;
  for (int round = 0; round < 2; round++) { // counts, then writes
    size_t at = 0;
#define AN_OPEN_PUT(from, count) do { if (all) memcpy(all + at, from, count); at += (size_t)(count); } while (0)
    AN_OPEN_PUT(screen, strlen(screen));
    AN_OPEN_PUT(":", 1);
    AN_OPEN_PUT(kinds, strlen(kinds));
    AN_OPEN_PUT(":", 1);
    for (int i = 0; kinds[i]; i++) {
      bool text = kinds[i] == 's' || kinds[i] == 'a';
      char own[24];
      int own_len = text ? 0 : snprintf(own, sizeof own, "%lld", (long long)parts[i].number);
      int n = snprintf(number, sizeof number, "%lld:", text ? (long long)parts[i].text->len : (long long)own_len);
      AN_OPEN_PUT(number, n);
      if (text) AN_OPEN_PUT(parts[i].text->data, parts[i].text->len); else AN_OPEN_PUT(own, own_len);
      AN_OPEN_PUT(",", 1);
    }
#undef AN_OPEN_PUT
    if (!all) len = at, all = (malloc)(len + 1);
    if (!all) an_no_memory();
  }
  an_str *s = an_new_text((int64_t)len);
  memcpy(s->data, all, len);
  (free)(all);
  return s;
}

// Is it this screen, with these inputs? An old reminder can be from an older version of the app, so nothing here is believed.
static bool an_open_read(const an_open_from *from, const char *screen, const char *kinds, int64_t *numbers, an_str **texts) {
  int64_t at = (int64_t)strlen(screen), k = (int64_t)strlen(kinds), starts[13], lens[13];
  if (from->len < at + k + 2 || memcmp(from->data, screen, (size_t)at) || from->data[at] != ':' || memcmp(from->data + at + 1, kinds, (size_t)k) || from->data[at + k + 1] != ':') return false;
  at += k + 2;
  for (int i = 0; i < k; i++) {
    int64_t n = 0, first = at;
    while (at < from->len && at - first < 9 && from->data[at] >= '0' && from->data[at] <= '9') n = n * 10 + from->data[at++] - '0';
    if (at == first || at >= from->len || from->data[at++] != ':' || n >= from->len - at || from->data[at + n] != ',') return false;
    starts[i] = at, lens[i] = n, at += n + 1;
    if (kinds[i] == 's' || kinds[i] == 'a') {
      if (!an_utf8_ok(from->data + starts[i], n)) return false;
      continue;
    }
    char number[24];
    if (!n || n > 20) return false;
    memcpy(number, from->data + starts[i], (size_t)n), number[n] = 0;
    char *end;
    errno = 0;
    numbers[i] = strtoll(number, &end, 10);
    if (*end || errno || (kinds[i] == 'b' && (uint64_t)numbers[i] > 1)) return false;
  }
  for (int i = 0; i < k; i++) {
    if (kinds[i] != 's' && kinds[i] != 'a') continue;
    bool answer = kinds[i] == 'a' && from->answer_len && an_utf8_ok(from->answer, from->answer_len);
    texts[i] = an_new_text(answer ? from->answer_len : lens[i]);
    memcpy(texts[i]->data, answer ? from->answer : from->data + starts[i], (size_t)texts[i]->len);
  }
  return true;
}

// The words of the buttons, one in each line. At most 3, as Android shows no more.
static an_str *an_notice_buttons(const an_notice *n) {
  int64_t count = n->buttons ? n->buttons->len < 3 ? n->buttons->len : 3 : 0, len = 0;
  for (int64_t i = 0; i < count; i++) len += ((an_str **)n->buttons->data)[i]->len + 1;
  an_str *all = an_new_text(len);
  char *p = all->data;
  for (int64_t i = 0; i < count; i++) {
    const an_str *one = ((an_str **)n->buttons->data)[i];
    for (int64_t c = 0; c < one->len; c++) *p++ = one->data[c] == '\n' ? ' ' : one->data[c];
    *p++ = '\n';
  }
  return all;
}
