// What a package may do: "may": ["internet"] in asaan.json. Part of check.c.
// Every use of files, the internet and so on stands somewhere in the code. When that place is in the files of a package,
// the package needs the right for it. So it does not matter how the code is reached: by its name, through a function as
// a value, an interface, a generic function or another package. What the program itself gives to a package, such as a
// function that reads a file, stands in the code of the program.

// The parts of Asaan that are written in Asaan. Their own code is not in a package, so using them counts.
static unsigned rights_of_own(int file) {
  static const struct { const char *name; unsigned rights; } own[] = {
    {"ai", MAY_INTERNET | MAY_FILES}, {"firebase", MAY_INTERNET | MAY_FILES}, {"login", MAY_INTERNET}, {"markdown", MAY_FILES}, {"net", MAY_INTERNET},
    {"notify", MAY_INTERNET | MAY_DATABASE | MAY_EMAIL}, {"redis", MAY_INTERNET}, {"storage", MAY_INTERNET | MAY_FILES}, {"pictures", MAY_INTERNET | MAY_FILES}, {"supabase", MAY_INTERNET},
    {"talk", MAY_ALL}, {"system", MAY_ALL}, {"work", MAY_ALL}, {"video", MAY_FILES | MAY_PROGRAMS}, {"big", 0}, {"editor", 0}, {"qr", 0},
  };
  if (!is_own_file(file)) return 0;
  const char *name = files[file].name + strlen(OWN_FOLDER);
  for (size_t i = 0; i < sizeof own / sizeof *own; i++)
    if (!strncmp(name, own[i].name, strlen(own[i].name)) && !strcmp(name + strlen(own[i].name), LANG_EXT)) return own[i].rights;
  return MAY_ALL; // a new one, until somebody writes it in this list
}

static unsigned rights_of_library(const LibFn *f) {
  if (!strcmp(f->on, "zip") || !strcmp(f->on, "disk") || !strcmp(f->on, "word")) return MAY_FILES;
  if (!strcmp(f->on, "excel") || !strcmp(f->on, "pdf")) return f->flags & L_WAITS && strcmp(f->name, "from") ? MAY_FILES : 0;
  if (!strcmp(f->on, "sock") || !strcmp(f->on, "aicore")) return MAY_INTERNET;
  if (!strcmp(f->on, "talker") || !strcmp(f->on, "ground") || !strcmp(f->on, "worker")) return MAY_ALL;
  return f->flags & L_WAITS && strcmp(f->on, "string") && strcmp(f->on, "bytes") && strcmp(f->on, "image") ? MAY_ALL : 0; // a new one
}

static unsigned rights_of(const Node *n) {
  unsigned rights = 0;
  if (n->fn && n->fn->js_library) return is_own_file(file_of(n->fn->loc.pos)) ? 0 : MAY_INTERNET; // asaan/editor and asaan/qr send nothing
  if (n->fn && !n->fn->library) rights |= rights_of_own(file_of(n->fn->loc.pos));
  if (n->kind == N_NEW && n->class) rights |= rights_of_own(file_of(n->class->loc.pos));
  switch (n->kind) {
    case N_FILE: return MAY_FILES;
    case N_HTTP: return MAY_INTERNET;
    case N_DB: case N_DATABASE: case N_AUTH: return MAY_DATABASE;
    case N_CODE: return n->flag ? 0 : MAY_INTERNET; // js"...": it can send what the visitor writes
    case N_SERVER: return n->name && (!strcmp(n->name, "send_file") || !strcmp(n->name, "send_zip") || !strcmp(n->name, "save") || !strncmp(n->name, "upload_save", 11)) ? MAY_FILES : 0;
    case N_LIBRARY: return rights | (n->lib ? rights_of_library(n->lib) : 0);
    case N_MORE:
      switch (n->op) {
        case MORE_RUN: return MAY_PROGRAMS;
        case MORE_EMAIL: return MAY_EMAIL;
        case MORE_IMAGE_READ: case MORE_IMAGE_SAVE: case MORE_PDF_SAVE: case MORE_PDF_FONT: case MORE_EXCEL_READ: case MORE_EXCEL_WRITE: return MAY_FILES;
        case MORE_VISIT: return MAY_ALL;
        default: return 0;
      }
    case N_CALL: case N_METHOD:
      switch (n->builtin) {
        case B_ENV: return MAY_SETTINGS;
        case B_RAW: case B_SCRIPT: case B_STYLESHEET: case B_HEAD_LINK: return MAY_INTERNET;
        case B_CHOOSE_FILE: case B_CHOOSE_SAVE_FILE: case B_CHOOSE_PHOTO: case B_CAMERA: case B_RECORD: return MAY_FILES;
        default: return rights;
      }
    default: return rights;
  }
}

typedef struct { const char *package; unsigned used, told; Loc loc; } PackageUse;
static PackageUse *package_uses;
static int package_use_count, package_use_cap;

static void use_rights(const Node *n, unsigned rights) {
  int file = rights && used_package_count ? file_of(n->loc.pos) : 0;
  const Need *need = file ? package_need(file) : NULL;
  if (!need) return;
  PackageUse *u = package_uses;
  while (u < package_uses + package_use_count && strcmp(u->package, need->name)) u++;
  if (u == package_uses + package_use_count) {
    LIST_ADD(package_uses, package_use_count, package_use_cap, ((PackageUse){.package = need->name, .loc = n->loc}));
    u = &package_uses[package_use_count - 1];
  }
  u->used |= rights;
  unsigned wrong = need->has_may ? rights & ~need->may & ~u->told : 0;
  if (!wrong) return;
  u->told |= wrong;
  error_at(n->loc, text_format("Look at its code first. Then run: " LANG " allow %s %s", need->name, rights_text(wrong, " ")),
           "The package `%s` uses %s, but %s", need->name, rights_text(wrong, ", "), need->may ? text_format("it may only use: %s", rights_text(need->may, ", ")) : "nobody has allowed that");
}

// An asaan.json from before the rights has no "may". Then it is only a warning, at the start of the program.
static void check_old_packages(void) {
  for (int i = 0; i < package_use_count; i++) {
    const PackageUse *u = &package_uses[i];
    const Need *need = package_need(file_of(u->loc.pos));
    if (need && !need->has_may) warn_at((Loc){0, 1}, text_format("Look at its code. Then write down what it may use: " LANG " allow %s %s", u->package, rights_text(u->used, " ")),
                                        "The package `%s` uses %s, and " PROJECT_FILE " does not say that it may", u->package, rights_text(u->used, ", "));
  }
}
