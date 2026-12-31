// Asking other servers over HTTP and HTTPS, without holding up other tasks. Works only inside a task.
// HTTPS uses what is part of Windows (Schannel). Certificates are always checked; there is no way to
// switch that off. Programs that use this must be linked with -lws2_32 -lsecur32.
#ifndef AN_FETCH_H
#define AN_FETCH_H
#ifndef AN_HTTP_H
#include "http.h"
#endif
#ifdef _WIN32
#define SECURITY_WIN32
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

typedef struct {
  const char *method;           // NULL: GET
  an_view body;
  const an_http_pairs *headers; // can be NULL
  int time_ms;                  // for everything together. 0: 30 seconds
  int64_t max_size;             // of the answer. 0: 10 MB
  int redirects;                // how many to follow. 0: 5, -1: none
  bool public_only;             // for addresses that come from users: refuses this computer and private networks
  bool known_server;            // with public_only: the first server may be private, but not one that it sends us to
  void (*piece)(void *data, int status, const char *text, int64_t len); // or NULL: gets the answer while it comes
  void *piece_data;
} an_fetch_options;

typedef struct {
  int status;
  an_http_pairs headers;
  an_bytes body;
} an_fetch_answer;

typedef enum { AN_FETCH_BAD_INPUT = 1, AN_FETCH_NOT_ALLOWED, AN_FETCH_NETWORK } an_fetch_kind; // network: the server may or may not have got it
typedef struct { an_fetch_kind kind; const char *message; } an_fetch_error;

static void an_fetch_answer_free(an_fetch_answer *a) {
  an_http_pairs_free(&a->headers);
  an_grow_free(&a->body);
  a->status = 0;
}

static bool an_fetch_failed(an_fetch_error *e, an_fetch_kind kind, const char *message) {
  *e = (an_fetch_error){kind, message};
  return false;
}
#define AN_FETCH_LATE "The other server took too long"
#define AN_FETCH_NO_MEMORY "There is not enough memory to ask the other server"
#define AN_FETCH_BROKEN "The connection to the other server broke"

#ifdef _WIN32
// Not in every version of the headers.
int WSAAPI GetAddrInfoExCancel(LPHANDLE);
int WSAAPI GetAddrInfoExOverlappedResult(LPOVERLAPPED);
#endif

// ---------- Addresses ----------

typedef struct {
  bool tls;
  int port;
  char host[256]; // small letters; an IPv6 address without [ ]
  an_bytes path;   // with the part after ?
} an_url;

static bool an_url_read(an_view text, an_url *u) {
  *u = (an_url){0};
  int64_t start = text.len > 7 && an_view_is((an_view){text.data, 7}, "http://") ? 7 : text.len > 8 && an_view_is((an_view){text.data, 8}, "https://") ? 8 : 0;
  if (!start) return false;
  u->tls = start == 8;
  u->port = u->tls ? 443 : 80;
  int64_t end = start, i;
  while (end < text.len && !strchr("/?#", text.data[end])) end++; // strchr also finds a 0 byte, which is refused below
  bool six = text.data[start] == '[';
  int64_t host = start + six, host_end = host;
  while (host_end < end && text.data[host_end] != (six ? ']' : ':')) host_end++;
  if (host_end == host || host_end - host > 253 || (six && host_end == end)) return false;
  for (i = host; i < host_end; i++) { // so no user names, and no letters outside a-z
    char c = an_lower(text.data[i]);
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '.' || (six ? c == ':' : c == '-' || c == '_'))) return false;
    u->host[i - host] = c;
  }
  i = host_end + six;
  if (i < end) {
    if (text.data[i++] != ':' || end - i > 5 || i == end) return false;
    for (u->port = 0; i < end; i++) {
      if (text.data[i] < '0' || text.data[i] > '9') return false;
      u->port = u->port * 10 + (text.data[i] - '0');
    }
    if (!u->port || u->port > 65535) return false;
  }
  if (end == text.len || text.data[end] != '/') an_grow_add(&u->path, "/", 1);
  for (i = end; i < text.len && text.data[i] != '#'; i++) {
    unsigned char c = (unsigned char)text.data[i];
    char b[4];
    if (c < 0x20 || c == 0x7F) return an_grow_free(&u->path), false;
    an_grow_add(&u->path, b, snprintf(b, sizeof b, c == ' ' || c > 0x7F ? "%%%02X" : "%c", c));
  }
  if (u->path.failed) return an_grow_free(&u->path), false;
  return true;
}

