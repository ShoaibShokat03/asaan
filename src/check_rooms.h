// Part of check.c: join, sendTo, online and others for sockets, and connect(...) in a page. See runtime/socket_rooms.h.

typedef enum { ROOM_JOIN, ROOM_LEAVE, ROOM_SEND, ROOM_OTHERS, ROOM_USER, ROOM_ONLINE, ROOM_COUNT, ROOM_IS, ROOM_CLOSE, ROOM_BACK } RoomCall;

typedef struct { const char *name, *usage; char first; bool sends, only_inside; } RoomWord; // first: r a room, o a room or nothing, u a user

static const RoomWord room_words[] = {
  [ROOM_JOIN] = {"join", "join(\"sales\")", 'r', false, true},
  [ROOM_LEAVE] = {"leave", "leave(\"sales\")", 'r', false, true},
  [ROOM_SEND] = {"sendTo", "sendTo(\"sales\", \"Hello\")", 'r', true, false},
  [ROOM_OTHERS] = {"sendToOthers", "sendToOthers(\"sales\", \"Hello\")", 'r', true, true},
  [ROOM_USER] = {"sendToUser", "sendToUser(user.id, \"Hello\")", 'u', true, false},
  [ROOM_ONLINE] = {"online", "online(\"sales\")", 'o', false, false},
  [ROOM_COUNT] = {"onlineCount", "onlineCount(\"sales\")", 'o', false, false},
  [ROOM_IS] = {"isOnline", "isOnline(user.id)", 'u', false, false},
  [ROOM_CLOSE] = {"closeUser", "closeUser(user.id)", 'u', false, false},
  [ROOM_BACK] = {"reconnected", "if !reconnected() { send(\"Welcome\") }", 0, false, true},
};
#define ROOM_WORDS (int)(sizeof room_words / sizeof *room_words)

// For the editor.
bool room_name(int i, const char **name, const char **usage) {
  if (i >= ROOM_WORDS) return false;
  *name = room_words[i].name, *usage = room_words[i].usage;
  return true;
}

static int find_room_word(const char *name) {
  for (int i = 0; i < ROOM_WORDS; i++) if (!strcmp(room_words[i].name, name)) return i;
  return -1;
}

static int socket_count(void) {
  int count = 0;
  for (int i = 0; i < program->route_count; i++) count += program->routes[i]->is_socket;
  return count;
}

static const char *fixed_text(const Node *n) { return n->kind == N_STRING && n->item_count == 1 && n->items[0]->kind == N_TEXT ? n->items[0]->name : NULL; }

// The place of a socket in the list of the program, or -1 after an error.
static int find_socket(const Node *path) {
  const char *want = fixed_text(path);
  Buf all = {0};
  for (int i = 0; i < program->route_count; i++) {
    if (!program->routes[i]->is_socket) continue;
    if (want && !strcmp(program->routes[i]->path, want)) return i;
    buf_format(&all, "%s\"%s\"", all.len ? ", " : "", program->routes[i]->path);
  }
  if (!want) error_at(path->loc, "Write its address, such as \"/chat\".", "The address of a socket must be a fixed text");
  else error_at(path->loc, all.len ? text_format("This program has: %s", all.data) : "Make it like: socket \"/chat\" (message: string) allow user { message { sendAll(message) } }", "There is no `socket` with the address \"%s\"", want);
  return -1;
}

static Node *number_node(long value, Loc loc) {
  Node *n = new_node(value < 0 ? N_NEGATE : N_INT, loc);
  n->type = &type_int;
  if (value < 0) n->a = number_node(-value, loc); else n->name = text_format("%ld", value);
  return n;
}

static Node *text_node(const char *text, Loc loc) {
  Node *n = new_node(N_STRING, loc), *part = new_node(N_TEXT, loc);
  part->name = text, part->type = n->type = &type_string;
  n->items = mem(sizeof *n->items);
  n->items[0] = part, n->item_count = 1;
  return n;
}

