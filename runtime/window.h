// Windows apps: window Main() { text("Hello") }, with the real buttons and text fields of Windows.
// After each change, the code of a window runs again from its start and names the parts that it wants. The parts of
// the last time are kept in a tree: what is the same stays, and only the differences reach Windows.
// All of this is in the thread of the tasks. gdi32 and comctl32 are opened while running, so no more files are needed to build.
#ifndef AN_WINDOW_H
#define AN_WINDOW_H
#ifdef _WIN32

// ---------- What is on the screen ----------

typedef enum { AN_UI_COLUMN, AN_UI_ROW, AN_UI_TEXT, AN_UI_BUTTON, AN_UI_INPUT, AN_UI_CHECKBOX, AN_UI_SELECT } an_pane_kind;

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
  int gap, padding, width; // in steps of 4 pixels. width 0: not given
  an_head *event;          // the function of onClick
  an_head *object;         // what `place` is in
  void *place;             // an_str * or bool: the state that it shows and changes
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
  int width, height, dpi, scroll, content;
  HFONT fonts[4];
} an_win;

static struct {
  an_win *first;
  an_task *main;
  int64_t turns, shown_at; // turns: of tasks that were seen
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
  UINT(WINAPI *dpi)(HWND);
  BOOL(WINAPI *frame)(RECT *, DWORD, BOOL, DWORD, UINT);
} an_wins;

static an_win *an_pane; // the window whose code runs now
static an_pane_node *an_pane_in; // the column or row that gets the next part

static wchar_t *an_wide(const an_str *s) {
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
  an_win *window; // to make, or NULL
  struct an_win_job *next;
} an_win_job;

