// asaan mcp: AI tools use the compiler directly. They start this command and write one JSON message per line.
// Each tool is one of the normal commands and gives the same answer. So nothing is only possible here.
//
// What asks is an AI, and what it says can come from a text that somebody else wrote. So: only .an files inside the
// folder where it was started, no words that could be an option, and an end for each run. Values of .env are taken out
// of every answer. It opens no website and no database: `asaan test` has its own empty one.
#include "editor.h"
#include "json_read.h"
#include "tools.h"
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

enum { MOST_IN = 1000000, SECONDS = 100 };

typedef struct { const char *name, *title, *about, *inputs; bool only_reads; } McpTool;
#define FILE_INPUT "\"file\":{\"type\":\"string\",\"description\":\"The main file, from the folder of the project, such as shop.an\"}"
#define ONLY_FILE "{\"type\":\"object\",\"properties\":{" FILE_INPUT "},\"required\":[\"file\"],\"additionalProperties\":false}"
static const McpTool tools[] = {
  {"check", "Look for mistakes", "Looks for mistakes without running the program. Each mistake has its place, and help that says what to write instead. Use it after each change", ONLY_FILE, true},
  {"fix", "Repair sure mistakes", "Repairs the mistakes in the file that are sure, such as a wrong letter or a word of another language, and tells which ones are left", ONLY_FILE, false},
  {"test", "Run the tests", "Runs all tests of the program, with an empty database of their own. It takes up to 100 seconds", ONLY_FILE, false},
  {"format", "Write in one style", "Writes the code of the file in the usual style. The meaning stays the same", ONLY_FILE, false},
  {"guide", "The guide of Asaan", "One topic of the guide, short and with examples that work. Without `topic`: the list of all topics. It also looks for words, such as: send email. Read it before you write code, because Asaan is not JavaScript", "{\"type\":\"object\",\"properties\":{\"topic\":{\"type\":\"string\",\"description\":\"Such as forms, or words to look for\"},\"all\":{\"type\":\"boolean\",\"description\":\"The whole page and not only the short form\"}},\"additionalProperties\":false}", true},
  {"map", "The whole project in a few lines", "All pages, apis, tables, classes, functions and tools of the project, with file and line, and who may use them. With `name`: where this function, class, table or field is used. Use it before you read many files", "{\"type\":\"object\",\"properties\":{" FILE_INPUT ",\"name\":{\"type\":\"string\",\"description\":\"Such as sendBill, Order or Order.total\"}},\"required\":[\"file\"],\"additionalProperties\":false}", true},
};

static const Json *asked; // the message that is answered

static void put_id(Buf *b) {
  const Json *id = json_get(asked, "id");
  if (id && id->kind == J_TEXT) buf_json(b, id->text, id->len);
  else if (id && id->kind == J_NUMBER) buf_add(b, id->text, id->len);
  else buf_text(b, "null");
}

static void send_line(const Buf *b) {
  fwrite(b->data, 1, b->len, stdout);
  fputc('\n', stdout);
  fflush(stdout);
}

