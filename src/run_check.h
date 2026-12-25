// program.run("git", ["log", "-1"]): another program, on the server. Part of check.c. The work is done in runtime/program_run.h.

Class run_class; // what it gives
static Field run_code = {.name = "code", .type = &type_int, .class = &run_class};
static Field run_text = {.name = "text", .type = &type_string, .class = &run_class};
static Field run_errors = {.name = "errors", .type = &type_string, .class = &run_class};
static Field *run_fields[] = {&run_code, &run_text, &run_errors};

static void start_run_class(void) {
  run_class = (Class){.name = "ProgramResult", .fields = run_fields, .field_count = 3, .order = 2};
  run_class.type = named_type("ProgramResult", (Loc){0, 1}, JSON_FILE);
  run_class.type->kind = TY_CLASS;
  run_class.type->class = &run_class;
}

#define RUN_HELP "Write it like: let result = try await program.run(\"git\", [\"log\", \"-1\"])"

// The text of a value that is written in the code, or NULL. A constant is a copy of its value here.
static const char *written_text(const Node *n) {
  if (n->kind == N_STRING && n->item_count == 1) n = n->items[0];
  if (n->kind == N_STRING && !n->item_count) return "";
  return n->kind == N_TEXT ? n->name : NULL;
}

static bool has_ending(const char *s, const char *end) {
  size_t n = strlen(s), m = strlen(end);
  for (size_t i = 0; n > m && i < m; i++) if ((s[n - m + i] | 32) != (end[i] | 32)) return false;
  return n > m;
}

static void check_program_name(const Node *n) {
  static const char *const scripts[] = {".bat", ".cmd", ".ps1", ".vbs", ".js", ".com", ".sh", ".py", ".msi"};
  static const char *const shells[] = {"cmd", "powershell", "pwsh", "bash", "sh", "wsl", "wscript", "cscript", "mshta"};
  const char *name = written_text(n);
  if (!name) {
    error_at(n->loc, "Write the name in the code, like: program.run(\"git\", words). Only the words after it can come from a value.", "The name of the program must be plain text, so that a visitor can never choose it");
    return;
  }
  const char *last = name;
  for (const char *c = name; *c; c++) {
    if (*c == '/' || *c == '\\') last = c + 1;
    if ((unsigned char)*c < 32 || *c == 127 || strchr("<>\"|?*", *c)) {
      error_at(n->loc, RUN_HELP, "The name of the program is not correct");
      return;
    }
  }
  if (!*last) {
    error_at(n->loc, RUN_HELP, "The name of the program is empty");
    return;
  }
  if (last == name && strchr(name, ' ')) error_at(n->loc, "Put each word after the name in the list, like: program.run(\"git\", [\"log\", \"-1\"])", "The name of the program cannot have a space");
  for (size_t i = 0; i < sizeof scripts / sizeof *scripts; i++)
    if (has_ending(name, scripts[i])) {
      const char *help = i < 2 ? "Windows reads the words of a .bat or .cmd file as commands, so they are not safe. Run the .exe that the file starts." : "Run the .exe that can read this file, and give the file as a word, like: program.run(\"python\", [\"report.py\"])";
      error_at(n->loc, help, "`program.run` cannot start a `%s` file", scripts[i]);
      return;
    }
  for (size_t i = 0; i < sizeof shells / sizeof *shells; i++) {
    size_t len = strlen(shells[i]);
    if (!strncasecmp(last, shells[i], len) && (!last[len] || !strcasecmp(last + len, ".exe"))) warn_at(n->loc, "Start the program that you need directly. Never give text of a visitor to this one.", "`%s` runs its words as commands", shells[i]);
  }
}

static Type *check_run(Node *n) {
  enum { NAME, WORDS, FOLDER, TIMEOUT, COUNT }; // the same order as in generate_more.h
  static const char *const parts[] = {NULL, NULL, "folder", "timeoutMs"};
  takes_time(n, "program.run");
  bool right = n->kind == N_METHOD && !n->flag && !n->declared && n->arg_count && !n->args[0].name;
  Arg *inputs = mem(sizeof *inputs * COUNT);
  for (int i = 0; i < n->arg_count && right; i++) {
    int k = n->args[i].name ? FOLDER : i;
    while (n->args[i].name && k < COUNT && strcmp(parts[k], n->args[i].name)) k++;
    right = k < COUNT && (n->args[i].name || k <= WORDS) && !inputs[k].value;
    if (right) inputs[k] = n->args[i];
  }
  if (!right) {
    check_args_only(n);
    error_at(n->loc, RUN_HELP ". It can also have folder and timeoutMs", "`program.run` is not used correctly");
    fail_seen = true;
    return run_class.type;
  }
#ifndef _WIN32
  error_at(n->loc, "Run this program on Windows.", "`program.run` only works on Windows for now");
#endif
  if (!current) error_at(n->loc, NULL, "`program.run` cannot be used in a default value");
  n->args = inputs;
  n->arg_count = COUNT;
  int before = mistakes();
  check_arg(n, NAME, &type_string);
  if (mistakes() == before) check_program_name(inputs[NAME].value);
  if (inputs[WORDS].value) {
    Type *t = check_needed(inputs[WORDS].value, list_of(&type_string));
    if (t->kind == TY_STRING) error_at(inputs[WORDS].loc, "Write each word as its own text in a list, like: [\"log\", \"-1\"]. Then text of a visitor always stays one word.", "The words for the program must be a list");
    else require(inputs[WORDS].value, list_of(&type_string));
  }
  if (inputs[FOLDER].value) check_arg(n, FOLDER, &type_string);
  if (inputs[TIMEOUT].value) check_arg(n, TIMEOUT, &type_int);
  uses_task = uses_std = uses_run = true;
  n->a = NULL;
  can_fail(n, "`program.run`");
  return more(n, MORE_RUN, run_class.type);
}
