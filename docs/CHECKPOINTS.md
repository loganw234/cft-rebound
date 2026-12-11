<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# Checkpoints: saving and resuming a run

How an ias15_cft run is saved and resumed through REBOUND's
Simulationarchive, what each way of loading it checks and trusts, and the
limits a user meets. Each rule is one of CHANGELOG.md's 1.0.0 lines,
which name the commit and what was measured; the commit is given here
beside each.

## Saving

REBOUND's own save writes the wide state whole, at every format:
`reb_simulation_save_to_file()`, its automatic snapshots
(`reb_simulation_save_to_file_interval()`, `_walltime()` and `_step()`,
and Python's `sim.save_to_file(path, interval=...)`), and the in-memory
save behind `reb_simulation_copy()` and Python's `sim.copy()`. The state
goes in as
`cft_`-prefixed fields of the archive, beside REBOUND's own binary64
particles, so a stock REBOUND reader still recovers the binary64 state.
Nothing need be called first: `cft_archive_bind()` is a no-op since 1.0,
kept so that a program written for an earlier build compiles (99270ec).

Every 1.0 save carries two fields of its own (99270ec, 3e9bcd7, 9f71d89,
6ea08a9):

| field | value | meaning |
|---|---|---|
| `cft_archive_version` | 1 | a wide state this build published |
| | 0 | a save before the first step, or of a state loaded from before 1.0 and not stepped since: no wide state yet |
| | absent | an archive written before 1.0, which loads |
| | above 1 | a later format: refused by name, `CFT_ARCHIVE_UNKNOWN_VERSION` |
| `cft_reread` | 0 | nothing pending |
| | 1 | saved at `accurate = 0` with a re-read pending: the next step re-reads every particle, the clock and both steps from binary64, as after a removal and an add |
| | 2 | saved at `accurate = 1` after a body-count change the state did not take, because the engine would not open, a setting was refused or another simulation held the engine: refused by name (below) |
| | 3 or more | refused as damage |

A snapshot saved before the first step, as REBOUND's interval and step
snapshots take snapshot 0, holds no wide state: it loads by every path,
and its first step promotes the binary64 particles, as the run's own
first step did. Every snapshot appended after it loads as any other
(0c4e97a).

## Three ways to load

| | how | what it is |
|---|---|---|
| path 1 | `cft_archive_load(file, snapshot, format, NULL, &status)` | the library's load: one call, a simulation back, and a status saying what was restored |
| path 2 | REBOUND's own: `reb_simulation_create_from_file()`, Python's `rebound.Simulation(file)`, `sim.copy()` | the state is taken into the engine at the first step |
| path 3 | REBOUND's own load, then `cft_archive_probe()` and `cft_archive_finish_load()` | the library's checks, applied to a simulation already loaded |

Each restores bit for bit what a 1.0 save holds: from C at every format
by all three (gate_real, check_checkpoint), and from Python by path 2,
saved, loaded, freed and stepped at every format with each resume
identical to the uninterrupted run (`make check-python`; 99270ec). A
snapshot is numbered from 0, and -1 is the last.

`cft_archive_load()` reports `CFT_ARCHIVE_EXACT` for a wide state
restored bit for bit, and `CFT_ARCHIVE_PROMOTED` for a load with no wide
state, whose first step promotes the binary64 particles (11fce16). The
state's `provenance` member says the same, and outlives the status.

### What paths 1 and 3 check, before REBOUND reads anything

- They walk every snapshot's records within the file's length before
  REBOUND builds its index of the file, so a damaged record is refused
  by name rather than crashed on (2b711d7). One walk a load: 1.4 to
  1.5 s on an archive of 2,001 snapshots (19.6 MB), against 0.34 to
  0.37 s for REBOUND's own load, which does not walk (MEASURED by R7,
  medians of 9; 25c4bc8).
- Every field's length is held to what it must be before anything is
  copied, and every count to three coordinates of 1,024 bodies before it
  multiplies a width (99270ec, 2701e2d). A field of the wrong length is
  named with both lengths: "its field integrator.ias15_cft.cft_reread is
  1 bytes, where it is 4" (4859e81).
