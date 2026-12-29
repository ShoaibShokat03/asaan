// A small library with all that a C library can ask for. See parts.an and test.mjs
#include <stdbool.h>
#include <stdint.h>
#define PARTS_MOST 64
#define PARTS_MASK 0x10
enum parts_color { RED, GREEN = 5, BLUE };
typedef struct Point { int32_t x, y; } Point;
typedef struct { char kind; float at[3]; double weight; Point place; char name[8]; uint16_t wide[4]; unsigned char id[4]; bool on; uint8_t small; int64_t big; const char *note; } Item;
typedef struct Doc Doc;
typedef bool (*Each)(int number, const char *name, void *user);
Point point_add(Point a, Point b);
int point_size(const Point *p);
void point_move(Point *p, int by);
bool item_make(Item *item, int number);
double item_weight(const Item *item);
int item_note(const Item *item);
int layout(void);
int divide(int a, int b, int *rest);
int name_of(int number, char *name, int room);
int count_up(int *value);
void flip(unsigned char *data, int64_t length);
float sum_floats(const float *numbers, int count);
void doubled(int32_t *numbers, int count);
void squares(int64_t *numbers, int count);
int each_number(int count, Each each, void *user);
int call_late(void);
int sum_points(int count, int (*of)(const Point *p));
int wide_length(const uint16_t *text);
const uint16_t *wide_text(void);
const unsigned char *raw_data(int *length);
Doc *doc_open(const char *name);
int doc_make(const char *name, Doc **doc);
Doc *doc_same(Doc *doc);
const char *doc_name(const Doc *doc);
void doc_close(Doc *doc);
int docs_open(void);
int log_line(const char *format, ...);
