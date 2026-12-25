#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "tuctl.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static char *write_tmp(const char *content) {
  char tmpl[] = "/tmp/uid_map_test_XXXXXX";
  int  fd     = mkstemp(tmpl);

  if (fd < 0)
    return NULL;
  if (write(fd, content, strlen(content)) < 0) {
    close(fd);
    unlink(tmpl);
    return NULL;
  }
  close(fd);
  return strdup(tmpl);
}

static int load_only(const char *content) {
  uid_map_t map;
  char     *path = write_tmp(content);
  int       rc;

  if (!path)
    return -1;

  uid_map_init(&map);
  rc = uid_map_load(&map, path);
  unlink(path);
  free(path);
  uid_map_free(&map);
  return rc;
}

static int load_and_check(const char *content, int uid, const char *name) {
  uid_map_t   map;
  const char *host = NULL;
  int         got  = -1;
  char       *path = write_tmp(content);
  int         rc;

  if (!path)
    return -1;

  uid_map_init(&map);
  rc = uid_map_load(&map, path);
  unlink(path);
  free(path);

  if (rc == 0) {
    CHECK(uid_map_get_uid(&map, name, &got) == 0);
    CHECK(got == uid);
    CHECK(uid_map_get_host(&map, uid, &host) == 0);
    if (host)
      CHECK(strcmp(host, name) == 0);
  }

  uid_map_free(&map);
  return rc;
}

int main(void) {
  /* Final line without trailing newline must parse. */
  CHECK(load_and_check("0 alice", 0, "alice") == 0);

  /* Normal file with trailing newline. */
  CHECK(load_and_check("1 bob\n2 carol\n", 2, "carol") == 0);

  /* Empty file and comment-only file without newline. */
  CHECK(load_only("") == 0);
  CHECK(load_only("# comment") == 0);

  /* Repeated loads must reset the EOF state (second file has no newline). */
  CHECK(load_and_check("4 dave", 4, "dave") == 0);

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
