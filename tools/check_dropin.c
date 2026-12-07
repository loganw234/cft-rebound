/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * THE GATE FOR THE DROP-IN, seen from REBOUND's side.
 *
 * The same program, twice: once with REBOUND's own "ias15" and once with
 * the registered "ias15_cft" at binary64. Every particle value must
 * agree BIT FOR BIT - not to a tolerance, not to a relative error, the
 * same 64 bits - and so must r->t, r->dt and r->dt_last_done.
 *
 * That is the existing equivalence gate (tools/check_equivalence.py)
 * seen from the other end. check_equivalence.py compares two record
 * files written by two standalone programs; this compares two live
 * struct reb_simulation, which is the only thing that can prove the shim
 * itself - the promotion, the step boundary, the clock, the view written
 * back - did not disturb the arithmetic.
 *
 * The last case is not an equivalence case and says so: it checks that
 * every unsupported feature is refused by name rather than computed.
 * The one before it, a particle added mid-run, IS an equivalence case -
 * it compares against REBOUND on the grown simulation - and is listed
 * separately only because what it exercises is the add hook.
 *
 *   build/check_dropin            all cases, at binary64
 *   build/check_dropin --wide     the same shim at binary128, which is
 *                                 the second half of the gate and is
 *                                 what `make check` runs after the first
 *   build/check_dropin --wide256  the cases whose claim names binary256
 *                                 (tools/cases_clock.c, cases_promote.c)
 *   build/check_dropin -v         and print the first differing value
 *
 * The file this comment heads is now main(), the refusals and the
 * coverage check. The cases live beside it, a file per topic:
 * tools/cases_core.c, tools/cases_wide.c, and whatever a parcel adds.
 * tools/dropin_cases.h says how to add one.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
#include <stdint.h>

#include "dropin_cases.h"
#include "cft_supported.h"

static void coverage_report(void);
static void mark_covered(const char *row);

/* ------------------------------------------------------------------ *
 * What a refusal leaves for the user to read
 *
 * A refusal is one reb_simulation_error() call (src/reb_integrator_cft.c,
 * refuse()). REBOUND prints it on stderr, or - with save_messages set,
 * which is how REBOUND's Python layer runs every simulation - stores it
 * for Python to raise, one entry per call (rebound.c:127-174). The store
 * keeps reb_string_size_max - 2 characters after its type byte
 * (rebound.c:172), so a Python user was handed the first 254 characters
 * of any longer sentence (docs/VALIDATION.md entry 39).
 *
 * So the gate reads the store. One entry is one print; an entry shorter
 * than the cut cannot have been cut; and for a row of cft_support_rows
 * the entry must be exactly the prefix and that row's own sentence.
 * Both numbers come from REBOUND's own header and this port's, never
 * from a number written here. */
#define STORE_CUT ((size_t)REB_STRING_SIZE_MAX - 2)
#define REFUSAL_PREFIX CFT_IAS15_INTEGRATOR_NAME ": "
extern const size_t reb_messages_max_N;   /* rebound.c:41, the store's length */

/* How many messages are stored, how many of them errors, and the first
 * error's text without its type byte. */
static int stored_messages(const struct reb_simulation *r, int *n_err, const char **err){
    int n = 0;
    *n_err = 0; *err = NULL;
    if (!r->messages) return 0;
    for (size_t i = 0; i < reb_messages_max_N; i++){
        const char *m = r->messages[i];
        if (!m) continue;
        n++;
        if (m[0] == 'e'){ if (!*err) *err = m + 1; (*n_err)++; }
    }
    return n;
}

/* The sentence the drop-in formats for a simulation it refuses, with
 * the prefix, built as supported() builds its context: from the state,
 * read AFTER the step so that max_iter's 0 -> default fixup has been
 * made. Returns the row that refuses, or NULL. */
