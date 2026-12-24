// The C code of pictures. Part of generate.c. The functions are in runtime/image.h.

static Value call_image(Node *n) {
  static const char *const names[] = {"read", "from", "fit", "crop", "save", "bytes"}; // the order of MoreCall
  const char *name = new_name();
  bool out_of_it = n->op == MORE_IMAGE_SAVE || n->op == MORE_IMAGE_BYTES;
  Value picture = {0}, second = {0};
  if (n->a) picture = value(n->a);
  Value first = value(n->args[0].value);
  if (n->arg_count > 1) second = value(n->args[1].value);
  if (n->op != MORE_IMAGE_SAVE) EMIT("%s %s = (void *)", c_type(n->type), name);
  EMIT("an_image_%s(", names[n->op - MORE_IMAGE_READ]);
  if (!out_of_it) EMIT("%s, ", type_ref(n->type));
  if (n->a) EMIT("(an_head *)%s, ", picture.c);
  EMIT("%s", first.c);
  if (n->a) EMIT(", %s", n->arg_count > 1 ? second.c : "AN_IMAGE_NO_QUALITY");
  EMIT(", %d);\n", place_of(n->loc.pos));
  if (n->arg_count > 1) done_with(second, &type_int);
  done_with(first, n->args[0].value->type);
  if (n->a) done_with(picture, n->a->type);
  if (n->op != MORE_IMAGE_FIT && n->op != MORE_IMAGE_CROP) check_failure();
  return n->op == MORE_IMAGE_SAVE ? (Value){"", PLAIN} : hold(name, n->type);
}
