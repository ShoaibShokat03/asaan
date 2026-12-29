// Who is in which room: join, sendTo, sendToUser, online and others. A part of socket.h.
//
// A room belongs to one socket of the program. Each room has a list of its connections here, and knows how many
// lines each person has in every copy of the website (app.cores). It keeps its last messages for a short time, so
// that a page that lost its connection can get what it missed.
//
// The first letter of a name says what it is: "a" everybody of this socket, "u5" the lines of user 5, "rsales" the
// room "sales". So a visitor can never join a room of the other kinds.
#ifndef AN_SOCKET_ROOMS_H
#define AN_SOCKET_ROOMS_H

#define AN_ROOM_NAME 200            // the longest name, in bytes
#define AN_ROOMS_OF_ONE 100         // so many rooms can one line be in
#define AN_ROOM_NOTES 200           // so many messages are kept for each room
#define AN_ROOM_BYTES (256 << 10)
#define AN_ROOM_BYTES_ALL (64 << 20)
#define AN_ROOM_KEEPS 120000        // and so long, in milliseconds

typedef struct an_room_note {
  struct an_room_note *next;
  uint64_t number;
  int64_t at, len;
  int key_len;
  bool bytes;
  char data[]; // the key of `latest`, then the message
} an_room_note;

typedef struct an_room_person {
  struct an_room_person *next, *before, *same; // same: with the same place in the table
  uint64_t hash;
  int total, len;
  int *lines;  // in each copy
  char who[];
} an_room_person;

typedef struct an_room {
  struct an_room *same;
  const an_web_route *route;
  uint64_t hash;
  struct an_seat *seats;          // the connections of this copy
  an_room_person *people, **table;
  int person_count, table_size;
  int64_t lines, empty_at;
  an_room_note *notes, *last;
  int note_count;
  int64_t note_bytes;
  uint64_t forgot;                // the newest message that is not kept any more
  int len;
  char name[];
} an_room;

typedef struct an_seat {
  struct an_seat *next, *before;  // in the room
  struct an_seat *more;           // of the same connection
  an_room *room;
  an_socket *socket;
} an_seat;

static an_room **an_rooms;
static int an_rooms_size, an_rooms_count;
static uint64_t an_rooms_forgot;  // of rooms that are gone
static int64_t an_rooms_bytes, an_rooms_cleaned;
static uint64_t an_socket_number; // of the last message, without cores
static uint64_t an_socket_ids;

static uint64_t an_room_hash(uint64_t h, const char *s, int64_t len) {
  h ^= 14695981039346656037u;
  for (int64_t i = 0; i < len; i++) h = (h ^ (unsigned char)s[i]) * 1099511628211u;
  return h ^ h >> 29;
}

static void *an_room_new(size_t size) {
  void *p = an_shared_realloc(NULL, size); // it lives longer than the visit that makes it
  if (!p) an_stop(0, "There is not enough memory");
  memset(p, 0, size);
  return p;
}

static an_room *an_room_find(const an_web_route *route, an_view name, bool make) {
  uint64_t hash = an_room_hash((uint64_t)(uintptr_t)route, name.data, name.len);
  for (an_room *r = an_rooms_size ? an_rooms[hash & (uint64_t)(an_rooms_size - 1)] : NULL; r; r = r->same)
    if (r->hash == hash && r->route == route && r->len == name.len && !memcmp(r->name, name.data, (size_t)name.len)) return r;
  if (!make) return NULL;
  if (an_rooms_count >= an_rooms_size) {
    int size = an_rooms_size ? an_rooms_size * 2 : 64;
    an_room **more = an_room_new((size_t)size * sizeof *more);
    for (int i = 0; i < an_rooms_size; i++)
      for (an_room *r = an_rooms[i], *next; r; r = next) {
        an_room **place = &more[r->hash & (uint64_t)(size - 1)];
        next = r->same, r->same = *place, *place = r;
      }
    free(an_rooms);
    an_rooms = more, an_rooms_size = size;
  }
  an_room *r = an_room_new(sizeof *r + (size_t)name.len), **place = &an_rooms[hash & (uint64_t)(an_rooms_size - 1)];
  r->route = route, r->hash = hash, r->len = (int)name.len, r->empty_at = an_net_ms(), r->forgot = an_rooms_forgot;
  memcpy(r->name, name.data, (size_t)name.len);
  r->same = *place, *place = r;
  an_rooms_count++;
  return r;
}

// ---------- The last messages ----------