static const struct cft_support_row *row_sentence(struct reb_simulation *r,
                                                  char *buf, size_t n){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    struct cft_support_ctx c;
    const size_t plen = strlen(REFUSAL_PREFIX);
    memset(&c, 0, sizeof c);
    buf[0] = 0;
    if (!st) return NULL;
    c.r = r; c.have_state = 1;
    c.format = st->format; c.accurate = st->accurate; c.max_iter = st->max_iter;
    c.arith_fma = st->arith_fma; c.E = st->E; c.adaptive_mode = st->adaptive_mode;
    const struct cft_support_row *row = cft_support_first_refusal(&c, CFT_PATH_DROPIN);
    if (row && n > plen){
        memcpy(buf, REFUSAL_PREFIX, plen + 1);
        row->say(&c, buf + plen, n - plen);
    }
    return row;
}

/* One refusal's message, judged: one stored error and nothing else,
 * not cut, and - for a row - that row's own sentence. Returns 1 when all
 * of it holds; prints a FAIL line naming what does not. */
static int judge_message(struct reb_simulation *r, const char *row, const char *what,
                         size_t *len_out){
    int n_err;
    const char *msg;
    int n = stored_messages(r, &n_err, &msg);
    int ok = 1;
    *len_out = msg ? strlen(msg) : 0;
    if (n != 1 || n_err != 1){
        printf("  FAIL %s: %d stored messages, %d of them errors (wanted one error):\n"
               "       a refusal must say itself once\n", what, n, n_err);
        failures++; return 0;
    }
    if (*len_out >= STORE_CUT){
        printf("  FAIL %s: the sentence REBOUND stored is %zu characters, its cut, so a\n"
               "       Python user is handed it cut short (it must be under %zu)\n",
               what, *len_out, STORE_CUT);
        failures++; ok = 0;
    }
    if (row){
        char want[4096];
        const struct cft_support_row *hit = row_sentence(r, want, sizeof want);
        if (!hit || strcmp(hit->name, row)){
            printf("  FAIL %s: refused by row \"%s\", not \"%s\"\n",
                   what, hit ? hit->name : "(none)", row);
            failures++; ok = 0;
        }else if (strcmp(msg, want)){
            printf("  FAIL %s: the stored message is not row \"%s\"'s sentence whole:\n"
                   "       stored %zu characters, the row's sentence with its prefix %zu\n",
                   what, row, *len_out, strlen(want));
            if (verbose) printf("       stored: %s\n       wanted: %s\n", msg, want);
            failures++; ok = 0;
        }
    }
    if (verbose && msg) printf("       it said: %s\n", msg);
    return ok;
}

/* What is asserted: the integration STOPPED, the clock did not move -
 * nothing was computed - the refusal said itself ONCE and WHOLE, and the
 * integrator itself did not touch steps_done. REBOUND's driver counts the
 * step afterwards, as it counts its own integrators' refused steps;
 * case_refusal_driver() below holds that half. Positions are deliberately
 * not asserted: REBOUND's own boundary check and collision search run
 * after the integrator callback returns and may touch them, and that is
 * REBOUND's doing, not this integrator's. */
int refused(const char *row, const char *what,
            void (*poison)(struct reb_simulation *)){
    mark_covered(row);
    struct reb_simulation *r = build(kepler, 2, 0.05, 1e-9, 1);
    poison(r);
    r->save_messages = 1;                    /* stored, as Python has it */
    double t_before = r->t, dtl_before = r->dt_last_done;
    uint64_t sd_before = r->steps_done;
    /* the integrator's own callback, not reb_simulation_steps: what is
     * under test is this integrator's refusal, and REBOUND's post-step
     * boundary check and collision search have no business running with
     * a box that was never configured. */
    r->integrator.callbacks.step(r, r->integrator.state);
    int stopped = (r->status == REB_STATUS_GENERIC_ERROR);
    int still = (memcmp(&t_before, &r->t, sizeof(double)) == 0 &&
                 memcmp(&dtl_before, &r->dt_last_done, sizeof(double)) == 0);
    int counted = (r->steps_done == sd_before);
    int status = (int)r->status;
    size_t len = 0;
    int said = judge_message(r, row, what, &len);
    uint64_t sd_after = r->steps_done;
    reb_simulation_free(r);
    if (!counted){
        printf("  FAIL %s: the integrator moved steps_done from %llu to %llu itself;\n"
               "       counting the step is REBOUND's driver's (simulation.c:605)\n",
               what, (unsigned long long)sd_before, (unsigned long long)sd_after);
        failures++;
    }
    if (stopped && still && counted && said){
        printf("  ok   %s refused once and whole (%zu of %zu characters), clock still\n",
               what, len, STORE_CUT);
        return 0;
    }
    if (!stopped || !still){
        printf("  FAIL %s: status %d (wanted %d), clock %s\n",
               what, status, (int)REB_STATUS_GENERIC_ERROR, still ? "still" : "MOVED");
        failures++;
    }
    return 1;
}

