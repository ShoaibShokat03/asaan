// Files from visitors, files as an answer, live messages, and work at fixed times. They need the tasks
// of task.h. A part of web.h, which includes it after server.h.
#ifndef AN_SERVER_MORE_H
#define AN_SERVER_MORE_H

// an_web_server is in server.h
static void an_web_send_problem(an_web_call *c, an_http_response *out, int status, const char *message, int64_t len);

// ---------- Files that visitors send: photo: Upload max 5 mb only ".jpg .png" ----------

// Do the first bytes fit the end of the name? Only for files that people often check. A wrong file
// would do no harm, because browsers trust the type that we send, but the visitor should know it now.
static bool an_web_is_real(an_view end, an_view data) {
  static const struct { const char *end, *start; int len, at; } known[] = {
    {"jpg", "\xFF\xD8\xFF", 3, 0}, {"jpeg", "\xFF\xD8\xFF", 3, 0}, {"png", "\x89PNG\r\n\x1A\n", 8, 0}, {"gif", "GIF8", 4, 0},
    {"webp", "WEBP", 4, 8}, {"pdf", "%PDF-", 5, 0}, {"zip", "PK", 2, 0}, {"docx", "PK", 2, 0}, {"xlsx", "PK", 2, 0},
  };
  for (size_t i = 0; i < sizeof known / sizeof *known; i++)
    if (an_view_is(end, known[i].end)) return data.len >= known[i].at + known[i].len && !memcmp(data.data + known[i].at, known[i].start, (size_t)known[i].len);
  return true;
}

// Files can make a request larger than normal, so the server must know the most that one address takes.
static int64_t an_web_most_body(const an_web_site *site) {
  int64_t most = an_web_setup.max_body;
  for (int i = 0; i < site->count; i++) {
    int64_t files = 0;
    for (int k = 0; k < site->routes[i].input_count; k++) {
      const an_web_input *in = &site->routes[i].inputs[k];
      if (!in->rules || !in->rules->only) continue;
      int64_t count = in->type->kind != AN_LIST ? 1 : in->rules->has_max ? (int64_t)(in->rules->max / AN_ONE) : 10;
      files += in->rules->max_bytes * (count > 50 ? 50 : count);
    }
    files += site->routes[i].file_bytes;
    if (files && files + an_web_setup.max_body > most) most = files + an_web_setup.max_body;
  }
  return most > 1000 << 20 ? 1000 << 20 : most;
}

// The fields of a form with files, so that they are read like those of any other form.
static bool an_web_form_of_parts(an_web_call *c) {
  for (int i = 0; i < c->files.count; i++) {
    const an_http_part *p = &c->files.items[i];
    if (p->filename) continue;
    an_str *value = an_view_text(p->data);
    if (!value) return an_web_refuse(c, 400, "The form is not correct"), false;
    an_http_pairs_add(&c->form, an_keep(p->name), value);
  }
  return true;
}

static an_view an_web_name_end(an_view name) { // "jpg" of "me.JPG", as it was written
  for (int64_t i = name.len; i--;)
    if (name.data[i] == '.') return (an_view){name.data + i + 1, name.len - i - 1};
  return (an_view){0};
}

// False when the file is not what was asked for. Then `b` says why.
static bool an_web_file_ok(const char *only, int64_t most, const an_http_part *part, char b[200]) {
  an_view end = an_web_name_end(an_str_view(part->filename)), rest = an_view_of(only), one;
  bool found = !strcmp(only, "*");
  while (!found && an_view_next(&rest, ' ', &one)) found = one.len > 1 && an_view_same((an_view){one.data + 1, one.len - 1}, end);
  if (!found) snprintf(b, 200, "must be one of these files: %.120s", only);
  else if (part->data.len > most) {
    bool mb = most >= 1 << 20;
    snprintf(b, 200, "is too big. It can be at most %lld %s", (long long)(most >> (mb ? 20 : 10)), mb ? "MB" : "KB");
  } else if (!part->data.len) snprintf(b, 200, "is an empty file");
  else if (!an_web_is_real(end, part->data)) snprintf(b, 200, "is not a real .%.*s file", (int)(end.len > 20 ? 20 : end.len), end.data);
  else return true;
  return false;
}

static bool an_web_upload_ok(an_web_call *c, const an_web_input *in, const an_http_part *part) {
  char b[200];
  if (an_web_file_ok(in->rules->only, in->rules->max_bytes, part, b)) return true;
  an_web_wrong(c, in->name, b);
  return false;
}

