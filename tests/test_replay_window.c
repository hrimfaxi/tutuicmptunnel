#include <arpa/inet.h>
#include <errno.h>
#include <netinet/in.h>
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

  /* decrypt_and_validate_packet enforces the output buffer capacity before
   * touching the ciphertext. */
  replay_window_free(&rw);
  CHECK(replay_window_init(&rw, 30, 3) == 0);
  uint8_t                 pkt[MAX_CT_SIZE] = {0};
  uint8_t                 out[MAX_PT_SIZE] = {0};
  unsigned long long      out_len          = 0;
  struct sockaddr_storage cli              = {0};
  struct sockaddr_in     *cli4             = (struct sockaddr_in *) &cli;

  cli4->sin_family      = AF_INET;
  cli4->sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  CHECK(decrypt_and_validate_packet(out, 1, &out_len, pkt, MIN_LEN + 10, &rw, "12345678", &cli) == -E2BIG);
  /* Exactly fitting capacity passes the capacity gate and fails later at the
   * timestamp window check (zero timestamp), not with -E2BIG. */
  CHECK(decrypt_and_validate_packet(out, 10, &out_len, pkt, MIN_LEN + 10, &rw, "12345678", &cli) == -EACCES);
  replay_window_free(&rw);

  /* encrypt_and_send_packet must validate/update the replay window before
   * calling sendto(), so an uninitialized replay window fails with -EINVAL
   * rather than sending a packet (or failing with -EBADF on fd -1). */
  {
    struct replay_window bad_rw = {0};
#ifdef USE_SODIUM
    CHECK(sodium_init() >= 0);
#endif
    CHECK(encrypt_and_send_packet(-1, (const struct sockaddr *) cli4, sizeof(*cli4), &bad_rw, "12345678", "ping", 4, NULL) ==
          -EINVAL);
  }

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
