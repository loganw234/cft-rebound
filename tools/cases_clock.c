/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * A BODY-COUNT CHANGE AT state->accurate = 1, ABOVE binary64: the wide
 * clock and steps across it (ROADMAP.md, "What the next round starts
 * with", item 7; round 6's R3).
 *
 * At accurate = 1 a removal shifts the WIDE state
 * (ias15_engine_remove_body) and the binary64 view with it
 * (cft_ias15_will_remove_particle), so a removal asks for nothing to be
 * rebuilt from binary64. Until round 6 the step's count-change branch
 * invalidated the view regardless, and the guards after it rebuilt the
 * clock, the exact-time pair and both steps from REBOUND's binary64
 * r->t, r->dt and r->dt_last_done - and x and v from r->particles - at
 * every body-count change: every tail lost at every merge.
 *
 * Two cases, at the process's wide format: `check_dropin --wide` runs
 * them at binary128 after cases_wide(), and `check_dropin --wide256` at
 * binary256. NEITHER IS SCALED BY --light, which is what the
 * parentheses around reb_simulation_steps say (they suppress
 * tools/dropin_cases.h's macro): each runs to its event and past it, and
 * a tenth of the steps is a run in which the event never happens.
 *
 * 1. A REMOVAL THAT CHANGES NOTHING. A Kepler pair and a massless test
 *    particle far out, testparticle_type 0, so that the particle never
 *    pulls on the pair. Taking it out is a change of count and nothing
 *    else, so the pair must go on exactly as in the run that kept it:
 *    clock, exact-time pair, both steps, x and v, bit for bit, at every
 *    step after the removal.
 *
 * 2. A MERGE, which is what a user meets. There is no run without the
 *    merge to hold it to, but the clock has a reference of its own: the
 *    exact-time pair is t_hi + t_lo accumulated from the steps actually
 *    taken, by augmentedAddition (src/ias15_cft.c, after the step's
 *    update), so it is replayed here from the published dt_last with
 *    libcft's own operations and held at every step, before the merge
 *    and after it. And the step taken right after the merge must be the
 *    wide prediction made right before it, whole.
 *
 * Physics beside the bits: each case prints and asserts the count change
 * that happened, and checks that it had a tail to lose - a clock whose
 * low word is zero and a step binary64 can hold would make either case
 * pass with the truncation in place.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "dropin_cases.h"
#include "cft.h"

#define W_MAX 32                    /* the widest element, binary256 */

static cft_device *rdev;            /* this file's own libcft, software backend */

static int open_rdev(void){
    if (rdev) return 0;
    if (cft_open(NULL, 0, &rdev) != CFT_OK){
        printf("  FAIL cases_clock: cft_open(software): %s\n", cft_last_error());
        failures++;
        return 1;
    }
    return 0;
}

static size_t wsize(void){ return cft_format_size((cft_format)wide_format); }

static const char *hexw(const unsigned char *v, char *buf, size_t n){
    size_t len = 0;
    if (cft_to_hex_char(rdev, (cft_format)wide_format, v, buf, n, &len) != CFT_OK)
        snprintf(buf, n, "?");
    return buf;
}

/* Whether a wide value carries bits binary64 cannot hold: the round trip
 * through binary64 changes it. */
static int has_tail(const unsigned char *v){
    double d;
    unsigned char back[W_MAX];
    uint32_t fl = 0;
    if (cft_convert(rdev, (cft_format)wide_format, CFT_FP64, CFT_RNE, v, &d, 1, &fl) != CFT_OK) return -1;
    if (cft_convert(rdev, CFT_FP64, (cft_format)wide_format, CFT_RNE, &d, back, 1, &fl) != CFT_OK) return -1;
    return memcmp(back, v, wsize()) != 0;
}

static int nonzero(const unsigned char *v){
    for (size_t i = 0; i < wsize(); i++) if (v[i]) return 1;
    return 0;
}

/* One step's wide clock and steps, as bytes, from the published state. */
struct clk { unsigned char t[W_MAX], hi[W_MAX], lo[W_MAX], dt[W_MAX], dtl[W_MAX]; };
static const char *const clk_name[5] = { "t", "t_hi", "t_lo", "dt", "dt_last" };

static int take_clk(struct reb_simulation *r, struct clk *c){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    const size_t w = wsize();
    if (!st || st->clock_bytes != w || !st->t || !st->t_hi || !st->t_lo || !st->dt || !st->dt_last)
        return 1;
    memcpy(c->t, st->t, w);   memcpy(c->hi, st->t_hi, w); memcpy(c->lo, st->t_lo, w);
    memcpy(c->dt, st->dt, w); memcpy(c->dtl, st->dt_last, w);
    return 0;
}

static const unsigned char *clk_field(const struct clk *c, int k){
    const unsigned char *f[5] = { c->t, c->hi, c->lo, c->dt, c->dtl };
    return f[k];
}

/* The first field of a and b that differs, or -1. */
static int clk_differs(const struct clk *a, const struct clk *b){
    for (int k = 0; k < 5; k++)
        if (memcmp(clk_field(a, k), clk_field(b, k), wsize())) return k;
    return -1;
}

static void print_clk(const char *label, const struct clk *c){
    char h[5][160];
    printf("    %-15s t_hi %s\n"
           "                    t_lo %s\n"
           "                    dt   %s   dt_last %s\n",
           label, hexw(c->hi, h[0], sizeof h[0]), hexw(c->lo, h[1], sizeof h[1]),
           hexw(c->dt, h[2], sizeof h[2]), hexw(c->dtl, h[3], sizeof h[3]));
}

/* ------------------------------------------------------------------ */
/* 1. A removal that changes nothing                                   */
/* ------------------------------------------------------------------ */
/* Short, because a binary256 step is not cheap and a tail is all the
 * removal needs: the case fails, not passes, if the clock has none yet. */
#define RM_BEFORE 50
#define RM_AFTER  50

/* The pair's wide x and v, bodies 0 and 1: twelve elements, each in a
 * W_MAX slot zeroed first. The slots are compared whole, so at binary128
 * a slot's unwritten half must be the same zeros on both sides - left as
 * stack garbage it made this case fail with nothing wrong (measured, the
 * first run of this gate at binary128). */
static int take_pair(struct reb_simulation *r, unsigned char out[12][W_MAX]){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    const size_t w = wsize();
    memset(out, 0, 12 * W_MAX);
    if (!st || !st->x || !st->v || st->n_elem < 6) return 1;
    for (int i = 0; i < 6; i++){
        memcpy(out[i],     st->x + (size_t)i * w, w);
        memcpy(out[6 + i], st->v + (size_t)i * w, w);
    }
    return 0;
}

static struct reb_simulation *build_removal(void){
    struct body three[3];
    three[0] = kepler[0];
    three[1] = kepler[1];
    /* massless, a hundred times further out, and on its way round */
    three[2].m = 0.0;
    three[2].x = 0.0;  three[2].y = 100.0; three[2].z = 0.0;
    three[2].vx = -0.1; three[2].vy = 0.0; three[2].vz = 0.0;
    accurate = 1;
    struct reb_simulation *r = build(three, 3, 0.05, 1e-9, 1);
    accurate = 0;
    r->N_active = 2;               /* the pair; the third is a test particle */
    r->testparticle_type = 0;      /* and never pulls back */
    return r;
}

static void case_removal(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    printf("a removal at accurate = 1, %s: a Kepler pair's massless test particle\n"
           "taken out after %d steps, and %d more held against the run that kept it\n",
           fname, RM_BEFORE, RM_AFTER);
    struct clk *kc = calloc(RM_AFTER, sizeof *kc);
    unsigned char (*kx)[12][W_MAX] = calloc(RM_AFTER, sizeof *kx);
    unsigned char px[12][W_MAX];
    if (!kc || !kx){ printf("  FAIL out of memory\n"); failures++; free(kc); free(kx); return; }

    /* the run that keeps it. One simulation at a time: the engine is one
     * global instance, so the kept run's steps are stored, not kept alive. */
    struct reb_simulation *rb = build_removal();
    (reb_simulation_steps)(rb, RM_BEFORE);
    int bad_setup = 0;
    for (int s = 0; s < RM_AFTER && !bad_setup; s++){
        (reb_simulation_steps)(rb, 1);
        if (rb->status == REB_STATUS_GENERIC_ERROR || take_clk(rb, &kc[s]) || take_pair(rb, kx[s]))
            bad_setup = 1;
    }
    size_t kept_n = rb->N;
    reb_simulation_free(rb);

    /* the run that removes it */
    struct reb_simulation *ra = build_removal();
    (reb_simulation_steps)(ra, RM_BEFORE);
    struct clk at;
    if (ra->status == REB_STATUS_GENERIC_ERROR || take_clk(ra, &at)) bad_setup = 1;
    size_t n_before = ra->N;
    reb_simulation_remove_particle(ra, 2);
    size_t n_after = ra->N;
    if (bad_setup){
        printf("  FAIL %s removal: a run refused or published no wide clock\n", fname);
        failures++; reb_simulation_free(ra); free(kc); free(kx); return;
    }
    printf("    a removal took one: %zu particles became %zu (the kept run still has %zu)\n",
           n_before, n_after, kept_n);
    print_clk("at the removal", &at);
    int tail_lo = nonzero(at.lo), tail_dt = has_tail(at.dt);
    int ok = 1;
    if (n_before != 3 || n_after != 2 || kept_n != 3){
        printf("  FAIL %s removal: the counts are not 3 -> 2 against 3\n", fname);
        failures++; ok = 0;
    }
    if (!tail_lo || tail_dt != 1){
        printf("  FAIL %s removal: at the removal t_lo is %s and dt %s, so there is no tail\n"
               "       to lose and this case would pass with the truncation in place\n",
               fname, tail_lo ? "nonzero" : "ZERO",
               tail_dt == 1 ? "has a tail" : "is a binary64 value");
        failures++; ok = 0;
    }

    int differing = 0, first = -1, last = -1, first_field = -1;
    for (int s = 0; s < RM_AFTER; s++){
        struct clk c;
        (reb_simulation_steps)(ra, 1);
        if (ra->status == REB_STATUS_GENERIC_ERROR || take_clk(ra, &c) || take_pair(ra, px)){
            printf("  FAIL %s removal: the step %d after it refused or published nothing\n",
                   fname, s + 1);
            failures++; ok = 0; break;
        }
        int f = clk_differs(&c, &kc[s]);
        int fx = memcmp(px, kx[s], sizeof px) != 0;
        if (s == 0 && memcmp(c.dtl, at.dt, wsize())){
            /* the step taken first after the removal, against the wide
             * prediction published right before it - its own finding,
             * beside the comparison with the kept run */
            double d;
            unsigned char d64[W_MAX];
            uint32_t fl = 0;
            cft_convert(rdev, (cft_format)wide_format, CFT_FP64, CFT_RNE, at.dt, &d, 1, &fl);
            cft_convert(rdev, CFT_FP64, (cft_format)wide_format, CFT_RNE, &d, d64, 1, &fl);
            printf("  FAIL %s removal: the first step after it took %s the wide prediction\n"
                   "       made just before it\n", fname,
                   !memcmp(c.dtl, d64, wsize()) ? "the binary64 rounding of" : "something other than");
            failures++; ok = 0;
        }
        if (f >= 0 || fx){
            if (first < 0){ first = s; first_field = f; }
            last = s; differing++;
        }
        if (s < 3 || s == RM_AFTER - 1){
            char label[40];
            snprintf(label, sizeof label, "step %d after", s + 1);
            print_clk(label, &c);
            printf("                    %s\n", (f < 0 && !fx) ? "the kept run's, bit for bit"
                   : f >= 0 ? "DIFFERS from the kept run" : "DIFFERS from the kept run in x or v");
        }
    }
    reb_simulation_free(ra);
    free(kc); free(kx);
    if (differing){
        printf("  FAIL %s removal: the pair differs from the run that kept the particle at %d of\n"
               "       %d steps after the removal (first at step %d, in %s; last at step %d)\n",
               fname, differing, RM_AFTER, first + 1,
               first_field >= 0 ? clk_name[first_field] : "x or v", last + 1);
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s removal: the pair's clock, exact-time pair, both steps, x and v are\n"
               "       the kept run's, bit for bit, at %d of %d steps after it\n",
               fname, RM_AFTER, RM_AFTER);
}

/* ------------------------------------------------------------------ */
/* 2. A merge, with the exact-time pair replayed                       */
/* ------------------------------------------------------------------ */
#define MERGE_CAP  2000
#define MERGE_PAST 64

/* One step's clock arithmetic, as the engine does it after an accepted
 * step: t += dt_done, and the pair by augmentedAddition with the error
 * term summed into t_lo. */
static int replay_add(unsigned char *t, unsigned char *hi, unsigned char *lo,
                      const unsigned char *dtl){
    const cft_format F = (cft_format)wide_format;
    unsigned char r[W_MAX], e[W_MAX];
    uint32_t fl = 0;
    if (cft_run(rdev, CFT_ADD, F, CFT_RNE, t, NULL, dtl, t, 1, &fl, NULL) != CFT_OK) return 1;
    if (cft_augmented_add(rdev, F, hi, dtl, r, e, 1, &fl) != CFT_OK) return 1;
    if (cft_run(rdev, CFT_ADD, F, CFT_RNE, lo, NULL, e, lo, 1, &fl, NULL) != CFT_OK) return 1;
    memcpy(hi, r, wsize());
    return 0;
}

static void case_merge(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    const size_t w = wsize();
    printf("a merge at accurate = 1, %s (3 bodies, dt = 0.01, epsilon 1e-9): the\n"
           "exact-time pair replayed from the steps taken, at every step\n", fname);
    /* A star, and two bodies on the unit circle, the second 0.1 rad
     * behind and 5% faster, so it catches the first: the merge lands in
     * step 10 (MEASURED, both wide formats). cases_core.c's `meet` merges
     * at step 1291, which costs minutes a format at binary256 and buys
     * nothing here - what this case needs from the merge is a clock with
     * a tail to lose, and it fails, not passes, if there is none. */
    static const struct body catch_up[3] = {
        { 1.0,    0.0,                  0.0,                    0.0,
                  0.0,                  0.0,                    0.0 },
        { 1.0e-3, 1.0,                  0.0,                    0.0,
                  0.0,                  1.0,                    0.0 },
        { 1.0e-3, 0.99500416527802582, -0.099833416646828155,   0.0,
                  0.10482508748,        1.0447543735419271,     0.0 },
    };
    accurate = 1;
    struct reb_simulation *r = build(catch_up, 3, 0.01, 1e-9, 1);
    accurate = 0;
    r->collision = REB_COLLISION_DIRECT;
    r->collision_resolve = reb_collision_resolve_merge;
    for (size_t k = 0; k < r->N; k++) r->particles[k].r = 0.02;

    /* the engine starts the clock from r->t = 0: all three zero */
    unsigned char t[W_MAX], hi[W_MAX], lo[W_MAX];
    memset(t, 0, sizeof t); memset(hi, 0, sizeof hi); memset(lo, 0, sizeof lo);
    struct clk prev, cur;
    long k_merge = -1, step, past = 0;
    int bad_before = 0, bad_after = 0, ok = 1, carried = -1;
    size_t n_before = r->N, n_after = r->N;
    for (step = 1; step <= MERGE_CAP; step++){
        size_t n0 = r->N;
        (reb_simulation_steps)(r, 1);
        if (r->status == REB_STATUS_GENERIC_ERROR || take_clk(r, &cur) || replay_add(t, hi, lo, cur.dtl)){
            printf("  FAIL %s merge: step %ld refused or published no wide clock\n", fname, step);
            failures++; ok = 0; break;
        }
        int same = !memcmp(t, cur.t, w) && !memcmp(hi, cur.hi, w) && !memcmp(lo, cur.lo, w);
        if (k_merge < 0){
            if (!same) bad_before++;
            if (r->N < n0){
                k_merge = step; n_after = r->N;
                printf("    a merge removed one: %zu particles became %zu, in step %ld's collision search\n",
                       n0, r->N, step);
                print_clk("that step", &cur);
                if (!nonzero(cur.lo) || has_tail(cur.dt) != 1){
                    printf("  FAIL %s merge: at the merge t_lo is %s and dt %s, so there is no tail\n"
                           "       to lose and this case would pass with the truncation in place\n",
                           fname, nonzero(cur.lo) ? "nonzero" : "ZERO",
                           has_tail(cur.dt) == 1 ? "has a tail" : "is a binary64 value");
                    failures++; ok = 0;
                }
            }
        }else{
            past++;
            if (!same) bad_after++;
            if (past == 1){
                /* the step taken first after the merge, against the wide
                 * prediction published right before it */
                double d;
                unsigned char d64[W_MAX];
                uint32_t fl = 0;
                cft_convert(rdev, (cft_format)wide_format, CFT_FP64, CFT_RNE, prev.dt, &d, 1, &fl);
                cft_convert(rdev, CFT_FP64, (cft_format)wide_format, CFT_RNE, &d, d64, 1, &fl);
                carried = !memcmp(cur.dtl, prev.dt, w) ? 1 : !memcmp(cur.dtl, d64, w) ? 0 : 2;
            }
            if (past <= 3 || past == MERGE_PAST){
                char label[40];
                snprintf(label, sizeof label, "step %ld after", past);
                print_clk(label, &cur);
                printf("                    the exact-time pair and t %s\n",
                       same ? "are the replay's, bit for bit" : "DIFFER from the replay");
            }
            if (past == MERGE_PAST) break;
        }
        prev = cur;
    }
    reb_simulation_free(r);
    if (ok && k_merge < 0){
        printf("  FAIL %s merge: no merge in %d steps, so this case proves nothing\n", fname, MERGE_CAP);
        failures++; ok = 0;
    }
    if (ok && (n_before != 3 || n_after != 2)){
        printf("  FAIL %s merge: %zu particles became %zu, not 3 -> 2\n", fname, n_before, n_after);
        failures++; ok = 0;
    }
    if (ok && past < MERGE_PAST){
        printf("  FAIL %s merge: the run stopped %ld steps after the merge, short of %d\n",
               fname, past, MERGE_PAST);
        failures++; ok = 0;
    }
    if (bad_before){
        printf("  FAIL %s merge: the replay is not the engine's clock even BEFORE the merge, at\n"
               "       %d steps: this case's reference is wrong, not the guard\n", fname, bad_before);
        failures++; ok = 0;
    }
    if (bad_after){
        printf("  FAIL %s merge: the exact-time pair or t differs from its replay at %d of %ld\n"
               "       steps after the merge: the clock was rebuilt from binary64 there\n",
               fname, bad_after, past);
        failures++; ok = 0;
    }
    /* On its own, not behind the checks above: a truncated step and a
     * rebuilt clock are two findings, and a control should see both. */
    if (k_merge > 0 && past >= 1 && carried != 1){
        printf("  FAIL %s merge: the first step after it took %s the wide prediction made\n"
               "       just before it\n", fname,
               carried == 0 ? "the binary64 rounding of" : "something other than");
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s merge at step %ld: the exact-time pair and t are their replay at every\n"
               "       step, %ld before it and %ld after, and the first step after it took the\n"
               "       wide prediction whole\n", fname, k_merge, k_merge, past);
}

/* ------------------------------------------------------------------ */
void cases_clock(void){
    if (open_rdev()) return;
    case_removal();
    printf("\n");
    case_merge();
    printf("\n");
}
