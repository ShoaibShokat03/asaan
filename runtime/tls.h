// TLS for the server of http.h: a certificate, and connections that others cannot read. A part of http.h.
//
// All that http.h needs is this small list, so another system can put its own library behind it (such as OpenSSL):
//
//   an_tls_load     reads the files of a certificate, or says what is wrong. Slow; may run on a worker
//   an_tls_look     has one of the files changed since then? May run on a worker
//   an_tls_keep, an_tls_leave   who uses these keys. The last one that leaves frees them
//   an_tls_new      a new connection, before anything was read or written
//   an_tls_greet    goes on with the greeting. Slow, so on a worker. AN_TLS_DONE, POLLIN or POLLOUT (wait for that and
//                   call again), or -1: it failed. Then the other side knows why already
//   an_tls_read     as an_net_read: bytes, 0 at the end, AN_NET_LATER, or -1
//   an_tls_write    as an_net_write. After AN_NET_LATER, call it again with the same bytes, or more after them
//   an_tls_has      something may be there to read, although the network is silent
//   an_tls_end      says goodbye, as well as it goes without waiting
//   an_tls_free
//   an_tls_two      was HTTP/2 chosen?
//   an_tls_make     writes a certificate for this computer only, for trying
//
// Only TLS 1.2 and 1.3. The code here is for Windows (Schannel); posix_tls.h is for Linux and macOS. It makes no cryptography of its own.
//
// The private key: Windows does the greeting in another process, and that one cannot use a key that is only in our
// memory. So the key goes into the key store of the user under a name of its own, Schannel opens it, and it is removed
// at once, a few milliseconds later. What stays is only in memory. The same goes for the certificates between ours
// and the known ones: Schannel sends them only when it finds them in the store of the user at that moment.
#ifndef AN_TLS_H
#define AN_TLS_H
#ifndef AN_TASK_H
#include "task.h"
#endif
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"

#define AN_TLS_PATH 600
#ifdef _WIN32
typedef wchar_t an_tls_letter;
#else
typedef char an_tls_letter;
#endif
typedef struct {
  an_tls_letter cert[AN_TLS_PATH], key[AN_TLS_PATH]; // key: can be empty when it is in the same file
  char password[200];                          // of a .pfx file, in UTF-8
  bool no_two;                                 // only HTTP/1.1
} an_tls_files;

enum { AN_TLS_DONE = 0 };

#ifdef _WIN32
#ifndef SECURITY_WIN32
#define SECURITY_WIN32
#endif
#include <wincrypt.h>
#include <security.h>
#include <schannel.h>
#include <ncrypt.h>

// Found when the first certificate is loaded, so that other programs do not need these libraries.
#define AN_TLS_CALLS(X) \
  X(crypt32, CryptStringToBinaryA) X(crypt32, CryptBinaryToStringA) X(crypt32, CertOpenStore) X(crypt32, CertCloseStore) \
  X(crypt32, CertAddEncodedCertificateToStore) X(crypt32, CertAddCertificateContextToStore) X(crypt32, CertDeleteCertificateFromStore) \
  X(crypt32, CertEnumCertificatesInStore) X(crypt32, CertDuplicateCertificateContext) X(crypt32, CertFreeCertificateContext) \
  X(crypt32, CertSetCertificateContextProperty) X(crypt32, CertGetCertificateContextProperty) X(crypt32, CertCompareCertificateName) \
  X(crypt32, CertComparePublicKeyInfo) X(crypt32, CertVerifyTimeValidity) X(crypt32, CryptExportPublicKeyInfo) X(crypt32, PFXImportCertStore) \
  X(crypt32, CryptEncodeObject) X(crypt32, CertCreateSelfSignCertificate) X(crypt32, CryptAcquireCertificatePrivateKey) \
  X(ncrypt, NCryptOpenStorageProvider) X(ncrypt, NCryptImportKey) X(ncrypt, NCryptExportKey) X(ncrypt, NCryptDeleteKey) X(ncrypt, NCryptFreeObject) \
  X(ncrypt, NCryptCreatePersistedKey) X(ncrypt, NCryptSetProperty) X(ncrypt, NCryptFinalizeKey) \
  X(ncrypt, NCryptEnumKeys) X(ncrypt, NCryptOpenKey) X(ncrypt, NCryptFreeBuffer)

static struct {
  bool ready;
  PSecurityFunctionTableW sspi;
#define AN_TLS_CALL(library, name) typeof(&name) name;
  AN_TLS_CALLS(AN_TLS_CALL)
#undef AN_TLS_CALL
} an_tls_os;

static bool an_tls_start(void) { // the first time not at the same time as another call
  if (an_tls_os.ready) return true;
  HMODULE crypt32 = LoadLibraryExW(L"crypt32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32), ncrypt = LoadLibraryExW(L"ncrypt.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  HMODULE secur32 = LoadLibraryExW(L"secur32.dll", NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
  if (!crypt32 || !ncrypt || !secur32) return false;
#define AN_TLS_CALL(library, name) if (!(an_tls_os.name = (typeof(&name))(void (*)(void))GetProcAddress(library, #name))) return false;
  AN_TLS_CALLS(AN_TLS_CALL)
#undef AN_TLS_CALL
  PSecurityFunctionTableW(WINAPI *table)(void) = (PSecurityFunctionTableW(WINAPI *)(void))(void (*)(void))GetProcAddress(secur32, "InitSecurityInterfaceW");
  an_tls_os.sspi = table ? table() : NULL;
  return an_tls_os.ready = an_tls_os.sspi != NULL;
}

// Like an_wipe, which is not in every program.
static void an_tls_wipe(void *p, size_t len) {
  if (p && len) memset(p, 0, len);
  __asm__ volatile("" : : "r"(p) : "memory");
}

typedef struct { uint64_t changed, size; } an_tls_state; // of a file

typedef struct an_tls_keys {
  volatile LONG users;
  CredHandle handle;
  bool has_handle, no_two;
  an_tls_files files;
  an_tls_state cert, key;
  char note[300]; // for the owner of the website, such as: the certificate has ended
} an_tls_keys;

// ---------- Files ----------

static an_tls_state an_tls_state_of(const wchar_t *path) {
  WIN32_FILE_ATTRIBUTE_DATA info;
  if (!*path || !GetFileAttributesExW(path, GetFileExInfoStandard, &info)) return (an_tls_state){0};
  return (an_tls_state){(uint64_t)info.ftLastWriteTime.dwHighDateTime << 32 | info.ftLastWriteTime.dwLowDateTime, (uint64_t)info.nFileSizeHigh << 32 | info.nFileSizeLow};
}

static bool an_tls_look(const an_tls_keys *k) {
  an_tls_state cert = an_tls_state_of(k->files.cert), key = an_tls_state_of(k->files.key);
  return memcmp(&cert, &k->cert, sizeof cert) || memcmp(&key, &k->key, sizeof key);
}

// The whole file with a 0 after it, or NULL.
static char *an_tls_read_file(const wchar_t *path, DWORD *len) {
  HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, 0, NULL);
  LARGE_INTEGER size;
  char *b = NULL;
  *len = 0;
  if (f == INVALID_HANDLE_VALUE) return NULL;
  if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < 1 << 20 && (b = malloc((size_t)size.QuadPart + 1))) {
    if (ReadFile(f, b, (DWORD)size.QuadPart, len, NULL) && *len == size.QuadPart) b[*len] = 0;
    else an_tls_wipe(b, (size_t)size.QuadPart), free(b), b = NULL;
  }
  CloseHandle(f);
  return b;
}

