// Part of generate.c: calls from server_check.h, and what the web server must know about a route.

static Value call_server(Node *n) {
  Value values[9];
  for (int i = 0; i < n->item_count; i++) values[i] = value(n->items[i]);
  bool gives = n->type->kind != TY_NOTHING;
  const char *name = new_name();
  if (gives) EMIT("%s %s = ", c_type(n->type), name);
  EMIT("an_server_%s(", n->name);
  if (n->declared) EMIT("%s, ", type_ref(n->declared));
  for (int i = 0; i < n->item_count; i++) EMIT("%s, ", values[i].c);
  EMIT("%d);\n", place_of(n->loc.pos));
  for (int i = n->item_count - 1; i >= 0; i--) done_with(values[i], n->items[i]->type);
  if (n->fails) check_failure();
  return gives ? hold(name, n->type) : (Value){"", PLAIN};
}

static const char *rule_value(const char *digits, bool minus) {
  unsigned __int128 d = 0;
  parse_decimal(digits, &d);
  return text_format("%sAN_DEC(0x%llxu, 0x%llxu)", minus ? "-" : "", (unsigned long long)(d >> 64), (unsigned long long)d);
}

static const char *rules_text(const Rules *r) {
  Buf b = {0};
  buf_text(&b, "&(const an_rules){");
  if (r->email) buf_text(&b, ".email = true, ");
  if (r->text) buf_format(&b, ".text = %d, ", r->text);
  const char *const texts[][2] = {{"words", r->words}, {"from", r->from}, {"until", r->until}, {"same", r->same}, {"same_title", r->same ? title_of_field(r->same) : NULL}};
  for (int i = 0; i < 5; i++) if (texts[i][1]) buf_format(&b, ".%s = ", texts[i][0]), c_string(&b, texts[i][1]), buf_text(&b, ", ");
  if (r->step) buf_format(&b, ".has_step = true, .step = %s, ", rule_value(r->step, false));
  if (r->only) {
    buf_text(&b, ".only = ");
    c_string(&b, r->only);
    buf_format(&b, ", .max_bytes = %lld, ", r->max_bytes ? r->max_bytes : 5LL << 20);
  }
  if (r->min) buf_format(&b, ".has_min = true, .min = %s, ", rule_value(r->min, r->min_minus));
  if (r->max) buf_format(&b, ".has_max = true, .max = %s, ", rule_value(r->max, r->max_minus));
  buf_text(&b, "}");
  return b.data;
}

static const char *input_rules(const Rules *r) { return r ? text_format(", %s", rules_text(r)) : ""; }

static bool has_docs(void) { // app.start(apiDocs: "/docs")
  for (int i = 0; i < program->app_count; i++) if (!strcmp(program->app[i].name, "API_DOCS")) return true;
  return false;
}

static void route_options(const Route *r) {
  if (r->fn->shows_mistakes) EMIT(", .shows_mistakes = true");
  if (r->is_fixed) EMIT(", .fixed = true, .renew = %d", r->renew);
  if (r->limit) EMIT(", .limit = %d, .limit_seconds = %d", r->limit, r->limit_seconds);
  bool shared = false, steps = false;
  for (const Group *g = r->group; g; g = g->outer) {
    if (!g->limit) continue;
    EMIT("%s{%d, %d, %d}, ", shared ? "" : ", .shared = (const an_web_limit[]){", g->limit_number, g->limit, g->limit_seconds);
    shared = true;
  }
  if (shared) EMIT("{0}}");
  for (int i = 0; i < program->step_count; i++) { // of a group without an address
    if (program->steps[i]->path || !step_covers(program->steps[i], r)) continue;
    EMIT("%s%d, ", steps ? "" : ", .steps = (const int[]){", i);
    steps = true;
  }
  if (steps) EMIT("-1}");
  if (r->from) EMIT(", .from = "), c_string(out, r->from);
  if (r->fn->needs_token) EMIT(", .by_token = true");
  if (r->fn->file_bytes) EMIT(", .file_bytes = %lldLL", (long long)r->fn->file_bytes);
  if (r->fn->gives_stream) EMIT(", .is_stream = true");
  if (r->only_talk) EMIT(", .only_talk = true");
  bool docs = has_docs() || r->task;
  if (r->task) {
    EMIT(", .task = \"%s\", .about = ", r->task), c_string(out, r->about);
    EMIT(", .retries = %d, .task_steps = (const char *const[]){", r->retries);
    for (int i = 0; i < r->fn->body->item_count; i++) c_string(out, r->fn->body->items[i]->name), EMIT(", ");
    EMIT("NULL}");
    if (r->turns) EMIT(", .turns = %d", r->turns);
    if (r->is_second) EMIT(", .is_second = true");
  }
  if (r->second) EMIT(", .second = "), c_string(out, r->second), EMIT(", .second_above = \"%s\"", r->second_above ? r->second_above : "");
  if ((docs || r->has_computers) && r->fn->needs_user) EMIT(", .needs_user = true");
  if ((docs || r->has_computers) && r->fn->role) EMIT(", .role = "), c_string(out, r->fn->role);
  if (docs && !r->fn->is_page && !r->fn->gives_json && !r->fn->gives_stream && r->fn->result->kind != TY_NOTHING) EMIT(", .result = %s", type_ref(r->fn->result));
  if (r->tool || docs) {
    unsigned long long needed = 0;
    for (int i = 0; i < r->fn->input_count && i < 64; i++) if (!r->fn->inputs[i].fallback && r->fn->inputs[i].type->kind != TY_OPTIONAL) needed |= 1ull << i;
    if (r->tool) EMIT(", .tool = \"%s\", .about = ", r->tool), c_string(out, r->about);
    if (r->is_action) EMIT(", .action = true, .asks = %s", r->asks ? "true" : "false");
    EMIT(", .needed = %lluu", needed);
  }
  if (!r->is_hook) return;
  const char *from = r->hook_from;
  bool header = from && *from == '"';
  EMIT(", .hook = &(const an_webhook){%s, ", !from || header ? "AN_WEBHOOK_ANY" : !strcmp(from, "stripe") ? "AN_WEBHOOK_STRIPE" : "AN_WEBHOOK_GITHUB");
  if (header) c_string(out, from + 1); else EMIT("NULL");
  EMIT(", ");
  c_string(out, r->hook_secret);
  EMIT("}");
}

