// The ready functions that need Windows: the clock, time zones, random numbers, hashes and the log.
// The list of them is in src/library.c.
#ifndef AN_LIBRARY_STD_H
#define AN_LIBRARY_STD_H
#include "library.h"
#include "std.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Time zones ----------

#ifdef _WIN32
// These two know that the rules for summer time were not the same in every year. The headers of gcc miss them.
WINBASEAPI BOOL WINAPI TzSpecificLocalTimeToSystemTimeEx(const DYNAMIC_TIME_ZONE_INFORMATION *, const SYSTEMTIME *, LPSYSTEMTIME);
WINBASEAPI BOOL WINAPI SystemTimeToTzSpecificLocalTimeEx(const DYNAMIC_TIME_ZONE_INFORMATION *, const SYSTEMTIME *, LPSYSTEMTIME);

static bool an_zone_system(int64_t t, SYSTEMTIME *s) {
  an_date d;
  if (!an_time_parts(t, 0, &d)) return false;
  *s = (SYSTEMTIME){.wYear = (WORD)d.year, .wMonth = (WORD)d.month, .wDay = (WORD)d.day, .wHour = (WORD)d.hour, .wMinute = (WORD)d.minute, .wSecond = (WORD)d.second};
  return true;
}
static int64_t an_zone_time(const SYSTEMTIME *s) {
  int64_t t = 0;
  an_time_from(&(an_date){.year = s->wYear, .month = s->wMonth, .day = s->wDay, .hour = s->wHour, .minute = s->wMinute, .second = s->wSecond}, 0, &t);
  return t;
}

#else
static int an_zone_offset(int64_t seconds, bool *ok) { // seconds that this computer's zone is ahead of UTC at that moment
  time_t when = (time_t)seconds;
  struct tm parts;
  *ok = localtime_r(&when, &parts) != NULL;
  return *ok ? (int)parts.tm_gmtoff : 0;
}
#endif

// Minutes that the zone is ahead of UTC. `is_local`: `t` is the time on the clock in that zone.
static int an_zone(const an_str *zone, int64_t t, bool is_local, int line) {
  if (zone->len == 3 && !memcmp(zone->data, "utc", 3)) return 0;
  if (zone->len == 5 && !memcmp(zone->data, "local", 5)) {
#ifndef _WIN32
    int64_t seconds = (t - ((t % 1000) + 1000) % 1000) / 1000;
    bool ok;
    int offset = an_zone_offset(seconds, &ok);
    if (is_local) { // a time that comes twice is the second one. One that is jumped over counts with the difference from before
      int before = an_zone_offset(seconds - 86400, &ok), after = an_zone_offset(seconds + 86400, &ok);
      offset = an_zone_offset(seconds - after, &ok) == after ? after : before;
    }
    if (!ok) an_stop(line, "The time zone of this computer could not be read");
    return offset / 60;
#else
    SYSTEMTIME from, to;
    if (t < -11644387200000) t = -11644387200000; // Windows starts in the year 1601
    if (t > AN_TIME_LAST - 2 * AN_TIME_DAY) t = AN_TIME_LAST - 2 * AN_TIME_DAY;
    t -= ((t % 1000) + 1000) % 1000;
    bool ok = an_zone_system(t, &from) && (is_local ? TzSpecificLocalTimeToSystemTimeEx(NULL, &from, &to) : SystemTimeToTzSpecificLocalTimeEx(NULL, &from, &to));
    if (!ok) an_stop(line, "The time zone of this computer could not be read");
    return (int)((an_zone_time(&to) - t) / 60000) * (is_local ? -1 : 1);
#endif
  }
  const char *p = zone->data;
  if (zone->len == 6 && (p[0] == '+' || p[0] == '-') && p[3] == ':') {
    int hours, minutes;
    const char *h = p + 1, *m = p + 4;
    if (an_time_digits(&h, p + 3, 2, &hours) && an_time_digits(&m, p + 6, 2, &minutes) && minutes < 60 && hours * 60 + minutes <= 840) return (hours * 60 + minutes) * (p[0] == '-' ? -1 : 1);
  }
  an_stop(line, "A time zone is \"utc\", \"local\", or a difference such as \"+05:00\"");
}

