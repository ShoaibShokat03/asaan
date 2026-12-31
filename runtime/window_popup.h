// Small windows over the phone on the computer: the suggestions below a field, and the steps of a tour. Part of window.h.
// They take no focus. Their texts are worked out each time the screen is made, so they need no memory of their own.

static struct { HWND window; an_win *of; an_pane_node *field; int count; wchar_t rows[AN_SUGGEST_MOST][200]; } an_hints;
static struct { HWND window; an_win *of; int count, at; uint64_t look, done[64]; int done_count; wchar_t title[200], text[600]; } an_tour;

static const an_list *an_suggest_wanted; // for the next field
static void an_pane_suggest_next(const an_list *words) { an_suggest_wanted = words; }

static void an_popup_text(wchar_t *to, int room, const an_str *s) {
  wchar_t *text = an_wtext(s);
  wcsncpy(to, text, (size_t)room - 1);
  to[room - 1] = 0;
  free(text);
}

// After a field: what goes with its text. Only when a person writes in it.
static void an_pane_hints(an_pane_node *n, const an_str *text) {
  const an_str *found[AN_SUGGEST_MOST];
  int count = n->typed ? an_suggest(an_suggest_wanted, text, found) : 0;
  an_suggest_wanted = NULL;
  HWND at = GetFocus();
  if (!count || (at && at != n->control && IsChild(an_pane->window, at))) return;
  an_hints.of = an_pane, an_hints.field = n, an_hints.count = count;
  for (int i = 0; i < count; i++) an_popup_text(an_hints.rows[i], 200, found[i]);
}

// tour([["New", "Press it to write a note"]]): once each time the program runs, so it can be tried. A real phone remembers it.
static void an_pane_tour(const an_list *steps) {
  uint64_t look = 14695981039346656037u;
  for (int64_t i = 0; i < steps->len; i++) {
    const an_list *one = ((an_list **)steps->data)[i];
    for (int64_t k = 0; k < one->len; k++) {
      const an_str *s = ((an_str **)one->data)[k];
      for (int64_t c = 0; c < s->len; c++) look = (look ^ (unsigned char)s->data[c]) * 1099511628211u;
      look = (look ^ 256) * 1099511628211u;
    }
  }
  for (int i = 0; i < an_tour.done_count; i++) if (an_tour.done[i] == look) return;
  if (!steps->len || an_tour.of) return;
  if (an_tour.look != look) an_tour.look = look, an_tour.at = 0;
  an_tour.of = an_pane, an_tour.count = (int)steps->len;
  const an_list *one = ((an_list **)steps->data)[an_tour.at];
  an_popup_text(an_tour.title, 200, one->len > 0 ? ((an_str **)one->data)[0] : NULL);
  an_popup_text(an_tour.text, 600, one->len > 1 ? ((an_str **)one->data)[1] : NULL);
}

// Before the code of a screen runs, and when it goes.
static void an_popups_forget(const an_win *w) {
  if (an_hints.of == w) an_hints.of = NULL, an_hints.count = 0, an_hints.field = NULL;
  if (an_tour.of == w) an_tour.of = NULL;
}

#define AN_HINT_ROW 40

static void an_popup_paint(HWND h, HDC dc) {
  bool tour = h == an_tour.window;
  an_win *w = tour ? an_tour.of : an_hints.of;
  if (!w) return;
  RECT r;
  GetClientRect(h, &r);
  UINT side = DT_NOPREFIX | (w->from_right ? DT_RIGHT | DT_RTLREADING : DT_LEFT);
  an_look_fill(dc, &r, an_ph(w, tour ? AN_PH_MAIN : AN_PH_LINE));
  InflateRect(&r, -1, -1);
  an_look_fill(dc, &r, an_ph(w, AN_PH_PAGE));
  InflateRect(&r, -an_px(w, 14), tour ? -an_px(w, 12) : 0);
  HGDIOBJ old = an_wins.use(dc, an_win_font(w, tour ? 3 : 0));
  if (!tour)
    for (int i = 0; i < an_hints.count; i++) {
      RECT row = {r.left, r.top + i * an_px(w, AN_HINT_ROW), r.right, r.top + (i + 1) * an_px(w, AN_HINT_ROW)};
      an_look_words(dc, an_hints.rows[i], row, side | 0x8000, an_ph(w, AN_PH_INK));
    }
  else {
    RECT line = {r.left, r.top, r.right, r.top + an_px(w, 24)}, words = {r.left, line.bottom + an_px(w, 4), r.right, r.bottom - an_px(w, 28)}, low = {r.left, r.bottom - an_px(w, 24), r.right, r.bottom};
    wchar_t count[40];
    swprintf(count, 40, L"%d of %d", an_tour.at + 1, an_tour.count);
    an_look_words(dc, an_tour.title, line, side | 0x8000, an_ph(w, AN_PH_INK));
    an_wins.use(dc, an_win_font(w, 0));
    an_wins.ink(dc, an_ph(w, AN_PH_SOFT));
    DrawTextW(dc, an_tour.text, -1, &words, side | DT_WORDBREAK);
    if (an_tour.count > 1) an_look_words(dc, count, low, side, an_ph(w, AN_PH_SOFT));
    an_look_words(dc, an_tour.at + 1 < an_tour.count ? L"Next" : L"Done", low, w->from_right ? DT_LEFT : DT_RIGHT, an_ph(w, AN_PH_MAIN));
  }
  an_wins.use(dc, old);
}

