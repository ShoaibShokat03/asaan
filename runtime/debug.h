// For `asaan debug`: the program stops at breakpoints and shows its values. The editor listens on a port of this
// computer and says which one in ASAAN_DEBUG, together with a secret. Each side writes lines: words from the editor,
// JSON from here. editor/vscode/debug.js is the other side.
#ifndef AN_DEBUG_H
#define AN_DEBUG_H
#include "task.h"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct { const char *name; const an_type *type; } an_debug_name;

typedef struct an_debug_frame { // one for each function that runs
  struct an_debug_frame *before;
  const char *name;
  void **at;                    // where the values are
  const an_debug_name *names;   // those that exist at this line
  int count, line, depth;
} an_debug_frame;

typedef enum { AN_DEBUG_GO, AN_DEBUG_IN, AN_DEBUG_OVER, AN_DEBUG_OUT } an_debug_mode;

typedef struct { const an_type *type; const void *place; } an_debug_ref; // a value that the editor can open

static struct {
  an_net net;
  an_thread thread;
  an_lock lock;     // for `line`, `points` and `count`
  an_signal more;
  char *line;       // an order that waits, while the program stands still
  int *points, count;
  volatile bool on, stopped, pause;
  an_debug_mode mode;
  int depth;        // of the function where a step began
  void *task;
  an_debug_ref *refs;
  int ref_count, ref_room;
} an_debug = {.net = AN_NO_NET};

static void an_debug_send(an_buf *b) {
  an_put_c(b, "\n");
  for (size_t at = 0; an_debug.on && at < (size_t)b->len;) {
    int n = send(an_debug.net, b->data + at, (int)(b->len - at), 0);
    if (n <= 0) break;
    at += (size_t)n;
  }
  free(b->data);
  *b = (an_buf){0};
}

static void an_debug_text(an_buf *b, const char *s, int64_t len, int64_t most) {
  an_put_c(b, "\"");
  int64_t end = len > most ? most : len;
  while (end < len && end > 0 && ((unsigned char)s[end] & 0xC0) == 0x80) end--; // not in the middle of a letter
  for (int64_t i = 0; i < end; i++) {
    unsigned char c = (unsigned char)s[i];
    char part[8];
    if (c == '"' || c == '\\') part[0] = '\\', an_put(b, part, 1), an_put(b, s + i, 1);
    else if (c < 32 || c == 127) an_put(b, part, snprintf(part, sizeof part, "\\u%04x", c));
    else an_put(b, s + i, 1);
  }
  an_put_c(b, end < len ? "...\"" : "\"");
}

static void an_debug_int(an_buf *b, const char *name, int64_t n) {
  char part[80];
  an_put(b, part, snprintf(part, sizeof part, "\"%s\":%lld", name, (long long)n));
}