static an_date an_time_in(int64_t t, const an_str *zone, int line) {
  an_date d;
  if (!an_time_parts(t, an_zone(zone, t, false, line), &d)) an_stop(line, AN_TIME_RANGE);
  return d;
}
static int64_t an_time_year(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).year; }
static int64_t an_time_month(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).month; }
static int64_t an_time_day(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).day; }
static int64_t an_time_hour(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).hour; }
static int64_t an_time_minute(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).minute; }
static int64_t an_time_second(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).second; }
static int64_t an_time_weekday(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).weekday; }

// The moment when a clock in the zone shows this date. False when there is no such date.
static bool an_time_at(const an_date *d, const an_str *zone, int64_t *out, int line) {
  int64_t t;
  return an_time_from(d, 0, &t) && an_time_from(d, an_zone(zone, t, true, line), out);
}

static int64_t an_time_of(int64_t year, int64_t month, int64_t day, int64_t hour, int64_t minute, int64_t second, const an_str *zone, int line) {
#define SMALL(x) ((int)an_clamp(x, -1, 100000))
  an_date d = {SMALL(year), SMALL(month), SMALL(day), SMALL(hour), SMALL(minute), SMALL(second), 0, 0};
#undef SMALL
  int64_t t = 0;
  if (!an_time_at(&d, zone, &t, line)) {
    char b[160];
    snprintf(b, sizeof b, "There is no such date: year %d, month %d, day %d, %02d:%02d:%02d", d.year, d.month, d.day, d.hour, d.minute, d.second);
    an_stop(line, b);
  }
  return t;
}

static int64_t an_start_of_day(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  d.hour = d.minute = d.second = d.ms = 0;
  if (!an_time_at(&d, zone, &t, line)) an_stop(line, AN_TIME_RANGE);
  return t;
}

static an_str *an_time_show(int64_t t, const an_str *pattern, const an_str *zone, int line) {
  an_std_error e;
  an_str *s = NULL;
  if (!an_time_format(t, an_zone(zone, t, false, line), pattern, &s, &e)) an_stop(line, e.message);
  return s;
}

// ---------- Today, names, starts and ends ----------

static int64_t an_time_put(an_date d, const an_str *zone, int line) {
  int64_t t = 0;
  if (!an_time_at(&d, zone, &t, line)) an_stop(line, AN_TIME_RANGE);
  return t;
}

// Moves a date by days, on the clock of the zone, so a day with 23 or 25 hours is also one day.
static int64_t an_zone_add_days(int64_t t, int64_t count, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line), moved;
  int64_t plain = 0;
  if (!an_time_from(&d, 0, &plain) || !an_time_add(plain, count, AN_TIME_DAY, &plain) || !an_time_parts(plain, 0, &moved)) an_stop(line, AN_TIME_RANGE);
  return an_time_put(moved, zone, line);
}
static int64_t an_zone_add_weeks(int64_t t, int64_t count, const an_str *zone, int line) { return an_zone_add_days(t, an_clamp(count, -1000000, 1000000) * 7, zone, line); }
static int64_t an_zone_add_months(int64_t t, int64_t count, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line), moved;
  int64_t plain = 0;
  if (!an_time_from(&d, 0, &plain) || !an_time_add_months(plain, count, &plain) || !an_time_parts(plain, 0, &moved)) an_stop(line, AN_TIME_RANGE);
  return an_time_put(moved, zone, line);
}
static int64_t an_zone_add_years(int64_t t, int64_t count, const an_str *zone, int line) { return an_zone_add_months(t, an_clamp(count, -20000, 20000) * 12, zone, line); }

static int64_t an_time_today(const an_str *zone, int line) { return an_start_of_day(an_time_now(), zone, line); }
static int64_t an_time_tomorrow(const an_str *zone, int line) { return an_zone_add_days(an_time_today(zone, line), 1, zone, line); }
static int64_t an_time_yesterday(const an_str *zone, int line) { return an_zone_add_days(an_time_today(zone, line), -1, zone, line); }

static int64_t an_time_start_of_week(int64_t t, const an_str *zone, int line) { // Monday
  t = an_start_of_day(t, zone, line);
  return an_zone_add_days(t, 1 - an_time_weekday(t, zone, line), zone, line);
}
static int64_t an_time_start_of_month(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  return an_time_put((an_date){.year = d.year, .month = d.month, .day = 1}, zone, line);
}
static int64_t an_time_start_of_year(int64_t t, const an_str *zone, int line) { return an_time_put((an_date){.year = an_time_in(t, zone, line).year, .month = 1, .day = 1}, zone, line); }

