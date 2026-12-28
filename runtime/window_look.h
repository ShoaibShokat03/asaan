// Colors, and the dark look. Part of window.h. The colors of a program are written for the light look, and the dark ones are
// made from them, as in pages. Windows itself has a dark look for its controls since 2019, but it hides the names of some of the
// functions, so they are asked by their numbers. An older Windows keeps the light look.

#define AN_DARK_BACK RGB(32, 32, 32)
#define AN_DARK_FIELD RGB(43, 43, 43)
#define AN_DARK_TEXT RGB(240, 240, 240)

typedef struct { NMHDR head; DWORD stage; HDC dc; RECT at; DWORD_PTR item; UINT state; LPARAM data; } an_custom_draw;

static COLORREF an_look_color(const an_str *s) {
  an_rgb c;
  return s && !an_wins.plain && an_color_read(s->data, s->len, &c) ? RGB(c.r, c.g, c.b) : AN_NO_COLOR;
}

// text("Late", color: "#b42318"): for the next part.
static void an_pane_look(const an_str *ink, const an_str *back) { an_look_ink = an_look_color(ink), an_look_back = an_look_color(back); }

static an_rgb an_rgb_of(COLORREF c) { return (an_rgb){GetRValue(c), GetGValue(c), GetBValue(c)}; }

static COLORREF an_look_dark(COLORREF c, an_color_job job) {
  an_rgb from = an_rgb_of(c), d = from;
  if (job == AN_INK) d = an_color_dark(from, job);
  else if (an_color_light(from) > 0.179) // a little lighter than in pages, because the window is not black
    for (int k = 63; k >= 0 && an_color_light(d) > 0.03; k--) d = (an_rgb){from.r * k / 64, from.g * k / 64, from.b * k / 64};
  return RGB(d.r, d.g, d.b);
}

#include "window_soft.h"

static LRESULT an_phone_button(an_win *w, an_pane_node *n, an_custom_draw *d);

static COLORREF an_win_back(const an_win *w) { return an_wins.phone && !an_wins.plain ? an_ph(w, AN_PH_PAGE) : w->dark ? AN_DARK_BACK : GetSysColor(COLOR_WINDOW); }

// The color behind a part: of the column or row that it is in.
static COLORREF an_pane_behind(const an_win *w, const an_pane_node *n) {
  while (n && (n->back == AN_NO_COLOR || (n->kind != AN_UI_COLUMN && n->kind != AN_UI_ROW))) n = n->parent;
  return !n ? an_win_back(w) : w->dark ? an_look_dark(n->back, AN_BEHIND) : n->back;
}

static COLORREF an_look_on(COLORREF back) { return an_color_light(an_rgb_of(back)) > 0.179 ? RGB(0, 0, 0) : AN_DARK_TEXT; }

// The color of the letters.
static COLORREF an_pane_ink(const an_win *w, const an_pane_node *n) {
  if (n && n->mood) return n->mood == 1 ? an_ph(w, AN_PH_SOFT) : n->mood == 3 ? an_ph(w, AN_PH_BAD) : w->dark ? RGB(143, 220, 174) : RGB(26, 107, 60);
  if (n && n->ink != AN_NO_COLOR && n->kind != AN_UI_BUTTON) return w->dark ? an_look_dark(n->ink, AN_INK) : n->ink;
  COLORREF back = an_pane_behind(w, n);
  return back == GetSysColor(COLOR_WINDOW) && !w->dark ? GetSysColor(COLOR_WINDOWTEXT) : an_look_on(back);
}

static void an_look_fill(HDC dc, const RECT *r, COLORREF c) {
  an_wins.brush_color(dc, c);
  FillRect(dc, r, (HBRUSH)an_wins.stock(18 /* DC_BRUSH */));
}

// Windows asks for the colors of a control. 0: its own
static LRESULT an_win_colors(an_win *w, UINT message, HDC dc, HWND control) {
  an_pane_node *n = (an_pane_node *)GetWindowLongPtrW(control, GWLP_USERDATA);
  bool label = n && control == n->label, field = message == WM_CTLCOLOREDIT || message == WM_CTLCOLORLISTBOX;
  if (n && !label && (n->kind == AN_UI_INPUT || n->kind == AN_UI_TEXTAREA)) field = true; // one that is disabled asks as if it were text
  if (n && n->kind == AN_UI_DIVIDER) return an_wins.brush_color(dc, w->dark ? RGB(70, 70, 70) : RGB(214, 220, 218)), (LRESULT)an_wins.stock(18);
  if (field && !w->dark) {
    if (message != WM_CTLCOLORSTATIC) return 0;
    an_wins.back(dc, GetSysColor(COLOR_WINDOW));
    return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
  }
  COLORREF back = field ? AN_DARK_FIELD : an_pane_behind(w, n);
  an_wins.back(dc, back);
  an_wins.ink(dc, field ? message == WM_CTLCOLORSTATIC ? RGB(150, 150, 150) : AN_DARK_TEXT : an_pane_ink(w, label ? n->parent : n));
  an_wins.brush_color(dc, back);
  return (LRESULT)an_wins.stock(18);
}

