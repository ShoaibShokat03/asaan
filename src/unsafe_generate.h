// Calls of C code. Part of generate.c. Each C function gets a normal function around it, which checks and changes the values.
//
//   cs7            the struct of C that belongs to the class c7
//   to_cs7         fills it in from an object, from_cs7 does the opposite, and new_cs7 makes a new object
//   shut7, end7    close a handle with `closed by`
//   call3_1        what C calls: it calls the function of the program that input 1 of function 3 got

static const struct { const char *c, *least, *most, *range; } c_kinds[] = {
  [C_NONE] = {"void", 0, 0, 0},
  [C_INT8] = {"int8_t", "-128", "127", "from -128 to 127"},
  [C_INT16] = {"int16_t", "-32768", "32767", "from -32768 to 32767"},
  [C_INT32] = {"int32_t", "INT32_MIN", "INT32_MAX", "from -2147483648 to 2147483647"},
  [C_INT64] = {"int64_t", 0, 0, 0},
  [C_UINT8] = {"uint8_t", "0", "255", "from 0 to 255"},
  [C_UINT16] = {"uint16_t", "0", "65535", "from 0 to 65535"},
  [C_UINT32] = {"uint32_t", "0", "UINT32_MAX", "from 0 to 4294967295"},
  [C_UINT64] = {"uint64_t", "0", "INT64_MAX", "0 or more"},
  [C_FLOAT32] = {"float", 0, 0, 0}, [C_FLOAT64] = {"double", 0, 0, 0}, [C_BOOL] = {"bool", 0, 0, 0},
  [C_STRING] = {"const char *", 0, 0, 0}, [C_TEXT16] = {"const uint16_t *", 0, 0, 0}, [C_BYTES] = {"const void *", 0, 0, 0},
  [C_HANDLE] = {"void *", 0, 0, 0}, [C_STRUCT] = {0, 0, 0, 0}, [C_CALL] = {"void *", 0, 0, 0},
};

static const Class *c_class_of(const CShape *s) { return s->type->kind == TY_OPTIONAL ? s->type->item->class : s->type->class; }
static bool c_maybe(const CShape *s) { return s->type->kind == TY_OPTIONAL; }
static bool has_c_size(const CShape *s) { return s->size || s->size_name; }

// The type of one value in C.
static const char *c_value_type(const CShape *s) { return s->kind == C_STRUCT ? text_format("cs%d", c_class_of(s)->id) : c_kinds[s->kind].c; }

// The type with which C gets it.
static const char *c_input_type(const CShape *s) {
  if (has_c_size(s) || s->kind == C_BYTES || s->is_list) return s->way == C_OUT || s->way == C_VAR ? "void *" : "const void *";
  if (s->way == C_COPY) return c_value_type(s);
  return text_format("%s%s *", s->way == C_IN ? "const " : "", c_value_type(s));
}

static const char *c_result_type(const Fn *fn) { return !fn->gives ? "void" : has_c_size(fn->gives) ? "const void *" : c_value_type(fn->gives); }

static void c_inputs(const Fn *fn) {
  for (int i = 0; i < fn->shape_count; i++) EMIT("%s%s", i ? ", " : "", c_input_type(&fn->shapes[i]));
  if (!fn->shape_count) EMIT("void");
}

static void c_library_names(Buf *b) {
  for (int i = 0; i < program->library_count; i++) {
    const CLibrary *l = program->libraries[i];
    if (l->is_archive) continue;
    buf_format(b, "static an_c_library library%d = {.name = ", i);
    c_string(b, l->name);
    buf_format(b, ", .is_system = %s};\n", l->is_system ? "true" : "false");
  }
}

// ---------- From Asaan to C ----------

static void c_check(const CShape *s, const char *v, const char *by) {
  CType t = s->kind;
  if (c_kinds[t].least) EMIT("if (%s < %s%s) an_c_range(line, \"%s\", \"%s\", %s);\n", v, c_kinds[t].least, t == C_UINT64 ? "" : text_format(" || %s > %s", v, c_kinds[t].most), s->name, c_kinds[t].range, by);
  if (t == C_FLOAT32) EMIT("if (%s < -FLT_MAX || %s > FLT_MAX) an_c_stop(line, \"The value of `%%s` is too big for the C function `%%s`\", \"%s\", %s);\n", v, v, s->name, by);
}

// How many texts of C are in it. They live until the call is done.
static int c_texts(const CShape *s) {
  if (has_c_size(s)) return 0;
  if (s->kind == C_STRING || s->kind == C_TEXT16) return 1;
  int count = 0;
  for (int i = 0; s->kind == C_STRUCT && i < c_class_of(s)->field_count; i++) count += c_texts(c_class_of(s)->fields[i]->shape);
  return count;
}

