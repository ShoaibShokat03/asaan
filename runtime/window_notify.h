// notify(...) and remind(...) in the phone on a computer: a small card over the phone, so an app can be tried without a real one.
// Part of window.h. Reminders live only while the program runs. A real phone keeps them, see Later in Main.java.

typedef struct { char *title, *text, *open, *buttons; bool reply; int progress; } an_card_words; // of (malloc)

typedef struct an_later {
  struct an_later *next;
  char *name;
  an_card_words words;
  int64_t first, at; // milliseconds since 1970. first: the time that was asked for
  char every;        // h, d, w, m, y, or 0
} an_later;

static an_later *an_laters;
static struct { HWND window; wchar_t title[200], text[600], buttons[3][60]; int count, progress; char *open; bool writes, undo; } an_card;
#define AN_CARD_HIGH 64
#define AN_CARD_BUTTONS 40

// The person chose the card, or one of its buttons
static void an_card_open(int button) {
  char answer[200] = "", *open = an_card.open;
  if (an_card.undo && button >= 0) an_undo_now();
  an_card.open = NULL;
  if (button >= 0 && !(an_card.writes && button == an_card.count - 1)) WideCharToMultiByte(CP_UTF8, 0, an_card.buttons[button], -1, answer, sizeof answer, NULL, NULL);
  if (open && *open && an_open_screen && an_wins.main) {
    an_owner *owner = an_owner_use(&an_wins.main->root->memory);
    an_open_screen(&(an_open_from){open, answer, (int64_t)strlen(open), (int64_t)strlen(answer)});
    an_owner_use(owner);
    an_wins.dirty = true;
  }
  (free)(open);
}

static int64_t an_later_clock(void) {
  FILETIME t;
  GetSystemTimeAsFileTime(&t);
  return (int64_t)(((uint64_t)t.dwHighDateTime << 32 | t.dwLowDateTime) / 10000) - 11644473600000;
}

static LRESULT CALLBACK an_card_proc(HWND h, UINT message, WPARAM a, LPARAM b) {
  if (message == WM_LBUTTONDOWN) {
    RECT r;
    GetClientRect(h, &r);
    int low = an_card.count ? r.bottom * AN_CARD_HIGH / (AN_CARD_HIGH + AN_CARD_BUTTONS) : r.bottom, x = (short)LOWORD(b);
    int which = (short)HIWORD(b) < low || !r.right ? -1 : x * an_card.count / r.right;
    if (which >= an_card.count) which = an_card.count - 1;
    DestroyWindow(h);
    an_card_open(which);
    return 0;
  }
  if (message == WM_TIMER) return DestroyWindow(h), 0;
  if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
  if (message == WM_DESTROY && an_card.window == h) an_card.window = NULL;
  if (message != WM_PAINT) return DefWindowProcW(h, message, a, b);
  PAINTSTRUCT p;
  HDC dc = BeginPaint(h, &p);
  an_win *w = an_wins.first;
  while (w && w->window != an_wins.shown) w = w->next;
  if (w) {
    RECT r, words;
    GetClientRect(h, &r);
    an_look_fill(dc, &r, an_ph(w, AN_PH_LINE));
    InflateRect(&r, -1, -1);
    an_look_fill(dc, &r, an_ph(w, AN_PH_PAGE));
    if (an_card.count) {
      RECT low = r;
      r.bottom = r.top + (r.bottom - r.top) * AN_CARD_HIGH / (AN_CARD_HIGH + AN_CARD_BUTTONS), low.top = r.bottom;
      HGDIOBJ before = an_wins.use(dc, an_win_font(w, 0));
      for (int i = 0; i < an_card.count; i++) {
        RECT one = low;
        one.left = low.left + (low.right - low.left) * i / an_card.count, one.right = low.left + (low.right - low.left) * (i + 1) / an_card.count;
        an_look_words(dc, an_card.buttons[i], one, DT_NOPREFIX | 0x8000 | DT_CENTER, an_ph(w, AN_PH_MAIN));
      }
      an_wins.use(dc, before);
    }
    if (an_card.progress >= 0) {
      RECT line = {r.left, r.bottom - an_px(w, 4), r.right, r.bottom};
      an_look_fill(dc, &line, an_ph(w, AN_PH_LINE));
      if (w->from_right) line.left = line.right - (line.right - line.left) * an_card.progress / 100; else line.right = line.left + (line.right - line.left) * an_card.progress / 100;
      an_look_fill(dc, &line, an_ph(w, AN_PH_MAIN));
    }
    int icon = 0, size = an_px(w, 22), high = r.bottom - r.top;
    while (icon < AN_ICON_COUNT - 1 && strcmp(an_icons[icon].name, "bell")) icon++;
    RECT box = {r.left + an_px(w, 14), r.top + (high - size) / 2, r.left + an_px(w, 14) + size, 0};
    box.bottom = box.top + size;
    if (w->from_right) box.right = r.right - an_px(w, 14), box.left = box.right - size;
    an_soft s;
    if (an_soft_start(&s, dc, box)) an_soft_icon(&s, icon, 0, 0, (float)size, an_ph(w, AN_PH_MAIN)), an_soft_end(&s);
    words = r;
    if (w->from_right) words.right = box.left - an_px(w, 12), words.left += an_px(w, 14);
    else words.left = box.right + an_px(w, 12), words.right -= an_px(w, 14);
    UINT side = DT_NOPREFIX | 0x8000 | (w->from_right ? DT_RIGHT | DT_RTLREADING : DT_LEFT);
    HGDIOBJ old = an_wins.use(dc, an_win_font(w, 0));
    if (*an_card.text) {
      RECT low = words;
      words.top += an_px(w, 8), words.bottom = low.top = (r.top + r.bottom) / 2, low.bottom -= an_px(w, 8);
      an_look_words(dc, an_card.text, low, side, an_ph(w, AN_PH_SOFT));
    }
    an_look_words(dc, an_card.title, words, side, an_ph(w, AN_PH_INK));
    an_wins.use(dc, old);
  }
  EndPaint(h, &p);
  return 0;
}

