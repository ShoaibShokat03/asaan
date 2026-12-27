// Part of generate.c: the visit of a socket. See runtime/socket.h.

static void socket_part(const Fn *fn, int id, bool gives_message) {
  EMIT("\nstatic void visit%d_%s(an_head *user%s, void *const *more) {\n(void)user, (void)more;\n%s(", id, fn->socket_part, gives_message ? ", const void *message" : "", fn_name(fn));
  if (fn->user_var) EMIT("user%s", fn->input_count ? ", " : "");
  if (gives_message) EMIT("*(%s const *)message", c_type(fn->inputs[0].type));
  for (int i = gives_message, k = 0; i < fn->input_count; i++, k++) EMIT("%s*(%s *)more[%d]", i ? ", " : "", c_type(fn->inputs[i].type), k);
  EMIT(");\n}\n");
}

static void visit_socket(const Route *r, int id) {
  const Fn *fn = r->fn;
  EMIT("\nstatic const an_web_input visit%d_inputs[] = {", id);
  for (int i = 0; i < fn->input_count; i++) EMIT("\n  {\"%s\", %s%s},", fn->inputs[i].name, type_ref(fn->inputs[i].type), input_rules(fn->inputs[i].rules));
  EMIT("\n};\n");
  if (fn->user_var) {
    EMIT("\nstatic an_head *visit%d_user(an_web_call *call) { return ", id);
    call_need_user(fn);
    EMIT("; }\n");
    const Class *c = program->users->class;
    const Field *f = c->fields[program->users->auto_field];
    const char *place = field_place("user", c, f->name);
    EMIT("static an_str *visit%d_id(an_head *user) { return %s; }\n", id, text_format(f->type->kind == TY_STRING ? "an_keep(%s)" : "an_text_int(%s)", place));
  }
  if (r->open) socket_part(r->open, id, false);
  socket_part(fn, id, true);
  if (r->close) socket_part(r->close, id, false);
  EMIT("\nstatic const an_web_socket visit%d_socket = {", id);
  if (fn->user_var) EMIT("visit%d_user, visit%d_id, ", id, id); else EMIT("NULL, NULL, ");
  if (r->open) EMIT("visit%d_open, ", id); else EMIT("NULL, ");
  EMIT("visit%d_message, ", id);
  if (r->close) EMIT("visit%d_close, ", id); else EMIT("NULL, ");
  EMIT("%s};\n", fn->inputs[0].type->kind == TY_BYTES ? "true" : "false");
  start_code(NULL, &type_nothing);
  EMIT("\nstatic void visit%d(an_web_call *call) {\nan_head *user AN_NAME = NULL;\n", id);
  if (fn->user_var) EMIT("if (!(user = visit%d_user(call))) return;\n", id); // the answer says why
  EMIT("bool ok = an_web_start(call);\n");
  Buf places = {0};
  for (int i = 1; i < fn->input_count; i++) {
    const Input *input = &fn->inputs[i];
    const char *end = !is_counted(input->type) ? "" : is_text(input->type) ? " AN_TEXT_NAME" : " AN_NAME";
    bool may_miss = input->fallback || input->type->kind == TY_OPTIONAL;
    EMIT("%s in%d%s = {0};\n", c_type(input->type), i, end);
    if (may_miss) EMIT("if (an_web_has(call, %d)) {\n", i);
    EMIT("ok = an_web_read(call, %d, &in%d) && ok;\n", i, i);
    if (may_miss) EMIT("}%s\n", input->fallback ? text_format(" else in%d = d%d();", i, input->fallback->id) : "");
    buf_format(&places, "&in%d, ", i);
  }
  EMIT("if (!ok) return;\nvoid *const more[] = {%sNULL};\nan_head *who = user;\nuser = NULL;\nan_socket_serve(call, who, more);\n}\n", places.len ? places.data : "");
}
