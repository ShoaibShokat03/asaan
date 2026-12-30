// Test data: testData { add 50 User }. Only in `asaan testdata` and `asaan test`, never in a finished program.
// The same number gives the same rows. Emails are at example.com, which belongs to nobody.

typedef struct { const char *text, *latin; } an_samples_name;
typedef struct {
  an_samples_name first[6], last[6];
  const char *city[3], *country, *currency, *language;
  bool family_first; // and no space between them
} an_samples_land;

static const an_samples_land an_samples_lands[] = {
  {{{"Emma", "emma"}, {"Oliver", "oliver"}, {"Grace", "grace"}, {"Jack", "jack"}, {"Lily", "lily"}, {"Harry", "harry"}}, {{"Smith", "smith"}, {"Taylor", "taylor"}, {"Brown", "brown"}, {"Wilson", "wilson"}, {"Evans", "evans"}, {"Walker", "walker"}}, {"London", "Leeds", "Bristol"}, "United Kingdom", "GBP", "en"},
  {{{"علی", "ali"}, {"عائشہ", "ayesha"}, {"حسن", "hassan"}, {"فاطمہ", "fatima"}, {"بلال", "bilal"}, {"زینب", "zainab"}}, {{"خان", "khan"}, {"احمد", "ahmed"}, {"ملک", "malik"}, {"بٹ", "butt"}, {"قریشی", "qureshi"}, {"شیخ", "sheikh"}}, {"لاہور", "کراچی", "اسلام آباد"}, "پاکستان", "PKR", "ur"},
  {{{"Lucía", "lucia"}, {"Mateo", "mateo"}, {"Sofía", "sofia"}, {"José", "jose"}, {"Carmen", "carmen"}, {"Álvaro", "alvaro"}}, {{"García", "garcia"}, {"Muñoz", "munoz"}, {"López", "lopez"}, {"Pérez", "perez"}, {"Ruiz", "ruiz"}, {"Ibáñez", "ibanez"}}, {"Madrid", "Sevilla", "Málaga"}, "España", "EUR", "es"},
  {{{"محمد", "mohammed"}, {"ليلى", "layla"}, {"يوسف", "youssef"}, {"مريم", "maryam"}, {"عمر", "omar"}, {"نور", "nour"}}, {{"المصري", "almasri"}, {"حداد", "haddad"}, {"منصور", "mansour"}, {"صالح", "saleh"}, {"خليل", "khalil"}, {"ناصر", "nasser"}}, {"القاهرة", "الإسكندرية", "الجيزة"}, "مصر", "EGP", "ar"},
  {{{"Jürgen", "juergen"}, {"Anna", "anna"}, {"Lukas", "lukas"}, {"Käthe", "kaethe"}, {"Felix", "felix"}, {"Mia", "mia"}}, {{"Müller", "mueller"}, {"Schäfer", "schaefer"}, {"Weiß", "weiss"}, {"Koch", "koch"}, {"Krüger", "krueger"}, {"Vogel", "vogel"}}, {"Berlin", "Köln", "München"}, "Deutschland", "EUR", "de"},
  {{{"राहुल", "rahul"}, {"प्रिया", "priya"}, {"अमित", "amit"}, {"अनीता", "anita"}, {"विजय", "vijay"}, {"सुनीता", "sunita"}}, {{"शर्मा", "sharma"}, {"वर्मा", "verma"}, {"गुप्ता", "gupta"}, {"सिंह", "singh"}, {"पटेल", "patel"}, {"मेहता", "mehta"}}, {"दिल्ली", "मुंबई", "जयपुर"}, "भारत", "INR", "hi"},
  {{{"伟", "wei"}, {"芳", "fang"}, {"敏", "min"}, {"静", "jing"}, {"磊", "lei"}, {"秀英", "xiuying"}}, {{"王", "wang"}, {"李", "li"}, {"张", "zhang"}, {"刘", "liu"}, {"陈", "chen"}, {"杨", "yang"}}, {"北京", "上海", "广州"}, "中国", "CNY", "zh", true},
  {{{"Zeynep", "zeynep"}, {"Çağlar", "caglar"}, {"Elif", "elif"}, {"Işıl", "isil"}, {"Emre", "emre"}, {"Gökhan", "gokhan"}}, {{"Yılmaz", "yilmaz"}, {"Şahin", "sahin"}, {"Demir", "demir"}, {"Öztürk", "ozturk"}, {"Kaya", "kaya"}, {"Doğan", "dogan"}}, {"İstanbul", "İzmir", "Ankara"}, "Türkiye", "TRY", "tr"},
};
#define AN_SAMPLES_COUNT(list) ((int)(sizeof(list) / sizeof *(list)))

static const char *const an_samples_looks[] = {"Green", "Small", "Warm", "Blue", "Fresh", "Light", "Old", "Soft", "Round", "Quiet", "Red", "Simple"};
static const char *const an_samples_things[] = {"Tea", "Lamp", "Chair", "Bag", "Cup", "Book", "Table", "Clock", "Bread", "Shirt", "Garden", "Bottle"};
static const char *const an_samples_lines[] = {
  "This is a line of test data.", "It arrived two days early.", "The colour is a little darker than in the picture.", "We use it every day.",
  "Please call before you come.", "It fits on a small table.", "My family likes it a lot.", "Can you send one more?", "The box was open, but nothing was missing.",
  "یہ آزمائشی تحریر ہے۔", "Größe und Farbe passen gut.", "هذا نص للتجربة.",
};
static const char *const an_samples_streets[] = {"Market Street", "Station Road", "Mall Road", "Garden Lane", "River Street", "School Road"};

static bool an_samples_same; // random.int(...) in the test data also gives the same each time
static struct {
  uint64_t state;
  const an_db_table *table;
  const an_type *object;
  int64_t *ids[AN_DB_MAX_FIELDS], count[AN_DB_MAX_FIELDS]; // the rows that a field can point to
  const an_samples_land *land; // of this row, so that its name, email and city belong together
  const an_samples_name *first, *last;
} an_samples;

static uint64_t an_samples_next(void) { // splitmix64
  uint64_t z = an_samples.state += 0x9E3779B97F4A7C15u;
  z = (z ^ z >> 30) * 0xBF58476D1CE4E5B9u;
  z = (z ^ z >> 27) * 0x94D049BB133111EBu;
  return z ^ z >> 31;
}
static __attribute__((unused)) void an_samples_fill(void *out, size_t len) {
  for (unsigned char *p = out; len--; p++) *p = (unsigned char)an_samples_next();
}
static int64_t an_samples_int(int64_t from, int64_t to) { return from + (int64_t)(an_samples_next() % (uint64_t)(to - from + 1)); }
#define an_samples_pick(list) (list)[an_samples_int(0, AN_SAMPLES_COUNT(list) - 1)]

// Is one of these words in the name of a column? `first_name` has "first" and "name".
static bool an_samples_is(const char *column, const char *words) {
  for (const char *p = column; *p;) {
    size_t len = strcspn(p, "_");
    for (const char *w = words; *w;) {
      size_t n = strcspn(w, " ");
      if (n == len && !memcmp(p, w, n)) return true;
      w += n + (w[n] == ' ');
    }
    p += len + (p[len] == '_');
  }
  return false;
}

static bool an_samples_people(const an_db_table *t) {
  if (an_samples_is(t->name, "user users customer customers person people member members student students teacher teachers employee employees contact contacts author authors patient patients guest guests client clients driver drivers")) return true;
  for (int i = 0; i < t->count; i++) if (an_samples_is(t->fields[i].name, "email phone mobile birthday")) return true;
  return false;
}