// The id of a user, as text.
static Node *user_text(Node *id) {
  const Table *users = program->users;
  Type *want = users && users->auto_field >= 0 ? users->class->fields[users->auto_field]->type : NULL;
  Type *t = check_needed(id, want);
  if (has_error(t) || !want) return id;
  if (plain(t) == users->class->type) return error_at(id->loc, "Write its id, such as: user.id", "This needs the id of a user, not the whole user"), id;
  require(id, want);
  if (want->kind == TY_STRING) return id;
  Node *text = new_node(N_STRING, id->loc);
  text->type = &type_string;
  text->items = mem(sizeof *text->items);
  text->items[0] = id, text->item_count = 1;
  return text;
}

static bool is_room_word(const Node *n) { return find_room_word(n->name) >= 0 && !find_var(n->name) && (socket_count() || in_socket_part()); }

static Type *check_room_word(Node *n) {
  RoomCall call = (RoomCall)find_room_word(n->name);
  const RoomWord *w = &room_words[call];
  Type *id = program->users && program->users->auto_field >= 0 ? program->users->class->fields[program->users->auto_field]->type : &type_int;
  Type *result = call == ROOM_ONLINE ? list_of(id) : call == ROOM_COUNT ? &type_int : call == ROOM_IS || call == ROOM_BACK ? &type_bool : &type_nothing;
  if (in_event() || is_in(true)) {
    check_args_only(n);
    error_at(n->loc, w->sends ? "In a page, use: let chat = connect(\"/chat\"), and then: chat.send(\"Hello\")" : "Ask it in a `server fn`, or in a `load`.", "`%s` only works on the server", n->name);
    return result;
  }
  bool inside = in_socket_part();
  if (w->only_inside && !inside) {
    check_args_only(n);
    error_at(n->loc, call == ROOM_OTHERS ? "Here nobody has sent it, so use: sendTo(...)" : "Write it directly in the `open { }` or `message { }` of a socket.", "`%s` can only be used in a `socket`", n->name);
    return result;
  }
  int needed = (w->first && w->first != 'o') + w->sends, most = (w->first != 0) + w->sends, plain_count = 0;
  Node *given[2] = {0}, *latest = NULL, *path = NULL;
  bool right = !n->b;
  for (int i = 0; i < n->arg_count; i++) {
    const Arg *a = &n->args[i];
    if (!a->name) { if (plain_count < most && !latest && !path) given[plain_count++] = a->value; else right = false; }
    else if (!strcmp(a->name, "latest") && w->sends && !latest) latest = a->value;
    else if (!strcmp(a->name, "socket") && !w->only_inside && !path) path = a->value;
    else right = false;
  }
  if (!right || plain_count < needed) {
    check_args_only(n);
    error_at(n->loc, text_format("Use it like: %s", w->usage), "`%s` is not used correctly", n->name);
    return result;
  }
  int route = -1;
  if (path) check_needed(path, &type_string), route = find_socket(path);
  else if (!inside) {
    if (socket_count() > 1) error_at(n->loc, text_format("Say which one, like: %.*s, socket: \"/chat\")", (int)strlen(w->usage) - 1, w->usage), "This program has more than one socket");
    for (int i = 0; i < program->route_count && route < 0; i++) if (program->routes[i]->is_socket) route = i;
  }
  const Fn *fn = route >= 0 ? program->routes[route]->fn : outer_fn();
  if (!fn->needs_user && (w->first == 'u' || call == ROOM_ONLINE)) {
    check_args_only(n);
    error_at(n->loc, call == ROOM_ONLINE ? "Use onlineCount(...), or let only signed-in people in: allow user" : "Let only signed-in people in: allow user", "This socket is `allow public`, so it does not know who is there");
    return result;
  }
  Node *first = NULL;
  if (w->first == 'u') first = user_text(given[0]);
  else if (given[0] && w->first) check_needed(first = given[0], &type_string), require(first, &type_string), check_company_name(first, "This room");
  bool bytes = false;
  Node *text = w->sends ? message_text(given[1], &bytes) : NULL;
  if (latest) check_needed(latest, &type_string), require(latest, &type_string);
  if (!first && w->first == 'o') first = new_node(N_NULL, n->loc), first->type = &type_null;
  n->items = mem(sizeof *n->items * 6);
  n->item_count = 0;
#define ITEM(node) n->items[n->item_count++] = (node)
  if (!w->only_inside || w->sends) ITEM(number_node(route, n->loc));
  if (w->sends) {
    Node *flag = new_node(N_BOOL, n->loc), *none = new_node(N_NULL, n->loc);
    flag->type = &type_bool, flag->flag = bytes, none->type = &type_null;
    ITEM(number_node(call == ROOM_USER ? 'u' : call == ROOM_OTHERS ? 'o' : 'r', n->loc));
    ITEM(first);
    ITEM(text);
    ITEM(flag);
    ITEM(latest ? latest : none);
  } else if (first) ITEM(first);
#undef ITEM
  static const char *const codes[] = {"socket_join", "socket_leave", "socket_send_to", "socket_send_to", "socket_send_to", "socket_online", "socket_online_count", "socket_is_online", "socket_close_user", "socket_back"};
  if (call == ROOM_ONLINE) n->declared = result;
  n->kind = N_SERVER;
  n->arg_count = 0;
  n->name = codes[call];
  uses_web = true;
  return result;
}

