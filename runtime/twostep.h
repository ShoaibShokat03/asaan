// Two-step login: auth.newCode, auth.codeImage and auth.checkCode. A part of login.h.
// The codes are those of all phone apps: TOTP (RFC 6238) with SHA-1, 6 digits and 30 seconds.
#ifndef AN_TWOSTEP_H
#define AN_TWOSTEP_H
#include "auth.h"

#define AN_CODE_BYTES 20 // 160 random bits
#define AN_CODE_TEXT 32  // the same in base32
#define AN_CODE_SECONDS 30

static void an_to_base32(const unsigned char in[AN_CODE_BYTES], char out[AN_CODE_TEXT + 1]) {
  for (int i = 0; i < AN_CODE_TEXT; i++) {
    int at = i * 5 / 8;
    unsigned two = (unsigned)in[at] << 8 | (at + 1 < AN_CODE_BYTES ? in[at + 1] : 0);
    out[i] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567"[two >> (11 - i * 5 % 8) & 31];
  }
  out[AN_CODE_TEXT] = 0;
}

// Only what auth.newCode made.
static bool an_from_base32(const an_str *text, unsigned char out[AN_CODE_BYTES]) {
  if (text->len != AN_CODE_TEXT) return false;
  memset(out, 0, AN_CODE_BYTES);
  for (int i = 0; i < AN_CODE_TEXT; i++) {
    char c = text->data[i];
    int n = c >= 'A' && c <= 'Z' ? c - 'A' : c >= '2' && c <= '7' ? c - '2' + 26 : -1;
    if (n < 0) return false;
    for (int k = 0; k < 5; k++) if (n >> (4 - k) & 1) out[(i * 5 + k) / 8] |= (unsigned char)(0x80 >> (i * 5 + k) % 8);
  }
  return true;
}

// The code of one step of 30 seconds, as 6 digits.
static bool an_totp(const unsigned char *secret, size_t len, int64_t step, char out[7]) {
  unsigned char count[8], mac[20];
  for (int i = 0; i < 8; i++) count[i] = (unsigned char)((uint64_t)step >> (56 - 8 * i));
  if (AN_SYS(an_cng_hash((BCRYPT_ALG_HANDLE)(ULONG_PTR)0xA1, (PUCHAR)secret, (ULONG)len, count, sizeof count, mac, sizeof mac), -1)) return false; // HMAC with SHA-1
  int at = mac[19] & 15;
  uint32_t n = ((uint32_t)(mac[at] & 0x7F) << 24 | (uint32_t)mac[at + 1] << 16 | (uint32_t)mac[at + 2] << 8 | mac[at + 3]) % 1000000;
  for (int i = 5; i >= 0; i--) out[i] = (char)('0' + n % 10), n /= 10;
  out[6] = 0;
  an_wipe(mac, sizeof mac);
  return true;
}

// Saves that this step was used. *fresh is false when it, or a later one, was used before. The database decides
// in one command, so of two visits at the same moment only one gets in.
static bool an_code_use(an_auth_visit *v, const unsigned char key[AN_HASH], int64_t step, bool *fresh, an_auth_error *e) {
  an_str *k = an_db_copy((const char *)key, AN_HASH);
  bool ok = true;
  *fresh = false;
  for (int round = 0; ok && !*fresh && round < 2; round++) {
    int64_t changed = 0;
    ok = an_auth_do(v->db, NULL, &changed, e, "update asaan_codes set step = ? where code_key = ? and step < ?", AN_AUTH_VALUES(an_db_int(step), an_db_bytes(k), an_db_int(step)));
    if (!ok || (*fresh = changed == 1) || round) break;
    an_db_error problem = {0};
    if (an_auth_db_insert(v->db, &an_auth_tables[3], 2, (int[]){1, 2}, (an_db_value[]){an_db_bytes(k), an_db_int(step)}, NULL, &problem)) *fresh = true;
    else if (problem.kind == AN_DB_UNIQUE) an_db_error_free(&problem); // there is a row: maybe made just now, so look once more
    else ok = an_auth_fail_db(e, &problem);
  }
  an_release(k);
  return ok;
}

