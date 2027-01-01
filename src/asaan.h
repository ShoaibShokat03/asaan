// Shared definitions for the compiler.
#ifndef AN_H
#define AN_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "../runtime/rules.h"

// The name of the command and of the files.
#define LANG "asaan"
#define LANG_EXT ".an"
#define LANG_VERSION "0.9.5"

#ifdef __MINGW32__
#define AN_PRINTF gnu_printf
#else
#define AN_PRINTF printf
#endif

// ---------- Memory and text ----------
// All compiler memory comes from one arena and is freed together.

void *mem(size_t size);
void mem_free_all(void);
char *text_copy(const char *s, size_t len);
char *text_format(const char *fmt, ...) __attribute__((format(AN_PRINTF, 1, 2)));

typedef struct {
  char *data;
  size_t len, cap;
} Buf;

void buf_add(Buf *b, const char *s, size_t len);
void buf_text(Buf *b, const char *s);
void buf_format(Buf *b, const char *fmt, ...) __attribute__((format(AN_PRINTF, 2, 3)));

// Growing arrays: LIST_ADD(items, count, capacity, value)
#define LIST_ADD(items, n, cap, value)                                    \
  do {                                                                    \
    if ((n) == (cap)) {                                                   \
      int new_cap = (cap) ? (cap) * 2 : 8;                                \
      void *grown = mem(sizeof(*(items)) * (size_t)new_cap);              \
      if (n) __builtin_memcpy(grown, (items), sizeof(*(items)) * (size_t)(n)); \
      (items) = grown;                                                    \
      (cap) = new_cap;                                                    \
    }                                                                     \
    (items)[(n)++] = (value);                                             \
  } while (0)

// ---------- Source and errors ----------

typedef struct {
  int pos, len;
} Loc;

// The text of all files of a program, one after another with a zero between them. So a Loc
// also says which file it is in.
typedef struct {
  const char *path; // of the main file
  const char *text;
  int len;
} Source;

typedef struct {
  const char *path; // for messages
  const char *name; // seen from the folder of the main file, such as parts/shop.an
  int start, end;   // in source.text
  int *lines, line_count, line_cap; // where each line starts
} SourceFile;

extern Source source;
extern SourceFile *files; // the first one is the main file
extern int file_count;
int file_of(int pos);
unsigned long long text_mark(int from, int to, unsigned long long with); // the same number for the same text of the program, on every system
int add_file(const char *path, const char *name, const char *text, int len);

// Reads a file for `import`. `name` is seen from the folder of the main file. Gives NULL and
// a `problem` when it cannot be used. The command line sets this.
typedef const char *(*ReadImport)(const char *name, int *len, const char **problem);
extern ReadImport read_import;
// Is there such a C library? `is_system`: one of Windows. NULL: nobody looks. The command line sets it.
extern bool (*library_exists)(const char *name, bool is_system);
extern const char *file_tip; // help for a file that is not there, or NULL. Set by `read_import`
extern int program_top; // the letters of the folder of the program in the path given to `compile`. 0: the folder of the file itself

extern Buf error_text;
extern int error_count;
extern const char *error_note; // comes after every message, such as "(in firstOr<int>)", or NULL
// The same errors and warnings one by one, for editors.
typedef struct { Loc loc; const char *message, *help; bool is_warning, only_one; } Problem; // only_one: no other name is as close as the one in "Did you mean"
typedef struct { Loc loc; const char *text; bool sure; } CodeRepair; // put `text` in the place of `loc`
typedef struct { const char *code, *part, *topic, *why; } Mistake; // part: these words are in the message
bool repair_of(const Problem *p, CodeRepair *r); // repair.c
const Mistake *mistake_of(const char *message); // or NULL
const Mistake *mistake_called(const char *code);
void forget_parts(void); // needed_tests.c: the tests that a change cannot affect
void add_top_part(int from, int to); // one thing at the top of a file
bool is_outside_word(const char *word); // editor.c
const char *tests_to_keep(const char *passed);
extern const char *tests_before;
extern int tests_left_out;
void say_codes(void); // after the errors: where more about them is
extern bool closest_is_alone; // of the last search with `closer`
// The guide inside the program, made by tools/embed.c. The last one has no name.
typedef struct { const char *name, *title, *note, *group, *text; } GuidePage;
extern const GuidePage guide_pages[];
extern Problem *problems;
extern int problem_count;

int line_of(int pos); // in its own file
int place_of(int pos); // the line, and which file, in one number for the finished program
// Reports an error and carries on. `help` may be NULL.
void error_at(Loc loc, const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 3, 4)));
// Reports a likely mistake. The program can still run.
extern Buf warning_text;
extern int warning_count;
void warn_at(Loc loc, const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 3, 4)));
// Reports an error and stops compiling.
_Noreturn void fatal_at(Loc loc, const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 3, 4)));

// ---------- Tokens ----------

enum {
  T_EOF = 256, T_NEWLINE, T_NAME, T_KEYWORD, T_INT, T_FLOAT, T_STRING,
  T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR,
  T_ADD_SET, T_SUB_SET, T_MUL_SET, T_DIV_SET, T_RANGE,
  T_DEFAULT, T_SAFE, T_ARROW, // ?? ?. =>
  T_SPREAD, // ...
  T_ADD_ONE, T_SUB_ONE, // ++ --
  T_SHL, T_SHR // << and >>. The lexer gives two `>`, because of Page<Page<int>>. The parser joins them
};

// Text is a list of parts: plain text, or the place of an expression.
typedef struct {
  const char *text; // NULL for an expression
  int start, end;   // place of the expression in the source
} StrPart;

typedef struct {
  int kind; // one of the above, or a character such as '('
  Loc loc;
  const char *text;
  StrPart *parts;
  int part_count;
} Token;

Token *lex(int start, int end, bool in_brackets, int *count);

// ---------- Types and program tree ----------

typedef struct Node Node;
typedef struct Fn Fn;
typedef struct Class Class;
typedef struct Enum Enum;
typedef struct Table Table;
typedef struct Related Related;
typedef struct Type Type;
typedef struct LibFn LibFn; // a ready function. See library.h
typedef struct Constant Constant;

// The types of C code, in: unsafe library "./lib/shapes.dll" { }
// C_TEXT16: text in UTF-16, for Windows. C_CALL: a function of the program that C calls. runtime/c_library.h uses the numbers 1 to 10 too
typedef enum { C_NONE, C_INT8, C_INT16, C_INT32, C_INT64, C_UINT8, C_UINT16, C_UINT32, C_UINT64, C_FLOAT32, C_FLOAT64, C_BOOL, C_STRING, C_TEXT16, C_BYTES, C_HANDLE, C_STRUCT, C_CALL } CType;
typedef enum { C_COPY, C_IN, C_OUT, C_VAR } CWay; // width: int32, in point: Point, out width: int32, var width: int32

// One input, field or result, as the C code has it.
typedef struct CShape CShape;
struct CShape {
  const char *name;
  Loc loc;
  CType kind;
  CWay way;
  bool is_list;          // [float32]: `kind` is that of the items
  Type *type;            // in Asaan
  int64_t size;          // string(32), bytes(32), [float32](4). 0: none, or `size_name`
  const char *size_name; // bytes(length)
  Loc size_loc;
  int size_from;         // which input is that, from 1
  int place;             // which input of the function it is in Asaan. C_OUT: which of its results
  CShape *inputs, *result; // C_CALL
  int input_count;
};
typedef struct {
  const char *name; // its path from the folder of the main file, or the name of a library of Windows
  Loc loc;
  bool is_system, is_archive; // is_archive: a .a file, which becomes a part of the program
  int file, number;
} CLibrary;

// type UserId = int
typedef struct { const char *name; Loc loc; bool is_exported; Type *type; } Alias;

typedef enum {
  TY_ERROR, TY_NOTHING, TY_NEVER, TY_NULL, TY_BOOL, TY_INT, TY_FLOAT, TY_DECIMAL, TY_TIME,
  TY_EACH,  // each int: what a function with `yield` gives. `item` is the type of the values. Only for a loop
  TY_GROUP, // what `await all(...)` gives: `inputs` holds the types. Only for: let (a, b) = ...
  // Types from here on are counted, except TY_OPTIONAL when `item` is not.
  TY_STRING, TY_HTML, TY_BYTES, TY_LIST, TY_MAP, TY_SET, TY_CLASS, TY_ENUM, TY_FN,
  TY_OPTIONAL, // `item` or null. Counted when `item` is
  TY_NAMED,    // a name that is not matched with its class or enum yet
  TY_PARAM,    // the T of fn first<T>(...). Every copy of the function has a real type in its place
  TY_GENERIC   // Page<string>, before its class is made. base: "Page". inputs: the types in < >
} TypeKind;

