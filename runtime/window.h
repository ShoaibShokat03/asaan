// Windows apps: window Main() { text("Hello") }, with the real buttons and text fields of Windows.
// After each change, the code of a window runs again from its start and names the parts that it wants. The parts of
// the last time are kept in a tree: what is the same stays, and only the differences reach Windows.
// All of this is in the thread of the tasks. gdi32 and comctl32 are opened while running, so no more files are needed to build.
#ifndef AN_WINDOW_H
#define AN_WINDOW_H
#ifdef _WIN32
#include "style.h"
#include "window_icon.h"

// ---------- What is on the screen ----------

#define AN_NO_COLOR 0xFFFFFFFFu

typedef enum { AN_UI_COLUMN, AN_UI_ROW, AN_UI_TEXT, AN_UI_BUTTON, AN_UI_INPUT, AN_UI_CHECKBOX, AN_UI_SELECT, AN_UI_IMAGE, AN_UI_LIST, AN_UI_TABLE, AN_UI_TEXTAREA, AN_UI_TABS, AN_UI_MENU, AN_UI_DIVIDER, AN_UI_TIMER, AN_UI_ICON } an_pane_kind;

// Of a timer, or of a button of a phone. It stays while its function runs, also when the window is closed.
#include "window_live.h"

typedef struct an_pane_node {
  an_pane_kind kind;
  int site; // the place in the code that made it
  struct an_pane_node *parent, *first, *last, *next;
  HWND control, label;     // of a column or row: none
  wchar_t *text, *label_text, *hint;
  wchar_t **options;
  int option_count;
  int level;               // of a heading. 0: normal text
  bool disabled, main;
  int gap, padding, width, height; // in steps of 4 pixels. 0: not given
  int more;                // of a list: pixels that are added, so that it fills the window
  int key;                 // the shortcut, see window_key in the compiler
  const char *keys;        // the same, as text
  int id;                  // in a menu
  bool in_menu;
  // of a list or table
  an_head *items, *row;    // `row` gives the text of one item
  wchar_t **columns;
  int *widths, column_count, count, fits; // widths: as they were set last. fits: for this width of the list
  bool of_text, dragged;   // the items are text. The person made a column wider
  void *seen;              // the chosen item of the last time
  uint64_t look;           // of the rows that can be seen
  void *cached;            // what `row` gave for the row cached_at
  int cached_at;
  int *order, order_count; // of a sorted table: which item is in each row. NULL: as in the program
  int sorted_by, sorting;  // the column, and 1: up, -1: down, 0: not
  bool sorts, clicked;     // a click on a title sorts. It was just clicked
  uint64_t sort_look;      // of what it was sorted by
  int tab;                 // of tabs: the one that is open. Their titles are in `options`
  bool other_titles;
  // of an image
  void *picture;           // of GDI+
  int picture_width, picture_height, made_width, made_height;
  HBITMAP bitmap;          // the picture in the size of the screen
  FILETIME written;
  COLORREF made_back;      // the color behind it
  COLORREF ink, back;      // color and background, or AN_NO_COLOR
  COLORREF drawn_ink, drawn_back;
  bool dressed;            // has the dark look now
  an_win_tick *tick;       // of a timer
  an_head *event;          // the function of onClick
  an_head *object;         // what `place` is in
  void *place;             // an_str * or bool: the state that it shows and changes
  // only on a phone
  bool is_switch, is_entry, is_card, danger, at_bottom; // at_bottom: tabs of the whole screen
  bool is_drawer, is_page, picked; // a drawer, the parts of its open tab, and the row of that tab
  bool ghost, works, typed; // ghost: in shimmer { }, only its shape is seen. works: the function of a button waits. typed: a person wrote in it
  int mood;                // of a text in stat(): 1 quiet, 2 good, 3 bad
  int icon, icons[8];      // the number of the icon and 1. 0: none. icons: of tabs
  char set;                // of a button of slider(...) and others: what it changes, see an_more_put. o: opens or closes its column. t: opens a tab of a drawer
  int64_t set_number;
  an_str *set_text;
  bool started;
  an_head *second, *sign, *group;  // of a list: they give a second text, the icon, and the title of the group of an item
  wchar_t *empty;          // what a list without items says
  int natural;             // how wide it wants to be
  RECT at, label_at;       // from the top of all that is in the window
} an_pane_node;

typedef struct an_win {
  struct an_win *next;
  an_head *state;
  bool (*make)(an_head *state); // gives the state its first values. False when it failed
  void (*show)(an_head *state);
  HWND window;
  an_pane_node root;
  wchar_t *title;
  bool ready, closing, showing, changed; // changed: parts were added or removed
  bool from_right;                       // the title is in Urdu or Arabic
  HMENU menu;
  bool menu_changed, menu_open;
  int width, height, dpi, scroll, content;
  HFONT fonts[4];
  bool want_on, want_turned, is_turned;  // phone.stayOn(...), phone.turned(...)
  int64_t want_light;                    // phone.light(...)
  int want_dark;                         // darkMode(...): 1 or 0. -1: as Windows
  bool dark;
  an_pane_node *tabs;                    // at the bottom of a phone, and if there is space for them now
  an_pane_node *drawer;                  // the menu at the side of a phone
  bool drawer_open, drawer_seen;         // seen: as it was shown last
  int drawer_scroll;                     // of the screen, while the menu is open
  bool bar, large;                       // large: the title is also above the parts
  uint64_t painted;                      // the places and colors behind the parts
  bool waits;                            // for the Login screen, see an_win_sign_in
} an_win;

#define AN_PHONE_BAR 56 // the height of the bar with the title of a screen

#define AN_PHONE_TABS 64 // the height of the tabs at the bottom

static bool an_phone_key(an_win *w, int key);
static void an_phone_resize(an_win *w);
static void an_phone_draw_bar(an_win *w);
static void an_popups_forget(const an_win *w);
static void an_phone_drawer(an_win *w, bool open);
static bool an_phone_in_drawer(const an_pane_node *n);
static void an_phone_beside(const an_win *w, HDC dc);
static int an_phone_drawer_wide(const an_win *w, int all);
static LRESULT an_phone_row(an_win *w, an_pane_node *n, void *draw);

static struct {
  an_win *first;
  // a phone on the computer, see window_phone.h
  bool phone, large, turned;
  int phone_look; // what F4 chose. 1: light, 2: dark, 0: as Windows
  HWND shown;     // the screen that can be seen
  void (*login)(void); // opens `screen Login()`. NULL: there is none
  void (*login_show)(an_head *);
  bool signed_in; // since the Login screen opened
  void *tall, *taller; // they make the rows of lists higher
  COLORREF color, dark_color; // the main one of the app
  an_task *main;
  int64_t turns, shown_at, rounds; // turns: of tasks that were seen. rounds: of the loop
  bool dirty, ending;
  struct an_win_job *done;
  HANDLE start, finished;  // of the thread that waits for the network
  an_net_wait *list;
  int count, ms;
  // from gdi32, and newer parts of user32
  HFONT(WINAPI *font)(const LOGFONTW *);
  HGDIOBJ(WINAPI *use)(HDC, HGDIOBJ);
  BOOL(WINAPI *drop)(HGDIOBJ);
  COLORREF(WINAPI *back)(HDC, COLORREF);
  HBITMAP(WINAPI *bitmap)(HDC, const BITMAPINFO *, UINT, void **, HANDLE, DWORD);
  HDC(WINAPI *memory)(HDC);
  BOOL(WINAPI *copy)(HDC, int, int, int, int, HDC, int, int, DWORD);
  BOOL(WINAPI *end)(HDC);
  HRESULT(WINAPI *theme)(HWND, LPCWSTR, LPCWSTR); // from uxtheme
  UINT(WINAPI *dpi)(HWND);
  BOOL(WINAPI *frame)(RECT *, DWORD, BOOL, DWORD, UINT);
  COLORREF(WINAPI *ink)(HDC, COLORREF);
  int(WINAPI *see_through)(HDC, int);
  HGDIOBJ(WINAPI *stock)(int);
  COLORREF(WINAPI *brush_color)(HDC, COLORREF);
  COLORREF(WINAPI *pen_color)(HDC, COLORREF);
  BOOL(WINAPI *round)(HDC, int, int, int, int, int, int);
  // for the dark look. NULL when this Windows does not have it
  bool can_dark, windows_dark, plain; // plain: the person needs strong contrast, so Windows chooses all colors
  int(WINAPI *dark_app)(int);
  bool(WINAPI *dark_window)(HWND, bool);
  void(WINAPI *dark_menus)(void);
  HRESULT(WINAPI *dark_title)(HWND, DWORD, const void *, DWORD);
  HANDLE(WINAPI *open_theme)(HWND, LPCWSTR);
  HRESULT(WINAPI *close_theme)(HANDLE);
  HRESULT(WINAPI *draw_theme)(HANDLE, HDC, int, int, const RECT *, const RECT *);
  WNDPROC list_proc, tab_proc;
} an_wins = {.color = RGB(10, 92, 76), .dark_color = RGB(111, 220, 192)};

static an_win *an_pane; // the window whose code runs now
static an_pane_node *an_pane_in; // the column or row that gets the next part

static wchar_t *an_wtext(const an_str *s) {
  int len = s ? (int)s->len : 0, n = len ? MultiByteToWideChar(CP_UTF8, 0, s->data, len, NULL, 0) : 0;
  wchar_t *w = an_get(((size_t)n + 1) * sizeof *w);
  if (n) MultiByteToWideChar(CP_UTF8, 0, s->data, len, w, n);
  for (int i = 0; i < n; i++) if (!w[i]) w[i] = L' ';
  return w;
}

static an_str *an_from_wide(const wchar_t *w, int len) {
  int n = len ? WideCharToMultiByte(CP_UTF8, 0, w, len, NULL, 0, NULL, NULL) : 0;
  an_str *s = an_new_text(n);
  if (n) WideCharToMultiByte(CP_UTF8, 0, w, len, s->data, n, NULL, NULL);
  return s;
}

// Does this text start with a letter that is written from right to left?
static bool an_from_right(const wchar_t *w) {
  for (; w && *w; w++) {
    if ((*w >= 0x590 && *w <= 0x8FF) || (*w >= 0xFB1D && *w <= 0xFDFF) || (*w >= 0xFE70 && *w <= 0xFEFC)) return true;
    if ((*w >= 'a' && *w <= 'z') || (*w >= 'A' && *w <= 'Z') || (*w >= 0xC0 && *w < 0x590)) return false;
  }
  return false;
}

static int an_px(const an_win *w, int pixels) { return MulDiv(pixels, w->dpi, 96); }

// ---------- Tasks for the clicks ----------
// They are children of the main task, so all of the program has one memory, and what one click makes can stay in a window.

typedef struct an_win_job {
  an_job job;
  an_head *event;
  void *item;     // that onOpen gets, or NULL
  bool of_text;   // the item is text
  an_win_tick *tick; // the timer that started it, or NULL
  an_win *window; // to make, or NULL
  int phone_job;  // its number + 1, see an_phone_job. 0: none
  struct an_win_job *next;
} an_win_job;

static HWND an_win_front(void) {
  if (an_wins.phone) return an_wins.shown;
  HWND front = GetForegroundWindow();
  for (an_win *w = an_wins.first; w; w = w->next) if (w->window && w->window == front) return front;
  return an_wins.first ? an_wins.first->window : NULL;
}

typedef struct { const wchar_t *text, *title; HWND owner; UINT look; int answer; } an_win_box;

static void an_win_box_run(void *data) {
  an_win_box *b = data;
  b->answer = MessageBoxW(b->owner, b->text, b->title, b->look | MB_SETFOREGROUND);
}

// Shows a small window with a message and waits for the answer. The other windows stay alive.
static bool an_win_ask(const an_str *text, UINT look) {
  wchar_t title[200] = L"", *words = an_wtext(text);
  an_win_box b = {.text = words, .title = title, .owner = an_win_front(), .look = look};
  if (b.owner) GetWindowTextW(b.owner, title, 200);
  an_off_thread(an_win_box_run, &b);
  free(words);
  return b.answer == IDOK || b.answer == IDYES;
}

// ---------- Choosing a file ----------
// The window of Windows for it is in comdlg32, which is only opened when it is used.

typedef struct {
  DWORD size;
  HWND owner;
  HINSTANCE instance;
  const wchar_t *kinds;
  wchar_t *own_kinds;
  DWORD own_len, kind;
  wchar_t *path;
  DWORD path_len;
  wchar_t *name;
  DWORD name_len;
  const wchar_t *folder, *title;
  DWORD flags;
  WORD name_at, end_at;
  const wchar_t *end; // added when the person writes no ending
  LPARAM data;
  void *hook;
  const wchar_t *template;
  void *reserved;
  DWORD reserved_more, more_flags;
} an_win_file_box; // OPENFILENAMEW

typedef struct { an_win_file_box box; bool save, ok; } an_win_choice;

static void an_win_choose(void *data) {
  an_win_choice *c = data;
  HMODULE dialogs = LoadLibraryExW(L"comdlg32.dll", NULL, 0x800), ole = LoadLibraryExW(L"ole32.dll", NULL, 0x800); // only from Windows itself
  HRESULT(WINAPI *start)(void *, DWORD) = ole ? (void *)GetProcAddress(ole, "CoInitializeEx") : NULL;
  void(WINAPI *end)(void) = ole ? (void *)GetProcAddress(ole, "CoUninitialize") : NULL;
  BOOL(WINAPI *ask)(an_win_file_box *) = dialogs ? (void *)GetProcAddress(dialogs, c->save ? "GetSaveFileNameW" : "GetOpenFileNameW") : NULL;
  bool started = start && start(NULL, 2) >= 0;
  c->ok = ask && ask(&c->box);
  if (started && end) end();
}