// Where a redirect leads: a whole address, //host/path, /path, ?query or a name next to the last one.
static bool an_url_join(const an_url *from, an_view to, an_url *out) {
  an_bytes g = {0};
  char port[16];
  int64_t colon = 0;
  while (colon < to.len && !strchr("/?#:", to.data[colon])) colon++;
  if (colon < to.len && to.data[colon] == ':') return an_url_read(to, out);
  an_grow_add(&g, from->tls ? "https:" : "http:", from->tls ? 6 : 5);
  if (to.len < 2 || memcmp(to.data, "//", 2)) {
    bool six = strchr(from->host, ':');
    an_grow_add(&g, six ? "//[" : "//", six ? 3 : 2);
    an_grow_add(&g, from->host, (int64_t)strlen(from->host));
    an_grow_add(&g, port, snprintf(port, sizeof port, "%s:%d", six ? "]" : "", from->port));
    int64_t keep = 0;
    if (!to.len || *to.data != '/') {
      while (keep < from->path.len && from->path.data[keep] != '?') keep++;
      if (to.len && *to.data != '?' && *to.data != '#') while (keep && from->path.data[keep - 1] != '/') keep--;
      if (!to.len || *to.data == '#') keep = from->path.len;
    }
    an_grow_add(&g, from->path.data, keep);
  }
  an_grow_add(&g, to.data, to.len);
  bool ok = !g.failed && an_url_read((an_view){g.data, g.len}, out);
  an_grow_free(&g);
  return ok;
}

static bool an_net_public4(uint32_t ip) {
  static const struct { uint32_t start; int bits; } closed[] = {
      {0x00000000, 8}, {0x0A000000, 8}, {0x64400000, 10}, {0x7F000000, 8}, {0xA9FE0000, 16}, {0xAC100000, 12}, {0xC0000000, 24}, {0xC0000200, 24},
      {0xC0586300, 24}, {0xC0A80000, 16}, {0xC6120000, 15}, {0xC6336400, 24}, {0xCB007100, 24}, {0xE0000000, 4}, {0xF0000000, 4}};
  for (size_t i = 0; i < sizeof closed / sizeof *closed; i++)
    if ((ip ^ closed[i].start) >> (32 - closed[i].bits) == 0) return false;
  return true;
}

// False for this computer, private networks, and addresses with a special meaning.
static bool an_net_public(const struct sockaddr *a) {
  if (a->sa_family == AF_INET) return an_net_public4(ntohl(((const struct sockaddr_in *)a)->sin_addr.s_addr));
  if (a->sa_family != AF_INET6) return false;
  const unsigned char *b = ((const struct sockaddr_in6 *)a)->sin6_addr.s6_addr;
  static const unsigned char mapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
  if (!memcmp(b, mapped, 12)) return an_net_public4((uint32_t)b[12] << 24 | (uint32_t)b[13] << 16 | (uint32_t)b[14] << 8 | b[15]);
  if ((b[0] & 0xE0) != 0x20) return false;                                      // only 2000::/3 is public
  if (b[0] == 0x20 && b[1] == 0x01 && (b[2] < 2 || (b[2] == 0x0D && b[3] == 0xB8))) return false; // tunnels, examples
  return !(b[0] == 0x20 && b[1] == 0x02) && !(b[0] == 0x3F && b[1] == 0xFF && b[2] < 0x10);       // 6to4, examples
}

// ---------- Connections ----------

