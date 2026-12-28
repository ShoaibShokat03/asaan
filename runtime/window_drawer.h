// drawer("My shop") { } on the phone on a computer. Part of window.h. The fields of Windows cannot be under other parts, so
// the page is far to the side while the menu is open, and what can be seen beside the menu is dark.

#define AN_AWAY 30000

static int an_phone_drawer_wide(const an_win *w, int all) {
  int wide = an_px(w, 300), most = all - an_px(w, 56);
  return wide < most ? wide : most;
}

static bool an_phone_in_drawer(const an_pane_node *n) { // in the menu, not in the open tab
  for (; n && !n->is_page; n = n->parent) if (n->is_drawer) return true;
  return false;
}

static void an_phone_drawer(an_win *w, bool open) {
  if (w->drawer_open == open) return;
  w->drawer_open = open, an_wins.dirty = true;
  if (open) w->drawer_scroll = w->scroll, w->scroll = 0; else w->scroll = w->drawer_scroll;
}

// The rows of the menu below each other. Gives its height.
static int an_phone_menu(an_pane_space *s, int x, int all) {
  an_win *w = s->w;
  int pad = an_px(w, 12), y = an_px(w, 8), wide = an_phone_drawer_wide(w, all) - 2 * pad;
  for (an_pane_node *c = an_pane_seen(w->drawer->first); c; c = an_pane_seen(c->next)) {
    if (c->is_page) continue;
    bool words = c->kind == AN_UI_TEXT, own = c->kind == AN_UI_IMAGE || c->kind == AN_UI_ICON || (c->kind == AN_UI_CHECKBOX && !c->is_switch);
    int side = words ? an_px(w, 14) : 0, room = wide - 2 * side;
    y += an_pane_layout(s, c, x + pad + side, y, own && c->natural < room ? c->natural : room) + an_px(w, words && c->next && c->next->kind != AN_UI_TEXT ? 14 : 4);
  }
  return y + an_px(w, 8);
}

// The places of all parts. Gives the height of what can be seen.
static int an_win_lay(an_pane_space *s, int wide) {
  an_win *w = s->w;
  int high = an_pane_layout(s, &w->root, w->drawer_open ? AN_AWAY : 0, 0, wide);
  if (!w->drawer) return high;
  int menu = an_phone_menu(s, w->drawer_open ? 0 : AN_AWAY, wide);
  return w->drawer_open ? menu : high;
}

static void an_phone_hide_in(an_win *w, an_pane_node *n, bool in_menu) {
  if (n->is_drawer) in_menu = true;
  if (n->is_page) in_menu = false;
  HWND all[] = {n->control, n->label};
  for (int i = 0; i < 2; i++) {
    bool shown = all[i] && GetWindowLongPtrW(all[i], GWL_STYLE) & WS_VISIBLE, want = in_menu == w->drawer_open && !n->ghost;
    if (!all[i] || shown == want) continue;
    if (!want && GetFocus() == all[i]) SetFocus(w->window); // the first part that can be seen gets it
    ShowWindow(all[i], want ? SW_SHOWNA : SW_HIDE);
  }
  for (an_pane_node *c = n->first; c; c = c->next) an_phone_hide_in(w, c, in_menu);
}

// What is far to the side cannot be reached with the keyboard either.
static void an_phone_hide(an_win *w) {
  if (w->drawer || w->drawer_seen) an_phone_hide_in(w, &w->root, false);
  w->drawer_seen = w->drawer != NULL;
}

// Beside the open menu: a thin line, and the dark page.
static void an_phone_beside(const an_win *w, HDC dc) {
  if (!w->drawer_open) return;
  RECT r;
  GetClientRect(w->window, &r);
  int wide = an_phone_drawer_wide(w, r.right);
  if (w->from_right) r.right -= wide; else r.left = wide;
  an_look_fill(dc, &r, an_rgb_mix(RGB(0, 0, 0), an_win_back(w), 45));
}