static void an_card_show(const an_card_words *c) {
  const char *title = c->title, *text = c->text;
  static ATOM class;
  if (!class) {
    WNDCLASSEXW c = {.cbSize = sizeof c, .lpfnWndProc = an_card_proc, .hInstance = GetModuleHandleW(NULL), .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_ARROW), .lpszClassName = L"AsaanCard"};
    class = RegisterClassExW(&c);
  }
  if (!MultiByteToWideChar(CP_UTF8, 0, title, -1, an_card.title, 200)) an_card.title[199] = 0;
  if (!MultiByteToWideChar(CP_UTF8, 0, text, -1, an_card.text, 600)) an_card.text[599] = 0;
  if (an_card.window) DestroyWindow(an_card.window);
  (free)(an_card.open);
  an_card.open = c->open;
  if (c->open) {
    size_t n = strlen(c->open) + 1;
    if (!(an_card.open = (malloc)(n))) an_no_memory();
    memcpy(an_card.open, c->open, n);
  }
  an_card.undo = false;
  an_card.count = 0, an_card.progress = c->progress, an_card.writes = c->reply;
  for (const char *at = c->buttons; *at && an_card.count < 3; an_card.count++) { // one in each line
    int n = (int)strcspn(at, "\n"), wide = MultiByteToWideChar(CP_UTF8, 0, at, n, an_card.buttons[an_card.count], 59);
    an_card.buttons[an_card.count][wide] = 0;
    at += n + (at[n] == '\n');
  }
  RECT r = {0};
  POINT top = {0, 0};
  const an_win *w = an_wins.first;
  while (w && w->window != an_wins.shown) w = w->next;
  if (!w || !GetClientRect(w->window, &r) || !ClientToScreen(w->window, &top)) return;
  int space = an_px(w, 8);
  an_card.window = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"AsaanCard", an_card.title, WS_POPUP, top.x + space, top.y - an_px(w, AN_PHONE_BAR) + space, r.right - 2 * space, an_px(w, AN_CARD_HIGH + (an_card.count ? AN_CARD_BUTTONS : 0)), w->window, NULL, GetModuleHandleW(NULL), NULL);
  if (!an_card.window) return;
  SetTimer(an_card.window, 1, 6000, NULL);
  ShowWindow(an_card.window, SW_SHOWNOACTIVATE);
  UpdateWindow(an_card.window);
}