// ---------- What is behind the parts ----------

static RECT an_pane_box(const an_win *w, const an_pane_node *n) {
  RECT r = n->at, all;
  GetClientRect(w->window, &all);
  if (w->from_right) r = (RECT){all.right - r.right, r.top, all.right - r.left, r.bottom};
  OffsetRect(&r, 0, -w->scroll);
  return r;
}

static void an_pane_erase(const an_win *w, const an_pane_node *n, HDC dc) {
  if (n->back != AN_NO_COLOR && (n->kind == AN_UI_COLUMN || n->kind == AN_UI_ROW) && n != &w->root) {
    RECT r = an_pane_box(w, n);
    an_look_fill(dc, &r, an_pane_behind(w, n));
  }
  if (n->ghost && !n->first && n->kind != AN_UI_COLUMN && n->kind != AN_UI_ROW) { // only its shape
    RECT r = an_pane_box(w, n);
    an_soft s;
    if (n->kind == AN_UI_TEXT && n->natural < r.right - r.left) { if (w->from_right) r.left = r.right - n->natural; else r.right = r.left + n->natural; }
    if (n->kind == AN_UI_TEXT) InflateRect(&r, 0, -an_px(w, 4));
    if (r.bottom > 0 && an_soft_start(&s, dc, r)) an_soft_box(&s, 0, 0, (float)s.w, (float)s.h, (float)an_px(w, n->kind == AN_UI_BUTTON && !n->is_entry ? 100 : 8), 0, w->dark ? RGB(36, 44, 42) : RGB(233, 237, 236)), an_soft_end(&s);
    return;
  }
  if (n->is_card || n->kind == AN_UI_ICON) {
    RECT r = an_pane_box(w, n);
    an_soft s;
    if (r.bottom > 0 && an_soft_start(&s, dc, r)) {
      if (n->is_card) an_soft_box(&s, 0, 0, (float)s.w, (float)s.h, (float)an_px(w, 16), (float)an_px(w, 1), an_ph(w, AN_PH_LINE));
      else an_soft_icon(&s, n->icon - 1, 0, 0, (float)an_px(w, 24), n->ink == AN_NO_COLOR ? an_ph(w, AN_PH_INK) : an_pane_ink(w, n));
      an_soft_end(&s);
    }
  }
  for (const an_pane_node *c = n->first; c; c = c->next) an_pane_erase(w, c, dc);
}

static void an_win_erase(const an_win *w, HDC dc) {
  RECT r;
  GetClientRect(w->window, &r);
  an_look_fill(dc, &r, an_win_back(w));
  an_pane_erase(w, &w->root, dc);
  an_phone_beside(w, dc);
}

// Draws again what has other colors than before.
static void an_pane_repaint(an_win *w, an_pane_node *n, uint64_t *look) {
  if (n->back != AN_NO_COLOR && (n->kind == AN_UI_COLUMN || n->kind == AN_UI_ROW)) {
    const LONG all[] = {n->at.left, n->at.top, n->at.right, n->at.bottom, (LONG)n->back};
    for (int i = 0; i < 5; i++) *look = (*look ^ (uint32_t)all[i]) * 1099511628211u;
  }
  if (n->is_card || n->ghost || n->kind == AN_UI_ICON) {
    const LONG all[] = {n->at.left, n->at.top, n->at.right, n->at.bottom, n->icon, (LONG)n->ink};
    for (int i = 0; i < 6; i++) *look = (*look ^ (uint32_t)all[i]) * 1099511628211u;
  }
  if (n->control) {
    COLORREF ink = n->kind == AN_UI_BUTTON ? n->ink : an_pane_ink(w, n), back = an_pane_behind(w, n);
    if (ink != n->drawn_ink || back != n->drawn_back) {
      n->drawn_ink = ink, n->drawn_back = back;
      InvalidateRect(n->control, NULL, TRUE);
      if (n->label) InvalidateRect(n->label, NULL, TRUE);
    }
  }
  for (an_pane_node *c = n->first; c; c = c->next) an_pane_repaint(w, c, look);
}

