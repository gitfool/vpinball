#!/usr/bin/env bash
# Run fit-batch.sh --apply per table from NAMES_FILE under RUN_ID; stop after the first window-size mismatch.
# Usage: run-until-mismatch.sh RUN_ID NAMES_FILE
eval "$(/opt/homebrew/bin/brew shellenv)"
D=$(cd "$(dirname "$0")" && pwd); run=$1; list=$2; ok=0
while IFS= read -r n; do
  [ -z "$n" ] && continue
  printf '%s\n' "$n" >/tmp/one-$run.txt
  "$D/fit-batch.sh" --apply --run-id "$run" --names-file /tmp/one-$run.txt
  h=$(jq -r '.result.container.h' "$D/work/results/$run/$n.json")
  if [ "$h" != 1084 ]; then echo "STOP mismatch at: $n (h=$h) settled=$ok"; exit 9; fi
  ok=$((ok+1))
done <"$list"
echo "DONE settled=$ok"
