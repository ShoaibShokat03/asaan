// What stays outside of the AI: the money of a day, the log, and the yes of a person. For runtime/ai.an and `action`.
// Everything is in the folder ai-log, next to the database: one file with a lock, so that all cores count together,
// and one file with lines for each day. When something is unclear, the answer is no.
#ifndef AN_AI_H
#define AN_AI_H
#include "std.h"
#include <time.h>
#ifndef _WIN32
#include <sys/file.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#endif

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_AI_USED 2048
#define AN_AI_PURSES 4096
#define AN_AI_YES_SECONDS 600
typedef struct { unsigned char id[16]; int64_t until; } an_ai_used;
typedef struct {
  char mark[8];
  unsigned char key[AN_HASH]; // signs each question, see an_action_ask
  int64_t day, spent;         // in millionths of a dollar
  an_ai_used used[AN_AI_USED]; // each yes counts once
  struct { uint64_t key; int64_t spent; } purses[AN_AI_PURSES]; // of today: what each person and each helper has used
  int64_t log_count, log_size, log_day; // of the last line in the log, see an_ai_note
  char log_last[72];                    // its check value
} an_ai_state;
#define AN_AI_OLD_STATE offsetof(an_ai_state, log_count) // of a program before the log had check values

static bool an_ai_testing; // `asaan test`: the practice AI, no files, and no money
static an_ai_state an_ai_test_state;

typedef struct {
  an_ai_state *state;
#ifdef _WIN32
  HANDLE file;
#else
  int file;
#endif
} an_ai_door;

static int64_t an_ai_day(void) {
  time_t now = time(NULL);
  struct tm *t = localtime(&now);
  return t ? (t->tm_year + 1900) * 10000LL + (t->tm_mon + 1) * 100 + t->tm_mday : 0;
}

static bool an_ai_fresh(an_ai_state *s) {
  *s = (an_ai_state){.mark = "asaanai"};
  return an_random(s->key, sizeof s->key);
}

static void an_ai_today(an_ai_state *s) {
  int64_t day = an_ai_day();
  if (s->day == day) return;
  s->day = day, s->spent = 0;
  memset(s->purses, 0, sizeof s->purses);
}

// When all places are taken, the one that has used the least is given away. The limit for everybody still counts.
static int64_t *an_ai_purse(an_ai_state *s, const an_str *who) {
  uint64_t key = 14695981039346656037u;
  for (int64_t i = 0; i < who->len; i++) key = (key ^ (unsigned char)who->data[i]) * 1099511628211u;
  if (!key) key = 1;
  int least = 0;
  for (int i = 0; i < AN_AI_PURSES; i++) {
    if (s->purses[i].key == key) return &s->purses[i].spent;
    if (!s->purses[i].key) { least = i; break; }
    if (s->purses[i].spent < s->purses[least].spent) least = i;
  }
  s->purses[least].key = key, s->purses[least].spent = 0;
  return &s->purses[least].spent;
}

static void an_ai_close(an_ai_door *d, bool save) {
  if (an_ai_testing || !d->state) return;
#ifdef _WIN32
  DWORD n;
  if (save && SetFilePointer(d->file, 0, NULL, FILE_BEGIN) == 0) WriteFile(d->file, d->state, sizeof *d->state, &n, NULL);
  UnlockFileEx(d->file, 0, 1, 0, &(OVERLAPPED){.Offset = 1 << 30});
  CloseHandle(d->file);
#else
  if (save && pwrite(d->file, d->state, sizeof *d->state, 0) < 0) {}
  close(d->file); // the lock goes too
#endif
  free(d->state);
  d->state = NULL;
}

// Waits until no other core has it. False when the folder cannot be used, or the file is damaged.
static bool an_ai_open(an_ai_door *d) {
  if (an_ai_testing) {
    d->state = &an_ai_test_state;
    return *d->state->mark || an_ai_fresh(d->state);
  }
  int64_t len = -1;
  d->state = calloc(1, sizeof *d->state);
  if (!d->state) return false;
#ifdef _WIN32
  DWORD n = 0;
  CreateDirectoryA("ai-log", NULL);
  d->file = CreateFileA("ai-log\\state", GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_ALWAYS, 0, NULL);
  if (d->file == INVALID_HANDLE_VALUE) return free(d->state), d->state = NULL, false;
  // The lock is one byte behind the end: a locked byte could not be read by a backup
  if (!LockFileEx(d->file, LOCKFILE_EXCLUSIVE_LOCK, 0, 1, 0, &(OVERLAPPED){.Offset = 1 << 30})) return CloseHandle(d->file), free(d->state), d->state = NULL, false;
  if (ReadFile(d->file, d->state, sizeof *d->state, &n, NULL)) len = n;
#else
  mkdir("ai-log", 0700);
  d->file = open("ai-log/state", O_RDWR | O_CREAT | O_CLOEXEC, 0600);
  if (d->file < 0) return free(d->state), d->state = NULL, false;
  if (flock(d->file, LOCK_EX)) return close(d->file), free(d->state), d->state = NULL, false;
  len = pread(d->file, d->state, sizeof *d->state, 0);
#endif
  if (len == 0 ? an_ai_fresh(d->state) : (len == (int64_t)sizeof *d->state || len == (int64_t)AN_AI_OLD_STATE) && !memcmp(d->state->mark, "asaanai", 8)) return true;
  an_ai_close(d, false);
  return false;
}

#define AN_AI_CLOSED "The folder `ai-log` cannot be used, so nothing was done. The program must be able to write there. If the file ai-log/state is damaged, remove it"

// ---------- companyLimit and departmentLimit ----------

static int (*an_ai_field_of)(char kind, an_buf *out, int line); // set by login.h: the company or department of the person of now

// The limits of this person: "company 7" and a tab and the limit, and then the same for the department. Without a person: nothing
static an_str *an_ai_shares(int64_t company, int64_t department, int line) {
  an_buf b = {0};
  char number[32];
  const struct { char kind; const char *name; int64_t limit; } both[] = {{'c', "\ncompany ", company}, {'d', "\ndepartment ", department}};
  for (int i = 0; i < 2 && !an_failure; i++) {
    if (!both[i].limit || !an_ai_field_of) continue;
    an_buf one = {0};
    if (an_ai_field_of(both[i].kind, &one, line)) {
      for (int64_t k = 0; k < one.len; k++) if ((unsigned char)one.data[k] < ' ') one.data[k] = ' ';
      snprintf(number, sizeof number, "\t%lld", (long long)both[i].limit);
      an_put_c(&b, both[i].name), an_put(&b, one.data ? one.data : "", one.len), an_put_c(&b, number);
    }
    free(one.data);
  }
  return an_buf_text(&b);
}

// Goes over the shares in a text. With `left`: how much of each can still be used. Else adds to each of them
static void an_ai_share(an_ai_state *s, const an_str *shares, int64_t more, int64_t left[2]) {
  for (int64_t i = 0, end; i < shares->len; i = end) {
    end = i + 1;
    while (end < shares->len && shares->data[end] != '\n') end++;
    if (shares->data[i] != '\n') continue;
    int64_t tab = end - 1;
    while (tab > i && shares->data[tab] != '\t') tab--;
    if (tab == i) continue;
    an_str *name = an_new_text(tab - i - 1);
    memcpy(name->data, shares->data + i + 1, (size_t)(tab - i - 1));
    int64_t *purse = an_ai_purse(s, name);
    int64_t limit = 0;
    for (int64_t k = tab + 1; k < end; k++) limit = limit * 10 + (shares->data[k] - '0'); // a text has no 0 at its end
    if (left) left[name->data[0] == 'd'] = limit - *purse;
    else if ((*purse += more) < 0) *purse = 0;
    an_release(name);
  }
}

// ---------- asaan ai stop, and ai.stop("...") ----------

#define AN_AI_STOP_FILE "app.ai-stop"
static bool an_ai_stop_table; // this program uses ai.stop, see halt.an