// The last thousandth of the day.
static int64_t an_time_end_of_day(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  d.hour = 23, d.minute = d.second = 59, d.ms = 999;
  return an_time_put(d, zone, line);
}
static int64_t an_time_end_of_week(int64_t t, const an_str *zone, int line) { return an_time_end_of_day(an_zone_add_days(an_time_start_of_week(t, zone, line), 6, zone, line), zone, line); }
static int64_t an_time_end_of_month(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  return an_time_put((an_date){d.year, d.month, an_days_in_month(d.year, d.month), 23, 59, 59, 999, 0}, zone, line);
}
static int64_t an_time_end_of_year(int64_t t, const an_str *zone, int line) { return an_time_put((an_date){an_time_in(t, zone, line).year, 12, 31, 23, 59, 59, 999, 0}, zone, line); }

static int64_t an_time_millisecond(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).ms; }
static int64_t an_time_quarter(int64_t t, const an_str *zone, int line) { return (an_time_in(t, zone, line).month + 2) / 3; }
static int64_t an_time_days_in_month(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  return an_days_in_month(d.year, d.month);
}
static int64_t an_time_day_of_year(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  return an_date_days(d.year, d.month, d.day) - an_date_days(d.year, 1, 1) + 1;
}
// The week with the first Thursday of the year is week 1, as on most calendars.
static int64_t an_time_week_of_year(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  int64_t thursday = an_date_days(d.year, d.month, d.day) + 4 - d.weekday, first = an_date_days(d.year, 1, 1), next = an_date_days(d.year + 1, 1, 1);
  if (thursday < first) first = an_date_days(d.year - 1, 1, 1);
  else if (thursday >= next) first = next;
  return (thursday - first) / 7 + 1;
}

static bool an_time_is_leap_year(int64_t t, const an_str *zone, int line) { return an_days_in_month(an_time_in(t, zone, line).year, 2) == 29; }
static bool an_time_is_weekend(int64_t t, const an_str *zone, int line) { return an_time_in(t, zone, line).weekday > 5; }
static int64_t an_time_day_number(int64_t t, const an_str *zone, int line) {
  an_date d = an_time_in(t, zone, line);
  return an_date_days(d.year, d.month, d.day);
}
static bool an_time_is_same_day(int64_t t, int64_t other, const an_str *zone, int line) { return an_time_day_number(t, zone, line) == an_time_day_number(other, zone, line); }
static bool an_time_is_today(int64_t t, const an_str *zone, int line) { return an_time_is_same_day(t, an_time_now(), zone, line); }
static bool an_time_is_tomorrow(int64_t t, const an_str *zone, int line) { return an_time_day_number(t, zone, line) == an_time_day_number(an_time_now(), zone, line) + 1; }
static bool an_time_is_yesterday(int64_t t, const an_str *zone, int line) { return an_time_day_number(t, zone, line) == an_time_day_number(an_time_now(), zone, line) - 1; }
static bool an_time_is_past(int64_t t) { return t < an_time_now(); }
static bool an_time_is_future(int64_t t) { return t > an_time_now(); }

// Whole months between two dates: from 31 January to 28 February it is one, because addMonths(1) gives that day.
static int64_t an_time_months_until(int64_t t, int64_t other, const an_str *zone, int line) {
  if (other < t) return -an_time_months_until(other, t, zone, line);
  an_date a = an_time_in(t, zone, line), b = an_time_in(other, zone, line);
  int64_t months = (b.year - a.year) * 12 + b.month - a.month;
  return months > 0 && an_zone_add_months(t, months, zone, line) > other ? months - 1 : months;
}
static int64_t an_time_years_until(int64_t t, int64_t other, const an_str *zone, int line) { return an_time_months_until(t, other, zone, line) / 12; }

static an_str *an_time_words(int64_t t, const char *pattern, const an_str *zone, int line) {
  an_str *p = an_from_c(pattern), *s = an_time_show(t, p, zone, line);
  an_release(p);
  return s;
}
static an_str *an_time_text_day_name(int64_t t, const an_str *zone, int line) { return an_time_words(t, "EEEE", zone, line); }
static an_str *an_time_text_short_day(int64_t t, const an_str *zone, int line) { return an_time_words(t, "EEE", zone, line); }
static an_str *an_time_text_month_name(int64_t t, const an_str *zone, int line) { return an_time_words(t, "MMMM", zone, line); }
static an_str *an_time_text_short_month(int64_t t, const an_str *zone, int line) { return an_time_words(t, "MMM", zone, line); }
static an_str *an_time_text_date(int64_t t, const an_str *zone, int line) { return an_time_words(t, "d MMM yyyy", zone, line); }
static an_str *an_time_text_clock(int64_t t, const an_str *zone, int line) { return an_time_words(t, "HH:mm", zone, line); }

