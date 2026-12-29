// The numbers of a live website at /-numbers: visits, slow pages, errors and memory. Only with NUMBERS_KEY=... in .env, and only
// for who knows that key: as the password in a browser, or as `Authorization: Bearer ...` for programs such as Prometheus.
// It counts per page of the program. It never keeps addresses with their values, names, emails or what people send.
#ifndef AN_NUMBERS_H
#define AN_NUMBERS_H
#include "web.h"

static struct { bool on; unsigned char key[AN_HASH]; int64_t began, memory_at; an_numbers own; } an_numbers_kept;
static an_numbers *an_numbers_place(void) { return an_cores ? &an_cores->numbers : &an_numbers_kept.own; }

static void an_numbers_start(void) {
  an_str *key = an_web_setting("NUMBERS_KEY");
  if (!key) return;
  if (key->len < 20) an_stop(0, "NUMBERS_KEY is too short. It needs at least 20 characters. Use a long random text");
  an_numbers_kept.on = an_sha256(key->data, (size_t)key->len, an_numbers_kept.key);
  an_numbers_kept.began = an_net_ms();
  an_release(key);
}

static int64_t an_numbers_memory(void) {
#ifdef _WIN32
  struct { DWORD size, faults; SIZE_T most, now, a, b, c, d, e, f; } m = {.size = sizeof m};
  static int(__stdcall *ask)(HANDLE, void *, DWORD);
  if (!ask) ask = (int(__stdcall *)(HANDLE, void *, DWORD))(void *)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "K32GetProcessMemoryInfo");
  return ask && ask(GetCurrentProcess(), &m, sizeof m) ? (int64_t)m.now : 0;
#else
  long long all, now = 0;
  FILE *f = fopen("/proc/self/statm", "r");
  if (f) {
    if (fscanf(f, "%lld %lld", &all, &now) != 2) now = 0;
    fclose(f);
  }
  return now * sysconf(_SC_PAGESIZE);
#endif
}

#define AN_NUMBERS_ADD(place, n) __atomic_add_fetch(&(place), n, __ATOMIC_RELAXED)
static const int an_numbers_steps[AN_NUMBERS_STEPS] = {5, 10, 25, 50, 100, 250, 500, 1000, 2500, 5000, 10000}; // milliseconds

static void an_numbers_count(const an_web_call *c, int status, int64_t ms) {
  if (!an_numbers_kept.on) return;
  an_numbers *n = an_numbers_place();
  ptrdiff_t at = c->route ? c->route - an_web_all.routes : -1;
  an_numbers_page *p = &n->pages[at >= 0 && at < an_web_all.count && at < AN_NUMBERS_PAGES - 1 ? at : AN_NUMBERS_PAGES - 1];
  AN_NUMBERS_ADD(p->kinds[status >= 100 && status < 600 ? status / 100 - 1 : 4], 1);
  AN_NUMBERS_ADD(p->ms, ms);
  int step = 0;
  while (step < AN_NUMBERS_STEPS && ms > an_numbers_steps[step]) step++;
  AN_NUMBERS_ADD(p->steps[step], 1);
  int64_t now = an_net_ms(), second = now / 1000;
  an_numbers_second *s = &n->seconds[second % 60];
  if (__atomic_exchange_n(&s->second, second, __ATOMIC_RELAXED) != second) s->visits = 0;
  AN_NUMBERS_ADD(s->visits, 1);
  if (now - an_numbers_kept.memory_at > 5000) an_numbers_kept.memory_at = now, n->memory[an_core] = an_numbers_memory();
}

static bool an_numbers_may(const an_http_request *r) {
  an_view given;
  char plain[400];
  unsigned char hash[AN_HASH];
  if (!an_http_header(r, "authorization", &given)) return false;
  if (given.len > 7 && !strncasecmp(given.data, "Bearer ", 7)) given.data += 7, given.len -= 7;
  else if (given.len > 6 && given.len < 500 && !strncasecmp(given.data, "Basic ", 6)) { // any name, and the key as the password
    int64_t n = 0, start = -1;
    uint32_t kept = 0;
    int bits = 0;
    for (int64_t i = 6; i < given.len && given.data[i] != '='; i++) {
      char x = given.data[i];
      int v = x >= 'A' && x <= 'Z' ? x - 'A' : x >= 'a' && x <= 'z' ? x - 'a' + 26 : x >= '0' && x <= '9' ? x - '0' + 52 : x == '+' ? 62 : x == '/' ? 63 : -1;
      if (v < 0) return false;
      kept = kept << 6 | (uint32_t)v, bits += 6;
      if (bits < 8) continue;
      bits -= 8, plain[n++] = (char)(kept >> bits); // 500 letters make fewer than 400
      if (start < 0 && plain[n - 1] == ':') start = n;
    }
    if (start < 0) return false;
    given = (an_view){plain + start, n - start};
  } else return false;
  return an_sha256(given.data, (size_t)given.len, hash) && an_same_secret(hash, an_numbers_kept.key, AN_HASH);
}

