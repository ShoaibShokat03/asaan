// testData { add 50 User }. Part of parser.c.
//
// It becomes a function `testData(number: int = 1)`, where each line is a db.insert that runs that many times. Only
// `asaan testdata` and `asaan test` have it: generate.c leaves it out of every other program.

#define SAMPLES_HELP "Write it like: add 50 User, or: add 200 Product (price: random.int(1, 500))"

static Fn *parse_samples(void) {
  Fn *fn = mem(sizeof *fn);
  int cap = 0;
  fn->loc = next()->loc;
  fn->name = "testData";
  fn->result = &type_nothing;
  fn->is_async = fn->fails = fn->is_test_data = true;
  Default *one = mem(sizeof *one);
  *one = (Default){.type = &type_int, .loc = fn->loc, .name = "number", .id = program->default_count, .value = node(N_INT, fn->loc)};
  one->value->name = "1";
  LIST_ADD(program->defaults, program->default_count, program->default_cap, one);
  fn->inputs = mem(sizeof *fn->inputs);
  fn->inputs[0] = (Input){.name = "number", .loc = fn->loc, .type = &type_int, .fallback = one};
  fn->input_count = 1;
  fn->body = node(N_BLOCK, fn->loc);
  expect_token('{', "`{`", "Write it like: testData { add 50 User }");
  for (skip_newlines(); !is('}'); skip_newlines()) {
    Token *t = peek();
    if (!is_word(t, "add")) fatal_at(t->loc, SAMPLES_HELP, "`testData` has only lines with `add`");
    next();
    Token *count = peek();
    if (!is(T_INT)) fatal_at(count->loc, SAMPLES_HELP, "`add` needs a number: how many rows");
    int64_t rows = strlen(count->text) > 6 ? 0 : atoll(count->text);
    if (rows < 1 || rows > 100000) fatal_at(count->loc, NULL, "`add` can make 1 to 100000 rows");
    next();
    Token *name = expect_name("the name of a class with a table");
    Node *add = node(N_METHOD, span(t->loc, name->loc)), *line = node(N_EXPR, t->loc);
    add->name = "insert";
    add->loc2 = name->loc;
    add->declared = named_type(name->text, name->loc, file);
    add->a = node(N_NAME, t->loc);
    add->a->name = "db";
    add->by = node(N_INT, count->loc);
    add->by->name = count->text;
    add->by->op = fn->body->item_count;
    add->by->a = node(N_NAME, t->loc);
    add->by->a->name = "number";
    if (is('(')) parse_args(add);
    line->a = node(N_TRY, add->loc);
    line->a->a = node(N_AWAIT, add->loc);
    line->a->a->a = add;
    LIST_ADD(fn->body->items, fn->body->item_count, cap, line);
    if (!is('}') && !is(T_NEWLINE)) fatal_at(peek()->loc, "Put the next part on a new line.", "Unexpected %s", describe(peek()));
  }
  next();
  if (!fn->body->item_count) fatal_at(fn->loc, SAMPLES_HELP, "This `testData` is empty");
  program->uses_db = uses_web = true;
  return fn;
}
