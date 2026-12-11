# cft-rebound

[![ci](https://github.com/loganw234/cft-rebound/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/loganw234/cft-rebound/actions/workflows/ci.yml)

REBOUND's IAS15 integrator with every floating-point operation done by
libcft, the IEEE 754 library of the cft-fp256 project, at binary64,
binary128 or binary256. At binary64 it is REBOUND's own IAS15, bit for
bit, which every suite tier checks. That holds against a REBOUND compiled
without floating-point contraction, as this tree builds it: GCC's
`-std=c99` gives that, and clang needs `-ffp-contract=off`, which the
Makefile passes; a REBOUND built with clang's defaults, which may include
some macOS builds, fuses `a*b + c` into one FMA, and its IAS15 then differs
from the port's in the last bit. At every format it gives the same
bits on each backend libcft runs it on: the software backend on the CPU,
and a GPU through libcft's `hip:N` device. A REBOUND program changes one
line to use it, and Python reaches it by name.

It is for a small system integrated accurately: up to 1,024 bodies,
where the error should be the method's and not binary64's, such as the
phase of a regular orbit past a few million orbits, or a close
encounter. At REBOUND's default tolerance a binary64 Kepler run's error
is its round-off, four orders of magnitude above the method's own, and
binary128 removes it; binary256 rarely adds to that, and binary64 is
enough for most work (docs/HORIZON.md). The price is speed: the wide
arithmetic is a software library, and a step at binary64 is about 3,000
to 4,000 times REBOUND's ("What it costs").

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/figures/formats-dark.svg">
  <img src="docs/figures/formats-light.svg" alt="Two line charts of a run's relative energy error against time, on a log scale. Left, two-body Kepler at REBOUND's default tolerance over 195 orbits: binary64 wanders between 7e-16 and 5.3e-15, and binary128 and binary256 lie on one line, rising steadily from 1.2e-20 to 4.6e-19. Right, the outer solar system at a fixed step of 20 days: binary64 between 2.5e-18 and 9.2e-16 over 1,200 years, binary128 between 3.7e-36 and 7.8e-34 over 1,200 years, and binary256 between 2.5e-36 and 4.9e-36 over the 300 years it was run.">
</picture>

*What each format buys:* the energy error of each sample against time,
scored from the record's exact bits (MEASURED on 2026-09-09, the software
backend; docs/VALIDATION.md entry 8). On Kepler at REBOUND's default
tolerance, binary64's error is its round-off, four orders above the
method's own; binary128 and binary256 give the method's own, the same
to every digit printed. On the outer solar system at a step of 20 days,
binary128 is at its own round-off floor, and binary256 goes under it.
The data are
docs/figures/formats.csv, copied from results/, and
docs/figures/make_figures.py draws every figure here.

This is 1.0.0, released as source only, the tag `v1.0.0` (CHANGELOG.md;
docs/RELEASE-1.0.md, the release notes). CHANGELOG.md lists what 1.0
does and how it got there. The FP256 card of the project's earlier
rounds, an FPGA card, is not part of 1.0: no gate of 1.0 ran on it, and
an artifact naming a card's `.xclbin` is outside what 1.0 supports
(docs/history/HARDWARE.md has what the card measured).

## What 1.0 supports, and what holds it

| | the software backend (CPU) | `hip:N` (a GPU) | the wave kernel |
|---|---|---|---|
| formats | binary64, binary128, binary256 | the same three, with the software backend's bits: held by every leg below at binary64, and at binary128 and binary256 by the cases named under the table | binary64 only: the FMA form, in the GPU's own arithmetic |
| the standalone program, `ias15_cft` | `make check` | `make HIP=1 check-gpu` | `wave`, held by `tools/check_wave.py` |
| the C drop-in: steps | `make check` | `check_dropin --light`, `check_corrector --library`, `check_dropin --wide256` | - |
| the C drop-in: checkpoints | `make check` | `gate_real` at all three formats; `check_checkpoint`, binary64 only in its quick form | - |
| the subprocess API | `gate_subprocess` | `gate_subprocess`'s quick form: its cases at binary64, and its long line at binary256 | - |
| Python | `make check-python` and its control: steps, save, load and resume at all three formats | the same two recipes, on the device | - |
| platforms | Windows (MSYS2 MINGW64): `make check`. Linux (Ubuntu 22.04 under WSL2, gcc 11.4): `make check`. macOS (arm64, Apple clang): `make check-quick`, run once | Linux only, WSL included: the build reads `HIP` only off Windows | as `hip:N`; the host twin builds on Windows too |
| GPUs measured | - | RX 7600 (gfx1102, ROCm), RTX 5060 Ti (sm_120, HIP's NVIDIA layer); no other HIP device has run (one built for its own `HIP_ARCH` is BELIEVED to work) | the same two |

These gates hold the bits to a reference and fail on any that differs:
REBOUND's own IAS15 at binary64, the port's own records and runs at the
wide formats, the software backend's run of the same arguments for
`hip:N`, and the port for the wave kernel.

- **The CPU:** `make check`, 33 legs, passed at the release candidate
  `29df56b` on the project's Windows desktop, 2026-12-08 22:15 to 12-09
  01:46, from clean. On Linux, in cft2204 (Ubuntu 22.04 under WSL2 on
  the same desktop, gcc 11.4), the same 33 legs passed at `29df56b` from
  a fresh clone on 2026-12-11, rc 0, one run: each leg printed as many
  verdicts as on Windows, but check_install, without the 7 that only
  Windows has, and gate_real, whose two real-limit cases print `n/a` at
  each format where a long is 8 bytes, as on macOS.
  On macOS (arm64, Apple clang 21, GNU make 3.81) `make check-quick`
  passed at `29df56b` on 2026-12-08, 33 legs, all executed, one run. CI
  runs `make check-quick` and the Python recipes on Linux and Windows
  for every push, and `make check-light` nightly; on `29df56b` both
  jobs passed (docs/VALIDATION.md entry 60).
- **`hip:N`:** the GPU release gate (docs/CHECKING.md) ran `make HIP=1
  check-gpu` in full, then the seam script, on both GPUs at the release
  candidate `29df56b` on 2026-12-09 and 10, every process held to the
  software backend's: PASS on each. On the RX 7600, check_gpu 89 ok and
  0 FAIL, 20 of 20 legs, check_wave 347 ok and the seam 24 ok; on the
  RTX 5060 Ti the same, with 88 ok, its WSL host having no strace for
  one control. Each run began with a planted failing leg, which failed
  by name (docs/VALIDATION.md entry 60).
- **`hip:N` at binary128 and binary256** holds what check-gpu's quick
  forms run there:
  - `check_version` and `check_record_grammar` at all three formats;
  - `check_python`'s save, load and resume at all three, and its
    control's 252-step run at binary128;
  - `gate_real`, whole, at each format;
  - `gate_subprocess`'s record line past 64 KiB at binary256 (its other
    cases are binary64);
  - `check_dropin --wide256`;
  - `check_zonal`'s selftest and its integrations at all three;
  - `check_reversal`'s two-step carry at binary128 and binary256;
  - `check_compare_run`'s binary128 difference (`--format-diff fp128`)
    and its case 4, a binary128 record held at its own format;
  - the routes, forced on, at all three.

  Its other legs are binary64 on the device.
  `check_dropin --wide`, the drop-in's binary128 cases, runs on the CPU
  only; the drop-in still steps at binary128 on the device, in
  `gate_real`, `check_version` and `check_python`. 13 of the tiers' 33
  legs do not run on a GPU (entry 60).
- **The tier, and three children.** `hip:N` runs the pinned
  cft-fp256's default tier, generic at `96d99d8`: every device line of
  the gate that prints a tier says `tier generic`, none `tier fixed`,
  and `CFT_HIP_TIER=fixed` is not gated. A
  pin past cft-fp256's G3E makes the default fixed, and the device line
  then says `tier fixed`. Three of `gate_real`'s child modes open no
  device and pass with no device line, so check-gpu cannot tell one that
  opened the software backend from one that opened nothing; at 1.0 they
  only load archives and never step.
- **The wave kernel:** its records were the port's, bit for bit, on both
  GPUs (docs/VALIDATION.md entry 56), and on round 6's ladder every
  member of 527 Saturn-ring waves was the port's, and every member of
  1,755 the other GPU's and the host twin's (2026-12-04; docs/PROGRAM.md,
  "The ladder").
- **"On the GPU"** means every process opened the GPU, not that every
  operation ran there: on the RX 7600, 79 of 19,434 counted calls of a
  binary64 Kepler run ran on the host, by design (entry 60).

## What it costs

**On the CPU,** at binary64, where the port is REBOUND bit for bit, it
is about 3,000 to 4,000 times slower than REBOUND a step. At the release
candidate `29df56b`, on the project's Windows desktop, shared, three
runs a row, medians, MEASURED on 2026-12-10 (docs/VALIDATION.md entry
60). Each process by the parent's clock around it:
- 512 bodies, 3 steps: 157.6 s against 0.15 s;
- Kepler, 200 steps: 2.81 s against 0.10 s, most of REBOUND's being its
  process starting.

A step, with REBOUND's process start taken out (its run of no step
subtracted from a long run, by the parent's clock) and the port's by
its own clock, which starts after its process has: 4.1 µs against 13.4
ms on Kepler, about 3,300 times, and 6.5 µs against 24.9 ms on the outer
solar system, about 3,800 times. On the outer solar system REBOUND did
79,100 steps a second by the parent's clock, its process start
included, and the port 40.2 at binary64, 12.1 at binary128 and 4.0 at
binary256 by its own. At binary64 the port's bits are REBOUND's own, so
its 3,000 to 4,000 times REBOUND's step buys only the ability to change
format. On this shared desktop the port's rows took up to 17 % less time
on 12-10 than in their runs on 12-09.
Entry 37's rows (248.7 s against 0.11 s, 4.9 s against 4 ms) were
amd-arc-box's (Ubuntu 24.04, 36 threads, the host of the project's
Alveo U50C card), which was not run at the release candidate. Memory
and time: "Scope".

