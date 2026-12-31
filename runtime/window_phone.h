// screen Main() { }: a phone on the computer, to try an app without one. Part of window.h.
// Each screen is a window of its own at the same place, and only the last one is visible. Above its parts is a bar with its
// title and the way back. The bar belongs to the frame of the window, so the parts and their scrolling know nothing about it.
// Keys: Escape goes back, F2 is a larger phone, F3 turns it, F4 changes between light and dark.

#define AN_PHONE_BACK_WIDTH 52

static bool an_phone_can_go_back(const an_win *w) {
  int open = 0;
  for (const an_win *o = an_wins.first; o; o = o->next) open += o->ready && !o->closing;
  return open > 1 && w->ready;
}

static void an_phone_go_back(an_win *w) {
  if (w->drawer_open) an_phone_drawer(w, false);
  else if (an_phone_can_go_back(w) && IsWindowEnabled(w->window)) w->closing = an_wins.dirty = true;
}

// The place of the bar, from the left top corner of the whole window.
static RECT an_phone_strip(const an_win *w) {
  RECT all, r;
  GetWindowRect(w->window, &all);
  GetClientRect(w->window, &r);
  MapWindowPoints(w->window, NULL, (POINT *)&r, 2);
  OffsetRect(&r, -all.left, -all.top);
  if (GetWindowLongPtrW(w->window, GWL_STYLE) & WS_VSCROLL) r.right += GetSystemMetrics(SM_CXVSCROLL);
  r.bottom = r.top, r.top -= an_px(w, AN_PHONE_BAR);
  return r;
}

// The place of the tabs at the bottom.
static RECT an_phone_foot(const an_win *w) {
  RECT r = an_phone_strip(w), inside;
  GetClientRect(w->window, &inside);
  r.top = r.bottom + inside.bottom, r.bottom = r.top + an_px(w, AN_PHONE_TABS);
  return r;
}

static void an_phone_draw_tabs(an_win *w, HDC dc) {
  RECT r = an_phone_foot(w);
  const an_pane_node *n = w->tabs;
  COLORREF back = an_win_back(w);
  an_look_fill(dc, &r, back);
  RECT line = {r.left, r.top, r.right, r.top + 1};
  an_look_fill(dc, &line, an_ph(w, AN_PH_LINE));
  LOGFONTW f = {.lfHeight = -an_px(w, 12), .lfWeight = 400, .lfCharSet = DEFAULT_CHARSET, .lfQuality = CLEARTYPE_QUALITY};
  wcscpy(f.lfFaceName, L"Segoe UI");
  HFONT small = an_wins.font(&f);
  HGDIOBJ old = an_wins.use(dc, small);
  int size = an_px(w, 24);
  for (int i = 0; i < n->count && i < n->option_count; i++) {
    int at = w->from_right ? n->count - 1 - i : i, wide = r.right - r.left;
    RECT one = {r.left + wide * at / n->count, r.top + 1, r.left + wide * (at + 1) / n->count, r.bottom}, words = one, sign;
    COLORREF ink = an_ph(w, i == n->tab ? AN_PH_MAIN : AN_PH_SOFT);
    int icon = i < 8 ? n->icons[i] : 0;
    if (icon) {
      an_soft s;
      sign.left = (one.left + one.right - size) / 2, sign.top = one.top + an_px(w, 9), sign.right = sign.left + size, sign.bottom = sign.top + size;
      if (an_soft_start(&s, dc, sign)) an_soft_icon(&s, icon - 1, 0, 0, (float)size, ink), an_soft_end(&s);
      words.top = sign.bottom, words.bottom = one.bottom - an_px(w, 6);
    }
    an_look_words(dc, n->options[i], words, DT_CENTER | DT_HIDEPREFIX | 0x8000, ink);
  }
  an_wins.use(dc, old);
  an_wins.drop(small);
}