// chooseFile("txt", "md") and chooseSaveFile("notes.txt"). Gives the full path, or NULL when the person chose nothing.
static an_str *an_choose_file(bool save, int count, const an_str *const *texts) {
  enum { MOST = 32768 };
  wchar_t *path = an_get(MOST * sizeof *path), kinds[1200], names[500] = L"", ends[600] = L"", *first = NULL;
  for (int i = 0; i < count; i++) {
    wchar_t *text = an_wtext(texts[i]), *end = text;
    if (save) {
      if (wcslen(text) < 1000) wcscpy(path, text);
      for (wchar_t *c = path; *c; c++) if (*c == L'/') *c = L'\\'; else if (wcschr(L"*?\"<>|", *c)) *c = L'_';
      wchar_t *dot = wcsrchr(text, L'.');
      end = dot && !wcschr(dot, L'/') && !wcschr(dot, L'\\') ? dot : L"";
    }
    while (*end == L'*' || *end == L'.') end++;
    if (*end && wcslen(end) < 20 && wcslen(names) < 400) {
      if (!first) first = an_get((wcslen(end) + 1) * sizeof *first), wcscpy(first, end);
      if (*names) wcscat(names, L", "), wcscat(ends, L";");
      wcscat(names, end), wcscat(wcscat(ends, L"*."), end);
    }
    free(text);
  }
  CharUpperW(names);
  wchar_t *at = kinds;
  if (*names) at += swprintf(at, 1000, L"%ls", names) + 1, at += swprintf(at, 1000 - (at - kinds), L"%ls", ends) + 1;
  memcpy(at, L"All files\0*.*\0", 15 * sizeof *at);
  an_win_choice c = {.save = save, .box = {.size = sizeof c.box, .owner = an_win_front(), .kinds = kinds, .kind = 1, .path = path, .path_len = MOST, .end = save && first ? first : NULL,
                     .flags = 0x80000 | 0x800 | 0x8 | 0x4 | (save ? 0x2 : 0x1000)}}; // the folder must be there, the program stays in its own folder, ask before writing over a file
  an_off_thread(an_win_choose, &c);
  an_str *chosen = c.ok ? an_from_wide(path, (int)wcslen(path)) : NULL;
  free(path), free(first);
  return chosen;
}

static void an_message(const an_str *text) { an_win_ask(text, MB_OK | MB_ICONINFORMATION); }
static bool an_confirm(const an_str *text) { return an_win_ask(text, MB_YESNO | MB_ICONQUESTION); }

// A mistake in a program without a black window: nobody would see the text.
static void an_win_stop(int line, const char *message) {
  HANDLE out = GetStdHandle(STD_ERROR_HANDLE);
  if (out && out != INVALID_HANDLE_VALUE && GetFileType(out) != FILE_TYPE_UNKNOWN) return;
  char all[600];
  wchar_t wide[600];
  const char *file = an_file_at(&line);
  if (line) snprintf(all, sizeof all, "%s\n\nin %s, line %d", message, file, line);
  else snprintf(all, sizeof all, "%s\n\nin %s", message, file);
  if (MultiByteToWideChar(CP_UTF8, 0, all, -1, wide, 600)) MessageBoxW(NULL, wide, L"The program has to stop", MB_OK | MB_ICONERROR | MB_SETFOREGROUND);
}

static void an_win_failed(void) {
  int line = an_failure_line;
  const char *file = an_file_at(&line);
  an_str *text = an_take_failure();
  fflush(stdout);
  fprintf(stderr, "Error: %.*s\n  in %s, line %d\n", (int)text->len, text->data, file, line);
  an_win_ask(text, MB_OK | MB_ICONWARNING);
  an_release(text);
}

static struct an_win_job *an_win_start(struct an_win *w, an_head *event, void *item, bool of_text);

// The server says that nobody is signed in. Then `screen Login()` opens, if the app has one, and `made`, the screen that could
// not get its first values, waits for it. False: the person must see the message.
static bool an_win_sign_in(an_win *made) {
  if (!an_wins.login || !an_failure || strcmp(an_failure_about, "signedOut")) return false;
  an_win *open = an_wins.first;
  while (open && (open->closing || open->show != an_wins.login_show)) open = open->next;
  if (open && (!made || made == open)) return false;
  an_release(an_take_failure());
  if (made) made->waits = true;
  if (!open) an_wins.login();
  return true;
}

static void an_phone_job_run(int which);
static bool an_win_job_run(void *data) {
  an_win_job *j = data;
  int64_t turn = an_wins.rounds;
  if (j->window) {
    if (j->window->make(j->window->state)) j->window->ready = true;
    else if (!an_win_sign_in(j->window)) an_win_failed(), j->window->closing = true;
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
  fflush(stdout); // what it printed can be seen now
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

// ---------- The tree of parts ----------

static void an_pane_forget_row(an_pane_node *n) {
  if (n->kind == AN_UI_TABLE) an_drop(n->cached); else an_release(n->cached);
  n->cached = NULL;
}

static void an_pane_free(an_pane_node *n) {
  for (an_pane_node *c = n->first, *next; c; c = next) next = c->next, an_pane_free(c), free(c);
  n->first = n->last = NULL;
  if (n->control) SetWindowLongPtrW(n->control, GWLP_USERDATA, 0), DestroyWindow(n->control);
  if (n->label) SetWindowLongPtrW(n->label, GWLP_USERDATA, 0), DestroyWindow(n->label);
  if (n->tick && n->tick->busy) n->tick->gone = true; else an_win_tick_free(n->tick);
  free(n->order);
  for (int i = 0; i < n->option_count; i++) free(n->options[i]);
  for (int i = 0; i < n->column_count; i++) free(n->columns[i]);
  free(n->options), free(n->text), free(n->label_text), free(n->hint), free(n->columns), free(n->widths);
  an_pane_forget_row(n);
  an_drop(n->items);
  an_drop(n->row);
  an_drop(n->second);
  an_drop(n->sign);
  an_drop(n->group);
  an_release(n->set_text);
  free(n->empty);
  if (n->bitmap) an_wins.drop(n->bitmap);
#ifdef AN_IMAGE_H
  if (n->picture) an_gdip.GdipDisposeImage(n->picture);
#endif
  an_drop(n->event);
  an_drop(n->object);
}

static bool an_pane_same(const wchar_t *a, const wchar_t *b) { return a == b || (a && b && !wcscmp(a, b)); }

// Takes `text` over. True when it is another text than before.
static bool an_pane_set(wchar_t **place, wchar_t *text) {
  if (an_pane_same(*place, text)) return free(text), false;
  free(*place);
  *place = text;
  return true;
}

static void an_pane_hold(an_head **place, an_head *object) {
  if (*place == object) return;
  an_head *old = *place;
  *place = object ? an_share(object) : NULL;
  an_drop(old);
}

// The next part: the old one from the same place in the code, or a new one. The old parts wait in `at.old`, see an_pane_enter.
typedef struct { an_pane_node *node, *old; } an_pane_level;
static an_pane_level an_pane_levels[64];
static int an_pane_depth;

static void an_pane_enter(an_pane_node *n) {
  if (an_pane_depth == 64) an_stop(0, "Too many columns and rows are inside each other");
  an_pane_levels[an_pane_depth++] = (an_pane_level){n, n->first};
  n->first = n->last = NULL;
  an_pane_in = n;
}

static void an_pane_leave(void) {
  for (an_pane_node *old = an_pane_levels[--an_pane_depth].old, *next; old; old = next) next = old->next, an_pane->menu_changed |= old->in_menu, an_pane_free(old), free(old), an_pane->changed = true;
  an_pane_in = an_pane_depth ? an_pane_levels[an_pane_depth - 1].node : NULL;
}

static int an_pane_new_id(void) {
  static int last_id = 100;
  if (++last_id > 60000) last_id = 101;
  return last_id;
}

static COLORREF an_look_ink = AN_NO_COLOR, an_look_back = AN_NO_COLOR; // for the next part

static an_pane_node *an_pane_next(an_pane_kind kind, int site) {
  bool in_menu = an_pane_in->kind == AN_UI_MENU;
  if (kind == AN_UI_MENU ? !in_menu && an_pane_in != &an_pane->root : in_menu && kind != AN_UI_BUTTON && kind != AN_UI_CHECKBOX && kind != AN_UI_DIVIDER)
    an_stop(0, kind == AN_UI_MENU ? "A `menu` must be directly in the window" : "Only `button`, `checkbox`, `divider` and `menu` can be in a menu");
  an_pane_node **link = &an_pane_levels[an_pane_depth - 1].old, *n;
  while (*link && ((*link)->site != site || (*link)->kind != kind)) link = &(*link)->next;
  if ((n = *link)) *link = n->next;
  else {
    n = an_get(sizeof *n);
    n->kind = kind;
    n->site = site;
    an_pane->changed = true;
    n->in_menu = in_menu || kind == AN_UI_MENU;
    if (n->in_menu) n->id = an_pane_new_id(), an_pane->menu_changed = true;
  }
  n->next = NULL;
  n->ink = an_look_ink, n->back = an_look_back;
  an_look_ink = an_look_back = AN_NO_COLOR;
  n->parent = an_pane_in, n->ghost = an_pane_in->ghost;
  if (an_pane_in->last) an_pane_in->last->next = n; else an_pane_in->first = n;
  an_pane_in->last = n;
  return n;
}

static HFONT an_win_font(an_win *w, int level) {
  static const int normal[] = {15, 26, 21, 17}, on_phone[] = {16, 28, 20, 17}, *sizes;
  sizes = an_wins.phone ? on_phone : normal;
  int i = level > 3 ? 3 : level;
  if (!w->fonts[i]) {
    LOGFONTW f = {.lfHeight = -an_px(w, sizes[i]), .lfWeight = i ? 600 : 400, .lfCharSet = DEFAULT_CHARSET, .lfQuality = CLEARTYPE_QUALITY};
    wcscpy(f.lfFaceName, i ? L"Segoe UI Semibold" : L"Segoe UI");
    w->fonts[i] = an_wins.font(&f);
  }
  return w->fonts[i];
}

static HWND an_pane_control(an_pane_node *n, const wchar_t *class, const wchar_t *text, DWORD style, DWORD edge) {
  HWND h = CreateWindowExW(edge | WS_EX_NOPARENTNOTIFY, class, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, an_pane->window, (HMENU)(INT_PTR)an_pane_new_id(), GetModuleHandleW(NULL), NULL);
  if (!h) an_stop(0, "Windows could not make another part of this window");
  SetWindowLongPtrW(h, GWLP_USERDATA, (LONG_PTR)n);
  SendMessageW(h, WM_SETFONT, (WPARAM)an_win_font(an_pane, n->level), FALSE);
  return h;
}

// Letters from right to left are also at the right side.
static void an_pane_side(HWND h, const wchar_t *text, bool is_static) {
  LONG_PTR more = GetWindowLongPtrW(h, GWL_EXSTYLE), style = GetWindowLongPtrW(h, GWL_STYLE);
  LONG_PTR letters = an_from_right(text) ? more | WS_EX_RTLREADING | (is_static ? 0 : WS_EX_RIGHT) : more & ~(WS_EX_RTLREADING | WS_EX_RIGHT);
  LONG_PTR place = !is_static ? style : an_from_right(text) || an_pane->from_right ? style | SS_RIGHT : style & ~(LONG_PTR)SS_RIGHT;
  if (letters == more && place == style) return;
  SetWindowLongPtrW(h, GWL_EXSTYLE, letters);
  SetWindowLongPtrW(h, GWL_STYLE, place);
  InvalidateRect(h, NULL, TRUE);
}

static void an_pane_label(an_pane_node *n, const an_str *label) {
  if (an_pane_set(&n->label_text, an_wtext(label)) && n->label) SetWindowTextW(n->label, n->label_text);
  if (!*n->label_text) {
    if (n->label) DestroyWindow(n->label), n->label = NULL;
    return;
  }
  if (!n->label) n->label = an_pane_control(n, L"STATIC", n->label_text, SS_LEFT | SS_NOPREFIX, 0);
  an_pane_side(n->label, n->label_text, true);
}

static void an_pane_enable(an_pane_node *n, bool disabled) {
  if (n->disabled == disabled) return;
  n->disabled = disabled;
  if (n->in_menu) an_pane->menu_changed = true;
  else EnableWindow(n->control, !disabled);
}

// ---------- The parts, as the compiler calls them ----------

static void an_pane_text(int site, const an_str *text, int64_t level, int64_t width);

static void an_pane_title(const an_str *title, bool large) {
  an_pane->large = large;
  if (large) an_pane_text(-7, title, 1, 0);
  wchar_t *text = an_wtext(title);
  if (!an_pane_set(&an_pane->title, text)) return;
  an_pane->from_right = an_from_right(an_pane->title);
  SetWindowTextW(an_pane->window, an_pane->title);
  if (an_wins.phone) SendMessageW(an_pane->window, WM_NCPAINT, 1, 0);
}

static void an_win_resize(an_win *w) {
  DWORD style = (DWORD)GetWindowLongPtrW(w->window, GWL_STYLE);
  RECT r = {0, 0, an_px(w, w->width), an_px(w, w->height)}, work;
  if (an_wins.frame) an_wins.frame(&r, style, w->menu != NULL, 0, (UINT)w->dpi); else AdjustWindowRectEx(&r, style, w->menu != NULL, 0);
  int width = r.right - r.left, height = r.bottom - r.top + (an_wins.phone ? an_px(w, AN_PHONE_BAR) + (w->bar ? an_px(w, AN_PHONE_TABS) : 0) : 0);
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) { // never larger than the screen
    if (width > work.right - work.left) width = work.right - work.left;
    if (height > work.bottom - work.top) height = work.bottom - work.top;
  }
  SetWindowPos(w->window, NULL, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | (an_wins.phone ? SWP_FRAMECHANGED : 0));
}

static void an_pane_size(int64_t width, int64_t height, int line) {
  if (width < 100 || height < 100 || width > 10000 || height > 10000) an_stop(line, "The size of a window must be from 100 to 10000 pixels");
  if (an_pane->width == width && an_pane->height == height) return;
  an_pane->width = (int)width;
  an_pane->height = (int)height;
  an_win_resize(an_pane);
}

// heading(..., level: 1) to 6. The smallest three look the same.
static int64_t an_pane_level_of(int64_t level) { return level < 1 ? 1 : level > 6 ? 6 : level; }

static int an_pane_steps(int64_t n) { return n < 0 ? 0 : n > 2500 ? 2500 : (int)n; }

static void an_pane_place(bool row, int site, int64_t gap, int64_t padding, int64_t width) {
  an_pane_node *n = an_pane_next(row ? AN_UI_ROW : AN_UI_COLUMN, site);
  n->gap = an_pane_steps(gap), n->padding = an_pane_steps(padding), n->width = an_pane_steps(width);
  an_pane_enter(n);
}

// timer 1000 { }
// `live` and `watch`. `key`: of the values that it uses
static void an_pane_live(int site, uint64_t key, an_head *event, bool watches) {
  an_pane_node *n = an_pane_next(AN_UI_TIMER, site);
  an_win_live_follow(&n->tick, key, watches);
  an_pane_hold(&n->event, event);
}

static void an_pane_timer(int site, int64_t every, an_head *event) {
  an_pane_node *n = an_pane_next(AN_UI_TIMER, site);
  every = every < 50 ? 50 : every > 1000000000000 ? 1000000000000 : every;
  if (!n->tick) n->tick = an_get(sizeof *n->tick), *n->tick = (an_win_tick){0};
  if (n->tick->every != every) n->tick->every = every, n->tick->next = an_net_ms() + every;
  an_pane_hold(&n->event, event);
}

static void an_pane_text(int site, const an_str *text, int64_t level, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_TEXT, site);
  n->mood = level > 6 ? (int)level - 6 : 0;
  int size = level < 0 || n->mood ? 0 : (int)level;
  n->width = an_pane_steps(width);
  bool other = an_pane_set(&n->text, an_wtext(text));
  if (!n->control) n->level = size, n->control = an_pane_control(n, L"STATIC", n->text, SS_LEFT | SS_NOPREFIX, 0);
  else {
    if (other) SetWindowTextW(n->control, n->text);
    if (n->level != size) n->level = size, SendMessageW(n->control, WM_SETFONT, (WPARAM)an_win_font(an_pane, size), TRUE);
  }
  an_pane_side(n->control, n->text, true);
}

