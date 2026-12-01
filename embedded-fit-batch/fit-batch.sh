#!/usr/bin/env bash
# Personal batch driver for the VPX -FitEmbedded / -FitEmbeddedDry command.
#
# Plays each table folder under the tables dir, one VPX instance at a time, fits the
# embedded Backglass and ScoreView, and records one result per table. Resumable: a table
# with a result file for the run id is skipped. Backs up every table ini and checksums it ignoring line endings.
#
# Usage:
#   fit-batch.sh (--dry-run | --apply) [options] [TABLE_FOLDER_NAME ...]
#
#   --dry-run          pass -FitEmbeddedDry (writes nothing)
#   --apply            pass -FitEmbedded (saves table overrides)
#   --start N          first table, 1-based, in alphabetical folder order (default 1)
#   --limit N          number of tables from --start (default: all)
#   --names-file FILE  run the folder names listed in FILE (one per line) instead of a range
#   NAME ...           run exactly these folder names (start/limit ignored)
#   --run-id ID        result/backup/report namespace (default: dry or apply)
#   --timeout SECS     per-table limit before SIGINT (default 120)
#   --grace SECS       wait after SIGINT, or after the result line, before the next SIGINT (default 30)
#   --redo             rerun tables that already have a result for this run id
#   --list             print the selected table names and exit
#   --report-only      rebuild the report for the run id and exit
#   --tables-dir DIR   default /Volumes/Emulators/Pinball/Tables
#   --work-dir DIR     default <script dir>/work (results/, logs/, backups/; gitignored)
#   --expect-container WxH  playfield window size the fits are valid for (default 1728x1084). macOS menu bar
#                      and Dock state change the window height, which changes every fit; a table that
#                      ran in another size is reported as error "window size", not as a fit (with --apply
#                      VPX has already saved that fit, so restore the table from work/backups and rerun it)
#   --bin PATH         VPinballX_BGFX binary (default: the tool-embedded-fit-batch worktree build)
#
# Output (run id ID):
#   work/results/ID/<name>.json   per-table result, written last (its presence means done)
#   work/logs/ID/<name>.log       console output of the run
#   work/backups/ID/<name>/       ini files as they were before the first run of this id
#   report-ID.tsv, report-ID.md   one row per table, plus summary counts
#
# Exit: 0 ok, 2 usage, 3 a VPinballX_BGFX session is already running, 4 a process ignored SIGINT.

eval "$(/opt/homebrew/bin/brew shellenv)"
set -u -o pipefail

SCRIPT_DIR=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
TABLES_DIR=/Volumes/Emulators/Pinball/Tables
WORK_DIR=$SCRIPT_DIR/work
VPX_BIN=/Users/sean/devel/vpinball/.worktrees/tool-embedded-fit-batch/build/VPinballX_BGFX.app/Contents/MacOS/VPinballX_BGFX
MODE=
START=1
LIMIT=0
TIMEOUT=120
GRACE=30
RUN_ID=
REDO=0
LIST_ONLY=0
REPORT_ONLY=0
NAMES_FILE=
EXPECT_CONTAINER=1728x1084
NAMES=()

usage() { gsed -n '2,/^$/{/^#/s/^# \{0,1\}//p}' "${BASH_SOURCE[0]}"; }
die() { echo "fit-batch: $*" >&2; exit "${2:-2}"; }

while [ $# -gt 0 ]; do
  case $1 in
    --dry-run) MODE=dry ;;
    --apply) MODE=apply ;;
    --start) START=${2:?}; shift ;;
    --limit) LIMIT=${2:?}; shift ;;
    --names-file) NAMES_FILE=${2:?}; shift ;;
    --run-id) RUN_ID=${2:?}; shift ;;
    --timeout) TIMEOUT=${2:?}; shift ;;
    --grace) GRACE=${2:?}; shift ;;
    --redo) REDO=1 ;;
    --list) LIST_ONLY=1 ;;
    --report-only) REPORT_ONLY=1 ;;
    --tables-dir) TABLES_DIR=${2:?}; shift ;;
    --work-dir) WORK_DIR=${2:?}; shift ;;
    --expect-container) EXPECT_CONTAINER=${2:?}; shift ;;
    --bin) VPX_BIN=${2:?}; shift ;;
    -h|--help) usage; exit 0 ;;
    --) shift; while [ $# -gt 0 ]; do NAMES+=("$1"); shift; done; break ;;
    -*) die "unknown option: $1" ;;
    *) NAMES+=("$1") ;;
  esac
  shift
done

[ -n "$MODE" ] || [ "$LIST_ONLY" = 1 ] || { [ "$REPORT_ONLY" = 1 ] && [ -n "$RUN_ID" ]; } || die "pass --dry-run or --apply"
RUN_ID=${RUN_ID:-$MODE}
case $START$LIMIT$TIMEOUT$GRACE in *[!0-9]*) die "--start/--limit/--timeout/--grace take whole numbers" ;; esac
[ "$START" -ge 1 ] || die "--start is 1-based"
command -v jq >/dev/null || die "jq not found"

RESULTS=$WORK_DIR/results/$RUN_ID
LOGS=$WORK_DIR/logs/$RUN_ID
BACKUPS=$WORK_DIR/backups/$RUN_ID
REPORT_TSV=$SCRIPT_DIR/report-$RUN_ID.tsv
REPORT_MD=$SCRIPT_DIR/report-$RUN_ID.md

# ---- report -------------------------------------------------------------------------

build_report() {
  local files=() f
  for f in "$RESULTS"/*.json; do [ -e "$f" ] && files+=("$f"); done
  [ ${#files[@]} -gt 0 ] || { echo "fit-batch: no results in $RESULTS" >&2; return 1; }
  {
    printf 'name\tyear\taspect\tbg_current\tbg_proposed\tbg_status\tsv_current\tsv_proposed\tsv_status\tnotes\tsaved_to\tini_unchanged\tseconds\n'
    jq -rs '
      def rect: if . == null then "-" else "\(.x),\(.y) \(.w)x\(.h)" end;
      sort_by(.name | ascii_downcase)[] | . as $r | ($r.result.windows // {}) as $w
      | [ $r.name,
          ($r.result.year // "-"),
          ($w.backglass.aspect // $w.scoreview.aspect // "-"),
          ($w.backglass.current | rect), ($w.backglass.proposed | rect), ($w.backglass.status // "-"),
          ($w.scoreview.current | rect), ($w.scoreview.proposed | rect), ($w.scoreview.status // "-"),
          ([ (if $w.backglass.reason then "bg: \($w.backglass.reason)" else empty end),
             (if $w.scoreview.reason then "sv: \($w.scoreview.reason)" else empty end) ] | join("; ")),
          ($r.result.savedTo // "-" | split("/") | last),
          $r.ini.unchanged, $r.seconds ] | @tsv' "${files[@]}"
  } > "$REPORT_TSV.tmp" && mv "$REPORT_TSV.tmp" "$REPORT_TSV"
  jq -rs --arg id "$RUN_ID" --arg now "$(gdate -Is)" --arg tsv "$(basename "$REPORT_TSV")" '
    def count($rows; $win; $s): [ $rows[] | select(.result.windows[$win].status == $s) ] | length;
    ["fitted","skipped-not-embedded","skipped-no-content","no-edge","no-room","no-year","error","timeout"] as $known
    | ([ .[] | .result.windows[]?.status ] | unique - $known) as $extra
    | ($known + $extra) as $all
    | . as $rows
    | (map(select(.mode == "dry")) | length) as $dry
    | "# Embedded fit batch report: \($id)\n\n"
      + "Generated \($now). One row per table in [\($tsv)](\($tsv)).\n\n"
      + "- Tables: \(length) (\($dry) dry-run, \(length - $dry) apply)\n"
      + "- Total play time: \(map(.seconds) | add // 0) s\n"
      + "- Table ini files unchanged by the run: \(map(select(.ini.unchanged)) | length) of \(length)\n"
      + "- Tables whose ini changed: \(map(select(.ini.unchanged | not) | .name) | if length == 0 then "none" else join(", ") end)\n"
      + "- Saved to a non-arkham ini: \(map(select(.result.savedTo != null and (.result.savedTo | endswith(".ini-arkham.ini") | not))) | length)\n"
      + "- Driver timeouts: \(map(select(.timedOut)) | length)\n\n"
      + "| Status | Backglass | ScoreView |\n| --- | ---: | ---: |\n"
      + ([ $all[] | . as $s | "| \($s) | \(count($rows; "backglass"; $s)) | \(count($rows; "scoreview"; $s)) |" ] | join("\n"))
      + "\n"' "${files[@]}" > "$REPORT_MD.tmp" && mv "$REPORT_MD.tmp" "$REPORT_MD"
  echo "report: $REPORT_TSV"
  echo "report: $REPORT_MD"
}

if [ "$REPORT_ONLY" = 1 ]; then build_report; exit $?; fi

# ---- table selection (top-level directory listing only, never recursive) -------------

[ -d "$TABLES_DIR" ] || die "tables dir not found (NAS mounted?): $TABLES_DIR"

select_tables() {
  if [ -n "$NAMES_FILE" ]; then
    [ -r "$NAMES_FILE" ] || die "cannot read $NAMES_FILE"
    gsed -e 's/\r$//' -e '/^[[:space:]]*$/d' "$NAMES_FILE"
  elif [ ${#NAMES[@]} -gt 0 ]; then
    printf '%s\n' "${NAMES[@]}"
  else
    local end='$'
    [ "$LIMIT" -gt 0 ] && end=$((START + LIMIT - 1))
    ls -1p "$TABLES_DIR" | gsed -n 's:/$::p' | LC_ALL=C sort -f | gsed -n "${START},${end}p"
  fi
}

SELECTED=()
while IFS= read -r line; do SELECTED+=("$line"); done < <(select_tables)
[ ${#SELECTED[@]} -gt 0 ] || die "no tables selected"

if [ "$LIST_ONLY" = 1 ]; then printf '%s\n' "${SELECTED[@]}"; exit 0; fi

[ -x "$VPX_BIN" ] || die "binary not found: $VPX_BIN"
case $MODE in dry) FLAG=-FitEmbeddedDry ;; apply) FLAG=-FitEmbedded ;; esac

# ---- guards ---------------------------------------------------------------------------

other_sessions() {
  local pid
  for pid in $(pgrep -f VPinballX_BGFX); do
    [ "$pid" = "$$" ] || [ "$pid" = "$PPID" ] || [ "$pid" = "${CHILD:-}" ] || ps -p "$pid" -o pid=,command=
  done
}

running=$(other_sessions)
if [ -n "$running" ]; then
  echo "fit-batch: a VPinballX_BGFX session is already running, not touching it:" >&2
  echo "$running" >&2
  exit 3
fi

mkdir -p "$RESULTS" "$LOGS" "$BACKUPS"
LOCK=$WORK_DIR/.lock
if ! mkdir "$LOCK" 2>/dev/null; then
  holder=$(cat "$LOCK/pid" 2>/dev/null)
  if [ -n "$holder" ] && kill -0 "$holder" 2>/dev/null; then die "another driver is running (pid $holder)"; fi
  echo "fit-batch: clearing stale lock (pid ${holder:-unknown})" >&2
fi
echo $$ > "$LOCK/pid"

CHILD=
cleanup() { rm -rf "$LOCK"; }
on_signal() {
  echo "fit-batch: interrupted, stopping the current table with SIGINT" >&2
  if [ -n "$CHILD" ] && kill -0 "$CHILD" 2>/dev/null; then
    kill -INT "$CHILD"
    for _ in $(seq 1 "$GRACE"); do kill -0 "$CHILD" 2>/dev/null || break; sleep 1; done
    kill -0 "$CHILD" 2>/dev/null && echo "fit-batch: pid $CHILD still running, left alone" >&2
  fi
  cleanup
  exit 130
}
trap on_signal INT TERM
trap cleanup EXIT

# ---- per-table helpers ----------------------------------------------------------------

# sha256 of a file's content with CRs removed, so CRLF and LF copies compare equal
sum_of() { tr -d '\r' < "$1" | gsha256sum | gsed 's/ .*//'; }

# "<file>\t<sha256|ABSENT>" for the table ini and its profile inis beside the vpx
snapshot() {
  local dir=$1 name=$2 f
  {
    printf '%s\n' "$dir/$name.ini" "$dir/$name.ini-arkham.ini"
    ls -1 "$dir" 2>/dev/null | gsed -n "/^$(printf '%s' "$name" | gsed 's/[][\.*^$/]/\\&/g')\.ini-.*\.ini\$/p" | gsed "s:^:$dir/:"
  } | LC_ALL=C sort -u | while IFS= read -r f; do
    if [ -e "$f" ]; then printf '%s\t%s\n' "$(basename "$f")" "$(sum_of "$f")"
    else printf '%s\tABSENT\n' "$(basename "$f")"; fi
  done
}
snapshot_json() { jq -Rn '[inputs | split("\t") | {(.[0]): .[1]}] | add // {}'; }

# first run of this id only: copy the inis aside, verify the copies byte for byte
backup_inis() {
  local dir=$1 name=$2 snap=$3 dest=$BACKUPS/$2 f sum
  [ -d "$dest" ] && return 0
  rm -rf "$dest.tmp"; mkdir -p "$dest.tmp"
  while IFS=$'\t' read -r f sum; do
    [ "$sum" = ABSENT ] && continue
    cp -p "$dir/$f" "$dest.tmp/$f" || return 1
    cmp -s "$dir/$f" "$dest.tmp/$f" || return 1
  done <<< "$snap"
  printf '%s\n' "$snap" > "$dest.tmp/.sums.tsv"
  mv "$dest.tmp" "$dest"
}

synth_result() { # status reason
  jq -nc --arg s "$1" --arg r "$2" '{year: null, windows: {backglass: {status: $s, reason: $r}, scoreview: {status: $s, reason: $r}}}'
}

run_table() {
  local name=$1 dir=$TABLES_DIR/$1 vpx log result_json="" before after before_json after_json
  local started t0 el rc=0 timed_out=0 int_sent=0 int_at=0 int_count=0 result_at="" secs script_err=""
  vpx=$dir/$name.vpx
  log=$LOGS/$name.log
  started=$(gdate -Is)

  if [ ! -d "$dir" ]; then
    result_json=$(synth_result error "table folder not found")
    before_json='{}'; after_json='{}'
  elif [ ! -f "$vpx" ]; then
    result_json=$(synth_result error "no $name.vpx in the folder")
    before_json='{}'; after_json='{}'
  else
    before=$(snapshot "$dir" "$name")
    before_json=$(snapshot_json <<< "$before")
    backup_inis "$dir" "$name" "$before" || { echo "fit-batch: ini backup failed for $name, aborting" >&2; return 5; }

    running=$(other_sessions)
    if [ -n "$running" ]; then
      echo "fit-batch: a VPinballX_BGFX session appeared, stopping without touching it:" >&2
      echo "$running" >&2
      return 3
    fi

    # own session (no job control, no setpgid warning); a background job inherits SIGINT
    # ignored, so reset it. exec keeps the pid, so CHILD is the VPX pid that SIGINT targets.
    perl -MPOSIX -e 'POSIX::setsid(); $SIG{INT} = "DEFAULT"; exec @ARGV or die "exec: $!\n"' \
      "$VPX_BIN" "$FLAG" "$vpx" </dev/null >"$log" 2>&1 &
    CHILD=$!
    t0=$SECONDS
    while kill -0 "$CHILD" 2>/dev/null; do
      sleep 0.5
      el=$((SECONDS - t0))
      if [ -z "$result_at" ] && grep -q FITEMBEDDED_RESULT "$log" 2>/dev/null; then result_at=$el; fi
      if [ $int_sent = 0 ]; then
        if [ -n "$result_at" ]; then
          [ $((el - result_at)) -ge "$GRACE" ] && { kill -INT "$CHILD" 2>/dev/null; int_sent=1; int_at=$el; int_count=1; }
        elif [ "$el" -ge "$TIMEOUT" ]; then
          timed_out=1; kill -INT "$CHILD" 2>/dev/null; int_sent=1; int_at=$el; int_count=1
        fi
      elif [ $((el - int_at)) -ge "$GRACE" ]; then
        if [ $int_count -ge 3 ]; then
          echo "fit-batch: pid $CHILD ignored SIGINT 3 times, left running (no SIGKILL); stopping the batch" >&2
          return 4
        fi
        kill -INT "$CHILD" 2>/dev/null; int_at=$el; int_count=$((int_count + 1))
      fi
    done
    wait "$CHILD"; rc=$?
    CHILD=
    secs=$((SECONDS - t0))

    result_json=$(gsed -n 's/.*FITEMBEDDED_RESULT //p' "$log" | tail -n 1)
    if [ -n "$result_json" ] && ! jq -e . >/dev/null 2>&1 <<< "$result_json"; then result_json=""; fi
    # Texture and PUP log errors are ignored. A script error is noted only when the table
    # never produced a result, i.e. it did not run.
    script_err=$(gsed -n 's/.*OnScriptError@[0-9]*\] //p' "$log" | head -n 1)
    if [ "$timed_out" = 1 ]; then
      [ -n "$result_json" ] || result_json=$(synth_result timeout "driver timeout after ${TIMEOUT}s${script_err:+; script error: $script_err}")
      result_json=$(jq -c --arg r "driver timeout after ${TIMEOUT}s" \
        '.windows |= map_values(if .status == "error" then .status = "timeout" | .reason = $r else . end)' <<< "$result_json")
    elif [ -z "$result_json" ]; then
      result_json=$(synth_result error "no result line, exit code $rc${script_err:+; script error: $script_err}")
    fi

    result_json=$(jq -c --arg want "$EXPECT_CONTAINER" \
      '(.container | if . then "\(.w)x\(.h)" else null end) as $got
       | if $got != null and $got != $want
         then .windows |= map_values(.status = "error" | .reason = "window size \($got), expected \($want)" | del(.proposed))
         else . end' <<< "$result_json")
    after=$(snapshot "$dir" "$name")
    after_json=$(snapshot_json <<< "$after")
  fi

  jq -n --arg name "$name" --arg mode "$MODE" --arg started "$started" --argjson secs "${secs:-0}" \
    --argjson rc "$rc" --argjson to "$timed_out" --argjson before "$before_json" --argjson after "$after_json" \
    --argjson result "$result_json" \
    '{name: $name, mode: $mode, started: $started, seconds: $secs, exitCode: $rc, timedOut: ($to == 1),
      ini: {before: $before, after: $after, unchanged: ($before == $after)}, result: $result}' \
    > "$RESULTS/$name.json.tmp" && mv "$RESULTS/$name.json.tmp" "$RESULTS/$name.json"
}

# ---- main loop ------------------------------------------------------------------------

total=${#SELECTED[@]}
n=0 ran=0 skipped=0 rc_main=0
for name in "${SELECTED[@]}"; do
  n=$((n + 1))
  if [ "$REDO" = 0 ] && [ -f "$RESULTS/$name.json" ]; then skipped=$((skipped + 1)); continue; fi
  printf '[%d/%d] %s ... ' "$n" "$total" "$name"
  run_table "$name"; rc=$?
  if [ $rc -ne 0 ]; then echo "stopped (code $rc)"; rc_main=$rc; break; fi
  ran=$((ran + 1))
  jq -r '"\(.result.windows.backglass.status // "-") / \(.result.windows.scoreview.status // "-") (\(.seconds)s, ini \(if .ini.unchanged then "unchanged" else "CHANGED" end))"' "$RESULTS/$name.json"
done

echo "ran $ran, already done $skipped, of $total selected (run id $RUN_ID)"
build_report
exit $rc_main
