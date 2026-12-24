// program.args: the words that were given to the program when it was started.
#ifndef AN_ARGS_H
#define AN_ARGS_H
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#ifdef _WIN32
__declspec(dllimport) wchar_t *__stdcall GetCommandLineW(void);
__declspec(dllimport) wchar_t **__stdcall CommandLineToArgvW(const wchar_t *, int *);

static an_str *an_args_text(const wchar_t *w) { // UTF-16 to UTF-8. Half of a pair becomes the sign for a wrong character
  int64_t len = 0;
  for (int turn = 0;; turn++) {
    an_str *text = turn ? an_new_text(len) : NULL;
    char *to = text ? text->data : NULL;
    for (const wchar_t *s = w; *s; s++) {
      unsigned c = (unsigned)*s;
      if (c >= 0xD800 && c < 0xDC00 && s[1] >= 0xDC00 && s[1] < 0xE000) c = 0x10000 + ((c - 0xD800) << 10) + ((unsigned)*++s - 0xDC00);
      else if (c >= 0xD800 && c < 0xE000) c = 0xFFFD;
      int size = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
      if (!to) {
        len += size;
        continue;
      }
      static const unsigned char first[] = {0, 0, 0xC0, 0xE0, 0xF0};
      for (int i = size - 1; i > 0; i--, c >>= 6) to[i] = (char)(0x80 | (c & 63));
      to[0] = (char)(first[size] | c);
      to += size;
    }
    if (text) return text;
  }
}

static an_list *an_args(const an_type *type) {
  static wchar_t **words; // stays until the program ends
  static int count;
  if (!words) words = CommandLineToArgvW(GetCommandLineW(), &count);
  an_list *all = an_new_list(type, 0);
  for (int i = 1; words && i < count; i++) { // the first is the program itself
    an_str *word = an_args_text(words[i]);
    an_list_add(&all, &word);
  }
  return all;
}
#else
static an_list *an_args(const an_type *type) {
  an_list *all = an_new_list(type, 0);
#ifdef __APPLE__
  char **words = *_NSGetArgv();
  int count = *_NSGetArgc();
  for (int i = 1; i < count; i++) { // the first is the program itself
    an_str *word = an_system_text(words[i]);
    an_list_add(&all, &word);
  }
#else
  FILE *f = fopen("/proc/self/cmdline", "rb"); // all words, each with a zero after it
  char *text = NULL;
  size_t len = 0, room = 0;
  for (int c; f && (c = getc(f)) != EOF;) {
    if (len == room && !(text = realloc(text, room += room + 256))) an_no_memory();
    text[len++] = (char)c;
  }
  if (f) fclose(f);
  for (size_t at = 0, i = 0; at < len; at += strlen(text + at) + 1, i++) {
    if (!i) continue; // the program itself
    an_str *word = an_system_text(text + at);
    an_list_add(&all, &word);
  }
  free(text);
#endif
  return all;
}
#endif
#pragma GCC diagnostic pop
#endif
