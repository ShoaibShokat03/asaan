// Rules for a text: string url, string like "AAA-0000", string date from "today". A part of runtime.h, and the compiler uses it
// too, for a text that is written in the code.
#ifndef AN_RULES_H
#define AN_RULES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef enum { AN_RULE_NONE, AN_RULE_URL, AN_RULE_PHONE, AN_RULE_LETTERS, AN_RULE_DIGITS, AN_RULE_LIKE, AN_RULE_DATE, AN_RULE_TIME, AN_RULE_ONE } an_rule_kind;

static bool an_rule_digit(char c) { return c >= '0' && c <= '9'; }
static bool an_rule_abc(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

// "today" is the day of this computer.
static __attribute__((unused)) const char *an_rule_day(const char *day, char b[16]) {
  if (!day || strcmp(day, "today")) return day;
  time_t now = time(NULL);
  struct tm t = {0};
#ifdef _WIN32
  localtime_s(&t, &now);
#else
  localtime_r(&now, &t);
#endif
  strftime(b, 16, "%Y-%m-%d", &t);
  return b;
}

static bool an_rule_is_date(const char *s, int64_t len) {
  if (len != 10) return false;
  for (int i = 0; i < 10; i++) if (i == 4 || i == 7 ? s[i] != '-' : !an_rule_digit(s[i])) return false;
  int year = (s[0] - '0') * 1000 + (s[1] - '0') * 100 + (s[2] - '0') * 10 + s[3] - '0', month = (s[5] - '0') * 10 + s[6] - '0', day = (s[8] - '0') * 10 + s[9] - '0';
  static const int days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  if (month < 1 || month > 12 || day < 1 || !year) return false;
  return day <= days[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

static bool an_rule_is_time(const char *s, int64_t len) { // 09:30
  if (len != 5 || s[2] != ':' || !an_rule_digit(s[0]) || !an_rule_digit(s[1]) || !an_rule_digit(s[3]) || !an_rule_digit(s[4])) return false;
  return (s[0] - '0') * 10 + s[1] - '0' < 24 && s[3] < '6';
}

// http://... or https://..., with a name, and without spaces and other signs that no address has.
static bool an_rule_is_url(const char *s, int64_t len) {
  int64_t at = len > 8 && !memcmp(s, "https://", 8) ? 8 : len > 7 && !memcmp(s, "http://", 7) ? 7 : 0, name = 0;
  if (!at || len > 2000) return false;
  for (int64_t i = at; i < len; i++) if ((unsigned char)s[i] <= ' ' || strchr("<>\"\\^`{|}", s[i])) return false;
  while (at + name < len && !strchr("/?#", s[at + name])) name++;
  if (!name || memchr(s + at, '@', (size_t)name)) return false; // https://bank.com@evil.example
  const char *c = s + at;
  if (*c == '.' || *c == '-' || *c == ':') return false;
  bool dot = false, letters = true;
  for (int64_t i = 0; i < name && letters; i++) {
    if (c[i] == ':') { for (int64_t k = i + 1; k < name; k++) letters &= an_rule_digit(c[k]); break; }
    if (c[i] == '.') { if (i + 1 == name || c[i + 1] == '.' || c[i + 1] == ':') return false; dot = true; }
    else if (!an_rule_abc(c[i]) && !an_rule_digit(c[i]) && c[i] != '-' && !((unsigned char)c[i] & 0x80)) return false;
  }
  return letters && (dot || (name >= 9 && !memcmp(c, "localhost", 9)));
}

// A letter of any language. Other signs outside of ASCII, such as smileys and quotes, are not letters.
static bool an_rule_is_letters(const char *s, int64_t len) {
  for (int64_t i = 0; i < len;) {
    unsigned char c = (unsigned char)s[i];
    if (c < 0x80) { if (!an_rule_abc(s[i])) return false; i++; continue; }
    int size = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2;
    if (i + size > len) return false;
    uint32_t n = c & (0xFF >> (size + 1));
    for (int k = 1; k < size; k++) n = n << 6 | ((unsigned char)s[i + k] & 0x3F);
    if (n < 0xAA || (n > 0xAA && n < 0xB5) || (n > 0xB5 && n < 0xBA) || (n > 0xBA && n < 0xC0) || n == 0xD7 || n == 0xF7) return false;
    if ((n >= 0x2000 && n < 0x2C00) || (n >= 0x3000 && n < 0x3005) || n == 0x60C || n == 0x61B || n == 0x61F || (n >= 0x660 && n < 0x66E) || n == 0x6D4 || (n >= 0x6F0 && n < 0x6FA) || (n >= 0xE000 && n < 0xF900) || (n >= 0xFE00 && n < 0xFE70) || (n >= 0xFF00 && n < 0xFF21) || (n >= 0x1F000 && n < 0x20000)) return false;
    i += size;
  }
  return len > 0;
}

// Gives what is wrong, such as "must be an address such as https://example.com", or NULL. An empty text "is missing".
static __attribute__((unused)) const char *an_rule_text(int kind, const char *words, const char *from, const char *until, const char *s, int64_t len, char *b, size_t room) {
  char day[16];
  if (kind == AN_RULE_NONE) return NULL;
  if (!len) return "is missing";
  switch (kind) {
    case AN_RULE_URL: return an_rule_is_url(s, len) ? NULL : "must be an address such as https://example.com";
    case AN_RULE_LETTERS: return an_rule_is_letters(s, len) ? NULL : "can only have letters";
    case AN_RULE_DIGITS:
      for (int64_t i = 0; i < len; i++) if (!an_rule_digit(s[i])) return "can only have the digits 0 to 9";
      return NULL;
    case AN_RULE_PHONE: {
      int digits = 0;
      bool ok = true;
      for (int64_t i = 0; i < len; i++) digits += an_rule_digit(s[i]), ok &= an_rule_digit(s[i]) || (s[i] == '+' && !i) || (i && s[i] && strchr(" ()-./", s[i])) || (s[i] == '(' && !i);
      return ok && digits >= 5 && digits <= 15 ? NULL : "must be a phone number such as +92 300 1234567";
    }
    case AN_RULE_LIKE: {
      bool ok = (int64_t)strlen(words) == len;
      for (int64_t i = 0; i < len && ok; i++) ok = words[i] == 'A' ? an_rule_abc(s[i]) : words[i] == '0' ? an_rule_digit(s[i]) : words[i] == s[i];
      if (ok) return NULL;
      snprintf(b, room, "must look like %.80s", words);
      for (char *p = b + 15; *p; p++) if (*p == '0') *p = (char)('1' + (p - b) % 9); // an example: ABC-1234
      return b;
    }
    case AN_RULE_DATE: case AN_RULE_TIME: {
      bool is_date = kind == AN_RULE_DATE;
      if (is_date ? !an_rule_is_date(s, len) : !an_rule_is_time(s, len)) return is_date ? "must be a date such as 2026-12-31" : "must be a time such as 09:30";
      from = an_rule_day(from, day);
      if (from && memcmp(s, from, (size_t)len) < 0) return snprintf(b, room, "must be %s or later", from), b;
      until = an_rule_day(until, day);
      if (until && memcmp(s, until, (size_t)len) > 0) return snprintf(b, room, "must be %s or earlier", until), b;
      return NULL;
    }
    case AN_RULE_ONE: { // the words stand on lines of their own
      for (const char *p = words; *p;) {
        size_t n = strcspn(p, "\n");
        if ((int64_t)n == len && !memcmp(p, s, n)) return NULL;
        p += n + (p[n] == '\n');
      }
      int n = snprintf(b, room, "must be one of: ");
      for (const char *p = words; *p && n < (int)room - 8;) {
        size_t w = strcspn(p, "\n");
        n += snprintf(b + n, room - (size_t)n, "%s%.*s", p == words ? "" : ", ", (int)w, p);
        p += w + (p[w] == '\n');
      }
      return b;
    }
    default: return NULL;
  }
}

// A text that is right, for `random` in tests and for asaan testdata. `least` and `most`: how many letters.
static __attribute__((unused)) void an_rule_make(int kind, const char *words, const char *from, const char *until, int64_t least, int64_t most, uint64_t seed, char *b, size_t room) {
  char day[16];
  int64_t want = least > 1 ? least : most && most < 6 ? most : 6;
  if (want >= (int64_t)room) want = (int64_t)room - 1;
  if (kind == AN_RULE_URL) snprintf(b, room, "https://example.com/%llu", (unsigned long long)(seed % 100000));
  else if (kind == AN_RULE_PHONE) snprintf(b, room, "+92300%07llu", (unsigned long long)(seed % 10000000));
  else if (kind == AN_RULE_LETTERS || kind == AN_RULE_DIGITS) {
    for (int64_t i = 0; i < want; i++, seed = seed * 6364136223846793005u + 1442695040888963407u) b[i] = (char)(kind == AN_RULE_DIGITS ? '0' + (seed >> 33) % 10 : 'a' + (seed >> 33) % 26);
    b[want] = 0;
  } else if (kind == AN_RULE_LIKE) {
    snprintf(b, room, "%s", words);
    for (char *p = b; *p; p++, seed = seed * 6364136223846793005u + 1442695040888963407u) *p = *p == 'A' ? (char)('A' + (seed >> 33) % 26) : *p == '0' ? (char)('0' + (seed >> 33) % 10) : *p;
  } else if (kind == AN_RULE_DATE || kind == AN_RULE_TIME) {
    const char *one = an_rule_day(from && (!until || seed % 2) ? from : until, day);
    if (one) snprintf(b, room, "%s", one);
    else if (kind == AN_RULE_DATE) snprintf(b, room, "20%02d-%02d-%02d", (int)(seed % 60), (int)(seed / 60 % 12) + 1, (int)(seed / 720 % 28) + 1);
    else snprintf(b, room, "%02d:%02d", (int)(seed % 24), (int)(seed / 24 % 60));
  } else {
    int count = 0;
    for (const char *p = words; *p; p++) count += *p == '\n';
    const char *p = words;
    for (uint64_t at = seed % (uint64_t)(count + 1); at; at--) p = strchr(p, '\n') + 1;
    snprintf(b, room, "%.*s", (int)strcspn(p, "\n"), p);
  }
}

#endif