// The next -----BEGIN name----- block from *at, decoded. False when there is no other one. `der` is NULL when it
// is not correct, or when it has lines like "Proc-Type: 4,ENCRYPTED".
static bool an_tls_block(const char **at, char name[60], unsigned char **der, DWORD *len) {
  static const char begin[] = "-----BEGIN ", end[] = "-----END ";
  const char *from = strstr(*at, begin), *to = from ? strstr(from, end) : NULL;
  if (!to) return false;
  from += sizeof begin - 1;
  size_t n = strcspn(from, "-\r\n");
  snprintf(name, 60, "%.*s", (int)(n < 59 ? n : 59), from);
  *at = to + sizeof end - 1;
  from += n;
  while (*from == '-') from++;
  *der = NULL;
  *len = 0;
  if (from >= to || memchr(from, ':', (size_t)(to - from)) || !an_tls_os.CryptStringToBinaryA(from, (DWORD)(to - from), CRYPT_STRING_BASE64, NULL, len, NULL, NULL) || !(*der = malloc(*len + 1))) return true;
  if (!an_tls_os.CryptStringToBinaryA(from, (DWORD)(to - from), CRYPT_STRING_BASE64, *der, len, NULL, NULL)) an_tls_wipe(*der, *len), free(*der), *der = NULL;
  return true;
}

// ---------- Older ways to write a key ----------
// Windows reads PKCS #8. "RSA PRIVATE KEY" and "EC PRIVATE KEY" are what is inside that, so they only get a frame.

static size_t an_tls_der(unsigned char *to, unsigned char tag, const void *data, size_t len) { // `to` can be NULL, to count
  unsigned char head[4] = {tag, (unsigned char)len};
  size_t n = 2;
  if (len > 255) head[1] = 0x82, head[2] = (unsigned char)(len >> 8), head[3] = (unsigned char)len, n = 4;
  else if (len > 127) head[1] = 0x81, head[2] = (unsigned char)len, n = 3;
  if (to) memcpy(to, head, n), memmove(to + n, data, len);
  return n + len;
}

static bool an_tls_frame_key(unsigned char **der, DWORD *len, const unsigned char *kind, size_t kind_len) {
  if (*len > 60000) return false;
  unsigned char *b = malloc(*len + kind_len + 64), *all = malloc(*len + kind_len + 64);
  size_t n = 0;
  if (b && all) {
    memcpy(b, "\x02\x01\x00", 3), n = 3;
    n += an_tls_der(b + n, 0x30, kind, kind_len);
    n += an_tls_der(b + n, 0x04, *der, *len);
    size_t full = an_tls_der(all, 0x30, b, n);
    an_tls_wipe(b, n);
    an_tls_wipe(*der, *len);
    free(*der);
    *der = all;
    *len = (DWORD)full;
  } else free(all);
  free(b);
  return n;
}

// ---------- The key store ----------

typedef struct {
  const wchar_t *path;
  an_tls_keys *keys;
  HCERTSTORE store;
  PCCERT_CONTEXT cert;            // ours
  NCRYPT_PROV_HANDLE provider;
  NCRYPT_KEY_HANDLE key;          // in the store of the user, until an_tls_load_end
  HCERTSTORE user;                // where `between` is for a moment. Closing it earlier would keep them there
  PCCERT_CONTEXT between[8];
  int between_count;
  char *why;                      // 300 letters
} an_tls_loading;

static bool an_tls_no(an_tls_loading *l, const char *format, ...) __attribute__((format(gnu_printf, 2, 3)));
static bool an_tls_no(an_tls_loading *l, const char *format, ...) {
  va_list args;
  va_start(args, format);
  __mingw_vsnprintf(l->why, 300, format, args);
  va_end(args);
  return false;
}

// The last part of a path, for messages.
static const char *an_tls_name(const wchar_t *path, char out[200]) {
  const wchar_t *name = path;
  for (const wchar_t *c = path; *c; c++) if (*c == L'\\' || *c == L'/') name = c + 1;
  if (!WideCharToMultiByte(CP_UTF8, 0, name, -1, out, 200, NULL, NULL)) strcpy(out, "the file");
  return out;
}

static bool an_tls_same_key(PCCERT_CONTEXT cert, NCRYPT_KEY_HANDLE key) {
  DWORD len = 0;
  if (!an_tls_os.CryptExportPublicKeyInfo(key, CERT_NCRYPT_KEY_SPEC, X509_ASN_ENCODING, NULL, &len)) return false;
  CERT_PUBLIC_KEY_INFO *info = malloc(len);
  bool same = info && an_tls_os.CryptExportPublicKeyInfo(key, CERT_NCRYPT_KEY_SPEC, X509_ASN_ENCODING, info, &len) &&
              an_tls_os.CertComparePublicKeyInfo(X509_ASN_ENCODING, &cert->pCertInfo->SubjectPublicKeyInfo, info);
  free(info);
  return same;
}

