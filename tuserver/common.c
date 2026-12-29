#include "../tucrypto/tucrypto.h"

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "common.h"
#include "log.h"
#include "network.h"
#include "try.h"
#include "tuparser.h"

// 地址字符串化
int addr_to_str(const struct sockaddr_storage *addr, char *out, size_t len) {
  int  err;
  char hbuf[NI_MAXHOST], sbuf[NI_MAXSERV];

  err = try2(getnameinfo((struct sockaddr *) addr,
                         (addr->ss_family == AF_INET) ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6), hbuf,
                         sizeof(hbuf), sbuf, sizeof(sbuf), NI_NUMERICHOST | NI_NUMERICSERV),
             "getnameinfo: %s", gai_strerror(_ret));
  (void) scnprintf(out, len, "[%s]:%s", hbuf, sbuf);
  err = 0;

err_cleanup:
  return err;
}

static size_t pwhash_memlimit = CRYPTO_PWHASH_ARGON2ID_MEMLIMIT_INTERACTIVE;

int psk2key(const char *psk, const uint8_t *salt, uint8_t *key) {
#ifdef USE_TUCRYPTO
  if (!psk || !salt || !key)
    return -1;

  // Argon2id 原始哈希输出
  return argon2id_hash_raw(2U, pwhash_memlimit / 1024U, 1, psk, strlen(psk), salt, SALT_LEN, key, KEYB);
#elif defined(USE_SODIUM)
  return crypto_pwhash(key, KEYB, psk, strlen(psk), salt, crypto_pwhash_OPSLIMIT_INTERACTIVE, pwhash_memlimit,
                       crypto_pwhash_ALG_ARGON2ID13);
#else
#error Invalid configuration
#endif
}

size_t get_pwhash_memlimit(void) {
  return pwhash_memlimit;
}

void setup_pwhash_memlimit(void) {
  uint32_t out = 0;
  char    *p   = getenv("TUTUICMPTUNNEL_PWHASH_MEMLIMIT");

  if (!p)
    return;

  if (parse_u32(p, &out) || out < PWHASH_MEMLIMIT_MIN || out > PWHASH_MEMLIMIT_MAX) {
    log_error("invalid pwhash memory limit value: %s (valid range: %zu-%zu bytes)", p, (size_t) PWHASH_MEMLIMIT_MIN,
              (size_t) PWHASH_MEMLIMIT_MAX);
    return;
  }

  pwhash_memlimit = (size_t) out;
  log_info("pwhash memory limit set to %zu", pwhash_memlimit);
}

int remove_padding(uint8_t *pt, unsigned long long *pt_len) {
  long long i, len = (long long) *pt_len;

  if (!len)
    return 0;

  i = len - 1;
  while (i >= 0 && pt[i] == '#') {
    i--;
  }

  // 没有在右侧找到任何'#'字符，此时不写'\0'也不更新*pt_len
  if (i == len - 1)
    return 0;

  pt[i + 1] = '\0';
  *pt_len   = i + 1;
  return 0;
}

static uint32_t replay_hash_bucket(const struct replay_window *rw, time_t ts, const uint8_t nonce[NONCE_LEN]) {
  uint64_t       h = 1469598103934665603ULL;
  const uint8_t *p = (const uint8_t *) &ts;

  for (size_t i = 0; i < sizeof(ts); i++) {
    h ^= p[i];
    h *= 1099511628211ULL;
  }
  for (size_t i = 0; i < NONCE_LEN; i++) {
    h ^= nonce[i];
    h *= 1099511628211ULL;
  }
  return (uint32_t) (h ^ (h >> 32)) & (rw->bucket_count - 1);
}

static bool replay_entry_expired(const struct replay_entry *e, time_t now, uint32_t window) {
  return e->ts + (time_t) window < now;
}