// False means there is no answer, and *right is false too. The browser cookie that gives a known browser its own
// tries for passwords is not used: whoever knows the password can get many of those.
static bool an_code_check(an_auth_visit *v, const an_str *login, const an_str *typed, const an_str *stored, bool *right, an_auth_error *e) {
  unsigned char address[9], account[AN_HASH], own[AN_HASH], secret[AN_CODE_BYTES];
  an_limit_key keys[3];
  int count = 0, digits = 0;
  bool known;
  *right = false;
  if (an_auth_in_transaction(v->db)) return an_auth_fail(e, AN_AUTH_SERVER, "auth.checkCode cannot be used inside db.transaction. Use it before the transaction"); // else an undone transaction would forget that the code was used
  if (stored && !an_from_base32(stored, secret)) return an_auth_fail(e, AN_AUTH_SERVER, "The saved secret was not made by auth.newCode()");
  bool ok = an_auth_account(login, NULL, account, &known);
  if (ok && an_auth_address(v, address)) ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_CODE_ADDRESS, address, sizeof address, NULL, 0);
  if (ok) ok = an_limit_make(v->auth, &keys[count++], AN_LIMIT_CODE, account, sizeof account, NULL, 0);
  if (ok && stored) { // also counted for the secret itself, so another way to write the login gives no new tries
    ok = an_hmac(v->auth->key, AN_HASH, secret, sizeof secret, own) && an_limit_make(v->auth, &keys[count++], AN_LIMIT_CODE, own, sizeof own, "s", 1);
  }
  if (!ok) return an_wipe(secret, sizeof secret), an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  int64_t now = v->auth->set.clock();
  for (int i = 0; i < count; i++) { // counted before the answer is known
    int64_t wait = an_limit_take(v->auth->limiter, &keys[i], now);
    if (!wait) continue;
    while (i--) an_limit_give_back(v->auth->limiter, &keys[i]);
    an_wipe(secret, sizeof secret);
    return an_auth_too_many(e, wait);
  }
  if (!stored) return true;
  char code[6] = {0}, want[7];
  for (int64_t i = 0; i < typed->len; i++) {
    char c = typed->data[i];
    if (c == ' ') continue;
    if (c < '0' || c > '9' || digits == 6) { digits = -1; break; }
    code[digits++] = c;
  }
  int64_t step = now / 1000 / AN_CODE_SECONDS, found = -1;
  for (int64_t s = step - 1; ok && s <= step + 1; s++) {
    ok = an_totp(secret, sizeof secret, s, want);
    if (ok && an_same_secret(want, code, 6) && digits == 6) found = s;
  }
  an_wipe(secret, sizeof secret);
  an_wipe(want, sizeof want);
  if (!ok) return an_auth_fail(e, AN_AUTH_SERVER, AN_AUTH_NO_CRYPTO);
  if (found < 0) return true;
  bool fresh;
  if (!an_code_use(v, own, found, &fresh, e)) return false;
  if (!fresh) return true;
  for (int i = 0; i < count; i++) an_limit_give_back(v->auth->limiter, &keys[i]);
  return *right = true;
}

#include "qr.h"

static void an_qr_svg(an_buf *b, const an_qr *q) {
  char t[200];
  int n = q->size + 8; // with the empty edge that readers need
  snprintf(t, sizeof t, "<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %d %d\" width=\"%d\" height=\"%d\" role=\"img\" aria-label=\"QR code\" shape-rendering=\"crispEdges\">", n, n, n * 5, n * 5);
  an_put_c(b, t);
  an_put_c(b, "<rect width=\"100%\" height=\"100%\" fill=\"#fff\"/><path fill=\"#000\" d=\"");
  for (int y = 0; y < q->size; y++)
    for (int x = 0, run; x < q->size; x += run + !run) {
      for (run = 0; x + run < q->size && q->dark[y][x + run]; run++) {}
      if (!run) continue;
      snprintf(t, sizeof t, "M%d %dh%dv1h-%dz", x + 4, y + 4, run, run);
      an_put_c(b, t);
    }
  an_put_c(b, "\"/></svg>");
}

