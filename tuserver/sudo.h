#pragma once

#include <stdbool.h>
#include <sys/types.h>

/*
 * tuctl_server normally runs as root (systemd service); wrapping ktuctl in
 * sudo is only needed when started unprivileged and sudo is not disabled via
 * TUTUICMPTUNNEL_DISABLE_SUDO.
 */
static inline bool tuctl_should_use_sudo(bool sudo_enabled, uid_t euid) {
  return sudo_enabled && euid != 0;
}

// vim: set sw=2 ts=2 expandtab:
