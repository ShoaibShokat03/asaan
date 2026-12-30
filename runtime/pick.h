// select(...): choices with a value, a group, a second line and a picture, and search. A part of parts.h. form.js makes the box with search.

typedef struct { an_view value, group, detail, picture, text; bool off; } an_pick;

static an_pick an_pick_read(const an_str *s, bool packed) {
  an_pick c = {.value = an_str_view(s), .text = an_str_view(s)};
  if (!packed) return c;
  an_view parts[6] = {{0}}; // value, off, group, detail, picture, text: the same order as in src/pick_check.h
  const char *p = s->data, *end = s->data + s->len;
  for (int i = 0; i < 6; i++) {
    const char *next = i < 5 ? memchr(p, 0x1f, (size_t)(end - p)) : NULL;
    if (!next) next = end;
    parts[i] = (an_view){p, next - p};
    p = next < end ? next + 1 : end;
  }
  return (an_pick){parts[0], parts[2], parts[3], parts[4], parts[5], an_view_is(parts[1], "true")};
}

static bool an_pick_is(an_view v, const an_str *s) { return s && s->len == v.len && !memcmp(s->data, v.data, (size_t)v.len); }

static void an_pick_attribute(an_page *p, const char *name, an_view v) {
  if (!v.len) return;
  an_part_format(p, " %s=\"", name);
  an_page_safe(&p->body, v.data, v.len);
  an_part_put(p, "\"");
}

static void an_pick_option(an_page *p, an_pick c, bool packed, bool chosen) {
  an_part_put(p, "<option");
  if (packed) {
    an_part_put(p, " value=\"");
    an_page_safe(&p->body, c.value.data, c.value.len);
    an_part_put(p, "\"");
    an_pick_attribute(p, "data-an-detail", c.detail);
    an_pick_attribute(p, "data-an-picture", c.picture);
    if (c.off) an_part_put(p, " disabled");
  }
  an_part_put(p, chosen ? " selected>" : ">");
  an_page_safe(&p->body, c.text.data, c.text.len);
  an_part_put(p, "</option>");
}

static void an_part_select(an_page *p, const char *look, const an_str *label, const an_str *name, const an_list *options, const an_str *value, bool required, bool disabled) {
  an_more m = p->field;
  bool back = name && an_form_back() && !an_form_worked(an_form_back()), found = false;
  const an_str *typed = an_form_typed(name);
  if (typed && !m.many) value = typed;
  if (m.search || m.many || m.add) an_web_now->has_form_part = true;
  an_part_field(p, "label", look, label);
  an_part_put(p, "<select class=\"an-input\"");
  an_part_flags(p, name, required, disabled);
  if (m.many) an_part_put(p, " multiple");
  if (m.search || m.add) an_part_put(p, " data-an-search");
  if (m.many) an_part_put(p, " data-an-many");
  if (m.add) an_part_put(p, " data-an-add");
  if (m.placeholder) an_ui_attribute(p, "data-an-hint", m.placeholder);
  an_part_put(p, ">");
  if (!m.many && (m.placeholder || ((required || m.search || m.add) && !value))) { // then the visitor must choose
    an_part_put(p, "<option value=\"\">");
    if (m.placeholder) an_part_safe(p, m.placeholder);
    an_part_put(p, "</option>");
  }
  an_view group = {0};
  for (int64_t from = 0; from < options->len; from++) {
    an_pick first = an_pick_read(an_part_texts(options)[from], m.packed_);
    bool seen = false;
    for (int64_t i = 0; i < from && first.group.len && !seen; i++) {
      an_view g = an_pick_read(an_part_texts(options)[i], m.packed_).group;
      seen = g.len == first.group.len && !memcmp(g.data, first.group.data, (size_t)g.len);
    }
    if (seen) continue; // it stands under its group already
    group = first.group;
    if (group.len) an_part_put(p, "<optgroup label=\""), an_page_safe(&p->body, group.data, group.len), an_part_put(p, "\">");
    for (int64_t i = from; i < options->len; i++) {
      an_pick c = an_pick_read(an_part_texts(options)[i], m.packed_);
      if (i > from && (!group.len || c.group.len != group.len || memcmp(c.group.data, group.data, (size_t)group.len))) { if (!group.len) break; continue; }
      bool chosen = false;
      if (!m.many) chosen = an_pick_is(c.value, value);
      else if (back) {
        an_str *one = an_new_text(c.value.len);
        memcpy(one->data, c.value.data, (size_t)c.value.len);
        chosen = an_form_had(name, one);
        an_release(one);
      } else for (int64_t k = 0; m.values && k < m.values->len && !chosen; k++) chosen = an_pick_is(c.value, an_part_texts(m.values)[k]);
      found |= chosen;
      an_pick_option(p, c, m.packed_, chosen);
    }
    if (group.len) an_part_put(p, "</optgroup>");
  }
  if (!m.many && !found && value && value->len && (m.add || (m.rules_ && strstr(m.rules_->data, "data-an-from")))) // it is not under the first ones
    an_pick_option(p, (an_pick){.value = an_str_view(value), .text = an_str_view(m.valueText && !typed ? m.valueText : value)}, true, true);
  an_part_put(p, "</select>");
  an_part_under(p, name, value);
  an_part_close(p, "</label>\n");
}
