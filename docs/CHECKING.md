<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# Checking it

A gate states the answer it expects and fails when the answer differs,
and each has a negative control that must fail it. Most verdicts are
bit-identity. The few held to theory compare within a bound the gate
states: the zonal term's rates (check_zonal), the ring's frame
(check_ring and check_ring_seams) and a reversal's printed values
(check_reversal). This file says what the suites run, what keeps the
cache from skipping a leg that would fail, what runs on a GPU, and what
a packager can rely on of an install.

## The three tiers

| target | what it means | measured |
|---|---|---|
| `make check` | every gate at every format; it **never skips** | 33 legs, 3 h 31 min from clean, build included, on the project's Windows desktop beside other work, at `29df56b` (2026-12-08, one run). On Linux, in cft2204 (Ubuntu 22.04 under WSL2 on the same desktop, gcc 11.4), 33 legs, 4 h 53 min, at `29df56b` (2026-12-11, one run, shared host, on a built tree after a 17 s build from a fresh clone) |
| `make check-quick` | the same gates with cheaper arguments, skipping a leg whose inputs are what they were when it last passed | cold on GitHub's runners, its make step 1 h 26 min on Windows and 1 h 52 min on Linux, at 33 legs, at `29df56b` (run 48347871131, 2026-12-09: one run each, not an average); on macOS (an M2 Pro) 1 h 13 min from an empty cache, after the build, at `29df56b` (one run) |
| `make check-light` | every case, with most step counts scaled to a tenth | 33 legs, 1 h 29 min from clean, build included, on the shared desktop, at `ee76c14` (2026-12-08, one run) |

`make check` is the target whose meaning must not change, so it always
executes everything, and a release is held to it. `check-light` is a
fast signal from everything, never a substitute for it. Every leg is a
line in each tier's recipe in the Makefile, and `make check-pins` runs
first in each: it refuses a `third_party/` clone not at its MANIFEST
commit, and a README whose cft-fp256 row names another.

On Windows, give every `make` the variables the README's "Building"
names, `PYTHON` a Python with mpmath among them, and keep mingw64's
`bin` first on PATH: several gates compile and link with its `cc`,
`check_headers` and `check_install` among them. The programs themselves
no longer need it, since winpthreads is linked statically.

## The gate cache, and why a skip can be trusted

`check-quick` and `check-light` skip a leg whose inputs are byte for
byte what they were when that leg last passed (tools/gate_cache.py).

The key is over the **artifacts a leg executes, imports or reads**: the
binaries, its own script, the data files it reads, and every
`CFT_REBOUND_` variable, matched by prefix. It is never over source
files. A source list would have to name every header and every compiler
flag, and missing one would skip a leg that should have failed, which is
the one outcome this suite exists to prevent. A binary is the closed
result of all of it: if `check_dropin` is byte-identical, nothing that
could change its answer changed. That holds because no verdict here
judges by timing or by an unseeded random number, so a rerun of the
same bytes cannot answer otherwise (tools/gate_cache.py states the
premise).
With `CFT_REBOUND_ARTIFACT` in the key, a pass on the software backend
can never satisfy a run against a device; with the route variables, a
pass on one route never satisfies another.

Four things keep it from becoming a gate that cannot fail:
- `make check` never reads it;
- every skip prints itself, by name and key, with a tally at the end,
  and `make gate-cache-report` shows what is held;
- a failure retires the stamp, so a leg that failed is not skipped
  tomorrow on yesterday's pass;
- the cache lives under the build tree and is written by atomic rename,
  so it cannot travel between trees or machines, and a half-written
  stamp cannot be read as valid.

A change to documents only invalidates nothing, so `check-quick` then
skips every leg and passes having run none. That is correct, and it is
why the skip lines are loud.

## check-light's scaling, and what it leaves alone

Every banner prints the step count it actually ran, not the one its case
declares. Three families are not scaled, by design:
- the integrate-to-a-time cases name a time, not a count;
- the step-sequence cases, whose subject is two step criteria choosing
  different steps, drive `reb_simulation_steps(r, 1)` in their own loop,
  and the scaler leaves a 1 alone;
- the merge cases fire their collision at step 1,291 of 2,000, so a
  tenth would be a run in which nothing happens. They step through
  `(reb_simulation_steps)(...)`, whose parentheses suppress the scaling
  macro, and each fails rather than pass if no collision occurs.

## CI

