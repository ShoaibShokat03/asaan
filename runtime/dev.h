// The reload helper of `asaan dev`. A finished program never has it: all of this needs AN_DEV.
// The page asks this program again and again which build is running, and whether the newest code has a mistake.
#ifndef AN_DEV_H
#define AN_DEV_H
#ifdef AN_DEV
#include "http.h"

#ifdef _WIN32
#define AN_DEV_NAME() _wgetenv(L"ASAAN_DEV")
#define AN_DEV_OPEN(name, how) _wfopen(name, L##how)
typedef wchar_t an_dev_letter;
#define AN_DEV_LENGTH wcslen
#define AN_DEV_PORT(to, name) wcscat(wcscpy(to, name), L".port")
#else
#define AN_DEV_NAME() getenv("ASAAN_DEV")
#define AN_DEV_OPEN(name, how) fopen(name, how)
typedef char an_dev_letter;
#define AN_DEV_LENGTH strlen
#define AN_DEV_PORT(to, name) strcat(strcpy(to, name), ".port")
#endif

static const char an_dev_script[] = AN_DEV_SCRIPT; // runtime/dev.js. main.c puts it before the runtime

static const char *an_dev_build(void) {
  const char *s = getenv("ASAAN_DEV_BUILD");
  return s && *s && strlen(s) < 20 && strspn(s, "0123456789") == strlen(s) ? s : "0";
}

static void an_dev_put_script(an_buf *b) {
  an_put_c(b, "<script src=\"/-asaan/dev.js?");
  an_put_c(b, an_dev_build());
  an_put_c(b, "\"></script>\n");
}

// Without the setting PORT, the first free port from 8080 is used. It stays the same after every build,
// because `asaan dev` keeps it in a file, so that the open page finds the website again.
static an_http_server *an_dev_listen(const char *host, long *port, const an_http_limits *limits, an_http_handler handler, void *data, const char **reason) {
  const an_dev_letter *state = AN_DEV_NAME();
  an_dev_letter name[1000] = {0};
  int kept = 0;
  if (state && AN_DEV_LENGTH(state) < 900) AN_DEV_PORT(name, state);
  FILE *f = *name ? AN_DEV_OPEN(name, "r") : NULL;
  if (f && fscanf(f, "%d", &kept) != 1) kept = 0;
  if (f) fclose(f);
  an_http_server *server = NULL;
  const char *other;
  if (kept > 0 && kept < 65536 && (server = an_http_listen(host, kept, limits, handler, data, reason))) *port = kept;
  for (int i = 0; !server && i < 100; i++)
    if ((server = an_http_listen(host, 8080 + i, limits, handler, data, i ? &other : reason))) *port = 8080 + i;
  if (!server) return NULL;
  if (*port != kept && *port != 8080) printf("Port 8080 is used by another program, so this website uses port %ld.\n", *port);
  f = *name ? AN_DEV_OPEN(name, "w") : NULL;
  if (f) fprintf(f, "%ld", *port), fclose(f);
  return server;
}

// The file holds the problem as JSON text. `asaan dev` writes it.
static bool an_dev_answer(const an_http_request *r, an_http_response *out) {
  an_view path = an_str_view(r->path);
  if (an_view_is(path, "/-asaan/dev.js")) {
    an_http_send(out, 200, "text/javascript; charset=utf-8", an_view_of(an_dev_script));
    return true;
  }
  an_view value;
  if (an_view_is(path, "/-asaan/speed")) { // dev.js says how fast the open page is
    bool own = an_http_header(r, "sec-fetch-site", &value) && an_view_is(value, "same-origin");
    if (own && r->query->count == 1) {
      an_view text = an_str_view(r->query->items[0].value);
      char line[401];
      int n = 0;
      for (int64_t i = 0; i < text.len && n < 400; i++) line[n++] = (unsigned char)text.data[i] < 32 || text.data[i] == 127 ? ' ' : text.data[i];
      printf("%.*s\n", n, line);
      fflush(stdout);
    }
    an_http_send(out, 200, "text/plain; charset=utf-8", an_view_of(""));
    return true;
  }
  if (!an_view_is(path, "/-asaan/state")) return false;
  const an_dev_letter *name = AN_DEV_NAME();
  FILE *f = name ? AN_DEV_OPEN(name, "rb") : NULL;
  an_buf b = {0};
  char part[4096];
  an_put_c(&b, "{\"build\":\"");
  an_put_c(&b, an_dev_build());
  an_put_c(&b, "\",\"problem\":");
  int64_t before = b.len;
  for (size_t n; f && (n = fread(part, 1, sizeof part, f)) > 0;) an_put(&b, part, (int64_t)n);
  if (f) fclose(f);
  if (b.len == before) an_put_c(&b, "\"\"");
  an_put_c(&b, "}");
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
  an_http_send(out, 200, "application/json; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
  return true;
}
#endif
#endif
