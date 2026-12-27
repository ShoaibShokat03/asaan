// phone.place() of a phone app gives an object with these fields. Part of check.c.

Class place_class;
static Field place_latitude = {.name = "latitude", .type = &type_float, .class = &place_class};
static Field place_longitude = {.name = "longitude", .type = &type_float, .class = &place_class};
static Field place_within = {.name = "within", .type = &type_int, .class = &place_class}; // so many meters it can be wrong
static Field *place_fields[] = {&place_latitude, &place_longitude, &place_within};

static void start_place_class(void) {
  place_class = (Class){.name = "PhonePlace", .fields = place_fields, .field_count = 3, .order = 3};
  place_class.type = named_type("PhonePlace", (Loc){0, 1}, JSON_FILE);
  place_class.type->kind = TY_CLASS;
  place_class.type->class = &place_class;
}
