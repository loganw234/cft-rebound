/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * THE BINARY64 VIEW, AND WHAT IT LETS THROUGH, above binary64 (round 6,
 * R7): the process-wide view's owner, and item 15 - a merge, an edit and
 * an add at accurate = 1 keep every other body's wide state.
 *
 * Run by `check_dropin --wide` (binary128) and `--wide256` (binary256),
 * after cases_clock(). NONE OF IT IS SCALED BY --light: every
 * reb_simulation_steps here is written (reb_simulation_steps), which
 * suppresses tools/dropin_cases.h's macro, because each case runs to its
 * event and holds a fixed length past it.
 *
 * WHAT IS OBSERVED, AND HOW. The shim promotes r->particles into the wide
 * state at the top of a step, so what it kept and what it promoted is
 * visible only inside the next step. observer() is an r->additional_forces
 * routine that writes nothing - the engine keeps every component a routine
 * leaves alone, so it changes no bit (src/ias15_engine.h, the force hook;
 * every run here carries it, armed or not, so that both sides of every
 * comparison are the same runs) - and, armed, copies the state's wide
 * vectors at its first call: the n = 0 call at the top of the first
 * attempt, after the guard and before the attempt reads anything. Once a
 * state is published st->x and the rest ARE the engine's buffers.
 *
 * 1. THE VIEW'S OWNER. A second ias15_cft simulation, built between two
 *    steps of a first, filled and a particle removed, and never stepped,
 *    must leave the first bit for bit the run it is alone: its wide x, v
 *    and clock at every step after. Until 1.0 the hooks wrote the
 *    process-wide view for any simulation, and the first lost its tails
 *    at its next step (VR3, MEASURED).
 * 2. A MERGE. Every component of every body outside the merge keeps its
 *    wide bits across it; the survivor's changed components are the
 *    promotion of REBOUND's binary64 merge; and the run is held, over 512
 *    steps, to VR3's run P - the survivor alone promoted, through the
 *    state, outside the shim's guard.
 * 3. AN EDIT of one component of one body moves that component alone.
 * 4. AN ADD past the high-water mark, and one below it after a removal:
 *    every existing body's x, v and polynomial, the clock and both steps,
 *    kept; the new body's x and v the promotion of what was added and
 *    every other slot of it zero - not the old top body's polynomial,
 *    which a removal leaves in the vacated slot (R7 MEASURED it there at
 *    b4df656, 90 of 90). Each run is held to a reference built through the
 *    state: a fresh simulation handed, as a loaded state, exactly the wide
 *    state the add should produce.
 *
 * Physics beside the bits: every case prints its event as a count, and
 * fails rather than passes when there is no tail to lose.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>

#include "dropin_cases.h"
#include "cft.h"
#include "cft_ias15_internal.h"

#define W_MAX 32
#define NB_MAX 8                 /* check_dropin reserves 8 bodies */

static cft_device *vdev;
static size_t W;

static double to64(const unsigned char *v){
    double d; uint32_t fl = 0;
    cft_convert(vdev, (cft_format)wide_format, CFT_FP64, CFT_RNE, v, &d, 1, &fl);
    return d;
}
static void promote(double d, unsigned char *out){
    uint32_t fl = 0;
    memset(out, 0, W_MAX);
    cft_convert(vdev, CFT_FP64, (cft_format)wide_format, CFT_RNE, &d, out, 1, &fl);
}
static int iszero(const unsigned char *v){ for (size_t i = 0; i < W; i++) if (v[i]) return 0; return 1; }
static int has_tail(const unsigned char *v){ unsigned char b[W_MAX]; promote(to64(v), b); return memcmp(b, v, W) != 0; }

/* ---- a snapshot of the wide state ---------------------------------- */
#define NF 4                     /* b, e, br, er: the polynomial a body carries */
struct snap {
    size_t n;
    unsigned char x[3*NB_MAX][W_MAX], v[3*NB_MAX][W_MAX];
    unsigned char poly[NF][7][3*NB_MAX][W_MAX];
    unsigned char csx[3*NB_MAX][W_MAX], csv[3*NB_MAX][W_MAX];
    unsigned char clk[5][W_MAX];      /* t, t_hi, t_lo, dt, dt_last */
};
static const char *const clk_name[5] = { "t", "t_hi", "t_lo", "dt", "dt_last" };

