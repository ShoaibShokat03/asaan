// Memory, text building, error messages, and the steps of compiling.
#include "packages.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct Chunk {
  struct Chunk *next;
  size_t used, size;
  _Alignas(16) char data[];
} Chunk;

static Chunk *chunks;

void *mem(size_t size) {
  size = (size + 15) & ~(size_t)15;
  if (!chunks || chunks->size - chunks->used < size) {
    size_t want = size > 65536 ? size : 65536;
    Chunk *c = malloc(sizeof(Chunk) + want);
    if (!c) {
      fputs(LANG ": the computer is out of memory\n", stderr);
      exit(1);
    }
    c->next = chunks;
    c->used = 0;
    c->size = want;
    chunks = c;
  }
  void *p = chunks->data + chunks->used;
  chunks->used += size;
  return memset(p, 0, size);
}

void mem_free_all(void) {
  while (chunks) {
    Chunk *next = chunks->next;
    free(chunks);
    chunks = next;
  }
}

char *text_copy(const char *s, size_t len) {
  char *p = mem(len + 1);
  memcpy(p, s, len);
  return p;
}

unsigned hash_text(const char *s) {
  unsigned h = 2166136261u;
  for (; *s; s++) h = (h ^ (unsigned char)*s) * 16777619u;
  return h ^ h >> 15;
}

void buf_add(Buf *b, const char *s, size_t len) {
  if (b->cap - b->len < len + 1) {
    size_t cap = b->cap ? b->cap * 2 : 256;
    while (cap < b->len + len + 1) cap *= 2;
    char *data = mem(cap);
    if (b->len) memcpy(data, b->data, b->len);
    b->data = data;
    b->cap = cap;
  }
  memcpy(b->data + b->len, s, len);
  b->len += len;
  b->data[b->len] = 0;
}

void buf_text(Buf *b, const char *s) { buf_add(b, s, strlen(s)); }

static void buf_vformat(Buf *b, const char *fmt, va_list args) {
  va_list again;
  va_copy(again, args);
  int len = vsnprintf(NULL, 0, fmt, args);
  char *s = mem((size_t)len + 1);
  vsnprintf(s, (size_t)len + 1, fmt, again);
  va_end(again);
  buf_add(b, s, (size_t)len);
}

void buf_format(Buf *b, const char *fmt, ...) {
  va_list args;
  va_start(args, fmt);
  buf_vformat(b, fmt, args);
  va_end(args);
}

char *text_format(const char *fmt, ...) {
  Buf b = {0};
  va_list args;
  va_start(args, fmt);
  buf_vformat(&b, fmt, args);
  va_end(args);
  return b.data ? b.data : text_copy("", 0);
}

// ---------- Errors ----------

Source source;
Buf error_text, warning_text;
int error_count, warning_count;
Problem *problems;
int problem_count;
bool closest_is_alone;
static int problem_cap;
Program *last_program;

const char *app_number(void) { // app.version
  return last_program->app_version ? last_program->app_version : "1.0.0";
}
static jmp_buf stop;
SourceFile *files;
int file_count;
static int file_cap;
static Buf all_text;

unsigned long long text_mark(int from, int to, unsigned long long with) {
  unsigned long long mark = 14695981039346656037ull ^ with;
  for (int i = from; i < to; i++) if (source.text[i] != '\r') mark = (mark ^ (unsigned char)source.text[i]) * 1099511628211ull;
  return mark;
}

int file_of(int pos) {
  int low = 0, high = file_count - 1;
  while (low < high) {
    int mid = (low + high + 1) / 2;
    if (files[mid].start <= pos) low = mid; else high = mid - 1;
  }
  return low;
}

int line_of(int pos) {
  const SourceFile *f = &files[file_of(pos)];
  int low = 0, high = f->line_count - 1;
  while (low < high) {
    int mid = (low + high + 1) / 2;
    if (f->lines[mid] <= pos) low = mid; else high = mid - 1;
  }
  return low + 1;
}

