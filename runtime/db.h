// The database layer. It is the same for SQLite, MySQL and PostgreSQL.
// One connection may be used by one thread at a time.
// Commands can run on a worker thread. So the drivers never touch counted texts of the program:
// they make their own with an_db_own, and the reading functions at the end copy them.
#ifndef AN_DB_H
#define AN_DB_H
#include "runtime.h"
#include <math.h>
#include <stdarg.h>
#include <stddef.h>

#if defined(_WIN32) && !defined(_WIN64)
#error "The database layer works only on 64-bit Windows for now"
#endif

#define AN_DB_MAX_SQL (1 << 20)      // longest command, in bytes
#define AN_DB_MAX_VALUES 30000       // most values in one command
#define AN_DB_MAX_VALUE (256 << 20)  // biggest text or bytes value
#define AN_DB_MAX_FIELDS 500         // most fields in one table
#ifndef AN_DB_MAX_ROWS
#define AN_DB_MAX_ROWS 1000000       // most rows in one result
#endif
#ifndef AN_DB_MAX_RESULT
#define AN_DB_MAX_RESULT (512 << 20) // most memory for one result
#endif

typedef enum { AN_DB_SQLITE, AN_DB_MYSQL, AN_DB_POSTGRES } an_db_kind;
static const char *const an_db_names[] = {"SQLite", "MySQL", "PostgreSQL"};

// ---------- Errors ----------

typedef enum {
  AN_DB_OK,
  AN_DB_UNIQUE,    // the value is already used
  AN_DB_REFERENCE, // points to a row that is missing, or removes one still in use
  AN_DB_REQUIRED,  // a value is missing
  AN_DB_REFUSED,   // too long, or not allowed by the table
  AN_DB_BUSY,      // someone else is changing the same data; trying again can work
  AN_DB_LOST,      // no connection
  AN_DB_BAD_USE,   // a mistake in the program or in the settings
  AN_DB_FAILED     // anything else
} an_db_problem;

// Must start as {0}. Free it with an_db_error_free.
typedef struct {
  an_db_problem kind;
  an_str *message;
} an_db_error;

static _Atomic int64_t an_live_dbs, an_live_statements, an_live_owned; // the tests check these

// Text that belongs to the database layer. It is safe on every thread, and is not counted.
static an_str *an_db_own(const char *data, int64_t len) {
  an_str *s = malloc(sizeof(an_str) + (size_t)len);
  if (!s) an_stop(0, "The computer is out of memory");
  s->count = -1;
  s->len = len;
  if (data && len) memcpy(s->data, data, (size_t)len);
  an_live_owned++;
  return s;
}
static void an_db_disown(an_str *s) { if (s) free(s), an_live_owned--; }

static void an_db_error_free(an_db_error *e) {
  an_db_disown(e->message);
  *e = (an_db_error){0};
}

static bool an_db_utf8(const char *text, int64_t len) {
  const unsigned char *p = (const unsigned char *)text, *end = p + len;
  while (p < end) {
    if (*p < 0x80) { p++; continue; }
    int more = *p >= 0xC2 && *p < 0xE0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : *p >= 0xF0 && *p < 0xF5 ? 3 : 0;
    if (!more || end - p <= more) return false;
    if ((*p == 0xE0 && p[1] < 0xA0) || (*p == 0xED && p[1] > 0x9F) || (*p == 0xF0 && p[1] < 0x90) || (*p == 0xF4 && p[1] > 0x8F)) return false;
    for (int i = 1; i <= more; i++)
      if ((p[i] & 0xC0) != 0x80) return false;
    p += more + 1;
  }
  return true;
}

// Always returns false, so a function can end with `return an_db_fail(...)`.
static __attribute__((format(gnu_printf, 3, 4))) bool an_db_fail(an_db_error *e, an_db_problem kind, const char *format, ...) {
  char b[1024];
  va_list args;
  va_start(args, format);
  int n = __mingw_vsnprintf(b, sizeof b, format, args);
  va_end(args);
  if (n < 0) n = 0, b[0] = 0;
  if (n >= (int)sizeof b) n = (int)sizeof b - 1;
  // A long message can be cut in the middle of a letter.
  for (int cut = 0; cut < 4 && n && !an_db_utf8(b, n); cut++) b[--n] = 0;
  for (int i = 0; i < n; i++)
    if ((unsigned char)b[i] < 32 || (unsigned char)b[i] == 127) b[i] = ' ';
  if (!an_db_utf8(b, n))
    for (int i = 0; i < n; i++) if ((unsigned char)b[i] > 127) b[i] = '?';
  an_db_error_free(e);
  e->kind = kind;
  e->message = an_db_own(b, n);
  return false;
}

// The same words for each database. The databases' own messages can contain private values.
static bool an_db_fail_known(an_db_error *e, an_db_problem kind) {
  const char *m = kind == AN_DB_UNIQUE ? "This value already exists, and it must be unique"
    : kind == AN_DB_REFERENCE ? "This row points to a row that does not exist, or other rows still point to it"
    : kind == AN_DB_REQUIRED ? "A required value is missing"
    : kind == AN_DB_REFUSED ? "A value is too long, or the table does not allow it"
    : kind == AN_DB_BUSY ? "The database is busy with another change. Try again"
    : "The connection to the database was lost";
  return an_db_fail(e, kind, "%s", m);
}

// ---------- Values ----------

typedef enum { AN_DB_NULL, AN_DB_BOOL, AN_DB_INT, AN_DB_FLOAT, AN_DB_DECIMAL, AN_DB_TEXT, AN_DB_BYTES } an_db_type;
static const char *const an_db_type_names[] = {"null", "bool", "int", "float", "decimal", "string", "bytes"};

typedef struct {
  an_db_type type;
  union { bool b; int64_t i; double f; an_dec d; an_str *s; };
} an_db_value;

// These do not keep text. The caller keeps it until the command has finished.
static inline an_db_value an_db_null(void) { return (an_db_value){.type = AN_DB_NULL}; }
static inline an_db_value an_db_bool(bool b) { return (an_db_value){.type = AN_DB_BOOL, .b = b}; }
static inline an_db_value an_db_int(int64_t i) { return (an_db_value){.type = AN_DB_INT, .i = i}; }
static inline an_db_value an_db_float(double f) { return (an_db_value){.type = AN_DB_FLOAT, .f = f}; }
static inline an_db_value an_db_decimal(an_dec d) { return (an_db_value){.type = AN_DB_DECIMAL, .d = d}; }
static inline an_db_value an_db_text(an_str *s) { return (an_db_value){.type = AN_DB_TEXT, .s = s}; }
static inline an_db_value an_db_bytes(an_str *s) { return (an_db_value){.type = AN_DB_BYTES, .s = s}; }

static bool an_db_has_text(const an_db_value *v) { return v->type == AN_DB_TEXT || v->type == AN_DB_BYTES; }
static void an_db_value_free(an_db_value *v) { if (an_db_has_text(v)) an_db_disown(v->s); v->type = AN_DB_NULL; } // of a result

static an_str *an_db_copy(const char *data, int64_t len) {
  an_str *s = an_new_text(len);
  if (len) memcpy(s->data, data, (size_t)len);
  return s;
}

// Reads text such as -12.50. With `round`, extra digits are rounded; without it they are refused.
static bool an_db_parse_dec(const char *p, int64_t len, bool round, an_dec *out) {
  const char *end = p + len;
  bool minus = false, point = false, any = false, rest = false;
  int after = 0, next = 0;
  an_big n = 0;
  if (p < end && (*p == '-' || *p == '+')) minus = *p++ == '-';
  for (; p < end; p++) {
    if (*p == '.' && !point) { point = true; continue; }
    if (*p < '0' || *p > '9') return false;
    int digit = *p - '0';
    any = true;
    if (point && after >= 12) {
      if (after++ == 12) next = digit;
      else rest |= digit != 0;
      if (after > 1000) after = 1000;
      if (digit && !round) return false;
      continue;
    }
    after += point;
    if (__builtin_mul_overflow(n, (an_big)10, &n) || __builtin_add_overflow(n, (an_big)digit, &n)) return false;
  }
  if (!any) return false;
  for (; after < 12; after++)
    if (__builtin_mul_overflow(n, (an_big)10, &n)) return false;
  if (next > 5 || (next == 5 && (rest || (n & 1)))) n++;
  if (n >> 127) return false;
  *out = minus ? -(an_dec)n : (an_dec)n;
  return true;
}

// The same as an_text_dec, for the drivers.
static an_str *an_db_dec_text(an_dec d) {
  char b[48], *p = b + sizeof b;
  an_big size = d < 0 ? -(an_big)d : (an_big)d;
  uint64_t after = (uint64_t)(size % AN_ONE);
  size /= AN_ONE;
  int digits = 12;
  for (; after && after % 10 == 0; after /= 10) digits--;
  if (after) {
    for (; digits; digits--, after /= 10) *--p = (char)('0' + after % 10);
    *--p = '.';
  }
  do *--p = (char)('0' + (int)(size % 10)); while (size /= 10);
  if (d < 0) *--p = '-';
  return an_db_own(p, b + sizeof b - p);
}

static bool an_db_check_value(const an_db_value *v, an_db_error *e) {
  if (v->type == AN_DB_FLOAT && !isfinite(v->f)) return an_db_fail(e, AN_DB_BAD_USE, "This number is not a normal number, so it cannot be saved");
  if (!an_db_has_text(v)) return true;
  if (v->s->len > AN_DB_MAX_VALUE) return an_db_fail(e, AN_DB_REFUSED, "A value is too big. The limit is %d MB", AN_DB_MAX_VALUE >> 20);
  if (v->type == AN_DB_BYTES) return true;
  // PostgreSQL cannot store these, so all three refuse them.
  if (memchr(v->s->data, 0, (size_t)v->s->len)) return an_db_fail(e, AN_DB_REFUSED, "Text with a zero character cannot be saved. Use `bytes`");
  if (!an_db_utf8(v->s->data, v->s->len)) return an_db_fail(e, AN_DB_REFUSED, "This text is not valid UTF-8. Use `bytes`");
  return true;
}

// ---------- Results ----------

typedef struct {
  int columns;
  int64_t count;      // rows
  an_str **names;
  an_db_value *cells; // row 0, then row 1, and so on
  int64_t used, room, bytes, max_rows;
} an_db_rows;

static void an_db_rows_free(an_db_rows *r) {
  for (int64_t i = 0; i < r->used; i++) an_db_value_free(&r->cells[i]);
  for (int i = 0; i < r->columns; i++) an_db_disown(r->names[i]);
  free(r->cells);
  free(r->names);
  *r = (an_db_rows){0};
}

static void *an_db_zeroed(int64_t count, size_t size) {
  void *p = calloc(count > 0 ? (size_t)count : 1, size);
  if (!p) an_stop(0, "The computer is out of memory");
  return p;
}

static void an_db_set_columns(an_db_rows *r, int columns) {
  r->names = an_db_zeroed(columns, sizeof *r->names);
  r->columns = columns;
}

static void an_db_set_name(an_db_rows *r, int i, const char *name) { r->names[i] = an_db_own(name ? name : "", name ? (int64_t)strlen(name) : 0); }

static bool an_db_new_row(an_db_rows *r, an_db_error *e) {
  if (r->count >= r->max_rows) {
    if (r->max_rows == 1) return an_db_fail(e, AN_DB_BAD_USE, "This command found more than one row. Use `db.all`, or add `limit 1`");
    return an_db_fail(e, AN_DB_BAD_USE, "This command found more than %lld rows. Add a `limit`", (long long)r->max_rows);
  }
  r->count++;
  return true;
}

// Is there space for a value of this many bytes? Asked before the memory is taken.
static bool an_db_fits(an_db_rows *r, int64_t len, an_db_error *e) {
  r->bytes += (int64_t)sizeof(an_db_value) + len;
  if (r->bytes <= AN_DB_MAX_RESULT) return true;
  return an_db_fail(e, AN_DB_BAD_USE, "The result is bigger than %d MB. Ask for fewer rows", AN_DB_MAX_RESULT >> 20);
}

// Takes over the value's text.
static void an_db_add(an_db_rows *r, an_db_value v) {
  if (r->used == r->room) {
    r->room = r->room ? r->room * 2 : 16;
    r->cells = realloc(r->cells, (size_t)r->room * sizeof *r->cells);
    if (!r->cells) an_stop(0, "The computer is out of memory");
  }
  r->cells[r->used++] = v;
}

// The position of a column, or -1.
static int an_db_column(const an_db_rows *r, const char *name) {
  size_t len = strlen(name);
  for (int i = 0; i < r->columns; i++)
    if ((size_t)r->names[i]->len == len && !memcmp(r->names[i]->data, name, len)) return i;
  return -1;
}

static const an_db_value *an_db_cell(const an_db_rows *r, int64_t row, int column, an_db_error *e) {
  if (row < 0 || row >= r->count) { an_db_fail(e, AN_DB_BAD_USE, "Row %lld does not exist. The result has %lld", (long long)row, (long long)r->count); return NULL; }
  if (column < 0 || column >= r->columns) { an_db_fail(e, AN_DB_BAD_USE, "The result does not have this column. Add it to the `select`"); return NULL; }
  return &r->cells[row * r->columns + column];
}

static bool an_db_is_null(const an_db_rows *r, int64_t row, int column) {
  return row >= 0 && row < r->count && column >= 0 && column < r->columns && r->cells[row * r->columns + column].type == AN_DB_NULL;
}

static bool an_db_wrong(const an_db_rows *r, int column, const an_db_value *v, const char *wanted, an_db_error *e) {
  const an_str *name = r->names[column];
  int len = name->len > 100 ? 100 : (int)name->len;
  if (v->type == AN_DB_FLOAT && !strcmp(wanted, "decimal"))
    return an_db_fail(e, AN_DB_BAD_USE, "Column `%.*s` was calculated as a float, so it is not an exact decimal. Add the decimals up in the program", len, name->data);
  return an_db_fail(e, AN_DB_BAD_USE, "Column `%.*s` is %s, but the program needs %s", len, name->data, v->type == AN_DB_NULL ? "null" : an_db_type_names[v->type], wanted);
}