static void take(struct cft_ias15_state *st, size_t n, struct snap *s){
    memset(s, 0, sizeof *s);
    s->n = n;
    for (size_t k = 0; k < 3*n; k++){
        memcpy(s->x[k], st->x + k*W, W); memcpy(s->v[k], st->v + k*W, W);
        memcpy(s->csx[k], st->csx + k*W, W); memcpy(s->csv[k], st->csv + k*W, W);
        for (int m = 0; m < 7; m++){
            memcpy(s->poly[0][m][k], st->b[m] + k*W, W); memcpy(s->poly[1][m][k], st->e[m] + k*W, W);
            memcpy(s->poly[2][m][k], st->br[m] + k*W, W); memcpy(s->poly[3][m][k], st->er[m] + k*W, W);
        }
    }
    const unsigned char *c[5] = { st->t, st->t_hi, st->t_lo, st->dt, st->dt_last };
    for (int k = 0; k < 5; k++) memcpy(s->clk[k], c[k], W);
}

/* The do-nothing routine, armed for one first call. */
static int armed;
static struct snap obs;
static void observer(struct reb_simulation *r){
    if (!armed) return;
    armed = 0;
    take(cft_ias15_get_state(r), r->N, &obs);
}

/* Body i of `a` against body j of `b`: how many of its six x, v
 * components and of its 90 polynomial and carry components are the same
 * bits. */
static void body_cmp(const struct snap *a, size_t i, const struct snap *b, size_t j,
                     int *xv_same, int *poly_same){
    *xv_same = 0; *poly_same = 0;
    for (int d = 0; d < 3; d++){
        *xv_same += !memcmp(a->x[3*i+d], b->x[3*j+d], W);
        *xv_same += !memcmp(a->v[3*i+d], b->v[3*j+d], W);
        *poly_same += !memcmp(a->csx[3*i+d], b->csx[3*j+d], W);
        *poly_same += !memcmp(a->csv[3*i+d], b->csv[3*j+d], W);
        for (int f = 0; f < NF; f++) for (int m = 0; m < 7; m++)
            *poly_same += !memcmp(a->poly[f][m][3*i+d], b->poly[f][m][3*j+d], W);
    }
}
static int clock_same(const struct snap *a, const struct snap *b){
    for (int k = 0; k < 5; k++) if (memcmp(a->clk[k], b->clk[k], W)) return k;
    return -1;
}
/* The digest of what a step leaves: every wide x and v and the clock. */
static uint64_t step_digest(struct reb_simulation *r){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    uint64_t h = 1469598103934665603ULL;
    const unsigned char *parts[7] = { st->x, st->v, st->t, st->t_hi, st->t_lo, st->dt, st->dt_last };
    const size_t len[7] = { st->n_elem * W, st->n_elem * W, W, W, W, W, W };
    for (int p = 0; p < 7; p++) for (size_t k = 0; k < len[p]; k++){ h ^= parts[p][k]; h *= 1099511628211ULL; }
    return h;
}

static struct reb_simulation *make(const struct body *bs, size_t n, double dt){
    accurate = 1;
    struct reb_simulation *r = build(bs, n, dt, 1e-9, 1);
    accurate = 0;
    r->additional_forces = observer;
    return r;
}

/* ------------------------------------------------------------------ */
/* 1. The view's owner                                                  */
/* ------------------------------------------------------------------ */
#define OWNER_BEFORE 10
#define OWNER_AFTER  30
static void case_owner(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    uint64_t alone[OWNER_AFTER];
    int ok = 1;
    printf("the view's owner, %s: a second ias15_cft simulation built between two steps of\n"
           "a first, filled, a particle removed from it, never stepped\n", fname);
    struct reb_simulation *a = make(five, 4, 0.01);
    (reb_simulation_steps)(a, OWNER_BEFORE);
    for (int s = 0; s < OWNER_AFTER; s++){ (reb_simulation_steps)(a, 1); alone[s] = step_digest(a); }
    reb_simulation_free(a);

    a = make(five, 4, 0.01);
    (reb_simulation_steps)(a, OWNER_BEFORE);
    struct cft_ias15_state *sa = cft_ias15_get_state(a);
    int tail = !iszero(sa->t_lo) || has_tail(sa->x + 3 * W);
    accurate = 1;
    struct reb_simulation *b = build(pythagorean, 3, 0.01, 1e-9, 1);
    accurate = 0;
    reb_simulation_remove_particle(b, 1);
    printf("    the second: 3 particles added and one removed, %zu left, never stepped; the first has %zu\n",
           b->N, a->N);
    int differ = 0, first = -1;
    for (int s = 0; s < OWNER_AFTER; s++){
        (reb_simulation_steps)(a, 1);
        if (a->status == REB_STATUS_GENERIC_ERROR){ printf("  FAIL %s owner: the first refused\n", fname); ok = 0; break; }
        if (step_digest(a) != alone[s]){ differ++; if (first < 0) first = s + 1; }
    }
    reb_simulation_free(b);
    reb_simulation_free(a);
    if (!tail){
        printf("  FAIL %s owner: the first run has no tail to lose (t_lo zero, x a binary64 value),\n"
               "       so this case would pass with the defect in place\n", fname);
        failures++; ok = 0;
    }
    if (differ){
        printf("  FAIL %s owner: the first run differs from itself alone at %d of %d steps after the\n"
               "       second was built (first at step %d): its view was invalidated by another\n"
               "       simulation's add or removal\n", fname, differ, OWNER_AFTER, first);
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s owner: the first run's wide x, v and clock are its run alone, bit for bit,\n"
               "       at %d of %d steps after the second was built\n", fname, OWNER_AFTER, OWNER_AFTER);
}

