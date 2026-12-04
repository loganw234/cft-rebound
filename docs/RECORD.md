# The record, v1

What `ias15_cft`, `wave` and `ias15_ref` write on standard output, and
what every reader in this repository takes. Round 6 wrote the grammar
down rather than changing it (R7, item 11): the magic says v1 and stays
v1. Lines have been added to v1 since 2026-09, every one of them
optional, and no reader branches on a version. A v2 would change three
writers and every reader, and readers would have to accept both formats
forever, for nothing any reader needs.

`tools/check_record_grammar.py` holds this grammar, in every tier, over
fresh records from all three producers and over every committed record.

## Lines

A record is text. Each line ends in `\n`; a reader strips a `\r` before
it. **A line has no length limit**: a sample line carries six values a
body, and at binary256 a value is up to 68 characters, so a 1,024-body
line is over 400 kB. Every reader here takes a line of any length.

Words are separated by spaces. A hex value is C99 hexadecimal floating
text as libcft writes it, `[-]0x<hex>[.<hex>]p<exponent>`, exact at the
run's format; `inf` and `nan` are read the same way.

There are three kinds of line: the magic, which is line 1; comment
lines, which begin with `#`; and sample lines. Every other line is an
error.

## Required

A record must have these, in this order.

1. **The magic, line 1.** Exactly one of:
   - `# cft-rebound ias15 record v1`, for one system;
   - `# cft-rebound ias15 ensemble record v1`, for E systems, E ≥ 2.
2. **`# program=<producer>`, once, before the samples.** The rest of the
   line is `key=value` words. Required: `format`, `problem`, `N`,
   `steps` and `sample`, and `E` in an ensemble record only. Today's
   producers are `cft` (src/ias15_cft.c), `wave`
   (src/wave/wave_main.cpp) and `ref` (ref/ias15_ref.c); the others'
   words are theirs (`impl`, `backend`, `cs`, `arith`, `engine`,
   `pc_tol_shift`, `max_iter`, `member`, `system`, `dt_file`,
   `adaptive_mode`).
3. **`# columns:`, once, after the program line and before the
   samples.** One system:

       # columns: sample step t dt_next dt_last E then per body x y z vx vy vz ; then exact-time pair t_hi t_lo

   An ensemble's begins `# columns: system s sample ...`. `ref` names
   its energy `E_rebound`, which is REBOUND's. The words name the
   sample line's columns, with one rule a reader must know: **`sample`
   names two words**, the word `sample` and the sample's index. So a
   one-system sample line has seven words before its first body
   (`sample k step t dt_next dt_last E`) where the columns line has six
   names (tools/check_gravity.py read body 5's `vz` for tp1's `x` on
   that miscount until 1.0). In an ensemble, `system s` names its own
   two words.
4. **The sample lines, in order.** One system:

       sample <k> <step> <t> <dt_next> <dt_last> <E> <x y z vx vy vz>×N | <t_hi> <t_lo>

   An ensemble writes one line a system a sample, `system <s> sample
   ...`, s = 0 to E−1 in turn for each k. k counts 0, 1, 2 and so on
   without a gap. A system's step count never goes down. There are
   4 + 6N values before the `|` and two after it, and every value is a
   hex value.

## Optional

Each of these may be absent. A reader that finds one reads it as below,
and a reader that does not know one ignores it.

- **In the header**, between the magic and the first sample:
  - `# identity <words>`, the producer's own word on what it ran on.
    The port's begins `cft_rebound=<version>` and is the drop-in's
    archived `cft_identity`, byte for byte. wave's begins the same way
    and names its source and compiler. `ref` writes none.
  - `# device <words>`, wave on a GPU.
  - `# dt0= <hex> epsilon= <hex> G= <hex> pc_tol= <hex>`, the run's
    constants. The port and wave write `key=` and the value as the next
    word; `ref` writes `key=value` and no `pc_tol`. A reader takes both.
    Every producer writes this line, and tools/compare_run.py and
    tools/check_records.py, which rerun a record, need it.
  - `# active <n> of <N> bodies a system: ...`, for a problem with an
    `active` line.
  - `# zonal body <k> of every system, about z: ...`, for a problem with
    a `zonal` line.
  - `# body <i> <name> m= <hex>`, N of them, i = 0 to N−1, giving the
    masses (`m=<hex>` from `ref`). In an ensemble each system's come
    after its `# system <s> <name>` line.
- **In the trailer**, after the last sample:
  - `# system <s> steps_done= ...`, a line a system, in an ensemble;
  - `# steps_done=<n> ...`, the run's counters as `key=value` words. A
    record without it is a run that did not finish. The subprocess API
    takes its counters from this line, and reads 0 for any it lacks;
  - `# route <name>=on|off by=<why> calls=<n> fallbacks=<n>`, the
    port's four gravity routes.

## What a reader does

- It ignores any comment line it does not know, wherever the line is,
  and any `key=value` word it does not know.
- It takes lines of any length.
- It never branches on the version. There is one.

The readers today are libcft_rebound's own (src/cft_rebound_run.c, the
sample lines and `# steps_done=`, without the magic),
tools/check_equivalence.py, tools/check_records.py,
tools/check_ensemble.py, tools/compare_run.py and tools/check_wave.py.

## Not records

- The attempts record (`# cft-rebound attempts v1`) and the corrector
  schedule (`# cft-rebound corrector schedule v1`) are formats of their
  own, written beside a record by `--attempts-out` and `--record-iters`.
- A file of zero bytes is not a record. The grammar checker names any
  committed one and does not read it. Four such files under
  results/raw/, kepler_fixed_dt0.00625 at fp128 and fp256 and
  kepler_fixed_dt0.0125 at fp64 and fp128, were sweep jobs of 01c8bf0
  that never wrote a line (tools/sweep.py opens a job's record before
  its run starts). No gate read them, and they were deleted for 1.0.
  Their logs, empty too, are kept, as are the other empty sweep logs.
