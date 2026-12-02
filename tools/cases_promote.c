/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * A STOCK REBOUND ARCHIVE, PROMOTED AND RUN: the corrector's pass cap.
 *
 * cft_archive_load() of an archive REBOUND wrote with its own ias15 - no
 * cft_ fields - promotes the binary64 state into the format asked for
 * (src/cft_archive.c, promote()). Until round 6 promote() also set the
 * state's max_iter to 12 at every format, where a fresh state resolves
 * its format's own default at its first step (cft_ias15_default_max_iter):
 * a promoted binary256 run had its corrector cut at REBOUND's 12 passes,
 * where binary256 takes 10 to 20 (docs/VALIDATION.md).
 *
 * tests/gate_promote.c holds the promotion itself, value by value, but its
 * integrator is a stand-in that never runs IAS15. This runs the real one,
 * at the process's format - binary64 in check_dropin's main run, binary128
 * under --wide and binary256 under --wide256 - and asserts what the
 * corrector was allowed and what it did with it: the cap is the format's
 * own default, read from cft_ias15_default_max_iter() rather than written
 * here, and a corrector held to that cap never ran out of passes.
 *
 * Not scaled by --light: sixty steps of five bodies is not where a tier's
 * time goes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dropin_cases.h"
#include "cft_archive.h"

#ifdef _WIN32
#include <process.h>
#define PROMOTE_PID _getpid
#else
#include <unistd.h>
#define PROMOTE_PID getpid
#endif

#define STOCK_STEPS   12     /* REBOUND's own, so the series is not all zeros */
#define PROMOTED_STEPS 60

void cases_promote(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    char path[256];
    /* the pid, because two gate runs in one directory must not share a file */
    snprintf(path, sizeof path, "check_dropin_promote_%s_%d.bin", fname, (int)PROMOTE_PID());
    printf("a stock REBOUND archive promoted to %s and run (five bodies): the corrector's cap\n",
           fname);

    struct reb_simulation *s = build(five, 5, 0.5, 1e-9, 0);   /* REBOUND's own ias15 */
    (reb_simulation_steps)(s, STOCK_STEPS);
    remove(path);
    reb_simulation_save_to_file(s, path);
    reb_simulation_free(s);

    enum cft_archive_status st;
    struct reb_simulation *r = cft_archive_load(path, 0, wide_format, NULL, &st);
    remove(path);
    if (!r || st != CFT_ARCHIVE_PROMOTED){
        printf("  FAIL %s promote: the load said %s, not promoted\n", fname, cft_archive_status_str(st));
        failures++;
        if (r) reb_simulation_free(r);
        return;
    }
    struct cft_ias15_state *cs = cft_ias15_get_state(r);
    if (!cs || cs->provenance != CFT_PROV_PROMOTED || cs->format != wide_format){
        printf("  FAIL %s promote: the state is not a promoted %s one\n", fname, fname);
        failures++;
        reb_simulation_free(r);
        return;
    }
    const int cap_loaded = cs->max_iter;
    const unsigned long long mx0 = cs->iterations_max_exceeded;
    const double t0 = r->t;
    (reb_simulation_steps)(r, PROMOTED_STEPS);
    const int refused_step = (r->status == REB_STATUS_GENERIC_ERROR);
    const int cap = cs->max_iter;
    const int want = cft_ias15_default_max_iter(cs->format);
    const unsigned long long mx = cs->iterations_max_exceeded - mx0;
    const double t1 = r->t;
    reb_simulation_free(r);

    printf("    REBOUND's own ias15 for %d steps, saved; loaded %s at %s; then %d steps\n"
           "      from t = %.6g to t = %.6g. max_iter %d as loaded and %d after the first\n"
           "      step, against %s's own default of %d; the corrector ran out of passes %llu times\n",
           STOCK_STEPS, cft_archive_status_str(st), fname, PROMOTED_STEPS, t0, t1,
           cap_loaded, cap, fname, want, mx);
    int ok = 1;
    if (refused_step){
        printf("  FAIL %s promote: the promoted run refused its steps\n", fname);
        failures++; ok = 0;
    }
    if (cap != want){
        printf("  FAIL %s promote: the promoted run's corrector was capped at %d passes,\n"
               "       and a fresh %s run's at %d\n", fname, cap, fname, want);
        failures++; ok = 0;
    }
    if (mx){
        printf("  FAIL %s promote: the corrector ran out of passes %llu times in %d steps\n",
               fname, mx, PROMOTED_STEPS);
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s promote: the corrector's cap is %s's own %d, and it never ran out\n",
               fname, fname, want);
}
