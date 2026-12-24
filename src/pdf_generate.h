// The C code of the ready class `Pdf`, see pdf_check.h. Part of generate.c.
static Value call_pdf(Node *n) {
  static const char *const names[] = {"heading", "text_of", "table", "line_across", "space", "new_page", "font", "save", "bytes"};
  const char *name = new_name();
  int line = place_of(n->loc.pos);
  if (n->op == MORE_PDF_NEW) {
    Value title = value(n->args[0].value);
    EMIT("an_head *%s = an_pdf_new(%s, %s, %s, %d);\n", name, type_ref(n->type), type_ref(list_of(&type_string)), title.c, line);
    done_with(title, &type_string);
    return hold(name, n->type);
  }
  Value doc = value(n->a), inputs[4];
  for (int i = 0; i < n->arg_count; i++) if (n->args[i].value) inputs[i] = value(n->args[i].value);
  bool bytes = n->op == MORE_PDF_BYTES;
  if (bytes) EMIT("an_str *%s = ", name);
  EMIT("an_pdf_%s((an_head *)%s", names[n->op - MORE_PDF_HEADING], doc.c);
  for (int i = 0; i < n->arg_count; i++) {
    const char *normal = n->op == MORE_PDF_HEADING && i == 1 ? "20" : n->op == MORE_PDF_TEXT && i == 1 ? "11" : n->op == MORE_PDF_TEXT && i == 2 ? "false" : "NULL";
    EMIT(", %s", n->args[i].value ? inputs[i].c : normal);
  }
  if (!bytes) EMIT(", %d", line);
  EMIT(");\n");
  for (int i = n->arg_count - 1; i >= 0; i--) if (n->args[i].value) done_with(inputs[i], n->args[i].value->type);
  done_with(doc, n->a->type);
  if (n->fails) check_failure();
  return bytes ? hold(name, n->type) : (Value){"", PLAIN};
}
