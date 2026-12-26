// A connection to a database server, for db_mysql.h and db_postgres.h: the network, and TLS. Only included by db.h.
// No library of the database is needed. Everything here waits, so it runs on a worker thread (see an_db_away).
//
// TLS uses what is part of Windows (Schannel), with TLS 1.2. For another computer it is always on, and the certificate
// must be real and belong to that server name. It is checked with ?ca=FILE, or else with the certificates that Windows
// trusts. For this computer nobody can listen in between, so there the certificate is not checked.
// Linux and macOS use OpenSSL 3 in the same way, with TLS 1.2 or 1.3. It is opened when it is needed first.
#include "crypto.h"
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>
typedef SOCKET an_wire_net;
#define AN_WIRE_NONE INVALID_SOCKET
#define an_wire_shut closesocket
#define AN_WIRE_FLAGS 0
#else
typedef int an_wire_net;
#define AN_WIRE_NONE (-1)
#define an_wire_shut close
#ifdef MSG_NOSIGNAL
#define AN_WIRE_FLAGS MSG_NOSIGNAL
#else
#define AN_WIRE_FLAGS 0
#endif
#endif

#define AN_WIRE_ROOM 33000                  // two of the largest TLS records
#define AN_WIRE_MOST ((int64_t)600 << 20)   // most bytes that one answer can have
#define AN_WIRE_SECONDS 10                  // for connecting and signing in

typedef struct {
  an_wire_net net;
  char *in; // received. Without TLS, these are the bytes themselves
  int in_at, in_len;
#ifdef _WIN32
  bool tls, has_keys, has_context;
  CredHandle keys;
  CtxtHandle context;
  SecPkgContext_StreamSizes sizes;
  char *plain; // decoded, inside `in`
  int plain_len, extra;
#else
  void *settings, *ssl; // of OpenSSL. ssl: only when the connection is safe
#endif
} an_wire;

// Bytes that are made or received, one message at a time.
typedef struct { char *data; int64_t len, room; } an_wire_bytes;

static char *an_wire_space(an_wire_bytes *b, int64_t more) { // at the end
  if (b->len + more > b->room) {
    b->room = (b->len + more) * 2 + 256;
    b->data = realloc(b->data, (size_t)b->room);
    if (!b->data) an_stop(0, "The computer is out of memory");
  }
  b->len += more;
  return b->data + b->len - more;
}
static void an_wire_add(an_wire_bytes *b, const void *data, int64_t len) { char *to = an_wire_space(b, len); if (len) memcpy(to, data, (size_t)len); }
static void an_wire_text0(an_wire_bytes *b, const char *s) { an_wire_add(b, s, (int64_t)strlen(s) + 1); } // with its zero
static void an_wire_drop(an_wire_bytes *b) { // the messages can have a password or private data in them
  if (b->data) an_wipe(b->data, (size_t)b->room);
  free(b->data);
  *b = (an_wire_bytes){0};
}

// Little numbers first (MySQL), or big ones first (PostgreSQL).
static void an_wire_low(an_wire_bytes *b, uint64_t n, int bytes) { for (char *p = an_wire_space(b, bytes); bytes--; n >>= 8) *p++ = (char)n; }
static void an_wire_high(an_wire_bytes *b, uint64_t n, int bytes) { for (char *p = an_wire_space(b, bytes); bytes--; ) *p++ = (char)(n >> (bytes * 8)); }

// Reading a message that has come. After its end, everything is zero, and `bad` says so.
typedef struct { const unsigned char *at, *end; bool bad; } an_wire_view;
static const unsigned char *an_wire_take(an_wire_view *v, int64_t len) {
  if (v->bad || len < 0 || len > v->end - v->at) { v->bad = true; return NULL; }
  v->at += len;
  return v->at - len;
}
static uint64_t an_wire_get_low(an_wire_view *v, int bytes) {
  const unsigned char *p = an_wire_take(v, bytes);
  uint64_t n = 0;
  for (int i = bytes; p && i--; ) n = n << 8 | p[i];
  return n;
}
static uint64_t an_wire_get_high(an_wire_view *v, int bytes) {
  const unsigned char *p = an_wire_take(v, bytes);
  uint64_t n = 0;
  for (int i = 0; p && i < bytes; i++) n = n << 8 | p[i];
  return n;
}
static const char *an_wire_get_text0(an_wire_view *v) { // up to a zero, which must be there
  const unsigned char *zero = v->bad ? NULL : memchr(v->at, 0, (size_t)(v->end - v->at)), *start = v->at;
  if (!zero) { v->bad = true; return ""; }
  v->at = zero + 1;
  return (const char *)start;
}

// ---------- Connecting ----------

static void an_wire_wait_most(an_wire *w, int seconds) { // 0: as long as it takes
#ifdef _WIN32
  DWORD time = (DWORD)seconds * 1000;
#else
  struct timeval time = {.tv_sec = seconds};
#endif
  setsockopt(w->net, SOL_SOCKET, SO_RCVTIMEO, (const char *)&time, sizeof time);
  setsockopt(w->net, SOL_SOCKET, SO_SNDTIMEO, (const char *)&time, sizeof time);
}

static bool an_wire_blocking(an_wire_net net, bool on) {
#ifdef _WIN32
  u_long off = !on;
  return !ioctlsocket(net, FIONBIO, &off);
#else
  int flags = fcntl(net, F_GETFL, 0);
  return flags >= 0 && !fcntl(net, F_SETFL, on ? flags & ~O_NONBLOCK : flags | O_NONBLOCK);
#endif
}

static int an_wire_look(an_wire_net net, short what, int ms) { // is it ready?
#ifdef _WIN32
  WSAPOLLFD one = {.fd = net, .events = what};
  return WSAPoll(&one, 1, ms) > 0 ? one.revents : 0;
#else
  struct pollfd one = {.fd = net, .events = what};
  return poll(&one, 1, ms) > 0 ? one.revents : 0;
#endif
}

static bool an_wire_try(an_wire *w, const struct sockaddr *to, int len, int ms) {
  w->net = socket(to->sa_family, SOCK_STREAM, IPPROTO_TCP);
  if (w->net == AN_WIRE_NONE) return false;
  int yes = 1, code = 0;
  socklen_t size = sizeof code;
#ifdef _WIN32
  SetHandleInformation((HANDLE)w->net, HANDLE_FLAG_INHERIT, 0);
  // Windows asks a computer that says no three times, which takes two seconds. This makes it ask once.
  struct { USHORT rtt; UCHAR more; } once = {0xFFFF, 0xFE};
  DWORD n;
  if (((const unsigned char *)to->sa_data)[2] == 127 || to->sa_family == AF_INET6) WSAIoctl(w->net, 0x98000011 /* SIO_TCP_INITIAL_RTO */, &once, sizeof once, NULL, 0, &n, NULL, NULL);
#else
  fcntl(w->net, F_SETFD, FD_CLOEXEC);
#ifdef SO_NOSIGPIPE
  setsockopt(w->net, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes);
#endif
#endif
  bool ok = an_wire_blocking(w->net, false);
  if (ok && connect(w->net, to, (socklen_t)len)) {
#ifdef _WIN32
    ok = WSAGetLastError() == WSAEWOULDBLOCK;
#else
    ok = errno == EINPROGRESS;
#endif
    // A refused connection is `ready` too. The error itself can come a moment later, so the look decides as well.
    ok = ok && (an_wire_look(w->net, POLLOUT, ms) & (POLLOUT | POLLERR | POLLHUP)) == POLLOUT && !getsockopt(w->net, SOL_SOCKET, SO_ERROR, (char *)&code, &size) && !code;
  }
  ok = ok && an_wire_blocking(w->net, true);
  if (ok) {
    setsockopt(w->net, IPPROTO_TCP, TCP_NODELAY, (const char *)&yes, sizeof yes);
    setsockopt(w->net, SOL_SOCKET, SO_KEEPALIVE, (const char *)&yes, sizeof yes); // so that a firewall does not forget it
    return true;
  }
  an_wire_shut(w->net);
  w->net = AN_WIRE_NONE;
  return false;
}

static bool an_wire_open(an_wire *w, const an_db_address *a, an_db_error *e) {
  const char *who = an_db_names[a->kind];
#ifdef _WIN32
  WSADATA data; // Windows counts these calls. Its network stays on until the program ends
  if (WSAStartup(0x202, &data)) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: Windows did not start the network", who);
#endif
  w->in = malloc(AN_WIRE_ROOM);
  if (!w->in) an_stop(0, "The computer is out of memory");
  if (a->local) { // these addresses never leave this computer, so no name is asked for
    struct sockaddr_in four = {.sin_family = AF_INET, .sin_port = htons((unsigned short)a->port)};
    struct sockaddr_in6 six = {.sin6_family = AF_INET6, .sin6_port = htons((unsigned short)a->port)};
    four.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    ((unsigned char *)&six.sin6_addr)[15] = 1;
    if (strcmp(a->host, "::1") && an_wire_try(w, (struct sockaddr *)&four, sizeof four, 2000)) goto connected;
    if (strcmp(a->host, "127.0.0.1") && an_wire_try(w, (struct sockaddr *)&six, sizeof six, 2000)) goto connected;
    return an_db_fail(e, AN_DB_LOST, "Could not connect to %s on this computer, port %d. Is it running?", who, a->port);
  } else {
    struct addrinfo hints = {.ai_family = AF_UNSPEC, .ai_socktype = SOCK_STREAM}, *all = NULL;
    char port[8];
    snprintf(port, sizeof port, "%d", a->port);
    if (getaddrinfo(a->host, port, &hints, &all) || !all) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: the server was not found", who);
    bool ok = false;
    for (struct addrinfo *i = all; i && !ok; i = i->ai_next) ok = an_wire_try(w, i->ai_addr, (int)i->ai_addrlen, i->ai_next ? 3000 : AN_WIRE_SECONDS * 1000);
    freeaddrinfo(all);
    if (!ok) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: the server does not answer on port %d", who, a->port);
  }
connected:
  an_wire_wait_most(w, AN_WIRE_SECONDS);
  return true;
}

// ---------- The plain network ----------

static bool an_wire_push(an_wire *w, const char *data, int64_t len) {
  while (len) {
    int n = (int)send(w->net, data, len > 1 << 20 ? 1 << 20 : (int)len, AN_WIRE_FLAGS);
    if (n <= 0) return false;
    data += n, len -= n;
  }
  return true;
}

static bool an_wire_more(an_wire *w) { // adds to `in`
  if (w->in_len == AN_WIRE_ROOM) return false;
  int n = (int)recv(w->net, w->in + w->in_len, AN_WIRE_ROOM - w->in_len, 0);
  if (n > 0) w->in_len += n;
  return n > 0;
}

// ---------- TLS ----------

#ifdef _WIN32
static struct {
  bool ready;
  PSecurityFunctionTableW sspi;
  typeof(&CertOpenStore) open_store;
  typeof(&CertCloseStore) close_store;
  typeof(&CertAddEncodedCertificateToStore) add;
  typeof(&CryptStringToBinaryA) decode;
  typeof(&CertCreateCertificateChainEngine) engine;
  typeof(&CertFreeCertificateChainEngine) free_engine;
  typeof(&CertGetCertificateChain) chain;
  typeof(&CertFreeCertificateChain) free_chain;
  typeof(&CertVerifyCertificateChainPolicy) policy;
  typeof(&CertFreeCertificateContext) free_cert;
} an_wire_os;

// Loaded only when it is needed, so that a program with SQLite does not depend on it.
static bool an_wire_os_start(void) {
  if (an_wire_os.ready) return true;
  HMODULE crypt = LoadLibraryExW(L"crypt32.dll", NULL, 0x800), sec = LoadLibraryExW(L"secur32.dll", NULL, 0x800);
  if (!crypt || !sec) return false;
#define AN_WIRE_FIND(to, name) if (!(an_wire_os.to = (typeof(an_wire_os.to))(void (*)(void))GetProcAddress(crypt, name))) return false;
  AN_WIRE_FIND(open_store, "CertOpenStore") AN_WIRE_FIND(close_store, "CertCloseStore") AN_WIRE_FIND(add, "CertAddEncodedCertificateToStore")
  AN_WIRE_FIND(decode, "CryptStringToBinaryA") AN_WIRE_FIND(engine, "CertCreateCertificateChainEngine") AN_WIRE_FIND(free_engine, "CertFreeCertificateChainEngine")
  AN_WIRE_FIND(chain, "CertGetCertificateChain") AN_WIRE_FIND(free_chain, "CertFreeCertificateChain") AN_WIRE_FIND(policy, "CertVerifyCertificateChainPolicy")
  AN_WIRE_FIND(free_cert, "CertFreeCertificateContext")
#undef AN_WIRE_FIND
  PSecurityFunctionTableW(WINAPI *table)(void) = (PSecurityFunctionTableW(WINAPI *)(void))(void (*)(void))GetProcAddress(sec, "InitSecurityInterfaceW");
  an_wire_os.sspi = table ? table() : NULL;
  return an_wire_os.ready = an_wire_os.sspi != NULL;
}

static const char *an_wire_reason(DWORD s) {
  switch (s) {
    case (DWORD)SEC_E_UNTRUSTED_ROOT: case (DWORD)CERT_E_UNTRUSTEDROOT: case (DWORD)CERT_E_CHAINING:
      return "its certificate is not trusted. Add its certificate file: ca: \"server.pem\" in db.connect, or ?ca=server.pem at the end of the address";
    case (DWORD)SEC_E_WRONG_PRINCIPAL: case (DWORD)CERT_E_CN_NO_MATCH: return "its certificate is for another server name";
    case (DWORD)SEC_E_CERT_EXPIRED: case (DWORD)CERT_E_EXPIRED: return "its certificate has expired";
    case (DWORD)CRYPT_E_REVOKED: return "its certificate was withdrawn";
    default: return "a safe connection was not possible";
  }
}

