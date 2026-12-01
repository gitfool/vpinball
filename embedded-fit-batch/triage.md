# Triage: embedded fit dry run `dry-first100`

Source: `report-dry-first100.md` and `.tsv`, plus per-table logs in `work/logs/dry-first100/` and results in `work/results/dry-first100/`. Nothing was applied, and no code changed.

## Status counts

| Status | Backglass | ScoreView |
|---|---:|---:|
| fitted | 99 | 76 |
| skipped-no-content | 0 | 24 |
| no-room | 1 | 0 |
| other | 0 | 0 |

The run had no timeouts and no driver crashes. Total play time was 1720 s.

## Problem groups

### 1. Fitted with a degenerate rectangle (1 table)

- **Big Guns (Williams 1987).** Backglass is `no-room`. ScoreView is reported `fitted`, but its proposed rectangle is 8x4 px at x=1720. That box is useless, and the status is a false success.
- **Likely cause:** rail detection. The right rail fit is `slope 0.024, offset 1719.7`, which puts the right boundary at the container edge (1728 px). The room search then has no space and falls back to the sliver.
- **Action:** fix the rail or room detection for this table before any apply run. Also treat a window smaller than some minimum size as a failure, not `fitted`.

### 2. No ScoreView content (24 tables)

- 23 tables are 4:3 and dated 1932 to 1979. The 24th is **Blade Runner 2049 (Original 2020)**.
- **Likely cause:** these tables have no embedded ScoreView layer, so the driver skips them. The log line is `scoreview content after 0.00s, bounds 0,0 1,1` (full frame, no content). This is probably correct for the 1960s and 1970s tables.
- **Blade Runner 2049 is the exception to check.** It is a modern table, and the run took 66 s, the longest in the batch. The skip may be a detection miss, not a missing layer. Open its log and confirm.

### 3. ScoreView always gets 16:9 (20 fitted 4:3 tables)
- **Decided:** ScoreView stays 16:9. Blade Runner 2049 (group 2) stays skipped because ScoreView is disabled in its arkham ini.

- Every fitted ScoreView in the run has aspect 16:9. That includes the 20 tables with a 4:3 backglass, such as 4 Queens, Aladdin's Castle, and Boomerang.
- **Likely cause:** the driver sets the ScoreView aspect independently of the year rule.
- **Decision needed:** does your "< 1980 is 4:3" rule also apply to ScoreView? If yes, the driver needs a change and these 20 need a re-run. If no, the current output is right.

### 4. VPX rewrote three ini files (3 tables, restored)
- **Resolved in the driver:** all arkham inis are now LF, VPX writes LF, and the ini check compares content with CRs removed. CRLF is no longer restored.

- Aladdin's Castle (Bally 1976), Black Knight Sword of Rage (Stern 2019), and Blackout (Williams 1980).
- **Likely cause:** VPX rewrites the `.ini-arkham.ini` on shutdown, changing CRLF to LF. This happened even in dry-run mode. The driver's `ini_unchanged` check flagged these three correctly, but the content is the same once CR is stripped.
- The files were restored from backup, and all 301 match their pre-run sha256.
- **Effect on apply:** the same rewrite will happen on the apply run. Expect these three to change line endings, and keep the backups.

### 5. Shell warning during the run (4 tables, statuses look normal)
- **Resolved in the driver:** `set -m` is gone. VPX now starts in its own session via `perl POSIX::setsid` with SIGINT reset to default, and the driver stops it with SIGINT to its pid.

- `fit-batch.sh: child setpgid ... Operation not permitted` printed for **Andromeda (Game Plan 1985)**, **Ballyhoo (Bally 1932)**, **Beat the Clock (Bally 1985)**, and **Blood Machines (Original 2022)**.
- **Likely cause:** job-control or process-group handling in `fit-batch.sh`. Each of these four still has a normal result in its JSON, so the impact is probably nil. Confirm before the apply run.

### 6. Table-data errors not caused by the fit (log noise)
- **Now ignored by the driver:** texture and PUP log errors never reach the report. A script error is noted only when the table produced no result (did not run).

- **Texture dimension mismatch** (`Corrupted file: image ... does not match ... datablock`): 28 tables. Examples are 4 Queens, Apollo 13, and Batman Forever. These come from the VPX texture data, not from the fit.
- **Script runtime error** (`Type mismatch`, `OnScriptError`): American Graffiti (Original 2024), Ballyhoo (Bally 1932), and Boomerang (Bally 1974). This may affect gameplay, but the dry run does not play the table.
- **Duplicate PUP playlist** `PupBonus`: Aerosmith (Pro), Batman 66 Premium, Big Trouble in Little China, and Blood Machines.
- Also, Ballyhoo logs a missing backdrop `ssw_backdrop`, which renders black.

## Tables needing attention

1. **Big Guns (Williams 1987).** False `fitted` on ScoreView, and backglass `no-room`. Do not apply until the rail detection is fixed.
2. **Blade Runner 2049 (Original 2020).** ScoreView skipped after 66 s. Check whether the content is really absent.
3. **Aladdin's Castle, Black Knight Sword of Rage, Blackout.** Ini line endings change on every VPX shutdown. Restore from backup if you want the originals.
4. **Andromeda, Ballyhoo, Beat the Clock, Blood Machines.** The `setpgid` warning. Results look normal, but check before apply.
5. **American Graffiti, Ballyhoo, Boomerang.** Script runtime errors. These are table bugs, not fit bugs.

## Open question for you

- The ScoreView 16:9 rule (group 3) decides whether 20 4:3 tables need a second pass.
