// Makes the HTML of screen parts safe, and answers mistakes in the calls of browser.js. parts.h has the parts themselves.
//
// All functions borrow the texts they get: the caller still releases them. When memory runs out,
// nothing more is written, and `failed` is set.
#ifndef AN_SCREEN_H
#define AN_SCREEN_H
#ifndef AN_HTTP_H // already there when the compiler joins the files into one
#include "http.h"
#endif
#ifndef AN_STYLE_H
#include "style.h"
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Making values safe ----------

static void an_page_put(an_bytes *g, const char *s) { an_grow_add(g, s, (int64_t)strlen(s)); }

// For text between tags, and for attributes in quotes.
static void an_page_safe(an_bytes *g, const char *s, int64_t len) {
  int64_t from = 0;
  for (int64_t i = 0; i < len;) {
    if ((s[i] >= '?' && s[i] < 0x7F) || s[i] == ' ' || (s[i] >= '(' && s[i] < '<')) { // most letters
      i++;
      continue;
    }
    const char *code = NULL;
    int size = an_utf8_size(s + i, len - i);
    if (!size) size = 1, code = "\xEF\xBF\xBD"; // not a character
    else if (size == 1) switch (s[i]) {
      case '&': code = "&amp;"; break;
      case '<': code = "&lt;"; break;
      case '>': code = "&gt;"; break;
      case '"': code = "&quot;"; break;
      case '\'': code = "&#39;"; break;
      case '\r': code = "&#13;"; break; // browsers would turn it into \n
      case 0: code = "\xEF\xBF\xBD"; break;
      default: break;
    }
    if (code) {
      an_grow_add(g, s + from, i - from);
      an_page_put(g, code);
      from = i + size;
    }
    i += size;
  }
  an_grow_add(g, s + from, len - from);
}

// ---------- A page ----------

// What only some fields and forms have. The program sets it before the part, and the part clears it.
typedef struct {
  const an_str *message, *hint, *before, *after, *placeholder, *done, *valueText;
  const an_str *rules_; // attributes that the compiler wrote, see src/form_check.h
  bool readOnly, showCount, clear, show, search, many, add, packed_;
  int64_t maxRows;
  const an_list *values;
} an_more;

typedef struct {
  an_bytes body;
  an_bytes style; // for the next part
  an_bytes more;  // the same: `attributes:`
  an_bytes look;  // the classes of the next part, with `class:`
  bool styled;
  bool own_size;  // the next picture gets its size from a look or a class
  const an_str *from;   // the same, for a picture: the folder of the file
  const an_map *sizes;  // the same: a width and an address for each size
  an_more field;
  void *rows;     // an_rows_part: the `rows` that are written now
} an_page;

// ---------- Style values that are not known until now ----------
// Call these before the part that they belong to. A value that is not possible is left out.

static void an_ui_css(an_page *p, const char *css) {
  if (!*css) return;
  if (p->style.len) an_page_put(&p->style, ";");
  an_page_put(&p->style, css);
}

static void an_ui_number(an_page *p, const char *word, double n) {
  char css[AN_STYLE_ROOM];
  const an_style_word *w = an_style_find(word);
  if (w && an_style_number(css, w, n)) an_ui_css(p, css);
}

static void an_ui_text(an_page *p, const char *word, const char *value, int64_t len) {
  char css[AN_STYLE_ROOM];
  const an_style_word *w = an_style_find(word);
  if (w && an_style_text(css, w, value, len)) an_ui_css(p, css);
}
static void an_ui_word(an_page *p, const char *word, const an_str *value) { an_ui_text(p, word, value->data, value->len); }
static void an_ui_flag(an_page *p, const char *word, bool on) { an_ui_text(p, word, on ? "true" : "false", on ? 4 : 5); }

// ---------- The screen parts ----------
// `look` is the classes that the compiler made for `style:` and for fixed values such as `gap: 2`,
// or NULL. It never comes from a visitor, but it is made safe anyway.

static void an_ui_attribute(an_page *p, const char *name, const an_str *value) {
  an_page_put(&p->body, " ");
  an_page_put(&p->body, name);
  an_page_put(&p->body, "=\"");
  an_page_safe(&p->body, value->data, value->len);
  an_page_put(&p->body, "\"");
}

// class: active ? "tab active" : "tab"
static const char *an_ui_look(an_page *p, const char *look, const an_str *more) {
  if (!more->len) return look;
  if (look != p->look.data || !look) {
    p->look.len = 0;
    if (look) an_page_put(&p->look, look);
  } else p->look.len--; // more than one: after the ones before
  if (p->look.len) an_page_put(&p->look, " ");
  for (int64_t i = 0; i < more->len; i++)
    if (more->data[i]) an_page_put(&p->look, (char[]){more->data[i], 0});
  an_grow_add(&p->look, "", 1);
  return p->look.failed ? NULL : p->look.data;
}

