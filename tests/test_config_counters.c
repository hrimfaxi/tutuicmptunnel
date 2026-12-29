#include <netinet/in.h>
#include <stdio.h>

#include "defs.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  struct config cur = {
    .packets_processed = 1001,
    .packets_dropped   = 27,
    .fragmented        = 5,
    .gso               = 88,
    .session_max_age   = 999,
    .no_fixup          = 1,
    .is_server         = 1,
  };
  struct config next = {
    .packets_processed = 0,
    .packets_dropped   = 0,
    .fragmented        = 0,
    .gso               = 0,
    .session_max_age   = 120,
    .no_fixup          = 0,
    .is_server         = 0,
  };

  config_preserve_counters(&next, &cur);

  /* 4 个统计计数器保留旧值 */
  CHECK(next.packets_processed == 1001);
  CHECK(next.packets_dropped == 27);
  CHECK(next.fragmented == 5);
  CHECK(next.gso == 88);

  /* 配置字段以新配置为准，不被旧值覆盖 */
  CHECK(next.session_max_age == 120);
  CHECK(next.no_fixup == 0);
  CHECK(next.is_server == 0);

  /* 旧值本身不被修改 */
  CHECK(cur.packets_processed == 1001 && cur.packets_dropped == 27 && cur.fragmented == 5 && cur.gso == 88);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  puts("ok");
  return 0;
}
