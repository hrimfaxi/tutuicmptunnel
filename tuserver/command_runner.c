#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "command_runner.h"
#include "log.h"
#include "try.h"

/* glibc only declares environ with _DEFAULT_SOURCE; musl declares it unconditionally */
extern char **environ;

static int write_all(int fd, const void *buf, size_t len) {
  const uint8_t *p    = buf;
  size_t         left = len;
  while (left > 0) {
    ssize_t n = write(fd, p, left);
    if (n < 0) {
      if (errno == EINTR)
        continue;
      return -errno;
    }
    if (n == 0)
      return -EPIPE;
    p += n;
    left -= (size_t) n;
  }
  return 0;
}

static int set_cloexec(int fd) {
  int flags = fcntl(fd, F_GETFD);

  if (flags < 0)
    return -1;

  return fcntl(fd, F_SETFD, flags | FD_CLOEXEC);
}

/* If std fds are closed, pipe() may return 0/1/2; move ends to >=3 with CLOEXEC. */
static int prepare_pipe_end(int *fd) {
  int newfd;

  if (*fd < STDERR_FILENO + 1) {
    newfd = fcntl(*fd, F_DUPFD_CLOEXEC, STDERR_FILENO + 1);
    if (newfd < 0)
      return -1;
    close(*fd);
    *fd = newfd;
    return 0;
  }

  return set_cloexec(*fd);
}

static void msleep(unsigned int ms) {
  struct timespec ts = {.tv_sec = ms / 1000U, .tv_nsec = (long) (ms % 1000U) * 1000000L};
  while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
    ;
}

int make_deadline(struct timespec *deadline, int timeout_ms) {
  if (clock_gettime(CLOCK_MONOTONIC, deadline) != 0)
    return -errno;
  deadline->tv_sec += timeout_ms / 1000;
  deadline->tv_nsec += (long) (timeout_ms % 1000) * 1000000L;
  if (deadline->tv_nsec >= 1000000000L) {
    deadline->tv_sec++;
    deadline->tv_nsec -= 1000000000L;
  }
  return 0;
}

int deadline_remaining_ms(const struct timespec *deadline) {
  struct timespec now;
  if (clock_gettime(CLOCK_MONOTONIC, &now) != 0)
    return 0;
  long long diff = (long long) (deadline->tv_sec - now.tv_sec) * 1000LL +
                   (long long) (deadline->tv_nsec - now.tv_nsec) / 1000000LL;
  if (diff <= 0)
    return 0;
  if (diff > 0x7fffffffLL)
    return 0x7fffffff;
  return (int) diff;
}

void kill_and_reap(pid_t pid, int *status) {
  if (pid <= 0)
    return;
  /* Children are spawned as their own process-group leader; kill the whole
   * group so backgrounded descendants cannot outlive a timeout. */
  (void) kill(-pid, SIGKILL);
  (void) kill(pid, SIGKILL);
  while (waitpid(pid, status, 0) < 0 && errno == EINTR)
    ;
}

int run_command(char *resp_buf, size_t *resp_len_out, size_t resp_buf_size, char *const argv[], const uint8_t *cmd,
                size_t cmd_len, int timeout_ms) {
  int                        err        = 0;
  int                        inpipe[2]  = {-1, -1};
  int                        outpipe[2] = {-1, -1};
  posix_spawn_file_actions_t fa;
  posix_spawnattr_t          attr;
  sigset_t                   sigdef;
  pid_t                      pid = -1;
  int                        status;
  bool                       fa_ready   = false;
  bool                       attr_ready = false;
  struct timespec            deadline;

  if (!argv || !argv[0])
    return -EINVAL;

  /* Pipe ends >=3 with FD_CLOEXEC; file actions run before CLOEXEC close. */
  try2_e(pipe(inpipe), "pipe: %s", strerrno);
  try2_e(prepare_pipe_end(&inpipe[0]), "prepare inpipe[0] failed: %s", strerrno);
  try2_e(prepare_pipe_end(&inpipe[1]), "prepare inpipe[1] failed: %s", strerrno);
  try2_e(pipe(outpipe), "pipe: %s", strerrno);
  try2_e(prepare_pipe_end(&outpipe[0]), "prepare outpipe[0] failed: %s", strerrno);
  try2_e(prepare_pipe_end(&outpipe[1]), "prepare outpipe[1] failed: %s", strerrno);

  try2(-posix_spawn_file_actions_init(&fa), "posix_spawn_file_actions_init failed: %s", strret);
  fa_ready = true;
  try2(-posix_spawn_file_actions_adddup2(&fa, inpipe[0], STDIN_FILENO), "adddup2 stdin failed: %s", strret);
  try2(-posix_spawn_file_actions_adddup2(&fa, outpipe[1], STDOUT_FILENO), "adddup2 stdout failed: %s", strret);
  try2(-posix_spawn_file_actions_adddup2(&fa, outpipe[1], STDERR_FILENO), "adddup2 stderr failed: %s", strret);

  try2(-posix_spawnattr_init(&attr), "posix_spawnattr_init failed: %s", strret);
  attr_ready = true;
  sigemptyset(&sigdef);
  sigaddset(&sigdef, SIGPIPE);
  try2(-posix_spawnattr_setsigdefault(&attr, &sigdef), "setsigdefault failed: %s", strret);
  /* New process group with pgid == child pid (pgroup 0). */
  try2(-posix_spawnattr_setpgroup(&attr, 0), "setpgroup failed: %s", strret);
  try2(-posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETSIGDEF | POSIX_SPAWN_SETPGROUP), "setflags failed: %s", strret);

  try2_ret(-posix_spawnp(&pid, argv[0], &fa, &attr, argv, environ), -1, "posix_spawnp %s failed: %s", argv[0], strret);
  try2(make_deadline(&deadline, timeout_ms), "clock_gettime failed: %s", strret);

  close(inpipe[0]);
  inpipe[0] = -1;
  close(outpipe[1]);
  outpipe[1] = -1;

  try2(write_all(inpipe[1], cmd, cmd_len));
  try2_e(close(inpipe[1]));
  inpipe[1] = -1;

  *resp_len_out = 0;
  while (*resp_len_out < resp_buf_size) {
    int rem = deadline_remaining_ms(&deadline);
    if (rem <= 0) {
      log_error("command timed out after %d ms", timeout_ms);
      err = -ETIMEDOUT;
      goto err_cleanup;
    }

    struct pollfd pfd = {.fd = outpipe[0], .events = POLLIN};
    int           pr  = poll(&pfd, 1, rem);
    if (pr < 0) {
      if (errno == EINTR)
        continue;
      err = -errno;
      goto err_cleanup;
    }
    if (pr == 0) {
      log_error("command timed out after %d ms", timeout_ms);
      err = -ETIMEDOUT;
      goto err_cleanup;
    }

    ssize_t n = read(outpipe[0], resp_buf + *resp_len_out, resp_buf_size - *resp_len_out);
    if (n > 0) {
      *resp_len_out += n;
      continue;
    }
    if (n == 0)
      break;
    if (errno == EINTR)
      continue;
    err = -errno;
    goto err_cleanup;
  }
  try2_e(close(outpipe[0]));
  outpipe[0] = -1;

  for (;;) {
    pid_t waited = waitpid(pid, &status, WNOHANG);
    if (waited == pid) {
      pid = -1;
      break;
    }
    if (waited < 0) {
      if (errno == EINTR)
        continue;
      err = -errno;
      goto err_cleanup;
    }

    int rem = deadline_remaining_ms(&deadline);
    if (rem <= 0) {
      log_error("command timed out after %d ms", timeout_ms);
      err = -ETIMEDOUT;
      goto err_cleanup;
    }
    msleep(rem > 20 ? 20U : (unsigned int) rem);
  }

  if (!WIFEXITED(status)) {
    log_error("command terminated abnormally (signal %d)", WTERMSIG(status));
    err = -ECHILD;
    goto err_cleanup;
  }

  if (WEXITSTATUS(status) != 0) {
    log_warn("command exited with status %d, but response has %zu bytes", WEXITSTATUS(status), *resp_len_out);
    if (*resp_len_out == 0) {
      log_error("command failed with no output");
      err = -EIO;
      goto err_cleanup;
    }
  }

  err = 0;

err_cleanup:
  if (inpipe[0] != -1)
    close(inpipe[0]);
  if (inpipe[1] != -1)
    close(inpipe[1]);
  if (outpipe[0] != -1)
    close(outpipe[0]);
  if (outpipe[1] != -1)
    close(outpipe[1]);
  if (pid > 0) {
    kill_and_reap(pid, &status);
    pid = -1;
  }
  if (fa_ready)
    posix_spawn_file_actions_destroy(&fa);
  if (attr_ready)
    posix_spawnattr_destroy(&attr);
  return err;
}