/* ------------------------------------------------------------------ */
/* 2. A merge                                                           */
/* ------------------------------------------------------------------ */
#define MERGE_HOLD 512
/* VR3's system (scratchpad/vr3/src/mergecost.c): a star, two planets
 * that meet - the second 0.1 rad behind and 5% faster - and an outer
 * planet that takes no part. The merge lands in step 10. */
static const struct body meet4[4] = {
    { 1.0,    0.0,                  0.0,                    0.0, 0.0,           0.0,                0.0 },
    { 1.0e-3, 1.0,                  0.0,                    0.0, 0.0,           1.0,                0.0 },
    { 1.0e-3, 0.99500416527802582, -0.099833416646828155,   0.0, 0.10482508748, 1.0447543735419271, 0.0 },
    { 1.0e-3, 3.0,                  0.0,                    0.0, 0.0,           0.57735026918962573, 0.0 },
};
struct hold { unsigned char x[3*NB_MAX][W_MAX], v[3*NB_MAX][W_MAX], t[W_MAX]; };
static void take_hold(struct reb_simulation *r, struct hold *h){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    memset(h, 0, sizeof *h);
    for (size_t k = 0; k < 3 * r->N; k++){ memcpy(h->x[k], st->x + k*W, W); memcpy(h->v[k], st->v + k*W, W); }
    memcpy(h->t, st->t, W);
}

/* One run to the merge and MERGE_HOLD steps past it. P: right after the
 * merge the survivor's components REBOUND changed are promoted into the
 * wide state by hand and r->particles put back to the view, so the shim
 * sees nothing to promote (VR3's run P). Returns the merge's step. */
static long merge_run(int P, struct hold *out, struct snap *shifted, struct snap *seen,
                      double merged[6], size_t *n0_out, size_t *n1_out){
    struct reb_simulation *r = make(meet4, 4, 0.01);
    r->exact_finish_time = 1;
    r->collision = REB_COLLISION_DIRECT;
    r->collision_resolve = reb_collision_resolve_merge;
    for (int i = 0; i < 3; i++) r->particles[i].r = 0.02;
    long k_merge = -1;
    for (long s = 1; s <= 2000 && k_merge < 0; s++){
        size_t n0 = r->N;
        (reb_simulation_steps)(r, 1);
        if (r->status == REB_STATUS_GENERIC_ERROR) break;
        if (r->N < n0){
            k_merge = s; *n0_out = n0; *n1_out = r->N;
            struct cft_ias15_state *st = cft_ias15_get_state(r);
            /* The removal hook has shifted the wide state: the survivor
             * (body 1, REBOUND merges into the lower index) still holds its
             * wide pre-merge values, r->particles the merge. */
            take(st, r->N, shifted);
            struct reb_particle *p = &r->particles[1];
            double now[6] = { p->x, p->y, p->z, p->vx, p->vy, p->vz };
            memcpy(merged, now, sizeof now);
            if (P){
                /* VR3's run P, line for line: the survivor's six components
                 * promoted from REBOUND's merge into the wide state, and the
                 * shim handed back the view it holds, so its guard sees
                 * nothing changed. The two components the merge leaves
                 * alone here, z and vz, are exactly zero (a planar system),
                 * so this is also "the changed components alone". */
                double view[6];
                for (int d = 0; d < 6; d++) view[d] = to64((d < 3 ? st->x : st->v) + (3 + d % 3) * W);
                for (int d = 0; d < 6; d++){
                    unsigned char w[W_MAX]; promote(now[d], w);
                    memcpy((d < 3 ? st->x : st->v) + (3 + d % 3) * W, w, W);
                }
                p->x = view[0]; p->y = view[1]; p->z = view[2];
                p->vx = view[3]; p->vy = view[4]; p->vz = view[5];
            }
            armed = !P;
            for (long q = 0; q < MERGE_HOLD; q++){
                (reb_simulation_steps)(r, 1);
                if (r->status == REB_STATUS_GENERIC_ERROR){ k_merge = -2; break; }
                take_hold(r, &out[q]);
                if (q == 0 && !P) *seen = obs;
            }
        }
    }
    reb_simulation_free(r);
    return k_merge;
}