// Why no AI may work now. NULL: it may
static an_str *an_ai_halted(int line) {
  char text[1000];
  FILE *f = an_ai_testing ? NULL : fopen(AN_AI_STOP_FILE, "rb");
  if (!f && !an_ai_testing && errno != ENOENT) return an_from_c("The file app.ai-stop cannot be read"); // it is there
  if (f) {
    size_t n = fread(text, 1, sizeof text - 1, f);
    fclose(f);
    text[n] = 0;
    char *from = strncmp(text, "\xEF\xBB\xBF", 3) ? text : text + 3;
    from[strcspn(from, "\r\n")] = 0;
    return an_from_c(*from && an_utf8_ok(from, (int64_t)strlen(from)) ? from : "The owner of this program has stopped the AI");
  }
#ifdef AN_STORE_H
  if (an_ai_stop_table) {
    an_db_error e = {0};
    an_db_rows rows;
    an_str *reason = NULL;
    if (!an_data_do(&rows, NULL, &e, "select reason from asaan_ai_stop limit 1")) return an_data_fail(&an_db_main, &e, line), NULL;
    if (rows.count && !an_db_read_text(&rows, 0, 0, &reason, &e)) an_data_fail(&an_db_main, &e, line);
    an_db_rows_free(&rows);
    return reason;
  }
#endif
  (void)line;
  return NULL;
}

// ---------- The money ----------

// Takes the most that an answer can cost, before it is asked. So 100 askers at the same moment cannot pass the limit.
// 0: taken. 1: the limit of the program is reached, 2: that of the company, 3: that of the department
static int64_t an_ai_begin(int64_t most, int64_t limit, const an_str *shares, int line) {
  an_ai_door d;
  if (an_ai_testing) return 0;
  if (!an_ai_open(&d)) return an_fail(an_from_c(AN_AI_CLOSED), false, line), 1;
  an_ai_today(d.state);
  int64_t left[2] = {INT64_MAX, INT64_MAX};
  an_ai_share(d.state, shares, 0, left);
  int reached = most < 0 || d.state->spent + most > limit ? 1 : most > left[0] ? 2 : most > left[1] ? 3 : 0;
  if (!reached) d.state->spent += most, an_ai_share(d.state, shares, most, NULL);
  an_ai_close(&d, !reached);
  return reached;
}

static void an_ai_end(int64_t most, int64_t real, const an_str *shares) {
  an_ai_door d;
  if (an_ai_testing || !an_ai_open(&d)) return; // then the most counts
  if (d.state->day == an_ai_day()) d.state->spent += real - most, an_ai_share(d.state, shares, real - most, NULL);
  if (d.state->spent < 0) d.state->spent = 0;
  an_ai_close(&d, true);
}

// ---------- The log ----------
// Each line ends with its number and a check value, which is made from the line, the check value of the line before it, and the secret
// key in ai-log/state. So a line that was changed, removed or put in is found: `asaan ai log shop.an`, see src/ai_log.c.

static bool an_ai_check(const an_ai_state *s, const char *last, const char *line, size_t len, char out[65]) {
  unsigned char key[AN_HASH], sum[AN_HASH];
  char *all = malloc(len + 64);
  if (!all) an_no_memory();
  memcpy(all, last, 64), memcpy(all + 64, line, len);
  bool ok = an_hmac(s->key, sizeof s->key, "log", 3, key) && an_hmac(key, sizeof key, all, len + 64, sum);
  free(all);
  for (int i = 0; ok && i < AN_HASH; i++) snprintf(out + 2 * i, 3, "%02x", sum[i]);
  return ok;
}

static void an_ai_log_name(char out[40], int64_t day) { snprintf(out, 40, "ai-log/%04d-%02d-%02d.jsonl", (int)(day / 10000), (int)(day / 100 % 100), (int)(day % 100)); }