static void an_room_forget(an_room *r) { // the oldest one
  an_room_note *n = r->notes;
  if (n->number > r->forgot) r->forgot = n->number;
  if (!(r->notes = n->next)) r->last = NULL;
  r->note_count--, r->note_bytes -= n->len, an_rooms_bytes -= n->len;
  free(n);
}

static void an_room_keep(an_room *r, uint64_t number, an_view text, bool bytes, an_view key) {
  int64_t now = an_net_ms();
  if (key.len) // only the newest value with this name matters
    for (an_room_note **at = &r->notes, *before = NULL, *n; (n = *at); before = n, at = &n->next) {
      if (n->key_len != key.len || memcmp(n->data, key.data, (size_t)key.len)) continue;
      *at = n->next;
      if (r->last == n) r->last = before;
      r->note_count--, r->note_bytes -= n->len, an_rooms_bytes -= n->len;
      free(n);
      break;
    }
  while (r->notes && (r->note_count >= AN_ROOM_NOTES || r->note_bytes + text.len > AN_ROOM_BYTES || an_rooms_bytes + text.len > AN_ROOM_BYTES_ALL || now - r->notes->at > AN_ROOM_KEEPS)) an_room_forget(r);
  an_room_note *n = text.len <= AN_ROOM_BYTES && an_rooms_bytes + text.len <= AN_ROOM_BYTES_ALL ? an_shared_realloc(NULL, sizeof *n + (size_t)(key.len + text.len)) : NULL;
  if (!n) { r->forgot = number; return; }
  *n = (an_room_note){.number = number, .at = now, .len = text.len, .key_len = (int)key.len, .bytes = bytes};
  if (key.len) memcpy(n->data, key.data, (size_t)key.len);
  if (text.len) memcpy(n->data + key.len, text.data, (size_t)text.len);
  if (r->last) r->last->next = n; else r->notes = n;
  r->last = n;
  r->note_count++, r->note_bytes += n->len, an_rooms_bytes += n->len;
}

// Rooms where nobody was for some time are thrown away.
static void an_rooms_clean(void) {
  int64_t now = an_net_ms();
  if (now - an_rooms_cleaned < 5000) return;
  an_rooms_cleaned = now;
  for (int i = 0; i < an_rooms_size; i++)
    for (an_room **at = &an_rooms[i], *r; (r = *at);) {
      if (r->lines || r->seats || now - r->empty_at < AN_ROOM_KEEPS) { at = &r->same; continue; }
      while (r->notes) an_room_forget(r);
      if (r->forgot > an_rooms_forgot) an_rooms_forgot = r->forgot;
      *at = r->same;
      an_rooms_count--;
      free(r->table);
      free(r);
    }
}

// ---------- Who is there ----------

static int an_rooms_copies(void) { return (an_cores ? an_cores->count : 1) + (an_servers.on ? AN_SERVERS_COPIES : 0); } // those of other servers come last

static an_room_person *an_room_person_of(an_room *r, an_view who, bool make) {
  uint64_t hash = an_room_hash(0, who.data, who.len);
  for (an_room_person *p = r->table_size ? r->table[hash & (uint64_t)(r->table_size - 1)] : NULL; p; p = p->same)
    if (p->hash == hash && p->len == who.len && !memcmp(p->who, who.data, (size_t)who.len)) return p;
  if (!make) return NULL;
  if (r->person_count >= r->table_size) {
    int size = r->table_size ? r->table_size * 2 : 4;
    an_room_person **more = an_room_new((size_t)size * sizeof *more);
    for (an_room_person *p = r->people; p; p = p->next) {
      an_room_person **place = &more[p->hash & (uint64_t)(size - 1)];
      p->same = *place, *place = p;
    }
    free(r->table);
    r->table = more, r->table_size = size;
  }
  size_t text = (sizeof(an_room_person) + (size_t)who.len + 7) & ~(size_t)7;
  an_room_person *p = an_room_new(text + (size_t)an_rooms_copies() * sizeof *p->lines), **place = &r->table[hash & (uint64_t)(r->table_size - 1)];
  p->hash = hash, p->len = (int)who.len, p->lines = (int *)((char *)p + text);
  memcpy(p->who, who.data, (size_t)who.len);
  p->same = *place, *place = p;
  if ((p->next = r->people)) p->next->before = p;
  r->people = p;
  r->person_count++;
  return p;
}

