# Asaan on Linux: what is needed

**Asaan does not work on Linux yet.** Nothing on this page was built or run on Linux. It is a list made by reading the
code of version 0.4.0, to plan the work. The sizes are estimates in lines of C.

## The compiler

| File | State | Work |
|---|---|---|
| `lexer.c`, `parser.c`, `types.c`, `check.c`, `generate.c`, `html.c`, `util.c`, `format.c`, `editor.c` | No Windows calls | None is expected |
| `main.c` | Has code for Linux that nobody has built | Test it. `own_folder` must read `/proc/self/exe`. `-lws2_32` and `-lbcrypt` must go, `-ldl -lm` must come. About 30 lines |
| `lsp.c`, `tools.c` | The few Windows calls have another way for Linux | Test them |
| `dev.c` | Windows only. On Linux it says so | `fork`, a process group and signals instead of jobs, `stat` for the times. About 200 lines |
| `build.bat`, `test.ps1`, `tests\*.ps1` | Windows only | A `build.sh` of 10 lines. The tests need PowerShell 7, or a new runner |

Two things to look at:

- The compiler and the programs ask Windows for a stack of 64 MB. Linux gives 8 MB, and the linker cannot change that.
  Run `main` in a thread with a stack of 64 MB, or use `setrlimit` and start again. About 20 lines.
- Names of files: Linux knows `Shop.an` and `shop.an` as two files. The import rules already ask
  for the exact name, so only the main file needs care.

## The runtime

| File | Lines | Uses from Windows | Work |
|---|---|---|---|
| `runtime.h` | 1404 | Console letters, the message for a full stack | The rest already has a way for Linux. A full stack needs `sigaltstack` and a handler for `SIGSEGV`: 40 lines |
| `values.h`, `json.h` | 902 | Nothing | None is expected |
| `crypto.h` | 299 | BCrypt: random bytes, SHA-256, HMAC, PBKDF2. It stops with `#error` | `getrandom`, and OpenSSL (`libcrypto`) for the rest: 80 lines. It must pass the same test numbers |
| `std.h` | 1030 | About 60 calls for files, settings and time | The biggest part, about 400 lines. See below |
| `http.h` | 962 | Winsock, in one marked block of 100 lines. It stops with `#error` | The same block with `poll`, `fcntl` and `errno`: 90 lines. `SIGPIPE` must be ignored |
| `db.h` | 927 | Loading a library, reading settings. It stops with `#error` | `dlopen`, `dlsym`, `getenv`: 60 lines. Never load from the current folder |
| `db_sqlite.h` | 239 | `winsqlite3.dll` | `libsqlite3.so.0`: a few lines. It must be installed on the server |
| `db_mysql.h`, `db_postgres.h` | 495 | Names of DLL files | `libmariadb.so.3` and `libpq.so.5`: a few lines each |
| `web.h` | 693 | Ctrl+C, `__mingw_vsnprintf` | `sigaction` for `SIGINT` and `SIGTERM`, `vsnprintf`: 20 lines |
| `dev.h` | 72 | `_wgetenv`, `_wfopen` | 5 lines |

Names with `wchar_t` in `db.h` and `std.h` must become plain `char`. `gnu_printf` in two places is only a hint for
warnings. `__declspec` and `__stdcall` are only in the parts above.

The files in `std.h` need the most care, because they keep a visitor inside the folder of the program:

- `openat2` with `RESOLVE_BENEATH` does what the checks with `GetFinalPathNameByHandleW` do now. Older systems need a
  walk with `openat` and `O_NOFOLLOW`, one part at a time.
- The refused names (`.env`, code, databases) must stay refused. Short names such as `BUILD~1` do not exist on Linux.
- Writing a file in one step is `rename` after `fsync`.
- All tests for closed files in `tests\site\run.ps1` must pass there too.

## The order

1. The compiler with `print` programs: `main.c`, the stack, `build.sh`. About 100 lines.
2. `http.h`, `web.h`, `db.h` and SQLite: a website runs. About 200 lines.
3. `std.h` and `crypto.h`: files, settings and logins. About 500 lines.
4. `dev.c`, about 200 lines.

Together about 1000 lines, and as much work again for testing. New parts of 0.4.0 that are not in this list (many
visitors at once, logins, uploads, timed jobs) also need a look: fibers are `CreateFiber` on Windows and `ucontext` or
threads on Linux.

The first need is a Linux computer (or WSL) to build and test on. There was none for this work.
