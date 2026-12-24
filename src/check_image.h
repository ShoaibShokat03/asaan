// Pictures: image.read, image.from, and the parts of a Picture. Part of check.c.

Class picture_class;
static Field picture_width = {.name = "width", .type = &type_int, .class = &picture_class}, picture_height = {.name = "height", .type = &type_int, .class = &picture_class};
static Field picture_data = {.name = "data", .type = &type_bytes, .is_private = true, .class = &picture_class};
static Field picture_x = {.name = "x", .type = &type_float, .is_private = true, .class = &picture_class}, picture_y = {.name = "y", .type = &type_float, .is_private = true, .class = &picture_class};
static Field picture_w = {.name = "w", .type = &type_float, .is_private = true, .class = &picture_class}, picture_h = {.name = "h", .type = &type_float, .is_private = true, .class = &picture_class};
static Field *picture_fields[] = {&picture_width, &picture_height, &picture_data, &picture_x, &picture_y, &picture_w, &picture_h}; // the same as an_picture in runtime/image.h

static void start_picture_class(void) {
  picture_class = (Class){.name = "Picture", .fields = picture_fields, .field_count = 7, .order = 2};
  picture_class.type = named_type("Picture", (Loc){0, 1}, PICTURE_FILE);
  picture_class.type->kind = TY_CLASS;
  picture_class.type->class = &picture_class;
}

#define IMAGE_HELP "Write it like: let picture = try await image.read(\"photo.jpg\"), or for an upload: try await image.from(photo.bytes)"

// image.read(path) and image.from(bytes)
static Type *check_image(Node *n) {
  bool read = !strcmp(n->name, "read"), from = !strcmp(n->name, "from");
  if (!read && !from) {
    check_args_only(n);
    error_at(n->loc2, IMAGE_HELP, "`image` has nothing called `%s`", n->name);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  takes_time(n, text_format("image.%s", n->name));
  if (n->kind != N_METHOD || n->flag || n->declared || n->arg_count != 1 || n->args[0].name) {
    check_args_only(n);
    error_at(n->loc, IMAGE_HELP, "`image.%s` is not used correctly", n->name);
    fail_seen = true;
    return picture_class.type;
  }
  check_arg(n, 0, read ? &type_string : &type_bytes);
  uses_task = uses_std = uses_image = true;
  n->a = NULL;
  can_fail(n, text_format("`image.%s`", n->name));
  return more(n, read ? MORE_IMAGE_READ : MORE_IMAGE_FROM, picture_class.type);
}

// picture.fit(800, 600), crop, save and toBytes. Gives NULL for the fields.
static Type *check_picture_part(Node *n) {
  static const struct { const char *name, *usage; } calls[] = {
    {"fit", "picture.fit(800, 600)"}, {"crop", "picture.crop(200, 200)"},
    {"save", "try await picture.save(\"public/photo.jpg\", quality: 80)"}, {"toBytes", "let data = try await picture.toBytes(\"jpg\", quality: 80)"},
  };
  if (!strcmp(n->name, "width") || !strcmp(n->name, "height")) {
    if (n->kind != N_METHOD) return NULL;
    check_args_only(n);
    error_at(n->loc, text_format("Write only: %s.%s", source_of(n->a), n->name), "`%s` is not a function", n->name);
    return &type_error;
  }
  int call = 0;
  while (call < 4 && strcmp(calls[call].name, n->name)) call++;
  if (call == 4) {
    check_args_only(n);
    error_at(n->loc2, "A `Picture` has: width, height, fit, crop, save and toBytes.", "`Picture` has nothing called `%s`", n->name);
    if (awaited == n) awaited = NULL;
    fail_seen = true;
    return &type_error;
  }
  bool out = call >= 2, right = n->kind == N_METHOD && !n->declared;
  if (out) takes_time(n, text_format("picture.%s", n->name));
  if (out) right = right && (n->arg_count == 1 || (n->arg_count == 2 && n->args[1].name && !strcmp(n->args[1].name, "quality"))) && !n->args[0].name;
  else right = right && n->arg_count == 2 && !n->args[0].name && !n->args[1].name;
  if (!right) {
    check_args_only(n);
    error_at(n->loc, text_format("Write it like: %s", calls[call].usage), "`%s` is not used correctly", n->name);
    fail_seen |= out;
    return &type_error;
  }
  check_arg(n, 0, out ? &type_string : &type_int);
  if (n->arg_count > 1) check_arg(n, 1, &type_int);
  uses_task = uses_std = uses_image = true;
  if (out) can_fail(n, text_format("`picture.%s`", n->name));
  return more(n, (MoreCall)(MORE_IMAGE_FIT + call), call == 2 ? &type_nothing : call == 3 ? &type_bytes : picture_class.type);
}
