#!/usr/bin/env bash
set -euo pipefail

server="${1:?usage: test_server_rl_options.sh <tuctl_server>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Zero rate/burst values must be rejected.
for opt in --global-rate --global-burst --per-ip-rate --per-ip-burst; do
  if "$server" -k 12345678 "$opt" 0 >"$tmp/out" 2>"$tmp/err"; then
    echo "$opt 0 unexpectedly accepted" >&2
    exit 1
  fi
  grep -q "Value must be > 0" "$tmp/err" || {
    echo "$opt 0 missing validation error" >&2
    cat "$tmp/err" >&2
    exit 1
  }
done

# Valid rate options must be accepted (fail later at an unbindable address).
if "$server" -k 12345678 --global-rate 25 --global-burst 50 --per-ip-rate 12 --per-ip-burst 24 \
  --bind 192.0.2.1 --port 14801 >"$tmp/out" 2>"$tmp/err"; then
  echo "server unexpectedly started on TEST-NET address" >&2
  exit 1
fi
grep -q "cannot create and bind socket" "$tmp/err" || {
  echo "valid rate options were rejected before bind" >&2
  cat "$tmp/err" >&2
  exit 1
}

echo "ok"