// Gives the value for C. `kept` and `keep` hold the texts. `by`: the name of the C function, as code
static const char *c_to(const CShape *s, const char *v, const char *by, const char *keep) {
  const char *name = new_name();
  c_check(s, v, by);
  switch (s->kind) {
    case C_STRING: case C_TEXT16:
      EMIT("%s%s = %s(%s, kept, %s, line, \"%s\", %s);\n", c_kinds[s->kind].c, name, s->kind == C_STRING ? "an_c_give" : "an_c_give16", v, keep, s->name, by);
      return name;
    case C_HANDLE: {
      const Class *c = c_class_of(s);
      EMIT("void *%s = an_c_address(%s, %s, line, \"%s\", %s);\n", name, v, c->close ? "true" : "false", c->name, by);
      return name;
    }
    case C_STRUCT:
      EMIT("cs%d %s;\nto_cs%d(&%s, (c%d *)%s, %s, %s, line, %s);\n", c_class_of(s)->id, name, c_class_of(s)->id, name, c_class_of(s)->id, v, keep ? "kept" : "NULL", keep ? keep : "NULL", by);
      return name;
    default: return text_format("(%s)%s", c_kinds[s->kind].c, v);
  }
}

// ---------- From C to Asaan ----------

// Writes a new variable with the value, and gives its name. `room`: the size of text or bytes with a size, or NULL
static const char *c_from(const CShape *s, const char *v, const char *room, const char *by) {
  const char *name = new_name(), *maybe = c_maybe(s) ? "true" : "false";
  if (s->is_list) {
    EMIT("%s %s = an_c_list(%s, %s, %s, %d, line, %s);\n", c_type(s->type), name, type_ref(s->type), v, room, s->kind, by);
    return name;
  }
  switch (s->kind) {
    case C_STRING:
      if (room) EMIT("an_str *%s = an_c_text_in(%s, %s, line, %s);\n", name, v, room, by);
      else EMIT("an_str *%s = an_c_result(%s, %s, line, %s);\n", name, v, maybe, by);
      break;
    case C_TEXT16:
      if (room) EMIT("an_str *%s = an_c_text16_in(%s, %s);\n", name, v, room);
      else EMIT("an_str *%s = an_c_result16(%s, %s, line, %s);\n", name, v, maybe, by);
      break;
    case C_BYTES: EMIT("an_str *%s = an_c_bytes(%s, %s, line, %s);\n", name, v, room, by); break;
    case C_HANDLE: {
      const Class *c = c_class_of(s);
      EMIT("an_head *%s = an_c_handle(%s, sizeof(c%d), %s, %s, %s, line, \"%s\", %s);\n", name, type_ref(c->type), c->id, v, c->close ? text_format("shut%d", c->id) : "NULL", maybe, c->name, by);
      break;
    }
    case C_STRUCT: EMIT("an_head *%s = new_cs%d(&%s, line, %s);\n", name, c_class_of(s)->id, v, by); break;
    case C_FLOAT32: case C_FLOAT64: EMIT("double %s = %s;\nif (!(%s >= -DBL_MAX && %s <= DBL_MAX)) an_c_stop(line, \"The C function `%%s` gave something that is not a number%%s\", %s, \"\");\n", name, v, name, name, by); break;
    case C_UINT64: EMIT("if (%s > INT64_MAX) an_c_stop(line, \"The number from the C function `%%s` is too big for an int%%s\", %s, \"\");\nint64_t %s = (int64_t)%s;\n", v, by, name, v); break;
    case C_BOOL: EMIT("bool %s = %s;\n", name, v); break;
    default: EMIT("int64_t %s = %s;\n", name, v);
  }
  return name;
}

static const char *c_drop(const Type *t) { return is_text(t) ? "an_release" : "an_drop"; }

// ---------- struct ----------