// Removes keys of programs that were ended in the few milliseconds in which their key was in the store.
static void an_tls_sweep(NCRYPT_PROV_HANDLE provider) {
  static volatile LONG done;
  NCryptKeyName *k;
  void *state = NULL;
  if (InterlockedExchange(&done, 1)) return;
  while (!an_tls_os.NCryptEnumKeys(provider, NULL, &k, &state, NCRYPT_SILENT_FLAG)) {
    NCRYPT_KEY_HANDLE key;
    unsigned long id = !wcsncmp(k->pszName, L"asaan-https-", 12) ? wcstoul(k->pszName + 12, NULL, 10) : 0;
    HANDLE program = id ? OpenProcess(SYNCHRONIZE, FALSE, id) : NULL;
    bool runs = program && WaitForSingleObject(program, 0) == WAIT_TIMEOUT;
    if (program) CloseHandle(program);
    if (id && !runs && !an_tls_os.NCryptOpenKey(provider, &key, k->pszName, 0, NCRYPT_SILENT_FLAG) && an_tls_os.NCryptDeleteKey(key, NCRYPT_SILENT_FLAG)) an_tls_os.NCryptFreeObject(key);
    an_tls_os.NCryptFreeBuffer(k);
  }
  if (state) an_tls_os.NCryptFreeBuffer(state);
}

static bool an_tls_import(an_tls_loading *l, unsigned char *der, DWORD len) {
  static volatile LONG count;
  wchar_t name[60];
  _snwprintf(name, 60, L"asaan-https-%lu-%lu", GetCurrentProcessId(), InterlockedIncrement(&count));
  NCryptBuffer named = {(ULONG)(wcslen(name) + 1) * sizeof *name, NCRYPTBUFFER_PKCS_KEY_NAME, name};
  NCryptBufferDesc list = {NCRYPTBUFFER_VERSION, 1, &named};
  // A program that starts with the computer can have no store of a user. Then the one of the computer can work.
  static const DWORD places[] = {0, NCRYPT_MACHINE_KEY_FLAG};
  for (int i = 0; i < 2; i++) {
    if (an_tls_os.NCryptImportKey(l->provider, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, &list, &l->key, der, len, NCRYPT_OVERWRITE_KEY_FLAG | NCRYPT_SILENT_FLAG | places[i])) { l->key = 0; continue; }
    PCCERT_CONTEXT c = NULL;
    while ((c = an_tls_os.CertEnumCertificatesInStore(l->store, c))) if (an_tls_same_key(c, l->key)) break;
    if (!c) return an_tls_no(l, "The private key does not belong to the certificate");
    l->cert = c;
    CRYPT_KEY_PROV_INFO info = {.pwszContainerName = name, .pwszProvName = (wchar_t *)MS_KEY_STORAGE_PROVIDER, .dwFlags = i ? CRYPT_MACHINE_KEYSET : 0};
    return an_tls_os.CertSetCertificateContextProperty(c, CERT_KEY_PROV_INFO_PROP_ID, 0, &info) || an_tls_no(l, "Windows did not take the private key");
  }
  return an_tls_no(l, "Windows cannot use this private key. Use an RSA key, or an EC key such as P-256");
}

static bool an_tls_load_key(an_tls_loading *l, const char *text, bool only) {
  static const unsigned char rsa[] = {0x06, 0x09, 0x2A, 0x86, 0x48, 0x86, 0xF7, 0x0D, 0x01, 0x01, 0x01, 0x05, 0x00}, ec[] = {0x06, 0x07, 0x2A, 0x86, 0x48, 0xCE, 0x3D, 0x02, 0x01};
  char name[60], file[200];
  unsigned char *der;
  DWORD len;
  bool ok = false, found = false;
  an_tls_name(l->path, file);
  while (!found && an_tls_block(&text, name, &der, &len)) {
    size_t n = strlen(name);
    found = n >= 11 && !strcmp(name + n - 11, "PRIVATE KEY");
    if (!found) ok = false;
    else if (!strcmp(name, "ENCRYPTED PRIVATE KEY") || !der) ok = an_tls_no(l, !der ? "The private key in %s is not correct, or it has a password. Use a key without a password" : "The private key in %s has a password. Use a key without a password", file);
    else if (!strcmp(name, "RSA PRIVATE KEY")) ok = an_tls_frame_key(&der, &len, rsa, sizeof rsa) && an_tls_import(l, der, len);
    else if (!strcmp(name, "EC PRIVATE KEY")) {
      // The curve: the one of the certificate.
      const CRYPT_ALGORITHM_IDENTIFIER *a = &an_tls_os.CertEnumCertificatesInStore(l->store, NULL)->pCertInfo->SubjectPublicKeyInfo.Algorithm;
      unsigned char kind[64];
      ok = a->Parameters.cbData < 40 || an_tls_no(l, "The private key does not belong to the certificate");
      if (ok) memcpy(kind, ec, sizeof ec), memcpy(kind + sizeof ec, a->Parameters.pbData, a->Parameters.cbData);
      ok = ok && an_tls_frame_key(&der, &len, kind, sizeof ec + a->Parameters.cbData) && an_tls_import(l, der, len);
    } else ok = an_tls_import(l, der, len);
    if (der) an_tls_wipe(der, len), free(der);
  }
  if (!found && only) return an_tls_no(l, "There is no private key in %s. It must have a line with BEGIN PRIVATE KEY", file);
  if (!found) return an_tls_no(l, "The private key is missing. Set HTTPS_KEY to its file");
  if (!ok && !*l->why) an_tls_no(l, "The private key in %s is not correct", file);
  return ok;
}

static bool an_tls_load_pem(an_tls_loading *l, const char *text) {
  char name[60], file[200];
  const char *at = text;
  unsigned char *der;
  DWORD len, key_len;
  int count = 0;
  l->store = an_tls_os.CertOpenStore(CERT_STORE_PROV_MEMORY, 0, 0, 0, NULL);
  if (!l->store) return an_tls_no(l, "There is not enough memory");
  while (an_tls_block(&at, name, &der, &len)) {
    bool ours = !strcmp(name, "CERTIFICATE") || !strcmp(name, "X509 CERTIFICATE"), ok = !ours || (der && ++count < 100 && an_tls_os.CertAddEncodedCertificateToStore(l->store, X509_ASN_ENCODING, der, len, CERT_STORE_ADD_ALWAYS, NULL));
    if (der) an_tls_wipe(der, len), free(der); // it can also be a key
    if (!ok) return an_tls_no(l, "A certificate in %s is not correct", an_tls_name(l->path, file));
  }
  if (!count) return an_tls_no(l, "There is no certificate in %s. It must have a line with BEGIN CERTIFICATE", an_tls_name(l->path, file));
  if (!*l->keys->files.key) return an_tls_load_key(l, text, false);
  l->path = l->keys->files.key;
  char *key = an_tls_read_file(l->path, &key_len);
  if (!key) return an_tls_no(l, "The file %s cannot be read", an_tls_name(l->path, file));
  bool ok = an_tls_load_key(l, key, true);
  an_tls_wipe(key, key_len);
  free(key);
  return ok;
}

