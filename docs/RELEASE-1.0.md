<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# cft-rebound 1.0.0: release notes

The first release: REBOUND's IAS15 with every floating-point operation
done by libcft at binary64, binary128 or binary256, bit for bit
REBOUND's own at binary64 and the same bits on every backend libcft
runs it on. The README says what it is and what holds each claim;
CHANGELOG.md lists every change; docs/VALIDATION.md entry 60 records
the release candidate's runs. These notes are what a user should know
before taking it up.

## What is released

- **Source only.** The tag `v1.0.0`, and no binaries: build it as the
  README's "Building" says. The release candidate is `29df56b`; the
  commits after it to the tag change documents (with the README's
  figures, their data and the script that draws them, in docs/figures/)
  and the ledger's archive only, so the tag builds what `29df56b`
  builds.
- **Two pinned upstreams,** cloned by `make third-party`, which refuses
  any other commit: REBOUND `bdfda4bd` (5.1.1 and six commits) and
  cft-fp256 `96d99d8` (libcft ABI 0.18).

## What holds it

- **On the CPU,** the software backend at all three formats. At the
  release candidate: the full `make check`, 33 legs, on Windows (MSYS2
  MINGW64) and on Linux (Ubuntu 22.04 under WSL2, gcc 11.4), once each;
  `make check-quick` on macOS (arm64, Apple clang 21, GNU make 3.81),
  once; and CI's `make check-quick` and Python recipes on Linux and
  Windows.
- **On a GPU,** `hip:N`, Linux only, WSL included: the GPU release gate
  passed on the RX 7600 and the RTX 5060 Ti, every process held to the
  software backend's bits. No other HIP device has run: that one built
  for its own `HIP_ARCH` works is BELIEVED, not measured. At binary128
  and binary256 it holds only what the README lists under its support
  table, in "`hip:N` at binary128 and binary256".
- **The wave kernel,** binary64 only, on the same two GPUs.

## Read this before you use it

- **Which REBOUND.** A C program builds against the pinned REBOUND,
  `bdfda4bd`, whose `rebound.h` is the PyPI 5.1.1 wheel's, line endings
  aside; nothing on the C path checks it. Python loads your
  interpreter's REBOUND wheel, 5.1.1 the one tested, not the pinned
  commit, and `make python-lib` checks its `rebound.h` before it links.
- **Python is not a pip package.** It is a shared library built with
  `make python-lib` against the REBOUND wheel of one interpreter, and a
  module, `python/cft_rebound.py`, loaded from the tree: no wheel and no
  sdist, because the library's ABI depends on that wheel, which no
  packaging tag can say (docs/PYTHON.md, "Why there is no
  pyproject.toml"). `make check-python`'s comparison with REBOUND's own
  ias15, 13 values bit for bit, holds where the wheel's REBOUND was
  compiled without floating-point contraction: REBOUND's
  `reb_check_fp_contract()` tells you. Python on macOS is not measured.
- **It is slow.** A step at binary64 costs about 3,000 to 4,000 times
  REBOUND's, on the project's desktop.
- **`hip:N` is slower than the software backend on small problems.**
  A run's time over its library calls was 152 to 280 µs on the RTX 5060
  Ti and 295 to 700 µs on the RX 7600 in every row measured, two bodies
  or 64, at each format and on both engines, and IAS15 makes many small
  calls. On two-body Kepler the RTX 5060 Ti took 3.9 to 16.8 times the
  software backend's time; on a 64-body ring wave, 0.40 to 0.71 of it.
  The wave kernel is the fast path, at binary64 (README, "What it
  costs").
- **The card is out.** The FP256 card of the project's earlier rounds,
  an FPGA card, is not part of 1.0: no gate of 1.0 ran on it.
- **libcft's ABI, 0.18, is outside the promise.** It is pinned by
  commit; 1.0 promises its own interfaces only (README, "What 1.0
  promises").
- **On Windows, MSYS2's MINGW64 toolchain, not UCRT64.** The library
  links `msvcrt.dll` and Python's REBOUND the UCRT: two heaps, which 1.0
  handles, and two environments, so set `CFT_REBOUND_ARTIFACT`, a
  `CFT_REBOUND_ROUTE_*` or `CFT_REBOUND_HIDE_FEATURES` before Python
  starts; one set through `os.environ` is not seen (docs/PYTHON.md, "The
  Windows rule"). UCRT64 is deferred to after 1.0.
- **One simulation per process.** While one ias15_cft simulation lives,
  another is refused by name at every step; the first step fixes the
  format and the size for the process, unless `cft_ias15_reserve(n)`
  came first; and only one custom integrator can be registered in a
  process (README, "One process, one engine").
- **On Windows, keep each archive under 2 GiB.** REBOUND's archive code
  addresses a file with a 4-byte `long` there. The loads refuse a file
  of 2 GiB or more, and a guard stops an automatic archive before it
  reaches the limit, but the guard cannot see a save you make yourself,
  a call that takes no step, or REBOUND's first save of a call when it
  is due before the call's first step. Start a
  new archive before 2 GiB, or run on Linux or in WSL
  (docs/CHECKPOINTS.md).
- **After `reb_simulation_set_integrator()` in mid-run, save to a new
  archive.** A save appended to the old one afterwards damages it, as
  it does for REBOUND's own integrators (docs/CHECKPOINTS.md).
- **`hip:N` runs cft-fp256's default tier,** generic at the pin, which
  its device line names; `CFT_HIP_TIER=fixed` is not gated.

## Where to read more

- README.md: what 1.0 supports and what holds it, what it costs, how to
  build, install and use it, and what it promises.
- CHANGELOG.md: every change, each with its commit and entry.
- docs/VALIDATION.md, entry 60: the release candidate's runs.
- docs/CHECKING.md, docs/PYTHON.md, docs/CHECKPOINTS.md,
  docs/PROGRAM.md, docs/RECORD.md and docs/RING.md, as the README lists
  them.
