#pragma once

#include <stddef.h>
#include <stdint.h>
#include <sys/types.h>
#include <time.h>

#define TUCTL_CMD_TIMEOUT_MS 30000

int  make_deadline(struct timespec *deadline, int timeout_ms);
int  deadline_remaining_ms(const struct timespec *deadline);
void kill_and_reap(pid_t pid, int *status);

/*
 * Spawn argv with stdin/stdout/stderr piped, write cmd to stdin, capture
 * stdout/stderr into resp_buf, and wait up to timeout_ms.  Returns 0 on
 * success, -ETIMEDOUT on timeout, or another negative error code.
 */
int run_command(char *resp_buf, size_t *resp_len_out, size_t resp_buf_size, char *const argv[], const uint8_t *cmd,
                size_t cmd_len, int timeout_ms);
