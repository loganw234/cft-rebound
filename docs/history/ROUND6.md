<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# Round 6: v1.0 - the first release, with the GPU path in it

> **Tagged (2026-12-11 09:59, Friday):** `v1.0.0`, annotated, on `2c835ef`,
> at Logan's word: "Readme and figures approved, good work, clear to tag
> when CI goes green". CI on `2c835ef` (48808930440) was green in both
> jobs, read from its logs: the version 1.0.0, check-quick's 33 legs, 0
> skipped, and `make check-python` and its control. The tag was pushed
> alone, and this file and the ledger's archive were brought up to it in
> the commit after the tag.
>
> **Where the round stood (2026-12-11 07:47, Friday):** part 3 closed
> at `9a4474a`, main = origin/main, and the block below still holds for
> it. Before the tag Logan asked, on 12-11: "Before we release, do a pass
> over the readme, regenerate some new visuals where needed (I dont
> think the gpus have any visuals) as well as a pass ensuring v1.0.0
> meets its requirements". Two parcels answered it (under "What the
> round found against this plan", at the end):
> - R9 read the README as a stranger would and drew three figures in
>   docs/figures/, with their data and the script that draws them, which
>   no build or gate reads. Its commits follow part 3's.
> - AT2 audited v1.0 at `9a4474a`: nothing blocks the tag. Its four
>   documentation fixes are in R9's commits.
>
> The tag now waits on VR5's look at R9's commits, CI on the commit to
> be tagged, and Logan's word, which names that commit (D19).
>
> **Where the round stood (2026-12-11 05:53, Friday):** main = origin/main =
> the release candidate `29df56b`, landed 2026-12-09 09:20:56. Each item of
> the release bar is met at it, read from its logs (the list is in "What
> the round found against this plan", at the end):
> - the full `make check` on this desktop (12-08 22:15 to 12-09 01:46)
>   and on Linux in cft2204 (12-11 00:21 to 05:14), 33 legs each, rc 0;
> - macOS's `make check-quick`, 33 legs, 0 skipped (12-08, D7);
> - CI on main at `29df56b` (48347871131), green, with `make
>   check-python` and its control in both jobs;
> - G2's GPU release gate, PASS on the RX 7600 and the RTX 5060 Ti;
> - G4's costs, measured at the release candidate;
> - the version 1.0.0 wherever it prints, in every suite's check_version;
> - every parcel's verifier READY, VR5 for R5's part 3, the release
>   documents, through `a81308c`.
>
> R5's part 3 is documents only. Its closing commits carry this file, as
> docs/history/ROUND6.md, and the round's ledger as
> archive/round6-ledger.zip. The v1.0.0 tag goes on the last of them (D19)
> once Logan has read the CHANGELOG and the release notes, and only at
> Logan's word. First the lead shows that part 3 changes no built
> artifact. The tag's own ledger lines go in a commit after the tag.
> Live state is in `.ledger/lead.md`.
>
> **Where the round stood (2026-12-08 15:58, Tuesday):** main = origin/main =
> 655702c. **Batch 1 landed Monday at 15:55:** R5 part 1 (421e019) and R7c's
> items 35 and 36 (e2a2c95). **Batch 2 landed Tuesday at 04:10:**
> - R7c's follow-ups (f6d85c5, VR7c READY);
> - R6, installing (077f854, VR6 READY);
> - G3, wave's refusals (05601cd; VG3 READY on the twin, and the GPU line
>   on the RTX 5060 Ti passed at ea628ec);
> - R7's items 37-41, the guard's wall-clock test flaws (fd41df6, VR7
>   READY).
>
> **Batch 3 landed Tuesday at 13:53** (round6-int-b3 = 655702c):
> - G2's branch at 435ef0d (`.ledger/report-G2.md`, `report-G2-fixes.md`,
>   `brief-G2-fixes-2.md`): the RC gate's scripts in hw/gpu/, including
>   the seam script (p1p2_seam.py, sha256 f4e475dd..., byte for byte the
>   one VALIDATION.md cites); and check-gpu's GPU_LEGS and GPU_SKIP
>   reaching check_wave's line. VG2's first two looks found faults in the
>   scripts (the control never reached the verdict, leftovers() signalled
>   by path, the WSL stop ran on the VM's slow clock, a one-host summary
>   said "every host", the seam script was not in the tree), and G2 fixed
>   each with a control. VG2 found the final merge a7d90ce READY in code
>   (10:16, `.ledger/report-VG2-3.md`);
> - R5's part 2, the documents against 1.0 (a6e3302,
>   `.ledger/report-R5-part2.md`), which VR5 found READY, nothing blocking
>   (`.ledger/report-VR5-part2.md`).
>
> Batch 3's CI (48116499849) is green with both logs read, and the full
> make check on 655702c passed rc 0 (10:19-13:52), with ok lines equal to
> batch 2's leg by leg (2016). Main's CI on 655702c (48158924341) is green
> with both logs read (33/33/0 on each), and round6-int-b3 and its worktree
> are removed.
>
> **The v1.0 audit (17:3x, `.ledger/report-AP.md`, `report-AT.md`):** not
> ready to tag as main stands. Every landed merge has its verifier's
> READY. But the version still says 1.0.0-dev, so the RC needs a code
> commit: **R8** (below), which also fixes gate_real.c's setenv on glibc
> and names hip:N in the installed headers' comments. The RC is R8's
> merge, not 655702c. Release notes and round 6's VALIDATION entry go to
> R5's part 3, and VR5 verifies the release documents. G4 and R4 are
> booked for Thursday. macOS waits on Logan. Next for the RC:
> - G2 measured the gate's stop on the real hosts, 16:45-16:47 today (no
>   GPU, nothing failed; `.ledger/G2.md`, its 16:50 entry). VG2 found
>   G2's MEASURED/BELIEVED split holds and nothing must change
>   (`.ledger/report-VG2-4.md`, 17:03). G2's three rc-checklist edits
>   were made and read by 17:1x (`.ledger/G2-rc-checklist-1708.md`):
>   step 6's CFT_HIP_TIER read now answers NOT READ, not "unset", when
>   it cannot read the run's own leader (`G2-tier_read-1708.sh`);
> - R5's part 3, after the gate, documents only: G2's gate results, G4's
>   costs, R4's platforms, G2's text for the gate and the support table,
>   VR5's list of the RING.md and CHECKING.md lines G2's variables make
>   incomplete, and this file committed as docs/history/ROUND6.md, so no
>   tracked file cites an untracked one;
> - the wide formats, decided (decision 18, Logan, 07:2x: "Yes, don't
>   widen"): no wider gate for 1.0; the support table says exactly what
>   hip:N holds at binary128 and binary256 (R5's part 3);
> - R4's Linux and macOS legs;
> - G4's costs;
> - the RC's GPU gate, agreed with cft-fp256 at 06:4x: the 5060 Ti Wednesday
>   16:45 to Thursday 08:30, and the RX 7600 Wednesday 16:45 to Thursday
>   22:45. The RC commit is named by Wednesday about 16:00. cft-fp256's
>   G3E moves hip:N's default tier to fixed on its main (pushed 16:21:50
>   today, e383f71b). That does not reach the RC, which stays pinned at 96d99d8
>   (D2), where the default is generic. G2's checklist reads
>   CFT_HIP_TIER and counts the tier on every device line of both runs.
>
> G2's first full 5060 Ti gate at ccac662 ended at 03:05 Tuesday. Of
> check_gpu's 20 legs, 18 pass on the device with records identical to the
> software backend's, and so do check_wave's GPU line and the seam check.
> The other two, gate_real_fp64 and check_python, failed only on the test
> flaws batch 2 fixes, and both pass on the card at 4a2474a (rerun
> 06:11-07:02). The RX subset at 4f53e4d ended at 07:03. Of its 18 legs,
> 16 pass; gate_real_fp64 and check_python fail on the same two test flaws,
> which the RC gate reruns on the fixed tree. check_corrector and
> check_compare_run are left to the RC gate. The RC aims at Wednesday and the tag at
> Friday, at Logan's word. Live state is in `.ledger/lead.md`.

**Status, 2026-12-01: APPROVED.** Logan answered "Approve as drafted" to
"Approve the plan with my recommended decisions?", which takes the
lead's recommendation on every decision below:
- **D1 (a):** both GPU paths are in 1.0.
- **D2 (a):** the release candidate stays at `96d99d8`; G5, the fixed
  tier, is a later minor release.
- **D3:** yes.
- **D4:** the two measured GPUs.
- **D5:** the card is out of 1.0.
- **D6:** hosted CI for the CPU tiers, and a manual GPU gate.
- **D7:** macOS tested once.
- **D8:** the documents restructured.
- **D9:** the version scheme.
- **D10:** a source-only tag.
- **D11:** merges and pushes delegated as in round 5, with the tag at
  Logan's word.

**P0, 2026-12-01:** P0's inventory of the public surface is in
`.ledger/P0-inventory.md`. What it changes in this plan is written under
P0, R1, R3, R5, G1 and G2 below. It also added **R7, the API freeze**,
a parcel this plan did not have. Logan **approved** it the same day:
"Yes, add R7".

The lead wrote this plan at Logan's word: "draft it ... include what
would be needed to include the GPU path, I'd prefer that get included."

v1.0 is this repository's first tagged release. The work in rounds 1 to
5 made the integrator correct and held it to that, entry by entry, in
docs/VALIDATION.md. What a release adds is different work: a promise of
what is supported and stable, a version that says which promise you
have, a way for anyone to check it without this desktop, and documents
written for a user rather than for the next round.

## Where it starts

- **main is `b7c4170`**, pinned to cft-fp256 `96d99d8`, G3A's main, libcft
  ABI 0.18 (entry 59). REBOUND is pinned at bdfda4bd, which is 5.1.1 and
  six commits (`git describe`). The Python path loads REBOUND's PyPI
  5.1.1 wheel (docs/PYTHON.md).
- **Measured at the pin** (entry 59):
  - the full `make check` on this desktop, 26 legs, the same as at the
    old pin;
  - `make HIP=1 check-gpu` in full on both GPUs: the RTX 5060 Ti in
    379 min and the RX 7600 in 806 min, then check_wave on the GPU and
    the seam script on each.
- **Not measured at the pin:**
  - a full suite on Linux: last at `ebaeaa1` (entry 39), and no merge
    since has run it;
  - macOS ever: the README's build section names it, and no entry has
    run on it;
  - the card (U50): no XRT build at this pin.
- **What a release needs and the repository does not have** (MEASURED,
  2026-12-01):
  - no version number in the program, the libraries or the Python
    module, and no `--version`;
  - no git tag;
  - no CHANGELOG;
  - no CI of its own: every check is a local `make check` of about 3
    hours on this desktop.

## What v1.0 promises

The support table v1.0 would publish. Each "held" names the gate that
holds it today; each gap is a parcel below.

| | software backend (CPU) | `hip:N`, libcft's GPU backend | the wave kernel, `build/wave` |
|---|---|---|---|
| formats | binary64, binary128, binary256 | the same three, each the software backend's bits; binary128 and binary256 held by fewer legs than binary64 (P0; G2) | binary64 only, the FMA form, the hardware's arithmetic |
| the standalone program | held by `make check` | held by `make HIP=1 check-gpu` (entry 55) | a program of its own, held by check_wave (entry 56) |
| the C drop-in | held by `make check` | its steps held by check_dropin `--light` and check_corrector `--library` on `hip:N`; **its checkpoints not held on a GPU** (P0; G1) | none |
| the subprocess API | held by gate_subprocess | **not held on a GPU** (G1) | none |
| Python | its steps held by `make check-python`; **its checkpoints held by nothing, and on Windows every resume crashes** (R7a; R7) | **not held on a GPU** (G1) | none |
| platforms | Windows (MSYS2 mingw64), Linux (R4), macOS (D7) | Linux only: the build reads `HIP` only where `OS` is not `Windows_NT`; WSL counts | the same |
| GPUs measured | none needed | RX 7600 (gfx1102, ROCm), RTX 5060 Ti (sm_120, HIP's NVIDIA layer) | the same two |

Everything the README's scope table refuses stays refused, by name. The
wave kernel refuses, by name, every format but binary64, REBOUND's form,
`--cs augmented`, adaptive modes but PRS23, softening, a step floor, dt
files, a system of more bodies than it holds and a non-finite input.

**Stable in 1.0,** under semantic versioning, if Logan agrees (D9):
- the installed headers: cft_rebound.h, cft_ias15.h, cft_ias15_state.h and
  cft_archive.h (as planned on 12-01; R7 removed cft_ias15_state.h from the
  install, so 1.0's list is the README's, under "Installing");
- the drop-in's registration and settings;
- the subprocess API's functions and structs;
- the Python module's public names;
- the record format, v1;
- the archive's fields;
- the command lines of `ias15_cft` and `wave`.

P0 found that this list cannot be frozen as it stands. The installed
headers declare the engine's internals beside the interfaces, one of
them cannot be used from C++, and the record and the archive carry no
version that 1.0 could promise. R7 fixes those first.

libcft's own ABI, 0.18, is pinned by commit and is not part of the
promise (D3).

### What the GPU path costs, as a user would need to read it

From the measurements, labelled as they are in their entries. The
release documents publish these (G4).

- **`hip:N` is a path for the same bits on a GPU, not yet a fast one.**
  On a two-body Kepler problem it takes 8 to 18 times the software
  backend's wall time on the loop engine, and 3 to 8 times on the program
  engine. On one 64-body ring wave it takes 0.3 to 0.6 times. A library
  call costs 119 to 690 µs. One run a row, MEASURED (entry 55).
- **The wave kernel is fast, at binary64.**
  - At 4,096 waves of 362 steps it ran 68,595 system-steps a second by
    its own clock on the RTX 5060 Ti, and 59,315 on the RX 7600. One run
    a row, MEASURED (entry 56).
  - On the ladder's rungs, 527 waves on the RX 7600 and 1,755 on the
    5060 Ti, it ran 57,016 and 67,143. GPU-E2 had estimated those rungs,
    pricing libcft's software binary64, at about 245 and 756 (COMPUTED by
    P2, entry 56).
- **The 5060 Ti's rates above are suspect (G3, MEASURED 2026-12-04 07:18 to
  07:23):** inside WSL cft-gpu, CLOCK_MONOTONIC, which the wave kernel's
  own clock reads, ran 6.0 % short of the desktop's. CLOCK_REALTIME stepped
  about 1.9 s every 30 s to keep up. Rates timed by the program's own clock
  inside the VM therefore read about 6 % high, if the drift was the same
  when they were measured (not known). They are not published as they
  stand: G4 times every WSL row by the desktop's clock around the wsl.exe
  call, with the program's clock beside it.
- **What "on the GPU" means.** The witness proves each process opened
  the GPU, not that every operation ran there. 84 of 19,434 counted calls
  are the host's by design (entry 55). A user-facing claim says so.

## The decisions that are Logan's

Each with the lead's recommendation first.

1. **The GPU path's scope in 1.0.**
   - (a) `hip:N` supported for the standalone program and the drop-in,
     plus the subprocess API and Python once G1 holds them; the wave
     kernel supported at binary64.
   - (b) `hip:N` supported, and the wave kernel marked experimental.
   - (c) Both experimental.

   The lead recommends (a). Every row of it is either held today or
   held by a parcel below.