// In a button, & would underline the next letter.
static wchar_t *an_pane_plain(const an_str *s) {
  wchar_t *from = an_wtext(s), *to = an_get((wcslen(from) * 2 + 1) * sizeof *to), *at = to;
  for (wchar_t *c = from; *c; c++) {
    if (*c == L'&') *at++ = L'&';
    *at++ = *c;
  }
  free(from);
  return to;
}

static const an_str *an_icon_wanted; // for the next button or tab of a phone
static void an_pane_icon_next(const an_str *name) { an_icon_wanted = name; }
static int an_icon_taken(void) {
  int icon = an_icon_find(an_icon_wanted) + 1;
  an_icon_wanted = NULL;
  return icon;
}

static void an_pane_icon_set(an_pane_node *n, int icon) {
  if (n->icon == icon) return;
  n->icon = icon;
  if (n->control) InvalidateRect(n->control, NULL, TRUE);
}

// app.color("#0a5c4c"). The dark look gets a lighter one of the same kind.
static void an_app_color(int color) {
  an_rgb c = {color >> 16 & 255, color >> 8 & 255, color & 255}, d = an_color_dark(c, AN_INK);
  if (RGB(c.r, c.g, c.b) == an_wins.color) return;
  an_wins.color = RGB(c.r, c.g, c.b), an_wins.dark_color = RGB(d.r, d.g, d.b);
}

static void an_pane_icon(int site, const an_str *name, const an_str *label) {
  (void)label;
  an_pane_node *n = an_pane_next(AN_UI_ICON, site);
  n->icon = an_icon_find(name) + 1;
}

// card("Tea") { }
static void an_pane_card(int site, const an_str *title, int64_t gap) {
  an_pane_node *n = an_pane_next(AN_UI_COLUMN, site);
  n->is_card = true, n->gap = an_pane_steps(gap), n->padding = 4;
  an_pane_enter(n);
  if (title) an_pane_text(site, title, 3, 0);
}

// shimmer { }: the shapes of its parts, in grey
static void an_pane_shimmer(int site) {
  an_pane_node *n = an_pane_next(AN_UI_COLUMN, site);
  n->gap = 3, n->ghost = true;
  an_pane_enter(n);
}

static void an_pane_moves_next(const an_str *name) { (void)name; } // only a real phone moves pictures

#include "window_extra.h"
static void an_pane_suggest_next(const an_list *words);
static void an_sound_play(const an_str *name);
static void an_sound_stop(void);
static void an_pane_hints(an_pane_node *n, const an_str *text);

static void an_pane_button(int site, const an_str *text, const an_str *kind, bool disabled, an_head *event, int64_t width, int key, const char *keys) {
  an_pane_node *n = an_pane_next(AN_UI_BUTTON, site);
  n->width = an_pane_steps(width);
  n->main = kind && kind->len == 4 && !memcmp(kind->data, "main", 4); // the one that Enter clicks
  n->key = key, n->keys = keys;
  n->danger = kind && kind->len == 6;
  an_pane_icon_set(n, an_icon_taken());
  bool other = an_pane_set(&n->text, an_pane_plain(text));
  if (n->in_menu) an_pane->menu_changed |= other;
  else if (!n->control) n->control = an_pane_control(n, L"BUTTON", n->text, WS_TABSTOP | (n->main ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), 0);
  else if (other) SetWindowTextW(n->control, n->text);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->event, event);
  bool works = n->tick && n->tick->busy;
  if (works != n->works) n->works = works, InvalidateRect(n->control, NULL, TRUE);
}

static void an_pane_input(int site, const an_str *label, const an_str *type, const an_str *hint, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_INPUT, site);
  n->width = an_pane_steps(width);
  an_pane_label(n, label);
  bool other = an_pane_set(&n->text, an_wtext(*place));
  bool secret = type && type->len == 8 && !memcmp(type->data, "password", 8);
  if (!n->control) {
    n->control = an_pane_control(n, L"EDIT", n->text, WS_TABSTOP | ES_AUTOHSCROLL | (secret ? ES_PASSWORD : 0), WS_EX_CLIENTEDGE);
    SendMessageW(n->control, EM_LIMITTEXT, 1000000, 0);
  } else if (other) {
    SetWindowTextW(n->control, n->text);
    SendMessageW(n->control, EM_SETSEL, (WPARAM)wcslen(n->text), (LPARAM)wcslen(n->text));
  }
  if (an_pane_set(&n->hint, an_wtext(hint))) SendMessageW(n->control, 0x1501 /* EM_SETCUEBANNER */, FALSE, (LPARAM)n->hint);
  an_pane_side(n->control, *n->text ? n->text : n->hint, false);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
  an_pane_hints(n, *place);
}

// Windows wants \r\n at the end of a line, and a program \n.
static wchar_t *an_pane_lines(const an_str *s) {
  wchar_t *from = an_wtext(s), *to = an_get((wcslen(from) * 2 + 1) * sizeof *to), *at = to;
  for (wchar_t *c = from; *c; c++) {
    if (*c == L'\r' && c[1] == L'\n') continue;
    if (*c == L'\n') *at++ = L'\r';
    *at++ = *c;
  }
  free(from);
  return to;
}

// Without rows (0), it takes the space that is left in the window.
static void an_pane_textarea(int site, const an_str *label, int64_t rows, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_TEXTAREA, site);
  n->width = an_pane_steps(width), n->height = rows < 0 ? 0 : rows > 200 ? 200 : (int)rows; // here: in lines
  an_pane_label(n, label);
  bool other = an_pane_set(&n->text, an_pane_lines(*place));
  if (!n->control) {
    n->control = an_pane_control(n, L"EDIT", L"", WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_WANTRETURN, WS_EX_CLIENTEDGE);
    SendMessageW(n->control, EM_LIMITTEXT, 0x7FFFFFFE, 0);
    other = true;
  }
  if (other) SetWindowTextW(n->control, n->text);
  an_pane_side(n->control, n->text, false);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
}

// tabs { tab("First") { } }: Windows draws the titles, and only the parts of the open tab are made.
static void an_pane_tabs(int site) {
  an_pane_node *n = an_pane_next(AN_UI_TABS, site);
  n->at_bottom = an_wins.phone && an_pane_in == &an_pane->root;
  if (n->at_bottom) an_pane->tabs = n;
  else if (!n->control) n->control = an_pane_control(n, L"SysTabControl32", L"", WS_TABSTOP, an_pane->from_right ? WS_EX_LAYOUTRTL : 0);
  n->count = 0;
  an_pane_enter(n);
}

// drawer("My shop", text: "Lahore") { tab("Home") { } }: a menu at the side. Its parts are the rows of the menu, and the
// open tab has the parts of the screen.
static void an_pane_drawer(int site, const an_str *title, const an_str *text) {
  an_pane_node *n = an_pane_next(AN_UI_TABS, site);
  n->is_drawer = true, n->count = 0;
  an_pane->drawer = n;
  an_pane_enter(n);
  an_pane_text(site, title, 2, 0);
  if (text) an_pane_text(site, text, 7, 0);
}

static bool an_pane_tab(int site, const an_str *title) {
  an_pane_node *all = an_pane_in;
  int at = all->count++;
  if (all->is_drawer) {
    an_pane_node *row = an_pane_next(AN_UI_BUTTON, site);
    row->is_entry = true, row->set = 't', row->set_number = at;
    an_pane_set(&row->hint, an_wtext(NULL));
    bool other = an_pane_set(&row->text, an_pane_plain(title)), picked = at == all->tab;
    if (!row->control) row->control = an_pane_control(row, L"BUTTON", row->text, BS_PUSHBUTTON | WS_TABSTOP, 0);
    else if (other) SetWindowTextW(row->control, row->text);
    if (row->picked != picked) row->picked = picked, InvalidateRect(row->control, NULL, TRUE);
    an_pane_icon_set(row, an_icon_taken());
    if (!picked) return false;
    an_pane_node *page = an_pane_next(AN_UI_COLUMN, site);
    page->gap = 3, page->is_page = true;
    an_pane_enter(page);
    return true;
  }
  if (at == all->option_count) {
    all->options = realloc(all->options, ((size_t)at + 1) * sizeof *all->options);
    if (!all->options) an_no_memory();
    all->options[at] = NULL;
    all->option_count++;
  }
  all->other_titles |= an_pane_set(&all->options[at], an_pane_plain(title));
  int icon = an_icon_taken();
  if (at < 8) all->icons[at] = icon;
  if (at != all->tab) return false;
  an_pane_node *n = an_pane_next(AN_UI_COLUMN, site);
  n->gap = 3;
  an_pane_enter(n);
  return true;
}

static void an_pane_tabs_end(void) {
  an_pane_node *n = an_pane_in;
  an_pane_leave();
  while (n->option_count > n->count) free(n->options[--n->option_count]), n->other_titles = true;
  if (n->tab && n->tab >= n->count) n->tab = n->count ? n->count - 1 : 0, an_wins.dirty = true; // the open one is gone: once more
  if (!n->control) return;
  if (n->other_titles) {
    SendMessageW(n->control, 0x1309 /* TCM_DELETEALLITEMS */, 0, 0);
    for (int i = 0; i < n->count; i++) {
      struct { UINT mask; DWORD state, state_mask; wchar_t *text; int text_len, image; LPARAM data; } item = {.mask = 1, .text = n->options[i]};
      SendMessageW(n->control, 0x133E /* TCM_INSERTITEMW */, (WPARAM)i, (LPARAM)&item);
    }
    n->other_titles = false;
  }
  if (SendMessageW(n->control, 0x130B /* TCM_GETCURSEL */, 0, 0) != n->tab) SendMessageW(n->control, 0x130C /* TCM_SETCURSEL */, (WPARAM)n->tab, 0);
}

static void an_pane_checkbox(int site, const an_str *label, bool disabled, an_head *object, bool *place, int key, const char *keys) {
  an_pane_node *n = an_pane_next(AN_UI_CHECKBOX, site);
  n->key = key, n->keys = keys;
  bool other = an_pane_set(&n->text, an_pane_plain(label));
  if (n->in_menu) {
    an_pane->menu_changed |= other || n->count != *place;
    n->count = *place;
  } else if (!n->control) n->control = an_pane_control(n, L"BUTTON", n->text, WS_TABSTOP | BS_AUTOCHECKBOX, 0);
  else if (other) SetWindowTextW(n->control, n->text);
  if (n->control && (SendMessageW(n->control, BM_GETCHECK, 0, 0) == BST_CHECKED) != *place) SendMessageW(n->control, BM_SETCHECK, *place ? BST_CHECKED : BST_UNCHECKED, 0);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
}

static void an_pane_switch(int site, const an_str *label, bool disabled, an_head *object, bool *place, an_head *event) {
  an_pane_checkbox(site, label, disabled, object, place, 0, NULL);
  an_pane_in->last->is_switch = true;
  an_pane_hold(&an_pane_in->last->event, event);
}

