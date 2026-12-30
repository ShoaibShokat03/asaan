// Words from PHP, JavaScript and Python, and the way to say them here. Only for help in messages.
// Names that have a ready function here are in library.c.
#include "asaan.h"
#include <string.h>

typedef const char *Pair[2];

static const char *look_up(const Pair *pairs, size_t count, const char *word) {
  for (size_t i = 0; i < count; i++)
    if (!strcmp(pairs[i][0], word)) return pairs[i][1];
  return NULL;
}
#define LOOK_UP(pairs, word) look_up(pairs, sizeof pairs / sizeof *pairs, word)

#define SHOW "Use print(...) to show something."
#define TEXT "To turn a value into text, write: \"{value}\""
#define ASK "Write: let name = input(\"Your name? \")"
#define BUTTON "Write it in html, inside a form: raw(html\"<form method='post' action='/save'><button>Save</button></form>\")"
#define HAS "To see if a name has a value, write: name != null. To see if a map has a key, write: map.has(key)"

const char *help_for_call(const char *name) {
  static const Pair calls[] = {
    {"echo", SHOW}, {"printf", SHOW}, {"println", SHOW}, {"alert", SHOW}, {"puts", SHOW},
    {"range", "To count, write: for i in 1..10 { ... }"},
    {"str", TEXT}, {"string", TEXT}, {"bool", "Compare the value, like: count != 0"},
    {"prompt", ASK}, {"readline", ASK}, {"empty", "Write: name == \"\", or: list.length == 0"}, {"is_null", HAS},
    {"array", "A list looks like: [1, 2, 3]"}, {"list", "A list looks like: [1, 2, 3]"}, {"dict", "A map looks like: { \"Ali\": 90 }"},
    {"sorted", "Write: list.sort()"},
    {"require", "Write at the top: import { total } from \"./shop" LANG_EXT "\""}, {"include", "Write at the top: import { total } from \"./shop" LANG_EXT "\""},
    {"fetch", "See `http` in the guide."}, {"header", "To send the visitor to another page, write: goTo(\"/path\")"},
    {"button", BUTTON}, {"form", BUTTON}, {"img", "Write: raw(html\"<img src='/photo.jpg' alt='A photo'>\")"}, {"image", "Write: raw(html\"<img src='/photo.jpg' alt='A photo'>\")"},
    {"p", "Write: text(\"Hello\")"}, {"paragraph", "Write: text(\"Hello\")"}, {"h1", "Write: heading(\"Notes\")"}, {"a", "Write: link(\"Home\", to: \"/\")"},
    {"assert", "Write a test: test \"name\" { expect(1 + 1 == 2) }"}, {"fail", "Write: fail \"message\""}, {"die", "Write: fail \"message\""}, {"exit", "Write: fail \"message\""},
  };
  return LOOK_UP(calls, name);
}

const char *help_for_name(const char *name) {
  static const Pair names[] = {
    {"True", "Write: true"}, {"False", "Write: false"}, {"TRUE", "Write: true"}, {"FALSE", "Write: false"}, {"None", "Write: null"}, {"NULL", "Write: null"},
    {"nil", "Write: null"}, {"undefined", "Write: null"}, {"self", "Write: this"}, {"pass", "Leave the { } empty."}, {"console", SHOW},
    {"Math", "Write it small, like: math.round(number)"}, {"JSON", "Write: json(value), or: json<Settings>(text)"},
    {"document", "A `page` shows things by itself, with heading(...), text(...) and others."}, {"window", "To go to another page, write: goTo(\"/path\"). A Windows app starts with: window Main() { }"},
    {"process", "To read a setting, write: env(\"NAME\")"}, {"Object", "To go through a map, write: for key, value in map { ... }"},
  };
  return LOOK_UP(names, name);
}

const char *help_for_member(const char *name, const Type *t) {
  static const Pair texts[] = {
    {"strip", "Write: text.trim()"},
    {"format", "Put values inside the text: \"Hello {name}\""},
  };
  static const Pair maps[] = {
    {"containsKey", "Write: map.has(key)"}, {"hasOwnProperty", "Write: map.has(key)"},
  };
  const char *help = t->kind == TY_STRING ? LOOK_UP(texts, name) : t->kind == TY_MAP ? LOOK_UP(maps, name) : NULL;
  return help || strcmp(name, "toString") ? help : TEXT;
}

const char *help_for_type(const char *name) {
#define NUMBERS "Use `int` for whole numbers, `decimal` for money, and `float` for other numbers with a point."
#define LISTS "A list of text is [string]. A list of whole numbers is [int]."
#define MAPS "A map looks like {string: int}. For fixed fields, make a class."
#define ONE_TYPE "Write the types that it can have, like: int | string"
#define EACH "For values that come one by one, write: fn count(to: int): each int { yield 1 }"
  static const Pair types[] = {
    {"number", NUMBERS}, {"Number", NUMBERS}, {"integer", "Write: int"}, {"Integer", "Write: int"}, {"long", "Write: int"}, {"double", "Write: float"}, {"real", "Write: float"},
    {"str", "Write: string"}, {"String", "Write: string"}, {"text", "Write: string"}, {"char", "Write: string"}, {"boolean", "Write: bool"}, {"Boolean", "Write: bool"},
    {"array", LISTS}, {"Array", LISTS}, {"list", LISTS}, {"List", LISTS}, {"dict", MAPS}, {"Map", MAPS}, {"map", MAPS}, {"object", MAPS}, {"Object", MAPS},
    {"byte", "Write: bytes"}, {"Bytes", "Write: bytes"}, {"Buffer", "Write: bytes"}, {"Blob", "Write: bytes"}, {"blob", "Write: bytes"}, {"binary", "Write: bytes"}, {"Uint8Array", "Write: bytes"},
    {"Generator", EACH}, {"Iterator", EACH}, {"Iterable", EACH}, {"generator", EACH}, {"iterator", EACH},
    {"parts", "It is only for an input of a `view`, like: view Panel(content: parts) { box { content() } }"},
    {"any", ONE_TYPE}, {"mixed", ONE_TYPE}, {"void", "Leave it out. A function without a result type gives nothing back."}, {"None", "Leave it out. A function without a result type gives nothing back."},
  };
  return LOOK_UP(types, name);
}

// Parts of the language that are designed but not made. The table of their names is in parser.c.
const char *help_for_planned(const char *word) {
#define PAGE "A page is made on the server, and does not change by itself. For now, use JavaScript: script(js\"alert('Hello')\")"
#define STYLE "Write CSS in a page: stylesheet(css\"h1 { color: green }\")"
  static const Pair now[] = {
    {"server", "Write a `page` or an `api`: then the program is a server. To choose the port, write: app.port(3000)"},
    {"migration", "Change the table with a tool for your database, and then change the class."},
    {"log", "Use print(...)."}, {"time", "To wait, write: await sleep(500)"}, {"db", "Write it like: db.all<Note>(sql\"select * from notes\")"},
    {"view", "Write a function that gives html: fn card(name: string): html { return html\"<b>{name}</b>\" }"},
    {"theme", STYLE}, {"style", STYLE},
    {"state", PAGE}, {"computed", PAGE}, {"load", PAGE}, {"live", PAGE}, {"watch", PAGE}, {"onMount", PAGE}, {"onDestroy", PAGE},
  };
  return LOOK_UP(now, word);
}
