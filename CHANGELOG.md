<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# Changelog

cft-rebound's changes, newest first. The version follows semantic
versioning and is written once, in `include/cft_rebound_version.h`.

Every line names the commit that landed it on main and the
docs/VALIDATION.md entry that records what ran, or "no entry" where none
does. Each was derived from `git log` and VALIDATION.md. A line marked
**User-facing:** changes something a user meets: the program, the C
drop-in, the subprocess API (`cft_rebound.h`), the Python module, the
record or the archive, `make install`, or a refusal. The other lines are
gates, measurements and records.

## 1.0.0 - unreleased

Round 6 (ROUND6.md) makes this the first release. The lines below are its
parcel R1's. Each other parcel of the round adds its own when it lands.
Round 6's VALIDATION entry is not yet written.

- **User-facing:** A version, written once, in `include/cft_rebound_version.h`. `make install` installs the header, and `cft_rebound.h` and `cft_ias15.h` include it. It defines `CFT_REBOUND_VERSION_MAJOR`, `_MINOR` and `_PATCH`, and a `_SUFFIX` that is `"-dev"` until the release candidate and `""` from it. The string `CFT_REBOUND_VERSION` is put together from those four, so the two cannot disagree. It reads `1.0.0-dev` until the release candidate's commit makes it `1.0.0`. (commit `f116186`; no entry yet)
- **User-facing:** `cft_rebound_version()` returns the version a library was compiled with. It is in `libcft_ias15.a`, `libcft_rebound.a` and the Python shared library alike, so a program can compare the library it linked with the header it compiled against. (commit `f116186`; no entry yet)
- **User-facing:** `ias15_cft --version` prints `ias15_cft (cft-rebound) 1.0.0-dev`, and `wave --version` prints `wave (cft-rebound) 1.0.0-dev`: one line each, exit 0, and no other argument needed. Each had refused the flag as an unknown argument. (commit `f116186`; no entry yet)
- **User-facing:** Python's `cft_rebound.__version__` is the version of the tree the module was imported from. It is read from the header at import, without loading the library. A copy of the module taken out of its tree says `"unknown"`. (commit `f116186`; no entry yet)
- **User-facing:** The identity names the version. A record's `# identity` line and an archive's `cft_identity` now begin `cft_rebound=<version>`, before `libcft_build=`, and `wave`'s `# identity` line begins with the same word. A reader that splits the line into words sees one more word. The record comparisons set the line apart by name, and pass unchanged. (commit `f116186`; no entry yet)
- **User-facing:** One function formats both the program's `# identity` line and the drop-in's identity, so they are the same bytes. The program's line takes the drop-in's two guards: it is cut at 511 characters, and a build id that libcft does not give reads `unknown`. The program had dereferenced it. (commit `f116186`; no entry yet)
- `check_version` is a new leg in all three tiers. It holds every place the version is printed to the header. It also holds the program's identity to the drop-in's archived `cft_identity`, byte for byte, at binary64, binary128 and binary256. `gate_real` expects the version in the identity of the archives it writes. (commit `f116186`; no entry yet)

## Before 1.0.0

No version was published before 1.0.0. The history below runs newest first, by round and by each move of the cft-fp256 pin.

### Pin move: cft-fp256 96d99d8 (2026-11-20)
- The cft-fp256 pin moved from `eae74e3` to `96d99d8`, G3A's main, with GPU round 2's G2A to G2D and round 3's G3A. libcft's ABI stays 0.18, and no source changed. This repository sets no `CFT_HIP_TIER`, so `hip:N` keeps its default generic tier. (commit `6e874c4`; entry 59)
- Through both libraries 54 of 54 integrations are identical. `make check` gives the same 1649 ok lines over 26 legs, and `make HIP=1 check-gpu` passes in full on the RTX 5060 Ti and the RX 7600 with 0 FAIL. (commit `6e874c4`; entry 59)