// There is only one Type for each type, so they can be compared with ==.
struct Type {
  TypeKind kind;
  const char *name;
  Type *item, *key; // list, set and map: what is inside. Optional: the type without `?`
  Type **inputs;    // functions
  int input_count;
  Type *result;
  bool fails, is_async;
  bool is_parts;    // content: parts, an input of a view. A function that shows what is in its { }
  bool visiting;    // stops endless walks through types that contain themselves
  Class *class;     // also for interfaces
  Enum *choices;
  Loc loc;          // where a named type was first used
  int file;         // of a named type
  const char *base; // Page<string>: "Page"
  int id;           // used by the generator
  const struct Rules *rules; // type Percent = int min 0 max 100: a type of its own, kept in memory like `bare`
  Type *bare;
  int small;        // [uint16]: a list that keeps its numbers in the size of this CType. Its items are `int` or `float` for the program
};

extern Type type_error, type_nothing, type_never, type_null, type_bool, type_int, type_float, type_decimal, type_time, type_string, type_html, type_bytes, type_parts;

void types_start(void);
Type *list_of(Type *item);
Type *small_list(int kind, const char *name);
Type *map_of(Type *key, Type *item);
Type *set_of(Type *item);
Type *optional_of(Type *item);
Type *ruled_type(const char *name, Type *bare, const struct Rules *rules);
Type *without_rules(Type *t); // Percent: int, Percent?: int?. All others stay the same
Type *each_of(Type *item);
Type *union_of(Type **members, int count); // int | string. `null` in it makes it optional
bool is_union(const Type *t); // not for int | string | null: that is an optional one
int union_place(const Type *all, const Type *t); // which of the types of `all` holds a value of type `t`, or -1
bool goes_into(const Type *from, const Type *to); // can `from` be put into the union `to`?
Type *fn_type(Type **inputs, int input_count, Type *result, bool fails);
Type *async_fn_type(Type **inputs, int input_count, Type *result, bool fails);
Type *named_type(const char *name, Loc loc, int file); // `file`: where it is made
Type *generic_type(const char *base, Loc loc, int file, Type **given, int count); // Page<string>
#define MANY_BASE "()" // the `base` of (int, int), see many.c
bool is_many(const Type *t); // several values, as in fn minMax(): (int, int)
bool has_param(const Type *t); // is there a T in it?
Type *each_type(int i); // NULL after the last one
bool is_counted(const Type *t);
const char *code_name(const char *fn);  // signs.c: + becomes $add, which C and JavaScript allow
bool is_sign(const char *fn);          // is it the name of a sign, such as + or "-()"?
enum { SIGN_NONE, SIGN_USED, SIGN_SWAPPED }; // `op` of a N_METHOD that was written as a + b, or as a > b, which is b < a
bool is_same_class(const Class *c, const Class *wanted); // or a child, or has the interface
bool fits_type(const Type *from, const Type *to);
Type *shared_type(Type *a, Type *b); // a type that both fit, or NULL
bool has_error(const Type *t);
bool can_show(Type *t);
bool can_compare(Type *t);

typedef enum { VAR_LET, VAR_VAR, VAR_INPUT, VAR_LOOP, VAR_STATE, VAR_COMPUTED } VarKind;

typedef struct Var Var;
struct Var {
  const char *name;
  Type *type;
  VarKind kind;
  int id;
  Loc loc;
  Fn *owner;    // the function it was made in. NULL in a default value
  bool marked;  // used for a moment by the checker
  bool used;    // its value is read somewhere
  bool is_optional_name; // must be written, so it is fine when it is not used
  bool follows; // the screen follows it, so JavaScript reads it as name.v
  bool here;    // the JavaScript that is written now has it already
  bool sent;    // the browser needs the value that the server worked out
  bool live;    // `live`: the open page follows what is saved
  bool followed; // a `state` that a `live` line uses
  const char *js; // how JavaScript reads it. NULL: by its name
  const Fn *made; // of `fn add() { }` inside a function
  bool is_translated;    // let title = t"Welcome"
  const Table *inserted; // it is the new row of a `db.insert` outside a transaction
  Var *next;    // with the same place in the table of names
  int place;
  Fn *window;     // its value is in the object of this window
  Var **needs;    // in a window: the names that its first value reads
  int need_count, need_cap;
  bool needed;    // used for a moment by the generator
  bool is_loose;  // in a window: it is a `var`, or made from one, so only the lines below it know its value
  bool is_answer; // computed price = await getPrice(size)
  const char *choices; // of an input: see Input
  const Node *step; // made in this step of a task, and that step is over
  bool kept;        // a later step uses it, so it is saved
  Node *line; // let chat = connect("/chat"): the call. Its value says if the page is connected
  const char *part; // input(..., as: search): the kind of part that has this name, see part_names.h
  const Node *in; // the loop with FOR_EACH whose block it was made in, or NULL
};

// The value of an input or field that was not given. It becomes a small function, so that a
// long value is not written again at every call.
typedef struct Default Default;
typedef struct JsLibrary { Loc loc; const char *name, *text; int number; bool used; } JsLibrary; // use browser library "./map.js" { }
extern Type type_part;
struct Default {
  Node *value;
  Type *type;
  Loc loc;
  const char *name;
  int id, order; // order: 0 not checked, 1 busy, 2 ready
  Default **uses; // other default values that are needed to work this one out
  int use_count, use_cap;
};

enum { ARM_NULL = -2 };

typedef enum {
  // values
  N_INT, N_FLOAT, N_BOOL, N_NULL, N_TEXT, N_STRING, N_NAME, N_CALL, N_NEGATE, N_NOT, N_BINARY, N_IF,
  N_IS,         // a is declared. After check: class, or flag and op: the number of the type in int | string
  N_LIST,       // items
  N_MAP,        // items: key, value, key, value...
  N_FIELD,      // a.name
  N_METHOD,     // a.name(args)
  N_INDEX,      // a[b], or a[b..c]: the checker makes that an N_LIBRARY
  N_SAFE,       // a?.name. `c` stands for the checked value of a, and is used inside b
  N_TEMP,       // a value the generator already has. c: the N_TEMP that this is the not-null part of, or NULL
  N_CONVERT,    // a, as the type of this node
  N_DEFAULT,    // a ?? b
  N_LAMBDA,     // fn
  N_FN_VALUE,   // fn, used as a value
  N_RULED,      // Percent.from(a). declared: the type
  N_CALL_VALUE, // a(args), where a is any value
  N_NEW,        // class(args)
  N_CHOICE,     // enum.name(args)
  N_SUPER,      // super.name(args)
  N_TRY,        // try a
  N_CATCH,      // a catch b, or a catch name { b }. op: stop the program when a fails, as in int(text). b is not used then
  N_MATCH,      // match a { arms }. c: for a match on values, the N_TEMP that its tests use
  N_AWAIT,      // await a. The checker replaces it with a
  N_SQL,        // sql"...". items, like N_STRING. With `var`, it was a condition such as (p) => p.price < 100: by. An arm for each
                // value: it is only worked out when `test` is true, and `body` is an N_TEMP for others that need it. See store_where.h
  N_HTML,       // html"...". items, like N_STRING. name: one letter for the place of each value
  N_CODE,       // css"..." or js"...". items, like N_STRING. After check: name is the file, name2 what is in it.
                // op: css, the number of the first value
  N_JSON,       // json.text(value), or json.parse<declared>(text) when `flag`
  N_FILE,       // file.read(path) and others. op: FileCall
  N_ALL,        // all(args). items: an N_LAMBDA for each call. flag: the results are not used. op: GROUP_FIRST for first(args), or GROUP_WITHIN
                // for within("2 seconds", call): then name2 is the time, and ms its milliseconds
  N_SLEEP,      // sleep(ms)
  N_HTTP,       // http.get, http.post and others; `name` says which. args in the order of HttpInput; `value` is NULL when not given. flag: the server is written in the code
  N_AUTH,       // auth.check(...) and others. op: AuthCall
  N_DATABASE,   // a database as a value. op: its number, and 0 is `db`
  N_DB,         // db.all<declared>(...) and others. op: DbCall. db.transaction: b is its block. c: the database, or NULL for `db`
  N_ANSWER,     // the value of `return` in an api that gives `json`. a: the value, or objects and lists with values
  N_SERVER,     // status(404), cookie.get("a") and others. items: the inputs. See server_check.h
  N_LIBRARY,    // a.name(args), with `lib`. a: NULL for a group, such as math.round(x). The inputs are complete
  N_QUEUE,      // name.add(args), where fn is a job. The inputs are complete
  N_MORE,       // json.read(text), program.args, cache.get(...), email.send(...) and the parts of a Json. op: MoreCall
  N_LOG,        // log.info(text, name: value). op: 0 info, 1 warn, 2 error
  N_SPREAD,     // ...a, an item of N_LIST. In N_MAP it is a key, and its value is an N_SPREAD without `a`
  N_NEW_SET,    // Set(a). a: a list, or NULL
  N_MANY,       // (1, 9), after `return`. The checker makes it an N_NEW. args: the values
  // statements
  N_WITH,       // a with { args }. After check: class, and `input` of each arg is the place of its field
  N_LET_GROUP,  // let (a, b) = a. items: N_NAME. flag: is `var`. a: `all`, or a call that gives several values
  N_BLOCK, N_LET, N_SET, N_EXPR, N_WHILE, N_FOR, N_BREAK, N_CONTINUE, N_RETURN, N_FAIL,
  N_DEFER,     // defer { b }
  N_YIELD,     // yield a
  N_TRY_BLOCK, // try { b } catch name { c }. flag: optimistic { b } catch name { c }
  N_LOCAL_FN, // fn, inside a page or view
  N_STEP,     // step "Add up" { }, only in a task. name; b: the block; op: its number, from 0; flag: it has an `ask`
  N_WATCH,    // watch a { }. b is a short function. flag: timer a { }. op: onMount { } or onDestroy { }, without a; shortcut "Ctrl+S" { }, with a
  N_TRANSLATE // t"Hello {name}". items, like N_STRING. After check: name is the text to look for
} NodeKind;