static void an_win_repaint(an_win *w) {
  uint64_t look = w->drawer_open;
  an_pane_repaint(w, &w->root, &look);
  if (look != w->painted) w->painted = look, InvalidateRect(w->window, NULL, TRUE);
}

// ---------- Buttons with a color, and dark check boxes ----------

static void an_look_words(HDC dc, const wchar_t *text, RECT r, UINT how, COLORREF ink) {
  an_wins.see_through(dc, 1);
  an_wins.ink(dc, ink);
  DrawTextW(dc, text, -1, &r, how | DT_SINGLELINE | DT_VCENTER);
}

static LRESULT an_pane_draw_button(an_win *w, an_pane_node *n, an_custom_draw *d) {
  if (d->stage != 1 || an_wins.plain) return 0; // before it draws itself
  if (an_wins.phone) return an_phone_button(w, n, d);
  bool down = d->state & 1, off = d->state & 4, focus = d->state & 0x10 && !(SendMessageW(n->control, WM_QUERYUISTATE, 0, 0) & 1), over = d->state & 0x40;
  COLORREF back = an_pane_behind(w, n), ink = an_pane_ink(w, n);
  RECT r = d->at;
  if (n->kind == AN_UI_BUTTON) {
    if (n->ink == AN_NO_COLOR || off) return 0;
    COLORREF own = n->ink;
    an_rgb c = an_rgb_of(own);
    COLORREF on = an_look_on(own);
    int round = an_px(w, 6);
    int more = down ? -30 : over ? 18 : 0, *part[] = {&c.r, &c.g, &c.b};
    for (int i = 0; i < 3; i++) *part[i] = *part[i] + more < 0 ? 0 : *part[i] + more > 255 ? 255 : *part[i] + more;
    an_look_fill(d->dc, &r, back);
    an_wins.brush_color(d->dc, RGB(c.r, c.g, c.b)), an_wins.pen_color(d->dc, RGB(c.r, c.g, c.b));
    HGDIOBJ brush = an_wins.use(d->dc, an_wins.stock(18)), pen = an_wins.use(d->dc, an_wins.stock(19 /* DC_PEN */));
    an_wins.round(d->dc, r.left, r.top, r.right, r.bottom, round, round);
    an_look_words(d->dc, n->text, r, DT_CENTER | DT_HIDEPREFIX, on);
    if (focus) {
      InflateRect(&r, -an_px(w, 3), -an_px(w, 3));
      an_wins.pen_color(d->dc, on), an_wins.use(d->dc, an_wins.stock(5 /* NULL_BRUSH */));
      an_wins.round(d->dc, r.left, r.top, r.right, r.bottom, an_px(w, 4), an_px(w, 4));
    }
    an_wins.use(d->dc, brush), an_wins.use(d->dc, pen);
    return 4; // it is drawn
  }
  if (!w->dark && ink == GetSysColor(COLOR_WINDOWTEXT)) return 0;
  HANDLE theme = an_wins.open_theme ? an_wins.open_theme(n->control, L"Button") : NULL;
  if (!theme) return 0;
  int size = an_px(w, 13), middle = (r.top + r.bottom - size) / 2;
  bool right = w->from_right && GetWindowLongPtrW(n->control, GWL_EXSTYLE) & WS_EX_RIGHT;
  RECT box = {right ? r.right - size : r.left, middle, right ? r.right : r.left + size, middle + size};
  an_look_fill(d->dc, &r, back);
  an_wins.draw_theme(theme, d->dc, 3, (SendMessageW(n->control, BM_GETCHECK, 0, 0) == BST_CHECKED ? 5 : 1) + (off ? 3 : down ? 2 : over ? 1 : 0), &box, NULL);
  an_wins.close_theme(theme);
  if (right) r.right = box.left - an_px(w, 4); else r.left = box.right + an_px(w, 4);
  an_look_words(d->dc, n->text, r, DT_HIDEPREFIX | (right ? DT_RIGHT : DT_LEFT), off ? RGB(130, 130, 130) : ink);
  if (focus) {
    RECT words = r;
    DrawTextW(d->dc, n->text, -1, &words, DT_CALCRECT | DT_SINGLELINE | DT_HIDEPREFIX);
    r.right = r.left + words.right - words.left + 1;
    an_wins.back(d->dc, back);
    if (!right) DrawFocusRect(d->dc, &r);
  }
  return 4;
}

