<!-- SPDX-License-Identifier: GPL-3.0-or-later
     Copyright 2026 the cft-rebound contributors. -->

# History

What this repository planned and measured before 1.0, kept as it was
written. Nothing here describes 1.0: the README at the root and the
documents in docs/ do. docs/VALIDATION.md, the record of every run, stays
in docs/.

These files were moved here for 1.0, in round 6, unchanged but for
README-before-1.0.md, a copy of the old README with a note at its head;
ROUND6.md, which the round kept untracked at the root, was committed
here unchanged at its end.
Being unchanged, their own relative links still resolve from where each
file was, so from here a link to another file of the repository, such
as ROUND3.md's to `src/ias15_cft.c`, leads nowhere: read it from the
repository's root, or from docs/ for the files that were in docs/.
docs/VALIDATION.md, ROADMAP.md and comments in the code still cite them
at the paths they had, given in the second column.

`METHOD.md`, which the round plans and some comments in the code and
tools cite by section, is not in this repository and never was: it is
the parcel-round method's canonical file, in the standalone ParcelRound
repository, as `CASE-STUDY-4.md` is. PARCEL-ROUNDS.md, below, is the
method as this project worked it.

| file | was at | what it was |
|---|---|---|
| [PARCELS.md](PARCELS.md) | PARCELS.md | Round 2's plan (2026-09-11): from a correct port to one a stranger can use |
| [ROUND3.md](ROUND3.md) | ROUND3.md | Round 3's plan and outcome (2026-10-31 to 11-06): up to date with libcft as built for this port, and its four opt-in routes |
| [ROUND4.md](ROUND4.md) | ROUND4.md | Round 4's plan and outcome (2026-11-11 to 11-12): the Saturn ring's CPU half |
| [ROUND5.md](ROUND5.md) | ROUND5.md | Round 5's plan and outcome (2026-11-16 to 11-20): this tree on a GPU through `hip:N`, and the wave kernel |
| [ROUND6.md](ROUND6.md) | ROUND6.md (untracked there; committed here at 1.0) | Round 6's plan and outcome (2026-12-01 to 12-11): v1.0, the first release, with the GPU path in it |
| [PARCEL-ROUNDS.md](PARCEL-ROUNDS.md) | docs/PARCEL-ROUNDS.md | The parcel-round method as this project worked it; the standalone ParcelRound repository holds the canonical copy |
| [HARDWARE.md](HARDWARE.md) | docs/HARDWARE.md | IAS15 as a resident workload on the FP256 card: the design, its projections, and what the card measured. The card is not in 1.0 |
| [BITSTREAM.md](BITSTREAM.md) | docs/BITSTREAM.md | The f128 card image, with binary256 left out: how it was built, how it refuses, what it measured |
| [INTEGRATORS.md](INTEGRATORS.md) | docs/INTEGRATORS.md | Which of REBOUND's other integrators would port well, ranked, WHFast first. None is in 1.0 |
| [bench/](bench/report.html) | docs/bench/ | The bench sheet of 2026-09-14 (docs/VALIDATION.md entry 37): five figures from real integrations, card rows among them, and their CSVs |
| [README-before-1.0.md](README-before-1.0.md) | README.md | The README as it stood at `4f53e4d`, before 1.0's rewrite: the card, the suite tiers' story and "What was found" in full |

Part of this history, and kept where they are:
- **ROADMAP.md**, at the root: round 1's plan, "The work, in four
  parcels", and what each round found since. It is the integrator's file.
- **archive/round2-ledger.zip to round6-ledger.zip**: each round's ledger.
  docs/VALIDATION.md cites them at those paths, so they did not move.
  ROUND6.md's `.ledger/` is round6-ledger/ in the last, but for
  upstream-rebound-draft.md, Logan's unposted draft, which decision 21
  keeps out of it.