### Round 5 (2026-11-16 to 2026-11-20): the GPU half begins
- **User-facing:** `make HIP=1` builds libcft with cft-fp256's GPU backend and links the GPU runtime. `CFT_REBOUND_ARTIFACT=hip:0` then runs this tree on a GPU with the software backend's bits. `HIP=1` with `XRT=1` is refused. On a GPU the default path is bound by its calls, as on the card. (commit `d95ac0d`; entry 54)
- `make HIP=1 check-gpu` runs the record-making legs on `hip:0`. A witness holds every process they start to the software backend's record, byte for byte, and the target has its own controls, the routes and a GPU seam. It is in no tier, and it refuses by name on a host without `hip:0`. (commit `fda3b40`; entry 55)
- **User-facing:** The wave kernel, `src/wave/`, runs the port's step in the FMA form at the hardware's binary64. It runs one system a workgroup on a GPU (`make HIP=1 wave`), and the same source builds as a host twin (`make wave-host`). Its records are the port's bit for bit on both GPUs. It refuses by name what it does not carry, any format but binary64 among them. (commit `61e45bc`; entry 56)
- `tools/check_wave.py` holds the kernel's records to the port, member by member through `compare_run`, with particles replayed. It is a leg in all three tiers on the twin, and check-gpu's second line on a GPU. (commit `61e45bc`; entry 56)
- **User-facing:** `tools/compare_run.py --producer-files DIR` replays sampled particles from a producer's own attempts records and corrector schedules, with no rerun of their member. It refuses by name a file keyed for another run, and it prints that such files hold the producer's arithmetic, not its decisions. (commit `4a8fe99`; entry 57)
- The gate cache keys on every file a leg runs, imports or reads. That closed four gaps through which a changed file rode on an old pass in `check-quick` and `check-light`; the program images in a fresh clone were one. (commit `620c98b`; entry 58)

### Pin move: cft-fp256 eae74e3 (2026-11-13)
- The cft-fp256 pin moved from `922c2ad` to `eae74e3`, cft-fp256's main with G1B's HIP backend and G1C's gates. libcft's ABI stays 0.18, no source changed, and HIP is not built here at this pin. (commit `47b2398`; entry 53)
- Through both libraries the same 54 integrations are identical, and `make check` gives the same 1463 ok lines over 25 legs. A checkpoint saved by either build resumes in the other. (commit `47b2398`; entry 53)
- `make check-pins` requires the README's one cft-fp256 row to begin with the pinned commit. Its substring test had passed a clone reverted to `922c2ad`. (commit `58b085c`; entry 53)

### After round 4 (2026-11-12): a reversal carries the `active` and `zonal` lines
- **User-facing:** `tools/state_to_problem.py` writes a record's `# active` and `# zonal` lines back into the problem it makes, each value the record's own exact hex. Before, the reversal of a zonal problem ran its backward leg without J2 and J4, and missed the start by 3.952e-3 of the problem's size. (commit `68551e2`; entry 52)
- **User-facing:** `tools/reversal.py` refuses a turn or return problem whose lines are not the original's, value for value. (commit `68551e2`; entry 52)
- `tools/check_reversal.py` holds a reversal with both lines carried, each shown to matter. It is a leg in every tier, 25 legs each. (commit `68551e2`; entry 52)

### Round 4 (2026-11-11 to 2026-11-12): the ring's CPU half
- **User-facing:** A problem file's `active n` line makes the first n bodies of every system massive and the rest test particles in the standalone program, as REBOUND's `N_active` does with `testparticle_type` 0. The record says so in an `# active` line, printed only when the problem has the line. (commit `4b52705`; entry 46)
- **User-facing:** Under an `active` line the record's energy follows `N_active` as REBOUND's does. `active 0` and a second `active` line are refused by name. (commit `9a42b1d`; entry 46)
- **User-facing:** A problem file's `zonal k R J2 J4` line makes body k oblate. J2 and J4 are computed in the run's own format by correctly rounded library calls, and held to cft-fp256's golden model, mpmath's gradient and theory's rates. The record names the term in a `# zonal` line, and `--zonal-selftest` prints every operation as bits. (commit `4dd53f3`; entry 47)
- **User-facing:** A second `zonal` line, a fifth zonal field and a second `active` field are refused by name. A second oblate body had silently replaced the first. (commit `291c99c`; entry 47)
- **User-facing:** `tools/make_ring.py` writes a Saturn ring: Saturn with J2 and J4, six moons and test particles, as one system or as 64-body waves of 7 massive bodies and 57 particles. (commit `9dd4051`; entry 48)
- **User-facing:** `--attempts-out FILE` writes one system's every step attempt, rejected ones included; `--dt-file` replays that form, and `--run-key` prints the run's key. `tools/extract_particle.py` writes one test particle alone with its wave's massive bodies, and it replays bit for bit. (commit `7ece3e3`; entry 49)
- **User-facing:** `tools/compare_run.py` holds a run's records against this tree, by bits. It reruns a seeded sample of members here and reports by member, line and column, with the physics counters beside each verdict. A record of another format, arithmetic or problem is refused by name. (commit `801e2be`; entry 50)
- **User-facing:** `compare_run.py` also replays two test particles of each rerun member through the particle replay, held to the record's own lines. (commit `e5636a9`; entry 51)
- A format difference cannot see a narrowing both formats share. With the zonal term rounded to binary64 in both runs, binary128 against binary256 gave 3.371e-33, where the correct build gives 3.402e-33. The zonal gate's format difference states that scope. (commit `4dd53f3`; entry 47)
- `tools/check_ring_seams.py` tests round 4's parts together, first the ring in its own field. It is a leg in every tier. (commit `ecd2b20`; entry 51)