**On a GPU, `hip:N` gives the same bits, and is not yet the fast
path**: most library calls are a kernel launch each, and IAS15 makes
many small ones. Both GPUs at `29df56b`, MEASURED on 2026-12-10, the
median of three runs a row, each range spanning the three formats
(entry 60). The RTX 5060 Ti's rows are timed by the desktop's clock
around each run in WSL, the whole process less an empty `wsl.exe` call,
its software backend on the same desktop's CPU; the RX 7600's by the
program's own clock on nvidia-box, the Linux host that holds it.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/figures/gpu-hip-dark.svg">
  <img src="docs/figures/gpu-hip-light.svg" alt="A dot plot of hip:0's time on the RTX 5060 Ti over the software backend's, on a log scale with a line at 1 times, one dot for each format in four rows. Two-body Kepler, loop engine: 11.6 to 16.8 times. Two-body Kepler, program engine: 3.9 to 4.8 times. One 64-body ring wave, loop engine: 0.46 to 0.71 times. One 64-body ring wave, program engine: 0.40 to 0.65 times. Binary256 is the lowest of the three in every row but the Kepler program engine's, where binary128 is.">
</picture>

*hip:0 against the software backend, on the RTX 5060 Ti:* a run's time
over the software backend's, the median of three runs a row, at each
format (MEASURED on 2026-12-10 at `29df56b`, entry 60). Under 1× the GPU
is the faster: only on the ring wave, where a call carries a vector. The
RX 7600 is not drawn: its software rows were thermally limited, so it
has no ratio. The data are docs/figures/gpu_hip_vs_software.csv, each
run's times from G4's log in `archive/round6-ledger.zip`.