static HWND an_win_front(void) {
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
  wchar_t title[200] = L"", *words = an_wide(text);
  an_win_box b = {.text = words, .title = title, .owner = an_win_front(), .look = look};
  if (b.owner) GetWindowTextW(b.owner, title, 200);
  an_off_thread(an_win_box_run, &b);
  free(words);
  return b.answer == IDOK || b.answer == IDYES;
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

static bool an_win_job_run(void *data) {
  an_win_job *j = data;
  if (j->window) {
    if (j->window->make(j->window->state)) j->window->ready = true;
    else an_win_failed(), j->window->closing = true;
  } else {
    ((void (*)(an_head *))((an_fn *)j->event)->code)(j->event);
    if (an_failure) an_win_failed();
    an_drop(j->event);
  }
  fflush(stdout); // what it printed can be seen now
  j->next = an_wins.done; // the loop still looks at it once, so it is freed later
  an_wins.done = j;
  return true;
}

static void an_win_start(an_win *w, an_head *event) {
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  an_win_job *j = an_get(sizeof *j);
  *j = (an_win_job){.job = {.run = an_win_job_run, .data = j}, .window = w, .event = event ? an_share(event) : NULL};
  an_task *m = an_wins.main, *t = m->root->tasks < AN_MOST_TASKS ? an_task_new(m->root, m, &j->job) : NULL;
  if (!t) an_stop(0, "This started too many things at the same time");
  t->brother = m->children;
  m->children = t;
  m->left++;
  an_ready(t);
  an_owner_use(owner);
}

// ---------- The tree of parts ----------

static void an_pane_free(an_pane_node *n) {
  for (an_pane_node *c = n->first, *next; c; c = next) next = c->next, an_pane_free(c), free(c);
  n->first = n->last = NULL;
  if (n->control) SetWindowLongPtrW(n->control, GWLP_USERDATA, 0), DestroyWindow(n->control);
  if (n->label) DestroyWindow(n->label);
  for (int i = 0; i < n->option_count; i++) free(n->options[i]);
  free(n->options), free(n->text), free(n->label_text), free(n->hint);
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
  for (an_pane_node *old = an_pane_levels[--an_pane_depth].old, *next; old; old = next) next = old->next, an_pane_free(old), free(old), an_pane->changed = true;
  an_pane_in = an_pane_depth ? an_pane_levels[an_pane_depth - 1].node : NULL;
}

static an_pane_node *an_pane_next(an_pane_kind kind, int site) {
  an_pane_node **link = &an_pane_levels[an_pane_depth - 1].old, *n;
  while (*link && ((*link)->site != site || (*link)->kind != kind)) link = &(*link)->next;
  if ((n = *link)) *link = n->next;
  else {
    n = an_get(sizeof *n);
    n->kind = kind;
    n->site = site;
    an_pane->changed = true;
  }
  n->next = NULL;
  n->parent = an_pane_in;
  if (an_pane_in->last) an_pane_in->last->next = n; else an_pane_in->first = n;
  an_pane_in->last = n;
  return n;
}

static HFONT an_win_font(an_win *w, int level) {
  static const int sizes[] = {15, 26, 21, 17};
  int i = level > 3 ? 3 : level;
  if (!w->fonts[i]) {
    LOGFONTW f = {.lfHeight = -an_px(w, sizes[i]), .lfWeight = i ? 600 : 400, .lfCharSet = DEFAULT_CHARSET, .lfQuality = CLEARTYPE_QUALITY};
    wcscpy(f.lfFaceName, i ? L"Segoe UI Semibold" : L"Segoe UI");
    w->fonts[i] = an_wins.font(&f);
  }
  return w->fonts[i];
}

static HWND an_pane_control(an_pane_node *n, const wchar_t *class, const wchar_t *text, DWORD style, DWORD edge) {
  static int last_id = 100;
  if (++last_id > 60000) last_id = 101;
  HWND h = CreateWindowExW(edge | WS_EX_NOPARENTNOTIFY, class, text, WS_CHILD | WS_VISIBLE | style, 0, 0, 0, 0, an_pane->window, (HMENU)(INT_PTR)last_id, GetModuleHandleW(NULL), NULL);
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
  if (an_pane_set(&n->label_text, an_wide(label)) && n->label) SetWindowTextW(n->label, n->label_text);
  if (!*n->label_text) {
    if (n->label) DestroyWindow(n->label), n->label = NULL;
    return;
  }
  if (!n->label) n->label = an_pane_control(n, L"STATIC", n->label_text, SS_LEFT | SS_NOPREFIX, 0), SetWindowLongPtrW(n->label, GWLP_USERDATA, 0);
  an_pane_side(n->label, n->label_text, true);
}

static void an_pane_enable(an_pane_node *n, bool disabled) {
  if (n->disabled == disabled) return;
  n->disabled = disabled;
  EnableWindow(n->control, !disabled);
}

// ---------- The parts, as the compiler calls them ----------

static void an_pane_title(const an_str *title) {
  wchar_t *text = an_wide(title);
  if (!an_pane_set(&an_pane->title, text)) return;
  an_pane->from_right = an_from_right(an_pane->title);
  SetWindowTextW(an_pane->window, an_pane->title);
}

static void an_win_resize(an_win *w) {
  DWORD style = (DWORD)GetWindowLongPtrW(w->window, GWL_STYLE);
  RECT r = {0, 0, an_px(w, w->width), an_px(w, w->height)}, work;
  if (an_wins.frame) an_wins.frame(&r, style, FALSE, 0, (UINT)w->dpi); else AdjustWindowRectEx(&r, style, FALSE, 0);
  int width = r.right - r.left, height = r.bottom - r.top;
  if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) { // never larger than the screen
    if (width > work.right - work.left) width = work.right - work.left;
    if (height > work.bottom - work.top) height = work.bottom - work.top;
  }
  SetWindowPos(w->window, NULL, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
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

static void an_pane_text(int site, const an_str *text, int64_t level, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_TEXT, site);
  int size = level < 0 ? 0 : level > 6 ? 6 : (int)level;
  n->width = an_pane_steps(width);
  bool other = an_pane_set(&n->text, an_wide(text));
  if (!n->control) n->level = size, n->control = an_pane_control(n, L"STATIC", n->text, SS_LEFT | SS_NOPREFIX, 0);
  else {
    if (other) SetWindowTextW(n->control, n->text);
    if (n->level != size) n->level = size, SendMessageW(n->control, WM_SETFONT, (WPARAM)an_win_font(an_pane, size), TRUE);
  }
  an_pane_side(n->control, n->text, true);
}

// In a button, & would underline the next letter.
static wchar_t *an_pane_plain(const an_str *s) {
  wchar_t *from = an_wide(s), *to = an_get((wcslen(from) * 2 + 1) * sizeof *to), *at = to;
  for (wchar_t *c = from; *c; c++) {
    if (*c == L'&') *at++ = L'&';
    *at++ = *c;
  }
  free(from);
  return to;
}

static void an_pane_button(int site, const an_str *text, const an_str *kind, bool disabled, an_head *event, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_BUTTON, site);
  n->width = an_pane_steps(width);
  n->main = kind && kind->len == 4 && !memcmp(kind->data, "main", 4); // the one that Enter clicks
  bool other = an_pane_set(&n->text, an_pane_plain(text));
  if (!n->control) n->control = an_pane_control(n, L"BUTTON", n->text, WS_TABSTOP | (n->main ? BS_DEFPUSHBUTTON : BS_PUSHBUTTON), 0);
  else if (other) SetWindowTextW(n->control, n->text);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->event, event);
}

