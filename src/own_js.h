// Own JavaScript in a program: script(js"..."), and <script> or onclick="..." in html"...". For app.start(ownJavaScript: false)
// and for `asaan check --web`. Included by check.c and web_check.c.
#ifndef AN_OWN_JS_H
#define AN_OWN_JS_H
#include <ctype.h>

// The code itself, or NULL when this is not JavaScript.
static const char *own_js(const Node *n) {
  Buf b = {0};
  if (n->kind == N_CALL && n->builtin == B_SCRIPT && n->arg_count) {
    const Node *code = n->args[0].value;
    if (code->kind != N_CODE) return "";
    for (int i = 0; i < code->item_count; i++) buf_text(&b, code->items[i]->kind == N_TEXT ? code->items[i]->name : "x");
    return b.len ? b.data : "";
  }
  if (n->kind != N_HTML) return NULL;
  for (int i = 0; i < n->item_count; i++) buf_text(&b, n->items[i]->kind == N_TEXT ? n->items[i]->name : "x");
  const char *all = b.len ? b.data : "";
  bool in_tag = false;
  char quote = 0;
  for (const char *s = all; *s; s++) {
    if (!in_tag) {
      if (*s != '<') continue;
      if (!strncasecmp(s, "<script", 7)) {
        const char *end = strchr(s, '>');
        const Buf tag = {.data = (char *)s, .len = end ? (size_t)(end - s) : strlen(s)};
        if (!strstr(text_format("%.*s", (int)tag.len, tag.data), "ld+json")) return s; // data for Google is no code
      }
      in_tag = isalpha((unsigned char)s[1]) != 0;
    } else if (quote) {
      if (*s == quote) quote = 0;
      else if (!strncasecmp(s, "javascript:", 11) && s[-1] == quote) return s;
    } else if (*s == '"' || *s == '\'') quote = *s;
    else if (*s == '>') in_tag = false;
    else if (isspace((unsigned char)*s) && !strncasecmp(s + 1, "on", 2)) {
      const char *end = s + 3;
      while (isalpha((unsigned char)*end)) end++;
      if (end > s + 3 && *end == '=') return s + 1;
    }
  }
  return NULL;
}

// What to write in place of it. The first one that fits.
static const char *asaan_for_js(const char *js) {
  static const char *const all[][2] = {
    {"new WebSocket", "let chat = connect(\"/chat\", onMessage: (text) => messages.add(text))"}, {"fetch(", "a `server fn`, and call it in an event: await save(name)"},
    {"clipboard", "copy(text)"}, {"window.print", "printPage()"}, {"navigator.share", "share(text)"}, {"geolocation", "await phone.place()"}, {"Notification", "notify(\"Tea is ready\")"},
    {"speechSynthesis", "speak(text)"}, {"new Audio", "sound.play(\"/done.mp3\")"}, {"history.back", "goBack()"}, {"localStorage", "saved state name = \"\""},
    {"IntersectionObserver", "box(onSeen: () => more())"}, {"setInterval", "timer 1000 { }"}, {"setTimeout", "await sleep(1000), or in an input: onChange: search, wait: 300"},
    {"beforeunload", "form(save, askToLeave: true)"}, {"pagehide", "onLeavePage { }"}, {"matchMedia", "window.isDark or window.width"}, {"innerWidth", "window.width"}, {"onLine", "window.isOnline"},
    {"dragstart", "column(onReorder: move), or: box(draggable: id, onDrop: move)"}, {"mousemove", "box(onMove: (x, y) => ...)"}, {"keydown", "shortcut \"Ctrl+S\" { }, or: input(..., onKey: (key) => ...)"}, {"onkey", "input(..., onKey: (key) => ...)"},
    {".focus(", "input(..., as: search), and then: search.focus()"}, {"scrollIntoView", "box(as: end), and then: end.scrollTo()"}, {"alert(", "toast(\"Saved\")"}, {"location", "goTo(\"/shop\")"},
    {"onsubmit", "form(save) { }, with a `server fn save`"}, {"submit", "form(save) { }, with a `server fn save`"}, {"onclick", "button(\"Add\", onClick: () => { count += 1 })"}, {"click", "button(\"Add\", onClick: () => { count += 1 })"},
    {"createElement", "a `state` with a list, and: for item in items { text(item) }"}, {"innerHTML", "a `state`, and show it with: text(name)"}, {"textContent", "a `state`, and show it with: text(name)"}, {"classList", "a `state`, and: style: if open { Open } else { Closed }"},
    {"console.log", "print(name), in an event"},
  };
  for (size_t i = 0; i < sizeof all / sizeof *all; i++) if (strstr(js, all[i][0])) return all[i][1];
  return NULL;
}
#endif