// Adds text to an address, at most up to `most` bytes, and never half a letter.
static int an_code_add(unsigned char *out, int at, int most, an_view text) {
  for (int64_t i = 0; i < text.len;) {
    int64_t size = 1;
    char piece[13];
    int len = 0;
    while (i + size < text.len && ((unsigned char)text.data[i + size] & 0xC0) == 0x80 && size < 4) size++;
    for (int64_t k = i; k < i + size; k++) {
      unsigned char c = (unsigned char)text.data[k];
      bool plain = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.' || c == '_' || c == '~';
      len += snprintf(piece + len, sizeof piece - (size_t)len, plain ? "%c" : "%%%02X", c);
    }
    if (at + len > most) break;
    memcpy(out + at, piece, (size_t)len);
    at += len;
    i += size;
  }
  return at;
}

// Gives the length of the otpauth address. A very long name is made shorter, so that it always fits.
static int an_code_address(unsigned char out[AN_QR_BYTES], const char *secret, an_view site, an_view name) {
  static const char start[] = "otpauth://totp/", key[] = "?secret=", from[] = "&issuer=";
  unsigned char issuer[50];
  int len = an_code_add(issuer, 0, sizeof issuer, site), at = sizeof start - 1;
  int end = (int)sizeof key - 1 + AN_CODE_TEXT + (len ? (int)sizeof from - 1 + len : 0);
  memcpy(out, start, sizeof start - 1);
  if (len) memcpy(out + at, issuer, (size_t)len), at += len, out[at++] = ':';
  at = an_code_add(out, at, AN_QR_BYTES - end, name);
  memcpy(out + at, key, sizeof key - 1), at += (int)sizeof key - 1;
  memcpy(out + at, secret, AN_CODE_TEXT), at += AN_CODE_TEXT;
  if (len) memcpy(out + at, from, sizeof from - 1), at += (int)sizeof from - 1, memcpy(out + at, issuer, (size_t)len), at += len;
  return at;
}

// ---------- What the compiler calls ----------
#ifdef AN_LOGIN_H

static an_str *an_login_new_code(void) {
  unsigned char bytes[AN_CODE_BYTES];
  char text[AN_CODE_TEXT + 1];
  if (!an_random(bytes, sizeof bytes)) an_stop(an_login_line, "The computer gave no random numbers");
  an_to_base32(bytes, text);
  an_str *out = an_from_c(text);
  an_wipe(bytes, sizeof bytes);
  an_wipe(text, sizeof text);
  return out;
}

static an_str *an_login_code_image(an_str *secret, an_str *name) {
  unsigned char bytes[AN_CODE_BYTES], address[AN_QR_BYTES];
  an_view site = {0};
  an_qr q;
  if (an_web_now) an_web_now->head.personal = true; // the browser must not keep a page with a secret
  if (!secret || !an_from_base32(secret, bytes)) return an_from_c("<p>There is no code for this account yet.</p>");
  an_wipe(bytes, sizeof bytes);
  if (an_web_now && an_web_now->request && an_http_header(an_web_now->request, "host", &site)) {
    const char *port = site.len ? memchr(site.data, ':', (size_t)site.len) : NULL;
    if (port) site.len = port - site.data;
  }
  int len = an_code_address(address, secret->data, site, an_str_view(name));
  an_buf b = {0};
  if (an_qr_make(&q, address, len)) an_qr_svg(&b, &q);
  an_str *out = an_db_copy(b.data ? b.data : "", b.len);
  if (b.data) an_wipe(b.data, (size_t)b.len);
  free(b.data);
  an_wipe(address, sizeof address);
  an_wipe(&q, sizeof q);
  return out;
}

static bool an_login_check_code(an_str *code, an_str *secret, an_str *login) {
  int line = an_login_line;
  an_auth_error e = {0};
  an_auth_visit *v = an_login_visit();
  bool right = false;
  if (!an_code_check(v, login, code, secret, &right, &e)) return an_login_fail(&e, line), false;
  int64_t now = v->auth->set.clock();
  if (now >= v->auth->next_code_cleaning) { // codes of yesterday can never be used again
    an_auth_error later;
    v->auth->next_code_cleaning = now + 3600000;
    an_auth_do(v->db, NULL, NULL, &later, "delete from asaan_codes where step < ?", AN_AUTH_VALUES(an_db_int(now / 1000 / AN_CODE_SECONDS - 2880)));
  }
  return right;
}
#endif
#endif
