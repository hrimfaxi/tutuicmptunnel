#!/usr/bin/env bash
set -euo pipefail

tuctl="${1:?usage: test_tuctl_ui.sh <tuctl>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# Usage must no longer advertise obsolete icmp-id/sport options.
if "$tuctl" server-add help >"$tmp/usage" 2>&1; then
  echo "server-add help unexpectedly succeeded" >&2
  exit 1
fi
if grep -q "icmp-id\|sport" "$tmp/usage"; then
  echo "obsolete keyword still advertised" >&2
  cat "$tmp/usage" >&2
  exit 1
fi

# Old scripts passing icmp-id must still parse it (ignored) and fail later on
# missing required arguments rather than unknown keyword.
if "$tuctl" server-add icmp-id 42 >"$tmp/out" 2>"$tmp/err"; then
  echo "server-add with missing args unexpectedly succeeded" >&2
  exit 1
fi
grep -q "ignore obsolete icmp-id keyword" "$tmp/err"
grep -q "uid, address and port must be specified" "$tmp/err"

echo "ok"