static void an_pane_input(int site, const an_str *label, const an_str *type, const an_str *hint, bool disabled, an_head *object, an_str **place, int64_t width) {
  an_pane_node *n = an_pane_next(AN_UI_INPUT, site);
  n->width = an_pane_steps(width);
  an_pane_label(n, label);
  bool other = an_pane_set(&n->text, an_wide(*place));
  bool secret = type && type->len == 8 && !memcmp(type->data, "password", 8);
  if (!n->control) {
    n->control = an_pane_control(n, L"EDIT", n->text, WS_TABSTOP | ES_AUTOHSCROLL | (secret ? ES_PASSWORD : 0), WS_EX_CLIENTEDGE);
    SendMessageW(n->control, EM_LIMITTEXT, 1000000, 0);
  } else if (other) {
    SetWindowTextW(n->control, n->text);
    SendMessageW(n->control, EM_SETSEL, (WPARAM)wcslen(n->text), (LPARAM)wcslen(n->text));
  }
  if (an_pane_set(&n->hint, an_wide(hint))) SendMessageW(n->control, 0x1501 /* EM_SETCUEBANNER */, FALSE, (LPARAM)n->hint);
  an_pane_side(n->control, *n->text ? n->text : n->hint, false);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
}

static void an_pane_checkbox(int site, const an_str *label, bool disabled, an_head *object, bool *place) {
  an_pane_node *n = an_pane_next(AN_UI_CHECKBOX, site);
  bool other = an_pane_set(&n->text, an_pane_plain(label));
  if (!n->control) n->control = an_pane_control(n, L"BUTTON", n->text, WS_TABSTOP | BS_AUTOCHECKBOX, 0);
  else if (other) SetWindowTextW(n->control, n->text);
  if ((SendMessageW(n->control, BM_GETCHECK, 0, 0) == BST_CHECKED) != *place) SendMessageW(n->control, BM_SETCHECK, *place ? BST_CHECKED : BST_UNCHECKED, 0);
  an_pane_enable(n, disabled);
  an_pane_hold(&n->object, object);
  n->place = place;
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
  for (int i = 0; i < count; i++) now[i] = an_wide(from[i]), same = same && an_pane_same(now[i], n->options[i]);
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

// ---------- Where each part goes ----------

typedef struct { an_win *w; HDC dc; } an_pane_space;

static SIZE an_pane_measure(an_pane_space *s, const wchar_t *text, int level, int width) { // width 0: on one line
  RECT r = {0, 0, width ? width : 1, 0};
  an_wins.use(s->dc, an_win_font(s->w, level));
  DrawTextW(s->dc, *text ? text : L" ", -1, &r, DT_CALCRECT | DT_NOPREFIX | DT_EXPANDTABS | (width ? DT_WORDBREAK | DT_EDITCONTROL : 0));
  return (SIZE){r.right + 1, r.bottom};
}

static bool an_pane_grows(const an_pane_node *n) {
  if (n->width) return false;
  if (n->kind == AN_UI_INPUT || n->kind == AN_UI_SELECT) return true;
  for (const an_pane_node *c = n->first; c; c = c->next) if (an_pane_grows(c)) return true;
  return false;
}

static int an_pane_natural(an_pane_space *s, an_pane_node *n) {
  int w = 0, all = 0;
  for (an_pane_node *c = n->first; c; c = c->next) {
    int one = an_pane_natural(s, c);
    if (one > w) w = one;
    all += one + (c != n->first ? an_px(s->w, n->gap * 4) : 0);
  }
  int least = 0;
  switch (n->kind) {
    case AN_UI_ROW: w = all; // and the padding
    // fall through
    case AN_UI_COLUMN: w += 2 * an_px(s->w, n->padding * 4); break;
    case AN_UI_TEXT: w = an_pane_measure(s, n->text, n->level, 0).cx; break;
    case AN_UI_BUTTON: w = an_pane_measure(s, n->text, 0, 0).cx + an_px(s->w, 28), least = an_px(s->w, 88); break;
    case AN_UI_CHECKBOX: w = an_pane_measure(s, n->text, 0, 0).cx + an_px(s->w, 24); break;
    case AN_UI_INPUT: least = an_px(s->w, 120); break;
    case AN_UI_SELECT:
      for (int i = 0; i < n->option_count; i++) {
        int one = an_pane_measure(s, n->options[i], 0, 0).cx + an_px(s->w, 32);
        if (one > w) w = one;
      }
      least = an_px(s->w, 120);
      if (w > an_px(s->w, 320)) w = an_px(s->w, 320);
      break;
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

// Puts `n` at x, y in the width w, and gives its height.
static int an_pane_layout(an_pane_space *s, an_pane_node *n, int x, int y, int w) {
  int h = 0, line = an_px(s->w, 30), pad = an_px(s->w, n->padding * 4), gap = an_px(s->w, n->gap * 4), top = y;
  if (n->width && n->natural < w) w = n->natural;
  if (n->label) {
    int size = an_pane_measure(s, n->label_text, 0, w).cy;
    n->label_at = (RECT){x, y, x + w, y + size};
    y += size + an_px(s->w, 4);
  }
  if (n->kind == AN_UI_COLUMN) {
    for (an_pane_node *c = n->first; c; c = c->next) {
      bool natural = (c->kind == AN_UI_BUTTON || c->kind == AN_UI_CHECKBOX) && c->natural < w - 2 * pad;
      h += an_pane_layout(s, c, x + pad, y + pad + h, natural ? c->natural : w - 2 * pad) + (c->next ? gap : 0);
    }
    h += 2 * pad;
  } else if (n->kind == AN_UI_ROW) {
    int count = 0, growing = 0, sum = 0, soft = 0, room = w - 2 * pad;
    bool labels = false;
    for (an_pane_node *c = n->first; c; c = c->next) {
      count++, sum += c->natural, growing += an_pane_grows(c), labels |= c->label != NULL;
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
      if (c->kind == AN_UI_COLUMN) continue;
      int free_space = h - (c->at.bottom - y - pad);
      an_pane_move(c, !labels ? free_space / 2 : c->kind == AN_UI_TEXT || c->kind == AN_UI_CHECKBOX ? free_space - (free_space > line / 4 ? an_px(s->w, 4) : 0) : free_space);
    }
    h += 2 * pad;
  } else if (n->kind == AN_UI_TEXT) h = an_pane_measure(s, n->text, n->level, w).cy;
  else if (n->kind == AN_UI_CHECKBOX) h = an_px(s->w, 24);
  else h = line;
  n->at = (RECT){x, y, x + w, y + h};
  return y + h - top;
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
  if (n->control) after = an_pane_put(w, n->control, n->at, after, width, n->kind == AN_UI_SELECT);
  for (an_pane_node *c = n->first; c; c = c->next) after = an_pane_put_all(w, c, after, width);
  return after;
}

static void an_win_layout(an_win *w) {
  if (!w->window || w->showing || IsIconic(w->window)) return;
  w->showing = true; // the scroll bar changes the size, which comes here again
  RECT r;
  an_pane_space s = {w, GetDC(w->window)};
  HGDIOBJ old = an_wins.use(s.dc, an_win_font(w, 0));
  an_pane_natural(&s, &w->root);
  GetClientRect(w->window, &r);
  int full = r.right + (GetWindowLongPtrW(w->window, GWL_STYLE) & WS_VSCROLL ? GetSystemMetrics(SM_CXVSCROLL) : 0);
  w->content = an_pane_layout(&s, &w->root, 0, 0, full);
  ShowScrollBar(w->window, SB_VERT, w->content > r.bottom);
  if (w->content > r.bottom) {
    GetClientRect(w->window, &r);
    w->content = an_pane_layout(&s, &w->root, 0, 0, r.right);
    SCROLLINFO bar = {sizeof bar, SIF_PAGE | SIF_RANGE, 0, w->content - 1, (UINT)r.bottom, 0, 0};
    SetScrollInfo(w->window, SB_VERT, &bar, TRUE);
  }
  int most = w->content > r.bottom ? w->content - r.bottom : 0;
  if (w->scroll > most) w->scroll = most;
  SetScrollPos(w->window, SB_VERT, w->scroll, TRUE);
  an_wins.use(s.dc, old);
  ReleaseDC(w->window, s.dc);
  an_pane_put_all(w, &w->root, HWND_TOP, r.right);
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
}

// ---------- A window ----------

static void an_win_new_fonts(an_win *w, an_pane_node *n) {
  if (n->control) SendMessageW(n->control, WM_SETFONT, (WPARAM)an_win_font(w, n->level), TRUE);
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

// The person changed or clicked a part.
static void an_pane_used(an_win *w, HWND control, int what) {
  an_pane_node *n = (an_pane_node *)GetWindowLongPtrW(control, GWLP_USERDATA);
  if (!n || w->showing || n->disabled) return;
  an_owner *owner = an_owner_use(&an_wins.main->root->memory);
  if (n->kind == AN_UI_BUTTON && what == BN_CLICKED && n->event) an_win_start(NULL, n->event);
  if (n->kind == AN_UI_CHECKBOX && what == BN_CLICKED) *(bool *)n->place = SendMessageW(control, BM_GETCHECK, 0, 0) == BST_CHECKED, an_wins.dirty = true;
  an_str *text = NULL;
  if (n->kind == AN_UI_INPUT && what == EN_CHANGE) {
    int len = GetWindowTextLengthW(control);
    wchar_t *now = an_get(((size_t)len + 1) * sizeof *now);
    len = GetWindowTextW(control, now, len + 1);
    text = an_from_wide(now, len);
    an_pane_set(&n->text, now);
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

static LRESULT CALLBACK an_win_proc(HWND h, UINT message, WPARAM a, LPARAM b) {
  an_win *w = (an_win *)GetWindowLongPtrW(h, GWLP_USERDATA);
  if (!w) return DefWindowProcW(h, message, a, b);
  switch (message) {
    case WM_COMMAND:
      if (b) an_pane_used(w, (HWND)b, HIWORD(a));
      return 0;
    case DM_GETDEFID: { // Enter
      an_pane_node *n = an_pane_main_button(&w->root);
      return n && !n->disabled ? MAKELRESULT(GetDlgCtrlID(n->control), DC_HASDEFID) : 0;
    }
    case WM_CTLCOLORSTATIC: case WM_CTLCOLORBTN:
      an_wins.back((HDC)a, GetSysColor(COLOR_WINDOW));
      return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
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
    case WM_ENTERSIZEMOVE: case WM_ENTERMENULOOP: SetTimer(h, 1, 15, NULL); break;
    case WM_EXITSIZEMOVE: case WM_EXITMENULOOP: KillTimer(h, 1); break;
    case WM_TIMER:
      an_wins_step(0);
      return 0;
    case WM_ACTIVATE: // comes back to the field where the person was
      if (LOWORD(a) != WA_INACTIVE) break;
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
  if ((n->kind == AN_UI_INPUT || n->kind == AN_UI_SELECT) && !n->disabled) return n;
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
                     .hIcon = LoadIconW(NULL, (LPCWSTR)IDI_APPLICATION), .hbrBackground = (HBRUSH)(COLOR_WINDOW + 1), .lpszClassName = L"AsaanWindow"};
    class = RegisterClassExW(&c);
  }
  w->window = CreateWindowExW(WS_EX_CONTROLPARENT, L"AsaanWindow", L"", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, CW_USEDEFAULT, CW_USEDEFAULT, 100, 100, NULL, NULL, GetModuleHandleW(NULL), NULL);
  if (!w->window) an_stop(0, "Windows could not open a window");
  w->dpi = an_wins.dpi ? (int)an_wins.dpi(w->window) : 96;
  w->width = 640, w->height = 480;
  w->showing = true;
  SetWindowLongPtrW(w->window, GWLP_USERDATA, (LONG_PTR)w);
  an_win_resize(w);
}

// Runs the code of the window, and shows what is different now.
static void an_win_show(an_win *w) {
  bool first = !w->window;
  if (first) an_win_open_now(w);
  w->showing = true;
  an_pane = w;
  w->root.gap = 3, w->root.padding = 4;
  an_pane_enter(&w->root);
  w->show(w->state);
  an_pane_leave();
  an_pane = NULL;
  w->showing = false;
  an_win_layout(w);
  HWND at = GetFocus();
  if (first) {
    RECT r;
    GetClientRect(w->window, &r);
    an_pane_node *field = an_pane_first_field(&w->root);
    HWND start = field && field->at.bottom <= r.bottom ? field->control : GetNextDlgTabItem(w->window, NULL, FALSE);
    if (start) SetPropW(w->window, L"asaan_focus", start);
    ShowWindow(w->window, SW_SHOWNORMAL);
    SetForegroundWindow(w->window);
    if (start) SetFocus(start);
  } else if (GetActiveWindow() == w->window && (!at || at == w->window || !IsWindowEnabled(at))) {
    HWND next = GetNextDlgTabItem(w->window, NULL, FALSE); // the part with the focus is gone
    if (next) SetFocus(next);
  }
}

static void an_win_free(an_win *w) {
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
  an_win_start(w, NULL);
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
static void an_wins_step(int ms) {
  int64_t now = an_net_ms(), next = an_wins.shown_at + 15;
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
    if (w && IsDialogMessageW(top, &m)) {
      if (m.message == WM_KEYDOWN && m.wParam == VK_TAB) an_win_reach(w);
      continue;
    }
    TranslateMessage(&m);
    DispatchMessageW(&m);
  }
}

static bool an_wins_run(void *open_main) {
  an_task *me = an_wins.main = an_task_now;
  ((void (*)(void))open_main)();
  while (an_wins.first) {
    an_park(0, false);
    an_wins.turns = 1; // this one is not a reason to show them again
    an_wins.dirty = false;
    for (an_win *w = an_wins.first; w; w = w->next) if (w->ready && !w->closing) an_win_show(w);
    for (an_win **at = &an_wins.first, *w; (w = *at);) if (w->closing) *at = w->next, an_win_free(w); else at = &w->next;
    for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
    an_wins.shown_at = an_net_ms();
  }
  // The last window is closed. What still runs, such as saving, gets a moment to finish.
  for (int64_t until = an_net_ms() + 3000; me->left;)
    if ((an_park(until, false) || (until && an_net_ms() >= until)) && me->left) { // other tasks wake this one all the time
      for (an_task *c = me->children; c; c = c->brother) an_cancel(c);
      until = 0;
    }
  for (an_win *w; (w = an_wins.first);) an_wins.first = w->next, an_win_free(w);
  for (an_win_job *j; (j = an_wins.done);) an_wins.done = j->next, free(j);
  an_check_owner(0);
  return true;
}

// Opens the first window, and comes back when all are closed.
static void an_run_windows(void (*open_main)(void)) {
  HMODULE gdi = LoadLibraryW(L"gdi32.dll"), user = GetModuleHandleW(L"user32.dll"), controls = LoadLibraryW(L"comctl32.dll");
  struct { DWORD size, which; } all = {8, 0x4000 /* ICC_STANDARD_CLASSES */};
  BOOL(WINAPI *start)(void *) = controls ? (void *)GetProcAddress(controls, "InitCommonControlsEx") : NULL;
  if (start) start(&all);
  an_wins.font = (void *)GetProcAddress(gdi, "CreateFontIndirectW");
  an_wins.use = (void *)GetProcAddress(gdi, "SelectObject");
  an_wins.drop = (void *)GetProcAddress(gdi, "DeleteObject");
  an_wins.back = (void *)GetProcAddress(gdi, "SetBkColor");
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
