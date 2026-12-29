// The ready functions of the language, in one table. The checker and the generator both read it.
#ifndef AN_LIBRARY_H
#define AN_LIBRARY_H
#include "asaan.h"

// How the C function is called. In order: the type of the result (L_TYPE), what it is called on, the
// keys (L_KEYS), the inputs, and the line (L_LINE).
enum {
  L_LINE = 1,
  L_TYPE = 2,
  L_FAILS = 4,    // can set an_failure
  L_PLACE = 8,    // gives a pointer to a value inside the list, or NULL. The type is T?
  L_CHANGES = 16, // changes what it is called on, so it gets the place of it
  L_KEYS = 32,    // the first input is a function. It gets a list of what that gives for each item
  L_FIRST = 64,   // the same, but it gets the position of the first item where that gives true, or -1
  L_NOT = 128,    // with L_FIRST: where it gives false
  L_STD = 256,    // needs std.h: Windows, files, crypto
  L_WAITS = 512   // needs `await`
};

// What the items must be. With a function: what the function gives.
typedef enum { NEEDS_NOTHING, NEEDS_NUMBER, NEEDS_ORDER, NEEDS_EQUAL, NEEDS_LIST, NEEDS_KEY } LibNeed;

struct LibFn {
  const char *on;     // string, list, map, int, float, decimal, time: used on a value. Others: a group, such as math
  const char *name;
  const char *inputs; // such as (part: string, from: int = 0)
  // T: the item of the list or map. K: the key of the map. N: any one number type. U: what the function gives.
  const char *result; // NULL for nothing
  const char *c;      // %s becomes int, float or dec
  const char *js;     // the name in runtime/library.js. NULL: only on the server
  int flags;
  LibNeed needs;
};

typedef struct {
  const char *name, *type, *fallback; // fallback: as written in the table, or NULL
} LibInput;

typedef struct { Type *t, *k, *u, *n, *list; } LibTypes; // list: what [T] is

const char *library_on(const Type *t); // the name for `on`, or NULL
bool is_library_group(const char *name); // also `sock`, `disk` and `mark`, which only the built-in files use
const char *library_group(int i); // NULL after the last
const LibFn *find_library(const char *on, const char *name);
bool library_on_value(const LibFn *f); // false: written on the name of the group, such as time.now()
const LibFn *library_part(const Type *t); // items[1..3]. NULL for other types
const LibFn *library_new_bytes(int kind); // 0: Bytes(), 1: with a size, 2: of a list
const LibFn *library_with(void);
const char *library_set_usage(const LibFn *f); // NULL when it cannot be set
bool library_without_brackets(const LibFn *f);
const LibFn *library_at(int i); // NULL after the last one
LibInput *library_inputs(const LibFn *f, int *count);
Type *library_type(const char *text, const LibTypes *types);
const char *library_usage(const LibFn *f);
const char *library_names(const char *group);
// Help for a name of PHP or JavaScript. `on` is NULL for a function that is called alone.
const char *other_name_help(const char *on, const char *name);

#endif