// The runtime takes these apart again in an_file_at.
int place_of(int pos) {
#ifdef AN_NO_LINES // our test of `asaan format` compares programs without their lines
  return (void)pos, 0;
#endif
  int line = line_of(pos), most = (1 << 21) - 1;
  return file_of(pos) << 21 | (line < most ? line : most);
}

static bool starts_letter(char c) { return ((unsigned char)c & 0xC0) != 0x80; }

const char *error_note;

int program_side = SIDE_SERVER;
bool has_two_sides, phone_words;
static int told_before;
static bool second_look; // the other side is checked now: what both have was already reported

// A screen is a window inside, but nobody wrote that word: "in a window" becomes "in a screen".
static const char *words_for_phone(const char *text) {
  static const char *const words[][2] = {{"Windows apps", "phone apps"}, {"Windows app", "phone app"}, {"windows", "screens"}, {"window", "screen"}};
  if (!text || !phone_words) return text;
  Buf b = {0};
  for (const char *c = text; *c;) {
    size_t i = 0, n = 0;
    for (; i < 4; i++) if (n = strlen(words[i][0]), !strncmp(c, words[i][0], n) && !isalnum((unsigned char)c[n]) && (c == text || (!isalnum((unsigned char)c[-1]) && c[-1] != '_'))) break;
    if (i < 4) buf_text(&b, words[i][1]), c += n; else buf_add(&b, c++, 1);
  }
  return b.data ? b.data : "";
}

static void report(Buf *out, const char *word, Loc loc, const char *help, const char *fmt, va_list args) {
  Buf message = {0};
  va_list again;
  va_copy(again, args);
  buf_vformat(&message, fmt, again);
  va_end(again);
  if (error_note && out != &warning_text) buf_format(&message, " %s", error_note);
  if (message.data) message.data = (char *)words_for_phone(message.data);
  help = words_for_phone(help);
  LIST_ADD(problems, problem_count, problem_cap, ((Problem){loc, message.data ? message.data : "", help, out == &warning_text, closest_is_alone}));
  int line = line_of(loc.pos);
  const SourceFile *f = &files[file_of(loc.pos)];
  int start = f->lines[line - 1], end = start;
  while (end < f->end && source.text[end] != '\n' && source.text[end] != '\r') end++;
  int column = 1;
  for (int i = start; i < loc.pos; i++) column += starts_letter(source.text[i]);

  buf_format(out, "%s%s: ", out->len ? "\n" : "", word);
  buf_text(out, message.data ? message.data : "");
  buf_format(out, "\n  in %s, line %d, column %d\n\n", f->path, line, column);
  buf_format(out, "%5d | %.*s\n      | ", line, end - start, source.text + start);
  for (int i = start; i < loc.pos && i < end; i++)
    if (starts_letter(source.text[i])) buf_text(out, source.text[i] == '\t' ? "\t" : " ");
  buf_text(out, "^");
  for (int i = loc.pos + 1; i < loc.pos + loc.len && i < end; i++)
    if (starts_letter(source.text[i])) buf_text(out, "^");
  buf_text(out, "\n");
  if (help) buf_format(out, "\n  Help: %s\n", help);
}

// Each copy of a function with types in < > would give the same message again.
static bool is_known_problem(Loc loc, bool is_warning) {
  for (int i = 0; (error_note || second_look) && i < problem_count; i++)
    if (problems[i].loc.pos == loc.pos && problems[i].loc.len == loc.len && problems[i].is_warning == is_warning) return true;
  return false;
}

void warn_at(Loc loc, const char *help, const char *fmt, ...) {
  if (is_known_problem(loc, true) || (file_of(loc.pos) && in_package(file_of(loc.pos)))) return; // the code of others
  if (++warning_count > 20) return;
  va_list args;
  va_start(args, fmt);
  report(&warning_text, "Warning", loc, help, fmt, args);
  va_end(args);
}