- An archive whose fields disagree with one another is refused by name:
  a partial wide state, the high-water arrays beside no mark, or an
  empty `cft_identity` (0c4e97a, 7d8b1db, 1921984).
- A `cft_abi` other than the build's is said once, as a warning, and
  refreshed. A `constants_digest` other than the build's is refused at
  the first step: the coefficients were computed against other nodes
  (99270ec).

So **load a file you did not write by path 1**, or probe it with
`cft_archive_probe()` first.

### What REBOUND's own load trusts (path 2), Python's only load

- **A scalar field's stored length.** REBOUND's reader copies a scalar
  field's whole stored length into the state, unchecked
  (third_party/rebound/src/binarydata.c:761). What reaches this library
  is checked at the first step: every blob's length (99270ec), and the 4
  bytes after `cft_reread` and `cft_archive_version`, so either one
  longer than its 4 bytes with anything but 0 after them is refused by
  name (4859e81, 4f97f7a). A scalar of 1 to 3 bytes, or of 5 to 8 with 0
  after the fourth, is taken as REBOUND reads it. One of 9 bytes or
  more, in any field, writes past its member inside REBOUND's reader,
  before this library runs, and can kill the process. That is
  upstream's.
- **REBOUND's index of the file's snapshots**, built unchecked. An
  archive damaged by an integrator change can crash it (below).
- **A load with no wide state says "created here"** by path 2, where
  paths 1 and 3 say "promoted from binary64". Its first step promotes
  the particles either way.
- **An archive with no `cft_` field.** One written by REBOUND's own
  `ias15` loads by path 2 as REBOUND's own ias15 run. Paths 1 and 3
  promote it into ias15_cft at the format asked for. An ias15_cft
  archive stripped of every `cft_` field loads by path 2 at the default
  format, binary64, saying nothing (VR7, MEASURED).

## After an integrator change, save to a new archive

`reb_simulation_set_integrator()` in mid-run, to another integrator or
to the same one again, starts the integrator's state afresh. A save
appended to the old archive afterwards damages it. REBOUND's own append
writes a field that the archive's first snapshot has, and the
simulation it saves lacks, as a name with no data, and it does the same
for its own integrators (docs/history/ROUND6.md, decision 15; VR7,
MEASURED).

- Paths 1 and 3 refuse such an archive by name. The sentence names its
  first damaged snapshot and that snapshot's first field without data,
  gives both causes the file cannot tell apart (an integrator change, or
  an append by a build that does not know the field), and the byte where
  its whole snapshots end: "Snapshot 0 is whole and ends at byte N: a
  copy of the file cut there keeps it". A copy cut there loads
  (2b711d7, 25c4bc8).
- REBOUND's own load, and so Python's, crashes on such a file, or keeps
  only snapshot 0 (2b711d7). The writer cannot prevent this: while
  switched away, REBOUND writes only the active integrator's fields.

## On Windows, keep each archive under 2 GiB

On Windows a C `long` is 4 bytes, and REBOUND's archive code addresses a
file with a `long` and a 32-bit `stat()` (docs/history/ROUND6.md,
decision 17; MEASURED by R7 and the lead; 25c4bc8, 7747f0e):
- its index of an archive past 2 GiB stops one snapshot short, with
  only its "seems to be corrupted" warning, so its "last" snapshot is an
  earlier one;
- its next save replaces the whole archive with one snapshot, and says
  nothing. A 2.18 GB archive of 39 snapshots became a 56 MB file of one.

Paths 1 and 3 refuse a file of 2 GiB or more, with its size and the
limit: "on this platform this library and REBOUND's reader address a
file only up to 2 GiB - 1 (2147483647 bytes)". On 64-bit Linux and
macOS a `long` is 8 bytes, so neither the defect nor the refusal is
expected there: BELIEVED, from the code, and not measured on either (the
gates' real-limit cases print "n/a" where a `long` is 8 bytes, and did
on macOS, arm64, at `29df56b`: docs/VALIDATION.md entry 60).

**The guard.** Before each step the drop-in adds the automatic
archive's size, read in 64 bits, to a bound on everything REBOUND can
save before the next step, and refuses a step that could pass the limit
(7747f0e):

    ias15_cft: automatic archive <file> is <S> bytes, and the next saves add up
    to <M>, past 2147483647. It is stopped: save to a new archive, or run where
    a long is 64 bits.

The archive's schedules are then set to 0, so nothing more is saved to
it, and every snapshot in it loads by every path. A run is stopped at
most two bounds short of the limit for each schedule set: with 1,024
bodies at binary256 a bound is 9,366,896 bytes, so about 19 MB short
(MEASURED by round 6's verifier). Python's automatic archive is guarded
the same way. Where a `long` is 8 bytes the guard does nothing.

**What the guard cannot see** (MEASURED; 7747f0e):
- a save you make yourself, with `reb_simulation_save_to_file()` or
  `sim.save_to_file(path)`;
- a call that takes no step, whose heartbeat after its loop saves once;
- REBOUND's first save of an integrate or steps call, when it is due
  before the call's first step, because REBOUND makes it before any of
  this library's code runs: a changed schedule, a walltime schedule, a
  new simulation saving to an existing archive, or a resumed run whose
  next save is behind `t`. Below 2 GiB that save appends one snapshot,
  and the guard refuses at the step after it. Past 2 GiB it replaces the
  archive, and nothing says so.

So: start a new archive file before one reaches 2 GiB, never point an
automatic archive at a file over 2 GiB on Windows, or run on Linux or in
WSL.

## A body-count change and a checkpoint

`accurate` decides what a body-count change does (the README, "Scope").
Around a checkpoint (7d8b1db, 9f71d89, 9f3387b, ddc2698, 3e9bcd7,
6a7003f, 6ea08a9; docs/history/ROUND6.md, decisions 14 and 16):

- **A save between a body-count change and the next step resumes** at
  both settings, by every path, at every format. REBOUND's own snapshot
  after a step whose collision search merged two bodies is such a save.
  At `accurate = 1` the add and remove hooks publish the changed state;
  at `accurate = 0` a load takes the state at the count it was saved at,
  and the first step takes the change, as REBOUND's own resume does.
- **A count change made after a load, before the first step, is
  carried** at both settings, even when a removal and an add bring the
  count back. At `accurate = 1` the add or remove call first adopts the
  loaded state at the count its particles had at the load.
- **A removal and an add that leave the count where it was**, saved
  before the next step at `accurate = 0`, mark `cft_reread` 1, and the
  resume re-reads the particles as the run did.
- **Switching such a save to `accurate = 1`** before its first step is
  refused by every path: "the archive was saved at accurate = 0 with a
  re-read pending (cft_reread 1), and the state is now at accurate = 1:
  step once at accurate = 0 before switching, or load the snapshot
  before the change."
- **At `accurate = 1`, a change the hook could not carry**, because the
  engine would not open, a setting was refused or another simulation
  held the engine, is refused at the first step with what stopped it. A
  save made in between says `cft_reread` 2, and every path refuses it:
  "a save made after a count change that the state did not take".
- **A count change after loading a file its first step will refuse**,
  such as one whose constants digest is a bit off, raises nothing at
  the add or the removal: the call says nothing, the state stays as the
  load left it, and the first step refuses with the sentence the same
  file gives with no change (be90dcf).

## Archives written before 1.0

They load as they always did, with these exceptions, each refused by
name:
- a save above binary64 made without `cft_archive_bind()`: its wide
  fields are short, and before 1.0 REBOUND's own load ran on from a
  wrong state, crashed or hung (99270ec);
- a save between a body-count change and the next step, made at
  `accurate = 1`, or at `accurate = 0` above binary64, which such a
  build could not write in a form that can be trusted (9f71d89 and the
  others above).

A development build from before 1.0's two fields prints REBOUND's
"Unknown field found in binary file." when it loads a 1.0 file, and
damages a 1.0 archive it appends to. A 1.0 build appending to an older
archive does no damage (3e9bcd7).

The gates' test hooks, which must never be set, are listed in the
README, "What 1.0 promises".
