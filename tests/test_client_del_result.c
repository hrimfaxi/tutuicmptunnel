#include <stdio.h>

#include "tuctl.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  CHECK(tuctl_classify_delete(true, true) == TUCTL_DELETE_BOTH);
  CHECK(tuctl_classify_delete(true, false) == TUCTL_DELETE_PARTIAL);
  CHECK(tuctl_classify_delete(false, true) == TUCTL_DELETE_PARTIAL);
  CHECK(tuctl_classify_delete(false, false) == TUCTL_DELETE_NOT_FOUND);

  if (failures)
    return 1;
  printf("ok\n");
  return 0;
}