// One value, with a number when it has parts to open.
static void an_debug_value(an_buf *b, const char *name, const an_type *t, const void *place) {
  an_put_c(b, b->len && b->data[b->len - 1] != '[' ? ",{\"name\":" : "{\"name\":");
  an_debug_text(b, name, (int64_t)strlen(name), 300);
  an_put_c(b, ",\"value\":");
  bool none = an_is_null(t, place);
  const void *inside = none ? NULL : an_inside(t, place), *p = !none && t->kind >= AN_TEXT ? *(void *const *)inside : NULL;
  int64_t parts = 0;
  if (none) an_put_c(b, "\"null\"");
  else if (t->kind == AN_LIST && ((const an_list *)p)->len > 100) {
    char text[40];
    parts = ((const an_list *)p)->len;
    an_debug_text(b, text, snprintf(text, sizeof text, "%lld items", (long long)parts), 40);
  } else if (t->kind == AN_TEXT && !an_is_text(((const an_str *)p)->data, ((const an_str *)p)->len)) {
    char text[40];
    an_debug_text(b, text, snprintf(text, sizeof text, "%lld bytes", (long long)((const an_str *)p)->len), 40);
  } else {
    an_buf shown = {0};
    if (t->kind == AN_TEXT && ((const an_str *)p)->len > 20000) an_put(&shown, ((const an_str *)p)->data, 20000);
    else an_put_value(&shown, t, place);
    an_debug_text(b, shown.data ? shown.data : "", shown.len, 20000);
    free(shown.data);
  }
  if (p) switch (t->kind) {
    case AN_LIST: parts = ((const an_list *)p)->len; break;
    case AN_MAP: parts = t->is_set ? 0 : ((const an_map *)p)->len; break;
    case AN_OBJECT: parts = ((const an_head *)p)->type->field_count; break;
    case AN_ENUM: parts = t->choices[((const an_enum *)p)->choice].field_count; break;
    default: break;
  }
  an_put_c(b, ",\"type\":");
  an_debug_text(b, t->name ? t->name : "", t->name ? (int64_t)strlen(t->name) : 0, 300);
  if (parts) {
    if (an_debug.ref_count == an_debug.ref_room) {
      int room = an_debug.ref_room ? an_debug.ref_room * 2 : 256;
      an_debug_ref *refs = an_shared_realloc(an_debug.refs, (size_t)room * sizeof *refs);
      if (refs) an_debug.refs = refs, an_debug.ref_room = room;
    }
    if (an_debug.ref_count < an_debug.ref_room) {
      an_debug.refs[an_debug.ref_count++] = (an_debug_ref){t, place};
      an_put_c(b, ",");
      an_debug_int(b, "ref", an_debug.ref_count);
    }
  }
  an_put_c(b, "}");
}

static void an_debug_open(an_buf *b, an_debug_ref r) {
  if (an_is_null(r.type, r.place)) return;
  const void *p = *(void *const *)an_inside(r.type, r.place);
  char name[48];
  if (r.type->kind == AN_LIST) {
    const an_list *l = p;
    for (int64_t i = 0; i < l->len && i < 1000; i++) {
      snprintf(name, sizeof name, "%lld", (long long)i);
      an_debug_value(b, name, r.type->item, l->data + (size_t)i * r.type->item->size);
    }
  } else if (r.type->kind == AN_MAP) {
    const an_map *m = p;
    for (int64_t i = 0, shown = 0; i < m->used && shown < 1000; i++) {
      if (!m->hashes[i]) continue;
      shown++;
      an_str *key = r.type->key->kind == AN_TEXT ? an_keep(m->keys[i].s) : an_text_of(r.type->key, &m->keys[i]);
      an_debug_value(b, key->data, r.type->item, m->values + (size_t)i * r.type->item->size);
      an_release(key);
    }
  } else if (r.type->kind == AN_OBJECT) {
    const an_type *t = ((const an_head *)p)->type;
    for (int i = 0; i < t->field_count; i++) an_debug_value(b, t->fields[i].name, t->fields[i].type, (const char *)p + t->fields[i].offset);
  } else if (r.type->kind == AN_ENUM) {
    const an_choice *c = &r.type->choices[((const an_enum *)p)->choice];
    for (int i = 0; i < c->field_count; i++) an_debug_value(b, c->fields[i].name ? c->fields[i].name : "value", c->fields[i].type, (const char *)p + c->fields[i].offset);
  }
}

// ---------- The editor ----------

static void an_debug_points(const char *s) {
  int count = 0, room = 0, *points = NULL;
  for (char *end; *s; s = end) {
    long n = strtol(s, &end, 10);
    if (end == s) break;
    if (count == room) {
      int *more = realloc(points, (size_t)(room = room ? room * 2 : 32) * sizeof *more);
      if (!more) break;
      points = more;
    }
    points[count++] = (int)n;
  }
  an_lock_take(&an_debug.lock);
  int *old = an_debug.points;
  an_debug.points = points;
  an_debug.count = count;
  an_lock_give(&an_debug.lock);
  free(old);
}

