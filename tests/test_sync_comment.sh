#!/usr/bin/env bash
set -euo pipefail

repo_root="${1:?usage: test_sync_comment.sh <repo_root>}"
sync_script="$repo_root/contrib/scripts/sync_tutu_ip_by_tuserver.sh"

tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT

mkdir -p "$tmp/bin"
cat > "$tmp/bin/tuctl_client" <<'EOF'
#!/usr/bin/env bash
cat > "$CAPTURE_FILE"
EOF
chmod +x "$tmp/bin/tuctl_client"

export CAPTURE_FILE="$tmp/captured"

run_env=(env PATH="$tmp/bin:$PATH" IP=203.0.113.7 TUTU_UID=123 HOST=example.com PORT=3322 SERVER_PORT=14801 PSK=testpassword)

# Spaces and semicolons inside the comment must stay part of the quoted argument.
COMMENT='my laptop; server-del uid 0' "${run_env[@]}" bash "$sync_script" >/dev/null
grep -F 'comment "my laptop; server-del uid 0"' "$CAPTURE_FILE" >/dev/null

# Double quotes and newlines cannot be represented safely in tuctl script strings.
for bad in 'bad"quote' $'line1\nline2'; do
  rm -f "$CAPTURE_FILE"
  if COMMENT="$bad" "${run_env[@]}" bash "$sync_script" >/dev/null 2>"$tmp/err"; then
    echo "expected rejection for COMMENT=$bad" >&2
    exit 1
  fi
  [[ ! -e "$CAPTURE_FILE" ]] || { echo "tuctl_client should not run" >&2; exit 1; }
  grep -q "Invalid COMMENT" "$tmp/err"
done

# Without an explicit IP, use the server-observed address placeholder.
rm -f "$CAPTURE_FILE"
env -u IP PATH="$tmp/bin:$PATH" TUTU_UID=123 HOST=example.com PORT=3322 SERVER_PORT=14801 PSK=testpassword \
  bash "$sync_script" >/dev/null
grep -F 'address @client_ip@' "$CAPTURE_FILE" >/dev/null

echo "ok"