typedef enum { B_NONE, B_ENV, B_ASK, B_PRINT, B_DIV, B_TO_INT, B_TO_FLOAT, B_TO_DECIMAL, B_EXPECT,
  B_IS_LOADING, B_ERROR_OF, B_RELOAD, // of: computed price = await getPrice(size)
  B_WIN_TITLE, B_WIN_SIZE, B_WIN_DARK, B_WIN_CLOSE, B_MESSAGE, B_CONFIRM, B_CHOOSE_FILE, B_CHOOSE_SAVE_FILE, B_CAMERA, B_CHOOSE_PHOTO, B_RECORD, B_SOUND_PLAY, B_SOUND_STOP, B_BUZZ, B_CAN_NOTIFY, B_SAVING_POWER, B_STAY_ON, B_TURNED, B_LIGHT, B_PLACE, B_UNLOCK, B_BACKUP, B_RESTORE, B_LISTEN, B_NOTIFY, B_REMIND, B_REMIND_STOP, B_TOAST, B_CELEBRATE, B_COPY, B_SPEAK, B_SHARE, B_PRINT_PAGE, B_WIN_OPEN, // Windows apps. B_WIN_OPEN: of a N_METHOD
  B_TITLE, B_RAW, B_GO_TO, // only in pages; B_GO_TO also in apis
  B_DESCRIPTION, B_CANONICAL, B_SHARE_IMAGE, B_NO_INDEX, B_JSON_LD, B_STYLESHEET, B_SCRIPT, B_META, B_HEAD_LINK,
  B_PART, // a screen part. op: its number in screen_parts
  B_CONTENT // content(), in a view with `content: parts`. var: the input
} Builtin;

typedef enum { FILE_NONE, FILE_READ, FILE_WRITE, FILE_APPEND, FILE_EXISTS, FILE_LIST, FILE_REMOVE, FILE_MAKE_FOLDER, FILE_READ_BYTES, FILE_WRITE_BYTES } FileCall;
// MORE_JSON_AT: a[b]. The others of a Json: a.name. The inputs of the rest are in args, in a fixed order; `value` can be NULL.
typedef enum {
  MORE_JSON_READ, MORE_JSON_AT, MORE_JSON_TEXT, MORE_JSON_INT, MORE_JSON_FLOAT, MORE_JSON_BOOL, MORE_JSON_DECIMAL, MORE_JSON_LIST, MORE_JSON_KEYS,
  MORE_JSON_EXISTS, MORE_JSON_IS_NULL, MORE_JSON_IS_LIST, MORE_ARGS, MORE_RANDOM /* orders: random [Order], the input of a test. declared */, MORE_RUN, MORE_VISIT, MORE_PARALLEL, MORE_BACKGROUND, MORE_JOB_WAIT, MORE_JOB_READY, MORE_JOB_STOP, MORE_SHARED, MORE_SHARED_VALUE, MORE_SHARED_CHANGE, MORE_CACHE_GET, MORE_CACHE_REMOVE, MORE_CACHE_CLEAR, MORE_IN_LANGUAGE, MORE_EMAIL,
  MORE_IMAGE_READ, MORE_IMAGE_FROM, MORE_IMAGE_FIT, MORE_IMAGE_CROP, MORE_IMAGE_SAVE, MORE_IMAGE_BYTES,
  MORE_PDF_NEW, MORE_PDF_HEADING, MORE_PDF_TEXT, MORE_PDF_TABLE, MORE_PDF_LINE, MORE_PDF_SPACE, MORE_PDF_NEW_PAGE, MORE_PDF_FONT, MORE_PDF_SAVE, MORE_PDF_BYTES, // see pdf_check.h
  MORE_EXCEL_READ, MORE_EXCEL_FROM, MORE_EXCEL_WRITE, MORE_EXCEL_BYTES // see excel_check.h
} MoreCall;
typedef enum { HTTP_URL, HTTP_BODY, HTTP_QUERY, HTTP_HEADERS, HTTP_TIMEOUT, HTTP_INPUTS } HttpInput;
typedef enum { AUTH_NONE, AUTH_HASH, AUTH_CHECK, AUTH_SIGN_IN, AUTH_SIGN_OUT, AUTH_USER, AUTH_RESET_CODE, AUTH_USER_OF_CODE, AUTH_TOKEN, AUTH_END_TOKEN, AUTH_NEW_CODE, AUTH_CODE_IMAGE, AUTH_CHECK_CODE, AUTH_COMPANIES, AUTH_MEMBER, AUTH_SWITCH_COMPANY, AUTH_INVITE, AUTH_JOIN, AUTH_COMPANY_OF_ADDRESS } AuthCall;
typedef enum { GROUP_ALL, GROUP_FIRST, GROUP_WITHIN } GroupCall;

typedef enum { DB_NONE, DB_ALL, DB_ONE, DB_RUN, DB_INSERT, DB_UPDATE, DB_DELETE, DB_COUNT, DB_SUM, DB_EXISTS, DB_AVERAGE, DB_MIN, DB_MAX, DB_SAVE, DB_ADD, DB_INSERT_ALL, DB_TRASH, DB_RESTORE, DB_DELETE_FOREVER, DB_HISTORY, DB_BACKUP, DB_VERSION, DB_STATUS, DB_KIND, DB_TRANSACTION } DbCall;
// The op of an N_TEXT in the SQL of a condition in normal code. WHERE_AGAIN: a is a value that was sent before.
enum { WHERE_TEXT, WHERE_COLUMN, WHERE_FIND, WHERE_LENGTH, WHERE_LOWER, WHERE_UPPER, WHERE_DECIMAL, WHERE_SAME, WHERE_AGAIN };

typedef enum {
  M_NONE, M_PARSE,
  M_ONE_OF, // args[0]: a text, and items: the values it can name. `name2` of each is its name, and `name2` of this one all names
  M_TEXT_LENGTH, M_TRIM, M_TEXT_CONTAINS, M_SPLIT, M_REPLACE, M_UPPER, M_LOWER, M_STARTS_WITH, M_ENDS_WITH,
  M_LIST_LENGTH, M_ADD, M_LIST_REMOVE, M_LIST_GET, M_EACH, M_FILTER, M_LIST_CONTAINS, M_JOIN,
  M_BYTES_LENGTH,
  M_MAP_LENGTH, M_MAP_GET, M_SET, M_MAP_REMOVE, M_HAS, M_KEYS,
  M_SET_ADD, M_SET_REMOVE
} Method;

enum { SHARED_ALL = 1, SHARED_SAVED, SHARED_PAGE, SHARED_ADDRESS }; // state, saved state, page state
typedef enum { LET_PLAIN, LET_STATE, LET_COMPUTED, LET_LOAD } LetKind; // op of N_LET
enum { WATCH_MOUNT = 1, WATCH_DESTROY, WATCH_SHORTCUT, WATCH_LEAVE }; // op of N_WATCH
typedef enum { FOR_RANGE, FOR_LIST, FOR_MAP, FOR_EACH } ForKind; // FOR_EACH: a calls a function with `yield`. b: the most values to take, or NULL

typedef struct {
  const char *name; // NULL when given by position
  Loc loc;
  Node *value;
  int input; // which function input it fills
  bool checked; // its value was already checked, to find the types in < >
  bool is_packed; // the list with all values of an input like `...numbers`
} Arg;

typedef struct {
  const char *name; // the choice
  Loc loc;
  bool has_names;   // written with ( )
  const char **names;
  Loc *name_locs;
  Var **vars;       // NULL for `_`
  int name_count;
  Node *body;
  int choice;       // ARM_NULL: for `null`
  bool is_else;
  Node *guard;      // card(name) if name != "" => ..., or NULL
  Node **values;    // 200, 400..499 (N_BINARY with T_RANGE), "text" or the name of a constant
  int value_count;
  Node *test;       // after check: is it this part? Uses `c` of the match. NULL for an enum and for `else`
} Arm;

struct Node {
  NodeKind kind;
  Loc loc;
  Type *type;
  const char *name; // name, or the digits of a number
  int op;           // operator token. N_METHOD: a SIGN_... N_FOR: ForKind. N_SET: 0 after `x += 1` became `x = old + 1`
  bool flag;        // N_BOOL: value. N_LET: is `var`. N_WHILE: has a break (op 1: do { } while a). N_BLOCK: gives a value.
                    // N_FIELD, N_METHOD: written with `?.`. N_CATCH: b is a block. N_FAIL: is a PublicError
  bool fails;       // this call can fail
  bool is_checked; // its value was already checked, to tell div(7, 2) from the tag `div`
  bool is_unsafe;   // N_CALL: written with `unsafe`
  bool for_user;    // N_CALL of `notify`, MORE_IN_LANGUAGE: the t"..." in it are in the language of the first input. N_TRANSLATE: it is one of these
  signed char written; // is a number written in the code? 0 not known, 1 no, 2 yes, 3 yes with a point
  Node *by;         // N_FOR: what tells the items apart on the screen. FOR_RANGE: the `step`, or NULL
  Node *a, *b, *c;  // N_CALL: b is the block of a screen part. N_SET: a is the new value, b is what changes, c is the N_TEMP for the old value
  Node **items;
  int item_count;
  Arg *args;
  int arg_count;
  Arm *arms;
  int arm_count;
  Type *declared;
  Type **types;     // the types in < > of a call: firstOr<int>(...)
  int type_count;
  const Constant *constant; // this value was the name of a constant
  const char *name2; // N_FOR: the second name
  int ms;           // N_ALL
  Loc loc2;
  Var *var, *var2;
  Fn *fn;
  Class *class;
  Table *table;
  Node *company;    // N_DB: the id of the company whose database it uses
  Node *link;       // N_DB: ali.orders(). Only rows whose column `link_to` has this value
  const char *link_to;
  Builtin builtin;
  Method method;
  const LibFn *lib;
  const char *look; // a screen part: its CSS classes, or NULL
  bool is_live;     // N_LET with LET_LOAD: `live`. N_STEP: it is the code of an action, so it can have `return`
  int island;       // a line of the `layout` that changes in the browser: its number, from 1
  char shared;      // N_LET with LET_STATE, written outside the pages: SHARED_...
  struct DataTable *data; // the part `dataTable`, and the calls of the database that it makes
};

// dataTable<Product>(columns: ["name"], ...), see table_check.h
typedef struct {
  const char *name;
  int field;      // of the class, or -1 when it only has an own cell
  Node *title, *cell;
  bool is_value;  // the cell is a value and not parts
  bool is_plain;  // the database can sort by it, and a cell can show it by itself
  bool sortable, hideable, is_bad;
  Var *row;       // the name of the row in the cell
} TableColumn;
typedef struct { const char *field, *in_address; int place; Type *type; char side; } TableFilter; // side: '>' for the lowest value, '<' for the highest one
typedef struct { Node *label; const char *path; } TableChoice;
typedef struct DataTable {
  int id, size;
  Class *class;
  Table *table;
  const char *name; // before the names in the address, such as "orders_"
  const char *sort; // the order when nobody chose one
  TableColumn *columns;
  TableFilter *filters;
  TableChoice *choose;
  int column_count, filter_count, choose_count;
  const char *choose_name; // of the input that gets the ids
  bool csv, can_search, can_hide, needs_options;
  Node *count, *rows, *options, *label, *empty;
  TableColumn show; // show: (p) => card { }. Then it is no table, but a list with filters above
} DataTable;
const char *title_of_field(const char *field); // createdAt: "Created at"

// What an input of an api or page must be: title: string min 3 max 100
typedef struct Rules {
  const char *min, *max; // digits, or NULL
  bool min_minus, max_minus, email;
  const char *only;      // for an Upload: ".jpg .png", or "*"
  long long max_bytes;   // for an Upload
  int text;              // AN_RULE_URL and others, see runtime/rules.h
  const char *words, *from, *until; // of `like` and `one of`; of `date` and `time`
  const char *step;      // digits
  const char *same;      // the other input: string same as password
  const char *check;     // a rule of your own: string check goodPlate, with fn goodPlate(plate: string): string?
  Loc check_loc;
  Loc loc, min_loc, max_loc;
} Rules;

typedef struct {
  const char *name;
  Loc loc;
  Type *type;
  Default *fallback;
  Var *var;
  Rules *rules;
  bool is_flash; // page "/thanks" (flash order: Order?)
  bool of_state; // address state tab = "all": made by the parser
  bool is_rest; // ...numbers: int. `type` is then [int]
  const char *choices; // of a view: kind: "small" | "big". Then it is "small;big;", and `type` is string
  bool is_look; // of a view that is used with `style` or `class`: made by the checker. It gets the classes
} Input;

// The T of: fn first<T: Shape>(items: [T]): T
typedef struct {
  const char *name;
  Loc loc;
  Type *type, *limit; // limit: the class or interface that T must have, or NULL
} Param;

