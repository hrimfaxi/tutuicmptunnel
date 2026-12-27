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
  unsigned char           buf[34];
  volatile unsigned char *vbuf = buf;

  buf[0] = 0xAA;
  memset(buf + 1, 0x5A, 32);
  buf[33] = 0xBB;

  tucrypto_memzero(buf + 1, 32);
  CHECK(vbuf[0] == 0xAA);
  for (size_t i = 1; i <= 32; i++) {
    CHECK(vbuf[i] == 0x00);
  }
  CHECK(vbuf[33] == 0xBB);

  buf[1] = 0x42;
  tucrypto_memzero(buf + 1, 0);
  CHECK(vbuf[1] == 0x42);

  tucrypto_memzero(NULL, 0);
  tucrypto_memzero(NULL, 16);

  if (failures)
    return 1;
  printf("ok\n");
  return 0;
}