static int an_phone_on_tab(const an_win *w, LPARAM at) { // -1: on none
  if (!w->bar || !w->tabs || !w->tabs->count) return -1;
  RECT all, r = an_phone_foot(w);
  GetWindowRect(w->window, &all);
  int x = (short)LOWORD(at) - all.left - r.left, y = (short)HIWORD(at) - all.top;
  if (x < 0 || x >= r.right - r.left || y < r.top || y >= r.bottom) return -1;
  x = x * w->tabs->count / (r.right - r.left);
  return w->from_right ? w->tabs->count - 1 - x : x;
}

static void an_phone_draw_bar(an_win *w) {
  if (!w->window || IsIconic(w->window)) return;
  RECT r = an_phone_strip(w), words = r, arrow = r;
  bool back = an_phone_can_go_back(w), menu = !back && w->drawer, right = w->from_right;
  HDC dc = GetWindowDC(w->window);
  COLORREF behind = an_win_back(w), ink = w->dark ? AN_DARK_TEXT : GetSysColor(COLOR_WINDOWTEXT);
  an_look_fill(dc, &r, behind);
  if (w->bar && w->tabs) an_phone_draw_tabs(w, dc);
  int start = an_px(w, back || menu ? AN_PHONE_BACK_WIDTH : 16);
  if (right) words.right -= start, words.left += an_px(w, 16), arrow.left = arrow.right - an_px(w, AN_PHONE_BACK_WIDTH);
  else words.left += start, words.right -= an_px(w, 16), arrow.right = arrow.left + an_px(w, AN_PHONE_BACK_WIDTH);
  HGDIOBJ old = an_wins.use(dc, an_win_font(w, 2));
  if (!w->large || w->scroll > an_px(w, 40)) an_look_words(dc, w->title ? w->title : L"", words, DT_NOPREFIX | 0x8000 /* DT_END_ELLIPSIS */ | (right ? DT_RIGHT | DT_RTLREADING : DT_LEFT), ink);
  if (menu) {
    an_soft s;
    int size = an_px(w, 24);
    RECT sign = {(arrow.left + arrow.right - size) / 2, (arrow.top + arrow.bottom - size) / 2, 0, 0};
    sign.right = sign.left + size, sign.bottom = sign.top + size;
    static const an_str name = {-1, 4, "menu"};
    if (an_soft_start(&s, dc, sign)) an_soft_icon(&s, an_icon_find(&name), 0, 0, (float)size, ink), an_soft_end(&s);
  }
  if (back) {
    LOGFONTW f = {.lfHeight = -an_px(w, 18), .lfCharSet = DEFAULT_CHARSET, .lfQuality = CLEARTYPE_QUALITY};
    wcscpy(f.lfFaceName, L"Segoe MDL2 Assets"); // the arrows of Windows 10 and 11
    HFONT icons = an_wins.font(&f);
    an_wins.use(dc, icons);
    an_look_words(dc, right ? L"\xE72A" : L"\xE72B", arrow, DT_CENTER | DT_NOPREFIX, ink);
    an_wins.use(dc, old);
    an_wins.drop(icons);
  }
  an_wins.use(dc, old);
  ReleaseDC(w->window, dc);
}

static bool an_phone_on_arrow(const an_win *w, LPARAM at) {
  RECT all, r = an_phone_strip(w);
  GetWindowRect(w->window, &all);
  int x = (short)LOWORD(at) - all.left, y = (short)HIWORD(at) - all.top, wide = an_px(w, AN_PHONE_BACK_WIDTH);
  return (an_phone_can_go_back(w) || w->drawer) && y >= r.top && y < r.bottom && (w->from_right ? x >= r.right - wide && x < r.right : x >= r.left && x < r.left + wide);
}