static void an_pane_select(int site, const an_str *label, const an_list *options, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_SELECT, site);
  n->width = an_pane_steps(width);
  an_pane_label(n, label);
  if (!n->control) n->control = an_pane_control(n, L"COMBOBOX", L"", WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST, 0);
  int count = (int)options->len;
  an_str **from = (an_str **)options->data;
  wchar_t **now = an_get(((size_t)count + 1) * sizeof *now);
  bool same = count == n->option_count;
  for (int i = 0; i < count; i++) now[i] = an_wtext(from[i]), same = same && an_pane_same(now[i], n->options[i]);
  wchar_t **old = same ? now : n->options;
  for (int i = 0; i < (same ? count : n->option_count); i++) free(old[i]);
  free(old);
  if (!same) {
    n->options = now;
    n->option_count = count;
    SendMessageW(n->control, CB_RESETCONTENT, 0, 0);
    for (int i = 0; i < count; i++) SendMessageW(n->control, CB_ADDSTRING, 0, (LPARAM)now[i]);
  }
  int at = count - 1;
  while (at >= 0 && !an_same(from[at], *place)) at--;
  if (SendMessageW(n->control, CB_GETCURSEL, 0, 0) != at) SendMessageW(n->control, CB_SETCURSEL, (WPARAM)at, 0);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
}

#include "window_look.h"

// ---------- Lists and tables ----------
// Windows asks for the text of a row when it draws it. So a list of 100,000 items is as quick as one of 10.

typedef struct { UINT mask; int item, column; UINT state, state_mask; wchar_t *text; int text_len, image; LPARAM data; int indent, group; UINT columns; UINT *column_list; int *formats, group_at; } an_lv_item;
typedef struct { UINT mask; int format, width; wchar_t *text; int text_len, column, image, order, least, normal, ideal; } an_lv_column;
typedef struct { NMHDR head; an_lv_item item; } an_lv_wants;
typedef struct { NMHDR head; int item, column; } an_lv_event;
typedef struct { NMHDR head; int start; UINT flags; const wchar_t *text; } an_lv_find;

// Which item is in this row. -1: none
static int an_pane_item(const an_pane_node *n, int row) { return !n->order ? row : row >= 0 && row < n->order_count ? n->order[row] : -1; }

// The text of an item, or NULL. It stays until the next call.
static an_str *an_pane_item_text(an_pane_node *n, int at, int column) {
  an_list *all = (an_list *)n->items;
  if (!all || at < 0 || at >= all->len) return NULL;
  void *item = ((void **)all->data)[at], *line = item;
  if (n->row) {
    if (!n->cached || n->cached_at != at) {
      an_owner *owner = an_owner_use(&an_wins.main->root->memory);
      an_pane_forget_row(n);
      n->cached = ((void *(*)(an_head *, void *))((an_fn *)n->row)->code)(n->row, item);
      n->cached_at = at;
      an_owner_use(owner);
    }
    line = n->cached;
  }
  if (n->kind == AN_UI_LIST) return line;
  an_list *cells = line;
  return cells && column < cells->len ? ((an_str **)cells->data)[column] : NULL;
}

static an_str *an_pane_cell(an_pane_node *n, int row, int column) { return an_pane_item_text(n, an_pane_item(n, row), column); }

static bool an_pane_is_item(const an_pane_node *n, int at, void *item) {
  const an_list *all = (const an_list *)n->items;
  at = an_pane_item(n, at);
  if (at < 0 || at >= all->len) return false;
  void *one = ((void **)all->data)[at];
  return one == item || (n->of_text && an_same(one, item));
}

static int an_pane_chosen(const an_pane_node *n) { return (int)SendMessageW(n->control, 0x100C /* LVM_GETNEXTITEM */, (WPARAM)-1, 2); }

static void an_pane_choose(an_pane_node *n, int at) {
  an_lv_item none = {.state_mask = 2}, one = {.state = 3, .state_mask = 3};
  SendMessageW(n->control, 0x102B /* LVM_SETITEMSTATE */, (WPARAM)-1, (LPARAM)&none);
  if (at >= 0) SendMessageW(n->control, 0x102B, (WPARAM)at, (LPARAM)&one);
}

#include "window_sort.h"

static an_head *an_list_second, *an_list_sign, *an_list_group; // for the next list of a phone
static const an_str *an_list_empty;
static void an_pane_floating_next(bool floating) { (void)floating; } // only a real phone lets it float
static void an_pane_letters_next(bool want) { (void)want; } // only a phone shows them
static void an_pane_list_more(an_head *text, an_head *icon, const an_str *empty, an_head *group, an_head *swipe) { (void)swipe, an_list_second = text, an_list_sign = icon, an_list_empty = empty, an_list_group = group; }

static an_str *an_pane_more_text(an_head *from, void *item) { // to release
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  an_str *text = ((an_str *(*)(an_head *, void *))((an_fn *)from)->code)(from, item);
  an_owner_use(owner);
  return text;
}

// The rows with the titles of the groups between them. In n->order, a title is -1. Gives how many rows there are.
static int an_pane_groups(an_pane_node *n, int count) {
  void **all = (void **)((an_list *)n->items)->data;
  int *order = an_get(((size_t)count * 2 + 1) * sizeof *order), rows = 0;
  an_str *last = NULL;
  for (int i = 0; i < count; i++) {
    an_str *now = an_pane_more_text(n->group, all[i]);
    if (!last || !an_same(last, now)) order[rows++] = -1;
    an_release(last);
    last = now;
    order[rows++] = i;
  }
  an_release(last);
  free(n->order);
  n->order = order, n->order_count = rows;
  return rows;
}

static an_str *an_pane_group_title(an_pane_node *n, int row) { // to release. NULL: this row is an item
  if (!n->group || row < 0 || row + 1 >= n->order_count || n->order[row] >= 0) return NULL;
  return an_pane_more_text(n->group, ((void **)((an_list *)n->items)->data)[n->order[row + 1]]);
}

static void an_pane_list(int site, const an_list *columns, an_list *items, bool of_text, an_head *row, an_head *object, void *place, an_head *event, const an_str *label, int64_t width, int64_t height, bool table, bool sorts) {
  an_pane_node *n = an_pane_next(table ? AN_UI_TABLE : AN_UI_LIST, site);
  n->width = an_pane_steps(width), n->height = an_pane_steps(height);
  an_pane_label(n, label);
  int count = table ? (int)(columns->len > 100 ? 100 : columns->len) : 1;
  if (!n->control) {
    n->control = an_pane_control(n, L"SysListView32", L"", WS_TABSTOP | 0x104D | (table ? 0 : 0x4000), WS_EX_CLIENTEDGE | (an_pane->from_right ? WS_EX_LAYOUTRTL : 0)); // rows, one can be chosen, the program has the items
    SendMessageW(n->control, 0x1036 /* LVM_SETEXTENDEDLISTVIEWSTYLE */, 0, 0x14020); // whole rows, no flicker, long text in a small window
    if (an_wins.theme) an_wins.theme(n->control, L"Explorer", NULL);
    if (an_wins.phone && an_wins.tall) SendMessageW(n->control, 0x1003 /* LVM_SETIMAGELIST */, 1, (LPARAM)an_wins.tall);
  }
  if (an_wins.phone) {
    if (an_list_second && !n->second && an_wins.taller) SendMessageW(n->control, 0x1003, 1, (LPARAM)an_wins.taller);
    an_pane_hold(&n->second, an_list_second), an_pane_hold(&n->sign, an_list_sign), an_pane_hold(&n->group, an_list_group);
    static const an_str nothing = {-1, 16, "Nothing here yet"};
    if (an_pane_set(&n->empty, an_wtext(an_list_empty ? an_list_empty : &nothing))) InvalidateRect(n->control, NULL, TRUE);
    an_list_second = an_list_sign = an_list_group = NULL, an_list_empty = NULL;
  }
  bool same = n->columns && count == n->column_count;
  wchar_t **now = an_get(((size_t)count + 1) * sizeof *now);
  for (int i = 0; i < count; i++) now[i] = an_wtext(table ? ((an_str **)columns->data)[i] : NULL), same = same && an_pane_same(now[i], n->columns[i]);
  wchar_t **old = same ? now : n->columns;
  for (int i = 0; i < (same ? count : n->column_count); i++) free(old[i]);
  free(old);
  if (!same) {
    for (int i = 0; i < n->column_count; i++) SendMessageW(n->control, 0x101C /* LVM_DELETECOLUMN */, 0, 0);
    free(n->widths);
    n->columns = now, n->column_count = count, n->fits = 0, n->dragged = false, n->sorting = 0;
    n->widths = an_get(((size_t)count + 1) * sizeof *n->widths);
    for (int i = 0; i < count; i++) {
      an_lv_column c = {.mask = 7, .width = 50, .text = now[i]};
      SendMessageW(n->control, 0x1061 /* LVM_INSERTCOLUMNW */, (WPARAM)i, (LPARAM)&c);
      n->widths[i] = 50;
    }
  }
  int picked = place ? -1 : an_pane_item(n, an_pane_chosen(n)); // without `bind`, only Windows knows what is chosen
  an_pane_forget_row(n);
  an_pane_hold(&n->items, (an_head *)items);
  an_pane_hold(&n->row, row);
  an_pane_hold(&n->event, event);
  an_pane_hold(&n->object, object);
  n->of_text = of_text, n->place = place;
  int rows = items->len > 100000000 ? 100000000 : (int)items->len;
  if (n->group) rows = an_pane_groups(n, rows);
  if (rows != n->count) {
    n->count = rows, n->fits = 0;
    SendMessageW(n->control, 0x102F /* LVM_SETITEMCOUNT */, (WPARAM)rows, 2);
  }
  n->sorts = table && sorts;
  bool moved = !n->group && an_pane_sort(n);
  if (moved && picked >= 0) {
    int row = rows - 1;
    while (row >= 0 && an_pane_item(n, row) != picked) row--;
    an_pane_choose(n, row);
  }
  if (place) { // shows what the state says
    void *want = *(void **)place;
    int at = an_pane_chosen(n), to = at;
    if (!want) to = -1;
    else if (!an_pane_is_item(n, at, want)) for (to = rows - 1; to >= 0 && !an_pane_is_item(n, to, want);) to--;
    if (to != at) an_pane_choose(n, to);
    if ((want != n->seen || (moved && n->clicked)) && to >= 0 && to != at) SendMessageW(n->control, 0x1013 /* LVM_ENSUREVISIBLE */, (WPARAM)to, FALSE);
    n->seen = want;
  }
  n->clicked = false;
  uint64_t look = 14695981039346656037u;
  int top = (int)SendMessageW(n->control, 0x1027 /* LVM_GETTOPINDEX */, 0, 0), end = top + (int)SendMessageW(n->control, 0x1028 /* LVM_GETCOUNTPERPAGE */, 0, 0) + 1;
  for (int i = top; i <= end && i < rows; i++)
    for (int k = 0; k < count; k++) {
      const an_str *s = an_pane_cell(n, i, k);
      for (int64_t c = 0; s && c < s->len; c++) look = (look ^ (unsigned char)s->data[c]) * 1099511628211u;
      look = (look ^ 256) * 1099511628211u;
      an_head *const more[] = {n->second, n->sign, n->group};
      for (int m = 0; m < 3; m++) {
        if (!more[m] || an_pane_item(n, i) < 0) continue;
        an_str *text = an_pane_more_text(more[m], ((void **)items->data)[an_pane_item(n, i)]);
        for (int64_t c = 0; c < text->len; c++) look = (look ^ (unsigned char)text->data[c]) * 1099511628211u;
        an_release(text);
      }
    }
  if (look != n->look) n->look = look, InvalidateRect(n->control, NULL, FALSE);
}

// onOpen, for the item at this place. -1: for the chosen one.
static bool an_pane_open(an_pane_node *n, int at) {
  if ((n->kind != AN_UI_LIST && n->kind != AN_UI_TABLE) || !n->event) return false;
  at = an_pane_item(n, at < 0 ? an_pane_chosen(n) : at);
  const an_list *all = (const an_list *)n->items;
  if (at < 0 || at >= all->len) return false;
  an_win_start(NULL, n->event, ((void **)all->data)[at], n->of_text);
  return true;
}

