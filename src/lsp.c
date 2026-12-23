// asaan lsp: a language server. An editor starts it, and talks JSON with it over stdin and stdout.
// Nothing that it reads is trusted: a wrong message gets an error, or is left out.
#include "editor.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <io.h>
#endif

// ---------- Reading JSON ----------

typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUMBER, J_TEXT, J_LIST, J_OBJECT } JsonKind;
typedef struct Json Json;
struct Json {
  JsonKind kind;
  const char *text; // also a number, as it was written
  size_t len;
  double number;
  const char *name; // inside an object
  Json *first, *next;
};

static const char *in, *in_end;

static void skip_blank(void) { while (in < in_end && (*in == ' ' || *in == '\t' || *in == '\r' || *in == '\n')) in++; }

static int hex4(void) {
  int value = 0;
  if (in_end - in < 4) return -1;
  for (int i = 0; i < 4; i++, in++) {
    int digit = *in >= '0' && *in <= '9' ? *in - '0' : (*in | 32) >= 'a' && (*in | 32) <= 'f' ? (*in | 32) - 'a' + 10 : -1;
    if (digit < 0) return -1;
    value = value * 16 + digit;
  }
  return value;
}

static void put_letter(char *out, size_t *n, int code) {
  if (code < 0x80) out[(*n)++] = (char)code;
  else if (code < 0x800) out[(*n)++] = (char)(0xC0 | code >> 6), out[(*n)++] = (char)(0x80 | (code & 63));
  else if (code < 0x10000) out[(*n)++] = (char)(0xE0 | code >> 12), out[(*n)++] = (char)(0x80 | (code >> 6 & 63)), out[(*n)++] = (char)(0x80 | (code & 63));
  else out[(*n)++] = (char)(0xF0 | code >> 18), out[(*n)++] = (char)(0x80 | (code >> 12 & 63)), out[(*n)++] = (char)(0x80 | (code >> 6 & 63)), out[(*n)++] = (char)(0x80 | (code & 63));
}

// `in` is just after the first quote.
static bool read_json_text(const char **text, size_t *len) {
  const char *end = in;
  while (end < in_end && *end != '"') end += *end == '\\' ? 2 : 1;
  if (end >= in_end) return false;
  char *out = mem((size_t)(end - in) + 1); // never longer than it was written
  size_t n = 0;
  while (*in != '"') {
    if (*in != '\\') {
      out[n++] = *in++;
      continue;
    }
    in++;
    char c = *in++;
    static const char from[] = "\"\\/bfnrt", to[] = "\"\\/\b\f\n\r\t";
    const char *at = c ? strchr(from, c) : NULL;
    if (at) out[n++] = to[at - from];
    else if (c == 'u') {
      int code = hex4();
      if (code < 0) return false;
      if (code >= 0xD800 && code < 0xDC00 && in_end - in > 6 && in[0] == '\\' && in[1] == 'u') {
        const char *back = in;
        in += 2;
        int second = hex4();
        if (second >= 0xDC00 && second < 0xE000) code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
        else in = back;
      }
      put_letter(out, &n, code >= 0xD800 && code < 0xE000 ? 0xFFFD : code);
    } else return false;
  }
  in++;
  *text = out;
  *len = n;
  return true;
}

