// The C code of excel.read, excel.from, excel.write and excel.toBytes, see excel_check.h. Part of generate.c.
static Value call_excel(Node *n) {
  const char *name = new_name();
  int line = place_of(n->loc.pos), first = n->op == MORE_EXCEL_WRITE;
  Value *inputs = mem(sizeof *inputs * (size_t)n->arg_count);
  for (int i = 0; i < n->arg_count; i++) inputs[i] = value(n->args[i].value);
  if (n->op == MORE_EXCEL_READ || n->op == MORE_EXCEL_FROM) EMIT("an_list *%s = an_excel_%s(%s, %s, %s, %s, %d);\n", name, n->op == MORE_EXCEL_READ ? "read" : "from", type_ref(n->type), inputs[0].c, inputs[1].c, inputs[2].c, line);
  else {
    const char *sheets = new_name();
    EMIT("const an_excel_sheet %s[] = {", sheets);
    int count = 0;
    const char *widths = "NULL";
    for (int i = first; i < n->arg_count; i++) if (is_excel_widths(&n->args[i])) widths = inputs[i].c;
    for (int i = first; i < n->arg_count; i++) if (!is_excel_widths(&n->args[i])) count++, EMIT("{\"%s\", %s, %s}, ", n->args[i].name ? n->args[i].name : "Sheet1", type_ref(n->args[i].value->type), inputs[i].c);
    EMIT("};\n");
    if (first) EMIT("an_excel_write(%s, %s, %d, %s, %d);\n", inputs[0].c, sheets, count, widths, line);
    else EMIT("an_str *%s = an_excel_make(%s, %d, %s, false, %d);\n", name, sheets, count, widths, line);
  }
  for (int i = n->arg_count - 1; i >= 0; i--) done_with(inputs[i], n->args[i].value->type);
  check_failure();
  return first ? (Value){"", PLAIN} : hold(name, n->type);
}