static void an_popup_click(HWND h, int y) {
  if (h == an_tour.window && an_tour.of) {
    if (++an_tour.at >= an_tour.count) {
      if (an_tour.done_count < 64) an_tour.done[an_tour.done_count++] = an_tour.look;
      an_tour.at = 0;
    }
  } else if (h == an_hints.window && an_hints.of) {
    int row = (y - 1) / an_px(an_hints.of, AN_HINT_ROW);
    HWND field = an_hints.field->control;
    if (row < 0 || row >= an_hints.count) return;
    SetWindowTextW(field, an_hints.rows[row]); // as if the person wrote it
    SendMessageW(field, EM_SETSEL, (WPARAM)wcslen(an_hints.rows[row]), (LPARAM)wcslen(an_hints.rows[row]));
  }
  an_wins.dirty = true;
}

static LRESULT CALLBACK an_popup_proc(HWND h, UINT message, WPARAM a, LPARAM b) {
  if (message == WM_LBUTTONDOWN) return an_popup_click(h, (short)HIWORD(b)), 0;
  if (message == WM_MOUSEACTIVATE) return MA_NOACTIVATE;
  if (message == WM_DESTROY) *(h == an_tour.window ? &an_tour.window : &an_hints.window) = NULL;
  if (message != WM_PAINT) return DefWindowProcW(h, message, a, b);
  PAINTSTRUCT p;
  HDC dc = BeginPaint(h, &p);
  an_popup_paint(h, dc);
  EndPaint(h, &p);
  return 0;
}

static void an_popup_put(HWND *place, const an_win *of, const wchar_t *name, RECT r) { // r: on the screen
  static ATOM class;
  if (!class) {
    WNDCLASSEXW c = {.cbSize = sizeof c, .lpfnWndProc = an_popup_proc, .hInstance = GetModuleHandleW(NULL), .hCursor = LoadCursorW(NULL, (LPCWSTR)IDC_HAND), .lpszClassName = L"AsaanPopup"};
    class = RegisterClassExW(&c);
  }
  if (*place && GetWindow(*place, GW_OWNER) != of->window) DestroyWindow(*place);
  if (!*place) *place = CreateWindowExW(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, L"AsaanPopup", name, WS_POPUP, 0, 0, 1, 1, of->window, NULL, GetModuleHandleW(NULL), NULL);
  if (!*place) return;
  wchar_t now[300];
  GetWindowTextW(*place, now, 300);
  if (wcsncmp(now, name, 299)) SetWindowTextW(*place, name); // for people who cannot see it
  SetWindowPos(*place, HWND_TOP, r.left, r.top, r.right - r.left, r.bottom - r.top, SWP_NOACTIVATE | SWP_SHOWWINDOW);
  InvalidateRect(*place, NULL, FALSE);
}

// After the screens were shown: puts the small windows of the one in front.
static void an_popups_show(void) {
  if (an_hints.window && (!an_hints.of || !an_hints.count || an_hints.of->window != an_wins.shown)) DestroyWindow(an_hints.window);
  if (an_tour.window && (!an_tour.of || an_tour.of->window != an_wins.shown)) DestroyWindow(an_tour.window);
  if (an_hints.of && an_hints.count && an_hints.of->window == an_wins.shown && !IsIconic(an_wins.shown)) {
    RECT r;
    wchar_t name[300] = L"Suggestions:";
    GetWindowRect(an_hints.field->control, &r);
    r.top = r.bottom + an_px(an_hints.of, 4), r.bottom = r.top + an_hints.count * an_px(an_hints.of, AN_HINT_ROW) + 2;
    for (int i = 0; i < an_hints.count && wcslen(name) + wcslen(an_hints.rows[i]) < 296; i++) wcscat(wcscat(name, i ? L", " : L" "), an_hints.rows[i]);
    an_popup_put(&an_hints.window, an_hints.of, name, r);
  }
  if (an_tour.of && an_tour.of->window == an_wins.shown && !IsIconic(an_wins.shown)) {
    an_win *w = an_tour.of;
    RECT r;
    wchar_t name[300];
    int space = an_px(w, 12);
    GetClientRect(w->window, &r);
    HDC dc = GetDC(w->window);
    HGDIOBJ old = an_wins.use(dc, an_win_font(w, 0));
    RECT words = {0, 0, r.right - 2 * space - 2 * an_px(w, 14) - 2, 0};
    DrawTextW(dc, *an_tour.text ? an_tour.text : L" ", -1, &words, DT_CALCRECT | DT_WORDBREAK | DT_NOPREFIX);
    an_wins.use(dc, old);
    ReleaseDC(w->window, dc);
    int high = words.bottom + an_px(w, 24 + 4 + 8 + 24 + 24) + 2;
    r = (RECT){space, r.bottom - space - high, r.right - space, r.bottom - space};
    MapWindowPoints(w->window, NULL, (POINT *)&r, 2);
    swprintf(name, 300, L"Tour: %ls", an_tour.title);
    an_popup_put(&an_tour.window, w, name, r);
  }
}
