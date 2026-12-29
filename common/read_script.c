#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "log.h"
#include "read_script.h"
#include "try.h"
#include "tuparser.h"

int64_t file_tell64(FILE *stream) {
#ifdef _WIN32
  __int64 pos = _ftelli64(stream);
  if (pos < 0)
    return -1;
  return (int64_t) pos;
#else
  off_t pos = ftello(stream);
  if (pos < 0)
    return -1;
  return (int64_t) pos;
#endif
}

int fread_safe(void *ptr, size_t size, size_t nmemb, FILE *stream, size_t *read) {
  int    err;
  size_t n = fread(ptr, size, nmemb, stream);

  if (ferror(stream)) {
    err = -errno;
    goto out;
  }

  if (read)
    *read = n;
  err = 0;

out:
  return err;
}

static int read_stdin_script(size_t max_size, char **out, size_t *out_len) {
  int    err = -1;
  char  *buf = NULL;
  size_t n   = 0;
  size_t size = 0;
  /* 缓冲最多允许存 max_size + 1 字节：第 max_size+1 个字节一旦出现即可判定超限，
   * 恰好 max_size 字节时也能靠下一次 fread 返回 0（EOF）正常结束。 */
  size_t max_read = max_size + 1;
  size_t cap      = 4096;

  *out = NULL;
  if (out_len)
    *out_len = 0;

  if (cap > max_read)
    cap = max_read;

  for (buf = try2_p(malloc(cap + 1), "malloc failed");; size += n) {
    if (size == cap) {
      size_t new_cap = cap * 2;
      char  *tmp;

      if (size == max_read) {
        err = -EFBIG;
        log_error("script too large: > %zu bytes (max %zu)", max_size, max_size);
        goto err_cleanup;
      }
      if (new_cap < cap) {
        err = -EOVERFLOW;
        goto err_cleanup;
      }
      if (new_cap > max_read)
        new_cap = max_read;
      tmp = try2_p(realloc(buf, new_cap + 1), "realloc failed");
      buf = tmp;
      cap = new_cap;
    }
    try2(fread_safe(buf + size, 1, cap - size, stdin, &n), "fread: %s", strret);
    if (!n)
      break;
  }
  buf[size] = '\0';

  *out = buf;
  if (out_len)
    *out_len = size;
  err = 0;

err_cleanup:
  if (err)
    free(buf);
  return err;
}

int read_script(const char *path, size_t max_size, char **out, size_t *out_len) {
  FILE   *fp  = NULL;
  char   *buf = NULL;
  int     err = -1;
  size_t  n   = 0;
  size_t  size = 0;
  int64_t file_size;

  if (out)
    *out = NULL;
  if (out_len)
    *out_len = 0;

  if (max_size == 0 || max_size > READ_SCRIPT_MAX_SIZE)
    max_size = READ_SCRIPT_MAX_SIZE;

  if (!strcmp(path, "-"))
    return read_stdin_script(max_size, out, out_len);

  fp = try2_p(fopen(path, "rb"), "fopen: %s: %s", path, strret);
  try2_e(fseek(fp, 0, SEEK_END), "fseek: %s", strret);
  file_size = file_tell64(fp);
  if (file_size < 0 || file_size > INT32_MAX) {
    err = -EOVERFLOW;
    goto err_cleanup;
  }
  if ((uint64_t) file_size > max_size) {
    err = -EFBIG;
    log_error("script too large: %zu bytes (max %zu)", (size_t) file_size, max_size);
    goto err_cleanup;
  }
  try2_e(fseek(fp, 0, SEEK_SET), "fseek: %s", strret);

  size = (size_t) file_size;
  buf  = try2_p(malloc(size + 1), "malloc failed");
  try2(fread_safe(buf, 1, size, fp, &n), "fread: %s", strret);
  if (n != size) {
    err = -EIO;
    if (feof(fp))
      log_error("fread: unexpected EOF (%zu of %zu bytes read)", n, size);
    else
      log_error("fread: short read but not EOF? (%zu of %zu bytes read)", n, size);
    goto err_cleanup;
  }
  buf[n] = '\0';

  *out = buf;
  if (out_len)
    *out_len = n;
  err = 0;

err_cleanup:
  if (err && buf)
    free(buf);
  if (fp)
    fclose(fp);
  if (err) {
    if (out)
      *out = NULL;
    if (out_len)
      *out_len = 0;
  }
  return err;
}

// vim: set sw=2 ts=2 expandtab:
