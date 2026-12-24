// match id { int => ... string => ... } Part of check.c.

static const Choice *find_member(const Type *all, const Arm *arm, int *place) {
  const Type *wanted = arm->values[0]->declared;
  for (int i = 0; i < all->input_count; i++)
    if (all->inputs[i] == wanted || (!wanted && !strcmp(all->inputs[i]->name, arm->name))) return *place = i, &all->choices->choices[i];
  return NULL;
}

static bool is_null_arm(const Arm *arm) { return arm->value_count == 1 && arm->values[0]->kind == N_NULL; }

static Type *check_match_union(Node *n, Type *t, Type *want, bool as_value) {
  Type *all = plain(t);
  Var *name = n->a->kind == N_NAME ? n->a->var : NULL; // it has the type of the line inside that line
  bool optional = t->kind == TY_OPTIONAL, seen_null = false, odd = false, guarded = false, reached = false;
  bool *seen = mem((size_t)all->input_count + 1);
  Node **blocks = mem(sizeof *blocks * (size_t)(n->arm_count + 1));
  Safe *before = safe_names, *after = NULL;
  for (int i = 0; i < n->arm_count; i++) {
    Arm *arm = &n->arms[i];
    int start = name_count;
    const Choice *member = NULL;
    Type *type = &type_error;
    safe_names = before;
    arm->choice = -1;
    if (arm->is_else) {
      error_at(arm->loc, "Write one line for each type. Then a new type shows you every place to update.", "A `match` on `%s` has no `else`", all->name);
      odd = true;
    } else if (is_null_arm(arm)) {
      arm->choice = ARM_NULL;
      if (!optional) error_at(arm->loc, "Remove this line.", "This is `%s`, so it is never `null`", all->name);
      else if (seen_null) error_at(arm->loc, NULL, "`null` is handled twice");
      seen_null |= !arm->guard;
      guarded |= arm->guard != NULL;
    } else if (!arm->name) {
      error_at(arm->loc, arm->value_count > 1 ? "Write one line for each type." : text_format("Write a type, like: %s => ...", all->inputs[0]->name), arm->value_count > 1 ? "A line of a `match` on `%s` has one type" : "This `match` is on `%s`, so each line starts with a type", all->name);
      odd = true;
    } else {
      member = find_member(all, arm, &arm->choice);
      if (!member) {
        error_at(arm->loc, NULL, "This can be %s, but not `%s`", member_names(all, optional), arm->name);
        odd = true;
      } else {
        type = all->inputs[arm->choice];
        arm->name = type->name; // it can be written with another name of the type
        if (seen[arm->choice]) error_at(arm->loc, NULL, "The type `%s` is handled twice", arm->name);
        seen[arm->choice] |= !arm->guard;
        guarded |= arm->guard != NULL;
      }
    }
    if (arm->has_names && arm->name_count != 1) error_at(arm->loc, text_format("Write it like: %s(value) => ...", arm->name), "There is one value here, but %d names", arm->name_count);
    arm->vars = mem(sizeof *arm->vars * (size_t)(arm->name_count + 1));
    for (int k = 0; k < arm->name_count; k++)
      if (strcmp(arm->names[k], "_")) arm->vars[k] = declare(arm->names[k], arm->name_locs[k], k ? &type_error : type, VAR_LET), arm->vars[k]->is_optional_name = true;
    if (name && member) make_known(name, type);
    if (arm->guard) check_guard(arm->guard);
    if (as_value) check_value_block(arm->body, i ? hint(want, blocks[0]) : want, "match"); else check_block(arm->body);
    blocks[i] = arm->body;
    end_names(start);
    if (!leaves(arm->body)) {
      if (reached) safe_in_both(after);
      reached = true;
      after = safe_names;
    }
  }
  if (reached) safe_names = after;
  Buf missing = {0};
  for (int k = 0; k < all->input_count; k++) if (!seen[k]) buf_format(&missing, "%s`%s`", missing.len ? ", " : "", all->inputs[k]->name);
  if (optional && !seen_null) buf_format(&missing, "%s`null`", missing.len ? ", " : "");
  if (missing.len && !odd) error_at(n->loc, guarded ? "Add a line for each type. A line with `if` does not always fit, so also write one without it." : "Add a line for each type.", "This `match` does not handle %s", missing.data);
  if (!as_value) return &type_nothing;
  return n->arm_count ? join_blocks(n, blocks, n->arm_count, want, "match") : &type_error;
}
