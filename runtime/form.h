// form(save): a form that goes to a `server fn`. A part of server.h.
// Without JavaScript the browser sends it like every form, and comes back to the same page. form.js sends it with the header
// x-an-form, and gets JSON: {"go": "/thanks"}, {"ok": true}, or {"error": "...", "fields": {"email": "..."}}.

static void an_flash_send(an_web_call *c);
static void an_web_send_go_to(an_web_call *c, an_http_response *out);

static bool an_form_has_js(const an_web_call *c, an_view *how) { return an_http_header(c->request, "x-an-form", how); }

#include "form_list.h"

static void an_form_check(an_web_call *c) {
  if (!c->has_form) { an_web_refuse(c, 400, "Send a form"); return; }
  for (int i = 0; i < c->form.count; i++) { // a browser sends every new line as two letters, and then the text would be too long
    an_str *s = c->form.items[i].value;
    int64_t n = 0;
    for (int64_t k = 0; k < s->len; k++) if (s->data[k] != '\r' || k + 1 == s->len || s->data[k + 1] != '\n') s->data[n++] = s->data[k];
    s->len = n;
  }
  an_form_rows(c);
}

// It worked. Then the next page comes, or the page of the form again.
static void an_form_answer(an_web_call *c, an_http_response *out) {
  an_view how, page = an_view_of("/");
  unsigned char random[16];
  bool js = an_form_has_js(c, &how), stays = js && an_view_is(how, "live");
  if (!c->go_to && !stays && an_random(random, sizeof random)) {
    bool wants = c->wants_page;
    c->wants_page = true;
    if (an_web_form_page(c, &page)) {
      an_web_form_note *n = an_web_note_new(random);
      an_owner *visit = an_owner_use(NULL);
      an_http_pairs_add(&n->sent, an_from_c("-form"), an_from_c(c->route->path));
      an_http_pairs_add(&n->sent, an_from_c("-done"), an_from_c("yes"));
      an_owner_use(visit);
      an_web_note_done(c, n, "asaan_form");
    } else page = an_view_of("/");
    c->wants_page = wants;
  }
  if (!js) {
    if (c->go_to) an_web_send_go_to(c, out); else an_http_go_to(out, page);
    return;
  }
  an_json_out o = {0};
  const char *reason;
  an_json_open(&o, '{');
  if (c->go_to) an_flash_send(c), an_json_put_name(&o, "go", 2), an_json_put_text(&o, c->go_to);
  else an_json_put_name(&o, "ok", 2), an_json_put_bool(&o, true);
  an_json_close(&o, '}');
  an_str *json = an_json_done(&o, &reason);
  if (json) an_http_send(out, 200, "application/json; charset=utf-8", an_str_view(json)), an_release(json);
}

// ---------- What is wrong, in the language of the page ----------

