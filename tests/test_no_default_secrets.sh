#!/usr/bin/env bash
set -euo pipefail

repo_root="${1:?usage: test_no_default_secrets.sh <repo_root>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Known placeholder/default secrets must not remain in shipped scripts/templates/docs.
if grep -rn "testpassword\|LC2N0lx5_Kq6l\.6l" \
  "$repo_root/contrib" \
  "$repo_root/docs/xray_kcptun.md" \
  "$repo_root/docs/xray_kcptun_zh-CN.md" >/dev/null; then
  echo "found leftover default secret" >&2
  exit 1
fi

# Shell scripts must refuse to run without the secret set.
if env -u PSK bash "$repo_root/contrib/scripts/sync_tutu_ip_by_tuserver.sh" >/dev/null 2>"$tmp/err"; then
  echo "sync script ran without PSK" >&2
  exit 1
fi
grep -q "PSK environment variable is required" "$tmp/err"

if env -u KEY sh "$repo_root/contrib/scripts/start_kcptun_client.sh" >/dev/null 2>"$tmp/err2"; then
  echo "kcptun script ran without KEY" >&2
  exit 1
fi
grep -q "KEY environment variable is required" "$tmp/err2"

# systemd unit must take PSK from the environment file, not a hardcoded value.
grep -q -- "--psk=\${TUTUICMPTUNNEL_PSK}" "$repo_root/contrib/etc/systemd/system/tutuicmptunnel-tuctl-server.service"

# Docs generator must use a CSPRNG.
grep -q "secrets.choice" "$repo_root/docs/xray_kcptun.md"
grep -q "secrets.choice" "$repo_root/docs/xray_kcptun_zh-CN.md"

echo "ok"