// What a list says to its window.
static LRESULT an_pane_told(an_win *w, NMHDR *told) {
  an_pane_node *n = (an_pane_node *)GetWindowLongPtrW(told->hwndFrom, GWLP_USERDATA);
  if (n && n->control == told->hwndFrom && n->kind == AN_UI_TABS && (int)told->code == -551) { // TCN_SELCHANGE
    int at = (int)SendMessageW(n->control, 0x130B, 0, 0);
    if (!w->showing && at >= 0) n->tab = at, an_wins.dirty = true;
    return 0;
  }
  if (n && (int)told->code == -12 && (n->kind == AN_UI_BUTTON || n->kind == AN_UI_CHECKBOX)) return an_pane_draw_button(w, n, (an_custom_draw *)told);
  if (!n || n->control != told->hwndFrom || (n->kind != AN_UI_LIST && n->kind != AN_UI_TABLE)) return 0;
  switch ((int)told->code) {
    case -12: if (an_wins.phone) return an_phone_row(w, n, told);
      return n->dressed ? an_dark_row(n, (an_custom_draw *)told) : 0; // NM_CUSTOMDRAW
    case -177: { // LVN_GETDISPINFOW
      an_lv_item *item = &((an_lv_wants *)told)->item;
      if (!(item->mask & 1) || !item->text || item->text_len < 1) return 0;
      an_str *title = an_pane_group_title(n, item->item);
      wchar_t *text = an_wtext(title ? title : an_pane_cell(n, item->item, item->column));
      an_release(title);
      wcsncpy(item->text, text, (size_t)item->text_len - 1);
      item->text[item->text_len - 1] = 0;
      free(text);
      return 0;
    }
    case -101: { // LVN_ITEMCHANGED: another one is chosen
      if (w->showing || !n->place) return 0;
      int at = an_pane_item(n, an_pane_chosen(n));
      if (n->group && at < 0 && an_pane_chosen(n) >= 0) return an_wins.dirty = true, 0; // the title of a group
      void *old = *(void **)n->place, *item = at >= 0 && at < ((an_list *)n->items)->len ? ((void **)((an_list *)n->items)->data)[at] : NULL;
      if (item == old) return 0;
      an_owner *owner = an_owner_use(&an_wins.main->root->memory);
      *(void **)n->place = n->of_text ? (void *)an_keep(item) : an_share(item);
      if (n->of_text) an_release(old); else an_drop(old);
      an_owner_use(owner);
      n->seen = item;
      an_wins.dirty = true;
      return 0;
    }
    case -108: { // LVN_COLUMNCLICK: up, then down, then as in the program
      int column = ((an_lv_event *)told)->column;
      if (!n->sorts || column < 0 || column >= n->column_count) return 0;
      n->sorting = column != n->sorted_by || !n->sorting ? 1 : n->sorting > 0 ? -1 : 0;
      n->sorted_by = column, n->clicked = true;
      an_wins.dirty = true;
      return 0;
    }
    case -2: case -3: // NM_CLICK, NM_DBLCLK: a phone knows no double click
      if (((int)told->code == -2) != an_wins.phone) return 0;
      if (((an_lv_event *)told)->item >= 0) an_pane_open(n, ((an_lv_event *)told)->item);
      return 0;
    case -179: { // LVN_ODFINDITEMW: someone types the first letters
      const an_lv_find *find = (const an_lv_find *)told;
      size_t len = find->flags & 2 && find->text ? wcslen(find->text) : 0;
      for (int i = 0; len && i < n->count && i < 20000; i++) {
        int at = (find->start + i) % n->count;
        wchar_t *text = an_wtext(an_pane_cell(n, at, 0));
        bool found = !_wcsnicmp(text, find->text, len);
        free(text);
        if (found) return at;
      }
      return -1;
    }
    default: return 0;
  }
}

// ---------- Pictures ----------

static struct { const char *const *names; int count; } an_win_kept; // the pictures and sounds inside the program
static void an_win_pictures(const char *const *names, int count) { an_win_kept.names = names, an_win_kept.count = count; }

#ifdef AN_IMAGE_H
static bool an_win_scale(void *to, void *from, int width, int height, UINT from_width, UINT from_height) {
  void *graphics = NULL, *edges = NULL;
  bool ok = !an_gdip.GdipGetImageGraphicsContext(to, &graphics) && !an_gdip.GdipSetInterpolationMode(graphics, 7) && !an_gdip.GdipSetPixelOffsetMode(graphics, 2);
  ok = ok && !an_gdip.GdipCreateImageAttributes(&edges) && !an_gdip.GdipSetImageAttributesWrapMode(edges, 3, 0, FALSE);
  ok = ok && !an_gdip.GdipDrawImageRectRect(graphics, from, 0, 0, (float)width, (float)height, 0, 0, (float)from_width, (float)from_height, 2, edges, NULL, NULL);
  if (edges) an_gdip.GdipDisposeImageAttributes(edges);
  if (graphics) an_gdip.GdipDeleteGraphics(graphics);
  return ok;
}

// Opens a jpg, png or webp. A very large one is kept smaller, so that the window stays quick.
static void an_pane_picture(an_pane_node *n, const unsigned char *data, int64_t len) {
  static const int turns[] = {0, 0, 4, 2, 6, 5, 1, 7, 3};
  uint32_t want_width = 0, want_height = 0;
  if (an_image_look(data, len, &want_width, &want_height) != AN_IMAGE_GOOD || !an_gdip_ready()) return;
  an_stream_com *in = NULL;
  void *image = NULL, *made = NULL;
  UINT width = 0, height = 0;
  bool ok = !an_image_open(data, len, &in, &image) && !an_gdip.GdipGetImageWidth(image, &width) && !an_gdip.GdipGetImageHeight(image, &height) && width == want_width && height == want_height;
  int turn = ok ? turns[an_image_direction(data, len, image)] : 0;
  ok = ok && (!turn || !an_gdip.GdipImageRotateFlip(image, turn)) && !an_gdip.GdipGetImageWidth(image, &width) && !an_gdip.GdipGetImageHeight(image, &height);
  if (ok) {
    UINT most = width > height ? width : height;
    int small_width = most > 2560 ? MulDiv((int)width, 2560, (int)most) : (int)width, small_height = most > 2560 ? MulDiv((int)height, 2560, (int)most) : (int)height;
    if (small_width < 1) small_width = 1;
    if (small_height < 1) small_height = 1;
    ok = !an_gdip.GdipCreateBitmapFromScan0(small_width, small_height, 0, AN_GDIP_ARGB, NULL, &made) && an_win_scale(made, image, small_width, small_height, width, height);
    if (ok) n->picture = made, n->picture_width = (int)width, n->picture_height = (int)height, n->level = small_width, n->option_count = 0, n->count = small_height;
    else if (made) an_gdip.GdipDisposeImage(made);
  }
  an_image_close(in, image);
}

static unsigned char *an_win_file(const wchar_t *path, int64_t *len) {
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  LARGE_INTEGER size;
  unsigned char *data = NULL;
  DWORD got = 0;
  if (f == INVALID_HANDLE_VALUE) return NULL;
  if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart <= AN_IMAGE_FILE_MOST) {
    data = an_get((size_t)size.QuadPart);
    if (!ReadFile(f, data, (DWORD)size.QuadPart, &got, NULL) || got != size.QuadPart) free(data), data = NULL;
  }
  CloseHandle(f);
  *len = got;
  return data;
}

static void an_pane_read(an_pane_node *n, const an_str *source, wchar_t **name) {
  int kept = 0;
  while (kept < an_win_kept.count && (strlen(an_win_kept.names[kept]) != (size_t)source->len || memcmp(an_win_kept.names[kept], source->data, (size_t)source->len))) kept++;
  bool inside = kept < an_win_kept.count, other = an_pane_set(name, an_wtext(source));
  if (!inside && **name) { // a file can be written again under the same name
    WIN32_FILE_ATTRIBUTE_DATA about = {0};
    GetFileAttributesExW(*name, GetFileExInfoStandard, &about);
    if (memcmp(&about.ftLastWriteTime, &n->written, sizeof n->written)) n->written = about.ftLastWriteTime, other = true;
  }
  if (!other) return;
  if (n->picture) an_gdip.GdipDisposeImage(n->picture), n->picture = NULL;
  n->made_width = 0;
  {
    HRSRC found = inside ? FindResourceW(NULL, MAKEINTRESOURCEW(100 + kept), MAKEINTRESOURCEW(10)) : NULL;
    if (found) an_pane_picture(n, LockResource(LoadResource(NULL, found)), SizeofResource(NULL, found));
    else if (!inside && **name) {
      int64_t len = 0;
      unsigned char *data = an_win_file(*name, &len);
      if (data) an_pane_picture(n, data, len);
      free(data);
    }
  }
}

static void an_pane_image(int site, const an_str *source, const an_str *label, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_IMAGE, site);
  bool had = n->picture != NULL;
  n->width = an_pane_steps(width);
  an_pane_read(n, source, &n->hint); // here: which picture it is
  bool renamed = an_pane_set(&n->text, an_wtext(label));
  if (n->control && had != (n->picture != NULL)) DestroyWindow(n->control), n->control = NULL, an_pane->changed = true;
  if (!n->control) {
    int level = n->level;
    n->level = 0;
    n->control = an_pane_control(n, L"STATIC", n->text, n->picture ? SS_OWNERDRAW : SS_LEFT | SS_NOPREFIX, 0); // without a picture: its label
    n->level = level, renamed = false;
  }
  if (renamed) SetWindowTextW(n->control, n->text); // also for people who cannot see it
}

// Makes the picture as large as its place on the screen.
static void an_pane_draw(an_win *w, an_pane_node *n, int width, int height) {
  COLORREF back = an_pane_behind(w, n);
  if (!n->picture || width < 1 || height < 1 || (width == n->made_width && height == n->made_height && back == n->made_back)) return;
  BITMAPINFO info = {.bmiHeader = {.biSize = sizeof info.bmiHeader, .biWidth = width, .biHeight = -height, .biPlanes = 1, .biBitCount = 24}};
  void *dots = NULL, *made = NULL, *graphics = NULL;
  HBITMAP bitmap = an_wins.bitmap(NULL, &info, DIB_RGB_COLORS, &dots, NULL, 0);
  if (!bitmap) return;
  if (!an_gdip.GdipCreateBitmapFromScan0(width, height, (width * 3 + 3) & ~3, AN_GDIP_RGB, dots, &made)) {
    if (!an_gdip.GdipGetImageGraphicsContext(made, &graphics)) an_gdip.GdipGraphicsClear(graphics, 0xFF000000 | (back & 255) << 16 | (back & 0xFF00) | back >> 16), an_gdip.GdipDeleteGraphics(graphics);
    an_win_scale(made, n->picture, width, height, (UINT)n->level, (UINT)n->count);
    an_gdip.GdipDisposeImage(made);
  }
  if (n->bitmap) an_wins.drop(n->bitmap);
  n->bitmap = bitmap, n->made_width = width, n->made_height = height, n->made_back = back;
  InvalidateRect(n->control, NULL, FALSE);
}
#else
static void an_pane_draw(an_win *w, an_pane_node *n, int width, int height) { (void)w, (void)n, (void)width, (void)height; }
#endif

// item("Ali", text: "Lahore", icon: "user", onClick: open), on a phone: a button that is drawn as a row
static void an_pane_entry(int site, const an_str *title, const an_str *text, const an_str *icon, const an_str *image, an_head *event) {
  an_pane_node *n = an_pane_next(AN_UI_BUTTON, site);
  n->is_entry = true;
  bool other = an_pane_set(&n->text, an_pane_plain(title));
  other |= an_pane_set(&n->hint, an_wtext(text));
  if (!n->control) n->control = an_pane_control(n, L"BUTTON", n->text, BS_PUSHBUTTON | (event ? WS_TABSTOP : 0), 0);
  else if (other) SetWindowTextW(n->control, n->text), InvalidateRect(n->control, NULL, TRUE);
  an_pane_icon_set(n, an_icon_find(icon) + 1);
#ifdef AN_IMAGE_H
  if (image) an_pane_read(n, image, &n->label_text);
#else
  (void)image;
#endif
  an_pane_hold(&n->event, event);
}

// ---------- Menus ----------

static void an_pane_menu(int site, const an_str *name) {
  an_pane_node *n = an_pane_next(AN_UI_MENU, site);
  if (an_pane_set(&n->text, an_pane_plain(name))) an_pane->menu_changed = true;
  an_pane_enter(n);
}

static void an_pane_divider(int site) {
  an_pane_node *n = an_pane_next(AN_UI_DIVIDER, site);
  if (!n->in_menu && !n->control) n->control = an_pane_control(n, L"STATIC", L"", 0, 0); // only on a screen
}

static int an_win_menu_add(an_win *w, HMENU menu, an_pane_node *from) {
  int count = 0;
  for (an_pane_node *n = from->first; n; n = n->next) {
    if (!n->in_menu) continue;
    wchar_t text[600];
    _snwprintf(text, 599, n->keys ? L"%ls\t%hs" : L"%ls", n->text ? n->text : L"", n->keys);
    text[599] = 0;
    MENUITEMINFOW item = {.cbSize = sizeof item, .fMask = MIIM_FTYPE | MIIM_STATE | MIIM_ID, .wID = (UINT)n->id, .fType = w->from_right ? MFT_RIGHTORDER | (from == &w->root ? MFT_RIGHTJUSTIFY : 0) : 0};
    if (n->kind == AN_UI_DIVIDER) item.fType |= MFT_SEPARATOR;
    else item.fMask |= MIIM_STRING, item.dwTypeData = text;
    if (n->disabled) item.fState |= MFS_GRAYED;
    if (n->kind == AN_UI_CHECKBOX && n->count) item.fState |= MFS_CHECKED;
    if (n->kind == AN_UI_MENU) item.fMask |= MIIM_SUBMENU, item.hSubMenu = CreatePopupMenu(), an_win_menu_add(w, item.hSubMenu, n);
    InsertMenuItemW(menu, (UINT)count++, TRUE, &item);
  }
  return count;
}

