<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# The standalone programs

`ias15_cft` is the port as a program, `ias15_ref` is REBOUND's own IAS15
on the same problems, and `wave` is the wave kernel. Each reads a problem
file and writes a record (docs/RECORD.md) on standard output. The
command lines of `ias15_cft` and `wave` are part of what 1.0 promises;
`ias15_ref`'s is not (docs/history/ROUND6.md, "Stable in 1.0",
decision 9).

## ias15_cft

    build/ias15_cft --format fp128 --problem data/problems/kepler.txt --dt 0.05 --epsilon 0 \
                    --steps 252 --sample 63 --max-iter 24 > kepler_fp128.rec
    $PYTHON tools/oracle.py kepler_fp128.rec      # a Python with mpmath (README, "Building")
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
  tolerance, 1e-16, by 2^-S (the default is p - 53, for the format's p
  bits of precision: 0, 60 and 184), and `--trace-pc N`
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
name. Anything else unknown is refused by name too. `ias15_cft` and
`wave` read a problem file by the same rules, and refuse a malformed one
in the same words, with exit status 3: where a line may begin, how long
it may be, that the file is text, and the rest are under wave's "What it
takes" below, and the sentences under its "What it refuses". The port
names its own format where a value is not finite in it, and runs at
fp128 and fp256 a value binary64 cannot hold. The problems in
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

`wave` integrates many small systems at once, each by this port's own
IAS15 step, in the hardware's binary64. On a GPU it runs one system to a
workgroup, one thread a body. On the CPU (the "host twin",
`--device host`) it runs one system at a time. It is a program of its
own: the C drop-in, the subprocess API and Python do not reach it.

It writes the port's record format, and is meant to write the same
values as `ias15_cft --format fp64 --arith fma`, bit for bit, wherever
both programs run a problem to its end. That is held on named runs, not
proven for every problem: `tools/check_wave.py` holds it on its own
problems in every suite tier; the ladder below held it on every member
of 527 ring waves; and `tools/compare_run.py --rerun-engine loop` holds
any other run of yours, member by member.

    make wave-host                       # the host twin: build/wave_host, wherever the port builds
    make HIP=1 [the HIP variables] wave  # the kernel: build/wave, on Linux (WSL included) only
    build/wave --problem FILE [--dt DT] [--epsilon EPS] [--steps N] [--sample K]
               [--max-iter M] [--pc-tol-shift S] [--member K] [--no-flag-abort]
               [--device host|gpu] [--quiet] [--attempts-dir DIR]
               [--format fp64] [--arith fma] [--cs kahan] [--adaptive-mode 2]
    build/wave --device gpu --device-info   # the GPU it would use, on one line; runs nothing
    build/wave --version

`make install` puts it beside `ias15_cft` as `wave`: the kernel when the
tree was built with `HIP=1`, the host twin otherwise, and the install
says which. Either runs on the CPU, and only the kernel takes
`--device gpu`.

**Options.** `--device host` is the default, on the kernel's build too,
so pass `--device gpu` to run on the GPU. The rest have the port's
meanings and defaults: `--dt 0.01`, `--epsilon 1e-9` (0 is a fixed
step), each a decimal or an exact hex float; `--steps 1000`,
`--sample 100`, `--max-iter 12` and `--pc-tol-shift 0` (src/wave/
wave_main.cpp, `main()`). `--steps` and `--sample` take a C long,
`--max-iter`, `--pc-tol-shift` and `--member` a C int, each a whole
number, and `--member` one from 0. A C long is 4 bytes on Windows and 8
on 64-bit Linux, so `--steps 3000000000` is refused on Windows (MEASURED
on the twin) and taken on Linux (BELIEVED, read from the code).
`--member K` runs system K of an ensemble alone, picked by its `system`
line; a file with no `system` lines has none to pick, so give it no
`--member`. `--quiet` drops the summary line on stderr. `--format fp64`,
`--arith fma`, `--cs kahan` and `--adaptive-mode 2` are accepted, as the
only values it has. `--zonal-selftest-from FILE` is a test option, which
`tools/check_wave.py` uses to hold the zonal term to the port's, not a
user's.

**Exit status:** 0 for a run; 3 for a refusal or a flag stop; 2 for the
usage line, a problem file (or a `--zonal-selftest-from` file) it cannot
open, an `--attempts-dir` file it cannot open to write, no GPU visible,
or an error from the GPU runtime.

### What it takes

The port's problem files ("Problem files" above), read by the same
rules and refused in the same words, with these limits of its own:

- **At most 64 bodies a system** (one 64-thread workgroup). Any number
  of systems, as the GPU's memory holds them, each of the same N; the
  systems never interact.
- **Test particles** only through `active n`, as REBOUND's
  `testparticle_type` 0: they feel the massive bodies and never act on
  them. The kernel computes only the pairs that act, massive with
  massive and massive with test, and the record's energy counts the
  massive bodies only, as REBOUND's does.
- **J2 and J4** on one massive body, about z, from the `zonal` line.

Both programs read every problem file by these rules:

- A `body`, `system` or `N` line begins at its first character with the
  word and one space. `system` alone on its line is a system with no
  name. Any other line may begin after spaces or tabs.
- `name`, `G` and `E` each need their value, and `N` and `E` take a
  whole number. A body line's seven values are read and anything after
  them is not. Names are cut at 31 characters, the problem's at 63.
- A line holds at most 2047 characters.
- A problem file is text. A NUL byte or a Ctrl-Z (0x1A) anywhere in it
  is refused by its line and character, on Windows and on Linux alike,
  ahead of any other problem in the file. The line is one more than the
  line ends before the byte, and the character one more than the bytes
  since the last line end.
- A file with Windows line ends (CR LF) reads the same on Windows and
  on Linux but in two cases, since Linux keeps the CR that Windows'
  text mode drops: there a nameless `system` line ends in a carriage
  return and is refused, and a line of exactly 2047 characters is 2048
  and is refused as too long. Both files run on Windows (MEASURED), and
  round 6 read each refused in both programs in CI's ubuntu-24.04 logs.

`tools/make_ring.py` writes a Saturn ring in this form: waves of 64
bodies, 7 massive and 57 test particles (docs/RING.md).

### What it writes

The port's record (docs/RECORD.md), naming itself in its header:
`program=wave engine=wave`, with `backend=host` on the CPU and
`backend=hip:<index>:<arch>` on a GPU, which also writes a `# device`
line, the GPU's own description from its runtime. Its `# identity` line
names the build (`contract=off fma=hardware flags=checked`). The
trailer's `kernel_seconds` times the GPU's stepping launches,
`first_launch_seconds` the first of them, and `wall_seconds` the run
loop; on the CPU the first two are 0.

`--attempts-dir DIR` writes each member's attempts record, corrector
schedule and run key there (`member<k>.att`, `.sched` and `.key`), in
the port's forms and under its `--run-key`, after the run;
`tools/compare_run.py --producer-files DIR` takes them. Before the
record's first line and before any device is opened, `wave` checks that
it can open every one of them, without changing any. A run that is
refused, or that stops before it writes its records, leaves every file
in DIR byte for byte as it was, and makes none.

### What it refuses

Each by name, before anything runs: the exit status is 3 unless the
table says otherwise; the sentence is printed on stderr after `wave: `,
nothing is printed on stdout, and no device is opened. Where the port
refuses the same file, it prints the same sentence after `ias15_cft: `.
Each sentence below is what the host twin printed at 1.0's tree
(MEASURED, `tools/check_wave.py` parts 7 and 8), where FILE is the
problem's path.

