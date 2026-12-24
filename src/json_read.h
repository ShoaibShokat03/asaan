// Reads JSON: the messages of editors, and asaan.json. Nothing that it reads is trusted.
#ifndef AN_JSON_READ_H
#define AN_JSON_READ_H
#include "asaan.h"

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUMBER, J_TEXT, J_LIST, J_OBJECT } JsonKind;
typedef struct Json Json;
struct Json {
  JsonKind kind;
  const char *text; // also a number, as it was written
  size_t len;
  double number;
  const char *name; // inside an object
  Json *first, *next;
};

const Json *json_read(const char *text, size_t len); // NULL when it is not correct JSON. `text` has a zero at the end
const Json *json_get(const Json *j, const char *name); // NULL when it is not there
const Json *json_get_text(const Json *j, const char *name); // only a text

#endif