struct Fn {
  const char *name; // for a test: its description
  Loc loc;
  Input *inputs;
  int input_count;
  Type *result;
  Node *body; // NULL in an interface
  bool is_test, fails, is_async, is_exported;
  bool has_yield;
  signed char calm, quick; // used by generate_fast.h. 0: not known yet, 1 yes, -1 no
  bool is_getter; // get area: int { }: a function of a class that is read like a field
  Class *owner;   // static fn: its class. The name is then Box.square, and it has no `this`
  Enum *of_enum;  // a function in an enum. The name is then Size.label, and `this` is its first input
  Type *on;       // fn string.shout(): the type that it is for. The name is then string.shout, and `this` is its first input
  int own_number; // its place in `own_fns`, for a name in C and JavaScript of its own
  bool is_change; // change "name" { }: a planned change of the database
  int seconds;     // every 1 hour { }, or job name() every "1 day" { }: the time between
  unsigned long long mark; // of every 1 hour { }: its name for all servers
  int queue;       // a job: its place in the list of jobs, from 1
  int retries;     // a job: how often it is tried again
  Fn *starts;      // the job of a task: what monthReport.start(...) calls
  struct Event *event;  // event OrderPaid(order: Order): the compiler writes its body
  const char *on_event; // on OrderPaid { }: the name of the event. `id` is its number
  bool gives_json; // an api with the result `json`. Its `result` is then the finished text
  bool shows_mistakes; // a page that uses `mistake` or `sent`
  bool is_page, is_api, is_view;
  bool finishes_login; // calls finish of asaan/login, so this GET address may sign someone in
  bool is_window;  // window Main() { }. `is_view` is then true too
  bool is_screen;  // screen Main() { }, for a phone. `is_window` is then true too
  bool on_phone;    // every 15 minutes on phone { }
  bool from_notice; // notify(..., open: Details(3)): a tap on a notification opens it
  unsigned char side; // SIDE_APP, SIDE_SERVER or both: who uses it. Only when a program has both, see sides.h
  const struct JsLibrary *js_library; // see js_library.h
  bool is_remote;  // a `server fn`, in the app: it has no code here, and asks the server
  Class *hidden;   // of a window: the class with its inputs and `state`, see window_check.h
  bool asks;       // made for `check goodPlate`: form.js asks it while the visitor writes
  bool is_server;  // server fn: the browser can call it
  bool is_offline; // offline fn: the same, and the browser keeps the change when there is no internet
  bool is_local;   // inside a page or view. `captures` are extra inputs
  bool is_event;   // a short function that runs in the browser
  bool is_place;   // what is in the { } of a view: Panel("Orders") { }. A short function, and `is_view` is true too
  bool ready;      // a local one: it was checked
  bool changes;    // a local one: it, or something that it calls, sets a `state`
  bool is_live;    // a page or view that needs JavaScript
  bool is_shared;  // its `live` lines give the same to every visitor, see same_for_all
  bool is_layout;  // with parts that change: only those are for the browser, see an_around_open
  int page_number; // of a live page, from 1
  const char *js;  // its JavaScript, when the browser needs it
  signed char reads; // used by browser.c
  bool needs_user;  // `allow user` or `allow role(...)`
  const char *role; // NULL without one
  bool needs_token; // `allow token`. `needs_user` is then true too
  int64_t file_bytes; // the most that request.file(...) and request.files(...) take
  bool gives_stream; // an api with the result `stream`
  bool is_socket;   // a part of a socket: open, message or close
  const char *socket_part;
  char step;        // STEP_BEFORE or STEP_AFTER: before "/admin/*" (request) { }. `is_api` is then true too
  Loc allow_loc;
  Var *user_var;
  int *outer_parts, outer_count; // of a view with an input `is_look`: the ready parts that get the classes
  // Functions of a class
  Class *class;
  bool is_private, is_override;
  Var *this_var;
  // Short functions
  bool is_short, is_line; // is_line: without { }
  const char *inner_name; // fn, inside another function: a short function with this name and a written result
  bool is_job; // one call inside `await all(...)`
  bool is_random; // a test with (orders: random [Order])
  bool is_test_data; // made from testData { }, see samples_parse.h
  bool is_loose; // `main` made from code that is outside all functions
  bool open_fails;        // starts to fail when it uses `try`
  Fn *outer;
  Var **captures;
  int capture_count, capture_cap;
  int id;
  bool used_as_value;
  // Types in < >. The function itself is never made, only its copies
  Param *params;
  int param_count;
  int copy;       // which copy this is, from 1. 0: not a copy. Of the function itself: how many copies it has
  Type **given;   // of a copy: its types
  int given_count;
  Fn *next_copy;  // of the function itself: its copies
  const CLibrary *library; // of a C function, which has no body. NULL for all others
  CShape *shapes, *gives; // of a C function: all its inputs as in C, and its result. NULL: it gives nothing back
  int shape_count;
};

typedef struct {
  const char *name;
  Loc loc;
  Type *type;
  Default *fallback;
  bool is_var, is_private, is_secret;
  Class *class;
  CShape *shape; // in a struct of C
} Field;

typedef struct { const char *name; Loc loc; } Name;

struct Class {
  const char *name;
  Loc loc;
  Type *type;
  bool is_interface, is_exported;
  Fn **statics;   // static fn square(...). They are in the list of all functions too
  int static_count, static_cap;
  Name parent_name;
  Class *parent;
  Name *interface_names;
  Class **interfaces;
  int interface_count;
  Field **fields; // the parent's fields come first
  int field_count, field_cap;
  Fn **methods;
  int method_count, method_cap;
  Fn make; // only its inputs are used
  int id, order; // order: 0 not checked, 1 busy, 2 ready
  bool from_json; // json.parse can make objects of it
  bool in_browser, js_type; // JavaScript needs the class, or also how to read it from JSON
  bool is_error;  // error OutOfStock { }
  bool is_handle; // handle Shape: a pointer that only C code can open
  bool is_struct; // struct Point { x: int32 }: a struct of C. In Asaan it is a class with `var` fields
  const char *close_name; // handle Shape closed by shape_close
  Loc close_loc;
  Fn *close;
  bool is_many;   // the hidden class of (int, int), see many.c
  enum { CORE_NOTHING, CORE_SHARED, CORE_JOB, CORE_JOB_FAILS } core; // Shared<int>, Background<int>. See check_more.h
  Param *params;  // class Page<T> { }. Like those of a function
  int param_count, copy;
  Type **given;
  const char *short_name; // of a copy: Page. Its `name` is Page<string>
  // Used by the generator
  Class *family, *members, *next_member;
  int walk;
  bool written;
  // Data of other tables, when a parent of this class has a table. See store_related.h
  Related *related;
  int related_count;
  int view; // 0: not looked at yet, 1: busy, 2: ready
  bool view_written;
};

typedef struct {
  const char *name;
  Loc loc;
  Fn make; // only its inputs are used
} Choice;

struct Enum {
  const char *name;
  Loc loc;
  Type *type;
  Choice *choices;
  int choice_count;
  bool is_exported, in_browser;
  bool is_union; // int | string: a type that keeps one of several types. Each choice holds one `value`. See union.h
  int walk; // used by the generator
  Fn **fns; // with `this` as the first input. They are in the list of all functions too
  int fn_count, fn_cap;
};

#define COMPANY_BASE 100000 // the number of the database of a company, see check_login.h

// table notes of Note { id: auto }
typedef struct {
  const char *name;
  Loc loc;
  bool is_auto, is_unique, is_now, is_index, is_removed;
  bool is_changed; // the time of the last change
  bool is_owner;   // the id of the User that the row belongs to
  bool is_member;  // userId: member, see member_check.h
  const char *limit; // company limit maxInvoices: the field of Company, or NULL
  bool is_company; // is_owner is also set: the row belongs to a company, see check_login.h
  const char *was; // its old name, or NULL
  int max; // 0: no limit
  Loc max_loc;
  const char *references; // another table, or NULL
  Loc references_loc;
  bool together;          // `delete together`: the row goes when the row it points to goes
} TableField;

// index(userId, createdAt) or unique(userId, slug)
typedef struct {
  bool is_unique;
  Name *names;
  int count;
  int *fields; // after check: positions in the class
} TableIndex;

// The place of these arguments of db.all and db.count
enum { EXTRA_SEARCH = 6, EXTRA_IN, EXTRA_AFTER, EXTRA_FILTER, EXTRA_KEEP };
Table *table_for(const Class *c);
bool model_word(Class *c, int i, const char **name, const char **usage); // see table_model.h
const char *model_call_word(const Node *n, int i);

// A field with data of another table: customer: User, items: [OrderItem], ordersCount: int, latestOrder: Order?
typedef enum { RELATED_ONE, RELATED_MANY, RELATED_COUNT, RELATED_LATEST } RelatedKind;
struct Related {
  RelatedKind kind;
  int field;    // its place in the class
  Table *table; // the other table
  int key;      // RELATED_ONE: a field of the own table. All others: the field of the other table that points here
  Class *class; // of the objects. NULL for a count
};

struct Table {
  const char *name;
  Loc loc;
  Name class_name, base_name; // base_name: after `in`, or empty
  int base; // the number of its database. 0 is `db`
  Class *class; // NULL when there is a mistake
  TableField *fields; // after check: one for each field of the class, in the same order
  int field_count;
  TableIndex *indexes;
  int index_count;
  const char **removed; // after check: columns that may be deleted
  int removed_count;
  int id, auto_field;
  bool is_exported;
  Loc on_phone; // `on phone`. len 0: it is on the server
  int trash;    // trash: "30 days", in seconds. 0: deleted rows are gone
  int history;  // history: true (-1), or how many seconds it is kept
  Loc trash_loc, history_loc;
};

