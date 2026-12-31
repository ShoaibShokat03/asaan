// The steps of a task, see runtime/work.an and src/work_parse.h.
//
// The queue visits POST /tasks/monthReport for each step, as the person who the work is for. So `allow`, the inputs and the rows of
// each person are checked again for each step, also days later. Nobody else can visit this address.
#ifndef AN_WORK_H
#define AN_WORK_H
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

static int an_work_company_field = -1; // of the class User: its company
static int64_t (*an_work_find_user)(const an_str *email, int line); // these two are set by login.h
static int64_t (*an_work_user_company)(int64_t id, int field, int line);
static an_str *(*an_work_user_role)(int64_t id, int line);

static void an_work_add(const an_str *name, int64_t id, int64_t step, int line);
static void an_work_now(void);

static an_work_step *an_work_here(void) { return an_web_now && an_web_now->request ? an_web_now->request->work : NULL; }

static const an_web_route *an_work_route(const char *name, int64_t len) {
  for (int i = 0; i < an_web_all.count; i++) {
    const char *task = an_web_all.routes[i].task;
    if (task && (int64_t)strlen(task) == len && !memcmp(task, name, (size_t)len)) return &an_web_all.routes[i];
  }
  return NULL;
}

// ---------- In the code of a task ----------

static bool an_step_here(int step, bool asks) {
  an_work_step *w = an_work_here();
  if (!w || w->step != step) return false;
  w->asks = asks;
  return true;
}

// What a step before this one has made
static void an_step_get(const char *name, const an_type *t, void *place, int line) {
  const an_work_step *w = an_work_here();
  const an_json *v = an_json_find(&w->kept, name, (int64_t)strlen(name));
  char b[300];
  if (!v || v->kind != AN_JSON_TEXT) {
    snprintf(b, sizeof b, "`%s` was not saved by the step before. Has this task changed since the work started? Then stop this work, and start a new one", name);
    return an_fail(an_from_c(b), false, line);
  }
  an_value_from_json(t, v->text, place, line);
}

static void an_step_keep(const char *name, const an_type *t, const void *place, int line) {
  an_work_step *w = an_work_here();
  if (an_failure) return;
  an_str *text = an_value_to_json(t, place, line);
  if (an_failure) return;
  w->size += text->len;
  if (w->size > 4 << 20) an_fail(an_from_c("The values for the later steps are too big. Save them in the database, and read them there again"), false, line);
  else an_json_put_name(&w->out, name, (int64_t)strlen(name)), an_json_put_text(&w->out, text);
  an_release(text);
}

static void an_step_done(void) { if (!an_failure) an_work_here()->done = true; }

// `ask` in a step. The yes came some time ago, and is in the row. It counts once, and only for exactly this question
static bool an_work_same(const an_str *approved, const an_str *question) {
  int64_t n = question->len;
  if (!approved->len || approved->len < n || memcmp(approved->data, question->data, (size_t)n)) return false;
  if (!an_action_sum) return approved->len == n;
  return approved->len == n + 1 + an_action_sum->len && approved->data[n] == '\n' && !memcmp(approved->data + n + 1, an_action_sum->data, (size_t)an_action_sum->len);
}
static bool an_work_ask(const an_str *question, int line) {
  an_work_step *w = an_work_here();
  if (!w) return false;
  if (an_work_same(w->approved, question)) {
    an_db_error e = {0};
    int64_t changed = 0;
    an_db_value id = an_db_int(w->id), old = an_db_text(w->approved);
    an_data_own = true; // from here on, a program that ends in the middle does not do this again by itself
    if (!an_data_do(NULL, &changed, &e, "update asaan_work set approved = '', sure = 1 where id = {} and approved = {} and state = 'running'", &id, &old)) return an_data_fail(&an_db_main, &e, line), true;
    if (changed == 1) {
      an_web_now->said_yes = w->sure = true;
      return true;
    }
  }
  w->question = an_keep((an_str *)question);
  if (an_action_sum) w->sum = an_keep(an_action_sum);
  an_web_now->ask_answer = an_from_c("{}"), an_web_now->ask_status = 428;
  an_fail(an_from_c("The person must say yes first"), true, line);
  return true;
}

// ---------- For work.an ----------

static void an_work_over(an_web_call *c) { // after the code of the step, before its answer is made
  an_work_step *w = c->request->work;
  if (!c->route->task || w->question || (!an_failure && !c->status)) return; // a tool of an agent has its own answer
  if (an_failure) w->is_public = an_failure_public, w->problem = an_keep(an_failure);
  else w->is_public = true, w->problem = c->status == 401 ? an_from_c("The account that this work is for is not there anymore") : c->mistake_text.len ? an_view_text((an_view){c->mistake_text.data, c->mistake_text.len}) : an_from_c(c->problem);
}