// On its own thread. When the editor goes away, so does the program.
static unsigned __stdcall an_debug_listen(void *unused) {
  (void)unused;
  char *all = NULL;
  size_t len = 0, room = 0;
  for (;;) {
    if (room - len < 4096) {
      char *more = realloc(all, room = room * 2 + 8192);
      if (!more) break;
      all = more;
    }
    int n = recv(an_debug.net, all + len, (int)(room - len - 1), 0);
    if (n <= 0) break;
    len += (size_t)n;
    for (char *end; (end = memchr(all, '\n', len));) {
      *end = 0;
      if (!strncmp(all, "break", 5)) an_debug_points(all + 5);
      else if (!strcmp(all, "pause")) an_debug.pause = true;
      else {
        size_t size = (size_t)(end - all) + 1;
        char *line = malloc(size);
        if (line) memcpy(line, all, size);
        an_lock_take(&an_debug.lock);
        free(an_debug.line);
        an_debug.line = line;
        an_signal_all(&an_debug.more);
        an_lock_give(&an_debug.lock);
      }
      len -= (size_t)(end + 1 - all);
      memmove(all, end + 1, len);
    }
  }
  _exit(1);
  return 0;
}

static char *an_debug_wait(void) {
  an_lock_take(&an_debug.lock);
  while (!an_debug.line) an_signal_wait(&an_debug.more, &an_debug.lock);
  char *line = an_debug.line;
  an_debug.line = NULL;
  an_lock_give(&an_debug.lock);
  return line;
}

// The time that the program stood still does not count.
static void an_debug_later(int64_t ms) {
  for (an_root *r = an_loop.roots; r; r = r->next) if (r->deadline) r->deadline += ms;
  for (int i = 0; i < an_loop.timer_count; i++) if (an_loop.timers[i]->until < INT64_MAX - ms) an_loop.timers[i]->until += ms;
  if (an_run_until) an_run_until += ms;
}

static void an_debug_stop(const char *why, const char *message) {
  an_debug_frame *top = an_debug_top;
  int64_t began = an_net_ms();
  an_buf b = {0};
  fflush(stdout);
  an_debug.stopped = true;
  an_debug.pause = false;
  an_put_c(&b, "{\"stopped\":\"");
  an_put_c(&b, why);
  an_put_c(&b, "\",\"message\":");
  an_debug_text(&b, message, (int64_t)strlen(message), 2000);
  an_put_c(&b, "}");
  an_debug_send(&b);
  for (bool go = false; !go;) {
    char *line = an_debug_wait();
    int number = atoi(strchr(line, ' ') ? strchr(line, ' ') : "0");
    if (!strcmp(line, "stack")) {
      an_put_c(&b, "[");
      int shown = 0;
      for (an_debug_frame *f = top; f && shown < 500; f = f->before, shown++) {
        an_put_c(&b, shown ? ",{\"name\":" : "{\"name\":");
        an_debug_text(&b, f->name, (int64_t)strlen(f->name), 200);
        an_put_c(&b, ",");
        an_debug_int(&b, "place", f->line);
        an_put_c(&b, "}");
      }
      an_put_c(&b, "]");
      an_debug_send(&b);
    } else if (!strncmp(line, "vars", 4)) {
      an_debug_frame *f = top;
      while (f && number--) f = f->before;
      an_put_c(&b, "[");
      for (int i = 0; f && i < f->count; i++) {
        bool hidden = false; // by a newer one with the same name
        for (int k = i + 1; k < f->count && !hidden; k++) hidden = !strcmp(f->names[i].name, f->names[k].name);
        if (!hidden) an_debug_value(&b, f->names[i].name, f->names[i].type, f->at[i]);
      }
      an_put_c(&b, "]");
      an_debug_send(&b);
    } else if (!strncmp(line, "open", 4)) {
      an_put_c(&b, "[");
      if (number > 0 && number <= an_debug.ref_count) an_debug_open(&b, an_debug.refs[number - 1]);
      an_put_c(&b, "]");
      an_debug_send(&b);
    } else {
      go = true;
      an_debug.mode = !strcmp(line, "in") ? AN_DEBUG_IN : !strcmp(line, "over") ? AN_DEBUG_OVER : !strcmp(line, "out") ? AN_DEBUG_OUT : AN_DEBUG_GO;
    }
    free(line);
  }
  an_debug.depth = top ? top->depth : 0;
  an_debug.task = an_task_now;
  an_debug.ref_count = 0;
  an_debug.stopped = false;
  an_debug_later(an_net_ms() - began);
}

