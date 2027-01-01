// live orders = try await getOrders() in a screen, and `watch`. Part of window.h and window_android.h.
//
// After the first values, the line runs again each time that something changed. A line that calls a `server fn` asks with
// ?live=..., and then the server only answers when a table that the function reads has changed, or after 25 seconds (see
// an_live_call in live.h). A line that reads tables of the app itself runs again after a change of a table. When the value of a
// `state` in the line changes, it runs at once, and an old answer that comes later is thrown away.
#ifndef AN_WINDOW_LIVE_H
#define AN_WINDOW_LIVE_H

static void (*an_app_started)(void), (*an_app_looks)(void); // app.update(...), see window_saved.h

typedef struct an_win_live {
  struct an_win_live *next;   // of those that run now
  struct an_win_tick *tick;
  an_task *task;
  bool watches, fires;        // `watch`, and its value has changed
  bool quick;                 // the server did not wait
  uint64_t key;               // of the values that it uses
  int64_t rest, asked, data;  // not before; the last time; the changes of the tables of the app then
  int calls, had;             // of a `server fn`: now, and the last time
  char seen[1100];            // what the server said: which tables, and how they were
} an_win_live;

typedef struct an_win_tick { int64_t every, next; bool busy, gone; int again; an_win_live *live; } an_win_tick; // again: taps while it was busy

static an_win_live *an_win_lives;

static void an_win_tick_free(an_win_tick *t) {
  if (t && t->live) free(t->live);
  free(t);
}

static int64_t an_win_data_now(void) {
  int64_t all = 0;
#ifdef AN_DATA_TABLES
  for (int i = 0; i <= AN_DATA_TABLES; i++) all += __atomic_load_n(&an_data_versions[i], __ATOMIC_SEQ_CST);
#endif
  return all;
}

static uint64_t an_win_live_key(uint64_t key, const an_type *t, const void *place) {
  an_json_out o = {0};
  const char *reason;
  an_web_json(&o, t, place, 0);
  an_str *text = an_json_done(&o, &reason);
  for (int64_t i = 0; text && i < text->len; i++) key = (key ^ (unsigned char)text->data[i]) * 1099511628211u;
  if (text) an_release(text);
  return key * 31 + 7;
}

// When must it run? A time that is over: now.
static int64_t an_win_live_next(const an_win_tick *t) {
  const an_win_live *l = t->live;
  if (l->watches) return l->fires ? 0 : INT64_MAX;
  if (l->had || l->data != an_win_data_now()) return l->rest;
  return l->asked + 60000 > l->rest ? l->asked + 60000 : l->rest; // another program, a file, or the time
}

static void an_win_live_begin(an_win_tick *t) {
  an_win_live *l = t->live;
  if (!l) return;
  l->fires = l->quick = false, l->calls = 0;
  l->data = an_win_data_now(), l->asked = an_net_ms();
  l->task = an_task_now, l->tick = t;
  l->next = an_win_lives, an_win_lives = l;
}

static void an_win_live_end(an_win_tick *t, bool failed) {
  an_win_live *l = t->live;
  if (!l) return;
  for (an_win_live **at = &an_win_lives; *at; at = &(*at)->next) if (*at == l) { *at = l->next; break; }
  l->had = l->calls, l->task = NULL;
  if (failed) l->seen[0] = 0;
  l->rest = an_net_ms() + (failed || l->quick ? 10000 : l->had > 1 ? 3000 : 100);
}

// The `live` line that this task works for, or NULL
static an_win_live *an_win_live_now(void) {
  for (const an_task *t = an_win_lives ? an_task_now : NULL; t; t = t->parent)
    for (an_win_live *l = an_win_lives; l; l = l->next) if (l->task == t && !l->watches) return l;
  return NULL;
}

// Nobody waits for them when the last window is closed.
static void an_win_live_stop(void) { for (an_win_live *l = an_win_lives; l; l = l->next) if (!l->watches) an_cancel(l->task); }

// The tick of a part in the tree: a new one, or as it was. `watches`: `watch`, and not `live`.
static void an_win_live_follow(an_win_tick **at, uint64_t key, bool watches) {
  an_win_tick *t = *at;
  bool first = !t;
  if (t && t->live->key == key) return;
  if (t && t->busy && !watches) t->gone = true, t = NULL; // what it brings is old
  if (!t) {
    t = an_get(sizeof *t), *t = (an_win_tick){0};
    t->live = an_get(sizeof *t->live), memset(t->live, 0, sizeof *t->live);
    *at = t;
  }
  t->live->watches = watches;
  t->live->fires = watches && !first;
  t->live->key = key;
  t->live->seen[0] = 0, t->live->had = 0;
  t->live->rest = an_net_ms() + 150, t->live->asked = -60000; // a person can still be typing
}
#endif
