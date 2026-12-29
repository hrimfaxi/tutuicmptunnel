#!/usr/bin/env bash
set -euo pipefail

tuctl_bin="${1:?usage: test_client_del_args.sh <tuctl>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# client-del 缺少 address 或 uid 时，必须在触碰任何 BPF map 之前就报错并打印 usage，
# 而不是先去 bpf_obj_get(config_map)（非 root 下会报 EACCES，旧版本对 ABI 不符的 map 甚至会栈溢出）。
check_missing_args() {
  local rc=0
  "$tuctl_bin" client-del "$@" >"$tmp/out" 2>"$tmp/err" || rc=$?

  if [ "$rc" -eq 0 ] || [ "$rc" -eq 134 ] || [ "$rc" -eq 139 ]; then
    echo "unexpected exit code $rc for: client-del $*" >&2
    cat "$tmp/err" >&2
    exit 1
  fi
  if ! grep -q "UID and address must be specified" "$tmp/err" ||
     grep -Eq "bpf_obj_get|stack smashing" "$tmp/err"; then
    echo "wrong error path for: client-del $*" >&2
    cat "$tmp/err" >&2
    exit 1
  fi
}

check_missing_args
check_missing_args uid 105
check_missing_args address 127.0.0.1

echo "ok"