static bool an_db_read_bool(const an_db_rows *r, int64_t row, int column, bool *out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type == AN_DB_BOOL) *out = v->b;
  else if (v->type == AN_DB_INT && (v->i == 0 || v->i == 1)) *out = v->i;
  else return an_db_wrong(r, column, v, "bool", e);
  return true;
}

static bool an_db_read_int(const an_db_rows *r, int64_t row, int column, int64_t *out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type == AN_DB_INT) { *out = v->i; return true; }
  // MySQL and PostgreSQL give sum(int) as a decimal.
  if (v->type == AN_DB_DECIMAL && v->d % AN_ONE == 0 && v->d / AN_ONE >= INT64_MIN && v->d / AN_ONE <= INT64_MAX) {
    *out = (int64_t)(v->d / AN_ONE);
    return true;
  }
  return an_db_wrong(r, column, v, "int", e);
}

static bool an_db_read_float(const an_db_rows *r, int64_t row, int column, double *out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type == AN_DB_FLOAT && isfinite(v->f)) *out = v->f;
  else if (v->type == AN_DB_INT) *out = (double)v->i;
  else if (v->type == AN_DB_DECIMAL) *out = an_dec_to_float(v->d, 0);
  else return an_db_wrong(r, column, v, "float", e);
  return true;
}

static bool an_db_read_decimal(const an_db_rows *r, int64_t row, int column, an_dec *out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type == AN_DB_DECIMAL) *out = v->d;
  else if (v->type == AN_DB_INT) *out = (an_dec)v->i * AN_ONE;
  else if (v->type != AN_DB_TEXT || !an_db_parse_dec(v->s->data, v->s->len, false, out)) return an_db_wrong(r, column, v, "decimal", e);
  return true;
}

// The caller gets its own share of the text, and must release it.
static bool an_db_read_text(const an_db_rows *r, int64_t row, int column, an_str **out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type != AN_DB_TEXT) return an_db_wrong(r, column, v, "string", e);
  if (!an_db_utf8(v->s->data, v->s->len)) return an_db_fail(e, AN_DB_FAILED, "The database has text here that is not valid UTF-8");
  *out = an_db_copy(v->s->data, v->s->len);
  return true;
}

static bool an_db_read_bytes(const an_db_rows *r, int64_t row, int column, an_str **out, an_db_error *e) {
  const an_db_value *v = an_db_cell(r, row, column, e);
  if (!v) return false;
  if (v->type != AN_DB_BYTES) return an_db_wrong(r, column, v, "bytes", e);
  *out = an_db_copy(v->s->data, v->s->len);
  return true;
}

// ---------- Building SQL ----------

typedef struct { char *data; size_t len, room; } an_db_buf;

static void an_db_put(an_db_buf *b, const char *data, size_t len) {
  if (len > (size_t)INT32_MAX || b->len > (size_t)INT32_MAX) an_stop(0, "This text is too long");
  if (b->len + len > b->room) {
    b->room = (b->len + len) * 2 + 64;
    b->data = realloc(b->data, b->room);
    if (!b->data) an_stop(0, "The computer is out of memory");
  }
  if (len) memcpy(b->data + b->len, data, len); // of nothing, `data` can be NULL
  b->len += len;
}
static void an_db_puts(an_db_buf *b, const char *s) { an_db_put(b, s, strlen(s)); }
static void an_db_put_int(an_db_buf *b, int64_t n) {
  char t[24];
  snprintf(t, sizeof t, "%lld", (long long)n);
  an_db_puts(b, t);
}

// The text also gets a zero after its end, because the C libraries need it.
static an_str *an_db_finish(an_db_buf *b) {
  an_db_put(b, "", 1);
  an_str *s = an_db_copy(b->data, (int64_t)b->len);
  s->len--;
  free(b->data);
  *b = (an_db_buf){0};
  return s;
}

// A command: pieces of SQL written in the program, with a value between each two.
// sql"select * from users where email = {email}" has 2 pieces and 1 value.
// Nothing here is freed by the database layer.
typedef struct {
  int count;              // how many values. There is always one more piece
  an_str *const *pieces;
  const an_db_value *values;
  int only;               // 0, or 1 + the one database this was written for (sql.postgres"...")
} an_query;

static bool an_db_is_letter(char c) { return (c | 32) >= 'a' && (c | 32) <= 'z'; }

// Joins the pieces, with a placeholder where each value goes. The values themselves are never read here.
static an_str *an_db_sql(an_db_kind kind, const an_query *q, char first_word[16], an_db_error *e) {
  if (q->count < 0 || q->count > AN_DB_MAX_VALUES) { an_db_fail(e, AN_DB_BAD_USE, "This command has too many values. The limit is %d", AN_DB_MAX_VALUES); return NULL; }
  if (q->only && q->only != 1 + (int)kind) { an_db_fail(e, AN_DB_BAD_USE, "This command was written for another database, not for %s", an_db_names[kind]); return NULL; }
  an_db_buf b = {0};
  char in = 0; // inside: ' " ` or - for a line comment or * for a block comment
  bool ended = false;
  const char *problem = NULL;
  int word = 0;
  bool word_done = false;
  for (int i = 0; i <= q->count && !problem; i++) {
    const char *p = q->pieces[i]->data;
    int64_t len = q->pieces[i]->len;
    if (len < 0 || len > AN_DB_MAX_SQL || b.len + (size_t)len > AN_DB_MAX_SQL) { problem = "This command is too long"; break; }
    if (memchr(p, 0, (size_t)len) || !an_db_utf8(p, len)) { problem = "This command has characters that are not allowed"; break; }
    for (int64_t k = 0; k < len; k++) {
      char c = p[k], next = k + 1 < len ? p[k + 1] : 0;
      if (in) {
        if (in == '-') { if (c == '\n') in = 0; }
        else if (in == '*') { if (c == '*' && next == '/') in = 0, k++; }
        else if (c == in) in = 0; // '' inside text closes it and opens it again
        continue;
      }
      if (c == '-' && next == '-') { in = '-'; k++; continue; }
      if (c == '/' && next == '*') { in = '*'; k++; continue; }
      if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { word_done |= word > 0; continue; }
      if (c == ';') { ended = true; continue; }
      if (ended) { problem = "Only one command can run at a time. Remove what comes after `;`"; break; }
      if (!an_db_is_letter(c)) word_done |= word > 0;
      if (!word_done && word < 15) first_word[word++] = c | 32;
      if (c == '\'' || c == '"' || c == '`') in = c;
    }
    if (problem) break;
    an_db_put(&b, p, (size_t)len);
    if (i == q->count) break;
    if (ended) { problem = "Only one command can run at a time. Remove what comes after `;`"; break; }
    if (in == '-' || in == '*') problem = "A value cannot be inside a comment";
    else if (in) problem = "A value cannot be inside quotes in SQL. Remove the quotes around it. For `like`, put the % in the value";
    word_done = true;
    // The spaces stop $1 followed by 5 from becoming $15.
    if (kind == AN_DB_POSTGRES) an_db_puts(&b, " $"), an_db_put_int(&b, i + 1), an_db_puts(&b, " ");
    else an_db_puts(&b, " ? ");
  }
  first_word[word] = 0;
  if (!problem && in && in != '-') problem = "This command has a quote or a comment that is not closed";
  if (!problem && !word) problem = "This command is empty, or does not start with a word such as `select`";
  an_str *sql = an_db_finish(&b);
  if (!problem) return sql;
  an_release(sql);
  an_db_fail(e, AN_DB_BAD_USE, "%s", problem);
  return NULL;
}