// What is different from a normal window. True when `answer` is the answer to Windows.
static bool an_phone_proc(an_win *w, UINT message, WPARAM a, LPARAM b, LRESULT *answer) {
  switch (message) {
    case WM_NCCALCSIZE:
      *answer = DefWindowProcW(w->window, message, a, b);
      ((RECT *)b)->top += an_px(w, AN_PHONE_BAR);
      if (w->bar) ((RECT *)b)->bottom -= an_px(w, AN_PHONE_TABS);
      return true;
    case WM_NCPAINT: case WM_NCACTIVATE:
      *answer = DefWindowProcW(w->window, message, a, b);
      an_phone_draw_bar(w);
      return true;
    case WM_NCHITTEST:
      if (!an_phone_on_arrow(w, b) && an_phone_on_tab(w, b) < 0) return false;
      *answer = HTOBJECT;
      return true;
    case WM_NCLBUTTONDOWN: case WM_NCLBUTTONDBLCLK:
      if (a != HTOBJECT) return false;
      if (an_phone_on_tab(w, b) >= 0) w->tabs->tab = an_phone_on_tab(w, b), w->scroll = 0, an_wins.dirty = true;
      else if (an_phone_can_go_back(w)) an_phone_go_back(w);
      else an_phone_drawer(w, !w->drawer_open);
      *answer = 0;
      return true;
    case WM_LBUTTONDOWN: { // beside the open menu
      RECT r;
      GetClientRect(w->window, &r);
      int x = (short)LOWORD(b);
      if (!w->drawer_open || (w->from_right ? r.right - x : x) < an_phone_drawer_wide(w, r.right)) return false;
      an_phone_drawer(w, false);
      *answer = 0;
      return true;
    }
    case WM_CLOSE: // the whole phone
      for (an_win *o = an_wins.first; o; o = o->next) o->closing = true;
      an_wins.dirty = true;
      *answer = 0;
      return true;
    default: return false;
  }
}

// ---------- Buttons, switches, ready rows and lists in the look of a phone ----------

