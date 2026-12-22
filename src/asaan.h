// Shared definitions for the compiler.
#ifndef AN_H
#define AN_H

#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// The name of the command and of the files.
#define LANG "asaan"
#define LANG_EXT ".an"
#define LANG_VERSION "0.3.0"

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

typedef struct {
  const char *path;
  const char *text;
  int len;
} Source;

extern Source source;
extern Buf error_text;
extern int error_count;

int line_of(int pos);
// Reports an error and carries on. `help` may be NULL.
void error_at(Loc loc, const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 3, 4)));
// Reports an error and stops compiling.
_Noreturn void fatal_at(Loc loc, const char *help, const char *fmt, ...) __attribute__((format(AN_PRINTF, 3, 4)));

// ---------- Tokens ----------

enum {
  T_EOF = 256, T_NEWLINE, T_NAME, T_KEYWORD, T_INT, T_FLOAT, T_STRING,
  T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR,
  T_ADD_SET, T_SUB_SET, T_MUL_SET, T_DIV_SET, T_RANGE,
  T_DEFAULT, T_SAFE, T_ARROW // ?? ?. =>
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
typedef struct Type Type;

typedef enum {
  TY_ERROR, TY_NOTHING, TY_NEVER, TY_NULL, TY_BOOL, TY_INT, TY_FLOAT, TY_DECIMAL,
  // Types from here on are counted, except TY_OPTIONAL when `item` is not.
  TY_STRING, TY_HTML, TY_LIST, TY_MAP, TY_CLASS, TY_ENUM, TY_FN,
  TY_OPTIONAL, // `item` or null. Counted when `item` is
  TY_NAMED     // a name that is not matched with its class or enum yet
} TypeKind;

// There is only one Type for each type, so they can be compared with ==.
struct Type {
  TypeKind kind;
  const char *name;
  Type *item, *key; // list and map: what is inside. Optional: the type without `?`
  Type **inputs;    // functions
  int input_count;
  Type *result;
  bool fails;
  bool visiting;    // stops endless walks through types that contain themselves
  Class *class;     // also for interfaces
  Enum *choices;
  Loc loc;          // where a named type was first used
  int id;           // used by the generator
};

extern Type type_error, type_nothing, type_never, type_null, type_bool, type_int, type_float, type_decimal, type_string, type_html;

void types_start(void);
Type *list_of(Type *item);
Type *map_of(Type *key, Type *item);
Type *optional_of(Type *item);
Type *fn_type(Type **inputs, int input_count, Type *result, bool fails);
Type *named_type(const char *name, Loc loc);
Type *each_type(int i); // NULL after the last one
bool is_counted(const Type *t);
bool is_same_class(const Class *c, const Class *wanted); // or a child, or has the interface
bool fits_type(const Type *from, const Type *to);
Type *shared_type(Type *a, Type *b); // a type that both fit, or NULL
bool has_error(const Type *t);
bool can_show(Type *t);
bool can_compare(Type *t);

typedef enum { VAR_LET, VAR_VAR, VAR_INPUT, VAR_LOOP } VarKind;

typedef struct Var Var;
struct Var {
  const char *name;
  Type *type;
  VarKind kind;
  int id;
  Loc loc;
  Fn *owner;    // the function it was made in. NULL in a default value
  bool marked;  // used for a moment by the checker
  Var *next;    // with the same place in the table of names
  int place;
};

// The value of an input or field that was not given. It becomes a small function, so that a
// long value is not written again at every call.
typedef struct Default Default;
struct Default {
  Node *value;
  Type *type;
  Loc loc;
  const char *name;
  int id, order; // order: 0 not checked, 1 busy, 2 ready
  Default **uses; // other default values that are needed to work this one out
  int use_count, use_cap;
};

typedef enum {
  // values
  N_INT, N_FLOAT, N_BOOL, N_NULL, N_TEXT, N_STRING, N_NAME, N_CALL, N_NEGATE, N_NOT, N_BINARY, N_IF,
  N_LIST,       // items
  N_MAP,        // items: key, value, key, value...
  N_FIELD,      // a.name
  N_METHOD,     // a.name(args)
  N_INDEX,      // a[b]
  N_SAFE,       // a?.name. `c` stands for the checked value of a, and is used inside b
  N_TEMP,       // a value the generator already has
  N_CONVERT,    // a, as the type of this node
  N_DEFAULT,    // a ?? b
  N_LAMBDA,     // fn
  N_FN_VALUE,   // fn, used as a value
  N_CALL_VALUE, // a(args), where a is any value
  N_NEW,        // class(args)
  N_CHOICE,     // enum.name(args)
  N_SUPER,      // super.name(args)
  N_TRY,        // try a
  N_CATCH,      // a catch b, or a catch name { b }
  N_MATCH,      // match a { arms }
  N_AWAIT,      // await a. The checker replaces it with a
  N_SQL,        // sql"...". items, like N_STRING
  N_HTML,       // html"...". items, like N_STRING. name: one letter for the place of each value
  N_DB,         // db.all<declared>(...) and others. op: DbCall
  // statements
  N_BLOCK, N_LET, N_SET, N_EXPR, N_WHILE, N_FOR, N_BREAK, N_CONTINUE, N_RETURN, N_FAIL
} NodeKind;

typedef enum { B_NONE, B_PRINT, B_DIV, B_TO_INT, B_TO_FLOAT, B_TO_DECIMAL, B_EXPECT,
  B_TITLE, B_HEADING, B_TEXT, B_LINK, B_RAW, B_GO_TO // only in pages; B_GO_TO also in apis
} Builtin;

typedef enum { DB_NONE, DB_ALL, DB_ONE, DB_RUN, DB_INSERT } DbCall;

typedef enum {
  M_NONE, M_PARSE,
  M_TEXT_LENGTH, M_TRIM, M_TEXT_CONTAINS, M_SPLIT, M_REPLACE, M_UPPER, M_LOWER, M_STARTS_WITH, M_ENDS_WITH,
  M_LIST_LENGTH, M_ADD, M_LIST_REMOVE, M_LIST_GET, M_EACH, M_FILTER, M_LIST_CONTAINS, M_SORT, M_JOIN,
  M_MAP_LENGTH, M_MAP_GET, M_SET, M_MAP_REMOVE, M_HAS, M_KEYS
} Method;

typedef enum { FOR_RANGE, FOR_LIST, FOR_MAP } ForKind;

typedef struct {
  const char *name; // NULL when given by position
  Loc loc;
  Node *value;
  int input; // which function input it fills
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
  int choice;
} Arm;

struct Node {
  NodeKind kind;
  Loc loc;
  Type *type;
  const char *name; // name, or the digits of a number
  int op;           // operator token. N_FOR: ForKind. N_SET: 0 after `x += 1` became `x = old + 1`
  bool flag;        // N_BOOL: value. N_LET: is `var`. N_WHILE: has a break. N_BLOCK: gives a value.
                    // N_FIELD, N_METHOD: written with `?.`. N_CATCH: b is a block. N_FAIL: is a PublicError
  bool fails;       // this call can fail
  signed char written; // is a number written in the code? 0 not known, 1 no, 2 yes, 3 yes with a point
  Node *a, *b, *c;  // N_SET: a is the new value, b is what changes, c is the N_TEMP for the old value
  Node **items;
  int item_count;
  Arg *args;
  int arg_count;
  Arm *arms;
  int arm_count;
  Type *declared;
  const char *name2; // N_FOR: the second name
  Loc loc2;
  Var *var, *var2;
  Fn *fn;
  Class *class;
  Table *table;
  Builtin builtin;
  Method method;
};

typedef struct {
  const char *name;
  Loc loc;
  Type *type;
  Default *fallback;
  Var *var;
} Input;

struct Fn {
  const char *name; // for a test: its description
  Loc loc;
  Input *inputs;
  int input_count;
  Type *result;
  Node *body; // NULL in an interface
  bool is_test, fails, is_async;
  bool is_page, is_api;
  // Functions of a class
  Class *class;
  bool is_private, is_override;
  Var *this_var;
  // Short functions
  bool is_short, is_line; // is_line: without { }
  bool is_loose; // `main` made from code that is outside all functions
  bool open_fails;        // starts to fail when it uses `try`
  Fn *outer;
  Var **captures;
  int capture_count, capture_cap;
  int id;
  bool used_as_value;
};

typedef struct {
  const char *name;
  Loc loc;
  Type *type;
  Default *fallback;
  bool is_var, is_private;
  Class *class;
} Field;

typedef struct { const char *name; Loc loc; } Name;

struct Class {
  const char *name;
  Loc loc;
  Type *type;
  bool is_interface;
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
  // Used by the generator
  Class *family, *members, *next_member;
  int walk;
  bool written;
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
  int walk; // used by the generator
};

// table notes of Note { id: auto }
typedef struct {
  const char *name;
  Loc loc;
  bool is_auto, is_unique;
  int max; // 0: no limit
  Loc max_loc;
  const char *references; // another table, or NULL
  Loc references_loc;
} TableField;

struct Table {
  const char *name;
  Loc loc;
  Name class_name;
  Class *class; // NULL when there is a mistake
  TableField *fields; // after check: one for each field of the class, in the same order
  int field_count;
  int id, auto_field;
};

// An `api` or a `page`.
typedef struct {
  const char *method, *path;
  Loc loc, path_loc;
  Fn *fn; // also has the inputs
} Route;

typedef struct {
  Fn **fns;
  int fn_count, fn_cap;
  Fn **tests;
  int test_count, test_cap;
  Default **defaults;
  int default_count, default_cap;
  Fn **lambdas;
  int lambda_count, lambda_cap;
  Class **classes;
  int class_count, class_cap;
  Enum **enums;
  int enum_count, enum_cap;
  Table **tables;
  int table_count, table_cap;
  Route **routes;
  int route_count, route_cap;
  bool uses_db;
} Program;

extern Class error_class; // what `catch err` gives
Fn *find_method(const Class *c, const char *name);
unsigned hash_text(const char *s);
int planned_stage(const char *word); // 0 when it is not a planned part of the language

typedef enum { MODE_CHECK, MODE_PROGRAM, MODE_TEST } Mode;

Program *parse(void);
void check(Program *program, Mode mode);
void generate(Program *program, Mode mode, Buf *out);
char *column_name(const char *field); // passwordHash becomes password_hash
bool parse_decimal(const char *digits, unsigned __int128 *out);

extern bool uses_web; // the program needs the web and database part of the runtime

// Runs all steps. Returns false when there were errors, which are in error_text.
bool compile(const char *path, const char *text, int len, Mode mode, Buf *out);

#endif