// ---------- Tables ----------

typedef struct {
  const char *name;       // the column name, such as password_hash
  an_db_type type;
  bool automatic;         // the id, chosen by the database
  bool unique, nullable;
  int64_t max;            // most letters in a string, or bytes; 0 means no limit
  const char *references; // another table, or NULL
  const char *references_field; // its automatic field; NULL means "id"
  bool now;               // gets the time when the row is made
  bool changed;           // gets the time of every change
  bool index;             // makes searching by this field fast
  const char *was;        // the old name of this column, or NULL
  an_db_value (*fallback)(void); // the value for old rows, or NULL. The caller releases its text
  bool secret;                   // only filled in for `asaan db` and tables with `history`, like the next one
  const struct an_type *value;   // the type in the class
} an_db_field;

typedef struct {
  bool unique;
  int count;
  const int *fields;
} an_db_index;

typedef struct an_db_table an_db_table;
typedef struct { int field; const char *companies, *id, *most; } an_db_limit; // company limit maxInvoices: the field with the company, and where its number is
typedef struct { const an_db_table *table; int key; } an_db_child; // its rows go when the row goes that `key` points to

struct an_db_table {
  const char *name;
  int count;
  const an_db_field *fields;
  int child_count;
  const an_db_child *children;
  int index_count;
  const an_db_index *indexes;      // over more than one field
  int removed_count;
  const char *const *removed;      // old columns that may be deleted
  int64_t trash;                   // deleted rows stay so many milliseconds in the trash. 0: they do not
  int64_t history;                 // how long its changes are kept. -1: for ever. 0: not at all
  const an_db_limit *limit;        // how many rows a company can have, or NULL
  int owner;                       // the field with the owner of a row, from 1. 0: there is none
};

// Data of other tables, see store_nested.h
struct an_db_view;
typedef enum { AN_DB_ONE, AN_DB_MANY, AN_DB_COUNT, AN_DB_LATEST } an_db_related_kind;
typedef struct {
  an_db_related_kind kind;
  int field;                 // its place in the class
  const char *name;          // of the field
  const an_db_table *table;  // the other table
  int key;                   // AN_DB_ONE: a field of the own table. All others: the field of the other table that points here
  const char *owner;         // the column with the owner of a row of the other table, or NULL
  const struct an_type *type;
  const struct an_db_view *nested;
  bool maybe;
} an_db_related;
typedef struct an_db_view {
  const an_db_table *table; // its columns are the first fields of the class
  int id, count;
  const an_db_related *related;
} an_db_view;

// These limits are the strictest of the three databases.
static bool an_db_check_name(const char *name, an_db_error *e) {
  size_t len = strlen(name);
  if (!len || len > 63) return an_db_fail(e, AN_DB_BAD_USE, "A table or column name must have 1 to 63 characters");
  if (!an_db_utf8(name, (int64_t)len)) return an_db_fail(e, AN_DB_BAD_USE, "A table or column name is not valid UTF-8");
  for (const char *p = name; *p; p++)
    if ((unsigned char)*p < 32 || *p == 127 || (unsigned char)*p >= 0xF0)
      return an_db_fail(e, AN_DB_BAD_USE, "A table or column name has a character that is not allowed");
  if (name[len - 1] == ' ') return an_db_fail(e, AN_DB_BAD_USE, "A table or column name cannot end with a space");
  if (!_strnicmp(name, "sqlite_", 7)) return an_db_fail(e, AN_DB_BAD_USE, "A name cannot start with `sqlite_`");
  return true;
}

static void an_db_put_name(an_db_buf *b, an_db_kind kind, const char *name) {
  char quote = kind == AN_DB_MYSQL ? '`' : '"';
  an_db_put(b, &quote, 1);
  for (; *name; name++) {
    if (*name == quote) an_db_put(b, &quote, 1);
    an_db_put(b, name, 1);
  }
  an_db_put(b, &quote, 1);
}

static bool an_db_check_table(const an_db_table *t, int *id, an_db_error *e) {
  if (!an_db_check_name(t->name, e)) return false;
  if (t->count < 1 || t->count > AN_DB_MAX_FIELDS) return an_db_fail(e, AN_DB_BAD_USE, "Table `%s` must have 1 to %d fields", t->name, AN_DB_MAX_FIELDS);
  *id = -1;
  for (int i = 0; i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    if (!an_db_check_name(f->name, e)) return false;
    for (int k = 0; k < i; k++)
      if (!_stricmp(f->name, t->fields[k].name)) return an_db_fail(e, AN_DB_BAD_USE, "Table `%s` has two fields named `%s`", t->name, f->name);
    if (f->type <= AN_DB_NULL || f->type > AN_DB_BYTES) return an_db_fail(e, AN_DB_BAD_USE, "Field `%s` has no type", f->name);
    if (f->automatic) {
      if (*id >= 0) return an_db_fail(e, AN_DB_BAD_USE, "Table `%s` has two `auto` fields. Only one is allowed", t->name);
      if (f->type != AN_DB_INT || f->nullable || f->references) return an_db_fail(e, AN_DB_BAD_USE, "The `auto` field `%s` must be a plain `int`", f->name);
      *id = i;
    }
    bool sized = f->type == AN_DB_TEXT || f->type == AN_DB_BYTES;
    if (f->max && (!sized || f->max < 0 || f->max > AN_DB_MAX_VALUE)) return an_db_fail(e, AN_DB_BAD_USE, "The `max` of field `%s` is not allowed", f->name);
    // MySQL can only check for doubles in short text.
    if (sized && f->unique && (!f->max || f->max > 768)) return an_db_fail(e, AN_DB_BAD_USE, "Field `%s` is `unique`, so it needs a `max` of 768 or less", f->name);
    if (f->references) {
      if (f->type != AN_DB_INT) return an_db_fail(e, AN_DB_BAD_USE, "Field `%s` points to another table, so it must be an `int`", f->name);
      if (!an_db_check_name(f->references, e) || !an_db_check_name(f->references_field ? f->references_field : "id", e)) return false;
    }
  }
  if (*id < 0) return an_db_fail(e, AN_DB_BAD_USE, "Table `%s` needs one `auto` field, such as `id: auto`", t->name);
  return true;
}

