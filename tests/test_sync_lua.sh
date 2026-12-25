#!/usr/bin/env bash
set -euo pipefail

lua_bin="${1:?usage: test_sync_lua.sh <lua> <sync_tutu_ip_smart.lua>}"
script="${2:?usage: test_sync_lua.sh <lua> <sync_tutu_ip_smart.lua>}"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

state="$tmp/state"
target="$tmp/target"
link="$tmp/link"

printf '203.0.113.5\n100\n' > "$state"
printf 'original\n' > "$target"
ln -s "$target" "$link"

STATE_FILE="$state" \
  COMMENT='my laptop; server-del uid 0' \
  SYNC_STATE_LINK="$link" \
  SYNC_STATE_TARGET="$target" \
  "$lua_bin" "$(dirname "$0")/test_sync_lua.lua" "$script"