// ---------- An api that gives `json` ----------

// First all values, in the order in which they are written, because one of them can fail or stop.
static bool is_open(const Node *n) { return (n->kind == N_LIST || n->kind == N_MAP) && n->type->kind == TY_NULL; } // see check_answer_part

static int answer_values(Node *n, Value **values, int *cap, int count) {
  if (is_open(n)) {
    for (int i = 0; i < n->item_count; i++) count = answer_values(n->items[i], values, cap, count);
    return count;
  }
  Value v = n->type->kind == TY_NULL ? (Value){"", PLAIN} : value(n);
  LIST_ADD(*values, count, *cap, v);
  return count;
}

static int answer_part(Node *n, const Value *values, int at, const char *out_name) {
  if (is_open(n)) {
    EMIT("an_json_open(&%s, '%c');\n", out_name, n->kind == N_MAP ? '{' : '[');
    for (int i = 0; i < n->item_count; i++) {
      if (n->kind == N_MAP && i % 2 == 0) {
        EMIT("an_json_put_name(&%s, %s->data, %s->len);\n", out_name, values[at].c, values[at].c);
        at++;
      } else at = answer_part(n->items[i], values, at, out_name);
    }
    EMIT("an_json_close(&%s, '%c');\n", out_name, n->kind == N_MAP ? '}' : ']');
    return at;
  }
  if (n->type->kind == TY_NULL) EMIT("an_json_put_null(&%s);\n", out_name);
  else EMIT("%s_ok &= an_web_json(&%s, %s, (%s[]){%s}, 0);\n", out_name, out_name, type_ref(n->type), c_type(n->type), values[at].c);
  return at + 1;
}

static int answer_done(Node *n, const Value *values, int at) { // backwards, like everywhere
  if (is_open(n)) {
    for (int i = n->item_count - 1; i >= 0; i--) at = answer_done(n->items[i], values, at);
    return at;
  }
  if (n->type->kind != TY_NULL) done_with(values[at], n->type);
  return at - 1;
}

static Value json_answer(Node *n) {
  Value *values = NULL;
  int cap = 0, count = answer_values(n->a, &values, &cap, 0);
  const char *json = new_name(), *name = new_name();
  EMIT("an_json_out %s = {0};\nbool %s_ok = true;\n", json, json);
  answer_part(n->a, values, 0, json);
  EMIT("an_str *%s = an_json_ended(&%s, %s_ok, %d);\n", name, json, json, place_of(n->loc.pos));
  answer_done(n->a, values, count - 1);
  return hold(name, &type_string);
}

static void start_code(const Fn *fn, const Type *result);
static void block(Node *n);

// name.add(...)
static Value add_job(Node *n) {
  const Fn *fn = n->fn;
  int line = place_of(n->loc.pos);
  Value *inputs = inputs_of(n, fn);
  const char **places = mem(sizeof *places * (size_t)(fn->input_count + 1));
  for (int i = 0; i < fn->input_count; i++) {
    places[i] = new_name();
    EMIT("%s %s = %s;\n", c_type(fn->inputs[i].type), places[i], inputs[i].c);
  }
  EMIT("an_queue_add(&queue[%d], (an_str *[]){", fn->queue - 1);
  for (int i = 0; i < fn->input_count; i++) EMIT("an_value_to_json(%s, &%s, %d), ", type_ref(fn->inputs[i].type), places[i], line);
  EMIT("NULL}, %d);\n", line);
  for (int i = fn->input_count - 1; i >= 0; i--) done_with(inputs[i], fn->inputs[i].type);
  return (Value){"", PLAIN};
}