// A column, as `create table` and `alter table` need it.
static void an_db_put_column(an_db_buf *b, an_db_kind kind, const an_db_field *f) {
  static const char *const types[3][7] = {
    {"", "integer", "integer", "real", "text collate an_decimal", "text", "blob"},
    {"", "boolean", "bigint", "double", "decimal(39,12)", "longtext", "longblob"},
    {"", "boolean", "bigint", "double precision", "numeric(39,12)", "text", "bytea"},
  };
  an_db_put_name(b, kind, f->name);
  an_db_puts(b, " ");
  if (f->automatic) {
    an_db_puts(b, kind == AN_DB_SQLITE ? "integer primary key autoincrement"
      : kind == AN_DB_MYSQL ? "bigint not null auto_increment primary key"
      : "bigint generated always as identity primary key");
    return;
  }
  bool sized = kind == AN_DB_MYSQL && f->max && f->max <= 768;
  if (sized) {
    an_db_puts(b, f->type == AN_DB_TEXT ? "varchar(" : "varbinary(");
    an_db_put_int(b, f->max);
    an_db_puts(b, ")");
  } else an_db_puts(b, types[kind][f->type]);
  // Without this, MySQL says that 'Ali' and 'ali' are the same.
  if (kind == AN_DB_MYSQL && f->type == AN_DB_TEXT) an_db_puts(b, " character set utf8mb4 collate utf8mb4_bin");
  if (!f->nullable) an_db_puts(b, " not null");
  if (f->unique) an_db_puts(b, " unique");
  if (kind == AN_DB_SQLITE && f->type == AN_DB_BOOL) {
    an_db_puts(b, " check (");
    an_db_put_name(b, kind, f->name);
    an_db_puts(b, " in (0, 1))");
  }
  if (f->max && !sized) {
    an_db_puts(b, kind == AN_DB_SQLITE ? " check (length(" : f->type == AN_DB_TEXT ? " check (char_length(" : " check (octet_length(");
    an_db_put_name(b, kind, f->name);
    an_db_puts(b, ") <= ");
    an_db_put_int(b, f->max);
    an_db_puts(b, ")");
  }
}

// The `create table` command, or NULL. It is made to be read by people, too.
static an_str *an_db_table_sql(an_db_kind kind, const an_db_table *t, an_db_error *e) {
  int id;
  if (!an_db_check_table(t, &id, e)) return NULL;
  an_db_buf b = {0};
  an_db_puts(&b, "create table ");
  an_db_put_name(&b, kind, t->name);
  an_db_puts(&b, " (");
  for (int i = 0; i < t->count; i++) {
    an_db_puts(&b, i ? ",\n  " : "\n  ");
    an_db_put_column(&b, kind, &t->fields[i]);
  }
  // MySQL ignores `references` when it is written next to the column.
  for (int i = 0; i < t->count; i++) {
    const an_db_field *f = &t->fields[i];
    if (!f->references) continue;
    an_db_puts(&b, ",\n  foreign key (");
    an_db_put_name(&b, kind, f->name);
    an_db_puts(&b, ") references ");
    an_db_put_name(&b, kind, f->references);
    an_db_puts(&b, " (");
    an_db_put_name(&b, kind, f->references_field ? f->references_field : "id");
    an_db_puts(&b, ")");
  }
  an_db_puts(&b, kind == AN_DB_MYSQL ? "\n) engine=InnoDB default character set utf8mb4 collate utf8mb4_bin" : "\n)");
  return an_db_finish(&b);
}

// ---------- The address ----------

typedef struct {
  an_db_kind kind;
  char path[1024]; // SQLite only
  char host[256], user[256], password[1024], name[256], ca[1024];
  int port;
  bool local;      // this computer, so TLS is not needed
  bool existing;   // SQLite only: the file must be there, and keeps its form
} an_db_address;

static void an_db_wipe(void *p, size_t len) {
  volatile char *c = p;
  while (len--) *c++ = 0;
}

static int an_db_hex(char c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }

// Copies one part of the address and changes %40 to @.
static bool an_db_part(char *out, size_t room, const char *p, const char *end) {
  size_t n = 0;
  while (p < end) {
    int c = (unsigned char)*p++;
    if (c == '%') {
      if (end - p < 2 || an_db_hex(p[0]) < 0 || an_db_hex(p[1]) < 0) return false;
      c = an_db_hex(p[0]) * 16 + an_db_hex(p[1]);
      p += 2;
    }
    if (c < 32 || c == 127 || n + 1 >= room) return false;
    out[n++] = (char)c;
  }
  out[n] = 0;
  return an_db_utf8(out, (int64_t)n);
}

static bool an_db_starts(const an_str *s, const char *with) {
  size_t n = strlen(with);
  return (size_t)s->len >= n && !memcmp(s->data, with, n);
}

