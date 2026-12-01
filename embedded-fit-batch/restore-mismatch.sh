#!/usr/bin/env bash
# Restore table inis from work/backups/RUN_ID for the names in FILE (LF), verifying equality ignoring CR.
# Usage: restore-mismatch.sh RUN_ID NAMES_FILE
eval "$(/opt/homebrew/bin/brew shellenv)"
set -u
D=$(cd "$(dirname "$0")" && pwd); T=/Volumes/Emulators/Pinball/Tables
run=$1; list=$2; bad=0
while IFS= read -r n; do
  [ -z "$n" ] && continue
  for b in "$D/work/backups/$run/$n"/*.ini*; do
    f=$(basename "$b"); dst="$T/$n/$f"
    if ! cmp -s <(tr -d '\r' <"$b") <(tr -d '\r' <"$dst"); then
      tr -d '\r' <"$b" >"$dst.tmp" && mv "$dst.tmp" "$dst" || { echo "FAIL $n/$f"; bad=1; continue; }
      cmp -s <(tr -d '\r' <"$b") <(tr -d '\r' <"$dst") && echo "restored $n/$f" || { echo "VERIFY FAIL $n/$f"; bad=1; }
    fi
  done
done <"$list"
exit $bad
