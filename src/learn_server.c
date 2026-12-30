// Runs the website of Asaan (the folder `website`) for `asaan learn`: chooses a port, starts it only for this computer, and opens the browser.
#define _CRT_RAND_S // rand_s, for the key of learn_run.h
#include "tools.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <windows.h>
#include <shellapi.h>
typedef SOCKET Socket;
#define NO_SOCKET INVALID_SOCKET
#define close_socket closesocket
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
typedef int Socket;
#define NO_SOCKET (-1)
#define close_socket close
#endif

enum { FIRST_PORT = 27226, PORTS = 10 }; // 27226 is ASAAN on the keys of a phone. Other programs do not use it
static const char *const hello = "/asaan-learn"; // website/site.an answers this. A second `asaan learn` uses the website that already runs

static struct sockaddr_in own_address(int port) {
  struct sockaddr_in a = {0};
  a.sin_family = AF_INET;
  a.sin_port = htons((unsigned short)port);
  a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  return a;
}

static void set_patience(Socket s, int seconds) {
#ifdef _WIN32
  DWORD time = (DWORD)seconds * 1000;
#else
  struct timeval time = {seconds, 0};
#endif
  setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&time, sizeof time);
  setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&time, sizeof time);
}

static Socket listen_at(int port) {
  Socket s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == NO_SOCKET) return s;
  int yes = 1;
#ifdef _WIN32
  setsockopt(s, SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char *)&yes, sizeof yes);
#else
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
#endif
  struct sockaddr_in a = own_address(port);
  if (!bind(s, (struct sockaddr *)&a, sizeof a) && !listen(s, 32)) return s;
  close_socket(s);
  return NO_SOCKET;
}

int free_port(int from) { // 0: none is free
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data)) return 0;
#endif
  for (int port = from; port < from + 50; port++) {
    Socket s = listen_at(port);
    if (s != NO_SOCKET) return close_socket(s), port;
  }
  return 0;
}

static bool send_all(Socket s, const char *data, size_t len) {
  while (len) {
    int n = (int)send(s, data, len > 65536 ? 65536 : (int)len, 0);
    if (n <= 0) return false;
    data += n, len -= (size_t)n;
  }
  return true;
}

// Is it our own server, with the same version?
static bool is_ours(int port) {
  Socket s = socket(AF_INET, SOCK_STREAM, 0);
  if (s == NO_SOCKET) return false;
  set_patience(s, 2);
  struct sockaddr_in a = own_address(port);
  const char *ask = text_format("GET %s HTTP/1.1\r\nHost: localhost\r\nConnection: close\r\n\r\n", hello);
  char answer[4096];
  int len = 0;
  if (!connect(s, (struct sockaddr *)&a, sizeof a) && send_all(s, ask, strlen(ask)))
    for (int n; len < (int)sizeof answer - 1 && (n = (int)recv(s, answer + len, (int)sizeof answer - 1 - len, 0)) > 0;) len += n;
  answer[len] = 0;
  close_socket(s);
  return strstr(answer, "\"asaan-learn " LANG_VERSION "\"") != NULL;
}

#include "learn_run.h"

static bool open_browser(const char *address) {
  if (getenv("ASAAN_NO_BROWSER")) return false; // for the tests
#ifdef _WIN32
  return (INT_PTR)ShellExecuteA(NULL, "open", address, NULL, NULL, SW_SHOWNORMAL) > 32;
#else
#ifdef __APPLE__
  const char *program = "open";
#else
  const char *program = "xdg-open";
  if (!getenv("DISPLAY") && !getenv("WAYLAND_DISPLAY")) return false;
#endif
  pid_t child = fork();
  if (!child) {
    if (!freopen("/dev/null", "w", stderr) || !freopen("/dev/null", "w", stdout)) _exit(1);
    execlp(program, program, address, (char *)NULL);
    _exit(1);
  }
  return child > 0;
#endif
}

// ---------- The program with the website ----------

#ifdef _WIN32
static HANDLE site;

static bool start_site(const char *exe, const char *home, int port) {
  wchar_t number[20];
  swprintf(number, 20, L"%d", port);
  static const wchar_t *const others[] = {L"HTTPS_CERT", L"HTTPS_KEY", L"SITE_URL", L"CORES", L"ASAAN_DEV", L"ASAAN_DEV_HTTPS"}; // meant for other websites
  for (size_t i = 0; i < sizeof others / sizeof *others; i++) SetEnvironmentVariableW(others[i], NULL);
  SetEnvironmentVariableW(L"PORT", number);
  SetEnvironmentVariableW(L"HOST", L"127.0.0.1"); // nobody else can open it
  SetEnvironmentVariableW(L"ASAAN_LEARN", wide(LANG_VERSION));
  // When we end, for whatever reason, Windows also ends the website.
  HANDLE job = CreateJobObjectW(NULL, NULL);
  JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = {0};
  limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
  if (job && SetInformationJobObject(job, JobObjectExtendedLimitInformation, &limits, sizeof limits)) AssignProcessToJobObject(job, GetCurrentProcess());
  SECURITY_ATTRIBUTES shared = {sizeof shared, NULL, TRUE};
  HANDLE quiet = CreateFileW(L"NUL", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, &shared, OPEN_EXISTING, 0, NULL); // we say the address ourselves
  STARTUPINFOW info = {.cb = sizeof info, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = quiet, .hStdError = GetStdHandle(STD_ERROR_HANDLE)};
  PROCESS_INFORMATION made;
  bool ok = CreateProcessW(wide(exe), wide(text_format("\"%s\"", exe)), NULL, NULL, TRUE, 0, NULL, wide(home), &info, &made);
  if (quiet != INVALID_HANDLE_VALUE) CloseHandle(quiet);
  if (ok) CloseHandle(made.hThread), site = made.hProcess;
  return ok;
}