static LRESULT an_phone_button(an_win *w, an_pane_node *n, an_custom_draw *d) {
  bool down = d->state & 1, off = d->state & 4, focus = d->state & 0x10 && !(SendMessageW(n->control, WM_QUERYUISTATE, 0, 0) & 1), over = d->state & 0x40, right = w->from_right;
  COLORREF page = an_pane_behind(w, n), line = an_ph(w, AN_PH_LINE), ink = an_pane_ink(w, n);
  RECT r = d->at, words = r;
  int wide = r.right - r.left, high = r.bottom - r.top;
  an_soft s;
  an_look_fill(d->dc, &r, page);
  if (n->kind == AN_UI_CHECKBOX) {
    bool on = SendMessageW(n->control, BM_GETCHECK, 0, 0) == BST_CHECKED;
    int bw = an_px(w, n->is_switch ? 50 : 22), bh = an_px(w, n->is_switch ? 30 : 22);
    bool at_end = n->is_switch != right;
    RECT box = {at_end ? r.right - bw : r.left, r.top + (high - bh) / 2, 0, 0};
    box.right = box.left + bw, box.bottom = box.top + bh;
    COLORREF main = an_ph(w, AN_PH_MAIN), knob = on ? an_ph(w, AN_PH_ON) : RGB(255, 255, 255);
    if (off) main = an_rgb_mix(main, page, 45);
    if (an_soft_start(&s, d->dc, box)) {
      if (n->is_switch) {
        float space = (float)an_px(w, 3), size = (float)an_px(w, 24);
        an_soft_box(&s, 0, 0, (float)bw, (float)bh, (float)bh, 0, on ? main : w->dark ? line : RGB(195, 205, 202));
        an_soft_box(&s, on != right ? (float)bw - size - space : space, space, size, size, size, 0, knob);
      } else {
        if (on) an_soft_box(&s, 0, 0, (float)bw, (float)bh, (float)an_px(w, 5), 0, main);
        else an_soft_box(&s, 0, 0, (float)bw, (float)bh, (float)an_px(w, 5), (float)an_px(w, 2), an_ph(w, AN_PH_SOFT));
        static int check;
        for (int i = 0; !check && i < AN_ICON_COUNT; i++) if (!strcmp(an_icons[i].name, "check")) check = i;
        if (on) an_soft_icon(&s, check, (float)an_px(w, 2), (float)an_px(w, 2), (float)an_px(w, 18), an_ph(w, AN_PH_ON));
      }
      an_soft_end(&s);
    }
    if (at_end) words.right = box.left - an_px(w, 10); else words.left = box.right + an_px(w, 10);
    an_look_words(d->dc, n->text, words, DT_HIDEPREFIX | 0x8000 | (right ? DT_RIGHT | DT_RTLREADING : DT_LEFT), off ? an_rgb_mix(ink, page, 50) : ink);
    if (focus) an_wins.back(d->dc, page), DrawFocusRect(d->dc, &r);
    return 4;
  }
  if (n->set == 't') { // a row of a drawer
    COLORREF main = an_ph(w, AN_PH_MAIN), face = n->picked ? an_rgb_mix(main, page, 14) : page, on = n->picked ? main : ink;
    if (down || over) face = an_rgb_mix(ink, face, down ? 12 : 5);
    int side = an_px(w, 14), size = an_px(w, 22);
    if (an_soft_start(&s, d->dc, r)) {
      an_soft_box(&s, 0, 0, (float)wide, (float)high, (float)an_px(w, 12), 0, face);
      if (n->icon) an_soft_icon(&s, n->icon - 1, (float)(right ? wide - side - size : side), (float)(high - size) / 2, (float)size, on);
      an_soft_end(&s);
    }
    int start = side + (n->icon ? size + side : 0);
    if (right) words.right -= start, words.left += side; else words.left += start, words.right -= side;
    an_look_words(d->dc, n->text, words, DT_HIDEPREFIX | 0x8000 | (right ? DT_RIGHT | DT_RTLREADING : DT_LEFT), on);
    if (focus) an_wins.back(d->dc, page), DrawFocusRect(d->dc, &r);
    return 4;
  }
  if (n->is_entry) {
    int size = an_px(w, 42), sign = n->picture || n->icon ? size + an_px(w, 12) : 0;
    if (n->event && (down || over)) {
      COLORREF touched = an_rgb_mix(ink, page, down ? 12 : 5);
      if (an_soft_start(&s, d->dc, r)) an_soft_box(&s, 0, 0, (float)wide, (float)high, (float)an_px(w, 12), 0, touched), an_soft_end(&s);
      page = touched;
    }
    RECT box = {right ? r.right - size : r.left, r.top + (high - size) / 2, 0, 0};
    box.right = box.left + size, box.bottom = box.top + size;
    if (n->bitmap && n->picture) {
      HDC from = an_wins.memory(d->dc);
      HGDIOBJ old = an_wins.use(from, n->bitmap);
      an_wins.copy(d->dc, box.left, box.top, size, size, from, 0, 0, SRCCOPY);
      an_wins.use(from, old), an_wins.end(from);
    } else if (n->icon && an_soft_start(&s, d->dc, box)) {
      an_soft_box(&s, 0, 0, (float)size, (float)size, (float)size, 0, an_rgb_mix(an_ph(w, AN_PH_MAIN), page, 14));
      an_soft_icon(&s, n->icon - 1, (float)an_px(w, 10), (float)an_px(w, 10), (float)an_px(w, 22), an_ph(w, AN_PH_MAIN));
      an_soft_end(&s);
    }
    if (right) words.right -= sign; else words.left += sign;
    UINT side = DT_HIDEPREFIX | 0x8000 | (right ? DT_RIGHT | DT_RTLREADING : DT_LEFT);
    if (*n->hint) {
      RECT second = words;
      words.top += an_px(w, 6), words.bottom = second.top = words.top + (high - an_px(w, 12)) / 2, second.bottom -= an_px(w, 6);
      an_look_words(d->dc, n->hint, second, side | DT_NOPREFIX, an_ph(w, AN_PH_SOFT));
    }
    an_look_words(d->dc, n->text, words, side, ink);
    if (focus) an_wins.back(d->dc, page), DrawFocusRect(d->dc, &r);
    return 4;
  }
  COLORREF face = off ? an_ph(w, AN_PH_QUIET) : n->ink != AN_NO_COLOR ? n->ink : n->main ? an_ph(w, AN_PH_MAIN) : page;
  bool full = n->main || n->ink != AN_NO_COLOR;
  COLORREF on = off ? an_rgb_mix(an_ph(w, AN_PH_SOFT), page, 60) : n->ink != AN_NO_COLOR ? an_look_on(n->ink) : n->main ? an_ph(w, AN_PH_ON) : n->danger ? an_ph(w, AN_PH_BAD) : an_ph(w, AN_PH_INK);
  if (down || over) face = an_rgb_mix(on, face, down ? 16 : 7);
  if (n->works) on = an_rgb_mix(on, face, 45); // its function waits for something
  if (an_soft_start(&s, d->dc, r)) {
    an_soft_box(&s, 0, 0, (float)wide, (float)high, (float)high, 0, face);
    if (!full && !off) an_soft_box(&s, 0, 0, (float)wide, (float)high, (float)high, (float)an_px(w, 1), line);
    if (focus) an_soft_box(&s, (float)an_px(w, 4), (float)an_px(w, 4), (float)(wide - an_px(w, 8)), (float)(high - an_px(w, 8)), (float)high, (float)an_px(w, 1), on);
    if (n->icon) {
      RECT m = {0, 0, 1, 0};
      DrawTextW(d->dc, n->text, -1, &m, DT_CALCRECT | DT_SINGLELINE | DT_HIDEPREFIX);
      int size = an_px(w, 20), gap = an_px(w, 8), at = (wide - m.right - size - gap) / 2;
      an_soft_icon(&s, n->icon - 1, (float)(right ? wide - at - size : at), (float)(high - size) / 2, (float)size, on);
      if (right) words.right -= size + gap; else words.left += size + gap;
    }
    an_soft_end(&s);
  }
  an_look_words(d->dc, n->text, words, DT_CENTER | DT_HIDEPREFIX, on);
  return 4;
}

