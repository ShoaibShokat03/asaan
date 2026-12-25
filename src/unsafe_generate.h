// Calls of C code. Part of generate.c. Each C function gets a normal function around it, which checks and changes the values.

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
  [C_STRING] = {"const char *", 0, 0, 0}, [C_BYTES] = {"const void *", 0, 0, 0}, [C_HANDLE] = {"void *", 0, 0, 0},
};

static const Class *handle_class(const Type *t) { return t->kind == TY_OPTIONAL ? t->item->class : t->class; }

static void c_inputs(const Fn *fn) {
  for (int i = 0; i < fn->input_count; i++) EMIT("%s%s", i ? ", " : "", c_kinds[fn->inputs[i].c_type].c);
  if (!fn->input_count) EMIT("void");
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

static void c_function(const Fn *fn, int number) {
  const CLibrary *l = fn->library;
  const char *result = c_kinds[fn->c_result].c;
  bool gives = fn->c_result != C_NONE;
  EMIT("\n");
  if (l->is_archive) {
    EMIT("extern %s c%d_from_c(", result, number);
    c_inputs(fn);
    EMIT(") __asm__(\"%s\");\n", fn->name);
  }
  fn_start(fn);
  EMIT(" {\n");
  if (!l->is_archive) {
    EMIT("static %s (*function)(", result);
    c_inputs(fn);
    EMIT(");\nif (!function) function = (__typeof__(function))an_c_find(&library%d, \"%s\", line);\n", l->number, fn->name);
  }
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    const char *v = var_name(in->var);
    CType t = in->c_type;
    if (c_kinds[t].least) EMIT("if (%s < %s%s) an_c_wrong(line, \"The value of `%s` must be %s for the C function `%s`\");\n", v, c_kinds[t].least, t == C_UINT64 ? "" : text_format(" || %s > %s", v, c_kinds[t].most), in->name, c_kinds[t].range, fn->name);
    if (t == C_FLOAT32) EMIT("if (%s < -FLT_MAX || %s > FLT_MAX) an_c_wrong(line, \"The value of `%s` is too big for the C function `%s`\");\n", v, v, in->name, fn->name);
    if (t == C_STRING) EMIT("an_str *text%d = an_c_text(%s, line, \"%s\", \"%s\");\n", i, v, in->name, fn->name);
  }
  if (gives) EMIT("%s result = ", result);
  EMIT("%s(", l->is_archive ? text_format("c%d_from_c", number) : "function");
  for (int i = 0; i < fn->input_count; i++) {
    const Input *in = &fn->inputs[i];
    const char *v = var_name(in->var);
    if (i) EMIT(", ");
    if (in->c_type == C_STRING) EMIT("text%d ? text%d->data : NULL", i, i);
    else if (in->c_type == C_BYTES) EMIT("%s->data", v);
    else if (in->c_type == C_HANDLE) EMIT("%s ? (void *)(intptr_t)((c%d *)%s)->f_address : NULL", v, handle_class(in->type)->id, v);
    else EMIT("(%s)%s", c_kinds[in->c_type].c, v);
  }
  EMIT(");\n");
  bool maybe = fn->result->kind == TY_OPTIONAL;
  if (fn->c_result == C_STRING) EMIT("an_str *text = an_c_result(result, %s, line, \"%s\");\n", maybe ? "true" : "false", fn->name); // before the inputs go, because it can be one of them
  for (int i = fn->input_count - 1; i >= 0; i--) if (fn->inputs[i].c_type == C_STRING) EMIT("an_release(text%d);\n", i);
  switch (fn->c_result) {
    case C_NONE: break;
    case C_STRING: EMIT("return text;\n"); break;
    case C_HANDLE: {
      const Class *c = handle_class(fn->result);
      if (maybe) EMIT("if (!result) return NULL;\n");
      else EMIT("if (!result) an_c_wrong(line, \"The C function `%s` gave nothing back. If that can happen, write its result as `%s?`\");\n", fn->name, c->name);
      EMIT("an_head *made = an_new(%s, sizeof(c%d));\n((c%d *)made)->f_address = (int64_t)(intptr_t)result;\nreturn made;\n", type_ref(c->type), c->id, c->id);
      break;
    }
    case C_UINT64: EMIT("if (result > INT64_MAX) an_c_wrong(line, \"The number from the C function `%s` is too big for an int\");\nreturn (int64_t)result;\n", fn->name); break;
    case C_FLOAT32: case C_FLOAT64: EMIT("if (!(result >= -DBL_MAX && result <= DBL_MAX)) an_c_wrong(line, \"The C function `%s` gave something that is not a number\");\nreturn result;\n", fn->name); break;
    default: EMIT("return result;\n");
  }
  EMIT("}\n");
}