// Makes the menus again when something in them is different. Not while one is open.
static void an_win_menu(an_win *w) {
  if (!w->menu_changed || w->menu_open) return;
  HMENU old = w->menu, menu = CreateMenu();
  if (!an_win_menu_add(w, menu, &w->root)) DestroyMenu(menu), menu = NULL;
  w->menu = menu;
  w->menu_changed = false;
  SetMenu(w->window, menu);
  if (old) DestroyMenu(old);
  if (!old == !menu) return;
  RECT r; // the menu takes no space from the parts
  GetWindowRect(w->window, &r);
  int more = GetSystemMetrics(SM_CYMENU) * (menu ? 1 : -1);
  if (!IsZoomed(w->window) && !IsIconic(w->window)) SetWindowPos(w->window, NULL, 0, 0, r.right - r.left, r.bottom - r.top + more, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

// ---------- Where each part goes ----------

// The next part that is inside the window. A menu is above it, and nobody sees a timer.
static an_pane_node *an_pane_seen(an_pane_node *n) {
  while (n && (n->kind == AN_UI_MENU || n->kind == AN_UI_TIMER)) n = n->next;
  return n;
}

typedef struct { an_win *w; HDC dc; } an_pane_space;

static SIZE an_pane_measure(an_pane_space *s, const wchar_t *text, int level, int width) { // width 0: on one line
  RECT r = {0, 0, width ? width : 1, 0};
  an_wins.use(s->dc, an_win_font(s->w, level));
  DrawTextW(s->dc, *text ? text : L" ", -1, &r, DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS | (width ? DT_WORDBREAK | DT_EDITCONTROL : 0));
  return (SIZE){r.right + 1, r.bottom};
}

// Gives each column of a table the width that its text needs, and shares what is left. Not after the person changed one.
static void an_pane_fit_columns(an_pane_space *s, an_pane_node *n) {
  RECT r;
  GetClientRect(n->control, &r);
  int room = r.right, sum = 0, count = n->column_count;
  if (room < 1 || room == n->fits || !count) return;
  for (int i = 0; i < count && n->fits; i++) n->dragged |= SendMessageW(n->control, 0x101D /* LVM_GETCOLUMNWIDTH */, (WPARAM)i, 0) != n->widths[i];
  n->fits = room;
  if (n->dragged) return;
  int *want = n->widths;
  for (int i = 0; i < count; i++) {
    want[i] = an_pane_measure(s, n->columns[i], 0, 0).cx + an_px(s->w, 24);
    for (int k = 0; k < n->count && k < 200; k++) {
      wchar_t *text = an_wtext(an_pane_cell(n, k, i));
      int one = *text ? an_pane_measure(s, text, 0, 0).cx + an_px(s->w, 18) : 0;
      if (one > want[i]) want[i] = one;
      free(text);
    }
    if (count > 1 && want[i] > an_px(s->w, 320)) want[i] = an_px(s->w, 320);
    sum += want[i];
  }
  for (int i = 0, left = room - sum; i < count; i++) {
    if (left > 0) want[i] += left / count + (i < left % count);
    SendMessageW(n->control, 0x101E /* LVM_SETCOLUMNWIDTH */, (WPARAM)i, want[i]);
  }
}

static bool an_pane_grows(const an_pane_node *n) {
  if (n->width) return false;
  if (n->is_switch || n->is_entry || n->is_card) return true;
  if (n->kind == AN_UI_INPUT || n->kind == AN_UI_TEXTAREA || n->kind == AN_UI_TABS || n->kind == AN_UI_SELECT || n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE) return true;
  for (const an_pane_node *c = n->first; c; c = c->next) if (an_pane_grows(c)) return true;
  return false;
}

static int an_pane_natural(an_pane_space *s, an_pane_node *n) {
  int w = 0, all = 0;
  for (an_pane_node *c = an_pane_seen(n->first); c; c = an_pane_seen(c->next)) {
    int one = an_pane_natural(s, c);
    if (one > w) w = one;
    all += one + (all ? an_px(s->w, n->gap * 4) : 0);
  }
  int least = 0;
  switch (n->kind) {
    case AN_UI_ROW: w = all; // and the padding
    // fall through
    case AN_UI_COLUMN: w += 2 * an_px(s->w, n->padding * 4); break;
    case AN_UI_TEXT: w = an_pane_measure(s, n->text, n->level, 0).cx; break;
    case AN_UI_ICON: w = an_px(s->w, 24); break;
    case AN_UI_BUTTON: w = an_pane_measure(s, n->text, 0, 0).cx + an_px(s->w, n->icon ? 66 : 28), least = an_px(s->w, 88); break;
    case AN_UI_CHECKBOX: w = an_pane_measure(s, n->text, 0, 0).cx + an_px(s->w, n->is_switch ? 66 : an_wins.phone ? 34 : 24); break;
    case AN_UI_INPUT: least = an_px(s->w, 120); break;
    case AN_UI_SELECT:
      for (int i = 0; i < n->option_count; i++) {
        int one = an_pane_measure(s, n->options[i], 0, 0).cx + an_px(s->w, 32);
        if (one > w) w = one;
      }
      least = an_px(s->w, 120);
      if (w > an_px(s->w, 320)) w = an_px(s->w, 320);
      break;
    case AN_UI_TABS:
      for (int i = 0; i < n->option_count; i++) least += an_pane_measure(s, n->options[i], 0, 0).cx + an_px(s->w, 14);
      break;
    case AN_UI_TEXTAREA: least = an_px(s->w, 200); break;
    case AN_UI_LIST: least = an_px(s->w, 160); break;
    case AN_UI_TABLE: least = an_px(s->w, 240); break;
    case AN_UI_IMAGE: w = n->picture ? an_px(s->w, n->picture_width) : an_pane_measure(s, n->text, 0, 0).cx; break;
    default: break;
  }
  if (w < least) w = least;
  if (n->label) {
    int label = an_pane_measure(s, n->label_text, 0, 0).cx;
    if (label > w) w = label;
  }
  if (n->width) w = an_px(s->w, n->width * 4);
  return n->natural = w;
}

static void an_pane_move(an_pane_node *n, int by) {
  OffsetRect(&n->at, 0, by);
  OffsetRect(&n->label_at, 0, by);
  for (an_pane_node *c = n->first; c; c = c->next) an_pane_move(c, by);
}

#define AN_PANE_STRIP 28 // the height of the titles of tabs

// Puts `n` at x, y in the width w, and gives its height.
static int an_pane_layout(an_pane_space *s, an_pane_node *n, int x, int y, int w) {
  int h = 0, line = an_px(s->w, !an_wins.phone ? 30 : n->is_entry ? *n->hint ? 60 : 56 : n->kind == AN_UI_BUTTON ? 48 : 32), pad = an_px(s->w, n->padding * 4), gap = an_px(s->w, n->gap * 4), top = y;
  if (n->width && n->natural < w) w = n->natural;
  if (n->label) {
    int size = an_pane_measure(s, n->label_text, 0, w).cy;
    n->label_at = (RECT){x, y, x + w, y + size};
    y += size + an_px(s->w, 4);
  }
  if (n->is_drawer) { // here is only the open tab. For the menu itself see an_phone_menu
    for (an_pane_node *c = n->first; c; c = c->next) if (c->is_page) h = an_pane_layout(s, c, x, y, w);
  } else if (n->kind == AN_UI_TABS && n->at_bottom) h = n->first ? an_pane_layout(s, n->first, x, y, w) : 0;
  else if (n->kind == AN_UI_TABS) {
    h = an_px(s->w, AN_PANE_STRIP);
    if (n->first) h += an_px(s->w, 12) + an_pane_layout(s, n->first, x, y + h + an_px(s->w, 12), w);
  } else if (n->kind == AN_UI_COLUMN) {
    for (an_pane_node *c = an_pane_seen(n->first); c; c = an_pane_seen(c->next)) {
      bool natural = ((c->kind == AN_UI_BUTTON && !an_wins.phone) || (c->kind == AN_UI_CHECKBOX && !c->is_switch) || c->kind == AN_UI_IMAGE || c->kind == AN_UI_ICON) && c->natural < w - 2 * pad;
      h += an_pane_layout(s, c, x + pad, y + pad + h, natural ? c->natural : w - 2 * pad) + (an_pane_seen(c->next) ? gap : 0);
    }
    h += 2 * pad;
  } else if (n->kind == AN_UI_ROW) {
    int count = 0, growing = 0, sum = 0, soft = 0, room = w - 2 * pad;
    bool labels = false;
    an_pane_node *list = NULL;
    for (an_pane_node *c = n->first; c; c = c->next) {
      count++, sum += c->natural, growing += an_pane_grows(c), labels |= c->label != NULL;
      if (c->kind == AN_UI_LIST || c->kind == AN_UI_TABLE || c->kind == AN_UI_TEXTAREA) list = c;
      if (c->kind != AN_UI_BUTTON && c->kind != AN_UI_CHECKBOX) soft += c->natural;
    }
    room -= (count - 1) * gap;
    int extra = room - sum, at = x + pad;
    for (an_pane_node *c = n->first; c; c = c->next) {
      int one = c->natural;
      if (extra > 0 && an_pane_grows(c)) one += extra / growing;
      else if (extra < 0 && soft && c->kind != AN_UI_BUTTON && c->kind != AN_UI_CHECKBOX) one += (int)((int64_t)extra * c->natural / soft);
      if (one < 1) one = 1;
      int size = an_pane_layout(s, c, at, y + pad, one);
      if (size > h) h = size;
      at += one + gap;
    }
    for (an_pane_node *c = n->first; c; c = c->next) { // beside a field with a label, others go to the line of the field
      if (c->is_card) c->at.bottom = y + pad + h; // cards beside each other are equally high
      if (c->kind == AN_UI_COLUMN || c->kind == AN_UI_TABS) continue;
      int free_space = h - (c->at.bottom - y - pad);
      if (list) { // beside a list, others start where it starts
        if (!c->label && c != list) an_pane_move(c, list->at.top - c->at.top);
        continue;
      }
      an_pane_move(c, !labels ? free_space / 2 : c->kind == AN_UI_TEXT || c->kind == AN_UI_CHECKBOX ? free_space - (free_space > line / 4 ? an_px(s->w, 4) : 0) : free_space);
    }
    h += 2 * pad;
  } else if (n->kind == AN_UI_TEXT) h = an_pane_measure(s, n->text, n->level, w).cy;
  else if (n->kind == AN_UI_CHECKBOX) h = an_px(s->w, n->is_switch ? 44 : an_wins.phone ? 36 : 24);
  else if (n->kind == AN_UI_ICON) h = an_px(s->w, 24);
  else if (n->kind == AN_UI_DIVIDER) h = 2;
  else if (n->kind == AN_UI_TEXTAREA) h = (n->height ? n->height : 5) * an_pane_measure(s, L"X", 0, 0).cy + an_px(s->w, 10) + n->more;
  else if (n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE) h = an_px(s->w, n->height ? n->height * 4 : n->kind == AN_UI_LIST ? 150 : 180) + n->more;
  else if (n->kind == AN_UI_IMAGE) h = n->picture ? MulDiv(w, n->picture_height, n->picture_width) : an_pane_measure(s, n->text, 0, w).cy;
  else h = line;
  n->at = (RECT){x, y, x + w, y + h};
  return y + h - top;
}

// A list without `height` takes the space that is left below. Does `n` have one?
static bool an_pane_tall(an_pane_node *n) {
  bool tall = (n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE || n->kind == AN_UI_TEXTAREA) && !n->height;
  n->more = 0;
  for (an_pane_node *c = n->first; c; c = c->next) tall |= an_pane_tall(c);
  return tall;
}

static void an_pane_spread(an_win *w, an_pane_node *n, int extra) {
  if (extra <= 0) return;
  if (n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE || n->kind == AN_UI_TEXTAREA) n->more = extra;
  int count = 0, room = n->at.bottom - n->at.top - 2 * an_px(w, n->padding * 4) + extra;
  for (an_pane_node *c = n->first; c; c = c->next) count += an_pane_tall(c);
  for (an_pane_node *c = n->first; c; c = c->next)
    if (an_pane_tall(c)) an_pane_spread(w, c, n->kind == AN_UI_ROW ? room - (c->at.bottom - (c->label ? c->label_at.top : c->at.top)) : extra / count);
}

static HWND an_pane_put(an_win *w, HWND h, RECT r, HWND after, int width, bool list) {
  if (w->from_right) r = (RECT){width - r.right, r.top, width - r.left, r.bottom};
  OffsetRect(&r, 0, -w->scroll);
  RECT now;
  GetWindowRect(h, &now);
  MapWindowPoints(NULL, w->window, (POINT *)&now, 2);
  int height = r.bottom - r.top + (list ? an_px(w, 300) : 0); // the open list of a select is part of its height
  bool still = now.left == r.left && now.top == r.top && now.right == r.right && (list || now.bottom == r.bottom);
  if (still && !w->changed) return h;
  SetWindowPos(h, after, r.left, r.top, r.right - r.left, height, SWP_NOACTIVATE | (w->changed ? 0 : SWP_NOZORDER) | (still ? SWP_NOMOVE | SWP_NOSIZE : SWP_NOCOPYBITS));
  return h;
}

static HWND an_pane_put_all(an_win *w, an_pane_node *n, HWND after, int width) {
  if (n->label) after = an_pane_put(w, n->label, n->label_at, after, width, false);
  RECT at = n->at;
  if (n->kind == AN_UI_TABS && n->control) { // only as large as its titles, because Windows draws grey behind them. The open tab is below it
    RECT first = {0}, last = {0};
    at.bottom = at.top + an_px(w, AN_PANE_STRIP);
    if (n->count) SendMessageW(n->control, 0x130A /* TCM_GETITEMRECT */, 0, (LPARAM)&first), SendMessageW(n->control, 0x130A, (WPARAM)(n->count - 1), (LPARAM)&last);
    if (at.left + last.right - first.left + 4 < at.right) at.right = at.left + last.right - first.left + 4;
  }
  if (n->control) after = an_pane_put(w, n->control, at, after, width, n->kind == AN_UI_SELECT);
  if (n->ghost && n->control) ShowWindow(n->control, SW_HIDE);
  if (n->ghost && n->label) ShowWindow(n->label, SW_HIDE);
  for (an_pane_node *c = n->first; c; c = c->next) after = an_pane_put_all(w, c, after, width);
  return after;
}

static void an_pane_fit(an_pane_space *s, an_pane_node *n) {
  if (n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE) an_pane_fit_columns(s, n);
  if (n->kind == AN_UI_IMAGE) an_pane_draw(s->w, n, n->at.right - n->at.left, n->at.bottom - n->at.top);
  if (n->is_entry && n->picture) an_pane_draw(s->w, n, an_px(s->w, 42), an_px(s->w, 42));
  for (an_pane_node *c = n->first; c; c = c->next) an_pane_fit(s, c);
}

#include "window_drawer.h"

static void an_win_layout(an_win *w) {
  if (!w->window || w->showing || IsIconic(w->window)) return;
  w->showing = true; // the scroll bar changes the size, which comes here again
  RECT r;
  an_pane_space s = {w, GetDC(w->window)};
  HGDIOBJ old = an_wins.use(s.dc, an_win_font(w, 0));
  bool tall = an_pane_tall(&w->root);
  an_pane_natural(&s, &w->root);
  GetClientRect(w->window, &r);
  int full = r.right + (GetWindowLongPtrW(w->window, GWL_STYLE) & WS_VSCROLL ? GetSystemMetrics(SM_CXVSCROLL) : 0);
  w->content = an_win_lay(&s, full);
  if (tall && w->content < r.bottom && !w->drawer_open) {
    an_pane_spread(w, &w->root, r.bottom - w->content);
    w->content = an_win_lay(&s, full);
  }
  ShowScrollBar(w->window, SB_VERT, w->content > r.bottom);
  if (w->content > r.bottom) {
    GetClientRect(w->window, &r);
    w->content = an_win_lay(&s, r.right);
    SCROLLINFO bar = {sizeof bar, SIF_PAGE | SIF_RANGE, 0, w->content - 1, (UINT)r.bottom, 0, 0};
    SetScrollInfo(w->window, SB_VERT, &bar, TRUE);
  }
  int most = w->content > r.bottom ? w->content - r.bottom : 0;
  if (w->scroll > most) w->scroll = most;
  SetScrollPos(w->window, SB_VERT, w->scroll, TRUE);
  an_pane_put_all(w, &w->root, HWND_TOP, r.right);
  an_phone_hide(w);
  an_pane_fit(&s, &w->root);
  an_wins.use(s.dc, old);
  ReleaseDC(w->window, s.dc);
  an_win_repaint(w);
  w->changed = w->showing = false;
}

static void an_win_scroll(an_win *w, int to) {
  RECT r;
  GetClientRect(w->window, &r);
  int most = w->content > r.bottom ? w->content - r.bottom : 0;
  to = to > most ? most : to < 0 ? 0 : to;
  if (to == w->scroll) return;
  ScrollWindowEx(w->window, 0, w->scroll - to, NULL, NULL, NULL, NULL, SW_SCROLLCHILDREN | SW_INVALIDATE | SW_ERASE);
  w->scroll = to;
  SetScrollPos(w->window, SB_VERT, to, TRUE);
  if (an_wins.phone && w->large) an_phone_draw_bar(w);
}

// ---------- A window ----------

static void an_win_new_fonts(an_win *w, an_pane_node *n) {
  if (n->control) SendMessageW(n->control, WM_SETFONT, (WPARAM)an_win_font(w, n->level), TRUE);
  n->fits = 0, n->dragged = false;
  if (n->label) SendMessageW(n->label, WM_SETFONT, (WPARAM)an_win_font(w, 0), TRUE);
  for (an_pane_node *c = n->first; c; c = c->next) an_win_new_fonts(w, c);
}

static an_pane_node *an_pane_main_button(an_pane_node *n) {
  if (n->main && n->control) return n;
  for (an_pane_node *c = n->first; c; c = c->next) {
    an_pane_node *found = an_pane_main_button(c);
    if (found) return found;
  }
  return NULL;
}

// A tap on a button. While its function waits for something, more taps do nothing.
static void an_pane_press(an_pane_node *n) {
  if (!n->tick) n->tick = an_get(sizeof *n->tick), *n->tick = (an_win_tick){0};
  if (n->tick->busy) n->tick->again += n->tick->again < 50;
  else n->tick->busy = true, an_win_start(NULL, n->event, NULL, false)->tick = n->tick;
}

// The person changed or clicked a part.
static void an_pane_used(an_win *w, HWND control, int what) {
  an_pane_node *n = (an_pane_node *)GetWindowLongPtrW(control, GWLP_USERDATA);
  if (!n || w->showing || n->disabled) return;
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  if (n->kind == AN_UI_BUTTON && what == BN_CLICKED && n->event) { if (an_wins.phone) an_pane_press(n), an_wins.dirty = true; else an_win_start(NULL, n->event, NULL, false); }
  if (n->kind == AN_UI_BUTTON && what == BN_CLICKED && n->set) {
    if (n->set == 'o') n->parent->tab = !n->parent->tab;
    else if (n->set == 't') w->drawer_scroll = n->parent->tab == n->set_number ? w->drawer_scroll : 0, n->parent->tab = (int)n->set_number;
    else if (n->set == 'p') n->set_number ? an_sound_play(n->set_text) : an_sound_stop();
    else an_more_put(n->set, n->place, n->set_number, n->set_text);
    an_wins.dirty = true;
  }
  if (n->kind == AN_UI_BUTTON && what == BN_CLICKED && (n->event || n->set == 't') && w->drawer_open && an_phone_in_drawer(n)) an_phone_drawer(w, false);
  if (n->kind == AN_UI_CHECKBOX && what == BN_CLICKED) *(bool *)n->place = SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED, an_wins.dirty = true;
  if (n->is_switch && n->event && what == BN_CLICKED) an_pane_press(n);
  an_str *text = NULL;
  if (n->kind == AN_UI_INPUT && what == EN_CHANGE) n->typed = true;
  if ((n->kind == AN_UI_INPUT || n->kind == AN_UI_TEXTAREA) && what == EN_CHANGE) {
    int len = GetWindowTextLengthW(control);
    wchar_t *now = an_get(((size_t)len + 1) * sizeof *now);
    len = GetWindowTextW(control, now, len + 1);
    an_pane_set(&n->text, now);
    if (n->kind == AN_UI_TEXTAREA) { // \n in the program
      wchar_t *plain = an_get(((size_t)len + 1) * sizeof *plain);
      int count = 0;
      for (int i = 0; i < len; i++) if (n->text[i] != L'\r' || n->text[i + 1] != L'\n') plain[count++] = n->text[i];
      text = an_from_wide(plain, count);
      free(plain);
    } else text = an_from_wide(n->text, len);
  }
  if (n->kind == AN_UI_SELECT && what == CBN_SELCHANGE) {
    LRESULT i = SendMessageW(control, CB_GETCURSEL, 0, 0);
    if (i >= 0 && i < n->option_count) text = an_from_wide(n->options[i], (int)wcslen(n->options[i]));
  }
  if (text) {
    an_str *old = *(an_str **)n->place;
    *(an_str **)n->place = text;
    an_release(old);
    an_wins.dirty = true;
  }
  an_owner_use(owner);
}

static void an_wins_step(int ms);
static void an_win_reach(an_win *w);

// Of a menu, or of a part with a shortcut.
static void an_pane_do(an_pane_node *n) {
  if (n->disabled) return;
  if (n->control) SendMessageW(n->control, BM_CLICK, 0, 0);
  else if (n->kind == AN_UI_CHECKBOX) *(bool *)n->place = !*(bool *)n->place, an_wins.dirty = true;
  else if (n->event) an_win_start(NULL, n->event, NULL, false);
}

static an_pane_node *an_pane_find(an_pane_node *n, int id, int key) {
  if ((id && n->id == id) || (key && n->key == key)) return n;
  for (an_pane_node *c = n->first; c; c = c->next) {
    an_pane_node *found = an_pane_find(c, id, key);
    if (found) return found;
  }
  return NULL;
}

// Shortcuts, and Enter in a list. True when the key is used.
static bool an_win_key(an_win *w, const MSG *m) {
  if ((m->message != WM_KEYDOWN && m->message != WM_SYSKEYDOWN) || !IsWindowEnabled(w->window)) return false;
  int key = (int)m->wParam;
  if (an_wins.phone && an_phone_key(w, key)) return true;
  an_pane_node *at = (an_pane_node *)GetWindowLongPtrW(m->hwnd, GWLP_USERDATA);
  if (at && at->kind == AN_UI_TEXTAREA && at->control == m->hwnd) {
    bool shift = GetKeyState(VK_SHIFT) < 0, ctrl = GetKeyState(VK_CONTROL) < 0;
    if (key == VK_ESCAPE) return true; // Windows would close the window
    if (key == 'A' && ctrl && !shift && GetKeyState(VK_MENU) >= 0) return SendMessageW(m->hwnd, EM_SETSEL, 0, -1), true;
    if (key == VK_TAB && !ctrl) { // goes to the next part, as in every other field
      HWND next = GetNextDlgTabItem(w->window, m->hwnd, shift);
      if (next) SetFocus(next), an_win_reach(w);
      return true;
    }
  }
  if (key == VK_RETURN && at && m->hwnd != w->window && at->control == m->hwnd && an_pane_open(at, -1)) return true;
  if (!((key >= '0' && key <= '9') || (key >= 'A' && key <= 'Z') || (key >= VK_F1 && key <= VK_F12))) return false;
  key |= (GetKeyState(VK_SHIFT) < 0 ? 256 : 0) | (GetKeyState(VK_CONTROL) < 0 ? 512 : 0) | (GetKeyState(VK_MENU) < 0 ? 1024 : 0);
  an_pane_node *n = an_pane_find(&w->root, 0, key);
  if (n && !(m->lParam & 1 << 30)) an_pane_do(n); // not again and again while it is held
  return n != NULL;
}

#include "window_phone.h"
#include "window_notify.h"
#include "window_popup.h"
#include "window_more.h"
#include "window_device.h"
#include "window_saved.h"

static LRESULT CALLBACK an_win_proc(HWND h, UINT message, WPARAM a, LPARAM b) {
  an_win *w = (an_win *)GetWindowLongPtrW(h, GWLP_USERDATA);
  LRESULT answer;
  if (!w) return DefWindowProcW(h, message, a, b);
  if (an_wins.phone && an_phone_proc(w, message, a, b, &answer)) return answer;
  switch (message) {
    case WM_COMMAND:
      if (b) an_pane_used(w, (HWND)b, HIWORD(a));
      else {
        an_pane_node *n = an_pane_find(&w->root, LOWORD(a), 0);
        if (n) an_pane_do(n);
      }
      return 0;
    case WM_NOTIFY: return an_pane_told(w, (NMHDR *)b);
    case DM_GETDEFID: { // Enter
      an_pane_node *n = an_pane_main_button(&w->root);
      return n && !n->disabled ? MAKELRESULT(GetDlgCtrlID(n->control), DC_HASDEFID) : 0;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN: case WM_CTLCOLOREDIT: case WM_CTLCOLORLISTBOX: {
      LRESULT brush = an_win_colors(w, message, (HDC)a, (HWND)b);
      if (brush) return brush;
      break;
    }
    case WM_ERASEBKGND:
      an_win_erase(w, (HDC)a);
      return 1;
    case WM_SETTINGCHANGE: case WM_SYSCOLORCHANGE: // perhaps the person changed to the dark look
      an_wins_look();
      an_wins.dirty = true;
      break;
    case 0x91: case 0x92: // the bar with the menus
      if (w->dark && an_win_draw_menu(w, message, b)) return 0;
      break;
    case WM_NCPAINT: case WM_NCACTIVATE: {
      LRESULT r = DefWindowProcW(h, message, a, b);
      if (w->dark && w->menu) an_win_menu_line(w);
      return r;
    }
    case WM_DRAWITEM: { // a picture
      const DRAWITEMSTRUCT *draw = (const DRAWITEMSTRUCT *)b;
      an_pane_node *n = draw->CtlType == ODT_STATIC ? (an_pane_node *)GetWindowLongPtrW(draw->hwndItem, GWLP_USERDATA) : NULL;
      if (!n || !n->bitmap) return TRUE;
      HDC from = an_wins.memory(draw->hDC);
      HGDIOBJ old = an_wins.use(from, n->bitmap);
      an_wins.copy(draw->hDC, 0, 0, n->made_width, n->made_height, from, 0, 0, SRCCOPY);
      an_wins.use(from, old);
      an_wins.end(from);
      return TRUE;
    }
    case WM_SIZE:
      an_win_layout(w);
      return 0;
    case WM_DPICHANGED: {
      const RECT *r = (const RECT *)b;
      w->dpi = HIWORD(a);
      HFONT old[4];
      memcpy(old, w->fonts, sizeof old);
      memset(w->fonts, 0, sizeof w->fonts);
      an_win_new_fonts(w, &w->root);
      for (int i = 0; i < 4; i++) if (old[i]) an_wins.drop(old[i]);
      SetWindowPos(h, NULL, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      an_win_layout(w);
      return 0;
    }
    case WM_MOUSEWHEEL:
      an_win_scroll(w, w->scroll - (short)HIWORD(a) * an_px(w, 90) / WHEEL_DELTA);
      return 0;
    case WM_VSCROLL: {
      SCROLLINFO bar = {.cbSize = sizeof bar, .fMask = SIF_ALL};
      GetScrollInfo(h, SB_VERT, &bar);
      int to = w->scroll, page = (int)bar.nPage;
      switch (LOWORD(a)) {
        case SB_LINEUP: to -= an_px(w, 30); break;
        case SB_LINEDOWN: to += an_px(w, 30); break;
        case SB_PAGEUP: to -= page; break;
        case SB_PAGEDOWN: to += page; break;
        case SB_TOP: to = 0; break;
        case SB_BOTTOM: to = bar.nMax; break;
        case SB_THUMBTRACK: case SB_THUMBPOSITION: to = bar.nTrackPos; break;
      }
      an_win_scroll(w, to);
      return 0;
    }
    // While someone moves the window or opens its menu, Windows waits in a loop of its own. The timer keeps the tasks going.
    case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP: w->menu_open = message == WM_ENTERMENULOOP, SetTimer(h, 1, 15, NULL); break;
    case WM_EXITSIZEMOVE: case WM_EXITMENULOOP: w->menu_open = false, an_wins.dirty = true, KillTimer(h, 1); break;
    case WM_TIMER:
      an_wins_step(0);
      return 0;
    case WM_ACTIVATE: // comes back to the field where the person was
      if (LOWORD(a) != WA_INACTIVE) {
        an_win_dark_menus(w);
        break;
      }
      SetPropW(h, L"asaan_focus", GetFocus());
      break;
    case WM_SETFOCUS: {
      HWND last = GetPropW(h, L"asaan_focus");
      if (last && IsChild(h, last)) SetFocus(last);
      return 0;
    }
    case WM_CLOSE:
      w->closing = true;
      an_wins.dirty = true;
      return 0;
    default: break;
  }
  return DefWindowProcW(h, message, a, b);
}

// Someone who uses the keyboard comes to a part below the end of the window: scrolls to it.
static void an_win_reach(an_win *w) {
  HWND at = GetFocus();
  RECT r, all;
  if (!at || !IsChild(w->window, at)) return;
  GetClientRect(w->window, &all);
  GetWindowRect(at, &r);
  MapWindowPoints(NULL, w->window, (POINT *)&r, 2);
  int space = an_px(w, 16);
  if (r.top < 0) an_win_scroll(w, w->scroll + r.top - 2 * space);
  else if (r.bottom > all.bottom) an_win_scroll(w, w->scroll + r.bottom - all.bottom + space);
}

// Where a person starts: the first field, when it can be seen. Otherwise the first part that takes the focus.
static an_pane_node *an_pane_first_field(an_pane_node *n) {
  if ((n->kind == AN_UI_INPUT || n->kind == AN_UI_TEXTAREA || n->kind == AN_UI_SELECT) && !n->disabled) return n;
  for (an_pane_node *c = n->first; c; c = c->next) {
    an_pane_node *found = an_pane_first_field(c);
    if (found) return found;
  }
  return NULL;
}

static void an_win_open_now(an_win *w) {
  static ATOM class;
  if (!class) {
    WNDCLASSEXW c = {.cbSize = sizeof c, .lpfnWndProc = an_win_proc, .hInstance = GetModuleHandleW(NULL), .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW),
                     .hIcon = LoadIconW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1)), .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1), .lpszClassName = L"AsaanWindow"};
    if (!c.hIcon) c.hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION);
    else c.hIconSm = LoadImageW(c.hInstance, MAKEINTRESOURCEW(1), IMAGE_ICON, GetSystemMetrics(SM_CXSMICON), GetSystemMetrics(SM_CYSMICON), 0);
    class = RegisterClassExW(&c);
  }
  w->window = CreateWindowExW(WS_EX_CONTROLPARENT, L"AsaanWindow", L"", (an_wins.phone ? WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX : WS_OVERLAPPEDWINDOW) | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
  if (!w->window) an_stop(0, "Windows could not open a window");
  w->dpi = an_wins.dpi ? (int)an_wins.dpi(w->window) : 96;
  w->width = 640, w->height = 480;
  w->showing = true;
  SetWindowLongPtrW(w->window, GWLP_USERDATA, (LONG_PTR)w);
  if (an_wins.phone) an_phone_resize(w); else an_win_resize(w);
}