// Puts the certificates of a PEM file into a store.
static bool an_wire_read_ca(const char *path, HCERTSTORE store) {
  wchar_t wide[1100];
  if (!MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, 1100)) return false;
  FILE *f = _wfopen(wide, L"rb");
  if (!f) return false;
  char *text = calloc(1, (1 << 20) + 1);
  if (text) (void)!fread(text, 1, 1 << 20, f);
  fclose(f);
  int found = 0;
  static const char end_line[] = "-----END CERTIFICATE-----";
  for (char *p = text, *end; p && (p = strstr(p, "-----BEGIN CERTIFICATE-----")) && (end = strstr(p, end_line)); p = end) {
    end += sizeof end_line - 1;
    DWORD len = 0;
    if (!an_wire_os.decode(p, (DWORD)(end - p), CRYPT_STRING_BASE64HEADER, NULL, &len, NULL, NULL)) continue;
    BYTE *der = malloc(len ? len : 1);
    if (der && an_wire_os.decode(p, (DWORD)(end - p), CRYPT_STRING_BASE64HEADER, der, &len, NULL, NULL))
      found += an_wire_os.add(store, X509_ASN_ENCODING, der, len, CERT_STORE_ADD_ALWAYS, NULL);
    free(der);
  }
  free(text);
  return found > 0;
}

// Only what is signed by the certificates in the file is good, not what Windows trusts.
static DWORD an_wire_check_ca(an_wire *w, const wchar_t *host, const char *ca) {
  struct { DWORD size; HCERTSTORE root, trust, other; DWORD more_count; HCERTSTORE *more; DWORD flags, time, cached, cycle; HCERTSTORE only_root, only_people; DWORD only_flags; } want = {.size = sizeof want};
  PCCERT_CONTEXT cert = NULL;
  PCCERT_CHAIN_CONTEXT chain = NULL;
  HCERTCHAINENGINE engine = NULL;
  DWORD answer = (DWORD)CERT_E_UNTRUSTEDROOT;
  HCERTSTORE store = an_wire_os.open_store(CERT_STORE_PROV_MEMORY, 0, 0, 0, NULL);
  want.only_root = store;
  if (store && an_wire_read_ca(ca, store) && an_wire_os.engine((void *)&want, &engine) &&
      an_wire_os.sspi->QueryContextAttributesW(&w->context, SECPKG_ATTR_REMOTE_CERT_CONTEXT, &cert) == SEC_E_OK && cert) {
    LPSTR server[] = {(LPSTR)szOID_PKIX_KP_SERVER_AUTH};
    CERT_CHAIN_PARA para = {.cbSize = sizeof para, .RequestedUsage = {USAGE_MATCH_TYPE_OR, {1, server}}};
    if (an_wire_os.chain(engine, cert, NULL, cert->hCertStore, &para, 0, NULL, &chain)) {
      SSL_EXTRA_CERT_CHAIN_POLICY_PARA ssl = {.cbSize = sizeof ssl, .dwAuthType = AUTHTYPE_SERVER, .pwszServerName = (wchar_t *)host};
      CERT_CHAIN_POLICY_PARA ask = {.cbSize = sizeof ask, .pvExtraPolicyPara = &ssl};
      CERT_CHAIN_POLICY_STATUS status = {.cbSize = sizeof status};
      if (an_wire_os.policy(CERT_CHAIN_POLICY_SSL, chain, &ask, &status)) answer = status.dwError;
    }
  }
  if (chain) an_wire_os.free_chain(chain);
  if (cert) an_wire_os.free_cert(cert);
  if (engine) an_wire_os.free_engine(engine);
  if (store) an_wire_os.close_store(store, 0);
  return answer;
}

static void an_wire_keep(an_wire *w, int extra) { // the last `extra` bytes of `in`
  memmove(w->in, w->in + w->in_len - extra, (size_t)extra);
  w->in_len = extra;
}