// Waits so long. True when the website has ended.
static bool site_ended(int ms, int *code) {
  DWORD result = 1;
  if (WaitForSingleObject(site, ms < 0 ? INFINITE : (DWORD)ms) == WAIT_TIMEOUT) return false;
  GetExitCodeProcess(site, &result);
  *code = (int)result;
  return true;
}
#else
static volatile pid_t site;

static void on_end(int number) {
  if (site > 0) kill(site, SIGTERM);
  if (run_child > 0) kill(-run_child, SIGKILL);
  _exit(128 + number);
}

static bool start_site(const char *exe, const char *home, int port) {
  static const char *const others[] = {"HTTPS_CERT", "HTTPS_KEY", "SITE_URL", "CORES", "ASAAN_DEV", "ASAAN_DEV_HTTPS"}; // meant for other websites
  for (size_t i = 0; i < sizeof others / sizeof *others; i++) unsetenv(others[i]);
  setenv("PORT", text_format("%d", port), 1);
  setenv("HOST", "127.0.0.1", 1); // nobody else can open it
  setenv("ASAAN_LEARN", LANG_VERSION, 1);
  fflush(stdout);
  site = fork();
  if (!site) {
    int quiet = open("/dev/null", O_WRONLY); // we say the address ourselves
    if (quiet >= 0) dup2(quiet, 1);
    if (chdir(home)) _exit(1);
    execl(exe, exe, (char *)NULL);
    _exit(1);
  }
  signal(SIGINT, on_end), signal(SIGTERM, on_end), signal(SIGHUP, on_end);
  return site > 0;
}

// Waits so long. True when the website has ended.
static bool site_ended(int ms, int *code) {
  int status = 0;
  for (int i = 0;; i += 20) {
    pid_t got = waitpid(site, &status, ms < 0 ? 0 : WNOHANG);
    if (got == site) return *code = WIFEXITED(status) ? WEXITSTATUS(status) : 1, true;
    if (ms >= 0 && i >= ms) return false;
    if (ms >= 0) nanosleep(&(struct timespec){0, 20000000}, NULL);
  }
}
#endif

int learn_serve(const char *home, const char *page, int port) {
#ifdef _WIN32
  WSADATA data;
  if (WSAStartup(MAKEWORD(2, 2), &data)) stop("Windows gives no network, so the pages cannot be shown. This makes them as files: ", LANG " learn --to guide-pages");
#else
  signal(SIGPIPE, SIG_IGN);
#endif
  Socket door = NO_SOCKET;
  int at = port ? port : FIRST_PORT, last = port ? port : FIRST_PORT + PORTS - 1;
  for (; at <= last; at++) {
    if ((door = listen_at(at)) != NO_SOCKET) break;
    if (!is_ours(at)) continue;
    const char *address = text_format("http://localhost:%d%s", at, page);
    bool opened = open_browser(address);
    return printf("The website already runs. %s: %s\n", opened ? "It is open in your browser" : "Open it in your browser", address), 0;
  }
  if (door == NO_SOCKET) {
    if (port) stop("Another program uses this port. Choose another one, such as: ", LANG " learn --port 27300");
    stop("There is no free port for the pages. Choose one, such as: ", LANG " learn --port 28000");
  }
  close_socket(door); // it was only to see that the port is free
  const char *exe = ready_website(home);
  bool runs = start_runner();
  set_env("TRY_ASAAN", runs ? run_key : NULL);
  if (!start_site(exe, home, at)) stop("The website could not start: ", exe);
  static const char *const ours[] = {"TRY_ASAAN", "PORT", "HOST", "ASAAN_LEARN"}; // not for the programs of "Try it"
  for (size_t i = 0; i < sizeof ours / sizeof *ours; i++) set_env(ours[i], NULL);
  int code = 1;
  for (int i = 0; !is_ours(at); i++) {
    if (site_ended(50, &code)) return fputs("Error: The website of the guide has ended\n", stderr), code ? code : 1;
    if (i == 200) stop("The website does not answer. Start it again: ", LANG " learn");
  }
  const char *address = text_format("http://localhost:%d%s", at, page);
  const char *with_key = runs ? text_format("http://localhost:%d/asaan-open?key=%s&to=%s", at, run_key, page) : address; // the key makes "Try it" work in this browser
  bool opened = open_browser(with_key);
  if (!opened) address = with_key;
  printf("%s: %s\nTo stop it, press Ctrl+C or close this window.\n", opened ? "The guide is open in your browser" : "Open this in your browser", address);
  fflush(stdout);
  if (!runs) return site_ended(-1, &code), code;
  while (!site_ended(0, &code)) run_what_comes();
  return code;
}
