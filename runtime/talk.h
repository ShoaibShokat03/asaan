// The talk of a person with the helper of `ai.config`. For runtime/talk.an, which has the order of things. Here is what touches the outside:
// the kept talk (one file with a lock), the words one by one, the tools with the rights of this person, and the terminal.
#ifndef AN_TALK_H
#define AN_TALK_H

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_TALK_ID 32
static int an_talk_days = 30; // ai.log(talks: "90 days")
#define AN_TALK_MOST (4 << 20) // of one kept talk

static int64_t an_talk_who(void) { return an_web_who && an_web_now ? an_web_who() : 0; }

static an_str *an_talk_person(void) { // for the limit of one person
  char text[80];
  int64_t who = an_talk_who();
  if (who) snprintf(text, sizeof text, "user %lld", (long long)who);
  else {
    const char *a = an_web_now ? an_web_now->address : "";
    int parts = 0, n = 0;
    while (a[n] && n < 60 && !(strchr(a, ':') && a[n] == ':' && ++parts == 4)) n++; // one home has many IPv6 addresses
    snprintf(text, sizeof text, "address %.*s", n, a);
  }
  return an_from_c(text);
}

// ---------- The kept talk ----------

typedef struct {
  char id[AN_TALK_ID + 1];
  an_end *end;
  bool stopped, looks;
#ifdef _WIN32
  HANDLE file;
#else
  int file;
#endif
} an_talk;
typedef struct an_talk_tested { struct an_talk_tested *next; char id[AN_TALK_ID + 1]; an_buf text; } an_talk_tested;
static an_talk_tested *an_talk_tests;

#define an_talk_now (an_web_now ? (an_talk *)an_web_now->talk : NULL) // none in a program without visits, see near.an

static void an_talk_path(char out[80], const char *id) { snprintf(out, 80, "ai-log/talks/%s", id); }

static void an_talk_close(void *data) {
  an_talk *t = data;
  if (!an_ai_testing) {
#ifdef _WIN32
    CloseHandle(t->file);
#else
    close(t->file);
#endif
  }
  free(t);
}

static void an_talk_over(void *talk) { an_end_done(((an_talk *)talk)->end, true); } // the visit is over

static void an_talk_old(void) { // talks of more than 30 days, or what ai.log says
#ifdef _WIN32
  WIN32_FIND_DATAA f;
  FILETIME now;
  GetSystemTimeAsFileTime(&now);
  HANDLE all = FindFirstFileA("ai-log\\talks\\*", &f);
  if (all == INVALID_HANDLE_VALUE) return;
  do {
    uint64_t a = (uint64_t)now.dwHighDateTime << 32 | now.dwLowDateTime, b = (uint64_t)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime;
    char path[80];
    if ((strlen(f.cFileName) != AN_TALK_ID && !strstr(f.cFileName, ".stop")) || strlen(f.cFileName) > 60 || a < b || a - b < (uint64_t)an_talk_days * 86400 * 10000000) continue;
    an_talk_path(path, f.cFileName);
    DeleteFileA(path);
  } while (FindNextFileA(all, &f));
  FindClose(all);
#else
  DIR *all = opendir("ai-log/talks");
  time_t now = time(NULL);
  for (struct dirent *f; all && (f = readdir(all));) {
    char path[80];
    struct stat s;
    if ((strlen(f->d_name) != AN_TALK_ID && !strstr(f->d_name, ".stop")) || strlen(f->d_name) > 60) continue;
    an_talk_path(path, f->d_name);
    if (!stat(path, &s) && now - s.st_mtime > (time_t)an_talk_days * 86400) unlink(path);
  }
  if (all) closedir(all);
#endif
}

