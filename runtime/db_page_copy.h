// `asaan db site.an --copy-from old.db`: puts all rows of a SQLite file into the database that the program uses now.
// Part of db_page.h. Everything is one transaction, and only empty tables are filled, so a mistake changes nothing.

enum { AN_COPY_READ = 500, AN_COPY_ROWS = 100, AN_COPY_VALUES = 5000 };

static _Noreturn void an_copy_stop(const char *table, an_db_error *e) {
  an_db_exec(an_data, "rollback", &(an_db_error){0});
  if (table) fprintf(stderr, "Nothing was copied. The problem is in the table `%s`.\n", table);
  an_data_stop(e);
}

// The rows that others point to come first.
static void an_copy_order(const an_db_table *const *tables, int count, int *order) {
  bool *done = an_db_zeroed(count, sizeof *done);
  for (int n = 0; n < count;) {
    int before = n;
    for (int pass = 0; pass < 2 && n == before; pass++) // the second pass: tables that point to each other
      for (int i = 0; i < count && (!pass || n == before); i++) {
        bool ready = !done[i];
        for (int f = 0; ready && !pass && f < tables[i]->count; f++)
          for (int k = 0; ready && tables[i]->fields[f].references && k < count; k++) ready = k == i || done[k] || strcmp(tables[k]->name, tables[i]->fields[f].references);
        if (ready) done[i] = true, order[n++] = i;
      }
  }
  free(done);
}

static bool an_copy_flush(an_data_sql *s, int *rows, an_db_error *e) {
  if (!*rows) return true;
  *rows = 0;
  return an_data_go(s, NULL, 0, NULL, e);
}

static int64_t an_copy_table(an_database *from, const an_db_table *t) {
  an_db_error e = {0};
  an_db_rows there;
  int id = an_desk_id(t);
  an_str *name = an_from_c(t->name);
  an_data_sql ask = {.base = from};
  an_data_put(&ask, "select 1 from sqlite_master where type = 'table' and name = ");
  an_data_put_value(&ask, an_db_text(name));
  if (!an_data_go(&ask, &there, 1, NULL, &e)) an_copy_stop(t->name, &e);
  bool is_there = there.count > 0;
  an_db_rows_free(&there);
  an_release(name);
  if (!is_there) return -1;
  if (!an_data_do(&there, NULL, &e, "select 1 from %n limit 1", t->name)) an_copy_stop(t->name, &e);
  if (there.count) an_db_fail(&e, AN_DB_BAD_USE, "The table `%s` has rows already. Rows can only be copied into empty tables", t->name), an_copy_stop(NULL, &e);
  an_db_rows_free(&there);

  int64_t last = INT64_MIN, total = 0;
  bool postgres = an_data_kind == AN_DB_POSTGRES;
  for (int64_t got = AN_COPY_READ; got == AN_COPY_READ;) {
    an_db_rows r;
    an_data_sql s = {.base = from}, to = {0};
    an_data_put(&s, "select ");
    for (int i = 0; i < t->count; i++) an_data_put(&s, i ? ", " : ""), an_data_put_name(&s, t->fields[i].name);
    an_data_put(&s, " from "), an_data_put_name(&s, t->name);
    an_data_put(&s, " where "), an_data_put_name(&s, t->fields[id].name), an_data_put(&s, total ? " > " : " >= "), an_data_put_value(&s, an_db_int(last));
    an_data_put(&s, " order by "), an_data_put_name(&s, t->fields[id].name), an_data_put(&s, " limit 500");
    if (!an_data_go(&s, &r, AN_COPY_READ, NULL, &e)) {
      fputs("Start your program once with the old file first, so that it gets all columns that the program has now.\n", stderr);
      an_copy_stop(t->name, &e);
    }
    int rows = 0;
    int64_t bytes = 0;
    for (int64_t row = 0; row < r.count; row++) {
      if (!rows) {
        an_data_put(&to, "insert into "), an_data_put_name(&to, t->name), an_data_put(&to, " (");
        for (int i = 0; i < t->count; i++) an_data_put(&to, i ? ", " : ""), an_data_put_name(&to, t->fields[i].name);
        an_data_put(&to, postgres ? ") overriding system value values (" : ") values ("); // the ids stay the same
        bytes = 0;
      } else an_data_put(&to, ", (");
      for (int i = 0; i < t->count; i++) {
        an_db_field f = t->fields[i];
        f.secret = false; // the value itself, and not only if there is one
        an_db_value v = an_desk_value(&f, &r, row, i);
        if (i) an_data_put(&to, ", ");
        if (i != id && !an_db_check_field(&f, &v, &e)) an_copy_stop(t->name, &e);
        if (an_db_has_text(&v)) bytes += v.s->len;
        an_data_put_value(&to, v);
        if (i == id) last = v.i;
      }
      an_data_put(&to, ")");
      if ((++rows == AN_COPY_ROWS || rows * t->count > AN_COPY_VALUES || bytes > 1 << 20) && !an_copy_flush(&to, &rows, &e)) an_copy_stop(t->name, &e);
    }
    if (!an_copy_flush(&to, &rows, &e)) an_copy_stop(t->name, &e);
    got = r.count, total += got;
    an_db_rows_free(&r);
  }
  if (postgres && total) { // the next new row gets the number after the last one
    an_str *table = an_from_c(t->name), *field = an_from_c(t->fields[id].name);
    an_db_value names[] = {an_db_text(table), an_db_text(field), an_db_int(last)};
    an_db_rows ignored;
    if (!an_data_do(&ignored, NULL, &e, "select setval(pg_get_serial_sequence(quote_ident({}), {}), {})", &names[0], &names[1], &names[2])) an_copy_stop(t->name, &e);
    an_db_rows_free(&ignored);
    an_release(table), an_release(field);
  }
  return total;
}