// Before each line of the program.
static void an_debug_line(an_debug_frame *f, int line, const an_debug_name *names, int count) {
  f->line = line;
  f->names = names;
  f->count = count;
  if (!an_debug.on) return;
  const char *why = an_debug.pause ? "pause" : NULL;
  if (an_debug.mode == AN_DEBUG_IN) why = "step";
  else if (an_debug.mode && an_debug.task == (void *)an_task_now && f->depth <= an_debug.depth - (an_debug.mode == AN_DEBUG_OUT)) why = "step";
  if (an_debug.count) {
    an_lock_take(&an_debug.lock);
    for (int i = 0; i < an_debug.count; i++) if (an_debug.points[i] == line) why = "breakpoint";
    an_lock_give(&an_debug.lock);
  }
  if (why) an_debug_stop(why, "");
}

static void an_debug_enter(an_debug_frame *f, const char *name, void **at, int line) {
  *f = (an_debug_frame){.before = an_debug_top, .name = name, .at = at, .line = line};
  f->depth = f->before ? f->before->depth + 1 : 1;
  an_debug_top = f;
}

static void an_debug_leave(an_debug_frame *f) { an_debug_top = f->before; }

// A mistake that ends the program: first show where, and the values there.
static void an_debug_mistake(int line, const char *message) {
  if (!an_debug.on || an_debug.stopped) return;
  an_debug_frame *top = an_debug_top;
  if (top && line && line >> 21 == top->line >> 21) top->line = line;
  an_debug_stop("exception", message);
}

static void an_debug_start(const int *places, const char *const *files, int file_count) {
  const char *where = getenv("ASAAN_DEBUG"), *secret = where ? strchr(where, ' ') : NULL;
  int port = where ? atoi(where) : 0;
  if (!secret || !an_net_start()) an_stop(0, "`asaan debug` is for editors. In VS Code, press F5. In a terminal, use: asaan run");
  struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons((unsigned short)port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  an_debug.net = socket(AF_INET, SOCK_STREAM, 0);
  if (an_debug.net == AN_NO_NET || connect(an_debug.net, (struct sockaddr *)&to, sizeof to)) an_stop(0, "The editor cannot be reached");
  BOOL yes = 1;
  setsockopt(an_debug.net, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
#ifdef _WIN32
  SetHandleInformation((HANDLE)an_debug.net, HANDLE_FLAG_INHERIT, 0);
#else
  fcntl(an_debug.net, F_SETFD, FD_CLOEXEC);
#endif
  an_debug.on = true;
  an_buf b = {0};
  an_put_c(&b, "{\"secret\":");
  an_debug_text(&b, secret + 1, (int64_t)strlen(secret + 1), 200);
  an_put_c(&b, ",\"files\":[");
  for (int i = 0; i < file_count; i++) an_put_c(&b, i ? "," : ""), an_debug_text(&b, files[i], (int64_t)strlen(files[i]), 5000);
  an_put_c(&b, "],\"places\":[");
  for (int i = 0; places[i] >= 0; i++) {
    char part[24];
    an_put(&b, part, snprintf(part, sizeof part, "%s%d", i ? "," : "", places[i]));
  }
  an_put_c(&b, "]}");
#ifdef _WIN32
  _putenv("ASAAN_DEBUG="); // not for the programs that this one starts
#else
  unsetenv("ASAAN_DEBUG");
#endif
  an_debug_send(&b);
  if (!an_thread_start(&an_debug.thread, an_debug_listen)) an_stop(0, "The computer is out of memory");
  setvbuf(stdout, NULL, _IONBF, 0);
  char *line = an_debug_wait(); // the editor has sent its breakpoints
  if (!strcmp(line, "in")) an_debug.mode = AN_DEBUG_IN;
  free(line);
  an_on_stop = an_debug_mistake;
}

#pragma GCC diagnostic pop
#endif