// ---------- let chat = connect("/chat", room: "sales", onMessage: (text) => all.add(text)) ----------

#define CONNECT_HELP "Write it like: let chat = connect(\"/chat\", onMessage: (text) => all.add(text)). It can also have: onMissed, onClose, and the inputs of the socket"

static bool is_connect(const Node *n) { return n && n->kind == N_CALL && n->name && !strcmp(n->name, "connect") && !find_var("connect") && !find_fn_to_use("connect"); }

// The name becomes a `state` that is true while the page is connected. `n->by` keeps the call.
static void check_connect(Node *n) {
  Node *call = n->by = n->a;
  n->op = LET_STATE;
  n->a = new_node(N_BOOL, call->loc);
  n->a->type = &type_bool;
  if (n->flag || n->declared) error_at(n->loc, CONNECT_HELP, "`connect` needs a `let` without a type");
  n->flag = false;
  if (program->window_count) error_at(call->loc, "Use http.get(...) to ask a website.", "`connect` does not work in a window yet");
  int at = -1;
  bool right = call->arg_count && !call->args[0].name && !call->b;
  if (right) check_needed(call->args[0].value, &type_string), at = find_socket(call->args[0].value);
  else error_at(call->loc, CONNECT_HELP, "`connect` is not used correctly");
  const Fn *socket = at >= 0 ? program->routes[at]->fn : NULL;
  bool *seen = mem(sizeof *seen * (size_t)((socket ? socket->input_count : 0) + 1));
  for (int i = 1; i < call->arg_count; i++) {
    Arg *a = &call->args[i];
    bool message = a->name && !strcmp(a->name, "onMessage"), missed = a->name && !strcmp(a->name, "onMissed"), closed = a->name && !strcmp(a->name, "onClose");
    for (int k = 1; k < i && a->name; k++) if (call->args[k].name && !strcmp(call->args[k].name, a->name)) error_at(a->loc, "Remove one of them.", "`%s` is given twice", a->name);
    if (message || closed) {
      Type *get = &type_string;
      if (message && a->value->kind == N_LAMBDA && a->value->fn->input_count == 1 && a->value->fn->inputs[0].type) get = a->value->fn->inputs[0].type;
      const Type *bad = has_error(get) ? NULL : not_for_json(get);
      if (bad) error_at(a->value->loc, bad->kind == TY_BYTES ? "Send a class with numbers, or text." : is_union(bad) ? union_json_help(bad) : NULL, "A page cannot get `%s` from a socket", bad->name);
      else if (get->kind != TY_STRING && !has_error(get)) can_come_from_json(get, a->value->loc);
      Type **in = mem(sizeof *in);
      in[0] = get;
      check_event(a->value, fn_type(in, 1, &type_nothing, false));
      continue;
    }
    if (missed) { check_event(a->value, fn_type(NULL, 0, &type_nothing, false)); continue; }
    int k = 1;
    while (socket && a->name && k < socket->input_count && strcmp(socket->inputs[k].name, a->name)) k++;
    if (!socket || !a->name || k >= socket->input_count) {
      check_value(a->value, NULL);
      if (socket) error_at(a->name ? a->loc : a->value->loc, CONNECT_HELP, a->name ? "The socket \"%s\" has no input called `%s`" : "Give this value a name", a->name ? program->routes[at]->path : "", a->name);
      continue;
    }
    seen[k] = true;
    const Input *in = &socket->inputs[k];
    Type *want = in->type->kind != TY_OPTIONAL && may_be_left_out(in) ? optional_of(in->type) : in->type;
    check_needed(a->value, want);
    require(a->value, want);
  }
  for (int k = 1; socket && k < socket->input_count; k++)
    if (!seen[k] && !may_be_left_out(&socket->inputs[k])) error_at(call->loc, text_format("Add it: %s: ...", socket->inputs[k].name), "The socket \"%s\" also needs `%s`", program->routes[at]->path, socket->inputs[k].name);
  if (socket && socket->inputs[0].type->kind == TY_BYTES) error_at(call->loc, "Give the socket a class with numbers, or text.", "A page cannot send `bytes` to a socket");
  call->fn = (Fn *)socket;
  n->var = declare(n->name, n->loc, &type_bool, VAR_STATE);
  n->var->follows = n->var->used = true;
  n->var->line = call;
}

