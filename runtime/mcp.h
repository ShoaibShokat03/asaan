// tool findNotes "Finds notes by a word" (word: string): [Note] allow token { }
//
// AI programs ask for tools with MCP (the Model Context Protocol): JSON-RPC messages, sent with POST to /mcp. Each tool is
// also a normal address, POST /mcp/findNotes, and a call from an AI goes through that address. So its rules, `allow`,
// `limit` and mistakes are the same as those of an `api`. Part of web.h.

static void an_web_handle(const an_http_request *r, an_http_response *out, void *data);

static void an_mcp_text(an_json_out *o, an_str *s) { an_json_put_text(o, s); an_release(s); }
static void an_mcp_word(an_json_out *o, const char *name, const char *value) {
  an_json_put_name(o, name, (int64_t)strlen(name));
  an_mcp_text(o, an_from_c(value));
}
static void an_mcp_open(an_json_out *o, const char *name, char bracket) {
  an_json_put_name(o, name, (int64_t)strlen(name));
  an_json_open(o, bracket);
}

static void an_mcp_number(an_json_out *o, an_dec d) { an_json_put_own(o, an_text_dec(d)); } // without quotes

// What a value looks like, in JSON Schema.
static bool an_mcp_exact; // for the documents: a decimal is a text in the JSON, such as "2.50"
static void an_mcp_schema(an_json_out *o, const an_type *t, const an_web_rules *rules, int depth) {
  static const char *const names[] = {[AN_BOOL] = "boolean", [AN_INT] = "integer", [AN_FLOAT] = "number", [AN_DECIMAL] = "number", [AN_TIME] = "string", [AN_TEXT] = "string"};
  if (!rules) rules = t->rules;
  an_json_open(o, '{');
  if (depth > 6 || t->is_union) {} // anything
  else if (t->kind <= AN_TEXT) {
    bool exact = an_mcp_exact && t->kind == AN_DECIMAL;
    an_mcp_word(o, "type", exact ? "string" : names[t->kind]);
    if (exact) an_mcp_word(o, "format", "decimal");
    if (t->kind == AN_TIME) an_mcp_word(o, "format", "date-time");
    if (rules && rules->email) an_mcp_word(o, "format", "email");
    if (rules && rules->text == AN_RULE_URL) an_mcp_word(o, "format", "uri");
    if (rules && rules->text == AN_RULE_DATE) an_mcp_word(o, "format", "date");
    if (rules && rules->text == AN_RULE_ONE) {
      an_mcp_open(o, "enum", '[');
      for (const char *p = rules->words; *p; p += strcspn(p, "\n"), p += *p == '\n') {
        char one[200];
        snprintf(one, sizeof one, "%.*s", (int)strcspn(p, "\n"), p);
        an_mcp_text(o, an_from_c(one));
      }
      an_json_close(o, ']');
    }
    const char *least = t->kind == AN_TEXT ? "minLength" : "minimum", *most = t->kind == AN_TEXT ? "maxLength" : "maximum";
    if (exact) rules = NULL; // minimum is not for a text
    if (rules && rules->has_min) an_json_put_name(o, least, (int64_t)strlen(least)), an_mcp_number(o, rules->min);
    if (rules && rules->has_max) an_json_put_name(o, most, (int64_t)strlen(most)), an_mcp_number(o, rules->max);
  } else if (t->kind == AN_LIST) {
    an_mcp_word(o, "type", "array");
    an_json_put_name(o, "items", 5);
    an_mcp_schema(o, t->item, NULL, depth + 1);
  } else if (t->kind == AN_ENUM) {
    bool plain = true;
    for (int i = 0; i < t->field_count; i++) plain &= !t->choices[i].field_count;
    if (plain) {
      an_mcp_word(o, "type", "string");
      an_mcp_open(o, "enum", '[');
      for (int i = 0; i < t->field_count; i++) an_mcp_text(o, an_from_c(t->choices[i].name));
      an_json_close(o, ']');
    }
  } else if (t->fields) {
    an_mcp_word(o, "type", "object");
    an_mcp_open(o, "properties", '{');
    for (int i = 0; i < t->field_count; i++) {
      if (t->fields[i].is_private) continue;
      an_json_put_name(o, t->fields[i].name, (int64_t)strlen(t->fields[i].name));
      an_mcp_schema(o, t->fields[i].type, NULL, depth + 1);
    }
    an_json_close(o, '}');
  } else an_mcp_word(o, "type", "object");
  an_json_close(o, '}');
}

static void an_mcp_list(an_json_out *o, const an_web_site *site) {
  an_mcp_open(o, "tools", '[');
  for (int i = 0; i < site->count; i++) {
    const an_web_route *r = &site->routes[i];
    if (!r->tool || r->asks) continue; // an AI cannot say yes for the person
    an_json_open(o, '{');
    an_mcp_word(o, "name", r->tool);
    an_mcp_word(o, "description", r->about);
    an_mcp_open(o, "inputSchema", '{');
    an_mcp_word(o, "type", "object");
    an_mcp_open(o, "properties", '{');
    for (int k = 0; k < r->input_count; k++) {
      an_json_put_name(o, r->inputs[k].name, (int64_t)strlen(r->inputs[k].name));
      an_mcp_schema(o, r->inputs[k].type, r->inputs[k].rules, 0);
    }
    an_json_close(o, '}');
    an_mcp_open(o, "required", '[');
    for (int k = 0; k < r->input_count; k++) if (r->needed >> k & 1) an_mcp_text(o, an_from_c(r->inputs[k].name));
    an_json_close(o, ']');
    an_json_close(o, '}');
    an_json_close(o, '}');
  }
  an_json_close(o, ']');
}

// Runs the tool as a visit of its own address. False when there is no such tool.
static bool an_mcp_call(const an_http_request *r, an_http_response *out, const an_web_site *site, const an_json *params, an_json_out *o) {
  const an_json *name = params ? an_json_find(params, "name", 4) : NULL, *inputs = params ? an_json_find(params, "arguments", 9) : NULL;
  const an_web_route *found = NULL;
  for (int i = 0; name && name->kind == AN_JSON_TEXT && i < site->count; i++)
    if (site->routes[i].tool && !site->routes[i].asks && !site->routes[i].only_talk && an_is_name(name->text, site->routes[i].tool)) found = &site->routes[i];
  if (!found) return false;
  const char *reason = NULL;
  an_str *path = an_from_c(found->path), *body = inputs && inputs->kind == AN_JSON_OBJECT ? an_json_text(inputs, &reason) : an_from_c("{}");
  if (!body) body = an_from_c("{}");
  an_http_request inside = *r;
  an_http_response answer = {.conn = out->conn};
  inside.path = path, inside.body = an_str_view(body), inside.target = an_str_view(path);
  an_web_handle(&inside, &answer, (void *)site);
  int status = answer.status ? answer.status : 200;
  if (status == 401) out->status = 401; // the AI program then knows that it needs a token
  for (int i = 0; i < answer.headers.count; i++) if (an_view_same(an_str_view(answer.headers.items[i].name), an_view_of("retry-after"))) an_http_set_header(out, an_view_of("Retry-After"), an_str_view(answer.headers.items[i].value));
  an_json value;
  an_json_error e;
  bool is_json = answer.body.len && an_json_parse_bytes(answer.body.data, answer.body.len, NULL, &value, &e);
  an_mcp_open(o, "content", '[');
  an_json_open(o, '{');
  an_mcp_word(o, "type", "text");
  an_json_put_name(o, "text", 4);
  if (!answer.body.len) an_mcp_text(o, an_from_c("Done"));
  else if (is_json && value.kind == AN_JSON_TEXT) an_json_put_text(o, value.text);
  else {
    an_str *text = an_new_text(answer.body.len);
    memcpy(text->data, answer.body.data, (size_t)answer.body.len);
    an_mcp_text(o, text);
  }
  an_json_close(o, '}');
  an_json_close(o, ']');
  an_json_put_name(o, "isError", 7);
  an_json_put_bool(o, status >= 400);
  if (is_json) an_json_free(&value);
  an_http_response_free(&answer);
  an_release(path);
  an_release(body);
  return true;
}

static void an_mcp_problem(an_json_out *o, int code, const char *message) {
  an_mcp_open(o, "error", '{');
  an_json_put_name(o, "code", 4);
  an_json_put_int(o, code);
  an_mcp_word(o, "message", message);
  an_json_close(o, '}');
}

