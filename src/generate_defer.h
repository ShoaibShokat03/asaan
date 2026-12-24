// defer { ... }. Part of generate.c.
// The rest of the function comes in a block of its own. Every way out of it goes to the label after it, where the code of
// the `defer` runs. The first `defer` of the function is the last one to run, and it gives the result.

static void lines_of(Node *n, int from);

static void defer(Node *body, int at) {
  if (!next_id) next_id = 1; // 0 stands for: no `defer`
  const int id = next_id++, outer = leaving, outer_start = leaving_start, start = held_count;
  if (!outer) {
    leaving_result = id;
    if (result_type->kind != TY_NOTHING) EMIT("%s given%d = {0};\n", c_type(result_type), id);
  }
  leaving = id;
  leaving_start = start;
  EMIT("{\n");
  lines_of(body, at + 1);
  release_down_to(start);
  held_count = start;
  leaving = outer;
  leaving_start = outer_start;
  // An error on its way out waits until the code of the `defer` is done.
  EMIT("}\ndefer%d: __attribute__((unused));\n{\n", id);
  EMIT("an_str *failure%d = an_failure;\nan_head *object%d = an_failure_object;\n__typeof__(an_failure_about) about%d = an_failure_about;\n__typeof__(an_failure_line) line%d = an_failure_line;\n", id, id, id, id);
  EMIT("an_failure = NULL;\nan_failure_object = NULL;\n");
  block(body->items[at]->b);
  EMIT("an_failure = failure%d;\nan_failure_object = object%d;\nan_failure_about = about%d;\nan_failure_line = line%d;\n}\n", id, id, id, id);
  if (outer) return; // the code of the `defer` before this one comes next
  release_down_to(0);
  if (result_type->kind == TY_NOTHING) EMIT("return;\n");
  else EMIT("return given%d;\n", id);
}