### Round 3 (2026-10-31 to 2026-11-06): up to date with the library built for this port
- **User-facing:** Python on Windows loads again. The library links winpthreads statically, and `make python-lib` refuses a library that imports any `lib*.dll`. Since `24900ee` it had imported `libwinpthread-1.dll`, which no Python process could find. (commit `47f0bc3`; entry 39)
- **User-facing:** One door decides each new kind of libcft call once, at open. `CFT_REBOUND_ROUTE_<NAME>` takes `auto`, `off` or `on`, and forcing a route on where the device does not publish its bit is refused by name. Every record carries a `# route` line per family, and an `# identity` line naming the library build. (commit `971f93d`; entry 39)
- Under `--engine program`, `predict_next_step` is one sequencer program, `nextstep-<fmt>`, where it was 69 elementwise calls. It gives the elementwise route's bits at every format. (commit `00f89b2`; entry 40)
- **User-facing:** `--record-iters FILE` writes each step attempt's corrector pass count, and `--replay-iters FILE` runs exactly those counts without the exit test. A schedule from another run is refused by name. (commit `42b4863`; entry 41)
- **User-facing:** The Simulationarchive carries the engine's wide `t`, `t_hi`, `t_lo`, `dt` and `dt_last` and the record's identity words. A checkpoint therefore resumes bit for bit at binary128 and binary256, adaptive runs included. (commit `9103ab6`; entry 42)
- **User-facing:** Gravity is a handful of program runs a force evaluation, where it was 22 elementwise calls and one add a partner. With no card, a few-body run in REBOUND's form, the drop-in's, is 13-21% slower. On a card, round 3's merged tree is 21-36% cheaper on a run of up to 64 bodies. (commit `5c525b4`; entries 43 and 45)
- **User-facing:** All four new routes are opt-in. `auto` takes none of `indexed`, `pair_gather`, `reduce_seg` and `scalar`, even where a card publishes the bit (`by=opt_in`), because each gave identical bits and lost or tied on a card. `CFT_REBOUND_ROUTE_<NAME>=on` takes one. (commit `eb6976a`; entry 45)
- A constant operand can go to the library as one element, at 24 sites, on the opt-in `scalar` route. With the route off, a default run is the previous build's byte for byte but for its `# route scalar=` line. (commit `c893e5a`; entry 44)
- `tools/check_seams.py` holds each route across a checkpoint, saved with the route forced one way and resumed with it forced the other. `gate_real --routes` prints which route each phase took. (commit `b231398`; entry 42)

### Pin move: cft-fp256 922c2ad (2026-10-30)
- The cft-fp256 pin moved from `ca19fe3` (ABI 0.12) to `922c2ad` (ABI 0.18), 1,323 commits and six ABI minors on, with no source edit. Nothing the new ABI added is called yet. (commit `ebaeaa1`; entry 38)
- Through both libraries 27 of 27 integrations are identical, record for record, and `make check` gives the same 222 ok lines. Checkpoints saved under either resume bit for bit under the other, 12 of 12. (commit `ebaeaa1`; entry 38)