// True when this was a message for the tools, and it has its answer.
static bool an_mcp_handle(const an_http_request *r, an_http_response *out, const an_web_site *site) {
  if (!an_view_is(an_str_view(r->path), "/mcp") || !an_view_is(r->method, "POST")) return false;
  bool any = false;
  an_web_call c = {0};
  for (int i = 0; i < site->count; i++) {
    any |= site->routes[i].tool && !site->routes[i].asks && !site->routes[i].only_talk;
    if (!strcmp(site->routes[i].path, "/mcp") && !strcmp(site->routes[i].method, "POST")) return false; // the program has its own
  }
  if (!any) return false;
  an_json ask = {0};
  an_json_error e;
  an_json_out o = {0};
  bool ok = r->body.len <= an_web_setup.max_body && an_json_parse_bytes(r->body.data, r->body.len, NULL, &ask, &e);
  const an_json *method = ok && ask.kind == AN_JSON_OBJECT ? an_json_find(&ask, "method", 6) : NULL, *id = method ? an_json_find(&ask, "id", 2) : NULL;
  const an_json *params = method ? an_json_find(&ask, "params", 6) : NULL;
  if (params && params->kind != AN_JSON_OBJECT) params = NULL;
  if (method && !id) { // only news, such as notifications/initialized
    out->status = 202;
    an_json_free(&ask);
    return true;
  }
  if (an_web_steps && !(method && method->kind == AN_JSON_TEXT && an_is_name(method->text, "tools/call"))) { // a call goes through its own address
    c = (an_web_call){.request = r, .response = out, .site = site};
    an_web_find_address(&c);
    if (!an_web_before(&c, out, true)) {
      an_web_done(&c, out, an_net_ms());
      if (ok) an_json_free(&ask);
      return true;
    }
  }
  out->status = 200;
  an_json_open(&o, '{');
  an_mcp_word(&o, "jsonrpc", "2.0");
  an_json_put_name(&o, "id", 2);
  if (id) an_json_put_tree(&o, id); else an_json_put_null(&o);
  if (!method || method->kind != AN_JSON_TEXT) an_mcp_problem(&o, ok ? -32600 : -32700, ok ? "This is not a JSON-RPC message" : "The JSON is not correct"), out->status = 400;
  else if (an_is_name(method->text, "initialize")) {
    static const char *const known[] = {"2025-11-25", "2025-06-18", "2025-03-26", "2024-11-05"};
    const an_json *version = params ? an_json_find(params, "protocolVersion", 15) : NULL;
    const char *use = known[1];
    for (int i = 0; version && version->kind == AN_JSON_TEXT && i < 4; i++) if (an_is_name(version->text, known[i])) use = known[i];
    an_str *name = an_web_setting("APP_NAME");
    an_mcp_open(&o, "result", '{');
    an_mcp_word(&o, "protocolVersion", use);
    an_mcp_open(&o, "capabilities", '{');
    an_mcp_open(&o, "tools", '{');
    an_json_close(&o, '}');
    an_json_close(&o, '}');
    an_mcp_open(&o, "serverInfo", '{');
    an_json_put_name(&o, "name", 4);
    an_mcp_text(&o, name ? name : an_from_c("asaan"));
    an_mcp_word(&o, "version", an_lang_version);
    an_json_close(&o, '}');
    an_json_close(&o, '}');
  } else if (an_is_name(method->text, "ping")) an_mcp_open(&o, "result", '{'), an_json_close(&o, '}');
  else if (an_is_name(method->text, "tools/list")) {
    an_mcp_open(&o, "result", '{');
    an_mcp_list(&o, site);
    an_json_close(&o, '}');
  } else if (an_is_name(method->text, "tools/call")) {
    an_json_out result = {0};
    an_json_open(&result, '{');
    bool known = an_mcp_call(r, out, site, params, &result);
    an_json_close(&result, '}');
    const char *reason;
    an_str *text = an_json_done(&result, &reason);
    if (known && text) an_json_put_name(&o, "result", 6), an_json_put_own(&o, an_keep(text));
    else an_mcp_problem(&o, known ? -32603 : -32602, known ? "The answer of the tool cannot be sent" : "There is no tool with this name");
    if (text) an_release(text);
  } else an_mcp_problem(&o, -32601, "This server only has tools");
  an_json_close(&o, '}');
  if (ok) an_json_free(&ask);
  const char *reason;
  int status = out->status;
  an_str *text = an_json_done(&o, &reason);
  if (text) an_http_send(out, status, "application/json; charset=utf-8", an_str_view(text)), an_release(text);
  else out->status = 500;
  if (status == 401) an_http_set_header(out, an_view_of("WWW-Authenticate"), an_view_of("Bearer"));
  if (c.request) an_web_done(&c, out, an_net_ms());
  return true;
}