// `on OrderPaid now { }`, in the body of the event. In tests also the others, because nothing reads the queue there.
static Value call_on(Node *n) {
  const Fn *fn = n->fn;
  Value *inputs = inputs_of(n, fn);
  EMIT("%s(", fn_name(fn));
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i ? ", " : "", inputs[i].c);
  EMIT(");\nif (an_failure) an_event_failed(\"%s\");\n", fn->on_event);
  for (int i = fn->input_count - 1; i >= 0; i--) done_with(inputs[i], fn->inputs[i].type);
  return (Value){"", PLAIN};
}

// job name(inputs) { }: reads the inputs from the queue
// step "Add up" { } in a task. What the steps before have made is read first, and what later steps need is saved at the end
static void lines_of(Node *n, int from);
static void task_step(Node *n) {
  int start = held_count, names = debug.count, line = place_of(n->loc.pos);
  const Node *steps = current->body;
  EMIT("if (an_step_here(%d, %s)) {\n", n->op, n->flag ? "true" : "false");
  for (int i = 0; i < n->op; i++) {
    const Node *block = steps->items[i]->b;
    for (int k = 0; k < block->item_count; k++) {
      const Var *v = block->items[k]->kind == N_LET ? block->items[k]->var : NULL;
      if (!v || !v->kept) continue;
      EMIT("%s %s%s = {0};\nan_step_get(\"%s\", %s, &%s, %d);\nif (an_failure) return;\n", c_type(v->type), var_name(v), !is_counted(v->type) ? "" : is_text(v->type) ? " AN_TEXT_NAME" : " AN_NAME", v->name, type_ref(v->type), var_name(v), line);
    }
  }
  EMIT("{\n");
  lines_of(n->b, 0);
  for (int k = 0; k < n->b->item_count; k++) {
    const Var *v = n->b->items[k]->kind == N_LET ? n->b->items[k]->var : NULL;
    if (v && v->kept) EMIT("an_step_keep(\"%s\", %s, &%s, %d);\n", v->name, type_ref(v->type), var_name(v), line);
  }
  release_down_to(start);
  held_count = start;
  debug.count = names;
  const bool gives = current->result->kind != TY_NOTHING;
  EMIT("an_step_done();\n}\nreturn%s;\n}\n", gives ? text_format(" (%s){0}", c_type(current->result)) : "");
  if (gives) EMIT("return (%s){0};\n", c_type(current->result)); // the hidden task of an action, and nobody reads its answer
}

static void queue_list(void) {
  if (!program->job_count) return;
  Buf list = {0};
  for (int k = 1; k <= program->job_count; k++) {
    const Fn *fn = NULL;
    for (int i = 0; i < program->fn_count; i++) if (program->fns[i]->queue == k) fn = program->fns[i];
    start_code(NULL, &type_nothing);
    EMIT("\nstatic void queue%d(an_str *const *saved) {\n(void)saved;\n", k);
    for (int i = 0; i < fn->input_count; i++) {
      const Input *input = &fn->inputs[i];
      const char *name = var_name(input->var), *end = !is_counted(input->type) ? "" : is_text(input->type) ? " AN_TEXT_NAME" : " AN_NAME";
      EMIT("%s %s%s = {0};\nan_value_from_json(%s, saved[%d], &%s, %d);\nif (an_failure) return;\n", c_type(input->type), name, end, type_ref(input->type), i, name, place_of(fn->loc.pos));
    }
    EMIT("%s(", fn_name(fn));
    for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i ? ", " : "", var_name(fn->inputs[i].var));
    EMIT(");\n}\n");
    buf_format(&list, "\n  {\"%s\", queue%d, %d, %d, %d, %d},", fn->name, k, fn->input_count, fn->retries, fn->seconds, place_of(fn->loc.pos));
  }
  EMIT("\nstatic const an_queue_job queue[%d] = {%s\n};\n", program->job_count, list.data);
}

// every 1 hour { }
static void timed_jobs(void) {
  for (int i = 0; i < program->timed_count; i++) {
    for (int k = 0; k < i; k++) if (program->timed[k]->mark == program->timed[i]->mark) program->timed[i]->mark++, k = -1; // two with the same words
    start_code(program->timed[i], &type_nothing);
    EMIT("\nstatic void timed%d(void) ", i);
    block(program->timed[i]->body);
  }
  bool cleans = (program->uses_trash || program->uses_history) && program->route_count;
  if (!program->timed_count && !cleans) return;
  EMIT("\nstatic const an_web_job jobs[] = {");
  for (int i = 0; i < program->timed_count; i++) {
    int s = program->timed[i]->seconds, unit = s % 86400 == 0 ? 86400 : s % 3600 == 0 ? 3600 : s % 60 == 0 ? 60 : 1;
    EMIT("{timed%d, %d, %d, %lluu, \"%d %s%s\"}, ", i, s, place_of(program->timed[i]->loc.pos), program->timed[i]->mark, s / unit, unit == 86400 ? "day" : unit == 3600 ? "hour" : unit == 60 ? "minute" : "second", s == unit ? "" : "s");
  }
  if (cleans) EMIT("{an_past_clean, 3600, 0, 1, \"1 hour\"}, ");
  EMIT("};\n");
}
