// What the commands in tools.c, dev.c and lsp.c share with main.c.
#ifndef AN_TOOLS_H
#define AN_TOOLS_H
#include "packages.h"
#include <stdio.h>

_Noreturn void stop(const char *message, const char *detail);
FILE *open_file(const char *path, const char *how);
bool make_folder(const char *path); // false when it already exists
void remove_file(const char *path);
void remove_folder(const char *path); // only an empty one
bool file_exists(const char *path);
int read_start(const char *path, unsigned char *b, int most); // how many bytes it got, or -1
bool replace_file(const char *path, const Buf *text);         // in one step
void check_web(const Program *p);                             // web_check.c
int repair_web(void);
bool is_full_path(const char *p);
const char *plain_name(const char *path);
#ifdef _WIN32
wchar_t *wide(const char *s);
char *narrow(const wchar_t *w);
#endif
const char *read_from(const char *folder, const char *name, int *len, const char **problem);
const char *read_main_file(const char *path, int *len);
const char *own_folder(void);   // of this program, or NULL
const char *cache_folder(void); // for what can be made again, or NULL
const char *android_folder(void); // where `asaan install android` puts the tools, or NULL
extern const char *main_folder; // with a slash at the end, or empty
const char *find_c_compiler(void);
bool split_runtime(const char *text, Buf *code, Buf *lines); // split.c
const char *new_temp_folder(void);
void build(const char *compiler, const char *code, const char *folder, bool fast_program);

// False when it is not one of the commands in these files.
bool run_tool(int argc, char **argv, int *code);
const char *check_installed(const Need *need, const char **help); // see `check_package`
void take_local_packages(void); // for `asaan dev`: packages that come from a folder of this computer
int local_package_folders(const char ***list);
int dev(const char *path, bool https);
int language_server(void);
int mcp_server(void); // mcp_server.c
int run_self(const char *folder, const char *const *words, int seconds, const char **text, int *len, const char **stopped); // learn_run.h. `words` ends with NULL
int show_map(Program *p, const char *name); // map.c. name: NULL for all
int check_and_fix(const char *path); // repair.c
int guide(int count, char **words);  // guide.c
int ai_setup(void);
void new_agents(const char *folder); // with a slash at the end
int learn(const char *word, const char *to, int port); // word and to can be NULL. port 0: the usual one
int free_port(int from); // 0: none
int learn_serve(const char *home, const char *page, int port); // ends only when it cannot start, or runs already
const char *ready_website(const char *home); // the finished program of the folder `website`
extern bool is_dev;                 // the program that is built gets the reload helper
bool was_stopped(void);             // Ctrl+C was pressed in `asaan dev`

#endif