#ifndef _WIN32
struct an_fetch_conn;
static bool an_fetch_put(struct an_fetch_conn *c, const char *data, int64_t len, int64_t until);
static int an_fetch_more(struct an_fetch_conn *c, int64_t until);
#include "posix_fetch.h"
#else
#define AN_FETCH_ROOM 33000 // two of the largest TLS records
typedef struct {
  an_net net;
  an_end *close;
  bool tls, has_keys, has_tls, ended;
  wchar_t host[256];
  // Finding the address
  int port, wait_ms, count;
  struct sockaddr_storage found[8];
  // HTTPS
  CredHandle keys;
  CtxtHandle tls_state;
  SecPkgContext_StreamSizes sizes;
  SECURITY_STATUS status;
  SecBuffer token;
  char in[AN_FETCH_ROOM]; // received; only decoded in place
  int in_len;
  char *plain;            // decoded, inside `in`
  int plain_len, extra;   // `extra` bytes at the end of `in` are not decoded yet
} an_fetch_conn;

static void an_fetch_close(void *data) {
  an_fetch_conn *c = data;
  if (c->token.pvBuffer) FreeContextBuffer(c->token.pvBuffer);
  if (c->has_tls) DeleteSecurityContext(&c->tls_state);
  if (c->has_keys) FreeCredentialsHandle(&c->keys);
  if (c->net != AN_NO_NET) an_net_close(c->net);
  free(c);
}

static void an_fetch_find(void *data) { // on a worker
  an_fetch_conn *c = data;
  wchar_t port[8];
  ADDRINFOEXW hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *all = NULL;
  OVERLAPPED wait = {.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL)};
  HANDLE cancel = NULL;
  if (!wait.hEvent) return;
  _snwprintf(port, 8, L"%d", c->port);
  int code = GetAddrInfoExW(c->host, port, NS_ALL, NULL, &hints, &all, NULL, &wait, NULL, &cancel);
  if (code == WSA_IO_PENDING) {
    if (WaitForSingleObject(wait.hEvent, (DWORD)c->wait_ms) != WAIT_OBJECT_0) {
      GetAddrInfoExCancel(&cancel);
      WaitForSingleObject(wait.hEvent, INFINITE); // `all` and `wait` must stay until it has really stopped
    }
    code = GetAddrInfoExOverlappedResult(&wait);
  }
  for (ADDRINFOEXW *a = code ? NULL : all; a && c->count < 8; a = a->ai_next)
    if (a->ai_addrlen <= sizeof *c->found) memcpy(&c->found[c->count++], a->ai_addr, a->ai_addrlen);
  if (all) FreeAddrInfoExW(all);
  CloseHandle(wait.hEvent);
}

// Windows asks a computer that says no three times, which takes two seconds. This makes it ask once.
static void an_net_ask_once(an_net s) {
  struct { USHORT rtt; UCHAR more; } want = {0xFFFF, 0xFE}; // the normal time, and no repeating
  DWORD n;
  WSAIoctl(s, 0x98000011 /* SIO_TCP_INITIAL_RTO */, &want, sizeof want, NULL, 0, &n, NULL, NULL);
}
#endif

static bool an_fetch_connect(an_fetch_conn *c, bool public_only, int64_t until, an_fetch_error *e) {
  c->wait_ms = (int)(until - an_net_ms() > 0 ? until - an_net_ms() : 0);
  an_off_thread(an_fetch_find, c);
  if (an_net_ms() >= until) return an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_LATE);
  if (!c->count) return an_fetch_failed(e, AN_FETCH_NETWORK, "The other server was not found");
  bool allowed = false;
  for (int i = 0; i < c->count; i++) {
    struct sockaddr *to = (struct sockaddr *)&c->found[i];
    if (public_only && !an_net_public(to)) continue; // this same address is used, so asking for the name twice cannot trick us
    allowed = true;
    if (c->net != AN_NO_NET) an_net_close(c->net);
    c->net = an_net_new(to->sa_family, SOCK_STREAM);
    if (c->net == AN_NO_NET) continue;
    // Often the first address is IPv6 and does not work here: then go on quickly to the next.
    int64_t now = an_net_ms(), stop = i + 1 < c->count && until - now > 3000 ? now + 3000 : until;
    if (i + 1 < c->count) an_net_ask_once(c->net);
    int code = connect(c->net, to, to->sa_family == AF_INET6 ? sizeof(struct sockaddr_in6) : sizeof(struct sockaddr_in));
    if (code && WSAGetLastError() != WSAEWOULDBLOCK) continue;
    socklen_t size = sizeof code;
    BOOL yes = 1;
    if (!(an_wait_net(c->net, POLLOUT, stop) & POLLOUT) || getsockopt(c->net, SOL_SOCKET, SO_ERROR, (char *)&code, &size) || code) continue;
    setsockopt(c->net, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
    return true;
  }
  if (!allowed) return an_fetch_failed(e, AN_FETCH_NOT_ALLOWED, "This address is on a private network");
  return an_fetch_failed(e, AN_FETCH_NETWORK, an_net_ms() >= until ? AN_FETCH_LATE : "Could not connect to the other server");
}