### Between rounds 2 and 3 (2026-09-11 to 2026-09-14): three suite tiers, a bitstream without binary256, and five benchmarks
- `make check-quick` skips a leg whose inputs are byte for byte what they were when it last passed (`tools/gate_cache.py`). The key is the artifacts a leg executes and `CFT_REBOUND_ARTIFACT`, never the sources, and `make check` never skips. Warm, 14 of 14 legs skipped by name in 5 seconds. (commits `31fd5ea` and `3ec7e8e`; entry 32)
- `make check-light` runs every case with most step counts scaled to a tenth: 559 s end to end, against the full suite's hour. It is a fast signal from everything, and never a substitute for `make check`. (commit `7387434`; entry 33)
- CLAUDE.md records the mingw64 PATH trap, what the three suite tiers mean, and the ways this suite has lied. (commit `2c89884`; no entry)
- **User-facing:** A run that asks for a format its image lacks is refused at open, by name. The standalone program exits 3, and the drop-in fails the simulation with one sentence naming the artifact, what it carries and the format asked for. `ias15_cft --probe` prints what a device carries and never refuses. (commit `510d6fe`; entry 34)
- A bitstream flow in `hw/` builds a tile without binary256. The f128 image closes at 150 MHz on one tile, the binary256 rung having been a quarter of the tile, and the gates run on it pass. (commit `510d6fe`; entry 34)
- Six tiles miss 140 MHz and close at 125. One tile beats four beats six in all ten card rows, so for IAS15 tile count is a cost, and the specialised image is worth 2%. (commit `510d6fe`; entries 35 and 36)
- **User-facing:** The record's trailer gains wall time by category, call counts and staged bytes: `wall_seconds`, `t_program`, `t_elem`, `t_divsqrt`, `t_gravity`, `program_calls` and `staged_bytes`. No data line changes, and `seconds=` keeps its meaning. (commit `24900ee`; entry 37)
- Five benchmarks on real integrations, in docs/bench. The port is REBOUND bit for bit and about 2,000x slower at binary64. An ensemble on one tile crosses the software backend at about 64 members and reaches 5.4x at binary128 at 4,096. (commit `ee8c76b`; entry 37)

### Pin move: cft-fp256 ca19fe3 (2026-09-13)
- The cft-fp256 pin moved from `40ce35e` (ABI 0.11) to `ca19fe3` (ABI 0.12), cft-fp256's main, whose RTL the f128 image was built from. The move is in `afcef2a`, on the f128 branch, and reached main with the f128 merge. (commit `afcef2a`, merged in `510d6fe`; entry 34)
- `make check-pins` runs first in every suite tier and refuses a `third_party/` clone not at its MANIFEST commit, or a README naming another cft-fp256 commit. The README and the ledger's preamble had kept naming `40ce35e` after this move. (commit `5b1f68f`; no entry)

### Round 2 (2026-09-11): from a correct port to one a stranger can use
- **User-facing:** The refusal list is one table that both entry points walk (`cft_support_rows`, src/cft_supported.c), and the gate fails by name on a row no case exercises. The subprocess path now also refuses `particles_var` with `N_var == 0`, and an `N_map` without a map. (commit `56cd747`; entry 31)
- **User-facing:** `r->additional_forces`, REBOUNDx's path, runs after gravity at every Gauss-Radau node, with `r->t` set as REBOUND sets it, bit for bit at binary64. Velocity-dependent forces get REBOUND's velocity predictor under REBOUND's own condition. A component the routine writes is binary64 from that node on; one it leaves keeps its wide value. (commit `ca6d88e`; entry 31)
- **User-facing:** A force routine that writes anything but `ax`, `ay` and `az` is refused by name, and the step in progress is discarded. `arith_fma` with a velocity-dependent force is refused. (commit `2eb6c3b`; entry 31)
- **User-facing:** Test particles: `N_active` and `testparticle_type` follow REBOUND's two loops in REBOUND's order, bit for bit against REBOUND's gravity in 198 configurations. `gravity_ignore_terms` is accepted, since IAS15 overwrites it. `N_active > N`, a heap overread in REBOUND, is refused. (commit `9ad51b3`; entry 31)
- **User-facing:** All four step criteria: `adaptive_mode` 0 (INDIVIDUAL) and 1 (GLOBAL) join PRS23 and AARSETH85, bit for bit with REBOUND. (commit `5addf85`; entry 31)
- **User-facing:** INDIVIDUAL and GLOBAL no longer stop the standalone program on the INVALID and DIVBYZERO they raise by design, on a planar problem or a particle at the origin. An overflow still stops the run. (commit `b7a2d16`; entry 31)
- **User-facing:** The subprocess API passes the step criterion on to the program. An AARSETH85 simulation had been accepted and integrated at PRS23. `gate_subprocess` is the suite's first coverage of `libcft_rebound.a`. (commit `b7a2d16`; entry 31)
- **User-facing:** The checkpoint carries the high-water mark, the stranded tail and `iterations_max_exceeded`, and an appended snapshot taken after a particle-count change loads again. An older archive resumes bit for bit. One written by this build and appended by an older one will not load. (commit `fed5eb7`; entry 31)
- **User-facing:** Python on Windows: `make python-lib` links the wheel's own `rebound.__libpath__`, and `load()` reads the DLL's import table and refuses a mismatched REBOUND by name. Reading a cft archive from Python on Windows is ungated. (commit `d7ec040`; entry 31)
- **User-facing:** Under GLOBAL with a velocity-dependent force, the step controller reads the velocities REBOUND reads, the node-predicted ones. It had read the step's start, and a close encounter sent the run down another step sequence. (commit `31fd5ea`; no entry)
- **User-facing:** The subprocess API refuses `calculate_megno` without variational particles. It had accepted that and integrated it as plain gravity. (commit `31fd5ea`; no entry)

### Between rounds 1 and 2 (2026-09-10 to 2026-09-11): softening, min_dt, AARSETH85 and collisions

These came after round 1's integration and before round 2's briefs (`aa94556`). Entry 31 counts the collisions, and AARSETH85 within "all four step criteria", among round 2's eight capabilities.

- **User-facing:** On the drop-in, `state->max_iter = 0` means the format's default corrector cap, resolved on the first step and written back, so that an archive carries it. A caller that set `state->format` directly had run every format at REBOUND's 12. (commit `83e02b8`; entry 29)
- **User-facing:** `examples/Makefile` derives the card's link flags from `XILINX_XRT`, so `make example` builds against a card-enabled libcft. (commit `83e02b8`; entry 29)
- **User-facing:** A custom gravity routine, `r->gravity_custom`, is refused on the drop-in, since the engine issues gravity itself and would never call it. (commit `830b6f2`; no entry)
- **User-facing:** Non-zero `softening` works on all three paths: the drop-in sets it each step, the program takes `--softening`, and `cft_rebound_steps()` passes it on, bit for bit with REBOUND. (commit `c0b1f5f`; no entry)
- **User-facing:** IAS15's `min_dt` works on all three paths, as `--min-dt` and as `min_dt` in `cft_rebound_options`, bit for bit with REBOUND. (commit `b441396`; no entry)
- **User-facing:** The AARSETH85 step criterion, `adaptive_mode` 3, is ported, bit for bit with REBOUND on kepler, pythagorean and five bodies. (commit `47b1210`; no entry)
- **User-facing:** Collision detection and resolution work on the drop-in, bit-identical to REBOUND across a merge at binary64, because the port performs the coefficient re-slice that REBOUND's `dpcast()` does. Above binary64 a collision needs `state->accurate = 1`, which is deliberately not bit-identical, and is refused without it. (commit `1561d35`; entry 30)
- The full software suite passed on Linux for the first time, and the cross-process checkpoint passed on the card at all three formats. (commit `c136c39`; entry 29)

