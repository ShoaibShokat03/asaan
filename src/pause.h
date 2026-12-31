// asaan pause site.an "Back at 9 o'clock", and asaan resume site.an. A part of main.c. The website reads the file, see
// runtime/pause.h.

#ifdef _WIN32
int rand_s(unsigned *out);
static bool new_secret(char out[65]) {
  for (int i = 0; i < 8; i++) {
    unsigned part;
    if (rand_s(&part)) return false;
    snprintf(out + i * 8, 9, "%08x", part);
  }
  return true;
}
#else
static bool new_secret(char out[65]) {
  unsigned char b[32];
  FILE *f = fopen("/dev/urandom", "rb");
  bool ok = f && fread(b, 1, 32, f) == 32;
  if (f) fclose(f);
  for (int i = 0; ok && i < 32; i++) snprintf(out + i * 2, 3, "%02x", b[i]);
  return ok;
}
#endif

// A website that was started here has a file here. Else it is the folder of the program.
static const char *folder_of_site(const char *given) {
  size_t n = strlen(given);
  while (n && given[n - 1] != '/' && given[n - 1] != '\\') n--;
  const char *beside = text_format("%.*s", (int)n, given);
  static const char *const made[] = {"app.pause", "app.log", "app.db"};
  for (int i = 0; n && i < 3; i++) if (!file_exists(text_format("%s%s", beside, made[i])) && file_exists(made[i])) return "";
  return beside;
}

static int pause_site(const char *given, const char *text) {
  if (!file_exists(given)) stop("There is no file ", given);
  const char *path = text_format("%sapp.pause", folder_of_site(given));
  char secret[65], old[1200] = "";
  if (!text) text = "We are working on this website. Please come back soon.";
  if (!*text || strpbrk(text, "\r\n")) stop("Write the text for visitors on one line, like: " LANG " pause site.an \"Back at 9 o'clock\"", "");
  if (strlen(text) > 900) stop("This text is too long. Use at most 900 letters", "");
  int len = read_start(path, (unsigned char *)old, sizeof old - 1);
  const char *line = len > 0 ? strchr(old, '\n') : NULL;
  size_t same = line ? strcspn(line + 1, "\r\n") : 0;
  if (same == 64) snprintf(secret, sizeof secret, "%.64s", line + 1); // the same link goes on
  else if (!new_secret(secret)) stop("Your system could not give random numbers", "");
  Buf all = {0};
  buf_format(&all, "%s\n%s\n", text, secret);
  if (!(file_exists(path) ? replace_file(path, &all) : write_texts(path, (const char *[]){all.data}, 1))) stop("Cannot write the file ", path);
  remove_file(text_format("%sapp.resume", folder_of_site(given)));
  printf("Paused. Visitors see: %s\n\nTo look at it yourself, put this after the address of your website. It is secret:\n  /-look/%s\n\nTo open it again: " LANG " resume %s\n\n"
         "This is for the website that was started in the folder %s\n", text, secret, given, *folder_of_site(given) ? folder_of_site(given) : "where you are now");
  return 0;
}

static int resume_site(const char *given) {
  const char *path = text_format("%sapp.pause", folder_of_site(given));
  if (!file_exists(path)) return printf("This website is not paused. There is no file %s\n", path), 0;
  // With several servers it has a third line. Then the website tells the others, also when it does not run right now.
  char old[1200] = "";
  int len = read_start(path, (unsigned char *)old, sizeof old - 1);
  const char *line = len > 0 ? strchr(old, '\n') : NULL, *third = line ? strchr(line + 1, '\n') : NULL;
  bool shared = third && isxdigit((unsigned char)third[1]);
  if (shared) write_texts(text_format("%sapp.resume", folder_of_site(given)), (const char *[]){"open\n"}, 1);
  for (int i = 0; i < 50 && file_exists(path); i++) remove_file(path); // the website may read it right now
  if (file_exists(path)) stop("Cannot remove the file ", path);
  return puts(shared ? "Open again, on all servers. It can take some seconds" : "Open again. It can take a second"), 0;
}