static void case_merge(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    printf("a merge at accurate = 1, %s, VR3's four bodies: what the step after it keeps, and\n"
           "%d steps held to VR3's run P (the survivor alone promoted, through the state)\n",
           fname, MERGE_HOLD);
    struct hold *a = calloc(MERGE_HOLD, sizeof *a), *p = calloc(MERGE_HOLD, sizeof *p);
    struct snap *sh = calloc(1, sizeof *sh), *seen = calloc(1, sizeof *seen), *shp = calloc(1, sizeof *shp);
    if (!a || !p || !sh || !seen || !shp){ printf("  FAIL out of memory\n"); failures++; return; }
    double merged[6], mp[6];
    size_t n0 = 0, n1 = 0, n0p = 0, n1p = 0;
    long ka = merge_run(0, a, sh, seen, merged, &n0, &n1);
    long kp = merge_run(1, p, shp, seen + 0, mp, &n0p, &n1p);
    int ok = 1;
    if (ka < 0 || kp < 0 || ka != kp){
        printf("  FAIL %s merge: no merge, a refusal, or the two runs merged at different steps (%ld, %ld)\n",
               fname, ka, kp);
        failures++; free(a); free(p); free(sh); free(seen); free(shp); return;
    }
    printf("    a merge removed one: %zu particles became %zu, in step %ld's collision search\n", n0, n1, ka);
    /* what the step after it kept: bodies 0 (the star) and 2 (the outer
     * planet, body 3 before the removal) took no part */
    int took_none_ok = 1, tails = 0;
    for (size_t i = 0; i < n1; i++){
        if (i == 1) continue;
        int xv, poly; body_cmp(seen, i, sh, i, &xv, &poly);
        for (int d = 0; d < 3; d++) tails += has_tail(sh->x[3*i+d]) + has_tail(sh->v[3*i+d]);
        printf("    body %zu (no part in the merge): %d of 6 x and v components and %d of 90 polynomial\n"
               "           and carry components keep their wide bits\n", i, xv, poly);
        if (xv != 6 || poly != 90) took_none_ok = 0;
    }
    int changed = 0, promoted = 0;
    for (int d = 0; d < 6; d++){
        const unsigned char *pre = d < 3 ? sh->x[3+d] : sh->v[3+d-3];
        const unsigned char *now = d < 3 ? seen->x[3+d] : seen->v[3+d-3];
        double view = to64(pre);
        if (memcmp(&view, &merged[d], sizeof view)){
            unsigned char w[W_MAX]; promote(merged[d], w);
            changed++; promoted += !memcmp(now, w, W);
        }else promoted += !memcmp(now, pre, W);     /* unchanged: kept wide */
    }
    printf("    the survivor: %d of 6 components changed by REBOUND's merge; %d of 6 are the promotion\n"
           "           of the merge where it changed and the wide value where it did not\n", changed, promoted);
    if (!tails){
        printf("  FAIL %s merge: the bodies outside the merge have no tail to lose\n", fname); failures++; ok = 0;
    }
    if (!took_none_ok){
        printf("  FAIL %s merge: a body that took no part lost wide bits at the step after the merge\n", fname);
        failures++; ok = 0;
    }
    if (changed < 2 || promoted != 6){
        printf("  FAIL %s merge: the survivor is not the promotion of REBOUND's merge (%d changed, %d right)\n",
               fname, changed, promoted);
        failures++; ok = 0;
    }
    int differ = 0, first = -1;
    for (int q = 0; q < MERGE_HOLD; q++)
        if (memcmp(&a[q], &p[q], sizeof a[q])){ differ++; if (first < 0) first = q + 1; }
    if (differ){
        printf("  FAIL %s merge: the run differs from VR3's run P at %d of %d steps after the merge\n"
               "       (first at step %d)\n", fname, differ, MERGE_HOLD, first);
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s merge: every body outside it keeps its wide bits, the survivor is the promotion\n"
               "       of REBOUND's merge, and the run is VR3's run P at %d of %d steps after it\n",
               fname, MERGE_HOLD, MERGE_HOLD);
    free(a); free(p); free(sh); free(seen); free(shp);
}