// Fields: name, size, and the hidden data.
static an_head *an_web_new_upload(const an_type *t, const an_http_part *part) {
  an_head *o = an_new(t, an_object_size(t));
  an_str *data = an_new_text(part->data.len);
  if (part->data.len) memcpy(data->data, part->data.data, (size_t)part->data.len);
  *(an_str **)((char *)o + t->fields[0].offset) = an_keep(part->filename);
  *(int64_t *)((char *)o + t->fields[1].offset) = part->data.len;
  *(an_str **)((char *)o + t->fields[2].offset) = data;
  return o;
}

static const an_http_part *an_web_next_file(const an_web_call *c, const char *name, int *at) {
  while (*at < c->files.count) {
    const an_http_part *p = &c->files.items[(*at)++];
    if (p->filename && p->filename->len && an_is_name(p->name, name)) return p;
  }
  return NULL;
}

static bool an_web_has_file(const an_web_call *c, const char *name) {
  int at = 0;
  return an_web_next_file(c, name, &at) != NULL;
}

static bool an_web_read_files(an_web_call *c, const an_web_input *in, void *place) {
  const an_type *t = in->type;
  int at = 0;
  const an_http_part *p = an_web_next_file(c, in->name, &at);
  if (t->kind != AN_LIST) {
    if (!p) {
      if (!t->maybe) an_web_wrong(c, in->name, c->has_json || !c->has_form ? "must be sent as a form with enctype=\"multipart/form-data\"" : "is missing");
      return t->maybe;
    }
    if (!an_web_upload_ok(c, in, p)) return false;
    *(an_head **)place = an_web_new_upload(t, p);
    return true;
  }
  an_list *l = an_new_list(t, 0);
  for (; p; p = an_web_next_file(c, in->name, &at)) {
    if (!an_web_upload_ok(c, in, p)) return an_drop(l), false;
    an_head *o = an_web_new_upload(t->item, p);
    an_list_add(&l, &o);
  }
  *(an_list **)place = l;
  return an_web_rules_ok(c, in, place);
}

// ---------- request.get, post, file and others ----------

static an_str *an_server_request_get(const an_str *name, int line) {
  (void)line;
  const an_http_pairs *p = an_web_now->request->query;
  for (int i = 0; p && i < p->count; i++) if (an_same(p->items[i].name, name)) return an_keep(p->items[i].value);
  return NULL;
}

static an_str *an_web_json_as_text(const an_json *v) {
  const char *reason;
  return v->kind == AN_JSON_NULL ? NULL : v->kind == AN_JSON_TEXT ? an_keep(v->text) : an_json_text(v, &reason);
}

// From a form or from JSON, with POST, PUT, PATCH or DELETE.
static an_str *an_server_request_post(const an_str *name, int line) {
  (void)line;
  const an_web_call *c = an_web_now;
  for (int i = 0; i < c->form.count; i++) if (an_same(c->form.items[i].name, name)) return an_keep(c->form.items[i].value);
  const an_json *v = c->has_json ? an_json_find(&c->json, name->data, name->len) : NULL;
  return v ? an_web_json_as_text(v) : NULL;
}

static an_str *an_server_request_value(const an_str *name, int line) {
  an_str *s = an_server_request_post(name, line);
  return s ? s : an_server_request_get(name, line);
}

static an_list *an_server_request_all(const an_type *t, const an_str *name, int line) {
  (void)line;
  const an_web_call *c = an_web_now;
  an_list *l = an_new_list(t, 0);
  const an_http_pairs *both[] = {c->request->query, &c->form};
  for (int k = 0; k < 2; k++)
    for (int i = 0; both[k] && i < both[k]->count; i++) {
      if (!an_same(both[k]->items[i].name, name)) continue;
      an_str *s = an_keep(both[k]->items[i].value);
      an_list_add(&l, &s);
    }
  const an_json *v = c->has_json ? an_json_find(&c->json, name->data, name->len) : NULL;
  for (int i = 0; v && i < (v->kind == AN_JSON_LIST ? v->count : 1); i++) {
    an_str *s = an_web_json_as_text(v->kind == AN_JSON_LIST ? &v->items[i] : v);
    if (s) an_list_add(&l, &s);
  }
  return l;
}

static an_str *an_server_request_body(int line) { // as it was sent
  (void)line;
  an_str *s = an_view_text(an_web_now->request->body);
  return s ? s : an_from_c("");
}