// Gives NULL when this text is not from our rules, but from the program.
static an_str *an_form_words(const an_web_call *c, const an_str *text) {
  static const struct { const char *start, *end, *ur, *ar; } all[] = {
    {"This is missing", "", "یہ لکھنا ضروری ہے", "هذا الحقل مطلوب"},
    {"This must have at least ", " letters", "کم از کم %s حروف لکھیں", "اكتب %s أحرف على الأقل"},
    {"This must have at least ", " letter", "کم از کم %s حرف لکھیں", "اكتب %s حرف على الأقل"},
    {"This must have at most ", " letters", "زیادہ سے زیادہ %s حروف لکھیں", "اكتب %s أحرف على الأكثر"},
    {"This must have at most ", " letter", "زیادہ سے زیادہ %s حرف لکھیں", "اكتب %s حرف على الأكثر"},
    {"This must have at least ", " items", "کم از کم %s چنیں", "اختر %s على الأقل"},
    {"This must have at least ", " item", "کم از کم %s چنیں", "اختر %s على الأقل"},
    {"This must have at most ", " items", "زیادہ سے زیادہ %s چنیں", "اختر %s على الأكثر"},
    {"This must have at most ", " item", "زیادہ سے زیادہ %s چنیں", "اختر %s على الأكثر"},
    {"This must be at least ", "", "یہ کم از کم %s ہونا چاہیے", "يجب ألا يقل عن %s"},
    {"This must be at most ", "", "یہ زیادہ سے زیادہ %s ہونا چاہیے", "يجب ألا يزيد عن %s"},
    {"This must be an email address, such as ", "", "درست ای میل لکھیں، جیسے %s", "اكتب بريدًا إلكترونيًا صحيحًا مثل %s"},
    {"This must be a whole number", "", "پورا عدد لکھیں", "اكتب عددًا صحيحًا"},
    {"This must be a number", "", "عدد لکھیں", "اكتب رقمًا"},
    {"This must be a date such as ", "", "درست تاریخ لکھیں، جیسے %s", "اكتب تاريخًا صحيحًا مثل %s"},
    {"This must be one of: ", "", "ان میں سے ایک چنیں: %s", "اختر واحدًا من: %s"},
    {"This must be one of these files: ", "", "یہ فائل ان میں سے ایک ہو: %s", "يجب أن يكون الملف من نوع: %s"},
    {"This must have exactly ", " letters", "پورے %s حروف لکھیں", "اكتب %s أحرف بالضبط"},
    {"This must have exactly ", " letter", "پورا %s حرف لکھیں", "اكتب %s حرف بالضبط"},
    {"This must have exactly ", " items", "پورے %s چنیں", "اختر %s بالضبط"},
    {"This must go in steps of ", "", "یہ %s کے قدموں میں ہو", "يجب أن يكون بخطوات من %s"},
    {"This must be an address such as ", "", "درست پتہ لکھیں، جیسے %s", "اكتب عنوانًا صحيحًا مثل %s"},
    {"This can only have letters", "", "صرف حروف لکھیں", "اكتب أحرفًا فقط"},
    {"This can only have the digits 0 to 9", "", "صرف ہندسے لکھیں", "اكتب أرقامًا فقط"},
    {"This must be a phone number such as ", "", "درست فون نمبر لکھیں، جیسے %s", "اكتب رقم هاتف صحيحًا مثل %s"},
    {"This must look like ", "", "یہ ایسا ہو: %s", "يجب أن يكون مثل %s"},
    {"This must be a time such as ", "", "درست وقت لکھیں، جیسے %s", "اكتب وقتًا صحيحًا مثل %s"},
    {"This must be the same as \"", "\"", "دونوں ایک جیسے نہیں ہیں", "القيمتان غير متطابقتين"},
    {"This must be true or false", "", "ہاں یا نہیں چنیں", "اختر نعم أو لا"},
  };
  an_view given;
  char language[3] = "";
  if (c->by_form && an_http_header(c->request, "x-an-language", &given) && given.len >= 2) memcpy(language, given.data, 2);
  else memcpy(language, c->language, 2);
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) {
    int64_t start = (int64_t)strlen(all[i].start), end = (int64_t)strlen(all[i].end), len = text->len - start - end;
    if (len < 0 || memcmp(text->data, all[i].start, (size_t)start) || memcmp(text->data + start + len, all[i].end, (size_t)end)) continue;
    if (len && !strstr(all[i].ur, "%s") && !*all[i].end) continue;
    const char *say = !strcmp(language, "ur") ? all[i].ur : !strcmp(language, "ar") ? all[i].ar : NULL, *hole = say ? strstr(say, "%s") : NULL;
    an_buf b = {0};
    if (!say) an_put(&b, text->data, text->len);
    else if (!hole) an_put_c(&b, say);
    else an_put(&b, say, hole - say), an_put(&b, text->data + start, len), an_put_c(&b, hole + 2);
    return an_buf_text(&b);
  }
  return NULL;
}

// ---------- While a page is written ----------

static const an_web_form_note *an_web_note_now(void);
static an_str *an_web_note_text(const an_http_pairs *p, const an_str *name);

// What came back for the form that is being written now, or NULL.
static const an_web_form_note *an_form_back(void) {
  an_web_call *c = an_web_now;
  if (!c->form_now[0] || !c->route || c->route->fixed) return NULL;
  const an_web_form_note *n = an_web_note_now();
  for (int i = 0; i < n->sent.count; i++)
    if (an_is_name(n->sent.items[i].name, "-form")) return an_is_name(n->sent.items[i].value, c->form_now) ? n : NULL;
  return NULL;
}

static bool an_form_worked(const an_web_form_note *n) {
  for (int i = 0; i < n->sent.count; i++) if (an_is_name(n->sent.items[i].name, "-done")) return true;
  return false;
}

// What was typed in this field before the mistake. NULL: nothing came back for it.
static const an_str *an_form_typed(const an_str *name) {
  const an_web_form_note *n = name ? an_form_back() : NULL;
  for (int i = 0; n && i < n->sent.count; i++) if (an_same(n->sent.items[i].name, name)) return n->sent.items[i].value;
  return NULL;
}

static bool an_form_had(const an_str *name, const an_str *value) { // one of many boxes
  const an_web_form_note *n = name ? an_form_back() : NULL;
  for (int i = 0; n && i < n->sent.count; i++) if (an_same(n->sent.items[i].name, name) && an_same(n->sent.items[i].value, value)) return true;
  return false;
}

// What is wrong with this field, in the language of the page. NULL: nothing. name NULL: with the whole form.
static an_str *an_form_mistake(const an_str *name, const an_str *own) {
  const an_web_form_note *n = an_form_back();
  an_str *text = n ? an_web_note_text(&n->mistakes, name) : NULL;
  if (!text) return NULL;
  an_str *say = an_form_words(an_web_now, text);
  if (!say) return text;
  an_release(text);
  if (!own) return say;
  an_release(say);
  return an_keep((an_str *)own);
}
