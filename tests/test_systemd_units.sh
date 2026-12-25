#!/usr/bin/env bash
set -euo pipefail

repo_root="${1:?usage: test_systemd_units.sh <repo_root>}"
found=0

for unit in "$repo_root"/contrib/etc/systemd/system/*.service; do
  [[ -f "$unit" ]] || continue
  found=1
  while IFS= read -r line; do
    if [[ "$line" != EnvironmentFile=-* ]]; then
      echo "$unit: EnvironmentFile must tolerate a missing file (use '-')" >&2
      cat -n "$unit" >&2
      exit 1
    fi
  done < <(grep '^EnvironmentFile=' "$unit" || true)
done

[[ "$found" -eq 1 ]] || { echo "no service units found" >&2; exit 1; }

echo "ok"
