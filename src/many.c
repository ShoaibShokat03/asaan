// The result of a function that gives several values: fn minMax(): (int, int) { }
// Such a result is an object of a hidden class with the fields v1, v2 and so on, so everything that works for objects
// works for it. The checker makes sure that it is only returned and taken apart.
#include "asaan.h"

bool is_many(const Type *t) { return t && t->kind == TY_CLASS && t->class && t->class->is_many; }

// The type (int, string). With a T in it, it stays TY_GENERIC, and its copies get a class.
Type *many_of(Program *p, Type **inputs, int count, Loc loc) {
  Type *t = generic_type(MANY_BASE, loc, 0, inputs, count);
  if (t->class) return t;
  Buf name = {0};
  for (int i = 0; i < count; i++) buf_format(&name, "%s%s", i ? ", " : "(", inputs[i]->name);
  buf_text(&name, ")");
  t->name = name.data;
  if (has_param(t)) return t;
  Class *c = mem(sizeof *c);
  *c = (Class){.name = t->name, .loc = loc, .type = t, .is_many = true, .short_name = "$many", .field_count = count, .field_cap = count};
  c->copy = p->class_count + 1; // a number that no other of these classes has
  c->make.name = t->name;
  c->make.loc = loc;
  c->fields = mem(sizeof *c->fields * (size_t)count);
  for (int i = 0; i < count; i++) {
    c->fields[i] = mem(sizeof **c->fields);
    *c->fields[i] = (Field){.name = text_format("v%d", i + 1), .loc = loc, .type = inputs[i], .class = c};
  }
  t->kind = TY_CLASS;
  t->class = c;
  LIST_ADD(p->classes, p->class_count, p->class_cap, c);
  return t;
}