static bool an_wire_tls(an_wire *w, const an_db_address *a, an_db_error *e) {
  const char *who = an_db_names[a->kind];
  // Something that came before the greeting was not encrypted, so somebody else could have sent it.
  if (w->in_at < w->in_len) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: it sent something before the safe connection", who);
  w->in_at = w->in_len = 0;
  if (!an_wire_os_start()) return an_db_fail(e, AN_DB_FAILED, "Windows did not start its part for safe connections");
  wchar_t host[256];
  MultiByteToWideChar(CP_UTF8, 0, a->host, -1, host, 256);
  bool ours = a->local || a->ca[0]; // Windows does not check the certificate then
  SCHANNEL_CRED want = {.dwVersion = SCHANNEL_CRED_VERSION, .grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT,
    .dwFlags = SCH_CRED_NO_DEFAULT_CREDS | SCH_USE_STRONG_CRYPTO | (ours ? SCH_CRED_MANUAL_CRED_VALIDATION : SCH_CRED_AUTO_CRED_VALIDATION |
               SCH_CRED_REVOCATION_CHECK_CHAIN_EXCLUDE_ROOT | SCH_CRED_IGNORE_NO_REVOCATION_CHECK | SCH_CRED_IGNORE_REVOCATION_OFFLINE)};
  PSecurityFunctionTableW os = an_wire_os.sspi;
  SECURITY_STATUS s = os->AcquireCredentialsHandleW(NULL, (wchar_t *)UNISP_NAME_W, SECPKG_CRED_OUTBOUND, NULL, &want, NULL, NULL, &w->keys, NULL);
  if (s != SEC_E_OK) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: %s", who, an_wire_reason((DWORD)s));
  w->has_keys = true;
  const ULONG flags = ISC_REQ_SEQUENCE_DETECT | ISC_REQ_REPLAY_DETECT | ISC_REQ_CONFIDENTIALITY | ISC_REQ_STREAM | ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_EXTENDED_ERROR | ISC_REQ_USE_SUPPLIED_CREDS;
  for (;;) {
    SecBuffer in[2] = {{(ULONG)w->in_len, SECBUFFER_TOKEN, w->in}, {0, SECBUFFER_EMPTY, NULL}}, out[1] = {{0, SECBUFFER_TOKEN, NULL}};
    SecBufferDesc ins = {SECBUFFER_VERSION, 2, in}, outs = {SECBUFFER_VERSION, 1, out};
    ULONG got = 0;
    bool first = !w->has_context;
    s = os->InitializeSecurityContextW(&w->keys, first ? NULL : &w->context, host, flags, 0, 0, first ? NULL : &ins, 0, &w->context, &outs, &got, NULL);
    if (s == SEC_E_OK || s == SEC_I_CONTINUE_NEEDED) w->has_context = true;
    if (!first && s != SEC_E_INCOMPLETE_MESSAGE) an_wire_keep(w, in[1].BufferType == SECBUFFER_EXTRA ? (int)in[1].cbBuffer : 0);
    bool sent = !out[0].pvBuffer || !out[0].cbBuffer || an_wire_push(w, out[0].pvBuffer, out[0].cbBuffer);
    if (out[0].pvBuffer) os->FreeContextBuffer(out[0].pvBuffer);
    if (s == SEC_E_OK && !(got & ISC_RET_CONFIDENTIALITY)) s = SEC_E_UNSUPPORTED_FUNCTION;
    if (s != SEC_E_OK && s != SEC_I_CONTINUE_NEEDED && s != SEC_E_INCOMPLETE_MESSAGE) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: %s", who, an_wire_reason((DWORD)s));
    if (!sent) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: the connection broke", who);
    if (s == SEC_E_OK) break;
    if (s == SEC_I_CONTINUE_NEEDED && w->in_len) continue;
    if (!an_wire_more(w)) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: the connection broke", who);
  }
  if (!a->local && a->ca[0]) {
    DWORD wrong = an_wire_check_ca(w, host, a->ca);
    if (wrong == (DWORD)CERT_E_UNTRUSTEDROOT || wrong == (DWORD)CERT_E_CHAINING) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: its certificate does not belong to the file in ?ca=, or that file could not be read", who);
    if (wrong) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: %s", who, an_wire_reason(wrong));
  }
  if (os->QueryContextAttributesW(&w->context, SECPKG_ATTR_STREAM_SIZES, &w->sizes) != SEC_E_OK) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: a safe connection was not possible", who);
  w->extra = w->in_len;
  w->tls = true;
  return true;
}

