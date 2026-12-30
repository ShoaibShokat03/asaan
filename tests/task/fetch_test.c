// Tests for runtime/fetch.h, against servers on 127.0.0.1 only: plain threads that say exactly what a
// test needs, also over HTTPS with a certificate that nobody trusts.
// fetch_test                    all tests
// fetch_test fuzz seconds seed  changed answers, in random pieces
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "../json/memory.h"
#include "../../runtime/runtime.h"
#pragma GCC diagnostic pop
#include "../../runtime/http.h"
#define SECURITY_WIN32
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>

// Only in this test: Windows' own function is wrapped, so that a test can accept the certificate made
// below, to see that the rest of HTTPS works. fetch.h itself has no such switch.
static bool trust_all;
static SECURITY_STATUS SEC_ENTRY test_acquire(LPWSTR who, LPWSTR package, ULONG use, void *id, void *data, SEC_GET_KEY_FN get, void *arg, PCredHandle out, PTimeStamp until) {
  if (trust_all) {
    SCHANNEL_CRED *c = data;
    c->dwFlags = (c->dwFlags & ~(DWORD)(SCH_CRED_AUTO_CRED_VALIDATION | SCH_CRED_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT)) | SCH_CRED_MANUAL_CRED_VALIDATION;
  }
  return AcquireCredentialsHandleW(who, package, use, id, data, get, arg, out, until);
}
#define AcquireCredentialsHandleW test_acquire
#include "../../runtime/fetch.h"
#undef AcquireCredentialsHandleW

#define V(text) ((an_view){text, sizeof text - 1})
static bool same(an_view v, const char *want) { return v.len == (int64_t)strlen(want) && !memcmp(v.data, want, (size_t)v.len); }

// ---------- Servers for the tests. They use no runtime functions, because they are other threads ----------

typedef struct {
  const char *answer;       // everything it says
  int len, wait_ms, linger_ms;
  bool tls, cut;            // cut: ends without the TLS goodbye
  int visits;
  volatile bool stop;
  SOCKET listener;
  int port;
  char heard[20000];        // the last request
  volatile int heard_len;
  HANDLE thread;
} other;

static CredHandle server_keys;
static PCCERT_CONTEXT certificate;
#define KEYS L"asaan-fetch-test"

static bool make_certificate(void) {
  HCRYPTPROV provider = 0;
  HCRYPTKEY key = 0;
  CryptAcquireContextW(&provider, KEYS, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_DELETEKEYSET);
  if (!CryptAcquireContextW(&provider, KEYS, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_NEWKEYSET | CRYPT_SILENT)) return printf("no key container: %lx\n", GetLastError()), false;
  if (!CryptGenKey(provider, AT_KEYEXCHANGE, 2048u << 16, &key)) return printf("no key: %lx\n", GetLastError()), false;
  CryptDestroyKey(key);
  CryptReleaseContext(provider, 0);
  BYTE name[100];
  DWORD size = sizeof name;
  CertStrToNameW(X509_ASN_ENCODING, L"CN=localhost", CERT_X500_NAME_STR, NULL, name, &size, NULL);
  CERT_NAME_BLOB subject = {size, name};
  CRYPT_KEY_PROV_INFO info = {.pwszContainerName = (wchar_t *)KEYS, .pwszProvName = (wchar_t *)MS_ENH_RSA_AES_PROV_W, .dwProvType = PROV_RSA_AES, .dwKeySpec = AT_KEYEXCHANGE};
  CRYPT_ALGORITHM_IDENTIFIER sign = {.pszObjId = (char *)szOID_RSA_SHA256RSA};
  certificate = CertCreateSelfSignCertificate(0, &subject, 0, &info, &sign, NULL, NULL, NULL);
  if (!certificate) return printf("no certificate: %lx\n", GetLastError()), false;
  SCHANNEL_CRED want = {.dwVersion = SCHANNEL_CRED_VERSION, .cCreds = 1, .paCred = &certificate, .grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER};
  SECURITY_STATUS s = AcquireCredentialsHandleW(NULL, (wchar_t *)UNISP_NAME_W, SECPKG_CRED_INBOUND, NULL, &want, NULL, NULL, &server_keys, NULL);
  if (s) printf("no server keys: %lx\n", (unsigned long)s);
  return !s;
}

static void drop_certificate(void) {
  HCRYPTPROV provider = 0;
  FreeCredentialsHandle(&server_keys);
  CertFreeCertificateContext(certificate);
  if (!CryptAcquireContextW(&provider, KEYS, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_DELETEKEYSET)) printf("FAIL: the test key was not deleted\n"), failures++;
}

typedef struct { SOCKET s; bool tls, has; CtxtHandle ctx; char in[40000]; int len; } line;

