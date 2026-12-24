// Small helpers for the database tests.
#include "../../runtime/db.h"

static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); } } while (0)

// Texts made here are freed together at the end, so they belong to no request.
static an_str *kept_texts[20000];
static int kept_count;
static an_str *add(an_str *s) { if (kept_count == 20000) an_stop(0, "too many texts in the test"); return kept_texts[kept_count++] = s; }
static an_str *T(const char *s) {
  an_owner *owner = an_owner_use(NULL);
  an_str *text = add(an_from_c(s));
  an_owner_use(owner);
  return text;
}

static an_db_error err;
static bool is(const an_str *s, const char *want) { return s && (size_t)s->len == strlen(want) && !memcmp(s->data, want, (size_t)s->len); }
static bool has(const char *want) {
  if (!err.message) return false;
  an_str *s = add(an_new_text(err.message->len + 1));
  memcpy(s->data, err.message->data, (size_t)err.message->len);
  s->data[s->len - 1] = 0;
  return strstr(s->data, want) != NULL;
}
static void clear(void) { an_db_error_free(&err); }
#define FAILS(x, wanted) do { CHECK(!(x)); if (err.kind != (wanted)) { failures++; printf("FAIL %s:%d: kind %d, %.*s\n", __FILE__, __LINE__, err.kind, err.message ? (int)err.message->len : 0, err.message ? err.message->data : ""); } } while (0)
#define WORKS(x) do { checks++; if (!(x)) { failures++; printf("FAIL %s:%d: %s: %.*s\n", __FILE__, __LINE__, #x, err.message ? (int)err.message->len : 0, err.message ? err.message->data : ""); } clear(); } while (0)

// q("select {} from x", value): each {} takes the next value, like sql"..." in the language.
static an_db_value q_values[16];
static an_str *q_pieces[17];
static an_query q_(const char *sql, int n, const an_db_value *v) {
  int k = 0;
  const char *p = sql, *next;
  an_owner *owner = an_owner_use(NULL);
  while ((next = strstr(p, "{}"))) { q_pieces[k++] = add(an_db_copy(p, next - p)); p = next + 2; }
  an_owner_use(owner);
  q_pieces[k] = T(p);
  if (k != n) an_stop(0, sql);
  for (int i = 0; i < n; i++) q_values[i] = v[i];
  return (an_query){n, q_pieces, q_values, 0};
}
#define Q(sql, ...) (an_query[1]){q_(sql, (int)(sizeof((an_db_value[]){__VA_ARGS__}) / sizeof(an_db_value)), (an_db_value[]){__VA_ARGS__})}
#define Q0(sql) (an_query[1]){q_(sql, 0, NULL)}
#define V(s) an_db_text(T(s))

static an_dec D(const char *s) {
  an_dec d = 0;
  if (!an_db_parse_dec(s, (int64_t)strlen(s), false, &d)) an_stop(0, s);
  return d;
}

static int finish(const char *name) {
  clear();
  for (int i = 0; i < kept_count; i++) an_release(kept_texts[i]);
  if (an_live_texts || an_live_owned || an_live_dbs || an_live_statements) {
    printf("FAIL not freed: %lld texts, %lld connections, %lld statements\n", (long long)an_live_texts, (long long)an_live_dbs, (long long)an_live_statements);
    failures++;
  }
  printf("%s %s: %d checks, %d failures\n", failures ? "FAIL" : "ok  ", name, checks, failures);
  return failures != 0;
}