/* additional_forces and force_is_velocity_dependent were poisoned here
 * until they were implemented. They are now drop-in capabilities and
 * their rows are subprocess-only, so their cases moved to
 * tools/cases_forces.c - where they are accepted() and then run against
 * REBOUND's own ias15 with the same routine, which is the assertion
 * that retires a refusal rather than merely deleting it. */
static void p_ghost(struct reb_simulation *r){ r->N_ghost_x = 1; }
static void p_gravity(struct reb_simulation *r){ r->gravity = REB_GRAVITY_COMPENSATED; }
static void p_tree(struct reb_simulation *r){ r->gravity = REB_GRAVITY_TREE; }
static void p_collision(struct reb_simulation *r){ r->collision = REB_COLLISION_DIRECT; }
static void p_boundary(struct reb_simulation *r){ r->boundary = REB_BOUNDARY_PERIODIC; }
/* r->N_active = 1 was the poison here until the engine learned
 * REBOUND's two gravity loops; test particles are a drop-in capability
 * now and tools/cases_pairs.c runs them against REBOUND's own ias15.
 * What is left of the row on this path is the one value that means
 * nothing - more active particles than particles - which REBOUND does
 * not check and answers with a read past the end of r->particles. */
static void p_testp(struct reb_simulation *r){ r->N_active = r->N + 3; }
static void p_var(struct reb_simulation *r){ reb_simulation_add_variation_1st_order(r, -1); }
static void p_megno(struct reb_simulation *r){ r->calculate_megno = 1; }
/* The inverse of refused(): a feature this integrator must ACCEPT.
 * Worth its own helper because "the clock moved and nothing errored"
 * is the whole assertion, and writing it inline three times would
 * invite one of them to be written differently. */
int accepted(const char *row, const char *what,
             void (*prepare)(struct reb_simulation *)){
    mark_covered(row);
    struct reb_simulation *r = build(kepler, 2, 0.05, 1e-9, 1);
    prepare(r);
    double t_before = r->t;
    r->integrator.callbacks.step(r, r->integrator.state);
    int ok = (r->status != REB_STATUS_GENERIC_ERROR) &&
             (memcmp(&t_before, &r->t, sizeof(double)) != 0);
    int status = (int)r->status;
    reb_simulation_free(r);
    if (ok){ printf("  ok   %s accepted, the clock moved\n", what); return 0; }
    printf("  FAIL %s: status %d, and the clock did not move\n", what, status);
    failures++;
    return 1;
}

static void nop_gravity(struct reb_simulation *r){ (void)r; }
static void p_gravcustom(struct reb_simulation *r){ r->gravity_custom = nop_gravity; }
/* Through REBOUND's own constructor, so N_odes is set the way a user
 * would set it. reb_simulation_step() integrates it with its own
 * Bulirsch-Stoer state because this integrator is not named "bs",
 * exactly as it does under REBOUND's ias15 - so this must be
 * accepted, not refused. */
static void p_odes(struct reb_simulation *r){ reb_ode_create(r, 1); }
/* 4, not 0. All four of REBOUND's criteria are implemented now
 * (tools/cases_modes.c asserts each against REBOUND's own), so what the
 * adaptive_mode row still refuses on this path is a number that names
 * no criterion. */
static void p_mode(struct reb_simulation *r){ cft_ias15_get_state(r)->adaptive_mode = 4; }