static void replay_unlink_entry(struct replay_window *rw, struct replay_entry *e) {
  if (e->hash_prev)
    e->hash_prev->hash_next = e->hash_next;
  else
    rw->buckets[e->bucket] = e->hash_next;
  if (e->hash_next)
    e->hash_next->hash_prev = e->hash_prev;

  if (e->fifo_prev)
    e->fifo_prev->fifo_next = e->fifo_next;
  else
    rw->fifo_head = e->fifo_next;
  if (e->fifo_next)
    e->fifo_next->fifo_prev = e->fifo_prev;
  else
    rw->fifo_tail = e->fifo_prev;

  rw->count--;
  free(e);
}

int replay_window_init(struct replay_window *rw, uint32_t window, uint32_t max_size) {
  uint32_t bucket_count = 1;

  if (!rw)
    return -EINVAL;

  memset(rw, 0, sizeof(*rw));
  if (max_size == 0)
    return -EINVAL;

  while (bucket_count < max_size) {
    if (bucket_count > UINT32_MAX / 2)
      return -EINVAL;
    bucket_count <<= 1;
  }

  rw->buckets = calloc(bucket_count, sizeof(*rw->buckets));
  if (!rw->buckets)
    return -ENOMEM;

  rw->window       = window;
  rw->max_size     = max_size;
  rw->bucket_count = bucket_count;
  return 0;
}

void replay_window_free(struct replay_window *rw) {
  while (rw->fifo_head)
    replay_unlink_entry(rw, rw->fifo_head);
  free(rw->buckets);
  memset(rw, 0, sizeof(*rw));
}

static uint64_t time_magnitude(time_t t) {
  if (t >= 0)
    return (uint64_t) t;
  return (uint64_t) (-(t + 1)) + 1U; /* avoid overflow for the minimum value */
}

/* Absolute difference of two signed time_t values without signed overflow. */
static uint64_t time_distance(time_t a, time_t b) {
  uint64_t ma = time_magnitude(a);
  uint64_t mb = time_magnitude(b);

  if ((a < 0) == (b < 0))
    return ma > mb ? ma - mb : mb - ma;
  return ma + mb;
}

// 返回1=新包，0=重放/过期
int replay_check(struct replay_window *rw, time_t ts, const uint8_t nonce[NONCE_LEN]) {
  time_t now = time(NULL);

  if (!rw || !rw->buckets)
    return 0;
  if (time_distance(now, ts) > rw->window)
    return 0;

  // 过期清理（按插入顺序从队头移除已过期项，摊还 O(1)）
  while (rw->fifo_head && replay_entry_expired(rw->fifo_head, now, rw->window))
    replay_unlink_entry(rw, rw->fifo_head);

  uint32_t bucket = replay_hash_bucket(rw, ts, nonce);
  for (struct replay_entry *e = rw->buckets[bucket]; e; e = e->hash_next) {
    if (e->ts == ts && !tucrypto_memcmp(e->nonce, nonce, NONCE_LEN))
      return 0;
  }

  return 1;
}

// 加入
int replay_add(struct replay_window *rw, time_t ts, const uint8_t nonce[NONCE_LEN]) {
  time_t now = time(NULL);

  if (!rw || !rw->buckets)
    return -EINVAL;

  struct replay_entry *e = malloc(sizeof(*e));
  if (!e)
    return -ENOMEM;

  e->ts    = ts;
  memcpy(e->nonce, nonce, NONCE_LEN);
  e->bucket = replay_hash_bucket(rw, ts, nonce);

  e->hash_prev = NULL;
  e->hash_next = rw->buckets[e->bucket];
  if (e->hash_next)
    e->hash_next->hash_prev = e;
  rw->buckets[e->bucket] = e;

  e->fifo_next = NULL;
  e->fifo_prev = rw->fifo_tail;
  if (rw->fifo_tail)
    rw->fifo_tail->fifo_next = e;
  else
    rw->fifo_head = e;
  rw->fifo_tail = e;
  rw->count++;

  // 控制容量：优先淘汰已过期项；FIFO 头可能是时钟超前的未过期项，
  // 不能让它挡住后面已过期条目的清理（否则会提前淘汰活跃项）。
  while (rw->count > rw->max_size) {
    struct replay_entry *victim = rw->fifo_head;
    for (struct replay_entry *cur = rw->fifo_head; cur; cur = cur->fifo_next) {
      if (replay_entry_expired(cur, now, rw->window)) {
        victim = cur;
        break;
      }
    }
    replay_unlink_entry(rw, victim);
  }

  return 0;
}