static LRESULT an_phone_row(an_win *w, an_pane_node *n, void *draw) {
  an_custom_draw *d = draw;
  bool right = w->from_right;
  UINT side = DT_NOPREFIX | 0x8000 | (right ? DT_RTLREADING : 0) | DT_LEFT; // the list itself stands from right to left then
  if (d->stage == 1) return 0x20 | 0x10; // asks for each row, and once more at the end
  COLORREF page = w->dark ? AN_DARK_FIELD : GetSysColor(COLOR_WINDOW);
  if (d->stage == 2 && !n->count) {
    RECT r;
    GetClientRect(n->control, &r);
    an_look_words(d->dc, n->empty ? n->empty : L"", r, DT_CENTER | DT_NOPREFIX, an_ph(w, AN_PH_SOFT));
    return 0;
  }
  an_str *title = d->stage == 0x10001 ? an_pane_group_title(n, (int)d->item) : NULL;
  if (title) {
    RECT r = {0};
    SendMessageW(n->control, 0x100E /* LVM_GETITEMRECT */, d->item, (LPARAM)&r);
    an_look_fill(d->dc, &r, an_ph(w, AN_PH_QUIET));
    wchar_t *text = an_wtext(title);
    r.left += an_px(w, 14), r.right -= an_px(w, 14);
    an_look_words(d->dc, text, r, side, an_ph(w, AN_PH_SOFT));
    free(text), an_release(title);
    return 4;
  }
  const an_list *all = (const an_list *)n->items;
  int at = d->stage == 0x10001 ? an_pane_item(n, (int)d->item) : -1;
  if (at < 0 || !all || at >= all->len) return 0;
  RECT r = {0};
  SendMessageW(n->control, 0x100E /* LVM_GETITEMRECT */, d->item, (LPARAM)&r);
  if (SendMessageW(n->control, 0x102C /* LVM_GETITEMSTATE */, d->item, 2) & 2 && n->place) page = an_rgb_mix(an_ph(w, AN_PH_MAIN), page, 14);
  an_look_fill(d->dc, &r, page);
  RECT line = {r.left, r.bottom - 1, r.right, r.bottom}, words = {r.left + an_px(w, 14), r.top, r.right - an_px(w, 14), r.bottom - 1};
  an_look_fill(d->dc, &line, an_ph(w, AN_PH_LINE));
  void *item = ((void **)all->data)[at];
  if (n->sign) {
    an_str *name = an_pane_more_text(n->sign, item);
    int icon = an_icon_find(name), size = an_px(w, 38);
    an_release(name);
    RECT box = {words.left, r.top + (r.bottom - r.top - size) / 2, words.left + size, 0};
    box.bottom = box.top + size;
    an_soft s;
    if (icon >= 0 && an_soft_start(&s, d->dc, box)) {
      an_soft_box(&s, 0, 0, (float)size, (float)size, (float)size, 0, an_rgb_mix(an_ph(w, AN_PH_MAIN), page, 14));
      an_soft_icon(&s, icon, (float)an_px(w, 9), (float)an_px(w, 9), (float)an_px(w, 20), an_ph(w, AN_PH_MAIN));
      an_soft_end(&s);
    }
    words.left += size + an_px(w, 12);
  }
  wchar_t *text = an_wtext(an_pane_cell(n, (int)d->item, 0)), *second = NULL;
  if (n->second) {
    an_str *more = an_pane_more_text(n->second, item);
    second = an_wtext(more);
    an_release(more);
  }
  if (second && *second) {
    RECT low = words;
    words.top += an_px(w, 7), words.bottom = low.top = (r.top + r.bottom) / 2, low.bottom -= an_px(w, 7);
    an_look_words(d->dc, second, low, side, an_ph(w, AN_PH_SOFT));
  }
  an_look_words(d->dc, text, words, side, an_ph(w, AN_PH_INK));
  free(text), free(second);
  return 4; // it is drawn
}

