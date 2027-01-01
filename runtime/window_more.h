// The parts of a phone that only a real phone draws itself. Here, on a computer, they are shown with simple parts, so that an app
// can be tried: a slider has the buttons - and +, a chart is a line of text. Part of window.h.

static an_str *an_more_text(const char *format, ...) __attribute__((format(printf, 1, 2)));
// For "%.*s": a text does not end with a 0, because it can be a part of another one.
#define AN_FIRST(s, most) (int)((s)->len < (most) ? (s)->len : (most)), (s)->data
static an_str *an_more_text(const char *format, ...) { // to release
  char text[500];
  va_list all;
  va_start(all, format);
  vsnprintf(text, sizeof text, format, all);
  va_end(all);
  return an_from_c(text);
}

static void an_more_say(int site, an_str *text, int64_t level) {
  an_pane_text(site, text, level, 0);
  an_release(text);
}

// A button that changes the state of the part.
static void an_more_button(int site, const an_str *text, bool main, bool disabled, const an_pane_much *m, int64_t number) {
  an_str *kind = main ? an_from_c("main") : NULL;
  an_pane_button(site, text, kind, disabled, NULL, 0, 0, NULL);
  an_release(kind);
  an_pane_node *n = an_pane_in->last;
  n->set = m->set, n->set_number = number, n->place = m->place;
  an_pane_hold(&n->object, m->object);
  an_str *old = n->set_text;
  n->set_text = an_keep((an_str *)text);
  an_release(old);
}

static an_str *an_more_words(const an_list *all, const char *between) { // to release
  an_str *b = an_from_c(between), *text = an_list_join(all, b);
  an_release(b);
  return text;
}

static void an_more_numbers(int site, const an_pane_much *m) {
  const double *all = (const double *)m->numbers->data;
  for (int64_t i = 0; i < m->numbers->len && i < 12; i++) {
    if (m->texts && i < m->texts->len) an_more_say(site, an_more_text("%.*s: %.10g", AN_FIRST(((an_str **)m->texts->data)[i], 200), all[i]), 0);
  }
  if (m->texts) return;
  char line[400] = "";
  size_t len = 0;
  for (int64_t i = 0; i < m->numbers->len && len < sizeof line - 40; i++) len += (size_t)snprintf(line + len, sizeof line - len, "%s%.6g", i ? "  " : "", all[i]);
  an_more_say(site, an_more_text("%s", line), 0);
}

static an_str *an_more_day(const an_str *from, int by) { // to release. "2027-01-05", and so many days later. Not a day: today
  int y, mo, d;
  char text[20];
  time_t now = time(NULL);
  struct tm t = *localtime(&now);
  snprintf(text, sizeof text, "%.*s", (int)(from->len < 19 ? from->len : 19), from->data);
  if (sscanf(text, "%4d-%2d-%2d", &y, &mo, &d) == 3) t.tm_year = y - 1900, t.tm_mon = mo - 1, t.tm_mday = d + by;
  t.tm_hour = 12, t.tm_min = t.tm_sec = 0, t.tm_isdst = -1;
  mktime(&t);
  strftime(text, sizeof text, "%Y-%m-%d", &t);
  return an_from_c(text);
}

static void an_more_picture(int site, const an_str *name, const an_str *label, int64_t width) {
#ifdef AN_IMAGE_H
  an_pane_image(site, name, label, width);
#else
  (void)site, (void)name, (void)label, (void)width; // this program has no pictures
#endif
}

// The newer parts of a phone. false: it is none of them.
static bool an_more_new(int site, const an_pane_much *m) {
  const char *is = m->name;
#define IS(word) !strcmp(is, word)
  if (IS("banner")) {
    an_pane_card(site, m->text, 2);
    if (m->label) an_pane_text(site, m->label, 7, 0);
    if (m->kind) an_pane_button(site, m->kind, NULL, m->disabled, m->event, 0, 0, NULL);
    an_pane_leave();
  } else if (IS("calendar")) {
    const an_str *day = *(an_str **)m->place;
    an_pane_text(site, m->label, 7, 0);
    an_pane_place(true, site, 3, 0, 0);
    for (int i = -1; i <= 1; i++) {
      if (!i) { an_more_say(site, day->len ? an_more_text("%.*s", AN_FIRST(day, 20)) : an_from_c("\u2013"), 0); continue; }
      an_str *other = an_more_day(day, i), *sign = an_from_c(i < 0 ? "\u2212" : "+");
      an_more_button(site, sign, false, m->disabled, m, 0);
      an_pane_node *n = an_pane_in->last;
      an_release(n->set_text), n->set_text = other;
      an_release(sign);
    }
    an_pane_leave();
    if (m->also && m->also->len) an_more_say(site, an_more_words(m->also, ", "), 7);
  } else if (IS("timeline")) {
    for (int64_t i = 0; i < m->texts->len; i++) {
      const an_str *time = m->also && i < m->also->len ? ((an_str **)m->also->data)[i] : NULL;
      an_more_say(site, an_more_text("\u2022 %.*s%s%.*s", time ? (int)(time->len < 100 ? time->len : 100) : 0, time ? time->data : "", time ? "  " : "", AN_FIRST(((an_str **)m->texts->data)[i], 300)), 0);
    }
  } else if (IS("gallery")) {
    an_pane_text(site, m->label, 7, 0);
    for (int64_t i = 0; i < m->texts->len && i < 30; i++) {
      if (i % 3 == 0) an_pane_place(true, site, 2, 0, 0);
      an_more_picture(site, ((an_str **)m->texts->data)[i], m->label, 24);
      if (i % 3 == 2 || i + 1 == m->texts->len || i == 29) an_pane_leave();
    }
  } else if (IS("player")) {
    an_pane_text(site, m->label, 0, 0);
    an_pane_place(true, site, 2, 0, 0);
    for (int i = 1; i >= 0; i--) {
      an_str *word = an_from_c(i ? "Play" : "Stop");
      an_pane_much play = {.set = 'p'};
      an_more_button(site, word, i, m->disabled, &play, i);
      an_release(word);
      an_pane_node *n = an_pane_in->last;
      an_release(n->set_text), n->set_text = an_keep((an_str *)m->image);
    }
    an_pane_leave();
  } else if (IS("countdown")) { // a computer shows what is left when the screen was drawn
    long long left = (long long)(m->value / 1000) - (long long)time(NULL);
    if (left < 0) left = 0;
    if (m->label) an_pane_text(site, m->label, 7, 0);
    an_str *text = left >= 86400 ? an_more_text("%lldd %02d:%02d:%02d", left / 86400, (int)(left / 3600 % 24), (int)(left / 60 % 60), (int)(left % 60)) : an_more_text("%02d:%02d:%02d", (int)(left / 3600), (int)(left / 60 % 60), (int)(left % 60));
    an_more_say(site, text, 1);
  } else if (IS("range")) {
    int64_t both[2], step = m->step < 1 ? 1 : (int64_t)m->step;
    an_more_both(m, both);
    an_pane_text(site, m->label, 7, 0);
    an_pane_place(true, site, 2, 0, 0);
    for (int i = 0; i < 2; i++) for (int by = -1; by <= 1; by++) {
      if (!by) { an_more_say(site, an_more_text("%lld", (long long)both[i]), 0); continue; }
      int64_t to[2] = {both[0], both[1]};
      to[i] += by * step;
      if (to[i] < (int64_t)m->min) to[i] = (int64_t)m->min;
      if (to[i] > (int64_t)m->max) to[i] = (int64_t)m->max;
      an_str *sign = an_from_c(by < 0 ? "\u2212" : "+");
      an_more_button(site, sign, false, m->disabled || to[i] == both[i] || to[0] > to[1], m, 0);
      an_release(sign);
      an_pane_node *n = an_pane_in->last;
      an_release(n->set_text), n->set_text = an_more_text("%lld,%lld", (long long)to[0], (long long)to[1]);
    }
    an_pane_leave();
  } else if (IS("compare")) {
    an_pane_text(site, m->label, 7, 0);
    an_pane_place(true, site, 2, 0, 0);
    an_more_picture(site, m->image, m->label, 36), an_more_picture(site, m->kind, m->label, 36);
    an_pane_leave();
  } else if (IS("cover")) {
    an_more_picture(site, m->image, m->label, 76);
    if (m->text) an_pane_text(site, m->text, 1, 0);
    if (m->kind) an_pane_text(site, m->kind, 0, 0);
  } else return false;
#undef IS
  return true;
}

