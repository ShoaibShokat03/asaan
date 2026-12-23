// Follows the plain parts of html"..." to know where each value goes, so that it is made safe
// in the right way, or refused.
#ifndef AN_HTML_H
#define AN_HTML_H
#include "asaan.h"

typedef struct {
  int state;
  char tag[16], attribute[16], ending[4];
  int tag_len, attribute_len, ending_at;
  bool closing, any, in_query, refresh, content_value, mixed;
  char type[24]; // of a <script>
  int type_len;
  bool has_src;
  Buf out;       // the text, where fixed scripts and styles have become files
  int tag_at, code_at, code_end, attribute_at, value_at; // places in `out`, or -1
  const char *problem, *help; // something that the browser would block
} Html;

// Start with `Html h = {0}`. Read each plain part in order. Gives the text to use for it.
const char *html_read(Html *h, const char *text);
// Before each value: 't' normal text, 'a' inside "...", 'u' an address, 'p' a part of an address.
// Without quotes the value is the whole attribute, which is left out for null and false: 'A' normal,
// 'U' an address, 'W' one where true and false are words, such as aria-hidden.
// 0 when a value cannot go here; then `problem` and `help` say why.
char html_place(Html *h, const char **problem, const char **help);
// After the last part. False when a tag, quote or comment is still open.
bool html_done(Html *h, const char **problem, const char **help);

#endif