static void an_phone_resize(an_win *w) {
  int wide = an_wins.large ? 412 : 360, high = an_wins.large ? 860 : 640;
  bool turned = an_wins.turned != w->is_turned;
  w->width = turned ? high : wide, w->height = (turned ? wide : high) - AN_PHONE_BAR - (w->bar ? AN_PHONE_TABS : 0);
  an_win_resize(w);
}

static void an_phone_shared(HWND window);

static bool an_phone_key(an_win *w, int key) {
  if (key == VK_ESCAPE || key == VK_BROWSER_BACK) an_phone_go_back(w);
  else if (key == VK_F2 || key == VK_F3) {
    if (key == VK_F2) an_wins.large = !an_wins.large; else an_wins.turned = !an_wins.turned;
    for (an_win *o = an_wins.first; o; o = o->next) if (o->window) an_phone_resize(o);
  } else if (key == VK_F4) an_wins.phone_look = w->dark ? 1 : 2, an_wins.dirty = true;
  else if (key == VK_F7) for (int i = 0; i < an_phone_job_count; i++) an_phone_job_start(i);
  else if (key == VK_F6) an_phone_shared(w->window);
  else return false;
  return true;
}

// Shows the last screen at the place of the one before, and hides that one.
static void an_phone_front(void) {
  const an_win *top = NULL;
  for (const an_win *w = an_wins.first; w; w = w->next) if (w->window && w->ready && !w->closing) top = w;
  if (!top || top->window == an_wins.shown) return;
  HWND before = an_wins.shown && IsWindow(an_wins.shown) ? an_wins.shown : NULL; // the Login screen can be gone already
  RECT r, work;
  int x, y;
  GetWindowRect(before ? before : top->window, &r);
  x = r.left, y = r.top;
  if (!before && SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) x = (work.left + work.right - r.right + r.left) / 2, y = work.top + (work.bottom - work.top - r.bottom + r.top) / 2;
  SetWindowPos(top->window, HWND_TOP, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
  an_wins.shown = top->window;
  ShowWindow(top->window, SW_SHOWNORMAL);
  UpdateWindow(top->window); // drawn before the other one goes
  SetForegroundWindow(top->window);
  if (before) ShowWindow(before, SW_HIDE);
}

// The arrow comes and goes with the number of screens.
static void an_phone_bars(void) {
  for (an_win *w = an_wins.first; w; w = w->next) if (w->window == an_wins.shown) an_phone_draw_bar(w);
}