// ---------- The dark look of the controls ----------

// In the dark, Windows would draw the chosen row white.
static LRESULT an_dark_row(const an_pane_node *n, an_custom_draw *d) {
  struct { an_custom_draw draw; COLORREF ink, back; } *row = (void *)d;
  if (d->stage == 1) return 0x20; // asks for each row
  if (d->stage != 0x10001 || !(SendMessageW(n->control, 0x102C /* LVM_GETITEMSTATE */, d->item, 2) & 2)) return 0;
  row->ink = RGB(255, 255, 255);
  row->back = GetFocus() == n->control ? RGB(0, 95, 160) : RGB(80, 80, 80);
  RECT r = {0}; // the whole row
  SendMessageW(n->control, 0x100E /* LVM_GETITEMRECT */, d->item, (LPARAM)&r);
  an_look_fill(d->dc, &r, row->back);
  d->state &= ~1u;
  return 2;
}

// The titles of a table tell their colors only to the table.
static LRESULT CALLBACK an_dark_list(HWND h, UINT message, WPARAM a, LPARAM b) {
  const an_pane_node *n = (const an_pane_node *)GetWindowLongPtrW(h, GWLP_USERDATA);
  if (message == WM_NOTIFY && n && n->dressed && (int)((NMHDR *)b)->code == -12) {
    an_custom_draw *d = (an_custom_draw *)b;
    if (d->stage == 1) return 0x20; // asks for each title
    if (d->stage == 0x10001) return an_wins.ink(d->dc, AN_DARK_TEXT), 0;
  }
  return CallWindowProcW(an_wins.list_proc, h, message, a, b);
}

// Windows has no dark tabs, so they are drawn here.
static LRESULT CALLBACK an_dark_tabs(HWND h, UINT message, WPARAM a, LPARAM b) {
  an_pane_node *n = (an_pane_node *)GetWindowLongPtrW(h, GWLP_USERDATA);
  if (n && n->dressed && message == WM_ERASEBKGND) return 1;
  if (!n || !n->dressed || message != WM_PAINT) return CallWindowProcW(an_wins.tab_proc, h, message, a, b);
  PAINTSTRUCT p;
  RECT all;
  HDC dc = BeginPaint(h, &p);
  if (a) dc = (HDC)a;
  GetClientRect(h, &all);
  an_look_fill(dc, &all, AN_DARK_BACK);
  HGDIOBJ old = an_wins.use(dc, (HGDIOBJ)SendMessageW(h, WM_GETFONT, 0, 0));
  bool focus = GetFocus() == h && !(SendMessageW(h, WM_QUERYUISTATE, 0, 0) & 1);
  int chosen = (int)SendMessageW(h, 0x130B /* TCM_GETCURSEL */, 0, 0);
  for (int i = 0; i < n->count; i++) {
    RECT r = {0};
    SendMessageW(h, 0x130A /* TCM_GETITEMRECT */, (WPARAM)i, (LPARAM)&r);
    bool open = i == chosen;
    an_look_fill(dc, &r, open ? RGB(60, 60, 60) : AN_DARK_FIELD);
    RECT line = {r.left, r.bottom - 2, r.right, r.bottom}, edge = {r.right - 1, r.top, r.right, r.bottom};
    if (open) an_look_fill(dc, &line, RGB(118, 185, 237));
    else an_look_fill(dc, &edge, AN_DARK_BACK);
    an_look_words(dc, n->options[i], r, DT_CENTER | DT_HIDEPREFIX, open ? RGB(255, 255, 255) : RGB(200, 200, 200));
    if (open && focus) InflateRect(&r, -3, -3), an_wins.back(dc, RGB(60, 60, 60)), DrawFocusRect(dc, &r);
  }
  an_wins.use(dc, old);
  EndPaint(h, &p);
  return 0;
}

static void an_look_theme(HWND h, bool dark, const wchar_t *dark_name, const wchar_t *name) {
  if (!h) return;
  an_wins.dark_window(h, dark);
  an_wins.theme(h, dark ? dark_name : name, NULL);
  SendMessageW(h, WM_THEMECHANGED, 0, 0);
}