/* ------------------------------------------------------------------ *
 * Coverage over cft_support_rows
 *
 * refused() and accepted() each name the row they exercise, and this
 * walks the table afterwards. A drop-in row no case named is a FAILURE,
 * by name.
 *
 * That is the second half of what P0 bought. The first was that the
 * refusal list stopped being four copies; this is what stops the one
 * copy and its tests from drifting apart the way the four copies did.
 * It earned its place immediately: four rows - the particle map, the
 * ensemble count, the format and max_iter - had never been poisoned by
 * anything, and now are.
 */
#define MAX_COVERED 64
static const char *covered[MAX_COVERED];
static int n_covered;

static void mark_covered(const char *row){
    if (!row) return;
    for (int i = 0; i < n_covered; i++) if (!strcmp(covered[i], row)) return;
    if (n_covered < MAX_COVERED) covered[n_covered++] = row;
    else { printf("  FAIL coverage: more than %d rows exercised; raise MAX_COVERED\n",
                  MAX_COVERED); failures++; }
}

static int is_covered(const char *row){
    for (int i = 0; i < n_covered; i++) if (!strcmp(covered[i], row)) return 1;
    return 0;
}

static void coverage_report(void){
    int missing = 0, rows = 0;
    for (const struct cft_support_row *row = cft_support_rows; row->name; row++){
        if (!(row->paths & CFT_PATH_DROPIN)) continue;
        rows++;
        if (is_covered(row->name)) continue;
        printf("  FAIL coverage: cft_support_rows has \"%s\" and no case exercises it.\n"
               "       Add one to case_refusals(), or to your topic's file, naming that row.\n",
               row->name);
        failures++; missing++;
    }
    /* The other direction: a case naming a row that is gone. */
    for (int i = 0; i < n_covered; i++){
        int found = 0;
        for (const struct cft_support_row *row = cft_support_rows; row->name; row++)
            if (!strcmp(row->name, covered[i])) { found = 1; break; }
        if (!found){
            printf("  FAIL coverage: a case names row \"%s\", which is not in "
                   "cft_support_rows.\n       The refusal was removed; retire its case.\n",
                   covered[i]);
            failures++; missing++;
        }
    }
    if (!missing)
        printf("  ok   coverage: all %d drop-in rows of cft_support_rows exercised\n", rows);
}

/* Four poisons the coverage check asked for. Nothing exercised the
 * particle-map, ensemble, format or max_iter rows before the table
 * existed to be walked - which is the check earning its place on the
 * first run rather than in principle. */
static size_t one_index[1] = { 0 };
static void p_map(struct reb_simulation *r){ r->map = one_index; r->N_map = 1; }
static void p_ensemble(struct reb_simulation *r){ cft_ias15_get_state(r)->E = 2; }
static void p_format(struct reb_simulation *r){ cft_ias15_get_state(r)->format = 99; }
static void p_maxiter(struct reb_simulation *r){ cft_ias15_get_state(r)->max_iter = -1; }

static void case_refusals(void){
    printf("refusals: each unsupported feature named and the integration stopped\n");
    refused("ghost_boxes",    "ghost boxes",                  p_ghost);
    refused("gravity_module", "REB_GRAVITY_COMPENSATED",      p_gravity);
    refused("gravity_module", "the tree code",                p_tree);
    refused("gravity_custom", "a custom gravity routine",     p_gravcustom);
    refused("boundary",       "periodic boundaries",          p_boundary);
    refused("test_particles", "N_active greater than N",      p_testp);
    refused("particle_map",   "r->map",                       p_map);
    refused("variational",    "variational particles",        p_var);
    refused("megno",          "MEGNO",                        p_megno);
    refused("adaptive_mode",  "an adaptive_mode REBOUND has no name for", p_mode);
    refused("ensemble_E",     "state->E != 1",                p_ensemble);
    refused("format",         "an out-of-range format",       p_format);
    refused("max_iter",       "a negative max_iter",          p_maxiter);

    /* And two that must NOT be refused. The first was, for one day, on
     * a premise that was not true. The second is the whole of the
     * collision row seen from binary64: the row exists for the drop-in
     * and its predicate must return 0 here - cases_wide.c proves it
     * returns 1 above binary64. */
    accepted(NULL,        "an attached ODE set",              p_odes);
    accepted("collision", "collision detection at binary64",  p_collision);

    coverage_report();
}