// Gives: done, ask, no or bad; the question or the problem; what is kept; "sure" when the yes was used; and the sum of the question
static an_list *an_work_visit_step(const an_type *type, const an_str *name, an_str *inputs, an_str *kept, int64_t step, int64_t id, int64_t person, an_str *approved, int line) {
  an_list *out = an_new_list(type, 5);
  const an_web_route *r = an_work_route(name->data, name->len);
  an_work_step w = {.task = r ? r->task : "", .step = (int)step, .id = id, .approved = approved};
  an_json_error wrong;
  const char *state = "bad";
  if (an_ai_testing && !an_visit_ready) an_web_setup_start(), an_site_start(), an_visit_ready = true;
  if (!r) w.problem = an_from_c("This program has no such task anymore");
  else if (!an_json_parse(kept, NULL, &w.kept, &wrong)) w.problem = an_from_c("What the steps before have saved cannot be read");
  else {
    an_web_call *me = an_web_now;
    static const an_http_limits limits = {.max_line = 65536, .max_headers = 100, .max_header_bytes = 262144, .max_body = INT64_MAX / 4};
    an_http_parser parser;
    an_http_parser_start(&parser, &limits);
    an_http_response answer = {0};
    an_str *path = an_from_c(r->path);
    an_http_request inside = an_http_request_of(&parser, "the queue");
    inside.path = path, inside.target = an_str_view(path), inside.body = an_str_view(inputs), inside.method = an_view_of("POST");
    inside.work = &w, inside.as = person;
    an_json_open(&w.out, '{');
    for (int i = 0; i < w.kept.count; i++) an_json_put_name(&w.out, w.kept.fields[i].name->data, w.kept.fields[i].name->len), an_json_put_tree(&w.out, &w.kept.fields[i].value);
    w.size = kept->len;
    an_web_handle(&inside, &answer, (void *)&an_web_all);
    an_now->visit = me;
    an_json_close(&w.out, '}');
    an_http_response_free(&answer);
    an_json_free(&w.kept);
    an_release(path);
    if (r->is_second && step >= 0 && !w.question && !w.problem) w.done = true; // it can end with `return`
    if (w.question) state = "ask";
    else if (!w.problem && w.more) state = "more";
    else if (!w.problem && w.rest) state = "rest";
    else if (!w.problem && (w.done || step < 0)) state = "done";
    else if (w.is_public) state = "no";
    if (w.rest && !w.problem) {
      char seen[24];
      snprintf(seen, sizeof seen, "%lld", (long long)w.seen);
      w.problem = an_from_c(seen);
    } else if (!w.question && !w.problem && !w.done && step >= 0) w.problem = an_from_c("This task has fewer steps than when the work started");
  }
  const char *reason = NULL;
  an_str *first = an_from_c(state), *more = w.question ? w.question : w.problem ? w.problem : an_from_c(""), *all = r && w.out.bytes.len ? an_json_done(&w.out, &reason) : an_from_c("{}"), *sure = an_from_c(w.sure ? "sure" : ""), *sum = w.sum ? w.sum : an_from_c("");
  if (!all) all = an_from_c("{}");
  an_list_add(&out, &first), an_list_add(&out, &more), an_list_add(&out, &all), an_list_add(&out, &sure), an_list_add(&out, &sum);
  (void)line;
  return out;
}

static int64_t an_work_id(void) { return an_work_here() ? an_work_here()->id : 0; }
static an_str *an_work_approved(void) { return an_work_here() ? an_keep(an_work_here()->approved) : an_from_c(""); }
static void an_work_wait(an_str *question) { if (an_work_here()) an_work_here()->question = an_keep(question); }
// The lead of a team waits for its members, see agent.an
static void an_work_rest(int64_t seen) { if (an_work_here()) an_work_here()->rest = true, an_work_here()->seen = seen; }
static void an_work_more(void) { if (an_work_here()) an_work_here()->more = true; }

// tool, asks (an action that asks first) or acts (one `without asking`)
static an_str *an_work_kind(const an_str *name) {
#ifdef AN_TALK_H
  const an_web_route *r = an_talk_tool(name->data, name->len);
#else
  const an_web_route *r = NULL;
  (void)name;
#endif
  return an_from_c(!r || !r->action ? "tool" : r->asks ? "asks" : "acts");
}

