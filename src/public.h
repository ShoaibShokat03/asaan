#ifndef AN_SRC_PUBLIC_H
#define AN_SRC_PUBLIC_H
#include "asaan.h"

// Adds the folder `public` to the C code. With `pack`, all its files are copied into that file, which gcc
// then puts inside the program. Gives a problem, or NULL. No such folder is not a problem.
const char *add_public(const char *main_folder, const char *pack, Buf *code, int *count);

#endif