// ---------- Screens (style.c) ----------

typedef enum { PART_TEXT, PART_BOOL, PART_INT, PART_FLOAT, PART_TEXTS, PART_ROWS, PART_LIST, PART_NUMBERS, PART_SIZES, PART_TIME, PART_CHOICE, PART_ICON, PART_EVENT, PART_BIND,
  PART_KEY, // an event that gets the name of a key
  PART_DRAG, PART_DROP } PartKind; // what a box takes along, and the event that gets it

typedef enum { ROUTE_NORMAL, ROUTE_LAYOUT, ROUTE_SITEMAP } RouteKind; // or a status, for: page 404

typedef struct {
  const char *name;
  PartKind kind;
  bool needed;
  const char *normal;  // when it is not given, as C code. NULL: no value
  const char *choices; // PART_CHOICE: such as "post;get;"
  char more;           // 1: goes into `field` of the page, see an_more in screen.h. 2: into the page itself, before the part
} PartInput;

typedef struct {
  const char *name, *usage;
  char block;         // what comes in { }: 0 nothing, 1 it can be left out, 2 needed
  int in_order;       // how many inputs can be given without their name
  const char *inside; // the part that it belongs in, or NULL
  PartInput inputs[32];
} ScreenPart;

extern const ScreenPart screen_parts[];
enum { HEAD_LINK_INPUTS = 7 }; // rel, to, type, language, sizes, title, media. See check_head.h
bool is_html_tag(const char *name); // div, p, ... that can be written as div({class: "a"}, p("Hello"))
bool is_window_part(const char *name);
void keep_picture(Node *n); // image("logo.png")
void keep_sound(Node *n); // sound.play("done.mp3"): the file goes into the program
#define WINDOW_PARTS (phone_words ? "A screen can have: column, row, text, heading, button, input, textarea, checkbox, switch, select, list, item, card, stat, icon, tabs, image, avatar, badge, alert, choice, chips, radio, slider, stepper, rating, tags, like, slideTo, progress, ring, counter, chart, spark, heat, steps, qr, bubble, grid, shelf, sheet, drawer, accordion, refresh, loading, done, ticker, shimmer, tour and divider." : "A window can have: column, row, text, heading, button, input, textarea, checkbox, select, list, table, tabs, image and menu.")
extern const char *main_folder;            // with a slash at the end, or empty
bool file_exists(const char *path); // in main.c
void window_places(void); // before the parts of a window or screen are checked
bool is_only_in_windows(const char *name); // list and divider. No website can use them
int window_key(const char *keys);          // "Ctrl+S" as a number, or 0
int color_number(const char *text); // "#0a5c4c" as 0x0a5c4c, or -1
int find_screen_part(const char *name); // -1 when there is none

// What Arg.input is for a look value such as `gap: 2`. Otherwise it is the place in `inputs`.
enum { LOOK_FIXED = -1, LOOK_LATER = -2, LOOK_CLASS = -3, LOOK_ATTRIBUTES = -4, LOOK_EVENT = -5 }; // LOOK_LATER: not known before the program runs

// style card { padding: 4  hover { }  when width < 600 { } }
typedef struct {
  int op;     // 0: always, T_NAME: hover, or how the width is compared
  int pixels;
  const char *moment; // hover { }, or NULL
  const char *piece;  // title { }: a piece of a ready part. NULL: the part itself
  Loc loc;
  Arg *args;
  int arg_count;
  const char *css;    // after check
} StylePart;

typedef struct {
  const char *name;
  Loc loc;
  StylePart *parts;
  int part_count;
  const char *from; // style sale from card { }, or NULL
  Loc from_loc;
  int state;        // 1: it is checked now, 2: it was checked
  bool *on;         // the ready parts that it is used on, for its pieces
  bool *passed;     // the same, for a style that is given to an own part
  const char *class; // the name in the CSS file, after check
  bool is_exported;
} Style;

// group "/admin" allow user limit 100 per minute { }
typedef struct Group {
  struct Group *outer;
  const char *path; // with that of the groups around it
  bool has_path;    // else it is only for shared rules
  int depth;        // 1: not in another group
  Fn allow;
  const char *from;
  int limit, limit_seconds, limit_number; // all visits to the group count together. limit_number: from 1
  const char *name; // group admin "/admin" ...: other files can add to it with group admin { }. Else NULL
  Loc name_loc;
  int file, end;    // of a group with a name: where it is made, and the place after its rules
  bool is_exported;
} Group;

// Code before or after each visit of some addresses.
enum { STEP_BEFORE = 1, STEP_AFTER };
typedef struct {
  Fn *fn;
  const char *path;   // "/admin/*", which is /admin too. NULL: only for what is inside `group`
  const Group *group; // or NULL
} Step;

typedef struct Event { Fn *fn, **on; int count, cap, on_cap; } Event;

// An `api`, a `page`, or a `server fn` that the browser can call.
typedef struct {
  bool is_call, is_form; // is_form: a `server fn` that a form goes to
  const char *method, *path;
  int special; // RouteKind
  bool has_computers;   // an `ai.config` with `computers: true`
  bool only_talk;       // an `ai.config` without a page, or a tool of `knows`
  const char *show;     // of a tool: the view for each row, or NULL
  Loc show_loc;
  Fn *show_fn;
  bool no_index; // uses noIndex(), so it is not in the sitemap
  bool is_fixed; // static page "/about" () allow public { }, see static_check.h
  int renew;     // its `every "10 minutes"` in seconds, or 0
  Loc loc, path_loc;
  Fn *fn; // also has the inputs
  int limit, limit_seconds; // 0: no limit
  bool is_hook; // webhook "/payment" (event: Payment) from stripe secret env("NAME") { }
  const char *hook_from, *hook_secret; // stripe, github, the name of a header, or NULL; the name of the setting
  const char *from; // other websites that may use it, with a space between, or *
  const char *task;     // the steps of a task: its name. Only the queue visits this address
  int retries;          // of a task
  int turns;            // of an agent
  bool is_team;         // of an `ai.team`
  const char *when_row; // of a task: when row Order
  bool when_file;
  Loc when_loc;
  const char *robot;    // of a task: as "robot@shop.com", or NULL
  Loc robot_loc;
  const char *second;       // approve by role("boss") above 50000: who must say yes too. Of an action and of a task
  const char *second_above; // or NULL: always
  Loc second_loc;
  bool is_second;       // the hidden task of such an action
  bool is_timed;        // of a task: it has `every`
  const char *tool, *about; // tool findNotes "Finds notes by a word" (word: string): [Note] allow token { }
  bool is_action, asks; // action order "Orders a tea" (id: int) allow user { ask "Order it?" }. asks: not with `without asking`
  bool is_socket; // socket "/chat" (message: string) allow user { }. `fn` is its part `message`
  Fn *open, *close; // the other parts, or NULL
  const Group *group; // that it is in, or NULL
  Fn *row_now; // of an `offline fn` with a row of a table: gives that row as it is now, see offline_check.h
  int row_input;
} Route;
bool step_covers(const Step *step, const Route *route);

// One name of: import { total as shopTotal } from "./shop.an"
typedef struct {
  const char *name, *own; // in this file (shopTotal), and in the file that has it (total). Mostly the same
  Loc loc, as_loc; // as_loc: of `name`
  int file, from; // which file uses it, and which file has it
  int door;       // the file of the `import` line. Another one than `from`, when that file passes it on with: export { total } from "./shop.an"
  bool passes;    // it is such an `export`
} Import;

typedef struct { Fn *from, *to; Loc loc; } LocalCall;

// const taxRate: decimal = 0.17
struct Constant {
  const char *name;
  Loc loc;
  Node *value; // never checked itself. Each use gets a copy
  Type *type;  // as written, or NULL. Without a type, each use takes the type that it needs
  int order;   // 0 not checked, 1 busy, 2 ready
  int size;    // how many parts the value has, with the constants in it
  bool is_exported, is_wrong;
};

// "Welcome" => "...", inside: translate "ur" { }
typedef struct {
  Node *from, *to;        // both N_STRING
  const char *key, *text; // after check
} Translation;

typedef struct {
  const char *code;
  Loc loc;
  Translation *texts;
  int text_count, text_cap;
} Language;