static bool an_tls_load_pfx(an_tls_loading *l, char *data, DWORD len) {
  wchar_t password[200];
  char file[200];
  if (!MultiByteToWideChar(CP_UTF8, 0, l->keys->files.password, -1, password, 200)) return an_tls_no(l, "HTTPS_PASSWORD is too long");
  CRYPT_DATA_BLOB blob = {len, (BYTE *)data};
  l->store = an_tls_os.PFXImportCertStore(&blob, password, PKCS12_ALWAYS_CNG_KSP | CRYPT_USER_KEYSET);
  DWORD code = GetLastError();
  an_tls_wipe(password, sizeof password);
  if (!l->store) return an_tls_no(l, code == ERROR_INVALID_PASSWORD ? "The password of %s is wrong. Set HTTPS_PASSWORD" : "The file %s is not a correct .pfx file, or its password is wrong", an_tls_name(l->path, file));
  for (PCCERT_CONTEXT c = NULL; (c = an_tls_os.CertEnumCertificatesInStore(l->store, c));) {
    NCRYPT_KEY_HANDLE key;
    DWORD kind;
    BOOL ours;
    if (!an_tls_os.CryptAcquireCertificatePrivateKey(c, CRYPT_ACQUIRE_ONLY_NCRYPT_KEY_FLAG | CRYPT_ACQUIRE_SILENT_FLAG, NULL, &key, &kind, &ours)) continue;
    if (l->cert) { an_tls_os.NCryptDeleteKey(key, NCRYPT_SILENT_FLAG); continue; } // only one is used
    l->key = key;
    l->cert = an_tls_os.CertDuplicateCertificateContext(c);
  }
  return l->cert ? true : an_tls_no(l, "There is no certificate with a private key in %s", an_tls_name(l->path, file));
}

// ---------- Loading ----------

static bool an_tls_same(PCCERT_CONTEXT a, PCCERT_CONTEXT b) { return a->cbCertEncoded == b->cbCertEncoded && !memcmp(a->pbCertEncoded, b->pbCertEncoded, a->cbCertEncoded); }
static bool an_tls_is_top(PCCERT_CONTEXT c) { return an_tls_os.CertCompareCertificateName(X509_ASN_ENCODING, &c->pCertInfo->Issuer, &c->pCertInfo->Subject); }
static bool an_tls_signed_ours(const an_tls_loading *l, PCCERT_CONTEXT c) { return an_tls_os.CertCompareCertificateName(X509_ASN_ENCODING, &l->cert->pCertInfo->Issuer, &c->pCertInfo->Subject); }

// The certificates between ours and the known ones go into the store of the user, see above.
static void an_tls_put_between(an_tls_loading *l) {
  l->user = an_tls_os.CertOpenStore(CERT_STORE_PROV_SYSTEM_W, 0, 0, CERT_SYSTEM_STORE_CURRENT_USER, L"CA");
  if (!l->user) return;
  // The one that has signed ours comes last: when Windows knows that one, it knows them all.
  for (int last = 0; last < 2; last++) for (PCCERT_CONTEXT c = NULL; (c = an_tls_os.CertEnumCertificatesInStore(l->store, c));) {
    PCCERT_CONTEXT added;
    if (an_tls_signed_ours(l, c) != last || an_tls_is_top(c) || an_tls_same(c, l->cert) || l->between_count == 8) continue;
    // Not when it is there already: then it is not ours to remove.
    if (an_tls_os.CertAddCertificateContextToStore(l->user, c, CERT_STORE_ADD_NEW, &added)) l->between[l->between_count++] = added;
  }
}

typedef struct { DWORD version, format, count; PCCERT_CONTEXT *certs; HCERTSTORE roots; DWORD mapper_count; void *mappers; DWORD life, flags, limit_count; void *limits; } an_tls_wish;  // SCH_CREDENTIALS
typedef struct { DWORD protocol_count; void *protocols; DWORD off, crypto_count; void *crypto; DWORD flags; } an_tls_limits;                                            // TLS_PARAMETERS

// Windows notices a little later that the store has changed, and then sends too few certificates, or older ones with
// the same name. So a visitor in this program itself says hello, and looks at the answer. TLS 1.2 shows it openly.
// False only when the one that has signed ours is in the file, but not in the answer.
static bool an_tls_sends_between(an_tls_loading *l) {
  SCHANNEL_CRED visitor = {.dwVersion = SCHANNEL_CRED_VERSION, .grbitEnabledProtocols = SP_PROT_TLS1_2_CLIENT, .dwFlags = SCH_CRED_NO_DEFAULT_CREDS | SCH_CRED_MANUAL_CRED_VALIDATION};
  CredHandle hands;
  CtxtHandle asks, answers;
  SecBuffer hello = {0, SECBUFFER_TOKEN, NULL}, in[2] = {{0, SECBUFFER_TOKEN, NULL}, {0, SECBUFFER_EMPTY, NULL}}, reply = {0, SECBUFFER_TOKEN, NULL};
  SecBufferDesc hellos = {SECBUFFER_VERSION, 1, &hello}, ins = {SECBUFFER_VERSION, 2, in}, replies = {SECBUFFER_VERSION, 1, &reply};
  ULONG got;
  bool needed = false, there = false;
  PSecurityFunctionTableW s = an_tls_os.sspi;
  if (s->AcquireCredentialsHandleW(NULL, (wchar_t *)UNISP_NAME_W, SECPKG_CRED_OUTBOUND, NULL, &visitor, NULL, NULL, &hands, NULL) != SEC_E_OK) return true;
  if (s->InitializeSecurityContextW(&hands, NULL, (wchar_t *)L"localhost", ISC_REQ_ALLOCATE_MEMORY | ISC_REQ_STREAM | ISC_REQ_CONFIDENTIALITY, 0, 0, NULL, 0, &asks, &hellos, &got, NULL) == SEC_I_CONTINUE_NEEDED) {
    in[0] = hello;
    if (s->AcceptSecurityContext(&l->keys->handle, NULL, &ins, ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY, 0, &answers, &replies, &got, NULL) == SEC_I_CONTINUE_NEEDED) {
      for (PCCERT_CONTEXT c = NULL; (c = an_tls_os.CertEnumCertificatesInStore(l->store, c));) {
        if (!an_tls_signed_ours(l, c) || an_tls_is_top(c)) continue; // everybody has the top one already
        needed = true;
        for (ULONG i = 0; !there && i + c->cbCertEncoded <= reply.cbBuffer; i++) there = !memcmp((char *)reply.pvBuffer + i, c->pbCertEncoded, c->cbCertEncoded);
      }
      s->DeleteSecurityContext(&answers);
    }
    if (reply.pvBuffer) s->FreeContextBuffer(reply.pvBuffer);
    s->DeleteSecurityContext(&asks);
  }
  if (hello.pvBuffer) s->FreeContextBuffer(hello.pvBuffer);
  s->FreeCredentialsHandle(&hands);
  return there || !needed;
}