.github/workflows/ci.yml runs on GitHub's ubuntu-24.04 and windows-2022
runners, the latter in MSYS2's MINGW64: `make third-party`, `libcft`,
`all programs wave-host`, then `make check-quick` for every push and
pull request, or `make check-light` nightly and by hand, each from a
cold cache, then `make python-lib check-python check-python-control`
with REBOUND's 5.1.1 wheel. A checker reads each tier's log and fails
unless every leg the recipe lists ran and gave its verdict. The runners
have no gmpy2, so there check_ring's cross-check of mpmath's two
backends compares one backend with itself, and says so ("one backend
only on this host"); the desktop's `make check` holds both. CI runs no
GPU leg.

## Python

`make check-python` runs `python/example_equivalence.py` through the
library `make python-lib` built: REBOUND's own ias15 against ias15_cft at
binary64, 13 values bit for bit, then the refusals, the Python API, the
automatic archive's guard, and a save, load, free and step at every
format, each resume held to the uninterrupted run. `make
check-python-control` is the same run at binary128, which must differ,
or the binary64 comparison would be binary64 against itself. Both are
in no tier; CI runs them after its tier, and `check_exports` holds that
every name Python calls is exported.

## On a GPU: `make HIP=1 check-gpu`

    make clean
    make HIP=1 [HIP_PLATFORM=nvidia HIP_ROOT=... HIP_ARCH=...] all programs
    make HIP=1 [the same variables] [GPU_EXPECT=TEXT] [GPU_LEGS=LEGS] [GPU_SKIP=LEGS] check-gpu

It runs this tree on `hip:0` as it is (tools/check_gpu.py). It is in no
tier, never consults the gate cache, and refuses by name where there is
no `hip:0`. It runs the witness's controls, the routes on the device and
the GPU seam test, then twenty legs with `CFT_REBOUND_ARTIFACT` naming
the device, which `tools/check_gpu.py --list` prints: the record-making
legs in their quick forms (check_records, check_equivalence,
check_program_engine, check_ensemble, check_ring, check_replay,
check_compare_run, check_zonal, check_reversal and check_corrector),
check_dropin in its `--light` form, and since 1.0 every way in: the
subprocess API (`gate_subprocess`), the drop-in's checkpoints
(`gate_real` at each of the three formats, three legs, and
`check_checkpoint`), Python (one leg, `check_python`, of the
`check-python` recipe and its control), `check_version`,
`check_record_grammar` and `check_dropin --wide256`. Its second line
runs the wave kernel's gate on the GPU, once the first has passed; the
two variables below choose which lines run.

- **The witness.** Every process a leg starts must print the device's
  `CFT_HIP_INFO` line, and its record, output and archive files must be
  the software backend's from the same arguments, byte for byte, but for
  what any two runs differ in, set aside by name. A program that runs
  itself again in children has each child held to its twin in the
  software replay, and a child that opens no device passes only in a
  mode named as one that opens none. Where strace is installed, every
  exec must be one the witness accounts for; on a host without it, as
  the WSL distribution the RTX 5060 Ti was measured in, nothing sees a
  process run past the witness.
- **The variables.** `GPU_ARTIFACT` is the device, `hip:0` by default.
  `GPU_EXPECT` is text the device line must contain, or nothing runs: on
  a host with two GPUs it names the one meant. `GPU_LEGS` and
  `GPU_SKIP` take names split by commas or spaces: the twenty legs, and
  `check_wave` for the second line.
  - `GPU_LEGS` runs only the legs it names, without the controls, the
    routes and the seam, and the second line only if it names
    `check_wave`. `GPU_LEGS=check_wave` alone runs the second line and
    not the first, which prints "check_gpu: NOT RUN (GPU_LEGS names
    check_wave alone)".
  - `GPU_SKIP` runs every leg but those, and names each one it leaves
    out as NOT RUN, so such a run is never reported as full.
    `GPU_SKIP=check_wave` leaves out the second line.
  - A second line left out prints "check_wave: NOT RUN (GPU_SKIP names
    it)" or "check_wave: NOT RUN (GPU_LEGS does not name it)". With
    neither variable set, both lines run. `hw/gpu/make_vars_test.py`
    holds each of these cases by `make -n`, and that the three tiers'
    commands are the same as before the change.
- **Python on a GPU host** needs `make HIP=1 python-lib`, on Linux, and a
  rebound module. Round 6 built REBOUND's module on both GPU hosts from
  the pinned clone with its own `setup.py build_ext`, without pip; with
  that module `check-rebound-match` prints "cannot compare" and does not
  refuse.