// No message here repeats any part of the address, because it can have a password in it.
static bool an_db_parse_address(const an_str *url, const an_str *password, an_db_address *a, an_db_error *e) {
  memset(a, 0, sizeof *a);
  const char *p = url->data, *end = p + url->len;
  if (!url->len) return an_db_fail(e, AN_DB_BAD_USE, "The database address is empty. Example: sqlite:app.db");
  if (an_db_starts(url, "sqlite:")) {
    p += 7;
    if (p == end || (end - p >= 2 && p[0] == '/' && p[1] == '/')) return an_db_fail(e, AN_DB_BAD_USE, "The database address must have a file name after `sqlite:`. Example: sqlite:app.db");
    if (end - p >= (ptrdiff_t)sizeof a->path || memchr(p, 0, (size_t)(end - p)) || !an_db_utf8(p, end - p)) return an_db_fail(e, AN_DB_BAD_USE, "The file name in the database address is too long or has characters that are not allowed");
    memcpy(a->path, p, (size_t)(end - p));
    return true;
  }
  if (an_db_starts(url, "mysql://") || an_db_starts(url, "mariadb://")) a->kind = AN_DB_MYSQL, a->port = 3306;
  else if (an_db_starts(url, "postgres://") || an_db_starts(url, "postgresql://")) a->kind = AN_DB_POSTGRES, a->port = 5432;
  else return an_db_fail(e, AN_DB_BAD_USE, "The database address must start with sqlite: or mysql:// or postgres://");

  p = (const char *)memchr(p, '/', (size_t)(end - p)) + 2;
  const char *server_end = p;
  while (server_end < end && !strchr("/?#", *server_end)) server_end++;
  const char *at = NULL;
  for (const char *c = p; c < server_end; c++)
    if (*c == '@') {
      if (at) return an_db_fail(e, AN_DB_BAD_USE, "The database address has more than one @. In a user name or password, write @ as %%40");
      at = c;
    }
  if (!at || at == p) return an_db_fail(e, AN_DB_BAD_USE, "The database address has no user name. Example: postgres://user@host/app");
  const char *colon = memchr(p, ':', (size_t)(at - p));
  if (colon == p || !an_db_part(a->user, sizeof a->user, p, colon ? colon : at)) return an_db_fail(e, AN_DB_BAD_USE, "The user name in the database address is not written correctly");
  if (colon && !an_db_part(a->password, sizeof a->password, colon + 1, at)) return an_db_fail(e, AN_DB_BAD_USE, "The password in the database address is not written correctly. Write special characters as %%XX, such as %%40 for @");
  if (password && password->len) {
    if (a->password[0]) return an_db_fail(e, AN_DB_BAD_USE, "The database password was given twice. Remove it from the address");
    if (password->len >= (int64_t)sizeof a->password || memchr(password->data, 0, (size_t)password->len)) return an_db_fail(e, AN_DB_BAD_USE, "The database password is too long or has a zero character");
    memcpy(a->password, password->data, (size_t)password->len);
  }

  const char *host = at + 1, *host_end = server_end, *port = NULL;
  if (host < server_end && *host == '[') {
    host_end = memchr(host, ']', (size_t)(server_end - host));
    if (!host_end) return an_db_fail(e, AN_DB_BAD_USE, "The server name in the database address is not written correctly");
    host++;
    if (host_end + 1 < server_end) {
      if (host_end[1] != ':') return an_db_fail(e, AN_DB_BAD_USE, "The server name in the database address is not written correctly");
      port = host_end + 2;
    }
    for (const char *c = host; c < host_end; c++)
      if (an_db_hex(*c) < 0 && *c != ':' && *c != '.') return an_db_fail(e, AN_DB_BAD_USE, "The server name in the database address is not written correctly");
  } else {
    const char *c = host;
    while (c < server_end && *c != ':') c++;
    if (c < server_end) host_end = c, port = c + 1;
    // Only plain names: a comma or a slash could mean something special.
    for (c = host; c < host_end; c++)
      if (!an_db_is_letter(*c) && !(*c >= '0' && *c <= '9') && *c != '.' && *c != '-' && *c != '_')
        return an_db_fail(e, AN_DB_BAD_USE, "The server name in the database address has a character that is not allowed");
  }
  if (host == host_end || host_end - host >= (ptrdiff_t)sizeof a->host) return an_db_fail(e, AN_DB_BAD_USE, "The database address has no server name, or it is too long");
  memcpy(a->host, host, (size_t)(host_end - host));
  a->local = !_stricmp(a->host, "localhost") || !strcmp(a->host, "127.0.0.1") || !strcmp(a->host, "::1");
  if (port) {
    int n = 0;
    bool ok = port < server_end && server_end - port <= 5;
    for (; ok && port < server_end; port++) ok = *port >= '0' && *port <= '9', n = n * 10 + *port - '0';
    if (!ok || n < 1 || n > 65535) return an_db_fail(e, AN_DB_BAD_USE, "The port in the database address must be a number from 1 to 65535. If the password has special characters, write them as %%XX");
    a->port = n;
  }

  const char *name = server_end < end && *server_end == '/' ? server_end + 1 : server_end, *name_end = name;
  while (name_end < end && !strchr("/?#", *name_end)) name_end++;
  if (name == name_end || name == server_end) return an_db_fail(e, AN_DB_BAD_USE, "The database address has no database name. Example: postgres://user@host/app");
  if (!an_db_part(a->name, sizeof a->name, name, name_end)) return an_db_fail(e, AN_DB_BAD_USE, "The database name in the database address is not written correctly");
  if (name_end == end) return true;
  if (end - name_end < 5 || memcmp(name_end, "?ca=", 4) || memchr(name_end, '&', (size_t)(end - name_end)) || !an_db_part(a->ca, sizeof a->ca, name_end + 4, end))
    return an_db_fail(e, AN_DB_BAD_USE, "The database address has an option that is not known. The only one is ?ca=FILE, the certificate file of the server. TLS is always on for other computers");
  return true;
}

// ---------- Loading a library ----------

typedef struct { const char *name; size_t offset; } an_db_symbol;

#ifndef _WIN32
#include "posix_db.h"
#else
typedef wchar_t an_db_letter;
#define AN_DB_NAME(name) L##name
// Own names for these Windows functions, so that windows.h can be included too.
void *__stdcall an_db_win_load(const wchar_t *, void *, unsigned long) __asm__("LoadLibraryExW");
void *__stdcall an_db_win_find(void *, const char *) __asm__("GetProcAddress");
int __stdcall an_db_win_free(void *) __asm__("FreeLibrary");
int __stdcall an_db_win_utf8(unsigned, unsigned long, const wchar_t *, int, char *, int, const char *, int *) __asm__("WideCharToMultiByte");

// Never looks in the current folder or in PATH, where someone could put a false library.
static void *an_db_load(const wchar_t *const *names, const wchar_t *path_setting, const char *what, an_db_error *e) {
  const wchar_t *path = path_setting ? _wgetenv(path_setting) : NULL;
  void *lib = NULL;
  if (path && *path) {
    bool full = ((path[0] | 32) >= 'a' && (path[0] | 32) <= 'z') && path[1] == ':' && (path[2] == '\\' || path[2] == '/');
    if (!full) { an_db_fail(e, AN_DB_BAD_USE, "%ls must be the full path of a file, such as C:\\folder\\file.dll", path_setting); return NULL; }
    lib = an_db_win_load(path, NULL, 0x100 | 0x800); // the library's own folder, and System32
    if (!lib) an_db_fail(e, AN_DB_BAD_USE, "The file in %ls could not be loaded. It must be the 64-bit %s", path_setting, what);
    return lib;
  }
  for (; *names && !lib; names++) lib = an_db_win_load(*names, NULL, path_setting ? 0x200 | 0x800 : 0x800); // the program's folder, and System32
  if (!lib && path_setting) an_db_fail(e, AN_DB_BAD_USE, "The 64-bit %s was not found. Put it next to the program, or write its full path in %ls", what, path_setting);
  else if (!lib) an_db_fail(e, AN_DB_BAD_USE, "%s was not found", what);
  return lib;
}
#endif

static bool an_db_find_all(void *lib, void *api, const an_db_symbol *symbols, int count, const char *what, an_db_error *e) {
  for (int i = 0; i < count; i++) {
    void *f = an_db_win_find(lib, symbols[i].name);
    if (!f) return an_db_fail(e, AN_DB_BAD_USE, "%s is too old. It does not have %s", what, symbols[i].name);
    memcpy((char *)api + symbols[i].offset, &f, sizeof f);
  }
  return true;
}

// ---------- Connections ----------

typedef struct an_db an_db;

typedef struct {
  bool (*open)(an_db *, const an_db_address *, an_db_error *);
  void (*close)(an_db *);
  const char *begin;
  bool (*exec)(an_db *, const char *, an_db_error *); // begin, commit and rollback
  // `sql` has a zero after its end. `rows`, `changed` and `new_id` may be NULL.
  bool (*query)(an_db *, const an_str *sql, int count, const an_db_value *, an_db_rows *rows, int64_t *changed, int64_t *new_id, an_db_error *);
  bool (*gone)(an_db *); // has the server ended the connection while nobody used it? May be NULL
} an_db_driver;

struct an_db {
  an_db_kind kind;
  const an_db_driver *driver;
  void *handle;
  bool in_transaction;
  bool failed; // something went wrong inside the transaction, so it must be rolled back
  bool lost;   // the connection cannot be used any more
  struct { void *statement; unsigned used; unsigned char quick; } kept[24]; // SQLite: commands that are ready to run again
  unsigned turn;
  unsigned char quick; // of the command that runs now: how often it was quick, see an_sqlite_direct
  bool direct, again;  // it runs in the thread of the tasks. It took too long there, so it must run again
  int64_t direct_turn; // the turn of a task in which it was used last, and how often
  int direct_count;
};

#include "db_sqlite.h"
#ifndef AN_DB_LITE_ONLY
#include "db_wire.h"
#include "db_mysql.h"
#include "db_postgres.h"
#else // on a phone
static const an_db_driver an_mysql_driver = {0}, an_postgres_driver = {0};
#endif

static void an_db_close(an_db *db) {
  if (!db) return;
  if (db->handle) db->driver->close(db);
  free(db);
}

// Opens a connection, or gives NULL. `password` may be NULL. `existing`: never makes or changes a SQLite file.
static an_db *an_db_open_as(const an_str *url, const an_str *password, bool existing, an_db_error *e) {
  static const an_db_driver *const drivers[] = {&an_sqlite_driver, &an_mysql_driver, &an_postgres_driver};
  an_db_address a;
  an_db *db = NULL;
  if (an_db_parse_address(url, password, &a, e)) {
#ifdef AN_DB_LITE_ONLY
    a.kind = AN_DB_SQLITE;
#endif
    a.existing = existing;
    db = an_db_zeroed(1, sizeof *db);
    db->kind = a.kind;
    db->driver = drivers[a.kind];
    if (!db->driver->open(db, &a, e)) {
      an_db_close(db);
      db = NULL;
      an_str *m = e->message;
      size_t n = strlen(a.password);
      for (int64_t i = 0; n && i + (int64_t)n <= m->len; i++)
        if (!memcmp(m->data + i, a.password, n)) {
          an_db_fail(e, e->kind, "Could not connect to the database. The reason is hidden, because it contains the password");
          break;
        }
    }
  }
  an_db_wipe(&a, sizeof a);
  return db;
}

static an_db *an_db_open(const an_str *url, const an_str *password, an_db_error *e) { return an_db_open_as(url, password, false, e); }

#ifndef _WIN32
static an_str *an_db_env(const char *name) {
  const char *value = getenv(name);
  return an_system_text(value ? value : "");
}
#else
static an_str *an_db_env(const wchar_t *name) {
  const wchar_t *w = _wgetenv(name);
  int n = w ? an_db_win_utf8(65001, 0, w, -1, NULL, 0, NULL, NULL) : 0;
  if (n < 1) return an_new_text(0);
  an_str *s = an_new_text(n);
  an_db_win_utf8(65001, 0, w, -1, s->data, n, NULL, NULL);
  s->len = n - 1;
  return s;
}
#endif

// Uses the settings DATABASE_URL and DATABASE_PASSWORD.
static an_db *an_db_open_env(an_db_error *e) {
  an_str *url = an_db_env(AN_DB_NAME("DATABASE_URL")), *password = an_db_env(AN_DB_NAME("DATABASE_PASSWORD"));
  an_db *db = an_db_open(url, password, e);
  an_db_wipe(url->data, (size_t)url->len);
  an_db_wipe(password->data, (size_t)password->len);
  an_release(url);
  an_release(password);
  return db;
}

// PostgreSQL refuses everything after an error in a transaction, the others do not.
// Here all three do, so that a program cannot save half of its changes by accident.
static bool an_db_ready(const an_db *db, an_db_error *e) {
  if (db->lost) return an_db_fail_known(e, AN_DB_LOST);
  if (db->failed) return an_db_fail(e, AN_DB_BAD_USE, "An earlier command in this transaction failed, so nothing more can run in it");
  return true;
}

static bool an_db_one_of(const char *word, const char *list) {
  size_t n = strlen(word);
  for (const char *p = list; (p = strstr(p, word)); p += n)
    if (p[-1] == ' ' && p[n] == ' ') return true;
  return false;
}

// Runs a slow command, and lets others work meanwhile. With tasks, this uses a worker thread.
static void an_db_here(void (*run)(void *), void *data) { run(data); }
static void (*an_db_away)(void (*run)(void *), void *data) = an_db_here;

typedef struct { an_db *db; const an_str *sql; const an_query *q; an_db_rows *rows; int64_t *changed, *new_id; an_db_error *e; bool ok; } an_db_job;
static void an_db_job_run(void *data) {
  an_db_job *j = data;
  j->ok = j->db->driver->query(j->db, j->sql, j->q->count, j->q->values, j->rows, j->changed, j->new_id, j->e);
}

typedef struct { an_db *db; const char *command; an_db_error *e; bool ok; } an_db_order;
static void an_db_order_run(void *data) {
  an_db_order *o = data;
  o->ok = o->db->driver->exec(o->db, o->command, o->e);
}
static bool an_db_exec(an_db *db, const char *command, an_db_error *e) {
  an_db_order o = {db, command, e, false};
  an_db_away(an_db_order_run, &o);
  return o.ok;
}

static bool an_db_do(an_db *db, const an_query *q, an_db_rows *rows, int64_t max_rows, int64_t *changed, int64_t *new_id, an_db_error *e) {
  if (rows) *rows = (an_db_rows){.max_rows = max_rows};
  if (changed) *changed = 0;
  if (!an_db_ready(db, e)) return false;
  char word[16];
  bool ok = true;
  an_str *sql = an_db_sql(db->kind, q, word, e);
  if (!sql) ok = false;
  else if (an_db_one_of(word, " begin start commit end rollback abort savepoint release "))
    ok = an_db_fail(e, AN_DB_BAD_USE, "Use `db.transaction`, not `%s`", word);
  else if (db->in_transaction && db->kind == AN_DB_MYSQL && an_db_one_of(word, " create alter drop truncate rename "))
    ok = an_db_fail(e, AN_DB_BAD_USE, "MySQL cannot undo `%s`, so it is not allowed in a transaction", word);
  for (int i = 0; ok && i < q->count; i++) ok = an_db_check_value(&q->values[i], e);
  if (ok) {
    an_db_job job = {db, sql, q, rows, changed, new_id, e, false};
#ifdef AN_TASK_H
    bool direct = rows && !changed && !new_id && !db->in_transaction && db->kind == AN_DB_SQLITE && an_sqlite_direct(db, sql);
    if (direct) {
      db->direct = true, db->again = false;
      an_db_job_run(&job);
      db->direct = false;
      if (db->again) an_db_rows_free(rows), an_db_error_free(e), *rows = (an_db_rows){.max_rows = max_rows}, *e = (an_db_error){0}, direct = false;
    }
    if (!direct)
#endif
    an_db_away(an_db_job_run, &job);
    ok = job.ok;
  }
  if (sql) an_release(sql);
  if (ok) return true;
  if (rows) an_db_rows_free(rows);
  if (db->in_transaction) db->failed = true;
  return false;
}