static bool an_tls_open(an_tls_loading *l) {
  an_tls_limits limits = {.off = ~(DWORD)(SP_PROT_TLS1_2_SERVER | SP_PROT_TLS1_3_SERVER)};
  const DWORD flags = SCH_USE_STRONG_CRYPTO | SCH_CRED_NO_SYSTEM_MAPPER;
  an_tls_wish wish = {.version = SCH_CREDENTIALS_VERSION, .count = 1, .certs = &l->cert, .flags = flags, .limit_count = 1, .limits = &limits};
  SCHANNEL_CRED old = {.dwVersion = SCHANNEL_CRED_VERSION, .cCreds = 1, .paCred = &l->cert, .grbitEnabledProtocols = SP_PROT_TLS1_2_SERVER, .dwFlags = flags};
  an_tls_put_between(l);
  // Windows before 2018 does not know the new way.
  for (int k = 0; k < 40; k++) { // up to 2 seconds
    for (int i = 0; i < 2 && !l->keys->has_handle; i++)
      l->keys->has_handle = an_tls_os.sspi->AcquireCredentialsHandleW(NULL, (wchar_t *)UNISP_NAME_W, SECPKG_CRED_INBOUND, NULL, i ? (void *)&old : (void *)&wish, NULL, NULL, &l->keys->handle, NULL) == SEC_E_OK;
    if (!l->keys->has_handle) return an_tls_no(l, "Windows cannot use this certificate for a server");
    if (an_tls_sends_between(l)) return true;
    if (k == 39) break;
    an_tls_os.sspi->FreeCredentialsHandle(&l->keys->handle);
    l->keys->has_handle = false;
    Sleep(50);
  }
  strcpy(l->keys->note, "Windows does not send all certificates of the file to visitors, so some of them may not trust the website");
  return true;
}

static void an_tls_load_end(an_tls_loading *l) {
  for (int i = 0; i < l->between_count; i++) an_tls_os.CertDeleteCertificateFromStore(l->between[i]);
  if (l->user) an_tls_os.CertCloseStore(l->user, 0);
  if (l->key && an_tls_os.NCryptDeleteKey(l->key, NCRYPT_SILENT_FLAG)) an_tls_os.NCryptFreeObject(l->key);
  if (l->provider) an_tls_os.NCryptFreeObject(l->provider);
  if (l->cert) an_tls_os.CertFreeCertificateContext(l->cert);
  if (l->store) an_tls_os.CertCloseStore(l->store, 0);
}

static void an_tls_keep(an_tls_keys *k) { InterlockedIncrement(&k->users); }

static void an_tls_leave(an_tls_keys *k) {
  if (!k || InterlockedDecrement(&k->users)) return;
  if (k->has_handle) an_tls_os.sspi->FreeCredentialsHandle(&k->handle);
  an_tls_wipe(k, sizeof *k); // the password
  free(k);
}

// NULL, and the reason in `why`. It never has a part of the key in it.
static an_tls_keys *an_tls_load(const an_tls_files *files, char why[300]) {
  an_tls_loading l = {.path = files->cert, .why = why};
  char file[200];
  *why = 0;
  if (!an_tls_start()) return snprintf(why, 300, "This Windows has no TLS for servers"), NULL;
  an_tls_keys *k = l.keys = calloc(1, sizeof *k);
  if (!k) return snprintf(why, 300, "There is not enough memory"), NULL;
  k->users = 1;
  k->files = *files;
  k->no_two = files->no_two;
  k->cert = an_tls_state_of(files->cert); // before reading, so that a later change is always seen
  k->key = an_tls_state_of(files->key);
  DWORD len;
  char *text = an_tls_read_file(files->cert, &len);
  bool ok = text || an_tls_no(&l, "The file %s cannot be read", an_tls_name(files->cert, file));
  ok = ok && (!an_tls_os.NCryptOpenStorageProvider(&l.provider, MS_KEY_STORAGE_PROVIDER, 0) || an_tls_no(&l, "Windows gives no place for the private key"));
  if (ok) an_tls_sweep(l.provider);
  ok = ok && ((unsigned char)*text == 0x30 ? an_tls_load_pfx(&l, text, len) : an_tls_load_pem(&l, text));
  ok = ok && an_tls_open(&l);
  int time = ok ? (int)an_tls_os.CertVerifyTimeValidity(NULL, l.cert->pCertInfo) : 0;
  if (time) snprintf(k->note, sizeof k->note, time > 0 ? "The certificate in %s has ended. Browsers will refuse the website" : "The certificate in %s is not valid yet. Is the clock of this computer right?", an_tls_name(files->cert, file));
  if (text) an_tls_wipe(text, len), free(text);
  an_tls_load_end(&l);
  if (ok) return k;
  an_tls_leave(k);
  return NULL;
}

// ---------- One connection ----------

#define AN_TLS_RECORD (16384 + 512) // the longest piece, with what is around it
#define AN_TLS_AT_ONCE 4            // pieces that are sent together

