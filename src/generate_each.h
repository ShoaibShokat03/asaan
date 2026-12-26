// fn count(to: int): each int { yield 1 }, and: for n in count(5) { }. Part of generate.c.
// A function that gives values one by one gets the block of the loop as a C function, and `yield` calls it. So a value
// is only made when the loop wants one, and nothing has to be kept in between. When that C function says 1, the loop has
// ended: the function then leaves as with `return`, so that its `defer`s run and its memory is freed.

typedef struct EachBody {
  const Node *loop;
  Var **vars; // from outside the loop. The block uses them through a pointer
  int count, cap;
  bool yields; // the block has a `yield` for the function around it
  struct EachBody *outer;
} EachBody;

static EachBody *each_body; // the block that is written now, or NULL
static int each_call;       // the number of the loop whose call is written now
static Buf bodies;

static const char *own_var_name(const Var *v) { return text_format("v%d_%s", v->id, v->name); }

static const char *var_name(const Var *v) {
  if (v->window) return text_format("((c%d *)%s)->f_%s", v->window->hidden->id, var_name(v->window->this_var), v->name);
  if (!each_body || v->in == each_body->loop) return own_var_name(v);
  int i = 0;
  while (i < each_body->count && each_body->vars[i] != v) i++;
  if (i == each_body->count) LIST_ADD(each_body->vars, each_body->count, each_body->cap, (Var *)v);
  return text_format("(*%s)", own_var_name(v));
}

static const char *give_inputs(const Fn *fn) { return text_format("int (*give)(void *, %s), void *to", c_type(fn->result->item)); }

static bool gives_nothing(const Fn *fn) { return fn->result->kind == TY_NOTHING || fn->result->kind == TY_EACH; }
