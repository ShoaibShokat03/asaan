// The signs that a class can have as functions: fn +(other: Money): Money { }. Their names are "+", "-", "*", "/", "%",
// "==", "<", and "-()" for the one in -money.
#include "asaan.h"
#include <string.h>

static const char *const signs[][2] = {{"+", "$add"}, {"-", "$sub"}, {"*", "$mul"}, {"/", "$div"}, {"%", "$rest"}, {"==", "$same"}, {"<", "$less"}, {"-()", "$minus"}};

// The name in C and JavaScript. Other names stay as they are, and never have a `$`.
const char *code_name(const char *name) {
  for (size_t i = 0; i < sizeof signs / sizeof *signs; i++) if (!strcmp(signs[i][0], name)) return signs[i][1];
  return name;
}

bool is_sign(const char *name) { return code_name(name) != name; }

// Can an object of this type have its own `==`? It can be in a child too.
bool has_own_equal(const Program *p, const Type *t) {
  if (t->kind != TY_CLASS) return false;
  if (is_many(t)) return true; // (1, 2) == (1, 2)
  for (int i = 0; i < p->class_count; i++) {
    const Class *c = p->classes[i];
    if (!c->is_interface && is_same_class(c, t->class) && find_method(c, "==")) return true;
  }
  return false;
}