static void an_room_count(an_room *r, an_view who, int copy, int lines) {
  an_room_person *p = an_room_person_of(r, who, lines > 0);
  if (!p) return;
  r->lines += lines - p->lines[copy], p->total += lines - p->lines[copy], p->lines[copy] = lines;
  if (!r->lines) r->empty_at = an_net_ms();
  if (p->total) return;
  an_room_person **at = &r->table[p->hash & (uint64_t)(r->table_size - 1)];
  while (*at != p) at = &(*at)->same;
  *at = p->same;
  if (p->next) p->next->before = p->before;
  if (p->before) p->before->next = p->next; else r->people = p->next;
  r->person_count--;
  free(p);
}

// ---------- To the other copies ----------

enum { AN_ROOMS_SEND, AN_ROOMS_HERE, AN_ROOMS_ASK, AN_ROOMS_GONE, AN_ROOMS_CLOSE };
typedef struct { int64_t route; uint64_t except; int what, core, lines, bytes, name, key; } an_rooms_head;

static void an_rooms_tell(an_rooms_head h, an_view name, an_view key, an_view text) {
  char b[sizeof h + 2 * (AN_ROOM_NAME + 1)];
  h.core = an_core, h.name = (int)name.len, h.key = (int)key.len;
  memcpy(b, &h, sizeof h);
  if (name.len) memcpy(b + sizeof h, name.data, (size_t)name.len);
  if (key.len) memcpy(b + sizeof h + name.len, key.data, (size_t)key.len);
  an_cores_tell(AN_CORES_SOCKET, (an_view){b, (int64_t)sizeof h + name.len + key.len}, text.data ? text : an_view_of(""));
}

static bool an_rooms_shared(void) { return an_servers.on || (an_cores && an_cores->count > 1); }

static void an_room_here(an_room *r, an_room_person *p) {
  if (an_rooms_shared()) an_rooms_tell((an_rooms_head){.route = r->route - an_web_all.routes, .what = AN_ROOMS_HERE, .lines = p->lines[an_core]}, (an_view){r->name, r->len}, (an_view){p->who, p->len}, (an_view){0});
}

static void an_rooms_ask(void) { if (an_rooms_shared()) an_rooms_tell((an_rooms_head){.what = AN_ROOMS_ASK}, (an_view){0}, (an_view){0}, (an_view){0}); }

static void an_rooms_all_here(void) { // another copy does not know who is here
  for (int i = 0; i < an_rooms_size; i++)
    for (an_room *r = an_rooms[i]; r; r = r->same)
      for (an_room_person *p = r->people; p; p = p->next) if (p->lines[an_core]) an_room_here(r, p);
}

static void an_rooms_gone(int copy) { // -1: every other copy
  for (int i = 0; i < an_rooms_size; i++)
    for (an_room *r = an_rooms[i]; r; r = r->same)
      for (an_room_person *p = r->people, *next; p; p = next) {
        next = p->next;
        int total = an_rooms_copies();
        an_view who = {p->who, p->len};
        for (int k = 0; k < total; k++) {
          if (copy >= 0 ? k != copy : k == an_core) continue;
          if (!p->lines[k]) continue;
          bool last = p->total == p->lines[k];
          an_room_count(r, who, k, 0);
          if (last) break; // p is gone
        }
      }
}

// ---------- Sending ----------

static void an_room_send_here(const an_web_route *route, an_view name, an_view text, bool bytes, an_view key, uint64_t except, uint64_t number) {
  an_room *r = an_room_find(route, name, false);
  if (!r) { an_rooms_forgot = number; return; }
  for (an_seat *seat = r->seats; seat; seat = seat->next)
    if (seat->socket->id != except) an_socket_give(seat->socket, number, text, bytes, key);
  an_room_keep(r, number, text, bytes, key);
}

static void an_room_send(const an_web_route *route, an_view name, an_view text, bool bytes, an_view key, uint64_t except) {
  an_rooms_clean();
  bool copies = an_cores && an_cores->count > 1;
  if (!copies) an_room_send_here(route, name, text, bytes, key, except, ++an_socket_number);
  if (an_rooms_shared()) an_rooms_tell((an_rooms_head){.route = route - an_web_all.routes, .except = except, .what = AN_ROOMS_SEND, .bytes = bytes}, name, key, text);
  if (copies) an_cores_read(false); // this copy takes it from there too. So everybody gets the messages in the same order
}

