// The test values of RFC 6238 (the last 6 digits), base32, and QR pictures of every size for twostep.mjs.
#include "../../runtime/runtime.h"
#include "../../runtime/twostep.h"
int main(int count, char **args) {
  static const struct { int64_t time; const char *code; } known[] = {{59, "287082"}, {1111111109, "081804"}, {1111111111, "050471"}, {1234567890, "005924"}, {2000000000, "279037"}, {20000000000, "353130"}};
  char code[7], text[33];
  unsigned char back[20];
  const unsigned char *key = (const unsigned char *)"12345678901234567890";
  if (count > 1) { // twostep.exe LENGTH: a picture of that many letters
    unsigned char data[300];
    an_qr q;
    an_buf b = {0};
    int len = atoi(args[1]);
    for (int i = 0; i < len; i++) data[i] = (unsigned char)(33 + i * 7 % 90);
    if (!an_qr_make(&q, data, len)) return puts("too long"), 0;
    an_qr_svg(&b, &q);
    fwrite(b.data, 1, (size_t)b.len, stdout);
    return 0;
  }
  for (int i = 0; i < 6; i++) if (!an_totp(key, 20, known[i].time / 30, code) || strcmp(code, known[i].code)) return printf("FAIL %lld: %s\n", (long long)known[i].time, code), 1;
  an_to_base32(key, text);
  if (strcmp(text, "GEZDGNBVGY3TQOJQGEZDGNBVGY3TQOJQ") || !an_from_base32(an_from_c(text), back) || memcmp(back, key, 20)) return puts("FAIL base32"), 1;
  puts("RFC 6238 and base32 are right");
}