static bool greet(line *l) {
  for (bool more = true;;) {
    if (more) {
      int n = recv(l->s, l->in + l->len, (int)sizeof l->in - l->len, 0);
      if (n <= 0) return false;
      l->len += n;
    }
    SecBuffer in[2] = {{(ULONG)l->len, SECBUFFER_TOKEN, l->in}, {0, SECBUFFER_EMPTY, NULL}}, out = {0, SECBUFFER_TOKEN, NULL};
    SecBufferDesc ins = {SECBUFFER_VERSION, 2, in}, outs = {SECBUFFER_VERSION, 1, &out};
    ULONG got;
    SECURITY_STATUS s = AcceptSecurityContext(&server_keys, l->has ? &l->ctx : NULL, &ins, ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY, 0, &l->ctx, &outs, &got, NULL);
    more = s == SEC_E_INCOMPLETE_MESSAGE;
    if (more) continue;
    if (s != SEC_E_OK && s != SEC_I_CONTINUE_NEEDED) return false;
    l->has = true;
    if (out.cbBuffer) send(l->s, out.pvBuffer, (int)out.cbBuffer, 0);
    if (out.pvBuffer) FreeContextBuffer(out.pvBuffer);
    int extra = in[1].BufferType == SECBUFFER_EXTRA ? (int)in[1].cbBuffer : 0;
    memmove(l->in, l->in + l->len - extra, (size_t)extra);
    l->len = extra;
    if (s == SEC_E_OK) return true;
    more = !l->len;
  }
}

static int hear(line *l, char *to, int room) {
  if (!l->tls) return recv(l->s, to, room, 0);
  for (bool more = !l->len;;) {
    if (more) {
      int n = recv(l->s, l->in + l->len, (int)sizeof l->in - l->len, 0);
      if (n <= 0) return n;
      l->len += n;
    }
    SecBuffer b[4] = {{(ULONG)l->len, SECBUFFER_DATA, l->in}, {0}, {0}, {0}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, b};
    SECURITY_STATUS s = DecryptMessage(&l->ctx, &all, 0, NULL);
    more = s == SEC_E_INCOMPLETE_MESSAGE;
    if (more) continue;
    if (s) return -1;
    int got = 0, extra = 0;
    for (int i = 1; i < 4; i++) {
      if (b[i].BufferType == SECBUFFER_DATA) got = (int)b[i].cbBuffer < room ? (int)b[i].cbBuffer : room, memcpy(to, b[i].pvBuffer, (size_t)got);
      if (b[i].BufferType == SECBUFFER_EXTRA) extra = (int)b[i].cbBuffer;
    }
    memmove(l->in, l->in + l->len - extra, (size_t)extra);
    l->len = extra;
    if (got) return got;
    more = !l->len;
  }
}

static bool say(line *l, const char *text, int len) {
  if (!l->tls) {
    for (int n; len; text += n, len -= n)
      if ((n = send(l->s, text, len, 0)) <= 0) return false;
    return true;
  }
  SecPkgContext_StreamSizes z;
  QueryContextAttributesW(&l->ctx, SECPKG_ATTR_STREAM_SIZES, &z);
  static __thread char b[20000];
  for (; len;) {
    int n = len < 16000 ? len : 16000;
    memcpy(b + z.cbHeader, text, (size_t)n);
    SecBuffer p[4] = {{z.cbHeader, SECBUFFER_STREAM_HEADER, b}, {(ULONG)n, SECBUFFER_DATA, b + z.cbHeader}, {z.cbTrailer, SECBUFFER_STREAM_TRAILER, b + z.cbHeader + n}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, p};
    if (EncryptMessage(&l->ctx, 0, &all, 0)) return false;
    int size = (int)(p[0].cbBuffer + p[1].cbBuffer + p[2].cbBuffer);
    if (send(l->s, b, size, 0) != size) return false;
    text += n, len -= n;
  }
  return true;
}

static void goodbye(line *l) {
  DWORD what = SCHANNEL_SHUTDOWN;
  SecBuffer b = {sizeof what, SECBUFFER_TOKEN, &what}, in[1] = {{0, SECBUFFER_EMPTY, NULL}}, out = {0, SECBUFFER_TOKEN, NULL};
  SecBufferDesc d = {SECBUFFER_VERSION, 1, &b}, ins = {SECBUFFER_VERSION, 1, in}, outs = {SECBUFFER_VERSION, 1, &out};
  ULONG got;
  ApplyControlToken(&l->ctx, &d);
  AcceptSecurityContext(&server_keys, &l->ctx, &ins, ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM, 0, NULL, &outs, &got, NULL);
  if (out.cbBuffer) send(l->s, out.pvBuffer, (int)out.cbBuffer, 0);
  if (out.pvBuffer) FreeContextBuffer(out.pvBuffer);
}

static unsigned __stdcall be_other(void *data) {
  other *o = data;
  for (;;) {
    static __thread line l;
    memset(&l, 0, sizeof l);
    l.s = accept(o->listener, NULL, NULL);
    if (l.s == INVALID_SOCKET || o->stop) break;
    o->visits++;
    DWORD wait = 5000;
    setsockopt(l.s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&wait, sizeof wait);
    l.tls = o->tls;
    if (!l.tls || greet(&l)) {
      int len = 0;
      for (;;) { // the headers, and the body when its length is known
        int n = hear(&l, o->heard + len, (int)sizeof o->heard - 1 - len);
        if (n <= 0) break;
        len += n;
        o->heard[len] = 0;
        const char *end = strstr(o->heard, "\r\n\r\n"), *size = strstr(o->heard, "Content-Length: ");
        if (end && len >= end + 4 - o->heard + (size ? atoi(size + 16) : 0)) break;
      }
      o->heard_len = len;
      Sleep((DWORD)o->wait_ms);
      say(&l, o->answer, o->len ? o->len : (int)strlen(o->answer));
      if (l.tls && !o->cut) goodbye(&l);
      shutdown(l.s, SD_SEND);
      Sleep((DWORD)o->linger_ms);
      char rest[1000];
      while (recv(l.s, rest, sizeof rest, 0) > 0) {}
    }
    if (l.has) DeleteSecurityContext(&l.ctx);
    closesocket(l.s);
  }
  return 0;
}

static void start(other *o) {
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  int size = sizeof at;
  o->listener = socket(AF_INET, SOCK_STREAM, 0);
  bind(o->listener, (struct sockaddr *)&at, sizeof at);
  listen(o->listener, 50);
  getsockname(o->listener, (struct sockaddr *)&at, &size);
  o->port = ntohs(at.sin_port);
  o->thread = (HANDLE)_beginthreadex(NULL, 0, be_other, o, 0, NULL);
}