static bool an_fetch_put(an_fetch_conn *c, const char *data, int64_t len, int64_t until) {
  while (len) {
    int n = an_net_write(c->net, data, len);
    if (n == AN_NET_LATER) {
      int seen = an_wait_net(c->net, POLLOUT, until);
      if (!(seen & POLLOUT)) return false;
      continue;
    }
    if (n < 0) return false;
    data += n, len -= n;
  }
  return true;
}

// Adds to `in`. The number of bytes, 0 at the end, -1 when it broke, -2 when the time was up.
static int an_fetch_more(an_fetch_conn *c, int64_t until) {
  if (c->in_len == AN_FETCH_ROOM) return -1;
  for (;;) {
    int n = an_net_read(c->net, c->in + c->in_len, AN_FETCH_ROOM - c->in_len);
    if (n > 0) c->in_len += n;
    if (n != AN_NET_LATER) return n;
    if (!an_wait_net(c->net, POLLIN, until)) return -2;
  }
}

// ---------- HTTPS ----------

#ifdef _WIN32
static void an_fetch_keep_extra(an_fetch_conn *c, int extra) {
  memmove(c->in, c->in + c->in_len - extra, (size_t)extra);
  c->in_len = extra;
}

// One step of the greeting, on a worker, because Windows may go to the network to check the certificate.
static void an_fetch_greet_step(void *data) {
  an_fetch_conn *c = data;
  if (!c->has_keys) {
    SCHANNEL_CRED want = {.dwVersion = SCHANNEL_CRED_VERSION, .grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT,
                          .dwFlags = SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO | SCH_CRED_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT |
                                     SCH_CRED_IGNORE_NO_REVOCATION_CHECK | SCH_CRED_IGNORE_REVOCATION_OFFLINE};
    c->status = AcquireCredentialsHandleW(NULL, (wchar_t *)UNISP_NAME_W, SECPKG_CRED_OUTBOUND, NULL, &want, NULL, NULL, &c->keys, NULL);
    if (c->status != SEC_E_OK) return;
    c->has_keys = true;
  }
  SecBuffer in[2] = {{(ULONG)c->in_len, SECBUFFER_TOKEN, c->in}, {0, SECBUFFER_EMPTY, NULL}}, out[1] = {{0, SECBUFFER_TOKEN, NULL}};
  SecBufferDesc ins = {SECBUFFER_VERSION, 2, in}, outs = {SECBUFFER_VERSION, 1, out};
  ULONG got = 0;
  const ULONG flags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_STREAM | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_EXTENDED_ERROR | ISC_REQ_USE_SUPPLIED_CREDS;
  c->status = InitializeSecurityContextW(&c->keys, c->has_tls ? &c->tls_state : NULL, c->host, flags, 0, 0, c->has_tls ? &ins : NULL, 0, &c->tls_state, &outs, &got, NULL);
  c->token = out[0];
  if (c->status == SEC_E_INCOMPLETE_MESSAGE) return;
  bool first = !c->has_tls;
  if (c->status == SEC_E_OK || c->status == SEC_I_CONTINUE_NEEDED) c->has_tls = true;
  if (!first) an_fetch_keep_extra(c, in[1].BufferType == SECBUFFER_EXTRA ? (int)in[1].cbBuffer : 0);
  if (c->status == SEC_E_OK && !(got & ISC_RET_CONFIDENTIALITY)) c->status = SEC_E_UNSUPPORTED_FUNCTION;
  if (c->status == SEC_E_OK) c->status = QueryContextAttributesW(&c->tls_state, SECPKG_ATTR_STREAM_SIZES, &c->sizes);
}