typedef struct an_tls {
  an_net net;
  an_tls_keys *keys;
  bool has_state, two, three, ended, failed; // three: TLS 1.3
  bool partly;      // what is in `in` is not a whole piece yet
  CtxtHandle state;
  SecPkgContext_StreamSizes sizes;
  SecBuffer token;  // of the greeting, from Windows
  int token_at;
  SECURITY_STATUS status;
  char *out;        // made ready, but not sent yet. Belongs to no visit
  int64_t out_at, out_len, out_room, out_plain; // out_plain: so many bytes of the caller are in it
  char *plain;      // readable, inside `in`
  int plain_len, in_at, in_len;
  char in[AN_TLS_RECORD];
} an_tls;

static an_tls *an_tls_new(an_tls_keys *keys, an_net net) {
  an_tls *t = an_shared_realloc(NULL, sizeof *t);
  if (!t) return NULL;
  memset(t, 0, offsetof(an_tls, in));
  t->net = net;
  t->keys = keys;
  an_tls_keep(keys);
  return t;
}

static void an_tls_free(an_tls *t) {
  if (!t) return;
  if (t->token.pvBuffer) an_tls_os.sspi->FreeContextBuffer(t->token.pvBuffer);
  if (t->has_state) an_tls_os.sspi->DeleteSecurityContext(&t->state);
  an_tls_leave(t->keys);
  free(t->out);
  an_tls_wipe(t, sizeof *t);
  free(t);
}

static bool an_tls_two(const an_tls *t) { return t->two; }

#define AN_TLS_FLAGS (ASC_REQ_ALLOCATE_MEMORY | ASC_REQ_STREAM | ASC_REQ_CONFIDENTIALITY | ASC_REQ_EXTENDED_ERROR | ASC_REQ_REPLAY_DETECT | ASC_REQ_SEQUENCE_DETECT)

// Gives what has come to Windows. The answer is in `token`. What is not used stays at the start of `in`.
static void an_tls_step(an_tls *t) {
  struct __attribute__((packed)) { ULONG size, kind; USHORT len; char names[12]; } wish = {.kind = SecApplicationProtocolNegotiationExt_ALPN};
  const char *names = t->keys->no_two ? "\x08http/1.1" : "\x02h2\x08http/1.1";
  wish.len = (USHORT)strlen(names);
  wish.size = sizeof wish.kind + sizeof wish.len + wish.len;
  memcpy(wish.names, names, wish.len);
  SecBuffer in[3] = {{(ULONG)(t->in_len - t->in_at), SECBUFFER_TOKEN, t->in + t->in_at}, {0, SECBUFFER_EMPTY, NULL}, {sizeof wish.size + wish.size, SECBUFFER_APPLICATION_PROTOCOLS, &wish}};
  SecBuffer out[2] = {{0, SECBUFFER_TOKEN, NULL}, {0, SECBUFFER_ALERT, NULL}};
  SecBufferDesc ins = {SECBUFFER_VERSION, t->has_state ? 2 : 3, in}, outs = {SECBUFFER_VERSION, 2, out};
  ULONG got = 0;
  t->status = an_tls_os.sspi->AcceptSecurityContext(&t->keys->handle, t->has_state ? &t->state : NULL, &ins, AN_TLS_FLAGS, 0, &t->state, &outs, &got, NULL);
  t->partly = t->status == SEC_E_INCOMPLETE_MESSAGE;
  if (t->partly) return;
  if (t->status == SEC_E_OK || t->status == SEC_I_CONTINUE_NEEDED) t->has_state = true;
  if (out[1].pvBuffer) {
    if (out[0].pvBuffer) an_tls_os.sspi->FreeContextBuffer(out[1].pvBuffer);
    else out[0] = out[1];
  }
  t->token = out[0];
  t->token_at = 0;
  int extra = in[1].BufferType == SECBUFFER_EXTRA ? (int)in[1].cbBuffer : 0;
  t->in_at = t->in_len - extra;
  if (t->status == SEC_E_OK && !(got & ASC_RET_CONFIDENTIALITY)) t->status = SEC_E_UNSUPPORTED_FUNCTION;
}

// 1: more came. AN_NET_LATER, 0 or -1: as an_net_read.
static int an_tls_more(an_tls *t) {
  if (t->in_at) {
    memmove(t->in, t->in + t->in_at, (size_t)(t->in_len - t->in_at));
    t->in_len -= t->in_at;
    t->in_at = 0;
  }
  if (t->in_len == AN_TLS_RECORD) return -1; // no piece is that long
  int n = an_net_read(t->net, t->in + t->in_len, AN_TLS_RECORD - t->in_len);
  if (n <= 0) return n;
  t->in_len += n;
  t->partly = false;
  return 1;
}

static int an_tls_greet(an_tls *t) {
  for (;;) {
    while (t->token.pvBuffer) {
      int left = (int)t->token.cbBuffer - t->token_at, n = left ? an_net_write(t->net, (char *)t->token.pvBuffer + t->token_at, left) : 0;
      if (n == AN_NET_LATER) return POLLOUT;
      if (n < 0) return -1;
      t->token_at += n;
      if (n < left) continue;
      an_tls_os.sspi->FreeContextBuffer(t->token.pvBuffer);
      t->token = (SecBuffer){0};
    }
    if (t->failed) return -1;
    if (t->has_state && t->status == SEC_E_OK) break;
    if (t->in_len == t->in_at || t->partly) {
      int n = an_tls_more(t);
      if (n == AN_NET_LATER) return POLLIN;
      if (n <= 0) return -1;
    }
    if (!t->has_state && t->in[t->in_at] != 0x16) { // not TLS
      static const char no[] = "This website uses https. Write https:// in the address\n";
      char b[300], c = (char)(t->in[t->in_at] | 32);
      int n = snprintf(b, sizeof b, "HTTP/1.1 400 Bad Request\r\nContent-Type: text/plain; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", (int)sizeof no - 1, no);
      if (c >= 'a' && c <= 'z') an_net_write(t->net, b, n), an_net_end(t->net);
      return -1;
    }
    an_tls_step(t);
    t->failed = !t->partly && t->status != SEC_E_OK && t->status != SEC_I_CONTINUE_NEEDED;
  }
  SecPkgContext_ApplicationProtocol chosen = {0};
  SecPkgContext_ConnectionInfo info = {0};
  if (an_tls_os.sspi->QueryContextAttributesW(&t->state, SECPKG_ATTR_STREAM_SIZES, &t->sizes) || an_tls_os.sspi->QueryContextAttributesW(&t->state, SECPKG_ATTR_CONNECTION_INFO, &info)) return -1;
  if (!(info.dwProtocol & (SP_PROT_TLS1_2_SERVER | SP_PROT_TLS1_3_SERVER))) return -1;
  t->three = info.dwProtocol & SP_PROT_TLS1_3_SERVER;
  if (!an_tls_os.sspi->QueryContextAttributesW(&t->state, SECPKG_ATTR_APPLICATION_PROTOCOL, &chosen))
    t->two = chosen.ProtoNegoStatus == SecApplicationProtocolNegotiationStatus_Success && chosen.ProtocolIdSize == 2 && !memcmp(chosen.ProtocolId, "h2", 2);
  return AN_TLS_DONE;
}

