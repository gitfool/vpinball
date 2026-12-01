# Embedded fit batch report: dry-first100

Generated 2026-12-01T18:36:53+13:00. One row per table in [report-dry-first100.tsv](report-dry-first100.tsv).

- Tables: 100 (100 dry-run, 0 apply)
- Total play time: 1720 s
- Table ini files unchanged by the run: 97 of 100
- Tables whose ini changed: Aladdin's Castle (Bally 1976), Black Knight Sword of Rage (Stern 2019), Blackout (Williams 1980)
- Saved to a non-arkham ini: 0
- Driver timeouts: 0

| Status | Backglass | ScoreView |
| --- | ---: | ---: |
| fitted | 99 | 76 |
| skipped-not-embedded | 0 | 0 |
| skipped-no-content | 0 | 24 |
| no-edge | 0 | 0 |
| no-room | 1 | 0 |
| no-year | 0 | 0 |
| error | 0 | 0 |
| timeout | 0 | 0 |


## Ini checksum verification

Independent of the driver's per-table check, every file with `.ini` in its name in the 100 folders (301 files) was copied aside and sha256'd before the run, then re-hashed after.

- After the run: 298 of 301 byte-identical. Three `.ini-arkham.ini` files differed: Aladdin's Castle (Bally 1976), Black Knight Sword of Rage (Stern 2019), Blackout (Williams 1980). The only change was CRLF to LF line endings (identical once CR is stripped, 21/36/21 bytes shorter). The file mtimes match the end of each table's run, so VPX rewrote them on shutdown even in dry-run mode. The driver flagged them as `ini_unchanged` false.
- Restored from the backups afterwards: all 301 files byte-identical to the pre-run state (sums-before equals sums-after, and `cmp` against the backups is clean).
- Backups and sums: `work/preini-dry/` (gitignored). The driver's own backups: `work/backups/dry-first100/`.
- Run on 2026-12-01, run id `dry-first100`, no VPinballX_BGFX session running beforehand, no driver crash or resume needed, 0 timeouts.
