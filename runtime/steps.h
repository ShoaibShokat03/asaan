// before "/admin/*" (request) { } and after (request) { }: code around the visits of many addresses. A part of web.h.
// It also runs for files of the folder public, for addresses that do not exist, and for each `server fn` when it is for all
// addresses. Not for the website's own styles and scripts, and not for /-health.

typedef struct {
  const char *path; // "/admin/*", or NULL: only the routes that have its number
  void (*run)(void);
  bool after;
} an_web_step;
static const an_web_step *an_web_steps; // the outer ones are first
static int an_web_step_count;

static bool an_web_step_fits(const an_web_step *s, const an_web_call *c) {
  if (!s->path) {
    for (const int *own = c->loose ? NULL : c->route->steps; own && *own >= 0; own++) if (&an_web_steps[*own] == s) return true;
    return false;
  }
  an_view want = an_view_of(s->path), path = an_str_view(c->request->path), a, b;
  while (an_web_part(&want, &a)) {
    if (a.len == 1 && *a.data == '*') return true;
    if (!an_web_part(&path, &b) || (an_web_is_input(a) ? !b.len : a.len != b.len || memcmp(a.data, b.data, (size_t)a.len))) return false;
  }
  return !an_web_part(&path, &b) || (!b.len && !path.len); // /admin/ is /admin
}

// sendText, sendFile and others.
static bool an_web_answer_own(an_web_call *c, an_http_response *out, int status) {
  if (c->zip) c->zip_answer(c);
  else if (c->file) an_web_answer_file(c);
  else if (c->sent) {
    an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; sandbox"));
    an_http_send(out, status, c->sent_type, an_str_view(c->sent));
  } else return false;
  return true;
}

// False: the visitor has the answer already, so the page does not run. `loose`: this visit is not for a page or api.
static bool an_web_before(an_web_call *c, an_http_response *out, bool loose) {
  const an_web_route none = {.method = "GET", .path = ""}, *real = c->route;
  bool go_on = true;
  c->loose = loose;
  if (loose) c->route = &none;
  for (int i = 0; i < an_web_step_count && go_on; i++) {
    const an_web_step *s = &an_web_steps[i];
    if (s->after || !an_web_step_fits(s, c)) continue;
    c->guarded = true;
    an_now->visit = c;
    s->run();
    an_now->visit = NULL;
    go_on = false;
    if (an_failure) an_web_answer_failure(c, out);
    else if (!c->go_to && !c->sent && !c->file && c->answer_status < 400) go_on = true;
    else if (c->route->is_call && !c->by_form) an_web_send_problem(c, out, 403, "This is not allowed", 19); // its JavaScript waits for a result
    else if (c->go_to) an_web_send_go_to(c, out);
    else if (!an_web_answer_own(c, out, c->answer_status ? c->answer_status : 200)) {
      const char *name = an_http_status_name(c->answer_status);
      an_web_send_problem(c, out, c->answer_status, name, (int64_t)strlen(name));
    }
  }
  c->route = real;
  return go_on;
}

// The inner ones first. A mistake here is only for the log.
static void an_web_after(an_web_call *c) {
  const an_web_route none = {.method = "GET", .path = ""}, *real = c->route;
  if (c->loose || !real) c->loose = true, c->route = &none;
  c->ending = true;
  for (int i = an_web_step_count - 1; i >= 0; i--) {
    const an_web_step *s = &an_web_steps[i];
    if (!s->after || !an_web_step_fits(s, c)) continue;
    an_now->visit = c;
    s->run();
    an_now->visit = NULL;
    if (!an_failure) continue;
    int line = an_failure_line;
    an_str *m = an_take_failure();
    an_web_log_mistake(c->request, line, m->data, m->len);
    an_release(m);
  }
  c->route = real;
}

// The end of each visit.
static void an_web_done(an_web_call *c, const an_http_response *out, int64_t started) {
  if (an_web_steps) an_web_after(c);
  an_web_log(c, out->status, started);
  if (an_task_now->root->trace.kind == 's') an_task_now->root->trace.status = out->status;
  an_web_free(c);
}

// ---------- What the program can say in them ----------

static void an_server_request_give(an_str *name, an_str *value, int line) {
  (void)line;
  if (!an_http_pairs_add(&an_web_now->given, an_keep(name), an_keep(value))) an_no_memory();
}

static int64_t an_server_request_status(int line) { (void)line; return an_web_now->response->status ? an_web_now->response->status : 200; }
