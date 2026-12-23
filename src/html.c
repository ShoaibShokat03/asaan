// Follows HTML well enough to know where a value goes. When unsure, it refuses.
#include "html.h"
#include <string.h>

enum { TEXT, OPENED, TAG_NAME, IN_TAG, ATTRIBUTE, AFTER_ATTRIBUTE, BEFORE_VALUE, IN_DOUBLE, IN_SINGLE, IN_PLAIN, AFTER_WHOLE, MARKUP, COMMENT, CODE };

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }
static bool is_letter(char c) { return lower(c) >= 'a' && lower(c) <= 'z'; }
static bool is_space(char c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\f'; }

static bool one_of(const char *word, const char *const *list) {
  for (; *list; list++)
    if (!strcmp(word, *list)) return true;
  return false;
}

static void add(char *word, int *len, int room, char c) {
  if (*len < room - 1) word[(*len)++] = lower(c), word[*len] = 0;
}

static void start_attribute(Html *h, char c) {
  h->state = ATTRIBUTE;
  h->attribute_len = 0;
  add(h->attribute, &h->attribute_len, sizeof h->attribute, c);
}

static void end_tag(Html *h) {
  // Inside these, the browser does not read normal HTML.
  static const char *const code[] = {"script", "style", "iframe", "noscript", "xmp", "noembed", "noframes", "plaintext", "template", "svg", "math", NULL};
  h->state = !h->closing && one_of(h->tag, code) ? CODE : TEXT;
  h->ending_at = 0;
}

static void blocked(Html *h, const char *problem, const char *help) {
  if (!h->problem) h->problem = problem, h->help = help;
}

// Pages only run what comes from a file, so that nothing a visitor writes can ever run.
static void check_attribute(Html *h) {
  if (h->attribute[0] == 'o' && h->attribute[1] == 'n' && h->attribute[2])
    blocked(h, "Code cannot be written inside a tag, such as onclick=\"...\"", "Give the tag an id, and write after it: <script>document.getElementById('add').onclick = () => { ... }</script>");
  else if (!strcmp(h->attribute, "src")) h->has_src = true;
}

static bool is_script(const Html *h) {
  return !strcmp(h->tag, "script") && !h->has_src && (!h->type_len || !strcmp(h->type, "module") || strstr(h->type, "javascript") || strstr(h->type, "ecmascript"));
}

static bool is_blank(const char *s) {
  while (is_space(*s)) s++;
  return !*s;
}

// <script>code</script> becomes <script src="/_an/hash.js"></script>, and a style becomes a <link>.
static void move_code(Html *h) {
  bool script = is_script(h), style = !strcmp(h->tag, "style");
  if (h->code_at < 0) return;
  char *start = h->out.data + h->code_at;
  const char *code = text_copy(start, (size_t)(h->code_end - h->code_at));
  if (!script && !style) {
    if (!strcmp(h->type, "importmap")) blocked(h, "An import map does not work inside a page", "Use the whole address in each import.");
    if (!strcmp(h->tag, "svg") || !strcmp(h->tag, "math"))
      if (strstr(code, " style=") || strstr(code, "<style") || strstr(code, "<script") || strstr(code, " onclick=") || strstr(code, " onload="))
        blocked(h, "Styles and code inside <svg> do not work on a page", "Save the picture as a file in the folder `public`, and use: <img src='/picture.svg' alt='...'>. Or use attributes such as fill='red'.");
    return;
  }
  if (is_blank(code)) return;
  const char *file = add_code_file(code, script ? "js" : "css");
  if (script) {
    h->out.len = (size_t)h->code_at - 1; // before the >
    buf_format(&h->out, " src=\"/_an/%s\"></script>", file);
  } else if (h->tag_at < 0) {
    blocked(h, "A value cannot be used in the tag <style>", "Use: stylesheet(css\"...\"), where {{color}} is a value.");
  } else {
    int from = h->tag_at + 6; // after <style
    const char *attributes = text_copy(h->out.data + from, (size_t)(h->code_at - 1 - from));
    h->out.len = (size_t)h->tag_at;
    buf_format(&h->out, "<link rel=\"stylesheet\" href=\"/_an/%s\"%s>", file, attributes);
  }
}

// style="color: red" becomes data-an-style="hash", with a rule in a file. `end` is after the value.
static void move_style(Html *h, char last) {
  const char *value = text_copy(h->out.data + h->value_at, h->out.len - 1 - (size_t)h->value_at);
  static const char *const names[][2] = {{"&quot;", "\""}, {"&#39;", "'"}, {"&apos;", "'"}, {"&amp;", "&"}};
  Buf css = {0};
  for (const char *p = value; *p;) {
    size_t i = 0;
    while (i < 4 && strncmp(p, names[i][0], strlen(names[i][0]))) i++;
    if (i < 4) buf_text(&css, names[i][1]), p += strlen(names[i][0]);
    else buf_add(&css, p++, 1);
  }
  h->out.len = (size_t)h->attribute_at;
  if (css.len && strpbrk(css.data, "{}<")) blocked(h, "This `style` attribute is not correct css", NULL);
  else if (css.len) buf_format(&h->out, "data-an-style=\"%s\"", add_style(css.data));
  if (h->state != IN_TAG || is_space(last)) buf_add(&h->out, &last, 1);
}

static void read(Html *h, char c) {
  switch (h->state) {
    case TEXT: if (c == '<') h->state = OPENED; break;
    case OPENED:
      h->closing = c == '/';
      h->refresh = h->content_value = false;
      h->tag_len = h->tag[0] = h->type_len = h->type[0] = 0;
      h->has_src = false;
      if (c == '/') h->state = TAG_NAME;
      else if (c == '!' || c == '?') h->state = MARKUP, h->ending_at = 0;
      else if (is_letter(c)) h->state = TAG_NAME, add(h->tag, &h->tag_len, sizeof h->tag, c);
      else if (c != '<') h->state = TEXT;
      break;
    case TAG_NAME:
      if (c == '>') end_tag(h);
      else if (is_space(c) || c == '/') h->state = IN_TAG;
      else add(h->tag, &h->tag_len, sizeof h->tag, c);
      break;
    case IN_TAG:
      if (c == '>') end_tag(h);
      else if (!is_space(c) && c != '/') start_attribute(h, c);
      break;
    case ATTRIBUTE:
    case AFTER_ATTRIBUTE:
      if (c == '>') end_tag(h);
      else if (c == '=') {
        h->state = BEFORE_VALUE;
        check_attribute(h);
        if (!strcmp(h->attribute, "http-equiv")) h->refresh = true, h->mixed |= h->content_value;
      } else if (c == '/') h->state = IN_TAG;
      else if (is_space(c)) h->state = AFTER_ATTRIBUTE;
      else if (h->state == AFTER_ATTRIBUTE) start_attribute(h, c);
      else add(h->attribute, &h->attribute_len, sizeof h->attribute, c);
      break;
    case BEFORE_VALUE:
      if (is_space(c)) break;
      h->any = h->in_query = false;
      if (c == '>') end_tag(h);
      else h->state = c == '"' ? IN_DOUBLE : c == '\'' ? IN_SINGLE : IN_PLAIN;
      if (h->state == IN_PLAIN && !strcmp(h->attribute, "type")) add(h->type, &h->type_len, sizeof h->type, c);
      break;
    case IN_DOUBLE:
    case IN_SINGLE:
      if (c == (h->state == IN_DOUBLE ? '"' : '\'')) h->state = IN_TAG;
      else h->any = true;
      if (h->state != IN_TAG && !strcmp(h->attribute, "type")) add(h->type, &h->type_len, sizeof h->type, c);
      if (c == '?' || c == '#') h->in_query = true;
      break;
    case IN_PLAIN:
      if (c == '>') end_tag(h);
      else if (is_space(c)) h->state = IN_TAG;
      else if (!strcmp(h->attribute, "type")) add(h->type, &h->type_len, sizeof h->type, c);
      break;
    case AFTER_WHOLE: // class={name}
      if (c == '>') end_tag(h);
      else if (is_space(c) || c == '/') h->state = IN_TAG;
      else blocked(h, "A value without quotes must be the whole attribute", "Write it like: <a class=\"note {kind}\">"), h->state = IN_PLAIN;
      break;
    case MARKUP: // <!doctype html> or the start of <!--
      if (h->ending_at < 2 && c == '-') { if (++h->ending_at == 2) h->state = COMMENT, h->ending_at = 0; }
      else if (c == '>') h->state = TEXT;
      else h->ending_at = 2;
      break;
    case COMMENT:
      if (c == '>' && h->ending_at >= 2) h->state = TEXT;
      else h->ending_at = c == '-' ? h->ending_at + 1 : 0;
      break;
    case CODE: { // until the tag with the same name closes
      int n = h->tag_len, at = h->ending_at;
      char want = at == 0 ? '<' : at == 1 ? '/' : at < n + 2 ? h->tag[at - 2] : 0;
      if (at == n + 2 && (is_space(c) || c == '/' || c == '>')) {
        h->closing = true;
        h->state = c == '>' ? TEXT : IN_TAG;
      } else if (at < n + 2 && lower(c) == want) h->ending_at++;
      else h->ending_at = c == '<';
      break;
    }
  }
}

const char *html_read(Html *h, const char *text) {
  h->out = (Buf){0};
  h->tag_at = h->code_at = h->attribute_at = h->value_at = -1;
  for (; *text; text++) {
    int before = h->state, at = (int)h->out.len;
    read(h, *text);
    buf_add(&h->out, text, 1);
    int now = h->state;
    if (now == before) continue;
    if (now == OPENED) h->tag_at = at;
    if (now == ATTRIBUTE) h->attribute_at = at;
    if (before == BEFORE_VALUE) h->value_at = now == IN_PLAIN ? at : at + 1;
    if (now == CODE) h->code_at = at + 1;
    if (before == CODE) h->code_end = at - h->tag_len - 2; // before </script
    if (h->closing && now == TEXT && h->code_at >= 0) move_code(h), h->code_at = -1;
    if ((before == IN_DOUBLE || before == IN_SINGLE || before == IN_PLAIN) && !strcmp(h->attribute, "style") && !h->problem && h->value_at >= 0 && h->attribute_at >= 0) {
      move_style(h, *text);
      if (now == CODE) h->code_at = (int)h->out.len;
    }
  }
  return h->out.data ? h->out.data : "";
}

// Here true and false are words. Everywhere else, true is only the name of the attribute.
static bool has_words(const char *a) {
  static const char *const words[] = {"contenteditable", "draggable", "spellcheck", "value", "content", NULL};
  return !strncmp(a, "aria-", 5) || !strncmp(a, "data-", 5) || one_of(a, words);
}

char html_place(Html *h, const char **problem, const char **help) {
  static const char *const addresses[] = {"href", "src", "action", "formaction", "poster", "cite", "background", NULL};
  static const char *const refused[] = {"style", "srcdoc", "srcset", "http-equiv", "ping", "data", "manifest", "xlink:href", "is", "sandbox", NULL};
  static const char *const powerful[] = {"script", "iframe", "object", "embed", "base", "link", "frame", "portal", "use", NULL};
  switch (h->state) {
    case TEXT: return 't';
    case BEFORE_VALUE:
    case IN_DOUBLE:
    case IN_SINGLE: {
      const char *a = h->attribute;
      bool whole = h->state == BEFORE_VALUE;
      if (whole) h->state = AFTER_WHOLE, h->any = false;
      if ((a[0] == 'o' && a[1] == 'n') || one_of(a, refused)) {
        *problem = "A value cannot be used in this attribute, because it could run harmful code";
        *help = "Write this attribute without a value inside { }.";
        return 0;
      }
      if (one_of(a, addresses)) {
        if (one_of(h->tag, powerful)) {
          *problem = "A value cannot choose what this tag loads";
          *help = "Write the whole address in the html.";
          return 0;
        }
        bool first = !h->any;
        h->any = true;
        return whole ? 'U' : first ? 'u' : 'p';
      }
      if (!strcmp(h->tag, "meta") && !strcmp(a, "content")) {
        // <meta http-equiv="refresh" content="..."> can send the visitor anywhere.
        h->content_value = true;
        if (h->refresh) {
          *problem = "A value cannot be used in this tag";
          *help = "Use goTo(...) to send the visitor to another page.";
          return 0;
        }
      }
      h->any = true;
      return !whole ? 'a' : has_words(a) ? 'W' : 'A';
    }
    case AFTER_WHOLE:
    case IN_PLAIN:
      *problem = "A value in an attribute needs quotes around it";
      *help = "Write it like: <a href='/notes/{id}'>, or use only the value: <a href={address}>";
      return 0;
    case CODE:
      *problem = "A value cannot be used inside this tag, because it could run harmful code";
      *help = "Use script(js\"let a = {{name}}\"), or put it in an attribute such as data-name=\"{name}\".";
      return 0;
    case COMMENT:
    case MARKUP:
      *problem = "A value cannot be used inside a comment";
      *help = "Remove the value or the comment.";
      return 0;
    default:
      *problem = "A value cannot be the name of a tag or attribute";
      *help = "Values can go between tags, or inside the quotes of an attribute.";
      return 0;
  }
}

bool html_done(Html *h, const char **problem, const char **help) {
  if (h->problem) {
    *problem = h->problem;
    *help = h->help;
    return false;
  }
  if (h->mixed) {
    *problem = "A value cannot be used in a <meta http-equiv> tag";
    return false;
  }
  if (h->state != TEXT) {
    *problem = h->state == CODE ? "A tag such as <script> or <style> is not closed" : h->state == COMMENT ? "A comment is not closed" : "A tag or quote is not closed in this html";
    return false;
  }
  return true;
}