static bool an_wire_seal(an_wire *w, const char *data, int64_t len) {
  int64_t most = w->sizes.cbMaximumMessage < 16384 ? w->sizes.cbMaximumMessage : 16384;
  char *b = malloc(w->sizes.cbHeader + (size_t)most + w->sizes.cbTrailer);
  bool ok = b != NULL;
  while (ok && len) {
    ULONG n = (ULONG)(len < most ? len : most);
    memcpy(b + w->sizes.cbHeader, data, n);
    SecBuffer parts[4] = {{w->sizes.cbHeader, SECBUFFER_STREAM_HEADER, b}, {n, SECBUFFER_DATA, b + w->sizes.cbHeader}, {w->sizes.cbTrailer, SECBUFFER_STREAM_TRAILER, b + w->sizes.cbHeader + n}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
    ok = an_wire_os.sspi->EncryptMessage(&w->context, 0, &all, 0) == SEC_E_OK && an_wire_push(w, b, (int64_t)parts[0].cbBuffer + parts[1].cbBuffer + parts[2].cbBuffer);
    data += n, len -= n;
  }
  free(b);
  return ok;
}

static bool an_wire_unseal(an_wire *w) { // the next readable bytes, in `plain`
  an_wire_keep(w, w->extra);
  w->extra = 0;
  for (bool need = !w->in_len;;) {
    if (need && !an_wire_more(w)) return false;
    SecBuffer parts[4] = {{(ULONG)w->in_len, SECBUFFER_DATA, w->in}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
    SECURITY_STATUS s = an_wire_os.sspi->DecryptMessage(&w->context, &all, 0, NULL);
    need = s == SEC_E_INCOMPLETE_MESSAGE;
    if (need) continue;
    if (s != SEC_E_OK) return false; // the end, or a wish to greet again, which is refused
    w->plain_len = w->extra = 0;
    for (int i = 1; i < 4; i++) {
      if (parts[i].BufferType == SECBUFFER_DATA && parts[i].cbBuffer) w->plain = parts[i].pvBuffer, w->plain_len = (int)parts[i].cbBuffer;
      if (parts[i].BufferType == SECBUFFER_EXTRA) w->extra = (int)parts[i].cbBuffer;
    }
    if (w->plain_len) return true;
    an_wire_keep(w, w->extra);
    w->extra = 0;
    need = !w->in_len;
  }
}
#else
#define AN_WIRE_CALLS(X) \
  X(const void *, TLS_client_method, (void)) X(void *, SSL_CTX_new, (const void *)) X(void, SSL_CTX_free, (void *)) X(long, SSL_CTX_ctrl, (void *, int, long, void *)) \
  X(void, SSL_CTX_set_verify, (void *, int, int (*)(int, void *))) X(int, SSL_CTX_set_default_verify_paths, (void *)) \
  X(int, SSL_CTX_load_verify_locations, (void *, const char *, const char *)) X(int, SSL_CTX_set_cipher_list, (void *, const char *)) \
  X(void *, SSL_new, (void *)) X(void, SSL_free, (void *)) X(int, SSL_set_fd, (void *, int)) X(long, SSL_ctrl, (void *, int, long, void *)) X(int, SSL_set1_host, (void *, const char *)) \
  X(int, SSL_connect, (void *)) X(int, SSL_read, (void *, void *, int)) X(int, SSL_write, (void *, const void *, int)) X(int, SSL_shutdown, (void *)) \
  X(long, SSL_get_verify_result, (const void *)) X(void, ERR_clear_error, (void))

static struct {
  bool ready;
#define AN_WIRE_CALL(result, name, inputs) result (*name) inputs;
  AN_WIRE_CALLS(AN_WIRE_CALL)
#undef AN_WIRE_CALL
} an_wire_os;

static bool an_wire_os_start(void) {
  if (an_wire_os.ready) return true;
  void *library = an_ssl_library();
  if (!library) return false;
#define AN_WIRE_CALL(result, name, inputs) \
  void *found_##name = dlsym(library, #name); \
  if (!found_##name) return false; \
  memcpy(&an_wire_os.name, &found_##name, sizeof found_##name);
  AN_WIRE_CALLS(AN_WIRE_CALL)
#undef AN_WIRE_CALL
  return an_wire_os.ready = true;
}

static const char *an_wire_reason(long s) { // the numbers of X509_V_ERR
  switch (s) {
    case 2: case 18: case 19: case 20: case 21: case 27:
      return "its certificate is not trusted. Add its certificate file: ca: \"server.pem\" in db.connect, or ?ca=server.pem at the end of the address";
    case 62: case 64: return "its certificate is for another server name";
    case 10: return "its certificate has expired";
    case 23: return "its certificate was withdrawn";
    default: return "a safe connection was not possible";
  }
}

static bool an_wire_tls(an_wire *w, const an_db_address *a, an_db_error *e) {
  const char *who = an_db_names[a->kind];
  // Something that came before the greeting was not encrypted, so somebody else could have sent it.
  if (w->in_at < w->in_len) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: it sent something before the safe connection", who);
  w->in_at = w->in_len = 0;
  if (!an_wire_os_start()) return an_db_fail(e, AN_DB_FAILED, "Could not connect to %s: a safe connection needs OpenSSL 3 (libssl) on this computer, but it was not found", who);
  an_wire_os.ERR_clear_error();
  void *s = w->settings = an_wire_os.SSL_CTX_new(an_wire_os.TLS_client_method());
  bool checks = !a->local, ok = s && an_wire_os.SSL_CTX_ctrl(s, 123, 0x0303, NULL) == 1; // SSL_CTRL_SET_MIN_PROTO_VERSION: TLS 1.2
  ok = ok && an_wire_os.SSL_CTX_set_cipher_list(s, "HIGH:!aNULL:!eNULL:!MD5:!RC4:!3DES") == 1;
  if (ok && checks && a->ca[0]) {
    // Only what is signed by the certificates in the file is good, not what this computer trusts.
    if (an_wire_os.SSL_CTX_load_verify_locations(s, a->ca, NULL) != 1) return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: the certificate file in ?ca= could not be read", who);
  } else if (ok && checks) {
    ok = an_wire_os.SSL_CTX_set_default_verify_paths(s) == 1;
#ifdef __APPLE__
    an_wire_os.SSL_CTX_load_verify_locations(s, "/etc/ssl/cert.pem", NULL); // the list of macOS itself
#endif
  }
  if (ok) an_wire_os.SSL_CTX_set_verify(s, checks ? 1 : 0, NULL); // 1: a wrong certificate ends the connection
  void *ssl = ok ? an_wire_os.SSL_new(s) : NULL;
  ok = ssl && an_wire_os.SSL_set_fd(ssl, w->net) == 1;
  struct in6_addr number;
  bool is_name = inet_pton(AF_INET, a->host, &number) != 1 && inet_pton(AF_INET6, a->host, &number) != 1;
  if (ok && is_name) ok = an_wire_os.SSL_ctrl(ssl, 55, 0, (void *)a->host) == 1; // says which server it wants
  if (ok && checks) ok = an_wire_os.SSL_set1_host(ssl, a->host) == 1;
  if (ok && an_wire_os.SSL_connect(ssl) == 1) {
    w->ssl = ssl;
    return true;
  }
  long why = ssl && checks ? an_wire_os.SSL_get_verify_result(ssl) : 0;
  if (ssl) an_wire_os.SSL_free(ssl);
  return an_db_fail(e, AN_DB_LOST, "Could not connect to %s: %s", who, an_wire_reason(why));
}

static bool an_wire_seal(an_wire *w, const char *data, int64_t len) {
  while (len) {
    an_wire_os.ERR_clear_error();
    int n = an_wire_os.SSL_write(w->ssl, data, len > 1 << 20 ? 1 << 20 : (int)len);
    if (n <= 0) return false;
    data += n, len -= n;
  }
  return true;
}
#endif

// ---------- For the databases ----------

static bool an_wire_safe(const an_wire *w) {
#ifdef _WIN32
  return w->tls;
#else
  return w->ssl != NULL;
#endif
}

static bool an_wire_send(an_wire *w, const void *data, int64_t len) {
#ifdef _WIN32
  if (w->tls) return an_wire_seal(w, data, len);
#else
  if (w->ssl) return an_wire_seal(w, data, len);
#endif
  return an_wire_push(w, data, len);
}

static bool an_wire_read(an_wire *w, void *to, int64_t len) { // all of them
  char *p = to;
  while (len) {
#ifdef _WIN32
    if (w->tls) {
      if (!w->plain_len && !an_wire_unseal(w)) return false;
      int n = len < w->plain_len ? (int)len : w->plain_len;
      memcpy(p, w->plain, (size_t)n);
      w->plain += n, w->plain_len -= n, p += n, len -= n;
      continue;
    }
#else
    if (w->ssl) {
      an_wire_os.ERR_clear_error();
      int n = an_wire_os.SSL_read(w->ssl, p, len > 1 << 20 ? 1 << 20 : (int)len);
      if (n <= 0) return false;
      p += n, len -= n;
      continue;
    }
#endif
    if (w->in_at == w->in_len) {
      w->in_at = w->in_len = 0;
      if (!an_wire_more(w)) return false;
    }
    int n = len < w->in_len - w->in_at ? (int)len : w->in_len - w->in_at;
    memcpy(p, w->in + w->in_at, (size_t)n);
    w->in_at += n, p += n, len -= n;
  }
  return true;
}

// Nobody asked anything, so there should be nothing to read. When there is, the server has ended the connection,
// for example because it was not used for hours.
static bool an_wire_gone(const an_wire *w) { return an_wire_look(w->net, POLLIN, 0) != 0; }

static void an_wire_close(an_wire *w) {
#ifdef _WIN32
  if (w->has_context) an_wire_os.sspi->DeleteSecurityContext(&w->context);
  if (w->has_keys) an_wire_os.sspi->FreeCredentialsHandle(&w->keys);
#else
  if (w->ssl) an_wire_os.ERR_clear_error(), an_wire_os.SSL_shutdown(w->ssl), an_wire_os.SSL_free(w->ssl);
  if (w->settings) an_wire_os.SSL_CTX_free(w->settings);
#endif
  if (w->net != AN_WIRE_NONE) an_wire_shut(w->net);
  if (w->in) an_wipe(w->in, AN_WIRE_ROOM);
  free(w->in);
}

// ---------- SHA-1 and MD5 ----------
// Only for signing in: the older ways of MySQL and PostgreSQL ask for them. Never use them for anything else.

static uint32_t an_wire_turn(uint32_t n, int by) { return n << by | n >> (32 - by); }

// Fills up the last blocks, and gives each block to `step`.
static void an_wire_blocks(const void *data, size_t len, uint32_t *state, void (*step)(uint32_t *, const unsigned char *), bool high) {
  const unsigned char *p = data;
  size_t left = len;
  for (; left >= 64; left -= 64, p += 64) step(state, p);
  unsigned char last[128] = {0};
  if (left) memcpy(last, p, left);
  last[left] = 0x80;
  size_t size = left < 56 ? 64 : 128;
  for (int i = 0; i < 8; i++) last[size - 8 + (size_t)i] = (unsigned char)((uint64_t)len * 8 >> (high ? 56 - i * 8 : i * 8));
  step(state, last);
  if (size == 128) step(state, last + 64);
  an_wipe(last, sizeof last);
}

static void an_sha1_step(uint32_t *h, const unsigned char *p) {
  uint32_t w[80], a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
  for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[i * 4] << 24 | (uint32_t)p[i * 4 + 1] << 16 | (uint32_t)p[i * 4 + 2] << 8 | p[i * 4 + 3];
  for (int i = 16; i < 80; i++) w[i] = an_wire_turn(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
  for (int i = 0; i < 80; i++) {
    uint32_t f = i < 20 ? (b & c) | (~b & d) : i < 40 || i >= 60 ? b ^ c ^ d : (b & c) | (b & d) | (c & d);
    uint32_t t = an_wire_turn(a, 5) + f + e + w[i] + (i < 20 ? 0x5A827999u : i < 40 ? 0x6ED9EBA1u : i < 60 ? 0x8F1BBCDCu : 0xCA62C1D6u);
    e = d, d = c, c = an_wire_turn(b, 30), b = a, a = t;
  }
  h[0] += a, h[1] += b, h[2] += c, h[3] += d, h[4] += e;
}
static void an_wire_sha1(const void *data, size_t len, unsigned char out[20]) {
  uint32_t h[5] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0};
  an_wire_blocks(data, len, h, an_sha1_step, true);
  for (int i = 0; i < 20; i++) out[i] = (unsigned char)(h[i / 4] >> (24 - i % 4 * 8));
}

static void an_md5_step(uint32_t *h, const unsigned char *p) {
  static const unsigned char turns[4][4] = {{7, 12, 17, 22}, {5, 9, 14, 20}, {4, 11, 16, 23}, {6, 10, 15, 21}};
  uint32_t a = h[0], b = h[1], c = h[2], d = h[3];
  for (int i = 0; i < 64; i++) {
    uint32_t f = i < 16 ? (b & c) | (~b & d) : i < 32 ? (d & b) | (~d & c) : i < 48 ? b ^ c ^ d : c ^ (b | ~d);
    int g = (i < 16 ? i : i < 32 ? 5 * i + 1 : i < 48 ? 3 * i + 5 : 7 * i) % 16 * 4;
    uint32_t m = (uint32_t)p[g] | (uint32_t)p[g + 1] << 8 | (uint32_t)p[g + 2] << 16 | (uint32_t)p[g + 3] << 24;
    uint32_t t = a + f + m + (uint32_t)(int64_t)floor(fabs(sin(i + 1.0)) * 4294967296.0);
    a = d, d = c, c = b, b += an_wire_turn(t, turns[i / 16][i % 4]);
  }
  h[0] += a, h[1] += b, h[2] += c, h[3] += d;
}
static void an_wire_md5(const void *data, size_t len, char out[33]) { // as text
  uint32_t h[4] = {0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476};
  an_wire_blocks(data, len, h, an_md5_step, false);
  for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", (unsigned)(h[i / 4] >> (i % 4 * 8)) & 255);
}