/* ------------------------------------------------------------------ */
/* 3. An edit of one component                                          */
/* ------------------------------------------------------------------ */
static void case_edit(void){
    const char *fname = cft_format_name((cft_format)wide_format);
    printf("an edit between steps, %s: r->particles[2].x and r->particles[3].vy written, nothing else\n",
           fname);
    struct reb_simulation *r = make(five, 4, 0.01);
    (reb_simulation_steps)(r, 30);
    struct snap *before = calloc(1, sizeof *before);
    if (!before){ printf("  FAIL out of memory\n"); failures++; reb_simulation_free(r); return; }
    take(cft_ias15_get_state(r), r->N, before);
    const double wx = r->particles[2].x * (1.0 + 1e-12), wv = r->particles[3].vy * (1.0 - 1e-12);
    r->particles[2].x = wx;
    r->particles[3].vy = wv;
    armed = 1;
    (reb_simulation_steps)(r, 1);
    int ok = r->status != REB_STATUS_GENERIC_ERROR, kept = 0, tails = 0, total = 0;
    unsigned char w[W_MAX];
    for (size_t i = 0; i < 4; i++)
        for (int d = 0; d < 6; d++){
            const unsigned char *now = d < 3 ? obs.x[3*i+d] : obs.v[3*i+d-3];
            const unsigned char *pre = d < 3 ? before->x[3*i+d] : before->v[3*i+d-3];
            if ((i == 2 && d == 0) || (i == 3 && d == 4)) continue;
            total++; kept += !memcmp(now, pre, W); tails += has_tail(pre);
        }
    promote(wx, w); int ex = !memcmp(obs.x[6], w, W);
    promote(wv, w); int ev = !memcmp(obs.v[3*3+1], w, W);
    int ck = clock_same(&obs, before);
    printf("    the two written components %s the promotion of what was written; %d of the other %d\n"
           "           x and v components keep their wide bits (%d of them have a tail to lose); the clock %s\n",
           ex && ev ? "are" : "are NOT", kept, total, tails, ck < 0 ? "kept" : clk_name[ck]);
    if (!tails){ printf("  FAIL %s edit: nothing had a tail to lose\n", fname); failures++; ok = 0; }
    if (!ex || !ev || kept != total || ck >= 0){
        printf("  FAIL %s edit: an edit of one component moved %d other components%s%s\n", fname,
               total - kept, (!ex || !ev) ? ", and a written one is not its promotion" : "",
               ck >= 0 ? ", and the clock" : "");
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s edit: each written component alone is promoted, and the %d other x and v\n"
               "       components of the four bodies keep their wide bits\n", fname, total);
    free(before);
    reb_simulation_free(r);
}

/* ------------------------------------------------------------------ */
/* 4. An add                                                            */
/* ------------------------------------------------------------------ */
#define ADD_BEFORE 30
#define ADD_HOLD   64

/* Every one of the state's 50 blobs, n bodies' worth, and the clock: what
 * a reference simulation is handed as a loaded state. */
struct full { size_t n; unsigned char *blob[64]; unsigned char clk[5][W_MAX]; double t, dt, dtl; };
static int take_full(struct reb_simulation *r, struct full *f){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    f->n = r->N;
    for (int i = 0; i < CFT_N_BLOBS; i++){
        f->blob[i] = malloc(3 * r->N * W);
        if (!f->blob[i]) return 1;
        memcpy(f->blob[i], *cft_archive_state_blob(st, i), 3 * r->N * W);
    }
    const unsigned char *c[5] = { st->t, st->t_hi, st->t_lo, st->dt, st->dt_last };
    for (int k = 0; k < 5; k++) memcpy(f->clk[k], c[k], W);
    f->t = r->t; f->dt = r->dt; f->dtl = r->dt_last_done;
    return 0;
}
static void free_full(struct full *f){ for (int i = 0; i < CFT_N_BLOBS; i++) free(f->blob[i]); }