static void an_pane_dress(an_win *w, an_pane_node *n) {
  for (an_pane_node *c = n->first; c; c = c->next) an_pane_dress(w, c);
  if (!n->control || n->dressed == w->dark) return;
  bool dark = n->dressed = w->dark;
  if (n->kind == AN_UI_LIST || n->kind == AN_UI_TABLE) {
    HWND head = (HWND)SendMessageW(n->control, 0x101F /* LVM_GETHEADER */, 0, 0);
    if (dark) {
      WNDPROC old = (WNDPROC)GetWindowLongPtrW(n->control, GWLP_WNDPROC);
      if (old != an_dark_list) an_wins.list_proc = old, SetWindowLongPtrW(n->control, GWLP_WNDPROC, (LONG_PTR)an_dark_list);
    }
    an_look_theme(head, dark, L"ItemsView", NULL);
    an_look_theme(n->control, dark, L"DarkMode_Explorer", L"Explorer");
    SendMessageW(n->control, 0x1001 /* LVM_SETBKCOLOR */, 0, dark ? AN_DARK_FIELD : GetSysColor(COLOR_WINDOW));
    SendMessageW(n->control, 0x1026 /* LVM_SETTEXTBKCOLOR */, 0, dark ? AN_DARK_FIELD : GetSysColor(COLOR_WINDOW));
    SendMessageW(n->control, 0x1024 /* LVM_SETTEXTCOLOR */, 0, dark ? AN_DARK_TEXT : GetSysColor(COLOR_WINDOWTEXT));
  } else if (n->kind == AN_UI_TABS) {
    WNDPROC old = (WNDPROC)GetWindowLongPtrW(n->control, GWLP_WNDPROC);
    if (old != an_dark_tabs) an_wins.tab_proc = old, SetWindowLongPtrW(n->control, GWLP_WNDPROC, (LONG_PTR)an_dark_tabs);
  } else if (n->kind == AN_UI_SELECT) {
    COMBOBOXINFO about = {.cbSize = sizeof about};
    an_look_theme(n->control, dark, L"DarkMode_CFD", NULL);
    if (GetComboBoxInfo(n->control, &about)) an_look_theme(about.hwndList, dark, L"DarkMode_Explorer", NULL);
  } else an_look_theme(n->control, dark, n->kind == AN_UI_INPUT ? L"DarkMode_CFD" : L"DarkMode_Explorer", NULL);
  InvalidateRect(n->control, NULL, TRUE);
}

// The menus that open belong to the whole program, so they follow the window that is used now.
static void an_win_dark_menus(const an_win *w) {
  static int now;
  int want = w->dark ? 2 : 3; // dark or light, whatever Windows says
  if (!an_wins.can_dark || now == want || (!now && !w->dark)) return;
  now = want;
  an_wins.dark_app(want);
  an_wins.dark_menus();
}

// Gives the window and its new parts the look that it should have.
static void an_win_dress(an_win *w) {
  bool dark = an_wins.can_dark && !an_wins.plain && (w->want_dark >= 0 ? w->want_dark > 0 : an_wins.phone_look ? an_wins.phone_look == 2 : an_wins.windows_dark), other = dark != w->dark;
  w->dark = dark;
  if (other) {
    BOOL title = dark;
    an_win_dark_menus(w);
    an_look_theme(w->window, dark, L"DarkMode_Explorer", NULL);
    if (an_wins.dark_title && an_wins.dark_title(w->window, 20, &title, sizeof title)) an_wins.dark_title(w->window, 19, &title, sizeof title); // 19: before Windows 10 2004
  }
  an_pane_dress(w, &w->root);
  if (!other || !IsWindowVisible(w->window)) return;
  bool active = GetForegroundWindow() == w->window; // Windows draws the title again only when it changes
  SendMessageW(w->window, WM_NCACTIVATE, !active, 0);
  SendMessageW(w->window, WM_NCACTIVATE, active, 0);
  RedrawWindow(w->window, NULL, NULL, RDW_INVALIDATE | RDW_ERASE | RDW_FRAME | RDW_ALLCHILDREN);
}

// The bar with the menus. Windows asks for it with messages that have no name.
typedef struct { HMENU menu; HDC dc; DWORD flags; } an_menu_bar;
typedef struct { DRAWITEMSTRUCT draw; an_menu_bar bar; int at; } an_menu_item;