// What `before` gave with request.give. The last one counts.
static an_str *an_server_request_given(const an_str *name, int line) {
  (void)line;
  const an_http_pairs *p = &an_web_now->given;
  for (int i = p->count - 1; i >= 0; i--) if (an_same(p->items[i].name, name)) return an_keep(p->items[i].value);
  return NULL;
}

static bool an_web_name_is(const an_str *a, const an_str *b) { return a && an_same(a, b); }

// The next file with this name. False after an error, and `found` is NULL when there is no other file.
static bool an_web_take_file(const an_str *name, const an_str *only, int64_t mb, int *at, const an_http_part **found, int line) {
  const an_web_call *c = an_web_now;
  char why[200], b[400];
  *found = NULL;
  if (mb < 0 || mb > 1000) an_stop(line, "`maxMb` must be 1 to 1000");
  while (*at < c->files.count && !*found) {
    const an_http_part *p = &c->files.items[(*at)++];
    if (p->filename && p->filename->len && an_web_name_is(p->name, name)) *found = p;
  }
  if (!*found || an_web_file_ok(only ? only->data : "*", (mb ? mb : 5) << 20, *found, why)) return true;
  snprintf(b, sizeof b, "The file %s", why);
  an_fail(an_from_c(b), true, line); // the visitor may read it
  return false;
}

static an_head *an_server_request_file(const an_type *t, const an_str *name, const an_str *only, int64_t mb, int line) {
  int at = 0;
  const an_http_part *p;
  return an_web_take_file(name, only, mb, &at, &p, line) && p ? an_web_new_upload(t, p) : NULL;
}

static an_list *an_server_request_files(const an_type *t, const an_str *name, const an_str *only, int64_t mb, int line) {
  int at = 0;
  const an_http_part *p;
  an_list *l = an_new_list(t, 0);
  while (an_web_take_file(name, only, mb, &at, &p, line)) {
    if (!p) return l;
    an_head *o = an_web_new_upload(t->item, p);
    an_list_add(&l, &o);
  }
  an_drop(l);
  return NULL;
}

// ---------- Saving the file of a visitor ----------

// From image.h, when the program makes pictures smaller.
static an_str *(*an_web_shrink)(const an_str *data, const char *ending, int64_t width, int64_t height, int64_t quality, int line);

static an_str *an_web_gzip(const an_str *data) {
  int64_t room = data->len + data->len / 100 + 1000;
  an_str *memory = an_new_text((int64_t)sizeof(an_gzip) + 64), *to = an_new_text(room);
  an_gzip *z = (an_gzip *)(((uintptr_t)memory->data + 63) & ~(uintptr_t)63);
  int64_t len = an_gzip_run(z, data->data, data->len, to->data, room);
  an_release(memory);
  an_str *made = len ? an_new_text(len) : NULL;
  if (made) memcpy(made->data, to->data, (size_t)len);
  an_release(to);
  return made;
}

// A name for a file in a folder: never another folder, a hidden file or a device.
static bool an_web_file_name_ok(const an_str *s) {
  if (!s->len || s->len > 200 || s->data[0] == '.' || s->data[s->len - 1] == '.' || s->data[s->len - 1] == ' ') return false;
  for (int64_t i = 0; i < s->len; i++) if ((unsigned char)s->data[i] < 32 || strchr("/\\:*?\"<>|", s->data[i])) return false;
  return true;
}

static an_str *an_web_path_in(const an_str *folder, const char *file, int64_t len) {
  an_buf path = {0};
  an_put(&path, folder->data, folder->len);
  an_put_c(&path, "/");
  an_put(&path, file, len);
  return an_buf_text(&path);
}