static void stop(other *o) {
  o->stop = true;
  struct sockaddr_in at = {.sin_family = AF_INET, .sin_port = htons((u_short)o->port), .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
  SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
  connect(s, (struct sockaddr *)&at, sizeof at); // ends its accept
  closesocket(s);
  WaitForSingleObject(o->thread, INFINITE);
  CloseHandle(o->thread);
  closesocket(o->listener);
}

// ---------- Addresses ----------

static void url_is(int at, const char *text, const char *want) {
  an_url u;
  char got[600] = "no";
  if (an_url_read(an_view_of(text), &u)) snprintf(got, sizeof got, "%d %s %d %.*s", u.tls, u.host, u.port, (int)u.path.len, u.path.data), an_grow_free(&u.path);
  checks++;
  if (strcmp(got, want)) failures++, printf("FAIL line %d: %s gives %s\n", at, text, got);
}
static void join_is(int at, const char *from, const char *to, const char *want) {
  an_url a, u;
  char got[600] = "no";
  if (!an_url_read(an_view_of(from), &a)) exit(1);
  if (an_url_join(&a, an_view_of(to), &u)) snprintf(got, sizeof got, "%d %s %d %.*s", u.tls, u.host, u.port, (int)u.path.len, u.path.data), an_grow_free(&u.path);
  an_grow_free(&a.path);
  checks++;
  if (strcmp(got, want)) failures++, printf("FAIL line %d: %s gives %s\n", at, to, got);
}
#define URL(a, b) url_is(__LINE__, a, b)
#define JOIN(a, b, c) join_is(__LINE__, a, b, c)

static bool public_ip(const char *text) {
  struct sockaddr_in6 six = {.sin6_family = AF_INET6};
  struct sockaddr_in four = {.sin_family = AF_INET};
  if (strchr(text, ':')) return inet_pton(AF_INET6, text, &six.sin6_addr) == 1 ? an_net_public((struct sockaddr *)&six) : (printf("FAIL: %s\n", text), exit(1), false);
  return inet_pton(AF_INET, text, &four.sin_addr) == 1 ? an_net_public((struct sockaddr *)&four) : (printf("FAIL: %s\n", text), exit(1), false);
}

static void test_addresses(void) {
  URL("http://Example.com", "0 example.com 80 /");
  URL("HTTPS://a.b:8443/x y?q=\xC3\xA9#part", "1 a.b 8443 /x%20y?q=%C3%A9");
  URL("http://a?b", "0 a 80 /?b");
  URL("http://[::1]:81/", "0 ::1 81 /");
  URL("http://user@host/", "no");
  URL("http://user:pw@host/", "no");
  URL("http://a\\@b/", "no");
  URL("http://a b/", "no");
  URL("http://a/\r\nX: y", "no");
  URL("http://a:0/", "no");
  URL("http://a:65536/", "no");
  URL("http://a:/", "no");
  URL("http://a:80x/", "no");
  URL("http:///x", "no");
  URL("http://", "no");
  URL("http://[::1/", "no");
  URL("http://[::1]x/", "no");
  URL("http://b\xC3\xBC.de/", "no");
  URL("ftp://a/", "no");
  URL("file:///c:/x", "no");
  URL("//a/", "no");
  URL("", "no");
  CHECK(!an_url_read(V("http://a\0b/"), &(an_url){0}));
  JOIN("http://a/b/c?d", "/x", "0 a 80 /x");
  JOIN("http://a:81/b/c?d/e", "x?y", "0 a 81 /b/x?y");
  JOIN("http://a/b/c?d", "?y", "0 a 80 /b/c?y");
  JOIN("http://a/b/c?d", "", "0 a 80 /b/c?d");
  JOIN("https://a/b", "//c/d", "1 c 443 /d");
  JOIN("https://[::1]:5/b", "d", "1 ::1 5 /d");
  JOIN("https://a/b", "http://c", "0 c 80 /");
  JOIN("https://a/b", "javascript:x", "no");
  static const char *const closed[] = {"0.0.0.0", "10.1.2.3", "100.64.0.1", "127.0.0.1", "127.9.9.9", "169.254.169.254", "172.16.0.1", "172.31.255.255", "192.168.1.1", "198.18.0.1", "224.0.0.1", "255.255.255.255",
                                       "::", "::1", "fe80::1", "fc00::1", "fd12::1", "ff02::1", "::ffff:127.0.0.1", "::ffff:10.0.0.1", "::127.0.0.1", "64:ff9b::7f00:1", "2002:7f00:1::", "2001::1", "2001:db8::1", "3fff::1"};
  static const char *const open[] = {"1.1.1.1", "9.255.255.255", "11.0.0.0", "100.63.0.1", "100.128.0.1", "172.15.0.1", "172.32.0.1", "192.167.1.1", "223.255.255.255", "::ffff:8.8.8.8", "2606:4700::1111", "2a00::1", "2001:4860::1"};
  for (size_t i = 0; i < sizeof closed / sizeof *closed; i++) checks++, public_ip(closed[i]) ? (void)(failures++, printf("FAIL: %s is open\n", closed[i])) : (void)0;
  for (size_t i = 0; i < sizeof open / sizeof *open; i++) checks++, public_ip(open[i]) ? (void)0 : (void)(failures++, printf("FAIL: %s is closed\n", open[i]));
}

// ---------- Asking ----------

static const char *last_message;
static an_fetch_kind last_kind;
// Asks this server. Gives the status, or 0. The body must be `want`, unless that is NULL.
static int ask_url(const char *url, const an_fetch_options *o, const char *want) {
  an_fetch_answer a;
  an_fetch_error e = {0};
  bool ok = an_fetch(an_view_of(url), o, &a, &e);
  last_message = ok ? "" : e.message;
  last_kind = e.kind;
  int status = ok ? a.status : 0;
  if (ok && want && !same((an_view){a.body.data, a.body.len}, want)) status = -1, printf("  body: %.*s\n", (int)(a.body.len < 200 ? a.body.len : 200), a.body.data);
  an_fetch_answer_free(&a);
  return status;
}
static int ask(const other *o, const char *path, const an_fetch_options *options, const char *want) {
  char url[1000];
  snprintf(url, sizeof url, "%s://localhost:%d%s", o->tls ? "https" : "http", o->port, path);
  return ask_url(url, options, want);
}
#define ONCE(text, options, status, body) do { other o_ = {.answer = text, .len = sizeof text - 1}; start(&o_); int s_ = ask(&o_, "/", options, body); checks++; if (s_ != (status)) failures++, printf("FAIL line %d: status %d, %s\n", __LINE__, s_, last_message); stop(&o_); } while (0)
#define WRONG(text, want) do { ONCE(text, NULL, 0, NULL); checks++; if (strcmp(last_message, want) || last_kind != AN_FETCH_NETWORK) failures++, printf("FAIL line %d: %s\n", __LINE__, last_message); } while (0)
#define OK "HTTP/1.1 200 OK\r\n"
#define NOT_CORRECT "The answer of the other server is not correct"
#define TOO_BIG "The answer of the other server is too big"

static bool plain(void *data) {
  (void)data;
  ONCE(OK "Content-Length: 5\r\n\r\nhello", NULL, 200, "hello");
  ONCE(OK "Content-Length: 5\r\n\r\nhello and more", NULL, 200, "hello");
  ONCE(OK "\r\nuntil closed", NULL, 200, "until closed");
  ONCE("HTTP/1.0 404\r\n\r\ngone", NULL, 404, "gone");
  ONCE(OK "Transfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n2;x=y\r\nde\r\n0\r\nT: 1\r\n\r\n", NULL, 200, "abcde");
  ONCE("HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 Early\r\nLink: x\r\n\r\n" OK "Content-Length: 2\r\n\r\nhi", NULL, 200, "hi");
  ONCE("HTTP/1.1 204 No\r\nContent-Length: 5\r\n\r\n", NULL, 204, "");
  ONCE(OK "Content-Length: 5\r\n\r\n", &(an_fetch_options){.method = "HEAD"}, 200, "");
  WRONG("", "The connection to the other server broke");
  WRONG(OK "Content-Length: 5\r\n\r\nhell", "The connection to the other server broke");
  WRONG(OK "Transfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n", "The connection to the other server broke");
  WRONG(OK "Content-Length: 5\r\nContent-Length: 6\r\n\r\nhello", NOT_CORRECT);
  WRONG(OK "Content-Length: 5\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", NOT_CORRECT);
  WRONG(OK "Content-Length: -5\r\n\r\n", NOT_CORRECT);
  WRONG(OK "Transfer-Encoding: gzip\r\n\r\n", NOT_CORRECT);
  WRONG("HTTP/2 200 OK\r\n\r\n", NOT_CORRECT);
  WRONG("SSH-2.0-x\r\n\r\n", NOT_CORRECT);
  WRONG("HTTP/1.1 101 Switch\r\n\r\n", NOT_CORRECT);
  WRONG(OK "Content-Length: 99999999999\r\n\r\n", TOO_BIG);
  const an_fetch_options small = {.max_size = 5};
  ONCE(OK "\r\n12345", &small, 200, "12345");
  ONCE(OK "\r\n123456", &small, 0, NULL);
  CHECK(!strcmp(last_message, TOO_BIG));
  ONCE(OK "Transfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n3\r\nabc\r\n0\r\n\r\n", &small, 0, NULL);
  CHECK(!strcmp(last_message, TOO_BIG));

  // What is sent.
  other o = {.answer = OK "X-One: a\r\nx-one: b\r\nX-Bad: \xFF\r\nContent-Length: 0\r\n\r\n"};
  start(&o);
  an_http_pairs h = {0};
  an_http_pairs_add(&h, an_from_c("X-Key"), an_from_c("k"));
  an_http_pairs_add(&h, an_from_c("Content-Type"), an_from_c("text/plain"));
  CHECK(ask(&o, "/a?b=c d", &(an_fetch_options){.method = "POST", .body = V("body"), .headers = &h}, "") == 200);
  char want[400];
  snprintf(want, sizeof want, "POST /a?b=c%%20d HTTP/1.1\r\nHost: localhost:%d\r\nX-Key: k\r\nContent-Type: text/plain\r\nUser-Agent: Asaan\r\nAccept: */*\r\nAccept-Encoding: identity\r\nContent-Length: 4\r\nConnection: close\r\n\r\nbody", o.port);
  CHECK(!strcmp(o.heard, want));
  an_fetch_answer a;
  an_fetch_error e;
  char url[100];
  snprintf(url, sizeof url, "http://127.0.0.1:%d", o.port);
  CHECK(an_fetch(an_view_of(url), NULL, &a, &e) && a.headers.count == 3 && same(an_str_view(an_fetch_header(&a, "x-one")), "a") && !an_fetch_header(&a, "x-bad"));
  an_fetch_answer_free(&a);
  int before = o.visits;
  static const char *const bad[][2] = {{"X\r\nY", "1"}, {"X", "1\r\nY: 2"}, {"Host", "x"}, {"Content-Length", "3"}, {"", "x"}};
  for (int i = 0; i < 5; i++) {
    an_http_pairs b = {0};
    an_http_pairs_add(&b, an_from_c(bad[i][0]), an_from_c(bad[i][1]));
    CHECK(ask(&o, "/", &(an_fetch_options){.headers = &b}, NULL) == 0 && last_kind == AN_FETCH_BAD_INPUT);
    an_http_pairs_free(&b);
  }
  CHECK(ask(&o, "/", &(an_fetch_options){.method = "GET / HTTP/1.1\r\nX: "}, NULL) == 0 && last_kind == AN_FETCH_BAD_INPUT);
  CHECK(ask_url("http://a\\b", NULL, NULL) == 0 && last_kind == AN_FETCH_BAD_INPUT);

  // Addresses that come from users.
  const an_fetch_options from_user = {.public_only = true};
  CHECK(ask(&o, "/", &from_user, NULL) == 0 && last_kind == AN_FETCH_NOT_ALLOWED);
  static const char *const hosts[] = {"127.0.0.1", "127.1", "2130706433", "0x7f.0.0.1", "0177.0.0.1", "[::1]", "[::ffff:127.0.0.1]", "0.0.0.0", "10.0.0.1", "169.254.169.254"};
  for (size_t i = 0; i < sizeof hosts / sizeof *hosts; i++) {
    snprintf(url, sizeof url, "http://%s:%d/", hosts[i], o.port);
    int s = ask_url(url, &from_user, NULL);
    checks++;
    if (s || last_kind == AN_FETCH_BAD_INPUT) failures++, printf("FAIL %s: %d %s\n", url, s, last_message);
  }
  CHECK(o.visits == before);

  // Redirects: `o` sends to `second`.
  other second = {.answer = OK "Content-Length: 3\r\n\r\nend"};
  start(&second);
  static char to[300];
  snprintf(to, sizeof to, "HTTP/1.1 302 Found\r\nLocation: http://localhost:%d/next\r\nContent-Length: 0\r\n\r\n", second.port);
  other first = {.answer = to};
  start(&first);
  an_fetch_options post = {.method = "POST", .body = V("body"), .headers = &h};
  CHECK(ask(&first, "/", &post, "end") == 200);
  CHECK(!strncmp(second.heard, "GET /next HTTP/1.1\r\n", 20) && !strstr(second.heard, "X-Key") && !strstr(second.heard, "body"));
  CHECK(ask(&first, "/", &(an_fetch_options){.redirects = -1}, "") == 302);
  memcpy(to + 9, "307", 3);
  CHECK(ask(&first, "/", &post, "end") == 200 && !strncmp(second.heard, "POST /next", 10) && strstr(second.heard, "\r\n\r\nbody") && !strstr(second.heard, "X-Key") && strstr(second.heard, "Content-Type"));
  snprintf(to, sizeof to, "HTTP/1.1 301 Moved\r\nLocation: /again\r\nContent-Length: 0\r\n\r\n");
  before = first.visits;
  CHECK(ask(&first, "/", &(an_fetch_options){.redirects = 3, .headers = &h}, "") == 301 && first.visits == before + 4 && strstr(first.heard, "GET /again") && strstr(first.heard, "X-Key: k"));
  snprintf(to, sizeof to, "HTTP/1.1 301 Moved\r\nLocation: file:///c:/x\r\nContent-Length: 0\r\n\r\n");
  CHECK(ask(&first, "/", NULL, NULL) == 0 && last_kind == AN_FETCH_NETWORK);
  an_http_pairs_free(&h);
  stop(&first), stop(&second), stop(&o);

  CHECK(ask(&o, "/", &(an_fetch_options){.time_ms = 6000}, NULL) == 0 && last_kind == AN_FETCH_NETWORK); // nobody listens any more
  return true;
}

// ---------- Time, and many at once ----------

static bool count_up(void *data) {
  for (int *n = data;; ++*n) an_sleep(10);
  return true;
}
static bool ask_job(void *data) { return ask(data, "/", &(an_fetch_options){.time_ms = 4000}, "slow") == 200; }
static bool ask_then_fail(void *data) { (void)data; an_sleep(50); return false; }

static bool waiting(void *data) {
  (void)data;
  other slow = {.answer = OK "Content-Length: 4\r\n\r\nslow", .wait_ms = 300};
  start(&slow);
  int turns = 0;
  bool late;
  an_job jobs[2] = {{ask_job, &slow, 0}, {count_up, &turns, 0}};
  an_all_within(2, jobs, 450, &late, false);
  CHECK(jobs[0].state == AN_JOB_OK && late && turns > 15); // others went on
  int64_t begin = an_net_ms();
  CHECK(ask(&slow, "/", &(an_fetch_options){.time_ms = 100}, NULL) == 0 && !strcmp(last_message, "The other server took too long") && an_net_ms() - begin < 250);
  // Cancelled in the middle: the socket and everything else is given back (checked at the end).
  an_job stop_it[2] = {{ask_job, &slow, 0}, {ask_then_fail, NULL, 0}};
  begin = an_net_ms();
  CHECK(an_all(2, stop_it) == 1 && stop_it[0].state == AN_JOB_STOPPED && an_net_ms() - begin < 200);
  stop(&slow);

  return true;
}

static void answer(const an_http_request *r, an_http_response *out, void *data) {
  (void)data;
  an_sleep(100);
  if (r->query->count) {
    char block[5000];
    memset(block, 'z', sizeof block);
    an_http_stream(out, -1);
    for (int i = 0; i < 100; i++) an_http_stream_write(out, (an_view){block, sizeof block});
  } else an_http_write(out, V("slow"));
}
static an_http_server *own;
static bool serve(void *data) { (void)data; an_http_run(own); return true; }
static bool ask_own(void *data) {
  char url[100];
  an_fetch_answer a;
  an_fetch_error e;
  bool big = (intptr_t)data % 4 == 0;
  snprintf(url, sizeof url, "http://127.0.0.1:%d/%s", own->port, big ? "?big" : "");
  bool ok = an_fetch(an_view_of(url), NULL, &a, &e) && a.status == 200 && a.body.len == (big ? 500000 : 4);
  CHECK(ok);
  an_fetch_answer_free(&a);
  return true;
}
static bool ask_many(void *data) {
  (void)data;
  an_job jobs[200];
  for (int i = 0; i < 200; i++) jobs[i] = (an_job){ask_own, (void *)(intptr_t)i, 0};
  int64_t begin = an_net_ms();
  an_all(200, jobs);
  printf("200 questions at once, 100 ms each, 50 with a big answer: %d ms\n", (int)(an_net_ms() - begin));
  an_http_stop(own);
  return true;
}
static bool many(void *data) {
  (void)data;
  const char *reason;
  own = an_http_listen(NULL, 0, NULL, answer, NULL, &reason);
  an_job jobs[2] = {{serve, NULL, 0}, {ask_many, NULL, 0}};
  return own && an_all(2, jobs) == -1;
}

// ---------- HTTPS ----------

static bool https(void *data) {
  (void)data;
  static char big[300100] = OK "Content-Length: 300000\r\n\r\n";
  int head = (int)strlen(big);
  for (int i = 0; i < 300000; i++) big[head + i] = (char)('a' + i % 23);
  other o = {.answer = OK "Content-Length: 5\r\n\r\nhello", .tls = true};
  start(&o);
  CHECK(ask(&o, "/", NULL, NULL) == 0 && last_kind == AN_FETCH_NETWORK && !strcmp(last_message, "The certificate of the other server is not trusted"));
  CHECK(!o.heard_len); // nothing was told to a server we do not trust
  trust_all = true;
  int status = ask(&o, "/secret", NULL, "hello");
  CHECK(status == 200 && !strncmp(o.heard, "GET /secret HTTP/1.1\r\nHost: localhost:", 38));
  if (status != 200) printf("  %s\n", last_message);
  static char body[15001];
  memset(body, 'u', 15000);
  CHECK(ask(&o, "/", &(an_fetch_options){.method = "PUT", .body = {body, 15000}}, "hello") == 200 && o.heard_len > 15000);
  o.answer = big, o.len = head + 300000;
  an_fetch_answer a;
  an_fetch_error e;
  char url[100];
  snprintf(url, sizeof url, "https://localhost:%d/", o.port);
  CHECK(an_fetch(an_view_of(url), NULL, &a, &e) && a.body.len == 300000 && !memcmp(a.body.data, big + head, 300000));
  an_fetch_answer_free(&a);
  o.answer = OK "\r\nuntil closed", o.len = 0;
  CHECK(ask(&o, "/", NULL, "until closed") == 200);
  o.cut = true; // someone in between ends the connection early
  CHECK(ask(&o, "/", NULL, NULL) == 0 && !strcmp(last_message, "The connection to the other server broke"));
  o.cut = false;
  o.answer = "HTTP/1.1 302 Found\r\nLocation: http://localhost/\r\nContent-Length: 0\r\n\r\n";
  CHECK(ask(&o, "/", NULL, NULL) == 0 && last_kind == AN_FETCH_NOT_ALLOWED);
  trust_all = false;
  CHECK(ask(&o, "/", NULL, NULL) == 0 && !strcmp(last_message, "The certificate of the other server is not trusted"));
  stop(&o);

  // A server that does not speak HTTPS, and one that says nothing.
  other wrong = {.answer = OK "Content-Length: 0\r\n\r\n"};
  start(&wrong);
  snprintf(url, sizeof url, "https://localhost:%d/", wrong.port);
  int64_t begin = an_net_ms();
  CHECK(ask_url(url, &(an_fetch_options){.time_ms = 500}, NULL) == 0 && last_kind == AN_FETCH_NETWORK && an_net_ms() - begin < 700);
  stop(&wrong);
  return true;
}

// ---------- Memory, and changed answers ----------

static bool one_question(void *data) {
  other *o = data;
  static char url[60];
  an_fetch_answer a;
  an_fetch_error e;
  snprintf(url, sizeof url, "%s://localhost:%d/", o->tls ? "https" : "http", o->port);
  if (!an_fetch(an_view_of(url), NULL, &a, &e)) return false;
  bool ok = a.body.len == 5;
  an_fetch_answer_free(&a);
  return ok;
}
static void test_no_memory(bool tls) {
  other o = {.answer = OK "A: b\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n0\r\n\r\n", .tls = tls};
  start(&o);
  trust_all = true;
  bool ok = false;
  long n = 0;
  for (; !ok && n < 200; n++) {
    an_job_state state = AN_JOB_STOPPED;
    fail_in = n;
    // The main task itself needs memory first; without it the program ends, so that part is skipped.
    if (n >= 7) state = an_run_main(one_question, &o) ? AN_JOB_OK : AN_JOB_FAILED;
    ok = n >= 7 && fail_in >= 0;
    fail_in = -1;
    CHECK(!ok || state == AN_JOB_OK);
    CHECK(live_blocks == 0 && an_live_texts == 0);
  }
  CHECK(ok && n > 10);
  trust_all = false;
  stop(&o);
}

static int fuzz(int seconds, uint64_t seed) {
  static const char *const from[] = {OK "Content-Length: 5\r\nLocation: /x\r\n\r\nhello", OK "Transfer-Encoding: chunked\r\n\r\n4\r\nWiki\r\n5;a=b\r\npedia\r\n0\r\nT: 1\r\n\r\n", "HTTP/1.1 100 Go\r\n\r\n", "HTTP/1.0 404 No\r\nSet-Cookie: a=b\r\n\r\nuntil the end"};
  static const char *const pieces[] = {"\r\n", "\n", "\r", "\r\n\r\n", " ", ":", "0\r\n\r\n", "HTTP/1.1", "HTTP/1.1 204 x\r\n", "Content-Length: 5\r\n", "Transfer-Encoding: chunked\r\n", "FFFFFFFFFFFFFFFF", "999", "Connection: x\r\n", "\xFF"};
  random_state = seed;
  const an_http_limits limits = {.max_line = 100, .max_headers = 5, .max_header_bytes = 150, .max_body = 12};
  long tries = 0, fine = 0;
  for (time_t end = time(NULL) + seconds; time(NULL) < end;)
    for (int k = 0; k < 500; k++, tries++) {
      static char text[4096];
      const char *start_text = from[pick(4)];
      int len = (int)strlen(start_text), result[2][4];
      memcpy(text, start_text, (size_t)len);
      len = change(text, len, sizeof text, pieces, sizeof pieces / sizeof *pieces);
      for (int way = 0; way < 2; way++) {
        an_http_parser p;
        an_http_parser_start(&p, &limits);
        p.answer = true;
        int used = 0;
        while (used < len && p.state < AN_HTTP_DONE) {
          int n = way ? (int)pick(9) + 1 : len;
          if (n > len - used) n = len - used;
          memcpy(edge_end() - n, text + used, (size_t)n);
          used += (int)an_http_feed(&p, edge_end() - n, n);
        }
        result[way][0] = p.state, result[way][1] = used, result[way][2] = (int)p.body.len, result[way][3] = p.answer_status;
        if (p.state == AN_HTTP_DONE) fine += !way;
        if (p.state != AN_HTTP_BAD && p.body.len > limits.max_body) return printf("FAIL fuzz: too big. Seed %llu\n", (unsigned long long)seed), 1;
        an_http_parser_free(&p);
      }
      if (memcmp(result[0], result[1], sizeof result[0])) return printf("FAIL fuzz: pieces change the result. Seed %llu: %.*s\n", (unsigned long long)seed, len, text), 1;
      if (live_blocks || an_live_texts) return printf("FAIL fuzz: memory left. Seed %llu\n", (unsigned long long)seed), 1;
    }
  printf("answers fuzz: %ld answers, %ld were valid, no crash\n", tries, fine);
  return 0;
}

int main(int argc, char **argv) {
  an_start("fetch_test.c");
  if (argc == 4) return fuzz(atoi(argv[2]), strtoull(argv[3], NULL, 10));
  an_net_start();
  test_addresses();
  CHECK(live_blocks == 0 && an_live_texts == 0);
  static bool (*const parts[])(void *) = {plain, waiting, many};
  for (int i = 0; i < 3; i++) {
    CHECK(an_run_main(parts[i], NULL));
    checks++;
    if (live_blocks || an_live_texts) failures++, printf("FAIL part %d: %ld blocks, %lld texts left\n", i, live_blocks, (long long)an_live_texts);
  }
  test_no_memory(false);
  if (make_certificate()) {
    CHECK(an_run_main(https, NULL));
    CHECK(live_blocks == 0 && an_live_texts == 0);
    test_no_memory(true);
    drop_certificate();
  } else failures++, printf("FAIL: HTTPS was not tested\n");
  printf("fetch: %d checks, %d failed\n", checks, failures);
  return failures != 0;
}
