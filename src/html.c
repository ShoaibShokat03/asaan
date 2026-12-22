// Follows HTML well enough to know where a value goes. When unsure, it refuses.
#include "html.h"
#include <string.h>

enum { TEXT, OPENED, TAG_NAME, IN_TAG, ATTRIBUTE, AFTER_ATTRIBUTE, BEFORE_VALUE, IN_DOUBLE, IN_SINGLE, IN_PLAIN, MARKUP, COMMENT, CODE };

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

static void read(Html *h, char c) {
  switch (h->state) {
    case TEXT: if (c == '<') h->state = OPENED; break;
    case OPENED:
      h->closing = c == '/';
      h->refresh = h->content_value = false;
      h->tag_len = h->tag[0] = 0;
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
      break;
    case IN_DOUBLE:
    case IN_SINGLE:
      if (c == (h->state == IN_DOUBLE ? '"' : '\'')) h->state = IN_TAG;
      else h->any = true;
      if (c == '?' || c == '#') h->in_query = true;
      break;
    case IN_PLAIN:
      if (c == '>') end_tag(h);
      else if (is_space(c)) h->state = IN_TAG;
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

void html_read(Html *h, const char *text) {
  while (*text) read(h, *text++);
}

char html_place(Html *h, const char **problem, const char **help) {
  static const char *const addresses[] = {"href", "src", "action", "formaction", "poster", "cite", "background", NULL};
  static const char *const refused[] = {"style", "srcdoc", "srcset", "http-equiv", "ping", "data", "manifest", "xlink:href", "is", "sandbox", NULL};
  static const char *const powerful[] = {"script", "iframe", "object", "embed", "base", "link", "frame", "portal", "use", NULL};
  switch (h->state) {
    case TEXT: return 't';
    case IN_DOUBLE:
    case IN_SINGLE: {
      const char *a = h->attribute;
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
        return first ? 'u' : 'p';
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
      return 'a';
    }
    case BEFORE_VALUE:
    case IN_PLAIN:
      *problem = "A value in an attribute needs quotes around it";
      *help = "Write it like: <a href='/notes/{id}'>";
      return 0;
    case CODE:
      *problem = "A value cannot be used inside this tag, because it could run harmful code";
      *help = "Move the value to normal text, or to an attribute such as data-name=\"{name}\".";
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

bool html_done(Html *h, const char **problem) {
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
