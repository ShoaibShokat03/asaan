// Tests for runtime/crypto.h: the official examples, then mistakes, failures and random input.
#include <string.h>
#include "fail.h"
#include "../../runtime/crypto.h"

static int checks, failures;
#define CHECK(ok) (checks++, (ok) ? (void)0 : (void)(failures++, printf("FAIL line %d: %s\n", __LINE__, #ok)))

static bool hex_is(const unsigned char *data, size_t len, const char *want) {
  char b[200];
  for (size_t i = 0; i < len; i++) snprintf(b + i * 2, 3, "%02x", data[i]);
  if (!strcmp(b, want)) return true;
  printf("  got  %s\n  want %s\n", b, want);
  return false;
}

static double now_ms(void) {
  LARGE_INTEGER t, f;
  QueryPerformanceCounter(&t);
  QueryPerformanceFrequency(&f);
  return (double)t.QuadPart * 1000 / (double)f.QuadPart;
}

static void sha(void) { // FIPS 180-4 examples
  unsigned char h[AN_HASH];
  CHECK(an_sha256("abc", 3, h) && hex_is(h, 32, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
  CHECK(an_sha256("", 0, h) && hex_is(h, 32, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  CHECK(an_sha256(NULL, 0, h) && hex_is(h, 32, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
  CHECK(an_sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", 56, h) && hex_is(h, 32, "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"));
  char *million = malloc(1000000);
  if (!million) return;
  memset(million, 'a', 1000000);
  CHECK(an_sha256(million, 1000000, h) && hex_is(h, 32, "cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0"));
  free(million);
  CHECK(!an_sha256("", (size_t)INT32_MAX + 1, h));
}

static void hmac(void) { // RFC 4231, all seven
  unsigned char key[131], data[50], h[AN_HASH];
  memset(key, 0x0b, 20);
  CHECK(an_hmac(key, 20, "Hi There", 8, h) && hex_is(h, 32, "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7"));
  CHECK(an_hmac("Jefe", 4, "what do ya want for nothing?", 28, h) && hex_is(h, 32, "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"));
  memset(key, 0xaa, 131);
  memset(data, 0xdd, 50);
  CHECK(an_hmac(key, 20, data, 50, h) && hex_is(h, 32, "773ea91e36800e46854db8ebd09181a72959098b3ef8c122d9635514ced565fe"));
  static const char long_data[] = "This is a test using a larger than block-size key and a larger than block-size data. The key needs to be hashed before being used by the HMAC algorithm.";
  CHECK(an_hmac(key, 131, "Test Using Larger Than Block-Size Key - Hash Key First", 54, h) && hex_is(h, 32, "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54"));
  CHECK(an_hmac(key, 131, long_data, sizeof long_data - 1, h) && hex_is(h, 32, "9b09ffa71b942fcb27635fbcd5b0e944bfdc63644f0713938a7f51535c3a35e2"));
  for (int i = 0; i < 25; i++) key[i] = (unsigned char)(i + 1);
  memset(data, 0xcd, 50);
  CHECK(an_hmac(key, 25, data, 50, h) && hex_is(h, 32, "82558a389a443c0ea4cc819899f2083a85f0faa3e578f8077a2e3ff46729665b"));
  memset(key, 0x0c, 20);
  CHECK(an_hmac(key, 20, "Test With Truncation", 20, h) && hex_is(h, 16, "a3b6167473100ee06e0c796c2955552b"));
}

static void password_functions(void) { // RFC 7914, parts 11 and 12
  unsigned char h[64];
  CHECK(an_pbkdf2("passwd", 6, "salt", 4, 1, h, 64) && hex_is(h, 64, "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783"));
  CHECK(an_pbkdf2("Password", 8, "NaCl", 4, 80000, h, 64) && hex_is(h, 64, "4ddcd8f60b98be21830cee5ef22701f9641a4418d04c0414aeff08876b34ab56a1d425a1225833549adb841b51c9b3176a272bdebba1d078478f62b397f33c8d"));
  CHECK(an_scrypt("", 0, "", 0, &(an_scrypt_cost){4, 1, 1}, h, 64) && hex_is(h, 64, "77d6576238657b203b19ca42c18a0497f16b4844e3074ae8dfdffa3fede21442fcd0069ded0948f8326a753a0fc81f17e8d3e0fb2e0d3628cf35e20c38d18906"));
  CHECK(an_scrypt("password", 8, "NaCl", 4, &(an_scrypt_cost){10, 8, 16}, h, 64) && hex_is(h, 64, "fdbabe1c9d3472007856e7190d01e9fe7c6ad7cbc8237830e77376634b3731622eaf30d92e22a3886ff109279d9830dac727afb94a83ee6d8360cbdfa2cc0640"));
  CHECK(an_scrypt("pleaseletmein", 13, "SodiumChloride", 14, &(an_scrypt_cost){14, 8, 1}, h, 64) && hex_is(h, 64, "7023bdcb3afd7348461c06cd81fd38ebfda8fbba904f8e3ea9b543f6545da1f2d5432955613f0fcf62d49705242a9af9e61e85dc0d651e40dfcf017b45575887"));
  // Not from the RFC: made with OpenSSL (node), for an odd r.
  CHECK(an_scrypt("x", 1, "odd", 3, &(an_scrypt_cost){3, 3, 2}, h, 64) && hex_is(h, 64, "78998b387d415efb78fb4cac6245653ba09c18025a472721e8fabc87475302b33f1aee7c271c7f7058f03099a07e1d3f25dcb1694e654ea7c4ce6da25d1224aa"));
  static const an_scrypt_cost bad[] = {{0, 8, 1}, {21, 1, 1}, {10, 0, 1}, {10, 33, 1}, {10, 8, 0}, {10, 8, 17}, {20, 8, 1}, {18, 8, 5}, {-1, -1, -1}, {INT32_MAX, INT32_MAX, INT32_MAX}};
  for (size_t i = 0; i < sizeof bad / sizeof *bad; i++) CHECK(!an_scrypt("x", 1, "y", 1, &bad[i], h, 64));
}

static void base64(void) { // RFC 4648, without the `=`
  static const char *const want[] = {"", "Zg", "Zm8", "Zm9v", "Zm9vYg", "Zm9vYmE", "Zm9vYmFy"};
  char text[100], back[100];
  for (size_t i = 0; i < 7; i++) {
    an_to_base64("foobar", i, i & 1, text);
    CHECK(!strcmp(text, want[i]) && strlen(text) == AN_BASE64_SIZE(i));
    CHECK(an_from_base64(text, strlen(text), i & 1, back, i) && !memcmp(back, "foobar", i));
  }
  an_to_base64("\xfb\xff\xfe", 3, false, text), CHECK(!strcmp(text, "+//+"));
  an_to_base64("\xfb\xff\xfe", 3, true, text), CHECK(!strcmp(text, "-__-"));
  CHECK(!an_from_base64("-__-", 4, false, back, 3) && !an_from_base64("+//+", 4, true, back, 3));
  // A second way to write the same bytes, wrong lengths, and wrong letters.
  CHECK(!an_from_base64("Zh", 2, true, back, 1) && !an_from_base64("Zg==", 4, true, back, 1) && !an_from_base64("Z", 1, true, back, 1));
  CHECK(!an_from_base64("Zm9", 3, true, back, 2) && !an_from_base64("Zm 8", 4, true, back, 3) && !an_from_base64("Zm9\0", 4, true, back, 3));
  for (int turn = 0; turn < 20000; turn++) {
    size_t n = pick(60);
    char data[60];
    for (size_t i = 0; i < n; i++) data[i] = (char)pick(256);
    an_to_base64(data, n, true, text);
    if (!an_from_base64(text, strlen(text), true, back, n) || memcmp(data, back, n)) { CHECK(!"goes there and back"); break; }
    int len = change_text(text, (int)strlen(text), 90, "ABCxyz09-_+/=");
    if (an_from_base64(text, (size_t)len, true, back, n)) {
      char again[100];
      an_to_base64(back, n, true, again);
      if (strlen(again) != (size_t)len || memcmp(again, text, (size_t)len)) { CHECK(!"only one way to write it"); break; }
    }
  }
}

static void passwords(void) {
  static const an_scrypt_cost quick = {4, 1, 1}, more = {5, 1, 1};
  char a[AN_PASSWORD_TEXT], b[AN_PASSWORD_TEXT], big[AN_PASSWORD_MOST + 1];
  // Made with OpenSSL (node), so other programs can read our hashes too.
  static const char known[] = "$scrypt$ln=15,r=8,p=3$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg";
  CHECK(an_password_check("correct horse", 13, known, sizeof known - 1, NULL) == AN_PASSWORD_RIGHT);
  CHECK(an_password_check("correct horsf", 13, known, sizeof known - 1, NULL) == AN_PASSWORD_WRONG);
  CHECK(!an_password_is_old(known, sizeof known - 1, NULL) && an_password_is_old(known, sizeof known - 1, &quick));

  CHECK(an_password_hash("s\0cret", 6, &quick, a) && an_password_hash("s\0cret", 6, &quick, b) && strcmp(a, b));
  CHECK(!strncmp(a, "$scrypt$ln=4,r=1,p=1$", 21));
  CHECK(an_password_check("s\0cret", 6, a, strlen(a), &more) == AN_PASSWORD_RIGHT); // an older cost still works
  CHECK(an_password_is_old(a, strlen(a), &more));
  CHECK(an_password_check("s\0cres", 6, a, strlen(a), &quick) == AN_PASSWORD_WRONG);
  CHECK(an_password_check("s", 1, a, strlen(a), &quick) == AN_PASSWORD_WRONG);
  CHECK(an_password_check("", 0, a, strlen(a), &quick) == AN_PASSWORD_WRONG);
  CHECK(an_password_check("s\0cret", 6, NULL, 0, &quick) == AN_PASSWORD_WRONG);
  memset(big, 'x', sizeof big);
  CHECK(an_password_hash(big, AN_PASSWORD_MOST, &quick, b) && an_password_check(big, AN_PASSWORD_MOST, b, strlen(b), &quick) == AN_PASSWORD_RIGHT);
  CHECK(an_password_check(big, AN_PASSWORD_MOST + 1, b, strlen(b), &quick) == AN_PASSWORD_WRONG); // not cut without a word
  CHECK(!an_password_hash(big, AN_PASSWORD_MOST + 1, &quick, b) && !b[0]);

  static const char *const wrong[] = {"", "$", "x", "$scrypt$", "$scrypt$ln=4,r=1,p=1$", "$scrypt$ln=04,r=1,p=1$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg",
      "$scrypt$ln=99,r=99,p=99$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg", "$scrypt$ln=20,r=8,p=1$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg",
      "$scrypt$ln=4,r=1,p=1$AAECAwQFBgcICQoLDA0ODw$ANYWwrwG9exM4wRn3uDhnkTuLMG27uj4k9dz5KrBPkg$", "$argon2id$v=19$m=1,t=1,p=1$AAECAwQF$AAAA"};
  for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
    CHECK(an_password_check("x", 1, wrong[i], strlen(wrong[i]), &quick) == AN_PASSWORD_WRONG);
    CHECK(an_password_is_old(wrong[i], strlen(wrong[i]), &quick));
  }

  // The job for a worker thread.
  static an_password_job j;
  j = (an_password_job){.password = "hello", .len = 5, .cost = quick};
  HANDLE t = CreateThread(NULL, 0, (LPTHREAD_START_ROUTINE)(void *)an_password_work, &j, 0, NULL);
  CHECK(t && WaitForSingleObject(t, 10000) == WAIT_OBJECT_0);
  if (t) CloseHandle(t);
  CHECK(j.result == AN_PASSWORD_RIGHT && !j.password[0]);
  j.stored_len = strlen(j.stored), j.has_stored = j.check = true, memcpy(j.password, "hello", 5);
  an_password_work(&j);
  CHECK(j.result == AN_PASSWORD_RIGHT);
}

static void fuzz_hashes(void) {
  static const an_scrypt_cost quick = {1, 1, 1};
  char good[AN_PASSWORD_TEXT], text[200];
  CHECK(an_password_hash("pw", 2, &quick, good));
  int accepted = 0;
  for (int turn = 0; turn < 200000; turn++) {
    memcpy(text, good, sizeof good);
    int len = change_text(text, (int)strlen(good), (int)sizeof text, "$scryptln=,r=p0123456789ABab+/");
    char *exact = malloc((size_t)len + 1); // so that reading too far is outside the block
    if (!exact) return;
    memcpy(exact, text, (size_t)len);
    an_scrypt_cost c;
    unsigned char salt[AN_PASSWORD_SALT], hash[AN_HASH];
    if (an_password_read(exact, (size_t)len, &c, salt, hash)) {
      accepted++;
      if (!an_scrypt_cost_ok(&c)) { CHECK(!"a cost that is not allowed"); turn = 200000; }
    }
    free(exact);
  }
  CHECK(accepted > 100);
}

static void broken_system(void) {
  static const an_scrypt_cost quick = {4, 1, 1};
  char a[AN_PASSWORD_TEXT], b[AN_PASSWORD_TEXT];
  unsigned char h[AN_HASH], zero[AN_HASH] = {0};
  CHECK(an_password_hash("pw", 2, &quick, a));
  for (int at = 0; at < 10; at++) {
    fail_in = at, fail_hits = 0;
    bool ok = an_password_hash("pw", 2, &quick, b);
    CHECK(ok == !fail_hits && (ok || !b[0]));
    fail_in = at, fail_hits = 0;
    an_password_result r = an_password_check("pw", 2, a, strlen(a), &quick);
    CHECK(r == (fail_hits ? AN_PASSWORD_NO_ANSWER : AN_PASSWORD_RIGHT));
  }
  memset(h, 7, sizeof h);
  fail_in = 0, CHECK(!an_random(h, sizeof h) && !memcmp(h, zero, sizeof h));
  fail_in = 0, CHECK(!an_sha256("a", 1, h));
  fail_in = 0, CHECK(!an_hmac("a", 1, "a", 1, h));
  fail_in = -1;
}

static int by_size(const void *a, const void *b) {
  double x = *(const double *)a, y = *(const double *)b;
  return x < y ? -1 : x > y;
}

// The speed of a processor can jump, so the middle of many turns counts, and each turn begins with another one.
static void timing(void) {
  enum { TURNS = 12 };
  char a[AN_PASSWORD_TEXT];
  CHECK(an_password_hash("correct horse", 13, NULL, a));
  double times[4][TURNS], middle[4];
  for (int turn = 0; turn < TURNS; turn++)
    for (int i = 0; i < 4; i++) {
      int k = (turn + i) % 4;
      const char *stored = k == 1 ? NULL : k == 2 ? "broken" : a;
      double t = now_ms();
      an_password_check(k == 3 ? "correct horse" : "wrong", k == 3 ? 13 : 5, stored, stored ? strlen(stored) : 0, NULL);
      times[k][turn] = now_ms() - t;
    }
  for (int k = 0; k < 4; k++) qsort(times[k], TURNS, sizeof(double), by_size), middle[k] = (times[k][TURNS / 2 - 1] + times[k][TURNS / 2]) / 2;
  printf("     one password: wrong %.0f ms, no account %.0f ms, broken hash %.0f ms, right %.0f ms\n", middle[0], middle[1], middle[2], middle[3]);
  for (int k = 1; k < 4; k++) CHECK(middle[k] > middle[0] * 0.8 && middle[k] < middle[0] * 1.25);
}

int main(void) {
  an_start("crypto");
  sha();
  hmac();
  password_functions();
  base64();
  unsigned char a[32], b[32];
  CHECK(an_random(a, 32) && an_random(b, 32) && memcmp(a, b, 32));
  memcpy(b, a, 32);
  CHECK(an_same_secret(a, b, 32) && an_same_secret(a, b, 0));
  for (int i = 0; i < 32; i++) b[i] ^= 128, CHECK(!an_same_secret(a, b, 32)), b[i] ^= 128;
  passwords();
  fuzz_hashes();
  broken_system();
  timing();
  printf("%s crypto: %d checks, %d failures\n", failures ? "FAIL" : "ok  ", checks, failures);
  return failures != 0;
}