// The text, the end that it always has, and at a second try a number between them. Never longer than `max` letters.
static an_str *an_samples_text(const char *text, const char *end, const char *between, int tries, int64_t max) {
  char number[32] = "";
  size_t letters = 0, bytes = 0, space = 0;
  if (tries) {
    int64_t most = 10;
    for (int i = 0; i < tries && i < 8; i++) most *= 10;
    snprintf(number, sizeof number, "%s%lld", between, (long long)an_samples_int(1, most - 1));
  }
  if (max && (int64_t)(strlen(end) + strlen(number)) >= max) end = "", number[max < 31 ? max : 31] = 0;
  int64_t room = max ? max - (int64_t)strlen(end) - (int64_t)strlen(number) : INT32_MAX;
  while (text[bytes] && (int64_t)letters < room) {
    if (text[bytes] == ' ') space = bytes;
    do bytes++; while ((text[bytes] & 0xC0) == 0x80);
    letters++;
  }
  if (text[bytes] && text[bytes] != ' ' && space) bytes = space; // no half words
  an_db_buf b = {0};
  an_db_put(&b, text, bytes), an_db_puts(&b, number), an_db_puts(&b, end);
  return an_db_finish(&b);
}

static an_str *an_samples_words(const an_db_table *t, const an_db_field *f, int tries) {
  const char *name = f->name, *first = an_samples.first->text, *last = an_samples.last->text;
  const an_samples_land *land = an_samples.land;
  const char *look = an_samples_pick(an_samples_looks), *thing = an_samples_pick(an_samples_things);
  int64_t max = f->max;
  char b[600], low[40];
  if (f->secret || an_samples_is(name, "password hash token secret key")) { // nobody can sign in with it
    int len = max && max < 32 ? (int)max : 32;
    for (int i = 0; i < len; i++) b[i] = "abcdefghijklmnopqrstuvwxyz0123456789"[an_samples_int(0, 35)];
    b[len] = 0;
    return an_from_c(b);
  }
  if (an_samples_is(name, "email mail")) {
    snprintf(b, sizeof b, "%s.%s", an_samples.first->latin, an_samples.last->latin);
    return an_samples_text(b, "@example.com", "", tries, max);
  }
  if (an_samples_is(name, "url website link homepage image photo avatar picture logo")) {
    snprintf(b, sizeof b, "https://example.com/%s", thing);
    for (char *p = b; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    return an_samples_text(b, "", "-", tries, max);
  }
  if (an_samples_is(name, "phone mobile tel telephone fax")) { // 555-01xx is kept free for examples
    snprintf(b, sizeof b, "+1 %d 555 01%02d", (int)an_samples_int(200, 999), (int)an_samples_int(0, 99));
    return an_samples_text(b, "", "", 0, max);
  }
  if (an_samples_is(name, "username login nickname nick handle")) {
    snprintf(b, sizeof b, "%s%d", an_samples.first->latin, (int)an_samples_int(10, 99));
    return an_samples_text(b, "", "", tries, max);
  }
  if (an_samples_is(name, "slug")) {
    snprintf(b, sizeof b, "%s-%s", look, thing);
    for (char *p = b; *p; p++) if (*p >= 'A' && *p <= 'Z') *p += 32;
    return an_samples_text(b, "", "-", tries, max);
  }
  if (an_samples_is(name, "city town")) return an_samples_text(land->city[an_samples_int(0, 2)], "", " ", tries, max);
  if (an_samples_is(name, "country")) return an_samples_text(land->country, "", " ", tries, max);
  if (an_samples_is(name, "currency")) return an_samples_text(land->currency, "", "", tries, max);
  if (an_samples_is(name, "language locale lang")) return an_samples_text(land->language, "", "", tries, max);
  if (an_samples_is(name, "zip postcode postal")) {
    snprintf(b, sizeof b, "%05d", (int)an_samples_int(10000, 99999));
    return an_samples_text(b, "", "", 0, max);
  }
  if (an_samples_is(name, "address street")) {
    snprintf(b, sizeof b, "%d %s", (int)an_samples_int(1, 150), an_samples_pick(an_samples_streets));
    return an_samples_text(b, "", " ", tries, max);
  }
  if (an_samples_is(name, "color colour")) {
    snprintf(b, sizeof b, "#%06x", (int)an_samples_int(0, 0xFFFFFF));
    return an_samples_text(b, "", "", 0, max);
  }
  if (an_samples_is(name, "code sku number reference barcode")) {
    snprintf(b, sizeof b, "%c%c%d", (char)an_samples_int('A', 'Z'), (char)an_samples_int('A', 'Z'), (int)an_samples_int(1000, 9999));
    return an_samples_text(b, "", "", tries, max);
  }
  if (an_samples_is(name, "company organization organisation shop firm")) {
    snprintf(b, sizeof b, "%s %s", look, thing);
    return an_samples_text(b, " Ltd", " ", tries, max);
  }
  if (an_samples_is(name, "first given")) return an_samples_text(first, "", " ", tries, max);
  if (an_samples_is(name, "last family surname")) return an_samples_text(last, "", " ", tries, max);
  if (an_samples_is(name, "author customer owner contact person student teacher guest sender receiver") || (an_samples_is(name, "name fullname") && an_samples_people(t))) {
    if (land->family_first) snprintf(b, sizeof b, "%s%s", last, first);
    else snprintf(b, sizeof b, "%s %s", first, last);
    return an_samples_text(b, "", " ", tries, max);
  }
  if (an_samples_is(name, "text body content description bio about message comment note notes review answer question details summary")) {
    int lines = (int)an_samples_int(1, 3);
    b[0] = 0;
    for (int i = 0; i < lines; i++) {
      size_t len = strlen(b);
      snprintf(b + len, sizeof b - len, "%s%s", i ? " " : "", an_samples_pick(an_samples_lines));
    }
    return an_samples_text(b, "", " ", tries, max);
  }
  if (an_samples_is(name, "name title subject headline label product item")) {
    snprintf(b, sizeof b, "%s %s", look, thing);
    return an_samples_text(b, "", " ", tries, max);
  }
  snprintf(low, sizeof low, "%s", thing);
  low[0] += 32;
  return an_samples_text(low, "", " ", tries, max);
}

static int64_t an_samples_whole(const char *name, int tries) {
  if (tries) return an_samples_int(1, 1000000000);
  if (an_samples_is(name, "stars rating score")) return an_samples_int(1, 5);
  if (an_samples_is(name, "age")) return an_samples_int(18, 80);
  if (an_samples_is(name, "year")) return an_samples_int(2000, 2026);
  if (an_samples_is(name, "month")) return an_samples_int(1, 12);
  if (an_samples_is(name, "day")) return an_samples_int(1, 28);
  if (an_samples_is(name, "hour")) return an_samples_int(0, 23);
  if (an_samples_is(name, "minute minutes")) return an_samples_int(0, 59);
  if (an_samples_is(name, "quantity amount")) return an_samples_int(1, 10);
  if (an_samples_is(name, "price cost total salary")) return an_samples_int(1, 500);
  return an_samples_int(1, 100);
}

static double an_samples_part(const char *name) { // with two digits after the point
  double most = an_samples_is(name, "latitude lat") ? 60 : an_samples_is(name, "longitude lng lon") ? 180 : an_samples_is(name, "stars rating score") ? 4 : an_samples_is(name, "tax rate percent discount") ? 25 : 200;
  bool both = most == 60 || most == 180;
  return (double)an_samples_int(both ? (int64_t)-most * 100 : 100, (int64_t)(most == 4 ? 5 : most) * 100) / 100;
}

static int64_t an_samples_time(const char *name) {
  int64_t today = an_data_now(AN_DB_INT).i / 86400000, day;
  if (an_samples_is(name, "birth birthday birthdate born")) return (today - an_samples_int(18 * 366, 80 * 365)) * 86400000;
  if (an_samples_is(name, "end ends until expires expiry due deadline start starts next delivery")) day = an_samples_int(1, 60);
  else day = -an_samples_int(1, 365);
  return (today + day) * 86400000 + an_samples_int(0, 24 * 60 - 1) * 60000;
}

// type Percent = int min 0 max 100
static bool an_samples_ruled(const an_type *type, const an_db_field *f, int tries, an_db_value *out, an_db_error *e) {
  const an_rules *r = type->rules;
  an_dec low = r->has_min ? r->min : r->has_max && r->max < 0 ? r->max - 100 * AN_ONE : 0, high = r->has_max ? r->max : low + 100 * AN_ONE;
  char b[400];
  if (type->kind == AN_TEXT) {
    an_str *s = an_samples_words(an_samples.table, f, tries);
    if (r->email && !an_rules_email(s->data, s->len)) {
      char mail[60];
      snprintf(mail, sizeof mail, "person%lld@example.com", (long long)an_samples_int(1, 1000000));
      an_release(s), s = an_from_c(mail);
    }
    if (r->text && !an_rules_ok(r, type, &s, b, sizeof b)) {
      char one[600];
      an_rule_make(r->text, r->words, r->from, r->until, (int64_t)(low / AN_ONE), r->has_max ? (int64_t)(high / AN_ONE) : 0, (uint64_t)an_samples_int(1, 1000000), one, sizeof one);
      an_release(s), s = an_from_c(one);
    }
    while (!r->email && !r->text && !an_rules_ok(r, type, &s, b, sizeof b)) { // longer or shorter, letter by letter
      int64_t want = (int64_t)((an_text_length(s) * AN_ONE < low ? low : high) / AN_ONE), have = 0;
      if (want > 10000) want = 10000;
      an_str *made = an_new_text(want);
      for (; have < want; have++) made->data[have] = have < s->len && (unsigned char)s->data[have] < 128 && s->data[have] != ' ' ? s->data[have] : (char)('a' + have % 26);
      an_release(s), s = made;
    }
    if (!an_rules_ok(r, type, &s, b, sizeof b)) return an_release(s), an_db_fail(e, AN_DB_BAD_USE, "Asaan cannot make up a value for `%s`. Write it yourself", f->name);
    return *out = an_db_text(s), true;
  }
  if (high - low > 1000000 * AN_ONE) high = low + 1000000 * AN_ONE;
  if (type->kind == AN_INT) {
    int64_t n = an_samples_int((int64_t)(low / AN_ONE), (int64_t)(high / AN_ONE)), from = r->has_min ? (int64_t)(low / AN_ONE) : 0;
    if (r->has_step) n = from + (n - from) / (int64_t)(r->step / AN_ONE) * (int64_t)(r->step / AN_ONE);
    *out = an_db_int(n);
    return true;
  }
  an_dec part = (high - low) / 1000, value = low + part * an_samples_int(0, 1000);
  *out = type->kind == AN_FLOAT ? an_db_float((double)value / 1e12) : an_db_decimal(value);
  return true;
}

static bool an_samples_value(int k, int tries, an_db_value *out, an_db_error *e) {
  const an_db_table *t = an_samples.table;
  const an_db_field *f = &t->fields[k];
  const an_type *type = f->value;
  bool empty = f->nullable && !an_samples_is(f->name, "email name") && an_samples_int(1, 5) == 1;
  *out = an_db_null();
  if (f->references) {
    int64_t count = an_samples.count[k];
    if (count) { if (!empty) *out = an_db_int(an_samples.ids[k][an_samples_int(0, count - 1)]); return true; }
    return f->nullable || an_db_fail(e, AN_DB_BAD_USE, "Each row of `%s` needs a row of `%s` in `%s`, and there is none yet. Add some first, in a line above this one", t->name, f->references, f->name);
  }
  if (empty) return true;
  if (type->rules) return an_samples_ruled(type, f, tries, out, e);
  switch (type->kind) {
    case AN_BOOL: *out = an_db_bool(!an_samples_is(f->name, "admin blocked banned deleted disabled hidden spam") && an_samples_int(0, 1)); return true;
    case AN_INT: *out = an_db_int(an_samples_whole(f->name, tries)); return true;
    case AN_FLOAT: *out = an_db_float(an_samples_part(f->name)); return true;
    case AN_DECIMAL: *out = an_db_decimal((an_dec)llround(an_samples_part(f->name) * 100) * (AN_ONE / 100)); return true;
    case AN_TIME: *out = an_db_int(an_samples_time(f->name)); return true;
    case AN_TEXT: *out = an_db_text(an_samples_words(t, f, tries)); return true;
    case AN_LIST: *out = an_db_text(an_from_c("[]")); return true;
    case AN_MAP: *out = an_db_text(an_from_c("{}")); return true;
    case AN_ENUM: {
      const an_choice *c = &type->choices[an_samples_int(0, type->field_count - 1)];
      if (!c->field_count) *out = an_db_text(an_from_c(c->name));
      return true;
    }
    default: return true;
  }
}

// Memory of the program itself: that of a task is gone when a test ends.
static int64_t *an_samples_ids(int64_t *old, int64_t count) {
#ifdef AN_TASK_H
  an_owner *owner = an_owner_use(NULL);
#endif
  free(old);
  int64_t *ids = count ? an_db_zeroed(count, sizeof *ids) : NULL;
#ifdef AN_TASK_H
  an_owner_use(owner);
#endif
  return ids;
}

// One line of testData { }. `line` makes that two lines with the same class get other rows.
static void an_samples_start(const an_db_table *t, const an_type *object, int64_t number, int line) {
  for (int i = 0; i < AN_DB_MAX_FIELDS; i++) an_samples.ids[i] = an_samples_ids(an_samples.ids[i], 0), an_samples.count[i] = 0;
  an_samples.state = (uint64_t)number * 0x9E3779B97F4A7C15u ^ (uint64_t)(line + 1) << 40;
  an_samples.table = t;
  an_samples.object = object;
  an_samples_same = true;
  for (int k = 0; k < t->count; k++) {
    const an_db_field *f = &t->fields[k];
    an_db_rows rows = {0};
    an_db_error e = {0};
    if (!f->references) continue;
    bool ok = an_data_do(&rows, NULL, &e, "select %n from %n order by 1 desc limit 10000", f->references_field, f->references);
    an_samples.ids[k] = an_samples_ids(NULL, rows.count);
    for (int64_t i = 0; ok && i < rows.count; i++) ok = an_db_read_int(&rows, i, 0, &an_samples.ids[k][i], &e);
    an_samples.count[k] = ok ? rows.count : 0;
    an_db_rows_free(&rows);
    an_db_error_free(&e); // then there are no rows to point to, and that is said when a row needs one
  }
}

// Is there a row already with these values? A field that is null never counts.
static bool an_samples_taken(const an_db_table *t, const int *fields, int count, const an_db_value *all) {
  an_data_sql s = {.base = &an_db_main};
  an_db_rows rows = {0};
  an_db_error e = {0};
  for (int i = 0; i < count; i++) if (all[fields[i]].type == AN_DB_NULL) return false;
  an_data_put(&s, "select 1 from "), an_data_put_name(&s, t->name);
  for (int i = 0; i < count; i++) an_data_put(&s, i ? " and " : " where "), an_data_put_name(&s, t->fields[fields[i]].name), an_data_put(&s, " = "), an_data_put_value(&s, all[fields[i]]);
  an_data_put(&s, " limit 1");
  bool taken = an_data_go(&s, &rows, 1, NULL, &e) && rows.count;
  an_db_rows_free(&rows);
  an_db_error_free(&e);
  return taken;
}

// Makes other values for a rule such as unique(userId, slug), until the row is new.
static bool an_samples_unique(const int *fields, int count, const bool *given, an_db_value *all, an_db_error *e) {
  const an_db_table *t = an_samples.table;
  bool can = false;
  for (int i = 0; i < count; i++) can |= !given[fields[i]];
  for (int tries = 1; can && an_samples_taken(t, fields, count, all); tries++) {
    if (tries > 200) return an_db_fail(e, AN_DB_REFUSED, "No new value was found for `%s` in `%s`, and two rows cannot have the same. Add fewer rows", t->fields[fields[count - 1]].name, t->name);
    for (int i = 0; i < count; i++) {
      int k = fields[i];
      if (given[k]) continue;
      if (an_db_has_text(&all[k])) an_release(all[k].s);
      if (!an_samples_value(k, tries, &all[k], e)) return false;
    }
  }
  return true;
}

static void an_samples_add(int count, const int *fields, const an_db_value *values, int line) {
  const an_db_table *t = an_samples.table;
  an_db_value all[AN_DB_MAX_FIELDS], sent[AN_DB_MAX_FIELDS];
  bool given[AN_DB_MAX_FIELDS] = {0}, left[AN_DB_MAX_FIELDS] = {0}; // left: the database, or an_data_insert, fills it in
  int places[AN_DB_MAX_FIELDS], n = 0;
  an_db_error e = {0};
  bool ok = true;
  an_samples.land = &an_samples_pick(an_samples_lands);
  an_samples.first = &an_samples_pick(an_samples.land->first);
  an_samples.last = &an_samples_pick(an_samples.land->last);
  for (int k = 0; k < t->count; k++) all[k] = an_db_null(), left[k] = t->fields[k].automatic || t->fields[k].now;
  for (int i = 0; i < count; i++) all[fields[i]] = values[i], given[fields[i]] = true;
  for (int k = 0; ok && k < t->count; k++) if (!given[k] && !left[k]) ok = an_samples_value(k, 0, &all[k], &e);
  for (int k = 0; ok && k < t->count; k++) if (t->fields[k].unique && !left[k]) ok = an_samples_unique(&k, 1, given, all, &e);
  for (int i = 0; ok && i < t->index_count; i++) if (t->indexes[i].unique) {
    bool known = true;
    for (int k = 0; k < t->indexes[i].count; k++) known &= !left[t->indexes[i].fields[k]] || given[t->indexes[i].fields[k]];
    if (known) ok = an_samples_unique(t->indexes[i].fields, t->indexes[i].count, given, all, &e);
  }
  for (int k = 0; k < t->count; k++) if (given[k] || !left[k]) places[n] = k, sent[n++] = all[k];
  if (!ok) an_data_fail(&an_db_main, &e, line);
  else {
    void *row = an_data_insert(&an_db_main, an_samples.object, t, n, places, sent, line);
    if (row) an_drop(row);
  }
  for (int k = 0; k < t->count; k++) if (!given[k] && an_db_has_text(&all[k])) an_release(all[k].s);
}

// ---------- asaan testdata site.an ----------

typedef struct { const an_db_table *table; int count; } an_samples_line;

static bool an_samples_again(const an_samples_line *lines, int i) { // the same table as in a line before it
  for (int k = 0; k < i; k++) if (lines[k].table == lines[i].table) return true;
  return false;
}
static int an_samples_rows(const an_samples_line *lines, int count, int i) {
  int rows = 0;
  for (int k = i; k < count; k++) if (lines[k].table == lines[i].table) rows += lines[k].count;
  return rows;
}

static __attribute__((unused)) void an_samples_ask(const an_samples_line *lines, int count, bool yes) {
  bool any = false;
  for (int i = 0; i < count; i++) {
    an_db_rows rows = {0};
    an_db_error e = {0};
    int64_t there = 0;
    if (an_samples_again(lines, i)) continue;
    if (!an_data_do(&rows, NULL, &e, "select count(*) from %n", lines[i].table->name) || !an_db_read_int(&rows, 0, 0, &there, &e)) an_data_stop(&e);
    an_db_rows_free(&rows);
    if (!there || yes) continue;
    if (!any) printf("There are rows already in this database (%s %s):\n", an_db_names[an_data_kind], an_db_main.place);
    any = true;
    printf("  %s has %lld, and gets %d more\n", lines[i].table->name, (long long)there, an_samples_rows(lines, count, i));
  }
  if (!any) return;
  printf("Test data does not belong in the database of a real website. Nothing is deleted. Add it? (y/n) ");
  fflush(stdout);
  char answer[16] = "";
  if (fgets(answer, sizeof answer, stdin) && (answer[0] == 'y' || answer[0] == 'Y')) return;
  printf("\nNothing was added. To add it without this question: --yes\n");
  fflush(stdout);
  exit(1);
}

static __attribute__((unused)) void an_samples_done(const an_samples_line *lines, int count, int number, const char *file) {
  for (int i = 0; i < count; i++) if (!an_samples_again(lines, i)) {
    int rows = an_samples_rows(lines, count, i);
    printf("Added %d row%s to %s\n", rows, rows == 1 ? "" : "s", lines[i].table->name);
  }
  printf("The same rows again, in an empty database: asaan testdata %s %d\n", file, number);
}
