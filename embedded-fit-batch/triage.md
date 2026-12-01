# Triage: embedded fit dry run `dry-first100` (run fit-dry100-v2)

Source: [report-dry-first100.md](report-dry-first100.md) and [report-dry-first100.tsv](report-dry-first100.tsv), plus per-table logs in `work/logs/fit-dry100-v2/` and results in `work/results/fit-dry100-v2/`. Nothing was applied, and no VPX session was run for this triage.

## Status counts

| Status | Backglass | ScoreView |
|---|---:|---:|
| fitted | 99 | 75 |
| skipped-not-embedded | 0 | 1 |
| skipped-no-content | 0 | 23 |
| no-edge | 1 | 1 |

No table timed out, and no table ended in an error status. Total play time was 1338 s. No ini file changed.

## Problem groups

### 1. Atlantis fits moved 6 to 8 px since v1 (2 tables, needs a decision)

- **Atlantis (Bally 1989).** Fit output is BG 0,0 511x287 and SV 1216,0 512x288. The stored windows are BG 0,0 503x283 and SV 1223,0 505x284, which match the reference. v1 proposed BG 0,0 504x283 and SV 1223,0 505x284.
- **Atlantis (Gottlieb 1975).** Fit output is BG 0,0 478x358 and SV 1225,0 503x283. The reference is BG 0,0 472x354 and SV 1232,0 496x279. v1 proposed the reference values exactly.
- **Likely cause:** the v2 build, which includes commit `bef3b8685` (`EmbeddedFit.h`). Not traced.
- **Decision needed:** keep the v2 numbers, or change the fit back to the v1 values. Changing the fit alters what the user sees, so I did not change it here.

### 2. Big Guns (Williams 1987) is not fitted (1 table, open)

- v1 gave ScoreView `fitted` at 8x4 px, and Backglass `no-room`.
- v2 removed the 8x4 box. Both windows are now `no-edge`, with no proposed rectangle.
- **Likely cause:** rail or room detection on this table. The v1 notes say the right rail sits at the container edge. Not checked again in v2.
- **Action:** leave this table out of any apply run until the rail or room detection is fixed.

### 3. Blade Runner 2049 (Original 2020) stays skipped (correct)

- ScoreView is `skipped-not-embedded`, because ScoreView is disabled in its arkham ini. This is the expected result.
- Backglass fits at 0,0 506x284.

### 4. ScoreView has no content (23 tables, correct)

- 23 ScoreView windows are `skipped-no-content`. The driver found no embedded ScoreView layer. These are expected skips.

### 5. ScoreView is always 16:9 (decided, no change)

- All 100 fitted ScoreViews are 16:9, including tables with a 4:3 backglass. Per your decision, ScoreView stays 16:9.

### 6. Driver and log noise (ignored, no table stopped)

- **Texture errors** (`does not match ... datablock`) appear in 10 table logs. Ignored, per your instruction.
- **Script errors** (`OnScriptError`) appear in 4 table logs. Every one of those tables still wrote a result, so none stopped from running. Not reported as failures.
- **setpgid warnings:** none in this run. The v1 run had 4.

### 7. Checks that passed

- No pre-1980 table has a non-4:3 fitted backglass.
- No fitted rectangle is smaller than 300x150 px.
- All 100 ini sets are unchanged, ignoring line endings.

## Tables needing attention

1. **Atlantis (Bally 1989) and Atlantis (Gottlieb 1975).** Fit drifted 6 to 8 px from v1 and no longer matches the reference. Decide whether v2 is correct.
2. **Big Guns (Williams 1987).** Not fitted. Fix rail or room detection before any apply.
3. **Zodiac (Williams 1971).** Outside this run (alphabetically after table 100). The earlier check run reproduced it.
