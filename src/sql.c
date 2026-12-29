// Compares the names in sql"..." with the tables of the program, to find typing mistakes while compiling.
// It knows only the common part of SQL. Where it is not sure, it says nothing. A name in double quotes is never checked.
#include "asaan.h"
#include <string.h>

typedef enum { S_END, S_WORD, S_QUOTED, S_VALUE, S_SIGN } SqlKind; // value: also a number or a text
typedef struct { SqlKind kind; const char *text; bool is_text; } SqlToken;

typedef struct { const char *name; const Table *table; } Source_; // table NULL: its columns are not known

static SqlToken *list;
static int count, cap;
static Source_ *sources;
static int source_count, source_cap;
static const char **others; // names made in the command itself: `as total`, and `with x as (...)`
static int other_count, other_cap;

// Every word that can stand in a command without being a name.
static const char words[] =
  " abort action add after all alter always analyze and any array as asc asymmetric at auto_increment autoincrement before begin between bigint binary blob"
  " boolean both by bytea cascade case cast char character check collate column comment commit concurrently conflict constraint create cross cube"
  " current current_date current_time current_timestamp current_user cycle database date datetime day decimal default deferrable deferred delete desc"
  " describe distinct distinctrow div do double drop dual duplicate each else end engine enum escape except exclude excluded exists explain extract"
  " false fetch filter first float following for force foreign from full fulltext function generated glob global group grouping groups having hour"
  " identity if ignore ilike immediate in index indexed inner insert int integer intersect interval into is isnull join json jsonb key last lateral"
  " leading left like limit local localtime localtimestamp locked longblob longtext match materialized microsecond minute mod modify month natural"
  " new next no nocase not nothing notnull now nowait null nulls numeric of off offset old on only or order ordinality others outer over partition"
  " plan position pragma precision preceding precise primary quarter query raise range real recursive references regexp reindex release rename"
  " repeatable replace restrict return returning right rlike rollback rollup rows row rowid schema second select separator session set sets share"
  " show similar skip smallint some straight_join symmetric table temp temporary text then ties time timestamp timestamptz tinyint to trailing"
  " transaction trigger true truncate unbounded union unique unknown unlogged unsigned update use using vacuum value values varbinary varchar"
  " variadic varying view virtual week when where window with within without xor year zone ";

static bool is_letter(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_' || (unsigned char)c >= 0x80; }

static bool same(const char *a, const char *b) {
  for (; *a && *b; a++, b++)
    if (*a != *b && (!is_letter(*a) || (*a ^ *b) != 32)) return false;
  return *a == *b;
}

static bool is_word(const char *name) {
  size_t len = strlen(name);
  for (const char *p = words; (p = strchr(p, ' ')) && p[1]; p++) {
    size_t k = 0;
    while (k < len && (name[k] | 32) == (p[k + 1] | 32)) k++;
    if (k == len && p[k + 1] == ' ') return true;
  }
  return false;
}

static void add_token(SqlKind kind, const char *text, bool is_text) { LIST_ADD(list, count, cap, ((SqlToken){kind, text, is_text})); }

static void read_tokens(const Node *sql) {
  char in = 0;
  const char *from = NULL;
  for (int i = 0; i < sql->item_count; i++) {
    if (sql->items[i]->kind != N_TEXT) { add_token(S_VALUE, "", false); continue; }
    for (const char *p = sql->items[i]->name; *p; p++) {
      if (in) {
        if (in == '-') { if (*p == '\n') in = 0; }
        else if (in == '*') { if (*p == '*' && p[1] == '/') in = 0, p++; }
        else if (*p == in && p[1] == in) p++;
        else if (*p == in) add_token(in == '\'' ? S_VALUE : S_QUOTED, from ? text_copy(from, (size_t)(p - from)) : "", in == '\''), in = 0;
      } else if (*p == '\'' || *p == '"' || *p == '`') in = *p, from = p + 1;
      else if ((*p == '-' && p[1] == '-') || (*p == '/' && p[1] == '*')) in = *++p;
      else if (is_letter(*p)) {
        size_t n = 1;
        while (is_letter(p[n]) || (p[n] >= '0' && p[n] <= '9') || p[n] == '$') n++;
        add_token(S_WORD, text_copy(p, n), false);
        p += n - 1;
      } else if (*p >= '0' && *p <= '9') {
        while (is_letter(p[1]) || (p[1] >= '0' && p[1] <= '9') || p[1] == '.') p++;
        add_token(S_VALUE, "", false);
      } else if (*p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') add_token(S_SIGN, text_copy(p, 1), false);
    }
  }
  for (int i = 0; i < 4; i++) add_token(S_END, "", false); // so that looking ahead is safe
}

static bool is(int i, const char *text) { return i >= 0 && (list[i].kind == S_WORD || list[i].kind == S_SIGN) && same(list[i].text, text); }
static bool is_name(int i) { return i >= 0 && (list[i].kind == S_QUOTED || (list[i].kind == S_WORD && !is_word(list[i].text))); }

// Does a value end here? Then a name that follows is a new name for it.
static bool ends_value(int i) { return i >= 0 && (list[i].kind == S_VALUE || is_name(i) || is(i, ")") || is(i, "*") || is(i, "end") || is(i, "null") || is(i, "true") || is(i, "false")); }

// The place of this word in the program.
static Loc loc_of(const Node *sql, const char *name) {
  size_t len = strlen(name);
  const char *text = source.text + sql->loc.pos;
  for (int i = 0; i + (int)len <= sql->loc.len; i++)
    if (!memcmp(text + i, name, len) && (!i || !is_letter(text[i - 1])) && !is_letter(text[i + (int)len])) return (Loc){sql->loc.pos + i, (int)len};
  return sql->loc;
}

static int in_base; // the number of the database that the command is for, or -1. The tables of another database are only known when the program says so

static const Table *find_table(const Program *p, const char *name) {
  for (int i = 0; i < p->table_count; i++) if (same(p->tables[i]->name, name) && (!in_base || in_base == COMPANY_BASE || p->tables[i]->base == in_base)) return p->tables[i];
  return NULL;
}

static bool has_column(const Table *t, const char *name) {
  for (int i = 0; i < t->field_count; i++) if (same(column_name(t->fields[i].name), name)) return true;
  return same(name, "rowid");
}

static bool is_other(const char *name) {
  for (int i = 0; i < other_count; i++) if (same(others[i], name)) return true;
  return false;
}

// How many letters are different, but only when the names are close.
static bool is_close(const char *a, const char *b) {
  size_t la = strlen(a), lb = strlen(b), start = 0, end = 0;
  if (la > lb + 2 || lb > la + 2) return false;
  while (start < la && start < lb && (a[start] | 32) == (b[start] | 32)) start++;
  while (end < la - start && end < lb - start && (a[la - 1 - end] | 32) == (b[lb - 1 - end] | 32)) end++;
  return la - start - end <= 2 && lb - start - end <= 2 && start + end > 0;
}

static const char *const quote_help = "If the name is right, write it in double quotes: \\\"%s\\\"";

static void wrong_column(const Node *sql, const char *name, const Table *only) {
  const char *best = NULL;
  for (int i = 0; i < source_count; i++) {
    const Table *t = only ? only : sources[i].table;
    for (int k = 0; t && k < t->field_count; k++) {
      const char *column = column_name(t->fields[k].name);
      if (same(t->fields[k].name, name) || (!best && is_close(name, column))) best = column;
    }
  }
  const char *help = best ? text_format("Did you mean `%s`?", best) : text_format(quote_help, name);
  if (only || source_count == 1) error_at(loc_of(sql, name), help, "The table `%s` has no column `%s`", (only ? only : sources[0].table)->name, name);
  else error_at(loc_of(sql, name), help, "No table in this command has a column `%s`", name);
}

// Reads one table after `from`, `join`, `update` or `into`, with its short name. Gives the next place, or -1 after an error.
static int read_source(const Program *p, const Node *sql, int i) {
  Source_ s = {0};
  while (is(i, "only") || is(i, "lateral") || is(i, "ignore") || is(i, "or") || is(i, "replace")) i++;
  if (is(i, "(")) { // a part with its own `select`
    int depth = 0;
    do depth += is(i, "(") - is(i, ")"), i++; while (depth && list[i].kind != S_END);
  } else if (list[i].kind == S_WORD || list[i].kind == S_QUOTED) {
    const char *name = s.name = list[i].text;
    bool plain = list[i].kind == S_WORD && !is(i + 1, ".") && !(is(i + 1, "(") && !is(i - 1, "into"));
    s.table = is(i + 1, ".") || (is(i + 1, "(") && !is(i - 1, "into")) ? NULL : find_table(p, name);
    if (s.table && s.table->base != in_base) {
      if (in_base == COMPANY_BASE) error_at(loc_of(sql, name), "With app.companyDatabases(), ask for them in two steps.", "The table `%s` is in `db`, but this command is for the database of one company", name);
      else if (s.table->base == COMPANY_BASE) error_at(loc_of(sql, name), "With app.companyDatabases(), ask for them in two steps.", "The table `%s` is in the database of each company", name);
      else error_at(loc_of(sql, name), text_format("Write %s before the point, in place of `db`.", p->databases[s.table->base - 1].name), "The table `%s` is not in `db`", name);
      return -1;
    }
    if (plain && !in_base && !s.table && !is_other(name) && !is_word(name) && strncmp(name, "sqlite_", 7) && strncmp(name, "pg_", 3) && strncmp(name, "asaan_", 6)) {
      const char *best = NULL;
      for (int k = 0; k < p->table_count; k++) if (!best && is_close(name, p->tables[k]->name)) best = p->tables[k]->name;
      error_at(loc_of(sql, name), best ? text_format("Did you mean `%s`?", best) : text_format(quote_help, name), "There is no table called `%s`", name);
      return -1;
    }
    i++;
    while (is(i, ".")) i += 2;
    if (is(i, "(") && !s.table) {
      int depth = 0;
      do depth += is(i, "(") - is(i, ")"), i++; while (depth && list[i].kind != S_END);
    }
  } else return i;
  LIST_ADD(sources, source_count, source_cap, s);
  if (is(i, "as") && (list[i + 1].kind == S_WORD || list[i + 1].kind == S_QUOTED)) i++;
  else if (!is_name(i)) return i;
  s.name = list[i].text;
  LIST_ADD(sources, source_count, source_cap, s);
  return i + 1;
}

void check_sql_names(const Program *p, const Node *sql, const Table *condition, int base) {
  in_base = base;
  list = NULL, sources = NULL, others = NULL;
  count = cap = source_count = source_cap = other_count = other_cap = 0;
  for (int i = 0; i < p->table_count; i++) if (!p->tables[i]->class) return; // it has a mistake, so its fields are not known
  if (!p->table_count) return;
  read_tokens(sql);
  if (condition) LIST_ADD(sources, source_count, source_cap, ((Source_){condition->name, condition}));
  else if (!is(0, "select") && !is(0, "insert") && !is(0, "update") && !is(0, "delete") && !is(0, "with") && !is(0, "replace")) return;

  // First the names that the command makes itself.
  for (int i = 0; i < count; i++) {
    if (is(i, "as") && (list[i + 1].kind == S_WORD || list[i + 1].kind == S_QUOTED)) LIST_ADD(others, other_count, other_cap, list[i + 1].text);
    if (is_name(i) && ends_value(i - 1)) LIST_ADD(others, other_count, other_cap, list[i].text);
    if (is(0, "with") && is_name(i) && (is(i - 1, "with") || is(i - 1, "recursive") || is(i - 1, ","))) {
      int k = i + 1;
      if (is(k, "(")) while (list[k].kind != S_END && !is(k++, ")")) {}
      if (!is(k, "as")) continue;
      LIST_ADD(others, other_count, other_cap, list[i].text);
      LIST_ADD(sources, source_count, source_cap, ((Source_){list[i].text, NULL}));
    }
  }
  // Then the tables. `from` is also a word inside functions, such as extract(year from x).
  int depth = 0;
  bool function[64] = {0};
  for (int i = 0; i < count; i++) {
    if (is(i, "(") && ++depth < 64) function[depth] = i && list[i - 1].kind == S_WORD && (is_name(i - 1) || is(i - 1, "extract") || is(i - 1, "position"));
    else if (is(i, ")") && depth) depth--;
    bool from = is(i, "from") && !is(i - 1, "distinct") && !(depth < 64 && function[depth]);
    if (is(i, "from") && !from && depth >= 64) return;
    if (!from && !is(i, "join") && !is(i, "straight_join") && !is(i, "into") && !(i == 0 && is(i, "update"))) continue;
    int next = i;
    do {
      next = read_source(p, sql, next + 1);
      if (next < 0) return;
    } while (from && is(next, ","));
  }
  if (!source_count) return;

  bool all_known = true;
  for (int i = 0; i < source_count; i++) all_known &= sources[i].table != NULL;
  for (int i = 0; i < count; i++) {
    if (list[i].kind != S_WORD) continue;
    const char *name = list[i].text;
    if (is(i + 1, ".") && !is(i - 1, ".")) { // table.column
      const Table *t = NULL;
      bool found = false;
      for (int k = 0; k < source_count; k++) if (sources[k].name && same(sources[k].name, name)) found = true, t = sources[k].table;
      if (t && list[i + 2].kind == S_WORD && !has_column(t, list[i + 2].text)) return wrong_column(sql, list[i + 2].text, t);
      if (!found && !is_word(name) && all_known && !is(i + 3, ".") && !is(i + 3, "(") && !is(i - 1, "from") && !is(i - 1, "join")) {
        error_at(loc_of(sql, name), "Add it after `from` or `join`.", "This command does not use a table called `%s`", name);
        return;
      }
      continue;
    }
    if (!all_known || is(i - 1, ".") || is(i + 1, "(") || list[i + 1].is_text || is_word(name) || ends_value(i - 1) || is_other(name)) continue;
    if (is(i - 1, ":") || is(i - 1, "@") || is(i - 1, "collate") || is(i - 1, "constraint") || is(i - 1, "window") || is(i - 1, "over")) continue;
    bool found = false;
    for (int k = 0; k < source_count && !found; k++) found = same(sources[k].name, name) || has_column(sources[k].table, name);
    if (!found) return wrong_column(sql, name, NULL);
  }
}