// "": a new talk. Gives what is kept, NULL when it is gone, and "busy" while another visit has it.
static an_str *an_talk_open(const an_str *id, int line) {
  bool fresh = !id->len;
  char path[80];
  if (!fresh && id->len != AN_TALK_ID) return NULL;
  for (int64_t i = 0; i < id->len; i++) if (!strchr("0123456789abcdef", id->data[i]) || !id->data[i]) return NULL; // it is the name of a file
  an_talk *t = calloc(1, sizeof *t);
  if (!t) an_no_memory();
  if (fresh) {
    unsigned char random[AN_TALK_ID / 2];
    if (!an_random(random, sizeof random)) return free(t), an_fail(an_from_c("A new talk could not be started"), false, line), NULL;
    for (size_t i = 0; i < sizeof random; i++) snprintf(t->id + 2 * i, 3, "%02x", random[i]);
  } else memcpy(t->id, id->data, AN_TALK_ID);
  an_str *text = NULL;
  if (an_ai_testing) {
    an_talk_tested *k = an_talk_tests;
    while (k && strcmp(k->id, t->id)) k = k->next;
    if (!k && !fresh) return free(t), NULL;
    text = k ? an_new_text(k->text.len) : an_new_text(0);
    if (k) memcpy(text->data, k->text.data, (size_t)k->text.len);
  } else {
    int64_t size = 0;
    an_talk_path(path, t->id);
#ifdef _WIN32
    LARGE_INTEGER big = {0};
    DWORD n = 0;
    if (fresh) CreateDirectoryA("ai-log", NULL), CreateDirectoryA("ai-log\\talks", NULL), an_talk_old();
    t->file = CreateFileA(path, GENERIC_READ | GENERIC_WRITE | DELETE, FILE_SHARE_DELETE, NULL, fresh ? CREATE_NEW : OPEN_EXISTING, 0, NULL); // nobody else can open it now
    if (t->file == INVALID_HANDLE_VALUE) {
      bool busy = GetLastError() == ERROR_SHARING_VIOLATION;
      free(t);
      if (fresh) an_fail(an_from_c(AN_AI_CLOSED), false, line);
      return busy ? an_from_c("busy") : NULL;
    }
    GetFileSizeEx(t->file, &big);
    size = big.QuadPart;
    if (size <= AN_TALK_MOST) text = an_new_text(size);
    if (text && (!ReadFile(t->file, text->data, (DWORD)size, &n, NULL) || n != size)) an_release(text), text = NULL;
#else
    struct stat s;
    if (fresh) mkdir("ai-log", 0700), mkdir("ai-log/talks", 0700), an_talk_old();
    t->file = open(path, O_RDWR | O_APPEND | O_CLOEXEC | (fresh ? O_CREAT | O_EXCL : 0), 0600);
    if (t->file < 0) {
      free(t);
      if (fresh) an_fail(an_from_c(AN_AI_CLOSED), false, line);
      return NULL;
    }
    if (flock(t->file, LOCK_EX | LOCK_NB)) return close(t->file), free(t), an_from_c("busy");
    if (!fstat(t->file, &s)) size = s.st_size;
    if (size <= AN_TALK_MOST) text = an_new_text(size);
    if (text && pread(t->file, text->data, (size_t)size, 0) != size) an_release(text), text = NULL;
#endif
    if (text && !an_utf8_ok(text->data, text->len)) an_release(text), text = NULL;
    if (!text) return an_talk_close(t), NULL;
  }
  an_web_now->talk = t;
  t->end = an_on_end(an_talk_close, t);
  if (!t->end) an_talk_close(t), an_stop(line, "There is not enough memory");
  return text;
}

static an_str *an_talk_id(void) { return an_from_c(an_talk_now ? an_talk_now->id : ""); }