static void an_pane_more(int site, const an_pane_much *m) {
  if (an_more_new(site, m)) return;
  const char *is = m->name;
  const an_str *label = m->label ? m->label : m->text;
#define IS(word) !strcmp(is, word)
  if (IS("slider") || IS("stepper")) {
    int64_t now = *(int64_t *)m->place, least = (int64_t)m->min, most = (int64_t)m->max, step = m->step < 1 ? 1 : (int64_t)m->step;
    if (label) an_pane_text(site, label, 7, 0);
    an_pane_place(true, site, 3, 0, 0);
    an_str *less = an_from_c("\u2212"), *more = an_from_c("+");
    an_more_button(site, less, false, m->disabled || now <= least, m, now - step < least ? least : now - step);
    an_more_say(site, an_more_text("%lld", (long long)now), 0);
    an_more_button(site, more, false, m->disabled || now >= most, m, now + step > most ? most : now + step);
    an_release(less), an_release(more);
    an_pane_leave();
  } else if (IS("sensor")) { // a computer has none: two buttons change the number
    int64_t now = *(int64_t *)m->place;
    const char *kind = m->kind ? m->kind->data : "";
    bool angle = !strcmp(kind, "tilt") || !strcmp(kind, "turn"), compass = !strcmp(kind, "compass"), light = !strcmp(kind, "light"), near_by = !strcmp(kind, "near");
    int64_t step = angle || compass ? 15 : light ? 50 : 1, least = angle ? -90 : 0, most = angle ? 90 : compass ? 359 : near_by ? 1 : light ? 100000 : 1000000;
    an_more_say(site, an_more_text("Sensor: %.20s", kind), 7);
    an_pane_place(true, site, 3, 0, 0);
    an_str *less = an_from_c("\u2212"), *more = an_from_c("+");
    an_more_button(site, less, false, now <= least, m, now - step < least ? least : now - step);
    an_more_say(site, an_more_text("%lld", (long long)now), 0);
    an_more_button(site, more, false, now >= most, m, now + step > most ? most : now + step);
    an_release(less), an_release(more);
    an_pane_leave();
  } else if (IS("rating")) {
    if (label) an_pane_text(site, label, 7, 0);
    an_pane_place(true, site, 1, 0, 0);
    for (int i = 1; i <= m->max && i <= 10; i++) {
      an_str *star = an_from_c(i <= *(int64_t *)m->place ? "\u2605" : "\u2606");
      an_more_button(site, star, false, m->disabled, m, i);
      an_release(star);
    }
    an_pane_leave();
  } else if (IS("choice") || IS("radio")) an_pane_select(site, label, m->texts, m->disabled, m->object, m->place, 0);
  else if (IS("chips")) {
    if (label) an_pane_text(site, label, 7, 0);
    for (int64_t i = 0; i < m->texts->len; i++) {
      if (i % 3 == 0) an_pane_place(true, site, 2, 0, 0);
      const an_str *one = ((an_str **)m->texts->data)[i];
      an_more_button(site, one, an_more_has(*(an_list **)m->place, one), m->disabled, m, 0);
      if (i % 3 == 2 || i + 1 == m->texts->len) an_pane_leave();
    }
  } else if (IS("tags")) {
    if (label) an_pane_text(site, label, 7, 0);
    an_more_say(site, an_more_words(*(an_list **)m->place, ", "), 0);
  } else if (IS("like")) an_pane_checkbox(site, label, m->disabled, m->object, m->place, 0, NULL);
  else if (IS("slideTo") || IS("refresh")) {
    an_str *text = IS("refresh") ? an_from_c("Load again") : an_keep((an_str *)m->text), *kind = an_from_c(IS("refresh") ? "plain" : "main");
    an_pane_button(site, text, kind, m->disabled, m->event, 0, 0, NULL);
    an_release(text), an_release(kind);
  } else if (IS("ring") || IS("progress")) an_more_say(site, an_more_text("%.*s: %.0f%%", label ? (int)(label->len < 300 ? label->len : 300) : 0, label ? label->data : "", m->max > 0 ? 100 * m->value / m->max : 0), 0);
  else if (IS("counter")) {
    if (label) an_pane_text(site, label, 7, 0);
    an_more_say(site, an_more_text("%.0f", m->value), 1);
  } else if (IS("done")) an_more_say(site, an_more_text("\u2713 %.*s", AN_FIRST(m->text, 400)), 2);
  else if (IS("spark") || IS("heat") || IS("chart")) {
    if (label) an_pane_text(site, label, 7, 0);
    an_more_numbers(site, m);
  } else if (IS("avatars")) an_more_say(site, an_more_words(m->texts, ", "), 0);
  else if (IS("steps")) {
    int64_t at = (int64_t)m->value;
    for (int64_t i = 0; i < m->texts->len; i++) an_more_say(site, an_more_text("%s %.*s", i < at ? "\u2713" : i == at ? "\u2022" : "  ", AN_FIRST(((an_str **)m->texts->data)[i], 400)), i > at ? 7 : 0);
  } else if (IS("avatar")) {
    an_str *icon = an_from_c("user");
    an_pane_entry(site, m->text, NULL, icon, m->image, NULL);
    an_release(icon);
  } else if (IS("alert") || IS("bubble")) {
    an_pane_card(site, NULL, 1);
    an_pane_text(site, m->text, 0, 0);
    an_pane_leave();
  } else an_pane_text(site, label, 0, 0); // badge, ticker, loading, qr
#undef IS
}