/* THE REFERENCE, BUILT THROUGH THE STATE. A fresh simulation of the
 * bodies `order` names (indices into f, or -1 for the new body), handed
 * as a loaded state exactly what the add should leave: each existing
 * body's 50 blobs as they were, the new body's zero, its x and v the
 * promotion of what was added, and the wide clock and steps. Its first
 * step adopts that state the way a checkpoint's is adopted (gated exact
 * by gate_real and tools/check_checkpoint.py). */
static struct reb_simulation *reference(const struct full *f, const int *order, size_t n,
                                        const struct body *bs, double dt){
    struct reb_simulation *r = make(bs, n, dt);
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    const size_t row = 3 * W;
    for (int i = 0; i < CFT_N_BLOBS; i++){
        unsigned char **b = cft_archive_state_blob(st, i);
        *b = cft_ias15_own_alloc(n, row);   /* this program's, not REBOUND's loader's */
        for (size_t k = 0; k < n; k++)
            if (order[k] >= 0) memcpy(*b + k * row, f->blob[i] + (size_t)order[k] * row, row);
    }
    for (size_t k = 0; k < n; k++) if (order[k] < 0){
        const double xs[3] = { bs[k].x, bs[k].y, bs[k].z }, vs[3] = { bs[k].vx, bs[k].vy, bs[k].vz };
        for (int d = 0; d < 3; d++){
            unsigned char w[W_MAX];
            promote(xs[d], w); memcpy(st->x + (3*k + d) * W, w, W);
            promote(vs[d], w); memcpy(st->v + (3*k + d) * W, w, W);
        }
    }
    unsigned char **c[5] = { &st->t, &st->t_hi, &st->t_lo, &st->dt, &st->dt_last };
    for (int k = 0; k < 5; k++){ *c[k] = cft_ias15_own_alloc(1, W); memcpy(*c[k], f->clk[k], W); }
    st->n_elem = 3 * n;
    st->clock_bytes = W;
    cft_ias15_set_lengths(st);
    r->t = f->t; r->dt = f->dt; r->dt_last_done = f->dtl;
    return r;
}

/* the binary64 bodies of a simulation, for the reference */
static void bodies_of(struct reb_simulation *r, struct body *out){
    for (size_t i = 0; i < r->N; i++){
        const struct reb_particle *p = &r->particles[i];
        out[i].m = p->m; out[i].x = p->x; out[i].y = p->y; out[i].z = p->z;
        out[i].vx = p->vx; out[i].vy = p->vy; out[i].vz = p->vz;
    }
}

