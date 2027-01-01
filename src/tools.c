// asaan new, asaan format, asaan check --json, and the commands for packages.
#include "editor.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#else
#include <unistd.h>
#endif

extern const char website_text[], accounts_text[], api_text[], app_text[], program_text[], package_text[]; // made by tools/embed.c

// Only makes new files. It never writes over one that is there.
static FILE *open_new(const char *path) {
#ifdef _WIN32
  int file = _wopen(wide(path), _O_CREAT | _O_EXCL | _O_WRONLY | _O_BINARY, _S_IREAD | _S_IWRITE);
  return file < 0 ? NULL : _fdopen(file, "wb");
#else
  return fopen(path, "wbx");
#endif
}

static void write_new(const char *folder, const char *name, const char *text) {
  const char *path = text_format("%s/%s", folder, name);
  FILE *f = open_new(path);
  size_t len = strlen(text);
  while (len > 1 && text[len - 1] == '\n' && text[len - 2] == '\n') len--; // embed adds one
  if (!f || fwrite(text, 1, len, f) != len || fclose(f)) stop("Cannot write the file ", path);
}

static int new_project(const char *name, const char *kind) {
  bool app = !strcmp(kind, "app"), program = app || !strcmp(kind, "program"), api = !strcmp(kind, "api"), login = !strcmp(kind, "login"), package = !strcmp(kind, "package");
  static const char *const devices[] = {"con", "prn", "aux", "nul", "com", "lpt"};
  if (!program && !api && !login && !package && strcmp(kind, "website")) stop("Choose website, login, api, app, program or package, not ", kind);
  size_t len = strlen(name);
  bool ok = len && len <= 100;
  for (const char *c = name; *c; c++) ok = ok && ((*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || (*c >= '0' && *c <= '9') || *c == '_' || (*c == '-' && c != name));
  if (!ok) stop("A name can only have letters, digits, - and _, such as my-shop. This is not a good name: ", name);
  for (size_t i = 0; i < sizeof devices / sizeof *devices; i++)
    if (len >= 3 && (name[0] | 32) == devices[i][0] && (name[1] | 32) == devices[i][1] && (name[2] | 32) == devices[i][2] && (i < 4 ? len == 3 : len == 4 && name[3] >= '0' && name[3] <= '9'))
      stop("Windows does not allow this name: ", name);
  if (package && !package_name_ok(name, len)) stop("The name of a package starts with a small letter, and has small letters, digits, - and _. This is not a good name: ", name);
  if (!make_folder(name)) stop("This folder already exists, or it cannot be made: ", name);
  if (package) {
    write_new(name, text_format("%s" LANG_EXT, name), package_text);
    write_new(name, PROJECT_FILE, text_format("{\n  \"name\": \"%s\",\n  \"version\": \"1.0.0\",\n  \"packages\": {}\n}\n", name));
    write_new(name, "README.md", text_format("# %s\n\n```js\nimport { greeting } from \"%s\"\n\nprint(greeting(\"Ali\"))\n```\n", name, name));
    write_new(name, ".gitignore", "packages/\n*.exe\n");
    new_agents(text_format("%s/", name));
    printf("Made the folder %s\n\nTry its tests:\n  cd %s\n  " LANG " test %s" LANG_EXT "\n\nUse it in another program on this computer:\n  " LANG " add ../%s\n", name, name, name, name);
    return 0;
  }
  new_agents(text_format("%s/", name));
  write_new(name, "main" LANG_EXT, app ? app_text : program ? program_text : api ? api_text : login ? text_format("// A website with %s", accounts_text + strlen("// Sample 12: ")) : website_text);
  write_new(name, ".gitignore", "# Private settings, saved data and finished programs\n.env\nai-log/\n*.db\n*.db-journal\n*.db-wal\n*.db-shm\n*.exe\n"
#ifndef _WIN32
    "/main\n"
#endif
    "\n# `asaan install` gets these again\npackages/\n");
  if (!program && !api && !login) write_new(name, ".env", "# Settings of this computer. The program reads them with env(\"SITE_NAME\"). Do not share this file.\nSITE_NAME=\"My notes\"\n");
  printf("Made the folder %s\n\nNow write:\n  cd %s\n  " LANG " %s main" LANG_EXT "\n", name, name, program ? "run" : "dev");
  if (app) puts("\nIt opens as a phone on this computer. For a real phone: " LANG " build apk main" LANG_EXT);
  if (!program) puts("\nThen open the address that it shows in your browser.");
  return 0;
}

// Puts the new text in the place of the old file in one step, so that it is never lost.
bool replace_file(const char *path, const Buf *text) {
  const char *next = text_format("%s.new", path);
  FILE *f = open_new(next);
  if (!f) return false;
  bool ok = fwrite(text->data, 1, text->len, f) == text->len;
  ok = !fclose(f) && ok;
#ifdef _WIN32
  bool there = file_exists(path), done = false;
  for (int i = 0; ok && !done && i < 40; i++) { // for a moment, a virus scanner or an editor can be reading it
    if (i) Sleep(25);
    done = there ? ReplaceFileW(wide(path), wide(next), NULL, REPLACEFILE_IGNORE_MERGE_ERRORS, NULL, NULL) : MoveFileW(wide(next), wide(path));
    DWORD why = done ? 0 : GetLastError();
    if (!done && why != ERROR_SHARING_VIOLATION && why != ERROR_ACCESS_DENIED && why != ERROR_UNABLE_TO_REMOVE_REPLACED && why != ERROR_LOCK_VIOLATION) break;
  }
  ok = ok && done;
#else
  ok = ok && !rename(next, path);
#endif
  if (!ok) remove_file(next);
  return ok;
}

// Is there a person? 0: at the keyboard, 1: at the screen
static bool has_person(int file) {
#ifdef _WIN32
  return _isatty(file);
#else
  return isatty(file);
#endif
}

#include "packages_install.h"

void sha_of(const void *const *parts, const size_t *sizes, int count, unsigned char out[32]) {
  Sha sha = {0};
  for (int i = 0; i < count; i++) if (sizes[i]) sha_add(&sha, parts[i], sizes[i]);
  const char *text = sha_text(&sha);
  unsigned byte;
  for (int i = 0; i < 32; i++) sscanf(text + 2 * i, "%2x", &byte), out[i] = (unsigned char)byte;
}
#include "android_install.h"

static int format_files(int count, char **paths, bool only_check) {
  int result = 0;
  for (int i = 0; i < count; i++) {
    int len;
    Buf out = {0};
    const char *text = read_main_file(paths[i], &len);
    if (!compile(paths[i], text, len, MODE_FORMAT, &out)) {
      fputs(error_text.data, stderr);
      result = 1;
    } else if (out.len == (size_t)len && !memcmp(out.data, text, out.len)) {
      if (!only_check) printf("%s is already good\n", paths[i]);
    } else if (only_check) {
      printf("%s needs: " LANG " format %s\n", paths[i], paths[i]);
      result = 1;
    } else if (replace_file(paths[i], &out)) printf("Formatted %s\n", paths[i]);
    else stop("Cannot write the file ", paths[i]);
  }
  if (only_check && !result) puts("The style is good");
  return result;
}

static void json_place(Buf *b, int pos, const char *line_name, const char *place_name) {
  int line = line_of(pos), column = 1;
  for (int i = files[file_of(pos)].lines[line - 1]; i < pos; i++) column += ((unsigned char)source.text[i] & 0xC0) != 0x80;
  buf_format(b, ",\"%s\":%d,\"%s\":%d", line_name, line, place_name, column);
}

// "More: asaan guide A104", at most three. A199 explains nothing, so it is left out.
void say_codes(void) {
  const char *seen[3];
  int count = 0;
  for (int i = 0; i < problem_count && count < 3; i++) {
    const Mistake *m = problems[i].is_warning ? NULL : mistake_of(problems[i].message);
    bool new_one = m && strcmp(m->code, "A199");
    for (int k = 0; k < count; k++) if (m && !strcmp(seen[k], m->code)) new_one = false;
    if (!new_one) continue;
    fprintf(stderr, count ? ", " LANG " guide %s" : "\nMore: " LANG " guide %s", m->code);
    seen[count++] = m->code;
  }
  if (count) fputs("\n", stderr);
}

// The form is written down in docs/editor.md. Only add to it.
static void json_problems(Buf *b, bool warnings) {
  bool any = false;
  for (int i = 0; i < problem_count; i++) {
    const Problem *p = &problems[i];
    if (p->is_warning != warnings) continue;
    const char *file = files[file_of(p->loc.pos)].path;
    int end = p->loc.pos + p->loc.len, last = files[file_of(p->loc.pos)].end;
    buf_text(b, any ? ",{\"file\":" : "{\"file\":");
    any = true;
    buf_json(b, file, strlen(file));
    json_place(b, p->loc.pos, "line", "column");
    json_place(b, end < last ? end : last > p->loc.pos ? last : p->loc.pos, "endLine", "endColumn");
    buf_text(b, ",\"message\":");
    buf_json(b, p->message, strlen(p->message));
    buf_text(b, ",\"help\":");
    if (p->help) buf_json(b, p->help, strlen(p->help)); else buf_text(b, "null");
    const Mistake *m = mistake_of(p->message);
    if (m) buf_format(b, ",\"code\":\"%s\"", m->code);
    CodeRepair r;
    if (repair_of(p, &r)) {
      buf_text(b, ",\"repair\":{\"line\":");
      Buf place = {0};
      json_place(&place, r.loc.pos, "line", "column");
      json_place(&place, r.loc.pos + r.loc.len, "endLine", "endColumn");
      buf_format(b, "%s,\"old\":", place.data + strlen(",\"line\":"));
      buf_json(b, source.text + r.loc.pos, (size_t)r.loc.len);
      buf_text(b, ",\"new\":");
      buf_json(b, r.text, strlen(r.text));
      buf_format(b, ",\"sure\":%s}", r.sure ? "true" : "false");
    }
    buf_text(b, "}");
  }
}

static int check_json(const char *path) {
  int len;
  Buf none = {0}, b = {0};
  const char *text = read_main_file(path, &len);
  bool ok = compile(path, text, len, MODE_CHECK, &none);
  buf_format(&b, "{\"version\":1,\"ok\":%s,\"errors\":[", ok ? "true" : "false");
  json_problems(&b, false);
  buf_text(&b, "],\"warnings\":[");
  if (ok) json_problems(&b, true); // after an error, a warning can be only a result of it
  buf_text(&b, "]}");
  puts(b.data);
  return !ok;
}

bool run_tool(int argc, char **argv, int *code) {
  const char *command = argv[1];
  if (!strcmp(command, "new") && (argc == 3 || argc == 4)) *code = new_project(argv[2], argc == 4 ? argv[3] : "website");
  else if (!strcmp(command, "install") && argc >= 3 && !strcmp(argv[2], "android") && (argc == 3 || (argc == 4 && !strcmp(argv[3], "--agree")))) *code = install_android(argc == 4);
  else if (argc == 3 ? !strcmp(command, "add") || !strcmp(command, "remove") || !strcmp(command, "update") : argc == 2 && (!strcmp(command, "install") || !strcmp(command, "update") || !strcmp(command, "packages")))
    *code = package_command(command, argc == 3 ? argv[2] : NULL, 0, NULL);
  else if (!strcmp(command, "allow") && argc >= 4) *code = package_command(command, argv[2], argc - 3, argv + 3);
  else if (!strcmp(command, "dev") && argc == 3 && strcmp(argv[2], "--https")) *code = dev(argv[2], false);
  else if (!strcmp(command, "dev") && argc == 4 && (!strcmp(argv[2], "--https") || !strcmp(argv[3], "--https"))) *code = dev(argv[strcmp(argv[2], "--https") ? 2 : 3], true);
  else if (!strcmp(command, "learn") && argc == 4 && !strcmp(argv[2], "--to")) *code = learn(NULL, argv[3], 0);
  else if (!strcmp(command, "learn") && (argc == 4 || argc == 5) && !strcmp(argv[argc - 2], "--port") && argv[2][0] != (argc == 5 ? '-' : 0)) {
    char *end;
    long port = strtol(argv[argc - 1], &end, 10);
    if (*end || port < 1024 || port > 65535) stop("A port is a number from 1024 to 65535, such as: ", LANG " learn --port 27300");
    *code = learn(argc == 5 ? argv[2] : NULL, NULL, (int)port);
  } else if (!strcmp(command, "learn") && (argc == 2 || (argc == 3 && argv[2][0] != '-'))) *code = learn(argc == 3 ? argv[2] : NULL, NULL, 0);
  else if (!strcmp(command, "teach") && argc == 3 && !strcmp(argv[2], "me")) *code = learn(NULL, NULL, 0);
  else if (!strcmp(command, "lsp") && (argc == 2 || (argc == 3 && !strcmp(argv[2], "--stdio")))) *code = language_server();
  else if (!strcmp(command, "format") && argc >= 4 && !strcmp(argv[2], "--check")) *code = format_files(argc - 3, argv + 3, true);
  else if (!strcmp(command, "format") && argc >= 4 && !strcmp(argv[argc - 1], "--check")) *code = format_files(argc - 3, argv + 2, true);
  else if (!strcmp(command, "format") && argc >= 3 && strcmp(argv[2], "--check")) *code = format_files(argc - 2, argv + 2, false);
  else if (!strcmp(command, "check") && argc == 4 && !strcmp(argv[2], "--fix")) *code = check_and_fix(argv[3]);
  else if (!strcmp(command, "check") && argc == 4 && !strcmp(argv[3], "--fix")) *code = check_and_fix(argv[2]);
  else if (!strcmp(command, "guide")) *code = guide(argc - 2, argv + 2);
  else if (!strcmp(command, "mcp") && argc == 2) *code = mcp_server();
  else if (!strcmp(command, "ai") && argc == 3 && !strcmp(argv[2], "setup")) *code = ai_setup();
  else if (!strcmp(command, "check") && argc == 4 && !strcmp(argv[2], "--json")) *code = check_json(argv[3]);
  else if (!strcmp(command, "check") && argc == 4 && !strcmp(argv[3], "--json")) *code = check_json(argv[2]);
  else return false;
  return true;
}