| asked | its sentence |
|---|---|
| `--format` other than `fp64` | `--format fp128: the wave kernel is the hardware's binary64 only (fp64); binary128 and binary256 need a divide and a square root inside a kernel, which this release does not have` |
| `--arith` other than `fma` | `--arith rebound: the wave kernel is the port's FMA form only (--arith fma)` |
| `--cs` other than `kahan` | `--cs augmented: the wave kernel carries Kahan's add_cs only (--cs kahan)` |
| `--adaptive-mode` other than 2 (PRS23) | `--adaptive-mode 1: the wave kernel is PRS23 only (2)` |
| `--softening`, `--min-dt`, `--dt-file`, `--engine` | `--softening: not built in the wave kernel`, and so on |
| any other argument | `unknown argument --trace-pc` |
| `--device` other than `host` or `gpu` | `--device cpu: host or gpu` |
| `--device gpu` on a build without HIP | `--device gpu: this build has no GPU (make HIP=1 wave)` |
| `--device gpu` with no GPU visible | `--device gpu: no GPU is visible` (rc 2; read from the source: no case reaches it on a host with a GPU) |
| a count that is not a whole number, or past its C type | `--steps 'abc': it takes a whole number (a C long)`; `--member '1x': it takes a whole number from 0 (a C int)` |
| a negative `--member` | `--member '-1': it takes a whole number from 0 (a C int)` (the port runs it as the whole file) |
| `--steps` below 0, `--sample` below 1 | `--steps 1000 --sample 0` |
| `--max-iter` below 1 | `--max-iter 0` |
| `--pc-tol-shift` below 0 | `--pc-tol-shift -1: negative` |
| `--pc-tol-shift` of 971 or more (970 runs) | `--pc-tol-shift 971: the corrector's tolerance, 1e-16 scaled by 2^-971, would not be exact in binary64` |
| a `--dt` or `--epsilon` that does not parse | `cannot parse --dt '1e'`; as hex, `cannot parse --dt '0xg' as a hex float` |
| an `--epsilon` whose 5040 times overflows | `--epsilon 1e306: epsilon*5040 raised OVERFLOW (pass --no-flag-abort to continue anyway)` |
| no `--problem` | the usage line (rc 2) |
| a problem file it cannot open | `--problem FILE: No such file or directory` (rc 2; the system's reason, whatever it is) |
| an `--attempts-dir` file it cannot open | `--attempts-dir DIR: member0.att: No such file or directory` (rc 2; the file and the system's reason) |
| a `body`, `system` or `N` line not at its first character with a space | `line 4 of FILE: 'body' comes after a space, a tab or a carriage return; a body, system or N line starts at its first character with the word and a space, and a system with no name is 'system' alone on its line`; in place of "comes after ...": `has a tab after it`, `has a carriage return after it`, `is alone on its line`, `ends the line, with no line end after it` |
| an `N` count that is not a whole number | `line 3 of FILE: 'N 2x' does not give N, the bodies a system, as a whole number` |
| a line longer than 2047 characters | `line 4 of FILE is longer than 2047 characters` |
| a NUL or a Ctrl-Z | `line 5 of FILE has a NUL byte, character 4: a problem file is text`; `... has a Ctrl-Z byte (0x1A), character 4: ...` |
| more than 64 bodies a system | `N = 65 bodies per system: this program's systems hold at most 64 (WAVE_MAXN, one workgroup)` |
| N outside 1..1024 | `N = 1025 bodies per system is outside 1..1024; memory and time here grow as E*N^2 (README, "Scope")` |
| a value not finite in binary64 (an infinity, a NaN, or past binary64's range) | `'inf' (a body's mass in FILE) is not finite in binary64` |
| a value that does not parse (`zz`, or a decimal `1.5`) | `cannot parse 'zz' (a body's position in FILE)`; the field is `G`, `a body's mass`, `a body's position`, `a body's velocity`, `the zonal R`, `the zonal J2` or `the zonal J4` |
| a `name`, `G`, body or `zonal` line too short | `a short name line in FILE: it is 'name NAME'`; `a short G line in FILE: it is 'G value'`; `short body line`; `a short zonal line in FILE: it is 'zonal k R J2 J4'` |
| no `G` line | `no G line in FILE` |
| an unknown line | `unknown line 'foo' in FILE` |
| an ensemble without `N` | `an ensemble file needs an N line (bodies per system)` |
| an `E` line without its count, not a whole number, or disagreeing | `E line disagrees with the system count` |
| a system of another size | `system 0 has 1 bodies, not 2`; `3 body lines for 2 system(s) of 2 bodies in FILE` |
| a body before the first system line | `body line before the first system line in FILE` |
| `--member K` where system K has more than N bodies | `too many body lines` |
| `--member K` on a file with no `system` lines | `read 0 bodies, expected 2` |
| `active` twice, with two fields, or outside 1..N | `a second active line in FILE: a problem has one N_active`; `'active 1 2' in FILE: the line is 'active n', one field`; `'active 0' in FILE: it takes the count of massive bodies a system, 1 to N = 2` |
| `zonal` twice, with five fields, or k outside 0..N-1 | `a second zonal line in FILE: a problem has one oblate body, and the first zonal line named body 0`; `a zonal line in FILE with a fifth field 'x': it is 'zonal k R J2 J4'`; `'zonal 5' in FILE: k is a body of each system, 0 to 1` |
| the oblate body a test particle | `the zonal line's body 1 is a test particle (active 1): J2 and J4 belong to one of the first N_active bodies, which act on the others` |
| `--member K` past the last system | `--member 5, but FILE has 2 system(s)` |

The two programs differ in three places, by design:

- **A value binary64 cannot hold.** `wave` refuses `0x1p+2000`, or
  `0x1.fffffffffffff8p+1023`, which rounds to an infinity, as not finite
  in binary64, and so does the port at fp64; at fp128 and fp256 the port
  runs it. An infinity or a NaN is refused by both at every format, each
  naming its own (`... is not finite in binary128`).
- **Two test particles that first meet between two samples** stop the
  port, whose gravity forms the pair and discards it, and not `wave`,
  which never forms it. Two that start at one position stop both, at
  sample 0, on the same flag, since both form every pair's energy term
  there.
- **Integer arguments.** The port reads them as `atol` and `atoi` do, so
  it takes `--steps abc` as 0 steps and runs a negative `--member` as the
  whole file.

**A flag stops the run,** as in the port: an invalid operation, a
division by zero, an overflow or an underflow anywhere in a system's
step ends the program with rc 3, naming the system, the operation, the
flag and the phase. Unlike a refusal, it has already written the header:

    wave: system 0 (NAME) stopped: div raised DIVBYZERO (0x02) in the energy; every flag
    this system raised: DIVBYZERO. This workload can only raise inexact; invalid,
    divide-by-zero, overflow or underflow means the integration or the port is wrong
    (pass --no-flag-abort to continue anyway)

`--no-flag-abort` runs on and reports every flag in the trailer's
`flags_raised`. A tiny `--epsilon` is not refused, and stops at a flag
instead: with `--epsilon 1e-320`, both programs wrote sample 0 and
stopped, rc 3, `wave` on `UNDERFLOW (0x08) in sqrt7` (MEASURED).

### Limits

- **Binary64 only,** the FMA form of the step, in the hardware's own
  arithmetic, which `check_wave`'s gate 4 holds to libcft's software
  binary64 on each GPU: add, sub, mul, div, sqrt, fma, augmentedAddition
  and the four flags. Binary128 and binary256 need a divide and a square
  root in a kernel, and are not in 1.0.
- **GPU builds are Linux only** (HIP; WSL counts). The host twin builds
  wherever the port does.
- **Which GPU.** `wave` opens the first device the GPU runtime shows it.
  On a host with several, choose before running, and read
  `--device-info` or the record's `# device` line to see which it used.
  `CUDA_DEVICE_ORDER=PCI_BUS_ID CUDA_VISIBLE_DEVICES=1` picked the RTX
  5060 Ti on an NVIDIA host with two (round 6, READ from its run);
  `HIP_VISIBLE_DEVICES` on AMD is BELIEVED to work the same, and no host
  with two AMD GPUs has run it.
- **The display watchdog** (BELIEVED). A GPU that also drives a display,
  and every GPU under WSL, may reset a kernel that runs for more than
  about two seconds. `wave` therefore splits each sample block into
  short launches, doubling the attempts a launch while one takes under
  0.1 s and halving them over 0.5 s (READ, src/wave/wave_gpu.inc). That
  no launch reaches the watchdog is believed: no run has met it, and the
  reset time was not measured here.

### The ladder: how far its records were held

`hw/gpu/ladder.py` runs a rung of the ladder on a GPU and holds it every
member, not a sample: against another GPU's record of the same problem,
against the host twin's, and against the port's replays member by
member, each with its attempts records and schedules, with the rung's
physics beside the verdict. Round 6 ran it on 2026-12-04 on the RX 7600
and the RTX 5060 Ti (MEASURED):

- **The problem:** `tools/make_ring.py`'s ring, seed 1, with its zonal
  line, in 527 waves (30,039 particles) and in 1,755 (100,035), from a
  first step of 600 s with epsilon 1e-9, for 362 steps. The two rungs
  share no wave, but the 1,755-wave rung holds all of the 527-wave
  rung's particles, starting identically, in other company.
- **Its file's hash.** A ring problem written at 1.0 differs from one
  written on 2026-12-04 in exactly two comment lines (CHANGELOG.md), so
  the sha256 `ladder.py` prints for the 527-wave rung, `741bb0c0...`
  then, is `02af7050...` at 1.0. The bodies are the same, and so are the
  records (MEASURED on four ring problems, docs/VALIDATION.md entry 60):
  compare bodies or records, not the file's hash.
- **Every member identical** on both rungs: the RX 7600 against the RTX
  5060 Ti, and each against the host twin, records and attempts records
  alike; and at 527 waves each GPU against the port, member by member,
  527 of 527, attempts records included. The port did not replay the
  1,755-wave rung, which would take about 130 core-hours; the twin
  replayed every member of it.
- **The physics beside it:** every member made its 362 steps with no
  rejection and no flag, and the energy moved by at most 3.68e-15 of
  itself (527 waves) and 3.48e-15 (1,755).

What it cost is the README's "What it costs".