static void c_struct(const Class *c) {
  int id = c->id;
  EMIT("\ntypedef struct {\n");
  for (int i = 0; i < c->field_count; i++) {
    const CShape *s = c->fields[i]->shape;
    if (s->size) EMIT("  %s f_%s[%lld];\n", s->is_list ? c_kinds[s->kind].c : s->kind == C_STRING ? "char" : s->kind == C_TEXT16 ? "uint16_t" : "unsigned char", s->name, (long long)s->size);
    else EMIT("  %s f_%s;\n", c_value_type(s), s->name);
  }
  EMIT("} cs%d;\n", id);

  EMIT("static void to_cs%d(cs%d *to, const c%d *from, an_str **kept, int *keep, int line, const char *by) {\nmemset(to, 0, sizeof *to);\n", id, id, id);
  for (int i = 0; i < c->field_count; i++) {
    const CShape *s = c->fields[i]->shape;
    const char *v = text_format("from->f_%s", s->name);
    if (s->is_list) EMIT("an_c_put_list(to->f_%s, %lld, %s, %d, line, \"%s\", by);\n", s->name, (long long)s->size, v, s->kind, s->name);
    else if (s->size) EMIT("%s(to->f_%s, %lld, %s, line, \"%s\", by);\n", s->kind == C_STRING ? "an_c_put" : s->kind == C_TEXT16 ? "an_c_put16" : "an_c_put_bytes", s->name, (long long)s->size, v, s->name);
    else if (s->kind == C_STRUCT) EMIT("to_cs%d(&to->f_%s, (c%d *)%s, kept, keep, line, by);\n", c_class_of(s)->id, s->name, c_class_of(s)->id, v);
    else {
      const char *made = c_to(s, v, "by", "keep");
      EMIT("to->f_%s = %s;\n", s->name, made);
    }
  }
  EMIT("}\n");

  EMIT("static an_head *new_cs%d(const cs%d *from, int line, const char *by);\n", id, id);
  EMIT("static void from_cs%d(c%d *to, const cs%d *from, int line, const char *by) {\n", id, id, id);
  for (int i = 0; i < c->field_count; i++) {
    const CShape *s = c->fields[i]->shape;
    const Type *t = c->fields[i]->type;
    const char *v = text_format("from->f_%s", s->name);
    if (s->kind == C_STRUCT) {
      int inner = c_class_of(s)->id;
      EMIT("if (to->f_%s) from_cs%d((c%d *)to->f_%s, &%s, line, by);\nelse to->f_%s = new_cs%d(&%s, line, by);\n", s->name, inner, inner, s->name, v, s->name, inner, v);
      continue;
    }
    const char *made = c_from(s, v, s->size ? text_format("%lld", (long long)s->size) : NULL, "by"), *old = new_name();
    if (is_counted(t)) EMIT("%s %s = to->f_%s;\nto->f_%s = %s;\n%s(%s);\n", c_type(t), old, s->name, s->name, made, c_drop(t), old);
    else EMIT("to->f_%s = %s;\n", s->name, made);
  }
  EMIT("}\n");
  EMIT("static an_head *new_cs%d(const cs%d *from, int line, const char *by) {\nan_head *made = an_new(%s, sizeof(c%d));\nfrom_cs%d((c%d *)made, from, line, by);\nreturn made;\n}\n", id, id, type_ref(c->type), id, id, id);
}

// ---------- The C function itself ----------

static int c_number(const Fn *fn) {
  int i = 0;
  while (program->fns[i] != fn) i++;
  return i;
}

// Makes the C function known with this name: a function of a .a file, or a pointer to one in a .dll file.
static const char *c_find(const Fn *fn) {
  const CLibrary *l = fn->library;
  if (l->is_archive) return text_format("c%d_from_c", c_number(fn));
  EMIT("static %s (*function)(", c_result_type(fn));
  c_inputs(fn);
  EMIT(");\nif (!function) function = (__typeof__(function))an_c_find(&library%d, \"%s\", line);\n", l->number, fn->name);
  return "function";
}

static void c_from_archive(const Fn *fn) {
  if (!fn->library->is_archive) return;
  EMIT("extern %s c%d_from_c(", c_result_type(fn), c_number(fn));
  c_inputs(fn);
  EMIT(") __asm__(\"%s\");\n", fn->name);
}

// handle Shape closed by shape_close
static void c_closer(const Class *c) {
  EMIT("\n");
  c_from_archive(c->close);
  EMIT("static void shut%d(void *address) {\nint line = 0;\n(void)line;\n", c->id);
  const char *function = c_find(c->close);
  EMIT("%s(address);\n}\nstatic void end%d(an_head *h) { an_c_end(h); }\n", function, c->id);
}

static void c_structs(void) {
  for (int i = 0; i < program->class_count; i++) if (program->classes[i]->is_struct) c_struct(program->classes[i]);
  for (int i = 0; i < program->class_count; i++) if (program->classes[i]->close) c_closer(program->classes[i]);
}

// The size of bytes(16) or bytes(length). `names`: the values of the inputs
static const char *c_room(const CShape *s, const char *const *names, const char *by) {
  if (!s->size_from) return text_format("%lld", (long long)s->size);
  return text_format("an_c_room(%s, line, \"%s\", %s)", names[s->size_from - 1], s->size_name, by);
}

