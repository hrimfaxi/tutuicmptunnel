#!/usr/bin/env bash
# 验证 tuctl unload 尽力清理：即使接口卸载步骤报错（例如非 root 下没有 CAP_NET_ADMIN，
# 或网卡上根本没建 clsact qdisc），也必须继续走到解 pin（unauto_pin）步骤，而不是中途 try2 跳出。
set -euo pipefail

tuctl_bin="${1:?usage: test_unload_unpins.sh <tuctl>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# 用真实存在的 lo 接口测试（non-root 下 detach 会失败返回 -EPERM，unauto_pin 会尝试 unlink/rmdir）。
rc=0
"$tuctl_bin" unload iface lo iface definitely_missing_iface_0 >"$tmp/out" 2>"$tmp/err" || rc=$?

# 旧实现：ingress/egress detach 第一个失败就 goto err_cleanup，stderr 出现 "Error detach_tc_bpf" / "Error detach_xdp"
# 且永远不会出现 unauto_pin 尝试。
if grep -Eq "Error (detach_tc_bpf|detach_xdp)" "$tmp/err"; then
  echo "unload aborted early on detach error instead of best-effort cleanup:" >&2
  cat "$tmp/err" >&2
  exit 1
fi

# 验证非法接口也没有中断后续处理（后面第二个真实/不存在的接口警告 + unauto_pin 尝试都执行）。
# 非 root 时 /sys/fs/bpf/tutuicmptunnel rmdir 会失败 EACCES，从而打出 "unauto_pin failed"，
# 这恰好证明执行流走到了 unauto_pin()。
if [ "$(id -u)" -ne 0 ] && ! grep -q "unauto_pin failed" "$tmp/err"; then
  echo "unload never reached unauto_pin under non-root failure injection:" >&2
  cat "$tmp/err" >&2
  exit 1
fi

echo "ok"
