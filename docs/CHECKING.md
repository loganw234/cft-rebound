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
| `make check` | every gate at every format; it **never skips** | 32 legs, 4 h 20 min on the project's Windows desktop beside other work, at `4f53e4d` (2026-12-04) |
| `make check-quick` | the same gates with cheaper arguments, skipping a leg whose inputs are what they were when it last passed | cold on GitHub's runners, 1 h 20 min on Windows and 1 h 54 min on Linux a job, at 32 legs (2026-12-03, one run each) |
| `make check-light` | every case, with most step counts scaled to a tenth | 32 legs, 2 h 9 min from clean, build included, on the desktop beside other work, at `882b963` (2026-12-04, one run) |

`make check` is the target whose meaning must not change, so it always
executes everything, and a release is held to it. `check-light` is a
fast signal from everything, never a substitute for it. Every leg is a
line in each tier's recipe in the Makefile, and `make check-pins` runs
first in each: it refuses a `third_party/` clone not at its MANIFEST
commit, and a README whose cft-fp256 row names another.

On Windows, give every `make` the variables the README's "Building"
names, and keep mingw64's `bin` on PATH: the programs the gates run
need it.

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
    make HIP=1 [the same variables] [GPU_EXPECT=TEXT] [GPU_LEGS=a,b] [GPU_SKIP=a,b] check-gpu

It runs this tree on `hip:0` as it is (tools/check_gpu.py). It is in no
tier, never consults the gate cache, and refuses by name where there is
no `hip:0`. It runs the witness's controls, the routes on the device and
the GPU seam test, then the record-making legs in their quick forms with
`CFT_REBOUND_ARTIFACT` naming the device, and since 1.0 every way in:
the subprocess API (`gate_subprocess`), the drop-in's checkpoints
(`gate_real` at all three formats, and `check_checkpoint`), Python (the
`check-python` recipes), `check_version`, `check_record_grammar` and
`check_dropin --wide256`. Its second line runs the wave kernel's gate on
the GPU.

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
  a host with two GPUs it names the one meant. `GPU_LEGS` runs only
  those legs, without the controls, the routes and the seam;
  `GPU_SKIP` runs every leg but those, and names each one it leaves out
  as NOT RUN, so such a run is never reported as full.
- **Python on a GPU host** needs `make HIP=1 python-lib`, on Linux, and a
  rebound module. Round 6 built REBOUND's module on both GPU hosts from
  the pinned clone with its own `setup.py build_ext`, without pip; with
  that module `check-rebound-match` prints "cannot compare" and does not
  refuse.
- **Its cost.** On the RX 7600 a full run took 23 h 41 min, then 33 min
  for check_wave and the seam script (round 6, 2026-12-02 to 12-03,
  under strace). Book a window for it. [G2: the release gate's script
  and its cost on both GPUs.]

## The wave kernel's gate

`tools/check_wave.py` is a leg in every tier, on the host twin that
`make wave-host` builds, and check-gpu's second line runs it on the
kernel as `--device gpu --quick --expect '$(GPU_EXPECT)'`. It holds gate
4's arithmetic, the records, the attempts files, the plants and the
controls (docs/RING.md; docs/VALIDATION.md entry 56). Its scratch is
`<build>/check_wave/<pid>`, removed after a pass unless `--keep`, and
never `<build>/wave/`, where `make HIP=1 wave` puts the kernel.

## For a packager: what check_headers holds of an install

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