// What C calls. The function of the program can only run while the C function runs that got it.
static void c_call_back(const Fn *fn, int number, int at) {
  const CShape *s = &fn->shapes[at];
  const Type *result = s->type->result;
  const char *by = text_format("\"%s\"", fn->name), **names = mem(sizeof *names * (size_t)(s->input_count + 1));
  EMIT("\nstatic an_c_slot slot%d_%d;\nstatic %s call%d_%d(", number, at, s->result ? c_value_type(s->result) : "void", number, at);
  for (int i = 0; i < s->input_count; i++) EMIT("%s%s a%d", i ? ", " : "", c_input_type(&s->inputs[i]), i);
  EMIT("%s) {\nan_head *self = an_c_call(&slot%d_%d, \"%s\", %s);\nint line = slot%d_%d.line;\n(void)line;\n", s->input_count ? "" : "void", number, at, s->name, by, number, at);
  for (int pass = 0; pass < 2; pass++) // numbers first, because they can be the size of others
    for (int i = 0; i < s->input_count; i++) {
      const CShape *in = &s->inputs[i];
      if (has_c_size(in) != (pass == 1)) continue;
      const char *v = text_format(in->way == C_IN ? "(*a%d)" : "a%d", i);
      if (in->way == C_IN && c_maybe(in)) {
        names[i] = new_name();
        EMIT("an_head *%s = a%d ? new_cs%d(a%d, line, %s) : NULL;\n", names[i], i, c_class_of(in)->id, i, by);
        continue;
      }
      if (in->way == C_IN) EMIT("if (!a%d) an_c_stop(line, \"The C function `%%s` gave nothing for the input `%%s`\", %s, \"%s\");\n", i, by, in->name);
      names[i] = c_from(in, v, has_c_size(in) ? c_room(in, names, by) : NULL, by);
    }
  if (s->result) EMIT("%s result = ", c_type(result));
  EMIT("(%s((an_fn *)self)->code)(self", function_cast(s->type));
  for (int i = 0; i < s->input_count; i++) EMIT(", %s", names[i]);
  EMIT(");\n");
  for (int i = s->input_count - 1; i >= 0; i--) if (is_counted(s->inputs[i].type)) EMIT("%s(%s);\n", c_drop(s->inputs[i].type), names[i]);
  if (s->result) {
    CShape answer = *s->result;
    answer.name = s->name;
    const char *made = c_to(&answer, "result", by, NULL);
    if (is_counted(result)) EMIT("%s(result);\n", c_drop(result));
    EMIT("return %s;\n", made);
  }
  EMIT("}\n");
}