// "just now", "5 minutes ago", "in 3 days"
static an_str *an_time_ago(int64_t t) {
  static const struct { int64_t seconds; const char *name; } units[] = {{31536000, "year"}, {2592000, "month"}, {86400, "day"}, {3600, "hour"}, {60, "minute"}};
  int64_t from = an_time_now() - t, seconds = (from < 0 ? -from : from) / 1000;
  char b[60];
  for (int i = 0; i < 5; i++) {
    int64_t n = seconds / units[i].seconds;
    if (!n) continue;
    snprintf(b, sizeof b, "%s%lld %s%s%s", from < 0 ? "in " : "", (long long)n, units[i].name, n == 1 ? "" : "s", from < 0 ? "" : " ago");
    return an_from_c(b);
  }
  return an_from_c("just now");
}

// start with { day: 1, hour: 9 }. Without a day, 31 January with { month: 2 } is the last day of February.
static int64_t an_time_with(int64_t t, int64_t year, int64_t month, int64_t day, int64_t hour, int64_t minute, int64_t second, const an_str *zone, int line) {
#define GIVEN(x) ((x) != 9007199254740991)
  an_date d = an_time_in(t, zone, line);
  if (GIVEN(year)) d.year = (int)an_clamp(year, -1, 100000);
  if (GIVEN(month)) d.month = (int)an_clamp(month, -1, 100000);
  int most = d.month >= 1 && d.month <= 12 ? an_days_in_month(d.year, d.month) : 31;
  if (!GIVEN(day) && d.day > most) d.day = most;
  int ms = GIVEN(second) ? 0 : d.ms;
  int64_t made = an_time_of(d.year, d.month, GIVEN(day) ? day : d.day, GIVEN(hour) ? hour : d.hour, GIVEN(minute) ? minute : d.minute, GIVEN(second) ? second : d.second, zone, line);
#undef GIVEN
  return made + ms;
}

// ---------- Reading dates ----------

static bool an_time_word(const char **p, const char *end, const char *const *words, int count, bool is_short, int *out) {
  for (int i = 0; i < count; i++) {
    size_t len = is_short ? 3 : strlen(words[i]);
    if ((size_t)(end - *p) < len || _strnicmp(*p, words[i], len)) continue;
    *p += len;
    *out = i + 1;
    return true;
  }
  return false;
}

// Reads 1 or 2 digits, or exactly `count` when it is more than 1.
static bool an_time_number(const char **p, const char *end, int count, int *out) {
  if (count > 1) return an_time_digits(p, end, count, out);
  if (!an_time_digits(p, end, 1, out)) return false;
  if (*p < end && **p >= '0' && **p <= '9') *out = *out * 10 + (*(*p)++ - '0');
  return true;
}

// Reads a date in the same patterns that an_time_format writes. `bad` is set when the pattern itself is wrong.
static bool an_time_match(const an_str *text, const an_str *pattern, an_date *d, bool *bad) {
  static const char *const months[] = {"January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December"};
  static const char *const days[] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
  static const char *const halves[] = {"AM", "PM"};
  const char *p = text->data, *end = p + text->len;
  int half = 0, twelve = 0, weekday;
  *d = (an_date){.day = 1, .month = 1};
  for (int64_t i = 0; i < pattern->len;) {
    char c = pattern->data[i];
    int64_t n = 1;
    if (c == '\'') {
      const char *start = pattern->data + i + 1, *close = memchr(start, '\'', (size_t)(pattern->len - i - 1));
      if (!close) return !(*bad = true);
      int64_t len = close == start ? 1 : close - start;
      if (end - p < len || memcmp(p, close == start ? "'" : start, (size_t)len)) return false;
      p += len;
      i += close - start + 2;
      continue;
    }
    if (!((c | 32) >= 'a' && (c | 32) <= 'z')) {
      if (p == end || *p++ != c) return false;
      i++;
      continue;
    }
    while (i + n < pattern->len && pattern->data[i + n] == c) n++;
    bool ok;
    int digits = n > 2 ? 4 : (int)n;
    if (c == 'y' && n == 4) ok = an_time_number(&p, end, 4, &d->year);
    else if (c == 'M' && n <= 2) ok = an_time_number(&p, end, digits, &d->month);
    else if (c == 'M' && n <= 4) ok = an_time_word(&p, end, months, 12, n == 3, &d->month);
    else if (c == 'd' && n <= 2) ok = an_time_number(&p, end, digits, &d->day);
    else if (c == 'E' && (n == 3 || n == 4)) ok = an_time_word(&p, end, days, 7, n == 3, &weekday);
    else if (c == 'H' && n <= 2) ok = an_time_number(&p, end, digits, &d->hour);
    else if (c == 'h' && n <= 2) ok = an_time_number(&p, end, digits, &twelve) && twelve >= 1 && twelve <= 12;
    else if (c == 'm' && n == 2) ok = an_time_number(&p, end, 2, &d->minute);
    else if (c == 's' && n == 2) ok = an_time_number(&p, end, 2, &d->second);
    else if (c == 'S' && n == 3) ok = an_time_digits(&p, end, 3, &d->ms);
    else if (c == 'a' && n == 1) ok = an_time_word(&p, end, halves, 2, false, &half);
    else return !(*bad = true);
    if (!ok) return false;
    i += n;
  }
  if (twelve) d->hour = twelve % 12 + (half == 2 ? 12 : 0);
  return p == end;
}

