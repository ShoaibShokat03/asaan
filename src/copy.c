// Copies of parts of a program tree, made before they are checked. A constant is copied to every place that uses it, and
// a function or class with types in < > is copied once for each type.
#include "asaan.h"
#include <string.h>

static SwapType swap; // changes every type that is written in the code, or NULL

static Type *swapped(Type *t) { return t && swap ? swap(t) : t; }

static Node *copy(const Node *n);

static Fn *copy_inside(const Fn *from) {
  Fn *fn = mem(sizeof *fn);
  *fn = *from;
  fn->inputs = mem(sizeof *fn->inputs * (size_t)(fn->input_count + 1));
  for (int i = 0; i < fn->input_count; i++) {
    fn->inputs[i] = from->inputs[i];
    fn->inputs[i].type = swapped(fn->inputs[i].type);
  }
  fn->result = swapped(fn->result);
  fn->body = copy(fn->body);
  return fn;
}

static Node *copy(const Node *from) {
  if (!from) return NULL;
  Node *n = mem(sizeof *n);
  *n = *from;
  n->a = copy(n->a);
  n->b = copy(n->b);
  n->c = copy(n->c);
  n->by = copy(n->by);
  n->declared = swapped(n->declared);
  if (n->fn) n->fn = copy_inside(n->fn);
  if (n->item_count) n->items = mem(sizeof *n->items * (size_t)n->item_count);
  for (int i = 0; i < n->item_count; i++) n->items[i] = copy(from->items[i]);
  if (n->arg_count) n->args = mem(sizeof *n->args * (size_t)n->arg_count);
  for (int i = 0; i < n->arg_count; i++) n->args[i] = from->args[i], n->args[i].value = copy(from->args[i].value);
  if (n->type_count) n->types = mem(sizeof *n->types * (size_t)n->type_count);
  for (int i = 0; i < n->type_count; i++) n->types[i] = swapped(from->types[i]);
  if (n->arm_count) n->arms = mem(sizeof *n->arms * (size_t)n->arm_count);
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    *arm = from->arms[i];
    arm->body = copy(arm->body);
    arm->guard = copy(arm->guard);
    if (arm->value_count) arm->values = mem(sizeof *arm->values * (size_t)arm->value_count);
    for (int k = 0; k < arm->value_count; k++) arm->values[k] = copy(from->arms[i].values[k]);
  }
  return n;
}

Node *copy_node(const Node *n, SwapType change) {
  SwapType before = swap;
  swap = change;
  Node *made = copy(n);
  swap = before;
  return made;
}

Fn *copy_fn(const Fn *fn, SwapType change) {
  SwapType before = swap;
  swap = change;
  Fn *made = copy_inside(fn);
  swap = before;
  return made;
}

int count_nodes(const Node *n) {
  if (!n) return 0;
  int count = 1 + count_nodes(n->a) + count_nodes(n->b);
  for (int i = 0; i < n->item_count; i++) count += count_nodes(n->items[i]);
  for (int i = 0; i < n->arg_count; i++) count += count_nodes(n->args[i].value);
  return count;
}