/* ------------------------------------------------------------------ *
 * steps_done across a refused step, through REBOUND's own driver
 *
 * reb_simulation_step() increments steps_done after the integrator's
 * callback whatever the callback did (simulation.c:605, "This also counts
 * failed IAS15 steps"), and REBOUND's own integrators refuse through that
 * same door: WHFast512 a bad setup at the top of its step
 * (integrator_whfast512.c:535-537), BS an ODE set with no derivatives
 * function (integrator_bs.c:424-428). Each leaves steps_done one higher
 * and the clock where it was. The drop-in matches that rather than undo
 * it, so the count is not written down here: REBOUND's own BS refuses
 * first, through reb_simulation_steps(), and the drop-in's refusals
 * through the same call must move steps_done by exactly what it did.
 * refused() above holds the other half: the integrator itself leaves
 * steps_done alone. */
static void case_refusal_driver(void){
    printf("\na refused step through REBOUND's own driver, against REBOUND's own refusal\n");
    struct reb_simulation *rb = reb_simulation_create();
    rb->save_messages = 1;
    reb_simulation_set_integrator(rb, "bs");
    struct reb_particle p;
    memset(&p, 0, sizeof p);
    p.m = 1.0;
    reb_simulation_add(rb, p);
    reb_ode_create(rb, 1);               /* and no derivatives function */
    uint64_t b0 = rb->steps_done;
    double tb0 = rb->t;
    (reb_simulation_steps)(rb, 1);
    int b_status = (int)rb->status;
    uint64_t want = rb->steps_done - b0;
    int b_still = !bits_differ(tb0, rb->t);
    reb_simulation_free(rb);
    if (b_status != REB_STATUS_GENERIC_ERROR || !b_still){
        printf("  FAIL REBOUND's own bs did not refuse its step (status %d, clock %s), so\n"
               "       there is no REBOUND count to hold the drop-in to\n",
               b_status, b_still ? "still" : "MOVED");
        failures++;
        return;
    }
    printf("    REBOUND's own bs, refusing an ODE set with no derivatives function:\n"
           "      status %d, the clock still, steps_done moved by %llu\n",
           b_status, (unsigned long long)want);

    /* Three refusals REBOUND's post-step code is safe to run after: no
     * boundary, no collision search. The second is one whose sentence
     * was longer than the store until round 6. */
    static const struct { const char *row, *what; void (*poison)(struct reb_simulation *); } cs[] = {
        { "adaptive_mode",  "an adaptive_mode REBOUND has no name for", p_mode    },
        { "test_particles", "N_active greater than N",                  p_testp   },
        { "max_iter",       "a negative max_iter",                      p_maxiter },
    };
    for (size_t k = 0; k < sizeof cs / sizeof cs[0]; k++){
        struct reb_simulation *r = build(kepler, 2, 0.05, 1e-9, 1);
        cs[k].poison(r);
        r->save_messages = 1;
        uint64_t s0 = r->steps_done;
        double t0 = r->t;
        (reb_simulation_steps)(r, 1);
        uint64_t moved = r->steps_done - s0;
        int stopped = (r->status == REB_STATUS_GENERIC_ERROR);
        int still = !bits_differ(t0, r->t);
        size_t len = 0;
        int said = judge_message(r, cs[k].row, cs[k].what, &len);
        reb_simulation_free(r);
        if (stopped && still && said && moved == want)
            printf("  ok   %s, through reb_simulation_steps(): refused once and whole\n"
                   "       (%zu characters), the clock still, steps_done moved by %llu as REBOUND's own did\n",
                   cs[k].what, len, (unsigned long long)moved);
        else{
            if (moved != want)
                printf("  FAIL %s: steps_done moved by %llu, and REBOUND's own refused step\n"
                       "       moved it by %llu\n", cs[k].what,
                       (unsigned long long)moved, (unsigned long long)want);
            if (!stopped || !still)
                printf("  FAIL %s: through the driver, status %s and the clock %s\n", cs[k].what,
                       stopped ? "GENERIC_ERROR" : "NOT an error", still ? "still" : "MOVED");
            failures++;
        }
    }
}

