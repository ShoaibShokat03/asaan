// The small web server of `asaan learn`: gives the finished pages to a browser on this computer, and to nobody else.
// It knows its pages by name and holds them in memory, so no request can reach another file.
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
#include <signal.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
typedef int Socket;
#define NO_SOCKET (-1)
#define close_socket close
#endif

enum { FIRST_PORT = 27226, PORTS = 10, VISITORS = 40, REQUEST = 8192 }; // 27226 is ASAAN on the keys of a phone. Other programs do not use it
static const char *const hello = "/asaan-learn"; // a second `asaan learn` asks this, and uses the server that already runs

typedef struct { Socket socket; int len; char text[REQUEST]; } Visitor;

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
  const char *ask = text_format("GET %s HTTP/1.1\r\nHost: localhost\r\n\r\n", hello);
  char answer[1024];
  int len = 0;
  if (!connect(s, (struct sockaddr *)&a, sizeof a) && send_all(s, ask, strlen(ask)))
    for (int n; len < (int)sizeof answer - 1 && (n = (int)recv(s, answer + len, (int)sizeof answer - 1 - len, 0)) > 0;) len += n;
  answer[len] = 0;
  close_socket(s);
  return strstr(answer, "\r\n\r\nasaan-learn " LANG_VERSION "\n") != NULL;
}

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

static void answer(Socket s, const char *status, const char *type, const char *data, size_t len, bool only_head) {
  char head[512];
  snprintf(head, sizeof head, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-cache\r\nX-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nConnection: close\r\n\r\n", status, type, len);
  if (send_all(s, head, strlen(head)) && !only_head) send_all(s, data, len);
}

// Another website could give its own name the address of this computer. So the name must be ours.
static bool own_name(const char *request) {
  const char *host = NULL;
  for (const char *line = strstr(request, "\r\n"); line && !host; line = strstr(line + 2, "\r\n"))
    if (!strncmp(line + 2, "Host:", 5) || !strncmp(line + 2, "host:", 5)) host = line + 7;
  if (!host) return false;
  host += strspn(host, " ");
  size_t len = strcspn(host, ":\r ");
  return (len == 9 && !memcmp(host, "localhost", 9)) || (len == 9 && !memcmp(host, "127.0.0.1", 9));
}

static void serve(Socket s, char *request, const LearnFile *all, int count) {
  bool head = !strncmp(request, "HEAD /", 6);
  if (!head && strncmp(request, "GET /", 5)) { answer(s, "405 Method Not Allowed", "text/plain", "Only GET\n", 9, false); return; }
  if (!own_name(request)) { answer(s, "403 Forbidden", "text/plain", "Open http://localhost\n", 22, head); return; }
  const char *path = request + (head ? 5 : 4);
  size_t len = strcspn(path, " ?#\r\n");
  if (len == strlen(hello) && !memcmp(path, hello, len)) { answer(s, "200 OK", "text/plain", "asaan-learn " LANG_VERSION "\n", strlen("asaan-learn " LANG_VERSION "\n"), head); return; }
  if (len == 1) path = "/index.html", len = 11;
  const LearnFile *missing = NULL;
  for (int i = 0; i < count; i++) {
    const char *name = all[i].name, *end = strrchr(name, '.');
    if (!strcmp(name, "404.html")) missing = &all[i];
    if (strlen(name) != len - 1 || memcmp(name, path + 1, len - 1)) continue;
    answer(s, "200 OK", !strcmp(end, ".css") ? "text/css; charset=utf-8" : !strcmp(end, ".js") ? "text/javascript; charset=utf-8" : "text/html; charset=utf-8", all[i].data, all[i].len, head);
    return;
  }
  answer(s, "404 Not Found", "text/html; charset=utf-8", missing ? missing->data : "", missing ? missing->len : 0, head);
}

int learn_serve(const LearnFile *all, int count, const char *page, int port) {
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
    const char *address = text_format("http://localhost:%d/%s", at, page);
    bool opened = open_browser(address);
    return printf("The guide already runs. %s: %s\n", opened ? "It is open in your browser" : "Open it in your browser", address), 0;
  }
  if (door == NO_SOCKET) {
    if (port) stop("Another program uses this port. Choose another one, such as: ", LANG " learn --port 27300");
    stop("There is no free port for the pages. Choose one, such as: ", LANG " learn --port 28000");
  }
  const char *address = text_format("http://localhost:%d/%s", at, page);
  bool opened = open_browser(address);
  printf("%s: %s\nTo stop it, press Ctrl+C or close this window.\n", opened ? "The guide is open in your browser" : "Open this in your browser", address);
  fflush(stdout);

  static Visitor visitors[VISITORS]; // a browser can open a connection and say nothing for a while, so nobody waits for another one
  int now = 0;
  for (;;) {
    fd_set ready;
    FD_ZERO(&ready);
    FD_SET(door, &ready);
    Socket top = door;
    for (int i = 0; i < now; i++) {
      FD_SET(visitors[i].socket, &ready);
      if (visitors[i].socket > top) top = visitors[i].socket;
    }
    if (select((int)top + 1, &ready, NULL, NULL, NULL) < 0) continue;
    for (int i = now - 1; i >= 0; i--) {
      Visitor *v = &visitors[i];
      if (!FD_ISSET(v->socket, &ready)) continue;
      int n = (int)recv(v->socket, v->text + v->len, REQUEST - 1 - v->len, 0);
      if (n > 0) v->text[v->len += n] = 0;
      bool whole = n > 0 && strstr(v->text, "\r\n\r\n");
      if (n > 0 && !whole && v->len < REQUEST - 1) continue;
      if (whole) serve(v->socket, v->text, all, count);
      close_socket(v->socket);
      if (i != --now) *v = visitors[now];
    }
    if (!FD_ISSET(door, &ready)) continue;
    Socket s = accept(door, NULL, NULL);
    if (s == NO_SOCKET) continue;
    if (now == VISITORS) { // the oldest one goes
      close_socket(visitors[0].socket);
      memmove(visitors, visitors + 1, sizeof *visitors * --now);
    }
    set_patience(s, 5);
    visitors[now].socket = s, visitors[now].len = 0, visitors[now].text[0] = 0;
    now++;
  }
}