// Saves the file, and gives its name. Without `name` it is a new one that nobody can guess, so a visitor can never
// write over another file, or choose a harmful name. `replaces` is an older file of this folder, removed at the end.
static an_str *an_server_upload_save(const an_head *upload, const an_str *folder, const an_str *name, const an_str *replaces, const an_str *kind,
                                     int64_t width, int64_t height, int64_t quality, bool compress, int line) {
  const an_str *sent = *(an_str *const *)((const char *)upload + upload->type->fields[0].offset);
  const an_str *data = *(an_str *const *)((const char *)upload + upload->type->fields[2].offset);
  char file[260], ending[12] = "";
  if (name && !an_web_file_name_ok(name)) return an_fail_as("badInput", an_from_c("The `name` for a file cannot have a folder or special characters in it"), line), NULL;
  if (replaces && replaces->len && !an_web_file_name_ok(replaces)) return an_fail_as("badInput", an_from_c("`replaces` must be the name of a file in the same folder"), line), NULL;
  if (width < 0 || height < 0 || quality < 0 || quality > 100) an_stop(line, "`maxWidth` and `maxHeight` must be more than 0, and `quality` 1 to 100");
  an_view end = kind ? an_str_view(kind) : (an_view){0}, own = name ? an_web_name_end(an_str_view(name)) : (an_view){0};
  if (!end.len) end = own.len ? own : an_web_name_end(an_str_view(sent));
  bool plain = end.len && end.len <= 8;
  for (int64_t i = 0; i < end.len && plain; i++) plain = (end.data[i] >= '0' && end.data[i] <= '9') || (an_lower(end.data[i]) >= 'a' && an_lower(end.data[i]) <= 'z');
  for (int64_t i = 0; i < end.len && plain; i++) ending[i] = an_lower(end.data[i]), ending[i + 1] = 0;
  bool shrink = kind || width || height || quality;
  if (shrink && own.len && !an_view_same(own, an_view_of(ending))) return an_fail_as("badInput", an_from_c("`name` and `type` have different endings"), line), NULL;
  if (name) snprintf(file, sizeof file, "%.*s", (int)name->len, name->data);
  else {
    unsigned char random[12];
    if (!an_random(random, sizeof random)) an_stop(line, AN_SYSTEM " gives no random numbers, so the file cannot get a safe name");
    int n = 0;
    for (size_t i = 0; i < sizeof random; i++) n += snprintf(file + n, sizeof file - (size_t)n, "%02x", random[i]);
  }
  size_t n = strlen(file);
  if (!own.len && *ending) n += (size_t)snprintf(file + n, sizeof file - n, ".%s", ending);
  if (compress) snprintf(file + n, sizeof file - n, ".gz");
  an_str *made = shrink ? an_web_shrink(data, ending, width, height, quality, line) : compress ? an_web_gzip(data) : NULL;
  if (an_failure) return NULL;
  if (compress && !made) return an_fail(an_from_c("The file could not be compressed"), false, line), NULL;
  an_std_make_folder(folder, line);
  if (!an_failure) {
    an_str *to = an_web_path_in(folder, file, (int64_t)strlen(file));
    an_std_write(to, made ? made : data, line);
    an_release(to);
  }
  if (made) an_release(made);
  if (an_failure) return NULL;
  if (replaces && replaces->len && !an_view_same(an_str_view(replaces), an_view_of(file))) { // the new file is safe now
    an_str *old = an_web_path_in(folder, replaces->data, replaces->len);
    if (an_std_exists(old)) an_std_remove(old, line);
    an_release(old);
    if (an_failure) an_release(an_take_failure()); // the old file is in use: it stays, and the new one counts
  }
  return an_from_c(file);
}

// ---------- Files as an answer ----------

static void an_server_send_file(const an_str *folder, const an_str *file, const an_str *name, int line) {
  if (!folder->len) an_stop(line, "Write the folder first, like: sendFile(\"uploads\", name)");
  if (memchr(folder->data, 0, (size_t)folder->len)) an_stop(line, "The name of this folder is not correct");
  an_web_call *c = an_web_now;
  if (c->zip) c->zip_free(c->zip), c->zip = NULL;
  if (c->folder) an_release(c->folder), an_release(c->file);
  c->folder = an_web_ended(an_str_view(folder));
  c->file = an_keep((an_str *)file);
  // Only what a browser shows without running code opens in the browser. The rest is saved.
  static const char *const shown[] = {"png", "jpg", "jpeg", "gif", "webp", "avif", "pdf", "txt", "mp3", "wav", "ogg", "mp4", "webm"};
  an_view end = an_web_name_end(an_str_view(file));
  bool show = false;
  for (size_t i = 0; i < sizeof shown / sizeof *shown; i++) show |= an_view_is(end, shown[i]);
  if (name || !show) an_web_download_name(name ? name : file);
}

static bool an_web_answer_small(an_web_call *c); // see picture_sizes.h
static void an_web_answer_file(an_web_call *c) {
  if (an_web_answer_small(c)) return;
  if (!an_view_is(an_web_name_end(an_str_view(c->file)), "pdf")) // the PDF reader of a browser does not work inside it
    an_http_set_header(c->response, an_view_of("Content-Security-Policy"), an_view_of("default-src 'none'; img-src 'self'; media-src 'self'; style-src 'unsafe-inline'; sandbox"));
  if (an_http_file(c->request, c->response, c->folder->data, an_str_view(c->file)) && c->file->len) return;
  an_http_pairs_free(&c->response->headers);
  static const char text[] = "This file does not exist";
  an_web_send_problem(c, c->response, 404, text, sizeof text - 1);
}

