// Puts the runtime inside the compiler, as C arrays: embed output name file [name file ...]
// A line such as #include "json.h" is replaced by that file, the first time it is seen.
#include <stdio.h>
#include <string.h>

static char seen[256][64];
static int seen_count, column, posix; // posix: also the files for Linux, for a program that is made for Android

static void put(FILE *out, const char *s) {
  for (; *s; s++)
    if (*s != '\r') fprintf(out, "%s%d,", column++ % 24 ? "" : "\n", *s);
}

static int add(FILE *out, const char *path) {
  const char *name = path;
  for (const char *c = path; *c; c++) if (*c == '\\' || *c == '/') name = c + 1;
#ifdef _WIN32
  if (!posix && !strncmp(name, "posix", 5)) return 0; // only for Linux and macOS
#endif
  for (int i = 0; i < seen_count; i++)
    if (!strcmp(seen[i], name) && strcmp(name, "icons.h")) return 0; // websites and phones need the icons: they are in both, and C reads them once
  if (seen_count == 256 || strlen(name) > 63) return 1;
  strcpy(seen[seen_count++], name);
  FILE *in = fopen(path, "rb");
  if (!in) return fprintf(stderr, "cannot open %s\n", path), 1;
  char line[4096], file[64], next[512];
  int bad = 0;
  while (!bad && fgets(line, sizeof line, in)) {
    if (sscanf(line, "#include \"%63[^\"]\"", file) == 1) {
      snprintf(next, sizeof next, "%.*s%s", (int)(name - path), path, file);
      bad = add(out, next);
    } else put(out, line);
  }
  put(out, "\n");
  fclose(in);
  return bad;
}

int main(int argc, char **argv) {
  if (argc > 1 && !strcmp(argv[1], "--posix")) posix = 1, argv++, argc--;
  FILE *out = argc > 3 && argc % 2 == 0 ? fopen(argv[1], "wb") : NULL;
  if (!out) return fputs("usage: embed output name file [name file ...]\n", stderr), 1;
  for (int i = 2; i < argc; i += 2) {
    fprintf(out, "const char %s[] = {", argv[i]);
    if (add(out, argv[i + 1])) return 1;
    fputs("0};\n", out);
  }
  return fclose(out) != 0;
}
