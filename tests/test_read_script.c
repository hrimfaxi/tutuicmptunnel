#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "read_script.h"

static int failures;
static int inject_short_read;
static int inject_eof_short_read;

size_t __real_fread(void *ptr, size_t size, size_t nmemb, FILE *stream);

size_t __wrap_fread(void *ptr, size_t size, size_t nmemb, FILE *stream) {
  if (inject_short_read && nmemb > 0)
    return __real_fread(ptr, size, nmemb - 1, stream);
  if (inject_eof_short_read && nmemb > 0) {
    char dummy;
    size_t n = __real_fread(ptr, size, nmemb, stream);
    if (n == nmemb) {
      __real_fread(&dummy, 1, 1, stream); /* 读到 EOF，置上 feof 标志 */
      return n - 1;
    }
    return n;
  }
  return __real_fread(ptr, size, nmemb, stream);
}

#define CHECK(cond)                                                                                                            \
  do {                                                                                                                         \
    if (!(cond)) {                                                                                                             \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond);                                                          \
      failures++;                                                                                                              \
    }                                                                                                                          \
  } while (0)

static void test_file_limits(void) {
  char   path[]  = "/tmp/test_read_script_XXXXXX";
  char  *content = (char *) 1;
  size_t len     = 999;
  int    fd      = mkstemp(path);

  CHECK(fd >= 0);
  if (fd >= 0) {
    const char msg[] = "server\n";
    CHECK(write(fd, msg, sizeof(msg) - 1) == (ssize_t) (sizeof(msg) - 1));
    close(fd);

    CHECK(read_script(path, sizeof(msg) - 1, &content, &len) == 0);
    CHECK(len == sizeof(msg) - 1);
    CHECK(content && strcmp(content, msg) == 0);
    free(content);
    content = NULL;
    len     = 0;

    /* max_size 比实际小 1 字节：应拒绝且不返回部分缓冲 */
    content = (char *) 1;
    len     = 999;
    CHECK(read_script(path, sizeof(msg) - 2, &content, &len) == -EFBIG);
    CHECK(content == NULL);
    CHECK(len == 0);

    /* max_size = 0 使用默认 128 MiB 上限，不再限制 1379 字节 */
    CHECK(read_script(path, 0, &content, &len) == 0);
    CHECK(len == sizeof(msg) - 1);
    free(content);
    content = NULL;

    /* 短读（文件长度未变但提前读到 EOF）必须报错而非返回截断脚本 */
    inject_short_read = 1;
    CHECK(read_script(path, 0, &content, &len) != 0);
    CHECK(content == NULL);
    CHECK(len == 0);
    inject_short_read = 0;

    /* 提前 EOF 导致的短读（feof 分支）同样报 -EIO */
    inject_eof_short_read = 1;
    CHECK(read_script(path, 0, &content, &len) == -EIO);
    CHECK(content == NULL);
    CHECK(len == 0);
    inject_eof_short_read = 0;

    /* 稀疏文件验证 128 MiB 默认上限与超过 128 MiB 的 max_size 收敛 */
    int wfd = open(path, O_WRONLY);
    CHECK(wfd >= 0 && ftruncate(wfd, (off_t) READ_SCRIPT_MAX_SIZE + 1) == 0);
    if (wfd >= 0)
      close(wfd);
    content = (char *) 1;
    len     = 999;
    CHECK(read_script(path, 0, &content, &len) == -EFBIG);
    CHECK(content == NULL && len == 0);
    CHECK(read_script(path, READ_SCRIPT_MAX_SIZE * 2, &content, &len) == -EFBIG);
    CHECK(content == NULL && len == 0);

    unlink(path);
  }

  content = (char *) 1;
  len     = 999;
  CHECK(read_script("/nonexistent/tutuicmptunnel_missing_script", 0, &content, &len) == -ENOENT);
  CHECK(content == NULL);
  CHECK(len == 0);

  int fds[2];
  CHECK(pipe(fds) == 0);
  if (fds[0] >= 0) {
    char proc_path[64];
    snprintf(proc_path, sizeof(proc_path), "/proc/self/fd/%d", fds[0]);
    CHECK(read_script(proc_path, 0, &content, &len) == -ESPIPE);
    CHECK(content == NULL);
    close(fds[0]);
    close(fds[1]);
  }
}

/* 用 freopen 重开 stdin 文件描述，避免多次调用间 stdio 内部缓冲残留串扰。 */
static int run_stdin_case(const char *data, size_t data_len, size_t max_size, int keep_writer_open, char **out,
                          size_t *out_len) {
  int fds[2];
  if (pipe(fds) != 0)
    return -1;
  if (write(fds[1], data, data_len) != (ssize_t) data_len) {
    close(fds[0]);
    close(fds[1]);
    return -1;
  }
  if (!keep_writer_open)
    close(fds[1]);

  char proc_path[64];
  snprintf(proc_path, sizeof(proc_path), "/proc/self/fd/%d", fds[0]);
  int rc = -1;
  if (freopen(proc_path, "r", stdin) != NULL)
    rc = read_script("-", max_size, out, out_len);
  if (keep_writer_open)
    close(fds[1]);
  close(fds[0]);
  return rc;
}

static void test_stdin_cases(void) {
  char        small[2048];
  char       *big         = NULL;
  char       *content     = NULL;
  size_t      len         = 0;
  const size_t limits[]   = { 4095, 4096, 4097 };

  memset(small, 'a', sizeof(small));

  int saved_stdin = dup(STDIN_FILENO);
  CHECK(saved_stdin >= 0);
  if (saved_stdin < 0)
    return;

  /* 普通短脚本走 stdin 正常读取 */
  CHECK(run_stdin_case("server\n", 7, 1379, 0, &content, &len) == 0);
  CHECK(len == 7 && content && strcmp(content, "server\n") == 0);
  free(content);

  /* 恰好 max_size 字节 + EOF：必须成功，不能因缓冲区满误判超限 */
  content = NULL;
  len     = 0;
  CHECK(run_stdin_case(small, 1379, 1379, 0, &content, &len) == 0);
  CHECK(len == 1379 && content && memcmp(content, small, 1379) == 0);
  free(content);

  /* 超过 max_size 且写端保持打开（不送 EOF）：应立即返回 -EFBIG 而非阻塞等待 EOF 或继续扩容 */
  content = (char *) 1;
  len     = 999;
  CHECK(run_stdin_case(small, 1380, 1379, 1, &content, &len) == -EFBIG);
  CHECK(content == NULL);
  CHECK(len == 0);

  /* max_size = 0 使用默认 128 MiB 上限：大于初始 4096 容量及大于 1379 的脚本均可正常读完 */
  content = NULL;
  len     = 0;
  big     = malloc(10000);
  CHECK(big != NULL);
  if (big) {
    memset(big, 'b', 10000);
    CHECK(run_stdin_case(big, 10000, 0, 0, &content, &len) == 0);
    CHECK(len == 10000 && content && memcmp(content, big, 10000) == 0);
    free(content);
  }

  /* 覆盖初始容量 4096 附近的倍增 + realloc 扩容与 max_read 截断路径 */
  for (size_t i = 0; big && i < sizeof(limits) / sizeof(limits[0]); ++i) {
    size_t m = limits[i];
    content  = NULL;
    len      = 0;
    CHECK(run_stdin_case(big, m, m, 0, &content, &len) == 0);
    CHECK(len == m && content && memcmp(content, big, m) == 0);
    free(content);

    content = (char *) 1;
    len     = 999;
    CHECK(run_stdin_case(big, m + 1, m, 1, &content, &len) == -EFBIG);
    CHECK(content == NULL && len == 0);
  }
  free(big);

  CHECK(dup2(saved_stdin, STDIN_FILENO) >= 0);
  close(saved_stdin);
}

int main(void) {
  test_file_limits();
  test_stdin_cases();

  if (failures) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }

  puts("ok");
  return 0;
}
