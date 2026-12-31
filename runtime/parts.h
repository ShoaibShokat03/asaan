// The ready parts of the screen, as HTML. The list with their inputs is in src/style.c, and the
// compiler calls an_part_<name>(page, classes, the inputs in that order), and an_part_<name>_end
// after what is inside. An input that was not given is NULL. Texts are borrowed.
#ifndef AN_PARTS_H
#define AN_PARTS_H
#include "icons.h"

#define an_ui (&an_web_now->parts) // where parts are written. Each part goes to `body` at once

static void an_part_done(an_page *p) {
  if (!an_web_now || p != an_ui) return; // only in tests
  if (p->body.failed || p->style.failed || p->more.failed || p->look.failed) an_stop(0, "There is not enough memory");
  if (p->body.len) an_put(&an_web_now->body, p->body.data, p->body.len);
  p->body.len = p->style.len = p->more.len = 0;
  an_web_now->styled |= p->styled;
  p->styled = false;
}

static void an_part_put(an_page *p, const char *html) { an_page_put(&p->body, html); }
static void an_part_safe(an_page *p, const an_str *s) { an_page_safe(&p->body, s->data, s->len); }

static void an_part_close(an_page *p, const char *html) {
  an_part_put(p, html);
  an_part_done(p);
}

// <tag class="kind look">text</tag>
static void an_part_text_in(an_page *p, const char *tag, const char *kind, const an_str *text) {
  an_ui_whole(p, tag, kind, NULL, text);
}

static void an_part_address(an_page *p, const char *name, const an_str *to) {
  static an_str none = {-1, 1, "#"};
  bool picture = *name == 's' && to->len > 22 && !memcmp(to->data, "data:image/", 11); // await camera() gives this one
  for (int64_t i = 11; i < to->len && picture; i++) {
    char c = to->data[i];
    if (c == ',' && i < 24) picture = (i == 22 && !memcmp(to->data + 11, "jpeg;base64", 11)) || (i == 21 && !memcmp(to->data + 11, "png;base64", 10)) || (i == 22 && !memcmp(to->data + 11, "webp;base64", 11));
    else picture = isalnum((unsigned char)c) || c == '+' || c == '/' || c == '=' || (c == ';' && i < 17);
  }
  an_ui_attribute(p, name, picture || an_web_link_ok(to) ? to : &none);
}

// `kind` when it is one of the words in `all`, such as " good bad ". Otherwise `normal`.
static const char *an_part_kind(const an_str *kind, const char *all, const char *normal) {
  static char word[16];
  if (!kind || kind->len < 1 || kind->len > 10) return normal;
  snprintf(word, sizeof word, " %.*s ", (int)kind->len, kind->data);
  if (strchr(word + 1, ' ') != word + kind->len + 1 || !strstr(all, word)) return normal;
  word[kind->len + 1] = 0;
  return word + 1;
}

static void an_part_icon_svg(an_page *p, const char *name, const char *look, const an_str *label) {
  const char *path = "";
  bool turn = !strcmp(name, "arrow") || !strcmp(name, "back"); // points the other way in Arabic and Urdu
  for (int i = 0; i < AN_ICON_COUNT; i++)
    if (!strcmp(an_icons[i].name, name)) path = an_icons[i].path;
  an_ui_start(p, "svg", turn ? "an-icon an-turn" : "an-icon", look);
  an_part_put(p, " viewBox=\"0 0 24 24\"");
  if (label && label->len) an_part_put(p, " role=\"img\""), an_ui_attribute(p, "aria-label", label);
  else an_part_put(p, " aria-hidden=\"true\"");
  an_part_put(p, "><path d=\"");
  an_part_put(p, path);
  an_part_put(p, "\"/></svg>");
}

// Our own words, for people who hear the page.
static const char *an_part_word(const char *english) {
  static const char *const words[][3] = {{"Menu", "مینو", "القائمة"}, {"Close", "بند کریں", "إغلاق"}, {"Dark mode", "گہرا رنگ", "الوضع الداكن"},
    {"Pages", "صفحات", "الصفحات"}, {"Previous", "پچھلا", "السابق"}, {"Next", "اگلا", "التالي"}, {"From", "سے", "من"}, {"To", "تک", "إلى"},
    {"Search", "تلاش", "بحث"}, {"Show", "دکھائیں", "إظهار"}, {"Hide", "چھپائیں", "إخفاء"}, {"Clear", "صاف کریں", "مسح"}, {"All", "سب", "الكل"}, {"Yes", "ہاں", "نعم"}, {"No", "نہیں", "لا"},
    {"Add", "اور شامل کریں", "إضافة"}, {"Remove", "ہٹائیں", "إزالة"}, {"Sent", "بھیج دیا گیا", "تم الإرسال"}, {"Order", "ترتیب", "الترتيب"}, {"Columns", "کالم", "الأعمدة"}, {"Choose", "چنیں", "اختيار"}, {"row", "قطار", "صف"}, {"rows", "قطاریں", "صفوف"}, {"Nothing found", "کچھ نہیں ملا", "لا توجد نتائج"},
    {"Nothing here yet", "ابھی یہاں کچھ نہیں", "لا يوجد شيء هنا بعد"}, {"Save as CSV", "CSV میں محفوظ کریں", "حفظ بصيغة CSV"}, {"Save the first 10,000 as CSV", "پہلی 10,000 قطاریں CSV میں محفوظ کریں", "حفظ أول 10,000 بصيغة CSV"}};
  int column = !strncmp(an_web_now->language, "ur", 2) ? 1 : !strncmp(an_web_now->language, "ar", 2) ? 2 : 0;
  for (size_t i = 0; i < sizeof words / sizeof *words; i++)
    if (!strcmp(words[i][0], english)) return words[i][column];
  return english;
}

static bool an_part_same(const an_str *a, const an_str *b) { return b && a->len == b->len && !memcmp(a->data, b->data, (size_t)a->len); }

static int an_part_id(void) { return ++an_web_now->ids; }

static __attribute__((format(printf, 2, 3))) void an_part_format(an_page *p, const char *format, ...) {
  char b[400];
  va_list args;
  va_start(args, format);
  vsnprintf(b, sizeof b, format, args);
  va_end(args);
  an_part_put(p, b);
}

static void an_part_put_text(an_page *p, const an_str *s) { an_grow_add(&p->body, s->data, s->len); } // it is safe already

// Attributes that the compiler made from rules, such as: required min="today"
static void an_part_rules(an_page *p, const an_str *s) {
  char day[16];
  const char *left = s->data, *end = s->data + s->len;
  for (const char *next; (next = strstr(left, "=\"today\"")); left = next + 7) an_grow_add(&p->body, left, next + 2 - left), an_part_put(p, an_rule_day("today", day));
  an_grow_add(&p->body, left, end - left);
}

static void an_part_group(an_page *p, const char *tag, const char *kind, const char *look) {
  an_ui_start(p, tag, kind, look);
  an_part_put(p, ">");
}

// The size of the file behind the address, when it is in the folder public or in `from`
static bool an_part_picture(const an_page *p, const an_str *src, int *wide, int *high) {
  return p->from ? an_upload_picture(p->from, an_str_view(src), wide, high) : an_site_picture(an_str_view(src), wide, high);
}

// sizes: {640: "https://...", 1280: "https://..."}. An address that cannot stand in such a list is left out.
static void an_part_sizes(an_page *p, const an_map *sizes, bool first) {
  bool any = false;
  for (int64_t i = 0; i < sizes->used; i++) {
    const an_str *to = ((an_str *const *)(void *)sizes->values)[i];
    if (!sizes->hashes[i] || sizes->keys[i].i < 1 || sizes->keys[i].i > 100000 || !to->len || !an_web_link_ok(to) || strchr(",#", to->data[0]) || to->data[to->len - 1] == ',') continue;
    bool ok = true;
    for (int64_t k = 0; k < to->len; k++) ok &= (unsigned char)to->data[k] > 32 && !strchr("\"'<>`\\", to->data[k]);
    if (!ok) continue;
    an_part_put(p, any ? ", " : " srcset=\"");
    any = true;
    for (int64_t k = 0; k < to->len; k++) if (to->data[k] == '&') an_part_put(p, "&amp;"); else an_grow_add(&p->body, to->data + k, 1);
    an_part_format(p, " %dw", (int)sizes->keys[i].i);
  }
  if (any) an_part_format(p, "\" sizes=\"%s100vw\"", first || !an_web_now->has_picture ? "" : "auto, ");
}

// The first picture of a page is mostly the biggest thing that people see, so the browser gets it at once.
// The others wait until they are nearly on the screen.
static void an_part_image_tag(an_page *p, const char *kind, const char *look, const an_str *src, const an_str *label, bool first) {
  an_ui_start(p, "img", kind, look);
  an_part_address(p, "src", src);
  int wide, high;
  if (p->sizes) an_part_sizes(p, p->sizes, first);
  else if (!an_web_now->live && an_site_shrinks(src) && an_part_picture(p, src, &wide, &high) && wide > an_site_widths[0]) { // the browser chooses the size that fits
    an_part_put(p, " srcset=\"");
    for (int i = 0; i < AN_SITE_WIDTHS && an_site_widths[i] < wide; i++) an_part_put_text(p, src), an_part_format(p, "?w=%d %dw, ", an_site_widths[i], an_site_widths[i]);
    an_part_put_text(p, src), an_part_format(p, " %dw\" sizes=\"%s100vw\"", wide, first || !an_web_now->has_picture ? "" : "auto, ");
  }
  an_ui_attribute(p, "alt", label);
  an_part_put(p, first || !an_web_now->has_picture ? " fetchpriority=\"high\" decoding=\"async\">" : " loading=\"lazy\" decoding=\"async\">");
  an_web_now->has_picture = true;
}

// ---------- Places ----------

#define AN_PLACE(name, tag, kind)                                                                              \
  static void an_part_##name(an_page *p, const char *look) { an_part_group(p, tag, kind, look), an_part_done(p); } \
  static void an_part_##name##_end(an_page *p) { an_part_close(p, "</" tag ">\n"); }
AN_PLACE(column, "div", "an-column")
AN_PLACE(row, "div", "an-row")
static void an_part_box(an_page *p, const char *look, bool can_drag, bool can_drop, bool has_key) {
  (void)can_drop;
  an_ui_start(p, "div", "an-box", look);
  if (can_drag) an_part_put(p, " draggable=\"true\"");
  if (has_key) an_part_put(p, " tabindex=\"0\""); // so that it can have the focus
  an_part_put(p, ">");
  an_part_done(p);
}
static void an_part_box_end(an_page *p) { an_part_close(p, "</div>\n"); }
AN_PLACE(footer, "footer", "an-footer")

static void an_part_grid(an_page *p, const char *look, int64_t columns) {
  char kind[24];
  snprintf(kind, sizeof kind, "an-grid an-n%d", (int)(columns < 1 ? 1 : columns > 6 ? 6 : columns));
  an_part_group(p, "div", kind, look);
  an_part_done(p);
}
static void an_part_grid_end(an_page *p) { an_part_close(p, "</div>\n"); }

static void an_part_section(an_page *p, const char *look, const an_str *title, const an_str *text, const an_str *id) {
  an_ui_start(p, "section", "an-section", look);
  if (id) an_ui_attribute(p, "id", id); // for links such as /#prices
  an_part_put(p, ">");
  if (title || text) an_part_put(p, "<div class=\"an-section-head\">");
  if (title) an_part_text_in(p, "h2", "an-heading", title);
  if (text) an_part_text_in(p, "p", "an-text", text);
  if (title || text) an_part_put(p, "</div>");
  an_part_done(p);
}
static void an_part_section_end(an_page *p) { an_part_close(p, "</section>\n"); }

static void an_part_card(an_page *p, const char *look, const an_str *title, const an_str *image, const an_str *label) {
  an_part_group(p, "article", "an-card", look);
  if (image) an_part_image_tag(p, "an-image an-cover", NULL, image, label, false);
  if (title) an_part_text_in(p, "h3", "an-heading", title);
  an_part_done(p);
}
static void an_part_card_end(an_page *p) { an_part_close(p, "</article>\n"); }

static void an_part_first_title(const an_str *text) { // the title of the page, unless it gives one
  if (!an_web_now->head.title) an_web_title((an_str *)(uintptr_t)text);
}

static void an_part_hero(an_page *p, const char *look, const an_str *title, const an_str *text, const an_str *image, const an_str *label) {
  an_part_first_title(title);
  an_part_group(p, "section", "an-hero", look);
  if (image) an_part_image_tag(p, "an-image", NULL, image, label, false);
  an_part_put(p, "<div class=\"an-hero-text\">");
  an_part_text_in(p, "h1", "an-heading", title);
  if (text) an_part_text_in(p, "p", "an-text", text);
  an_part_put(p, "<div class=\"an-row\">");
  an_part_done(p);
}
static void an_part_hero_end(an_page *p) { an_part_close(p, "</div></div></section>\n"); }

// On a phone, the browser opens and closes the list by itself (popover).
static void an_part_menu(an_page *p, const char *look, const an_str *name, const an_str *to) {
  static an_str home = {-1, 1, "/"};
  int id = an_part_id();
  an_part_group(p, "header", "an-menu", look);
  an_part_put(p, "<a class=\"an-brand\"");
  an_part_address(p, "href", to ? to : &home);
  an_part_put(p, ">");
  an_part_safe(p, name);
  an_part_format(p, "</a><button class=\"an-button an-menu-button\" type=\"button\" popovertarget=\"an%d\" aria-label=\"%s\">", id, an_part_word("Menu"));
  an_part_icon_svg(p, "menu", NULL, NULL);
  an_part_format(p, "</button><nav id=\"an%d\" popover aria-label=\"%s\">", id, an_part_word("Menu"));
  an_part_done(p);
}
static void an_part_menu_end(an_page *p) { an_part_close(p, "</nav></header>\n"); }

// Tabs are radio buttons, so they work with the arrow keys and without JavaScript.
static void an_part_tabs(an_page *p, const char *look) {
  int depth = an_web_now->tab_depth++, id = an_part_id();
  if (depth < 8) an_web_now->tabs[depth] = id;
  an_part_group(p, "div", "an-tabs", look);
  an_part_done(p);
}
static void an_part_tabs_end(an_page *p) {
  an_web_now->tab_depth--;
  an_part_close(p, "</div>\n");
}

static void an_part_tab(an_page *p, const char *look, const an_str *title) {
  int depth = an_web_now->tab_depth - 1, *group = &an_web_now->tabs[depth < 0 ? 0 : depth > 7 ? 7 : depth], id = an_part_id();
  bool first = *group > 0;
  if (first) *group = -*group;
  an_part_format(p, "<input class=\"an-tab\" type=\"radio\" name=\"an%d\" id=\"an%d\"%s><label for=\"an%d\">", -*group, id, first ? " checked" : "", id);
  an_part_safe(p, title);
  an_part_put(p, "</label>");
  an_part_group(p, "div", "an-panel", look);
  an_part_done(p);
}
static void an_part_tab_end(an_page *p) { an_part_close(p, "</div>\n"); }

static void an_part_accordion(an_page *p, const char *look, const an_str *title, bool open) {
  an_ui_start(p, "details", "an-accordion", look);
  an_part_put(p, open ? " open><summary><span>" : "><summary><span>");
  an_part_safe(p, title);
  an_part_put(p, "</span>");
  an_part_icon_svg(p, "plus", NULL, NULL);
  an_part_put(p, "</summary><div class=\"an-panel\">");
  an_part_done(p);
}
static void an_part_accordion_end(an_page *p) { an_part_close(p, "</div></details>\n"); }

static void an_part_dialog(an_page *p, const char *look, const an_str *button, const an_str *title) {
  int id = an_part_id();
  an_ui_start(p, "button", "an-button", look);
  an_part_format(p, " type=\"button\" popovertarget=\"an%d\">", id);
  an_part_safe(p, button);
  an_part_format(p, "</button><dialog class=\"an-dialog\" id=\"an%d\" popover aria-labelledby=\"an%d-title\"><div class=\"an-dialog-head\"><h2 class=\"an-heading\" id=\"an%d-title\">", id, id, id);
  an_part_safe(p, title ? title : button);
  an_part_format(p, "</h2><button class=\"an-button an-close\" type=\"button\" popovertarget=\"an%d\" popovertargetaction=\"hide\" aria-label=\"%s\">", id, an_part_word("Close"));
  an_part_icon_svg(p, "close", NULL, NULL);
  an_part_put(p, "</button></div><div class=\"an-panel\">");
  an_part_done(p);
}
static void an_part_dialog_end(an_page *p) { an_part_close(p, "</div></dialog>\n"); }

// The browser opens and closes it, also with the key Escape.
static void an_part_dropdown(an_page *p, const char *look, const an_str *title) {
  int id = an_part_id();
  an_part_group(p, "div", "an-dropdown", look);
  an_part_format(p, "<button class=\"an-button\" type=\"button\" popovertarget=\"an%d\">", id);
  an_part_safe(p, title);
  an_part_format(p, "</button><div class=\"an-panel an-drop\" id=\"an%d\" popover>", id);
  an_part_done(p);
}
static void an_part_dropdown_end(an_page *p) { an_part_close(p, "</div></div>\n"); }

// What is inside comes after the text. `focus`: nothing in it can have the focus, so it gets that itself.
static void an_part_tooltip(an_page *p, const char *look, const an_str *text, bool focus) {
  int id = an_part_id();
  an_ui_start(p, "div", "an-tooltip", look);
  an_part_format(p, " role=\"group\" aria-describedby=\"an%d\"%s><span class=\"an-tip\" id=\"an%d\" role=\"tooltip\">", id, focus ? " tabindex=\"0\"" : "", id);
  an_part_safe(p, text);
  an_part_put(p, "</span>");
  an_part_done(p);
}
static void an_part_tooltip_end(an_page *p) { an_part_close(p, "</div>\n"); }