void error_at(Loc loc, const char *help, const char *fmt, ...) {
  if (is_known_problem(loc, false)) {
    if (second_look) error_count++, told_before++; // so that this side stops too
    return;
  }
  va_list args;
  va_start(args, fmt);
  error_count++;
  report(&error_text, "Error", loc, help, fmt, args);
  va_end(args);
  if (error_count >= 20) longjmp(stop, 1);
}

void fatal_at(Loc loc, const char *help, const char *fmt, ...) {
  if (is_known_problem(loc, false)) {
    if (second_look) error_count++, told_before++;
    longjmp(stop, 1);
  }
  va_list args;
  va_start(args, fmt);
  error_count++;
  report(&error_text, "Error", loc, help, fmt, args);
  va_end(args);
  longjmp(stop, 1);
}

// ---------- Compiling ----------

bool uses_reply_bytes; // reply.bytes of http
bool uses_web, uses_std, uses_json, uses_library, uses_task, uses_http, uses_login, uses_ask, uses_flash, uses_visit, uses_calls, uses_update;
bool uses_form, uses_form_more, uses_table, uses_window, uses_c, uses_run, uses_parallel, uses_sock, uses_disk, uses_markdown, uses_samples, uses_tries, uses_fakes, is_debug, is_profile;
bool uses_args, uses_cache, uses_email, uses_image, uses_pdf, shrinks_uploads;
const char *allow_text(const char *role) {
  size_t n = strlen(MEMBER_ROLE);
  return strncmp(role, MEMBER_ROLE, n) ? text_format("role(\"%s\")", role) : role[n] ? text_format("member(\"%s\")", role + n) : "member";
}
bool role_is_inside(const char *role, const char *outer) {
  return !outer || (role && (!strcmp(role, outer) || (!strcmp(outer, MEMBER_ROLE) && !strncmp(role, outer, strlen(outer)))));
}

bool uses_expand, uses_zip, uses_excel, uses_word, uses_pdf_read, uses_pdf_small, uses_ai, uses_talk, uses_chat, uses_voice, uses_system, uses_work, uses_ai_stop;
const char *talk_app;
int talk_as;

static void check_utf8(int start, int end) {
  const unsigned char *s = (const unsigned char *)source.text;
  for (int i = start; i < end;) {
    int c = s[i], more = c < 0x80 ? 0 : c >= 0xC2 && c < 0xE0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : c >= 0xF0 && c < 0xF5 ? 3 : -1;
    bool ok = c != 0 && more >= 0 && i + more < end;
    for (int k = 1; ok && k <= more; k++) ok = (s[i + k] & 0xC0) == 0x80;
    if (ok && c == 0xE0) ok = s[i + 1] >= 0xA0;
    if (ok && c == 0xED) ok = s[i + 1] < 0xA0;
    if (ok && c == 0xF0) ok = s[i + 1] >= 0x90;
    if (ok && c == 0xF4) ok = s[i + 1] < 0x90;
    if (!ok) fatal_at((Loc){i, 1}, "Save the file as UTF-8 text.", "This file has a character that is not valid text");
    i += more + 1;
  }
}

int add_file(const char *path, const char *name, const char *text, int len) {
  if (len >= 3 && !memcmp(text, "\xEF\xBB\xBF", 3)) text += 3, len -= 3;
  if (file_count) buf_add(&all_text, "", 1);
  SourceFile f = {.path = path, .name = name, .start = (int)all_text.len, .end = (int)all_text.len + len};
  buf_add(&all_text, text, (size_t)len);
  source.text = all_text.data;
  source.len = f.end;
  LIST_ADD(f.lines, f.line_count, f.line_cap, f.start);
  for (int i = f.start; i < f.end; i++)
    if (source.text[i] == '\n') LIST_ADD(f.lines, f.line_count, f.line_cap, i + 1);
  LIST_ADD(files, file_count, file_cap, f);
  check_utf8(f.start, f.end);
  return file_count - 1;
}

