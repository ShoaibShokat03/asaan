// Linux and macOS: sockets for visitors, stopping with Ctrl+C, and the files of a folder for http.h and pages.h.
#ifndef AN_POSIX_HTTP_H
#define AN_POSIX_HTTP_H

static an_net an_net_accept(an_net listener, char address[46]) {
  struct sockaddr_storage from;
  socklen_t size;
  an_net s;
  do size = sizeof from, s = accept(listener, (struct sockaddr *)&from, &size); while (s < 0 && (errno == EINTR || errno == ECONNABORTED));
  if (s < 0) {
    // Too many open files: the visitor stays in the queue, so without a rest this would use a whole core.
    if (errno == EMFILE || errno == ENFILE || errno == ENOMEM) Sleep(20);
    return AN_NO_NET;
  }
  int yes = 1;
  setsockopt(s, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes);
  if (!an_net_prepare(s) || getnameinfo((struct sockaddr *)&from, size, address, 46, NULL, 0, NI_NUMERICHOST)) return close(s), AN_NO_NET;
  return s;
}

// Port 0 picks a free one; *port then says which.
static an_net an_net_listen(const char *address, int *port, const char **reason) {
  if (!an_net_start()) return *reason = "The network does not work on this computer", AN_NO_NET;
  char number[16];
  snprintf(number, sizeof number, "%d", *port);
  struct addrinfo hints = {.ai_flags = AI_NUMERICHOST | AI_NUMERICSERV, .ai_socktype = SOCK_STREAM}, *found;
  if (*port < 0 || *port > 65535 || getaddrinfo(address, number, &hints, &found)) return *reason = "This address or port is not correct", AN_NO_NET;
  struct sockaddr_storage at;
  socklen_t size = sizeof at;
  int yes = 1, no = 0;
  an_net s = an_net_new(found->ai_family, SOCK_STREAM);
  // Without this, a stopped website could not start again for a minute. A port that is really in use is still refused.
  bool ok = s != AN_NO_NET && !setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
  if (ok && found->ai_family == AF_INET6) setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, address && !strcmp(address, "::") ? &no : &yes, sizeof yes);
  ok = ok && !bind(s, found->ai_addr, found->ai_addrlen) && !listen(s, 1000) && !getsockname(s, (struct sockaddr *)&at, &size);
  int code = errno;
  freeaddrinfo(found);
  if (ok) {
    *port = ntohs(at.ss_family == AF_INET6 ? ((struct sockaddr_in6 *)&at)->sin6_port : ((struct sockaddr_in *)&at)->sin_port);
    return s;
  }
  *reason = code == EADDRINUSE ? "Another program already uses this port, or it is not allowed"
    : code == EACCES || code == EPERM ? "This program is not allowed to use this port. Below 1024, only the administrator may" : "The server could not start on this address";
  if (s != AN_NO_NET) close(s);
  return AN_NO_NET;
}

// Opens a file in a folder for visitors. `path` has / between its parts, and the caller has refused names such as
// `..`. No link is followed, and only a normal file is given. -1 when there is none.
static int an_file_for_visitors(const char *folder, const char *path, struct stat *info) {
  char part[256];
  int at = open(folder, O_RDONLY | O_DIRECTORY | O_CLOEXEC);
  for (const char *p = path; at >= 0;) {
    const char *end = strchr(p, '/');
    size_t len = end ? (size_t)(end - p) : strlen(p);
    int next = -1;
    if (len && len < sizeof part) {
      memcpy(part, p, len);
      part[len] = 0;
      if (strcmp(part, ".") && strcmp(part, "..")) next = openat(at, part, O_RDONLY | O_NOFOLLOW | O_NONBLOCK | O_CLOEXEC | (end ? O_DIRECTORY : 0));
    }
    close(at);
    at = next;
    if (!end) break;
    p = end + 1;
  }
  if (at < 0) return -1;
  bool ok = !fstat(at, info) && S_ISREG(info->st_mode);
#ifdef __APPLE__
  // This disk finds `LOGO.png` also when its name is `logo.png`. The address must be right, because on Linux it would not work.
  char real[4096];
  size_t want = strlen(path), have;
  bool plain = true;
  for (const char *c = path; *c; c++) plain = plain && (unsigned char)*c < 0x80; // other letters can be written in two ways
  if (ok && plain) ok = fcntl(at, F_GETPATH, real) >= 0 && (have = strlen(real)) > want && !strcmp(real + have - want, path);
#endif
  if (!ok) close(at), at = -1;
  return at;
}

static uint64_t an_file_changed(const struct stat *info) {
#ifdef __APPLE__
  return (uint64_t)info->st_mtimespec.tv_sec * 1000000000u + (uint64_t)info->st_mtimespec.tv_nsec;
#else
  return (uint64_t)info->st_mtim.tv_sec * 1000000000u + (uint64_t)info->st_mtim.tv_nsec;
#endif
}
#endif
