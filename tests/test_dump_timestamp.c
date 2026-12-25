#include <stdio.h>
#include <string.h>
#include <time.h>

#include "tuctl.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static int force_localtime_fail;

struct tm *__real_localtime_r(const time_t *timep, struct tm *result);

struct tm *__wrap_localtime_r(const time_t *timep, struct tm *result) {
  if (force_localtime_fail)
    return NULL;
  return __real_localtime_r(timep, result);
}

int main(void) {
  char   buf[64];
  time_t now = 1700000000;

  memset(buf, 0, sizeof(buf));
  tuctl_format_local_time(buf, sizeof(buf), now);
  CHECK(buf[0] != '\0');
  CHECK(strcmp(buf, "unknown time") != 0);

  force_localtime_fail = 1;
  memset(buf, 0, sizeof(buf));
  tuctl_format_local_time(buf, sizeof(buf), now);
  CHECK(strcmp(buf, "unknown time") == 0);

  if (failures)
    return 1;
  printf("ok\n");
  return 0;
}