// Without a pattern it reads 2026-12-31 and 2026-12-31T09:30:00Z.
static int64_t an_time_parse(const an_str *text, const an_str *pattern, const an_str *zone, int line) {
  an_date d;
  int64_t t = 0;
  bool bad = false, ok;
  static an_str plain = {-1, 10, "yyyy-MM-dd"};
  if (!pattern->len && text->len != 10) ok = an_time_read(text->data, text->len, &t);
  else ok = an_time_match(text, pattern->len ? pattern : &plain, &d, &bad) && an_time_at(&d, zone, &t, line);
  an_std_error e;
  if (bad) {
    an_std_fail(&e, AN_STD_BAD_INPUT, "The date pattern `%` is not correct. Example: dd MMM yyyy, HH:mm", pattern);
    an_stop(line, e.message);
  }
  if (ok) return t;
  an_std_fail(&e, AN_STD_BAD_INPUT, pattern->len ? "\"%\" is not a date in this pattern" : "\"%\" is not a date such as 2026-12-31 or 2026-12-31T09:30:00Z", text);
  an_std_failed(&e, line);
  return 0;
}
static an_maybe_time an_to_time(const an_str *s) {
  static an_str empty = {-1, 0}, utc = {-1, 3, "utc"};
  an_str *t = an_trim(s);
  int64_t n = an_time_parse(t, &empty, &utc, 0);
  return an_parsed(t) ? (an_maybe_time){true, n} : (an_maybe_time){0};
}

// ---------- Random: always from the safe source of Windows ----------

#ifdef AN_SAMPLES
static bool an_samples_same; // see samples.h
static void an_samples_fill(void *out, size_t len);
#endif

static void an_random_need(void *out, size_t len) {
#ifdef AN_FAKES
  for (size_t i = 0; an_fake_seed && i < len; i++) {
    uint64_t v = an_fake_seed += 0x9E3779B97F4A7C15;
    v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9;
    ((unsigned char *)out)[i] = (unsigned char)((v ^ (v >> 27)) * 0x94D049BB133111EB >> 40);
  }
  if (an_fake_seed) return;
#endif
#ifdef AN_SAMPLES
  if (an_samples_same) return an_samples_fill(out, len);
#endif
  static unsigned char ready[512];
  static size_t left;
  if (len > left) {
    if (!an_random(ready, sizeof ready)) an_stop(0, "The computer gave no random numbers");
    left = sizeof ready;
  }
  left -= len;
  memcpy(out, ready + left, len);
  an_wipe(ready + left, len); // used once
}

// 0 to most, each as likely as the others.
static uint64_t an_random_to(uint64_t most) {
  uint64_t mask = most ? ~(uint64_t)0 >> __builtin_clzll(most) : 0, n;
  do {
    an_random_need(&n, sizeof n);
    n &= mask;
  } while (n > most);
  return n;
}

static int64_t an_random_int(int64_t from, int64_t to, int line) {
  if (from > to) an_stop(line, "The first number of random.int must not be more than the second");
  return (int64_t)((uint64_t)from + an_random_to((uint64_t)to - (uint64_t)from));
}
static double an_random_float(void) { return (double)an_random_to(((uint64_t)1 << 53) - 1) / 9007199254740992.0; }

