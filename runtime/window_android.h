// screen Main() { } on a real phone with Android. The same functions as window.h, for the same code of the compiler.
// The program runs on a thread of its own. After each change the code of the top screen runs again and names its parts.
// What it wants to show goes to Main.java as one message, and Main.java changes only what is different. A tap comes back as
// the number of the part. Java is only called from the loop, never from a task: Android does not know the stacks of tasks.
#ifndef AN_WINDOW_H
#define AN_WINDOW_H
#include <jni.h>
#include <android/log.h>
#include "style.h"
#include "window_icon.h"

#define AN_NO_COLOR (-1)

typedef enum { AN_UI_COLUMN, AN_UI_ROW, AN_UI_TEXT, AN_UI_BUTTON, AN_UI_DIVIDER, AN_UI_TIMER, AN_UI_INPUT, AN_UI_CHECKBOX, AN_UI_SELECT, AN_UI_LIST, AN_UI_CARD, AN_UI_ICON, AN_UI_ENTRY, AN_UI_IMAGE, AN_UI_TABS, AN_UI_SHIMMER, AN_UI_MORE, AN_UI_PLACE, AN_UI_SHEET, AN_UI_OPENS } an_pane_kind;

// Of a timer, or of a button of a phone. It stays while its function runs, also when the screen is closed.
#include "window_live.h"

typedef struct an_pane_node {
  an_pane_kind kind;
  int site, id; // site: the place in the code that made it. id: for Java
  struct an_pane_node *first, *last, *next;
  bool disabled;
  an_win_tick *tick;
  an_head *event;
  // of a field or list
  an_head *object;     // what `place` is in
  void *place;         // an_str *, bool or an item: the state that it shows and changes
  int turn;            // of the last change that came from Java. Older news must not change what a person types now
  an_head *items, *row; // of a list. `row` gives the text of one item. Of a select: `items` are the options
  bool of_text;        // the items are text
  int first_row, last_row; // the rows that can be seen
  int chosen;
  int tab, count;      // of tabs: the open one, and how many. tab of an accordion: 1 when it is open
  char set;            // of the parts of an_pane_more: what `place` holds
  bool started, is_drawer;
  an_head *swiped;     // of a list: onSwipe
} an_pane_node;

typedef struct an_win {
  struct an_win *next;
  an_head *state;
  bool (*make)(an_head *state); // gives the state its first values. False when it failed
  void (*show)(an_head *state);
  an_pane_node root;
  bool want_on, want_turned; // phone.stayOn(...), phone.turned(...)
  int64_t want_light;        // phone.light(...). 0: as the phone
  int id, want_dark; // darkMode(...): 1 or 0. -1: as the phone
  bool ready, closing;
  bool making, waited; // it gets its first values now. That takes long, so a person sees that it works
  int64_t opened_at;
  an_str *failed;      // why it could not open
  bool waits;          // for the Login screen, see an_win_sign_in
} an_win;

typedef struct an_win_job {
  an_job job;
  an_head *event;
  void *item;     // that onOpen gets, or NULL
  bool of_text;   // the item is text
  an_win_tick *tick; // the timer that started it, or NULL
  an_win *window;    // to make, or NULL
  int phone_job;  // its number + 1, see an_phone_job. 0: none
  struct an_win_job *next;
} an_win_job;

static bool an_app_hidden;          // the phone started the app only for `every ... on phone`, and nobody looks at it
static void (*an_app_open)(void); // opens the first screen

typedef struct { char *data; size_t len, cap; } an_note;

static struct {
  an_win *first;
  an_task *main;
  int64_t turns, shown_at, rounds; // rounds: of the loop
  bool dirty, fresh; // fresh: `now` must go to Java
  struct an_win_job *done;
  an_note now, last;
  int color, dark_color; // the main one of the app
  void (*login)(void); // opens `screen Login()`. NULL: there is none
  void (*login_show)(an_head *);
  bool signed_in; // since the Login screen opened
} an_wins = {.color = 0x0a5c4c, .dark_color = 0x6fdcc0};

static an_win *an_pane;          // the screen whose code runs now
static an_pane_node *an_pane_in; // the column or row that gets the next part

// ---------- Java ----------

// What a person did. Java's thread makes these, so their memory is of the system: (malloc) is not the one of tasks.
typedef struct an_tap {
  struct an_tap *next;
  int id, a, b; // id: the part. 0: the way back
  char what;    // T: a tap, W: words were written, C: a checkbox, P: one of several was picked, R: a row, S: rows can be seen, H: the server answered, A: the camera or the microphone did
  int len;
  char text[];
} an_tap;

static struct {
  JavaVM *vm;
  jclass main;
  jmethodID tell;
  pthread_mutex_t lock;
  an_tap *first, *last;
} an_java = {.lock = PTHREAD_MUTEX_INITIALIZER};

static void an_java_tell(const char *text, size_t len) {
  JNIEnv *e;
  if ((*an_java.vm)->AttachCurrentThread(an_java.vm, &e, NULL)) return;
  jbyteArray bytes = (*e)->NewByteArray(e, (jsize)len);
  if (bytes) {
    (*e)->SetByteArrayRegion(e, bytes, 0, (jsize)len, (const jbyte *)text);
    (*e)->CallStaticVoidMethod(e, an_java.main, an_java.tell, bytes);
    (*e)->DeleteLocalRef(e, bytes);
  }
  if ((*e)->ExceptionCheck(e)) (*e)->ExceptionClear(e);
}

static void *an_java_tell_alone(void *text) {
  an_java_tell(text, strlen(text));
  (*an_java.vm)->DetachCurrentThread(an_java.vm);
  return NULL;
}

// From a task, or when the program has to stop: another thread calls Java.
static void an_java_tell_away(char kind, const char *text) {
  static char all[1200];
  pthread_t thread;
  snprintf(all, sizeof all, "%c%s", kind, text);
  if (!pthread_create(&thread, NULL, an_java_tell_alone, all)) pthread_join(thread, NULL);
}

JNIEXPORT void Java_asaan_app_Main_act(JNIEnv *e, jclass c, jint id, jchar what, jint a, jint b, jbyteArray text) {
  (void)c;
  int len = text ? (int)(*e)->GetArrayLength(e, text) : 0;
  an_tap *t = (malloc)(sizeof *t + (size_t)len + 1);
  if (!t) return;
  *t = (an_tap){.id = id, .a = a, .b = b, .what = (char)what, .len = len};
  if (len) (*e)->GetByteArrayRegion(e, text, 0, len, (jbyte *)t->text);
  t->text[len] = 0;
  pthread_mutex_lock(&an_java.lock);
  if (an_java.last) an_java.last->next = t; else an_java.first = t;
  an_java.last = t;
  pthread_mutex_unlock(&an_java.lock);
  an_ring();
}

// ---------- Mistakes ----------

static void an_win_stop(int line, const char *message) {
  char all[1000];
  const char *file = an_file_at(&line);
  if (line) snprintf(all, sizeof all, "%s\n\nin %s, line %d", message, file, line);
  else snprintf(all, sizeof all, "%s\n\nin %s", message, file);
  __android_log_print(ANDROID_LOG_ERROR, "asaan", "%s", all);
  an_java_tell_away('X', all);
  for (;;) pause(); // Java ends the program after the person has read it
}

static void an_win_failed(void) {
  int line = an_failure_line;
  const char *file = an_file_at(&line);
  an_str *text = an_take_failure();
  __android_log_print(ANDROID_LOG_ERROR, "asaan", "%.*s, in %s, line %d", (int)text->len, text->data, file, line);
  char all[1100]; // a text does not end with a 0
  snprintf(all, sizeof all, "%.*s", (int)text->len, text->data);
  an_java_tell_away('M', all);
  an_release(text);
}

// ---------- Tasks for the taps ----------