static Json *read_json(int depth) {
  Json *j = mem(sizeof *j);
  skip_blank();
  if (in >= in_end || depth > 64) return NULL;
  char c = *in;
  if (c == '"') {
    in++;
    j->kind = J_TEXT;
    return read_json_text(&j->text, &j->len) ? j : NULL;
  }
  if (c == '{' || c == '[') {
    Json **last = &j->first;
    char close = c == '{' ? '}' : ']';
    j->kind = c == '{' ? J_OBJECT : J_LIST;
    in++;
    skip_blank();
    if (in < in_end && *in == close) return in++, j;
    for (;;) {
      const char *name = NULL;
      size_t len;
      if (c == '{') {
        skip_blank();
        if (in >= in_end || *in++ != '"' || !read_json_text(&name, &len)) return NULL;
        skip_blank();
        if (in >= in_end || *in++ != ':') return NULL;
      }
      Json *item = read_json(depth + 1);
      if (!item) return NULL;
      item->name = name;
      *last = item;
      last = &item->next;
      skip_blank();
      if (in >= in_end) return NULL;
      if (*in == close) return in++, j;
      if (*in++ != ',') return NULL;
    }
  }
  static const char *const words[] = {[J_NULL] = "null", [J_FALSE] = "false", [J_TRUE] = "true"};
  for (int i = J_NULL; i <= J_TRUE; i++) {
    size_t n = strlen(words[i]);
    if ((size_t)(in_end - in) >= n && !memcmp(in, words[i], n)) return in += n, j->kind = (JsonKind)i, j;
  }
  const char *start = in;
  while (in < in_end && ((*in >= '0' && *in <= '9') || (*in && strchr("+-.eE", *in)))) in++;
  if (in == start || in - start > 60) return NULL;
  char *end;
  j->kind = J_NUMBER;
  j->text = text_copy(start, j->len = (size_t)(in - start));
  j->number = strtod(j->text, &end);
  return *end || end == j->text ? NULL : j;
}

static const Json *get(const Json *j, const char *name) {
  if (j && j->kind == J_OBJECT)
    for (const Json *i = j->first; i; i = i->next)
      if (!strcmp(i->name, name)) return i;
  return NULL;
}

static const Json *get_text(const Json *j, const char *name) {
  const Json *t = get(j, name);
  return t && t->kind == J_TEXT ? t : NULL;
}

// ---------- Open files ----------

typedef struct {
  char *uri, *text, *path; // path: "" when it is not a file of this computer
  int len;
} Document;

static Document *documents;
static int document_count, document_cap;

// Files that are not open, but have errors on the screen because an open file imports them.
static struct { char *uri, *from; } *told;
static int told_count, told_cap;

static char *own_copy(const char *s, size_t len) {
  char *p = malloc(len + 1);
  if (!p) stop("The computer is out of memory", "");
  memcpy(p, s, len);
  p[len] = 0;
  return p;
}

static Document *find_document(const Json *params) {
  const Json *uri = get_text(get(params, "textDocument"), "uri");
  for (int i = 0; uri && i < document_count; i++)
    if (!strcmp(documents[i].uri, uri->text)) return &documents[i];
  return NULL;
}

// file:///C:/shop/main.an becomes C:/shop/main.an. Files of other computers are left out, so that
// opening a link never signs in to another computer.
static const char *path_of(const char *uri) {
  if (strncmp(uri, "file:///", 8)) return "";
  const char *s = uri + 7;
  Buf b = {0};
  for (; *s; s++) {
    char c = *s;
    if (c == '?' || c == '#') break;
    if (c == '%') {
      in = s + 1;
      in_end = in + strlen(in);
      int value = 0;
      for (int i = 0; i < 2; i++, in++) {
        int digit = *in >= '0' && *in <= '9' ? *in - '0' : (*in | 32) >= 'a' && (*in | 32) <= 'f' ? (*in | 32) - 'a' + 10 : -1;
        if (digit < 0) return "";
        value = value * 16 + digit;
      }
      if (!value) return "";
      c = (char)value;
      s += 2;
    }
    buf_add(&b, &c, 1);
  }
  const char *path = b.data ? b.data : "";
#ifdef _WIN32
  if (path[0] == '/' && (path[1] | 32) >= 'a' && (path[1] | 32) <= 'z' && path[2] == ':' && path[3] == '/') {
    b.data[1] |= 32; // editors write C: and c: for the same place
    return path + 1;
  }
  return "";
#endif
  return path;
}

