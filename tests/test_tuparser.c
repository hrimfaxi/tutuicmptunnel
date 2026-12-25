#include <stdint.h>
#include <stdio.h>

#include "tuparser.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  uint16_t v   = 0;
  uint8_t  uid = 0;

  CHECK(parse_sport("1234", &v) == 0 && v == 1234);
  CHECK(parse_port("1234", &v) == 0 && v == 1234);

  /* Port 0 is "not used"/reserved: rejected by both helpers. */
  CHECK(parse_sport("0", &v) != 0);
  CHECK(parse_port("0", &v) != 0);

  CHECK(parse_sport("65536", &v) != 0);
  CHECK(parse_port("-1", &v) != 0);

  /* UID 0 is still accepted for compatibility, but parse_uid warns. */
  CHECK(parse_uid("0", &uid) == 0 && uid == 0);
  CHECK(parse_uid("1", &uid) == 0 && uid == 1);
  CHECK(parse_uid("255", &uid) == 0 && uid == 255);
  CHECK(parse_uid("256", &uid) != 0);
  CHECK(parse_uid("-1", &uid) != 0);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
