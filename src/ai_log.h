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

// ai.log(keep: "2 years") removes whole days, and writes a line about it: up to which number, and the check value of that line.
// That line itself is a part of the chain, so nobody else can write it
static const char *removed_seal(const char *folder, const char **names, int days, long long to) {
  const char *word = text_format("\"kind\":\"log\",\"step\":\"removed\",\"files\":"), *number = text_format(",\"to\":%lld,\"seal\":\"", to);
  for (int d = 0; d < days; d++) {
    int size = 0;
    const char *text = read_file(text_format("%s/%s", folder, names[d]), &size), *at = text;
    while (at && (at = strstr(at, word))) {
      const char *end = at + strcspn(at, "\n"), *seal = strstr(at, number);
      if (seal && seal + strlen(number) + 64 < end) return text_copy(seal + strlen(number), 64);
      at = end;
    }
  }
  return NULL;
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
  bool by_program = false;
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
        const char *gone = n_here > 1 ? removed_seal(folder, names, days, n_here - 1) : NULL;
        if (gone) memcpy(last, gone, 64), number = n_here - 1, by_program = true;
        else if (n_here != 1) { // the older files are gone: the chain can only be looked at from here on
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
  if (first > 1 && by_program) printf("Note: the log starts with line %lld. The program removed the files before it, as `ai.log(keep: ...)` says.\n", first);
  else if (first > 1) printf("Note: the log starts with line %lld. Somebody removed the files before it, and not this program.\n", first);
  if (log_problems) return printf("\nThis log is NOT as the program wrote it.\n"), 1;
  printf("The log is good: %d lines, and nothing was changed or removed.\n", lines);
  if (lines) printf("\nWrite this down at another place. Later it proves that no line up to here was made new:\n  " LANG " ai log %s \"%lld %.64s\"\n", given, number, last);
  return 0;
}

// ---------- asaan ai export site.an log.csv --from 2027-01-01 --to 2027-02-01 ----------

typedef struct { const char *name, *value; } LogPart;

static const char *log_skip(const char *c) { // over one JSON value
  if (*c == '"') {
    for (c++; *c && *c != '"'; c++) if (*c == '\\' && c[1]) c++;
    return *c ? c + 1 : c;
  }
  int deep = 0;
  for (; *c; c++) {
    if (*c == '"') { c = log_skip(c) - 1; continue; }
    if (*c == '{' || *c == '[') deep++;
    else if (*c == '}' || *c == ']') { if (!deep--) return c; }
    else if (*c == ',' && !deep) return c;
  }
  return c;
}

static const char *log_text(const char *from, const char *end) { // "a\nb" without its signs, and everything else as it is
  if (*from != '"') return text_copy(from, (size_t)(end - from));
  Buf b = {0};
  for (const char *c = from + 1; c < end - 1; c++) {
    if (*c != '\\') { buf_format(&b, "%c", *c); continue; }
    unsigned code = 0;
    c++;
    if (*c == 'u' && sscanf(c + 1, "%4x", &code) == 1) c += 4, buf_text(&b, code < 32 || code > 126 ? " " : (char[]){(char)code, 0});
    else buf_format(&b, "%c", *c == 'n' ? '\n' : *c == 't' ? '\t' : *c == 'r' || *c == 'b' || *c == 'f' ? ' ' : *c);
  }
  return b.data ? b.data : "";
}

static int log_parts(const char *line, LogPart *all, int most) {
  int count = 0;
  const char *c = line;
  if (*c++ != '{') return 0;
  while (*c == '"' && count < most) {
    const char *end = log_skip(c);
    if (*end != ':') break;
    const char *name = log_text(c, end), *value = end + 1;
    end = log_skip(value);
    all[count++] = (LogPart){name, log_text(value, end)};
    c = *end == ',' ? end + 1 : end;
  }
  return count;
}

static void csv_cell(Buf *b, const char *text) { // a table program must not read it as a formula
  buf_text(b, "\"");
  if (*text && strchr("=+-@\t\r", *text)) buf_text(b, "'");
  for (; *text; text++) buf_format(b, *text == '"' ? "\"\"" : "%c", *text);
  buf_text(b, "\"");
}

static bool is_day(const char *text) { return strlen(text) == 10 && strspn(text, "0123456789") == 4 && text[4] == '-' && text[7] == '-' && strspn(text + 5, "0123456789") == 2 && strspn(text + 8, "0123456789") == 2; }

static int export_ai_log(int argc, char **argv) { // argv[3] is the program
  static const char *const help = "Write it like: " LANG " ai export site.an log.csv --from 2027-01-01 --to 2027-01-31";
  const char *given = argv[3], *out = NULL, *from = "", *to = "9999";
  for (int i = 4; i < argc; i++) {
    bool is_from = !strcmp(argv[i], "--from");
    if (is_from || !strcmp(argv[i], "--to")) {
      if (i + 1 == argc || !is_day(argv[i + 1])) stop(help, "");
      *(is_from ? &from : &to) = argv[++i];
    } else if (*argv[i] == '-' || out) stop(help, "");
    else out = argv[i];
  }
  if (!out) out = "ai-log.csv";
  size_t n = strlen(out);
  bool json = n > 6 && !strcmp(out + n - 6, ".jsonl");
  if (!json && (n < 5 || strcmp(out + n - 4, ".csv"))) stop("The file ends with .csv for a table program, or with .jsonl for other programs", "");
  if (!file_exists(given)) stop("There is no file ", given);
  if (file_exists(out)) stop("There is already a file ", out);
  const char *folder = text_format("%sai-log", folder_of_site(given)), **names, *columns[60];
  int days = 0, lines = 0, used = 0;
  names = log_days(folder, &days);
  Buf all = {0};
  for (int pass = json; pass < 2; pass++) { // first the names of all columns
    for (int i = 0; pass && !json && i < used; i++) buf_text(&all, i ? "," : "\xef\xbb\xbf"), csv_cell(&all, columns[i]);
    if (pass && !json) buf_text(&all, "\r\n");
    for (int d = 0; d < days; d++) {
      if (strncmp(names[d], from, strlen(from)) < 0 || strncmp(names[d], to, 10) > 0) continue;
      int size = 0;
      char *text = (char *)read_file(text_format("%s/%s", folder, names[d]), &size);
      if (!text) stop("Cannot read the file ", names[d]);
      for (char *line = text, *next; line < text + size; line = next) {
        size_t len = strcspn(line, "\n");
        next = line + len + 1;
        line[len] = 0;
        if (len && line[len - 1] == '\r') line[len - 1] = 0;
        LogPart parts[60];
        if (!*line) continue;
        if (json) { buf_format(&all, "%s\n", line), lines++; continue; }
        int count = log_parts(line, parts, 60);
        if (!pass) for (int i = 0; i < count; i++) {
          int k = 0;
          while (k < used && strcmp(columns[k], parts[i].name)) k++;
          if (k == used && used < 60) columns[used++] = parts[i].name;
        }
        for (int k = 0; pass && k < used; k++) {
          const char *value = "";
          for (int i = 0; i < count; i++) if (!strcmp(parts[i].name, columns[k])) value = parts[i].value;
          if (k) buf_text(&all, ",");
          csv_cell(&all, value);
        }
        if (pass) buf_text(&all, "\r\n"), lines++;
      }
    }
  }
  if (!lines) return printf("There are no lines of an AI in %s for these days\n", folder), 1;
  if (!write_texts(out, (const char *[]){all.data}, 1)) stop("Cannot write the file ", out);
  return printf("%d lines are in %s\n", lines, out), 0;
}

// ---------- asaan ai rules site.an, and with a number, a day, or two numbers ----------

typedef struct { int number; char time[24], sum[65]; } RuleVersion;

static const char *rule_text(const char *folder, const RuleVersion *v) {
  int size = 0;
  const char *path = text_format("%s/rules/%d.txt", folder, v->number), *text = file_exists(path) ? read_file(path, &size) : NULL;
  if (!text) stop("This version is not there anymore: ", path);
  unsigned char sum[32];
  char hex[65];
  sha_of((const void *[]){text}, (size_t[]){(size_t)size}, 1, sum);
  for (int i = 0; i < 32; i++) snprintf(hex + 2 * i, 3, "%02x", sum[i]);
  if (strcmp(hex, v->sum)) printf("WARNING: this file was changed after the program wrote it. The log says something else: %s\n\n", path);
  return text;
}

static bool has_line(const char *text, const char *line, size_t len) {
  for (; *text; text += strcspn(text, "\n"), text += *text == '\n') if (strcspn(text, "\n") == len && !memcmp(text, line, len)) return true;
  return false;
}

static int show_ai_rules(int argc, char **argv) {
  const char *given = argv[3], *folder = text_format("%sai-log", folder_of_site(given));
  if (!file_exists(given)) stop("There is no file ", given);
  RuleVersion *all = NULL;
  int days = 0, count = 0, cap = 0;
  const char **names = log_days(folder, &days);
  for (int d = 0; d < days; d++) {
    int size = 0;
    const char *text = read_file(text_format("%s/%s", folder, names[d]), &size);
    for (const char *at = text; at && (at = strstr(at, ",\"kind\":\"rules\",\"version\":")); at++) {
      RuleVersion v = {0};
      if (at - text >= 30 && sscanf(at - 30, "{\"time\":\"%20[^\"]\",\"kind\":\"rules\",\"version\":%d,\"text\":\"%64[0-9a-f]\"", v.time, &v.number, v.sum) == 3) LIST_ADD(all, count, cap, v);
    }
  }
  if (!count) return printf("There are no rules of an AI in %s yet. The program writes them when it starts.\n", folder), 1;
  if (argc == 4) {
    puts("The rules for the AI, with the time (UTC) from which they counted:\n");
    for (int i = 0; i < count; i++) printf("  %4d   %.10s %.8s\n", all[i].number, all[i].time, all[i].time + 11);
    return printf("\nOne of them: " LANG " ai rules %s %d\nOn a day:    " LANG " ai rules %s %.10s\nWhat changed: " LANG " ai rules %s %d %d\n", given, all[count - 1].number, given, all[count - 1].time, given, all[count > 1 ? count - 2 : 0].number, all[count - 1].number), 0;
  }
  const RuleVersion *two[2] = {0};
  for (int k = 0; k < argc - 4; k++) {
    const char *word = argv[4 + k];
    if (is_day(word)) { // all that counted on this day
      if (argc > 5) stop("Give one day, or two numbers", "");
      const RuleVersion *before = NULL;
      int shown = 0;
      for (int i = 0; i < count; i++) if (strncmp(all[i].time, word, 10) < 0) before = &all[i];
      if (before) shown++, printf("Version %d, from %.10s %.8s UTC\n\n%s", before->number, before->time, before->time + 11, rule_text(folder, before));
      for (int i = 0; i < count; i++) if (!strncmp(all[i].time, word, 10)) shown++, printf("Version %d, from %.10s %.8s UTC\n\n%s", all[i].number, all[i].time, all[i].time + 11, rule_text(folder, &all[i]));
      if (!shown) printf("The program had no rules for an AI on %s\n", word);
      return !shown;
    }
    for (int i = 0; i < count; i++) if (all[i].number == atoi(word)) two[k] = &all[i];
    if (!two[k]) stop("There is no version ", word);
  }
  const char *a = rule_text(folder, two[0]);
  if (!two[1]) return printf("Version %d, from %.10s %.8s UTC\n\n%s", two[0]->number, two[0]->time, two[0]->time + 11, a), 0;
  const char *b = rule_text(folder, two[1]);
  int changes = 0;
  for (int k = 0; k < 2; k++)
    for (const char *line = k ? b : a, *other = k ? a : b; *line; line += strcspn(line, "\n"), line += *line == '\n') {
      size_t len = strcspn(line, "\n");
      if (strspn(line, " \t") >= len || has_line(other, line, len)) continue;
      printf("%s %.*s\n", k ? "+" : "-", (int)len, line), changes++;
    }
  if (!changes) puts("The same lines are in both");
  return 0;
}
