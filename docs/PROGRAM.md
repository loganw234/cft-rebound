<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# The standalone programs

`ias15_cft` is the port as a program, `ias15_ref` is REBOUND's own IAS15
on the same problems, and `wave` is the wave kernel. Each reads a problem
file and writes a record (docs/RECORD.md) on standard output. Their
command lines are part of what 1.0 promises.

## ias15_cft

    build/ias15_cft --format fp128 --problem data/problems/kepler.txt --dt 0.05 --epsilon 0 \
                    --steps 252 --sample 63 --max-iter 24 > kepler_fp128.rec
    python tools/oracle.py kepler_fp128.rec
    build/ias15_cft --version

A record has one line a sample, with the time, the next and last step,
the energy and every coordinate as an exact hex float, so that records
diff bit for bit and `tools/oracle.py` scores one from its exact bits.
`--epsilon 0` is REBOUND's convention for a fixed step. An unknown
argument is refused by name, and the program exits 3.

The options, with their defaults (src/ias15_cft.c, `main()`):

- `--format fp64|fp128|fp256` (fp64), and `--problem FILE`, which is
  required.
- `--dt DT` (0.01) and `--epsilon EPS` (1e-9), each a decimal or an
  exact hex float; `--steps N` (1000) and `--sample K` (100).
- `--max-iter M`, the corrector's pass cap: **12 at every format**,
  REBOUND's own. The corrector needs about 6 passes at binary128 and 18
  to 22 at binary256, so pass 24 and 60 there, the caps the drop-in and
  the subprocess API choose. `--pc-tol-shift S` scales the corrector's
  tolerance, 1e-16, by 2^-S (the default is 53 - p), and `--trace-pc N`
  prints its error for N steps.
- `--softening S`, `--min-dt D` and `--adaptive-mode 0|1|2|3` (2, PRS23),
  as REBOUND's.
- `--arith rebound|fma`: REBOUND's exact sequence of roundings, divisions
  and all, or the FMA form with reciprocal constants, which a sequencer
  program can run. `--engine program` runs the predictor and corrector as
  the assembled sequencer programs (`--programs DIR`, programs/out by
  default), and needs `--arith fma`.
- `--cs kahan|augmented`: REBOUND's compensated summation, or the exact
  error term of IEEE 754-2019 9.5's augmentedAddition.
- `--artifact PATH`: the libcft device to open, `hip:N` on a `HIP=1`
  build. `$CFT_REBOUND_ARTIFACT` is the same for a program that takes no
  flag of its own, and unset or empty means the software backend. The
  bits are the same either way. `--probe` prints what a device carries
  and exits.
- `--member K` runs system K of an ensemble alone (below).
- `--dt-file FILE` replays a prescribed step sequence, one hex float a
  step shared by every system, with `--epsilon 0`; `--dt-out FILE`
  records one. `--dt-file` also reads the attempts form below, by its
  first line.
- `--attempts-out FILE` writes one system's every step attempt, rejected
  ones included: the dt tried, `a` or `r`, and the dt the run takes next,
  under the run's key. `--dt-file` replays it, so a run replays bit for
  bit through it alone. An ensemble is refused by name; use `--member`.
- `--record-iters FILE` writes each attempt's corrector pass count, and
  `--replay-iters FILE` runs exactly those counts without the exit test.
  A schedule from another run is refused by name. `--run-key` prints the
  run's key, the `# run` line such a file carries, and exits.
- `--no-flag-abort` keeps running when IEEE flags are raised; `--quiet`
  silences stderr; `--zonal-selftest` prints every operation of the
  zonal term as bits and exits (tools/check_zonal.py holds it to
  cft-fp256's golden model).

**The routes.** `CFT_REBOUND_ROUTE_SCALAR`, `_INDEXED`, `_REDUCE_SEG` and
`_PAIR_GATHER` each choose between a route libcft added for this port and
the one the port already takes, which give the same bits. `auto`, the
default, lets the device decide, except on an opt-in route, and all four
are opt-in: each made a card's step slower or tied (docs/VALIDATION.md
entry 45), so each stays off under `auto`, saying `by=opt_in`. `off`
always takes today's route, and `on` demands the new one. `on` against a
device that does not publish the route is refused by name, and so is a
misspelt name after either prefix, `CFT_REBOUND_ROUTE_` or
`CFT_REBOUND_HIDE`; a typo inside a prefix makes an unrelated variable,
which nothing reads. A record carries a `# route` line a family, saying
which route ran and how often. Python on Windows sees these variables
only as they were when it started (docs/PYTHON.md, "The Windows rule").

### Problem files