/* ------------------------------------------------------------------ *
 * Every row of the table fits REBOUND's message store, at its widest
 *
 * A row's sentence has numbers and names in it, so the length a gate case
 * happens to produce is not its longest. Each row is formatted here with
 * every field it can read at its widest: SIZE_MAX for a count, INT_MIN
 * for an int, an integrator name past the %.80s that prints it, each of
 * the three formats and a fourth that is none of them, with and without
 * the drop-in's state. The simulation is a zeroed struct that REBOUND
 * never sees; a row's say() only reads it. The count of rows comes from
 * walking the table, the cut from REBOUND's header and the prefix from
 * this port's, so nothing here is a number that could drift from them.
 * All 21 rows, the subprocess-only ones too: the table is shared, a row
 * can change paths, and one rule for all of them is the rule nobody has
 * to remember. */
static void case_sentences_fit(void){
    printf("\nevery refusal sentence fits REBOUND's message store, at its widest\n");
    struct reb_simulation *z = calloc(1, sizeof *z);
    static char name[200];
    if (!z){ printf("  FAIL out of memory\n"); failures++; return; }
    memset(name, 'x', sizeof name - 1);
    z->N_var = SIZE_MAX;
    /* both enums are anonymous in rebound.h; each row prints (int) of it,
     * and INT_MIN is the widest that can print */
    z->gravity = INT_MIN;
    z->N_ghost_x = z->N_ghost_y = z->N_ghost_z = INT_MIN;
    z->boundary = INT_MIN;
    z->N_active = SIZE_MAX;
    z->N = SIZE_MAX;
    z->integrator.name = name;
    static const int fmts[4] = { CFT_FP64, CFT_FP128, CFT_FP256, INT_MIN };
    const size_t plen = strlen(REFUSAL_PREFIX);
    size_t longest = 0, sentences = 0;
    const char *longest_row = "(none)";
    int rows = 0, bad = 0;
    for (const struct cft_support_row *row = cft_support_rows; row->name; row++){
        size_t row_max = 0;
        rows++;
        for (int hs = 0; hs < 2; hs++)
            for (int f = 0; f < 4; f++){
                struct cft_support_ctx c;
                char b[4096];
                memset(&c, 0, sizeof c);
                c.r = z; c.have_state = hs; c.format = fmts[f];
                c.max_iter = INT_MIN; c.E = SIZE_MAX; c.adaptive_mode = INT_MIN;
                b[0] = 0;
                row->say(&c, b, sizeof b);
                size_t l = strlen(b);
                sentences++;
                if (l == 0 || l >= sizeof b - 1){
                    printf("  FAIL row \"%s\": a sentence of %zu characters%s\n", row->name, l,
                           l ? ", which fills the buffer, so it is longer still" : ": it says nothing");
                    failures++; bad++;
                }
                if (plen + l > row_max) row_max = plen + l;
            }
        if (row_max >= STORE_CUT){
            printf("  FAIL row \"%s\": %zu characters with the prefix at its widest, and REBOUND's\n"
                   "       store keeps %zu - from Python it arrives cut\n",
                   row->name, row_max, STORE_CUT);
            failures++; bad++;
        }
        if (row_max > longest){ longest = row_max; longest_row = row->name; }
    }
    free(z);
    if (!bad)
        printf("  ok   all %d rows of cft_support_rows, %zu sentences at their widest arguments,\n"
               "       fit under REBOUND's %zu with the prefix: the longest is \"%s\", %zu\n",
               rows, sentences, STORE_CUT, longest_row, longest);
}

/* The registered name (round 6, R7, item 8): cft_ias15_register() takes
 * CFT_IAS15_INTEGRATOR_NAME and refuses every other name, before REBOUND is
 * asked. This runs first, while nothing is registered: REBOUND does not
 * survive a second custom registration (cft_ias15.h), so a library that
 * took the other name ends the run here, by name, rather than hanging at
 * main()'s own registration below. Returns 0 when it holds. */
