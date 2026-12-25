#!/usr/bin/env bash
set -euo pipefail

tuctl="${1:?usage: test_script_parser.sh <tuctl>}"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

# CRLF line endings must not become part of the command word.
printf 'version\r\n' > "$tmp/crlf.script"
"$tuctl" script "$tmp/crlf.script" >"$tmp/out" 2>"$tmp/err"
grep -q 'https://github.com/hrimfaxi' "$tmp/out" || {
  echo "CRLF script failed to execute version" >&2
  cat "$tmp/err" >&2
  exit 1
}

# Lexer error (unterminated quote) must abort the script; later lines do not run.
cat > "$tmp/lexerr.script" <<'EOF'
version
"unterminated
version
EOF
if "$tuctl" script "$tmp/lexerr.script" >"$tmp/out" 2>"$tmp/err"; then
  echo "script with unterminated quote unexpectedly succeeded" >&2
  exit 1
fi
if [[ "$(grep -c 'https://github.com/hrimfaxi' "$tmp/out")" -ne 1 ]]; then
  echo "script did not abort after lexer error" >&2
  cat "$tmp/out" >&2
  exit 1
fi
grep -q "Unexpected character" "$tmp/err"

# Argument overflow must abort instead of executing a truncated command.
{
  printf 'version'
  for _ in $(seq 1 300); do printf ' a'; done
  printf '\nversion\n'
} > "$tmp/overflow.script"
if "$tuctl" script "$tmp/overflow.script" >"$tmp/out" 2>"$tmp/err"; then
  echo "script with too many arguments unexpectedly succeeded" >&2
  exit 1
fi
if [[ "$(grep -c 'https://github.com/hrimfaxi' "$tmp/out")" -ne 0 ]]; then
  echo "truncated command was executed after argument overflow" >&2
  cat "$tmp/out" >&2
  exit 1
fi
grep -q "Too many arguments" "$tmp/err"

echo "ok"
