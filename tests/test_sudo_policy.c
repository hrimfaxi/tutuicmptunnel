#include <stdbool.h>
#include <stdio.h>

#include "sudo.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  /* Unprivileged with sudo allowed -> wrap with sudo. */
  CHECK(tuctl_should_use_sudo(true, 1000) == true);
  /* Already root -> no sudo, even if allowed. */
  CHECK(tuctl_should_use_sudo(true, 0) == false);
  /* Explicitly disabled -> never sudo. */
  CHECK(tuctl_should_use_sudo(false, 1000) == false);
  CHECK(tuctl_should_use_sudo(false, 0) == false);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
