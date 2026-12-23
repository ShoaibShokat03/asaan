// Checks that the modules also work pasted into one file, as the compiler will do.
// run.ps1 puts runtime.h, json.h, task.h, http.h and fetch.h in front of this text.
static void handle(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_http_send(out, 200, "text/plain", r->body);
}

int main(void) {
  an_start("joined");
  const char *reason;
  an_http_server *s = an_http_listen(NULL, 0, NULL, handle, NULL, &reason);
  if (!s) return 1;
  an_http_stop(s);
  an_http_run(s);
  return an_finish();
}
