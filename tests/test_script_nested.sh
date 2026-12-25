#!/usr/bin/env bash
set -euo pipefail

tuctl="${1:?usage: test_script_nested.sh <tuctl>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

cat > "$tmp/outer.tuctl" <<'EOF'
version
script /etc/hosts
version
EOF

if "$tuctl" script "$tmp/outer.tuctl" >"$tmp/out" 2>"$tmp/err"; then
  echo "nested script unexpectedly succeeded" >&2
  exit 1
fi

grep -q "nested 'script' command is not supported" "$tmp/err"
if [[ "$(grep -c 'https://github.com/hrimfaxi' "$tmp/out")" -ne 2 ]]; then
  echo "outer script did not continue after rejecting nested script" >&2
  cat "$tmp/out" >&2
  exit 1
fi

echo "ok"
