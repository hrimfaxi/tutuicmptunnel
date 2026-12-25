#include <stdio.h>
#include <string.h>

#include "tucrypto.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  const unsigned char a[] = {0x00, 0x7f, 0x80, 0xff};
  unsigned char       b[sizeof(a)];

  memcpy(b, a, sizeof(a));
  CHECK(tucrypto_memcmp(a, b, sizeof(a)) == 0);
  CHECK(tucrypto_memcmp(a, b, 0) == 0);

  b[0] ^= 1;
  CHECK(tucrypto_memcmp(a, b, sizeof(a)) != 0);
  memcpy(b, a, sizeof(a));

  b[sizeof(a) - 1] ^= 0x80;
  CHECK(tucrypto_memcmp(a, b, sizeof(a)) != 0);

  if (failures)
    return 1;
  printf("ok\n");
  return 0;
}