static void an_room_close_here(const an_web_route *route, an_view name) {
  an_room *r = an_room_find(route, name, false);
  for (an_seat *seat = r ? r->seats : NULL; seat; seat = seat->next) {
    an_socket_goodbye(seat->socket, 1008, "The website closed this connection", 34);
    if (seat->socket->waiting) an_wake(seat->socket->task);
  }
}

static void an_rooms_heard(an_view one, an_view text, uint64_t number) {
  an_rooms_head h;
  if (one.len < (int64_t)sizeof h) return;
  memcpy(&h, one.data, sizeof h);
  if (h.what == AN_ROOMS_ASK) { if (h.core != an_core) an_rooms_all_here(); return; }
  if (h.what == AN_ROOMS_GONE) return an_rooms_gone(h.lines);
  if (h.route < 0 || h.route >= an_web_all.count || h.name + h.key + (int64_t)sizeof h > one.len) return;
  const an_web_route *route = &an_web_all.routes[h.route];
  an_view name = {one.data + sizeof h, h.name}, key = {one.data + sizeof h + h.name, h.key};
  if (h.what == AN_ROOMS_SEND) an_room_send_here(route, name, text, h.bytes, key, h.except, number);
  if (h.what == AN_ROOMS_CLOSE) an_room_close_here(route, name);
  if (h.what == AN_ROOMS_HERE && h.core != an_core && h.core >= 0 && h.core < an_rooms_copies()) {
    an_room *r = an_room_find(route, name, h.lines > 0);
    if (r) an_room_count(r, key, h.core, h.lines);
  }
}

// This copy missed messages, because too many came at once.
static void an_rooms_missed(uint64_t number) {
  an_rooms_forgot = number;
  for (int i = 0; i < an_rooms_size; i++)
    for (an_room *r = an_rooms[i]; r; r = r->same) {
      while (r->notes) an_room_forget(r);
      r->forgot = number;
    }
  for (an_socket *s = an_sockets; s; s = s->next) if (s->open) an_socket_say(s, "x");
  an_rooms_gone(-1);
  an_rooms_ask();
  if (an_servers.on) an_rooms_all_here(); // another server may have asked while nobody could hear it
}

// ---------- In and out ----------

static void an_room_leave(an_seat *seat) {
  an_room *r = seat->room;
  an_socket *s = seat->socket;
  if (seat->next) seat->next->before = seat->before;
  if (seat->before) seat->before->next = seat->next; else r->seats = seat->next;
  an_seat **at = &s->seats;
  while (*at != seat) at = &(*at)->more;
  *at = seat->more;
  s->room_count--;
  free(seat);
  an_view who = (an_view){s->who, (int64_t)strlen(s->who)};
  an_room_person *p = an_room_person_of(r, who, false);
  if (!p) return;
  if (an_rooms_shared()) an_rooms_tell((an_rooms_head){.route = r->route - an_web_all.routes, .what = AN_ROOMS_HERE, .lines = p->lines[an_core] - 1}, (an_view){r->name, r->len}, who, (an_view){0});
  an_room_count(r, who, an_core, p->lines[an_core] - 1);
}

static an_seat *an_room_seat(an_socket *s, an_view name) {
  for (an_seat *seat = s->seats; seat; seat = seat->more) if (seat->room->len == name.len && !memcmp(seat->room->name, name.data, (size_t)name.len)) return seat;
  return NULL;
}

static void an_room_join(an_socket *s, an_view name) {
  if (an_room_seat(s, name)) return;
  an_rooms_clean();
  an_seat *seat = an_room_new(sizeof *seat);
  an_room *r = an_room_find(s->route, name, true);
  *seat = (an_seat){.next = r->seats, .more = s->seats, .room = r, .socket = s};
  if (seat->next) seat->next->before = seat;
  r->seats = s->seats = seat;
  s->room_count++;
  an_view who = (an_view){s->who, (int64_t)strlen(s->who)};
  an_room_person *p = an_room_person_of(r, who, true);
  an_room_count(r, who, an_core, p->lines[an_core] + 1);
  an_room_here(r, p);
  if (!s->back) return;
  if (r->forgot > s->after && !s->gap) s->gap = true, an_socket_say(s, "x"); // too long ago
  for (an_room_note *n = r->notes; n; n = n->next)
    if (n->number > s->after || n->key_len) an_socket_give(s, n->number, (an_view){n->data + n->key_len, n->len}, n->bytes, (an_view){n->data, n->key_len});
}

static void an_room_leave_all(an_socket *s) { while (s->seats) an_room_leave(s->seats); }

