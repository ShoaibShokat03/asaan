// People in several companies: userId: member. The limits of a plan: companyId: company limit maxInvoices. The company of an
// address: app.companyAddress("myapp.com"). Part of check.c. The work is done in runtime/member.h.

#define MEMBER_HELP "Write: class Member { id: int, userId: int, companyId: int, role: string = \"user\" } with one field on each line, and: table members of Member { id: auto, userId: member, companyId: company, unique(userId, companyId) }"

static const char *company_field(void);
static Table *company_table(void) {
  for (int i = 0; i < program->table_count; i++) if (program->tables[i]->class && !strcmp(program->tables[i]->class->name, "Company")) return program->tables[i];
  return NULL;
}

// After all tables are checked.
static void check_member_tables(void) {
  Table *companies = company_table();
  for (int i = 0; i < program->table_count; i++) {
    Table *t = program->tables[i];
    int user = -1, company = -1;
    for (int k = 0; t->class && k < t->field_count; k++) {
      const TableField *f = &t->fields[k];
      if (f->is_member) user = k;
      if (f->is_company) company = k;
      if (!f->limit || !companies) continue;
      const Field *most = find_field(companies->class, f->limit);
      if (!most || plain(most->type) != &type_int) error_at(f->loc, text_format("Add to the class Company: %s: int = 100. Or `int?`: then `null` is no limit.", f->limit), "`limit %s` needs a field `%s` of type `int` in `Company`", f->limit, f->limit);
    }
    if (user < 0) continue;
    const TableField *f = &t->fields[user];
    if (program->members) { error_at(f->loc, NULL, "Only one table can have a `member`"); continue; }
    if (t->base) error_at(f->loc, "Use a table in `db`, where the accounts are.", "`member` cannot be in another database");
    if (!need_users(f->loc) || !companies || company < 0 || !strcmp(t->class->name, "User")) { error_at(f->loc, MEMBER_HELP, "`member` says that a user is in a company, so the table needs a `company` field too"); continue; }
    bool once = false;
    for (int k = 0; k < t->index_count; k++) {
      const TableIndex *x = &t->indexes[k];
      once |= x->is_unique && x->count == 2 && ((x->fields[0] == user && x->fields[1] == company) || (x->fields[1] == user && x->fields[0] == company));
    }
    const Class *c = t->class;
    if (!once) error_at(f->loc, text_format("Add to the table: unique(%s, %s)", c->fields[user]->name, c->fields[company]->name), "One user could be in the same company twice");
    for (int k = 0; k < c->field_count; k++) {
      if (k == user || k == company || k == t->auto_field || t->fields[k].is_now) continue;
      if (!strcmp(c->fields[k]->name, "role")) { if (c->fields[k]->type != &type_string) error_at(c->fields[k]->loc, "Write: role: string = \"user\"", "The role of a member must be a `string`"); }
      else if (c->fields[k]->type->kind != TY_OPTIONAL) error_at(c->fields[k]->loc, text_format("Write: %s: %s? = null", c->fields[k]->name, c->fields[k]->type->name), "`auth.join` makes this row and does not know `%s`, so it must be able to be `null`", c->fields[k]->name);
    }
    program->members = t, program->member_user = user, program->member_company = company;
    // Who is in no company has a 0 there, so it cannot point to a company.
    Table *users = program->users;
    for (int k = 0; users->class && k < users->field_count; k++) if (users->fields[k].is_company) {
      users->fields[k].references = NULL;
      if (!users->class->fields[k]->fallback) error_at(users->class->fields[k]->loc, text_format("Write: %s: int = 0", users->class->fields[k]->name), "With `member`, a new `User` is in no company yet, so this field needs a normal value");
    }
  }
  if (!program->company_address) return;
  const int at = companies ? field_place(companies->class, "address") : -1;
  if (!company_field()) error_at(program->company_address_loc, "See: asaan learn companies", "`app.companyAddress` needs a class `Company`, and tables with `company`");
  else if (at < 0 || companies->class->fields[at]->type != &type_string || !companies->fields[at].is_unique) error_at(program->company_address_loc, "Add to the class Company: address: string, and to its table: address: unique, max 100", "`app.companyAddress` finds the company by its `address`");
}

// What these functions of `auth` need. False after an error.
static bool check_member_call(const Node *n, int call) {
  const Fn *fn = outer_fn();
  if (call == AUTH_COMPANY_OF_ADDRESS) {
    if (!program->company_address) error_at(n->loc, "Add: app.companyAddress(\"myapp.com\")", "This program does not say at which addresses the companies are");
    return program->company_address != NULL;
  }
  if (!program->members) return error_at(n->loc, MEMBER_HELP, "`auth.%s` needs a table that says who is in which company", n->name), false;
  if (call == AUTH_INVITE && !(fn && fn->needs_user) && !is_free_code()) error_at(n->loc, "Write: allow member(\"admin\")", "Only a member can invite others, so `auth.invite` cannot be used here");
  if (call == AUTH_INVITE || call == AUTH_JOIN) {
    const Field *email = find_field(program->users->class, "email");
    if (!email || email->type != &type_string || email->is_secret) return error_at(n->loc, "Add to the class User: email: string", "An invitation is for one email address, so `User` needs a field `email`"), false;
  }
  return true;
}