static char *an_later_copy(const an_str *s) {
  size_t len = s ? (size_t)s->len : 0;
  char *c = (malloc)(len + 1);
  if (!c) an_no_memory();
  for (size_t i = 0; i < len; i++) c[i] = (unsigned char)s->data[i] >= 32 || s->data[i] == '\n' ? s->data[i] : ' ';
  c[len] = 0;
  return c;
}

static an_card_words an_card_words_of(const an_notice *n) {
  an_str *buttons = an_notice_buttons(n), *all = buttons;
  if (n->reply) { // here it is a button too: the screen opens, and the person can write there
    int64_t from = 0;
    for (int64_t i = 0, lines = 0; i < buttons->len; i++) if (buttons->data[i] == '\n' && ++lines == 2) from = i + 1;
    if (!from) from = buttons->len;
    all = an_new_text(from + n->reply->len);
    memcpy(all->data, buttons->data, (size_t)from), memcpy(all->data + from, n->reply->data, (size_t)n->reply->len);
    an_release(buttons);
  }
  an_card_words c = {.title = an_later_copy(n->title), .text = an_later_copy(n->text), .open = an_later_copy(n->open), .buttons = an_later_copy(all), .reply = n->reply != NULL, .progress = n->progress > 100 ? 100 : n->progress < 0 ? -1 : (int)n->progress};
  an_release(all);
  return c;
}
static void an_card_words_free(an_card_words *c) { (free)(c->title), (free)(c->text), (free)(c->open), (free)(c->buttons); }
static void an_later_free(an_later *l) { (free)(l->name), an_card_words_free(&l->words), (free)(l); }

static bool an_later_drop(const char *name) {
  for (an_later **at = &an_laters; *at; at = &(*at)->next) {
    an_later *l = *at;
    if (strcmp(l->name, name)) continue;
    *at = l->next;
    an_later_free(l);
    return true;
  }
  return false;
}

// The next time after now. Counted from the first one, so the 31st comes back after a shorter month.
static bool an_later_next(an_later *l, int64_t now) {
  if (!l->every) return false;
  int64_t step = l->every == 'h' ? 3600000 : l->every == 'd' ? 86400000 : l->every == 'w' ? 7 * 86400000LL : 0;
  if (step) l->at = l->first + ((now - l->first) / step + 1) * step;
  else for (int64_t k = 1; l->at <= now; k++) if (!an_time_add_months(l->first, k * (l->every == 'y' ? 12 : 1), &l->at)) return false;
  return true;
}

static void an_laters_step(void) {
  int64_t now = an_laters ? an_later_clock() : 0;
  for (an_later **at = &an_laters; *at;) {
    an_later *l = *at;
    if (l->at > now) { at = &l->next; continue; }
    an_card_show(&l->words);
    if (an_later_next(l, now)) { at = &l->next; continue; }
    *at = l->next;
    an_later_free(l);
  }
}

static void an_notify(const an_notice *n) {
  an_card_words c = an_card_words_of(n);
  an_card_show(&c);
  an_card_words_free(&c);
}
static bool an_device_can_notify(void) { return true; }

static void an_remind(const an_notice *n, int64_t when, char every) {
  an_later *l = (malloc)(sizeof *l);
  if (!l) an_no_memory();
  *l = (an_later){.name = an_later_copy(n->name ? n->name : n->title), .words = an_card_words_of(n), .first = when, .at = when, .every = every};
  an_later_drop(l->name);
  int64_t now = an_later_clock();
  if (l->at <= now) an_later_next(l, now); // one without `every` comes at once
  l->next = an_laters;
  an_laters = l;
}

static void an_remind_stop(const an_str *name) {
  char *n = an_later_copy(name);
  an_later_drop(n);
  (free)(n);
}
