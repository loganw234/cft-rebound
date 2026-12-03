/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The drop-in gate's scaffolding, declared once.
 *
 * tools/check_dropin.c was one file with every case in it, one main()
 * and one case_refusals(). Round 2 has five parcels and every one adds
 * cases, so that file was five agents editing three regions - the
 * collision P0 exists to remove (PARCELS.md).
 *
 * Now a topic is a file:
 *
 *     tools/dropin_common.c   this header's definitions
 *     tools/cases_core.c      the cases that were here first
 *     tools/cases_wide.c      the binary128 smoke tests
 *     tools/check_dropin.c    main(), the refusals, the coverage check
 *
 * ADDING A TOPIC. Write tools/cases_<topic>.c, include this header,
 * keep every case function `static`, and expose ONE entry point -
 * `void cases_<topic>(void);` - declared at the bottom of this file.
 * Add the object to CASES_OBJ in the Makefile and one call in main().
 * That is the whole of what you touch outside your own file.
 *
 * A case reports by printing and by incrementing `failures`. Nothing
 * returns a verdict: main() looks at `failures` at the end, so a case
 * that forgets to report a failure is a case that passes, and that is
 * what the negative controls in PARCELS.md are for.
 */
#ifndef DROPIN_CASES_H
#define DROPIN_CASES_H

#include <stddef.h>
#include "rebound.h"
#include "cft_ias15.h"

/* ---- what every case reports through ------------------------------ */
extern int verbose;         /* -v: print every value, not only the differing ones */
extern int failures;        /* the only verdict; main() reads it once at the end */

/* ---- the problems -------------------------------------------------- */
struct body { double m, x, y, z, vx, vy, vz; };

extern const struct body kepler[];        /* 2 bodies */
extern const struct body pythagorean[];   /* 3 */
extern const struct body five[];          /* 5, and the first 4 are a system too */

/* ---- the knobs build() applies ------------------------------------- *
 * File-scope rather than parameters because they are settings of the
 * RUN, applied to both sides, and threading five of them through every
 * case signature would make each case's own arguments hard to find.
 * Set, call, set back - the existing groups in cases_core.c show the
 * shape. Leave them as you found them. */
extern int    wide_format;    /* the cft side's format; --wide makes it CFT_FP128 */
extern double soften;         /* r->softening, on BOTH sides */
extern double min_dt;         /* IAS15's step floor, on both sides */
extern int    adaptive_mode;  /* IAS15's step criterion: 0 INDIVIDUAL,
                               * 1 GLOBAL, 2 PRS23, 3 AARSETH85 */
extern int    accurate;       /* state->accurate; diverges from REBOUND, so it is
                               * off for every equivalence case */

/* Both simulations from the same doubles, so the initial conditions
 * cannot be the source of a difference. use_cft picks the integrator. */
struct reb_simulation *build(const struct body *bs, size_t n, double dt,
                             double epsilon, int use_cft);

/* ---- comparison: bit patterns, never values ------------------------ */
int  bits_differ(double a, double b);
void show(const char *what, size_t i, double a, double b);
/* Every particle by nine values, plus t, dt and dt_last_done. Prints and
 * counts; returns nonzero if anything differed. */
int  compare(struct reb_simulation *ra, struct reb_simulation *rb, const char *label);

/* ---- refusals ------------------------------------------------------ *
 * `row` is the name of the row in cft_support_rows this case exercises.
 * It is not decoration: check_dropin.c walks the table afterwards and
 * fails on any drop-in row no case named, so a capability cannot be
 * added to the table without a test, or have its test quietly retired.
 * Pass the row name exactly as src/cft_supported.c spells it. */
int refused(const char *row, const char *what, void (*poison)(struct reb_simulation *));
int accepted(const char *row, const char *what, void (*prepare)(struct reb_simulation *));

/* ---- --light ------------------------------------------------------- *
 * Scales every step count, so a change gets a fast signal from every
 * topic rather than a thorough one from all of them. The full suite is
 * what says a run is right; this says whether it is obviously wrong.
 *
 * As a macro over reb_simulation_steps rather than an argument through
 * eighty call sites: every cases_*.c includes this header, and the
 * preprocessor does not expand a macro inside its own replacement, so
 * the wrapper can name the real function. */
extern int light;            /* --light: scale the step counts down */
long light_steps(long n);    /* n, or a tenth of it with a floor */
size_t light_ran(size_t n);  /* the same count, for a banner to print */
#define reb_simulation_steps(r, n) \
        reb_simulation_steps((r), light_steps((long)(n)))

/* ---- the topics ---------------------------------------------------- */
void cases_core(void);   /* tools/cases_core.c - the binary64 equivalence set */
void cases_wide(void);   /* tools/cases_wide.c - binary128, a smoke test */
void cases_forces(void); /* tools/cases_forces.c - r->additional_forces at every
                          * substage, and the timestep-modification hooks */
void cases_modes(void);  /* tools/cases_modes.c - adaptive_mode 0 and 1 */
void cases_seam(void);   /* tools/cases_seam.c - combinations no single parcel
                          * could have tested. These belong to no parcel and so
                          * belong to the integrator; docs/PARCEL-ROUNDS.md says
                          * why they are the ones that get skipped. */
void cases_pairs(void);  /* tools/cases_pairs.c - which pairs gravity computes:
                          * r->N_active, r->testparticle_type and
                          * r->gravity_ignore_terms */
void cases_corrector(void); /* tools/cases_corrector.c - which route the corrector's
                             * exit test took, through ias15_engine_route() */
void cases_gravity(void); /* tools/cases_gravity.c - gravity's two routes in the
                           * library half, and its tables rebuilt mid-run */
void cases_scalar(void);  /* tools/cases_scalar.c - the scalar route in the library
                           * half, and the calls its sites sent */
void cases_clock(void);   /* tools/cases_clock.c - a body-count change at accurate = 1
                           * above binary64: the wide clock and steps across it.
                           * Run by --wide and --wide256 only, unscaled by --light */
void cases_promote(void); /* tools/cases_promote.c - a stock REBOUND archive promoted
                           * and run: the corrector's pass cap, at every format */
void cases_view(void);    /* tools/cases_view.c - the binary64 view above binary64 at
                           * accurate = 1: its owner, and what a merge, an edit and an
                           * add keep (round 6, R7). Run by --wide and --wide256 only,
                           * unscaled by --light */
void cases_view_binary64(void); /* the same file's add at binary64, which by design is not
                           * REBOUND's own at accurate = 1 (the ruling on VR7's D) */

#endif /* DROPIN_CASES_H */
