#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>

#include "common.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static void fill_v4(struct sockaddr_storage *ss, const char *ip, uint16_t port) {
  struct sockaddr_in *sin = (struct sockaddr_in *) ss;

  memset(ss, 0, sizeof(*ss));
  sin->sin_family      = AF_INET;
  sin->sin_port        = htons(port);
  inet_pton(AF_INET, ip, &sin->sin_addr);
}

static void fill_v6(struct sockaddr_storage *ss, const char *ip, uint16_t port) {
  struct sockaddr_in6 *sin6 = (struct sockaddr_in6 *) ss;

  memset(ss, 0, sizeof(*ss));
  sin6->sin6_family = AF_INET6;
  sin6->sin6_port   = htons(port);
  inet_pton(AF_INET6, ip, &sin6->sin6_addr);
}

int main(void) {
  char                    out[128];
  char                    small[8];
  struct sockaddr_storage ss;

  fill_v4(&ss, "127.0.0.1", 1234);
  CHECK(addr_to_str(&ss, out, sizeof(out)) == 0);
  CHECK(strcmp(out, "[127.0.0.1]:1234") == 0);

  fill_v6(&ss, "::1", 4321);
  CHECK(addr_to_str(&ss, out, sizeof(out)) == 0);
  CHECK(strcmp(out, "[::1]:4321") == 0);

  CHECK(addr_to_str(&ss, small, sizeof(small)) == 0);
  CHECK(small[sizeof(small) - 1] == '\0');

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
