// The ready class `Pdf`: let doc = Pdf("Invoice"), doc.text("..."), try await doc.save("a.pdf"). Part of check.c.
// The code is written by pdf_generate.h, and the work is done in runtime/pdf.h.

Class pdf_class;
#define PDF_FIELD(name_, type_) static Field pdf_##name_ = {.name = #name_, .type = &type_, .is_private = true, .class = &pdf_class}
PDF_FIELD(title, type_string);
PDF_FIELD(content, type_string);
PDF_FIELD(starts, type_string);
PDF_FIELD(problem, type_string);
PDF_FIELD(used, type_int);
PDF_FIELD(pages, type_int);
PDF_FIELD(line, type_int);
PDF_FIELD(y, type_float);
PDF_FIELD(files, type_nothing); // a list of texts, see start_pdf_class
PDF_FIELD(slots, type_string);
PDF_FIELD(signs, type_string);
PDF_FIELD(index, type_string);
PDF_FIELD(letters, type_string);
PDF_FIELD(own, type_int);
PDF_FIELD(ownBold, type_int);
PDF_FIELD(slotCount, type_int);
PDF_FIELD(signCount, type_int);
PDF_FIELD(letterCount, type_int);
static Field *pdf_fields[] = {&pdf_title, &pdf_content, &pdf_starts, &pdf_problem, &pdf_used, &pdf_pages, &pdf_line, &pdf_y, &pdf_files, &pdf_slots, &pdf_signs, &pdf_index, &pdf_letters,
                             &pdf_own, &pdf_ownBold, &pdf_slotCount, &pdf_signCount, &pdf_letterCount}; // the same as an_pdf in runtime/pdf.h

static void start_pdf_class(void) {
  pdf_files.type = list_of(&type_string);
  pdf_class = (Class){.name = "Pdf", .fields = pdf_fields, .field_count = sizeof pdf_fields / sizeof *pdf_fields, .order = 2};
  pdf_class.type = named_type("Pdf", (Loc){0, 1}, JSON_FILE);
  pdf_class.type->kind = TY_CLASS;
  pdf_class.type->class = &pdf_class;
}

// Pdf("Invoice 12")
static Type *check_pdf_new(Node *n) {
  uses_std = uses_pdf = true;
  if (n->arg_count != 1 || (n->args[0].name && strcmp(n->args[0].name, "title")) || n->flag) {
    check_args_only(n);
    error_at(n->loc, "Write its title: let doc = Pdf(\"Invoice 12\")", "`Pdf` is not used correctly");
    return pdf_class.type;
  }
  check_arg(n, 0, &type_string);
  n->a = NULL;
  return more(n, MORE_PDF_NEW, pdf_class.type);
}

// The letter is the type of an input: s string, n int or float, b bool, h list of string, r list of rows. After `needed` inputs, the others need their names.
typedef struct { const char *name, *inputs[4]; int needed; const char *usage; } PdfCall;
static const PdfCall pdf_calls[] = { // in the order of MORE_PDF_...
  {"heading", {"s:text", "n:size", "s:align"}, 1, "doc.heading(\"Invoice 12\"), or: doc.heading(\"Invoice 12\", size: 24, align: \"center\")"},
  {"text", {"s:text", "n:size", "b:bold", "s:align"}, 1, "doc.text(\"Hello\"), or: doc.text(\"Hello\", size: 14, bold: true, align: \"right\")"},
  {"table", {"h:header", "r:rows"}, 2, "doc.table([\"Item\", \"Price\"], [[\"Pen\", \"2.50\"], [\"Book\", \"10.00\"]])"},
  {"line", {NULL}, 0, "doc.line()"},
  {"space", {"n:points"}, 1, "doc.space(10)"},
  {"newPage", {NULL}, 0, "doc.newPage()"},
  {"font", {"s:path", "s:bold"}, 1, "try await doc.font(\"fonts/My.ttf\"), or: try await doc.font(\"fonts/My.ttf\", bold: \"fonts/My-Bold.ttf\")"},
  {"save", {"s:path"}, 1, "try await doc.save(\"invoice.pdf\")"},
  {"toBytes", {NULL}, 0, "let data = try doc.toBytes()"},
};

static Type *check_pdf_part(Node *n) {
  int k = 0, count = sizeof pdf_calls / sizeof *pdf_calls, limit = 3;
  const char *best = NULL;
  for (; k < count && strcmp(pdf_calls[k].name, n->name); k++) closer(n->name, pdf_calls[k].name, &best, &limit);
  if (k == count) {
    check_args_only(n);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    error_at(n->loc2, best ? text_format("Did you mean `%s`?", best) : "A `Pdf` has: heading, text, table, line, space, newPage, font, save and toBytes.", "`Pdf` has nothing called `%s`", n->name);
    return &type_error;
  }
  const PdfCall *call = &pdf_calls[k];
  bool font = !strcmp(call->name, "font"), save = font || !strcmp(call->name, "save"), bytes = !strcmp(call->name, "toBytes"), right = n->kind == N_METHOD && !n->flag && !n->declared;
  int most = 0;
  while (most < 4 && call->inputs[most]) most++;
  Arg *given = mem(sizeof *given * 4);
  for (int i = 0; i < n->arg_count; i++) {
    int at = n->args[i].name ? 0 : i < call->needed ? i : most;
    while (n->args[i].name && at < most && strcmp(call->inputs[at] + 2, n->args[i].name)) at++;
    if (at >= most || given[at].value) right = false;
    else given[at] = n->args[i];
  }
  for (int i = 0; i < call->needed; i++) right &= given[i].value != NULL;
  if (!right) {
    check_args_only(n);
    if (awaited == n) awaited = NULL;
    fail_seen |= save || bytes;
    error_at(n->loc, text_format("Write it like: %s", call->usage), "`%s` of a `Pdf` is not used correctly", n->name);
    return bytes ? &type_bytes : &type_nothing;
  }
  n->args = given;
  n->arg_count = most;
  if (save) takes_time(n, call->name);
  for (int i = 0; i < most; i++) {
    if (!given[i].value) continue;
    char type = *call->inputs[i];
    if (type == 'n') {
      Type *t = check_needed(given[i].value, &type_float);
      if (t->kind != TY_INT) require(given[i].value, &type_float);
    } else check_arg(n, i, type == 's' ? &type_string : type == 'b' ? &type_bool : type == 'h' ? list_of(&type_string) : list_of(list_of(&type_string)));
  }
  uses_std = uses_pdf = true;
  if (save || bytes) can_fail(n, font ? "`font`" : save ? "`save`" : "`toBytes`");
  return more(n, (MoreCall)(MORE_PDF_HEADING + k), bytes ? &type_bytes : &type_nothing);
}
