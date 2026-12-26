// asaan dev on Linux and macOS. The same steps as in dev.c, which has them for Windows.
#include <dirent.h>
#include <errno.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif

static void rest(int ms) {
  struct timespec t = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * 1000000};
  nanosleep(&t, NULL);
}

// The memory of the compiler is freed after every build, so what stays is copied here.
static char *keep(const char *s) {
  char *copy = strdup(s);
  if (!copy) stop("The computer is out of memory", "");
  return copy;
}

// ---------- Watching files ----------

static char **watched;
static int watched_count, watched_cap;
static int looked_at; // files in `public`

static void watch(const char *path) {
  for (int i = 0; i < watched_count; i++)
    if (!strcmp(watched[i], path)) return;
  if (watched_count == watched_cap) {
    watched_cap = watched_cap ? watched_cap * 2 : 16;
    watched = realloc(watched, sizeof *watched * (size_t)watched_cap);
    if (!watched) stop("The computer is out of memory", "");
  }
  watched[watched_count++] = keep(path);
}

static uint64_t mix(uint64_t h, uint64_t value) { return (h ^ value) * 0x9E3779B97F4A7C15u ^ h >> 29; }

static uint64_t add_info(uint64_t h, const struct stat *info) {
#ifdef __APPLE__
  const struct timespec *changed = &info->st_mtimespec;
#else
  const struct timespec *changed = &info->st_mtim;
#endif
  return mix(mix(mix(h, (uint64_t)changed->tv_sec), (uint64_t)changed->tv_nsec), (uint64_t)info->st_size);
}

static uint64_t add_file_state(uint64_t h, const char *path) {
  struct stat info;
  return stat(path, &info) ? mix(h, 7) : add_info(h, &info);
}

static uint64_t add_folder_state(uint64_t h, const char *folder, int depth) {
  DIR *all = depth > 16 ? NULL : opendir(folder);
  uint64_t sum = 0; // the system gives the files in any order
  if (!all) return h;
  for (struct dirent *item; (item = readdir(all));) {
    struct stat info;
    if (!strcmp(item->d_name, ".") || !strcmp(item->d_name, "..") || ++looked_at > 20000) continue;
    const char *path = text_format("%s/%s", folder, item->d_name);
    if (lstat(path, &info)) continue;
    uint64_t one = 3;
    for (const char *c = item->d_name; *c; c++) one = mix(one, (unsigned char)*c);
    one = add_info(one, &info);
    sum += S_ISDIR(info.st_mode) ? add_folder_state(one, path, depth + 1) : one;
  }
  closedir(all);
  return mix(h, sum);
}

static char *public_folder; // next to the main file
static bool public_here;    // the main file is in the current folder

static char **own_packages; // the folders where packages of this computer come from
static int own_package_count;

static void watch_own_packages(void) {
  const char **list;
  while (own_package_count) free(own_packages[--own_package_count]);
  free(own_packages);
  int count = local_package_folders(&list);
  own_packages = malloc(sizeof *own_packages * (size_t)(count + 1));
  if (!own_packages) stop("The computer is out of memory", "");
  for (; own_package_count < count; own_package_count++) own_packages[own_package_count] = keep(list[own_package_count]);
}

static uint64_t state_of_files(void) {
  uint64_t h = 1;
  looked_at = 0;
  for (int i = 0; i < watched_count; i++) h = add_file_state(h, watched[i]);
  h = add_file_state(h, ".env");
  h = add_folder_state(h, public_folder, 0);
  for (int i = 0; i < own_package_count; i++) h = add_folder_state(h, own_packages[i], 0);
  return public_here ? h : add_folder_state(h, "public", 0);
}

static ReadImport read_from_disk;
static char *top; // the folder of the main file
static const char *read_and_watch(const char *name, int *len, const char **problem) {
  watch(text_format("%s%s", top, name)); // also when it is not there yet
  return read_from_disk(name, len, problem);
}

// ---------- The program that runs ----------

static struct {
  pid_t id;     // 0: none
  bool ended;
  int code;
  char *folder; // with the program
} now;
static char *state_path, *own_temp_folder;
static bool with_https; // asaan dev --https

static void empty_folder(const char *folder) {
  DIR *all = opendir(folder);
  for (struct dirent *item; all && (item = readdir(all));)
    if (strcmp(item->d_name, ".") && strcmp(item->d_name, "..")) unlink(text_format("%s/%s", folder, item->d_name));
  if (all) closedir(all);
  remove_folder(folder);
}

static bool has_ended(void) {
  if (!now.id || now.ended) return true;
  pid_t id;
  do id = waitpid(now.id, &now.code, WNOHANG); while (id < 0 && errno == EINTR);
  return now.ended = id != 0;
}

// Asks the program to stop, as Ctrl+C does. A program that does not listen is ended.
static void stop_program(void) {
  if (!has_ended()) {
    kill(now.id, SIGTERM);
    for (int i = 0; i < 100 && !has_ended(); i++) rest(20);
    if (!has_ended()) kill(now.id, SIGKILL);
    while (!has_ended()) rest(5);
  }
  if (now.folder) empty_folder(now.folder), free(now.folder);
  memset(&now, 0, sizeof now);
}