static const char *an_fetch_tls_reason(SECURITY_STATUS s) {
  switch ((uint32_t)s) {
    case (uint32_t)SEC_E_UNTRUSTED_ROOT: return "The certificate of the other server is not trusted";
    case (uint32_t)SEC_E_WRONG_PRINCIPAL: return "The certificate of the other server is for another name";
    case (uint32_t)SEC_E_CERT_EXPIRED: return "The certificate of the other server has expired";
    case (uint32_t)CRYPT_E_REVOKED: return "The certificate of the other server was withdrawn";
    case (uint32_t)SEC_E_CERT_UNKNOWN: return "The certificate of the other server is not correct";
    default: return "A safe connection to the other server was not possible";
  }
}

static bool an_fetch_greet(an_fetch_conn *c, int64_t until, an_fetch_error *e) {
  for (;;) {
    an_off_thread(an_fetch_greet_step, c);
    // Also after a failure, there can be a message that tells the other side why.
    bool sent = !c->token.pvBuffer || !c->token.cbBuffer || an_fetch_put(c, c->token.pvBuffer, c->token.cbBuffer, until);
    if (c->token.pvBuffer) FreeContextBuffer(c->token.pvBuffer), c->token.pvBuffer = NULL;
    if (c->status == SEC_E_OK && sent) return true;
    if (c->status != SEC_E_OK && c->status != SEC_I_CONTINUE_NEEDED && c->status != SEC_E_INCOMPLETE_MESSAGE) return an_fetch_failed(e, AN_FETCH_NETWORK, an_fetch_tls_reason(c->status));
    if (!sent) return an_fetch_failed(e, AN_FETCH_NETWORK, an_net_ms() >= until ? AN_FETCH_LATE : AN_FETCH_BROKEN);
    if (c->status == SEC_I_CONTINUE_NEEDED && c->in_len) continue;
    int n = an_fetch_more(c, until);
    if (n <= 0) return an_fetch_failed(e, AN_FETCH_NETWORK, n == -2 ? AN_FETCH_LATE : AN_FETCH_BROKEN);
  }
}