// The program ended after a line was written, and before its number was kept. Then this line counts as the last one
static void an_ai_log_last(an_ai_state *s) {
  char name[40], check[65];
  if (!s->log_day) return;
  an_ai_log_name(name, s->log_day);
  FILE *f = fopen(name, "rb");
  if (!f) return;
  fseek(f, 0, SEEK_END);
  long size = ftell(f), from = (long)s->log_size;
  if (size > from && size - from < 4 << 20) {
    size_t n = (size_t)(size - from);
    char *text = malloc(n + 1), *mark = NULL, number[60];
    if (!text) an_no_memory();
    fseek(f, from, SEEK_SET);
    n = fread(text, 1, n, f), text[n] = 0;
    text[strcspn(text, "\n")] = 0;
    for (char *c = text; (c = strstr(c, ",\"check\":\"")); c++) mark = c;
    snprintf(number, sizeof number, ",\"n\":%lld", (long long)s->log_count + 1);
    size_t len = mark ? (size_t)(mark - text) : 0, k = strlen(number);
    if (len > k && !memcmp(mark - k, number, k) && strlen(mark) >= 74 && an_ai_check(s, s->log_last, text, len, check) && !memcmp(check, mark + 10, 64))
      s->log_count++, memcpy(s->log_last, check, 65), s->log_size = from + (long)strlen(text) + 1;
    free(text);
  }
  fclose(f);
}

// One line of JSON in the file of today
static void an_ai_note(const an_str *line) {
  char name[40];
  an_ai_door d;
  if (an_ai_testing) return;
  if (!an_ai_open(&d)) {
    fputs("Warning: the folder `ai-log` cannot be used, so a line of the log is missing\n", stderr);
    return;
  }
  an_ai_state *s = d.state;
  if (!s->log_day) memset(s->log_last, '0', 64);
  an_ai_log_last(s);
  int64_t day = an_ai_day();
  an_ai_log_name(name, day);
  char check[65] = "", number[60];
  an_buf b = {0};
  snprintf(number, sizeof number, ",\"n\":%lld", (long long)s->log_count + 1);
  an_put(&b, line->data, line->len - 1), an_put_c(&b, number); // without its last }
  bool ok = an_ai_check(s, s->log_last, b.data, (size_t)b.len, check);
  an_put_c(&b, ",\"check\":\""), an_put_c(&b, check), an_put_c(&b, "\"}\n");
  FILE *f = ok ? fopen(name, "ab+") : NULL;
  if (f) { // a power cut can leave half a line
    fseek(f, -1, SEEK_END);
    int last = ftell(f) >= 0 ? fgetc(f) : EOF;
    fseek(f, 0, SEEK_END);
    if (last != EOF && last != '\n') fputc('\n', f);
    ok = fwrite(b.data, 1, (size_t)b.len, f) == (size_t)b.len;
    long size = ftell(f);
    ok = !fclose(f) && ok;
    if (ok) s->log_count++, s->log_day = day, s->log_size = size, memcpy(s->log_last, check, 65);
  } else ok = false;
  if (!ok) fprintf(stderr, "Warning: %s cannot be written\n", name);
  free(b.data);
  an_ai_close(&d, ok);
}

// The rules of the AI with a number: ai-log/rules/3.txt is the source of each `ai.start`, tool and action, as it was from a day on.
// A line in the log says when, with the check value of the text. So later it can be seen what was allowed on 3 May.
static void an_ai_rules(const char *text) {
  char name[60], sum[65], old[80] = "", now[24] = "";
  unsigned char hash[32];
  long long number = 0;
  an_ai_door d;
  size_t len = strlen(text);
  an_sha256((const unsigned char *)text, len, hash);
  for (int i = 0; i < 32; i++) snprintf(sum + 2 * i, 3, "%02x", hash[i]);
  if (!an_ai_open(&d)) return;
#ifdef _WIN32
  CreateDirectoryA("ai-log\\rules", NULL);
#else
  mkdir("ai-log/rules", 0700);
#endif
  FILE *f = fopen("ai-log/rules/last", "rb");
  if (f) {
    if (fscanf(f, "%lld %64s", &number, old) != 2) number = 0;
    fclose(f);
  }
  bool ok = strcmp(old, sum) != 0;
  if (ok) {
    do snprintf(name, sizeof name, "ai-log/rules/%lld.txt", ++number); while ((f = fopen(name, "rb")) && !fclose(f)); // never over an old one
    f = fopen(name, "wb");
    ok = f && fwrite(text, 1, len, f) == len;
    if (f) ok = !fclose(f) && ok;
    if (ok && (f = fopen("ai-log/rules/last", "wb"))) fprintf(f, "%lld %s\n", number, sum), fclose(f);
  }
  an_ai_close(&d, false);
  if (!ok) return;
  time_t t = time(NULL);
  struct tm *utc = gmtime(&t);
  if (utc) strftime(now, sizeof now, "%Y-%m-%dT%H:%M:%SZ", utc);
  char line[240];
  snprintf(line, sizeof line, "{\"time\":\"%s\",\"kind\":\"rules\",\"version\":%lld,\"text\":\"%s\"}", now, number, sum);
  an_str *one = an_from_c(line);
  an_ai_note(one);
  an_release(one);
}

static an_str *an_ai_role(void) {
  an_str *role = NULL;
#ifdef AN_WEB_H
  if (an_docs_who) an_docs_who(&role);
#endif
  return role ? role : an_from_c("");
}

// The company of this person, or 0
static int64_t an_ai_company(int line) {
  an_buf b = {0};
  int64_t company = 0;
  if (an_ai_field_of && an_ai_field_of('c', &b, line)) for (int64_t i = 0; i < b.len && b.data[i] >= '0' && b.data[i] <= '9'; i++) company = company * 10 + (b.data[i] - '0');
  free(b.data);
  return company;
}

// May this visitor use the address of an `ai.start`? Only for those with `computers`, which have their rules here
static bool an_ai_may(const an_str *path) {
#ifdef AN_WEB_H
  for (int i = 0; i < an_web_all.count; i++) {
    const an_web_route *r = &an_web_all.routes[i];
    if ((int64_t)strlen(r->path) != path->len || memcmp(r->path, path->data, (size_t)path->len)) continue;
    an_str *role = NULL;
    bool well = r->needs_user && an_docs_who && an_docs_who(&role) && (!r->role || (role && role->len == (int64_t)strlen(r->role) && !memcmp(role->data, r->role, (size_t)role->len)));
    if (role) an_release(role);
    return well;
  }
#else
  (void)path;
#endif
  return false;
}

static an_str *an_ai_path(void) {
#ifdef AN_WEB_H
  if (an_web_now && an_web_now->request) return an_keep(an_web_now->request->path);
#endif
  return an_from_c("/");
}

// "folder", or "file" with its size and time. Empty: it is not there, hidden, or a link
static an_str *an_ai_mark(const an_str *path) {
  char text[80] = "";
  int64_t from = path->len;
  while (from && path->data[from - 1] != '/' && path->data[from - 1] != '\\') from--;
  if (from < path->len && (path->data[from] == '.' || path->data[from] == '~')) return an_from_c("");
  an_std_error e = {0};
#ifdef _WIN32
  wchar_t *name = an_file_name(path, false, &e);
  WIN32_FILE_ATTRIBUTE_DATA f;
  if (name && GetFileAttributesExW(name, GetFileExInfoStandard, &f) && !(f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_HIDDEN))) {
    if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) snprintf(text, sizeof text, "folder");
    else snprintf(text, sizeof text, "file %llu %llu", (unsigned long long)f.nFileSizeHigh << 32 | f.nFileSizeLow, (unsigned long long)f.ftLastWriteTime.dwHighDateTime << 32 | f.ftLastWriteTime.dwLowDateTime);
  }
#else
  char *name = an_file_name(path, false, &e);
  struct stat f;
  if (name && !lstat(name, &f)) {
    if (S_ISDIR(f.st_mode)) snprintf(text, sizeof text, "folder");
    else if (S_ISREG(f.st_mode)) snprintf(text, sizeof text, "file %lld %lld", (long long)f.st_size, (long long)f.st_mtime);
  }
#endif
  free(name);
  return an_from_c(text);
}

static int64_t an_ai_who(void) {
#ifdef AN_WEB_H
  return an_web_who && an_web_now ? an_web_who() : 0;
#else
  return 0;
#endif
}

static bool an_ai_practice(void) { return an_ai_testing; }