ReadImport read_import;
bool (*library_exists)(const char *name, bool is_system);
const char *file_tip;
int program_top;

static bool compile_side(const char *path, const char *text, int len, Mode mode, Buf *out) {
  phone_words = has_two_sides = false;
  uses_reply_bytes = uses_web = uses_std = uses_json = uses_library = uses_task = uses_http = uses_login = uses_ask = uses_flash = uses_visit = uses_calls = uses_update = false;
  uses_form = uses_form_more = uses_table = uses_window = uses_c = uses_run = uses_parallel = uses_sock = uses_disk = uses_markdown = uses_samples = uses_tries = uses_fakes = uses_args = uses_cache = uses_email = uses_image = uses_pdf = shrinks_uploads = false;
  uses_expand = uses_zip = uses_excel = uses_word = uses_pdf_read = uses_pdf_small = uses_ai = uses_talk = uses_chat = uses_voice = uses_system = uses_work = uses_ai_stop = false;
  if (is_debug) uses_task = uses_std = uses_library = true;
  last_program = NULL;
  files = NULL;
  file_count = file_cap = 0;
  all_text = (Buf){0};
  source = (Source){.path = path};
  if (setjmp(stop)) return false;
  const char *name = path + strlen(path);
  while (name > path && name[-1] != '/' && name[-1] != '\\') name--;
  if (program_top && (size_t)program_top < strlen(path)) name = path + program_top;
  packages_start();
  add_file(path, name, text, len);
  if (mode == MODE_FORMAT) return format(out), true;
  Program *program = last_program = parse();
  if (error_count) return false;
  if (parts_from) parts_only(program);
  check(program, mode);
  if (error_count) return false;
  browser(program);
  if (error_count) return false;
  if (uses_web) uses_std = uses_task = true; // settings come from .env, and each visit is a task
  if (mode != MODE_CHECK) generate(program, mode, out);
  return true;
}

static Program *side_programs[3];

bool compile(const char *path, const char *text, int len, Mode mode, Buf *out) {
  int side = program_side;
  error_text = warning_text = (Buf){0};
  error_count = warning_count = 0;
  problems = NULL;
  problem_count = problem_cap = 0;
  second_look = false;
  bool ok = compile_side(path, text, len, mode, out);
  side_programs[SIDE_APP] = side_programs[SIDE_SERVER] = NULL;
  if (mode == MODE_FORMAT || !has_two_sides || side == SIDE_APP) return ok;
  // The app of the same file is checked too, so that all mistakes are seen at once.
  Program *server = last_program;
  int errors = error_count, warnings = warning_count;
  Buf none = {0};
  program_side = SIDE_APP, second_look = true;
  error_count = told_before = 0;
  bool app_ok = compile_side(path, text, len, MODE_CHECK, &none);
  side_programs[SIDE_APP] = last_program;
  program_side = side;
  errors += error_count - told_before;
  if (ok && app_ok && mode != MODE_CHECK) { // the server again, because each time forgets the last one
    *out = (Buf){0};
    error_count = 0, warning_count = warnings;
    ok = compile_side(path, text, len, mode, out);
    server = last_program;
  }
  second_look = false;
  side_programs[SIDE_SERVER] = last_program = server;
  error_count = errors, has_two_sides = true, phone_words = false;
  return ok && app_ok;
}

Program *program_at(int pos) {
  const Program *app = side_programs[SIDE_APP];
  for (int i = 0; app && i < app->window_count; i++) {
    int start = app->windows[i]->loc.pos;
    const char *end = start <= pos ? strstr(source.text + start, "\n}") : NULL;
    if (end && pos <= end - source.text) return side_programs[SIDE_APP];
  }
  return last_program;
}