// ---------- Sending ----------

static bool an_tls_out_room(an_tls *t, int64_t more) {
  if (t->out_len + more <= t->out_room) return true;
  char *b = an_shared_realloc(t->out, (size_t)(t->out_len + more));
  if (!b) return false;
  t->out = b;
  t->out_room = t->out_len + more;
  return true;
}

// 1 when nothing waits any more, AN_NET_LATER, or -1.
static int an_tls_flush(an_tls *t) {
  while (t->out_at < t->out_len) {
    int n = an_net_write(t->net, t->out + t->out_at, t->out_len - t->out_at);
    if (n < 0) return n;
    t->out_at += n;
  }
  t->out_at = t->out_len = 0;
  if (t->out_room > AN_TLS_RECORD) free(t->out), t->out = NULL, t->out_room = 0;
  return 1;
}

// Makes the next piece ready.
static bool an_tls_seal(an_tls *t, const char *data, ULONG len) {
  const SecPkgContext_StreamSizes *z = &t->sizes;
  if (!an_tls_out_room(t, (int64_t)z->cbHeader + len + z->cbTrailer)) return false;
  char *b = t->out + t->out_len;
  memcpy(b + z->cbHeader, data, len);
  SecBuffer parts[4] = {{z->cbHeader, SECBUFFER_STREAM_HEADER, b}, {len, SECBUFFER_DATA, b + z->cbHeader}, {z->cbTrailer, SECBUFFER_STREAM_TRAILER, b + z->cbHeader + len}, {0, SECBUFFER_EMPTY, NULL}};
  SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
  if (an_tls_os.sspi->EncryptMessage(&t->state, 0, &all, 0) != SEC_E_OK) return false;
  t->out_len += (int64_t)parts[0].cbBuffer + parts[1].cbBuffer + parts[2].cbBuffer;
  t->out_plain += len;
  return true;
}

static int an_tls_write(an_tls *t, const char *from, int64_t len) {
  if (t->failed) return -1;
  if (!t->out_plain) {
    int n = an_tls_flush(t); // an answer to the other side, see an_tls_again
    if (n < 0) return n;
    int64_t most = t->sizes.cbMaximumMessage < 16384 ? t->sizes.cbMaximumMessage : 16384, want = len < most * AN_TLS_AT_ONCE ? len : most * AN_TLS_AT_ONCE;
    if (want > most && !an_tls_out_room(t, want + AN_TLS_AT_ONCE * (int64_t)(t->sizes.cbHeader + t->sizes.cbTrailer))) return -1;
    while (t->out_plain < want) {
      int64_t left = want - t->out_plain;
      if (!an_tls_seal(t, from + t->out_plain, (ULONG)(left < most ? left : most))) return t->failed = true, -1;
    }
  }
  int n = an_tls_flush(t);
  if (n < 0) return n;
  n = (int)t->out_plain;
  t->out_plain = 0;
  return n;
}

static bool an_tls_put_token(an_tls *t) {
  bool ok = !t->token.cbBuffer || an_tls_out_room(t, t->token.cbBuffer);
  if (ok && t->token.cbBuffer) memcpy(t->out + t->out_len, t->token.pvBuffer, t->token.cbBuffer), t->out_len += t->token.cbBuffer;
  if (t->token.pvBuffer) an_tls_os.sspi->FreeContextBuffer(t->token.pvBuffer);
  t->token = (SecBuffer){0};
  return ok;
}

static void an_tls_end(an_tls *t) {
  DWORD what = SCHANNEL_SHUTDOWN;
  SecBuffer in = {sizeof what, SECBUFFER_TOKEN, &what}, out = {0, SECBUFFER_TOKEN, NULL};
  SecBufferDesc ins = {SECBUFFER_VERSION, 1, &in}, outs = {SECBUFFER_VERSION, 1, &out};
  ULONG got;
  if (!t->has_state || t->failed || t->status != SEC_E_OK || an_tls_os.sspi->ApplyControlToken(&t->state, &ins)) return;
  an_tls_os.sspi->AcceptSecurityContext(&t->keys->handle, &t->state, NULL, AN_TLS_FLAGS, 0, &t->state, &outs, &got, NULL);
  t->token = out;
  if (an_tls_put_token(t)) an_tls_flush(t);
  t->failed = true; // nothing can be sent after this
}

// ---------- Receiving ----------

// TLS 1.3 can send news about the keys at any time. In TLS 1.2 this asks for a new greeting, which is refused:
// it is only good for attacks.
static bool an_tls_again(an_tls *t) {
  if (!t->three) return false;
  an_tls_step(t);
  if (t->status != SEC_E_OK && t->status != SEC_I_CONTINUE_NEEDED && !t->partly) return false;
  t->status = SEC_E_OK;
  return an_tls_put_token(t) && (t->out_plain || an_tls_flush(t) != -1);
}

static int an_tls_read(an_tls *t, char *to, int len) {
  for (;;) {
    if (t->plain_len) {
      int n = t->plain_len < len ? t->plain_len : len;
      memcpy(to, t->plain, (size_t)n);
      t->plain += n;
      t->plain_len -= n;
      return n;
    }
    if (t->ended) return 0;
    if (t->in_at == t->in_len || t->partly) {
      int n = an_tls_more(t);
      if (n <= 0) return n;
    }
    SecBuffer parts[4] = {{(ULONG)(t->in_len - t->in_at), SECBUFFER_DATA, t->in + t->in_at}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}, {0, SECBUFFER_EMPTY, NULL}};
    SecBufferDesc all = {SECBUFFER_VERSION, 4, parts};
    SECURITY_STATUS s = an_tls_os.sspi->DecryptMessage(&t->state, &all, 0, NULL);
    t->partly = s == SEC_E_INCOMPLETE_MESSAGE;
    if (t->partly) continue;
    if (s != SEC_E_OK && s != SEC_I_CONTEXT_EXPIRED && s != SEC_I_RENEGOTIATE) return -1;
    int extra = 0;
    for (int i = 0; i < 4; i++) {
      if (i && parts[i].BufferType == SECBUFFER_DATA && s == SEC_E_OK) t->plain = parts[i].pvBuffer, t->plain_len = (int)parts[i].cbBuffer;
      if (parts[i].BufferType == SECBUFFER_EXTRA) extra = (int)parts[i].cbBuffer;
    }
    t->in_at = t->in_len - extra;
    if (s == SEC_I_CONTEXT_EXPIRED) t->ended = true;
    if (s == SEC_I_RENEGOTIATE && !an_tls_again(t)) return -1;
  }
}