### Round 1 (2026-09-10): the drop-in, the Simulationarchive, packaging and Python
- **User-facing:** The drop-in: `cft_ias15_register("ias15_cft")` registers a `struct reb_integrator`, so a REBOUND program changes one line and keeps its particles, outputs and callbacks. At binary64 it is REBOUND's own `"ias15"` bit for bit, and a setting it cannot honour stops the run by name without moving the clock. (commit `f98a6ca`; entry 21)
- **User-facing:** Simulationarchive support: the wide state as `cft_`-prefixed fields, restored exactly or promoted from binary64, and an archive of another format refused before anything loads. A stock REBOUND reader recovers the binary64 state bit for bit, though it reports the file as corrupted. (commit `6972b20`; entry 22)
- **User-facing:** The subprocess API, `include/cft_rebound.h`: `cft_rebound_check()`, and `cft_rebound_steps()`, the analogue of `reb_simulation_steps()`, which runs `ias15_cft` and reads the record back, with the corrector cap picked by format (12, 24 or 60). (commit `d8615c6`; entry 23)
- **User-facing:** `make install` puts the header, the library, the program and libcft under `PREFIX`, honouring `DESTDIR`, and `make example` builds the worked round trip, `examples/roundtrip.c`, against a staged install. (commit `d8615c6`; entry 23)
- **User-facing:** The body-count cap rises from 64 to 1024 a system. The README states the scope, the refusals and the cost: against REBOUND's own IAS15 at binary64, the first factor of 2,300 is the software library. (commit `d8615c6`; entry 23)
- **User-facing:** From Python, `python/cft_rebound.py` loads the library so that `sim.integrator = "ias15_cft"` reaches a registered integrator through REBOUND's own package. (commit `b3881af`; entry 24)
- **User-facing:** A checkpoint through the registered integrator round-trips. The descriptor lists sit where REBOUND reads them, `x` and `v` are archived (50 blobs, where there were 48), and a loaded state is adopted. Before, nothing was read back, and above binary64 a checkpoint lost its wide position and velocity. (commit `ccb9b45`; entry 25)
- **User-facing:** Every path finds a card the same way: an explicit setting, then `CFT_REBOUND_ARTIFACT`, then software. The Makefile links an XRT libcft when `XILINX_XRT` is set. (commit `ccb9b45`; entry 25)
- **User-facing:** `make install` ships the drop-in, `libcft_ias15.a` with `cft_ias15.h`, `cft_ias15_state.h` and `cft_archive.h`, where it had shipped only the subprocess API. `examples/dropin.c` checks it from outside the tree. (commit `434415a`; entry 26)
- `tools/check_checkpoint.py` runs a checkpoint across three processes per format, with a control that discards the loaded state and must differ. (commit `acf5c35`; entry 26)
- The first hardware run of any gate: `check_dropin` passes on the quad tile at binary64 and binary128, and `gate_real` writes and restores a checkpoint on the tile at all three formats, identical to software. (commit `e1e116f`; entry 27)
- **User-facing:** Python, closed: `make python-lib` builds the shared library, `cft_rebound.configure()` sets the format, epsilon and `max_iter`, and `make check-python` gets 13 values bit for bit from a rebound wheel. (commit `a608249`; entry 28)

### The port (2026-09-09 to 2026-09-10)
- cft-rebound starts as its own GPL-3.0 repository, since REBOUND is GPL-3.0-or-later and cft-fp256 Apache-2.0. Both upstreams are pinned by commit in `third_party/MANIFEST`, REBOUND at `bdfda4bd` and cft-fp256 at `40ce35e` (libcft ABI 0.11), and `tools/fetch_third_party.sh` fails hard on any other commit. (commit `b165665`; no entry)
- IAS15's constants are derived, not transcribed: the Gauss-Radau nodes at 130 digits, and `rr`, `c` and `d` by REBOUND's own recurrence. All 78 values, rounded to binary64, are REBOUND's literals bit for bit. (commit `b165665`; entry 2)
- **User-facing:** `ias15_cft`, the port: IAS15 with every floating-point operation through libcft, in REBOUND's order, at binary64, binary128 or binary256. At binary64 it is REBOUND's IAS15 bit for bit. (commit `2796268`; entry 4)
- **User-facing:** `--arith fma` runs the FMA form, each constant division a multiplication by an exact rational rounded once. `--engine program` runs its predictor and corrector as 24 sequencer programs, bit-identical to the host loop at every format. (commit `3391bac`; entry 6)
- **User-facing:** `flags_seen` reports what each call raised. The wrappers read the flag word after the call, so the four certificate flags can stop a run. (commit `6249935`; entry 7)
- binary128 is worth having for IAS15, and binary256 mostly is not: binary128 removes four orders of error at REBOUND's default settings, and up to eighteen at ten times the steps. (commit `01c8bf0`; entry 8)
- On the card, an Alveo U50, 200 binary256 steps gave a record identical to the software backend's, every counter included. On two bodies the tile was 4.5x slower. (commit `e48e29c`; entry 10)
- **User-facing:** Ensemble mode: a problem file may hold E systems, integrated in one run, each with its own adaptive step, and each bit for bit the member run alone (`--member K`). (commit `1c3e360`; entry 12)
- **User-facing:** `--dt-file FILE` replays a prescribed step sequence and `--dt-out FILE` records one. `--dt` and `--epsilon` take exact hex floats. (commit `1c3e360`; entry 13)
- On a regular Kepler orbit at REBOUND's default tolerance, binary128 reaches 1e-6 of an orbit at 2.4e7 orbits, eleven times binary64's 2.2e6. binary64's horizon is fixed by the arithmetic, and binary128's by the method. (commit `dc1a59d`; entry 15)
- The scalar control is independent of E. 20 binary256 steps take 71,213 library calls at E = 1 and 74,671 at E = 1,024, where the first ensemble build took 4,171,889. (commit `358742c`; entry 20)
