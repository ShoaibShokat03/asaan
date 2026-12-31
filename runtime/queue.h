// Jobs: work in the background, kept in the database until it is done. A part of web.h.
//
// One row of asaan_jobs is one piece of work. Who takes a row moves its `run_at` past the longest time a job
// may run. If the program ends in the middle, the row becomes free again by itself. More than one program can
// use the same table, because only one of them can change a row that it has just read.
#ifndef AN_QUEUE_H
#define AN_QUEUE_H

typedef struct {
  const char *name;
  void (*run)(an_str *const *saved); // each input as JSON
  int inputs, retries;
  int64_t seconds; // every "1 day": the time between, or 0
  int line;
} an_queue_job;

static const an_queue_job *an_queue_jobs;
static int an_queue_job_count;

enum { AN_QUEUE_NAME = 1, AN_QUEUE_INPUTS, AN_QUEUE_RUN_AT, AN_QUEUE_TRIES, AN_QUEUE_FAILED, AN_QUEUE_PROBLEM, AN_QUEUE_ONCE, AN_QUEUE_MADE_AT };
static const an_db_field an_queue_fields[] = {
  {.name = "id", .type = AN_DB_INT, .automatic = true},
  {.name = "name", .type = AN_DB_TEXT, .max = 200},
  {.name = "inputs", .type = AN_DB_TEXT},              // a JSON list with the JSON text of each input
  {.name = "run_at", .type = AN_DB_INT, .index = true}, // milliseconds since 1970
  {.name = "tries", .type = AN_DB_INT},                // how many times it was started
  {.name = "failed", .type = AN_DB_INT},               // 1: it is not tried again
  {.name = "problem", .type = AN_DB_TEXT, .nullable = true},
  {.name = "once", .type = AN_DB_TEXT, .nullable = true, .unique = true, .max = 200}, // the name of a job with `every`, so it has one row
  {.name = "made_at", .type = AN_DB_TEXT, .max = 40},
};
static const an_db_table an_queue_table = {.name = "asaan_jobs", .count = 9, .fields = an_queue_fields};

#define AN_QUEUE_MOST 5               // at the same time in one program
#define AN_QUEUE_TIME (10 * 60000)    // the longest time for one job
#define AN_QUEUE_LEASE (11 * 60000)   // longer than AN_QUEUE_TIME
#define AN_QUEUE_LOOK 1000            // how often the table is read, for jobs of other programs and later ones

typedef struct an_queue_work {
  struct an_queue_work *next;
  const an_queue_job *job;
  int64_t id, tries;
  bool timed;       // the row of a job with `every`
  bool ok, saved;   // the job did its work; the result is in the database
  int line;
  char problem[500];
  int64_t len;
  char inputs[];
} an_queue_work;

static int an_queue_running;
static an_queue_work *an_queue_taken; // read from the table, not started yet
static an_queue_work *an_queue_cut;   // stopped because the program ends
static an_task *an_queue_sleeper;     // the task that waits to look again
static int64_t an_queue_wait;         // before the next look, in milliseconds

static int64_t an_queue_now(void) { return an_data_now(AN_DB_INT).i; }

static void an_queue_ring(void) {
  if (an_queue_sleeper && !an_web_jobs_end) an_wake(an_queue_sleeper);
}

static void an_queue_problem(const char *what, an_db_error *e) {
  fprintf(stderr, "Error in the queue of jobs: %s %.*s\n", what, e->message ? (int)(e->message->len > 500 ? 500 : e->message->len) : 0, e->message ? e->message->data : "");
  an_db_error_free(e);
}

// ---------- name.add(...) ----------

