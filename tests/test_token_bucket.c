#include <stdio.h>
#include <time.h>

#include "common.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  token_bucket_t tb;

  /* Burst is consumed, then no refill with rate 0. */
  token_bucket_init(&tb, 0.0, 2.0);
  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 0);

  /* Refill is capped at burst. */
  token_bucket_init(&tb, 1000.0, 2.0);
  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 0);

  struct timespec ts = {.tv_sec = 0, .tv_nsec = 20 * 1000000L};
  nanosleep(&ts, NULL);

  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 1);
  CHECK(token_bucket_allow(&tb) == 0);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
