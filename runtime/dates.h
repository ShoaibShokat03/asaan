// Dates and times, as plain numbers.
#ifndef AN_DATES_H
#define AN_DATES_H
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

// ---------- Time: milliseconds since the start of 1970, UTC ----------

#define AN_TIME_FIRST (-62135596800000) // the year 1
#define AN_TIME_LAST 253402300799999    // the end of the year 9999
#define AN_TIME_DAY 86400000

typedef struct { int year, month, day, hour, minute, second, ms, weekday; } an_date; // weekday: 1 is Monday

static bool an_time_ok(int64_t t) { return t >= AN_TIME_FIRST && t <= AN_TIME_LAST; }

static int an_days_in_month(int year, int month) {
  static const char days[] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
  return days[month - 1] + (month == 2 && year % 4 == 0 && (year % 100 != 0 || year % 400 == 0));
}

// Days from the first day of the year 1. Months are counted from March, so that the leap day comes last.
static int64_t an_date_days(int year, int month, int day) {
  int64_t y = year - (month < 3), m = (month + 9) % 12;
  return y * 365 + y / 4 - y / 100 + y / 400 + (m * 153 + 2) / 5 + day - 1 - 306;
}

// `offset`: minutes that the place is ahead of UTC, such as 300 for Pakistan. False when out of range.
static bool an_time_parts(int64_t t, int offset, an_date *d) {
  if (offset < -840 || offset > 840 || !an_time_ok(t) || !an_time_ok(t + (int64_t)offset * 60000)) return false;
  int64_t from_first = t + (int64_t)offset * 60000 - AN_TIME_FIRST, days = from_first / AN_TIME_DAY;
  int rest = (int)(from_first % AN_TIME_DAY);
  int year = (int)(days / 366) + 1, month = 1; // never too late, and then at most some years too early
  while (year < 9999 && an_date_days(year + 1, 1, 1) <= days) year++;
  while (month < 12 && an_date_days(year, month + 1, 1) <= days) month++;
  *d = (an_date){year, month, (int)(days - an_date_days(year, month, 1)) + 1, rest / 3600000, rest / 60000 % 60, rest / 1000 % 60, rest % 1000, (int)(days % 7) + 1};
  return true;
}

// `weekday` is not used. False when it is not a real date, such as 30 February.
static bool an_time_from(const an_date *d, int offset, int64_t *out) {
  if (d->year < 1 || d->year > 9999 || d->month < 1 || d->month > 12 || d->day < 1 || d->day > an_days_in_month(d->year, d->month)) return false;
  if (d->hour < 0 || d->hour > 23 || d->minute < 0 || d->minute > 59 || d->second < 0 || d->second > 59 || d->ms < 0 || d->ms > 999 || offset < -840 || offset > 840) return false;
  int64_t t = AN_TIME_FIRST + an_date_days(d->year, d->month, d->day) * AN_TIME_DAY + d->hour * 3600000 + d->minute * 60000 + d->second * 1000 + d->ms - (int64_t)offset * 60000;
  if (!an_time_ok(t)) return false;
  *out = t;
  return true;
}

static bool an_time_add(int64_t t, int64_t count, int64_t unit, int64_t *out) { // unit: AN_TIME_DAY, 3600000 and so on
  int64_t step, sum;
  if (__builtin_mul_overflow(count, unit, &step) || __builtin_add_overflow(t, step, &sum) || !an_time_ok(sum)) return false;
  *out = sum;
  return true;
}

// 31 January plus one month is the last day of February.
static bool an_time_add_months(int64_t t, int64_t count, int64_t *out) {
  an_date d;
  if (count < -120000 || count > 120000 || !an_time_parts(t, 0, &d)) return false;
  int64_t months = d.year * 12 + d.month - 1 + count;
  if (months < 12 || months >= 120000) return false;
  d.year = (int)(months / 12);
  d.month = (int)(months % 12) + 1;
  int most = an_days_in_month(d.year, d.month);
  if (d.day > most) d.day = most;
  return an_time_from(&d, 0, out);
}

#define AN_TIME_TEXT 32
// Such as 2026-12-23T09:30:00.000Z. Always the same length, so it can be sorted as text.
static void an_time_write(int64_t t, char out[AN_TIME_TEXT]) {
  an_date d = {0};
  if (!an_time_parts(t, 0, &d)) d = (an_date){.year = 1, .month = 1, .day = 1};
  // The & tell gcc how long the text can get.
  snprintf(out, AN_TIME_TEXT, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", d.year & 16383, d.month & 15, d.day & 31, d.hour & 31, d.minute & 63, d.second & 63, d.ms & 1023);
}

static bool an_time_digits(const char **p, const char *end, int count, int *out) {
  if (end - *p < count) return false;
  for (*out = 0; count; count--, ++*p) {
    if (**p < '0' || **p > '9') return false;
    *out = *out * 10 + (**p - '0');
  }
  return true;
}

// Reads 2026-12-23, or a date with a time and its zone: 2026-12-23T14:30+05:00 or ...T09:30:00.000Z.
// A date alone is its start in UTC. A time without a zone could mean many moments, so it is refused.
static bool an_time_read(const char *text, int64_t len, int64_t *out) {
  const char *p = text, *end = text + len;
  an_date d = {0};
  int offset = 0;
  if (!an_time_digits(&p, end, 4, &d.year) || p == end || *p++ != '-' || !an_time_digits(&p, end, 2, &d.month) || p == end || *p++ != '-' || !an_time_digits(&p, end, 2, &d.day)) return false;
  if (p == end) return an_time_from(&d, 0, out);
  if (*p != 'T' && *p != ' ') return false;
  p++;
  if (!an_time_digits(&p, end, 2, &d.hour) || p == end || *p++ != ':' || !an_time_digits(&p, end, 2, &d.minute) || p == end) return false;
  if (*p == ':') {
    p++;
    if (!an_time_digits(&p, end, 2, &d.second)) return false;
    if (p < end && *p == '.') {
      int digits = 0;
      for (p++; p < end && *p >= '0' && *p <= '9'; p++, digits++) if (digits < 3) d.ms = d.ms * 10 + (*p - '0');
      if (!digits || digits > 9) return false;
      for (; digits < 3; digits++) d.ms *= 10;
    }
  }
  if (p == end) return false;
  char zone = *p++;
  if (zone == '+' || zone == '-') {
    int hours, minutes;
    if (!an_time_digits(&p, end, 2, &hours) || p == end || *p++ != ':' || !an_time_digits(&p, end, 2, &minutes) || minutes > 59 || hours > 14) return false;
    offset = (hours * 60 + minutes) * (zone == '-' ? -1 : 1);
  } else if (zone != 'Z') return false;
  return p == end && an_time_from(&d, offset, out);
}

#pragma GCC diagnostic pop
#endif