static struct an_win_job *an_win_start(struct an_win *w, an_head *event, void *item, bool of_text);

// The server says that nobody is signed in. Then `screen Login()` opens, if the app has one, and `made`, the screen that could
// not get its first values, waits for it. False: the person must see the message.
static bool an_win_sign_in(an_win *made) {
  if (!an_wins.login || !an_failure || strcmp(an_failure_about, "signedOut")) return false;
  an_win *open = an_wins.first;
  while (open && (open->closing || open->show != an_wins.login_show)) open = open->next;
  if (open && (!made || made == open)) return false;
  an_release(an_take_failure());
  if (made) made->waits = made->waited = true;
  if (!open) an_wins.login();
  return true;
}

static void an_phone_job_run(int which);
static bool an_win_job_run(void *data) {
  an_win_job *j = data;
  int64_t turn = an_wins.rounds;
  if (j->window) {
    an_win *w = j->window;
    bool made = w->make(w->state);
    w->making = false;
    if (made) w->ready = true;
    else if (!an_win_sign_in(w)) {
      int line = an_failure_line;
      const char *file = an_file_at(&line);
      an_release(w->failed);
      w->failed = an_take_failure();
      __android_log_print(ANDROID_LOG_ERROR, "asaan", "%.*s, in %s, line %d", (int)w->failed->len, w->failed->data, file, line);
    }
  } else if (j->phone_job) an_phone_job_run(j->phone_job - 1);
  else {
    an_win_tick *t = j->tick;
    bool failed = false;
    if (t) an_win_live_begin(t);
    if (j->item) ((void (*)(an_head *, void *))((an_fn *)j->event)->code)(j->event, j->item);
    else ((void (*)(an_head *))((an_fn *)j->event)->code)(j->event);
    if (an_failure && t && t->live && !t->live->watches) { // what is shown stays, and it tries again later
      failed = true;
      if (t->gone || !an_win_sign_in(NULL)) an_release(an_take_failure());
    } else if (an_failure && !an_win_sign_in(NULL)) an_win_failed();
    if (t) an_win_live_end(t, failed);
    if (t && t->gone) an_win_tick_free(t);
    else if (t) {
      t->busy = false;
      if (t->again && turn == an_wins.rounds) t->again--, t->busy = true, an_win_start(NULL, j->event, NULL, false)->tick = t; // it did not wait, so each tap counts
      else t->again = 0;
    }
    if (j->of_text) an_release(j->item); else an_drop(j->item);
    an_drop(j->event);
  }
  fflush(stdout);
  j->next = an_wins.done; // the loop still looks at it once, so it is freed later
  an_wins.done = j;
  return true;
}

static an_win_job *an_win_start(an_win *w, an_head *event, void *item, bool of_text) {
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  an_win_job *j = an_get(sizeof *j);
  *j = (an_win_job){.job = {.run = an_win_job_run, .data = j}, .window = w, .event = event ? an_share(event) : NULL, .item = of_text ? (void *)an_keep(item) : an_share(item), .of_text = of_text};
  an_task *m = an_wins.main, *t = m->root->tasks < AN_MOST_TASKS ? an_task_new(m->root, m, &j->job) : NULL;
  if (!t) an_stop(0, "This started too many things at the same time");
  t->brother = m->children;
  m->children = t;
  m->left++;
  an_ready(t);
  an_owner_use(owner);
  return j;
}

// ---------- The message ----------
// Parts are separated by the sign 30, and their fields by the sign 31.

static void an_note_add(const char *data, size_t len, bool plain) {
  an_note *b = &an_wins.now;
  if (b->len + len + 1 > b->cap) {
    b->cap = (b->len + len + 1) * 2;
    b->data = realloc(b->data, b->cap);
    if (!b->data) an_no_memory();
  }
  for (size_t i = 0; i < len; i++) b->data[b->len + i] = plain || (unsigned char)data[i] >= 32 || data[i] == '\n' || data[i] == '\t' ? data[i] : ' ';
  b->len += len;
}

static void an_note_text(const an_str *text) { // one more field
  an_note_add("\x1f", 1, true);
  if (text) an_note_add(text->data, (size_t)text->len, false);
}

static void an_note_part(char kind, int count, const int64_t *numbers, const an_str *text) {
  char all[200];
  int n = snprintf(all, sizeof all, "\x1e%c", kind);
  for (int i = 0; i < count; i++) n += snprintf(all + n, sizeof all - (size_t)n, "\x1f%lld", (long long)numbers[i]);
  an_note_add(all, (size_t)n, true);
  if (text) an_note_text(text);
}
#define AN_NOTE(kind, text, ...) an_note_part(kind, (int)(sizeof((int64_t[]){__VA_ARGS__}) / sizeof(int64_t)), (int64_t[]){__VA_ARGS__}, text)

static const an_str an_no_text = {-1, 0, ""};

// app.color("#0a5c4c"). The dark look gets a lighter one of the same kind.
static void an_app_color(int color) {
  an_rgb d = an_color_dark((an_rgb){color >> 16 & 255, color >> 8 & 255, color & 255}, AN_INK);
  if (color == an_wins.color) return;
  an_wins.color = color, an_wins.dark_color = d.r << 16 | d.g << 8 | d.b;
}

static const an_str *an_icon_wanted; // for the next button or tab
static void an_pane_icon_next(const an_str *name) { an_icon_wanted = name; }
static const an_str *an_icon_taken(void) {
  const an_str *name = an_icon_wanted;
  an_icon_wanted = NULL;
  return name;
}

// ---------- The tree of parts, as in window.h ----------

static void an_pane_free(an_pane_node *n) {
  for (an_pane_node *c = n->first, *next; c; c = next) next = c->next, an_pane_free(c), free(c);
  n->first = n->last = NULL;
  if (n->tick && n->tick->busy) n->tick->gone = true; else an_win_tick_free(n->tick);
  an_drop(n->event);
  an_drop(n->object);
  an_drop(n->items);
  an_drop(n->row);
  an_drop(n->swiped);
}

static void an_pane_hold(an_head **place, an_head *object) {
  if (*place == object) return;
  an_head *old = *place;
  *place = object ? an_share(object) : NULL;
  an_drop(old);
}

static struct { an_pane_node *node, *old; } an_pane_levels[64];
static int an_pane_depth;

static void an_pane_enter(an_pane_node *n) {
  if (an_pane_depth == 64) an_stop(0, "Too many columns and rows are inside each other");
  an_pane_levels[an_pane_depth].node = n, an_pane_levels[an_pane_depth++].old = n->first;
  n->first = n->last = NULL;
  an_pane_in = n;
}

static void an_pane_close(void) {
  for (an_pane_node *old = an_pane_levels[--an_pane_depth].old, *next; old; old = next) next = old->next, an_pane_free(old), free(old);
  an_pane_in = an_pane_depth ? an_pane_levels[an_pane_depth - 1].node : NULL;
}

static void an_pane_leave(void) {
  AN_NOTE('E', NULL, 0);
  an_pane_close();
}

static int an_pane_new_id(void) {
  static int last_id;
  return ++last_id;
}

static int64_t an_look_ink = AN_NO_COLOR, an_look_back = AN_NO_COLOR; // for the next part

static int64_t an_look_color(const an_str *s) {
  an_rgb c;
  return s && an_color_read(s->data, s->len, &c) ? (int64_t)c.r << 16 | (int64_t)c.g << 8 | c.b : AN_NO_COLOR;
}

// text("Late", color: "#b42318"): for the next part.
static void an_pane_look(const an_str *ink, const an_str *back) { an_look_ink = an_look_color(ink), an_look_back = an_look_color(back); }