static const char *uri_of(const char *path) {
  for (int i = 0; i < document_count; i++)
    if (!strcmp(documents[i].path, path)) return documents[i].uri;
  Buf b = {0};
  buf_text(&b, path[0] == '/' ? "file://" : "file:///");
  for (const char *s = path; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if ((c >= '0' && c <= '9') || ((c | 32) >= 'a' && (c | 32) <= 'z') || strchr("/-_.~", c)) buf_add(&b, s, 1);
    else if (c == '\\') buf_text(&b, "/");
    else buf_format(&b, "%%%02X", c);
  }
  return b.data;
}

static const char *folder; // of the file that is looked at

// An import: the text in the editor comes before the text on the disk.
static const char *read_open_file(const char *name, int *len, const char **problem) {
  const char *path = text_format("%s%s", folder, name);
  *problem = "save this file first, so that it has a folder";
  if (!*folder) return NULL;
  for (int i = 0; i < document_count; i++)
    if (!strcmp(documents[i].path, path)) return *len = documents[i].len, text_copy(documents[i].text, (size_t)documents[i].len);
  return read_from(folder, name, len, problem);
}

static void look_at(const Document *d) {
  size_t n = strlen(d->path);
  while (n && d->path[n - 1] != '/') n--;
  folder = text_copy(d->path, n);
  read_import = read_open_file;
}

static void compile_document(const Document *d) {
  Buf none = {0};
  look_at(d);
  compile(*d->path ? d->path : "file" LANG_EXT, d->text, d->len, MODE_CHECK, &none);
}

// ---------- Places: editors count lines from 0, and letters in UTF-16 ----------

static int units(unsigned char c) { return (c & 0xC0) == 0x80 ? 0 : c >= 0xF0 ? 2 : 1; }

static int place_in(const char *text, int len, const Json *position) {
  const Json *line = get(position, "line"), *character = get(position, "character");
  if (!line || line->kind != J_NUMBER || !character || character->kind != J_NUMBER || !(line->number >= 0) || !(character->number >= 0)) return -1;
  int i = 0;
  for (double left = line->number; left >= 1 && i < len; i++) left -= text[i] == '\n';
  for (double left = character->number; i < len && text[i] != '\n' && text[i] != '\r'; i++) {
    if (left <= 0 && units((unsigned char)text[i])) break;
    left -= units((unsigned char)text[i]);
  }
  return i;
}

static void put_place(Buf *b, int pos) {
  const SourceFile *f = &files[file_of(pos)];
  if (pos > f->end) pos = f->end;
  int line = line_of(pos), column = 0;
  for (int i = f->lines[line - 1]; i < pos; i++) column += units((unsigned char)source.text[i]);
  buf_format(b, "{\"line\":%d,\"character\":%d}", line - 1, column);
}

static void put_range(Buf *b, Loc loc) {
  buf_text(b, "{\"start\":");
  put_place(b, loc.pos);
  buf_text(b, ",\"end\":");
  put_place(b, loc.pos + loc.len);
  buf_text(b, "}");
}

// ---------- Answers ----------

static void send(const Buf *b) {
  printf("Content-Length: %u\r\n\r\n", (unsigned)b->len);
  fwrite(b->data, 1, b->len, stdout);
  fflush(stdout);
}

static void put_id(Buf *b, const Json *id) {
  if (id && id->kind == J_TEXT) buf_json(b, id->text, id->len);
  else buf_text(b, id && id->kind == J_NUMBER ? id->text : "null");
}