// Many rows. Free the result with an_db_rows_free. After an error there is nothing to free.
static bool an_db_all(an_db *db, const an_query *q, an_db_rows *out, an_db_error *e) { return an_db_do(db, q, out, AN_DB_MAX_ROWS, NULL, NULL, e); }

// One row, or none (out->count is 0). More than one is an error.
static bool an_db_one(an_db *db, const an_query *q, an_db_rows *out, an_db_error *e) { return an_db_do(db, q, out, 1, NULL, NULL, e); }

// No result. `changed` may be NULL, or gets the number of rows that were changed.
static bool an_db_run(an_db *db, const an_query *q, int64_t *changed, an_db_error *e) { return an_db_do(db, q, NULL, 0, changed, NULL, e); }

static bool an_db_begin(an_db *db, an_db_error *e) {
  if (!an_db_ready(db, e)) return false;
  if (db->in_transaction) return an_db_fail(e, AN_DB_BAD_USE, "A transaction is already open. One cannot start inside another");
  if (!an_db_exec(db, db->driver->begin, e)) return false;
  db->in_transaction = true;
  return true;
}

static bool an_db_rollback(an_db *db, an_db_error *e) {
  if (!db->in_transaction) return an_db_fail(e, AN_DB_BAD_USE, "There is no open transaction");
  db->in_transaction = db->failed = false;
  if (db->lost) return true; // the server undoes it by itself
  if (an_db_exec(db, "rollback", e)) return true;
  db->lost = true; // nobody knows what is still open, so do not use it again
  return false;
}

// When this gives false, nothing was saved. The only exception is AN_DB_LOST:
// the connection broke at the last moment, and the changes may or may not be saved.
static bool an_db_commit(an_db *db, an_db_error *e) {
  if (!db->in_transaction) return an_db_fail(e, AN_DB_BAD_USE, "There is no open transaction");
  an_db_error second = {0};
  bool ok = an_db_ready(db, e) && an_db_exec(db, "commit", e);
  if (ok) db->in_transaction = false;
  else an_db_rollback(db, &second);
  an_db_error_free(&second);
  return ok;
}

// Letters, not bytes.
static int64_t an_db_letters(const an_str *s) {
  int64_t n = 0;
  for (int64_t i = 0; i < s->len; i++) n += (s->data[i] & 0xC0) != 0x80;
  return n;
}

// Can this value go into this field?
static bool an_db_check_field(const an_db_field *f, const an_db_value *v, an_db_error *e) {
  if (v->type == AN_DB_NULL) return f->nullable || an_db_fail(e, AN_DB_REQUIRED, "Field `%s` needs a value", f->name);
  if (v->type != f->type) return an_db_fail(e, AN_DB_BAD_USE, "Field `%s` is %s, but it was given %s", f->name, an_db_type_names[f->type], an_db_type_names[v->type]);
  if (f->max && (f->type == AN_DB_TEXT ? an_db_letters(v->s) : v->s->len) > f->max)
    return an_db_fail(e, AN_DB_REFUSED, "Field `%s` can have at most %lld %s", f->name, (long long)f->max, f->type == AN_DB_TEXT ? "characters" : "bytes");
  return true;
}

// Adds a row and gives it back, with its new id, in one row of `out` (which may be NULL).
// `fields[i]` is the position in the table of `values[i]`. Fields left out are null.
// MySQL cannot return the row, so on all three the row is made from the given values and
// the new id. This needs no second question to the server.
static bool an_db_insert(an_db *db, const an_db_table *t, int count, const int *fields, const an_db_value *values, an_db_rows *out, an_db_error *e) {
  int id;
  if (out) *out = (an_db_rows){0};
  if (!an_db_ready(db, e)) return false;
  bool ok = an_db_check_table(t, &id, e);
  if (!ok) { if (db->in_transaction) db->failed = true; return false; }

  an_db_value *row = an_db_zeroed(t->count, sizeof *row);
  bool *given = an_db_zeroed(t->count, sizeof *given);
  for (int i = 0; ok && i < count; i++) {
    int f = fields[i];
    if (f < 0 || f >= t->count || given[f]) ok = an_db_fail(e, AN_DB_BAD_USE, "Table `%s` was given a field twice, or one it does not have", t->name);
    else if (f == id) ok = an_db_fail(e, AN_DB_BAD_USE, "The database chooses `%s` by itself. Do not give it a value", t->fields[f].name);
    else row[f] = values[i], given[f] = true;
  }
  for (int i = 0; ok && i < t->count; i++)
    if (i != id) ok = an_db_check_field(&t->fields[i], &row[i], e);

  int64_t new_id = 0;
  if (ok) {
    int n = t->count - 1, k = 0;
    an_db_value *sent = an_db_zeroed(n, sizeof *sent);
    an_str **pieces = an_db_zeroed(n + 1, sizeof *pieces);
    an_db_buf b = {0};
    an_db_puts(&b, "insert into ");
    an_db_put_name(&b, db->kind, t->name);
    if (n || db->kind == AN_DB_MYSQL) an_db_puts(&b, " (");
    for (int i = 0; i < t->count; i++) {
      if (i == id) continue;
      if (k) an_db_puts(&b, ", ");
      an_db_put_name(&b, db->kind, t->fields[i].name);
      sent[k++] = row[i];
    }
    an_db_puts(&b, n || db->kind == AN_DB_MYSQL ? ") values (" : " default values");
    for (int i = 0; i < n; i++) {
      pieces[i] = an_db_finish(&b);
      an_db_puts(&b, i + 1 < n ? "," : ")");
    }
    if (!n && db->kind == AN_DB_MYSQL) an_db_puts(&b, ")");
    if (db->kind == AN_DB_POSTGRES) an_db_puts(&b, " returning "), an_db_put_name(&b, db->kind, t->fields[id].name);
    pieces[n] = an_db_finish(&b);
    an_query q = {n, pieces, sent, 0};
    if (db->kind == AN_DB_POSTGRES) {
      an_db_rows r;
      ok = an_db_do(db, &q, &r, 1, NULL, NULL, e);
      if (ok) ok = an_db_read_int(&r, 0, 0, &new_id, e);
      an_db_rows_free(&r);
    } else ok = an_db_do(db, &q, NULL, 0, NULL, &new_id, e);
    for (int i = 0; i <= n; i++) an_release(pieces[i]);
    free(pieces);
    free(sent);
  }
  if (!ok && db->in_transaction) db->failed = true;
  if (ok && out) {
    row[id] = an_db_int(new_id);
    an_db_set_columns(out, t->count);
    for (int i = 0; i < t->count; i++) {
      an_db_set_name(out, i, t->fields[i].name);
      an_db_value v = row[i];
      if (an_db_has_text(&v)) v.s = an_db_own(v.s->data, v.s->len);
      an_db_add(out, v);
    }
    out->count = 1;
  }
  free(row);
  free(given);
  return ok;
}
#endif