typedef struct { an_pane_node *node; int64_t ink, back; } an_pane_new;
static an_pane_new an_pane_next(an_pane_kind kind, int site) {
  an_pane_node **link = &an_pane_levels[an_pane_depth - 1].old, *n;
  while (*link && ((*link)->site != site || (*link)->kind != kind)) link = &(*link)->next;
  if ((n = *link)) *link = n->next;
  else n = an_get(sizeof *n), *n = (an_pane_node){.kind = kind, .site = site, .id = an_pane_new_id(), .last_row = 40, .chosen = -1};
  n->next = NULL;
  if (an_pane_in->last) an_pane_in->last->next = n; else an_pane_in->first = n;
  an_pane_in->last = n;
  an_pane_new made = {n, an_look_ink, an_look_back};
  an_look_ink = an_look_back = AN_NO_COLOR;
  return made;
}

static an_pane_node *an_pane_find(an_pane_node *n, int id) {
  if (n->id == id) return n;
  for (an_pane_node *c = n->first, *found; c; c = c->next) if ((found = an_pane_find(c, id))) return found;
  return NULL;
}

// ---------- The parts, as the compiler calls them ----------

static int64_t an_pane_level_of(int64_t level) { return level < 1 ? 1 : level > 6 ? 6 : level; }
static int64_t an_pane_steps(int64_t n) { return n < 0 ? 0 : n > 2500 ? 2500 : n; }

static void an_pane_title(const an_str *title, bool large) { AN_NOTE('H', title, large); }

static void an_pane_place(bool row, int site, int64_t gap, int64_t padding, int64_t width) {
  an_pane_new n = an_pane_next(row ? AN_UI_ROW : AN_UI_COLUMN, site);
  AN_NOTE(row ? 'R' : 'C', NULL, n.node->id, an_pane_steps(gap), an_pane_steps(padding), an_pane_steps(width), n.back);
  an_pane_enter(n.node);
}

// `live` and `watch`. `key`: of the values that it uses
static void an_pane_live(int site, uint64_t key, an_head *event, bool watches) {
  an_pane_node *n = an_pane_next(AN_UI_TIMER, site).node;
  an_win_live_follow(&n->tick, key, watches);
  an_pane_hold(&n->event, event);
}

static void an_pane_timer(int site, int64_t every, an_head *event) {
  an_pane_node *n = an_pane_next(AN_UI_TIMER, site).node;
  every = every < 50 ? 50 : every > 1000000000000 ? 1000000000000 : every;
  if (!n->tick) n->tick = an_get(sizeof *n->tick), *n->tick = (an_win_tick){0};
  if (n->tick->every != every) n->tick->every = every, n->tick->next = an_net_ms() + every;
  an_pane_hold(&n->event, event);
}

static void an_pane_text(int site, const an_str *text, int64_t level, int64_t width) {
  an_pane_new n = an_pane_next(AN_UI_TEXT, site);
  AN_NOTE('T', text, n.node->id, level, an_pane_steps(width), n.ink, n.back);
}

static bool an_float_wanted; // for the next button: it stays at the bottom, over the parts
static const an_str an_float_mark = {-1, 1, "1"};
static void an_pane_floating_next(bool floating) { an_float_wanted = floating; }

static void an_pane_button(int site, const an_str *text, const an_str *kind, bool disabled, an_head *event, int64_t width, int key, const char *keys) {
  (void)key, (void)keys;
  an_pane_new n = an_pane_next(AN_UI_BUTTON, site);
  n.node->disabled = disabled;
  an_pane_hold(&n.node->event, event);
  int look = !kind || kind->len < 4 ? 0 : *kind->data == 'm' ? 1 : *kind->data == 'd' ? 2 : 3; // main, danger or plain
  AN_NOTE('B', text, n.node->id, look, disabled, an_pane_steps(width), n.ink, n.back, n.node->tick && n.node->tick->busy);
  an_note_text(an_icon_taken());
  an_note_text(an_float_wanted ? &an_float_mark : NULL);
  an_float_wanted = false;
}

#include "window_extra.h"

static const an_list *an_suggest_wanted; // for the next field
static void an_pane_suggest_next(const an_list *words) { an_suggest_wanted = words; }

static void an_pane_field(char kind, int site, const an_str *label, const an_str *type, const an_str *hint, int64_t rows, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_INPUT, site).node;
  n->disabled = disabled, n->place = place;
  an_pane_hold(&n->object, object);
  AN_NOTE(kind, label, n->id, disabled, an_pane_steps(width), n->turn, rows);
  an_note_text(type), an_note_text(hint), an_note_text(*place);
  const an_str *found[AN_SUGGEST_MOST];
  int count = n->turn ? an_suggest(an_suggest_wanted, *place, found) : 0; // only after a person wrote something
  an_suggest_wanted = NULL;
  for (int i = 0; i < count; i++) an_note_text(found[i]);
}

static void an_pane_input(int site, const an_str *label, const an_str *type, const an_str *hint, bool disabled, an_head *object, an_str **place, int64_t width) { an_pane_field('I', site, label ? label : &an_no_text, type, hint, 1, disabled, object, place, width); }

static void an_pane_textarea(int site, const an_str *label, int64_t rows, bool disabled, an_head *object, an_str **place, int64_t width) { an_pane_field('A', site, label ? label : &an_no_text, NULL, NULL, rows < 1 ? 5 : rows > 200 ? 200 : rows, disabled, object, place, width); }

static void an_pane_check(char kind, int site, const an_str *label, bool disabled, an_head *object, bool *place) {
  an_pane_node *n = an_pane_next(AN_UI_CHECKBOX, site).node;
  n->disabled = disabled, n->place = place;
  an_pane_hold(&n->object, object);
  AN_NOTE(kind, label ? label : &an_no_text, n->id, disabled, n->turn, *place);
}

static void an_pane_checkbox(int site, const an_str *label, bool disabled, an_head *object, bool *place, int key, const char *keys) { (void)key, (void)keys, an_pane_check('X', site, label, disabled, object, place); }
static void an_pane_switch(int site, const an_str *label, bool disabled, an_head *object, bool *place, an_head *event) {
  an_pane_check('W', site, label, disabled, object, place);
  an_pane_hold(&an_pane_in->last->event, event);
}

// card("Tea") { }
static void an_pane_card(int site, const an_str *title, int64_t gap) {
  an_pane_node *n = an_pane_next(AN_UI_CARD, site).node;
  AN_NOTE('F', NULL, n->id, an_pane_steps(gap));
  an_pane_enter(n);
  if (title) an_pane_text(site, title, 3, 0);
}

static void an_pane_icon(int site, const an_str *name, const an_str *label) {
  an_pane_new n = an_pane_next(AN_UI_ICON, site);
  AN_NOTE('G', name, n.node->id, n.ink);
  an_note_text(label);
}

// shimmer { }: the shapes of its parts, in grey
static void an_pane_shimmer(int site) {
  an_pane_node *n = an_pane_next(AN_UI_SHIMMER, site).node;
  AN_NOTE('s', NULL, n->id);
  an_pane_enter(n);
}

// tour([["New", "Press it to write a note"]]). The phone remembers which ones were shown.
static void an_pane_tour(const an_list *steps) {
  if (!steps->len) return;
  AN_NOTE('U', NULL, 0);
  for (int64_t i = 0; i < steps->len; i++) {
    const an_list *one = ((an_list **)steps->data)[i];
    for (int k = 0; k < 2; k++) an_note_text(k < one->len ? ((an_str **)one->data)[k] : NULL);
  }
}

// ---------- Pictures ----------

static const an_str *an_moves_wanted; // for the next picture
static void an_pane_moves_next(const an_str *name) { an_moves_wanted = name; }

static struct { const char *const *names; int count; } an_win_kept; // the pictures inside the app
static void an_win_pictures(const char *const *names, int count) { an_win_kept.names = names, an_win_kept.count = count; }

