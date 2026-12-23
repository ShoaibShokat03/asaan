// Part of generate.c: the visit of a socket. See runtime/socket.h.

static void socket_part(const Fn *fn, int id, bool gives_message) {
  EMIT("\nstatic void visit%d_%s(an_head *user%s) {\n(void)user;\n%s(", id, fn->socket_part, gives_message ? ", const void *message" : "", fn_name(fn));
  if (fn->user_var) EMIT("user%s", gives_message ? ", " : "");
  if (gives_message) EMIT("*(%s const *)message", c_type(fn->inputs[0].type));
  EMIT(");\n}\n");
}

static void visit_socket(const Route *r, int id) {
  const Fn *fn = r->fn;
  EMIT("\nstatic const an_web_input visit%d_inputs[] = {{\"%s\", %s%s}};\n", id, fn->inputs[0].name, type_ref(fn->inputs[0].type), input_rules(fn->inputs[0].rules));
  if (fn->user_var) {
    EMIT("\nstatic an_head *visit%d_user(an_web_call *call) { return ", id);
    call_need_user(fn);
    EMIT("; }\n");
  }
  if (r->open) socket_part(r->open, id, false);
  socket_part(fn, id, true);
  if (r->close) socket_part(r->close, id, false);
  EMIT("\nstatic const an_web_socket visit%d_socket = {", id);
  if (fn->user_var) EMIT("visit%d_user, ", id); else EMIT("NULL, ");
  if (r->open) EMIT("visit%d_open, ", id); else EMIT("NULL, ");
  EMIT("visit%d_message, ", id);
  if (r->close) EMIT("visit%d_close};\n", id); else EMIT("NULL};\n");
}