static bool an_tls_has(const an_tls *t) { return t->plain_len || t->ended || (t->in_at < t->in_len && !t->partly); }

// ---------- A certificate for trying ----------

static bool an_tls_save(const wchar_t *path, const char *kind, const void *data, DWORD len) {
  DWORD size = 0, done = 0;
  char *b = NULL;
  if (!an_tls_os.CryptBinaryToStringA(data, len, CRYPT_STRING_BASE64, NULL, &size) || !(b = malloc(size + 200))) return false;
  int at = snprintf(b, 100, "-----BEGIN %s-----\r\n", kind);
  bool ok = an_tls_os.CryptBinaryToStringA(data, len, CRYPT_STRING_BASE64, b + at, &size);
  at += (int)size;
  at += snprintf(b + at, 90, "-----END %s-----\r\n", kind);
  HANDLE f = ok ? CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL) : INVALID_HANDLE_VALUE;
  ok = f != INVALID_HANDLE_VALUE && WriteFile(f, b, (DWORD)at, &done, NULL) && done == (DWORD)at;
  if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
  an_tls_wipe(b, size);
  free(b);
  return ok;
}

// Writes a certificate for localhost and its key, in two files. Nobody trusts it, so the browser asks first.
static bool an_tls_make(const wchar_t *cert_path, const wchar_t *key_path) {
  NCRYPT_PROV_HANDLE provider = 0;
  NCRYPT_KEY_HANDLE key = 0;
  wchar_t name[60];
  DWORD policy = NCRYPT_ALLOW_EXPORT_FLAG | NCRYPT_ALLOW_PLAINTEXT_EXPORT_FLAG, len = 0;
  unsigned char *der = NULL, names[200], subject[100];
  BYTE four[4] = {127, 0, 0, 1}, six[16] = {[15] = 1};
  if (!an_tls_start()) return false;
  CERT_ALT_NAME_ENTRY list[] = {{.dwAltNameChoice = CERT_ALT_NAME_DNS_NAME, .pwszDNSName = L"localhost"}, {.dwAltNameChoice = CERT_ALT_NAME_IP_ADDRESS, .IPAddress = {4, four}}, {.dwAltNameChoice = CERT_ALT_NAME_IP_ADDRESS, .IPAddress = {16, six}}};
  CERT_ALT_NAME_INFO all = {3, list};
  CERT_RDN_ATTR attribute = {szOID_COMMON_NAME, CERT_RDN_PRINTABLE_STRING, {9, (BYTE *)"localhost"}};
  CERT_RDN part = {1, &attribute};
  CERT_NAME_INFO whole = {1, &part};
  DWORD names_len = sizeof names, subject_len = sizeof subject;
  _snwprintf(name, 60, L"asaan-https-%lu-0", GetCurrentProcessId());
  bool ok = an_tls_os.CryptEncodeObject(X509_ASN_ENCODING, X509_ALTERNATE_NAME, &all, names, &names_len) && an_tls_os.CryptEncodeObject(X509_ASN_ENCODING, X509_NAME, &whole, subject, &subject_len) &&
            !an_tls_os.NCryptOpenStorageProvider(&provider, MS_KEY_STORAGE_PROVIDER, 0) && !an_tls_os.NCryptCreatePersistedKey(provider, &key, NCRYPT_ECDSA_P256_ALGORITHM, name, 0, NCRYPT_OVERWRITE_KEY_FLAG) &&
            !an_tls_os.NCryptSetProperty(key, NCRYPT_EXPORT_POLICY_PROPERTY, (BYTE *)&policy, sizeof policy, 0) && !an_tls_os.NCryptFinalizeKey(key, NCRYPT_SILENT_FLAG);
  if (ok) {
    SYSTEMTIME from, to;
    GetSystemTime(&from);
    to = from;
    to.wYear++;
    if (to.wMonth == 2 && to.wDay == 29) to.wDay = 28;
    CERT_EXTENSION extension = {szOID_SUBJECT_ALT_NAME2, FALSE, {names_len, names}};
    CERT_EXTENSIONS extensions = {1, &extension};
    CERT_NAME_BLOB subject_blob = {subject_len, subject};
    CRYPT_ALGORITHM_IDENTIFIER sign = {.pszObjId = szOID_ECDSA_SHA256};
    CRYPT_KEY_PROV_INFO where = {.pwszContainerName = name, .pwszProvName = (wchar_t *)MS_KEY_STORAGE_PROVIDER};
    PCCERT_CONTEXT cert = an_tls_os.CertCreateSelfSignCertificate(key, &subject_blob, 0, &where, &sign, &from, &to, &extensions);
    ok = cert && !an_tls_os.NCryptExportKey(key, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, NULL, 0, &len, 0) && (der = malloc(len)) && !an_tls_os.NCryptExportKey(key, 0, NCRYPT_PKCS8_PRIVATE_KEY_BLOB, NULL, der, len, &len, 0) &&
         an_tls_save(key_path, "PRIVATE KEY", der, len) && an_tls_save(cert_path, "CERTIFICATE", cert->pbCertEncoded, cert->cbCertEncoded);
    if (der) an_tls_wipe(der, len), free(der);
    if (cert) an_tls_os.CertFreeCertificateContext(cert);
  }
  if (key && an_tls_os.NCryptDeleteKey(key, NCRYPT_SILENT_FLAG)) an_tls_os.NCryptFreeObject(key);
  if (provider) an_tls_os.NCryptFreeObject(provider);
  return ok;
}
#else
#include "posix_tls.h"
#endif

#pragma GCC diagnostic pop
#endif