static void an_note_picture(const an_str *name) { // "#2": the third one of the app. Otherwise a file on the phone
  char number[20];
  for (int i = 0; name && i < an_win_kept.count; i++)
    if (strlen(an_win_kept.names[i]) == (size_t)name->len && !memcmp(an_win_kept.names[i], name->data, (size_t)name->len)) {
      int len = snprintf(number, sizeof number, "\x1f#%d", i);
      an_note_add(number, (size_t)len, true);
      return;
    }
  an_note_text(name);
}

static void an_pane_image(int site, const an_str *source, const an_str *label, int64_t width) {
  AN_NOTE('M', label ? label : &an_no_text, an_pane_next(AN_UI_IMAGE, site).node->id, an_pane_steps(width));
  an_note_picture(source), an_note_text(an_moves_wanted);
  an_moves_wanted = NULL;
}

// item("Ali", text: "Lahore", icon: "user", onClick: open)
static void an_pane_entry(int site, const an_str *title, const an_str *text, const an_str *icon, const an_str *image, an_head *event) {
  an_pane_node *n = an_pane_next(AN_UI_ENTRY, site).node;
  an_pane_hold(&n->event, event);
  AN_NOTE('N', title, n->id, event != NULL);
  an_note_text(text), an_note_text(icon), an_note_picture(image);
}

// ---------- Tabs ----------
// Directly in the screen they are at its bottom. Only the parts of the open one are made.

static void an_pane_tabs(int site) {
  bool bottom = an_pane_depth == 1;
  an_pane_node *n = an_pane_next(AN_UI_TABS, site).node;
  n->count = 0;
  AN_NOTE('Q', NULL, n->id, bottom, n->tab);
  an_pane_enter(n);
}

// drawer("My shop", text: "Lahore") { tab("Home") { } }: a menu at the side. Java opens and closes it. The parts between
// 'x' and its 'E' are those of the open tab, the others are in the menu.
static void an_pane_drawer(int site, const an_str *title, const an_str *text) {
  an_pane_node *n = an_pane_next(AN_UI_TABS, site).node;
  n->count = 0, n->is_drawer = true;
  AN_NOTE('y', title, n->id);
  an_note_text(text);
  an_pane_enter(n);
}

static bool an_pane_tab(int site, const an_str *title) {
  an_pane_node *all = an_pane_in;
  int at = all->count++;
  if (all->is_drawer) {
    an_pane_node *row = an_pane_next(AN_UI_ENTRY, site).node;
    row->set = 't', row->place = all, row->chosen = at;
    AN_NOTE('j', title, row->id, at == all->tab);
    an_note_text(an_icon_taken());
    if (at != all->tab) return false;
    an_pane_node *page = an_pane_next(AN_UI_COLUMN, site).node;
    AN_NOTE('x', NULL, page->id);
    an_pane_enter(page);
    return true;
  }
  AN_NOTE('J', title, all->id, at);
  an_note_text(an_icon_taken());
  if (at != all->tab) return false;
  an_pane_place(false, site, 3, 0, 0);
  return true;
}

static void an_pane_tabs_end(void) {
  an_pane_node *n = an_pane_in;
  an_pane_leave();
  if (n->tab && n->tab >= n->count) n->tab = n->count ? n->count - 1 : 0, an_wins.dirty = true; // the open one is gone: once more
}

static void an_pane_select(int site, const an_str *label, const an_list *options, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_SELECT, site).node;
  n->disabled = disabled, n->place = place;
  an_pane_hold(&n->object, object);
  an_pane_hold(&n->items, (an_head *)options);
  an_str **all = (an_str **)options->data;
  int64_t at = options->len - 1;
  while (at >= 0 && !an_same(all[at], *place)) at--;
  AN_NOTE('P', label ? label : &an_no_text, n->id, disabled, an_pane_steps(width), n->turn, at);
  for (int64_t i = 0; i < options->len; i++) an_note_text(all[i]);
}

// Only the rows that can be seen, and some around them, are made and sent. So a list can have very many items.
#define AN_ROWS_MORE 40
static bool an_pane_is_item(const an_pane_node *n, int64_t at, const void *item) {
  const an_list *all = (const an_list *)n->items;
  if (at < 0 || at >= all->len) return false;
  const void *one = ((void **)all->data)[at];
  return one == item || (n->of_text && an_same(one, item));
}

static an_str *an_pane_row_text(an_pane_node *n, int64_t at) { // to release, when `row` made it
  void *item = ((void **)((an_list *)n->items)->data)[at];
  return n->row ? ((an_str *(*)(an_head *, void *))((an_fn *)n->row)->code)(n->row, item) : item;
}

static an_head *an_list_text, *an_list_icon, *an_list_group; // for the next list
static const an_str *an_list_empty;
static an_head *an_list_swipe;
static bool an_list_letters;
static void an_pane_letters_next(bool want) { an_list_letters = want; }

// letters: true. "A0", "B12" and so on: each first letter with its first row.
static void an_note_letters(const an_pane_node *n, int64_t count) {
  an_note_add("\x1f", 1, true);
  char last[8] = "";
  for (int64_t i = 0, all = 0; an_list_letters && i < count && i < 5000 && all < 100; i++) {
    an_str *text = an_pane_row_text(n, i);
    char now[8] = "", number[24];
    int size = 1;
    while (size < text->len && size < 4 && ((unsigned char)text->data[size] & 0xC0) == 0x80) size++;
    if (text->len && (unsigned char)*text->data > 32) memcpy(now, text->data, (size_t)size);
    if (n->row) an_release(text);
    if (!*now || !strcmp(now, last)) continue;
    strcpy(last, now);
    an_note_add(now, strlen(now), true);
    an_note_add(number, (size_t)snprintf(number, sizeof number, "%lld\n", (long long)i), true);
    all++;
  }
  an_list_letters = false;
}

static void an_pane_list_more(an_head *text, an_head *icon, const an_str *empty, an_head *group, an_head *swipe) { an_list_text = text, an_list_icon = icon, an_list_empty = empty, an_list_group = group, an_list_swipe = swipe; }

static void an_note_row(an_head *from, void *item) {
  if (!from) return;
  an_str *text = ((an_str *(*)(an_head *, void *))((an_fn *)from)->code)(from, item);
  an_note_text(text);
  an_release(text);
}

static void an_pane_list(int site, const an_list *columns, an_list *items, bool of_text, an_head *row, an_head *object, void *place, an_head *event, const an_str *label, int64_t width, int64_t height, bool table, bool sorts) {
  (void)columns, (void)table, (void)sorts;
  an_pane_node *n = an_pane_next(AN_UI_LIST, site).node;
  an_pane_hold(&n->items, (an_head *)items);
  an_pane_hold(&n->row, row);
  an_pane_hold(&n->event, event);
  an_pane_hold(&n->object, object);
  an_pane_hold(&n->swiped, an_list_swipe);
  n->of_text = of_text, n->place = place;
  const void *want = place ? *(void **)place : NULL;
  if (!want) n->chosen = -1;
  else if (!an_pane_is_item(n, n->chosen, want)) for (n->chosen = (int)items->len - 1; n->chosen >= 0 && !an_pane_is_item(n, n->chosen, want);) n->chosen--;
  int64_t from = n->first_row - AN_ROWS_MORE, to = n->last_row + AN_ROWS_MORE;
  if (to > items->len) to = items->len;
  if (from > to - AN_ROWS_MORE) from = to - AN_ROWS_MORE;
  if (from < 0) from = 0;
  AN_NOTE('L', label ? label : &an_no_text, n->id, an_pane_steps(width), an_pane_steps(height), event || place, items->len, n->chosen, from, (an_list_text ? 1 : 0) + (an_list_icon ? 2 : 0) + (an_list_group ? 4 : 0) + (an_list_swipe ? 8 : 0));
  an_note_text(an_list_empty);
  an_note_letters(n, items->len);
  for (int64_t i = from; i < to; i++) {
    an_str *text = an_pane_row_text(n, i);
    an_note_text(text);
    if (n->row) an_release(text);
    an_note_row(an_list_text, ((void **)items->data)[i]);
    an_note_row(an_list_icon, ((void **)items->data)[i]);
    an_note_row(an_list_group, ((void **)items->data)[i]);
  }
  an_list_text = an_list_icon = an_list_group = an_list_swipe = NULL, an_list_empty = NULL;
}

