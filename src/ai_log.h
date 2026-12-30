// asaan ai stop site.an "We look at a mistake", asaan ai go site.an, and asaan ai log site.an. A part of main.c.
// The program reads the file of `stop`, and writes the log: see runtime/ai.h.

static int stop_ai(const char *given, const char *reason) {
  if (!file_exists(given)) stop("There is no file ", given);
  const char *path = text_format("%sapp.ai-stop", folder_of_site(given));
  if (!reason) reason = "The owner of this program has stopped the AI";
  if (!*reason || strpbrk(reason, "\r\n")) stop("Write the reason on one line, like: " LANG " ai stop site.an \"We look at a mistake\"", "");
  if (strlen(reason) > 900) stop("This text is too long. Use at most 900 letters", "");
  Buf all = {0};
  buf_format(&all, "%s\n", reason);
  if (!(file_exists(path) ? replace_file(path, &all) : write_texts(path, (const char *[]){all.data}, 1))) stop("Cannot write the file ", path);
  printf("The AI is stopped: %s\n\nIt asks nothing and does nothing anymore. The rest of the program goes on.\nTo start it again: " LANG " ai go %s\n\n"
         "This is for the program that was started in the folder %s\n", reason, given, *folder_of_site(given) ? folder_of_site(given) : "where you are now");
  return 0;
}

static int start_ai(const char *given) {
  const char *path = text_format("%sapp.ai-stop", folder_of_site(given));
  if (!file_exists(path)) return printf("The AI is not stopped from here. There is no file %s\nIf somebody stopped it inside the program, it is started there too.\n", path), 0;
  for (int i = 0; i < 50 && file_exists(path); i++) remove_file(path); // the program may read it right now
  if (file_exists(path)) stop("Cannot remove the file ", path);
  return puts("The AI works again"), 0;
}

// ---------- The log ----------

typedef struct { // as in runtime/ai.h
  char mark[8];
  unsigned char key[32];
  int64_t day, spent;
  struct { unsigned char id[16]; int64_t until; } used[2048];
  struct { uint64_t key; int64_t spent; } purses[4096];
  int64_t count, size, last_day;
  char last[72];
} AiState;

static void hmac(const unsigned char key[32], const void *a, size_t a_len, const void *b, size_t b_len, unsigned char out[32]) {
  unsigned char in[64] = {0}, over[64] = {0};
  memcpy(in, key, 32), memcpy(over, key, 32);
  for (int i = 0; i < 64; i++) in[i] ^= 0x36, over[i] ^= 0x5c;
  sha_of((const void *[]){in, a, b}, (size_t[]){64, a_len, b_len}, 3, out);
  sha_of((const void *[]){over, out}, (size_t[]){64, 32}, 2, out);
}

static int by_name(const void *a, const void *b) { return strcmp(*(const char *const *)a, *(const char *const *)b); }

static const char **log_days(const char *folder, int *count) { // 2026-12-31.jsonl
  const char **all = NULL, *name;
  int cap = 0;
  *count = 0;
#ifdef _WIN32
  WIN32_FIND_DATAW found;
  HANDLE h = FindFirstFileW(wide(text_format("%s/*.jsonl", folder)), &found);
  if (h == INVALID_HANDLE_VALUE) return NULL;
  do {
    name = narrow(found.cFileName);
    if (strlen(name) == 16) LIST_ADD(all, *count, cap, name);
  } while (FindNextFileW(h, &found));
  FindClose(h);
#else
  DIR *d = opendir(folder);
  for (struct dirent *f; d && (f = readdir(d));) if (strlen(f->d_name) == 16 && !strcmp(f->d_name + 10, ".jsonl")) {
    name = text_copy(f->d_name, 16);
    LIST_ADD(all, *count, cap, name);
  }
  if (d) closedir(d);
#endif
  if (*count) qsort(all, (size_t)*count, sizeof *all, by_name);
  return all;
}

static int log_problems;
static void log_problem(const char *file, int line, const char *what) {
  if (++log_problems <= 20) printf("  %s, line %d: %s\n", file, line, what);
}

