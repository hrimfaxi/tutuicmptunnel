#include <stdio.h>
#include <stdlib.h>

#include "common.h"
#include "tucrypto.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static void set_limit_env(const char *val) {
  if (val)
    setenv("TUTUICMPTUNNEL_PWHASH_MEMLIMIT", val, 1);
  else
    unsetenv("TUTUICMPTUNNEL_PWHASH_MEMLIMIT");
  setup_pwhash_memlimit();
}

static void test_bounds(void) {
  set_limit_env(NULL);
  CHECK(get_pwhash_memlimit() == CRYPTO_PWHASH_ARGON2ID_MEMLIMIT_INTERACTIVE);

  /* 边界值：8 KiB 技术下限、1 MiB 低内存配置与 256 MiB 上限都应被接受 */
  set_limit_env("8192");
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MIN);
  set_limit_env("1048576"); /* 1 MiB */
  CHECK(get_pwhash_memlimit() == 1048576U);
  set_limit_env("268435456"); /* 256 MiB = PWHASH_MEMLIMIT_MAX */
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
}

static void test_rejects_out_of_range(void) {
  /* 越界/非法值：保持上一次生效的值不变（拒绝 0、过小、超大、非数字与负数） */
  set_limit_env("0");
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
  set_limit_env("8191"); /* MIN - 1，低于 argon2 m_cost 8 KiB 下限 */
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
  set_limit_env("268435457"); /* MAX + 1 */
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
  set_limit_env("4294967295"); /* UINT32_MAX */
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
  set_limit_env("-1");
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
  set_limit_env("abc");
  CHECK(get_pwhash_memlimit() == PWHASH_MEMLIMIT_MAX);
}

int main(void) {
  uint8_t salt[SALT_LEN];
  uint8_t key[KEYB];

  test_bounds();
  test_rejects_out_of_range();

  /* 有效自定义 memlimit 下 KDF 正常工作 */
  set_limit_env("16777216"); /* 16 MiB */
  CHECK(get_pwhash_memlimit() == 16777216U);
  CHECK(psk2key("test-passphrase", salt, key) == 0);

  set_limit_env("1048576"); /* 1 MiB 低内存配置也能完成真实 KDF */
  CHECK(psk2key("test-passphrase", salt, key) == 0);

  set_limit_env(NULL);
  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  puts("ok");
  return 0;
}