// Everything else that a phone has. Its values go to Java as they are, see Own in Main.java.
static void an_note_number(double value) {
  char text[40];
  int len = snprintf(text, sizeof text, "\x1f%.12g", value != value || value > 1e300 || value < -1e300 ? 0 : value);
  an_note_add(text, (size_t)len, true);
}

static void an_note_list(const an_list *all, bool numbers) {
  int64_t count = !all ? 0 : all->len > 2000 ? 2000 : all->len;
  for (int64_t i = 0; i < count; i++) if (numbers) an_note_number(((const double *)all->data)[i]); else an_note_text(((an_str **)all->data)[i]);
}

static void an_pane_more(int site, const an_pane_much *m) {
  an_pane_node *n = an_pane_next(AN_UI_MORE, site).node;
  n->disabled = m->disabled, n->set = m->set, n->place = m->place;
  an_pane_hold(&n->event, m->event);
  an_pane_hold(&n->object, m->object);
  double value = m->set == 'i' ? (double)*(int64_t *)m->place : m->value;
  bool on = m->set == 'b' ? *(bool *)m->place : m->event ? n->tick && n->tick->busy : m->on;
  const an_list *texts = m->texts, *chosen = m->set == 'l' ? *(an_list **)m->place : m->also;
  bool pictures = !strcmp(m->name, "gallery");
  int64_t counts[3] = {texts ? texts->len : 0, m->numbers ? m->numbers->len : 0, chosen ? chosen->len : 0}, both[2];
  if (m->set == 'r') an_more_both(m, both), counts[1] = 2;
  for (int i = 0; i < 3; i++) if (counts[i] > 2000) counts[i] = 2000;
  char name[40];
  int len = snprintf(name, sizeof name, "\x1f%s", m->name);
  AN_NOTE('w', NULL, n->id, m->disabled, n->turn, on);
  an_note_add(name, (size_t)len, true);
  if (!strcmp(m->name, "qr")) { // the squares, row after row
    static an_qr q;
    if (m->text->len <= AN_QR_BYTES && an_qr_make(&q, (const unsigned char *)m->text->data, (int)m->text->len)) {
      value = q.size;
      an_note_add("\x1f", 1, true);
      for (int y = 0; y < q.size; y++) for (int x = 0; x < q.size; x++) an_note_add(q.dark[y][x] ? "1" : "0", 1, true);
    } else an_note_text(&an_no_text);
  } else an_note_text(m->text);
  an_note_text(m->label), !strcmp(m->name, "compare") ? an_note_picture(m->kind) : an_note_text(m->set == 's' ? *(an_str **)m->place : m->kind), an_note_picture(m->image);
  an_note_number(value), an_note_number(m->min), an_note_number(m->max), an_note_number(m->step);
  for (int i = 0; i < 3; i++) an_note_number((double)counts[i]);
  for (int64_t i = 0; pictures && i < counts[0]; i++) an_note_picture(((an_str **)texts->data)[i]);
  if (!pictures) an_note_list(texts, false);
  if (m->set == 'r') an_note_number((double)both[0]), an_note_number((double)both[1]);
  else an_note_list(m->numbers, true);
  an_note_list(chosen, false);
}

// grid(columns: 2) { }, and with 0 columns: shelf { }
static void an_pane_cells(int site, int64_t columns) {
  an_pane_node *n = an_pane_next(AN_UI_PLACE, site).node;
  AN_NOTE('g', NULL, n->id, columns < 0 ? 1 : columns > 12 ? 12 : columns);
  an_pane_enter(n);
}

static bool an_pane_sheet(int site, const an_str *title, an_head *object, bool *place) {
  if (!*place) return false;
  an_pane_node *n = an_pane_next(AN_UI_SHEET, site).node;
  n->set = 'b', n->place = place;
  an_pane_hold(&n->object, object);
  AN_NOTE('e', title ? title : &an_no_text, n->id);
  an_pane_enter(n);
  return true;
}

static bool an_pane_opens(int site, const an_str *title, bool open) {
  an_pane_node *n = an_pane_next(AN_UI_OPENS, site).node;
  if (!n->started) n->started = true, n->tab = open;
  AN_NOTE('a', title, n->id, n->tab);
  an_pane_enter(n);
  if (n->tab) return true;
  an_pane_leave();
  return false;
}

static void an_pane_divider(int site) { AN_NOTE('D', NULL, an_pane_next(AN_UI_DIVIDER, site).node->id); }

// ---------- Screens ----------

// Details(note).open(). Takes the state over.
static void an_win_open(an_head *state, bool (*make)(an_head *), void (*show)(an_head *)) {
  an_win *w = an_get(sizeof *w), **last = &an_wins.first;
  *w = (an_win){.state = state, .make = make, .show = show, .id = an_pane_new_id(), .opened_at = an_net_ms(), .making = true};
  while (*last) last = &(*last)->next;
  *last = w;
  if (show == an_wins.login_show) an_wins.signed_in = false;
  an_win_start(w, NULL, NULL, false);
}

// close()
static void an_win_close(const an_head *state) {
  for (an_win *w = an_wins.first; w; w = w->next) if (w->state == state) w->closing = true;
}

static void an_win_free(an_win *w) {
  an_pane_free(&w->root);
  an_release(w->failed);
  an_drop(w->state);
  free(w);
}

// One that takes long to open, or could not open, is shown too.
static bool an_win_seen(const an_win *w) { return !w->closing && (w->ready || w->waited || w->failed); }

static an_win *an_win_top(void) {
  an_win *top = NULL;
  for (an_win *w = an_wins.first; w; w = w->next) if (an_win_seen(w)) top = w;
  return top;
}

// Runs the code of the top screen. When something is different from the last time, the loop sends it to Java.
static void an_win_show(void) {
  an_win *w = an_win_top();
  if (!w) return;
  int64_t open = 0;
  for (an_win *o = an_wins.first; o; o = o->next) open += an_win_seen(o);
  an_wins.now.len = 0;
  an_note_add("S", 1, true);
  AN_NOTE('O', NULL, w->id, open);
  for (an_win *o = an_wins.first; o; o = o->next) if (an_win_seen(o)) AN_NOTE('K', NULL, o->id); // their views are kept
  AN_NOTE('Y', NULL, an_wins.color, an_wins.dark_color);
  an_pane = w;
  w->want_dark = -1, w->want_on = w->want_turned = false, w->want_light = 0;
  an_pane_enter(&w->root);
  if (w->ready) w->show(w->state);
  else {
    for (const an_win *o = an_wins.first; o; o = o->next) if (o->ready && !o->closing) w->want_dark = o->want_dark; // as the screen before
    AN_NOTE('V', w->failed ? w->failed : &an_no_text, w->id, w->failed != NULL);
  }
  an_pane_close();
  AN_NOTE('Z', NULL, w->want_dark, w->want_on, w->want_turned, w->want_light < 0 ? 0 : w->want_light > 100 ? 100 : w->want_light);
  an_pane = NULL;
  an_note *now = &an_wins.now, *last = &an_wins.last;
  if (now->len == last->len && !memcmp(now->data, last->data, now->len)) return;
  an_note swap = *now;
  *now = *last, *last = swap;
  an_wins.fresh = true;
}

// ---------- One loop for the person and for the tasks ----------

static int an_wins_timers(int64_t now, int ms) { // starts what must start now, and gives how long to wait at most
  for (an_win *w = an_wins.first; w; w = w->next) {
    if (!w->ready && !w->closing && !w->waited && !w->failed) { // after a moment, a person sees that something happens
      if (now >= w->opened_at + 300) w->waited = an_wins.dirty = true, ms = 0;
      else if (w->opened_at + 300 - now < ms) ms = (int)(w->opened_at + 300 - now);
    }
    if (!w->ready || w->closing) continue;
    for (an_pane_node *n = w->root.first; n; n = n->next) {
      an_win_tick *t = n->tick;
      if (!t || n->kind != AN_UI_TIMER) continue;
      if (t->live) {
        int64_t at = t->busy ? INT64_MAX : an_win_live_next(t);
        if (at <= now) t->busy = true, an_win_start(NULL, n->event, NULL, false)->tick = t, ms = 0;
        else if (at - now < ms) ms = (int)(at - now);
        continue;
      }
      if (t->next <= now) {
        t->next += t->every;
        if (t->next <= now) t->next = now + t->every; // the phone was asleep, or busy
        if (!t->busy) t->busy = true, an_win_start(NULL, n->event, NULL, false)->tick = t, ms = 0;
      }
      if (t->next - now < ms) ms = (int)(t->next - now);
    }
  }
  return ms;
}

static void an_pane_put(an_pane_node *n, an_str *text) { // the state gets a new text
  an_str *old = *(an_str **)n->place;
  *(an_str **)n->place = text;
  an_release(old);
}

// A tap on a button. While its function waits for something, more taps do nothing.
static void an_pane_press(an_pane_node *n) {
  if (!n->tick) n->tick = an_get(sizeof *n->tick), *n->tick = (an_win_tick){0};
  if (n->tick->busy) n->tick->again += n->tick->again < 50;
  else n->tick->busy = true, an_win_start(NULL, n->event, NULL, false)->tick = n->tick;
}

static void an_pane_tap(an_win *top, const an_tap *t) {
  an_pane_node *n = t->id ? an_pane_find(&top->root, t->id) : NULL;
  if (!t->id && top != an_wins.first) top->closing = true;
  if (t->id == -1 && top->failed && !top->making) { // try again
    an_release(top->failed);
    top->failed = NULL, top->waited = false, top->making = true, top->opened_at = an_net_ms();
    an_win_start(top, NULL, NULL, false);
  }
  if (!n || n->disabled) return;
  const an_list *all = (const an_list *)n->items;
  if (t->what == 'T' && n->kind == AN_UI_ENTRY && n->set == 't') ((an_pane_node *)n->place)->tab = n->chosen;
  else if (t->what == 'T' && (n->kind == AN_UI_BUTTON || n->kind == AN_UI_ENTRY) && n->event) an_pane_press(n);
  else if (t->what == 'T' && n->kind == AN_UI_MORE && n->event) an_pane_press(n);
  else if (t->what == 'T' && n->kind == AN_UI_OPENS) n->tab = !n->tab;
  else if (t->what == 'V' && n->set && (n->kind == AN_UI_MORE || n->kind == AN_UI_SHEET)) {
    an_str *text = an_new_text(t->len);
    memcpy(text->data, t->text, (size_t)t->len);
    n->turn = t->a;
    an_more_put(n->set, n->place, t->b, text);
    an_release(text);
  } else if (t->what == 'W' && n->kind == AN_UI_INPUT) {
    an_str *text = an_new_text(t->len);
    memcpy(text->data, t->text, (size_t)t->len);
    n->turn = t->a;
    an_pane_put(n, text);
  } else if (t->what == 'C' && n->kind == AN_UI_CHECKBOX) n->turn = t->a, *(bool *)n->place = t->b != 0, n->event ? an_pane_press(n) : (void)0;
  else if (t->what == 'P' && n->kind == AN_UI_SELECT) {
    n->turn = t->a;
    if (t->b >= 0 && t->b < all->len) an_pane_put(n, an_keep(((an_str **)all->data)[t->b]));
  } else if (t->what == 'P' && n->kind == AN_UI_TABS) {
    if (t->b >= 0 && t->b < n->count) n->tab = t->b;
  } else if (t->what == 'S' && n->kind == AN_UI_LIST) n->first_row = t->a, n->last_row = t->b;
  else if ((t->what == 'R' || t->what == 'D') && n->kind == AN_UI_LIST && t->a >= 0 && t->a < all->len) {
    an_str *text = an_pane_row_text(n, t->a);
    bool same = text->len == t->len && !memcmp(text->data, t->text, (size_t)t->len); // the list can have changed under the finger
    if (n->row) an_release(text);
    if (!same) return;
    void *item = ((void **)all->data)[t->a];
    if (t->what == 'D') {
      if (n->swiped) an_win_start(NULL, n->swiped, item, n->of_text);
      return;
    }
    if (n->place && n->of_text) an_pane_put(n, an_keep(item));
    else if (n->place) an_pane_hold(n->place, item);
    if (n->event) an_win_start(NULL, n->event, item, n->of_text);
  }
}

// ---------- What a task asks Java ----------

typedef struct an_java_wait {
  struct an_java_wait *next;
  an_task *task;
  int id, status, len;
  bool done;
  char *text; // of the system: Java's news comes outside of the task
} an_java_wait;
static an_java_wait *an_java_waits;

static void an_java_forget(void *data) {
  an_java_wait **at = &an_java_waits, *w = data;
  while (*at && *at != w) at = &(*at)->next;
  if (*at) *at = w->next;
  (free)(w->text);
  (free)(w);
}

static void an_java_answered(const an_tap *t) {
  if (t->what == 'H' && t->b) an_wins.signed_in = true;
  for (an_java_wait *w = an_java_waits; w; w = w->next) {
    if (w->id != t->id || w->done) continue;
    w->text = (malloc)((size_t)t->len + 1);
    if (!w->text) an_no_memory();
    memcpy(w->text, t->text, (size_t)t->len);
    w->len = t->len, w->status = t->a, w->done = true;
    an_wake(w->task);
    return;
  }
}

static void an_wins_taps(void) {
  pthread_mutex_lock(&an_java.lock);
  an_tap *t = an_java.first;
  an_java.first = an_java.last = NULL;
  pthread_mutex_unlock(&an_java.lock);
  if (!t) return;
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  for (an_tap *next; t; t = next) {
    next = t->next;
    an_win *top = an_win_top();
    if (t->what == 'H' || t->what == 'A') an_java_answered(t);
    else if (t->what == 'U') an_undo_now();
    else if (t->what == 'J') an_phone_job_start(t->a);
    else if (t->what == 'M') { // now a person opens it
      if (an_app_hidden) an_app_hidden = false, an_app_open(), an_wins.dirty = true;
    }
    else if (t->what == 'N') { // a notification: the text of an_open_make, and the answer behind it
      if (an_open_screen && t->a >= 0 && t->a <= t->len) an_open_screen(&(an_open_from){t->text, t->text + t->a, t->a, t->len - t->a}), an_wins.dirty = true;
    }
    else if (top) an_pane_tap(top, t), an_wins.dirty = true;
    (free)(t);
  }
  an_owner_use(owner);
}

// Lets the tasks work. When they did something, the screen is made again, but not more than about 60 times a second.
static void an_wins_step(int ms) {
  an_wins.rounds++;
  int64_t now = an_net_ms(), next = an_wins.shown_at + 15;
  ms = an_wins_timers(now, ms);
  if (an_wins.dirty) {
    if (now >= next) an_wake(an_wins.main);
    else if (next - now < ms) ms = (int)(next - now);
  }
  int64_t before = an_loop.turns;
  an_loop_step(ms);
  if (an_loop.turns != before + (an_wins.turns != 0)) an_wins.dirty = true;
  an_wins.turns = 0;
}

// When the Login screen closes, the screens that waited for it start again. Without a login they say so, with "Try again".
static void an_win_after_login(void) {
  bool closes = false;
  for (const an_win *w = an_wins.first; w; w = w->next) closes |= w->closing && an_wins.login_show && w->show == an_wins.login_show;
  for (an_win *w = an_wins.first; w && closes; w = w->next) {
    if (!w->waits) continue;
    w->waits = false;
    if (w->closing) continue;
    w->waited = false, w->opened_at = an_net_ms();
    if (an_wins.signed_in) w->making = true, an_win_start(w, NULL, NULL, false);
    else w->failed = an_from_c("Please sign in first");
  }
}

static bool an_wins_run(void *open_main) {
  an_task *me = an_wins.main = an_task_now;
  an_app_open = (void (*)(void))open_main;
  if (!an_app_hidden) an_app_open();
  if (an_app_started && !an_app_hidden) an_app_started();
  while (an_wins.first || an_app_hidden) {
    an_park(0, false);
    an_wins.turns = 1; // this one is not a reason to show them again
    an_wins.dirty = false;
    an_win_after_login();
    an_win_show();
    for (an_win **at = &an_wins.first, *w; (w = *at);) if (w->closing && !w->making) *at = w->next, an_win_free(w); else at = &w->next;
    for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
    an_wins.shown_at = an_net_ms();
  }
  for (int64_t until = an_net_ms() + 3000; me->left;) // what still runs, such as saving, gets a moment to finish
    if ((an_park(until, false) || (until && an_net_ms() >= until)) && me->left) {
      for (an_task *c = me->children; c; c = c->brother) an_cancel(c);
      until = 0;
    }
  for (an_win *w; (w = an_wins.first);) an_wins.first = w->next, an_win_free(w);
  for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
  free(an_wins.now.data), free(an_wins.last.data);
  an_undo_forget();
  an_check_owner(0);
  return true;
}

// ---------- Notifications ----------
// These words are used in tasks, so they wait here until the loop gives them to Java. Java does the rest, see Later in Main.java.

typedef struct an_news { struct an_news *next; size_t len; char text[]; } an_news;
static an_news *an_news_first, **an_news_end = &an_news_first;

static void an_news_add(char kind, const char *numbers, const an_str *const *texts, int count) {
  size_t len = 1 + strlen(numbers);
  for (int i = 0; i < count; i++) len += 1 + (texts[i] ? (size_t)texts[i]->len : 0);
  an_news *n = (malloc)(sizeof *n + len);
  if (!n) an_no_memory();
  char *p = n->text;
  *p++ = kind;
  for (const char *c = numbers; *c; c++) *p++ = *c;
  for (int i = 0; i < count; i++) {
    *p++ = '\x1f';
    for (int64_t k = 0; texts[i] && k < texts[i]->len; k++) *p++ = (unsigned char)texts[i]->data[k] >= 32 || texts[i]->data[k] == '\n' ? texts[i]->data[k] : ' ';
  }
  n->next = NULL, n->len = len;
  *an_news_end = n, an_news_end = &n->next;
}

// Gives the status, or 0 without an answer. `more`: after the number of the question. `ms`: how long to wait at most, or 0.
static int an_java_ask(char kind, const char *more, const an_str *const *texts, int count, int64_t ms, an_str **answer) {
  static int last;
  char numbers[40];
  an_java_wait *w = (malloc)(sizeof *w);
  if (!w) an_no_memory();
  *w = (an_java_wait){.next = an_java_waits, .task = an_task_now, .id = ++last};
  an_java_waits = w;
  an_end *end = an_on_end(an_java_forget, w);
  if (!end) an_no_memory();
  snprintf(numbers, sizeof numbers, "%d%s", w->id, more);
  an_news_add(kind, numbers, texts, count);
  for (int64_t until = ms ? an_net_ms() + ms : 0; !w->done && (!ms || an_net_ms() < until);) an_park(until, true);
  int status = w->status;
  if (w->done && an_utf8_ok(w->text, w->len)) {
    *answer = an_new_text(w->len);
    if (w->len) memcpy((*answer)->data, w->text, (size_t)w->len);
  }
  an_end_done(end, true);
  return status;
}

static void an_news_send(void) {
  for (an_news *n; (n = an_news_first); (free)(n)) {
    if (!(an_news_first = n->next)) an_news_end = &an_news_first;
    an_java_tell(n->text, n->len);
  }
}

static void an_notice_add(char way, const char *numbers, const an_str *name, const an_notice *n) { // see Later.show in Main.java
  char more[40], inside[40];
  int kept = -1;
  for (int i = 0; n->image && i < an_win_kept.count; i++) if (strlen(an_win_kept.names[i]) == (size_t)n->image->len && !memcmp(an_win_kept.names[i], n->image->data, (size_t)n->image->len)) kept = i;
  snprintf(more, sizeof more, "%s%lld", n->quiet ? "q" : "", (long long)(n->progress > 100 ? 100 : n->progress));
  snprintf(inside, sizeof inside, "#%d", kept);
  an_str *how = an_from_c(more), *image = an_from_c(kept < 0 ? "" : inside), *buttons = an_notice_buttons(n);
  an_news_add(way, numbers, (const an_str *[]){name, n->title, n->text, n->open, n->kind, how, kept < 0 ? n->image : image, buttons, n->reply}, 9);
  an_release(how), an_release(image), an_release(buttons);
}
static void an_notify(const an_notice *n) { an_notice_add('N', "", n->name, n); }
static void an_remind(const an_notice *n, int64_t when, char every) {
  char numbers[40];
  snprintf(numbers, sizeof numbers, "%lld\x1f%c", (long long)when, every ? every : '-');
  an_notice_add('R', numbers, n->name ? n->name : n->title, n);
}
static void an_remind_stop(const an_str *name) { an_news_add('C', "", &name, 1); }

static void an_toast(const an_str *text, an_head *undo, const an_str *button) {
  an_undo_forget();
  if (!undo) return an_news_add('T', "", &text, 1);
  an_undo_event = an_share(undo);
  an_str *own = button ? NULL : an_from_c("Undo");
  an_news_add('T', "", (const an_str *[]){text, button ? button : own}, 2);
  an_release(own);
}
static void an_celebrate(void) { an_news_add('F', "", NULL, 0); }

// The camera, photos and the microphone: the name of the new file, or NULL. See Phone.java.
static an_str *an_device_ask(const char *what) {
  an_str *name = NULL;
  if (an_java_ask('D', what, NULL, 0, 0, &name) == 1 && name) return name;
  if (name) an_release(name);
  return NULL;
}
static an_str *an_camera(void) { return an_device_ask("\x1f" "1"); }
static an_str *an_choose_photo(void) { return an_device_ask("\x1f" "2"); }
static an_str *an_record(void) { return an_device_ask("\x1f" "3"); }

static void an_sound_play(const an_str *name) {
  char inside[20];
  for (int i = 0; i < an_win_kept.count; i++) {
    if (strlen(an_win_kept.names[i]) != (size_t)name->len || memcmp(an_win_kept.names[i], name->data, (size_t)name->len)) continue;
    snprintf(inside, sizeof inside, "\x1f#%d", i);
    an_news_add('P', inside, NULL, 0);
    return;
  }
  an_news_add('P', "", &name, 1);
}
static void an_sound_stop(void) { an_news_add('P', "\x1f", NULL, 0); }

// The rest of the phone, see Phone.told and Phone.ask.
static void an_device_copy(const an_str *text) { an_news_add('G', "copy", &text, 1); }
static void an_device_share(const an_str *text) { an_news_add('G', "share", &text, 1); }
static void an_device_print(const an_str *title, const an_str *text) { an_news_add('G', "print", (const an_str *[]){title, text}, 2); }
static void an_device_buzz(void) { an_news_add('G', "buzz", NULL, 0); }
static bool an_device_place(double *latitude, double *longitude, int64_t *within) {
  an_str *text = an_device_ask("\x1f" "4");
  int meters = 0;
  char all[100] = ""; // a text does not end with a 0
  if (text) snprintf(all, sizeof all, "%.*s", (int)text->len, text->data);
  bool found = text && sscanf(all, "%lf %lf %d", latitude, longitude, &meters) == 3;
  if (text) an_release(text);
  *within = meters;
  return found;
}
static void an_device_speak(const an_str *text) { an_news_add('G', "say", &text, 1); }
static void an_app_shared(const an_str *open) { an_news_add('G', "takes", &open, 1); }
static void an_app_shortcut(const char *name, const an_str *open) {
  an_str *words = an_from_c(name);
  an_news_add('G', "shortcut", (const an_str *[]){words, open}, 2);
  an_release(words);
}
static void an_app_phone(int shortcuts, int lock_after) { // after the shortcuts, so that old ones go away
  char numbers[60];
  snprintf(numbers, sizeof numbers, "app\x1f%d\x1f%d", shortcuts, lock_after);
  an_news_add('G', numbers, NULL, 0);
  char jobs[200] = "jobs";
  for (int i = 0; i < an_phone_job_count; i++) snprintf(jobs + strlen(jobs), sizeof jobs - strlen(jobs), "\x1f%lld", (long long)an_phone_jobs[i].seconds);
  if (an_phone_job_count) an_news_add('G', jobs, NULL, 0);
  an_news_send(); // before the first screen can be seen
}
static void an_phone_worked(int which) {
  char number[30];
  snprintf(number, sizeof number, "worked\x1f%d", which);
  an_news_add('G', number, NULL, 0);
}
static bool an_device_saving_power(void) {
  an_str *text = an_device_ask("\x1f" "8");
  bool saving = text != NULL;
  if (text) an_release(text);
  return saving;
}
static bool an_device_can_notify(void) {
  an_str *text = an_device_ask("\x1f" "7");
  bool can = text != NULL;
  if (text) an_release(text);
  return can;
}
static bool an_device_unlock(const an_str *why) {
  an_str *text = NULL;
  bool open = an_java_ask('D', "\x1f" "5", &why, 1, 0, &text) == 1;
  if (text) an_release(text);
  return open;
}

// See Phone.java
static an_str *an_device_ask_with(const char *what, int count, const an_str *const *texts) {
  an_str *text = NULL;
  if (an_java_ask('D', what, texts, count, 0, &text) == 1 && text) return text;
  if (text) an_release(text);
  return NULL;
}
static bool an_device_did(an_str *text) { return text && (an_release(text), true); }
static bool an_saved_give(const an_str *name) { return an_device_did(an_device_ask_with("\x1f" "9", 1, &name)); }
static bool an_saved_take(void) { return an_device_did(an_device_ask("\x1f" "10")); }
static an_str *an_device_listen(void) { return an_device_ask("\x1f" "11"); }
static an_str *an_update_get(const char *url) {
  an_str *at = an_from_c(url), *text = an_device_ask_with("\x1f" "12", 1, (const an_str *[]){at});
  an_release(at);
  return text;
}
static void an_update_ask(const char *title, const char *words, const char *url) {
  an_str *a = an_from_c(title), *b = an_from_c(words), *c = an_from_c(url);
  an_device_did(an_device_ask_with("\x1f" "13", 3, (const an_str *[]){a, b, c}));
  an_release(a), an_release(b), an_release(c);
}
#include "window_saved.h"

static void an_java_icons(void);

// Opens the first screen, and comes back when all are closed.
static void an_run_windows(void (*open_main)(void), bool phone) {
  (void)phone;
  an_on_stop = an_win_stop;
  an_java_icons();
  an_main_job m = {.run = an_wins_run, .data = (void *)open_main};
  an_root *r = an_root_start(&(an_limits){.memory = INT64_MAX / 2, .big_stack = true}, an_main_run, &m, an_main_finished);
  if (!r) an_stop(0, "The program could not start its first task");
  r->memory.stop = NULL; // a mistake ends the program, as everywhere outside requests
  while (!m.ended) {
    an_wins_step(1000);
    if (an_wins.fresh && !m.ended) an_wins.fresh = false, an_java_tell(an_wins.last.data, an_wins.last.len);
    an_wins_taps();
    if (an_news_first) an_news_send();
  }
  an_news_send();
  if (!an_loop_end(10000)) an_stop(0, "Some work did not stop in time");
}

// ---------- The start ----------

// The lines of all icons, once: name, x, y, x, y, ... in hundredths. A minus sign alone lifts the pen.
static void an_icon_note(void *to, float x, float y, bool start) {
  (void)to;
  char all[60];
  int n = snprintf(all, sizeof all, "%s\x1f%d\x1f%d", start ? "\x1f-" : "", (int)(x * 100 + 0.5f), (int)(y * 100 + 0.5f));
  an_note_add(all, (size_t)n, true);
}

static void an_java_icons(void) {
  an_note_add("I", 1, true);
  for (int i = 0; i < AN_ICON_COUNT; i++) {
    an_note_add("\x1e", 1, true);
    an_note_add(an_icons[i].name, strlen(an_icons[i].name), true);
    an_icon_lines(i, an_icon_note, NULL);
  }
  an_java_tell(an_wins.now.data, an_wins.now.len);
  free(an_wins.now.data);
  an_wins.now = (an_note){0};
}

int an_app_main(void); // `main` of the program, see build_android.h in the compiler

static void *an_app_run(void *unused) {
  (void)unused;
  an_on_stop = an_win_stop; // also a mistake before the first screen is shown to the person
  int result = an_app_main();
  __android_log_print(ANDROID_LOG_INFO, "asaan", "The app ended: %d", result);
  an_java_tell("Q", 1);
  (*an_java.vm)->DetachCurrentThread(an_java.vm);
  return NULL;
}

// What the program prints goes to the log of the phone: adb logcat -s asaan
static void *an_app_output(void *from) {
  char line[1000];
  FILE *in = fdopen((int)(intptr_t)from, "r");
  while (in && fgets(line, sizeof line, in)) line[strcspn(line, "\n")] = 0, __android_log_write(ANDROID_LOG_INFO, "asaan", line);
  return NULL;
}

JNIEXPORT void Java_asaan_app_Main_start(JNIEnv *e, jclass c, jstring folder, jboolean hidden) {
  an_app_hidden = hidden;
  int both[2];
  pthread_t thread;
  pthread_attr_t how;
  (*e)->GetJavaVM(e, &an_java.vm);
  an_java.main = (*e)->NewGlobalRef(e, c);
  an_java.tell = (*e)->GetStaticMethodID(e, c, "tell", "([B)V");
  const char *path = (*e)->GetStringUTFChars(e, folder, NULL);
  if (path && chdir(path)) __android_log_print(ANDROID_LOG_ERROR, "asaan", "No folder for the files of the app");
  if (path) setenv("HOME", path, 1), setenv("TMPDIR", path, 1), (*e)->ReleaseStringUTFChars(e, folder, path);
  pthread_attr_init(&how);
  pthread_attr_setdetachstate(&how, PTHREAD_CREATE_DETACHED);
  if (!pipe2(both, O_CLOEXEC) && !pthread_create(&thread, &how, an_app_output, (void *)(intptr_t)both[0])) dup2(both[1], 1), dup2(both[1], 2), setvbuf(stdout, NULL, _IOLBF, 1000); // each line at once
  pthread_attr_setstacksize(&how, 8 << 20);
  pthread_create(&thread, &how, an_app_run, NULL);
  pthread_attr_destroy(&how);
}
#endif
