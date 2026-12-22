// The web server, JSON and SQLite working together in one program: visits come in through
// a real socket, read and change a real database, and get JSON back.
#include "../../runtime/runtime.h"
#include "../../runtime/http.h"
#include "../db/check.h"

static an_db *db;

static void handle(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_db_error e = {0};
  if (is(r->path, "/add") && an_view_is(r->method, "POST")) {
    an_json tree;
    an_json_error bad;
    an_str *body = an_view_text(r->body), *name = NULL;
    an_dec price;
    bool ok = body && an_json_parse(body, NULL, &tree, &bad);
    if (ok) {
      const an_json *n = an_json_find(&tree, "name", 4), *p = an_json_find(&tree, "price", 5);
      ok = n && p && an_json_to_text(n, &name) && an_json_to_dec(p, &price);
      if (ok) ok = an_db_run(db, Q("insert into items (name, price) values ({}, {})", an_db_text(name), an_db_decimal(price)), NULL, &e);
      if (name) an_release(name);
      an_json_free(&tree);
    }
    if (body) an_release(body);
    an_db_error_free(&e);
    an_http_send(out, ok ? 201 : 400, "text/plain", an_view_of(ok ? "saved" : "refused"));
    return;
  }
  an_db_rows rows;
  if (!an_db_all(db, Q("select name, price from items order by price"), &rows, &e)) {
    an_db_error_free(&e);
    an_http_send(out, 500, "text/plain", an_view_of("failed"));
    return;
  }
  an_json_out o = {0};
  an_json_open(&o, '[');
  for (int64_t i = 0; i < rows.count; i++) {
    an_str *name;
    an_dec price;
    CHECK(an_db_read_text(&rows, i, 0, &name, &e) && an_db_read_decimal(&rows, i, 1, &price, &e));
    an_json_open(&o, '{');
    an_json_put_name(&o, "name", 4);
    an_json_put_text(&o, name);
    an_json_put_name(&o, "price", 5);
    an_json_put_dec(&o, price);
    an_json_close(&o, '}');
    an_release(name);
  }
  an_json_close(&o, ']');
  an_db_rows_free(&rows);
  const char *reason;
  an_str *text = an_json_done(&o, &reason);
  CHECK(text != NULL);
  if (text) {
    an_http_send(out, 200, "application/json", (an_view){text->data, text->len});
    an_release(text);
  }
}

// One visit, from the same thread: send, let the server work, read until it closes.
static const char *visit(an_http_server *s, const char *method, const char *path, const char *body) {
  static char answer[8192];
  char request[2048];
  SOCKET c = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((unsigned short)s->port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  answer[0] = 0;
  CHECK(!connect(c, (struct sockaddr *)&to, sizeof to));
  int len = snprintf(request, sizeof request, "%s %s HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\nContent-Length: %d\r\n\r\n%s", method, path, (int)strlen(body), body);
  CHECK(send(c, request, len, 0) == len);
  u_long no_wait = 1;
  ioctlsocket(c, FIONBIO, &no_wait);
  int have = 0;
  for (int turn = 0; turn < 500; turn++) {
    an_http_step(s, 10);
    int n = recv(c, answer + have, (int)sizeof answer - 1 - have, 0);
    if (n == 0) break;
    if (n > 0) have += n;
  }
  answer[have] = 0;
  closesocket(c);
  return answer;
}

int main(int argc, char **argv) {
  an_start("together");
  char path[700];
  snprintf(path, sizeof path, "%s\\together.db", argc > 1 ? argv[1] : ".");
  remove(path);
  snprintf(path, sizeof path, "sqlite:%s\\together.db", argc > 1 ? argv[1] : ".");
  db = an_db_open(T(path), NULL, &err);
  WORKS(db != NULL);
  if (!db) return 1;
  static const an_db_field fields[] = {{.name = "id", .type = AN_DB_INT, .automatic = true}, {.name = "name", .type = AN_DB_TEXT}, {.name = "price", .type = AN_DB_DECIMAL}};
  static const an_db_table items = {"items", 3, fields};
  an_str *sql = an_db_table_sql(AN_DB_SQLITE, &items, &err);
  WORKS(sql && an_db_run(db, &(an_query){0, &sql, NULL, 0}, NULL, &err));
  if (sql) an_release(sql);

  const char *reason = NULL;
  an_http_server *s = an_http_listen(NULL, 0, NULL, handle, NULL, &reason);
  CHECK(s != NULL);
  if (!s) return 1;
  CHECK(strstr(visit(s, "GET", "/", ""), "\r\n\r\n[]"));
  CHECK(strstr(visit(s, "POST", "/add", "{\"name\":\"Tea\",\"price\":\"19.99\"}"), "saved"));
  // Text that would break badly written SQL must only be stored.
  CHECK(strstr(visit(s, "POST", "/add", "{\"name\":\"x'); drop table items; --\",\"price\":\"5.5\"}"), "saved"));
  CHECK(strstr(visit(s, "POST", "/add", "{\"name\":\"\\u0686\\u0627\\u0626\\u06d2\",\"price\":\"100\"}"), "saved"));
  CHECK(strstr(visit(s, "POST", "/add", "{\"name\":\"no price\"}"), "refused"));
  CHECK(strstr(visit(s, "POST", "/add", "not json"), "refused"));
  const char *list = visit(s, "GET", "/", "");
  CHECK(strstr(list, "[{\"name\":\"x'); drop table items; --\",\"price\":\"5.5\"},{\"name\":\"Tea\",\"price\":\"19.99\"},{\"name\":\"\u0686\u0627\u0626\u06d2\",\"price\":\"100\"}]"));
  if (failures) puts(list);
  an_http_stop(s);
  an_http_run(s);
  an_db_close(db);
  return finish("server, JSON and SQLite together");
}
