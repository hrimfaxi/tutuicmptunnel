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

# Global option parsing must stop at the subcommand: an argument that starts
# with '-' (here a comment value) must reach the subcommand parser intact.
if "$tuctl" server-add uid 1 address 127.0.0.1 comment -foo >"$tmp/out" 2>"$tmp/err"; then
  echo "server-add with missing port unexpectedly succeeded" >&2
  exit 1
fi
if grep -q "invalid option" "$tmp/err"; then
  echo "getopt swallowed subcommand argument -foo" >&2
  cat "$tmp/err" >&2
  exit 1
fi
grep -q "uid, address and port must be specified" "$tmp/err"

# Global flags documented as subcommand [OPTIONS] must still be accepted after
# the subcommand name (e.g. tuctl server-add -4 ...).
if "$tuctl" server-add -4 uid 1 address 127.0.0.1 >"$tmp/out" 2>"$tmp/err"; then
  echo "server-add with missing port unexpectedly succeeded" >&2
  exit 1
fi
if grep -q 'unknown keyword "-4"' "$tmp/err"; then
  echo "subcommand rejected global flag -4" >&2
  cat "$tmp/err" >&2
  exit 1
fi
grep -q "uid, address and port must be specified" "$tmp/err"

if "$tuctl" server-add -n uid 1 address 127.0.0.1 >"$tmp/out" 2>"$tmp/err"; then
  echo "server-add with missing port unexpectedly succeeded" >&2
  exit 1
fi
grep -q "using numeric output for UIDs" "$tmp/err"
grep -q "uid, address and port must be specified" "$tmp/err"

echo "ok"
