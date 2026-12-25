#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include "command_runner.h"

static int failures;

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static long elapsed_ms(const struct timespec *start, const struct timespec *end) {
  return (long) (end->tv_sec - start->tv_sec) * 1000L + (long) (end->tv_nsec - start->tv_nsec) / 1000000L;
}

int main(void) {
  struct timespec dl, past, t0, t1;
  char            resp[128];
  size_t          resp_len = 0;

  /* Deadline helpers. */
  CHECK(make_deadline(&dl, 5000) == 0);
  int rem = deadline_remaining_ms(&dl);
  CHECK(rem > 0 && rem <= 5000);
  past = dl;
  past.tv_sec -= 10;
  CHECK(deadline_remaining_ms(&past) == 0);

  /* Normal command: cat copies stdin to stdout and exits. */
  {
    char *argv[] = {"/bin/cat", NULL};
    const char *input = "hello";
    CHECK(run_command(resp, &resp_len, sizeof(resp), argv, (const uint8_t *) input, strlen(input), 1000) == 0);
    CHECK(resp_len == 5 && memcmp(resp, "hello", 5) == 0);
  }

  /* Sleeping child must time out, be killed, and be reaped. */
  {
    char pid_path[] = "/tmp/tutu_cmd_runner_pid_XXXXXX";
    int  fd         = mkstemp(pid_path);
    CHECK(fd >= 0);
    if (fd >= 0)
      close(fd);

    char script[256];
    snprintf(script, sizeof(script), "echo $$ > %s; exec sleep 5", pid_path);
    char *argv[] = {"/bin/sh", "-c", script, NULL};

    resp_len = 0;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t0) == 0);
    int rc = run_command(resp, &resp_len, sizeof(resp), argv, NULL, 0, 300);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t1) == 0);
    CHECK(rc == -ETIMEDOUT);
    long elapsed = elapsed_ms(&t0, &t1);
    CHECK(elapsed >= 250 && elapsed < 3000);

    long pid = -1;
    FILE *f  = fopen(pid_path, "r");
    CHECK(f != NULL);
    if (f) {
      if (fscanf(f, "%ld", &pid) != 1)
        pid = -1;
      fclose(f);
    }
    CHECK(pid > 0);
    if (pid > 0)
      CHECK(kill((pid_t) pid, 0) == -1 && errno == ESRCH);
    unlink(pid_path);
  }

  /* Backgrounded descendant must not outlive a timeout either. */
  {
    char pid_path[]    = "/tmp/tutu_cmd_runner_pid_XXXXXX";
    char bg_path[]     = "/tmp/tutu_cmd_runner_bg_XXXXXX";
    int  fd            = mkstemp(pid_path);
    int  bg_fd         = mkstemp(bg_path);
    CHECK(fd >= 0 && bg_fd >= 0);
    if (fd >= 0)
      close(fd);
    if (bg_fd >= 0)
      close(bg_fd);

    char script[384];
    snprintf(script, sizeof(script), "sleep 5 & echo $! > %s; echo $$ > %s; wait", bg_path, pid_path);
    char *argv[] = {"/bin/sh", "-c", script, NULL};

    resp_len = 0;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t0) == 0);
    int rc = run_command(resp, &resp_len, sizeof(resp), argv, NULL, 0, 300);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &t1) == 0);
    CHECK(rc == -ETIMEDOUT);
    long elapsed = elapsed_ms(&t0, &t1);
    CHECK(elapsed >= 250 && elapsed < 3000);

    long pid = -1, bg_pid = -1;
    FILE *f  = fopen(pid_path, "r");
    CHECK(f != NULL);
    if (f) {
      if (fscanf(f, "%ld", &pid) != 1)
        pid = -1;
      fclose(f);
    }
    f = fopen(bg_path, "r");
    CHECK(f != NULL);
    if (f) {
      if (fscanf(f, "%ld", &bg_pid) != 1)
        bg_pid = -1;
      fclose(f);
    }
    CHECK(pid > 0 && bg_pid > 0);
    if (pid > 0)
      CHECK(kill((pid_t) pid, 0) == -1 && errno == ESRCH);
    if (bg_pid > 0) {
      for (int i = 0; i < 50; i++) {
        if (kill((pid_t) bg_pid, 0) == -1 && errno == ESRCH)
          break;
        usleep(10000);
      }
      CHECK(kill((pid_t) bg_pid, 0) == -1 && errno == ESRCH);
    }
    unlink(pid_path);
    unlink(bg_path);
  }

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
