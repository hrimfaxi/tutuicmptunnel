#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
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

  /* Per-IP limiter burst is configurable; rate 0 makes the burst deterministic. */
  {
    rate_limiter_t          rl;
    struct sockaddr_storage sa;
    struct sockaddr_in     *sin;

    memset(&sa, 0, sizeof(sa));
    sin                  = (struct sockaddr_in *) &sa;
    sin->sin_family      = AF_INET;
    sin->sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    rl_init(&rl, 0.0, 3.0);
    CHECK(rl_allow(&rl, &sa) == 1);
    CHECK(rl_allow(&rl, &sa) == 1);
    CHECK(rl_allow(&rl, &sa) == 1);
    CHECK(rl_allow(&rl, &sa) == 0);
  }

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