// The role that must say yes too, and from which sum on. Of an action, or of a task
static an_list *an_work_second(const an_type *type, const an_str *name) {
  an_list *out = an_new_list(type, 2);
  const an_web_route *r = an_work_route(name->data, name->len);
#ifdef AN_TALK_H
  if (!r) r = an_talk_tool(name->data, name->len);
#else
  for (int i = 0; !r && i < an_web_all.count; i++) if (an_web_all.routes[i].tool && (int64_t)strlen(an_web_all.routes[i].tool) == name->len && !memcmp(an_web_all.routes[i].tool, name->data, (size_t)name->len)) r = &an_web_all.routes[i];
#endif
  an_str *role = an_from_c(r && r->second ? r->second : ""), *above = an_from_c(r && r->second_above ? r->second_above : "");
  an_list_add(&out, &role), an_list_add(&out, &above);
  return out;
}
static an_str *an_work_role(int64_t person, int line) { return person && an_work_user_role ? an_work_user_role(person, line) : an_from_c(""); }
static an_str *an_work_sum(void) { return an_web_now && an_web_now->asked_sum ? an_keep(an_web_now->asked_sum) : an_from_c(""); }

// The action does nothing now, because a second person must say yes: status 202
static void an_work_waits(an_str *answer, int line) {
  if (!an_web_now) return;
  an_web_now->ask_answer = an_keep(answer), an_web_now->ask_status = 202;
  an_fail(an_from_c("A second person must say yes first"), true, line);
}

static int64_t an_work_turns(const an_str *name) {
  const an_web_route *r = an_work_route(name->data, name->len);
  return r ? r->turns : 0;
}

// Of a new file in a folder. -1: this is no file, or it is hidden, not finished, or still written by another program
static int64_t an_work_size(const an_str *path) {
  static const char *const ends[] = {".tmp", ".part", ".partial", ".crdownload", ".download"};
  int64_t from = path->len, size = -1;
  while (from && path->data[from - 1] != '/') from--;
  if (from == path->len || path->data[from] == '.' || path->data[from] == '~') return -1;
  for (int i = 0; i < 5; i++) {
    int64_t n = (int64_t)strlen(ends[i]);
    if (path->len - from > n && an_view_is((an_view){path->data + path->len - n, n}, ends[i])) return -1;
  }
  an_std_error e = {0};
#ifdef _WIN32
  wchar_t *name = an_file_name(path, false, &e);
  if (!name) return -1;
  HANDLE h = CreateFileW(name, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_FLAG_OPEN_REPARSE_POINT, NULL); // fails while somebody writes it, and for a folder
  LARGE_INTEGER n;
  BY_HANDLE_FILE_INFORMATION about;
  if (h != INVALID_HANDLE_VALUE) {
    if (GetFileInformationByHandle(h, &about) && !(about.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_DIRECTORY)) && GetFileSizeEx(h, &n)) size = n.QuadPart;
    CloseHandle(h);
  }
#else
  char *name = an_file_name(path, false, &e);
  if (!name) return -1;
  struct stat about;
  if (!lstat(name, &about) && S_ISREG(about.st_mode)) size = about.st_size; // a link could lead anywhere
#endif
  free(name);
  return size;
}

static int64_t an_work_who(void) { return an_web_who && an_web_now ? an_web_who() : 0; }
static int64_t an_work_user(const an_str *email, int line) { return an_work_find_user ? an_work_find_user(email, line) : 0; }
static int64_t an_work_company(int64_t person, int line) { return person && an_work_company_field >= 0 && an_work_user_company ? an_work_user_company(person, an_work_company_field, line) : 0; }
static an_str *an_work_path(void) { return an_web_now && an_web_now->request ? an_keep(an_web_now->request->path) : an_from_c("/"); }

// What this visitor may do with the work of a task. 0: nothing, 1: only their own, 2: all of it
static int64_t an_work_rights(const an_str *name, int line) {
  const an_web_route *r = an_work_route(name->data, name->len);
  if (!r) return 0;
  if (!r->needs_user) return an_web_who ? 1 : 2; // with logins, the list of everybody is not for everybody
  if (!an_work_who()) return 0;
  if (!r->role) return 1;
  an_str *role = NULL;
  (void)line;
  bool same = an_docs_who && an_docs_who(&role) && role && role->len == (int64_t)strlen(r->role) && !memcmp(role->data, r->role, (size_t)role->len);
  if (role) an_release(role);
  return same ? 2 : 0;
}