// grid(columns: 2) { } and shelf { }: here below each other
static void an_pane_cells(int site, int64_t columns) { (void)columns, an_pane_place(false, site, 3, 0, 0); }

// sheet("Filter", bind: open) { }: a card, while `open` is true
static bool an_pane_sheet(int site, const an_str *title, an_head *object, bool *place) {
  if (!*place) return false;
  an_pane_card(site, title, 3);
  an_pane_much m = {.set = 'b', .object = object, .place = place};
  an_str *close = an_from_c("Close");
  an_more_button(site, close, false, false, &m, 0);
  an_release(close);
  return true;
}

// accordion("More") { }: remembers itself if it is open
static bool an_pane_opens(int site, const an_str *title, bool open) {
  an_pane_place(false, site, 2, 0, 0);
  an_pane_node *n = an_pane_in;
  if (!n->started) n->started = true, n->tab = open;
  an_pane_button(site, title, NULL, false, NULL, 0, 0, NULL);
  an_pane_in->last->set = 'o';
  if (n->tab) return true;
  an_pane_leave();
  return false;
}

static void an_toast(const an_str *text, an_head *undo, const an_str *button) {
  char *t = an_later_copy(text), *words = button ? an_later_copy(button) : NULL;
  an_undo_forget();
  an_card_show(&(an_card_words){.title = t, .text = "", .buttons = !undo ? "" : words ? words : "Undo", .progress = -1});
  if (undo) an_undo_event = an_share(undo), an_card.undo = true;
  (free)(t), (free)(words);
}

static void an_celebrate(void) {} // only a real phone has this