// ai.practice("thank", "Thanks!"): what the practice AI answers when the question has this word. The newest one wins.
typedef struct an_ai_lesson { struct an_ai_lesson *next; int64_t word, answer; char data[]; } an_ai_lesson; // both lengths, and then both texts
static an_ai_lesson *an_ai_lessons;

static bool an_ai_has(const an_str *text, const char *word, int64_t len) {
  for (int64_t i = 0; i + len <= text->len; i++) {
    int64_t k = 0;
    while (k < len && an_lower(text->data[i + k]) == an_lower(word[k])) k++;
    if (k == len) return true;
  }
  return false;
}

static void an_ai_teach(const an_str *word, const an_str *answer) {
  an_owner *owner = an_owner_use(NULL); // it lives longer than this test
  for (an_ai_lesson **at = &an_ai_lessons; *at; at = &(*at)->next) {
    an_ai_lesson *old = *at;
    if (old->word != word->len || memcmp(old->data, word->data, (size_t)word->len)) continue;
    *at = old->next, free(old);
    break;
  }
  an_ai_lesson *l = malloc(sizeof *l + (size_t)(word->len + answer->len));
  an_owner_use(owner);
  if (!l) an_no_memory();
  l->next = an_ai_lessons, l->word = word->len, l->answer = answer->len;
  memcpy(l->data, word->data, (size_t)word->len), memcpy(l->data + word->len, answer->data, (size_t)answer->len);
  an_ai_lessons = l;
}

static an_str *an_ai_taught(const an_str *question) { // NULL: nothing fits
  for (an_ai_lesson *l = an_ai_lessons; l; l = l->next) {
    if (!an_ai_has(question, l->data, l->word)) continue;
    an_str *s = an_new_text(l->answer);
    memcpy(s->data, l->data + l->word, (size_t)l->answer);
    return s;
  }
  return NULL;
}

// ---------- action order "Orders a tea" (id: int, count: int) allow user { ask "Order it?" } ----------
// The first call runs until `ask`, and nothing may be changed before it. It answers 428 with the question and a ticket.
// The second call has the ticket in the header Asaan-Yes. It must have the same values, come from the same person, and
// lead to the same question. A new price gives another question, so it needs a new yes.
#ifdef AN_WEB_H
#define AN_YES (8 + 16 + AN_HASH)

static const char *an_action_holds(void) { // see an_data_may_change
  const an_web_call *c = an_web_now;
  if (!c || !c->route) return NULL;
  if (c->request->work && c->route->task) return !c->request->work->asks || c->said_yes ? NULL : "Nothing can be changed before `ask`, because the person has not said yes. Move this after it, or into the step before";
  if (c->route->asks) return c->said_yes ? NULL : "Nothing can be changed before `ask`, because the person has not said yes. Move this after it";
  return c->request->looks && !c->route->action ? "A tool of an agent, or of a helper that works with files or programs, can only read. Write `action` instead of `tool`, so that the person is asked before something changes" : NULL;
}

static an_str *an_action_sum; // `amount` of the ask that runs now, as text
static bool an_action_mac(const unsigned char *key, const an_web_call *c, const an_str *asked, const unsigned char *ticket, unsigned char out[AN_HASH]) {
  if (an_action_sum) { // the sum belongs to the question, also when its text does not say it
    an_str *line = an_from_c("\n"), *more = an_join2(line, an_action_sum), *both = an_join2(asked, more), *sum = an_action_sum;
    an_action_sum = NULL;
    bool ok = an_action_mac(key, c, both, ticket, out);
    an_action_sum = sum;
    an_release(line), an_release(more), an_release(both);
    return ok;
  }
  const an_str *question = asked;
  unsigned char b[24 + 8 + 3 * AN_HASH];
  int64_t who = an_web_who ? an_web_who() : 0;
  memcpy(b, ticket, 24), memcpy(b + 24, &who, 8);
  return an_sha256(c->route->path, strlen(c->route->path), b + 32) && an_sha256(c->request->body.data, (size_t)c->request->body.len, b + 32 + AN_HASH)
    && an_sha256(question->data, (size_t)question->len, b + 32 + 2 * AN_HASH) && an_hmac(key, AN_HASH, b, sizeof b, out);
}

static bool an_action_secret(const char *name, size_t len) {
  static const char *const words[] = {"password", "passcode", "secret", "token", "cardnumber", "cvv", "cvc"};
  an_str *n = an_new_text((int64_t)len);
  memcpy(n->data, name, len);
  bool found = false;
  for (int i = 0; i < 7; i++) found |= an_ai_has(n, words[i], (int64_t)strlen(words[i]));
  an_release(n);
  return found;
}

static void an_action_inputs(const an_web_call *c, an_json_out *o) {
  static const char hidden[] = "hidden";
  an_json_open(o, '{');
  for (int i = 0; c->has_json && i < c->json.count; i++) {
    const an_str *name = c->json.fields[i].name;
    an_json_put_name(o, name->data, name->len);
    if (an_action_secret(name->data, (size_t)name->len)) an_json_put_own(o, an_from_c(hidden)); else an_json_put_tree(o, &c->json.fields[i].value);
  }
  for (int i = 0; c->has_form && i < c->form.count; i++) {
    const an_str *name = c->form.items[i].name;
    an_json_put_name(o, name->data, name->len);
    if (an_action_secret(name->data, (size_t)name->len)) an_json_put_own(o, an_from_c(hidden)); else an_json_put_text(o, c->form.items[i].value);
  }
  an_json_close(o, '}');
}

static void an_action_word(an_json_out *o, const char *name, an_str *value) {
  an_json_put_name(o, name, (int64_t)strlen(name));
  an_json_put_text(o, value);
  an_release(value);
}

// step: asked, yes, refused, done or failed
static void an_action_note(const an_web_call *c, const char *step, const an_str *question) {
  char now[40];
  time_t t = time(NULL);
  struct tm *utc = gmtime(&t);
  if (an_ai_testing) return;
  if (!utc || !strftime(now, sizeof now, "%Y-%m-%dT%H:%M:%SZ", utc)) *now = 0;
  an_json_out o = {0};
  an_json_open(&o, '{');
  an_action_word(&o, "time", an_from_c(now));
  an_action_word(&o, "kind", an_from_c("action"));
  an_action_word(&o, "name", an_from_c(c->route->tool));
  an_action_word(&o, "step", an_from_c(step));
  an_json_put_name(&o, "person", 6), an_json_put_int(&o, an_web_who ? an_web_who() : 0);
  an_json_put_name(&o, "inputs", 6), an_action_inputs(c, &o);
  if (question) an_json_put_name(&o, "question", 8), an_json_put_text(&o, question);
  an_json_close(&o, '}');
  const char *reason;
  an_str *line = an_json_done(&o, &reason);
  if (line) an_ai_note(line), an_release(line);
}

// Without an own `ask`: Orders a tea (id: 1, count: 2)?
static an_str *an_action_question(const an_web_call *c) {
  an_json_out o = {0};
  an_action_inputs(c, &o);
  const char *reason;
  an_str *values = an_json_done(&o, &reason);
  an_buf b = {0};
  an_put(&b, c->route->about, (int64_t)strlen(c->route->about));
  if (values && values->len > 2) an_put(&b, " ", 1), an_put(&b, values->data, values->len);
  an_put(&b, "?", 1);
  if (values) an_release(values);
  return an_buf_text(&b);
}

static void an_action_answer(an_web_call *c, int status, const char *problem, const an_str *question, const unsigned char *ticket, int line) {
  an_json_out o = {0};
  char text[AN_BASE64_SIZE(AN_YES) + 1];
  an_json_open(&o, '{');
  if (problem) an_action_word(&o, "problem", an_from_c(problem));
  if (ticket) {
    an_to_base64(ticket, AN_YES, true, text);
    an_json_put_name(&o, "ask", 3), an_json_put_text(&o, question);
    an_action_word(&o, "yes", an_from_c(text));
    if (an_action_sum) an_action_word(&o, "amount", an_keep(an_action_sum));
  }
  an_json_close(&o, '}');
  const char *reason;
  c->ask_answer = an_json_done(&o, &reason);
  c->ask_status = status;
  an_fail(an_from_c(problem ? problem : "The person must say yes first"), true, line);
}

static bool (*an_step_asks)(const an_str *question, int line); // `ask` in a step of a task. Set by work.h
static void an_action_ask(const an_str *own, int line) {
  an_web_call *c = an_web_now;
  if (c && c->request && c->request->work && c->route->task && an_step_asks) {
    an_str *asked = own->len ? an_keep((an_str *)own) : an_action_question(c);
    bool over = an_step_asks(asked, line);
    an_release(asked);
    if (over) return;
  }
  if (!c || !c->route || !c->route->asks) return an_fail(an_from_c("`ask` only works in an action"), false, line);
  if (c->said_yes) return;
  an_str *question = own->len ? an_keep((an_str *)own) : an_action_question(c);
  unsigned char ticket[AN_YES], want[AN_HASH];
  int64_t now = (int64_t)time(NULL), until;
  const char *problem = NULL;
  an_view given;
  an_ai_door d;
  if (!an_ai_open(&d)) {
    an_release(question);
    return an_fail(an_from_c(AN_AI_CLOSED), false, line);
  }
  bool again = false;
  if (c->request->yes ? (given = an_str_view(c->request->yes), true) : an_http_header(c->request, "asaan-yes", &given)) { // the first: from a talk, see talk.h
    bool ok = an_from_base64(given.data, (size_t)given.len, true, ticket, sizeof ticket) && an_action_mac(d.state->key, c, question, ticket, want) && an_same_secret(want, ticket + 24, AN_HASH);
    if (ok) memcpy(&until, ticket, 8);
    if (!ok || until < now) problem = "Something has changed, or it took too long. Please look again and say yes";
    int place = -1;
    for (int i = 0; ok && i < AN_AI_USED; i++) {
      const an_ai_used *u = &d.state->used[i];
      if (u->until < now) place = i;
      else if (!memcmp(u->id, ticket + 8, 16)) again = true;
    }
    if (again) problem = "This is already done";
    else if (!problem && place < 0) again = true, problem = "Too many people say yes at the same moment. Please try again in some minutes";
    if (!problem) {
      memcpy(d.state->used[place].id, ticket + 8, 16);
      d.state->used[place].until = until;
      c->said_yes = true;
      if (an_action_sum) c->asked_sum = an_keep(an_action_sum);
      an_ai_close(&d, true);
      an_action_note(c, "yes", question);
      an_release(question);
      return;
    }
  }
  until = now + AN_AI_YES_SECONDS;
  memcpy(ticket, &until, 8);
  bool made = again || (an_random(ticket + 8, 16) && an_action_mac(d.state->key, c, question, ticket, ticket + 24));
  an_ai_close(&d, true); // a new key must be kept
  if (!made) an_fail(an_from_c("The question could not be signed"), false, line);
  else {
    an_action_answer(c, problem ? 409 : 428, problem, question, again ? NULL : ticket, line);
    an_action_note(c, problem ? "refused" : "asked", question);
  }
  an_release(question);
}

static void an_action_ended(const an_web_call *c, bool worked) {
  if (c->ask_answer || (c->route->asks && !c->said_yes)) return;
  an_web_call *now = an_web_now;
  an_now->visit = (an_web_call *)c; // for the person
  an_action_note(c, worked ? "done" : "failed", NULL);
  an_now->visit = now;
}

static void an_action_start(void) { an_data_holds = an_action_holds, an_action_over = an_action_ended; }
#else
static void an_action_ask(const an_str *own, int line) { (void)own; an_fail(an_from_c("`ask` only works in an action"), false, line); }
#endif

// ask "Buy it for {total}?" amount total
static an_str *an_action_sum_text(an_dec sum) { return an_text_dec(sum); }
static void an_action_ask_sum(const an_str *own, an_dec sum, int line) {
#ifdef AN_WEB_H
  an_action_sum = an_action_sum_text(sum);
#else
  (void)sum;
#endif
  an_action_ask(own, line);
#ifdef AN_WEB_H
  an_release(an_action_sum), an_action_sum = NULL;
#endif
}

#pragma GCC diagnostic pop
#endif
