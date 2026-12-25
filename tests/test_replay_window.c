#include <errno.h>
#include <stdint.h>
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

static void make_nonce(uint8_t nonce[NONCE_LEN], uint8_t seed) {
  for (size_t i = 0; i < NONCE_LEN; i++)
    nonce[i] = (uint8_t) (seed + i);
}

int main(void) {
  struct replay_window rw;
  uint8_t              n1[NONCE_LEN], n2[NONCE_LEN], n3[NONCE_LEN], n4[NONCE_LEN];
  time_t               now = time(NULL);

  make_nonce(n1, 1);
  make_nonce(n2, 2);
  make_nonce(n3, 3);
  make_nonce(n4, 4);

  CHECK(replay_window_init(&rw, 30, 0) == -EINVAL);
  CHECK(replay_window_init(&rw, 30, UINT32_MAX) == -EINVAL);
  CHECK(replay_window_init(&rw, 30, 3) == 0);

  /* Fresh packet is accepted; added packet is detected as replay. */
  CHECK(replay_check(&rw, now, n1) == 1);
  CHECK(replay_add(&rw, now, n1) == 0);
  CHECK(replay_check(&rw, now, n1) == 0);
  CHECK(replay_check(&rw, now, n2) == 1);

  /* Outside timestamp window is rejected before insertion. */
  CHECK(replay_check(&rw, now - 31, n2) == 0);
  CHECK(replay_check(&rw, now + 31, n2) == 0);
  CHECK(replay_check(&rw, now - 30, n2) == 1);
  CHECK(replay_check(&rw, now + 30, n2) == 1);

  /* Extreme attacker-chosen timestamps must be rejected without signed overflow. */
  CHECK(replay_check(&rw, (time_t) INT64_MAX, n2) == 0);
  CHECK(replay_check(&rw, (time_t) INT64_MIN, n2) == 0);

  /* Capacity eviction: oldest insertion is dropped when > max_size. */
  CHECK(replay_add(&rw, now, n2) == 0);
  CHECK(replay_add(&rw, now, n3) == 0);
  CHECK(rw.count == 3);
  CHECK(replay_add(&rw, now, n4) == 0);
  CHECK(rw.count == 3);
  CHECK(replay_check(&rw, now, n1) == 1); /* evicted */
  CHECK(replay_check(&rw, now, n2) == 0);
  CHECK(replay_check(&rw, now, n3) == 0);
  CHECK(replay_check(&rw, now, n4) == 0);

  /* Expired entry at FIFO head is pruned during check. */
  replay_window_free(&rw);
  CHECK(replay_window_init(&rw, 30, 3) == 0);
  CHECK(replay_add(&rw, now - 300, n1) == 0);
  CHECK(rw.count == 1);
  CHECK(replay_check(&rw, now, n2) == 1);
  CHECK(rw.count == 0);

  /* A clock-ahead entry at the FIFO head must not block eviction of an
   * expired entry behind it when the table is full. */
  replay_window_free(&rw);
  CHECK(replay_window_init(&rw, 30, 2) == 0);
  CHECK(replay_add(&rw, now + 30, n1) == 0);
  CHECK(replay_add(&rw, now - 31, n2) == 0);
  CHECK(replay_add(&rw, now, n3) == 0);
  CHECK(rw.count == 2);
  CHECK(replay_check(&rw, now + 30, n1) == 0); /* live future entry kept */
  CHECK(replay_check(&rw, now, n3) == 0);

  replay_window_free(&rw);
  CHECK(rw.count == 0 && rw.buckets == NULL && rw.fifo_head == NULL);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