// Its sentence, how often a step is tried again, if somebody must be signed in, and then the names of its steps
static an_list *an_work_about(const an_type *type, const an_str *name) {
  const an_web_route *r = an_work_route(name->data, name->len);
  an_list *out = an_new_list(type, 8);
  if (!r) return out;
  char tries[16];
  snprintf(tries, sizeof tries, "%d", r->retries);
  an_str *s[] = {an_from_c(r->about), an_from_c(tries), an_from_c(r->needs_user ? "user" : "")};
  for (int i = 0; i < 3; i++) an_list_add(&out, &s[i]);
  for (const char *const *step = r->task_steps; *step; step++) { an_str *one = an_from_c(*step); an_list_add(&out, &one); }
  return out;
}

static an_list *an_work_names(const an_type *type) {
  an_list *out = an_new_list(type, 8);
  for (int i = 0; i < an_web_all.count; i++) if (an_web_all.routes[i].task) { an_str *s = an_from_c(an_web_all.routes[i].task); an_list_add(&out, &s); }
  return out;
}

// ---------- when row Order ----------

static struct { const an_db_table *table; const char *task; } an_work_watches[64];
static int an_work_watch_count;

static bool an_work_watched(const an_db_table *t) {
  for (int i = 0; i < an_work_watch_count; i++) if (an_work_watches[i].table == t) return true;
  return false;
}

// Together with the row. A row that a task makes itself does not start the same task again, or it would never end
static bool an_work_row(const an_db_table *t, int64_t id, an_db_error *e) {
  const char *me = an_work_here() ? an_work_here()->task : NULL;
  for (int i = 0; i < an_work_watch_count; i++) {
    char job[300];
    if (an_work_watches[i].table != t || (me && !strcmp(me, an_work_watches[i].task))) continue;
    snprintf(job, sizeof job, "%s$when", an_work_watches[i].task);
    an_str *name = an_from_c(job);
    an_work_add(name, id, 0, 0);
    an_release(name);
    if (an_failure) return an_db_fail(e, AN_DB_BAD_USE, "The work `%s` for this row could not be put in the queue", an_work_watches[i].task);
  }
  return true;
}

static void an_work_rows_over(void) { if (an_ai_testing && !an_data_open(&an_db_main)) an_work_now(); }

static void an_work_watch(const an_db_table *t, const char *task) {
  if (an_work_watch_count == 64) an_stop(0, "A program can have at most 64 tasks with `when row`");
  an_work_watches[an_work_watch_count++] = (typeof(*an_work_watches)){t, task};
  an_row_watched = an_work_watched, an_row_added = an_work_row, an_row_over = an_work_rows_over;
}

// ---------- The queue ----------
// In a test, the next step runs at once: see an_work_now

static struct { const an_queue_job *job; int64_t id, step; int times; } an_work_next[64];
static int an_work_next_count;
static bool an_work_runs;

static void an_work_add(const an_str *name, int64_t id, int64_t step, int line) {
  const an_queue_job *job = an_queue_find(name);
  char a[32], b[32];
  if (!job) { // a task without `tell`
    if (!memchr(name->data, '$', (size_t)name->len)) an_fail(an_from_c("This program has no such task anymore"), false, line);
    return;
  }
  if (an_ai_testing) {
    if (an_work_next_count == 64) return an_fail(an_from_c("Too many tasks start each other"), false, line);
    an_work_next[an_work_next_count++] = (typeof(*an_work_next)){job, id, step, 0};
    return;
  }
  snprintf(a, sizeof a, "%lld", (long long)id), snprintf(b, sizeof b, "%lld", (long long)step);
  an_queue_add(job, (an_str *[]){an_from_c(a), job->inputs > 1 ? an_from_c(b) : NULL}, line);
}

static void an_work_now(void) {
  if (!an_ai_testing || an_work_runs) return;
  an_work_runs = true;
  an_web_call *me = an_web_now;
  while (an_work_next_count) {
    typeof(*an_work_next) next = an_work_next[0];
    memmove(an_work_next, an_work_next + 1, sizeof *an_work_next * (size_t)--an_work_next_count);
    char a[32], b[32];
    snprintf(a, sizeof a, "%lld", (long long)next.id), snprintf(b, sizeof b, "%lld", (long long)next.step);
    an_str *inputs[] = {an_from_c(a), an_from_c(b)};
    an_now->visit = NULL;
    next.job->run(inputs);
    an_release(inputs[0]), an_release(inputs[1]);
    if (!an_failure) continue;
    an_release(an_take_failure());
    if (++next.times <= next.job->retries && an_work_next_count < 64) an_work_next[an_work_next_count++] = next; // without waiting
  }
  an_now->visit = me;
  an_work_runs = false;
}

static void an_work_start(void) { an_step_asks = an_work_ask, an_web_work_over = an_work_over; }

#pragma GCC diagnostic pop
#endif
