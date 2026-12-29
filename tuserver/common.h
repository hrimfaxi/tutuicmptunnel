#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/time.h>
#include <time.h>

#include "../tucrypto/tucrypto.h"
#include "network.h"

#define _STR(x) #x
#define STR(x)  _STR(x)

#define SALT_LEN 16
#define TS_LEN   8

#define MIN_LEN     (SALT_LEN + TS_LEN + NONCE_LEN + TAG) // salt+ts+nonce+tag
#define MAX_CT_SIZE 1444
#define MAX_PT_SIZE (MAX_CT_SIZE - MIN_LEN)

#define DEFAULT_SERVER      "127.0.0.1"
#define DEFAULT_SERVER_PORT 14801
#define DEFAULT_WINDOW      30
#define DEFAULT_REPLAY_MAX  32768

// --- 重放窗口：哈希表查重 + FIFO 淘汰/过期清理 ---
struct replay_entry {
  struct replay_entry *hash_next;
  struct replay_entry *hash_prev;
  struct replay_entry *fifo_next;
  struct replay_entry *fifo_prev;
  uint32_t             bucket;
  time_t               ts;
  uint8_t              nonce[NONCE_LEN];
};

struct replay_window {
  uint32_t             window; // 秒
  uint32_t             max_size;
  uint32_t             count;
  uint32_t             bucket_count;
  struct replay_entry **buckets;
  struct replay_entry  *fifo_head;
  struct replay_entry  *fifo_tail;
};

struct sockaddr_storage;
int addr_to_str(const struct sockaddr_storage *addr, char *out, size_t len);
int psk2key(const char *psk, const uint8_t *salt, uint8_t *key);
int remove_padding(uint8_t *pt, unsigned long long *pt_len);
int encrypt_and_send_packet(int sock, const struct sockaddr *cli, socklen_t clen, struct replay_window *rwin, const char *psk,
                            const char *payload, size_t payload_len, size_t *out_packet_len);
int decrypt_and_validate_packet(uint8_t *pt_out, size_t pt_cap, unsigned long long *pt_len_out, const uint8_t *pkt_in,
                                ssize_t pkt_len, struct replay_window *rwin, const char *psk,
                                const struct sockaddr_storage *cli);

/* TUTUICMPTUNNEL_PWHASH_MEMLIMIT 合法区间（字节）：下限 8 KiB（argon2 m_cost 硬下限），上限 256 MiB（默认 64 MiB） */
#define PWHASH_MEMLIMIT_MIN ((size_t) 8192U)
#define PWHASH_MEMLIMIT_MAX ((size_t)(256U * 1024U * 1024U))

void   setup_pwhash_memlimit(void);
size_t get_pwhash_memlimit(void);

// 重放相关
int  replay_window_init(struct replay_window *rw, uint32_t window, uint32_t max_size);
void replay_window_free(struct replay_window *rw);
int  replay_check(struct replay_window *rw, time_t ts, const uint8_t nonce[NONCE_LEN]);
int  replay_add(struct replay_window *rw, time_t ts, const uint8_t nonce[NONCE_LEN]);

// 限制访问
#ifndef RL_TABLE_SIZE
#define RL_TABLE_SIZE 2048 // 槽位数（2^n 最好），嵌入式可调小些
#endif
#ifndef RL_BURST_TOKENS
#define RL_BURST_TOKENS 20.0 // 每 IP 突发上限 B（可被服务端选项覆盖）
#endif
#ifndef RL_REFILL_RATE
#define RL_REFILL_RATE 10.0 // 每 IP 平均速率 r（tokens/秒），可被服务端选项覆盖
#endif
#ifndef RL_IDLE_EVICT_SEC
#define RL_IDLE_EVICT_SEC 60 // 空闲多久可被淘汰
#endif
#ifndef RL_GLOBAL_REFILL_RATE
#define RL_GLOBAL_REFILL_RATE 10.0 // 全局令牌桶：平均速率（packets/秒），可被服务端选项覆盖
#endif
#ifndef RL_GLOBAL_BURST_TOKENS
#define RL_GLOBAL_BURST_TOKENS 30.0 // 全局令牌桶：突发上限，可被服务端选项覆盖
#endif
// 若希望按“IP+端口”限速，置为 1
#undef RL_INCLUDE_PORT
// #define RL_INCLUDE_PORT 1

#if (RL_TABLE_SIZE & (RL_TABLE_SIZE - 1)) != 0
#error RL_TABLE_SIZE must be a power of two
#endif

typedef struct {
  uint8_t  in_use;
  uint8_t  family; // AF_INET / AF_INET6
  uint16_t port;   // 可选：通常不用端口
  union {
    struct in_addr  v4;
    struct in6_addr v6;
  } addr;
  double   tokens;         // 当前可用令牌
  uint64_t last_refill_ns; // 上次补充时间
  uint64_t last_seen_ns;   // 最近访问时间
} rl_entry_t;

typedef struct {
  rl_entry_t entries[RL_TABLE_SIZE];
  double     rate;  /* tokens/second */
  double     burst; /* maximum tokens */
} rate_limiter_t;

void rl_init(rate_limiter_t *rl, double rate, double burst);
int  rl_allow(rate_limiter_t *rl, const struct sockaddr_storage *sa);

typedef struct {
  double   tokens;
  double   rate;
  double   burst;
  uint64_t last_refill_ns;
} token_bucket_t;

void token_bucket_init(token_bucket_t *tb, double rate, double burst);
int  token_bucket_allow(token_bucket_t *tb);

size_t scnprintf(char *buf, size_t size, const char *fmt, ...) __attribute__((format(printf, 3, 4)));

int sleep_ms(unsigned int ms);

// vim: set sw=2 ts=2 expandtab:
