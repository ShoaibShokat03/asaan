// The app's copy of a `server fn`: it has no code of the server, only its name and types, and asks the server. Part of generate.c.
// See runtime/calls.h.
static void server_call(const Fn *fn) {
  bool gives = !gives_nothing(fn);
  int count = fn->input_count;
  start_code(fn, gives ? fn->result : &type_nothing);
  EMIT("\n");
  fn_start(fn);
  EMIT(" {\n");
  if (count) {
    EMIT("static const an_call_input inputs[] = {");
    for (int i = 0; i < count; i++) EMIT("%s{\"%s\", %s}", i ? ", " : "", fn->inputs[i].name, type_ref(fn->inputs[i].type));
    EMIT("};\nconst void *values[] = {");
    for (int i = 0; i < count; i++) EMIT("%s&%s", i ? ", " : "", var_name(fn->inputs[i].var));
    EMIT("};\n");
  }
  if (gives) EMIT("%s answer;\nmemset(&answer, 0, sizeof answer);\n", c_type(fn->result));
  EMIT("an_call_server(\"%s\", %s, %d, %s, %s, %d);\n", call_name(fn), count ? "inputs, values" : "NULL, NULL", count, gives ? type_ref(fn->result) : "NULL", gives ? "&answer" : "NULL", place_of(fn->loc.pos));
  if (gives) EMIT("return answer;\n");
  EMIT("}\n");
}