static bool an_fetch_send(an_fetch_conn *c, const char *data, int64_t len, int64_t until) {
  if (!c->tls) return an_fetch_put(c, data, len, until);
  int64_t most = c->sizes.cbMaximumMessage < 16384 ? c->sizes.cbMaximumMessage : 16384;
  char *b = malloc(c->sizes.cbHeader + (size_t)most + c->sizes.cbTrailer);
  bool ok = b != NULL;
  for (; ok && len;) {
    ULONG n = (ULONG)(len < most ? len : most);
    memcpy(b + c->sizes.cbHeader, data, n);
    SecBuffer parts[4] = {{c->sizes.cbHeader, SECBUFFER_STREAM_HEADER, b}, {n, SECBUFFER_DATA, b + c->sizes.cbHeader}, {c->sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, b + c->sizes.cbHeader + n}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
    ok = EncryptMessage(&c->tls_state, 0, &all, 0) == SEC_E_OK && an_fetch_put(c, b, (int64_t)parts[0].cbBuffer + parts[1].cbBuffer + parts[2].cbBuffer, until);
    data += n, len -= n;
  }
  free(b);
  return ok;
}

// The next readable bytes, in `plain`. 0: a proper end. -1: broken. -2: the time was up.
static int an_fetch_read(an_fetch_conn *c, int64_t until) {
  if (!c->tls) {
    c->in_len = 0;
    int n = an_fetch_more(c, until);
    c->plain = c->in;
    return n;
  }
  an_fetch_keep_extra(c, c->extra); // what was given last time is not needed any more
  c->extra = 0;
  for (bool need = !c->in_len;;) {
    int n = need ? an_fetch_more(c, until) : 1;
    if (n <= 0) return n == -2 ? -2 : -1; // without the TLS goodbye, someone may have cut the answer short
    SecBuffer parts[4] = {{(ULONG)c->in_len, SECBUFFER_DATA, c->in}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
    SECURITY_STATUS s = DecryptMessage(&c->tls_state, &all, 0, NULL);
    need = s == SEC_E_INCOMPLETE_MESSAGE;
    if (need) continue;
    if (s == SEC_I_CONTEXT_EXPIRED) return 0;
    if (s != SEC_E_OK) return -1; // also when the server wants to start the greeting again
    int len = 0;
    c->extra = 0;
    for (int i = 1; i < 4; i++) {
      if (parts[i].BufferType == SECBUFFER_DATA && parts[i].cbBuffer) c->plain = parts[i].pvBuffer, len = (int)parts[i].cbBuffer;
      if (parts[i].BufferType == SECBUFFER_EXTRA) c->extra = (int)parts[i].cbBuffer;
    }
    if (len) return len;
    an_fetch_keep_extra(c, c->extra);
    c->extra = 0;
    need = !c->in_len;
  }
}
#endif

// ---------- One question ----------

static bool an_fetch_is_ours(an_view name) { // headers that are set here, and nowhere else
  static const char *const ours[] = {"host", "content-length", "transfer-encoding", "connection", "keep-alive", "upgrade", "te", "trailer", "expect", "accept-encoding", "proxy-connection"};
  for (size_t i = 0; i < sizeof ours / sizeof *ours; i++)
    if (an_view_is(name, ours[i])) return true;
  return false;
}

#define AN_FETCH_TOGETHER 65536 // a smaller body goes in one piece with the headers

static bool an_fetch_request(const an_url *u, const char *method, an_view body, const an_http_pairs *headers, bool same_server, const char *trace, an_bytes *out) {
  char b[64];
  bool six = strchr(u->host, ':'), agent = false, accept = false;
  an_grow_add(out, method, (int64_t)strlen(method));
  an_grow_add(out, " ", 1);
  an_grow_add(out, u->path.data, u->path.len);
  an_grow_add(out, " HTTP/1.1\r\nHost: ", 17);
  if (six) an_grow_add(out, "[", 1);
  an_grow_add(out, u->host, (int64_t)strlen(u->host));
  if (six) an_grow_add(out, "]", 1);
  if (u->port != (u->tls ? 443 : 80)) an_grow_add(out, b, snprintf(b, sizeof b, ":%d", u->port));
  an_grow_add(out, "\r\n", 2);
  for (int i = 0; headers && i < headers->count; i++) {
    an_view name = an_str_view(headers->items[i].name), value = an_str_view(headers->items[i].value);
    // Another server must not get passwords, cookies and keys that were meant for the first.
    bool harmless = an_view_is(name, "accept") || an_view_is(name, "accept-language") || an_view_is(name, "user-agent") || an_view_is(name, "content-type");
    if (!same_server && !harmless) continue;
    agent = agent || an_view_is(name, "user-agent");
    accept = accept || an_view_is(name, "accept");
    if (an_view_is(name, "traceparent")) trace = ""; // its own
    if (an_view_is(name, "content-type") && !body.len && (!strcmp(method, "GET") || !strcmp(method, "HEAD") || !strcmp(method, "DELETE"))) continue;
    an_grow_add(out, name.data, name.len);
    an_grow_add(out, ": ", 2);
    an_grow_add(out, value.data, value.len);
    an_grow_add(out, "\r\n", 2);
  }
  if (!agent) an_http_put_header(out, "User-Agent", "Asaan");
  if (!accept) an_http_put_header(out, "Accept", "*/*");
  an_http_put_header(out, "Accept-Encoding", "identity");
  if (*trace) an_http_put_header(out, "traceparent", trace);
  if (body.len || (strcmp(method, "GET") && strcmp(method, "HEAD"))) {
    snprintf(b, sizeof b, "%lld", (long long)body.len);
    an_http_put_header(out, "Content-Length", b);
  }
  an_http_put_header(out, "Connection", "close");
  bool ok = an_grow_add(out, "\r\n", 2);
  return body.len > AN_FETCH_TOGETHER ? ok : an_grow_add(out, body.data, body.len);
}

static bool an_fetch_receive(an_fetch_conn *c, an_http_parser *p, const an_fetch_options *o, int64_t until, an_fetch_error *e) {
  int64_t given = 0;
  for (;;) {
    int n = an_fetch_read(c, until);
    if (n == 0 && p->until_closed && p->state == AN_HTTP_BODY) {
      p->state = AN_HTTP_DONE;
      return true;
    }
    if (n <= 0) return an_fetch_failed(e, AN_FETCH_NETWORK, n == -2 ? AN_FETCH_LATE : AN_FETCH_BROKEN);
    for (int used = 0; used < n;) {
      used += (int)an_http_feed(p, c->plain + used, n - used);
      if (p->state == AN_HTTP_BAD)
        return an_fetch_failed(e, AN_FETCH_NETWORK, p->status == 413 || p->status == 431 ? "The answer of the other server is too big" : p->status == 503 ? AN_FETCH_NO_MEMORY : "The answer of the other server is not correct");
      if (o->piece && p->answer_status >= 200 && p->body.len > given) {
        int64_t from = given;
        given = p->body.len;
        o->piece(o->piece_data, p->answer_status, p->body.data + from, given - from);
      }
      if (p->state != AN_HTTP_DONE) continue;
      if (p->answer_status >= 200) return true;
      if (p->answer_status == 101 || ++c->count > 20) return an_fetch_failed(e, AN_FETCH_NETWORK, "The answer of the other server is not correct");
      an_http_parser_free(p); // "100 Continue" and similar come before the real answer
    }
  }
}

static bool an_fetch_once(const an_url *u, const an_bytes *request, an_view body, bool public_only, an_http_parser *p, const an_fetch_options *o, int64_t until, an_fetch_error *e) {
  an_fetch_conn *c = malloc(sizeof *c);
  if (!c) return an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_NO_MEMORY);
  memset(c, 0, offsetof(an_fetch_conn, in));
  c->in_len = c->plain_len = c->extra = 0;
  c->net = AN_NO_NET;
  c->tls = u->tls;
  c->port = u->port;
  for (int i = 0; u->host[i]; i++) c->host[i] = (unsigned char)u->host[i];
  c->close = an_on_end(an_fetch_close, c); // also when this task is cancelled in one of the waits below
  if (!c->close) return free(c), an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_NO_MEMORY);
  bool ok = an_fetch_connect(c, public_only, until, e) && (!c->tls || an_fetch_greet(c, until, e));
  c->count = 0;
  if (ok) {
    // When this fails, there may still be an answer that says why. A large body is sent from its own place, and not copied first.
    if (an_fetch_send(c, request->data, request->len, until) && body.len > AN_FETCH_TOGETHER) an_fetch_send(c, body.data, body.len, until);
    ok = an_fetch_receive(c, p, o, until, e);
  }
  an_end_done(c->close, true);
  return ok;
}

