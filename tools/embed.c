// Puts the runtime inside the compiler, as C arrays: embed output name file [name file ...]
// A line such as #include "json.h" is replaced by that file, the first time it is seen.
#include <stdio.h>
#include <stdlib.h>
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

// ---------- The guide ----------
// embed --guide output docs/guide/README.md: all pages that the index names, in its order.

static void quoted(FILE *out, const char *s, const char *end) {
  fputc('"', out);
  for (int n = 0; s < end && *s; s++) {
    if (*s == '\r') continue;
    if (*s == '\n') fputs("\\n\"\n\"", out), n = 0;
    else if (*s == '"' || *s == '\\') fprintf(out, "\\%c", *s);
    else if (*s == '?') fputs("\\?", out);
    else fputc(*s, out);
    if (++n == 400 && ((unsigned char)s[1] & 0xC0) != 0x80) fputs("\"\n\"", out), n = 0;
  }
  fputc('"', out);
}

static char *whole(const char *path) {
  FILE *in = fopen(path, "rb");
  if (!in) return NULL;
  fseek(in, 0, SEEK_END);
  long size = ftell(in);
  rewind(in);
  char *text = malloc((size_t)size + 1);
  if (text) text[fread(text, 1, (size_t)size, in)] = 0;
  fclose(in);
  return text;
}

static int guide(const char *output, const char *index) {
  static char names[400][64];
  int count = 0, folder = 0;
  char *text = whole(index), group[200] = "", path[512];
  FILE *out = text ? fopen(output, "wb") : NULL;
  if (!out) return fprintf(stderr, "cannot make the guide from %s\n", index), 1;
  for (int i = 0; index[i]; i++) if (index[i] == '/' || index[i] == '\\') folder = i + 1;
  fputs("#include \"../src/asaan.h\"\nconst GuidePage guide_pages[] = {\n", out);
  for (char *line = text; *line;) {
    char *end = line + strcspn(line, "\r\n");
    if (!strncmp(line, "## ", 3)) snprintf(group, sizeof group, "%.*s", (int)(end - line - 3), line + 3);
    for (char *link = line; *group && (link = strstr(link, "](")) && link < end; link += 2) {
      char *name = link + 2, *stop = name + strcspn(name, ".#/)");
      if (strncmp(stop, ".md", 3) || stop - name > 60) continue; // another folder or a website
      int i = 0;
      while (i < count && (strncmp(names[i], name, (size_t)(stop - name)) || names[i][stop - name])) i++;
      if (i < count) continue;
      if (count == 400) return fputs("the guide has too many pages\n", stderr), 1;
      snprintf(names[count++], 64, "%.*s", (int)(stop - name), name);
      snprintf(path, sizeof path, "%.*s%s.md", folder, index, names[i]);
      char *page = whole(path);
      if (!page || strncmp(page, "# ", 2)) return fprintf(stderr, "cannot read %s\n", path), 1;
      char *after = strchr(name, ')'), *note = after && after < end && !strncmp(after, "): ", 3) ? after + 3 : end;
      fprintf(out, "{\"%s\", ", names[i]);
      quoted(out, page + 2, page + strcspn(page, "\r\n"));
      fputs(", ", out), quoted(out, note, end);
      fputs(", ", out), quoted(out, group, group + strlen(group));
      fputs(",\n", out), quoted(out, page, page + strlen(page));
      fputs("},\n", out);
      free(page);
    }
    line = end + strspn(end, "\r\n");
  }
  fputs("{0}};\n", out);
  return fclose(out) != 0;
}

int main(int argc, char **argv) {
  if (argc == 4 && !strcmp(argv[1], "--guide")) return guide(argv[2], argv[3]);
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
