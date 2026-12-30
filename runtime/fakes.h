// use fake clock, fake files, fake network, fake email, fake random: only in `asaan test`, and never in a finished
// program (AN_FAKES). What is switched on ends with the test. The switches are in runtime.h, and std.h, store.h, auth.h,
// fetch.h, email.h and library_std.h look at them.
#ifndef AN_FAKES_H
#define AN_FAKES_H
#include "std.h"

typedef struct an_fake_reply {
  struct an_fake_reply *next;
  char *url, *text, *problem; // problem: network.stop
  int64_t len, status, ms;
} an_fake_reply;
typedef struct an_fake_note { struct an_fake_note *next; char *text; int64_t len; } an_fake_note;

static an_fake_reply *an_fake_replies;
static an_fake_note *an_fake_asked;

static void *an_fake_get(size_t size) { // it can live longer than a task
  an_owner *owner = an_owner_use(NULL);
  void *p = calloc(1, size);
  an_owner_use(owner);
  if (!p) an_no_memory();
  return p;
}
static char *an_fake_copy(const char *s, int64_t len) {
  char *copy = an_fake_get((size_t)len + 1);
  memcpy(copy, s, (size_t)len);
  return copy;
}

// "31 days" in milliseconds
static int64_t an_fake_time(const an_str *text, int line) {
  static const struct { const char *name; int64_t ms; } units[] = {{"millisecond", 1}, {"second", 1000}, {"minute", 60000}, {"hour", 3600000}, {"day", 86400000}, {"week", 604800000}};
  int64_t n = 0, i = 0;
  while (i < text->len && i < 9 && text->data[i] >= '0' && text->data[i] <= '9') n = n * 10 + (text->data[i++] - '0');
  bool ok = i && i < text->len && text->data[i++] == ' ';
  for (size_t k = 0; ok && k < sizeof units / sizeof *units; k++) {
    int64_t len = (int64_t)strlen(units[k].name), left = text->len - i;
    if ((left == len || (left == len + 1 && text->data[text->len - 1] == 's')) && !memcmp(text->data + i, units[k].name, (size_t)len)) return n * units[k].ms;
  }
  an_stop(line, "This is not a time. Write it like: \"31 days\", with seconds, minutes, hours, days or weeks");
}

// ---------- The clock ----------

static void an_fake_clock(void) { if (!an_fake_ms) an_fake_ms = an_time_now(); }
static void an_clock_need(int line) { if (!an_fake_ms) an_stop(line, "Write at the start of the test: use fake clock"); }
static void an_clock_forward(const an_str *time, int line) { an_clock_need(line), an_fake_ms += an_fake_time(time, line); }
static void an_clock_set(int64_t time, int line) { an_clock_need(line), an_fake_ms = time ? time : 1; }

// ---------- Files: a new empty folder for each test ----------

static void an_fake_folder_away(const an_str *folder) { // only an empty one
#ifdef _WIN32
  wchar_t w[2000];
  if (MultiByteToWideChar(CP_UTF8, 0, folder->data, -1, w, 2000)) RemoveDirectoryW(w);
#else
  rmdir(folder->data);
#endif
}

static void an_fake_empty(const an_str *folder, int depth) { // only what is in the folder that this test made
  an_names names;
  an_std_error e;
  if (depth > 60 || !an_file_list(folder, NULL, &names, &e)) return;
  for (int64_t i = 0; i < names.count; i++) {
    an_buf b = {0};
    an_put(&b, folder->data, folder->len), an_put_c(&b, "/"), an_put(&b, names.items[i]->data, names.items[i]->len);
    an_str *path = an_buf_text(&b);
    an_file_job *j = an_file_run(AN_FILE_REMOVE, path, NULL, NULL, &e); // a folder with something in it stays
    if (j && j->result != AN_FILE_GOOD) {
      an_fake_empty(path, depth + 1);
      an_fake_folder_away(path);
    }
    if (j) an_file_job_free(j);
    an_release(path);
  }
  an_names_free(&names);
}

static void an_fake_files(int line) {
  static int count;
  char path[1500] = "", all[1600];
  if (an_fake_folder) return;
#ifdef _WIN32
  const wchar_t *temp = _wgetenv(L"TEMP");
  if (temp) WideCharToMultiByte(CP_UTF8, 0, temp, -1, path, sizeof path, NULL, NULL);
#else
  const char *temp = getenv("TMPDIR");
  snprintf(path, sizeof path, "%s", temp && *temp ? temp : "/tmp");
#endif
  if (!*path) an_stop(line, "There is no folder for the files of this test");
  snprintf(all, sizeof all, "%s/asaan-files-%llx-%llx-%d", path, (unsigned long long)an_time_now(), (unsigned long long)(uintptr_t)&count ^ (unsigned long long)GetTickCount64(), ++count);
  an_owner *owner = an_owner_use(NULL);
  an_str *folder = an_from_c(all);
  an_std_error e;
  bool ok = an_file_save(AN_FILE_MAKE, folder, NULL, NULL, &e);
  an_owner_use(owner);
  if (!ok) an_stop(line, "The folder for the files of this test could not be made");
  an_fake_folder = folder;
}

// ---------- Network ----------

static void an_fake_network(void) { an_fake_network_on = true; }

static void an_fake_add(const an_str *url, const an_str *text, int64_t status, const an_str *after, const an_str *problem, int line) {
  if (!an_fake_network_on) an_stop(line, "Write at the start of the test: use fake network");
  if (status < 100 || status > 599) an_stop(line, "`status` must be from 100 to 599");
  an_fake_reply *r = an_fake_get(sizeof *r);
  r->url = an_fake_copy(url->data, url->len);
  r->text = an_fake_copy(text ? text->data : "", r->len = text ? text->len : 0);
  r->status = status;
  r->ms = after && after->len ? an_fake_time(after, line) : 0;
  r->problem = problem ? an_fake_copy(problem->data, problem->len) : NULL;
  r->next = an_fake_replies, an_fake_replies = r; // the last one that fits counts
}
static void an_network_answer(const an_str *url, const an_str *text, int64_t status, const an_str *after, int line) { an_fake_add(url, text, status, after, NULL, line); }
static void an_network_stop(const an_str *url, const an_str *reason, int line) { an_fake_add(url, NULL, 200, NULL, reason, line); }

static bool an_fake_fits(const char *url, int64_t len, const char *wanted) { // https://example.com/* fits all that starts so
  int64_t n = (int64_t)strlen(wanted);
  return n && wanted[n - 1] == '*' ? len >= n - 1 && !memcmp(url, wanted, (size_t)n - 1) : n == len && !memcmp(url, wanted, (size_t)n);
}

static int64_t an_network_asked(const an_str *url) {
  int64_t count = 0;
  for (const an_fake_note *n = an_fake_asked; n; n = n->next) count += an_fake_fits(n->text, n->len, url->data);
  return count;
}

// For an_fetch. The answer, or NULL with the reason.
static const an_fake_reply *an_fake_fetch(const char *url, int64_t len, int64_t most_ms, const char **problem) {
  static char text[400];
  an_fake_note *n = an_fake_get(sizeof *n);
  n->text = an_fake_copy(url, len), n->len = len;
  n->next = an_fake_asked, an_fake_asked = n;
  const an_fake_reply *r = an_fake_replies;
  while (r && !an_fake_fits(url, len, r->url)) r = r->next;
  if (!r) snprintf(text, sizeof text, "This test has no answer for %.*s. Write: network.answer(\"...\", \"the text\")", (int)(len > 200 ? 200 : len), url);
  else if (r->problem) snprintf(text, sizeof text, "%.390s", r->problem);
  else if (r->ms >= most_ms) snprintf(text, sizeof text, "The other server took too long");
  else {
#ifdef AN_TASK_H
    if (r->ms) an_sleep(r->ms);
#endif
    return r;
  }
  return *problem = text, NULL;
}

// ---------- Email ----------

static void an_fake_email(void) { an_fake_email_on = true; }

static void an_fake_mail(const an_str *to, const an_str *subject, const an_str *text) {
  an_buf b = {0};
  an_put_c(&b, "To: "), an_put(&b, to->data, to->len), an_put_c(&b, "\nSubject: "), an_put(&b, subject->data, subject->len), an_put_c(&b, "\n\n"), an_put(&b, text->data, text->len);
  an_str *all = an_buf_text(&b);
  an_fake_mail_note *n = an_fake_get(sizeof *n);
  n->to = an_fake_copy(to->data, to->len), n->text = an_fake_copy(all->data, all->len);
  n->next = an_fake_mails, an_fake_mails = n;
  an_release(all);
}
static int64_t an_email_sent(const an_str *to, int line) {
  int64_t count = 0;
  if (!an_fake_email_on) an_stop(line, "Write at the start of the test: use fake email");
  for (const an_fake_mail_note *n = an_fake_mails; n; n = n->next) count += (int64_t)strlen(n->to) == to->len && !memcmp(n->to, to->data, (size_t)to->len);
  return count;
}
static an_str *an_email_last(int line) {
  if (!an_fake_email_on) an_stop(line, "Write at the start of the test: use fake email");
  return an_from_c(an_fake_mails ? an_fake_mails->text : "");
}

// ---------- Random numbers: the same ones each time ----------

static void an_fake_random(void) { an_fake_seed = 1; }

// Before and after each test
static void an_fakes_end(void) {
  an_fake_ms = 0;
  an_fake_seed = 0;
  an_fake_network_on = an_fake_email_on = false;
  if (an_fake_folder) {
    an_str *folder = an_fake_folder;
    an_fake_folder = NULL;
    an_fake_empty(folder, 0);
    an_fake_folder_away(folder);
    an_release(folder);
  }
  for (an_fake_reply *r; (r = an_fake_replies);) an_fake_replies = r->next, free(r->url), free(r->text), free(r->problem), free(r);
  for (an_fake_note *n; (n = an_fake_asked);) an_fake_asked = n->next, free(n->text), free(n);
  for (an_fake_mail_note *n; (n = an_fake_mails);) an_fake_mails = n->next, free(n->to), free(n->text), free(n);
}

#endif
