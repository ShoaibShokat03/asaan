// What editors ask about a program.
#ifndef AN_EDITOR_H
#define AN_EDITOR_H
#include "asaan.h"

void buf_json(Buf *b, const char *s, size_t len); // as JSON text, with its quotes

typedef struct {
  const char *text; // NULL: nothing is known about this place
  const char *notes; // the comment above it, or NULL
  Loc at;           // the word in the program
  Loc made;         // where it was made. len 0: not known
} About;
About editor_about(int pos); // after `compile`
// Tells each place that uses something of the program, and where that was made. After `compile`, for `asaan map`.
void editor_uses(Program *p, void (*use)(Loc at, Loc made));

typedef struct {
  const char *name, *detail;
  int kind; // the numbers of the language server protocol
} Suggestion;
// Changes the text a little so that it can be read, so it runs `compile` itself.
Suggestion *editor_suggest(const char *path, const char *text, int len, int pos, int *count);

#endif
