#!/usr/bin/env bash
set -euo pipefail

lib="${1:?usage: test_tucrypto_no_main.sh <libtucrypto>}"
syms="$(nm -g --defined-only "$lib")"

printf '%s\n' "$syms" | grep -Eq ' [Tt] _?tucrypto_memzero$' || {
  echo "missing expected tucrypto symbols in $lib" >&2
  exit 1
}

if printf '%s\n' "$syms" | grep -Eq ' [TtWw] _?main$'; then
  echo "libtucrypto must not export main()" >&2
  printf '%s\n' "$syms" | grep -E ' [TtWw] _?main$' >&2
  exit 1
fi

echo "ok"