// `seal`: "812 3f9a..." from an earlier look. It finds a log that was made new as a whole, also by somebody with the key
static int check_ai_log(const char *given, const char *seal) {
  const char *folder = text_format("%sai-log", folder_of_site(given));
  AiState *s = mem(sizeof *s);
  if (!file_exists(given)) stop("There is no file ", given);
  int len = read_start(text_format("%s/state", folder), (unsigned char *)s, sizeof *s), days = 0;
  const char **names = log_days(folder, &days);
  if (len <= 0) return printf("There is no log of an AI in %s\n", folder), days ? 1 : 0;
  if (len != (int)sizeof *s || memcmp(s->mark, "asaanai", 8)) stop("This log was made by another version, or the file is damaged: ", text_format("%s/state", folder));
  unsigned char key[32], sum[32];
  hmac(s->key, "log", 3, "", 0, key);
  char last[65], check[65];
  memset(last, '0', 64), last[64] = 0;
  long long number = 0, wanted = seal ? strtoll(seal, NULL, 10) : 0, first = 0;
  const char *wanted_check = seal && strchr(seal, ' ') ? strchr(seal, ' ') + 1 : "";
  if (seal && (wanted < 1 || strlen(wanted_check) != 64)) stop("Write it as you got it, like: " LANG " ai log site.an \"812 3f9a...\"", "");
  bool seal_seen = false;
  int old = 0, lines = 0;
  for (int d = 0; d < days; d++) {
    int size = 0, at_line = 0;
    char *text = (char *)read_file(text_format("%s/%s", folder, names[d]), &size); // our own copy
    if (!text) stop("Cannot read the file ", names[d]);
    for (char *line = text, *next; line < text + size; line = next) {
      size_t n = strcspn(line, "\n");
      next = line + n + 1;
      at_line++;
      if (!n) continue;
      line[n] = 0;
      if (n && line[n - 1] == '\r') line[--n] = 0;
      char *mark = NULL, *num = NULL;
      for (char *c = line; (c = strstr(c, ",\"check\":\"")); c++) mark = c;
      for (char *c = line; mark && (c = strstr(c, ",\"n\":")) && c < mark; c++) num = c;
      if (!mark || !num || strlen(mark) != 76 || num + 5 + strspn(num + 5, "0123456789") != mark) {
        if (!lines) old++; // from before the log had check values
        else log_problem(names[d], at_line, "this line has no check value, so the program did not write it like this");
        continue;
      }
      long long n_here = strtoll(num + 5, NULL, 10);
      if (!lines++) {
        first = n_here;
        if (n_here != 1) { // the older files are gone: the chain can only be looked at from here on
          memcpy(last, mark + 10, 64), number = n_here;
          if (n_here == wanted) seal_seen = !strncmp(mark + 10, wanted_check, 64);
          continue;
        }
      }
      if (n_here != number + 1) log_problem(names[d], at_line, n_here > number + 1 ? text_format("%lld lines before this one are missing", n_here - number - 1) : "this line stands at the wrong place, or twice");
      hmac(key, last, 64, line, (size_t)(mark - line), sum);
      for (int i = 0; i < 32; i++) snprintf(check + 2 * i, 3, "%02x", sum[i]);
      if (n_here == number + 1 && memcmp(check, mark + 10, 64)) log_problem(names[d], at_line, "this line was changed");
      memcpy(last, mark + 10, 64), number = n_here;
      if (n_here == wanted) seal_seen = !strncmp(mark + 10, wanted_check, 64);
    }
  }
  if (number < s->count) printf("  The last %lld lines are missing\n", (long long)s->count - number), log_problems++;
  else if (number == s->count && s->count && memcmp(last, s->last, 64)) printf("  The last line was changed\n"), log_problems++;
  if (wanted && !seal_seen) printf("  Line %lld is not the one that you wrote down\n", wanted), log_problems++;
  if (log_problems > 20) printf("  and %d more\n", log_problems - 20);
  if (old) printf("Note: %d older lines have no check value, so they cannot be checked.\n", old);
  if (first > 1) printf("Note: the log starts with line %lld. The files before it are not there anymore.\n", first);
  if (log_problems) return printf("\nThis log is NOT as the program wrote it.\n"), 1;
  printf("The log is good: %d lines, and nothing was changed or removed.\n", lines);
  if (lines) printf("\nWrite this down at another place. Later it proves that no line up to here was made new:\n  " LANG " ai log %s \"%lld %.64s\"\n", given, number, last);
  return 0;
}