static void an_part_empty(an_page *p, const char *look, const an_str *title, const an_str *text, const an_str *icon) {
  char name[16];
  an_part_group(p, "div", "an-empty", look);
  if (icon) snprintf(name, sizeof name, "%.*s", (int)(icon->len > 15 ? 15 : icon->len), icon->data), an_part_icon_svg(p, name, NULL, NULL);
  an_part_text_in(p, "p", "an-empty-title", title);
  if (text) an_part_text_in(p, "p", "an-empty-text", text);
  an_part_done(p);
}
static void an_part_empty_end(an_page *p) { an_part_close(p, "</div>\n"); }

// form(tool: "Orders a product"): an AI assistant in the browser may fill it in. The visitor still presses the button.
// Its name is the address of the form: /shop/order is shop_order. The same as in browser.js.
static void an_part_tool(an_page *p, const an_str *to, const an_str *tool) {
  char name[61];
  int n = 0;
  for (int64_t i = 0; to && i < to->len && n < 60 && to->data[i] != '?' && to->data[i] != '#'; i++) {
    char c = to->data[i];
    bool good = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-';
    if (good) name[n++] = c;
    else if (n && name[n - 1] != '_') name[n++] = '_';
  }
  while (n && name[n - 1] == '_') n--;
  name[n] = 0;
  an_part_format(p, " toolname=\"%s\"", n ? name : "form");
  an_ui_attribute(p, "tooldescription", tool);
}

static void an_part_form(an_page *p, const char *look, const an_str *to, const an_str *method, const an_str *tool, bool has_submit) {
  an_ui_start(p, "form", "an-form", look);
  if (to) an_part_address(p, "action", to);
  if (tool && tool->len) an_part_tool(p, to, tool);
  if (p->field.rules_) an_part_rules(p, p->field.rules_);
  if (p->field.rules_ && p->field.rules_->len && an_http_find(an_str_view(p->field.rules_), an_view_of("data-an-form"))) {
    an_part_format(p, " data-an-done=\"");
    if (p->field.done) an_part_safe(p, p->field.done), an_web_now->form_done = an_keep((an_str *)p->field.done);
    else an_part_put(p, an_part_word("Sent"));
    an_part_put(p, "\"");
    snprintf(an_web_now->form_now, sizeof an_web_now->form_now, "%.*s", (int)to->len, to->data);
    an_web_now->has_form_part = true;
  }
  p->field = (an_more){0};
  an_part_format(p, " method=\"%s\">", has_submit ? "dialog" : an_part_kind(method, " get post ", "post"));
  an_part_done(p);
}
// At the end stands what is wrong with the whole form, or that it worked.
static void an_part_form_end(an_page *p) {
  const an_web_form_note *back = an_form_back();
  an_str *mistake = back ? an_form_mistake(NULL, NULL) : NULL;
  if (mistake) an_part_put(p, "<p class=\"an-mistake\" role=\"alert\">"), an_part_safe(p, mistake), an_part_put(p, "</p>"), an_release(mistake);
  if (back && an_form_worked(back)) {
    an_part_put(p, "<p class=\"an-done\" role=\"status\">");
    if (an_web_now->form_done) an_part_safe(p, an_web_now->form_done); else an_part_put(p, an_part_word("Sent"));
    an_part_put(p, "</p>");
  }
  if (an_web_now->form_done) an_release(an_web_now->form_done);
  an_web_now->form_done = NULL;
  an_web_now->form_now[0] = 0;
  an_part_close(p, "</form>\n");
}

// ---------- Content ----------

static void an_part_heading(an_page *p, const char *look, const an_str *text, int64_t level) {
  char tag[3] = {'h', (char)('0' + (level < 1 ? 1 : level > 6 ? 6 : level)), 0};
  an_part_first_title(text);
  an_ui_whole(p, tag, "an-heading", look, text);
  an_part_close(p, "\n");
}

static void an_part_text(an_page *p, const char *look, const an_str *text) {
  an_ui_whole(p, "p", "an-text", look, text);
  an_part_close(p, "\n");
}

static void an_part_link(an_page *p, const char *look, const an_str *text, const an_str *to, const an_str *kind) {
  const char *k = an_part_kind(kind, " main button ", "");
  an_ui_start(p, "a", !*k ? "an-link" : !strcmp(k, "main") ? "an-link an-button an-main" : "an-link an-button", look);
  an_part_address(p, "href", to);
  if (an_part_same(to, an_web_now->request->path)) an_part_put(p, " aria-current=\"page\"");
  an_part_put(p, ">");
  an_part_safe(p, text);
  an_part_close(p, "</a>\n");
}

static void an_part_button(an_page *p, const char *look, const an_str *text, const an_str *kind, bool disabled, bool has_click) {
  const char *k = an_part_kind(kind, " main plain danger ", "");
  an_ui_start(p, "button", !*k ? "an-button" : !strcmp(k, "main") ? "an-button an-main" : !strcmp(k, "plain") ? "an-button an-plain" : "an-button an-danger", look);
  an_part_format(p, " type=\"%s\"%s>", has_click ? "button" : "submit", disabled ? " disabled=\"\"" : "");
  an_part_safe(p, text);
  an_part_close(p, "</button>\n");
}

// A name such as photos/a_1600x1200.webp says how big the picture is. See pictures.an
static bool an_part_name_size(const an_str *src, int *wide, int *high) {
  int64_t len = 0, at;
  while (len < src->len && src->data[len] != '?' && src->data[len] != '#') len++;
  for (at = len; at && src->data[at - 1] != '_' && src->data[at - 1] != '/';) at--;
  char end[40];
  if (!at || src->data[at - 1] != '_' || len - at >= (int64_t)sizeof end) return false;
  memcpy(end, src->data + at, (size_t)(len - at)), end[len - at] = 0;
  int used = 0;
  return sscanf(end, "%5dx%5d%n", wide, high, &used) == 2 && used && end[used] == '.' && *wide > 0 && *high > 0;
}

static void an_part_image(an_page *p, const char *look, const an_str *src, const an_str *label, bool first) {
  int wide, high;
  if (!p->own_size && (an_part_picture(p, src, &wide, &high) || (p->sizes && an_part_name_size(src, &wide, &high)))) {
    char size[60];
    snprintf(size, sizeof size, " width=\"%d\" height=\"%d\"", wide, high);
    an_page_put(&p->more, size);
  }
  p->own_size = false;
  an_part_image_tag(p, "an-image", look, src, label, first);
  p->from = NULL, p->sizes = NULL;
  an_part_close(p, "\n");
}