static void an_talk_keep(const an_str *lines, int line) {
  an_talk *t = an_talk_now;
  if (!t) return;
  if (an_ai_testing) {
    an_owner *owner = an_owner_use(NULL); // it lives longer than this test
    an_talk_tested *k = an_talk_tests;
    while (k && strcmp(k->id, t->id)) k = k->next;
    if (!k) {
      k = calloc(1, sizeof *k);
      if (!k) an_no_memory();
      memcpy(k->id, t->id, sizeof k->id);
      k->next = an_talk_tests, an_talk_tests = k;
    }
    an_put(&k->text, lines->data, lines->len);
    an_owner_use(owner);
    return;
  }
#ifdef _WIN32
  DWORD n = 0;
  LARGE_INTEGER none = {0};
  bool ok = SetFilePointerEx(t->file, none, NULL, FILE_END) && WriteFile(t->file, lines->data, (DWORD)lines->len, &n, NULL) && n == lines->len;
#else
  bool ok = write(t->file, lines->data, (size_t)lines->len) == lines->len;
#endif
  if (!ok) an_fail(an_from_c("The talk could not be saved. Is the disk full?"), false, line);
}

static void an_talk_only_looks(void) { if (an_talk_now) an_talk_now->looks = true; }

// The person wrote `stop` while a plan is being done. That visit has the talk, so a file next to it says it.
static void an_talk_halt(const an_str *id) {
  char path[80];
  if (an_ai_testing || id->len != AN_TALK_ID) return;
  for (int64_t i = 0; i < id->len; i++) if (!id->data[i] || !strchr("0123456789abcdef", id->data[i])) return;
  snprintf(path, sizeof path, "ai-log/talks/%.*s", AN_TALK_ID, id->data);
#ifdef _WIN32
  if (GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return;
  strcat(path, ".stop");
  HANDLE h = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_DELETE, NULL, OPEN_ALWAYS, 0, NULL);
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
#else
  if (access(path, F_OK)) return;
  strcat(path, ".stop");
  int h = open(path, O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
  if (h >= 0) close(h);
#endif
}

static bool an_talk_stopped(void) { // takes the sign away, and remembers it for this visit
  an_talk *t = an_talk_now;
  char path[80];
  if (!t || an_ai_testing) return false;
  snprintf(path, sizeof path, "ai-log/talks/%s.stop", t->id);
#ifdef _WIN32
  if (DeleteFileA(path)) t->stopped = true;
#else
  if (!unlink(path)) t->stopped = true;
#endif
  return t->stopped;
}

static bool an_talk_is_here(void) { return an_talk_here; }

static void an_talk_forget(void) {
  an_talk *t = an_talk_now;
  char path[80];
  if (!t) return;
  for (an_talk_tested **k = &an_talk_tests; an_ai_testing && *k; k = &(*k)->next) if (!strcmp((*k)->id, t->id)) {
    an_talk_tested *old = *k;
    *k = old->next;
    free(old->text.data), free(old);
    return;
  }
  if (an_ai_testing) return;
  an_talk_path(path, t->id);
#ifdef _WIN32
  DeleteFileA(path); // goes when the file is closed
#else
  unlink(path);
#endif
}

// ---------- What the person sees ----------

static bool an_talk_words;   // the last thing in the terminal was a word of the AI, without a new line
static char an_talk_asks[80], an_talk_is[AN_TALK_ID + 1]; // for the terminal: the question that waits, and the talk
static bool an_talk_signs;
static char *an_talk_more; // the whole plan, for `show`
static int64_t an_talk_more_len;

static void an_talk_print(const char *s, int64_t len) { // no codes for the terminal inside a text of others
  for (int64_t i = 0; i < len; i++) if ((unsigned char)s[i] >= 0x20 || s[i] == '\n' || s[i] == '\t') fputc(s[i], stdout);
}

static void an_talk_show_here(const an_json *e) {
  for (int i = 0; i < e->count; i++) {
    const an_json *v = &e->fields[i].value;
    const an_str *name = e->fields[i].name;
    const an_str *s = v->kind == AN_JSON_TEXT ? v->text : NULL;
    bool is_say = an_is_name(name, "say");
    if (!is_say && an_talk_words) fputc('\n', stdout), an_talk_words = false;
    if (is_say && s) an_talk_print(s->data, s->len), an_talk_words = true;
    else if (an_is_name(name, "talk") && s) snprintf(an_talk_is, sizeof an_talk_is, "%.*s", (int)s->len, s->data);
    else if (an_is_name(name, "show") && s) {
      for (int64_t at = 0, end; at < s->len; at = end) { // each card is a line
        static const char card[] = "<div class=\"an-chat-card\">";
        for (end = at + 1; end < s->len && (s->len - end < (int64_t)sizeof card - 1 || memcmp(s->data + end, card, sizeof card - 1)); end++) {}
        an_str *words = an_visit_words(s->data + at, end - at);
        fputs("  * ", stdout), an_talk_print(words->data, words->len), fputc('\n', stdout);
        an_release(words);
      }
    } else if (an_is_name(name, "ask") && s) printf("\n"), an_talk_print(s->data, s->len), fputc('\n', stdout);
    else if (an_is_name(name, "more") && s) {
      free(an_talk_more);
      an_talk_more = malloc((size_t)s->len + 1);
      if (!an_talk_more) an_no_memory();
      memcpy(an_talk_more, s->data, (size_t)(an_talk_more_len = s->len));
    } else if (an_is_name(name, "id") && s) snprintf(an_talk_asks, sizeof an_talk_asks, "%.*s", (int)s->len, s->data);
    else if (an_is_name(name, "login")) an_talk_signs = true;
    else if (an_is_name(name, "problem") && s) printf("Problem: "), an_talk_print(s->data, s->len), fputc('\n', stdout);
    else if (an_is_name(name, "did") && s) printf("  ("), an_talk_print(s->data, s->len), printf(")\n");
  }
  fflush(stdout);
}

// One line of JSON for the page. In a test they are collected.
static void an_talk_say(const an_str *event) {
  an_web_call *c = an_web_now;
  c->talked = true;
  if (an_talk_here) {
    an_json value;
    an_json_error e;
    if (an_json_parse_bytes(event->data, event->len, NULL, &value, &e)) an_talk_show_here(&value), an_json_free(&value);
    return;
  }
  if (!c->response->conn) {
    an_put(&c->said, event->data, event->len), an_put(&c->said, "\n", 1);
    return;
  }
  an_str *end = an_from_c("\n"), *text = an_join2(event, end);
  if (!an_stream_started(c)) {
    an_http_set_header(c->response, an_view_of("Content-Type"), an_view_of("application/x-ndjson; charset=utf-8"));
    an_http_set_header(c->response, an_view_of("Cache-Control"), an_view_of("no-store"));
  }
  an_server_stream_send(text, 0);
  an_release(text), an_release(end);
}

// The page of login comes back to `path` later
static void (*an_talk_login)(an_web_call *c, an_view path); // set by login.h
static void an_talk_back(const an_str *path) { if (an_talk_login && path->len < 1000) an_talk_login(an_web_now, an_str_view(path)); }

// ---------- Tools ----------

static const an_web_route *an_talk_tool(const char *name, int64_t len) {
  for (int i = 0; i < an_web_all.count; i++) {
    const char *tool = an_web_all.routes[i].tool;
    if (tool && (int64_t)strlen(tool) == len && !memcmp(tool, name, (size_t)len)) return &an_web_all.routes[i];
  }
  return NULL;
}

static an_str *an_talk_tools(const an_str *names, int line) { // "findTeas order"
  an_json_out o = {0};
  an_json_open(&o, '[');
  for (int64_t i = 0, end; i < names->len; i = end + 1) {
    for (end = i; end < names->len && names->data[end] != ' ';) end++;
    const an_web_route *r = an_talk_tool(names->data + i, end - i);
    if (!r) continue;
    an_json_open(&o, '{');
    an_mcp_word(&o, "name", r->tool);
    an_mcp_word(&o, "description", r->about);
    an_mcp_open(&o, "input_schema", '{');
    an_mcp_word(&o, "type", "object");
    an_mcp_open(&o, "properties", '{');
    for (int k = 0; k < r->input_count; k++) {
      an_json_put_name(&o, r->inputs[k].name, (int64_t)strlen(r->inputs[k].name));
      an_mcp_schema(&o, r->inputs[k].type, r->inputs[k].rules, 0);
    }
    an_json_close(&o, '}');
    an_mcp_open(&o, "required", '[');
    for (int k = 0; k < r->input_count; k++) if (r->needed >> k & 1) an_mcp_text(&o, an_from_c(r->inputs[k].name));
    an_json_close(&o, ']');
    an_json_close(&o, '}');
    an_json_close(&o, '}');
  }
  an_json_close(&o, ']');
  const char *reason = NULL;
  an_str *text = an_json_done(&o, &reason);
  if (!text) an_fail(an_from_c(reason), false, line);
  return text;
}

// A visit of the tool's own address, by the same person. So its rules, `allow` and `limit` are the same as always.
// Gives the status, the answer, and the parts for the person.
static an_list *an_talk_call(const an_type *type, const an_str *name, an_str *inputs, an_str *yes, int line) {
  (void)line;
  an_web_call *me = an_web_now;
  an_list *out = an_new_list(type, 3);
  const an_web_route *r = an_talk_tool(name->data, name->len);
  an_buf shown = {0};
  an_http_response answer = {.conn = me->response->conn};
  char status[16];
  snprintf(status, sizeof status, "404");
  if (r) {
    an_str *path = an_from_c(r->path);
    an_http_request inside = *me->request;
    inside.path = path, inside.target = an_str_view(path), inside.body = an_str_view(inputs), inside.method = an_view_of("POST");
    inside.shown = &shown, inside.yes = yes->len ? yes : NULL, inside.looks = (me->talk && ((an_talk *)me->talk)->looks) || (me->request->work && me->route->task);
    an_web_handle(&inside, &answer, (void *)&an_web_all);
    an_now->visit = me;
    snprintf(status, sizeof status, "%d", answer.status ? answer.status : 200);
    an_release(path);
  }
  an_view body = {answer.body.data ? answer.body.data : "", answer.body.len};
  an_str *first = an_from_c(status), *text = an_view_text(body), *parts = an_buf_text(&shown);
  if (!text) text = an_from_c("The answer is not text");
  an_list_add(&out, &first), an_list_add(&out, &text), an_list_add(&out, &parts);
  an_http_response_free(&answer);
  return out;
}

// ---------- The question to the AI, with the answer word by word ----------

// The most tokens that the answer can have now, and takes the money for them. 0: a limit is reached, and `which` says which one.
static int64_t an_talk_take(const an_str *who, int64_t who_limit, const an_str *app, int64_t app_limit, int64_t limit, int64_t into, int64_t out, int line) {
  an_ai_door d;
  if (!an_ai_open(&d)) return an_fail(an_from_c(AN_AI_CLOSED), false, line), 0;
  an_ai_state *s = d.state;
  an_ai_today(s);
  int64_t *mine = an_ai_purse(s, who), *all = an_ai_purse(s, app);
  int64_t left[5] = {limit - s->spent, app_limit - *all, who_limit - *mine, INT64_MAX, INT64_MAX}, tokens = 8000; // the company and the department: see an_ai_shares
  an_ai_share(s, app, 0, left + 3);
  int short_of = 0;
  for (int i = 0; i < 5; i++) {
    int64_t can = (left[i] - into) / (out > 0 ? out : 1);
    if (can < tokens) tokens = can, short_of = i;
  }
  if (tokens < 1200) tokens = -1 - short_of;
  else {
    int64_t most = into + tokens * out;
    s->spent += most, *mine += most, *all += most;
    an_ai_share(s, app, most, NULL);
  }
  an_ai_close(&d, tokens > 0);
  return tokens;
}

static void an_talk_give(const an_str *who, const an_str *app, int64_t most, int64_t real) {
  an_ai_door d;
  if (!an_ai_open(&d)) return;
  if (d.state->day == an_ai_day()) {
    int64_t *all[] = {&d.state->spent, an_ai_purse(d.state, who), an_ai_purse(d.state, app)};
    for (int i = 0; i < 3; i++) if ((*all[i] += real - most) < 0) *all[i] = 0;
    an_ai_share(d.state, app, real - most, NULL);
  }
  an_ai_close(&d, true);
}

// `chat`: a service with the form of "chat completions", see service.an. `think`: 0 it is not clear yet if the answer begins with <think>, 1 it thinks, 2 it speaks
typedef struct { an_buf line, all, held; an_str *who, *app; int64_t most, into, out; bool over, chat, said; int think; } an_talk_ear;

static void an_talk_left(void *data) { // the person closed the page in the middle: what came so far is counted
  an_talk_ear *ear = data;
  if (!ear->over) {
    int64_t real = ear->into + (ear->all.len / 8 + 200) * ear->out;
    an_talk_give(ear->who, ear->app, ear->most, real < ear->most ? real : ear->most);
  }
  free(ear->line.data), free(ear->all.data), free(ear->held.data);
  an_release(ear->who), an_release(ear->app);
  free(ear);
}

static void an_talk_word_came(an_talk_ear *ear, const char *s, int64_t len) {
  if (!len) return;
  an_buf b = {0};
  an_put(&b, s, len);
  an_str *text = an_buf_text(&b);
  an_json_out o = {0};
  const char *reason;
  an_json_open(&o, '{');
  an_json_put_name(&o, "say", 3), an_json_put_text(&o, text);
  an_json_close(&o, '}');
  an_str *event = an_json_done(&o, &reason);
  if (event) ear->said = true, an_talk_say(event), an_release(event);
  an_release(text);
}

// Some models on the own computer write what they think as <think>...</think> before the answer. The person does not see it
static void an_talk_chat_word(an_talk_ear *ear, const char *s, int64_t len, bool end) {
  static const char open[] = "<think>", close[] = "</think>";
  if (ear->think == 2) { an_talk_word_came(ear, s, len); return; }
  an_put(&ear->held, s, len);
  const char *h = ear->held.data;
  int64_t n = ear->held.len, at = 0;
  while (at < n && (h[at] == ' ' || h[at] == '\n' || h[at] == '\r' || h[at] == '\t')) at++;
  if (ear->think == 0) {
    int64_t same = n - at < 7 ? n - at : 7;
    if (same && memcmp(h + at, open, (size_t)same)) { ear->think = 2, an_talk_word_came(ear, h + at, n - at); return; }
    if (same < 7) { if (end) an_talk_word_came(ear, h + at, n - at); return; }
    ear->think = 1;
  }
  for (int64_t i = at; i + 8 <= n; i++) {
    if (memcmp(h + i, close, 8)) continue;
    for (i += 8; i < n && (h[i] == ' ' || h[i] == '\n' || h[i] == '\r' || h[i] == '\t');) i++;
    ear->think = i < n ? 2 : 0; // 0: spaces can still come
    if (i < n) an_talk_word_came(ear, h + i, n - i);
    ear->held.len = 0;
    return;
  }
}

static void an_talk_heard(void *data, int status, const char *s, int64_t len) {
  an_talk_ear *ear = data;
  an_put(&ear->all, s, len);
  if (status != 200) return;
  for (int64_t i = 0; i < len; i++) {
    if (s[i] != '\n') { an_put(&ear->line, s + i, 1); continue; }
    an_json e;
    an_json_error problem;
    if (ear->line.len > 5 && !memcmp(ear->line.data, "data:", 5) && an_http_find((an_view){ear->line.data, ear->line.len}, an_view_of(ear->chat ? "\"content\"" : "text_delta")) &&
        an_json_parse_bytes(ear->line.data + 5, ear->line.len - 5, NULL, &e, &problem)) {
      const an_json *from = &e;
      if (ear->chat) {
        const an_json *all = e.kind == AN_JSON_OBJECT ? an_json_find(&e, "choices", 7) : NULL;
        from = all && all->kind == AN_JSON_LIST && all->count ? all->items : NULL;
      }
      const an_json *delta = from && from->kind == AN_JSON_OBJECT ? an_json_find(from, "delta", 5) : NULL, *kind = delta && delta->kind == AN_JSON_OBJECT ? an_json_find(delta, "type", 4) : NULL;
      const an_json *text = ear->chat ? delta && delta->kind == AN_JSON_OBJECT ? an_json_find(delta, "content", 7) : NULL : kind && kind->kind == AN_JSON_TEXT && an_is_name(kind->text, "text_delta") ? an_json_find(delta, "text", 4) : NULL;
      if (text && text->kind == AN_JSON_TEXT && text->text->len) {
        if (ear->chat) an_talk_chat_word(ear, text->text->data, text->text->len, false);
        else an_talk_word_came(ear, text->text->data, text->text->len);
      }
      an_json_free(&e);
    }
    ear->line.len = 0;
  }
}

// Gives "200 0" or "429 5" (the status, and the seconds to wait) and then the whole answer from the second line on.
// "0 0" and the reason: the service cannot be reached, and the person has seen nothing yet. `beta` is "chat" for the other services.
static an_str *an_talk_ask(const an_str *address, const an_str *key, const an_str *beta, const an_str *body, an_str *who, an_str *app, int64_t most, int64_t into, int64_t out, int line) {
  an_http_pairs headers = {0};
  an_fetch_answer answer = {0};
  an_fetch_error e = {0};
  an_talk_ear *ear = calloc(1, sizeof *ear);
  if (!ear) an_no_memory();
  *ear = (an_talk_ear){.who = an_keep(who), .app = an_keep(app), .most = most, .into = into, .out = out, .chat = an_is_name(beta, "chat")};
  an_end *end = an_on_end(an_talk_left, ear);
  if (!end) an_stop(line, "There is not enough memory");
  bool ok = an_http_pairs_add(&headers, an_from_c("Content-Type"), an_from_c("application/json"));
  if (ear->chat) {
    if (ok && key->len) {
      an_str *bearer = an_from_c("Bearer ");
      ok = an_http_pairs_add(&headers, an_from_c("Authorization"), an_join2(bearer, key));
      an_release(bearer);
    }
  } else ok = ok && an_http_pairs_add(&headers, an_from_c("x-api-key"), an_keep((an_str *)key)) &&
            an_http_pairs_add(&headers, an_from_c("anthropic-version"), an_from_c("2026-10-21")) && (!beta->len || an_http_pairs_add(&headers, an_from_c("anthropic-beta"), an_keep((an_str *)beta)));
  if (!ok) an_no_memory();
  an_fetch_options o = {.method = "POST", .headers = &headers, .body = an_str_view(body), .time_ms = 600000, .max_size = 40 << 20, .redirects = -1, .piece = an_talk_heard, .piece_data = ear};
  ok = an_fetch(an_str_view(address), &o, &answer, &e);
  an_str *text = NULL;
  if (!ok) {
    an_str *a = an_from_c("The AI cannot be reached: "), *b = an_from_c(e.message);
    an_str *why = an_join2(a, b);
    an_release(a), an_release(b);
    if (ear->said) an_fail(why, false, line);
    else {
      an_str *none = an_from_c("0 0\n");
      text = an_join2(none, why);
      an_release(none), an_release(why);
    }
  } else {
    if (ear->chat && answer.status == 200 && ear->think == 0) an_talk_chat_word(ear, "", 0, true);
    char first[40];
    const an_str *wait = an_fetch_header(&answer, "retry-after");
    snprintf(first, sizeof first, "%d %d\n", answer.status, wait ? atoi(wait->data) : -1);
    an_buf b = {0};
    an_put_c(&b, first), an_put(&b, answer.body.data ? answer.body.data : "", answer.body.len);
    text = an_buf_text(&b);
    if (!an_utf8_ok(text->data, text->len)) an_release(text), text = NULL, an_fail(an_from_c("The AI gave an answer that cannot be read"), false, line);
    ear->over = true; // talk.an counts it exactly now
  }
  an_end_done(end, true);
  an_fetch_answer_free(&answer);
  an_http_pairs_free(&headers);
  return text;
}

// ---------- asaan talk shop.an ----------

static void an_talk_start(void) { an_web_talk_over = an_talk_over; }

static int64_t an_talk_as; // --as 3: the number of the user
static an_head *(*an_talk_user)(int64_t id); // set by login.h

#ifdef AN_TALK_HERE
static void an_talk_send(const char *path, const char *say, int64_t len, const char *act, const char *id) {
  an_json_out o = {0};
  const char *reason;
  an_str *words = an_new_text(len), *to = an_from_c(path), *text = NULL, *html = NULL, *went = NULL;
  if (len) memcpy(words->data, say, (size_t)len);
  char what[120];
  snprintf(what, sizeof what, "%s%s", act, id);
  an_json_open(&o, '{');
  an_json_put_name(&o, "say", 3), an_json_put_text(&o, words);
  an_mcp_word(&o, "talk", an_talk_is), an_mcp_word(&o, "act", what);
  an_json_close(&o, '}');
  an_str *body = an_json_done(&o, &reason);
  an_head *user = NULL;
  if (an_talk_as && an_talk_user) {
    user = an_talk_user(an_talk_as);
    an_talk_as = 0;
    if (!user) an_stop(0, "There is no user with this number");
  }
  int64_t status = 200;
  *an_talk_asks = 0, an_talk_signs = false;
  free(an_talk_more), an_talk_more = NULL;
  if (body) an_web_visit(&(an_visit_how){.path = to, .json = body, .user = user}, &status, &text, &html, &went, 0);
  if (user) an_drop(user);
  if (an_talk_words) fputc('\n', stdout), an_talk_words = false;
  if (status >= 400 && text) printf("Problem: "), an_talk_print(text->data, text->len), fputc('\n', stdout);
  if (text) an_release(text);
  if (html) an_release(html);
  if (went) an_release(went);
  if (body) an_release(body);
  an_release(words), an_release(to);
}

static bool an_talk_word(const an_str *s, const char *a, const char *b) {
  return (s->len == (int64_t)strlen(a) && !strncasecmp(s->data, a, strlen(a))) || (s->len == (int64_t)strlen(b) && !strncasecmp(s->data, b, strlen(b)));
}

static void an_talk_run(const char *name, const char *path) {
  an_talk_here = true;
  printf("%s, an AI. Write your question, `new` for a new talk, or `exit`\n", name);
  for (;;) {
    fputs(*an_talk_asks ? an_talk_more ? "(yes / show / no) > " : "(yes / no) > " : "\n> ", stdout);
    fflush(stdout);
    an_str *s = an_read_input(0);
    if (!s) break;
    char id[80];
    snprintf(id, sizeof id, "%s", an_talk_asks);
    if (!s->len) {}
    else if (*id && an_talk_word(s, "yes", "y")) an_talk_send(path, "", 0, "yes:", id);
    else if (*id && an_talk_more && an_talk_word(s, "show", "s")) an_talk_print(an_talk_more, an_talk_more_len), fputc('\n', stdout);
    else if (*id && an_talk_word(s, "no", "n")) an_talk_send(path, "", 0, "no:", id);
    else if (an_talk_word(s, "exit", "quit")) { an_release(s); break; }
    else if (an_talk_word(s, "new", "/new")) an_talk_send(path, "", 0, "new", ""), *an_talk_is = 0;
    else an_talk_send(path, s->data, s->len, "", "");
    if (an_talk_signs) puts("This needs a user. Start again with the number of one, like: asaan talk shop.an --as 1");
    an_release(s);
  }
  if (*an_talk_is) an_talk_send(path, "", 0, "new", ""); // nothing of the terminal stays
  an_visit_end();
}
#endif

#pragma GCC diagnostic pop
#endif
