// Part of generate.c: logins.

static Value call_auth(Node *n) {
  static const char *const names[] = {NULL, "hash", "check", "sign_in", "sign_out", "user", "reset_code", "user_of_code", "token", "end_token", "new_code", "code_image", "check_code", "companies", "member", "switch", "invite", "join", "company_of_address"};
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

// The `ai.config` for `asaan talk`, or NULL
static const struct AiApp *talk_with(void) {
  for (int i = 0; talk_app && i < program->ai_app_count; i++) if (!*talk_app || !strcmp(talk_app, program->ai_apps[i].name)) return &program->ai_apps[i];
  return NULL;
}

// See runtime/member.h
static void start_members(void) {
  const Table *m = program->members, *companies = NULL, *users = program->users;
  if (!m && !program->company_address) return;
  for (int i = 0; i < program->table_count; i++) if (program->tables[i]->class && !strcmp(program->tables[i]->class->name, "Company")) companies = program->tables[i];
  int company = 0, email = -1, address = -1, role = -1;
  for (int k = 0; k < users->field_count; k++) {
    if (users->fields[k].is_company) company = k;
    if (!strcmp(users->class->fields[k]->name, "email")) email = k;
  }
  for (int k = 0; k < companies->field_count; k++) if (!strcmp(companies->class->fields[k]->name, "address")) address = k;
  for (int k = 0; m && k < m->field_count; k++) if (!strcmp(m->class->fields[k]->name, "role")) role = k;
  EMIT("an_members = (an_members_of){.companies = &table%d, .company = %s, .company_list = %s, .users_company = %d, .users_email = %d, .address = %d", companies->id, type_ref(companies->class->type), type_ref(list_of(companies->class->type)), company, email, address);
  if (m) EMIT(", .table = &table%d, .type = %s, .user = %d, .in = %d, .role = %d", m->id, type_ref(m->class->type), program->member_user, program->member_company, role);
  if (program->company_address) EMIT(", .base = "), c_string(out, program->company_address);
  EMIT("};\n");
  if (m) EMIT("an_auth_invites = true;\nan_docs_member = an_member_visits;\n");
}

static void start_login(void) {
  if (uses_talk) EMIT("an_talk_login = an_login_next;\n");
  const Table *t = program->users;
  int role = t->class->field_count - 1;
  while (role >= 0 && (strcmp(t->class->fields[role]->name, "role") || t->class->fields[role]->type != &type_string)) role--;
  int company = -1, department = -1;
  start_members();
  for (int k = 0; k < t->class->field_count; k++) if (!strcmp(t->class->fields[k]->name, "department") || !strcmp(t->class->fields[k]->name, "departmentId")) department = k;
  for (int i = 0; i < t->field_count; i++) if (t->fields[i].is_company) for (int k = 0; k < t->class->field_count; k++) if (!strcmp(t->class->fields[k]->name, t->fields[i].name)) company = k;
  if (uses_ai) EMIT("an_ai_field_of = an_login_share, an_login_company = %d, an_login_department = %d;\n", company, department);
  if (uses_work) {
    EMIT("an_work_find_user = an_login_number_of, an_work_user_company = an_login_company_of, an_work_user_role = an_login_role_of, an_work_company_field = %d;\n", company);
  }
  EMIT("an_login_start(%s, &table%d, %d, %d, %d, %d);\n", type_ref(t->class->type), t->id, t->auto_field, role, program->login_email - 1, program->login_password - 1);
  if (program->token_owner_fn) EMIT("an_login_token_owner = %s;\n", fn_name(program->token_owner_fn));
}