| problem, engine | RTX 5060 Ti: wall time over the software backend's | µs a library call | RX 7600: wall time, s | µs a library call |
|---|---|---|---|---|
| two-body Kepler, loop engine | 11.6 to 16.8 | 152 to 190 | 32.7 to 159.1 | 295 to 457 |
| two-body Kepler, program engine | 3.9 to 4.8 | 189 to 276 | 8.2 to 35.7 | 339 to 700 |
| one 64-body ring wave, loop engine | 0.46 to 0.71 | 179 to 244 | 11.5 to 25.1 | 307 to 447 |
| one 64-body ring wave, program engine | 0.40 to 0.65 | 212 to 280 | 7.5 to 15.8 | 325 to 487 |

The RX 7600's host CPU was at 88 to 91 °C from the fourth row on, and
at 1,300 to 2,400 MHz from the second round on (3,500 idle); the third
run of a row came out -6.7 % to +7.7 % against the first. Its software
rows were thermally limited, so it has no ratio here (entry 60). By
each one's program clock, the RTX 5060 Ti's rescaled by 1/0.94201 for
the rate of WSL's monotonic clock, which the program reads, the RX 7600
took 1.60 to 2.65 times the RTX 5060
Ti's time a run: 2.00 to 2.65 on Kepler, 1.60 to 1.92 on the ring wave.
How much of that is its hot host is not measured, and it is BELIEVED a
few per cent, from three rows run cool.

So `hip:N` wins only where a call carries a vector. On the 64-body ring
wave it takes 0.40 to 0.71 of the software backend's time on the RTX
5060 Ti, at every format and on both engines, and 0.40 to 0.46 at
binary256; on two-body Kepler it is 3.9 to 16.8 times slower. A run's
time over its library calls was 152 to 280 µs on the RTX 5060 Ti and
295 to 700 µs on the RX 7600 in every row, two bodies or 64, at each
format and on both engines.

Library calls a run, the trailer's `calls=`, the same in every run on
both backends; in brackets, those that stay on the host, all
`cft_class`, counted under gdb on the RX 7600 from 2026-12-10 23:38 to
12-11 00:43 (the RTX 5060 Ti's split is BELIEVED the same: its WSL host
has no gdb). Every other call enters
libcft's GPU backend.

| problem, engine | binary64 | binary128 | binary256 |
|---|---|---|---|
| two-body Kepler, loop engine | 111,019 (494) | 251,481 (1,002) | 347,703 (1,350) |
| two-body Kepler, program engine | 24,039 (494) | 40,230 (1,008) | 51,003 (1,350) |
| one 64-body ring wave, loop engine | 37,451 (84) | 59,205 (118) | 56,165 (108) |
| one 64-body ring wave, program engine | 22,956 (86) | 35,018 (120) | 32,429 (108) |

**The wave kernel is the fast path, at binary64.** Round 6's ladder
(docs/PROGRAM.md): a Saturn ring of 64-body waves, 7 massive bodies and
57 test particles each, 362 steps from a first step of 600 s. At
`29df56b`, the median of three runs a row, MEASURED on 2026-12-10
(entry 60). "Whole run" is the process by the host's clock, opening the
GPU and writing the record included: `date` around it on nvidia-box for
the RX 7600, ROCm on native Linux, and the desktop's clock around the
WSL call, less an empty one, for the RTX 5060 Ti. "Kernel" is the
program's own timer around its stepping launches, the RTX 5060 Ti's
rescaled by the measured rate of WSL's monotonic clock, which that
timer reads: 0.94201 of the desktop's.

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/figures/wave-dark.svg">
  <img src="docs/figures/wave-light.svg" alt="A horizontal bar chart of system-steps a second on two rungs of the ladder. 527 waves: the host twin on one CPU core about 1,000, the RX 7600 55,000, the RTX 5060 Ti 63,000. 1,755 waves: the host twin about 1,000, the RX 7600 59,000, the RTX 5060 Ti 67,000.">
</picture>