One line each, its values exact hex floats and its counts integers, with
`#` lines and blank lines skipped (src/ias15_cft.c, `read_problem()`):
`name`, `G`, `N`, `E`, `system`, and `body NAME m x y z vx vy vz`. Two
more lines are optional:

- `active n`: the first n bodies of every system, 1 to N, are massive and
  the rest test particles, REBOUND's `N_active` with `testparticle_type`
  0. The record says so in an `# active` line.
- `zonal k R J2 J4`: body k of every system, an active one, is oblate
  about the z axis, with J2 and J4 at reference radius R, computed in the
  run's own format (src/ias15_zonal.inc). The record names it in a
  `# zonal` line. This is the one force beside gravity that runs at the
  run's own width.

Each is one line: a second one, or a field past the last, is refused by
name. Anything else unknown is refused by name too. The problems in
data/problems/ are a Kepler orbit at three eccentricities, Burrau's
Pythagorean problem, the outer solar system and a Saturn zonal case.
`tools/make_problems.py`, `tools/make_nbody.py` and `tools/make_ring.py`
write more.

### Ensembles

An ensemble file (`tools/make_ensemble.py`; `E` and `system` lines)
integrates all its systems in one run, each with its own adaptive step,
and each bit for bit the record of `--member K`, that system run alone
(docs/ENSEMBLE.md).

## ias15_ref

    build/ias15_ref --problem data/problems/kepler.txt --dt 0.05 --epsilon 0 --steps 2520 --sample 252

REBOUND's own IAS15 in the hardware's binary64, compiled from the pinned
clone, on the same problem files, writing the same record with
`program=ref`. tools/check_equivalence.py holds `ias15_cft` at binary64
to it, bit for bit.

## Holding another run's records

    python tools/compare_run.py RECORD --problem FILE --format F --arith A
           [--exe build/ias15_cft] [--programs programs/out]
           [--seed 1] [--strata 8] [--format-diff F2] [--plan]
           [--rerun-engine loop|program] [--keep DIR]
           [--producer-files DIR [--particle-strata P]]

`tools/compare_run.py` holds a run's record, an ensemble's or one
system's, against this tree: a seeded sample of its members rerun here,
and test particles of each replayed alone, bit for bit and by name, with
the physics counters beside each verdict. It reads only the record
format, so another engine's records, the wave kernel's among them, are
held the same way (docs/RING.md).

- `--producer-files DIR`: the producer's own attempts record and
  corrector schedule for member k, `DIR/member<k>.att` and
  `DIR/member<k>.sched`, in the forms `--attempts-out` and
  `--record-iters` write. Particles are replayed from them with no rerun
  of their member, and a file keyed for another run is refused by name.
  Such files hold the producer's arithmetic, not its decisions: a
  member's step sizes, outcomes and passes are held only where it is
  rerun, and the driver prints that limit beside its plan
  (docs/VALIDATION.md entry 57).
- `--particle-strata P`: with `--producer-files`, particles are also
  sampled in one member from each of P ranges of member index.

`tools/state_to_problem.py` writes a record's sample back as a problem
file, bit for bit, its `active` and `zonal` lines too, and
`tools/reversal.py` runs a problem forward N steps and back N.

## wave, the wave kernel

[G3: the wave kernel's user section replaces this one: its problem
format, its refusals, the ladder and how its records are held.]

    make wave-host          # the host twin, build/wave_host, with its contraction controls and gate 4's corpus
    make HIP=1 wave         # the kernel, build/wave, with the GPU's controls and corpus
    build/wave --problem FILE [--dt DT] [--epsilon EPS] [--steps N] [--sample K]
               [--max-iter M] [--pc-tol-shift S] [--member K] [--no-flag-abort]
               [--device host|gpu] [--quiet] [--attempts-dir DIR]
               [--format fp64] [--arith fma] [--cs kahan]
    build/wave --version

`src/wave/` is the port's step under `--arith fma` at binary64, in the
hardware's own arithmetic, written once for the host and for a GPU. On a
GPU it runs one system a workgroup, one thread a body. It reads the
port's problem files and writes the port's record, naming itself
`program=wave`, so `tools/compare_run.py --rerun-engine loop` holds its
records to `ias15_cft --arith fma --format fp64` bit for bit. With
`--attempts-dir` it writes each member's attempts record and corrector
schedule, which `compare_run --producer-files` takes.

It refuses by name what the port has and it has not: any other format,
REBOUND's form, `--cs augmented`, adaptive modes other than PRS23,
softening, a step floor, dt files, a system of more bodies than it
holds, and a non-finite input value. `tools/check_wave.py` holds its
records to the port's (docs/CHECKING.md).