static bool an_win_draw_menu(an_win *w, UINT message, LPARAM data) {
  if (message == 0x91) {
    MENUBARINFO about = {.cbSize = sizeof about};
    RECT all;
    if (!GetMenuBarInfo(w->window, OBJID_MENU, 0, &about)) return false;
    GetWindowRect(w->window, &all);
    OffsetRect(&about.rcBar, -all.left, -all.top);
    an_look_fill(((an_menu_bar *)data)->dc, &about.rcBar, AN_DARK_BACK);
    return true;
  }
  an_menu_item *item = (an_menu_item *)data;
  wchar_t text[300] = L"";
  MENUITEMINFOW about = {.cbSize = sizeof about, .fMask = MIIM_STRING, .dwTypeData = text, .cch = 299};
  if (!GetMenuItemInfoW(item->bar.menu, (UINT)item->at, TRUE, &about)) return false;
  UINT state = item->draw.itemState;
  an_look_fill(item->bar.dc, &item->draw.rcItem, state & (ODS_HOTLIGHT | ODS_SELECTED) ? RGB(65, 65, 65) : AN_DARK_BACK);
  an_look_words(item->bar.dc, text, item->draw.rcItem, DT_CENTER | (state & ODS_NOACCEL ? DT_HIDEPREFIX : 0), state & (ODS_GRAYED | ODS_DISABLED | ODS_INACTIVE) ? RGB(150, 150, 150) : AN_DARK_TEXT);
  return true;
}

// Windows draws a light line under the bar.
static void an_win_menu_line(const an_win *w) {
  RECT all, r;
  GetWindowRect(w->window, &all);
  GetClientRect(w->window, &r);
  MapWindowPoints(w->window, NULL, (POINT *)&r, 2);
  OffsetRect(&r, -all.left, -all.top);
  r.bottom = r.top, r.top--;
  if (GetWindowLongPtrW(w->window, GWL_STYLE) & WS_VSCROLL) r.right += GetSystemMetrics(SM_CXVSCROLL);
  HDC dc = GetWindowDC(w->window);
  an_look_fill(dc, &r, AN_DARK_BACK);
  ReleaseDC(w->window, dc);
}

// What the person chose in the settings of Windows.
static void an_wins_look(void) {
  DWORD light = 1, size = sizeof light;
  HIGHCONTRASTW strong = {.cbSize = sizeof strong};
  RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", L"AppsUseLightTheme", 0x10 /* a number */, NULL, &light, &size);
  an_wins.windows_dark = !light;
  an_wins.plain = SystemParametersInfoW(SPI_GETHIGHCONTRAST, sizeof strong, &strong, 0) && strong.dwFlags & HCF_HIGHCONTRASTON;
}

static void an_wins_look_start(HMODULE gdi) {
  HMODULE themes = LoadLibraryExW(L"uxtheme.dll", NULL, 0x800), frame = LoadLibraryExW(L"dwmapi.dll", NULL, 0x800), core = GetModuleHandleW(L"ntdll.dll"); // only from Windows itself
  LONG(WINAPI *version)(OSVERSIONINFOW *) = core ? (void *)GetProcAddress(core, "RtlGetVersion") : NULL;
  OSVERSIONINFOW about = {.dwOSVersionInfoSize = sizeof about};
  if (version) version(&about);
  an_wins.ink = (void *)GetProcAddress(gdi, "SetTextColor");
  an_wins.see_through = (void *)GetProcAddress(gdi, "SetBkMode");
  an_wins.stock = (void *)GetProcAddress(gdi, "GetStockObject");
  an_wins.brush_color = (void *)GetProcAddress(gdi, "SetDCBrushColor");
  an_wins.pen_color = (void *)GetProcAddress(gdi, "SetDCPenColor");
  an_wins.round = (void *)GetProcAddress(gdi, "RoundRect");
  if (themes) {
    an_wins.theme = (void *)GetProcAddress(themes, "SetWindowTheme");
    an_wins.open_theme = (void *)GetProcAddress(themes, "OpenThemeData");
    an_wins.close_theme = (void *)GetProcAddress(themes, "CloseThemeData");
    an_wins.draw_theme = (void *)GetProcAddress(themes, "DrawThemeBackground");
  }
  if (themes && about.dwBuildNumber >= 18362) { // these numbers mean this since Windows 10 1903
    an_wins.dark_window = (void *)GetProcAddress(themes, MAKEINTRESOURCEA(133));
    an_wins.dark_app = (void *)GetProcAddress(themes, MAKEINTRESOURCEA(135));
    an_wins.dark_menus = (void *)GetProcAddress(themes, MAKEINTRESOURCEA(136));
  }
  if (frame) an_wins.dark_title = (void *)GetProcAddress(frame, "DwmSetWindowAttribute");
  an_wins.can_dark = an_wins.dark_window && an_wins.dark_app && an_wins.dark_menus && an_wins.theme && an_wins.draw_theme;
  an_wins_look();
}