// Letters and digits, for codes and links. 22 of them are as hard to guess as a uuid.
static an_str *an_random_text(int64_t length, int line) {
  static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789";
  if (length < 1 || length > 100000) an_stop(line, "The length of random.text must be from 1 to 100000");
  an_str *s = an_new_text(length);
  for (int64_t i = 0; i < length; i++) {
    unsigned char c;
    do an_random_need(&c, 1); while (c >= 248); // so that every letter is as likely
    s->data[i] = letters[c % 62];
  }
  return s;
}

static an_str *an_random_uuid(void) {
  unsigned char b[16];
  char text[37], *p = text;
  an_random_need(b, sizeof b);
  b[6] = (b[6] & 15) | 64;
  b[8] = (b[8] & 63) | 128;
  for (int i = 0; i < 16; i++) p += sprintf(p, i == 4 || i == 6 || i == 8 || i == 10 ? "-%02x" : "%02x", b[i]);
  return an_from_c(text);
}

static const void *an_random_pick(const an_list *l) { return l->len ? an_item_at(l, (int64_t)an_random_to((uint64_t)l->len - 1)) : NULL; }

static an_list *an_random_shuffle(const an_list *l) {
  size_t size = l->head.type->item->size;
  an_list *r = an_list_of(l->head.type, l->len, l->data);
  an_visit(&r->head, an_keep_part);
  for (int64_t i = r->len - 1; i > 0; i--) {
    char *a = r->data + (size_t)i * size, *b = r->data + (size_t)an_random_to((uint64_t)i) * size, swap[32];
    memcpy(swap, a, size), memmove(a, b, size), memcpy(b, swap, size);
  }
  return r;
}

// ---------- Hashes ----------

static an_str *an_hash_text(bool ok, const unsigned char hash[AN_HASH]) {
  static const char hex[] = "0123456789abcdef";
  if (!ok) an_stop(0, "This text is too long to make a hash of it");
  an_str *s = an_new_text(AN_HASH * 2);
  for (int i = 0; i < AN_HASH; i++) s->data[i * 2] = hex[hash[i] >> 4], s->data[i * 2 + 1] = hex[hash[i] & 15];
  return s;
}
static an_str *an_hash_sha256(const an_str *s) {
  unsigned char hash[AN_HASH];
  bool ok = an_sha256(s->data, (size_t)s->len, hash);
  return an_hash_text(ok, hash);
}
static an_str *an_hash_hmac(const an_str *s, const an_str *key) {
  unsigned char hash[AN_HASH];
  bool ok = an_hmac(key->data, (size_t)key->len, s->data, (size_t)s->len, hash);
  return an_hash_text(ok, hash);
}
static an_str *an_hash_raw(bool ok, const unsigned char hash[AN_HASH]) {
  if (!ok) an_stop(0, "Windows gives no hashes");
  an_str *s = an_new_text(AN_HASH);
  memcpy(s->data, hash, AN_HASH);
  return s;
}
static an_str *an_hash_sha256_bytes(const an_str *data) {
  unsigned char hash[AN_HASH];
  bool ok = an_sha256(data->data, (size_t)data->len, hash);
  return an_hash_raw(ok, hash);
}
static an_str *an_hash_hmac_bytes(const an_str *data, const an_str *key) {
  unsigned char hash[AN_HASH];
  bool ok = an_hmac(key->data, (size_t)key->len, data->data, (size_t)data->len, hash);
  return an_hash_raw(ok, hash);
}
#include "rsa.h"
// `==` stops at the first difference, and from that time someone could find a secret step by step.
static bool an_hash_same(const an_str *a, const an_str *b) { return a->len == b->len && an_same_secret(a->data, b->data, (size_t)a->len); }

// ---------- Log ----------

static const char *(*an_log_request)(void); // the web server can give the id of the visit

static void an_log_write(int level, const an_str *text, int count, const char *const *names, an_str *const *values) {
  an_log_field *fields = an_get((size_t)count * sizeof *fields);
  for (int i = 0; i < count; i++) fields[i] = (an_log_field){names[i], values[i]->data, values[i]->len};
  an_log((an_log_level)level, an_log_request ? an_log_request() : NULL, text->data, text->len, count, fields);
  free(fields);
}

#pragma GCC diagnostic pop
#endif
