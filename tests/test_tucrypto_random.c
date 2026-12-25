#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "tucrypto.h"

static int failures;
static int force_fail;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

extern int __real_get_random_bytes(void *buf, size_t nbytes);

int __wrap_get_random_bytes(void *buf, size_t nbytes) {
  if (force_fail)
    return -EIO;
  return __real_get_random_bytes(buf, nbytes);
}

int main(void) {
  uint8_t  buf[32];
  uint32_t value = 0;

  force_fail = 0;
  CHECK(tucrypto_randombytes_buf(buf, sizeof(buf)) == 0);

  /* Uniform sampling succeeds and stays in range. */
  for (int i = 0; i < 32; i++) {
    value = 99;
    CHECK(tucrypto_randombytes_uniform(10, &value) == 0);
    CHECK(value < 10);
  }
  value = 99;
  CHECK(tucrypto_randombytes_uniform(0, &value) == 0);
  CHECK(value == 0);
  value = 99;
  CHECK(tucrypto_randombytes_uniform(1, &value) == 0);
  CHECK(value == 0);
  CHECK(tucrypto_randombytes_uniform(10, NULL) == -EINVAL);

  force_fail = 1;
  CHECK(tucrypto_randombytes_buf(buf, sizeof(buf)) == -EIO);
  CHECK(tucrypto_randombytes_uniform(10, &value) == -EIO);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
