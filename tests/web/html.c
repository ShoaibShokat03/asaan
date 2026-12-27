// Checks where values may go in html"...". Each line: the html with { } for a value, then the expected places.
#include "../../src/html.h"
#include <stdio.h>
#include <string.h>

// These are in main.c, which is not part of this test.
const char *main_folder = ".";
int read_start(const char *path, unsigned char *b, int most) { (void)path, (void)b, (void)most; return -1; }
bool file_exists(const char *path) { (void)path; return false; }

static const char *const cases[][2] = {
  {"<b>{}</b>", "t"}, {"{}{}", "tt"}, {"<a href=\"{}\">{}</a>", "ut"}, {"<a href='/n/{}?q={}'>", "pp"}, {"<a href=\"{}{}\">", "up"},
  {"<p title=\"a{}\" class='{}'>", "aa"}, {"<img src=\"{}\" alt=\"{}\">", "ua"}, {"<input value=\"{}\" disabled>", "a"},
  {"<!-- a > b -- c --><i>{}</i>", "t"}, {"<!doctype html>{}", "t"}, {"<script src=\"/a.js\"></script>{}", "t"}, {"<style>a<b{color:red}</style>{}", "t"},
  {"<form ACTION=\"{}\">", "u"}, {"a < b {}", "t"}, {"<p\ntitle = \"{}\" >", "a"}, {"<meta name=\"d\" content=\"{}\">", "a"},
  {"<a href={}>", "U"}, {"<input disabled={} value={}>", "AW"}, {"<p style=\"color:red\">{}", "t"}, {"<script>let a = 1</script>{}", "t"},
  // refused
  {"<p style={}>", "x"}, {"<p onclick={}>", "x"}, {"<a href=a{}>", "x"}, {"<a href={}{}>", "Ux"}, {"<p onclick=\"f()\">{}", "tx"}, {"<a {}>", "x"}, {"<{}>", "x"}, {"</{}>", "x"}, {"<a on{}=\"\">", "x"}, {"<p onclick=\"{}\">", "x"}, {"<p ONCLICK='f({})'>", "x"},
  {"<p style=\"color:{}\">", "x"}, {"<script>{}</script>", "x"}, {"<SCRIPT>a</scripty>{}</SCRIPT>", "x"}, {"<style>{}</style>", "x"}, {"<!-- {} -->", "x"},
  {"<iframe src=\"{}\">", "x"}, {"<iframe srcdoc=\"{}\">", "x"}, {"<script src=\"{}\">", "x"}, {"<base href=\"{}\">", "x"}, {"<svg><a href=\"{}\">", "x"},
  {"<img srcset=\"{}\">", "x"}, {"<meta http-equiv=\"refresh\" content=\"{}\">", "x"}, {"<meta content=\"{}\" http-equiv=\"refresh\">", "ax"},
  {"<b", "x"}, {"<a href=\"{}", "ux"}, {"<script>", "x"}, {"<!-- a", "x"}, {"<object data=\"{}\">", "x"}, {"<a href=\"/\"{}>", "x"},
};

int main(void) {
  Program program = {0};
  program_now = &program; // the files from <script> and <style> go here
  int bad = 0, count = sizeof cases / sizeof *cases;
  for (int i = 0; i < count; i++) {
    Html h = {0};
    char got[20] = "", copy[300], *at = copy, *next;
    const char *problem = NULL, *help = NULL;
    int n = 0;
    strcpy(copy, cases[i][0]);
    // `{` also starts css, so only {} counts
    while ((next = strstr(at, "{}"))) {
      *next = 0;
      html_read(&h, at);
      char p = html_place(&h, &problem, &help);
      got[n++] = p ? p : 'x';
      at = next + 2;
      if (!p) break;
    }
    if (!n || got[n - 1] != 'x') {
      html_read(&h, at);
      if (!html_done(&h, &problem, &help)) got[n++] = 'x';
    }
    if (strcmp(got, cases[i][1]) || (strchr(got, 'x') && !problem)) printf("FAIL %s: %s, not %s\n", cases[i][0], got, cases[i][1]), bad++;
  }
  printf("html: %d checks, %d failed\n", count, bad);
  return bad != 0;
}