static void answer(const char *result) {
  Buf b = {0};
  buf_text(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
  put_id(&b);
  buf_text(&b, ",\"result\":"), buf_text(&b, result), buf_text(&b, "}");
  send_line(&b);
}

static void refuse(int code, const char *message) {
  Buf b = {0};
  buf_text(&b, "{\"jsonrpc\":\"2.0\",\"id\":");
  put_id(&b);
  buf_format(&b, ",\"error\":{\"code\":%d,\"message\":", code);
  buf_json(&b, message, strlen(message));
  buf_text(&b, "}}");
  send_line(&b);
}

static void answer_text(const char *text, size_t len, bool wrong) {
  Buf b = {0};
  buf_text(&b, "{\"content\":[{\"type\":\"text\",\"text\":");
  buf_json(&b, text, len);
  buf_format(&b, "}],\"isError\":%s}", wrong ? "true" : "false");
  answer(b.data);
}

// ---------- Values of .env ----------

static const char **hidden;
static int hidden_count, hidden_cap;

static void hide(const char *from, size_t len) {
  while (len && strchr(" \t\r", from[len - 1])) len--;
  while (len && strchr(" \t", *from)) from++, len--;
  if (len > 1 && (*from == '"' || *from == '\'') && from[len - 1] == *from) from++, len -= 2;
  if (len < 4) return; // such as a port of 80, or `on`. Without these no answer could be read any more
  const char *value = text_copy(from, len);
  if (!strcmp(value, "true") || !strcmp(value, "false")) return;
  LIST_ADD(hidden, hidden_count, hidden_cap, value);
}

static void read_settings(const char *folder) {
  int len = 0;
  const char *problem = NULL, *path = text_format("%s.env", folder), *text = file_exists(path) ? read_from(folder, ".env", &len, &problem) : NULL;
  file_tip = NULL;
  for (const char *line = text; line && line < text + len;) {
    const char *end = memchr(line, '\n', (size_t)(text + len - line)), *equals;
    if (!end) end = text + len;
    while (line < end && strchr(" \t", *line)) line++;
    if (line < end && *line != '#' && (equals = memchr(line, '=', (size_t)(end - line)))) hide(equals + 1, (size_t)(end - equals - 1));
    line = end + 1;
  }
}

static int longest_first(const void *a, const void *b) {
  size_t x = strlen(*(const char *const *)a), y = strlen(*(const char *const *)b);
  return x < y ? 1 : x > y ? -1 : 0;
}

static Buf without_settings(const char *text, size_t len) {
  Buf b = {0};
  if (hidden_count) qsort(hidden, (size_t)hidden_count, sizeof *hidden, longest_first);
  buf_text(&b, "");
  for (size_t i = 0; i < len;) {
    size_t n = 0;
    for (int k = 0; !n && k < hidden_count; k++) {
      size_t size = strlen(hidden[k]);
      if (size <= len - i && !memcmp(text + i, hidden[k], size)) n = size;
    }
    if (n) buf_text(&b, "(hidden, from .env)"), i += n;
    else buf_add(&b, text + i++, 1);
  }
  return b;
}

// ---------- One call ----------

// NULL and a message when this file is not for an AI tool.
static const char *project_file(const Json *file, const char **why) {
  *why = "Give the file from the folder of the project, such as shop" LANG_EXT ". A place outside of it cannot be used.";
  if (!file || file->len > 1000 || strlen(file->text) != file->len) return NULL;
  char *path = text_copy(file->text, file->len);
  for (char *c = path; *c; c++) {
    if ((unsigned char)*c < 32 || strchr("\"<>|?*:", *c)) return NULL;
    if (*c == '\\') *c = '/';
  }
  while (!strncmp(path, "./", 2)) path += 2;
  size_t len = strlen(path), ext = strlen(LANG_EXT);
  if (*path == '/' || *path == '-' || len <= ext || strcmp(path + len - ext, LANG_EXT)) return NULL;
  for (const char *part = path; part; part = strchr(part, '/') ? strchr(part, '/') + 1 : NULL) {
    size_t n = strcspn(part, "/");
    if (!n || part[n - 1] == '.' || part[n - 1] == ' ') return NULL; // also ..
  }
  int size;
  const char *problem = NULL;
  if (read_from("", path, &size, &problem)) return path; // it also refuses a link to another place
  *why = text_format("%s: %s%s%s", path, problem ? problem : "this file cannot be read", file_tip ? ". " : "", file_tip ? file_tip : "");
  file_tip = NULL;
  return NULL;
}

static void call(const Json *params) {
  const Json *name = json_get_text(params, "name"), *given = json_get(params, "arguments");
  const McpTool *tool = NULL;
  for (size_t i = 0; name && i < sizeof tools / sizeof *tools; i++) if (!strcmp(tools[i].name, name->text)) tool = &tools[i];
  if (!tool) return refuse(-32602, "There is no such tool. Ask for tools/list");
  if (given && given->kind != J_OBJECT) return refuse(-32602, "`arguments` must be an object");
  for (const Json *one = given ? given->first : NULL; one; one = one->next)
    if (!strstr(tool->inputs, text_format("\"%s\":{\"type\"", one->name))) return refuse(-32602, text_format("The tool `%s` has no input `%s`", tool->name, one->name));
  const char *words[6] = {0}, *why = "", *file = NULL;
  int count = 0;
  hidden = NULL, hidden_count = hidden_cap = 0;
  if (!strcmp(tool->name, "guide")) {
    const Json *topic = json_get_text(given, "topic"), *all = json_get(given, "all");
    words[count++] = "guide";
    if (topic && topic->len) {
      char *text = text_copy(topic->text, topic->len < 200 ? topic->len : 200);
      for (char *c = text; *c; c++) if ((unsigned char)*c < 32 || *c == '"' || *c == '\\') *c = ' ';
      while (*text == ' ' || *text == '-') text++;
      if (*text) words[count++] = text;
      if (*text && all && all->kind == J_TRUE) words[count++] = "--all";
    }
  } else {
    if (!(file = project_file(json_get_text(given, "file"), &why))) return answer_text(why, strlen(why), true);
    words[count++] = !strcmp(tool->name, "fix") ? "check" : tool->name;
    if (!strcmp(tool->name, "fix")) words[count++] = "--fix";
    words[count++] = file;
    if (!strcmp(tool->name, "test")) words[count++] = "--all";
    const Json *part = json_get_text(given, "name");
    if (part && part->len) {
      bool good = part->len < 200 && part->text[0] != '-';
      for (size_t i = 0; good && i < part->len; i++) good = (unsigned char)part->text[i] > 32 && !strchr("\"\\", part->text[i]);
      if (!good) return why = "Write a name such as sendBill, Order or Order.total.", answer_text(why, strlen(why), true);
      words[count++] = part->text;
    }
    const char *slash = strrchr(file, '/');
    read_settings("");
    if (slash) read_settings(text_copy(file, (size_t)(slash + 1 - file)));
  }
  const char *text, *stopped;
  int len, code = run_self(".", words, SECONDS, &text, &len, &stopped);
  Buf b = without_settings(text, (size_t)len);
  if (stopped) buf_format(&b, "%s%s", len ? "\n" : "", stopped);
  answer_text(b.data, b.len, code != 0);
}

static void list_all(void) {
  Buf b = {0};
  buf_text(&b, "{\"tools\":[");
  for (size_t i = 0; i < sizeof tools / sizeof *tools; i++) {
    buf_format(&b, "%s{\"name\":\"%s\",\"title\":\"%s\",\"description\":", i ? "," : "", tools[i].name, tools[i].title);
    buf_json(&b, tools[i].about, strlen(tools[i].about));
    buf_text(&b, ",\"inputSchema\":"), buf_text(&b, tools[i].inputs);
    buf_format(&b, ",\"annotations\":{\"readOnlyHint\":%s,\"destructiveHint\":false,\"openWorldHint\":%s}}", tools[i].only_reads ? "true" : "false", strcmp(tools[i].name, "test") ? "false" : "true");
  }
  buf_text(&b, "]}");
  answer(b.data);
}

static void handle(const Json *m) {
  const Json *method = json_get_text(m, "method"), *params = json_get(m, "params");
  asked = m;
  if (m->kind != J_OBJECT || !method) return refuse(-32600, "This is not a JSON-RPC message");
  if (!json_get(m, "id")) return; // news, such as notifications/initialized
  if (!strcmp(method->text, "ping")) return answer("{}");
  if (!strcmp(method->text, "tools/list")) return list_all();
  if (!strcmp(method->text, "tools/call")) return call(params);
  if (strcmp(method->text, "initialize")) return refuse(-32601, "This is not supported");
  static const char *const known[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
  const Json *wants = json_get_text(params, "protocolVersion");
  const char *use = known[1];
  for (int i = 0; wants && i < 4; i++) if (!strcmp(known[i], wants->text)) use = known[i];
  answer(text_format("{\"protocolVersion\":\"%s\",\"capabilities\":{\"tools\":{}},\"serverInfo\":{\"name\":\"" LANG "\",\"version\":\"" LANG_VERSION "\"},"
    "\"instructions\":\"For projects written in Asaan, with .an files. Read `guide` before you write code. In a project that you do not know, start with `map`. After each change use `check`, then `test`.\"}", use));
}

int mcp_server(void) {
#ifdef _WIN32
  _setmode(0, 0x8000), _setmode(1, 0x8000); // no changes to line ends
#endif
  char *line = malloc(MOST_IN + 1);
  if (!line) return 1;
  for (int c = 0; c != EOF;) {
    size_t len = 0;
    bool too_long = false;
    while ((c = getchar()) != EOF && c != '\n')
      if (len < MOST_IN) line[len++] = (char)c; else too_long = true;
    while (len && strchr(" \t\r", line[len - 1])) len--;
    line[len] = 0;
    asked = NULL;
    if (!len) continue;
    const Json *m = too_long ? NULL : json_read(line, len);
    if (m) handle(m);
    else refuse(-32700, too_long ? "This message is too long" : "This is not correct JSON");
    mem_free_all();
  }
  free(line);
  return 0;
}