int encrypt_and_send_packet(int sock, const struct sockaddr *cli, socklen_t clen, struct replay_window *rwin, const char *psk,
                            const char *payload, size_t payload_len, size_t *out_packet_len) {
  int                err = 0;
  uint8_t            key[KEYB];
  uint8_t           *packet     = NULL;
  unsigned long long ct_len     = 0;
  size_t             packet_len = SALT_LEN + TS_LEN + NONCE_LEN + payload_len + TAG;
  packet                        = try2_p(malloc(packet_len), "malloc failed");
  time_t ts                     = time(NULL);

  uint8_t *salt  = packet;
  uint8_t *ts_b  = salt + SALT_LEN;
  uint8_t *nonce = ts_b + TS_LEN;
  uint8_t *ct    = nonce + NONCE_LEN;

  try2(tucrypto_randombytes_buf(salt, SALT_LEN), "random salt failed: %ld", _ret);
  uint64_t ts_resp = htobe64((uint64_t) ts);
  memcpy(ts_b, &ts_resp, TS_LEN);
  try2(tucrypto_randombytes_buf(nonce, NONCE_LEN), "random nonce failed: %ld", _ret);

  try2(psk2key(psk, salt, key), "derive key failed: %ld", _ret);
#ifdef USE_TUCRYPTO
  size_t ct_len_t = (size_t) ct_len;
  try2(tucrypto_crypto_aead_xchacha20poly1305_ietf_encrypt(ct, &ct_len_t, (const uint8_t *) payload, payload_len, salt,
                                                           SALT_LEN + TS_LEN, nonce, key),
       "encryption failed: %ld", _ret);
  ct_len = (unsigned long long) ct_len_t;
#elif defined(USE_SODIUM)
  try2(crypto_aead_xchacha20poly1305_ietf_encrypt(ct, &ct_len, (const uint8_t *) payload, payload_len, salt, SALT_LEN + TS_LEN,
                                                  NULL, nonce, key),
       "encryption failed: %ld", _ret);
#else
#error Invalid configuration
#endif

  err = replay_add(rwin, ts, nonce);
  if (err) {
    char abuf[128];
    if (addr_to_str((const struct sockaddr_storage *) cli, abuf, sizeof(abuf)) == 0)
      log_error("cannot add to replay list: %s", abuf);
    else
      log_error("cannot add to replay list: %s", strerror(-err));
    goto err_cleanup;
  }

#ifdef _WIN32
  err = sendto(sock, (void *) packet, packet_len, 0, cli, clen);

  if (err == SOCKET_ERROR) {
    log_error("sendto: WSA error=%d", WSAGetLastError());
    goto err_cleanup;
  }
#else
  try2_e(sendto(sock, packet, packet_len, 0, cli, clen), "sendto: %s", strerrno);
#endif

  if (out_packet_len)
    *out_packet_len = packet_len;
  err = 0;
err_cleanup:
  free(packet);
  tucrypto_memzero(key, KEYB);
  return err;
}

/**
 * @brief Validates, checks for replay, and decrypts an incoming packet.
 * @param[out] pt_out      Buffer to store the decrypted plaintext.
 * @param[in]  pt_cap      Capacity of pt_out in bytes.
 * @param[out] pt_len_out  Pointer to store the length of the plaintext.
 * @param[in]  cli         Client address for logging purposes.
 * @return 0 on success, non-zero on any validation/decryption failure
 *         (-E2BIG when the plaintext does not fit in pt_out).
 */
int decrypt_and_validate_packet(uint8_t *pt_out, size_t pt_cap, unsigned long long *pt_len_out, const uint8_t *pkt_in,
                                ssize_t pkt_len, struct replay_window *rwin, const char *psk,
                                const struct sockaddr_storage *cli) {
  _Static_assert(sizeof(time_t) >= 8, "time_t must be at least 64 bit");

  int     err = 0;
  char    abuf[128];
  uint8_t key[KEYB];

  if (pkt_len < (ssize_t) MIN_LEN) {
    try2(addr_to_str(cli, abuf, sizeof(abuf)));
    log_error("drop: short packet from %s", abuf);
    err = -EINVAL;
    goto err_cleanup;
  }

  size_t expected_pt_len = (size_t) pkt_len - MIN_LEN;
  if (expected_pt_len > pt_cap) {
    log_error("drop: plaintext too large for output buffer (%zu > %zu)", expected_pt_len, pt_cap);
    err = -E2BIG;
    goto err_cleanup;
  }

  const uint8_t *salt   = pkt_in;
  const uint8_t *ts_b   = salt + SALT_LEN;
  const uint8_t *nonce  = ts_b + TS_LEN;
  const uint8_t *ct     = nonce + NONCE_LEN;
  size_t         ct_len = pkt_len - (ct - pkt_in);

  time_t ts = 0;
  memcpy(&ts, ts_b, sizeof(ts));
  ts = be64toh(ts);

  if (!replay_check(rwin, ts, nonce)) {
    try2(addr_to_str(cli, abuf, sizeof(abuf)));
    log_error("drop: replay/window from %s", abuf);
    err = -EACCES;
    goto err_cleanup;
  }

  try2(psk2key(psk, salt, key), "derive key failed: %ld", _ret);

#ifdef USE_TUCRYPTO
  size_t pt_len_t = 0;
  err = tucrypto_crypto_aead_xchacha20poly1305_ietf_decrypt(pt_out, &pt_len_t, ct, ct_len, salt, SALT_LEN + TS_LEN, nonce, key);
  *pt_len_out = (unsigned long long) pt_len_t;
#elif defined(USE_SODIUM)
  err = crypto_aead_xchacha20poly1305_ietf_decrypt(pt_out, pt_len_out, NULL, ct, ct_len, salt, SALT_LEN + TS_LEN, nonce, key);
#else
#error Invalid configuration
#endif
  if (err) {
    try2(addr_to_str(cli, abuf, sizeof(abuf)));
    log_error("drop: decrypt/auth fail from %s", abuf);
    err = -EBADMSG; // Bad message
    goto err_cleanup;
  }

  err = replay_add(rwin, ts, nonce);
  if (err) {
    try2(addr_to_str(cli, abuf, sizeof(abuf)));
    log_error("cannot add to replay list: %s", abuf);
    goto err_cleanup;
  }

err_cleanup:
  tucrypto_memzero(key, KEYB);
  return err;
}

// 返回实际写入的字节数，不包括结尾的\0字符.
// size>0时总是使用NUL结束字符串
// 如果size==0，不写入并返回0
// 写入最多size-1个字符，保证\0结尾
size_t scnprintf(char *buf, size_t size, const char *fmt, ...) {
  int     n;
  va_list ap;

  if (size == 0) {
    return 0;
  }

  va_start(ap, fmt);
  n = vsnprintf(buf, size, fmt, ap);
  va_end(ap);

  if (n < 0) {
    buf[0] = '\0';
    return 0;
  }

  if ((size_t) n >= size) {
    return size - 1;
  }

  return (size_t) n;
}

/* 返回 0 表示成功；若被信号中断，会自动继续睡到足时 */
int sleep_ms(unsigned int ms) {
  struct timespec req, rem;
  req.tv_sec  = ms / 1000;
  req.tv_nsec = (long) (ms % 1000) * 1000000L;

#if defined(CLOCK_MONOTONIC)
  /* 使用相对睡眠 */
  while (1) {
    int r = clock_nanosleep(CLOCK_MONOTONIC, 0, &req, &rem);
    if (r == 0)
      return 0;
    if (r == EINTR) {
      req = rem;
      continue;
    }
    errno = r; /* clock_nanosleep 返回错误码而不是设 errno */
    return -1;
  }
#else
  /* 回退到 nanosleep */
  while (nanosleep(&req, &rem) == -1 && errno == EINTR) {
    req = rem;
  }
  return 0;
#endif
}

// vim: set sw=2 ts=2 expandtab:
