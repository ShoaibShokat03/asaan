#include <stdlib.h>
#include <string.h>
#include <stdint.h>
typedef struct { char name[40]; } Shape;
int area(int width, int height) { return width * height; }
Shape *shape_open(const char *name) {
  if (!*name) return NULL;
  Shape *s = calloc(1, sizeof *s);
  strncpy(s->name, name, 39);
  return s;
}
const char *shape_name(Shape *s) { return s->name; }
void shape_close(Shape *s) { free(s); }
int sum(const unsigned char *data, int64_t length) {
  int all = 0;
  for (int64_t i = 0; i < length; i++) all += data[i];
  return all;
}