- **Its cost.** At the release candidate check_gpu took 1554 min on the
  RX 7600, under strace, and 790 min on the RTX 5060 Ti; then
  check_wave's line 31 and 19 min, and the seam script 167 and 83 s
  (docs/VALIDATION.md entry 60). Book a window for it.

## The GPU release gate

A release candidate is held on both GPUs by `hw/gpu/release_gate.sh`
(round 6), run from the project's Windows desktop. On each GPU it runs
`make HIP=1 check-gpu` in full, `GPU_LEGS` and `GPU_SKIP` cleared, so
check_wave's line runs too, then the seam script `hw/gpu/p1p2_seam.py`,
each in a fresh tree built from git bundles of the commit and the pins.
Nothing comes from the web.

    GATE_DIR=DIR hw/gpu/release_gate.sh bundles COMMIT
    GATE_DIR=DIR hw/gpu/release_gate.sh prepare rx|wsl COMMIT control+gate "UNTIL"
    # then PowerShell's Start-Process on the go.sh that prepare names
    GATE_DIR=DIR hw/gpu/release_gate.sh summary --joint RX_RUNDIR WSL_RUNDIR

- **The scripts.** `release_gate.sh` is the desktop's half: it refuses
  by name a host that does not answer, books the GPU in the project's
  TimeSheet, starts the host's half, `hw/gpu/gate_host.sh`, collects its
  logs and releases the bookings. The run is stopped 10 minutes before
  the booking ends. `DIR/config.sh` names the bundles, the hosts
  and the desktop's Python: the scripts are written for this project's
  two GPU hosts. `hw/gpu/gate_summary.py` reads a run into its host's
  summary and two runs into the gate's verdict, and
  `hw/gpu/make_vars_test.py` holds `GPU_LEGS` and `GPU_SKIP` (above).
- **The control comes first.** In the tree, check_record_grammar's
  expectation of its own control (a) is changed, the edit landing
  exactly once or refused, and `make HIP=1 check-gpu
  GPU_LEGS=check_version,check_record_grammar` must FAIL, naming
  check_record_grammar. A make that returns 0 refuses the gate after it.
- **The verdict.** A host's summary gives every leg's verdict, counts,
  witness line and time, by the host's clock and the desktop's, then
  check_wave's line, the seam, the tree's commit and status at the build,
  the lock and the end, and the control. Its own control then plants a
  failure in a copy of the run's logs, one at a time, each landing
  exactly once, and each must turn the verdict to FAIL by name. `summary
  --joint` is a PASS only when the RX 7600's run and the RTX 5060 Ti's,
  at one commit, are each a PASS of the control and the gate. A subset
  (`control+subset UNTIL PLAN`) is named as one, never as the gate.
- **p1p2_seam.py** is round 5's seam script (entry 58), kept byte for
  byte: entries 58 to 60 name it by its sha256, `f4e475dd...`, which a
  licence header would change, so it carries none. It is under this
  repository's licence, GPL-3.0-or-later (LICENSE, NOTICE), as the
  scripts beside it state in theirs.

At the release candidate `29df56b`, on 2026-12-09 and 10, the gate was
PASS on both GPUs: on the RX 7600 check_gpu 89 ok and 0 FAIL, 20 of 20
legs, check_wave 347 ok, and the seam 24 ok; on the RTX 5060 Ti the
same, with 88 ok, its WSL host having no strace for control g. Each
control failed by name, as it must (entry 60).

## The wave kernel's gate

`tools/check_wave.py` is a leg in every tier, on the host twin that
`make wave-host` builds, and check-gpu's second line runs it on the
kernel as `--device gpu --quick --expect '$(GPU_EXPECT)'`, unless
`GPU_LEGS` or `GPU_SKIP` leaves it out by the name `check_wave`. It
holds gate 4's arithmetic, the records, the attempts files, the plants
and the controls (docs/RING.md; docs/VALIDATION.md entry 56), and since
1.0 two parts more:
- **Part 7, `wave`'s refusals.** A case for each sentence in
  docs/PROGRAM.md's table but the missing GPU's: a run that must end in
  that exit status and whole sentence and no other, with nothing on
  stdout, and one flag stop, held after the header. It also reads every
  `die(` call in `wave`'s source and fails on one that is neither held
  by a case nor listed as unreachable with its reason. On the host twin
  at `4a2474a`, 57 calls are compiled: 52 held by 66 cases, and 5
  unreachable (MEASURED). A GPU build compiles 59: 51 held by 65 cases
  and 8 unreachable, read from the source; part 7 has not run on a GPU
  at these counts. It also holds that an `--attempts-dir`'s files are
  left as they were by a run that does not write them, in five
  scenarios.
