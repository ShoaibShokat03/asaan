// load port path visitors milliseconds most expected.txt
// Many visitors ask for the same address again and again, each on one connection that stays open. When the
// server closes it, the visitor connects again. Every answer must be 200 with exactly the bytes of expected.txt.
// Prints: requests per second, middle time, time that 99% stay under (both in ms), requests, connections.
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { SOCKET s; int have; double start; char *data; } Visitor;

enum { ROOM = 1 << 17 };
static char request[1000], *expected;
static int request_len, expected_len, connections;
static struct sockaddr_in server;
static LARGE_INTEGER second;

static double now_ms(void) {
  LARGE_INTEGER t;
  QueryPerformanceCounter(&t);
  return (double)t.QuadPart * 1000 / (double)second.QuadPart;
}

static _Noreturn void stop(const char *what, const char *data, int len) {
  fprintf(stderr, "%s (error %d)\n%.*s\n", what, WSAGetLastError(), len > 600 ? 600 : len, data);
  exit(1);
}

static void visit(Visitor *v) { // on a new connection when there is none. Connecting counts as part of the time
  v->start = now_ms();
  v->have = 0;
  if (v->s == INVALID_SOCKET) {
    v->s = socket(AF_INET, SOCK_STREAM, 0);
    if (connect(v->s, (struct sockaddr *)&server, sizeof server)) stop("cannot connect", "", 0);
    int yes = 1;
    u_long no_wait = 1;
    setsockopt(v->s, IPPROTO_TCP, TCP_NODELAY, (char *)&yes, sizeof yes);
    ioctlsocket(v->s, FIONBIO, &no_wait);
    connections++;
  }
  if (send(v->s, request, request_len, 0) != request_len) stop("cannot send", "", 0);
}

static const char *header(const char *data, const char *name) { // the value, or NULL. `data` ends after the headers
  size_t len = strlen(name);
  for (const char *line = strstr(data, "\r\n"); line; line = strstr(line + 2, "\r\n"))
    if (!_strnicmp(line + 2, name, len) && line[2 + len] == ':') return line + 3 + len + strspn(line + 3 + len, " ");
  return NULL;
}

// Is the whole answer here? Stops the program when it is wrong.
static bool is_complete(Visitor *v, bool *closes) {
  v->data[v->have] = 0;
  char *end = strstr(v->data, "\r\n\r\n");
  if (!end) return false;
  end[2] = 0;
  const char *size = header(v->data, "Content-Length"), *connection = header(v->data, "Connection");
  int len = size ? atoi(size) : -1, body = v->have - (int)(end + 4 - v->data);
  *closes = connection && !_strnicmp(connection, "close", 5);
  bool good = !strncmp(v->data, "HTTP/1.1 200", 12) || !strncmp(v->data, "HTTP/1.0 200", 12);
  end[2] = '\r';
  if (!good || len != expected_len || body > len) stop("wrong answer", v->data, v->have);
  if (body < len) return false;
  if (memcmp(end + 4, expected, (size_t)len)) stop("wrong text in the answer", v->data, v->have);
  return true;
}

static int compare(const void *a, const void *b) { return (*(const double *)a > *(const double *)b) - (*(const double *)a < *(const double *)b); }

int main(int argc, char **argv) {
  WSADATA w;
  if (argc != 7 || WSAStartup(MAKEWORD(2, 2), &w)) return 2;
  QueryPerformanceFrequency(&second);
  int count = atoi(argv[3]), most = atoi(argv[5]), done = 0, started = 0;
  FILE *f = fopen(argv[6], "rb");
  if (!f || count < 1 || count > 1000 || most < 1) return 2;
  expected = malloc(ROOM);
  expected_len = (int)fread(expected, 1, ROOM, f);
  fclose(f);
  server = (struct sockaddr_in){.sin_family = AF_INET, .sin_port = htons((unsigned short)atoi(argv[1])), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  request_len = snprintf(request, sizeof request, "GET %s HTTP/1.1\r\nHost: localhost:%s\r\nAccept: */*\r\nConnection: keep-alive\r\n\r\n", argv[2], argv[1]);

  Visitor *all = calloc((size_t)count, sizeof *all);
  WSAPOLLFD *wait = calloc((size_t)count, sizeof *wait);
  double *times = malloc((size_t)(most + count) * sizeof *times), start = now_ms(), end = start + atoi(argv[4]);
  for (int i = 0; i < count; i++) {
    all[i] = (Visitor){.s = INVALID_SOCKET, .data = malloc(ROOM + 1)};
    visit(&all[i]);
    started++;
  }
  while (done < started) {
    for (int i = 0; i < count; i++) wait[i] = (WSAPOLLFD){.fd = all[i].s, .events = POLLRDNORM};
    if (WSAPoll(wait, (ULONG)count, 10000) <= 0) stop("no answer for 10 seconds", "", 0);
    for (int i = 0; i < count; i++) {
      Visitor *v = &all[i];
      if (v->s == INVALID_SOCKET || !wait[i].revents) continue;
      int n = recv(v->s, v->data + v->have, ROOM - v->have, 0);
      if (n < 0 && WSAGetLastError() == WSAEWOULDBLOCK) continue;
      if (n <= 0) stop("the connection was closed too early", v->data, v->have);
      v->have += n;
      bool closes;
      if (!is_complete(v, &closes)) continue;
      double now = now_ms();
      times[done++] = now - v->start;
      bool more = now < end && started < most;
      if (!more) setsockopt(v->s, SOL_SOCKET, SO_LINGER, (char *)&(struct linger){1, 0}, sizeof(struct linger)); // else Windows keeps the port for minutes, and none is left
      if (closes || !more) closesocket(v->s), v->s = INVALID_SOCKET;
      if (more) visit(v), started++;
    }
  }
  double took = now_ms() - start;
  qsort(times, (size_t)done, sizeof *times, compare);
  printf("%.0f %.3f %.3f %d %d\n", done * 1000 / took, times[done / 2], times[(int)((done - 1) * 0.99)], done, connections);
  return 0;
}