static bool an_queue_put(const an_queue_job *job, an_str *inputs, int64_t run_at, bool timed, an_db_error *e) {
  static const int fields[] = {AN_QUEUE_NAME, AN_QUEUE_INPUTS, AN_QUEUE_RUN_AT, AN_QUEUE_TRIES, AN_QUEUE_FAILED, AN_QUEUE_MADE_AT, AN_QUEUE_ONCE};
  an_str *name = an_from_c(job->name);
  an_db_value made = an_data_now(AN_DB_TEXT);
  const an_db_value values[] = {an_db_text(name), an_db_text(inputs), an_db_int(run_at), an_db_int(0), an_db_int(0), made, an_db_text(name)};
  bool ok = an_data_add(&an_db_main, &an_queue_table, timed ? 7 : 6, fields, values, NULL, e);
  an_release(made.s);
  an_release(name);
  return ok;
}

// Inside `db.transaction`, the job is only there when everything else is saved too.
static void an_queue_add(const an_queue_job *job, an_str *const *inputs, int line) {
  an_json_out o = {0};
  an_db_error e = {0};
  an_json_open(&o, '[');
  for (int i = 0; i < job->inputs; i++) an_json_put_text(&o, inputs[i]), an_release(inputs[i]);
  an_json_close(&o, ']');
  an_str *text = an_json_ended(&o, true, line);
  if (text->len > 15 << 20) an_stop(line, "The inputs of this job are too big. Save them in the database, and give the job their id");
  bool ok = an_queue_put(job, text, an_queue_now(), false, &e);
  an_release(text);
  if (!ok) {
    char b[600];
    snprintf(b, sizeof b, "The job `%s` could not be saved: %.*s", job->name, e.message ? (int)(e.message->len > 400 ? 400 : e.message->len) : 0, e.message ? e.message->data : "");
    an_db_error_free(&e);
    an_stop(line, b);
  }
  an_queue_ring();
}

// ---------- After a job ----------

// The time until the next try, in seconds.
static int64_t an_queue_pause(int64_t tries) {
  static const int seconds[] = {10, 60, 300, 1800, 3600};
  return seconds[tries < 1 ? 0 : tries > 5 ? 4 : tries - 1];
}

static void an_queue_text_time(int64_t seconds, char *out, size_t room) {
  bool minutes = seconds >= 60;
  int64_t n = minutes ? seconds / 60 : seconds;
  snprintf(out, room, "%lld %s%s", (long long)n, minutes ? "minute" : "second", n == 1 ? "" : "s");
}

// Writes what happened. `now`: a job that is tried again starts without waiting.
static void an_queue_finish(an_queue_work *w, bool now) {
  const an_queue_job *job = w->job;
  an_db_error e = {0};
  bool again = !w->ok && w->tries <= job->retries, ok;
  an_db_value id = an_db_int(w->id), tries = an_db_int(w->tries); // `tries` is another number when someone else has the row now
  int64_t pause = again ? now ? 0 : an_queue_pause(w->tries) : job->seconds;
  an_db_value at = an_db_int(an_queue_now() + pause * 1000);
  if (!w->ok) {
    int line = w->line;
    char text[60];
    an_queue_text_time(pause, text, sizeof text);
    fprintf(stderr, "Error in the job `%s`: %s\n", job->name, w->problem);
    if (line) {
      const char *file = an_file_at(&line);
      fprintf(stderr, "  in %s, line %d\n", file, line);
    }
    if (again && now) fprintf(stderr, "  It is tried again when the program starts\n");
    else if (again && job->retries >= 1000) fprintf(stderr, "  It is tried again in %s\n", text); // a step of a task, which counts itself
    else if (again) fprintf(stderr, "  It is tried again in %s (%lld of %d)\n", text, (long long)w->tries, job->retries);
    else if (!w->timed) fprintf(stderr, "  It is not tried again. It stays in the table asaan_jobs, with id %lld\n", (long long)w->id);
  }
  if (w->ok && !w->timed) ok = an_data_do(NULL, NULL, &e, "delete from asaan_jobs where id = {} and tries = {}", &id, &tries);
  else {
    int64_t length = (int64_t)strlen(w->problem);
    while (length && !an_utf8_ok(w->problem, length)) length--; // it was cut to fit
    an_str *problem = w->ok ? NULL : an_db_copy(w->problem, length);
    an_db_value why = problem ? an_db_text(problem) : an_db_null(), left = an_db_int(again ? w->tries : 0), failed = an_db_int(!again && !w->timed);
    if (!again && !w->timed) left = tries;
    ok = an_data_do(NULL, NULL, &e, "update asaan_jobs set run_at = {}, tries = {}, failed = {}, problem = {} where id = {} and tries = {}", &at, &left, &failed, &why, &id, &tries);
    if (problem) an_release(problem);
  }
  if (ok) w->saved = true;
  else an_queue_problem("The result of a job could not be saved.", &e);
}