static void answer(const Json *id, const char *result) {
  Buf b = {0};
  buf_text(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
  put_id(&b, id);
  buf_text(&b, ",\"result\":");
  buf_text(&b, result);
  buf_text(&b, "}");
  send(&b);
}

static void refuse(const Json *id, int code, const char *message) {
  Buf b = {0};
  buf_text(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
  put_id(&b, id);
  buf_format(&b, ",\"error\":{\"code\":%d,\"message\":", code);
  buf_json(&b, message, strlen(message));
  buf_text(&b, "}}");
  send(&b);
}

// Sends the errors of one file. The main file (0) also shows, at its imports, what is wrong in the others.
static void send_errors(const char *uri, int of_file) {
  Buf b = {0};
  bool any = false;
  buf_text(&b, "{\"jsonrpc\":\"2.0\",\"method\":\"textDocument/publishDiagnostics\",\"params\":{\"uri\":");
  buf_json(&b, uri, strlen(uri));
  buf_text(&b, ",\"diagnostics\":[");
  for (int i = 0; of_file >= 0 && i < problem_count; i++) {
    const Problem *p = &problems[i];
    int file = file_of(p->loc.pos);
    if (of_file && file != of_file) continue;
    if (p->is_warning && (file || error_count)) continue; // after an error, a warning can be only a result of it
    Loc at = p->loc;
    const char *message = p->message;
    if (file && !of_file) {
      const char *name = strrchr(files[file].name, '/');
      const char *found = strstr(source.text, text_format("%s\"", name ? name + 1 : files[file].name));
      int pos = found ? (int)(found - source.text) : 0;
      at = pos > 0 && pos < files[0].end ? (Loc){pos, (int)strlen(name ? name + 1 : files[file].name)} : (Loc){0, 1};
      message = text_format("In %s, line %d: %s", files[file].name, line_of(p->loc.pos), message);
    }
    if (p->help) message = text_format("%s\nHelp: %s", message, p->help);
    buf_text(&b, any ? ",{\"range\":" : "{\"range\":");
    any = true;
    put_range(&b, at);
    buf_format(&b, ",\"severity\":%d", p->is_warning ? 2 : 1);
    buf_text(&b, ",\"source\":\"" LANG "\",\"message\":");
    buf_json(&b, message, strlen(message));
    buf_text(&b, "}");
  }
  buf_text(&b, "]}}");
  send(&b);
}

static bool is_open(const char *uri) {
  for (int i = 0; i < document_count; i++)
    if (!strcmp(documents[i].uri, uri)) return true;
  return false;
}

// Takes the errors away that were shown because of this open file.
static void forget_told(const char *from) {
  for (int i = told_count - 1; i >= 0; i--) {
    if (strcmp(told[i].from, from)) continue;
    if (!is_open(told[i].uri)) send_errors(told[i].uri, -1);
    free(told[i].uri);
    free(told[i].from);
    told[i] = told[--told_count];
  }
}

static void tell_errors(const Document *d) {
  compile_document(d);
  forget_told(d->uri);
  send_errors(d->uri, 0);
  for (int i = 0, last = 0; i < problem_count; i++) {
    if (problems[i].is_warning) continue;
    int file = file_of(problems[i].loc.pos);
    if (!file || file == last) continue;
    const char *uri = uri_of(files[file].path);
    last = file;
    if (is_open(uri)) continue; // it shows its own errors
    send_errors(uri, file);
    if (told_count == told_cap) {
      told_cap = told_cap ? told_cap * 2 : 16;
      told = realloc(told, sizeof *told * (size_t)told_cap);
      if (!told) stop("The computer is out of memory", "");
    }
    told[told_count].uri = own_copy(uri, strlen(uri));
    told[told_count++].from = own_copy(d->uri, strlen(d->uri));
  }
}

static void hover(const Json *id, const About *a) {
  if (!a->text) return answer(id, "null");
  Buf b = {0}, text = {0};
  buf_format(&text, "```" LANG "\n%s\n```", a->text);
  if (a->notes) buf_format(&text, "\n\n%s", a->notes);
  buf_text(&b, "{\"contents\":{\"kind\":\"markdown\",\"value\":");
  buf_json(&b, text.data, text.len);
  buf_text(&b, "},\"range\":");
  put_range(&b, a->at);
  buf_text(&b, "}");
  answer(id, b.data);
}

static void definition(const Json *id, const Document *d, const About *a) {
  if (!a->text || !a->made.len) return answer(id, "null");
  int file = file_of(a->made.pos);
  const char *uri = file ? uri_of(files[file].path) : d->uri;
  Buf b = {0};
  buf_text(&b, "{\"uri\":");
  buf_json(&b, uri, strlen(uri));
  buf_text(&b, ",\"range\":");
  put_range(&b, a->made);
  buf_text(&b, "}");
  answer(id, b.data);
}

static void completion(const Json *id, const Document *d, int pos) {
  int count;
  Buf b = {0};
  look_at(d);
  const Suggestion *list = editor_suggest(*d->path ? d->path : "file" LANG_EXT, d->text, d->len, pos, &count);
  buf_text(&b, "[");
  for (int i = 0; i < count; i++) {
    buf_text(&b, i ? ",{\"label\":" : "{\"label\":");
    buf_json(&b, list[i].name, strlen(list[i].name));
    buf_format(&b, ",\"kind\":%d", list[i].kind);
    if (list[i].detail) buf_text(&b, ",\"detail\":"), buf_json(&b, list[i].detail, strlen(list[i].detail));
    buf_text(&b, "}");
  }
  buf_text(&b, "]");
  answer(id, b.data);
}

static void format_document(const Json *id, const Document *d) {
  Buf out = {0}, b = {0};
  look_at(d);
  // With a mistake such as a bracket that is not closed, the text stays as it is.
  if (!compile("file" LANG_EXT, d->text, d->len, MODE_FORMAT, &out) || (out.len == (size_t)d->len && !memcmp(out.data, d->text, out.len))) return answer(id, "[]");
  buf_text(&b, "[{\"range\":{\"start\":{\"line\":0,\"character\":0},\"end\":");
  put_place(&b, files[0].end);
  buf_text(&b, "},\"newText\":");
  buf_json(&b, out.data, out.len);
  buf_text(&b, "}]");
  answer(id, b.data);
}

// ---------- Messages ----------

static void set_text(Document *d, const Json *text) {
  const char *s = text->text;
  size_t len = text->len;
  if (len >= 3 && !memcmp(s, "\xEF\xBB\xBF", 3)) s += 3, len -= 3;
  free(d->text);
  d->text = own_copy(s, len);
  d->len = (int)len;
}

static void open_document(const Json *params) {
  const Json *doc = get(params, "textDocument"), *uri = get_text(doc, "uri"), *text = get_text(doc, "text");
  if (!uri || !text || strlen(uri->text) != uri->len || uri->len > 32000) return;
  Document *d = find_document(params);
  if (!d) {
    if (document_count >= 2000) return;
    if (document_count == document_cap) {
      document_cap = document_cap ? document_cap * 2 : 16;
      documents = realloc(documents, sizeof *documents * (size_t)document_cap);
      if (!documents) stop("The computer is out of memory", "");
    }
    const char *path = path_of(uri->text);
    d = &documents[document_count++];
    *d = (Document){.uri = own_copy(uri->text, uri->len), .path = own_copy(path, strlen(path))};
  }
  set_text(d, text);
  tell_errors(d);
}

// The other open files can use this one.
static void tell_others(const Document *changed) {
  for (int i = 0; i < document_count; i++)
    if (&documents[i] != changed && strstr(documents[i].text, "import")) tell_errors(&documents[i]);
}

static void close_document(Document *d) {
  forget_told(d->uri);
  send_errors(d->uri, -1);
  free(d->uri);
  free(d->text);
  free(d->path);
  *d = documents[--document_count];
  tell_others(NULL);
}

static bool finished, asked_to_stop;

static void handle(const Json *m) {
  const Json *method = get_text(m, "method"), *id = get(m, "id"), *params = get(m, "params");
  if (!method) {
    if (id && !get(m, "result") && !get(m, "error")) refuse(id, -32600, "This is not a request");
    return;
  }
  const char *name = method->text;
  if (!strcmp(name, "initialize"))
    return answer(id, "{\"capabilities\":{\"positionEncoding\":\"utf-16\",\"textDocumentSync\":{\"openClose\":true,\"change\":1,\"save\":true},\"hoverProvider\":true,"
                      "\"definitionProvider\":true,\"documentFormattingProvider\":true,\"completionProvider\":{\"triggerCharacters\":[\".\"]}},"
                      "\"serverInfo\":{\"name\":\"" LANG "\",\"version\":\"" LANG_VERSION "\"}}");
  if (!strcmp(name, "shutdown")) return asked_to_stop = true, answer(id, "null");
  if (!strcmp(name, "exit")) { finished = true; return; }
  if (!strcmp(name, "textDocument/didOpen")) return open_document(params);
  Document *d = find_document(params);
  if (!strcmp(name, "textDocument/didChange")) {
    const Json *changes = get(params, "contentChanges"), *text = NULL;
    if (!d || !changes) return;
    for (const Json *c = changes->first; c; c = c->next)
      if (get_text(c, "text") && !get(c, "range")) text = get_text(c, "text");
    if (text) set_text(d, text), tell_errors(d);
    return;
  }
  if (!strcmp(name, "textDocument/didSave")) { if (d) tell_others(d); return; }
  if (!strcmp(name, "textDocument/didClose")) { if (d) close_document(d); return; }
  if (!id) return; // other news that we do not need
  bool is_hover = !strcmp(name, "textDocument/hover"), is_definition = !strcmp(name, "textDocument/definition"), is_completion = !strcmp(name, "textDocument/completion");
  bool is_format = !strcmp(name, "textDocument/formatting");
  if (!is_hover && !is_definition && !is_completion && !is_format) return refuse(id, -32601, "This is not supported");
  if (!d) return refuse(id, -32602, "This file is not open");
  if (is_format) return format_document(id, d);
  int pos = place_in(d->text, d->len, get(params, "position"));
  if (pos < 0) return refuse(id, -32602, "The position is not correct");
  if (is_completion) return completion(id, d, pos);
  compile_document(d);
  About a = editor_about(pos);
  if (is_hover) hover(id, &a); else definition(id, d, &a);
}

// Reads the lines before a message. Returns its size, or -1 at the end or when it is wrong.
static long read_header(void) {
  char line[1000];
  long size = -1;
  for (int lines = 0; lines < 50; lines++) {
    size_t n = 0;
    for (int c; (c = getchar()) != '\n';) {
      if (c == EOF || n + 1 >= sizeof line) return -1;
      line[n++] = (char)c;
    }
    while (n && line[n - 1] == '\r') n--;
    line[n] = 0;
    if (!n) return size;
    static const char name[] = "content-length:";
    size_t k = 0;
    while (name[k] && (line[k] | 32) == (name[k] | 32)) k++;
    if (name[k]) continue;
    char *end;
    size = strtol(line + k, &end, 10);
    if (*end || size < 0 || size > 64000000) return -1;
  }
  return -1;
}

int language_server(void) {
#ifdef _WIN32
  _setmode(0, 0x8000); // no changes to line ends
#endif
  while (!finished) {
    long size = read_header();
    if (size < 0) break;
    char *text = malloc((size_t)size + 1);
    if (!text) break;
    if (fread(text, 1, (size_t)size, stdin) != (size_t)size) { free(text); break; }
    text[size] = 0;
    in = text;
    in_end = text + size;
    const Json *message = read_json(0);
    skip_blank();
    if (message && in == in_end) handle(message);
    else refuse(NULL, -32700, "This is not correct JSON");
    free(text);
    mem_free_all();
  }
  for (int i = 0; i < document_count; i++) free(documents[i].uri), free(documents[i].text), free(documents[i].path);
  free(documents);
  for (int i = 0; i < told_count; i++) free(told[i].uri), free(told[i].from);
  free(told);
  return asked_to_stop ? 0 : 1;
}