// ---------- Live messages: messages.listen("news"), messages.send("news", text) ----------

typedef struct an_web_message { struct an_web_message *next; int64_t len; char data[]; } an_web_message;
typedef struct an_web_listener {
  struct an_web_listener *next, *before;
  an_task *task;
  an_web_message *first, *last;
  int waiting;
  bool lost; // too slow: too many messages wait
  char address[46];
  int64_t room_len;
  char room[];
} an_web_listener;
static an_web_listener *an_web_listeners;
static int an_web_listener_count;
static int an_web_most_listeners = 800; // the server has 1000 connections, and others need some too. See MAX_CONNECTIONS
#define AN_WEB_MOST_WAITING 200

static void an_server_listen(const an_str *room, int line) {
  (void)line;
  if (an_web_now->room) an_release(an_web_now->room);
  an_web_now->room = an_keep((an_str *)room);
}

static void an_web_listener_free(void *data) {
  an_web_listener *l = data;
  if (l->next) l->next->before = l->before;
  if (l->before) l->before->next = l->next;
  else an_web_listeners = l->next;
  an_web_listener_count--;
  for (an_web_message *m = l->first, *next; m; m = next) next = m->next, free(m);
  free(l);
}

// A message can have more than one line. In this form, every line starts with "data: ".
static void an_web_message_here(an_view room, an_view text) {
  an_web_message *made = NULL;
  for (an_web_listener *l = an_web_listeners; l; l = l->next) {
    if (l->lost || l->room_len != room.len || memcmp(l->room, room.data, (size_t)room.len)) continue;
    if (!made) {
      int64_t lines = 1;
      for (int64_t i = 0; i < text.len; i++) lines += text.data[i] == '\n' || text.data[i] == '\r';
      made = malloc(sizeof *made + (size_t)(text.len + lines * 7 + 2));
      if (!made) return;
      char *to = made->data;
      memcpy(to, "data: ", 6), to += 6;
      for (int64_t i = 0; i < text.len; i++) {
        char ch = text.data[i];
        if (ch == '\r' && i + 1 < text.len && text.data[i + 1] == '\n') continue;
        if (ch == '\n' || ch == '\r') memcpy(to, "\ndata: ", 7), to += 7;
        else *to++ = ch;
      }
      *to++ = '\n', *to++ = '\n';
      made->len = to - made->data;
    }
    an_owner *mine = an_owner_use(NULL);
    an_web_message *m = l->waiting < AN_WEB_MOST_WAITING ? malloc(sizeof *m + (size_t)made->len) : NULL;
    an_owner_use(mine);
    if (m) {
      m->next = NULL;
      m->len = made->len;
      memcpy(m->data, made->data, (size_t)made->len);
      if (l->last) l->last->next = m; else l->first = m;
      l->last = m;
      l->waiting++;
    } else l->lost = true; // its connection ends, and the browser connects again
    an_wake(l->task);
  }
  free(made);
}

static void an_server_send_message(const an_str *room, const an_str *text, int line) {
  (void)line;
  an_web_message_here(an_str_view(room), an_str_view(text));
  an_cores_tell(AN_CORES_ROOM, an_str_view(room), an_str_view(text));
}

