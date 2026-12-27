#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "read_script.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

int main(void) {
  char   path[]  = "/tmp/test_read_script_XXXXXX";
  char  *content = NULL;
  size_t len     = 0;
  int    fd      = mkstemp(path);

  CHECK(fd >= 0);
  if (fd >= 0) {
    const char msg[] = "server\n";
    CHECK(write(fd, msg, sizeof(msg) - 1) == (ssize_t) (sizeof(msg) - 1));
    close(fd);

    CHECK(read_script(path, &content, &len) == 0);
    CHECK(len == sizeof(msg) - 1);
    CHECK(content && strcmp(content, msg) == 0);
    free(content);
    content = NULL;
    unlink(path);
  }

  CHECK(read_script("/nonexistent/tutuicmptunnel_missing_script", &content, &len) == -ENOENT);
  CHECK(content == NULL);

  int fds[2];
  CHECK(pipe(fds) == 0);
  if (fds[0] >= 0) {
    char proc_path[64];
    snprintf(proc_path, sizeof(proc_path), "/proc/self/fd/%d", fds[0]);
    CHECK(read_script(proc_path, &content, &len) == -ESPIPE);
    CHECK(content == NULL);
    close(fds[0]);
    close(fds[1]);
  }

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