- **Part 8, malformed problem files.** 118 files, written at check time,
  each run through `wave` and through the port, which must end alike,
  differing only where the port's format is wider than binary64, and
  no run may end in a signal. The same map as part 7's covers the port's
  problem reader: 33 `die(` calls, 27 held by a file and 6 unreachable
  (MEASURED at `4a2474a`).

Its scratch is `<build>/check_wave/<pid>`, removed after a pass unless
`--keep`, and never `<build>/wave/`, where `make HIP=1 wave` puts the
kernel.

## For a packager: what check_install and check_headers hold of an install

`tools/check_install.py`, in every tier, stages an install through
`DESTDIR` and holds the rest of what `make install` and `make uninstall`
do: a planted pre-1.0 `cft_ias15_state.h` removed and that said, and a
foreign one left and that said; `ias15_cft` and `wave` giving one
version; `examples/dropin.c` built by the printed drop-in line, and a
copy of `examples/` built with `examples/Makefile` against the stage,
whose `dropin` must print what the first prints; on Windows, no
installed program and no such example importing a `lib*.dll`, and the
drop-in program printing from a shell with no msys64 on PATH what it
prints in the build's; an uninstall that leaves nothing; a second
`make` that has nothing to do; and, in a copy of the tree under a path
with a space, `make all example`, the tiers' stage and `make
install-python-lib` working, with the install's printed lines holding
each directory as one word (CHANGELOG.md's check_install lines). On
macOS it passed once, at `29df56b` in `make check-quick`, with 32 `ok`
lines: Windows' 39 include 7 verdicts that only Windows has (the
`lib*.dll` imports and the shell with no msys64), and its made-newer
step ran both embeddings under GNU make 3.81, "(2 run)"
(docs/VALIDATION.md entry 60).

`tools/check_headers.py`, in every tier, installs into the build tree,
compiles every installed header alone and together as C and as C++,
taking every public function's address, and links and runs a subprocess
program and a drop-in program by the lines `make install` printed. Of
those lines it holds:
- the install's own `-L` exactly once in each, matching where the stage
  holds the libraries; any other `-L` only outside the source tree, the
  build tree and the stage, printed beside its library, as
  "-L/opt/rocm/lib for -lamdhip64" on a `HIP=1` install;
- exactly one include directory, matching where the stage holds the
  headers;
- no relative directory; and the same rules for directories given inside
  `-Wl,...`, after `-Xlinker`, or by `--library-path`, `-isystem`,
  `-iquote`, `-idirafter`, `--include-directory`, `-Wp,...` and
  `-Xpreprocessor`.

It does not hold `-B<dir>/`, a library named by its full path, a
response file (`@file`, `-Wl,@file`), or `-iprefix` with
`-iwithprefix`, each measured to add a directory with mingw gcc, nor
`-include` and `--sysroot`. None of these can appear in a printed line
unless `LIBS`, `REB_USEFLAGS`, `LIBDIR` or `INCLUDEDIR` is overridden on
make's command line. `LIBRARY_PATH`, `CPATH` and `C_INCLUDE_PATH` are
environment and are never printed; check_headers passes the environment
to its own compiles, so they could make its link tests pass for another
reason, though they cannot change the lines it judges (round 6's
verifier, MEASURED and READ).

## The source tree

    include/               the installed headers: what 1.0 promises
    src/ias15_cft.c        the engine: every floating-point operation a libcft call; the
                           standalone program, and with -DIAS15_CFT_LIBRARY the library half
    src/reb_integrator_cft.c   the drop-in: a struct reb_integrator over the engine
    src/cft_archive.c      the Simulationarchive: the cft_ fields, the probe, the loads
    src/cft_rebound_run.c  the subprocess API
    src/cft_supported.c    the refusal table both ways in walk, cft_support_rows
    src/wave/              the wave kernel: one source for the host twin and the GPU
    python/                the loader (cft_rebound.py) and check-python's script
    ref/ias15_ref.c        REBOUND's own IAS15 on the same problems
    tools/                 the gates (check_*.py, check_dropin.c), and the study's tools
    tests/                 the archive gates and gate_real, the checkpoint seam
    examples/              dropin.c, roundtrip.c and a REBOUND program's Makefile
    hw/                    the card's and the GPUs' tooling
    data/problems/         the problems; programs/ the sequencer programs
    results/               the precision sweep's records and tables