// ---------- What the program calls ----------

static const an_web_route *an_room_route(int64_t route) { return route < 0 ? an_web_now->route : route < an_web_all.count ? &an_web_all.routes[route] : NULL; }

static an_view an_room_name(char b[AN_ROOM_NAME + 1], char kind, const an_str *name, int line) {
  if (name->len >= AN_ROOM_NAME) an_stop(line, "The name of a room can have at most 199 letters");
  b[0] = kind;
  if (name->len) memcpy(b + 1, name->data, (size_t)name->len);
  return (an_view){b, name->len + 1};
}

static void an_server_socket_join(const an_str *room, int line) {
  char b[AN_ROOM_NAME + 1];
  an_view name = an_room_name(b, 'r', room, line);
  an_socket *s = an_web_now->socket;
  if (!s || !s->open) return;
  if (s->room_count >= AN_ROOMS_OF_ONE + 2 && !an_room_seat(s, name)) an_stop(line, "One visitor can be in at most 100 rooms");
  an_room_join(s, name);
}

static void an_server_socket_leave(const an_str *room, int line) {
  char b[AN_ROOM_NAME + 1];
  an_socket *s = an_web_now->socket;
  an_seat *seat = s ? an_room_seat(s, an_room_name(b, 'r', room, line)) : NULL;
  if (seat) an_room_leave(seat);
}

static bool an_server_socket_back(int line) {
  (void)line;
  an_socket *s = an_web_now->socket;
  return s && s->back && !s->gap;
}

// kind: 'a' everybody, 'r' a room, 'o' a room without this visitor, 'u' a user
static void an_server_socket_send_to(int64_t route, int64_t kind, const an_str *name, const an_str *text, bool bytes, const an_str *latest, int line) {
  char b[AN_ROOM_NAME + 1];
  const an_web_route *r = an_room_route(route);
  an_view to = an_room_name(b, kind == 'o' ? 'r' : (char)kind, name, line);
  an_socket_text_ok(text, line);
  if (latest && latest->len >= AN_ROOM_NAME) an_stop(line, "The name after `latest` can have at most 199 letters");
  if (r && r->socket) an_room_send(r, to, an_str_view(text), bytes, latest ? an_str_view(latest) : (an_view){0}, kind == 'o' && an_web_now && an_web_now->socket ? an_web_now->socket->id : 0);
}

static an_list *an_server_socket_online(const an_type *t, int64_t route, const an_str *room, int line) {
  char b[AN_ROOM_NAME + 1];
  an_view name = room ? an_room_name(b, 'r', room, line) : an_view_of("a");
  an_room *r = an_room_find(an_room_route(route), name, false);
  an_list *all = an_new_list(t, r ? r->person_count : 0);
  for (an_room_person *p = r ? r->people : NULL; p; p = p->next) {
    char digits[AN_SOCKET_WHO];
    if (t->item->kind == AN_TEXT) {
      an_str *who = an_new_text(p->len);
      memcpy(who->data, p->who, (size_t)p->len);
      an_list_add(&all, &who);
      continue;
    }
    snprintf(digits, sizeof digits, "%.*s", p->len, p->who);
    int64_t id = strtoll(digits, NULL, 10);
    an_list_add(&all, &id);
  }
  return all;
}

// People when they have signed in, and otherwise open lines.
static int64_t an_server_socket_online_count(int64_t route, const an_str *room, int line) {
  char b[AN_ROOM_NAME + 1];
  an_view name = room ? an_room_name(b, 'r', room, line) : an_view_of("a");
  const an_web_route *at = an_room_route(route);
  an_room *r = an_room_find(at, name, false);
  return !r ? 0 : at->socket->user ? r->person_count : r->lines;
}

static bool an_server_socket_is_online(int64_t route, const an_str *user, int line) {
  char b[AN_ROOM_NAME + 1];
  an_room *r = an_room_find(an_room_route(route), an_room_name(b, 'u', user, line), false);
  return r && r->lines;
}

static void an_server_socket_close_user(int64_t route, const an_str *user, int line) {
  char b[AN_ROOM_NAME + 1];
  an_view name = an_room_name(b, 'u', user, line);
  const an_web_route *r = an_room_route(route);
  an_room_close_here(r, name);
  if (an_rooms_shared()) an_rooms_tell((an_rooms_head){.route = r - an_web_all.routes, .what = AN_ROOMS_CLOSE}, name, (an_view){0}, (an_view){0});
}

#endif