// chat.send("Hello"), chat.isConnected and chat.close()
static Type *check_line(Node *n, Var *var) {
  static const char *const help = "It has: chat.send(\"Hello\"), chat.isConnected and chat.close()";
  const Fn *socket = var->line->fn;
  var->used = true;
  if (n->kind == N_FIELD && !strcmp(n->name, "isConnected") && !n->flag) {
    Loc loc = n->loc;
    *n = (Node){.kind = N_NAME, .loc = loc, .name = var->name, .var = var, .type = &type_bool};
    use_var(var);
    return &type_bool;
  }
  bool sends = !strcmp(n->name, "send"), closes = !strcmp(n->name, "close");
  if (n->kind != N_METHOD || n->flag || !(sends || closes) || n->arg_count != sends || (sends && n->args[0].name)) {
    check_args_only(n);
    error_at(n->loc, help, n->kind == N_METHOD && (sends || closes) ? "`%s.%s` is not used correctly" : "`%s` has nothing called `%s`", var->name, n->name);
    return sends || closes ? &type_nothing : &type_error;
  }
  bool later = in_event();
  for (Fn *fn = current; fn; fn = fn->outer) if (fn->is_local) fn->changes = later = true;
  if (!later) error_at(n->loc, "Use it in an event, such as: button(\"Send\", onClick: () => chat.send(\"Hello\"))", "`%s.%s` cannot be used while the page is made", var->name, n->name);
  Node *name = new_node(N_NAME, n->loc);
  name->name = var->name, name->var = var, name->type = &type_bool;
  use_var(var);
  n->items = mem(sizeof *n->items * 2);
  n->items[0] = name;
  if (sends) {
    Type *want = socket ? socket->inputs[0].type : NULL;
    check_needed(n->args[0].value, want);
    if (want) require(n->args[0].value, want);
    n->items[1] = n->args[0].value;
  }
  n->item_count = 1 + sends;
  n->arg_count = 0;
  n->a = NULL;
  n->kind = N_SERVER;
  n->name = sends ? "line_send" : "line_close";
  return &type_nothing;
}