static void case_add(int below){
    const char *fname = cft_format_name((cft_format)wide_format);
    /* the new body: a light planet beyond the others */
    const struct body nb = { 1.0e-6, -2.0, 0.0, 0.0, 0.0, -0.70710678118654757, 0.0 };
    printf("an add at accurate = 1, %s, %s\n", fname,
           below ? "after a removal, below the high-water mark: the new body takes the vacated slot"
                 : "past the high-water mark");
    const struct body *start = below ? pythagorean : kepler;
    const size_t n_start = below ? 3 : 2;
    struct reb_simulation *r = make(start, n_start, below ? 0.001 : 0.01);
    if (below) for (size_t i = 0; i < 3; i++) r->particles[i].m *= 1e-2;   /* gentler */
    (reb_simulation_steps)(r, ADD_BEFORE);
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    struct snap *before = calloc(1, sizeof *before);
    struct full f; memset(&f, 0, sizeof f);
    struct hold *ha = calloc(ADD_HOLD, sizeof *ha), *hr = calloc(ADD_HOLD, sizeof *hr);
    if (!before || !ha || !hr || take_full(r, &f)){
        printf("  FAIL out of memory\n"); failures++; return;
    }
    take(st, r->N, before);
    int ok = 1;
    size_t n0 = r->N, n_mid = r->N;
    int order[NB_MAX];
    struct body ref_bodies[NB_MAX];
    if (below){
        reb_simulation_remove_particle(r, 1);
        n_mid = r->N;
    }
    bodies_of(r, ref_bodies);
    struct reb_particle p = {0};
    p.m = nb.m; p.x = nb.x; p.y = nb.y; p.z = nb.z; p.vx = nb.vx; p.vy = nb.vy; p.vz = nb.vz;
    reb_simulation_add(r, p);
    ref_bodies[r->N - 1] = nb;
    if (below) printf("    a removal and an add: %zu particles became %zu and then %zu\n", n0, n_mid, r->N);
    else       printf("    an add: %zu particles became %zu, past the mark of %zu\n", n0, r->N, n0);
    /* The physics the case is named for, asserted as the merge's is
     * (round 6, VR7): a removal took one and the add gave one back. */
    if ((below && (n_mid != n0 - 1 || r->N != n0)) || (!below && r->N != n0 + 1)){
        printf("  FAIL %s add: the counts are %zu, %zu and %zu, not the %s the case is named for\n",
               fname, n0, n_mid, r->N, below ? "one removed and one added" : "one added");
        failures++; return;
    }
    for (size_t k = 0; k < r->N; k++) order[k] = (k == r->N - 1) ? -1 : (int)(below && k >= 1 ? k + 1 : k);

    armed = 1;
    (reb_simulation_steps)(r, 1);
    if (r->status == REB_STATUS_GENERIC_ERROR){ printf("  FAIL %s add: refused\n", fname); failures++; return; }
    /* the existing bodies, the clock, the new body */
    int all_kept = 1, tails = 0;
    for (size_t k = 0; k + 1 < r->N; k++){
        int xv, poly; body_cmp(&obs, k, before, (size_t)order[k], &xv, &poly);
        for (int d = 0; d < 3; d++) tails += has_tail(before->x[3*order[k]+d]);
        printf("    existing body %zu (was %d): %d of 6 x and v and %d of 90 polynomial and carry\n"
               "           components keep their wide bits\n", k, order[k], xv, poly);
        if (xv != 6 || poly != 90) all_kept = 0;
    }
    int ck = clock_same(&obs, before);
    int lo_tail = !iszero(before->clk[2]);
    const size_t q = r->N - 1;
    int prom = 0, zero = 0, stale = 0;
    const double nx[6] = { nb.x, nb.y, nb.z, nb.vx, nb.vy, nb.vz };
    for (int d = 0; d < 6; d++){
        unsigned char w[W_MAX]; promote(nx[d], w);
        prom += !memcmp(d < 3 ? obs.x[3*q+d] : obs.v[3*q+d-3], w, W);
    }
    for (int d = 0; d < 3; d++){
        zero += iszero(obs.csx[3*q+d]) + iszero(obs.csv[3*q+d]);
        for (int fm = 0; fm < NF; fm++) for (int m = 0; m < 7; m++){
            zero += iszero(obs.poly[fm][m][3*q+d]);
            /* below the mark: the slot a removal vacated held the old top
             * body's values; any left there is that polynomial surviving */
            if (below && !iszero(before->poly[fm][m][3*(n0-1)+d])
                      && !memcmp(obs.poly[fm][m][3*q+d], before->poly[fm][m][3*(n0-1)+d], W)) stale++;
        }
    }
    printf("    the clock and both steps %s; the new body: %d of 6 x and v the promotion of what was\n"
           "           added, %d of 90 other components zero%s\n",
           ck < 0 ? "kept" : "CHANGED", prom, zero,
           below ? (stale ? ", and some still the old top body's polynomial" : ", none the old top body's polynomial") : "");
    /* What the add keeps must be something, or keeping it proves nothing.
     * Above binary64 it is the wide tail and the clock's low part. At
     * binary64 there is no tail - the state is binary64 itself - and it is
     * each existing body's polynomial, which REBOUND's own add past the
     * mark zeroes for every body (integrator_ias15.c, realloc_dp7), and
     * which its removal and add below the mark leave in the slots as they
     * were, so a body reads another's (the dpcast trap, CLAUDE.md). */
    int kept = 0;
    for (size_t k = 0; k + 1 < r->N; k++) for (int d = 0; d < 3; d++)
        for (int fm = 0; fm < NF; fm++) for (int m = 0; m < 7; m++)
            kept += !iszero(before->poly[fm][m][3*order[k]+d]);
    if (W == 8)
        printf("    at binary64 there is no tail; what the add keeps is %d nonzero polynomial components\n"
               "           of the existing bodies, which REBOUND's own %s\n", kept,
               below ? "removal and add leave in the slots as they were" : "add past the mark zeroes");
    if (W > 8 ? (!tails || !lo_tail) : !kept){
        printf("  FAIL %s add: %s\n", fname, W > 8 ? "no tail to lose" : "no polynomial to keep");
        failures++; ok = 0;
    }
    if (!all_kept){ printf("  FAIL %s add: an existing body lost wide bits at the add\n", fname); failures++; ok = 0; }
    if (ck >= 0){ printf("  FAIL %s add: the add rebuilt the clock (%s first)\n", fname, clk_name[ck]); failures++; ok = 0; }
    if (prom != 6 || zero != 90){
        printf("  FAIL %s add: the new body does not start from what was added and zeros\n", fname);
        failures++; ok = 0;
    }
    if (below && stale){
        printf("  FAIL %s add: the new body starts with %d components of the old top body's polynomial\n",
               fname, stale); failures++; ok = 0;
    }
    for (int s = 0; s < ADD_HOLD; s++){ (reb_simulation_steps)(r, 1); take_hold(r, &ha[s]); }
    size_t n_after = r->N;
    reb_simulation_free(r);

    /* the reference, through the state */
    struct snap *seen_run = calloc(1, sizeof *seen_run);
    if (!seen_run){ printf("  FAIL out of memory\n"); failures++; return; }
    *seen_run = obs;
    struct reb_simulation *ref = reference(&f, order, n_after, ref_bodies, below ? 0.001 : 0.01);
    armed = 1;
    (reb_simulation_steps)(ref, 1);
    if (ref->status == REB_STATUS_GENERIC_ERROR){
        printf("  FAIL %s add: the reference refused its first step\n", fname); failures++; ok = 0;
    }else{
        /* the reference's own top of step, against the run's: the same
         * state handed to the same step, or the reference is not one */
        int same = 1;
        for (size_t k = 0; k < n_after; k++){
            int xv, poly; body_cmp(&obs, k, seen_run, k, &xv, &poly);
            if (xv != 6 || poly != 90){
                printf("    the reference's body %zu at its first step: %d of 6 x and v, %d of 90 others the run's\n",
                       k, xv, poly);
                same = 0;
            }
        }
        if (clock_same(&obs, seen_run) >= 0){ printf("    the reference's clock is not the run's\n"); same = 0; }
        if (!same){ printf("  FAIL %s add: the reference does not start where the run did\n", fname); failures++; ok = 0; }
    }
    free(seen_run);
    for (int s = 0; s < ADD_HOLD && ok; s++){ (reb_simulation_steps)(ref, 1); take_hold(ref, &hr[s]); }
    reb_simulation_free(ref);
    int differ = 0, first = -1;
    for (int s = 0; s < ADD_HOLD; s++) if (memcmp(&ha[s], &hr[s], sizeof ha[s])){ differ++; if (first < 0) first = s + 1; }
    if (differ){
        printf("  FAIL %s add: the run differs from its reference built through the state at %d of %d\n"
               "       steps after the add (first at step %d)\n", fname, differ, ADD_HOLD, first);
        failures++; ok = 0;
    }
    if (ok)
        printf("  ok   %s add%s: every existing body, the clock and both steps kept; the new body from\n"
               "       what was added and zeros; the run its reference's at %d of %d steps after\n",
               fname, below ? " below the mark" : " past the mark", ADD_HOLD, ADD_HOLD);
    free_full(&f); free(before); free(ha); free(hr);
}