// Only names that cannot run code or break the part. browser.js has the same list.
static bool an_ui_attribute_ok(const an_str *name) {
  static const char *const list[] = {"title", "role", "lang", "dir", "tabindex", "translate", "hidden", "inputmode", "autocomplete", "enterkeyhint", "spellcheck"};
  for (size_t i = 0; i < sizeof list / sizeof *list; i++)
    if ((int64_t)strlen(list[i]) == name->len && !memcmp(list[i], name->data, (size_t)name->len)) return true;
  if (name->len < 6 || (memcmp(name->data, "data-", 5) && memcmp(name->data, "aria-", 5))) return false;
  for (int64_t i = 5; i < name->len; i++) {
    char c = name->data[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return true;
}

// attributes: {"aria-current": active ? "page" : ""}. An empty value leaves it out.
static void an_ui_attributes(an_page *p, const an_map *all) {
  for (int64_t i = 0; i < all->used; i++) {
    if (!all->hashes[i]) continue;
    const an_str *name = all->keys[i].s, *value = ((an_str *const *)(const void *)all->values)[i];
    if (!value->len || !an_ui_attribute_ok(name)) continue;
    an_page_put(&p->more, " ");
    an_page_safe(&p->more, name->data, name->len);
    an_page_put(&p->more, "=\"");
    an_page_safe(&p->more, value->data, value->len);
    an_page_put(&p->more, "\"");
  }
}

static void an_ui_start(an_page *p, const char *tag, const char *kind, const char *look) {
  an_bytes *b = &p->body;
  an_page_put(b, "<");
  an_page_put(b, tag);
  an_page_put(b, " class=\"");
  an_page_put(b, kind);
  if (look && *look) {
    an_page_put(b, " ");
    an_page_safe(b, look, (int64_t)strlen(look));
  }
  an_page_put(b, "\"");
  if (p->more.len) {
    an_grow_add(b, p->more.data, p->more.len);
    p->more.len = 0;
  }
  if (p->style.len) {
    an_page_put(b, " style=\"");
    an_page_safe(b, p->style.data, p->style.len);
    an_page_put(b, "\"");
    p->style.len = 0;
    p->styled = true;
  }
}

static void an_ui_whole(an_page *p, const char *tag, const char *kind, const char *look, const an_str *text) {
  an_ui_start(p, tag, kind, look);
  an_page_put(&p->body, ">");
  an_page_safe(&p->body, text->data, text->len);
  an_page_put(&p->body, "</");
  an_page_put(&p->body, tag);
  an_page_put(&p->body, ">");
}

// ---------- Calls from browser.js to a `server fn` ----------
// POST /_an/call/<name>, with a JSON object that has one field for each input.
// Answer: {"ok":value} or {"fail":{"kind":"public","message":"..."}}.

typedef enum { AN_FAIL_PUBLIC, AN_FAIL_BAD_INPUT, AN_FAIL_SIGNED_OUT, AN_FAIL_NOT_ALLOWED, AN_FAIL_SERVER, AN_FAIL_OLD_PAGE } an_fail_kind;

// `message` is only used for AN_FAIL_PUBLIC. For the others the visitor sees a fixed text.
static void an_call_fail(an_http_response *r, an_fail_kind kind, const an_str *message) {
  static const struct { int status; const char *kind, *message; } all[] = {
      {422, "public", "Something went wrong"},
      {400, "badInput", "The server did not accept this"},
      {401, "signedOut", "Please sign in first"},
      {403, "notAllowed", "You are not allowed to do this"},
      {500, "server", "Something went wrong"},
      {409, "oldPage", "This website has changed. Please load the page again"}};
  an_json_out o = {0};
  const char *reason, *text = all[kind].message;
  an_json_open(&o, '{');
  an_json_put_name(&o, "fail", 4);
  an_json_open(&o, '{');
  an_json_put_name(&o, "kind", 4);
  an_json_before(&o);
  an_json_quoted(&o, all[kind].kind, (int64_t)strlen(all[kind].kind));
  an_json_put_name(&o, "message", 7);
  if (kind == AN_FAIL_PUBLIC && message && an_utf8_ok(message->data, message->len)) an_json_put_text(&o, message);
  else an_json_before(&o), an_json_quoted(&o, text, (int64_t)strlen(text));
  an_json_close(&o, '}');
  an_json_close(&o, '}');
  an_str *body = an_json_done(&o, &reason);
  if (body) {
    an_http_send(r, all[kind].status, "application/json; charset=utf-8", (an_view){body->data, body->len});
    an_release(body);
  } else an_http_send(r, 500, "application/json; charset=utf-8", an_view_of("{\"fail\":{\"kind\":\"server\",\"message\":\"Something went wrong\"}}"));
}

#pragma GCC diagnostic pop
#endif