static void c_function(const Fn *fn, int number) {
  int count = fn->shape_count, texts = 0, results = 0;
  const char *by = text_format("\"%s\"", fn->name), **args = mem(sizeof *args * (size_t)(count + 1)), **names = mem(sizeof *names * (size_t)(count + 1));
  for (int i = 0; i < count; i++) {
    if (fn->shapes[i].kind == C_CALL) c_call_back(fn, number, i);
    if (fn->shapes[i].way != C_OUT) texts += c_texts(&fn->shapes[i]);
  }
  EMIT("\n");
  c_from_archive(fn);
  fn_start(fn);
  EMIT(" {\n");
  const char *function = c_find(fn);
  if (texts) EMIT("an_str *kept[%d];\nint keep = 0;\n", texts);

  for (int i = 0; i < count; i++) {
    const CShape *s = &fn->shapes[i];
    names[i] = s->way == C_OUT ? NULL : text_format(s->way == C_VAR && s->kind != C_STRUCT ? "(*%s)" : "%s", var_name(fn->inputs[s->place].var));
  }
  for (int i = 0; i < count; i++) {
    const CShape *s = &fn->shapes[i];
    const char *v = names[i];
    if (s->way == C_OUT && has_c_size(s)) {
      EMIT("int64_t room%d = %s;\nan_str *out%d = an_c_empty(room%d * %s);\n", i, c_room(s, names, by), i, i, s->is_list ? text_format("(int64_t)sizeof(%s)", c_kinds[s->kind].c) : s->kind == C_TEXT16 ? "2" : "1");
      args[i] = text_format("out%d->data", i);
    } else if (s->way == C_OUT) {
      EMIT("%s out%d;\nmemset(&out%d, 0, sizeof out%d);\n", c_value_type(s), i, i, i);
      args[i] = text_format("&out%d", i);
    } else if (s->kind == C_BYTES) {
      if (s->way == C_VAR) EMIT("an_own_bytes(&%s);\n", v);
      args[i] = text_format("%s->data", v);
    } else if (s->is_list) {
      EMIT("an_str *list%d = an_c_pack(%s, %d, line, \"%s\", %s);\n", i, v, s->kind, s->name, by);
      args[i] = text_format("list%d->data", i);
    } else if (s->kind == C_CALL) {
      EMIT("an_c_slot before%d = slot%d_%d;\nslot%d_%d = (an_c_slot){%s, line, an_now};\n", i, number, i, number, i, v);
      args[i] = text_format("(void *)call%d_%d", number, i);
    } else if (s->way == C_IN && c_maybe(s)) {
      EMIT("cs%d part%d;\nif (%s) to_cs%d(&part%d, (c%d *)%s, %s, line, %s);\n", c_class_of(s)->id, i, v, c_class_of(s)->id, i, c_class_of(s)->id, v, texts ? "kept, &keep" : "NULL, NULL", by);
      args[i] = text_format("%s ? &part%d : NULL", v, i);
    } else if (s->way) {
      const char *made = c_to(s, v, by, texts ? "&keep" : NULL);
      EMIT("%s part%d = %s;\n", c_value_type(s), i, made);
      args[i] = text_format("&part%d", i);
    } else if (s->kind == C_HANDLE && c_class_of(s)->close == fn) {
      EMIT("void *part%d = an_c_take(%s, line, \"%s\", %s);\n", i, v, c_class_of(s)->name, by); // now it is closed, and nothing closes it again
      args[i] = text_format("part%d", i);
    } else args[i] = c_to(s, v, by, texts ? "&keep" : NULL);
  }

  if (fn->gives) EMIT("%s result = ", c_result_type(fn));
  EMIT("%s(", function);
  for (int i = 0; i < count; i++) EMIT("%s%s", i ? ", " : "", args[i]);
  EMIT(");\n");

  for (int i = count - 1; i >= 0; i--) if (fn->shapes[i].kind == C_CALL) EMIT("slot%d_%d = before%d;\n", number, i, i);
  for (int i = 0; i < count; i++) {
    const CShape *s = &fn->shapes[i];
    if (s->way == C_VAR && s->kind == C_STRUCT) EMIT("from_cs%d((c%d *)%s, &part%d, line, %s);\n", c_class_of(s)->id, c_class_of(s)->id, names[i], i, by);
    else if (s->way == C_VAR && s->is_list) {
      const char *made = c_from(s, text_format("list%d->data", i), text_format("%s->len", names[i]), by);
      EMIT("an_drop(%s);\n%s = %s;\n", names[i], names[i], made);
    } else if (s->way == C_VAR && s->kind != C_BYTES) {
      const char *made = c_from(s, text_format("part%d", i), NULL, by);
      EMIT("%s = %s;\n", names[i], made);
    } else if (s->way == C_OUT && !has_c_size(s)) names[i] = c_from(s, text_format("out%d", i), NULL, by);
  }
  for (int i = 0; i < count; i++) {
    const CShape *s = &fn->shapes[i];
    if (s->way != C_OUT || !has_c_size(s)) continue;
    if (s->kind == C_BYTES) {
      names[i] = text_format("out%d", i);
      continue;
    }
    names[i] = c_from(s, text_format("%sout%d->data", s->kind == C_TEXT16 && !s->is_list ? "(uint16_t *)" : "", i), text_format("room%d", i), by);
    EMIT("an_release(out%d);\n", i);
  }
  const char *first = fn->gives ? c_from(fn->gives, "result", has_c_size(fn->gives) ? c_room(fn->gives, names, by) : NULL, by) : NULL; // before the texts go, because it can be one of them
  if (texts) EMIT("while (keep) an_release(kept[--keep]);\n");
  for (int i = 0; i < count; i++) if (fn->shapes[i].is_list && fn->shapes[i].way != C_OUT) EMIT("an_release(list%d);\n", i);

  if (is_many(fn->result)) {
    const Class *c = fn->result->class;
    EMIT("an_head *all = an_new(%s, sizeof(c%d));\n", type_ref(fn->result), c->id);
    if (first) EMIT("((c%d *)all)->f_%s = %s;\n", c->id, c->fields[results++]->name, first);
    for (int i = 0; i < count; i++) if (fn->shapes[i].way == C_OUT) EMIT("((c%d *)all)->f_%s = %s;\n", c->id, c->fields[results++]->name, names[i]);
    first = "all";
  }
  for (int i = 0; !first && i < count; i++) if (fn->shapes[i].way == C_OUT) first = names[i];
  if (first) EMIT("return %s;\n", first);
  EMIT("}\n");
}