// Runs the code of the window, and shows what is different now.
static void an_win_show(an_win *w) {
  bool first = !w->window;
  if (first) an_win_open_now(w);
  w->showing = true;
  an_pane = w;
  w->root.gap = 3, w->root.padding = 4, w->root.back = w->root.ink = AN_NO_COLOR, w->want_dark = -1, w->want_on = w->want_turned = false, w->want_light = 0;
  w->tabs = w->drawer = NULL, w->large = false;
  an_popups_forget(w);
  an_pane_enter(&w->root);
  w->show(w->state);
  an_pane_leave();
  an_pane = NULL;
  if (!w->drawer && w->drawer_open) an_phone_drawer(w, false); // it is gone
  if (an_wins.phone && ((w->tabs != NULL) != w->bar || w->want_turned != w->is_turned)) w->bar = w->tabs != NULL, w->is_turned = w->want_turned, an_phone_resize(w);
  an_win_menu(w);
  an_win_dress(w);
  w->showing = false;
  an_win_layout(w);
  HWND at = GetFocus();
  if (first) {
    RECT r;
    GetClientRect(w->window, &r);
    an_pane_node *field = an_pane_first_field(&w->root);
    HWND start = field && field->at.bottom <= r.bottom ? field->control : GetNextDlgTabItem(w->window, NULL, FALSE);
    if (start) SetPropW(w->window, L"asaan_focus", start);
    if (an_wins.phone) return; // see an_phone_front
    ShowWindow(w->window, SW_SHOWNORMAL);
    SetForegroundWindow(w->window);
    if (start) SetFocus(start);
  } else if (GetActiveWindow() == w->window && (!at || at == w->window || !IsWindowEnabled(at))) {
    HWND next = GetNextDlgTabItem(w->window, NULL, FALSE); // the part with the focus is gone
    if (next) SetFocus(next);
  }
}