static int case_register_name(void){
    printf("the registered name: cft_ias15_register() takes \"%s\" and no other\n",
           CFT_IAS15_INTEGRATOR_NAME);
    fflush(stdout);                     /* its refusal is a line on stderr */
    const int rc = cft_ias15_register("other");
    struct reb_simulation *r = reb_simulation_create();
    r->save_messages = 1;               /* REBOUND's "not found", stored, not printed */
    const void *st = reb_simulation_set_integrator(r, "other");
    reb_simulation_free(r);
    if (rc == 0 || st){
        printf("  FAIL cft_ias15_register(\"other\") returned %d and REBOUND %s \"other\": a run under it\n"
               "       writes archives its own load refuses, and the registration below would not return\n",
               rc, st ? "now selects" : "does not select");
        failures++;
        return 1;
    }
    printf("  ok   cft_ias15_register(\"other\") refused it (%d), and REBOUND has no integrator \"other\"\n", rc);
    return 0;
}

/* ------------------------------------------------------------------ */
int main(int argc, char **argv){
    int wide = 0;
    /* So a pipe sees every case as it happens, and a refusal REBOUND or
     * the shim prints on stderr lands beside the case that provoked it.
     * Microsoft's C runtime takes _IOLBF as full buffering, so on Windows
     * stdout is unbuffered instead. Buffered, three refusals a later case
     * provokes printed inside an earlier case's line in every Windows CI
     * log, which then seemed to blame that case; at b4df656 the break took
     * an ok line's first space, and a count of "  ok " lines came out one
     * short of Linux's (round 6, R7c, item 36). */
#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0);
#else
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "--wide")){ wide = 1; wide_format = CFT_FP128; }
        /* binary256 has its own process for the same reason binary128
         * does: the engine's format is fixed once it is opened. It runs
         * the cases whose claim names binary256, not the smoke tests. */
        else if (!strcmp(argv[i], "--wide256")){ wide = 2; wide_format = CFT_FP256; }
        else if (!strcmp(argv[i], "--light")) light = 1;
        else { fprintf(stderr, "usage: check_dropin [-v] [--wide | --wide256] [--light]\n"); return 2; }

    if (case_register_name()){
        printf("check_dropin: %d FAILURES\n", failures);
        return 1;
    }
    if (cft_ias15_register(NULL) != 0){
        printf("  FAIL cft_ias15_register(NULL), which is \"%s\", was refused\n", CFT_IAS15_INTEGRATOR_NAME);
        return 1;
    }
    /* Several of the step's scratch vectors are sized at their first use,
     * so the largest body count of the whole process is declared here. */
    cft_ias15_reserve(8);

    if (wide == 1){
        printf("check_dropin --wide: the same shim at binary128, a smoke test\n\n");
        cases_wide();
        cases_clock();
        cases_view();
        cases_promote();
        if (failures){ printf("check_dropin --wide: %d FAILURES\n", failures); return 1; }
        printf("check_dropin --wide: passed\n");
        return 0;
    }
    if (wide == 2){
        printf("check_dropin --wide256: the shim at binary256, the cases whose claim names it\n\n");
        cases_clock();
        cases_view();
        cases_promote();
        if (failures){ printf("check_dropin --wide256: %d FAILURES\n", failures); return 1; }
        printf("check_dropin --wide256: passed\n");
        return 0;
    }

    printf("check_dropin: REBOUND's own ias15 against the registered "
           "ias15_cft at binary64, bit for bit\n\n");

    cases_core();
    /* A parcel's topic goes here, one line, beside its own file. */
    cases_forces();
    cases_modes();
    cases_pairs();
    cases_corrector();
    cases_gravity();
    cases_scalar();
    /* Last of the topics, because a seam case needs the things it
     * crosses to have been exercised on their own first: if one of
     * them is broken, its own file says so before this one does. */
    cases_seam();
    cases_promote();
    cases_view_binary64();
    case_refusals();
    case_refusal_driver();
    case_sentences_fit();

    printf("\n");
    if (failures){ printf("check_dropin: %d FAILURES\n", failures); return 1; }
    printf("check_dropin: every case passed\n");
    return 0;
}
