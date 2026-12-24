// Part of generate.c: logins.

static Value call_auth(Node *n) {
  static const char *const names[] = {NULL, "hash", "check", "sign_in", "sign_out", "user", "reset_code", "user_of_code", "token", "end_token", "new_code", "code_image", "check_code"};
  return call_fn(n, text_format("(an_login_line = %d, an_login_%s)", place_of(n->loc.pos), names[n->op]), n->fn, (Value){NULL, PLAIN}, &type_nothing);
}

static void call_need_user(const Fn *fn) {
  if (fn->needs_token) EMIT("an_login_need_token(call, ");
  else {
    EMIT("an_login_need(call, ");
    if (fn->role) c_string(out, fn->role); else EMIT("NULL");
    EMIT(", ");
  }
  EMIT("%d)", place_of(fn->allow_loc.pos));
}

// Before anything else of a visit: who is it, and may they use this?
static void need_user(const Fn *fn) {
  const char *name = var_name(fn->user_var);
  EMIT("an_head *%s AN_NAME = ", name);
  call_need_user(fn);
  EMIT(";\nif (!%s) return;\n", name);
}

static void start_login(void) {
  const Table *t = program->users;
  int role = t->class->field_count - 1;
  while (role >= 0 && (strcmp(t->class->fields[role]->name, "role") || t->class->fields[role]->type != &type_string)) role--;
  EMIT("an_login_start(%s, &table%d, %d, %d, %d, %d);\n", type_ref(t->class->type), t->id, t->auto_field, role, program->login_email - 1, program->login_password - 1);
}