*The wave kernel against its host twin:* system-steps a second on the
ladder's two rungs. The GPUs' are by the kernel's own timer, the median
of three runs at `29df56b` (MEASURED on 2026-12-10, entry 60), the RX
7600's with its host CPU at 89 to 90 °C; the host twin's is by its own
`wall_seconds`, one run a rung on 2026-12-04 in the ladder's replay,
which also wrote its attempts records, on the desktop shared with other
work (MEASURED, round 6's G3, in `archive/round6-ledger.zip`). The two
were not timed alike, so the gap these figures give, 52 to 70 times, is
approximate. The data are docs/figures/wave_ladder.csv.

| waves (particles) | RX 7600: whole run | kernel | system-steps a second, by the kernel | RTX 5060 Ti: whole run | kernel | system-steps a second, by the kernel |
|---|---|---|---|---|---|---|
| 527 (30,039) | 3.94 s | 3.45 s | 55,000 | 3.67 s | 3.03 s | 63,000 |
| 1,755 (100,035) | 11.98 s | 10.83 s | 59,000 | 10.41 s | 9.49 s | 67,000 |

The RX 7600's kernel ran with its host CPU at 89 to 90 °C. On 2026-12-04,
the same two rungs on the project's desktop CPU, shared: the host twin
(`wave --device host`, the hardware's binary64 on one core) ran the
527-wave rung in 179 s and the 1,755 in 667 s by its own `wall_seconds`
(181 s and 676 s around the process), about 1,000 system-steps a second.
The port, in libcft's software binary64, took from 06:50 to 14:44 to
replay the 527 members on two shared hosts, four to six at a time on the
desktop, and would take about 130 core-hours for the 1,755.

## Quickstart

Each block was run on the project's Windows desktop as written, or for
the C fragments inside a whole program, except where it says otherwise:
on 2026-12-04 at main `4f53e4d`, and every block but Python's again on
2026-12-08 at `4a2474a`.

### Building

On Linux, with git, gcc and g++, GNU make 3.81 or later and a Python
that has mpmath (on Debian and Ubuntu, `gcc` alone brings no g++:
install `g++`, or `build-essential`, which has both):

    make third-party        # clone the pinned upstreams; refuses any other commit
    make libcft             # libcft, from the pinned cft-fp256
    make all programs       # ias15_cft, ias15_ref, both libraries, the sequencer programs

The C++ compiler builds `wave`'s host twin, which `make install` and
every check tier build. The Makefile leaves `CXX` at make's own default:
`g++` in GNU make, on Linux and in MSYS2 (MSYS2's make 4.4.1 prints `CXX
= g++`, MEASURED), and `c++` in Apple's make 3.81 (the Mac's log
compiles `wave_host` with `c++`, MEASURED).

`make third-party` downloads, so it was not run here; CI runs these lines
on Linux and Windows for every push.

On macOS, the same lines, with Apple's Command Line Tools: clang, its
`c++`, and the GNU make 3.81 they ship. The run there was given
`PYTHON=/usr/bin/python3`, the Mac's own, with mpmath. At `29df56b`, on
arm64 with Apple clang 21, `make libcft` and `make all programs
wave-host` built in a fresh clone given the pins, each rc 0, and `make
check-quick` passed, run once (MEASURED on 2026-12-08, docs/VALIDATION.md
entry 60). `make check-python` there also needs REBOUND's wheel, `pip
install rebound==5.1.1`, and was not run on a Mac: Python on macOS is
not measured in 1.0 (entry 60, "What this does not establish").

On Windows, with MSYS2's MINGW64 toolchain from Git Bash (its gcc
package carries g++), and the same variables for every `make` below:

    export PATH="/c/msys64/mingw64/bin:$PATH"     # the 64-bit toolchain, first
    make OS=Windows_NT TMP=C:/Users/you/AppData/Local/Temp TEMP=C:/Users/you/AppData/Local/Temp \
         PYTHON=C:/path/to/python.exe libcft all programs

Give `PYTHON` a Python that has mpmath: the PATH line makes a bare
`python` MSYS2's, which has none, and `tools/oracle.py` then stops at
"No module named 'mpmath'" (MEASURED). Below, `$PYTHON` is that
interpreter. The programs link winpthreads statically, so
`ias15_cft.exe`, `wave.exe` and a drop-in program built by `make
install`'s lines start from any shell, with no msys64 directory on PATH:
each imports only `KERNEL32.dll` and `msvcrt.dll` (MEASURED).

A tree whose path has a space builds and installs (round 6, MEASURED in
`check_install`, a leg of every tier).

### The drop-in, from C

The integrator runs in your process, called by REBOUND's own driver, so
your program keeps its API. Build with the drop-in's two lines that
`make install` prints ("Installing"):

    #include "rebound.h"
    #include "cft_ias15.h"
    #include "cft_archive.h"

    cft_ias15_register("ias15_cft");                   /* once per process */
    struct reb_simulation *r = reb_simulation_create();
    reb_simulation_add_fmt(r, "m", 1.0);
    reb_simulation_add_fmt(r, "m a e", 1e-3, 1.0, 0.1);
    struct cft_ias15_state *s = reb_simulation_set_integrator(r, "ias15_cft");
    s->format = CFT_FP128;         /* CFT_FP64 is REBOUND's own ias15, bit for bit */
    reb_simulation_integrate(r, 100.0);                /* REBOUND's own call */
    reb_simulation_save_to_file(r, "run.bin");         /* the wide state goes in whole */

and in a later process:

    cft_ias15_register("ias15_cft");
    enum cft_archive_status st;
    struct reb_simulation *r = cft_archive_load("run.bin", -1, CFT_FP128, NULL, &st);
    if (!r) return 1;                                  /* refused by name, on stderr */
    reb_simulation_integrate(r, 200.0);

Run here: the load said "restored exactly", and the resumed run ended on
the bits of one run straight to t = 200. `examples/dropin.c` is a
runnable whole of it at binary256, which `make example` builds against a
staged install and runs.

The state's settings (include/cft_ias15.h) are `format`, fixed from the
first step; `epsilon`, 1e-9 as REBOUND's, 0 for a fixed step; `min_dt`;
`adaptive_mode`; `max_iter`; `arith_fma`; and `accurate`. A fresh state's
`max_iter` is 0, which the first step resolves to the format's default,
12, 24 or 60.

**One process, one engine.** While one ias15_cft simulation lives,
another is refused by name at every step ("ias15_cft: another simulation
is already using this integrator. ... free the other simulation first."):
its `t` stays, and its `steps_done` counts each refusal, as REBOUND counts
a failed step. The first step also fixes the format and the size for
the process: another format is refused, and so is growth past the first
step's N unless `cft_ias15_reserve(n)` came first. Only one custom
integrator can be registered in a process: REBOUND 5.1.1 hangs on a
second.

**Which REBOUND.** The install's lines leave `-lrebound` and REBOUND's
`rebound.h` to you, and the drop-in reads REBOUND's structs, so build
against the pinned REBOUND: `bdfda4bd`, 5.1.1 and six commits, whose
`rebound.h` is the 5.1.1 wheel's ("Licence and provenance"). `make
third-party` clones it into `third_party/rebound`, and `make librebound`
builds its library as `build/librebound.a`, which `make install` does
not install. Every C gate links that REBOUND. Nothing on the C path
checks which one you link, as `make python-lib` does for the wheel's
header, and another REBOUND is not supported.

### The subprocess API

For a caller that keeps the engine out of its address space:
`cft_rebound_steps()` writes the simulation as a problem file, runs the
installed `ias15_cft` program, and reads the result back into
`r->particles`. Build with the subprocess lines `make install` prints:

    #include "cft_rebound.h"

    struct cft_rebound_options opt = {0};   /* zeroed: binary64, and a FIXED step of r->dt */
    opt.format  = CFT_REBOUND_FP128;
    opt.epsilon = 1e-9;                     /* REBOUND's adaptive default */
    struct cft_rebound_result res;
    if (cft_rebound_steps(r, 1000, &opt, &res) != 0) return 1;
    printf("energy %s\n", res.energy_hex);  /* exact, in the run's own format */

Ask for a whole run in one call: the wide state does not survive it, and
a run split in two lands on other bits (one to six ulps over twenty
Kepler steps, docs/VALIDATION.md entry 23). A setting the port cannot
honour is refused before anything runs, with 1 returned and the reason
printed. When `ias15_cft` itself fails, because it cannot be found or
started, refuses its device or stops mid-run, the call returns non-zero
and leaves `r` untouched, and prints one line of its own after whatever
the program or the shell printed:

    cft_rebound: C:/no/such/dir/ias15_cft.exe failed: it exited with status 1 (see the record
    file ...; if it did not start, is ias15_cft on PATH, or CFT_REBOUND_IAS15 set?)

Run here with `opt.program` naming a missing file, and with an artifact
the program refuses at open: each returned 1 with `r->t` still 0. With
`opt.program` left NULL the call runs `$CFT_REBOUND_IAS15` if it is set;
else the program at the path fixed when the library was built, which
`make install` makes the installed one, if that file is there; else
`ias15_cft` on PATH. `opt.verbose` echoes the command first, on a line
beginning `cft_rebound runs: `. `examples/roundtrip.c` is the worked
example.

### Python

Build the library against the REBOUND wheel your interpreter has, the
version tested:

    pip install rebound==5.1.1   # downloads, so not run here; CI installs this wheel on every push

`make python-lib` runs `check-rebound-match` before it links, which
refuses a wheel whose `rebound.h` is not the pinned REBOUND's, line
endings aside, and names both files. Then check it:

    make python-lib         # build/libcft_ias15.so (.dylib on macOS, .dll on Windows)
    make check-python       # REBOUND's own ias15 against it, 13 values bit for bit

That comparison holds where your wheel's REBOUND was compiled without
floating-point contraction, as on the CI's Linux and Windows. REBOUND's
setup.py passes `-ffp-contract=off` only when `FFP_CONTRACT_OFF` is set
in the environment of its build, and REBOUND's own
`reb_check_fp_contract()`, from Python
`rebound.clibrebound.reb_check_fp_contract()`, returns non-zero where
its library fused `a*b + c` (READ at the pin: setup.py:51-53,
src/rebound.c:270). Python on macOS is not measured in 1.0.

Then, from the repository's root:

    import sys
    sys.path.insert(0, "python")
    import rebound, cft_rebound

    lib = cft_rebound.load()                    # finds build/libcft_ias15.{so,dylib,dll}
    sim = rebound.Simulation()
    sim.add(m=1.0)
    sim.add(m=1e-3, a=1.0, e=0.1)
    sim.integrator = "ias15_cft"
    cft_rebound.configure(lib, sim, format="fp128")   # epsilon stays REBOUND's 1e-9
    sim.integrate(100.0)
    sim.save_to_file("run.bin")                 # the wide state goes in whole

In a new process, `cft_rebound.load()` and then
`rebound.Simulation("run.bin")`. Run here with Python 3.12.15 and the
5.1.1 wheel: the resumed run ended on the bits of one run straight to
t = 200. A `sim.copy()` is a second simulation, so the one-engine rule
above applies to it. docs/PYTHON.md has what that does from Python, the
loader, the Windows rule and the rest.

### The standalone program

    build/ias15_cft --format fp128 --problem data/problems/kepler.txt --dt 0.05 --epsilon 0 \
                    --steps 252 --sample 63 --max-iter 24 > kepler_fp128.rec
    $PYTHON tools/oracle.py kepler_fp128.rec      # a Python with mpmath ("Building")

A record is text with every value an exact hex float (docs/RECORD.md), so
two records diff bit for bit, and the oracle scores one from its exact
bits: run here, max dE/E 1.447e-23 over two orbits. The program's own
`--max-iter` is REBOUND's 12 at every format: pass 24 at binary128 and
60 at binary256, the caps the other ways in choose. docs/PROGRAM.md has
its options, problem files and ensembles.

### On a GPU: `hip:N`

None of this block was run here, since the build reads `HIP` only off
Windows. The two build lines are the ones round 5 built its GPUs with
(docs/VALIDATION.md entries 54 and 55); the last line is an example run:

    make clean
    make HIP=1 PYTHON=python3 all programs                     # ROCm: the RX 7600
    make HIP=1 PYTHON=python3 HIP_PLATFORM=nvidia HIP_ROOT=/opt/rocm-7.2.4 HIP_ARCH=120 \
         all programs                                          # HIP's NVIDIA layer: the RTX 5060 Ti
    CFT_REBOUND_ARTIFACT=hip:0 CFT_HIP_INFO=1 build/ias15_cft --format fp128 \
         --problem data/problems/kepler.txt --steps 100 --max-iter 24 > kepler_gpu.rec

`CFT_REBOUND_ARTIFACT` names the device for every way in, unless
`cft_ias15_set_artifact()`, `opt.artifact` or `--artifact` names one
first, and `CFT_HIP_INFO=1` makes libcft name the device it opened, on
stderr. `make clean` first: a tree built without `HIP=1` keeps a
software-only libcft, and `hip:0` is then refused by name. For Python,
`make HIP=1 python-lib`.

### The wave kernel

`wave` is a program of its own: many small systems at once, each by the
port's IAS15 step in the FMA form, in the hardware's binary64, one
system a workgroup on a GPU. It reads the port's problem files, at most
64 bodies a system, and writes the port's record, meant to be the bits
of `ias15_cft --format fp64 --arith fma` and held to them on named runs
(the support table). `--device host`, the default, runs the same source
on the CPU, the host twin:

    make wave-host
    build/wave_host --problem data/problems/kepler.txt --dt 0.05 --steps 252 --sample 252 > kepler_wave.rec
    $PYTHON tools/compare_run.py kepler_wave.rec --problem data/problems/kepler.txt \
            --format fp64 --arith fma --rerun-engine loop

Run here: the record was this tree's `ias15_cft` rerun, "IDENTICAL: 2
samples, 36 values, and its trailer", RESULT: PASS. On a GPU host (not
run here; round 6 ran the kernel on both GPUs on 2026-12-04):

    make HIP=1 [the HIP variables above] wave
    build/wave --device gpu --device-info        # the GPU it would use; runs nothing
    build/wave --device gpu --problem FILE ... > waves.rec

It refuses by name, before anything runs, what it does not carry: any
format but binary64, REBOUND's form, a system of more than 64 bodies, a
malformed problem file, and the rest. docs/PROGRAM.md has its options,
every refusal's sentence, its limits and the ladder.

## Installing

    make install PREFIX=/usr/local     # DESTDIR=... is honoured; make uninstall removes it all

with the same variables as the build (on Windows, `OS=Windows_NT` and
the rest). It installs the six headers in `include/` and libcft's three;
the libraries `libcft_rebound.a`, `libcft_ias15.a` and `libcft.a`; and
in `bin/` the `ias15_cft` program, which the subprocess API runs, and
`wave` beside it: the wave kernel in a tree built with `HIP=1`, the host
twin otherwise, and the install says which. It then prints a compile
and a link line for each way in, with your paths, to copy into your own
build; `examples/Makefile` is a REBOUND program's makefile with them
added. `ias15_ref` is not installed, nor the Python library, which is
built against the REBOUND wheel of one interpreter: `make
install-python-lib` copies it into `LIBDIR` (docs/PYTHON.md).

- **Windows** (MSYS2 MINGW64, run here at `4a2474a` into a scratch
  PREFIX): the printed lines carry `-DBUILDINGLIBREBOUND`, for a REBOUND
  linked statically, and `-l:libwinpthread.a`. The installed
  `ias15_cft --version` and `wave --version` ran from a PowerShell whose
  PATH held only `C:\Windows\System32` and `C:\Windows`, and both
  examples, built against the install, ran.
- **Linux:** the same lines without the define, and with `-lm` in place
  of `-lws2_32 -l:libwinpthread.a`. CI's ubuntu-24.04 job runs
  `check_install` for every push.
- **With a GPU** (Linux; not run here): `make HIP=1 [the HIP variables]
  install`. The printed lines add the GPU runtime after `-lrebound`:
  `-L/opt/rocm/lib -Wl,-rpath,/opt/rocm/lib -lamdhip64 -lstdc++` on ROCm,
  and `-L/usr/local/cuda/lib64 -Wl,-rpath,/usr/local/cuda/lib64 -lcudart
  -lstdc++ -lpthread -ldl -lrt` under HIP's NVIDIA layer (round 6,
  MEASURED on the RX 7600 and the RTX 5060 Ti). In `examples/Makefile`
  set `HIP=1` and the same HIP variables.
- **macOS** (arm64, Apple clang 21, GNU make 3.81): `check_install`
  passed there once, in `make check-quick` at `29df56b` on 2026-12-08
  (docs/VALIDATION.md entry 60): an install into a stage and over one
  from before 1.0, the installed `--version`s, `examples/dropin.c` built
  by the printed drop-in line and run, `examples/Makefile` against the
  install, an uninstall leaving nothing, and a copy of the tree under a
  path with a space. The printed lines' form there is not given here:
  take them from your own install.
- **Over an install from before 1.0,** `make install` and `make
  uninstall` remove the `cft_ias15_state.h` it left (1.0 has no such
  header) and say so; a file of that name that no install wrote is
  left, and that is said too.
- **A PREFIX with a space** installs, and the printed `-I` and `-L` are
  quoted where the directory has one. `examples/Makefile` does not take
  such a PREFIX given as an absolute path: it hands `-I$(PREFIX)/include`
  and `-L$(PREFIX)/lib` to the shell unquoted, which splits them, and the
  build stops at "cft_rebound.h: No such file or directory" (MEASURED).
  Give it a relative PREFIX without a space, as `make example` does, or
  copy the printed lines instead.

`tools/check_headers.py` and `tools/check_install.py`, legs of every
suite tier, install into a stage and build and run a program by each
printed line (docs/CHECKING.md says what else they hold). `make example`
runs both examples against a staged install.

## Scope: what it integrates, and what it refuses

REBOUND's IAS15, unchanged as an algorithm, at binary64, binary128 or
binary256, for up to 1,024 bodies a system (`CFT_REBOUND_MAX_BODIES`,
include/cft_rebound_limits.h), with REBOUND's `REB_GRAVITY_BASIC`: every
pair, nothing approximated. On the drop-in it comes with
`r->additional_forces` at every Gauss-Radau node where REBOUND calls it
(REBOUNDx's path), velocity-dependent forces, the step hooks
(`pre_`/`post_timestep_modifications`), collision detection and
resolution, test particles (`N_active`, `testparticle_type`), all four
step criteria, `softening`, `min_dt` and attached ODE sets, each as
REBOUND computes it.

Everything else is refused by name, with a sentence, never ignored.
The list is one table in code, `cft_support_rows` (src/cft_supported.c),
which both entry points walk:

- **On both:** variational particles; MEGNO, which needs them; ghost
  boxes; any boundary but `REB_BOUNDARY_NONE`; any gravity module but
  `REB_GRAVITY_BASIC`; a custom gravity routine; particle maps; and an
  `adaptive_mode` naming none of REBOUND's four.
- **On the subprocess API only,** which hands the run to another
  process: `r->additional_forces`, velocity-dependent forces, the step
  hooks, attached ODE sets, collision detection, any inactive particle,
  a simulation set to an integrator other than REBOUND's own `ias15`,
  and an empty one or one of more than 1,024 bodies.
- **On the drop-in only:** a `format` not one of the three, a `max_iter`
  below 0, an `E` other than 1 (ensembles are the program's,
  docs/ENSEMBLE.md), `arith_fma` with a velocity-dependent force, a
  collision above binary64 at `accurate = 0`, and `N_active` above `N`,
  undefined behaviour in REBOUND itself.
- **A force routine may write `ax`, `ay` and `az` and nothing else.**
  Writing a position, a velocity or a mass is refused, and the step in
  progress is discarded. Edit from `pre_timestep_modifications` instead.
- **Only IAS15 is ported.** WHFast is ranked first to follow
  (docs/history/INTEGRATORS.md).

**Time and memory grow as N² a system**, and an ensemble of E systems
multiplies both by E. Peak working set and the program's own clock,
MEASURED on the project's desktop on 2026-09-10 (docs/VALIDATION.md
entry 23):

| one system | N = 64 | N = 256 | N = 512 | N = 1,024 |
|---|---|---|---|---|
| memory, binary64 | 8 MB | 79 MB | 283 MB | 1.1 GB |
| memory, binary256 | 23 MB | 283 MB | 1.1 GB | 4.4 GB |
| one fixed binary64 step | 1.1 s | 14 s | 51 s | 196 s |

The cap is where binary256 still fits a workstation (2,048 bodies would
want 17.7 GB), and time stops you well before memory does.

**What you get back, above binary64.** REBOUND's particles hold `double`,
so `r->particles` is the binary64 view of the run, correctly rounded
from the wide state, and every REBOUND tool works on it.
- A force routine therefore sees binary64. Gravity stays wide, and a
  component a routine writes is binary64 from that node on. The
  program's `zonal` line, J2 and J4 of one body, is the one other force
  at the run's own width (docs/PROGRAM.md).
- An edit between steps, by you, a callback or a merge, is promoted from
  binary64 in the components it changes, and every other component keeps
  its wide value.
- A body-count change is `accurate`'s to decide. At 0, the default, it
  follows REBOUND, aliasing included: the next step promotes every body
  again from binary64, and a collision above binary64 is refused, since
  it would lose every wide tail. At 1 a removal shifts the
  wide state, an add keeps every existing body's and starts the new one
  from what was added and zeros, and a merge keeps every body but the
  survivor, which is REBOUND's binary64 merge. At 1 a run is deliberately
  not REBOUND's bit for bit across a count change, at binary64 too.

## Checkpoints

Every save is whole at every format, and resumes bit for bit, whichever
way it is loaded, Python's included. docs/CHECKPOINTS.md has each rule
with its sentence, and what each way of loading trusts. The four a user
meets most:
- for a file you did not write, load with `cft_archive_load()`, which
  checks every record and length first, not REBOUND's own load, which is
  Python's only one;
- after `reb_simulation_set_integrator()` in mid-run, even to the same
  integrator, save to a new archive: appending damages the old one;
- on Windows, keep each archive under 2 GiB, or run on Linux or WSL:
  past it, REBOUND's own next save replaces the whole archive with one
  snapshot, and says nothing;
- a save made between a body-count change and the next step resumes,
  at both settings of `accurate`, and so does a count change made after
  a load; the few such cases still refused, an `accurate = 0` save with
  a re-read pending switched to 1 among them, are refused by name.

## What 1.0 promises

Semantic versioning, over the installed headers' names, the drop-in's
registration and settings, the subprocess API's functions and structs,
Python's `__all__`, the record v1 (docs/RECORD.md), the archive's fields
(`cft_archive_version` 1), and the command lines of `ias15_cft` and
`wave`. The libraries export more names, which are not promised, and
libcft's own ABI, 0.18, is pinned by commit, outside the promise. The
command lines promised are `ias15_cft`'s and `wave`'s, not `ias15_ref`'s
(docs/PROGRAM.md).
- **The version, `1.0.0`,** is written once, in
  `include/cft_rebound_version.h`, which `cft_rebound.h` and
  `cft_ias15.h` include: `CFT_REBOUND_VERSION` is the string a program
  was compiled against, and `cft_rebound_version()` the one its library
  was built with, so `strcmp(cft_rebound_version(), CFT_REBOUND_VERSION)`
  tells a program the two apart. Python's `cft_rebound.__version__` is
  read from the same header, and `cft_rebound.load()` warns, naming
  both, when the library it loads answers another. `ias15_cft --version`
  and `wave --version` print it, and every record and archive carries it
  as `cft_rebound=1.0.0`, the first word of its identity.
  `tools/check_version.py` holds each of these to the header, in every
  tier.
- **Two numberings of the formats:** `cft_rebound.h` counts 0, 1, 2; the
  drop-in, the archive and Python's `sim.integrator.cft_format` take
  libcft's `CFT_FP64` = 1, `CFT_FP128` = 2, `CFT_FP256` = 3. Convert by
  name: `cft_ias15_format_code(cft_rebound_format_name(f))`.
- **Never set the gates' test hooks.** `CFT_REBOUND_NO_ADOPT`, `_NO_ALIAS`,
  `_NO_CLOCK` and `_NO_STEP` sabotage a restore, on the value 1;
  `CFT_REBOUND_ARCHIVE_LIMIT=1` lowers the archive guard's limit to 1 MiB;
  each says so on stderr. `CFT_REBOUND_HIDE_FEATURES` hides a route a
  device publishes, so that the gates can exercise the fallback.

## Checking it yourself

`make check` runs every gate at every format and never skips: 33 legs,
3 h 31 min from clean, build included, on the project's desktop beside
other work (at `29df56b`, 2026-12-08, one run). `make check-quick` runs
them with cheaper arguments and skips a leg whose executed inputs are
byte for byte those of its last pass, saying so. CI runs it from a cold
cache for every push, CPU only, and fails by name unless every leg ran:
its make step 1 h 26 min on Windows and 1 h 52 min on Linux at 33 legs
(at `29df56b`, 2026-12-09, one run each). On a MacBook (M2 Pro) it took
1 h 13 min from an empty cache, after the build (at `29df56b`, one
run). `make check-light` scales most step counts to a tenth:
1 h 29 min from clean, build included, at 33 legs on the shared desktop
(at `ee76c14`, 2026-12-08, one run). `make check-python` and its control
are in no tier, and CI runs them; `make HIP=1 check-gpu` runs on a GPU
host only. docs/CHECKING.md says what each holds, and what
`check_headers` and `check_install` hold of an install, for a packager.

## What was found

- **binary128 is worth having, and binary256 mostly is not.** binary128
  removes binary64's four orders of round-off at REBOUND's default
  tolerance, and up to eighteen at ten times the steps; binary256
  matches binary128 until the step is small enough for the method's own
  error to fall under binary128's round-off: 800 steps an orbit on the
  eccentric Kepler orbit, and 10 to 20 days on the outer solar system,
  where it is worth one to six orders more (entry 8, and the first
  figure).
- **The horizon:** on a regular Kepler orbit at the default tolerance,
  binary128 reaches 1e-6 of an orbit at 2.4e7 orbits, eleven times
  binary64's 2.2e6 (entry 15, docs/HORIZON.md).
- **Exactness** lets two formats be differenced on identical steps, an
  ensemble be held bit for bit to its members, and a recorded step
  sequence replay its run to the bit.

The long form, the card and the suite's story among it, is
docs/history/README-before-1.0.md, and every number is in
docs/VALIDATION.md.

## Licence and provenance

This repository is **GPL-3.0-or-later** (LICENSE, NOTICE). REBOUND is
GPL-3.0-or-later; libcft is Apache-2.0, and cft-fp256 keeps a
permissive-only dependency rule. Apache-2.0 combines into a GPL-3.0 work
and not the reverse, so the combined work lives here, under REBOUND's
licence. Both upstreams are pinned clones under `third_party/`,
recorded by commit in `third_party/MANIFEST`, and
tools/fetch_third_party.sh fails hard on any other commit:

| upstream | commit | licence |
|---|---|---|
| REBOUND (hannorein/rebound) | bdfda4bd (5.1.1 and six commits) | GPL-3.0-or-later |
| cft-fp256 (loganw234/cft-fp256) | 96d99d8 (libcft ABI 0.18, G3A's main, since 2026-11-20, docs/VALIDATION.md entry 59), the commit third_party/MANIFEST pins; `make check-pins` refuses if this row and MANIFEST disagree | Apache-2.0 |

Python loads REBOUND's PyPI 5.1.1 wheel, not the pinned commit; their
`rebound.h` are the same, line endings aside, which `make python-lib`
checks before it links.

## Documents

- CHANGELOG.md: what 1.0 does, and every change before it.
- docs/RELEASE-1.0.md: 1.0's release notes, what to know before taking
  it up.
- docs/CHECKPOINTS.md: saving and resuming, and what each load trusts.
- docs/PYTHON.md: Python, the loader and the Windows rule.
- docs/PROGRAM.md: `ias15_cft`, `ias15_ref` and `wave`; problem files,
  ensembles, replays, and holding another run's records.
- docs/RECORD.md: the record, v1.
- docs/ENSEMBLE.md, docs/HORIZON.md and docs/RING.md: ensembles, when
  binary64 stops being enough, and the Saturn ring's tools.
- docs/CHECKING.md: the suites, the gate cache, CI, check-gpu, the GPU
  release gate, the wave kernel's gate, and what check_install and
  check_headers hold of an install; with the source tree's layout.
- docs/VALIDATION.md: every run and what it said, failures included.
- docs/figures/: this README's figures, the CSV data each draws with its
  source, and `make_figures.py`, which draws them with matplotlib and
  holds each CSV to its source (`--check-data`). No build or gate reads
  it.
- docs/history/: plans and measurements before 1.0, with an index.
- examples/: `dropin.c`, `roundtrip.c`, and a REBOUND program's Makefile
  with the added lines marked.
- CLAUDE.md: for agents working on this repository.
