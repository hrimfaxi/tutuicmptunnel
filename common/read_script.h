#pragma once

#include <stdint.h>
#include <stdio.h>

int64_t file_tell64(FILE *stream);
int     fread_safe(void *ptr, size_t size, size_t nmemb, FILE *stream, size_t *read);
/* 通用脚本读取硬上限（128 MiB），仅用于防止无界输入耗尽内存；
 * 业务/协议自身的脚本大小限制（如 tuctl_client 的 MAX_PT_SIZE - 1）由调用方自行检查。 */
#define READ_SCRIPT_MAX_SIZE ((size_t) (128U * 1024U * 1024U))

/* 读取脚本到 *out（NUL 结尾）。实际允许的最大字节数为 max_size 与 READ_SCRIPT_MAX_SIZE
 * 的较小值（max_size 为 0 时取 READ_SCRIPT_MAX_SIZE）；
 * 超出上限或短读时返回负错误码、释放缓冲并令 *out = NULL（*out_len 清零）。 */
int     read_script(const char *path, size_t max_size, char **out, size_t *out_len);

// vim: set sw=2 ts=2 expandtab :
