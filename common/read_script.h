#pragma once

#include <stdint.h>
#include <stdio.h>

int64_t file_tell64(FILE *stream);
int     fread_safe(void *ptr, size_t size, size_t nmemb, FILE *stream, size_t *read);
/* 读取脚本到 *out（NUL 结尾）。max_size 为允许的最大字节数（0 表示不限制）；
 * 超出 max_size 或短读时返回负错误码、释放缓冲并令 *out = NULL（*out_len 清零）。 */
int     read_script(const char *path, size_t max_size, char **out, size_t *out_len);

// vim: set sw=2 ts=2 expandtab :
