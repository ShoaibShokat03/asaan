// An answer in pieces: api GET "/numbers" (): stream allow public { await send("...") }. A part of web.h.
// Also counts the connections that can stay open for a long time, together with sockets and live messages.
#ifndef AN_STREAM_H
#define AN_STREAM_H

// ---------- Connections that stay open ----------

typedef struct an_web_held { struct an_web_held *next; char address[46]; } an_web_held;
static an_web_held *an_web_all_held;
static int an_web_most_held = 50; // of one address. See CONNECTIONS_PER_VISITOR

static void an_web_held_free(void *data) {
  an_web_held **link = &an_web_all_held;
  while (*link != data) link = &(*link)->next;
  *link = (*link)->next;
  an_web_listener_count--;
  free(data);
}

// Notes that this visit can last long. False when there are too many already; then the visit is refused.
static bool an_web_hold(an_web_call *c) {
  int same = 0;
  for (const an_web_held *h = an_web_all_held; h; h = h->next) same += !strcmp(h->address, c->address);
  if (same >= an_web_most_held || an_web_listener_count >= an_web_most_listeners) return an_web_refuse(c, same >= an_web_most_held ? 429 : 503, "Too many open connections. Try again later"), false;
  an_web_held *h = an_shared_realloc(NULL, sizeof *h); // it is in a list with those of other visits
  if (!h) an_stop(0, "There is not enough memory");
  snprintf(h->address, sizeof h->address, "%s", c->address);
  h->next = an_web_all_held;
  an_web_all_held = h;
  an_web_listener_count++;
  if (!an_on_end(an_web_held_free, h)) { an_web_held_free(h); an_stop(0, "There is not enough memory"); }
  return true;
}

// ---------- Sending ----------

static bool an_stream_started(const an_web_call *c) { return c->response->conn && c->response->conn->streaming; }

// Nobody needs the rest of this answer. The whole visit ends here, without a mistake in the log.
static void an_stream_leave(void) {
  an_cancel(an_task_now->root->task);
  an_stop_if_cancelled();
}

static void an_stream_start(an_web_call *c) {
  an_http_response *out = c->response;
  an_view type;
  bool has_type = false;
  for (int i = 0; i < out->headers.count; i++) has_type |= an_view_is(an_str_view(out->headers.items[i].name), "content-type");
  type = an_view_of("text/plain; charset=utf-8");
  out->status = c->answer_status ? c->answer_status : 200;
  if (!has_type) an_http_set_header(out, an_view_of("Content-Type"), type);
  an_http_set_header(out, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; sandbox"));
  an_http_set_header(out, an_view_of("X-Accel-Buffering"), an_view_of("no")); // for a proxy that collects answers
  if (!an_http_stream(out, -1)) an_stream_leave();
}

// Waits until the visitor has taken it. Each piece gets new time, so a long answer is fine and a hanging one is not.
static void an_server_stream_send(const an_str *text, int line) {
  an_web_call *c = an_web_now;
  (void)line;
  an_stop_if_cancelled();
  if (!an_stream_started(c)) an_stream_start(c);
  if (!an_http_stream_write(c->response, an_str_view(text)) || c->response->conn->only_headers) an_stream_leave();
  an_time_limit(an_web_server->limits.work.time_ms);
}

// After the program has run. False when it failed before anything was sent: then a normal answer is still possible.
static bool an_stream_end(an_web_call *c) {
  if (!an_stream_started(c)) {
    if (an_failure || c->status) return false;
    an_stream_start(c);
    return true;
  }
  if (an_failure) { // the visitor must see that the answer is not complete, so the connection breaks
    int line = an_failure_line;
    an_str *m = an_take_failure();
    an_web_log_mistake(c->request, line, m->data, m->len);
    an_release(m);
    c->response->conn->dead = true;
  }
  return true;
}

#endif