static void an_part_video(an_page *p, const char *look, const an_str *src, const an_str *label) {
  an_ui_start(p, "video", "an-video", look);
  an_part_address(p, "src", src);
  an_ui_attribute(p, "aria-label", label);
  an_part_close(p, " controls playsinline preload=\"metadata\"></video>\n");
}

static void an_part_icon(an_page *p, const char *look, const an_str *name, const an_str *label) {
  char word[16];
  snprintf(word, sizeof word, "%.*s", (int)(name->len > 15 ? 15 : name->len), name->data);
  an_part_icon_svg(p, word, look, label);
  an_part_close(p, "\n");
}

#define AN_MOODS " info good warning bad "
static const char *an_part_mood(char out[32], const char *kind, const an_str *mood) {
  snprintf(out, 32, "%s an-%s", kind, an_part_kind(mood, AN_MOODS, "info"));
  return out;
}

static void an_part_badge(an_page *p, const char *look, const an_str *text, const an_str *kind) {
  char b[32];
  an_ui_whole(p, "span", an_part_mood(b, "an-badge", kind), look, text);
  an_part_close(p, "\n");
}

static void an_part_alert(an_page *p, const char *look, const an_str *text, const an_str *kind) {
  char b[32];
  const char *mood = an_part_kind(kind, AN_MOODS, "info");
  const char *icon = !strcmp(mood, "good") ? "check" : !strcmp(mood, "info") ? "info" : "warning";
  an_ui_start(p, "div", an_part_mood(b, "an-alert", kind), look);
  an_part_format(p, " role=\"%s\">", *icon == 'w' ? "alert" : "status");
  an_part_icon_svg(p, icon, NULL, NULL);
  an_part_put(p, "<span>");
  an_part_safe(p, text);
  an_part_close(p, "</span></div>\n");
}

// A picture, or the first letters of the name.
static void an_part_avatar(an_page *p, const char *look, const an_str *name, const an_str *image) {
  if (image) {
    an_ui_start(p, "img", "an-avatar", look); // small, so it is never the biggest thing
    an_part_address(p, "src", image);
    an_ui_attribute(p, "alt", name);
    an_part_put(p, " loading=\"lazy\" decoding=\"async\">");
    an_part_close(p, "\n");
    return;
  }
  int64_t starts[2] = {0, -1};
  while (starts[0] < name->len && name->data[starts[0]] == ' ') starts[0]++;
  for (int64_t i = starts[0] + 1; i < name->len; i++)
    if (name->data[i - 1] == ' ' && name->data[i] != ' ') starts[1] = i;
  an_ui_start(p, "span", "an-avatar", look);
  an_part_put(p, " role=\"img\"");
  an_ui_attribute(p, "aria-label", name);
  an_part_put(p, ">");
  for (int i = 0; i < 2; i++)
    if (starts[i] >= 0 && starts[i] < name->len) {
      int size = an_utf8_size(name->data + starts[i], name->len - starts[i]);
      an_page_safe(&p->body, name->data + starts[i], size ? size : 1);
    }
  an_part_close(p, "</span>\n");
}

// Previous and next. The links go to this same address, with another `page` in it, so a search or a filter stays.
static void an_part_pager_link(an_page *p, int64_t page, bool on, const char *word, const char *rel, const char *name) {
  if (!on) {
    an_part_format(p, "<span class=\"an-button\" aria-disabled=\"true\">%s</span> ", an_part_word(word));
    return;
  }
  const an_http_request *r = an_web_now->request;
  an_view path = r->target, rest = path;
  if (an_view_next(&rest, '?', &path)) {}
  bool odd = path.len < 1 || *path.data != '/' || (path.len > 1 && (path.data[1] == '/' || path.data[1] == '\\')); // //x would be another website
  an_buf b = {0};
  if (!odd) an_put(&b, path.data, path.len);
  for (int i = 0; i < r->query->count; i++) {
    const an_http_pair *q = &r->query->items[i];
    if (an_is_name(q->name, name)) continue;
    an_put_c(&b, b.len && memchr(b.data, '?', (size_t)b.len) ? "&" : "?");
    an_web_put_part(&b, q->name);
    an_put_c(&b, "=");
    an_web_put_part(&b, q->value);
  }
  char number[32];
  snprintf(number, sizeof number, "=%lld", (long long)page);
  an_put_c(&b, b.len && memchr(b.data, '?', (size_t)b.len) ? "&" : "?");
  an_put_c(&b, name);
  an_put_c(&b, number);
  an_str *to = an_buf_text(&b);
  an_part_format(p, "<a class=\"an-button\" rel=\"%s\"", rel);
  an_part_address(p, "href", to);
  an_part_format(p, ">%s</a> ", an_part_word(word));
  an_release(to);
}

static void an_part_pager(an_page *p, const char *look, int64_t page, int64_t size, int64_t count, const an_str *name) {
  char own[64] = "page";
  if (name && name->len && name->len < (int64_t)sizeof own && an_http_is_name(an_str_view(name))) snprintf(own, sizeof own, "%.*s", (int)name->len, name->data);
  if (size < 1) size = 1;
  int64_t last = count > 0 ? (count - 1) / size + 1 : 1, now = page < 1 ? 1 : page;
  an_ui_start(p, "nav", "an-pager", look);
  an_part_format(p, "%s aria-label=\"%s\">", last < 2 && now < 2 ? " hidden=\"\"" : "", an_part_word("Pages"));
  an_part_pager_link(p, now - 1 < last ? now - 1 : last, now > 1, "Previous", "prev", own);
  an_part_format(p, "<span>%lld / %lld</span> ", (long long)now, (long long)last);
  an_part_pager_link(p, now + 1, now < last, "Next", "next", own);
  an_part_close(p, "</nav>\n");
}

static void an_part_loading(an_page *p, const char *look, const an_str *text) {
  an_ui_start(p, "span", "an-loading", look);
  an_part_put(p, " role=\"status\">");
  an_part_safe(p, text);
  an_part_close(p, "</span>\n");
}