// ---------- For the program ----------

// Asks for `url`. False when there was no complete answer; every status, also 404 and 500, is an answer.
// `options` can be NULL. Free the answer with an_fetch_answer_free.
static bool an_fetch(an_view url, const an_fetch_options *options, an_fetch_answer *out, an_fetch_error *e) {
  an_fetch_options o = options ? *options : (an_fetch_options){0};
  const char *method = o.method ? o.method : "GET";
  int left = o.redirects < 0 ? 0 : o.redirects ? o.redirects : 5;
  int64_t until = an_net_ms() + (o.time_ms > 0 ? o.time_ms : 30000);
  bool same_server = true, ok = false;
  an_http_limits limits = {.max_line = 16384, .max_headers = 200, .max_header_bytes = 65536, .max_body = o.max_size > 0 ? o.max_size : 10 << 20};
  an_url u, next;
  *out = (an_fetch_answer){0};
#ifdef AN_FAKES
  if (an_fake_network_on) {
    const char *problem = NULL;
    const an_fake_reply *r = an_fake_fetch(url.data, url.len, o.time_ms > 0 ? o.time_ms : 30000, &problem);
    if (!r) return an_fetch_failed(e, AN_FETCH_NETWORK, problem);
    out->status = (int)r->status;
    an_grow_add(&out->body, r->text, r->len);
    if (o.piece) o.piece(o.piece_data, out->status, r->text, r->len);
    return true;
  }
#endif
  if (!an_http_is_name(an_view_of(method)) || !strcmp(method, "CONNECT") || !strcmp(method, "TRACE")) return an_fetch_failed(e, AN_FETCH_BAD_INPUT, "This HTTP method is not possible");
  for (int i = 0; o.headers && i < o.headers->count; i++) {
    an_view name = an_str_view(o.headers->items[i].name);
    if (!an_http_is_name(name) || an_fetch_is_ours(name) || !an_http_is_value(an_str_view(o.headers->items[i].value))) return an_fetch_failed(e, AN_FETCH_BAD_INPUT, "One of the headers is not allowed");
  }
  if (!an_url_read(url, &u)) return an_fetch_failed(e, AN_FETCH_BAD_INPUT, "This web address is not correct. It must start with http:// or https://");
  const char *asked = method;
  char host[sizeof u.host];
  an_trace_call trace = {0};
  if (an_trace.begin) an_trace.begin(&trace);
  snprintf(host, sizeof host, "%s", u.host);
  for (;;) {
    an_bytes request = {0};
    an_http_parser p;
    an_view to;
    an_http_parser_start(&p, &limits);
    p.answer = true;
    p.no_body = !strcmp(method, "HEAD");
    ok = an_fetch_request(&u, method, o.body, o.headers, same_server, trace.header, &request) ? an_fetch_once(&u, &request, o.body, o.public_only && !(o.known_server && same_server), &p, &o, until, e) : an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_NO_MEMORY);
    an_grow_free(&request);
    int s = p.answer_status;
    bool moved = ok && left > 0 && (s == 301 || s == 302 || s == 303 || s == 307 || s == 308) && an_http_header(&(an_http_request){.parser = &p}, "location", &to);
    if (moved) {
      left--;
      ok = an_url_join(&u, to, &next);
      if (!ok) an_fetch_failed(e, AN_FETCH_NETWORK, "The other server sent us to an address that is not correct");
      else if (u.tls && !next.tls) {
        ok = an_fetch_failed(e, AN_FETCH_NOT_ALLOWED, "The other server sent us to an address that is not safe (http)");
        an_grow_free(&next.path);
      } else {
        same_server = same_server && !strcmp(u.host, next.host) && u.port == next.port && u.tls == next.tls;
        an_grow_free(&u.path);
        u = next;
        if ((s == 303 && strcmp(method, "HEAD")) || ((s == 301 || s == 302) && !strcmp(method, "POST"))) method = "GET", o.body = (an_view){0};
      }
    } else if (ok) {
      out->status = s;
      for (int i = 0; ok && i < p.count; i++) {
        an_str *name = an_view_text(an_http_header_name(&p, i)), *value = an_view_text(an_http_header_value(&p, i));
        if (!value) an_release(name); // not UTF-8, so it cannot be a text
        else ok = an_http_pairs_add(&out->headers, name, value);
      }
      out->body = p.body;
      p.body = (an_bytes){0};
      if (!ok) an_fetch_answer_free(out), an_fetch_failed(e, AN_FETCH_NETWORK, AN_FETCH_NO_MEMORY);
    }
    an_http_parser_free(&p);
    if (!moved || !ok) break;
  }
  if (trace.on) an_trace.asked(&trace, asked, host, out->status, ok);
  an_grow_free(&u.path);
  return ok;
}

// The first header with this name in small letters, or NULL. It still belongs to the answer.
static an_str *an_fetch_header(const an_fetch_answer *a, const char *name) {
  for (int i = 0; i < a->headers.count; i++)
    if (an_view_is(an_str_view(a->headers.items[i].name), name)) return a->headers.items[i].value;
  return NULL;
}

#pragma GCC diagnostic pop
#endif