// ---------- Running a job ----------

static bool an_queue_run(void *data) {
  an_queue_work *w = data;
  an_str *text = an_db_copy(w->inputs, w->len);
  an_json list;
  an_json_error wrong;
  if (!an_json_parse(text, NULL, &list, &wrong)) an_fail(an_from_c("The saved inputs cannot be read"), false, w->job->line);
  else {
    bool fits = list.kind == AN_JSON_LIST && list.count == w->job->inputs;
    an_str *inputs[w->job->inputs + 1];
    for (int i = 0; fits && i < list.count; i++) {
      fits = list.items[i].kind == AN_JSON_TEXT;
      if (fits) inputs[i] = list.items[i].text;
    }
    an_now->work = w->job->name;
    if (an_trace.open) an_trace.open('j', "job", w->job->name, NULL);
    if (fits) w->job->run(inputs);
    else an_fail(an_from_c("The job has other inputs than when it was put in the queue"), false, w->job->line);
    an_json_free(&list);
  }
  an_release(text);
  if (an_failure) {
    w->line = an_failure_line;
    an_task_now->root->trace.bad = true;
    an_str *m = an_take_failure();
    snprintf(w->problem, sizeof w->problem, "%.*s", (int)(m->len > 450 ? 450 : m->len), m->data);
    an_release(m);
  } else w->ok = true;
  an_queue_finish(w, false);
  return true;
}

static bool an_queue_save(void *data) {
  an_queue_finish(data, false);
  return true;
}

static void an_queue_saved(an_root *root, void *data) {
  (void)root;
  an_queue_work *w = data;
  if (!w->saved && an_web_jobs_end) w->next = an_queue_cut, an_queue_cut = w; // an_queue_end tries once more
  else free(w);
}

static void an_queue_ran(an_root *root, void *data) {
  an_queue_work *w = data;
  an_queue_running--;
  if (!w->saved && !w->ok && !w->problem[0]) { // it was stopped in the middle
    snprintf(w->problem, sizeof w->problem, "%s", root->stopped ? root->message : "The program was stopped while this job ran");
    w->line = root->stopped ? root->line : 0;
  }
  if (w->saved) free(w);
  else if (an_web_jobs_end) w->next = an_queue_cut, an_queue_cut = w;
  else if (!an_root_start(&an_limits_normal, an_queue_save, w, an_queue_saved)) free(w); // the row becomes free by itself
  an_queue_ring(); // there is room for another job
}

// ---------- Looking for work ----------

static const an_queue_job *an_queue_find(const an_str *name) {
  for (int i = 0; i < an_queue_job_count; i++)
    if ((size_t)name->len == strlen(an_queue_jobs[i].name) && !memcmp(name->data, an_queue_jobs[i].name, (size_t)name->len)) return &an_queue_jobs[i];
  return NULL;
}

// Takes one row that was read. False: there was a problem with the database.
static bool an_queue_take(const an_db_rows *rows, int64_t row, an_db_error *e) {
  int64_t id, run_at, tries, changed = 0;
  bool ending = an_task_now->ending;
  an_str *name = NULL, *inputs = NULL;
  bool ok = an_db_read_int(rows, row, 0, &id, e) && an_db_read_int(rows, row, 3, &run_at, e) && an_db_read_int(rows, row, 4, &tries, e) &&
            an_db_read_text(rows, row, 1, &name, e) && an_db_read_text(rows, row, 2, &inputs, e);
  const an_queue_job *job = ok ? an_queue_find(name) : NULL;
  if (job) {
    an_db_value mine = an_db_int(an_queue_now() + AN_QUEUE_LEASE), next = an_db_int(tries + 1), key = an_db_int(id), was = an_db_int(run_at), old = an_db_int(tries);
    // When the program stops right now, this must still be remembered, or the job would wait until the lease ends.
    an_task_now->ending = true;
    ok = an_data_do(NULL, &changed, e, "update asaan_jobs set run_at = {}, tries = {} where id = {} and run_at = {} and tries = {} and failed = 0", &mine, &next, &key, &was, &old);
  }
  if (ok && job && changed == 1) {
    an_queue_work *w = an_shared_realloc(NULL, sizeof *w + (size_t)inputs->len); // it lives longer than this look
    if (w) { // without memory, the row becomes free by itself
      memset(w, 0, sizeof *w);
      w->job = job;
      w->id = id;
      w->tries = tries + 1;
      w->timed = !an_db_is_null(rows, row, 5);
      w->len = inputs->len;
      memcpy(w->inputs, inputs->data, (size_t)inputs->len);
      if (!w->timed && tries > job->retries) { // the program ended while the last try was running
        snprintf(w->problem, sizeof w->problem, "The program ended while this job ran");
        an_queue_finish(w, false);
        free(w);
      } else w->next = an_queue_taken, an_queue_taken = w;
    }
  }
  an_task_now->ending = ending;
  if (name) an_release(name);
  if (inputs) an_release(inputs);
  return ok;
}

static bool an_queue_look(void *unused) {
  (void)unused;
  an_queue_sleeper = an_task_now;
  an_park(an_net_ms() + an_queue_wait, true);
  an_queue_sleeper = NULL;
  an_queue_wait = AN_QUEUE_LOOK;
  int room = AN_QUEUE_MOST - an_queue_running;
  if (an_web_jobs_end || room < 1 || an_paused()) return true;
  an_db_error e = {0};
  an_db_rows rows;
  an_data_sql s = {0};
  char limit[40];
  snprintf(limit, sizeof limit, ") order by run_at, id limit %d", room);
  an_str **names = an_db_zeroed(an_queue_job_count, sizeof *names);
  an_data_put(&s, "select id, name, inputs, run_at, tries, once from asaan_jobs where failed = 0 and run_at <= ");
  an_data_put_value(&s, an_db_int(an_queue_now()));
  an_data_put(&s, " and name in (");
  for (int i = 0; i < an_queue_job_count; i++) {
    if (i) an_data_put(&s, ", ");
    an_data_put_value(&s, an_db_text(names[i] = an_from_c(an_queue_jobs[i].name)));
  }
  an_data_put(&s, limit);
  bool ok = an_data_go(&s, &rows, room, NULL, &e);
  for (int i = 0; i < an_queue_job_count; i++) an_release(names[i]);
  free(names);
  if (ok) {
    for (int64_t i = 0; ok && i < rows.count; i++) ok = an_queue_take(&rows, i, &e);
    an_db_rows_free(&rows);
  }
  if (!ok) {
    an_queue_problem("The next jobs could not be read.", &e);
    an_queue_wait = 10000;
  }
  return true;
}

// Starts what was taken. Each look and each job is a task of its own, so nothing is left in memory.
static void an_queue_looked(an_root *root, void *unused) {
  (void)unused;
  an_queue_sleeper = NULL;
  if (root->stopped && !an_web_jobs_end) {
    fprintf(stderr, "Error in the queue of jobs: %s\n", root->message);
    an_queue_wait = 10000;
  }
  while (an_queue_taken) {
    an_queue_work *w = an_queue_taken;
    an_queue_taken = w->next;
    w->next = NULL;
    if (!an_web_jobs_end && an_root_start(&(an_limits){.memory = 256 << 20, .time_ms = AN_QUEUE_TIME, .run_ms = 60000}, an_queue_run, w, an_queue_ran)) an_queue_running++;
    else { // it did not start, so this was not a try
      w->tries--;
      w->next = an_queue_cut, an_queue_cut = w;
    }
  }
  if (!an_web_jobs_end && !an_root_start(&(an_limits){.memory = 64 << 20}, an_queue_look, NULL, an_queue_looked))
    fprintf(stderr, "Error: there is not enough memory for the queue of jobs\n");
}