typedef struct { const char *path; Loc loc; } Offline; // offline "/notes"

// Copies of a part of the tree that is not checked yet. `change` gives each written type its new one, or is NULL.
typedef Type *(*SwapType)(Type *);
Node *copy_node(const Node *n, SwapType change);
bool any_node(const Node *n, bool (*test)(const Node *)); // is it true for any part of this code?
Fn *copy_fn(const Fn *fn, SwapType change);
int count_nodes(const Node *n);

typedef struct {
  Import *imports;
  int import_count, import_cap;
  Fn **fns;
  int fn_count, fn_cap;
  Fn **own_fns; // fn string.shout() { }. They are in `fns` too
  int own_fn_count, own_fn_cap;
  Alias **aliases;
  int alias_count, alias_cap;
  Constant **constants;
  int constant_count, constant_cap;
  Fn **generic_fns; // with types in < >. Their copies are in `fns`
  int generic_fn_count, generic_fn_cap;
  Class **generic_classes;
  int generic_class_count, generic_class_cap;
  Fn **tests;
  int test_count, test_cap;
  Fn *test_data; // testData { }, or NULL. It is in `fns` too
  Fn **changes;
  int change_count, change_cap;
  Default **defaults;
  int default_count, default_cap;
  Fn **lambdas;
  int lambda_count, lambda_cap;
  Class **classes;
  int class_count, class_cap;
  CLibrary **libraries;
  int library_count, library_cap;
  Enum **enums;
  int enum_count, enum_cap;
  Table **tables;
  int table_count, table_cap;
  Route **routes;
  long long ai_shares[2]; // companyLimit and departmentLimit, in millionths of a dollar
  bool knows_role, has_ai_log;
  int talk_days; // ai.log(talks: "90 days")
  Buf ai_rules;  // the source of all that says what the AI may do, see an_ai_rules in runtime/ai.h
  Loc ai_shares_loc, knows_loc; // knows_loc: a folder in `knows` is only for some people
  struct AiApp { const char *name, *slug, *use, *knows; Loc loc; Route *route; const char *voice; bool first, no_name, has_allow, has_system, has_servers, changes; Node *tools; } *ai_apps; // ai.config(...). Without a name, `name` is that of the app
  int ai_app_count, ai_app_cap;
  int route_count, route_cap;
  Node **looked; // calls with `style` or `class`, which may be of an own part
  int looked_count, looked_cap;
  Style **styles;
  int style_count, style_cap;
  Arg *theme;
  int theme_count;
  Default *connect[7]; // db.connect(...): the kind or address, host, port, user, password, name, ca. NULL: not given
  Loc connect_loc; // len 0: there is none
  struct { const char *name; Loc loc; Default *connect[7]; } *databases; // let oldShop = Database(...), with the same values. Number 1 is the first
  int database_count, database_cap;
  Loc theme_loc; // len 0: there is no theme
  bool single_page; // app.spa()
  struct JsLibrary **js_libraries;
  int js_library_count, js_library_cap;
  bool no_js; // app.start(ownJavaScript: false), see own_js.h
  struct { const Fn *page; const char *names[8]; int count; } page_tables; // two tables on one page need their own names in the address
  bool company_bases; // app.companyDatabases(): the tables of companies are in COMPANY_BASE
  Loc company_bases_loc;
  bool has_app; // there is a line app.port(3000)
  const char *app_install; // the picture for a phone, in the folder public. NULL: not given
  Loc app_install_loc;
  int app_install_size[2]; // 0 for .svg
  bool app_memory;      // app.memory(needs: "3 gb", most: "4 gb")
  Loc app_memory_loc;
  uint64_t memory_needs, memory_most; // bytes. 0: not given
  const char *app_zone;  // app.zone("+05:00"): the clock that time functions use when they are given none
  Loc app_zone_loc;
  const char *app_color; // the main color of a phone app
  Loc app_color_loc;
  const char *app_server; // app.server("https://myshop.com"): where a phone app finds its server
  Loc app_server_loc;
  Node *login_screen;     // app.login(SignIn(signIn))
  const char *app_update; // app.update("https://myshop.com/app.json")
  Loc app_update_loc;
  Node *takes_shared;     // app.takeShared(Save()): the screen that gets what other apps share
  struct { const char *name; Node *screen; } shortcuts[4]; // app.shortcut("New note", open: Write())
  int shortcut_count;
  int lock_after;         // app.lock(after: "5 minutes"), in seconds + 1. 0: no
  Loc phone_only_loc;     // of the first of these
  const char *app_title, *app_version, *app_icon, *app_maker, *app_id; // fixed texts, for apps with windows. NULL: not given
  Loc app_window_loc, app_icon_loc, single_page_loc; // the first: the first line that is only for windows
  Node **shared; // each `state` outside the pages. The pages and views that use one have a copy of it
  int shared_count, shared_cap;
  struct { const char *name; Default *value; Loc loc; } app[32]; // app.port(3000) and others, with the name of the setting
  int app_count;
  bool uses_db, uses_env, uses_trash, uses_history;
  bool user_languages; // notify(user.id, title: t"..."), or inLanguage(user.id, t"...")
  Fn **timed; // every 1 hour { }
  int timed_count, timed_cap;
  Fn **phone_jobs; // every 15 minutes on phone { }
  int phone_job_count, phone_job_cap;
  int hook_count, offline_fn_count;
  Step **steps; // before and after, in the order in which they run
  int step_count, step_cap, group_limits;
  Group **groups; // those with a name
  int group_count, group_cap;
  Event **events;
  int event_count, event_cap;
  int job_count; // job name() { }. They are in `fns`
  Fn **views;
  int view_count, view_cap;
  Fn **windows; // window Main() { }. They are in `views` too
  int window_count, window_cap;
  bool is_phone; // they are screens
  Import *others; // functions and tables of the other side, see sides.h. A table also has the name of its class, as `name`
  int other_count, other_cap;
  const char **pictures; // of image("logo.png") in windows. They go into the program
  int picture_count, picture_cap;
  Fn **locals; // functions inside pages and views
  int local_count, local_cap;
  LocalCall *local_calls;
  int local_call_count, local_call_cap;
  // Files that browsers get: css"...", js"...", and fixed <script>, <style> and style="..." in html
  struct { const char *name, *text; } *codes;
  int code_count, code_cap, css_values;
  Buf html_styles;
  const char *style_file;
  Table *members; // with userId: member, or NULL
  int member_user, member_company; // its fields
  const char *company_address; // app.companyAddress("myapp.com"), or NULL
  Loc company_address_loc;
  bool traces;         // app.traces()
  Loc traces_loc;
  const char *token_owner; // app.tokens(ownerOf): this function says who has a token of another service
  Loc token_owner_loc;
  Fn *token_owner_fn;
  Table *users; // of the class User, when logins are used
  Language *languages; // translate "ur" { }. After check: each language is there once
  int language_count, language_cap;
  const char **texts;  // of all t"...", each once
  int text_count, text_cap;
  Offline *offline;
  int offline_count, offline_cap;
  int login_email, login_password; // for auth.token: their places in the fields of User, plus one
} Program;

Type *many_of(Program *p, Type **inputs, int count, Loc loc); // (int, int)
const char *translated_text(const char *key, int language); // see translate.h

extern Class error_class; // what `catch err` gives
extern Class upload_class; // a file from a visitor
extern Class reply_class; // what `http.get` gives
extern Class pdf_class;   // what `Pdf("title")` makes
extern Class database_class, status_class; // Database(...), and what its `status` gives
extern Class change_class; // a line of db.history
extern Class visit_class; // what `visit` gives in a test
bool browser_word_at(int i, const char **name, const char **usage); // see browser_words.h
const char *browser_word_name(const char *name);
extern Class place_class; // what phone.place() gives
extern Class run_class;   // what `program.run` gives
extern Class json_class;  // what `json.read` gives
extern Class **core_classes; // Shared<int> and Background<int>, for each type that is used
extern int core_class_count;
extern Class picture_class; // what `image.read` gives
#define PICTURE_FILE (-2) // the same as JSON_FILE, for `Picture`
#define JSON_FILE (-1)    // the file of the type `Json`, so that a program can have its own class with this name
void closer(const char *name, const char *candidate, const char **best, int *best_distance);
Fn *find_method(const Class *c, const char *name);
bool has_own_equal(const Program *p, const Type *t); // a class, or a child of it, with fn ==(other: Money): bool
unsigned hash_text(const char *s);
// Help for words from other languages, or NULL.
const char *help_for_call(const char *name);
const char *help_for_name(const char *name);
const char *help_for_member(const char *name, const Type *t);
const char *help_for_type(const char *name);
const char *help_for_planned(const char *word); // what to use instead, for now
int planned_stage(const char *word); // 0 when it is not a planned part of the language