static _Noreturn void an_copy_run(const char *path, const an_db_table *const *tables, int count) {
  static an_database from = {.head = {.count = -1}, .name = "the old database", .most = 1};
  an_db_error e = {0};
  an_db_buf address = {0};
  FILE *f = NULL;
#ifdef _WIN32
  wchar_t wide[1100];
  if (MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1100)) f = _wfopen(wide, L"rb");
#else
  f = fopen(path, "rb");
#endif
  if (!f) an_db_fail(&e, AN_DB_BAD_USE, "There is no file `%s`", path), an_data_stop(&e);
  fclose(f);
  if (an_data_kind == AN_DB_SQLITE && !strcmp(an_db_main.place, path)) an_db_fail(&e, AN_DB_BAD_USE, "This is the file that the program uses now. First write the new database in db.connect or in DATABASE_URL"), an_data_stop(&e);
  an_db_puts(&address, "sqlite:"), an_db_puts(&address, path);
  an_str *url = an_db_finish(&address);
  if (!an_data_remember_address(&from, url, NULL, &e)) an_data_stop(&e);
  an_release(url);
  an_database_add(&from);
  int *order = an_db_zeroed(count + 1, sizeof *order);
  an_copy_order(tables, count, order);
  if (an_data_kind == AN_DB_MYSQL && !an_db_exec(an_data, "set foreign_key_checks = 0", &e)) an_data_stop(&e); // all rows come, so in the end each one is right
  if (!an_db_begin(an_data, &e)) an_data_stop(&e);
  an_data_seats[0].depth = 1;
  int64_t rows = 0;
  printf("Copying %s to %s\n", path, an_db_names[an_data_kind]);
  for (int i = 0; i < count; i++) {
    const an_db_table *t = tables[order[i]];
    int64_t n = an_copy_table(&from, t);
    if (n < 0) printf("  %s: not in the old file\n", t->name);
    else printf("  %s: %lld row%s\n", t->name, (long long)n, n == 1 ? "" : "s"), rows += n;
    fflush(stdout);
  }
  if (!an_db_commit(an_data, &e)) an_copy_stop(NULL, &e);
  printf("Done: %lld rows. The old file was only read\n", (long long)rows);
  free(order);
  fflush(stdout);
  exit(0);
}