// Keeps the connection open, and sends what comes. Ends when the visitor leaves, or the server stops.
static void an_web_answer_live(an_web_call *c) {
  int same = 0;
  for (an_web_listener *l = an_web_listeners; l; l = l->next) same += !strcmp(l->address, c->address);
  an_owner *visit = NULL;
  bool full = an_web_listener_count >= an_web_most_listeners || same >= 50;
  if (!full) visit = an_owner_use(NULL); // other visits put their messages in it
  an_web_listener *l = full ? NULL : calloc(1, sizeof *l + (size_t)c->room->len + 1);
  if (!full) an_owner_use(visit);
  if (!l) {
    static const char text[] = "Too many open connections. Try again later";
    an_web_send_problem(c, c->response, same >= 50 ? 429 : 503, text, sizeof text - 1);
    return;
  }
  l->task = an_task_now;
  l->room_len = c->room->len;
  memcpy(l->room, c->room->data, (size_t)c->room->len);
  memcpy(l->address, c->address, sizeof l->address);
  l->next = an_web_listeners;
  if (l->next) l->next->before = l;
  an_web_listeners = l;
  an_web_listener_count++;
  an_end *end = an_on_end(an_web_listener_free, l);
  if (!end) { an_web_listener_free(l); an_stop(0, "There is not enough memory"); }
  an_time_limit(0);
  c->response->status = 200;
  an_http_set_header(c->response, an_view_of("Content-Type"), an_view_of("text/event-stream; charset=utf-8"));
  an_http_set_header(c->response, an_view_of("X-Accel-Buffering"), an_view_of("no")); // for a proxy that collects answers
  bool open = an_http_stream(c->response, -1) && an_http_stream_write(c->response, an_view_of(": hello\n\n"));
  int64_t last = an_net_ms();
  while (open && !l->lost && !an_web_server->stopping) {
    an_web_message *m = l->first;
    if (m) {
      open = an_http_stream_write(c->response, (an_view){m->data, m->len});
      l->first = m->next;
      if (!l->first) l->last = NULL;
      l->waiting--;
      free(m);
      last = an_net_ms();
    } else if (an_net_ms() - last >= 15000) { // finds out if the visitor is still there
      open = an_http_stream_write(c->response, an_view_of(": \n\n"));
      last = an_net_ms();
    } else an_park(an_net_ms() + 500, true);
  }
  an_end_done(end, true);
}

// ---------- every 1 hour { } ----------

typedef struct { void (*run)(void); int64_t seconds; int line; uint64_t name; const char *shown; } an_web_job; // name: the same on all servers, made from its code
static const an_web_job *an_web_jobs;
static int an_web_job_count;
static bool an_web_jobs_end;

typedef struct { const an_web_job *job; int64_t from, next; an_servers_lease *lease; } an_web_turn;

static void an_web_turn_end(void *data) {
  an_web_turn *t = data;
  int64_t left = t->next - an_net_ms();
  if (t->lease) an_servers_lease_end(t->lease, left > 0 ? left : 0);
  t->lease = NULL;
}

static bool an_web_job_run(void *data) {
  const an_web_job *job = data;
  an_sleep(job->seconds * 1000);
  while (!an_web_jobs_end && an_paused()) an_sleep(AN_PAUSE_LOOK);
  if (an_web_jobs_end || an_servers_ends()) return true; // a server that stops begins nothing new
  an_web_turn turn = {.job = job, .from = an_net_ms()};
  an_end *end = NULL;
  if (an_servers.on) { // another server can have done it. A little earlier than the full time, because no two clocks are the same
    int64_t ms = job->seconds * 1000;
    turn.next = turn.from + ms - (ms / 10 < 5000 ? ms / 10 : 5000);
    if (!an_servers_turn(job->name, turn.next - turn.from, &turn.lease)) return true;
    if (turn.lease && !(end = an_on_end(an_web_turn_end, &turn))) an_web_turn_end(&turn);
  }
  if (an_trace.open) an_trace.open('j', "every", job->shown, NULL);
  job->run();
  if (end) an_end_done(end, true);
  if (an_failure) {
    an_task_now->root->trace.bad = true;
    int line = an_failure_line;
    an_str *m = an_take_failure();
    const char *file = an_file_at(&line);
    fprintf(stderr, "Error in `every`: %.*s\n  in %s, line %d\n", (int)m->len, m->data, file, line);
    an_release(m);
  }
  return true;
}

static void an_web_job_start(const an_web_job *job);
static void an_web_job_ended(an_root *root, void *data) {
  if (root->stopped && !an_web_jobs_end) {
    int line = root->line;
    const char *file = an_file_at(&line);
    fprintf(stderr, "Error in `every`: %s\n  in %s, line %d\n", root->message, file, line);
  }
  if (!an_web_jobs_end) an_web_job_start(data); // each time is a new task, so nothing is left in memory
}

static void an_web_job_start(const an_web_job *job) {
  if (!an_root_start(&(an_limits){.memory = 256 << 20, .run_ms = 60000}, an_web_job_run, (void *)job, an_web_job_ended))
    fprintf(stderr, "Error: there is not enough memory for `every` in line %d\n", job->line);
}

static void an_web_jobs_start(void) {
  an_web_jobs_end = false;
  for (int i = 0; i < an_web_job_count; i++) an_web_job_start(&an_web_jobs[i]);
}

#endif