static void an_part_progress(an_page *p, const char *look, double value, const an_str *label, double max) {
  if (!(max > 0)) max = 100;
  if (!(value > 0)) value = 0;
  if (value > max) value = max;
  an_ui_start(p, "label", "an-progress", look);
  an_part_put(p, "><span class=\"an-label\">");
  an_part_safe(p, label);
  an_part_format(p, "</span><progress max=\"%.10g\" value=\"%.10g\"></progress></label>\n", max, value);
  an_part_done(p);
}

static const an_str *const *an_part_texts(const an_list *l) { return (const an_str *const *)(const void *)l->data; }

static bool an_part_is_number(const an_str *s) {
  bool digit = false;
  for (int64_t i = 0; i < s->len; i++) {
    digit |= s->data[i] >= '0' && s->data[i] <= '9';
    if (!s->data[i] || !strchr("0123456789.,-+% ", s->data[i])) return false;
  }
  return digit;
}

// A column is on the other side when all its values are numbers.
static bool an_part_number_column(const an_list *rows, int64_t column) {
  const an_list *const *all = (const an_list *const *)(const void *)rows->data;
  for (int64_t i = 0; i < rows->len; i++)
    if (column < all[i]->len && !an_part_is_number(an_part_texts(all[i])[column])) return false;
  return rows->len > 0;
}

static void an_part_table(an_page *p, const char *look, const an_list *columns, const an_list *rows, const an_str *label) {
  const an_list *const *all = (const an_list *const *)(const void *)rows->data;
  an_part_group(p, "div", "an-table", look);
  an_part_put(p, "<table>");
  if (label) an_part_put(p, "<caption>"), an_part_safe(p, label), an_part_put(p, "</caption>");
  an_part_put(p, "<thead><tr>");
  for (int64_t k = 0; k < columns->len; k++) {
    an_part_put(p, an_part_number_column(rows, k) ? "<th scope=\"col\" class=\"an-number\">" : "<th scope=\"col\">");
    an_part_safe(p, an_part_texts(columns)[k]);
    an_part_put(p, "</th>");
  }
  an_part_put(p, "</tr></thead><tbody>");
  for (int64_t i = 0; i < rows->len; i++) {
    an_part_put(p, "<tr>");
    for (int64_t k = 0; k < all[i]->len; k++) {
      const an_str *s = an_part_texts(all[i])[k];
      an_part_put(p, an_part_is_number(s) ? "<td class=\"an-number\">" : "<td>");
      an_part_safe(p, s);
      an_part_put(p, "</td>");
    }
    an_part_put(p, "</tr>");
  }
  an_part_close(p, "</tbody></table></div>\n");
}

static void an_part_number(an_page *p, double n) {
  an_str *s = an_text_float(n);
  an_part_safe(p, s);
  an_release(s);
}

// Bars are a table with a line in each row, so that everyone can read the numbers.
static void an_part_chart(an_page *p, const char *look, const an_list *names, const an_list *values, const an_str *label, const an_str *kind) {
  const double *v = (const double *)(const void *)values->data;
  int64_t count = names->len < values->len ? names->len : values->len;
  double most = 0, least = 0;
  for (int64_t i = 0; i < count; i++) {
    if (v[i] > most) most = v[i];
    if (v[i] < least) least = v[i];
  }
  double size = most - least > 0 ? most - least : 1;
  an_part_group(p, "figure", "an-chart", look);
  an_part_put(p, "<figcaption>");
  an_part_safe(p, label);
  an_part_put(p, "</figcaption>");
  if (count > 1 && !strcmp(an_part_kind(kind, " bar line ", "bar"), "line")) {
    an_part_put(p, "<svg class=\"an-line\" viewBox=\"0 0 100 100\" preserveAspectRatio=\"none\" role=\"img\" aria-label=\"");
    for (int64_t i = 0; i < count; i++) {
      an_part_safe(p, an_part_texts(names)[i]);
      an_part_put(p, " ");
      an_part_number(p, v[i]);
      an_part_put(p, i + 1 < count ? ", " : "\"><polyline points=\"");
    }
    for (int64_t i = 0; i < count; i++) an_part_format(p, "%.2f,%.2f ", 100.0 * (double)i / (double)(count - 1), 96 - 92 * ((v[i] - least) / size));
    an_part_put(p, "\"/></svg><div class=\"an-ends\" aria-hidden=\"true\">");
    for (int64_t i = 0; i < count; i += count - 1) {
      an_part_put(p, "<span>");
      an_part_safe(p, an_part_texts(names)[i]);
      an_part_put(p, ": ");
      an_part_number(p, v[i]);
      an_part_put(p, "</span>");
    }
    an_part_put(p, "</div>");
  } else {
    an_part_put(p, "<table>");
    for (int64_t i = 0; i < count; i++) {
      an_part_put(p, "<tr><th scope=\"row\">");
      an_part_safe(p, an_part_texts(names)[i]);
      an_part_format(p, "</th><td><svg class=\"an-bar\" height=\"14\" aria-hidden=\"true\"><rect width=\"%.2f%%\" height=\"14\" rx=\"4\"/></svg></td><td>", v[i] > 0 ? 100 * v[i] / (most > 0 ? most : 1) : 0.0);
      an_part_number(p, v[i]);
      an_part_put(p, "</td></tr>");
    }
    an_part_put(p, "</table>");
  }
  an_part_close(p, "</figure>\n");
}

// ---------- Inputs ----------

static void an_part_flags(an_page *p, const an_str *name, bool required, bool disabled) {
  if (name) an_ui_attribute(p, "name", name);
  if (required) an_part_put(p, " required");
  if (disabled) an_part_put(p, " disabled=\"\"");
  if (p->field.readOnly) an_part_put(p, " readonly=\"\"");
  if (p->field.rules_) an_part_rules(p, p->field.rules_);
  if (p->field.message) an_ui_attribute(p, "data-an-say", p->field.message);
  an_str *mistake = name ? an_form_mistake(name, NULL) : NULL;
  if (mistake) an_part_put(p, " aria-invalid=\"true\""), an_release(mistake);
}

// Words and buttons around what is typed: input(label: "Price", name: "price", before: "Rs", clear: true)
static bool an_part_has_sides(const an_page *p) { return p->field.before || p->field.after || p->field.clear || p->field.show; }
static void an_part_side(an_page *p, const an_str *text) {
  if (text) an_part_put(p, "<span class=\"an-side\">"), an_part_safe(p, text), an_part_put(p, "</span>");
}
static void an_part_sides(an_page *p) {
  if (!an_part_has_sides(p)) return;
  an_part_put(p, "<span class=\"an-with\">");
  an_part_side(p, p->field.before);
}
static void an_part_sides_end(an_page *p) {
  if (!an_part_has_sides(p)) return;
  an_part_side(p, p->field.after);
  if (p->field.clear) {
    an_part_format(p, "<button class=\"an-side an-clear an-js\" type=\"button\" aria-label=\"%s\">", an_part_word("Clear"));
    an_part_icon_svg(p, "close", NULL, NULL);
    an_part_put(p, "</button>");
  }
  if (p->field.show) an_part_format(p, "<button class=\"an-side an-show an-js\" type=\"button\" aria-pressed=\"false\">%s</button>", an_part_word("Show"));
  an_part_put(p, "</span>");
}

// Under a field: how much is typed, a help text, and what is wrong.
static void an_part_under(an_page *p, const an_str *name, const an_str *value) {
  if (p->field.showCount || p->field.clear || p->field.show || p->field.message) an_web_now->has_form_part = true;
  if (p->field.showCount) an_part_format(p, "<small class=\"an-count an-js\">%lld</small>", value ? (long long)an_text_length(value) : 0LL);
  if (p->field.hint) an_part_put(p, "<small class=\"an-hint\">"), an_part_safe(p, p->field.hint), an_part_put(p, "</small>");
  an_str *mistake = name ? an_form_mistake(name, p->field.message) : NULL;
  if (mistake) an_part_put(p, "<span class=\"an-mistake\" role=\"alert\">"), an_part_safe(p, mistake), an_part_put(p, "</span>"), an_release(mistake);
  p->field = (an_more){0};
}

static void an_part_field(an_page *p, const char *tag, const char *look, const an_str *label) {
  an_part_group(p, tag, "an-field", look);
  if (*tag == 'f') an_part_text_in(p, "legend", "an-label", label);
  else an_part_text_in(p, "span", "an-label", label);
}

static void an_part_input(an_page *p, const char *look, const an_str *label, const an_str *name, const an_str *type, const an_str *value, const an_str *placeholder, bool required, bool disabled, bool has_key) {
  (void)has_key;
  const char *t = an_part_kind(type, " text email password search tel url number date time color range month week datetime file hidden ", "text");
  char kind[16];
  snprintf(kind, sizeof kind, "%s", t); // the word can change below
  bool secret = !strcmp(kind, "password") || !strcmp(kind, "file"), hidden = !strcmp(kind, "hidden"), step = p->field.rules_ && an_http_find(an_str_view(p->field.rules_), an_view_of(" step="));
  const an_str *typed = an_form_typed(name);
  if (typed && !hidden) value = typed;
  if (hidden) {
    an_ui_start(p, "input", "an-hidden-input", look);
    an_part_put(p, " type=\"hidden\"");
    an_part_flags(p, name, false, disabled);
    if (value) an_ui_attribute(p, "value", value);
    p->field = (an_more){0};
    an_part_close(p, ">\n");
    return;
  }
  an_part_field(p, "label", look, label);
  an_part_sides(p);
  an_part_format(p, "<input class=\"an-input\" type=\"%s\"%s", !strcmp(kind, "datetime") ? "datetime-local" : kind, !strcmp(kind, "number") && !step ? " step=\"any\"" : "");
  an_part_flags(p, name, required, disabled);
  if (placeholder) an_ui_attribute(p, "placeholder", placeholder);
  if (value && !secret) an_ui_attribute(p, "value", value);
  an_part_put(p, ">");
  an_part_sides_end(p);
  an_part_under(p, name, secret ? NULL : value);
  an_part_close(p, "</label>\n");
}

static void an_part_textarea(an_page *p, const char *look, const an_str *label, const an_str *name, const an_str *value, const an_str *placeholder, int64_t rows, bool required, bool disabled, bool has_key) {
  (void)has_key;
  an_part_field(p, "label", look, label);
  const an_str *typed = an_form_typed(name);
  if (typed) value = typed;
  int most = p->field.maxRows < 1 ? 0 : p->field.maxRows > 200 ? 200 : (int)p->field.maxRows;
  an_part_sides(p);
  an_part_format(p, "<textarea class=\"an-input%s\" rows=\"%d\"", most ? " an-grows" : "", (int)(rows < 1 ? 1 : rows > 50 ? 50 : rows));
  if (most) an_part_format(p, " data-an-rows=\"%d\"", most), an_web_now->has_form_part = true;
  an_part_flags(p, name, required, disabled);
  if (placeholder) an_ui_attribute(p, "placeholder", placeholder);
  an_part_put(p, ">\n"); // browsers skip this first new line, and not one of the value
  if (value) an_part_safe(p, value);
  an_part_put(p, "</textarea>");
  an_part_sides_end(p);
  an_part_under(p, name, value);
  an_part_close(p, "</label>\n");
}

#include "pick.h"
#include "form_rows.h"

static void an_part_radio(an_page *p, const char *look, const an_str *label, const an_str *name, const an_list *options, const an_str *value, bool required, bool disabled) {
  char own[24];
  snprintf(own, sizeof own, "an%d", name ? 0 : an_part_id()); // without a name, more than one could be picked
  an_str *group = name ? NULL : an_from_c(own);
  const an_str *typed = an_form_typed(name);
  if (typed) value = typed;
  an_part_field(p, "fieldset", look, label);
  an_part_put(p, "<div class=\"an-options\">");
  for (int64_t i = 0; i < options->len; i++) {
    const an_str *s = an_part_texts(options)[i];
    an_part_put(p, "<label class=\"an-check\"><input class=\"an-checkbox\" type=\"radio\"");
    an_part_flags(p, name ? name : group, required, disabled);
    an_ui_attribute(p, "value", s);
    an_part_put(p, an_part_same(s, value) ? " checked><span>" : "><span>");
    an_part_safe(p, s);
    an_part_put(p, "</span></label>");
  }
  if (group) an_release(group);
  an_part_put(p, "</div>");
  an_part_under(p, name, NULL);
  an_part_close(p, "</fieldset>\n");
}

// Every box has the same name, so the program gets a list with the ones that are checked.
static void an_part_checkboxes(an_page *p, const char *look, const an_str *label, const an_str *name, const an_list *options, const an_list *values, bool disabled) {
  bool back = name && an_form_back() && !an_form_worked(an_form_back());
  an_part_field(p, "fieldset", look, label);
  an_part_put(p, "<div class=\"an-options\">");
  for (int64_t i = 0; i < options->len; i++) {
    const an_str *s = an_part_texts(options)[i];
    bool checked = false;
    if (back) checked = an_form_had(name, s);
    else for (int64_t k = 0; values && k < values->len && !checked; k++) checked = an_part_same(s, an_part_texts(values)[k]);
    an_part_put(p, "<label class=\"an-check\"><input class=\"an-checkbox\" type=\"checkbox\"");
    an_part_flags(p, name, false, disabled);
    an_ui_attribute(p, "value", s);
    an_part_put(p, checked ? " checked=\"\"><span>" : "><span>");
    an_part_safe(p, s);
    an_part_put(p, "</span></label>");
  }
  an_part_put(p, "</div>");
  an_part_under(p, name, NULL);
  an_part_close(p, "</fieldset>\n");
}

// Two dates. With the name `stay`, the program gets stayFrom and stayTo.
static void an_part_dateRange(an_page *p, const char *look, const an_str *label, const an_str *name, const an_str *from, const an_str *to, const an_list *values, const an_str *min, const an_str *max, bool required, bool disabled) {
  an_str *mistake = NULL;
  an_part_field(p, "fieldset", look, label);
  an_part_put(p, "<div class=\"an-range\">");
  for (int i = 0; i < 2; i++) {
    const an_str *value = values ? i < values->len ? an_part_texts(values)[i] : NULL : i ? to : from;
    an_part_format(p, "<label class=\"an-field\"><span class=\"an-label\">%s</span><input class=\"an-input\" type=\"date\"", an_part_word(i ? "To" : "From"));
    if (name) an_part_put(p, " name=\""), an_part_safe(p, name), an_part_put(p, i ? "To\"" : "From\"");
    char full[120];
    snprintf(full, sizeof full, "%.*s%s", name ? (int)(name->len > 100 ? 100 : name->len) : 0, name ? name->data : "", i ? "To" : "From");
    an_str *side = name ? an_from_c(full) : NULL;
    if (side && an_form_typed(side)) value = an_form_typed(side);
    if (side && !mistake) mistake = an_form_mistake(side, p->field.message);
    if (side) an_release(side);
    an_part_flags(p, NULL, required, disabled);
    if (min) an_ui_attribute(p, "min", min);
    if (max) an_ui_attribute(p, "max", max);
    if (value) an_ui_attribute(p, "value", value);
    an_part_put(p, "></label>");
  }
  an_part_put(p, "</div>");
  if (mistake) an_part_put(p, "<span class=\"an-mistake\" role=\"alert\">"), an_part_safe(p, mistake), an_part_put(p, "</span>"), an_release(mistake);
  an_part_under(p, NULL, NULL);
  an_part_close(p, "</fieldset>\n");
}

static void an_part_check(an_page *p, const char *kind, const char *look, const char *input, const an_str *label, const an_str *name, bool checked, bool required, bool disabled) {
  if (name && an_form_back() && !an_form_worked(an_form_back())) checked = an_form_typed(name) != NULL;
  an_part_group(p, "label", kind, look);
  an_part_put(p, input);
  an_part_flags(p, name, required, disabled);
  an_part_put(p, checked ? " checked=\"\"><span>" : "><span>");
  an_part_safe(p, label);
  an_part_put(p, "</span>");
  an_part_under(p, name, NULL);
  an_part_close(p, "</label>\n");
}
static void an_part_checkbox(an_page *p, const char *look, const an_str *label, const an_str *name, bool checked, bool required, bool disabled) {
  an_part_check(p, "an-check", look, "<input class=\"an-checkbox\" type=\"checkbox\"", label, name, checked, required, disabled);
}
static void an_part_switch(an_page *p, const char *look, const an_str *label, const an_str *name, bool checked, bool disabled) {
  an_part_check(p, "an-check an-switch", look, "<input type=\"checkbox\" role=\"switch\"", label, name, checked, false, disabled);
}

// ---------- The page ----------

static void an_part_darkMode(an_page *p, const char *look, const an_str *label) {
  an_ui_start(p, "button", "an-button an-dark", look);
  an_part_put(p, " type=\"button\" aria-label=\"");
  if (label) an_part_safe(p, label);
  else an_part_put(p, an_part_word("Dark mode"));
  an_part_put(p, "\">");
  an_part_icon_svg(p, "moon", "an-moon", NULL);
  an_part_icon_svg(p, "sun", "an-sun", NULL);
  an_part_close(p, "</button>\n");
}

// The language of the page, such as "ur". Then Arabic, Urdu and others go from right to left.
static void an_part_language(an_page *p, const char *look, const an_str *code) {
  (void)look;
  p->style.len = 0;
  if (an_web_now->language_chosen) return; // with setLanguage. What the browser asks for counts less than what the page says
  bool ok = code->len >= 2 && code->len < (int64_t)sizeof an_web_now->language;
  for (int64_t i = 0; i < code->len && ok; i++) ok = (code->data[i] >= 'a' && code->data[i] <= 'z') || (code->data[i] >= 'A' && code->data[i] <= 'Z') || (code->data[i] >= '0' && code->data[i] <= '9') || (code->data[i] == '-' && i);
  if (ok) snprintf(an_web_now->language, sizeof an_web_now->language, "%.*s", (int)code->len, code->data);
  if (ok) an_web_now->translated = an_language_find(an_str_view(code)) + 1; // for t"..."
}

#endif