static void an_win_free(an_win *w) {
  an_popups_forget(w);
  if (w->window) SetWindowLongPtrW(w->window, GWLP_USERDATA, 0);
  an_pane_free(&w->root);
  if (w->window) RemovePropW(w->window, L"asaan_focus"), DestroyWindow(w->window);
  for (int i = 0; i < 4; i++) if (w->fonts[i]) an_wins.drop(w->fonts[i]);
  free(w->title);
  an_drop(w->state);
  free(w);
}

// Details(note).open(). Takes the state over.
static void an_win_open(an_head *state, bool (*make)(an_head *), void (*show)(an_head *)) {
  an_win *w = an_get(sizeof *w), **last = &an_wins.first;
  *w = (an_win){.state = state, .make = make, .show = show, .dpi = 96};
  while (*last) last = &(*last)->next;
  *last = w;
  if (show == an_wins.login_show) an_wins.signed_in = false;
  an_win_start(w, NULL, NULL, false);
}

// close()
static void an_win_close(const an_head *state) {
  for (an_win *w = an_wins.first; w; w = w->next) if (w->state == state) w->closing = true;
}

// ---------- One loop for the person and for the tasks ----------

static DWORD WINAPI an_wins_network(void *unused) {
  (void)unused;
  for (;;) {
    WaitForSingleObject(an_wins.start, INFINITE);
    an_net_poll(an_wins.list, an_wins.count, an_wins.ms);
    SetEvent(an_wins.finished);
  }
}

// Instead of an_net_poll: ends also when there is a message for a window.
static void an_wins_wait(an_net_wait *list, int count, int ms) {
  if (ms > 0 && HIWORD(GetQueueStatus(QS_ALLINPUT))) ms = 0;
  if (ms <= 0) return an_net_poll(list, count, 0);
  an_wins.list = list, an_wins.count = count, an_wins.ms = ms;
  SetEvent(an_wins.start);
  if (MsgWaitForMultipleObjectsEx(1, &an_wins.finished, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE) == WAIT_OBJECT_0) return;
  an_ring(); // the other thread comes back
  WaitForSingleObject(an_wins.finished, INFINITE);
}

// Lets the tasks work. When they did something, the windows are shown again, but not more than about 60 times a second.
static int an_wins_timers(int64_t now, int ms) { // starts what must start now, and gives how long to wait at most
  for (an_win *w = an_wins.first; w; w = w->next) {
    if (!w->ready || w->closing || w->showing) continue;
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
        if (t->next <= now) t->next = now + t->every; // the computer was asleep, or busy
        if (!t->busy) t->busy = true, an_win_start(NULL, n->event, NULL, false)->tick = t, ms = 0;
      }
      if (t->next - now < ms) ms = (int)(t->next - now);
    }
  }
  return ms;
}

static void an_wins_step(int ms) {
  an_wins.rounds++;
  an_laters_step();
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

static void an_wins_messages(void) {
  MSG m;
  int64_t until = an_net_ms() + 20;
  while (an_net_ms() <= until && PeekMessageW(&m, NULL, 0, 0, PM_REMOVE)) {
    HWND top = m.hwnd ? GetAncestor(m.hwnd, GA_ROOT) : NULL;
    an_win *w = top ? an_wins.first : NULL;
    while (w && w->window != top) w = w->next;
    if (w && an_win_key(w, &m)) continue;
    if (w && IsDialogMessageW(top, &m)) {
      if (m.message == WM_KEYDOWN && m.wParam == VK_TAB) an_win_reach(w);
      continue;
    }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
}

// When the Login screen closes, the screens that waited for it start again. Without a login they close too.
static void an_win_after_login(void) {
  bool closes = false;
  for (const an_win *w = an_wins.first; w; w = w->next) closes |= w->closing && an_wins.login_show && w->show == an_wins.login_show;
  for (an_win *w = an_wins.first; w && closes; w = w->next) {
    if (!w->waits) continue;
    w->waits = false;
    if (w->closing) continue;
    if (an_wins.signed_in) an_win_start(w, NULL, NULL, false);
    else w->closing = true;
  }
}

static bool an_wins_run(void *open_main) {
  an_task *me = an_wins.main = an_task_now;
  ((void (*)(void))open_main)();
  if (an_app_started) an_app_started();
  while (an_wins.first) {
    an_park(0, false);
    an_wins.turns = 1; // this one is not a reason to show them again
    an_wins.dirty = false;
    an_win_after_login();
    for (an_win *w = an_wins.first; w; w = w->next) if (w->ready && !w->closing) an_win_show(w);
    if (an_wins.phone) an_phone_front();
    for (an_win **at = &an_wins.first, *w; (w = *at);) if (w->closing) *at = w->next, an_win_free(w); else at = &w->next;
    if (an_wins.phone) an_phone_bars(), an_popups_show();
    for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
    an_wins.shown_at = an_net_ms();
  }
  // The last window is closed. What still runs, such as saving, gets a moment to finish.
  an_win_live_stop();
  for (int64_t until = an_net_ms() + 3000; me->left;)
    if ((an_park(until, false) || (until && an_net_ms() >= until)) && me->left) { // other tasks wake this one all the time
      for (an_task *c = me->children; c; c = c->brother) an_cancel(c);
      until = 0;
    }
  for (an_win *w; (w = an_wins.first);) an_wins.first = w->next, an_win_free(w);
  for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
  an_undo_forget();
  an_check_owner(0);
  return true;
}

// Opens the first window, and comes back when all are closed.
static void an_run_windows(void (*open_main)(void), bool phone) {
  HMODULE gdi = LoadLibraryW(L"gdi32.dll"), user = GetModuleHandleW(L"user32.dll"), controls = LoadLibraryW(L"comctl32.dll");
  struct { DWORD size, which; } all = {8, 0x4009 /* ICC_STANDARD_CLASSES, ICC_LISTVIEW_CLASSES, ICC_TAB_CLASSES */};
  BOOL(WINAPI *start)(void *) = controls ? (void *)GetProcAddress(controls, "InitCommonControlsEx") : NULL;
  if (start) start(&all);
  an_wins.phone = phone;
  void *(WINAPI *pictures)(int, int, UINT, int, int) = phone && controls ? (void *)GetProcAddress(controls, "ImageList_Create") : NULL;
  UINT(WINAPI *dpi)(void) = (void *)GetProcAddress(user, "GetDpiForSystem");
  if (pictures) an_wins.tall = pictures(1, MulDiv(48, dpi ? (int)dpi() : 96, 96), 0, 1, 1), an_wins.taller = pictures(1, MulDiv(62, dpi ? (int)dpi() : 96, 96), 0, 1, 1);
  an_wins.font = (void *)GetProcAddress(gdi, "CreateFontIndirectW");
  an_wins.use = (void *)GetProcAddress(gdi, "SelectObject");
  an_wins.drop = (void *)GetProcAddress(gdi, "DeleteObject");
  an_wins.back = (void *)GetProcAddress(gdi, "SetBkColor");
  an_wins.bitmap = (void *)GetProcAddress(gdi, "CreateDIBSection");
  an_wins.memory = (void *)GetProcAddress(gdi, "CreateCompatibleDC");
  an_wins.copy = (void *)GetProcAddress(gdi, "BitBlt");
  an_wins.end = (void *)GetProcAddress(gdi, "DeleteDC");
  an_wins_look_start(gdi);
  an_wins.dpi = (void *)GetProcAddress(user, "GetDpiForWindow");
  an_wins.frame = (void *)GetProcAddress(user, "AdjustWindowRectExForDpi");
  an_wins.start = CreateEventW(NULL, FALSE, FALSE, NULL);
  an_wins.finished = CreateEventW(NULL, FALSE, FALSE, NULL);
  HANDLE thread = CreateThread(NULL, 1 << 18, an_wins_network, NULL, 0, NULL);
  if (!thread || !an_wins.start || !an_wins.finished) an_stop(0, "The program could not start its windows");
  CloseHandle(thread);
  an_on_stop = an_win_stop;
  an_net_poll_now = an_wins_wait;
  an_main_job m = {.run = an_wins_run, .data = (void *)open_main};
  an_root *r = an_root_start(&(an_limits){.memory = INT64_MAX / 2, .big_stack = true}, an_main_run, &m, an_main_finished);
  if (!r) an_stop(0, "The program could not start its first task");
  r->memory.stop = NULL; // a mistake ends the program, as everywhere outside requests
  while (!m.ended) {
    an_wins_step(1000);
    an_wins_messages();
  }
  an_net_poll_now = an_net_poll;
  if (!an_loop_end(10000)) an_stop(0, "Some work did not stop in time");
}

#endif
#endif