// ---------- Start and end of the program ----------

static _Noreturn void an_queue_stop(an_db_error *e) {
  char b[700];
  snprintf(b, sizeof b, "The queue of jobs could not start: %.*s", e->message ? (int)(e->message->len > 500 ? 500 : e->message->len) : 0, e->message ? e->message->data : "");
  an_db_error_free(e);
  an_stop(0, b);
}

// A job with `every` has one row, so a restart does not start its time again.
static void an_queue_plan(const an_queue_job *job) {
  an_db_error e = {0};
  an_str *name = an_from_c(job->name), *none = an_from_c("[]");
  an_db_value key = an_db_text(name), next = an_db_int(an_queue_now() + job->seconds * 1000);
  int64_t count = 0;
  an_db_rows rows;
  if (!an_data_do(&rows, NULL, &e, "select id from asaan_jobs where once = {}", &key)) an_queue_stop(&e);
  count = rows.count;
  an_db_rows_free(&rows);
  bool ok = count ? an_data_do(NULL, NULL, &e, "update asaan_jobs set run_at = {} where once = {} and tries = 0 and run_at > {}", &next, &key, &next) // the time in the code is shorter now
                  : an_queue_put(job, none, next.i, true, &e);
  if (!ok && !count && e.kind == AN_DB_UNIQUE) an_db_error_free(&e), ok = true; // another program was first
  if (!ok) an_queue_stop(&e);
  an_release(none);
  an_release(name);
}

static void an_queue_start(void) {
  if (!an_queue_job_count) return;
  an_db_error e = {0};
  an_db_rows rows;
  for (int i = 0; i < an_queue_job_count; i++) if (an_queue_jobs[i].seconds) an_queue_plan(&an_queue_jobs[i]);
  if (!an_data_do(&rows, NULL, &e, "select name, count(*) from asaan_jobs where failed = 0 and once is null group by name")) an_queue_stop(&e);
  for (int64_t i = 0; i < rows.count; i++) {
    an_str *name = NULL;
    int64_t count = 0;
    if (!an_db_read_text(&rows, i, 0, &name, &e) || !an_db_read_int(&rows, i, 1, &count, &e)) an_queue_stop(&e);
    if (!an_queue_find(name)) fprintf(stderr, "Warning: %lld in the queue for the job `%.*s`, but this program has no job with that name\n", (long long)count, (int)name->len, name->data);
    an_release(name);
  }
  an_db_rows_free(&rows);
  an_queue_running = 0;
  an_queue_wait = 0;
  if (!an_root_start(&(an_limits){.memory = 64 << 20}, an_queue_look, NULL, an_queue_looked)) an_stop(0, "There is not enough memory for the queue of jobs");
}

// After all tasks have ended: jobs that were stopped in the middle.
static void an_queue_end(void) {
  while (an_queue_cut) {
    an_queue_work *w = an_queue_cut;
    an_queue_cut = w->next;
    if (w->problem[0] || w->ok) an_queue_finish(w, true);
    else { // it was taken, but never started
      an_db_error e = {0};
      an_db_value at = an_db_int(an_queue_now()), id = an_db_int(w->id), tries = an_db_int(w->tries), mine = an_db_int(w->tries + 1);
      if (!an_data_do(NULL, NULL, &e, "update asaan_jobs set run_at = {}, tries = {} where id = {} and tries = {}", &at, &tries, &id, &mine)) an_queue_problem("A job could not be given back.", &e);
    }
    free(w);
  }
}

#endif