typedef enum { MODE_CHECK, MODE_PROGRAM, MODE_TEST, MODE_FORMAT } Mode;

// For style.c, made by check.c.
void check_as(Node *n, Type *want);
void closer(const char *name, const char *candidate, const char **best, int *best_distance);

void screen_start(Program *program);              // checks `theme` and `style`
void check_screen_part(Node *n);                  // all but its block
void check_choice(const Node *n, const char *name, const char *choices); // choices: "small;big;"
Style *style_in(const Program *p, int file, const char *name); // the `style` that this file shares with the other files of its program or package, or NULL
Node *passed_style(Node *n, const int *parts, int count); // the names of styles, for an own part, as classes
bool screen_part_inside(const char *name);        // is this part around the one that is checked now?
void screen_enter(const Node *n);
void screen_leave(void);
void screen_css(Buf *style, Buf *app);            // style.css with only the parts that are used, and app.css
bool screen_uses(const char *part);
void screen_need_toast(void);
const char *style_name(int i, const char **usage); // the words, moments and pieces of a style. NULL after the last
bool screen_uses_word(const char *word); // of the look, such as animate
void screen_need(const char *part); // its CSS is sent too
// The files of `runtime` for browsers. The command line sets them.
extern const char *style_css_text, *look_js_text, *table_js_text, *form_js_text, *form_more_js_text, *chat_js_text, *voice_js_text, *work_js_text, *docs_js_text, *docs_css_text;

Program *parse(void);
extern int parts_from; // `asaan parts`, see parts_page.c
void parts_only(Program *p);
const char *parts_program(const char *path, const char *text, int len);
extern bool is_db_page, db_page_edits; // `asaan db`: the program shows its tables and does nothing else
extern bool fills_tables, fills_at_once; // `asaan testdata`: the program fills its tables and does nothing else. With --yes it does not ask
extern int fill_number;
extern const char *db_copy_from; // `asaan db site.an --copy-from old.db`, or NULL
extern Program *last_program; // of the last `compile`, also when it has errors. NULL when it could not be read
void format(Buf *out);
// Names that are built in, one by one, for editors. `on`: after a `.` of this type, or TY_NOTHING for a function.
bool builtin_name(TypeKind on, int i, const char **name, const char **usage);
void check(Program *program, Mode mode);
void generate(Program *program, Mode mode, Buf *out);
void leave_out_tests(Program *program); // needed_tests.c

// ---------- Pages with JavaScript (browser.c) ----------

// Finds what runs in the browser, writes its JavaScript, and reports what cannot run there.
void browser(Program *program);
extern bool uses_browser;           // is there a page that needs JavaScript?
extern bool uses_library_js;        // does the browser need library.js?
typedef struct { int number; Buf text; } JsPage;
void small_js(Buf *out, const char *text, const char *app, const char *an, const char *more, const char *words, Buf *needs);
int split_js(Buf *out, const char *app, JsPage **pages); // small_js.c
extern const char *browser_js_text, *library_js_text; // runtime/browser.js and library.js
extern const char *move_js_text; // runtime/move.js
extern const char *hot_js_text; // runtime/hot.js with `asaan dev`, or ""
const char *app_js(void);
int first_part(const Fn *fn);          // the first line of a page or view that shows something
bool only_in_browser(const Fn *fn);    // code of events, which the server never runs
const char *call_name(const Fn *fn);   // the last part of the address of a `server fn`
const char *icon_name(int i);             // NULL after the last one
const char *icon_path(const char *name); // NULL: there is no such icon

// For the screen parts, made by check.c.
int inputs_of_event(const Node *f);
const char *event_name(int i); // see events.h
bool event_fits(int i, const char *part);
void check_shortcut(const Node *text);
bool is_excel_widths(const Arg *a); // widths: [8, 30] of excel.write
void check_event(Node *n, Type *want);
Type *input_type_of(const char *fn, const char *input, int at); // of a function with this name, or NULL
Type *asked_type(const Node *n, const char *name); // what the first function that gets this name takes, or NULL
void check_bind(Node *n, Type *want);
char *column_name(const char *field); // passwordHash becomes password_hash
// Finds wrong names of tables and columns in a complete sql"..." (sql.c). `condition`: only a part, about this table.
void check_sql_names(const Program *program, const Node *sql, const Table *condition, int base); // base: the number of the database, or -1
void check_css(Node *n, bool *is_number); // is_number[i]: the value i has a unit, such as px
void check_js(Node *n);
const char *add_code_file(const char *text, const char *ending); // gives its name: a hash
const char *add_style(const char *css); // of a style attribute. Gives the name for data-an-style
void finish_styles(void);
#define MEMBER_ROLE "member " // allow member("admin") is the role "member admin". A place that knows only User.role never finds it, so it stays closed
const char *allow_text(const char *role); // role("admin"), member or member("admin")
bool role_is_inside(const char *role, const char *outer); // everybody with `role` also has `outer`
extern Program *program_now; // the one that is being checked
bool parse_decimal(const char *digits, unsigned __int128 *out);

// Which parts of the runtime the program needs: web and database, files and settings, JSON, ready functions, tasks,
// http.get, and logins (which also need the first two).
extern bool uses_reply_bytes, uses_web, uses_std, uses_json, uses_library, uses_task, uses_http, uses_login, uses_ask, uses_flash, uses_visit;
const char *app_number(void);
extern bool uses_update; // app.update(...)
extern bool uses_calls; // a screen calls a `server fn`
extern bool uses_steps; // sensor("steps", ...): the phone asks the person first
extern bool uses_run; // program.run(...)
extern bool uses_window;   // window Main() { }
extern bool uses_parallel; // parallel(...)
extern bool uses_fakes; // a test with `use fake clock`
extern bool uses_tries; // a test with (orders: random [Order])
extern bool uses_samples; // the program fills its database: `asaan testdata`, or `asaan test` with testData { }
extern const char *const text_rules[]; // the names of an_rule_kind
void sha_of(const void *const *parts, const size_t *sizes, int count, unsigned char out[32]); // SHA-256 of all parts, one after the other. See tools.c
extern bool uses_form, uses_form_more, uses_sock, uses_disk, uses_table, uses_markdown, uses_ai, uses_talk, uses_chat, uses_voice, uses_system, uses_work, uses_ai_stop;
extern const char *talk_app; // `asaan talk`: the name in `ai.config`, or "" for the only one. NULL: another command
extern int talk_as;          // --as 1 // asaan/net, large files of asaan/storage, and markdown.read
extern bool is_debug;  // asaan debug, and also asaan profile
extern bool is_profile;
#define OWN_FOLDER "<asaan>/" // the files that are inside the compiler. No path can have this name
bool is_own_file(int file);
bool is_records_file(int file); // made for records<Note>(), see records_parse.h
extern bool uses_c; // unsafe library "..." { }
extern bool uses_args, uses_cache, uses_email, uses_image, uses_pdf, shrinks_uploads; // program.args, cache.get(...), email.send(...) image.read(...) and Pdf(...)

extern bool uses_expand, uses_zip, uses_excel, uses_word, uses_pdf_read, uses_pdf_small; // data.compress(), zip.open(...), excel.read<Product>(...), word.read(...) and pdf.read(...)

// Runs all steps. Returns false when there were errors, which are in error_text.
bool compile(const char *path, const char *text, int len, Mode mode, Buf *out);

// A file with a server and with screens is two programs, see sides.h
enum { SIDE_APP = 1, SIDE_SERVER = 2 };
extern int program_side;    // which one `compile` makes
extern bool has_two_sides;  // of the last `compile`
extern bool phone_words;    // errors say "screen", not "window"
bool on_other_side(int from, const char *own);
bool table_on_other_side(const char *class_name);
Program *program_at(int pos); // for editors: the one that has this place

#endif
