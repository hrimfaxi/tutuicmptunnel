#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "argon2.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  static const uint8_t expect[32] = {0xfb, 0xb7, 0x49, 0xb8, 0x73, 0xe2, 0xa2, 0xf1, 0xda, 0x56, 0x30, 0x5b, 0xbe, 0x80, 0x91, 0x93,
                                     0xf2, 0xcc, 0x30, 0xaf, 0x6d, 0x2e, 0xf5, 0xfa, 0x09, 0xd6, 0x9d, 0x9a, 0xa0, 0xa1, 0x4d, 0x7b};
  static const char    salt[]     = "0123456789abcdef";
  uint8_t              out[32];

  CHECK(argon2id_hash_raw(2, 1024, 1, "password", 8, salt, sizeof(salt) - 1, out, sizeof(out)) == ARGON2_OK);
  CHECK(memcmp(out, expect, sizeof(expect)) == 0);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