// It stays in our group of processes, so that it can read the keyboard. Ctrl+C reaches it and us together.
static void start_program(const char *folder, int number) {
  now.folder = keep(folder);
  setenv("ASAAN_DEV", state_path, 1);
  setenv("ASAAN_DEV_BUILD", text_format("%d", number), 1);
  if (with_https) setenv("ASAAN_DEV_HTTPS", "1", 1);
  else unsetenv("ASAAN_DEV_HTTPS");
  const char *exe = text_format("%s/program", folder);
  char *const args[] = {(char *)exe, NULL};
  fflush(stdout);
  pid_t us = getpid(), id = fork();
  if (!id) {
#ifdef __linux__
    prctl(PR_SET_PDEATHSIG, SIGTERM); // when we end, for whatever reason, it ends too
#endif
    if (getppid() == us) execv(exe, args);
    _exit(127);
  }
  if (id < 0) fputs("Error: The program could not start\n", stderr);
  else now.id = id;
}

static void write_problem(const char *problem) {
  Buf b = {0};
  buf_json(&b, problem, strlen(problem));
  const char *next = text_format("%s.new", state_path);
  FILE *f = open_file(next, "wb");
  if (!f) return;
  bool ok = fputs(b.data, f) >= 0;
  if (!fclose(f) && ok) rename(next, state_path);
}

// The C compiler also gets Ctrl+C, and can end a moment before we know about it.
bool was_stopped(void) {
  for (int i = 0; i < 30 && !stopping; i++) rest(10);
  return stopping;
}

static void on_stop(int number) { (void)number; stopping = true; }

// ---------- One build ----------

static char *main_path, *compiler;

static bool is_website(const char *text) {
  for (const char *s = text; s; s = strchr(s, '\n')) {
    if (*s == '\n') s++;
    if (!strncmp(s, "page ", 5) || !strncmp(s, "api ", 4)) return true;
    if (!*s) break;
  }
  return false;
}

// Reads the file. An editor can take it away for a moment while it saves.
static const char *read_main(int *len) {
  for (int i = 0; i < 20 && !file_exists(main_path); i++) rest(50);
  return file_exists(main_path) ? read_main_file(main_path, len) : NULL;
}

static void make_and_start(const Buf *code, int number) {
  const char *folder = new_temp_folder();
  build(compiler, code->data, folder, false);
  if (stopping) {
    empty_folder(folder);
    return;
  }
  stop_program();
  start_program(folder, number);
}

static uint64_t seen; // the state of the files that the last build has read

static void build_again(int number) {
  static const char waiting[] = "page \"/\" () allow public {\n  title(\"There is a mistake\")\n}\n";
  int len;
  Buf code = {0};
  const char *text = read_main(&len);
  while (watched_count > 1) free(watched[--watched_count]);
  if (!text) {
    seen = state_of_files();
    fprintf(stderr, "The file %s is not there any more. Waiting for it.\n", main_path);
    return;
  }
  watch_own_packages();
  take_local_packages();
  read_from_disk = read_import;
  read_import = read_and_watch;
  bool ok = compile(main_path, text, len, MODE_PROGRAM, &code);
  seen = state_of_files(); // before the C compiler, so that a change while it works is not missed
  if (ok) {
    write_problem("");
    make_and_start(&code, number);
    return;
  }
  fputs(error_text.data, stderr);
  if (error_count > 1) fprintf(stderr, "\n%d errors found\n", error_count);
  fputs(now.id ? "\nThe last good version keeps running. Waiting for a change.\n" : "\nWaiting for a change.\n", stderr);
  write_problem(error_text.data);
  // Nothing runs yet, so a very small website shows the mistake.
  if (has_ended() && is_website(text)) {
    code = (Buf){0};
    if (compile("waiting" LANG_EXT, waiting, (int)sizeof waiting - 1, MODE_PROGRAM, &code)) make_and_start(&code, number);
  }
}

int dev(const char *path, bool https) {
  with_https = https;
  int len, number = (int)(time(NULL) % 1000000) * 1000; // other numbers than the last time
  read_main_file(path, &len); // stops when the name is wrong
  struct sigaction action = {.sa_handler = on_stop};
  sigaction(SIGINT, &action, NULL);
  sigaction(SIGTERM, &action, NULL);
  sigaction(SIGHUP, &action, NULL);
  is_dev = true;
  main_path = keep(path);
  top = keep(main_folder);
  public_here = !*main_folder;
  public_folder = keep(text_format("%spublic", main_folder));
  compiler = keep(find_c_compiler());
  own_temp_folder = keep(new_temp_folder());
  state_path = keep(text_format("%s/state", own_temp_folder));
  watch(path);
  bool told = false;
  while (!stopping) {
    uint64_t files_now = state_of_files();
    if (files_now != seen) {
      if (seen) printf("\nA file changed. Building again.\n"), fflush(stdout);
      for (uint64_t again; !stopping && (rest(30), again = state_of_files()) != files_now;) files_now = again; // it is still being written
      if (stopping) break;
      build_again(++number);
      mem_free_all();
      told = false;
    }
    if (!told && now.id && has_ended()) {
      rest(100); // Ctrl+C can reach the program before us
      if (stopping) break;
      told = true;
      if (now.code) printf("\nThe program stopped with a mistake. Waiting for a change. Press Ctrl+C to stop.\n");
      else printf("\nThe program is finished. Waiting for a change. Press Ctrl+C to stop.\n");
      fflush(stdout);
    }
    mem_free_all();
    for (int i = 0; i < 4 && !stopping; i++) rest(50);
  }
  stop_program();
  empty_folder(own_temp_folder);
  return 0;
}