2. **The libcft pin for 1.0.**
   - (a) Stay at `96d99d8`, where the whole GPU path is gated today.
   - (b) Move to G3B's `ac5b7c1d` once its CI is green. Its fixed tier,
     opt-in by `CFT_HIP_TIER=fixed`, runs fp256's and fp128's FMA, ADD,
     SUB and MUL in `cft_run` (G3A, G3A2), and inside programs that use
     no AUGADD or AUGERR (G3B). The default stays generic (READ,
     cft-fp256's lead, 2026-11-20 and 2026-11-23). That would let 1.0
     offer the fixed tier as an opt-in, after G5 holds it.

   The lead recommends (a) for the release candidate, and G5 as a
   follow-up minor release unless Logan wants the fixed tier in 1.0.
   Entry 59's run under the fixed tier was binary64 only and never
   reached it.
3. **libcft at ABI 0.18 beneath a 1.0.** The lead recommends yes:
   pinned by commit, with the README stating that 1.0's promise is this
   repository's interfaces, not libcft's.
4. **Which GPUs 1.0 supports.** The lead recommends the two measured,
   with any other HIP device "expected to work, untested". The release
   gate covers only the two. The RTX 4070 stays unused, and the MI300X
   waits on AMD's time.
5. **The card (U50).** The lead recommends leaving it out of 1.0 and
   saying so: there is no XRT build at the pin, and its window is
   cft-fp256's.
6. **CI.**
   - GitHub-hosted CI for the CPU tiers, on Linux and Windows: the lead
     recommends yes.
   - GPU CI: the lead recommends a manual release gate per release
     candidate, as entry 59 ran it, and no self-hosted runner on
     nvidia-box or WSL. A public repository's pull requests would run on
     those hosts.
7. **macOS.** Test it once on the MacBook, on the software backend only,
   or drop it from the README. The lead recommends testing it, and
   dropping it if it takes more than a day.
8. **The documents.** The lead recommends a README for users, and
   moving the round plans, PARCELS.md and the ledgers' story under
   docs/history/. docs/VALIDATION.md stays the record, and CLAUDE.md stays
   at the root for agents.
9. **The version scheme.**
   - Semantic versioning, with one source of truth: a header macro.
   - `--version` on `ias15_cft` and `wave`, and `__version__` in Python.
   - `cft_rebound=<version>` in the record's identity line. The record
     comparisons set that line apart by name, so they should not move
     (BELIEVED). An archive carries the identity too, so R1 checks every
     gate that reads it, gate_real's identity check among them.
     - **R1 measured that belief: it does not hold for every reader.**
       - `gate_real` held the whole identity, failed at every format
         with the token, and had its expectation changed.
         - R1's ledger entry saying so was placed at 16:17:02, before the
           commit at 16:23:36 (MEASURED by the lead, from the drop file's
           birth and the watcher's log).
       - `check_gpu.py` compares the line between the device run and the
         software run (READ). That is harmless, since one build makes
         both.
       - The rest either set it apart by name or never read it (VR1, READ):
         - set apart: compare_run.py, and hw/bench-ensemble.sh,
           cardtest-f128.sh, compare-images.sh and bench-workload.py;
         - never read: check_records, `parse_record` and the subprocess
           reader.
       - No committed record moved. VR1 confirmed it with ten records at
         every format, wave among them.
10. **What the release is.** The lead recommends a source-only tag,
    `v1.0.0`, with release notes. Prebuilt binaries would bring GPL and
    Apache-2.0 obligations to ship with them, and nothing asks for them
    yet.
11. **Merges and pushes for this round:** delegated as in round 5, or
    each at Logan's word. **The tag itself** at their word in any case:
    it is the outward-facing step.
12. **A merge at `accurate = 1`** (asked after R3, 2026-12-02). REBOUND
    rewrites the survivor in binary64, and the shim then re-promotes
    every body from binary64 (R3; VR3 measured the cost). The lead
    recommended documenting it for v1.0. **Logan: "Fix it for v1.0"**
    (2026-12-02, answered by 03:11). It is R7's item 15.
    - Then asked whether an add at `accurate = 1`, which loses the same
      precision, should be fixed too, **Logan: "fix add too"** (read by
      03:39). It is in item 15 as well.
13. **More than one ias15_cft simulation stepping in one process**
    (asked after R7's urgent, 2026-12-02). The engine is one global
    instance, so while the first simulation lives, a second is refused
    by name at every step (R7, MEASURED). The lead recommended keeping
    that limit in v1.0 and documenting it. **Logan: "Keep it
    documented"** (2026-12-02, answered by 05:55). R5 documents it, and
    "Not in v1.0" lists it.
14. **A checkpoint saved between a body-count change and the next step**
    (asked after R7's urgent, 2026-12-02, 06:27).
    - **What happens:** every load path refuses it by name, at both
      `accurate` settings. b4df656 does the same, so it is not new (R7,
      MEASURED).
    - **Why:** an archive carries the state the last step published.
      Until the next step, that state still describes the old count
      (R7, READ).
    - **Where a user meets it** (the lead, READ at REBOUND's pin):
      - REBOUND's own archive saves at the top of the next iteration
        (simulation.c:430 and :508);
      - that comes after its collision search (:587) and boundary check
        (:578);
      - so an automatic snapshot taken after a step that merged two
        bodies, or lost one at an open boundary, is such a save.
    - **REBOUND does not refuse it.** Its IAS15 writes its arrays at
      `N_allocated` (integrator_ias15.c:111-122), whatever r->N says, so
      REBOUND resumes such a save (READ; that the resumed run matches the
      uninterrupted one is BELIEVED). So at `accurate = 0`, the default,
      this is a regression against REBOUND.
    - **The lead recommends fixing both halves in R7,** `accurate = 1`
      first:
      - at `accurate = 1`, the hooks publish after they change the
        engine;
      - at `accurate = 0`, a load adopts the state at its own count, and
        the first step takes the count change, as the uninterrupted run
        does;
      - each comes with a check_checkpoint sequence that saves at that
        moment, and a control;
      - BELIEVED (the lead's guess): half a day to a day.
    - **Documenting it instead** would tell users to step once after a
      count change before saving, which REBOUND's automatic snapshots
      cannot do.
    - **Logan: "Fix it in R7"** (2026-12-02, answered by 06:34). It is
      R7's item 16.
15. **An archive appended across an integrator change** (asked after
    VR7's urgent, 2026-12-03, 00:27; revised at 00:56 after its scoping).
    - **What happens** (VR7, MEASURED): 5 bodies, fp64, `accurate = 0`.
      - A removal, then a save: snapshot 0 carries the high-water
        family.
      - A switch to "ias15" and back, then saves.
      - Then every reader dies. That is REBOUND's own
        `reb_simulationarchive_create_from_file`, and every load path
        on any snapshot, snapshot 0 included, which is intact (exit
        0xC0000409, or a segfault).
      - b4df656 writes the same file and dies the same way, so it is
        not new, and it does not block R7.
    - **Why** (VR7, READ and MEASURED; the lead READ the lines):
      - the switch starts a fresh binding, so the family stops being
        written (reb_integrator_cft.c:765 at 470c8d6);
      - REBOUND's diff writes a header and a name, and no data, for a
        field the first snapshot had (binarydata.c's not-found branch);
      - REBOUND's index loop then reads a name of any length into a
        stack array (simulationarchive.c:246), without the bound it
        applies at :190;
      - `cft_archive_probe()` and `cft_archive_load()` build that index
        first (cft_archive.c:820), so they die too.
    - **It is wider than that, and mostly REBOUND's** (VR7's scoping,
      received about 00:53, MEASURED at both builds; `.ledger/VR7-scoping-switch.md`):
      - **No removal is needed.** A save while switched away to "ias15"
        writes every `cft_` field data-less (71 records at b4df656, 72
        at 470c8d6). A save right after switching back, before a step,
        writes the state blobs, the clock and the identity data-less.
        Every reader dies, 4 of 4 each, and so does
        `cft_archive_probe()`.
      - **Stock REBOUND does the same to its own file.** Going from
        ias15 to whfast writes 17 ias15 fields data-less. REBOUND's
        reader warns "The binary file seems to be corrupted" and keeps
        snapshot 0 only. Whether a reader crashes or recovers depends on
        the stray bytes it lands on.
      - **A reset is the same as a switch** (the lead, READ at the pin).
        There is no reset call. `reb_simulation_set_integrator()` frees
        the state and creates a new one, even for the same integrator
        (simulation.c:201-215).
    - **So the trigger is any `reb_simulation_set_integrator()` mid-run,
      with saves appended to one archive.** That is REBOUND's own
      behaviour for every integrator. Our writer cannot prevent it: while
      switched away, REBOUND writes only the active integrator's fields.
    - **One half is ours:** the library's two load paths build
      REBOUND's index unchecked, so they crash where they should
      refuse. **Two are upstream's:** the diff's not-found branch, and
      the unbounded name read. Those join the upstream list, at
      Logan's word.
    - **The lead's recommendation (revised 00:56; the 00:27 one asked
      about a writer fix as well):**
      - **Fix the library's load paths for v1.0,** after R7 merges, as
        R7's item 17:
        - `cft_archive_probe()` and `cft_archive_load()` walk every
          snapshot's records with bounds before REBOUND's index does;
        - they refuse a damaged archive by name, naming the first
          damaged snapshot and its first data-less field;
        - it is gated on VR7's files (the first shape, (a) with and
          without a removal, (b), and (c)), with a control;
        - BELIEVED (the lead's guess): a few hours, plus a full make
          check and a verifier.
      - **Document the rule (R5):** after `reb_simulation_set_integrator()`
        mid-run, whether a switch or the same integrator again, start a
        new archive file. Appending to the old one damages it, as
        REBOUND does for its own integrators. REBOUND's own load, and
        so Python's, then crashes or keeps only the snapshots from
        before the change.
      - **No writer change.** Keeping our fields across a re-binding
        would only narrow a pattern the rule tells users to avoid, and
        cannot cover a save while switched away.
    - **Documenting only** would leave "use `cft_archive_load()` for a
      file you did not write" untrue: that path would crash on a file
      REBOUND itself damaged.
    - **Logan, 2026-12-03 04:08: "Yes, both"** (to "Decisions 15 and 16:
      go with my recommendations?"). The recommendation stands:
      - R7's item 17 for v1.0;
      - R5 documents the rule;
      - no writer change.

      Item 17 starts after R7's make check at afc5263 ends, and lands in
      R7's next merge, after afc5263's.
16. **A body-count change made between a load and the first step, at
    `accurate = 1`** (asked after R7's urgent, 2026-12-03, 01:33).
    - **What happens** (R7, MEASURED at 470c8d6 and b4df656):
      - a consistent snapshot loads "restored exactly", and stepped with
        no change it runs;
      - removing or adding a body before the first step is refused at
        that step, at `accurate = 1`, on every path. At `accurate = 0`,
        1.0 now carries it (item 16's adoption at the archive's count);
      - b4df656 refused it at both settings, asking for "a simulation
        with the same particle count". So it is no regression. But 1.0's
        sentence blames the save ("a save between a count change and a
        step by a build before 1.0"), which is wrong here.
    - **Why** (R7, READ): a loaded state is adopted into the engine at
      the first step. Until then, at `accurate = 1`, the add and remove
      hooks have nothing to shift. The first step then finds the
      archive's count beside a different r->N, and cannot place it.
    - **Where a user meets it:** resuming a checkpoint, then adding or
      removing a body before integrating, for example adding a test
      particle to a resumed system. The workarounds are not the same
      run: stepping once first moves the change a step later, and
      `accurate = 0` drops the wide tails at the change.
    - **VR7's note 1 was this case, misread.** Its harness replayed the
      writer's change after the load. "Refuse at load", the lead's item
      18 as first sent, would refuse good snapshots, and is withdrawn.
    - **The lead recommends carrying it for v1.0** (R7's option 1):
      - at `accurate = 1`, an add or remove hook that meets a loaded,
        unadopted wide state adopts it first, at the archive's count,
        then shifts or adds as it does in a running simulation;
      - the gate is load, change and step, held bit for bit to the
        uninterrupted run with the same change, at every path and
        format. The control removes the early adoption;
      - BELIEVED (R7's guess): a day, plus a full make check and a
        verifier. GPU windows, not this, set the RC's date.
    - **Keeping it refused** (R7's option 2) is small: the refusal names
      the change made after the load, and R5 documents it. Either way,
      the sentence that blames the save goes.
    - **Logan, 2026-12-03 04:08: "Yes, both."** The change is carried for
      v1.0, by R7's option 1.
      - afc5263 lands with option 2's refusal, which R7 built while this
        was open.
      - Option 1 goes on top of it and replaces that refusal in R7's next
        merge, after item 17.
17. **REBOUND's own archive code past 2 GiB on Windows** (asked after
    R7's urgent, 2026-12-03, 09:48).
    - **What happens** (R7, MEASURED with REBOUND alone at the pin; on
      Windows a C `long` is 32 bits):
      - REBOUND's index of a 2,184,012,635-byte archive holds 38 snapshots
        of 39, with only its "seems to be corrupted" warning. Loading the
        last (-1) returns snapshot 37. Python's load is the same reader;
      - **REBOUND's next append left a 56 MB file holding one snapshot.
        The 39 before it were gone, and nothing was said;**
      - this library's own loaders (paths 1 and 3) refuse the file, and
        item 25(b) makes their sentence name the 2 GiB limit and the
        append's damage.
    - **Why** (READ): simulationarchive.c uses `long` `fseek`/`ftell` in
      its index (lines 230-284) and its append (444-600). Linux and macOS
      have a 64-bit `long` and are not affected. third_party is
      read-only, and the claim is bit-identity with REBOUND, so this
      library cannot patch it.
    - **(a) An upstream report?** It needs Logan's word. The lead would
      draft it from R7's measurements (bigarch.c reproduces it in 6 s),
      and Logan reads it before anything is posted.
    - **(b) A guard in v1.0?** The drop-in would refuse to step before
      REBOUND's automatic archive passes 2 GiB on Windows. It would not
      cover a user's own save calls. It needs REBOUND's heartbeat order
      and a bound on the next snapshot's size, and it would put tonight's
      make check at risk.
    - **The lead recommends documenting it and reporting it, with no
      guard in v1.0.** This matches decision 15's "no writer change".
      R5 documents the limit and the workaround: on Windows keep each
      archive below 2 GiB by starting a new file, or run under Linux or
      WSL. A guard can come in 1.0.x if upstream does not fix this.
      BELIEVED: wide formats make snapshots larger, so this library's
      users reach 2 GiB sooner than stock REBOUND's.
    - **(c), added 2026-12-03 14:02: REBOUND's own reader copies a scalar's
      stored length unchecked** (READ by R7 and by the lead at
      binarydata.c:761: `fread(pointer, field.size_data, 1, inf)` for every
      simple datatype). A damaged or crafted archive with a scalar field
      longer than its member writes past it on REBOUND's own load, Python's
      included, on every platform. This library's own loaders hold every
      scalar's length before REBOUND reads (item 17's walk), and item 29
      refuses a cft_reread of 5 to 8 bytes on REBOUND's path. The rest is
      upstream. It would join (a)'s report.
    - **Logan, 2026-12-03, by 14:46: "Also add a guard".** So:
      - (a) upstream reports: yes. The lead drafted both issues in
        `.ledger/upstream-rebound-draft.md`, and Logan reads them before
        anything is posted;
      - (b) the guard: yes, for v1.0. It is R7's item 30, in a follow-up
        merge after tonight's, with its own make check, verifier look and
        merge. On Windows the drop-in stops stepping, by name, before
        REBOUND's automatic archive would pass 2^31 - 1 bytes. It cannot
        see a user's own save calls;
      - R5 documents both bugs, the guard's scope, and the workaround.
      - **Logan, 2026-12-03: "I'll post them later, leave them in the draft
        for now."** The draft now holds five issues: decision 17's two, and
        three from the older upstream list. Logan posts them; the lead posts
        nothing. At the round's end, an unposted draft is kept out of the
        ledger archive, where it can be found.

18. **The GPU release gate's width for 1.0** (asked 2026-12-08 07:1x):
    **Logan, "Yes, don't widen"**. It is recorded under G2 below.
19. **Where `v1.0.0` is tagged** (asked 2026-12-08). The RC commit is the
    one G2's GPU gate, the full make checks and CI run on. Part 3 then
    lands documents only on top of it: the gate's results, G4's costs,
    R4's platforms, and this file. Those commits change no built
    artifact. The lead recommended tagging part 3's last commit, so the
    tagged tree's documents describe the release they ship with.
    **Logan, 2026-12-08, answered by 17:12: "Yes, both: tag on part 3's commit, commit
    ROUND6.md".** The tag goes on part 3's commit, still at Logan's word
    (D11). The lead shows that part 3 changes no built artifact (the
    gate cache's artifact keys, and `git diff --stat` against the RC
    showing documents only) before asking for that word.
    **2026-12-11:** Logan's request for a README pass, figures and a
    requirements pass before the release (the status at the top) puts
    R9's commits after part 3's. They change documents, with
    docs/figures/'s script and data, which no build or gate reads. The
    lead recommends tagging the last of them, so the tag carries what
    Logan asked for before the release; the tag word names the commit.
20. **This file in the tree** (asked 2026-12-08). Four tracked files
    cite ROUND6.md, which is untracked: CHANGELOG.md, ci.yml,
    docs/history/README.md and include/cft_rebound_version.h (VG2's
    finding 11, VR5's finding 1). **Logan, 2026-12-08 (by 17:12), in the same answer:
    "commit ROUND6.md".** Part 3 commits it as docs/history/ROUND6.md,
    with a row in the history index, so the v1.0.0 tree cites no
    untracked file.

21. **The round's ledger in the tree** (asked 2026-12-08, after the v1.0
    audit; AT's M5). ROUND6.md cites `.ledger/` 43 times, so decision 20
    holds only if the ledger lands with it, as round 5's
    archive/round5-ledger.zip did. That publishes the ledger in the
    public repository, with its private paths and the RX host's LAN
    address. **Logan, 2026-12-08 (by 18:14): "Yes, commit the ledger
    archive with ROUND6.md".** Part 3 commits archive/round6-ledger.zip
    beside docs/history/ROUND6.md:
    - it holds the ledger as it stands at part 3;
    - the unposted upstream draft is kept out;
    - the lead scans it for emails and secrets first;
    - the tag's own ledger lines follow in a commit after the tag.

## The parcels

Two halves, which can run side by side: the release work on the CPU,
all on this desktop, and the GPU path, in booked windows.

### P0 - the inventory and the freeze *(the lead's)*

- The public surface, listed: every installed header and symbol, the
  drop-in's settings, the subprocess API, the Python names, the record
  and archive formats, and both programs' flags. This is what 1.0 stops
  changing.
- The support table above, checked against the gates' code, not this
  draft's reading of it.
- The GPU windows, asked for early. cft-fp256 runs overnight proofs and
  cft-debris books the 5060 Ti for its card work (the TimeSheet,
  2026-12-01).

**What P0 found** (2026-12-01). The inventory was read only, at
`b7c4170`. The lead re-read five of its claims in the source: promote()'s
`max_iter`, the 64 KiB reader, the missing `extern "C"`, the include of
REBOUND's binarydata.h, and Python's `epsilon` default. All five hold
(READ).

- **The installed headers carry the engine's internals.** They declare
  the archive's state walkers and allocators, its self-test, the
  descriptor lists, and three diagnostics: the corrector's tolerance
  knob, the IEEE flags seen, and the count of library calls. Tests use
  most of them; no user needs them.
  - cft_ias15_state.h describes itself as a leftover, and its
    `CFT_IAS15_STATE_ABI` is defined and used nowhere.
  - cft_ias15.h includes REBOUND's internal `binarydata.h`, for the
    descriptor list alone, so a user needs REBOUND's `src` on the
    include path.
  - The body cap, 1,024, is in no installed header.
- **Defects a user meets:**
  - `cft_archive.h` has no `extern "C"`, so a C++ program cannot link
    the archive calls.
  - promote() sets `max_iter` to 12 at every format
    (`src/cft_archive.c:903`). A REBOUND archive promoted to binary256
    runs its corrector capped at 12 passes, where a fresh state gets 60.
  - The subprocess API reads the record through a 64 KiB line
    (`src/cft_rebound_run.c:189`).
    - P0 computed that a binary256 line passes 64 KiB at about 150
      bodies.
    - R3 then measured it at every format: near 505 bodies at binary64,
      297 at binary128 and 162 at binary256, all under the 1,024 cap.
    - It fails loudly: rc 1, "record has 977 fields, expected 999", with
      the simulation untouched.
  - Python's `configure()` defaults `epsilon` to 0.0, which is a fixed
    step, where the C state's default is 1e-9. So
    `configure(lib, sim, "fp128")` turns off the adaptive step. It is
    also missing from `__all__`, though the README uses it.
  - Saving above binary64 needs a manual `cft_archive_bind(r)` first,
    and Python has no wrapper for it. **What a save without the bind
    does was measured by R7a on 2026-12-01, and it is a release
    blocker:**
    - At binary128 the file holds every `cft_` field, but the wide
      blobs are half length.
    - `cft_archive_load` refuses the file.
    - REBOUND's own load accepts it. The first step then copies a full
      length out of each half-length buffer, a heap over-read, and the
      run goes on from a wrong state with status 0: 9 of 17 dump lines
      differ from an uninterrupted run.
    - A bound save restores exactly, 17 of 17.
    - REBOUND's own load is Python's only load.
    - R7, item 6, fixes both sides.
  - **On Windows, Python cannot resume any archive at all** (R7a,
    MEASURED, 2026-12-01).
    - Each resume, bound or not, at binary64 as well as binary128,
      dies with an access violation when it is freed or stepped.
    - The cause is that the wheel's REBOUND allocates the loaded buffers
      with the UCRT, and this library frees them with msvcrt's `free()`.
    - docs/PYTHON.md predicted this ("reasoned, not run"), and its own
      line 66 still says the restore works.
    - No gate loads an archive from Python. R7, item 6, fixes it.
  - The README says a fresh state's `max_iter` is 12 at every format.
    The code creates 0 and resolves it to 12, 24 or 60 at the first step.
- **No versions to promise:**
  - The record's magic has said "v1" while lines were added to it: a
    saved record of 2026-09-10 has the same magic and no identity or
    route lines.
  - The archive has no format version. Its `cft_abi` and
    `constants_digest` are written and never checked on load.
- **Test hooks ship in the library.** `CFT_REBOUND_NO_ADOPT`,
  `NO_ALIAS`, `NO_CLOCK` and `NO_STEP` are the checkpoint gates'
  negative controls. Any value, even an empty one, sabotages a user's
  restore.
- **Two numberings of the formats:** cft_rebound.h's 0, 1, 2, and
  libcft's 1, 2, 3 in the drop-in, `cft_ias15_configure` and the
  archive.
- **The identity line is formatted in three places:**
  - the program's `main()`;
  - the shim's `identity_text()`, which cuts at 512 bytes and maps a
    missing build id to "unknown", where `main()` dereferences it;
  - `wave`, in a format of its own.
- **The support table, against the gates' code** (READ):
  - The subprocess API and Python are indeed not held on a GPU.
    check_gpu.py's `--reach` runs gate_subprocess on the device, but its
    own header calls that a survey, not a gate.
  - The drop-in's steps are held on `hip:N`, but its checkpoints are
    not. check_archive, check_checkpoint and gate_real are in no
    check-gpu leg.
  - binary128 and binary256 on `hip:N` rest on fewer legs than
    binary64.
    - Eight of check-gpu's eleven legs run binary64 only in their quick
      forms.
    - check_zonal's quick form carries binary128 and binary256, and
      check_compare_run's a short binary128 record.
    - check-gpu's routes part carries all three (entry 55).
    - check_dropin `--light`'s formats were not read.
- **The GPU windows:**
  - **As planned on 2026-12-01:** G1's were the daytime of 2026-12-03,
    the RX 7600 from 08:00 to 16:15 and the 5060 Ti from 10:00 to 18:00.
    cft-fp256's overnight runs had the nights.
  - **Since 2026-12-02 08:32,** cft-fp256 has freed the RX 7600's nights
    of 12-02 and 12-03. The RX 7600's check-gpu took 13 h 50 min at the
    pin, which no daytime window holds.
  - **Booked for G1:**
    - the RX 7600 from 12-02 12:00 to 12-03 16:15 (B0603, with nvidia-box
      as B0604);
    - the 5060 Ti on 12-03 from 10:00 to 18:00 (B0605 to B0607).
  - The 5060 Ti's nights stay cft-fp256's, which will move them if G1
    or G4 names one.

### The release work, on the CPU

**R1 - the version and the CHANGELOG.**
- The version in one header, read by the libraries, both programs,
  Python and the identity line (D9).
- A leg in every tier that fails if any of them disagree.
- **The identity line formatted once** (moved here from R3 after P0).
  - `main()` and the shim's `identity_text()` share one function, so
    that `cft_rebound=<version>` is added in one place.
  - The two differ today at the edges (P0), and the shared function
    keeps the shim's guards.
  - `wave` keeps its own line, gains the version, and is documented.
- CHANGELOG.md, written from the merge history: rounds 1 to 5 and the
  pin moves, each line citing its VALIDATION entry.
  - There are **four** pin moves after the first pin, not three (R1,
    MEASURED from the MANIFEST's history; VR1 verifying). The one this
    plan missed is `afcef2a`, `40ce35e` to `ca19fe3` on 2026-09-13,
    inside the f128 branch, merged in `510d6fe` (entry 34).
- **Where it stands (2026-12-02, 02:36).**
  - R1 reported. Its branch is `f116186` (code) plus `57c5b68`
    (CHANGELOG), and its full make check passed at 57c5b68: 27 legs,
    1,685 ok lines, 0 FAIL.
  - `check_version` is second in every tier, so a tier has 27 legs; 28
    once R3's leg merges.
  - **VR1: READY** (reported by 22:56), with no defect.
    - It confirmed the four pin moves, 71 cited commits that all exist,
      and 21 CHANGELOG lines checked by hand.
    - R1's report miscounted the commits as 68; the file is right.
  - **Merged as `0f31e9b`** on round6-int-r1, from b177696.
    - **Its CI run is green** (46820968787): 27 of 27 legs on Linux and
      on Windows. It was the first run of `check_version` on Linux,
      which printed 1.0.0-dev from both programs, both libraries and
      Python.
    - Its full make check passed: rc 0, 27 legs and 1,685 ok lines, R1's
      own count.
  - **Landed (2026-12-02, 02:35): main = origin/main = `0f31e9b`.**
    The GPU check comes at G1. R1 changes only the identity line's first
    word and `--version`, and check_gpu compares the identity of a device
    run with the host run's of the same build.
  - **At the release candidate:** write the version header's comment
    examples as `<version>`, or they will still say 1.0.0-dev after the
    suffix is cleared (VR1).

**R2 - CI for the CPU tiers** (D6).
- GitHub Actions on Linux (gcc, Python with mpmath) and Windows (MSYS2
  mingw64): `make third-party libcft all programs check-quick` on every
  push, and `check-light` nightly.
- `make check-python` and `check-python-control` too, with REBOUND's
  5.1.1 wheel. They are in none of the three tiers, and their last
  recorded run was entry 44. P0 ran them at the pin on Windows: 13 of 13
  values IDENTICAL, bit for bit, and the control DIFFERS in 9 of 13
  (MEASURED, 2026-12-01).
- **What the tiers cost.** The 42 minutes for a cold check-quick were
  measured at 19 legs. Round 5's cold check-quick took 2 h 19 min of
  legs, at 25 legs on a shared host (R2, READ from its log). CI's
  timeouts come from R2's own measurement. The full `make check` stays
  a release gate, run by hand.
  - **On GitHub, check-quick's step has taken 62 to 93 minutes** at 26
    to 28 legs (the lead, MEASURED from five runs, 2026-12-02).
  - Two runs of one tree differ by about as much as main's last two
    runs do (62 and 84 minutes on Windows):
    - `0f31e9b` took 80 and 62 minutes on Windows;
    - `b4df656` took 63 and 84 minutes on Windows.
  - So one CI run cannot price a parcel. check_gravity and check_scalar
    slowed by a third or more between main's last two runs, and R3
    touched neither.
  - The timeouts are 315 minutes for a push and 240 for the nightly.
- **Windows and line endings.** On Windows, `check-rebound-match`
  passes only for a REBOUND clone made with CRLF line endings, because
  the wheel's rebound.h is CRLF and the check compares bytes (R2,
  MEASURED). R2 makes the check ignore line endings, rather than set
  CI's git to match.
- CI fetches the pins from GitHub, which is what a CI runner is for.
  This repository's rule against downloads binds agents on this desktop,
  not runners.
- **Where it stands (2026-12-01, 20:30).**
  - R2's tip is `4ba2ce6`. VR2 says READY in two looks.
  - On GitHub:
    - check-light passed all 26 legs on Linux and on Windows (run
      46792424497). That is the first whole tier ever run on Linux.
    - Both controls went red exactly at their planted legs.
  - check-quick passed all 26 legs on both systems, at 407b0b0 (run
    46793064197) and at the merge tip 4ba2ce6 (run 46800642529).
  - VR2 says READY in three looks; the third read all three full runs.
  - Merged as `b177696` on round6-int.
  - **Landed (2026-12-02, 00:22): main = origin/main = `b177696`.** Its
    full make check passed: rc 0, 26 legs and 1,649 ok lines, the base's
    count exactly, since R2 changes nothing a leg runs.
  - **main's first CI run is green** (46832086172 at b177696): 26 of 26
    legs on Linux and on Windows, and the Python leg IDENTICAL.
- **Left for later, when tools/ci is next touched:**
  - **Compare parsed start times.** The checker compares its start time
    as text (VR2). A hand-written start file in a non-canonical form
    could pass a stale stamp. ci.yml always writes the canonical form,
    in the same job.
  - **gmpy2 on the runners.** Without it, check_ring's cross-check of
    mpmath's two backends compares the python backend with itself on CI.
    The gate says so by name: "one backend only on this host" (VR2, from
    all six full-run jobs). The desktop's `make check` still holds both.
    - Add gmpy2 to `tools/ci/requirements.txt`, or say it in R5's CI
      paragraph.
  - **The actions' Node.js.** Every run warns that actions/checkout@v4,
    actions/setup-python@v5 and actions/upload-artifact@v4 target
    Node.js 20 and are forced onto Node.js 24 (R2 and VR2, READ; still so
    at b4df656). Move each to a major that targets Node.js 24, read from
    that action's own release notes.

**R3 - the known issues that a user meets** (ROADMAP's round 3 list,
items 7 to 9), each fixed and gated, or documented:
- **The drop-in's refusal path** (entry 39). As R3 measured it at
  `b7c4170`:
  - **The sentence prints once, not twice.** R3 ran 12 refusals in C
    and 4 in Python. It gates one print, so that it stays once.
  - **`steps_done` becomes 1,** and that is REBOUND's own count after a
    failed step (simulation.c:605; R3 measured REBOUND's BS integrator
    doing the same). It stays as it is.
  - **Python cuts the sentence at 254 characters.** VR3 measured
    **nine** distinct cut sentences at base. R3 had counted seven, and
    this plan six.
    - **Six are fixed.** VR3 found the force routine's count-change
      sentence, 366 characters, fixed but not listed by R3.
    - **At least five are still cut:**
      - the route-name typo, 270 characters. Its meaning comes first.
      - a forced route the device lacks, 315 characters.
      - the missing artifact, 286 characters, or 414 with a 98-character
        path. **Its meaning does not come first:** the shim prints the
        path twice before libcft's reason, so Python receives "…names a
        device, and this libcft build h" (VR3, MEASURED).
      - two more that pass 254 by their format strings alone: the
        archive high-water refusal, at least 299 characters
        (reb_integrator_cft.c:450), and the card-format refusal, at least
        355 (ias15_cft.c:163) (VR3, READ and computed).
    - The fixes go to R7, which edits these files next and holds every
      sentence under one length check. Drop the shim's own copy of the
      path from the artifact sentence, since libcft's message already
      names it.
- **A body-count change at `accurate = 1` with an adaptive step**
  truncated the wide clock to binary64: the clock, both steps, x and v
  (R3, MEASURED).
  - **It is wider than ROADMAP item 7 says.**
    - It happened at every count change, a pure removal included.
    - It was not limited to an adaptive step: at a fixed step, the base
      differed at 40 of 40 steps, through t, x and v (VR3, MEASURED).
  - **Fixed for a removal.** The count-change branch no longer
    invalidates the view at `accurate = 1`, since the removal hook has
    already shifted the wide state. An add still invalidates, and
    `accurate = 0` is unchanged.
  - **Fixed in part for a merge.** The clock and both steps are kept.
    But REBOUND rewrites the survivor in binary64, and the shim then
    re-promotes **every body's** x and v from binary64. So each body
    loses its tail at a merge.
    - R3 states this rather than fixes it. A per-body promotion needs a
      new entry point in the engine, src/ias15_cft.c.
    - **What it costs** (VR3, MEASURED, 512 steps after a merge, 3 and
      4 bodies):
      - The run equals "every body truncated to binary64 by hand", bit
        for bit, at fp128 and fp256.
      - Against a run that promotes only the survivor, an outer planet
        that took no part moves 7.8e-18 relative in x at the first step,
        and 4.0e-15 after 512 steps. binary256's unit roundoff is
        4.5e-72.
    - **Logan: fix it for v1.0** (decision 12, 2026-12-02). R7 does it,
      as its item 15, since R7 is the next to edit both files. R5
      documents what the fix leaves: the survivor itself is REBOUND's
      binary64 merge.
  - **An add still truncates,** at either setting, as before (R3 and
    VR3). At `accurate = 1` R7's item 15 fixes it (decision 12, "fix add
    too").
  - **A pre-existing defect VR3 found, which a user can meet:** the
    hooks write the process-wide `view_valid` for any simulation.
    - Building a second, never-stepped ias15_cft simulation between two
      steps truncates the running one: 40 of 40 steps differ from it run
      alone, at b7c4170 and at 77251ac (MEASURED).
    - Python users routinely hold more than one simulation.
    - The fix is to act only when the state is the engine's owner.
    - **It goes to R7's brief, to be fixed and gated,** since R7 edits
      reb_integrator_cft.c next.
- **promote()'s `max_iter`** (P0).
  - It is 12 at every format.
  - Measure `iterations_max_exceeded` on a promoted binary256 run,
    then use the format's own default.
  - Then find every gate whose expectations hold a promoted run's bits,
    since those bits move.
- **The subprocess API's 64 KiB line** (P0).
  - Run it at the size where it fails, then read lines of any length.
  - gate_subprocess gains a case above the old limit.
  - **The thresholds** (VR3, MEASURED, R3's own problem on the base
    program):
    - 162 bodies at binary256;
    - 299 at binary128 (R3 said 297);
    - 507 at binary64 (R3 said about 505).
    - P0 had computed about 150 and 280.
- **Where it stands (2026-12-02, 03:40).**
  - R3 reported. Its branch is `14ef5c2`, `1f11ad8` and `77251ac`, and
    its full make check passed at 77251ac: 27 legs, 1,664 ok lines,
    0 FAIL.
  - It adds the leg `check_dropin_wide256` to every tier, so a tier has
    28 legs with R1's.
  - promote() keeps create()'s 0, so the first step resolves 12, 24 or
    60 by format. The reader has no line limit.
  - **VR3: READY** (reported by 23:55).
    - `accurate = 0` is byte-identical to base in 30 of 30 runs.
    - Every control fails by name.
    - The merge with R1 builds, check_dropin and check_version pass,
      and a tier has 28 legs.
  - Its merge onto b177696 is clean. Against R1 one Makefile hunk
    conflicts, the check_dropin rule. It is resolved as R3 suggested and
    VR3 built: keep R3's lines, and add R1's `-Iinclude`.
  - **Merged as `b4df656`** on round6-int-r3, from 0f31e9b, with that
    resolution. A tier now has 28 legs.
    - **Its CI run is green** (46828701274): 28 of 28 legs on Linux and
      on Windows. R3's cases ran on Linux for the first time, and passed
      there as on Windows:
      - the 68,138-character record line, read whole;
      - the support table's 168 sentences, each within REBOUND's 254 at
        its widest arguments (the longest 252), and each of the 17
        refusals the drop-in printed, whole (the longest 251). The five
        sentences above are still cut;
      - Python's refusal, whole at 212;
      - check_dropin_wide256.
    - Its full make check passed: rc 0, 28 legs and 1,699 ok lines,
      which is R1's 1,685 plus R3's 14 in the four legs R3 changed.
  - **Landed (2026-12-02, 03:39): main = origin/main = `b4df656`.** As
    for R1, the GPU check comes at G1.
  - **main's CI at b4df656 is green** (46863468249, 05:11): 28 of 28
    legs on Linux and on Windows, and 1,120 ok lines on Linux, as on
    the merged branch's run.

(The identity's two formats moved to R1, which adds the version to the
line and so has to touch both places anyway.)

**R4 - the platforms.**
- **Linux:** the full `make check` at the release candidate, in cft2204
  (the lead's Linux leg), or on amd-arc-box outside the card's window.
  - CI has run check-light and check-quick in full on GitHub's
    ubuntu-24.04 with gcc 13.3.0, all 26 legs each (runs 46792424497 and
    46800642529, R2).
- **macOS:** once on the MacBook, software backend only (D7).
- **At the release candidate `29df56b`** (the lead, MEASURED, each log
  read leg by leg):
  - **Windows:** the full `make check` from clean, 2026-12-08 22:15 to
    12-09 01:46, rc 0, 33 legs (B0881).
  - **macOS:** `make check-quick`, 2026-12-08 22:15 to 23:28, rc 0, 33
    legs listed, 33 executed, 0 skipped. That took three runs and R8's
    batch 2 (M1 to M6, under R8 below).
  - **Linux:** the full `make check` in cft2204 (Ubuntu 22.04 under
    WSL2, gcc 11.4.0, GNU make 4.3), from a fresh clone, 2026-12-11
    00:21:41 to 05:14:36, rc 0, 33 legs (B1243, B1244).
    - Thursday's run, from 09:23, passed legs 1 to 21 and was then
      stopped by its own limit at 14:05. It shared the desktop with
      Undertone round 10's bookings (09:29 to 14:20) and, until 10:14,
      another project's disk scan.
    - Friday's ran whole in 4 h 53 min. The desktop was shared more
      lightly: cft-debris's two light-CPU notices (00:25 to 00:50, 01:00
      to 01:11) and G4's nvidia-box work, driven from the desktop until
      01:04. Neither run is a timing.
    - **Read against Windows' log:** 29 of the 33 legs print Windows'
      verdicts exactly. The four that differ do so for the platform.
      - check_install has 32 `ok` lines against 39. The 7 are verdicts
        only Windows has.
      - Each of the three gate_real legs has 6 fewer `ok` and 2 `n/a` in
        their place. Its two real-limit cases print `n/a` where a long
        is 8 bytes, as on macOS.
    - **The lead's first reading missed gate_real** (VR5 found it). It
      counted lines beginning `  ok `, and gate_real's verdicts begin
      `  fp64   ok`. A tally must count each leg's own verdict form.
- **A warning a Linux user sees when building the library** (VR2, READ
  from CI's logs).
  - The warning: gcc 13.3 with Ubuntu's fortified memcpy says "argument
    2 null where non-null expected [-Wnonnull]" at
    `src/ias15_cft.c:2155` (`vcopy(x, prog_dep, N3)`).
  - It appears in both `-DIAS15_CFT_LIBRARY` builds.
  - The line cannot be reached there: `load_programs`, which allocates
    `prog_dep`, is compiled out of that build, and `engine_program` is
    never set.
  - So it is a false alarm. Silence it at its source (guard the copy,
    or compile the program engine's path out together), not with a
    flag.
  - **R7 does it** (the lead, 2026-12-02), since R7 is the only writer
    of src/ias15_cft.c until it merges. At b4df656 the line is 2197.
    R7 committed it as `383acd1`.
- **check_dropin's output on Windows breaks mid-line** (the lead,
  MEASURED from CI's Windows logs, 2026-12-02).
  - `tools/check_dropin.c:503` asks for line buffering,
    `setvbuf(stdout, NULL, _IOLBF, 0)`, "so a pipe sees every case as
    it happens". On Windows the log shows full buffering instead.
    BELIEVED: Microsoft's C runtime treats `_IOLBF` as full buffering.
  - The same thing happened in all three of main's Windows runs. Three
    refusals that a later case provokes, beginning "the
    r->additional_forces routine wrote r->particles[1].x", print
    between "kepler, post only (post_timestep_modifications, 300
    steps)" and that case's own ok line. The ok line's first space is
    left above them, on a line of its own. The case passes on both
    systems.
  - Two consequences:
    - a reader of the Windows log would blame the kepler case for the
      refusals;
    - a count of "  ok " lines comes out one short on Windows: 1,119
      against Linux's 1,120 at b4df656.
  - **The fix:** `_IONBF` on Windows, or `fflush(stdout)` before a case
    that writes to stderr. R7 also edits check_dropin.c, so this waits
    until R7 merges and is done by whoever touches the file next.

**R5 - the documents** (D8).
- **Where it stands (2026-12-04, about 09:2x): DISPATCHED (part 1)** on
  main 4f53e4d, with its brief in `.ledger/brief-R5.md`. Part 2 fills the
  placeholders for G3, G4, R4 and R6 when they land.
- **Part 1 DONE at 421e019 (12-04 12:1x)** (`.ledger/report-R5-part1.md`):
  a new README, three new documents, the history moved to docs/history/,
  and the four empty records deleted; check-light passes. VR5 and its
  merge wait for Monday. **For Monday:** 187 lines cite the moved
  documents' old paths, some printed by programs and two written into
  every ring problem. The lead leans toward stubs at the old paths. Also
  several of R5's bullets here are out of date (listed in its report).
- **VR5: READY at 421e019 (2026-12-07, about 06:29)** (`.ledger/report-VR5.md`).
  Every quickstart ran as written from a clean build. There are eight
  findings, none blocking. R5 part 1 joins batch 1. The lead ruled no
  stubs (12-07 04:2x).
- **Part 2 DONE at a6e3302 (2026-12-08 09:13)** (`.ledger/report-R5-part2.md`),
  check-light from clean PASS, 33 legs. **VR5: READY at a6e3302 (about
  10:05)** (`.ledger/report-VR5-part2.md`), nothing blocking. It ran the
  build, the drop-in, the subprocess call, check-python, the installs and
  40 of PROGRAM.md's 41 refusal rows at a6e3302. Part 2 joins batch 3
  with G2's branch.
- **Part 3, after the RC gate, documents only:** G2's results, G4's costs
  and R4's platforms; G2's text for the gate and the support table
  (decision 18); VR5's list of the RING.md and CHECKING.md lines G2's
  GPU_LEGS/GPU_SKIP change makes incomplete, and the gate's scripts named,
  p1p2_seam.py included; this file committed as docs/history/ROUND6.md
  with a row in the history index.
- **Part 3 as done** (r5-part3 over `29df56b`; `.ledger/brief-R5-part3.md`,
  `report-R5-part3-interim.md`, `report-R5-part3-fixes.md`):
  - It is documents only: README.md, CHANGELOG.md and docs/.
  - It adds docs/VALIDATION.md entry 60, the release candidate on every
    platform and GPU, and docs/RELEASE-1.0.md, the release notes.
  - It fills G2's gate, G4's costs and R4's platforms in the README,
    CHECKING.md and RING.md.
  - It takes the CHANGELOG's -dev off, and the 128 lines citing "entry
    60" now resolve.
  - **VR5's first look found it NOT READY at `d438422`** on one must and
    nine shoulds. The must: the README said the drop-in at binary128 is
    held on the CPU only. Under check-gpu it steps at binary128 on the
    device, and only `check_dropin --wide` is CPU only.
  - R5 fixed them all by `c229a7f`, and VR5 found it READY there. Its
    two nits were fixed in `24f70e5`.
  - **R4's Linux result went in at `11147de`.** VR5 found it NOT READY
    on the lead's missed gate_real count, under R4 above.
  - R5 fixed that in `dae9f37`, and `a81308c` corrected the reason given
    for the clock. **VR5: READY at `a81308c`**
    (`.ledger/report-VR5-part3-linux-2.md`).
- **Part 2's list** (with the G2, G3, G4, R4 and R6 placeholders):
  - PROGRAM.md:34's `--pc-tol-shift` default reads "53 - p"; the code
    has p - 53.
  - tools/make_ring.py's three ROUND4.md lines (`--help` :272, and the
    problem comments :324 and :340). Part 2 may edit those lines only,
    and must show that no record changes.
  - The Python with mpmath on Windows for tools/oracle.py: after the
    PATH line, MSYS2's python has none.
  - The CI cold times in CHECKING.md:20 are one run each; say so.
  - The README's CPU cost rows: name the host (amd-arc-box, entry 37).
  - The README's hip:N bullet: G1's legs not run and its first RX FAIL,
    or G2's gate in their place.
  - CHANGELOG :90 (the moved files' relative links) and :19 (it cites
    the untracked ROUND6.md).
  - CHECKPOINTS.md :36 (the `cft_reread` 2 condition) and :146 (macOS,
    reasoned, not measured).
  - The CHANGELOG lines for R2 (b177696) and R3 (b4df656).
  - CLAUDE.md:121-122 and .gitignore :41 and :51.
- A README a user reads in ten minutes: what it is, the support table,
  the cost, a quickstart for each path (C drop-in, subprocess, Python,
  `hip:N`, the wave kernel), installing, and the scope's refusals.
- The rest moves under docs/history/.
- The errors P0 found in the text: a fresh state's `max_iter`, and
  cft_rebound.h calling itself "the whole public surface".
- Its sections on the interfaces wait for R7.
- **One ias15_cft simulation steps per process** (decision 13: Logan,
  "Keep it documented"). R7 MEASURED it at b4df656 (`.ledger/R7-urgent-two-sims.md`): a second simulation is
  refused by name at every step until the first is freed. Its
  `steps_done` still counts the refused steps, and its `t` stays where it
  was. Say this wherever the documents say a Python user may hold
  several simulations.
- **The README's collision sentence, after R7's item 15.** "accurate =
  1 shifts the wide state instead" becomes true for every body outside a
  merge, and for every existing body at an add. Say what it cannot keep:
  the survivor is REBOUND's binary64 merge, and a new body starts from
  the binary64 values it was added with. At `accurate = 0` an add, like
  a removal, still promotes every body again from binary64.
- **Four committed records are empty** (R7, MEASURED; the lead
  confirmed the sizes): results/raw/kepler_fixed_dt0.00625_fp128.rec
  and _fp256.rec, and kepler_fixed_dt0.0125_fp64.rec and _fp128.rec.
  - They have been zero bytes since 01c8bf0: sweep jobs that opened
    their files and never wrote them.
  - No gate reads them. R7's check_record_grammar names them and skips
    them.
  - After R7 merges, delete them, and take them off that list.
- **What a load trusts** (VR7's second look; the lead's rulings,
  2026-12-02):
  - **REBOUND's own load,** and so Python's, trusts each field's stored
    size. In an archive whose scalar field is 9 bytes or more, the
    oversized field overwrites memory and kills the process (VR7,
    MEASURED; binarydata.c:761, upstream).
  - cft_archive_load and cft_archive_probe check every field's size
    before REBOUND's loader copies it. Say to use them for a file you
    did not write.
    - **But not before REBOUND's index** (decision 15; the lead, READ,
      2026-12-03). Both build REBOUND's index of the file's snapshots
      first (cft_archive.c:820). A malformed record header in any
      snapshot kills that index, and with it the process. Until
      decision 15 is answered, say only what is true.
  - **REBOUND's own load says "created here"** for any load with no wide
    state, while the library's two paths say PROMOTED (VR7's third look;
    BELIEVED unknowable, since create() leaves the same state).
  - **An archive with no `cft_` field at all,** loaded by REBOUND's own
    load, continues at the default format, binary64. That is the
    stock-ias15 switch path. The library's two load paths say
    CFT_ARCHIVE_PROMOTED.
  - **High-water arrays beside no mark** (absent, 0 or 2^64-1) are
    refused as damaged by every path (1921984; the lead's ruling,
    2026-12-03). b4df656 dropped them as dead weight. No build writes
    them.
- **After R7, the old header is still installed.** An uninstall leaves a
  pre-1.0 `cft_ias15_state.h` in place, and the README still names that
  header (VR7).

**R6 - installing.**
- **Windows programs need libwinpthread-1.dll** (R5, MEASURED 2026-12-04):
  ias15_cft.exe, check_dropin.exe and drop-in programs import it. Outside a
  MINGW64 shell they do not start, and `make install` does not ship the
  DLL. Bundle it or link it statically, as the Python DLL does.
- **Scheduled for Monday, before the release candidate (R7 item 35, or a
  small parcel):** cft_rebound_steps() crashes the caller when the program
  exits non-zero, because `struct record rec` is uninitialised
  (src/cft_rebound_run.c:287, since 2436833). The fix is the initialiser,
  with a gate_subprocess case for each failure and a control.
- **An install over a pre-1.0 one** leaves the deleted
  `cft_ias15_state.h` behind (VR7). Remove it, or say so.
- `make install` with `HIP=1`. Today its printed link line names `-lcft`
  and not the GPU runtime that a HIP build of libcft needs:
  libamdhip64 on ROCm, the CUDA runtime under HIP's NVIDIA layer, and
  libstdc++ (READ, Makefile:1008). Name them, and test a user's program
  linked against the installed files on both GPU hosts.
- Install `wave` beside `ias15_cft`.
- Python stays a library built against the REBOUND wheel the user has,
  as docs/PYTHON.md argues. Say so in the release notes.
- **2026-12-07: R6 DONE at 79cd444** (.ledger/report-R6.md): items 1-7,
  with check_install (new) FAILing 16 at 4f53e4d and passing on the twin,
  the RX and the 5060 Ti. Follow-up items 8-10, ruled the same morning:
  check_install as a leg in all three tiers, the embed's ASM path made
  absolute, and check-light finished at the final tip. Then VR6, and R6
  lands with Tuesday's batch.
- **2026-12-07 11:2x: items 8-10 done at ef7420f**
  (.ledger/report-R6-followup.md). check_install is the 33rd leg of
  each tier. Five planted changes each re-ran it to a FAIL, and the leg
  alone changed no byte a later leg reads. Gravity's embedding is now
  absolute, with a control, and check-light passed warm at the tip.
  Item 11 was ruled the same hour: the normalabs embedding gets the same
  `$(abspath $(ASM))`. ef7420f was pushed as round6-ci-r6 for the
  leg's first Linux run (CI 47890570701). VR6 was dispatched on ef7420f
  (.ledger/brief-VR6.md), with its verdict due about 20:00.

**R7 - the API freeze** *(proposed by the lead after P0; APPROVED
2026-12-01, when Logan answered "Yes, add R7".)*

Semantic versioning makes 1.0 a promise about the installed headers. As
they stand, that promise would cover the engine's internals, a header
C++ cannot link, and two formats with no version (P0). R7 fixes the
surface before it is frozen.

**R7a measured and designed it on 2026-12-01.** Its report is
`.ledger/R7a-report.md`, and its programs and logs are in the
scratchpad's gpu/r6/r7a/. **The lead's rulings**, item by item, are
what R7 builds.

1. **Public and internal, apart.**
   - **Public:**
     - all of cft_rebound.h, and R1's version header;
     - from cft_ias15.h: the state struct, the provenance enum and its
       `_str`, `register`, `CFT_IAS15_INTEGRATOR_NAME`, `get_state`,
       `configure`, `format_code`, `default_max_iter`, `reserve` and
       `set_artifact`;
     - from cft_archive.h: the status enum and its `_str`,
       `CFT_ARCHIVE_IDENTITY_MAX`, `cft_archive_info`, `probe`, `bind`,
       `load` and `finish_load`.
   - **Internal.** Everything else moves to a new, uninstalled
     `src/cft_ias15_internal.h`:
     - `cft_ias15_integrator`, a second way to register that would get
       past item 8's name check;
     - the three diagnostics;
     - the descriptor lists;
     - the archive's walkers, allocators, self-test and promote
       helpers.
   - cft_ias15_state.h leaves the install. cft_ias15.h drops
     binarydata.h, which only the descriptor list needed.
   - The installed headers move to `include/`, so the install list is
     a glob.
   - REBOUND's headers have no `extern "C"` and use C99's `restrict`
     (R7a, MEASURED). So our headers include rebound.h inside their own
     `extern "C"`, and map `restrict` for C++ around it.
   - The state struct keeps its layout. Its members are labelled in
     three groups: settings, reports, and the engine's own (R7a's
     report, part 2, item 2).
2. **`check_headers`, a leg in all three tiers.**
   - It installs into the build directory.
   - It compiles a C file and a C++ file that include every installed
     header and take the address of every public function.
   - It links and runs a subprocess program and a drop-in program, with
     the link lines that `make install` prints.
   - Its controls are R7a's four.
3. **The body cap installed:** `CFT_REBOUND_MAX_BODIES`, in a new
   `include/cft_rebound_limits.h`. ias15_limits.h derives its own cap
   from it.
4. **`CFT_IAS15_STATE_ABI`** is removed: nothing uses it.
5. **Python:**
   - `configure(epsilon=None)` keeps the state's value, which is 1e-9
     on a fresh state. That changes behaviour, so it goes in the
     CHANGELOG.
   - `configure` goes into `__all__`.
   - The attribute route is documented as supported: R7a measured it
     working.
   - There is no bind wrapper, since item 6 makes the bind unnecessary.
6. **Checkpoints. This item is a release blocker** (P0's findings).
   - **One descriptor list for every format.**
     - The 50 wide blobs and the 44 alias blobs are described byte by
       byte, each with an appended byte-length member, as the clock
       and identity fields already are.
     - REBOUND never writes an element size (R7a, READ), so the bytes
       of today's fields should not change. R7 MEASURES that at every
       format, against archives written at `b7c4170`.
     - An unbound save can then no longer be written.
   - **Every length checked before any copy.**
     - The check is one function, shared by `adopt_loaded_state()` and
       `cft_archive_finish_load()`, so REBOUND's own load reaches it.
     - An unbound archive written before 1.0 is refused by every load
       path, by name.
     - A bound one loads as it does today.
   - **One heap on Windows.**
     - Every buffer that REBOUND's loader allocated is freed with
       REBOUND's own `reb_free()`.
     - `promote()` keeps its own bytes apart.
     - R7a's probe of this fix resumed a bound binary128 archive from
       Python exactly.
     - MSYS2's UCRT64 is not taken. It cannot be measured here without
       a download, it needs libcft rebuilt, and CI would need a second
       toolchain.
     - **But MINGW64's days are numbered.** On 2026-12-01, setup-msys2
       warned in every Windows CI run: "[msystem-mingw64] MINGW64 is
       deprecated. Migrate to UCRT64 or CLANG64." (READ, from GitHub's
       logs; R2 left it unsuppressed).
       - So the move to UCRT64 is deferred, not refused.
       - UCRT64 would also put this library on the same C runtime as
         Python's wheels.
       - It goes in "Not in v1.0" as a follow-up, and needs Logan's word
         for the download.
   - `cft_archive_bind()` stays, as a documented no-op.
   - **Gates:**
     - check-python saves, loads, frees and steps at every format, and
       holds the resumed run to an uninterrupted one;
     - REBOUND's own load of an unbound archive is refused at both wide
       formats.
   - **Every snapshot of REBOUND's own archive loads, by every path**
     (R7's urgent of 07:16; the lead ruled it into R7 by 07:18).
     - **Today** (R7, MEASURED at b4df656 and its branch, all three
       formats): REBOUND's interval and step snapshots save snapshot 0
       at their first heartbeat, before any step (simulation.c:430 and
       :508). `cft_archive_load`, and REBOUND's load plus
       `cft_archive_finish_load`, then refuse every appended snapshot
       ("element count mismatch"). Snapshot 0 is refused too. REBOUND's
       own load resumes them all.
     - **Why** (READ by R7 and the lead, cft_archive.c:779-809 at
       b4df656): the overlay of a later snapshot onto snapshot 0 takes
       the larger count for the alias and clock families, but never for
       the 50 wide blobs. Snapshot 0 has none, so every later snapshot
       reads as "0 of 50".
     - **The fix:**
       - one line in the overlay, which R7 MEASURED on a copy: snapshots
         1 and 2 restore exactly by both paths, at all three formats;
       - snapshot 0, with no wide state at all, loads as a simulation
         that has not stepped, and its first step promotes from binary64,
         as the uninterrupted run's did;
       - a partial wide state is still refused.
     - **The gate** arms REBOUND's interval and step snapshots before
       the first step, at fp64, fp128 and fp256. It loads every snapshot
       by all three paths, and holds each resumed run to the
       uninterrupted one, bit for bit.
     - **Its controls:** the overlay line removed; snapshot 0's
       acceptance removed; a partial wide state accepted.
     - **Why the lead ruled it in, rather than asking:** it is a defect
       inside this item, which is the release blocker on checkpoints,
       and its fix is one line. Logan may overrule.
7. **The archive:**
   - `cft_archive_version` is a 32-bit field with value 1. If it is
     absent, the archive was written before 1.0, and it is accepted. A
     value above 1 is refused by name.
   - A `cft_abi` that differs gives a warning, and is refreshed when
     the state is adopted.
   - A `constants_digest` that differs is refused, because the
     coefficients were computed against other nodes.
   - Each check has a planted mismatch as its control, at binary128 and
     at binary256.
8. **The registered name.** `cft_ias15_register` refuses any name but
   `ias15_cft`, and returns whether it did. Today another name writes
   archives that its own load then refuses (R7a, MEASURED).
9. **The test hooks** stay in the shipped library, since the gates must
   run the library a user gets.
   - Each acts only on the value "1", which is what the gates set. R7
     confirms that for every gate.
   - Each prints one stderr line naming itself when it acts.
   - The documents list them as negative controls, never to be set.
10. **The two format numberings** are documented in both headers in
    R7a's wording. Their values are unchanged.
11. **The record stays v1, with its grammar written down** in
    docs/RECORD.md.
    - The grammar says what a record requires and what is optional.
    - Readers ignore what they do not know, and take lines of any
      length.
    - A grammar checker reads fresh ias15_cft, wave and ias15_ref
      records, and every committed one.
    - No reader changes, and no record moves.
12. **The DLL's exports** are not hidden in 1.0. The documents say that
    only the installed headers' names and Python's `__all__` are
    promised. A leg asserts that every name Python calls is exported.
13. **A gate defect that R7a found.** check_gravity.py:395 reads body
    5's vz where it means tp1's x. A sample line has seven leading
    tokens, but `# columns:` names six (R7a, READ; the lead counted
    them on a committed record). It is fixed, with a control that holds
    tp1's x still.
14. **The install's printed link lines** name REBOUND's library,
    `-DBUILDINGLIBREBOUND` on Windows, and the drop-in's `-lcft_ias15`
    (R7a, MEASURED).
15. **A merge or an add at `accurate = 1` keeps every other body's wide
    state** (decision 12: Logan, "Fix it for v1.0", then "fix add too").
    - **Today** (READ at b4df656; VR3 MEASURED the cost): REBOUND's
      merge rewrites the survivor's x and v in binary64. At the next
      step the guard at reb_integrator_cft.c:944-945 sees r->particles
      differ from the view, and `ias15_engine_put_xv_f64` re-promotes
      every body's x and v.
    - **The fix:** promote only the components that differ, bit for
      bit, from the view. Every other component keeps its wide value.
      - It needs an engine entry point in src/ias15_cft.c, declared in
        src/ias15_engine.h beside `ias15_engine_put_xv_f64`.
      - One promotion per vector, not one per component, because each
        libcft call costs a launch on a device (CLAUDE.md). Promote
        into scratch, then copy the elements that changed.
      - Without a valid view (the first step, an add, a count change at
        `accurate = 0`, a discarded step), the whole vector is promoted,
        as today.
    - **It covers every edit between steps, not only a merge.** Today a
      write to one coordinate, from user code or a
      pre_timestep_modifications callback, truncates every body at a
      wide format. That change goes in the CHANGELOG.
    - **Unchanged:** binary64, where the two are the same bits, and a
      body-count change at `accurate = 0`, byte for byte: REBOUND's
      behaviour, the aliasing included.
      - **The edit rule holds at both settings** (the lead, 2026-12-02,
        confirming R7's reading). REBOUND's own step re-reads every
        particle at its start and so loses nothing at an edit. The
        whole-vector promotion was this port's, not REBOUND's.
        `accurate` decides only what a body-count change does.
      - **"Binary64" above means the promotion, not the add** (the lead,
        2026-12-02, ruling VR7's question D). At binary64 the
        per-component promotion is the same bits as the whole vector.
        But the add's fix below applies at every format at `accurate =
        1`, binary64 included. VR7 MEASURED it: at binary64 and
        `accurate = 1` an add now differs from b4df656 from the add on,
        25 of 25 steps past the mark and 21 of 21 below it. Every other
        event at binary64 is identical, and `accurate = 0` is identical
        everywhere. That is intended, since `accurate = 1` already shifts
        at a removal at binary64. The CHANGELOG says it.
    - **An add, too** (Logan: "fix add too"). Today an add at
      `accurate = 1` truncates every body, as R3 and VR3 found. The lead
      READ why, at b4df656:
      - `cft_ias15_did_add_particle` invalidates the view, so every
        body's x and v, the clock and both steps are promoted again from
        binary64.
      - Past the high-water mark, `ias15_engine_reset_state()` zeroes
        every body's polynomial and compensations.
      - Below it nothing zeroes the new body's slots. They hold what a
        removal left there, since `ias15_engine_remove_body` leaves the
        vacated top as it is.
        - **R7 MEASURED it at b4df656:** the new body starts with the
          polynomial of the body that was on top before the removal, 90
          of 90 components. That is the removed body's own only when the
          top body was the one removed.
    - **The fix for an add:**
      - At `accurate = 1` an add keeps every existing body's wide state,
        its polynomial and the wide clock, as a removal does.
      - The new body's x and v are promoted from what was added, and
        each of its other slots starts at zero. That needs a second
        engine entry point, beside `ias15_engine_remove_body`.
      - `accurate = 0` keeps REBOUND's add: the reset past the mark, and
        the aliasing below it.
    - **The add's gate,** at binary128 and binary256. It prints "an add:
      2 particles became 3" and asserts:
      - every existing body's wide x and v, the clock and both steps,
        kept across the add;
      - the new body's x and v, the promotion of what was added;
      - a remove-then-add, whose new body starts at zero and not with
        the old top body's polynomial;
      - a run, held to a reference built through the state.
    - **The add's controls,** each failing by name:
      - the view's invalidation restored;
      - the reset past the mark restored;
      - the new body's slots left as they were.
    - **The gate,** at binary128 and binary256. It prints the physics ("a
      merge removed one: 3 particles became 2") and asserts:
      - every component of every body outside the merge keeps its wide
        bits across the merge;
      - the survivor equals the promotion of REBOUND's binary64 merge;
      - a run that merges, held over VR3's 512 steps to a reference that
        promotes only the survivor;
      - an edit of one component of one body moves that component alone.
    - **Controls:** the whole-vector promotion restored fails at both wide
      formats, on more than one body and on x and v. A promotion per
      body, rather than per component, fails the edit case.
    - Find every gate whose expectations hold a wide-format merge's or
      edit's bits. If a committed record holds them, stop and send it
      urgent.
16. **A checkpoint saved between a body-count change and the next step
    resumes** (decision 14: Logan, "Fix it in R7").
    - **Today** (R7, MEASURED at b4df656 and at its branch): an add or a
      removal, then a save, then a load is refused at every load path
      ("element count mismatch"), at both settings. The state an archive
      carries is the last step's, at the old count.
    - **The fix at `accurate = 1`, first.** The add and remove hooks
      change the engine, so they publish the state after they change it.
      At an add, the high-water mark is raised first, as the next step's
      branch raises it. The archive then describes the new count, and
      loads as any other.
    - **The fix at `accurate = 0`.** The engine does not change until the
      next step, which re-reads REBOUND's aliased levels.
      - A load adopts the archive at its own count. The engine, the mark
        and the view stand as they stood in the uninterrupted run just
        before that step, with the view invalidated as the hooks left
        it.
      - The first step then takes the count change, exactly as the
        uninterrupted run did.
      - The resumed run must equal the uninterrupted one bit for bit,
        aliasing and all, since that is REBOUND's own resume (its IAS15
        writes its arrays at `N_allocated`, integrator_ias15.c:111-122).
    - **A removal and an add that leave the count unchanged** (R7's urgent,
      2026-12-03 08:30, MEASURED; b4df656 alike, READ): at `accurate = 0`
      a save made between them and the next step resumes off the run,
      because the archive's own count cannot show the pending re-read. It
      is 5 of 7 lines at fp128 with no load before it, and off the run at
      every format after a load. **Ruled 08:35 as R7's item 24, by R7's
      option 1:** one field, written only by a save made while a re-read
      is pending, read by every load path to leave the view invalid. It is
      this decision's own shape, so it is fixed, not documented.
    - **What it must not loosen:**
      - every length is still checked before any copy, against the
        archive's own count;
      - an archive whose own fields disagree with one another is still
        refused by name;
      - an archive saved after a step loads exactly as today;
      - stepping at `accurate = 0` stays REBOUND's, byte for byte
        (VR3's 30 runs).
    - **The gate,** in check_checkpoint or gate_real, at fp64, fp128 and
      fp256, at both settings. It saves at that moment after:
      - an add;
      - a removal;
      - a merge that REBOUND's own collision search makes inside the
        step, saved by REBOUND's own snapshot at the top of the next
        iteration (`simulationarchive_auto_step`), which is how a user
        meets it.
    - It loads each save by every path (`cft_archive_load`, REBOUND's
      own load and a step, and REBOUND's load plus
      `cft_archive_finish_load`). It holds the resumed run to the
      uninterrupted one, bit for bit. It prints the physics ("a merge
      removed one: 3 particles became 2") and asserts it.
    - **Controls,** each failing by name:
      - the hooks' publish removed;
      - the mark not raised at an add;
      - the load's adoption at its own count removed;
      - the first step's count change skipped after such a load;
      - a planted archive whose own fields disagree.
    - The `accurate = 0` half touches REBOUND's aliasing at a load, so a
      verifier reads it closely.

**For R7's brief, from the verifiers since (in R7's files):**
- **Fix and gate the process-wide `view_valid`** (VR3, MEASURED, before
  R3).
  - A second ias15_cft simulation, created between two steps of a
    running one, truncates the running one.
  - The hooks must act only for the state that owns the engine.
  - The gate runs two simulations in one process and holds the first,
    bit for bit, to a run alone.
- **Every refusal sentence under REBOUND's 254 characters,** not only
  the table's rows. Five are still cut (R3's section). The artifact
  sentence drops the shim's own copy of the path.
- **`cft_archive_probe` reports a 512-byte `cft_identity` as cut,
  although it fits** (src/cft_archive.c:711-718, since 3861a7b).
  - VR1 MEASURED it with a stand-in identity of exactly 511 characters:
    `check_version` failed `cut=1` at every format, and 510 passed.
  - Real identities are 122 bytes, and at most about 277, so it cannot
    happen today.
  - Fold it into item 6's shared length check. This line said item 3
    until R7 caught it.
- **Python's `load()` could compare the loaded library's
  `cft_rebound_version()` with `__version__`, and warn.** `__version__`
  describes the tree, so a stale installed DLL goes unnoticed (VR1,
  READ).
- R1's two header comments (`cft_ias15.h:331-334` and
  `cft_archive.h:67-69`), and its two engine functions now unused.
- From R3: `case_sentences_fit()` holds any new row of the support
  table, and `cases_promote.c` links `cft_archive.o`.

**For Logan, later:** REBOUND's integrator_whfast.h:69 uses a bare
`restrict`, which no C++ compiler accepts. Reporting it upstream is an
outward step, so it waits on Logan's word.
- **A second upstream report, also at Logan's word:** REBOUND's reader
  copies a scalar field's stored size into the member unchecked
  (binarydata.c:761, `fread(pointer, field.size_data, 1, inf)`; READ by
  VR7 and the lead).
  - A file that stores a scalar field longer than its member overwrites
    the members after it, in REBOUND's own struct too.
  - VR7 reached a crash through this port's heap flag that way (defect
    C). R7 moves the flag out of reach, but only upstream can close the
    reader itself.

- **When:** after R1 and R3 have merged, from that main, because all
  three edit reb_integrator_cft.c and R7 freezes what they leave.
- **Cost:** BELIEVED about three days, which is R7a's estimate, and
  about a day more for item 15 with its add (the lead's guess).
- **Where it stands (2026-12-02, 05:20).**
  - Dispatched at 03:43 from `b4df656`.
  - Three items are committed on its branch:
    - `99270ec`, items 6 and 7;
    - `aa47723`, item 15 and the view's owner;
    - `383acd1`, R4's warning.
  - R7 states, in its ledger:
    - every field of today's archives keeps its bytes at all three
      formats;
    - an unbound archive written before 1.0 is refused by name at every
      load path above binary64;
    - Python resumes exactly at every format;
    - an edit, a merge and an add at `accurate = 1` keep every other
      body's wide state;
    - two simulations no longer touch each other's view;
    - `accurate = 0` is VR3's 30 of 30 runs byte-identical to b4df656.
  - The item 15 and owner controls were still running at 05:11.
  - **VR7's first look**, at those three commits, was dispatched at
    05:18 (brief `.ledger/brief-VR7.md`). R7 goes on with item 1 meanwhile.
  - **06:07, R7's ledger:**
    - items 1 to 4 and 11 to 14 are measured in a build of their own,
      not yet committed;
    - include/ holds every installed header;
    - three new legs, check_headers, check_exports and
      check_record_grammar, make 31 legs a tier;
    - the item 15 controls fail by name so far.
  - **06:27, R7's urgent:** a checkpoint saved between a body-count
    change and the next step is refused at load. It is decision 14.
    Logan ruled "Fix it in R7" by 06:34, and it is item 16.
  - **VR7's first look: NOT READY** (finished 06:34; report
    `.ledger/report-VR7-1.md`). It confirms, from its own builds:
    - today's archives keep every field's bytes;
    - every load path refuses a pre-1.0 unbound archive above
      binary64, and the damaged copies it made;
    - Python resumes at every format;
    - item 15 in the wide state, including every per-body slot of a
      new body;
    - VR3's run P at 512 of 512 steps;
    - `accurate = 0` with 0 of 250 lines differing a format;
    - the view's owner;
    - every control failing by name;
    - R4's warning;
    - R7's urgent, at 54 loads.
  - VR7's defects, each needing a hand-made or damaged file, all sent to
    R7 by 06:37 with a gate and a control each:
    - **A.** REBOUND's own load accepts alias blobs with the mark
      absent, and the resumed run differs.
    - **B.** An empty `cft_identity` is accepted by two paths and
      refused by the third.
    - **C.** An 8-byte `cft_archive_version` overwrites `own_buffers`
      through REBOUND's reader, and Python crashes. R7 takes the heap
      choice out of the archived struct and audits what each scalar can
      reach.
    - The adds' counts are printed but not asserted.
  - **D** was a question: does the add's change cover binary64? The
    lead ruled yes (item 15).
  - **R7's order from here:**
    - commit what is in flight;
    - then A, B, C and item 16, `accurate = 1` first;
    - then items 5, 8, 9 and the refusals.
  - VR7's second look covers all of it.
  - **07:16, R7's second urgent:** appended snapshots of an archive
    begun before the first step are refused by `cft_archive_load`. The
    lead ruled it into R7 by 07:18, under item 6. It lands after
    commits I (A, B, C and item 16) and J (the add at binary64).
  - **07:51: everything committed,** ff34c40 to a6f7b2f, with 32 legs a
    tier.
    - A, B, C and item 16 are in 7d8b1db.
    - The add at binary64 is in 45b26a0.
    - The snapshot-0 fix is in 0c4e97a.
    - The CHANGELOG lines are in a6f7b2f.
    - After 12:00, R7 runs check-light, then its full make check
      (before 17:30 or after 20:15), then the Python legs.
    - **A moved bytes:** a save before the first step now writes
      `cft_hiwater_n_elem` as 2^64-1, where b4df656 wrote 0. The lead
      rules on it once VR7 has measured who meets those bytes.
  - **VR7's second look started at 08:44,** at a6f7b2f (brief
    `.ledger/brief-VR7-2.md`). It reads only until 12:00 and measures
    from then on.
  - **A hole the lead READ at 08:44, then MEASURED and fixed by R7 at
    11:51:**
    - The four length checks multiplied a count by the width, with no
      bound and no overflow guard.
    - There was no crash: every copy meets the engine's capacity first.
    - But at accurate = 0 a wrapped count "restored exactly", and the
      first step refused by a misleading "Call cft_ias15_reserve()".
    - 2701e2d bounds every count at 3 x 1024 before any product, and
      adds gate_real's sequence 12 and two controls. 568a490 is its
      CHANGELOG line.
    - The largest legal archive (1024 bodies) still loads.
  - **12:03, G1 (MEASURED on the RTX 5060 Ti):** R7's new missing-artifact
    case in check-python requires the sentence of a libcft built without
    a GPU backend. So check-python fails on every HIP=1 build, with
    every value IDENTICAL. R7 fixes it in its file.
  - R7's full make check moves to after 20:15.
  - **c1bb1b0 (12:11)** fixes check-python's case. G1 re-runs it on
    both GPUs.
  - **VR7's second look: READY for every commit up to 568a490**
    (finished about 12:36; report `.ledger/report-VR7-2.md`).
    - It confirms:
      - the bounds, with the largest legal archive (1023 live bodies, a
        mark of 1024) and 1025 refused;
      - item 16, in 84 of 84 resumes, identical for 20 steps, and against
        REBOUND's own ias15 at binary64;
      - C's fix;
      - snapshot 0;
      - items 7 to 11.
    - **The lead's rulings on its three questions** (12:40):
      1. A load with no wide state reports CFT_ARCHIVE_PROMOTED, never
         EXACT. That covers snapshot 0, a stock ias15 snapshot and a
         stripped archive: they cannot be told apart, and each one's
         first step promotes. No new status value.
      2. The sentinel's moved bytes do not stand. A save writes 0 for no
         mark, so never-stepped saves are b4df656's bytes again, and
         finish_load reads a file's 2^64-1 as no mark, as every other
         path does.
      3. Fields of 9 bytes or more through REBOUND's own load are
         upstream's. R5 documents them, and the report stays on Logan's
         list.
    - **VR7's small defects 2 to 4,** and two gaps in the CHANGELOG, go
      to R7 as well.
    - VR7's third look covers c1bb1b0 and these.
  - **R7 finished (2026-12-03 00:08) at 470c8d6.** Its full make check
    there passes, read from the log by the lead: 32 legs, every one
    full; 1,751 ok; no FAIL outside a control; rc 0.
    - **R7's question:** the sentinel cannot live in memory only,
      because REBOUND's writer copies the member as it stands.
      1921984 therefore puts create() back to 0. It refuses high-water
      arrays beside no mark (absent, 0 or 2^64-1) on every path. A mark
      of 0 beside the arrays, which b4df656 dropped as dead weight, is
      now refused.
    - **The lead ruled (00:14) that it stands, on a condition:** every
      archive b4df656 writes with the arrays must load at 470c8d6 by
      every path. VR7's third look measures it, and a failure blocks.
      - No build writes the arrays beside a 0 (R7 and the lead, READ,
        since 7fbbd1f).
      - REBOUND's own load cannot tell a written 0 from a missing mark.
    - VR7's third look started at 00:14.
  - **VR7's third look: READY at 470c8d6** (01:22; report
    `.ledger/report-VR7-3.md`).
    - The condition holds, over 5,148 resumes of archives b4df656
      wrote. Rulings 1 and 2 hold.
    - The 71 accurate-1 resumes that differ are decision 12's rule
      taking over at the next count change (the lead's ruling).
  - **The merge (01:25):** 90a8a65 on round6-int-r7, with 470c8d6's
    tree, so R7's make check covers it. CI run 47066361027.
  - **R7's follow-ups** (sent 01:26), each its own commit with a gate
    and a control, then a full make check, a verifier and a merge of
    their own:
    - 18: withdrawn as first sent, because its premise was a misreading
      (R7's urgent, 01:31). Revised: a body-count change made between a
      load and the first step at `accurate = 1` is carried, or named
      honestly, as decision 16 settles it;
    - 19: a damaged b4df656 chain save (cft_n_elem 30 for 5 bodies)
      loads as a 10-to-5 gap save, and **resumes wrong on every path**
      at 470c8d6, where b4df656 refuses it (R7, MEASURED, 01:35).
      Nothing in the file tells it from a real gap save. **Ruled
      (01:40):** at `accurate = 0`, a gap save written before 1.0 above
      binary64 is refused by name, as b4df656 refused it. Gap saves 1.0
      writes, and those from before 1.0 at binary64, still resume.
      **main is held at b4df656 until this lands,** by the precedent of
      VR7's first look (A, B, C);
    - 20: CHANGELOG lines 32, 54 and 60;
    - 17: decision 15's library refusal, at Logan's word.
  - **Follow-ups 19, 18 (option 2) and 20 are in at afc5263**
    (2026-12-03 03:12):
    - **19, as ruled,** with gate_real sequence 14 and six controls.
      - The rule's cost (R7, MEASURED over VR7's 83 archives): six
        genuine b4df656 gap saves above binary64, which 470c8d6 resumed,
        are refused again.
      - VR7 checks what b4df656 itself does with them.
    - **The version field (ruled 03:18, as R7 built it):** create()
      leaves `cft_archive_version` 0, and a step or a promotion sets 1.
      - This is how REBOUND's own load tells a file without the field.
      - A save before the first step therefore writes 0. So does a 1.0
        save of a state loaded from before 1.0 and not stepped since.
      - R5 documents what 0 means.
    - **18, option 2:** at `accurate = 1`, a count change after a load is
      refused by name. Two silent adoptions were closed on the way.
    - **20:** the CHANGELOG's lines.
  - **CI for 90a8a65 is green.** Both job logs read: 32 legs listed, 32
    executed, 0 skipped. 90a8a65 will not land, because afc5263 gets a
    merge of its own (round6-int-r7b).
  - **R7's full make check at afc5263 started at about 03:20** in the
    night slot, since cft-debris released its 07:00 to 10:00 reserve.
    - It must end before G1's 5060 Ti run at 10:00.
    - VR7's fourth look runs beside it.
  - **VR7's fourth look: READY at afc5263** (04:09; report
    `.ledger/report-VR7-4.md`). There is no new regression against
    main, over 12,231 loads.
    - The seven snapshots item 19 refuses, b4df656 refuses too.
    - The 88 accurate-1 differences are decision 12's rule.
    - b4df656 ran a removal then an add after a load, at
      `accurate = 0`, off the run with no message. afc5263 fixes it.
    - Three non-blocking notes go to R7's next merge:
      - note 1 joins item 18's option 1;
      - item 21 is check_refusals' letter;
      - item 22 is the CHANGELOG on b4df656's silent pair.
  - **The merge (04:11):** 9609704 on round6-int-r7b, with afc5263's tree.
    It was pushed alone; its CI run is 47093600914. main fast-forwards
    to it when R7's make check passes, read from its log.
  - **CI 47093600914: green (05:35),** both job logs read: "check-quick:
    32 legs listed, 32 executed, 0 skipped" and PASS on each. One new
    Windows line, "make: python3: No such file or directory", comes from
    the Makefile's parse-time `$(shell $(PYTHON) ...)` for check_refusals'
    inputs. Not blocking; it is item 23 in R7's next merge.
  - **R7's full make check at afc5263: PASS** (03:18:29 to 07:38:09, rc 0,
    32 legs, no FAIL outside a control; read by the lead from its log,
    leg by leg against 470c8d6's run).
  - **LANDED 2026-12-03 08:32:31: main = origin/main = 9609704,** pushed
    alone; main's CI run is 47139801031. The integration worktree and
    both integration branches are deleted.
  - **R7's next merge:** item 17 (2b711d7, CHANGELOG 710a9d6) and item
    18's option 1 (ddc2698, CHANGELOG 7be9c5d) are done; R7's tip is
    7be9c5d. Then item 24 (a save after a removal and an add at
    accurate = 0, ruled 08:35 by R7's option 1), and items 21, 22 and
    23. Its full make check runs tonight from 18:00, after G1's B0607.
    VR7's fifth look starts on 7be9c5d now, and its second part, items
    21 to 24, runs beside that make check.
  - **VR7's fifth look, part 1 (09:12): READY at 7be9c5d** (items 17 and
    18's option 1; `.ledger/report-VR7-5a.md`). Items 21 to 23 are
    committed (R7's tip 2f2a067). **Item 24's field, ruled 09:15: 0 in
    every save** (cft_reread, from create()), since a field missing from
    an appending state damages the archive, and the cost then falls only
    on unreleased development builds. VR7's four notes become **item 25**
    (the walk once per load, files of 2 GiB or more on Windows refused by
    a named cause, the data-less sentence naming both causes) and **item
    26** (a refusal raised by adoption inside a hook, made defined). Part
    2 of the look covers items 21 to 26.
  - **R7 DONE at d787533 (11:01)**, its tip final: items 24 (3e9bcd7;
    cft_reread is a 4-byte scalar, 0 from create(), since a buffer crashes
    Python's load), 26 (be90dcf; it also holds the mark to the engine
    before the state moves) and 25 (25c4bc8: one walk per load, 2.2 s to
    1.4-1.5 s; files of 2 GiB or more on Windows refused with size and
    limit; the data-less sentence names both causes and the byte to cut
    at), each with its CHANGELOG commit, gate and controls. Its legs pass
    at the tip. Its full make check is armed for 18:00 (deferred_check.sh,
    started from Start-Process). VR7's part 2 started at 11:05 on
    d787533, so that a finding can be fixed before 18:00. Then: the merge
    round6-int-r7c (d787533's tree) for CI, and main when the make check
    passes.
  - **VR7's fifth look, part 2 (12:50): READY at d787533**
    (`.ledger/report-VR7-5b.md`; 4,497 loads against main, the only
    changes being refusals by name of real damage). Its six findings,
    none blocking, become **items 27** (four CHANGELOG lines corrected
    to what was measured), **28** (at accurate = 1, a declined adoption
    names its real cause, and cft_reread is marked at both settings, so
    a save carrying an uncarried change is refused by name) and **29**
    (cft_reread's own length on REBOUND's path, time-boxed). They are
    due by 17:45, before the make check. The early CI run is
    47189572558, on 540ab82 (round6-int-r7c, d787533's tree).
  - **R7 DONE at 2ce1492 (13:59)**: items 27 (207623e), 28 (6a7003f) and
    29 (4859e81), each with its CHANGELOG, gate and controls. Its legs pass
    at the tip, and its make check is re-armed for 18:00 (pid 6176). **The
    merge is 9b2938b on round6-int-r7d** (2ce1492's tree), and its CI run
    is 47202144665. VR7's part 3 on 2ce1492 started at 14:02. main moves
    to 9b2938b when VR7 says READY, CI is green, and the make check passes.
  - **LANDED 2026-12-03 21:19:54: main = origin/main = 9b2938b,** after the
    full make check at 2ce1492 passed (rc 0, 32 legs, no FAIL outside a
    control; leg by leg only gate_real grew, by sequences 15 to 20). Main's
    CI run is 47265778448. The integration refs r7c, r7d and g1 are
    deleted.
  - **R7's follow-up merge: items 30 to 33 DONE at 6c6ffc1** (branch
    r7-guard in ../cft-rebound-r7-guard; `.ledger/report-R7-guard-6c6ffc1.md`).
    - Item 30 is decision 17's guard: on Windows, a step after which
      REBOUND's automatic save could pass 2^31 - 1 bytes is refused by
      name. It cannot see REBOUND's first save of a call, which replaces an
      archive already past 2 GiB and says nothing (MEASURED). R7 found and
      fixed a defect in it (366dff4).
    - Items 31 (check_headers on HIP=1), 32 (cft_reread says the setting
      it was saved at) and 33 (the word after cft_archive_version).
    - **VR7's sixth look (20:05): READY at 6c6ffc1** (`.ledger/report-VR7-6.md`).
      The guard held 4,760 saves against its bound (largest 89.8%), and
      refused as designed at the real limit. The freed-simulation fix is
      confirmed. check_headers passes on a HIP=1 build. The sweep shows no
      change. One note, check_headers' -L shapes, becomes R7's item 34. It
      lands after G1, as round6-int-r7e, with its own CI and make check.
    - **Final guard tip 6662ced** (items 34 and 34b: check_headers' -L and
      -I matched exactly, relative paths refused, and driver forms read).
      **The merge is ebad1d5 on round6-int-r7e,** onto G1's f24442d, with no
      conflict. CI run 47257597848. Its make check is armed to start after
      G1's. **VR7 (20:22): READY for 6662ced and for ebad1d5**
      (`.ledger/report-VR7-7.md`).
    - **LANDED 2026-12-04 04:51:54: main = origin/main = ebad1d5,** after
      its full make check passed (rc 0, 32 legs; leg by leg only
      check_headers and gate_real grew, as expected). Main's CI run is
      47329019447. round6-int-r7e is deleted.

**R8 - the release candidate's commit** *(added 2026-12-08 after the v1.0
audit; `.ledger/brief-R8.md`)*.
- The version's suffix set to "", and the header's comment examples written
  as `<version>` (R1's item at the RC, above). python/cft_rebound.py:56's
  example too.
- tests/gate_real.c:3700: `setenv`/`unsetenv` declared on a POSIX C
  library under `-std=c99`. glibc hides them, gcc 13 warns, and GCC 14+
  makes it an error (BELIEVED for Linux). Nothing changes on Windows.
- The installed headers' artifact comments name `hip:N` beside the card
  (D5), comments only.
- The RC is R8's merge: VR8, CI, and the full make check on it, then
  G2's gate, R4, and G4 at it.
- **Batch 1 done** at 44694e9 (a57dd33, 64af392, 563a5c7, 44694e9):
  check-quick 33/33 on the desktop, read by the lead.
- **macOS (D7, R4), run by the lead on Logan's MacBook at 44694e9**
  (Logan 2026-12-08: "you can ssh and run the check yourself"): 22 legs
  passed and 11 failed. Four portability defects:
  - clang contracts FMA by default, so 9 binary64 legs differ from
    REBOUND in the last bit;
  - check_headers read only GNU ld's wording;
  - check_install used `make --eval`, which macOS's GNU make 3.81 lacks;
  - the BINDIR stamp lost a rebuild inside one second under make 3.81,
    which is user-facing.
  These became **batch 2** (`.ledger/brief-R8-mac.md`): 5111d4d M1
  `-ffp-contract=off` in CSTD, dfcd69b M2, ff3bbe5 M3, 96ee4f1 M4,
  3f090ee M5 the CHANGELOG.
- **macOS at 3f090ee** passed every leg but check_install's own
  same-second time-setting. **M6** (29df56b) waits for the next whole
  second.
- **The RC is 29df56b** (2026-12-08 22:14). CI at 3f090ee was green on
  both jobs. VR8 found no defect in 655702c..3f090ee and is READY pending
  M6. CI, the full make check and the final macOS check-quick run at
  29df56b overnight.
- **VR8 FINAL: READY for 655702c..29df56b** (`.ledger/report-VR8-final.md`).
  Its shoulds (M6's CHANGELOG line; README:255's check-python wording for
  a wheel that may contract) go to part 3.
- **macOS check-quick at 29df56b PASSES** (2026-12-08 22:15-23:28, one
  make): 33 legs listed, 33 executed, 0 skipped, rc 0. That is Apple
  clang 21, GNU make 3.81, arm64. **D7 is met at the RC.**
- **The full make check at 29df56b PASSES** (2026-12-08 22:15:04 to
  2026-12-09 01:46:36, from clean, rc 0, B0881). Read leg by leg against
  batch 3's: 33 legs, none failing, ok 2023 against 2016, the difference
  all check_headers' M2 self-test. **The RC meets the merge bar.**
- **LANDED 2026-12-09 09:20:56: main = origin/main = 29df56b,** a
  fast-forward from 655702c. Named to G2 for the 16:45 gate.

### The GPU path

**G1 - the GPU path for every entry point.** check-gpu holds the
standalone program and the drop-in on `hip:N` today, and nothing else.
- **DONE 2026-12-03 16:47 at 4123d5b** (`.ledger/report-G1-final.md`). All
  nine new legs pass on both GPUs. The RX 7600's full check-gpu fails only
  check_python, on R7's phrase, which c1bb1b0 fixes. The 5060 Ti's (A) has
  78 ok, 0 FAIL, and 3 legs NOT RUN by name. **Its merge is bd419cf on
  round6-int-g1,** on top of R7's 9b2938b, with the CHANGELOG conflict
  kept on both sides. CI run 47231257324. **VG1 started at 16:56.** It
  lands after R7, when VG1 says READY, CI is green, and a full make check
  on its tree passes. G2's gate costs about 24 h on the RX and about
  10.8 h on the 5060 Ti with no GPU_SKIP.
- **VG1's urgent (17:43), ruled as G1's item 8.** At the merge, R7's new
  gate_real re-runs itself in children through argv[0], and they pass
  around check-gpu's witness. On the RX they fail by strace; in WSL they
  would pass unwitnessed. The fix goes in check_gpu.py: the witness hands
  the real program its own path as argv[0]. G1 does it on a branch from
  bd419cf, then reruns the gate_real legs and check_checkpoint on the RX.
  **bd419cf does not land as it stands.** R7's 9b2938b is unaffected.
- **VG1 (18:02): 4123d5b READY on its own base; bd419cf NOT READY,** on
  item 8 alone (`.ledger/report-VG1.md`). VG1's four smaller notes become
  G1's items 9 to 11 (the Python rule, the driver rule and missing
  archives, and plants that really must land once), on the same fix
  branch. check_python joins tonight's RX rerun.
- **G1's fix DONE at f24442d (12-04 02:15)** (`.ledger/report-G1-fix.md`).
  On the RX 7600 at that tip, gate_real at all three formats (with 26, 23
  and 23 children held), check_checkpoint and check_python all PASS, and
  both stand-ins are caught with children present. Its make check passes,
  identical leg by leg to 2ce1492's. CI is green.
- **LANDED 2026-12-04 02:18:02: main = origin/main = f24442d** (VG1 READY,
  `.ledger/report-VG1-fix.md`). Main's CI run is 47305241272.
- **G1's item 12** (VG1's last gap, not blocking, before G2's gate): only
  a named list of child modes may open no device, and py_opens_none()
  matches the exact path. It comes as a small follow-up merge, validated by
  re-reading the night's RX records.
  **DONE at 3c3ba09, merged as 4f53e4d on round6-int-g1c** (onto the guard
  merge). VG1 READY for both (`.ledger/report-VG1-item12.md`). It lands
  after the guard, once its CI and make check pass. **LANDED 2026-12-04
  09:13:30: main = origin/main = 4f53e4d** (make check PASS, identical leg by
  leg to the guard's). Main's CI run is 47373525171.
- **Open, for G2:** a C child in one of the three listed modes that ran on
  the software backend while pointed at the device still passes as having
  opened none, because the evidence is identical. Closing it needs the
  program to report which backend it opened, if any.
- **Open, for R6 or G2:** `make -n` lists 12 compile commands right after
  a full build, because `make programs` rewrites programs/*.cfta after
  build/gravity_images.h is made from them (MEASURED by G1, Makefile since
  before bd419cf).
- **Where it stands (2026-12-02, 08:44): DISPATCHED,** with its brief in
  `.ledger/brief-G1.md`.
  - It is based on R7's tip a6f7b2f, not main, because it puts R7's
    checkpoint path and gate_real on the GPU. So it lands after R7.
  - Its full check-gpu runs are also the GPU check that R1, R3 and R7
    deferred to it.
  - The RX 7600 runs from tonight, and the 5060 Ti on 12-03 by day (the
    GPU windows above).
- **12:05: built with HIP=1 on both GPUs** (MEASURED).
  - The 5060 Ti came as well, today until 17:15. cft-fp256 released its
    daytime window at Logan's word.
  - **Both GPUs publish all four routes at this pin.** So P1's
    check_seams note is closed by the pin (cft-fp256's G2B), and G1
    changes nothing there.
  - **An archive's identity is the same on both backends.**
  - **REBOUND's Python module is built from the pin** on both hosts,
    without pip. It is not PyPI's wheel. check-rebound-match then
    compares nothing ("cannot compare"), which matters for R4's Linux
    suite and for G2.
  - **On the device:** check_version, check_record_grammar and
    gate_subprocess pass. Every process runs on the device, and every
    record and archive is the software backend's.
  - **check_python fails on any HIP=1 build** because of R7's case (see
    R7). The RX 7600's full run starts now regardless. check_python is
    re-run on both GPUs once R7's fix exists.
- **13:55: the 5060 Ti's day window cannot hold check-gpu in full with
  G1's legs.** G1 MEASURED them one at a time today: about 545 min,
  then check_wave and the seam script, against the window's 470.
  - **Ruled (A):** `GPU_SKIP=check_compare_run,check_python` on 12-03,
    once `--skip` prints each leg it leaves out by name. At b27f47c it
    prints nothing (READ).
  - **Why those two:** G1's nine new legs have run on that GPU only as
    `--legs ... --keep` measurements, never as the gate's run.
    check_compare_run ran as the gate's run there at this pin (entry
    59), and the RX 7600 runs it at this code tonight. check_python
    passed on the 5060 Ti today with c1bb1b0, as a measurement.
  - **The run is reported as "check-gpu less" those two,** never as
    full.
- **15:07: check_dropin_wide256 takes hours on a GPU** since R7's run
  P (the merge held to VR3's run at 512 of 512 steps, at binary256).
  - MEASURED: 587 s in software, against R3's 1 min 31 s before R7.
    On the 5060 Ti it had been in run P for over 46 min at 15:02.
  - BELIEVED: 3 to 3.5 h on the 5060 Ti, and 6 to 8 h on the RX 7600.
  - **The RX 7600 is extended to 12-03 24:00** (unbooked; cft-fp256
    told), so that its full run and the follow-ups end inside it.
  - **The 5060 Ti skips this leg too on 12-03.** The RX 7600 holds it
    in the gate's run. If today's smoke run is cut at 17:05, nothing
    holds it on NVIDIA until G2's gate.
- **The subprocess API on `hip:N`:** gate_subprocess's cases with
  `CFT_REBOUND_ARTIFACT` naming the device, held to the software
  backend's results, as a check-gpu leg.
- **Python on `hip:N`:** `make HIP=1 python-lib` on Linux, and
  check-python's cases on the device, held the same way, as a leg.
- **P1's open notes that touch a user:**
  - gate_real's self-contained mode refuses `hip:0` on its identity
    check;
  - check_seams fails on the routes the device does not publish.

  Fix each, or state it in the support table.
- **The drop-in's checkpoints on `hip:N`** (P0). check_archive,
  check_checkpoint and gate_real are in no check-gpu leg. Hold them on
  the device, or state it.
- **check_gpu.py's verdict reader** (lines 1223-1224) does not recognise
  "check_dropin --wide256: passed" from R3's new leg (R3 and VR3, READ).
  Teach it the line before G1's `--reach` survey, and add R1's
  check_version and R3's check_dropin_wide256 to check-gpu's legs, or
  say why not.

**G2 - the GPU release gate,** one script, run per release candidate.
- It books both GPUs, builds from bundles, runs `make HIP=1 check-gpu`
  in full and the seam script on each, and collects the logs and one
  summary. That is what entry 59 did by hand.
- Its waiters return before their bookings end. On 2026-11-21 a run
  outlived its booking by 45 minutes.
- **Its cost:** at the pin, 6 h 19 min on the 5060 Ti and 13 h 26 min
  on the RX 7600, check_compare_run alone 2 h 24 min and 5 h 01 min.
  The two run in parallel, overnight.
  - **With G1's nine legs it is longer.** The 5060 Ti's, from its legs
    timed one at a time on 12-02 (upper bounds, on a shared desktop),
    is about 545 min, then check_wave and the seam script (BELIEVED, as
    a sum). That is more than a day window. The RX 7600's is measured by
    G1's run of 12-02 to 12-03.
  - **The gate runs with no GPU_SKIP.** G1's subset on 12-03 (above) is
    G1's alone.
  - **check_dropin_wide256 alone takes hours on each GPU** since R7's
    run P (BELIEVED: 3 to 3.5 h on the 5060 Ti, 6 to 8 h on the RX
    7600; G1's runs measure it). Run P is a merge case, which opts out
    of --light by name, so it cannot simply be scaled. A GPU form for
    it would be a different gate, under CLAUDE.md's rule.
- Whether check-gpu needs a shorter release form is a question for this
  parcel, with CLAUDE.md's rule in mind: a gate whose meaning changes is
  not the same gate.
- **Or a wider one.** D1 (a) promises all three formats on `hip:N`, and
  eight of check-gpu's eleven legs are binary64 only in their quick
  forms (P0).
  - G2 names the full-form legs at binary128 and binary256 that the
    release gate adds, with their cost measured.
  - Otherwise the support table says how little holds the wide formats.
- **Decision 18 (Logan, 2026-12-08 07:2x, verbatim: "Yes, don't widen"):**
  the release gate is not widened for 1.0. The support table says exactly
  what hip:N holds at binary128 and binary256, and which legs hold it
  (G2's text, `scratchpad\g2\r5-text.md` section 3, re-checked by R5 in
  part 3 against the RC). The question put to Logan: "Ship 1.0 without
  widening the GPU gate, with the support table saying what it covers?"
  The cheapest widening, `check_dropin --wide` at binary128 (BELIEVED
  about 1.4 h on the 5060 Ti and 2.9 h on the RX), did not fit the RC's
  windows with a margin.
- **At the release candidate `29df56b`: PASS on both GPUs** (G2,
  MEASURED; its joint summary, 2026-12-11 00:20, read by the lead; entry
  60):
  - Both runs started 2026-12-09 15:56. Each tree was built from bundles
    at the commit, and its control FAILed as it must before the gate.
  - **RTX 5060 Ti** (WSL cft-gpu): check_gpu passed 20 of 20 legs, 88
    ok, 0 FAIL, in 789 min. It ended Thursday about 05:30.
  - **RX 7600** (nvidia-box): check_gpu passed 20 of 20 legs, 89 ok, 0
    FAIL, in 1,554 min. It ended Thursday about 18:30.
  - On each GPU, check_wave's GPU line gave 347 ok and 0 FAIL, and the
    seam script passed. Both ran tier generic, at the pin 96d99d8.
  - Every booking was released, and the RC worktree was removed.

**G3 - the wave kernel, release-grade.**
- **Where it stands (2026-12-04, about 06:3x): DISPATCHED** on 4f53e4d,
  with its brief in `.ledger/brief-G3.md`, using both GPUs while they are
  free (cft-fp256's proof ended at 06:12). It books its own windows, to
  22:00 today at the latest.
- **DONE at b8e8653 (12-04 14:5x)** (`.ledger/report-G3.md`). The ladder
  holds: at both rungs, every member is identical across the RX 7600, the
  RTX 5060 Ti and the host twin, and the port agrees on all 527 members of
  the smaller rung. Physics are clean. P2's notes are triaged: the
  test-test pairs note was wrong, since both programs stop at sample 0.
  check_wave now holds every refusal. The 5060 Ti rates are timed from the
  host. VG3 and its merge wait for Monday.
- **2026-12-07: VG3 found b8e8653 NOT READY** (`.ledger/report-VG3.md`).
  The refusals did not hold, and reading the port's read_problem found
  the same heap fault as wave's. G3b fixed both, as items 1-8 plus Q1
  and Q2 (`.ledger/brief-G3b.md`).
- **G3b DONE at 30a01ca (12-07 12:4x)** (`.ledger/report-G3b.md`):
  - wave and the port now read a problem file through one function;
  - every die() call is held by a case or listed unreachable with its
    reason;
  - the malformed-file table is 80 files: at the tip neither program
    crashes, and 79 give the same rc and sentence in both;
  - port and wave are bit-identical with b8e8653 on 47 and 24 runs;
  - check_wave full gives 290 ok.

  df72c75 is not to land: its check_wave died under make, and 20826cd
  fixed it. 30a01ca was pushed as round6-ci-g3 for CI. VG3's second
  look covers the twin today and the GPU line on the 5060 Ti on Tuesday
  morning, before 08:40. **G3 lands in one step, with batch 2.**
- **The ladder,** as ROADMAP's GPU half names it: 3 x 10^4 particles on
  the RX 7600 and 10^5 on the RTX 5060 Ti. Each rung's records are
  compared with the other's and with the CPU's. P2's rate rows ran those
  sizes, but held only two members a rung, and never compared the rungs
  with each other (entry 56).
- **P2's nine open notes,** triaged. The one a user meets: the port
  computes a ring wave's test-test pairs and the kernel does not, so two
  coincident test particles stop only the port. Match it, or state it.
- **The wave kernel's refusals and its problem format,** in the user
  documents.

**G4 - what the GPU path costs, for users.**
- The tables above, measured again at the release candidate, labelled,
  one run a row.
- Each run's count of host and device calls, so that "on the GPU" says
  how much.
- Where `hip:N` beats the software backend and where it does not, in the
  README's cost section.
- **Time every row inside WSL by the wall clock as well.** A row timed
  inside WSL, as the 5060 Ti's are in cft-gpu, records `date` at its
  start and end beside its own clock.
  - On 2026-12-01, cft-fp256's lead saw ps's elapsed time in cft-gpu run
    about 2.8 % behind `date`: 6,249 s against 6,428 s, from 18:00:10 to
    19:47:18 (READ, from cft-fp256; its cause is not investigated).
  - A monotonic clock inside that VM may therefore read short by about
    that much. That is more than the 2 % by which two runs of one n-body
    row differ (entry 45), so it would bias a comparison between hosts.
- **Measured at the release candidate `29df56b`** (G4, MEASURED, median
  of three runs a row; `.ledger/report-G4-final.md`; entry 60):
  - Every record matched its software twin.
  - **RTX 5060 Ti against RX 7600:** the 5060 Ti runs each row 1.60 to
    2.65 times faster. The VM's clock is rescaled by 1/0.94201 for this
    comparison.
  - **hip:0 against the software backend, on the 5060 Ti:** the 64-body
    ring wave takes 0.40 to 0.71 of the software backend's time.
    Two-body Kepler is 3.9 to 16.8 times slower.
  - **The RX 7600's host CPU ran hot and throttled** from round 1's
    fourth row (88-91 °C). So its hip:0 rows carry a heat note and the
    host's share, and three cool rows stand beside them.
  - **Host and device** (the RX 7600, counted under gdb): at the pin
    96d99d8 the clock's augmented add launches `k_aug` on the device at
    every step attempt. At round 5's pin it ran on the host.
    - So the README's kepler_rej figure is 79 host calls of 19,434, not
      84.
    - RING.md :313 and :509 said the sum stays on the host, and part 3
      corrected them.
    - One `cft_scaleb` call at setup reaches the device outside
      `calls=`.
    - The 5060 Ti's split is BELIEVED the same, since WSL cft-gpu has
      no gdb.
  - Every booking was released by 01:10 on 12-11.

**G5 - the fixed tier** *(only if D2 says so).*
- The pin moves to G3B's `ac5b7c1d` once its CI is green, as entry 59
  moved it.
- `hip:N` runs at binary128 and binary256 under `CFT_HIP_TIER=fixed`,
  held to the software backend's bits by check_records' full form, which
  has binary128 and binary256 records (tools/check_records.py).
  check-gpu runs only quick forms, so G5 gives it a full-form option or
  runs that leg under the witness itself. Entry 59's run under the fixed
  tier was the quick form, binary64 only, which never reaches the tier.
- What it costs, measured.
- It ships as an opt-in, documented, with the default unchanged.

## The release bar

At the release candidate, all of these, read from their logs:
- every parcel's verifier, and a verifier of the release documents,
  READY;
- the full `make check` on this desktop and on Linux;
- `make check-python` and its control on Windows and on Linux;
- G2's GPU release gate on both GPUs;
- CI green;
- macOS's check-quick, if D7 keeps macOS;
- the version the same in every place it is printed (R1's leg);
- the CHANGELOG and the release notes read by Logan.

Then `v1.0.0` is tagged on main and pushed, at Logan's word.

## Order

| when | what |
|---|---|
| first | Logan's decisions. P0. |
| then, side by side | R1, R2, R3, R7a, R5 on this desktop; G1 and G3 in booked GPU windows; R4's Linux suite once R3 lands |
| then | R7, once R1 and R3 have merged; R6, G4, and G5 if chosen |
| last | the release candidate: the bar above, G2's gate overnight, then the tag |

Round 5 took five days for four parcels, two of them on the GPUs. This
round has eleven besides P0:
- seven on the CPU, R7 among them;
- four on the GPUs, which other sessions also book. G5 is not in this
  round (D2 (a)). The lead
believes it needs two weeks or more. That is BELIEVED, not measured.

## Not in v1.0, and why

- **Binary128 and binary256 in the wave kernel.** They need a divide and
  a square root inside a kernel, and which shape cft-fp256 builds is
  Logan's decision 3, still open.
- **The MI300X:** AMD's time.
- **The card:** D5.
- **Other integrators:** WHFast is ranked first, in docs/INTEGRATORS.md.
- **The performance list of round 3:** the K vectors N3 wide, the
  program form's cost without a card, gravity's divide and square root,
  and residency. These are speed, not a release's correctness.
- **A pip package:** docs/PYTHON.md says why not.
- **More than one ias15_cft simulation stepping in one process**
  (decision 13: Logan, "Keep it documented").
  - The engine in src/ias15_cft.c is one global instance, and the shim
    refuses a second simulation by name while the first lives (R7,
    MEASURED; the source says so at its head).
  - Nothing is silently wrong once R7 fixes the process-wide
    `view_valid`.
  - Lifting it means either an engine per simulation or swapping wide
    states at every change of owner. Both are large changes in the file
    R7 is freezing (the lead's judgement).
- **MSYS2's UCRT64 on Windows.** setup-msys2 warns that MINGW64 is
  deprecated (CI, 2026-12-01). v1.0 keeps MINGW64 and frees REBOUND's
  buffers with `reb_free()` (R7). The move needs:
  - a download, at Logan's word;
  - libcft rebuilt;
  - a second CI toolchain while both are held.
- **A device run's child that falls back to software, detected by
  check_gpu** (VG1's residual; G2's proposal, ruled out of v1.0 on
  2026-12-07).
  - Today a child in one of the three listed modes passes with no device
    line. G2 READ that those modes only load and refuse archives and
    never open the engine (tests/gate_real.c:3365-3385, 3582-3600); VG2
    checks that reading.
  - The proposal: after the engine's two opens (src/ias15_cft.c:4675,
    :4957), print "ias15_cft: engine on software|<artifact>" to stderr
    under CFT_HIP_INFO, and check_gpu FAILs a device run's child that
    prints "engine on software".
  - Why not now: it changes src/ (frozen for 1.0) and the stderr that
    check_gpu compares against the software replay, and it needs a
    control of its own. The support table states the limit for 1.0.

## Risks

- **GPU windows are contended.** cft-fp256 and cft-debris book both
  GPUs, often overnight, and one release gate needs about 13 hours of
  the RX 7600.
- **cft-fp256 keeps moving.** A pin chosen for the release candidate has
  to stay chosen until the tag, or every gate runs again.
- **Users expect a GPU to be faster.** `hip:N` is slower than the
  software backend on small problems (entry 55), so the documents must
  say so before a user finds it.
- **The REBOUND pin and the Python wheel are not the same commit:**
  5.1.1 and six commits in C, against PyPI's 5.1.1. docs/PYTHON.md
  states it. The release notes must too.

## What the round found against this plan

Each item was measured unless it says otherwise. The release
candidate's record is docs/VALIDATION.md entry 60. Each parcel's briefs
and reports, the lead's file, and the release candidate's logs are in
the round's ledger, archive/round6-ledger.zip.

**The release bar at `29df56b`, item by item:**
- **Every parcel's verifier READY:** VR1, VR2, VR3, VR6, VR7, VR7c, VR8,
  VW (round6-warn, the warning of two checkpoint defects), VG1, VG2 and
  VG3. VR5 is READY for R5's parts 1 and 2, and for part 3 through
  `a81308c`, its documents.
  - VR5's looks at the commits that carry this file come after them.
    They are in the lead's ledger, and reach the archive when it is
    rebuilt after the tag.
  - R4's runs are the lead's, and G4's rows are G4's. VR5 checked the
    figures its reports name against the raw logs.
- **The full `make check`:** on this desktop, from clean, 2026-12-08
  22:15 to 12-09 01:46. On Linux in cft2204, 2026-12-11 00:21 to 05:14.
  Each ran 33 legs, rc 0, read leg by leg (under R4).
- **`make check-python` and its control, on Windows and on Linux:** in
  CI's two jobs at `29df56b`, run 48347871131. Each job passed, and the
  control printed "DIFFERS: 9 of 13 values" as it must.
- **G2's GPU release gate on both GPUs:** PASS (under G2).
- **CI green:** run 48347871131 on main at `29df56b`, both jobs, both
  logs read.
- **macOS's check-quick (D7):** 33 legs listed, 33 executed, 0 skipped
  (under R8).
- **The version the same everywhere it is printed:** check_version
  printed 1.0.0 in each suite, and on each GPU in G2's gate.
- **The CHANGELOG and the release notes read by Logan:** still to come
  at this writing. The tag waits on it.

**What the plan did not foresee:**
- **macOS found four portability defects at the first try** (under R8).
  - clang contracts `a*b + c` into an FMA whatever `-std` says, so
    Phase 0's "`-std=c99` pins `-ffp-contract=off`" was GCC's behaviour
    and not the standard's. Since `5111d4d` every compile carries
    `-ffp-contract=off`, REBOUND's sources included.
  - The other three: ld64's wording, `make --eval` (absent from GNU
    make 3.81), and the BINDIR stamp inside one second. Then a fifth,
    check_install's own same-second step (M6).
- **At the pin 96d99d8 the clock's augmented add runs on the device**
  and launches `k_aug` at every step attempt. Round 5's documents said
  the host, which was true at its pin (under G4).
- **The RX 7600's host ran hot all night and throttled,** so its rows
  carry a heat note. This shows the lead's spread rule, from CLAUDE.md's
  three runs spanning up to 8 %, cannot see a throttle that every repeat
  shares. Only the cool rows beside them can.
- **On Linux and macOS, gate_real's two real-limit cases print `n/a`,**
  where a long is 8 bytes.
  - The lead's tally first missed this: it counted lines beginning
    `  ok `, and gate_real's verdicts begin `  fp64   ok`.
  - Its correction then miscounted the `n/a` lines, matching a case's
    description as a verdict.
  - VR5 caught the first. R5's recount caught the second, which VR5's
    report had repeated. A tally must count each leg's own verdict
    form.
- **The full Linux check needed two tries.** Thursday's, taking about
  1.83 times the desktop's time a leg, was stopped by its own limit
  after 21 legs. Friday's ran whole in 4 h 53 min. Both shared the
  desktop, Thursday's more heavily, so neither is a timing (under R4).
- **Logan asked for a README pass, figures and a requirements audit
  before the tag** (12-11; the status at the top). Both ran as
  documents only, without hardware.
  - **R9** read the README as a stranger would.
    - It corrected binary256's finding to what entry 8 says, and added
      macOS's build lines.
    - It drew three figures from measured data in docs/figures/: what
      each format buys (entry 8); `hip:0` against the software backend
      on the RTX 5060 Ti (entry 60); and the wave kernel against its
      host twin, the GPUs' rates from entry 60 and the twin's from G3's
      run of 2026-12-04 on the shared desktop. The RX 7600's software
      rows were thermally limited, so it has no ratio to draw.
  - **AT2** audited v1.0 at `9a4474a` against this plan, D1-D21, the
    release bar, the first audit's checks and the release documents.
    Nothing blocked the tag. Four documentation fixes went into R9's
    commits:
    - the CHANGELOG's long-line thresholds were R3's 297 and 505, not
      VR3's measured 299 and 507;
    - the README named no C++ compiler, which `wave`'s host twin needs;
    - the wheel was not pinned at 5.1.1;
    - macOS had no build line.
- **The plan believed two weeks or more.** It was approved 2026-12-01;
  the release candidate landed 12-09, and its last gate ended 12-11.

**Left for after 1.0** (none is in the release bar):
- `CFT_HIP_PROG_CHUNK` in the documents' lists of environment variables.
- `hw/gpu/where.py`'s known limit (its rc 1).
- The comments at `hw/gpu/costs.py:22` and `tools/check_gpu.py:195`,
  which still say the augmented sum runs on the host.
- A re-baseline of the RTX 5060 Ti's rows once it moves.
- `make check-python` on a Mac, which needs REBOUND's wheel from pip.
- G5, the fixed tier (D2), and a wider GPU gate (D18).
- The README, at about 6,900 words, is past a ten-minute read.
  Shortening it is a restructure (R9).
- CLAUDE.md's tier table counts 24 to 26 legs; each tier now has 33.
- The figures' SVGs carry matplotlib's trailing spaces, which `git diff
  --check` flags.
- AT2's (none blocks the tag):
  - ROADMAP.md at the root, cited by the installed headers, still names
    a private path.
  - SPDX lines are missing on 15 documents, and on results/horizon's two
    scripts, which also carry scratchpad paths.
  - Two comments cite scratchpad files: tests/gate_subprocess.c:742 and
    tools/cases_view.c:204.
  - check_pins.sh holds the README's cft-fp256 row, not its REBOUND row.
  - The ledger's archive names a second host's private-range address,
    beside the RX host's that D21 named.
  - A version suffix for main's first code commit after the tag, so that
    main's builds do not print 1.0.0.
  - A tag in cft-fp256 to hold `96d99d8` against a history rewrite.
  - CI's `check_version --python-lib`, which check-python covers today.