/* ------------------------------------------------------------------ */
void cases_view(void){
    if (!vdev && cft_open(NULL, 0, &vdev) != CFT_OK){
        printf("  FAIL cases_view: cft_open(software): %s\n", cft_last_error());
        failures++;
        return;
    }
    W = cft_format_size((cft_format)wide_format);
    case_owner();  printf("\n");
    case_edit();   printf("\n");
    case_add(0);   printf("\n");
    case_add(1);   printf("\n");
    case_merge();  printf("\n");
}

/* THE ADD AT BINARY64 TOO (round 6: the lead's ruling on VR7's D,
 * 2026-12-02). At accurate = 1 an add keeps every existing body's state and
 * the clock and starts the new body from what was added and zeros, at every
 * format: accurate decides what a body-count change does, and at binary64 a
 * removal already shifts the state rather than aliasing it. So from an add
 * on, a binary64 run at accurate = 1 is not REBOUND's own (nor b4df656's),
 * by design, and the case holds it here as it does above binary64. The
 * edit and the merge are the same bits as REBOUND's at binary64, and the
 * equivalence cases hold them. */
void cases_view_binary64(void){
    if (!vdev && cft_open(NULL, 0, &vdev) != CFT_OK){
        printf("  FAIL cases_view: cft_open(software): %s\n", cft_last_error());
        failures++;
        return;
    }
    W = cft_format_size((cft_format)wide_format);
    printf("the add at accurate = 1, at binary64 as above it: by design not REBOUND's own add\n\n");
    case_add(0);   printf("\n");
    case_add(1);   printf("\n");
}
