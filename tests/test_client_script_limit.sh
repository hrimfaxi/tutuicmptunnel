#!/usr/bin/env bash
set -euo pipefail

client="${1:?usage: test_client_script_limit.sh <tuctl_client>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# MAX_PT_SIZE - 1 = 1379 bytes fit; 1380 must be rejected before sending.
head -c 1380 /dev/zero | tr '\0' 'a' > "$tmp/big.script"

if "$client" psk 12345678 script "$tmp/big.script" >"$tmp/out" 2>"$tmp/err"; then
  echo "oversized script unexpectedly accepted" >&2
  exit 1
fi

grep -q "script too large: 1380 bytes (max 1379)" "$tmp/err" || {
  echo "missing size error" >&2
  cat "$tmp/err" >&2
  exit 1
}

echo "ok"