// Addresses come from the code of the program, so there is little to escape, but it is never left out.
static void an_numbers_text(an_buf *b, const char *s, bool html) {
  for (; *s; s++) {
    if (html && (*s == '<' || *s == '&' || *s == '>')) an_put_c(b, *s == '<' ? "&lt;" : *s == '>' ? "&gt;" : "&amp;");
    else if (!html && (*s == '"' || *s == '\\')) an_put(b, "\\", 1), an_put(b, s, 1);
    else an_put(b, s, 1);
  }
}

#define AN_NUMBERS_PUT(...) (snprintf(line, sizeof line, __VA_ARGS__), an_put_c(b, line))

static void an_numbers_plain(an_buf *b, const an_numbers *n) {
  static const char *const kinds[] = {"1xx", "2xx", "3xx", "4xx", "5xx"};
  char line[300];
  for (int part = 0; part < 2; part++) {
    an_put_c(b, part ? "# HELP asaan_request_seconds How long the answers took.\n# TYPE asaan_request_seconds histogram\n" : "# HELP asaan_requests_total Answers of the website.\n# TYPE asaan_requests_total counter\n");
    for (int i = 0; i < AN_NUMBERS_PAGES; i++) {
      const an_numbers_page *p = &n->pages[i];
      const an_web_route *r = i < an_web_all.count && i < AN_NUMBERS_PAGES - 1 ? &an_web_all.routes[i] : NULL;
      an_buf name = {0};
      an_put_c(&name, "method=\""), an_numbers_text(&name, r ? r->method : "", false), an_put_c(&name, "\",page=\""), an_numbers_text(&name, r ? r->path : "other", false), an_put(&name, "\"\0", 2);
      int64_t all = 0;
      for (int k = 0; k < 5; k++) all += p->kinds[k];
      for (int k = 0; !part && k < 5; k++) if (p->kinds[k]) an_put_c(b, "asaan_requests_total{"), an_put_c(b, name.data), AN_NUMBERS_PUT(",status=\"%s\"} %lld\n", kinds[k], (long long)p->kinds[k]);
      if (part && all) {
        int64_t sum = 0;
        for (int k = 0; k <= AN_NUMBERS_STEPS; k++) {
          sum += p->steps[k];
          an_put_c(b, "asaan_request_seconds_bucket{"), an_put_c(b, name.data);
          if (k < AN_NUMBERS_STEPS) AN_NUMBERS_PUT(",le=\"%g\"} %lld\n", an_numbers_steps[k] / 1000.0, (long long)sum);
          else AN_NUMBERS_PUT(",le=\"+Inf\"} %lld\n", (long long)sum);
        }
        an_put_c(b, "asaan_request_seconds_sum{"), an_put_c(b, name.data), AN_NUMBERS_PUT("} %g\n", (double)p->ms / 1000);
        an_put_c(b, "asaan_request_seconds_count{"), an_put_c(b, name.data), AN_NUMBERS_PUT("} %lld\n", (long long)sum);
      }
      free(name.data);
    }
  }
  an_put_c(b, "# HELP asaan_memory_bytes Memory of each copy of the website.\n# TYPE asaan_memory_bytes gauge\n");
  for (int i = 0; i < AN_CORES_MOST; i++) if (n->memory[i]) AN_NUMBERS_PUT("asaan_memory_bytes{core=\"%d\"} %lld\n", i, (long long)n->memory[i]);
  AN_NUMBERS_PUT("# HELP asaan_up_seconds How long this copy runs.\n# TYPE asaan_up_seconds gauge\nasaan_up_seconds %lld\n", (long long)(an_net_ms() - an_numbers_kept.began) / 1000);
}

// The time that 95 of 100 visits stay under, as far as the steps can tell.
static const char *an_numbers_most(const an_numbers_page *p, int64_t all, char *b, size_t room) {
  int64_t sum = 0;
  for (int k = 0; k < AN_NUMBERS_STEPS; k++) {
    sum += p->steps[k];
    if (sum * 100 < all * 95) continue;
    if (an_numbers_steps[k] < 1000) snprintf(b, room, "%d ms", an_numbers_steps[k]);
    else snprintf(b, room, "%g s", an_numbers_steps[k] / 1000.0);
    return b;
  }
  return "over 10 s";
}

static void an_numbers_page_text(an_buf *b, const an_numbers *n) {
  char line[400], most[24];
  int64_t memory = 0, now = an_net_ms() / 1000, visits = 0, all = 0, failed = 0;
  for (int i = 0; i < AN_CORES_MOST; i++) memory += n->memory[i];
  for (int i = 0; i < 60; i++) if (now - n->seconds[i].second < 60) visits += n->seconds[i].visits;
  int order[AN_NUMBERS_PAGES], count = 0;
  for (int i = 0; i < AN_NUMBERS_PAGES; i++) {
    int64_t sum = 0;
    for (int k = 0; k < 5; k++) sum += n->pages[i].kinds[k];
    all += sum, failed += n->pages[i].kinds[4];
    if (!sum) continue;
    int at = count++;
    while (at && n->pages[order[at - 1]].ms < n->pages[i].ms) order[at] = order[at - 1], at--; // the most work first
    order[at] = i;
  }
  int64_t up = (an_net_ms() - an_numbers_kept.began) / 1000;
  an_put_c(b, "<!doctype html><html lang=\"en\"><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><meta http-equiv=\"refresh\" content=\"5\"><title>Numbers</title>"
              "<style>:root{color-scheme:light dark}body{font:16px system-ui;margin:2rem auto;max-width:60rem;padding:0 1rem}dl{display:flex;flex-wrap:wrap;gap:2rem}dt{opacity:.7}dd{margin:0;font-size:1.8rem}table{border-collapse:collapse;width:100%}th,td{text-align:right;padding:.4rem .6rem;border-bottom:1px solid #8885}th:first-child,td:first-child{text-align:left}</style><h1>Numbers of this website</h1><dl>");
  AN_NUMBERS_PUT("<div><dt>Visits in the last minute</dt><dd>%lld</dd></div><div><dt>All visits</dt><dd>%lld</dd></div><div><dt>Errors</dt><dd>%lld</dd></div>", (long long)visits, (long long)all, (long long)failed);
  AN_NUMBERS_PUT("<div><dt>Memory</dt><dd>%.0f MB</dd></div><div><dt>Runs for</dt><dd>%lld h %lld min</dd></div></dl>", (double)memory / (1 << 20), (long long)up / 3600, (long long)up / 60 % 60);
  an_put_c(b, "<table><tr><th>Page<th>Visits<th>Average<th>95 of 100 under<th>Refused<th>Errors");
  for (int i = 0; i < count; i++) {
    const an_numbers_page *p = &n->pages[order[i]];
    const an_web_route *r = order[i] < an_web_all.count && order[i] < AN_NUMBERS_PAGES - 1 ? &an_web_all.routes[order[i]] : NULL;
    int64_t sum = 0;
    for (int k = 0; k < 5; k++) sum += p->kinds[k];
    an_put_c(b, "<tr><td>"), an_numbers_text(b, r ? r->method : "", true), an_put_c(b, " "), an_numbers_text(b, r ? r->path : "Files and unknown addresses", true);
    AN_NUMBERS_PUT("<td>%lld<td>%lld ms<td>%s<td>%lld<td>%lld", (long long)sum, (long long)(p->ms / sum), an_numbers_most(p, sum, most, sizeof most), (long long)p->kinds[3], (long long)p->kinds[4]);
  }
  an_put_c(b, "</table></html>");
}

static bool an_numbers_answer(const an_http_request *r, an_http_response *out) {
  if (!an_numbers_kept.on || !an_view_is(an_str_view(r->path), "/-numbers") || !an_view_is(r->method, "GET")) return false;
  an_http_set_header(out, an_view_of("Cache-Control"), an_view_of("no-store"));
  if (!an_numbers_may(r)) {
    an_http_set_header(out, an_view_of("WWW-Authenticate"), an_view_of("Basic realm=\"Numbers of this website\", charset=\"UTF-8\""));
    an_http_send(out, 401, "text/plain; charset=utf-8", an_view_of("The key is needed: NUMBERS_KEY"));
    return true;
  }
  an_numbers *n = an_numbers_place();
  n->memory[an_core] = an_numbers_memory();
  an_view accepts;
  bool html = an_http_header(r, "accept", &accepts) && accepts.len >= 9 && !strncmp(accepts.data, "text/html", 9);
  an_buf b = {0};
  if (html) an_numbers_page_text(&b, n), an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; style-src 'unsafe-inline'; frame-ancestors 'none'"));
  else an_numbers_plain(&b, n);
  an_http_send(out, 200, html ? "text/html; charset=utf-8" : "text/plain; version=0.0.4; charset=utf-8", (an_view){b.data, b.len});
  free(b.data);
  return true;
}
#endif
