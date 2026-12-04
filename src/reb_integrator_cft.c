/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The REBOUND integrator shim: struct reb_integrator over the IAS15
 * engine of src/ias15_cft.c.
 *
 * One step is
 *
 *   1. promote r->particles into the wide format - exact, because
 *      binary64 is a subset of every wider one - but only where they
 *      changed under us, so that a wide run is not truncated back to
 *      binary64 once a step;
 *   2. one IAS15 step through the engine, which is REBOUND's
 *      reb_integrator_ias15_step_try repeated until a step is accepted;
 *   3. round the wide result back into r->particles and advance r->t,
 *      r->dt and r->dt_last_done the way REBOUND does.
 *
 * Nothing here performs an arithmetic operation on a coordinate. The
 * only floating-point work is 754-2019 5.4.2 convertFormat, inside the
 * engine; the comparisons below are memcmp on bit patterns, which is
 * why a signalling value or a -0 cannot be misread as "unchanged".
 *
 * THE ENGINE IS ONE GLOBAL INSTANCE. Every buffer in ias15_cft.c is a
 * file-scope static. Two simulations therefore cannot use this
 * integrator at the same time, and a second one is refused with a
 * message that says so. A simulation that has been freed releases the
 * engine and the next one adopts it, at the same format - the Gauss-
 * Radau constants are derived at that format and every buffer is sized
 * for its element width - and within the reserved capacity. epsilon,
 * max_iter and the arithmetic form are reconciled on every step, so a
 * program may run one simulation after another at different tolerances,
 * and a user who edits the state mid-run gets what they asked for.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <limits.h>

#include <sys/stat.h>

#include "rebound.h"
#include "binarydata.h"      /* reb_binarydata_simulation_to_stream(): the archive guard's bound */
#include "cft.h"
#include "cft_ias15.h"
#include "cft_ias15_internal.h"
#include "cft_supported.h"
#include "ias15_engine.h"

/* ------------------------------------------------------------------ */
/* Refusals                                                            */
/* ------------------------------------------------------------------ */
/* A refusal is a REBOUND error message plus REB_STATUS_GENERIC_ERROR,
 * which stops reb_simulation_steps() and reb_simulation_integrate()
 * at the top of their loops. The user's process is not killed and the
 * simulation is left exactly as it was: nothing was computed. */
/* A REFUSAL MET AT A HOOK IS CARRIED TO THE FIRST STEP (round 6, R7, item
 * 26; VR7's risk 4). adopt_early() binds and adopts a loaded state inside
 * REBOUND's add and remove hooks, and a refusal that only adoption can
 * raise - a constants digest one bit off, a device that will not open -
 * landed there, inside reb_simulation_add() or _remove_particle(), with
 * the status set (MEASURED at c0a0fda: every load path, an add and a
 * removal alike). While hook_quiet is set, refuse() says nothing and sets
 * nothing: adopt_early() declines, the state stays as the load left it,
 * and the first step binds again and raises the refusal there, as it
 * would have with no change made. */
static int hook_quiet;
/* Set by bind_engine_at() once the engine is bound and adoption begins: a
 * refusal at a hook before it is the engine's, after it the loaded
 * state's (item 28). */
static int bind_stage;

static void refuse(struct reb_simulation *r, const char *fmt, ...){
    if (hook_quiet) return;          /* item 26: the first step raises it */
    /* Wide enough for the longest message this integrator formats plus
     * the "ias15_cft: " prefix. The collision row is over 400 and the
     * force-write refusal below is over 750, so this is not slack. */
    char buf[1280];
    va_list ap; va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    reb_simulation_error(r, buf);
    if (r) r->status = REB_STATUS_GENERIC_ERROR;
}

/* ------------------------------------------------------------------ */
/* Process-wide settings and the binary64 view                         */
/* ------------------------------------------------------------------ */
static size_t      reserve_N;          /* cft_ias15_reserve(); 0 = the N of the first step */

/* THE TEST HOOKS (round 6, R7, item 9). Four negative controls of the
 * checkpoint gates - CFT_REBOUND_NO_ADOPT, NO_ALIAS, NO_CLOCK and NO_STEP -
 * each of which makes a resume WRONG on purpose, so that a gate can show
 * it would notice. They stay in the shipped library because the gates
 * must run the library a user gets. Each acts only on the value "1",
 * which is what every gate sets (tools/check_checkpoint.py,
 * tools/check_seams.py, python/example_equivalence.py), and when it acts
 * it says so: one line on stderr, naming itself and what it drops. The
 * gates hold that line, so a hook that acts silently fails them. A user
 * never sets one. (CFT_REBOUND_HIDE_FEATURES is not one of them: it hides
 * a device's route, every route gives the same bits, and the record says
 * by=hidden. It is a setting, validated by name in src/ias15_cft.c.) */
static int test_hook(const char *name, const char *drops){
    const char *v = getenv(name);
    if (!v || strcmp(v, "1") != 0) return 0;
    fprintf(stderr, "cft-rebound: %s is set: this restore %s (a negative control of the checkpoint "
            "gates; never set it). Unset it to resume.\n", name, drops);
    fflush(stderr);
    return 1;
}
static const char *artifact_path;

/* The artifact this process will open, or NULL for the software
 * backend. An explicit cft_ias15_set_artifact() wins; otherwise
 * CFT_REBOUND_ARTIFACT names one, which is what lets the gate suite
 * run against a card without a single gate being modified. Empty is
 * treated as unset, so CFT_REBOUND_ARTIFACT= forces software. */
static const char *resolve_artifact(void){
    const char *p;
    if (artifact_path && artifact_path[0]) return artifact_path;
    p = getenv("CFT_REBOUND_ARTIFACT");
    if (p && p[0]) return p;
    return NULL;
}
static int         pc_tol_shift = -1;

static struct cft_ias15_state *engine_owner;   /* the state the engine is bound to */
static int    engine_ready;                    /* the engine has been allocated */

/* THE COUNT A LOADED STATE'S PARTICLES HAD (round 6, R7, item 19). A loaded
 * wide state is adopted into the engine at its first step, and REBOUND's
 * own load runs none of this library's code before then - but for the add
 * and remove hooks, when the caller changes the body count between the
 * load and that step. The first such hook records the count the archive's
 * particles had, and the first step holds the state's own count to that,
 * not to the count it finds: a state whose count differs from its own
 * particles' is the file's (a save between a count change and a step), and
 * a change made after the load is the caller's, which item 16 carries at
 * accurate = 0 and which accurate = 1 refuses by name (item 18). Kept out
 * of the state, which REBOUND writes; a state is listed until it is
 * adopted or freed. */
/* Why a hook at accurate = 1 did not carry a change (round 6, R7, item 28;
 * VR7's F5): the first step names it. HOOK_NONE at accurate = 0, where the
 * hooks never adopt. */
enum { HOOK_NONE = 0, HOOK_OWNER, HOOK_SUPPORT, HOOK_ENGINE, HOOK_STATE };
struct load_count {
    const struct cft_ias15_state *st;
    size_t   n;              /* the count the particles had at the load */
    int      why;            /* HOOK_*: why the first change was not carried */
    uint32_t file_reread;    /* cft_reread as the file had it, before any hook marked it */
};
static struct load_count *at_load;
static size_t n_at_load, cap_at_load;

static const struct load_count *count_at_load_entry(const struct cft_ias15_state *st){
    for (size_t i = 0; i < n_at_load; i++)
        if (at_load[i].st == st) return &at_load[i];
    return NULL;
}
static int count_at_load(const struct cft_ias15_state *st, size_t *n){
    const struct load_count *lc = count_at_load_entry(st);
    if (lc) *n = lc->n;
    return lc != NULL;
}
/* The first change after the load is the one whose count is the load's,
 * and its reason is the one the first step gives. A list that cannot grow
 * records nothing, and the first step then holds the count it finds: such
 * a change to a state from before 1.0 above binary64 is refused, as
 * b4df656 refused every change before a loaded state's first step. */
static void count_at_load_note(const struct cft_ias15_state *st, size_t n, int why){
    if (count_at_load_entry(st)) return;
    if (n_at_load == cap_at_load){
        const size_t c = cap_at_load ? 2 * cap_at_load : 8;
        struct load_count *g = realloc(at_load, c * sizeof *g);
        if (!g) return;
        at_load = g;
        cap_at_load = c;
    }
    at_load[n_at_load].st = st;
    at_load[n_at_load].n = n;
    at_load[n_at_load].why = why;
    at_load[n_at_load].file_reread = st->reread;
    n_at_load++;
}
/* The one check, of the state as its file had it: a hook that did not
 * carry a change marks cft_reread (item 28), and that mark is this
 * process's, not the file's. */
static int check_as_filed(struct cft_ias15_state *st, uint64_t digest, size_t n_now, char *why, size_t n){
    const struct load_count *lc = count_at_load_entry(st);
    const uint32_t mark = st->reread;
    if (lc) st->reread = lc->file_reread;
    const int ck = cft_ias15_check_loaded(st, digest, n_now, why, n);
    st->reread = mark;
    return ck;
}
static void count_at_load_drop(const struct cft_ias15_state *st){
    for (size_t i = 0; i < n_at_load; i++)
        if (at_load[i].st == st){ at_load[i] = at_load[--n_at_load]; return; }
}

/* THE RE-READ PENDING AT A SAVE (round 6, R7, item 24; the lead's ruling
 * of 2026-12-03, option 1 of R7's urgent). At accurate = 0 a body-count
 * change marks the view invalid, and the next step re-reads every
 * particle, the clock and both steps from binary64. A save in between
 * writes the state as of the last step beside the changed particles, and
 * when a removal and an add leave the count where it was, no load could
 * tell that a re-read was pending: the resume kept wide values the run
 * re-read (MEASURED: 5 of 7 steps at fp128 with no load; off the run at
 * every format after a load). So the state says it, in cft_reread: 1
 * while one is pending between steps, 0 otherwise - in every save, from
 * create() on (the lead's ruling, 0 everywhere): a field that left an
 * archive's later saves would be written by REBOUND's append as a header
 * and a name with no data, which damages the archive (item 17). No
 * callback runs before a save, so it is kept current where the view
 * changes: set by the hooks, cleared by publish() at the end of a step. */
static void reread_mark(struct cft_ias15_state *st, int pending){
    /* A loaded value past 2 is the file's damage, left as it came for the
     * one check to refuse at the first step. */
    if (st->reread > 2) return;
    st->reread = cft_ias15_reread_mark(st, pending);
}

/* REBOUND's ias15->N_allocated, in particles rather than in 3N.
 * reb_integrator_ias15_alloc() zeroes the polynomial only when 3N
 * exceeds it, so a removal and a regrow under the mark leave the
 * polynomial alone. Reproduced here because the equivalence claim is
 * to REBOUND's behaviour, not to the behaviour REBOUND ought to
 * have. */
static size_t engine_hiwater_N;
static int    engine_fmt;
static double engine_eps;
static int    engine_max_iter;
static int    engine_arith_fma;

/* The engine's iterations_max_exceeded at the last time it was folded
 * into the state. The engine's counter is the PROCESS's - a file-scope
 * static that ias15_engine_reset_state() zeroes - and REBOUND's is the
 * SIMULATION's and monotonic, so what the state accumulates is the
 * difference, and this is what it is measured from. Set to 0 wherever
 * reset_state() is called, which is the only thing that moves the
 * engine's counter backwards. */
static unsigned long long engine_mx_seen;

/* Whether this binding has ever had a high-water mark above its live
 * count - and so whether its archives carry the cft_alias_* family.
 * Once set it stays set for the life of the binding, because an
 * appended snapshot is a diff and binarydata.c's diff cannot express a
 * field that has GONE: see publish_state. */
static int engine_alias_live;

/* the binary64 view we last wrote into r->particles, r->t and r->dt.
 * If REBOUND or the user has changed one of them since, that value is
 * theirs and is promoted back in; if not, the wide state is the truth
 * and is left alone. At CFT_FP64 both branches are the same bits. */
static double *view_x, *view_v;
static double *tmp_x, *tmp_v, *tmp_a, *tmp_m;   /* the step's scratch, sized once */
static size_t  view_N_allocated;
static size_t  view_N;
static double  view_t, view_dt, view_dt_last;
static int     view_valid;

static int same_bits(const double *a, const double *b, size_t n){
    return memcmp(a, b, n * sizeof(double)) == 0;
}

static void view_alloc(size_t n){
    if (n <= view_N_allocated && view_x) return;
    free(view_x); free(view_v); free(tmp_x); free(tmp_v); free(tmp_a); free(tmp_m);
    view_x = malloc(3 * n * sizeof(double));
    view_v = malloc(3 * n * sizeof(double));
    tmp_x  = malloc(3 * n * sizeof(double));
    tmp_v  = malloc(3 * n * sizeof(double));
    tmp_a  = malloc(3 * n * sizeof(double));
    tmp_m  = malloc(n * sizeof(double));
    if (!view_x || !view_v || !tmp_x || !tmp_v || !tmp_a || !tmp_m){
        fprintf(stderr, "ias15_cft: out of memory\n"); exit(1); }
    view_N_allocated = n;
}

/* ------------------------------------------------------------------ */
/* What this integrator does not do                                    */
/* ------------------------------------------------------------------ */
/* The list is src/cft_supported.h - one table both entry points walk,
 * so that removing a refusal is one row rather than the same edit in
 * four files. ROADMAP.md's last section is the record of what the other
 * arrangement costs.
 *
 * What stays here is this path's half: the state, the one fixup that is
 * a write rather than a question, and the "ias15_cft: " prefix, which
 * belongs to the integrator and not to the fact. */
/* The first row of the table that refuses this simulation, or NULL. Quiet:
 * supported() says it, and an add or remove hook that only asks whether it
 * may adopt a loaded state early (item 18's option 1) does not. */
static const struct cft_support_row *support_refusal(struct reb_simulation *r, struct cft_ias15_state *st,
                                                     struct cft_support_ctx *c){
    /* Not a question, so not a row: 0 means "the default for this
     * format", which create() cannot resolve because the caller chooses
     * the format afterwards. Written back, so the state - and any
     * archive of it - carries the number actually used rather than the
     * sentinel. Guarded on a valid format because it used to sit after
     * the format check and an invalid format must still be refused by
     * name rather than by max_iter. */
    if (st->max_iter == 0 &&
        (st->format == CFT_FP64 || st->format == CFT_FP128 || st->format == CFT_FP256))
        st->max_iter = cft_ias15_default_max_iter(st->format);

    memset(c, 0, sizeof *c);
    c->r             = r;
    c->have_state    = 1;
    c->format        = st->format;
    c->accurate      = st->accurate;
    c->max_iter      = st->max_iter;
    c->arith_fma     = st->arith_fma;
    c->E             = st->E;
    c->adaptive_mode = st->adaptive_mode;
    return cft_support_first_refusal(c, CFT_PATH_DROPIN);
}

static int supported(struct reb_simulation *r, struct cft_ias15_state *st){
    if (!st){ refuse(r, "ias15_cft: no integrator state (was "
                        "reb_simulation_set_integrator called?)"); return 0; }
    struct cft_support_ctx c;
    const struct cft_support_row *row = support_refusal(r, st, &c);
    if (row){
        char why[768];
        row->say(&c, why, sizeof why);
        refuse(r, "ias15_cft: %s", why);
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* Binding the one engine to this simulation                           */
/* ------------------------------------------------------------------ */
/* What this process says it ran on, for the state's `identity`: the
 * standalone record's `# identity` line after its prefix, byte for byte,
 * because one function formats both (src/ias15_engine.h,
 * ias15_engine_identity(); round 6, R1), beginning cft_rebound=<version>.
 * This function's guards moved there with its formatting, so both entry
 * points have them: the cut at IAS15_ENGINE_IDENTITY_MAX - 1 characters,
 * and "unknown" for a build id libcft does not give. Formatted once, at
 * the engine's open, and never freed; publish_state() points every state
 * the engine binds at it. Stated, not checked (cft_ias15.h). NULL, with
 * *bytes 0, while the engine is not open. */
static const char *identity_text(size_t *bytes){
    const char *id = ias15_engine_is_open() ? ias15_engine_identity(bytes) : NULL;
    if (!id) *bytes = 0;
    return id;
}

static void publish_state(struct cft_ias15_state *st){
    struct ias15_engine_view w;
    ias15_engine_view(&w);
    st->x = w.x; st->v = w.v;
    st->x0 = w.x0; st->v0 = w.v0; st->a0 = w.a0;
    st->csx = w.csx; st->csv = w.csv; st->csa0 = w.csa0;
    for (int m = 0; m < 7; m++){
        st->g[m] = w.g[m]; st->b[m] = w.b[m]; st->e[m] = w.e[m];
        st->br[m] = w.br[m]; st->er[m] = w.er[m]; st->csb[m] = w.csb[m];
    }
    st->n_elem = w.n_elem;
    st->E = 1;
    st->constants_digest = ias15_engine_constants_digest();

    /* The wide clock and steps (cft_ias15.h, appended 2026-11-02),
     * borrowed from the engine like the blobs, one element each. The
     * view's dt and dt_last are const because the ENGINE takes a wide
     * step only through ias15_engine_put_dt_wide(), which re-broadcasts
     * it; the archive only ever reads a published state's members, so
     * the casts hand nothing a way to write them. */
    st->t = w.t; st->t_hi = w.t_hi; st->t_lo = w.t_lo;
    st->dt = (unsigned char *)w.dt; st->dt_last = (unsigned char *)w.dt_last;
    st->clock_bytes = w.elem_size;
    /* And what this run says it ran on, which is what the next snapshot
     * of this state should carry: this run is the one producing it. */
    st->identity = (char *)identity_text(&st->identity_bytes);

    /* The high-water mark and what it strands, for the archive.
     *
     * REBOUND reallocates only when 3N exceeds N_allocated, so below
     * the mark every array keeps its old length and its old contents.
     * The six coefficient families share one allocation apiece that
     * dpcast() re-slices at the current 3N, so a shrink leaves a tail
     * above the live region that a regrow under the mark reads straight
     * back - ias15_engine_alias_resize() keeps that in a flat shadow,
     * and alias[f][m] is that shadow sliced at the MARK's stride. csx
     * and csv keep a tail too, and the predictor reads it; they are the
     * only two flat arrays that do, because everything else is written
     * at the top of every attempt and x and v are re-promoted from
     * r->particles on any count change.
     *
     * Publishing these and their length is what carries the tail AND
     * the mark across a save; the mark is hiwater_n_elem/3 bodies.
     *
     * Only once the mark has been above the live count - and then for
     * the rest of the binding, even after a regrow brings the two level
     * again. Before that the pointers stay NULL and the length 0,
     * REBOUND's writer skips a zero-length REB_POINTER, and the archive
     * is what this project wrote before any of this existed.
     *
     * The "and then for the rest of the binding" is not tidiness. An
     * appended snapshot is a DIFF, and binarydata.c's diff writes a
     * header and a NAME but no data for a field that was in the old
     * snapshot and is gone from the new one (its REB_FIELD_NOT_FOUND
     * branch, reb_binarydata_diff). A field that appears and then
     * vanishes therefore corrupts the append. Appearing is safe - the
     * diff's second pass writes a new field whole - so these are
     * allowed to appear, to change length, and never to leave.
     *
     * WHAT THIS DOES NOT COVER, said here rather than found later: at
     * state->accurate = 1 the step does not call alias_resize at all -
     * ias15_engine_remove_body() shifts the wide state instead, which
     * is deliberately not REBOUND - so the coefficient tail above the
     * live count sits in the LIVE b/e/br/er arrays rather than in the
     * shadow, and those are archived at n_elem. A remove, checkpoint,
     * resume and regrow under the mark is therefore still not exact at
     * accurate = 1. The mark itself does travel, so the resumed run
     * takes the same branch; only the tail it reads back differs, and
     * at accurate = 1 that tail describes bodies the mode has already
     * chosen not to inherit from. Closing it means archiving the live
     * arrays at the mark as REBOUND does, which changes the length of
     * fields an archive already carries. */
    {
        const size_t hi3 = 3 * engine_hiwater_N;
        const size_t width = cft_format_size((cft_format)st->format);
        struct ias15_engine_alias_view av;
        if (hi3 > w.n_elem) engine_alias_live = 1;
        if (engine_alias_live && width){
            ias15_engine_alias_view(&av, 1);
            if (av.flat[0] && av.n_elem >= 7 * hi3){
                for (int f = 0; f < 6; f++)
                    for (int m = 0; m < 7; m++)
                        st->alias[f][m] = av.flat[f] + (size_t)m * hi3 * width;
                st->alias_csx = w.csx;
                st->alias_csv = w.csv;
                st->hiwater_n_elem = hi3;
                return;
            }
        }
        for (int f = 0; f < 6; f++)
            for (int m = 0; m < 7; m++) st->alias[f][m] = NULL;
        st->alias_csx = NULL;
        st->alias_csv = NULL;
        st->hiwater_n_elem = 0;
    }
}

/* publish_state(), then every length REBOUND's writer reads (round 6,
 * R7): each wide field's size on disk is its own length member, so a
 * state handed to the writer must say how many bytes each buffer holds.
 * Separate only because publish_state() has two exits. */
static void publish(struct cft_ias15_state *st){
    publish_state(st);
    cft_ias15_set_lengths(st);
    st->reread = cft_ias15_reread_mark(st, !view_valid);   /* items 24 and 32 */
}

/* REBOUND's ias15->iterations_max_exceeded, and its warning.
 *
 * integrator_ias15.c:394 increments once per predictor-corrector loop
 * that runs out of passes and fires reb_simulation_warning on the
 * increment that reaches ten - so the message appears once in the life
 * of a simulation, and a run resumed above ten never sees it again.
 * Reproduced by counting UP one at a time rather than by adding the
 * delta and testing afterwards: one ias15_engine_step() is as many
 * attempts as it takes to accept a step, so the delta can be more than
 * one and a test on the total could step over ten without firing. */
static void fold_max_exceeded(struct reb_simulation *r, struct cft_ias15_state *st){
    unsigned long long now = ias15_engine_max_exceeded();
    for (; engine_mx_seen < now; engine_mx_seen++){
        st->iterations_max_exceeded++;
        if (st->iterations_max_exceeded == 10)
            reb_simulation_warning(r, "At least 10 predictor corrector loops in IAS15 did "
                                      "not converge. This is typically an indication of the "
                                      "timestep being too large.");
    }
    engine_mx_seen = now;
}

/* A state that came out of an archive owns its blobs: REBOUND's loader
 * realloc'd each one and read the file into it. publish_state would
 * overwrite those pointers with the engine's, dropping the whole
 * restored state on the first step and continuing from an engine
 * reset_state() had just zeroed - which is what tests/gate_real.c
 * measured before this existed. Copy them in, release them, and let
 * publish_state repoint the state at the engine like any other.
 *
 * "Came out of an archive" needs no flag: publish_state only ever sets
 * these to the engine's own buffers, and bind_engine refuses a second
 * simulation while the first owns the engine, so a non-NULL pointer
 * that is not the engine's can only have been loaded - or promoted, by
 * cft_archive_load(), whose buffers cft_ias15_own_alloc() recorded.
 *
 * WHOSE BUFFERS (round 6, R7). Every buffer REBOUND's loader allocated
 * goes back through REBOUND's own reb_free(), and only this library's
 * own (a promotion's) through free(): cft_ias15_release(). On Windows
 * REBOUND's Python wheel and this library are two C runtimes with two
 * heaps, and a loader's buffer handed to this library's free() was an
 * access violation on every resume from Python, at every format (R7a).
 *
 * EVERY LENGTH BEFORE ANY COPY (round 6, R7). REBOUND's own load reaches
 * here and never calls cft_archive_finish_load(), so the check that
 * function runs is run again, first: every buffer's length - REBOUND's
 * reader left each in its own length member - against the format and
 * cft_n_elem, the archive's format version, and the Gauss-Radau
 * constants against this engine's. Until 1.0 nothing here could see a
 * length, and a save above binary64 without cft_archive_bind() was
 * copied out of buffers half or a quarter as long: a heap over-read, and
 * a run that went on from a wrong state with status 0 (R7a, MEASURED).
 *
 * Returns 0 having refused; the caller must not go on to step. */
static int adopt_loaded_state(struct reb_simulation *r, struct cft_ias15_state *st){
    struct ias15_engine_view w;
    ias15_engine_view(&w);
    if (st->x && st->x == w.x) return 1;             /* published: the engine's own */
    if (!cft_ias15_holds_buffers(st)){
        /* Nothing loaded: a simulation just made, or a save before its
         * first step, which holds no wide state (REBOUND's interval and step
         * snapshots take snapshot 0 so). The one check holds its format
         * and version, and refuses a count with no blobs, as the other two
         * load paths do (round 6, R7; item 6). */
        char why[512];
        if (check_as_filed(st, 0, w.n_elem, why, sizeof why) != CFT_CHECK_OK){
            refuse(r, "ias15_cft: %s", why);
            return 0;
        }
        return 1;
    }
    /* The negative control for tools/check_checkpoint.py. With this set,
     * the loaded state is deliberately NOT carried into the engine - the
     * exact defect gate_real found - so the checker can require its own
     * comparison to FAIL and thereby prove it would notice. A gate that
     * cannot fail on demand is not evidence. */
    if (test_hook("CFT_REBOUND_NO_ADOPT", "discards the loaded state")){
        /* Discard rather than leak: publish_state is about to overwrite
         * these pointers either way, and nothing else frees them. */
        cft_ias15_release_all(st);
        count_at_load_drop(st);
        return 1;
    }

    {
        /* With the count the archive's particles had: the engine's, as
         * bind_engine just sized it, or the one the hooks recorded when the
         * caller changed it after the load. A save between a count change
         * and a step from before 1.0, above binary64, is refused here
         * (round 6, R7, item 19); a change after the load is not such a save. */
        size_t n_now = w.n_elem, had;
        if (count_at_load(st, &had)) n_now = 3 * had;
        char why[512];
        if (check_as_filed(st, ias15_engine_constants_digest(), n_now, why, sizeof why)
                != CFT_CHECK_OK){
            refuse(r, "ias15_cft: %s", why);
            return 0;
        }
    }
    /* THE MARK AGAINST THIS ENGINE, asked before anything is moved (round 6,
     * R7, item 26). It was asked only after the wide fields had gone into
     * the engine and left the state, so a refusal here left a state that no
     * later step could adopt; and at an add or remove hook (adopt_early())
     * it would have come after the count change's own refusal. With
     * drop_alias, below, the negative control asked once. */
    const size_t hi3_load = CFT_IAS15_HAS_MARK(st) ? st->hiwater_n_elem : 0;   /* 3 * N_allocated */
    const int drop_alias = hi3_load == 0 ||
                           test_hook("CFT_REBOUND_NO_ALIAS", "drops the high-water mark and its arrays");
    if (!drop_alias && hi3_load / 3 > ias15_engine_capacity()){
        refuse(r, "ias15_cft: the archive's high-water mark is %zu particles, and this "
                  "engine holds %zu; the arrays REBOUND re-reads at a count change need "
                  "the mark. Call cft_ias15_reserve(%zu) before the first step.",
               hi3_load / 3, ias15_engine_capacity(), hi3_load / 3);
        return 0;
    }
    /* A libcft ABI other than this build's is said once, and the state
     * takes this build's: what the next snapshot says produced it. */
    {
        char now[32], why[512];
        if (cft_ias15_abi_differs(st, now, sizeof now)){
            cft_ias15_abi_sentence(st, now, why, sizeof why);
            reb_simulation_warning(r, why);
            memset(st->cft_abi, 0, sizeof st->cft_abi);
            memcpy(st->cft_abi, now,
                   strlen(now) < sizeof st->cft_abi ? strlen(now) : sizeof st->cft_abi - 1);
        }
    }

    size_t width = cft_format_size((cft_format)st->format);
    /* AT ACCURATE = 1, THE COUNT HELD TO THE LOAD'S (round 6, R7; items 18
     * and 16). The hooks publish a body-count change at accurate = 1, and
     * one made after a load is adopted early and carried there (item 18's
     * option 1, adopt_early() above), so a state whose count is not its
     * particles' at the load is a save that a change did not reach: by a
     * build before 1.0, which published none, when it carries no version;
     * by one that wrote version 1 without carrying a change after a load
     * (R7's builds before option 1), or a file edited, when it says 1 - and
     * then its sentence does not blame a build before 1.0 (VR7's fourth
     * look, note 1). Refused either way. A change after the load that the
     * hooks could not adopt early - another simulation held the engine then
     * - is not carried, and is refused naming that. The count at the load is
     * the one the hooks recorded, when there was a change (count_at_load,
     * above), and the engine's otherwise. */
    if (st->accurate){
        size_t n_load = w.n_elem / 3, had;
        const int changed = count_at_load(st, &had);
        if (changed) n_load = had;
        const int file_disagrees = st->n_elem != 3 * n_load;
        if (file_disagrees){
            refuse(r, "ias15_cft: the archive's state is %zu bodies and its particles %zu: %s",
                   st->n_elem / 3, n_load,
                   st->archive_version ? "at accurate = 1, a save made after a count change that the "
                                         "state did not take. Load one saved after a step, or the "
                                         "snapshot before it."
                                       : "at accurate = 1, a save between a count change and a step "
                                         "by a build before 1.0. Load one saved after a step.");
            return 0;
        }
        if (changed){
            /* Named by what stopped the hook (item 28; VR7's F5): it had
             * said "another simulation held the engine" whatever the cause,
             * a refused environment included. */
            const struct load_count *lc = count_at_load_entry(st);
            const int hook = lc ? lc->why : HOOK_NONE;
            if (hook == HOOK_OWNER)
                refuse(r, "ias15_cft: the loaded state holds %zu bodies and the simulation now %zu: the "
                          "count was changed after the load while another simulation held the engine, "
                          "and was not carried. Free that one first.", st->n_elem / 3, r->N);
            else if (hook == HOOK_ENGINE)
                refuse(r, "ias15_cft: the loaded state holds %zu bodies and the simulation now %zu: the "
                          "count was changed after the load while the engine could not be opened, and "
                          "was not carried. Load it again and change the count after a step.",
                       st->n_elem / 3, r->N);
            else if (hook == HOOK_SUPPORT)
                refuse(r, "ias15_cft: the loaded state holds %zu bodies and the simulation now %zu: the "
                          "count was changed after the load while a setting refused here was set, and "
                          "was not carried. Load it again and change the count after a step.",
                       st->n_elem / 3, r->N);
            else
                refuse(r, "ias15_cft: the loaded state holds %zu bodies and the simulation now %zu: the "
                          "count was changed after the load while the state could not be adopted, and "
                          "was not carried. Load it again and change the count after a step.",
                       st->n_elem / 3, r->N);
            return 0;
        }
    }
    /* A SAVE BETWEEN A BODY-COUNT CHANGE AND THE NEXT STEP (round 6, R7,
     * item 16), and so only at accurate = 0 from here. The hooks change
     * nothing there but the view, so such a save holds the engine as it
     * stood before the change, at the count before it, and REBOUND's
     * particles are already at the count after it. The state is adopted at
     * its OWN count, the view left invalid as the hooks left it, and the
     * first step takes the count change as the uninterrupted run takes it -
     * REBOUND's aliased re-read included, since REBOUND's own IAS15 resumes
     * such a save the same way (its arrays are written at N_allocated).
     * Every length was checked above against the archive's own count, and
     * the one check has refused such a save above binary64 from before
     * 1.0, whose count cannot be trusted (item 19). A change the caller
     * made after the load is taken the same way. */
    int own_count = 0;
    if (st->n_elem != w.n_elem){
        const size_t n_arch = st->n_elem / 3;
        if (n_arch < 1 || n_arch > ias15_engine_capacity() || ias15_engine_set_bodies(n_arch) != 0){
            refuse(r, "ias15_cft: the archive's state is %zu bodies and the simulation's %zu: more "
                      "than this engine holds. Call cft_ias15_reserve() first.", n_arch, r->N);
            return 0;
        }
        ias15_engine_view(&w);        /* the engine's view at the archive's count */
        own_count = 1;
    }
    const size_t bytes = st->n_elem * width;

#define CFT_ADOPT(dst, src) do{ \
        if ((src) && (src) != (dst)){ memcpy((dst), (src), bytes); cft_ias15_release(st, src); (src) = NULL; } \
    }while(0)
    CFT_ADOPT(w.x,    st->x);    CFT_ADOPT(w.v,    st->v);
    CFT_ADOPT(w.x0,   st->x0);   CFT_ADOPT(w.v0,   st->v0);   CFT_ADOPT(w.a0,   st->a0);
    CFT_ADOPT(w.csx,  st->csx);  CFT_ADOPT(w.csv,  st->csv);  CFT_ADOPT(w.csa0, st->csa0);
    for (int m = 0; m < 7; m++){
        CFT_ADOPT(w.g[m],  st->g[m]);  CFT_ADOPT(w.b[m],  st->b[m]);
        CFT_ADOPT(w.e[m],  st->e[m]);  CFT_ADOPT(w.br[m], st->br[m]);
        CFT_ADOPT(w.er[m], st->er[m]); CFT_ADOPT(w.csb[m], st->csb[m]);
    }
#undef CFT_ADOPT

    /* The high-water mark and the tail it strands.
     *
     * bind_engine has just set engine_hiwater_N from r->N, which is the
     * resumed simulation's count - and that is wrong whenever the run
     * that wrote the file had been LARGER. REBOUND's N_allocated only
     * rises, so a resume that takes the smaller number zeroes its
     * coefficient levels where REBOUND would have re-read them, and
     * reads zeros where REBOUND reads the tail of csx and csv. All of
     * that is repaired here, from cft_hiwater_n_elem and the
     * cft_alias_* blobs; an archive that carries neither is one whose
     * mark WAS its live count, and r->N is then already right.
     * ROADMAP.md, "What the collision work leaves open, across a
     * checkpoint". */
    {
        const size_t hi3 = hi3_load;
        const size_t mark = hi3 / 3;
        /* The negative control for exactly this half of the restore.
         * With it set the wide state is still adopted in full and only
         * the mark and the high-water arrays are dropped, so a
         * comparison that still matches is one that never tested them.
         * Asked once, above, where the mark is first held to the engine. */
        const int drop = drop_alias;
        struct ias15_engine_alias_view av;
        memset(&av, 0, sizeof av);
        if (!drop){
            ias15_engine_alias_view(&av, 1);
            if (!av.flat[0] || av.n_elem < 7 * hi3 || av.elem_size != width
                    || mark > ias15_engine_capacity()){
                refuse(r, "ias15_cft: the archive's high-water mark is %zu particles, and this "
                          "engine holds %zu; the arrays REBOUND re-reads at a count change need "
                          "the mark. Call cft_ias15_reserve(%zu) before the first step.",
                       mark, ias15_engine_capacity(), mark);
                return 0;
            }
            for (int f = 0; f < 6; f++){
                for (int m = 0; m < 7; m++)
                    if (st->alias[f][m])
                        memcpy(av.flat[f] + (size_t)m * hi3 * width,
                               st->alias[f][m], hi3 * width);
                /* Above the mark REBOUND has nothing: realloc_dp7 zeroes
                 * a newly grown buffer and reset_state reproduces that,
                 * so anything this process left up there must go. */
                memset(av.flat[f] + 7 * hi3 * width, 0, (av.n_elem - 7 * hi3) * width);
            }
            /* csx and csv only ABOVE the live region: the archive
             * carries the whole allocation, as REBOUND's own fields do,
             * and cft_csx and cft_csv have already put the live part in
             * place. The same bytes either way; taking them from one
             * place makes that impossible to get subtly wrong. */
            if (st->alias_csx && st->n_elem < hi3){
                const size_t off = st->n_elem * width, len = (hi3 - st->n_elem) * width;
                memcpy(w.csx + off, st->alias_csx + off, len);
                if (st->alias_csv) memcpy(w.csv + off, st->alias_csv + off, len);
            }
            engine_hiwater_N = mark;
            /* The file carries the family, so every snapshot this
             * binding appends to it must carry it too - see
             * publish_state on why a field may not vanish from a diff. */
            engine_alias_live = 1;
        }
        /* Released whatever was done with them: these are buffers
         * REBOUND's loader allocated, and an archive whose mark had
         * risen back to the live count still carries the base
         * snapshot's - dead weight that would otherwise leak, because
         * publish_state is about to repoint every one of them. */
        for (int f = 0; f < 6; f++)
            for (int m = 0; m < 7; m++){ cft_ias15_release(st, st->alias[f][m]); st->alias[f][m] = NULL; }
        /* Guarded the way CFT_ADOPT guards: publish_state points these
         * at the engine's own csx and csv, and freeing those would take
         * the engine down. Unreachable while the early return above
         * holds - a published state has st->x == w.x - and one
         * comparison is cheaper than depending on that. */
        if (st->alias_csx != w.csx) cft_ias15_release(st, st->alias_csx);
        if (st->alias_csv != w.csv) cft_ias15_release(st, st->alias_csv);
        st->alias_csx = NULL;
        st->alias_csv = NULL;
        if (drop){
            st->hiwater_n_elem = 0;
            /* the mark WAS the archive's live count: the count before the
             * change, for a save between a change and a step */
            engine_hiwater_N = st->n_elem / 3;
        }
    }

    /* THE CLOCK AND STEPS (cft_ias15.h, appended 2026-11-02). The engine's
     * copies were not reset with the rest, so they are written here
     * rather than left to the step's "has it changed" guard.
     *
     * From the archive when it carried them: t, t_hi and t_lo, and dt
     * and dt_last, as the wide bytes the saving run's engine held. Until
     * then all five were rebuilt from REBOUND's binary64 r->t, r->dt and
     * r->dt_last_done, which loses whatever binary64 cannot carry - a
     * clock ulp at a fixed step, the trajectory at an adaptive one
     * (tools/check_checkpoint.py's sweep and adaptive sequence).
     *
     * REBOUND's own field still wins wherever it disagrees with the wide
     * value's view, because that is what the step's guard does in an
     * uninterrupted run: a user's edit of r->t between the save and the
     * first step, REBOUND restoring r->dt after an exact finish, or
     * reb_simulation_integrate() zeroing r->dt_last_done each promote the
     * binary64 value there, and so they do here. Where nothing touched
     * them the view IS the field, and the wide value goes in whole.
     *
     * ORDER MATTERS: this must be the last write of the engine's clock
     * and steps before the first step, because put_t_f64(), put_dt_f64()
     * and put_dt_last_f64() rebuild them from binary64. After it, only
     * the step's guard calls them, and only where an uninterrupted run's
     * guard would too: a field changed under the view, or the view
     * invalidated by a particle added or removed, a refused force write
     * or a new binding - each of which truncates the uninterrupted run's
     * clock and steps to binary64 at the same moment.
     *
     * The negative controls for tools/check_checkpoint.py, one per half:
     * CFT_REBOUND_NO_CLOCK leaves the clock to binary64 and
     * CFT_REBOUND_NO_STEP the steps, and with either set a comparison
     * that still matches never tested that half. */
    {
        /* Carried: all five, each the format's width by its own length
         * (the check above refused a clock family present in part or at
         * another width, so this is all five or none). */
        int carried = st->t && st->t_hi && st->t_lo && st->dt && st->dt_last && st->t != w.t;
        for (int k = 0; carried && k < 5; k++) carried = st->clock_field_bytes[k] == width;
        double view;
        if (carried && !test_hook("CFT_REBOUND_NO_CLOCK", "rebuilds the wide clock from binary64")){
            memcpy(w.t, st->t, width);
            memcpy(w.t_hi, st->t_hi, width);
            memcpy(w.t_lo, st->t_lo, width);
            view = ias15_engine_get_t_f64();
            if (memcmp(&view, &r->t, sizeof view) != 0) ias15_engine_put_t_f64(r->t);
        }else{
            ias15_engine_put_t_f64(r->t);
        }
        if (carried && !test_hook("CFT_REBOUND_NO_STEP", "rebuilds the wide dt and dt_last from binary64")){
            ias15_engine_put_dt_wide(st->dt);
            view = ias15_engine_get_dt_f64();
            if (memcmp(&view, &r->dt, sizeof view) != 0) ias15_engine_put_dt_f64(r->dt);
            ias15_engine_put_dt_last_wide(st->dt_last);
            view = ias15_engine_get_dt_last_f64();
            if (memcmp(&view, &r->dt_last_done, sizeof view) != 0)
                ias15_engine_put_dt_last_f64(r->dt_last_done);
        }else{
            ias15_engine_put_dt_f64(r->dt);
            ias15_engine_put_dt_last_f64(r->dt_last_done);
        }
        /* Release what the loader allocated; publish_state() is about to
         * point all five at the engine's own, which must not be freed. */
        unsigned char **mine[5] = { &st->t, &st->t_hi, &st->t_lo, &st->dt, &st->dt_last };
        const unsigned char *eng[5] = { w.t, w.t_hi, w.t_lo, w.dt, w.dt_last };
        for (int k = 0; k < 5; k++){
            if (*mine[k] && *mine[k] != eng[k]) cft_ias15_release(st, *mine[k]);
            *mine[k] = NULL;
        }
        st->clock_bytes = 0;
        /* The identity that arrived is the WRITER's. publish_state()
         * replaces it with this run's, which produces what comes next;
         * cft_archive_probe() still reads the writer's from the file. */
        size_t own_bytes;
        const char *own = identity_text(&own_bytes);
        if (st->identity && st->identity != own) cft_ias15_release(st, st->identity);
        st->identity = NULL;
        st->identity_bytes = 0;
    }
    view_t = r->t; view_dt = r->dt; view_dt_last = r->dt_last_done;

    /* The wide x and v ARE the truth now, so the step must not
     * re-promote r->particles over them: that would round a binary256
     * restart back to binary64 in its first step. Publishing the view
     * the engine now holds is what makes the guard agree. */
    ias15_engine_get_xv_f64(view_x, view_v);
    view_valid = 1;
    size_t had;
    if (own_count || count_at_load(st, &had) || st->reread != 0){
        /* ...unless the state was saved between a count change and the
         * next step, or the caller changed the count after the load (only
         * at accurate = 0 by here; item 18) - even back to what it was -
         * or the archive says a re-read was pending when it was saved
         * (cft_reread, item 24: a removal and an add that left the count
         * where it was; a 2, a change saved at accurate = 1 that the state
         * did not take, reaches here only at accurate = 0, where it is the
         * same re-read - item 32): then the view is what the hooks left, invalid, at
         * the count before the change, and the first step's branch takes
         * the change from there (item 16, above), as the run that made it
         * did. */
        view_N = st->n_elem / 3;
        view_valid = 0;
    }
    count_at_load_drop(st);          /* adopted: the engine's from here */
    return 1;
}

/* epsilon, max_iter and the arithmetic form may change between steps -
 * the format may not. Applied on every step, so a user who edits the
 * state gets what they asked for rather than what the first step saw. */
static int sync_config(struct reb_simulation *r, struct cft_ias15_state *st){
    if (st->format != engine_fmt){
        refuse(r, "ias15_cft: this process opened the engine at %s and the format cannot "
                  "be changed afterwards (the Gauss-Radau constants are derived at that "
                  "format and every buffer is sized for its element width). Requested %s.",
               cft_format_name((cft_format)engine_fmt), cft_format_name((cft_format)st->format));
        return 0;
    }
    if (memcmp(&st->epsilon, &engine_eps, sizeof(double)) != 0){
        if (ias15_engine_set_epsilon_f64(st->epsilon) != 0){
            refuse(r, "ias15_cft: epsilon could not be set."); return 0; }
        engine_eps = st->epsilon;
    }
    if (st->max_iter != engine_max_iter){ ias15_engine_set_max_iter(st->max_iter); engine_max_iter = st->max_iter; }
    if (st->arith_fma != engine_arith_fma){ ias15_engine_set_arith_fma(st->arith_fma); engine_arith_fma = st->arith_fma; }
    return 1;
}

/* The engine bound to st at n bodies: the step's count, r->N, or - for an
 * add or remove hook adopting a loaded state at accurate = 1 (item 18's
 * option 1) - the count the particles had at the load. */
static int bind_engine_at(struct reb_simulation *r, struct cft_ias15_state *st, size_t n_bodies){
    if (engine_owner == st) return sync_config(r, st);
    if (engine_owner){
        refuse(r, "ias15_cft: another simulation is already using this integrator. The "
                  "engine in src/ias15_cft.c is one global instance (every buffer in it "
                  "is a file-scope static), so one simulation may use ias15_cft at a "
                  "time; free the other simulation first.");
        return 0;
    }
    if (!engine_ready){
        size_t cap = reserve_N > n_bodies ? reserve_N : n_bodies;
        /* A hook binds at the load's count, and the first step runs at
         * r->N, after the change: room for that too, as the first step's
         * own bind would have made had the hook not come first (item 26). */
        if ((size_t)r->N > cap) cap = (size_t)r->N;
        /* And for a loaded state's own count and mark, when its own fields
         * agree (the one check, without the digest no engine can give
         * yet): a state saved between a body-count change and the next step
         * holds the count before the change (round 6, R7, item 16), and an
         * archive's mark is REBOUND's N_allocated, which REBOUND resumes. */
        {
            char why[512];
            if (cft_ias15_holds_buffers(st) && check_as_filed(st, 0, 0, why, sizeof why) == CFT_CHECK_OK){
                size_t n = st->n_elem / 3;
                if (CFT_IAS15_HAS_MARK(st) && st->hiwater_n_elem / 3 > n) n = st->hiwater_n_elem / 3;
                if (n > cap && n <= CFT_MAX_BODIES) cap = n;
            }
        }
        const char *art = resolve_artifact();
        int orc = ias15_engine_open(st->format, art);
        if (orc == -4){
            /* The device opened and lacks the format, or the environment
             * asks for a route it does not publish or names a variable of
             * the door's that does not exist (src/ias15_cft.c,
             * engine_routes()). The engine's sentence says which: the
             * artifact, what it carries and what was asked. Nothing was
             * computed, and nothing will be. */
            refuse(r, "ias15_cft: %s", ias15_engine_error());
            return 0;
        }
        if (orc != 0){
            /* libcft's own sentence names the artifact first ("cft_open:
             * <artifact> names a device, and ..."), so the shim adds no
             * copy of the path; past the store's length it is cut here,
             * and marked, rather than by REBOUND (round 6, R7). */
            const char *why = cft_last_error() ? cft_last_error() : "";
            refuse(r, "ias15_cft: %.239s%s", why, strlen(why) > 239 ? "..." : "");
            return 0;
        }
        int shift = pc_tol_shift;
        if (shift < 0){
            shift = (st->format == CFT_FP128) ? 113 - 53
                  : (st->format == CFT_FP256) ? 237 - 53 : 0;
        }
        if (ias15_engine_alloc(cap, st->max_iter, st->arith_fma, 0, shift, 1) != 0){
            refuse(r, "ias15_cft: the engine could not be allocated for %zu bodies.", cap);
            return 0;
        }
        if (ias15_engine_set_epsilon_f64(st->epsilon) != 0){
            refuse(r, "ias15_cft: epsilon could not be set."); return 0;
        }
        engine_ready = 1;
        engine_fmt = st->format; engine_eps = st->epsilon;
        engine_max_iter = st->max_iter; engine_arith_fma = st->arith_fma;
    }else{
        /* The engine outlives the simulation that opened it; a later one
         * adopts it. sync_config decides what may still change. */
        if (!sync_config(r, st)) return 0;
    }
    if (n_bodies > ias15_engine_capacity()){
        refuse(r, "ias15_cft: %zu particles, but the engine was allocated for %zu. "
                  "Several of the step's scratch vectors are sized at their first use, "
                  "so call cft_ias15_reserve(N) before the first step.",
               n_bodies, ias15_engine_capacity());
        return 0;
    }
    if (ias15_engine_set_bodies(n_bodies) != 0){
        refuse(r, "ias15_cft: the engine refused %zu bodies.", n_bodies); return 0; }
    /* The first bind is REBOUND's first alloc: N_allocated is 0, so
     * 3N always exceeds it and the polynomial starts from zero. */
    ias15_engine_reset_state();
    engine_mx_seen = 0;              /* reset_state zeroes the engine's counter */
    engine_alias_live = 0;           /* a fresh binding carries no mark yet */
    /* A provisional mark. adopt_loaded_state raises it to the archive's
     * when the file carries one, which is the half of the checkpoint
     * corner that is not about the coefficients themselves. */
    engine_hiwater_N = n_bodies;
    view_alloc(ias15_engine_capacity());
    view_N = n_bodies;
    view_valid = 0;
    engine_owner = st;
    bind_stage = 1;
    if (!adopt_loaded_state(r, st)){ engine_owner = NULL; return 0; }
    publish(st);
    return 1;
}

static int bind_engine(struct reb_simulation *r, struct cft_ias15_state *st){
    return bind_engine_at(r, st, r->N);
}

/* ITEM 18'S OPTION 1 (round 6, R7; decision 16 - Logan, 2026-12-03 04:08:
 * carry it). At accurate = 1 a body-count change made after a load and
 * before the first step is carried. The add or remove hook that meets a
 * loaded wide state the engine has not adopted yet adopts it first, at the
 * count its particles had at the load, and then shifts or adds as it does in
 * a running simulation, so a save made after the change holds the changed
 * state (VR7's fourth look, note 1). Only when that can work, asked quietly
 * first: no other simulation holds the engine, the table refuses nothing,
 * the state's own count is its particles' at the load, and its own fields
 * pass the one check. Otherwise the hook notes the count at the load, as at
 * accurate = 0, and the first step says why the change is not carried:
 * *why_not is that reason (item 28), and a save before the step says the
 * change was not taken. Returns 1 having adopted it. */
static int adopt_early(struct reb_simulation *r, struct cft_ias15_state *st, size_t n_load, int *why_not){
    struct cft_support_ctx c;
    char why[512];
    *why_not = HOOK_NONE;
    if (!st->accurate || !cft_ias15_holds_buffers(st)) return 0;
    if (engine_owner && engine_owner != st){ *why_not = HOOK_OWNER; return 0; }
    if (support_refusal(r, st, &c)){ *why_not = HOOK_SUPPORT; return 0; }
    *why_not = HOOK_STATE;
    if (!n_load || st->n_elem != 3 * n_load) return 0;
    if (check_as_filed(st, 0, 3 * n_load, why, sizeof why) != CFT_CHECK_OK) return 0;
    /* Whatever adoption refuses - and it refuses before it moves the state,
     * the mark included (item 26) - is said at the first step, not here;
     * where it refused is kept, for the step to name (item 28). */
    hook_quiet = 1;
    bind_stage = 0;
    const int bound = bind_engine_at(r, st, n_load);
    hook_quiet = 0;
    *why_not = bound ? HOOK_NONE : bind_stage ? HOOK_STATE : HOOK_ENGINE;
    return bound;
}

/* A change made after a load that a hook did not carry: its count at the
 * load and why, for the first step; and cft_reread, which a save made
 * before that step carries - the re-read at accurate = 0 (item 24), a change
 * the state did not take at accurate = 1, which every load path refuses by
 * name (item 28; the lead's ruling: the hooks mark it at both settings). */
static void hook_not_carried(struct cft_ias15_state *st, size_t n_load, int why_not){
    count_at_load_note(st, n_load, why_not);
    reread_mark(st, 1);   /* 1, a re-read at accurate = 0; 2 at 1, a change not carried (item 32) */
}

/* ------------------------------------------------------------------ */
/* r->additional_forces, at every substage                             */
/* ------------------------------------------------------------------ */
/* REBOUND's IAS15 calls reb_simulation_update_acceleration(), not
 * gravity: simulation.c:643 is gravity followed by
 * r->additional_forces(r), and integrator_ias15.c calls it at :290 for
 * the step-start acceleration and again at :461 for each of the seven
 * Gauss-Radau nodes, reading particles[mk].ax straight back into at[]
 * at :467. The engine offers that seam as a callback over binary64
 * buffers (src/ias15_engine.h) because it may not include rebound.h;
 * this is the half that knows what a particle is.
 *
 * It lives here rather than in a src/cft_forces.c of its own for one
 * reason: a new object in src/ would have to be added to DROPIN_OBJ,
 * to PIC_OBJ and to the install rules, which is a larger edit to the
 * Makefile than the whole of this is to this file.
 *
 * THE USER'S FORCE IS EVALUATED AT BINARY64, even in a binary256 run.
 * r->particles are binary64 and they are the only interface REBOUND
 * offers a callback, so there is nowhere wider to hand the routine its
 * inputs or to take its answer back. Gravity stays wide; a component
 * the routine writes is binary64 from that node on. That is a real
 * ceiling of this feature and not a detail: docs and README belong to
 * the integrator, so it is stated here and in src/ias15_engine.h.
 *
 * ONLY ax/ay/az MAY BE WRITTEN, and a routine that writes anything else
 * is REFUSED rather than half-obeyed. This hook hands the routine the
 * node's x, v and a and reads back the accelerations; REBOUND hands it
 * the same particles and then goes on using ALL of them, through three
 * separate channels that are three different rules:
 *
 *   particles[].x  reb_integrator_ias15_step_try calls
 *                  reb_simulation_update_acceleration() at
 *                  integrator_ias15.c:296 and only afterwards, at :311,
 *                  snapshots x0/v0/a0 out of particles. So a position
 *                  the routine writes at the n = 0 call BECOMES the
 *                  step's initial condition; one written at a node is
 *                  overwritten by the next node's predictor.
 *   particles[].v  the same n = 0 channel, and a second one: REBOUND
 *                  refreshes particles[].v between nodes only when the
 *                  velocity predictor runs (:434), so with
 *                  force_is_velocity_dependent CLEAR a velocity written
 *                  at one node is still there at the next. Here every
 *                  node is handed the engine's own v, freshly rounded.
 *   particles[].m  REBOUND's gravity re-reads the masses at every node.
 *                  The shim sets them once per step.
 *
 * Measured on kepler over 200 steps, against this port running the same
 * routine: each channel moves 15 of the 21 compared values. Reproducing
 * all three faithfully is three mechanisms, and at a wide format the
 * first two cannot be reproduced at all - applying the write would mean
 * re-promoting x or v from binary64 and losing every tail, which is the
 * same loss the collision row refuses (hit_collision in
 * src/cft_supported.c). A partial emulation would be the silent
 * wrong-answer shape with extra steps, so the write is detected by
 * memcmp and named.
 *
 * THE TIMING, AND WHAT IS DONE ABOUT IT. The detection happens
 * mid-step: refuse() sets REB_STATUS_GENERIC_ERROR, and REBOUND's
 * driver only looks at the status at the top of its next loop - so by
 * then a whole step has been integrated with a routine whose writes
 * went nowhere. That answer must not reach the user, so the step is
 * DISCARDED: cft_ias15_step puts r->particles, r->t, r->dt and
 * r->dt_last_done back exactly as they were when it was entered and
 * invalidates the view. The refusal then keeps the invariant every
 * other refusal in this port has, the one tools/check_dropin.c's
 * refused() asserts - the integration stopped and the clock did not
 * move, nothing was computed - instead of being the one refusal that
 * leaves a number behind. */
static double force_t_beginning;   /* REBOUND's t_beginning for this step */
/* Set by the hook, read by the step, cleared by the step before it
 * starts: "the routine wrote something this port cannot carry". A
 * process-global for the same reason force_t_beginning is - the engine
 * is one global instance and the hook has nowhere else to put it. */
static int  force_refused;
static char force_refused_why[1024];   /* the longest message this file
                                        * formats; refuse()'s own buffer
                                        * is sized for it plus the prefix */

/* Which field of which particle changed, or NULL. The order is the
 * order they are reported in, and N comes first because a changed N
 * means r->particles may have been reallocated under us and nothing
 * below it may be read. */
static const char *force_write_found(struct reb_simulation *r, size_t N_in,
                                     const double *x, const double *v,
                                     const double *m, size_t *which){
    *which = 0;
    if (r->N != N_in) return "N";
    for (size_t i = 0; i < N_in; i++){
        const struct reb_particle *p = &r->particles[i];
        const double got[6] = { p->x, p->y, p->z, p->vx, p->vy, p->vz };
        static const char *names[6] = { "x", "y", "z", "vx", "vy", "vz" };
        for (int k = 0; k < 6; k++){
            const double *want = k < 3 ? &x[3*i + k] : &v[3*i + (k - 3)];
            /* memcmp and not !=, for the reason every comparison in
             * this file is memcmp: -0 and +0 compare equal under != and
             * REBOUND would carry the sign. */
            if (memcmp(&got[k], want, sizeof(double)) != 0){ *which = i; return names[k]; }
        }
        if (memcmp(&p->m, &m[i], sizeof(double)) != 0){ *which = i; return "m"; }
    }
    return NULL;
}

static void cft_force_hook(void *user, int n, double h_n, double dt,
                           const double *x, const double *v, double *a){
    struct reb_simulation *r = user;
    const size_t N = r->N;

    /* Already refused at an earlier node of this step. Do not call the
     * routine again - the step is going to be thrown away, and eight
     * copies of the same message per attempt is not a better diagnostic
     * than one. `a` is left as the engine handed it over, which is the
     * wide gravity and nothing else. */
    if (force_refused) return;

    /* r->t at the node, as REBOUND's own binary64 expression:
     *     r->t = t_beginning + r->dt * h[n];      (integrator_ias15.c:408)
     * NOT the engine's wide clock rounded - the two differ in the last
     * bits, and a time-dependent force that saw a different time would
     * compute a different acceleration. h_n is the port's derived KH[n]
     * rounded to binary64, which tools/gen_constants.py checks is
     * REBOUND's h[] literal bit for bit. `dt` is the attempt's step and
     * not r->dt as it stood when this step began, because a rejected
     * attempt changes it and the node times move with it.
     *
     * n = 0 is the call at the top of the attempt, where REBOUND has
     * not touched r->t and it still holds t_beginning - which is also
     * what integrator_ias15.c:608 restores it to after the loop, so
     * writing it here is that restore for the next attempt. */
    const double dth = dt * h_n;
    r->dt = dt;
    r->t = n ? force_t_beginning + dth : force_t_beginning;

    for (size_t i = 0; i < N; i++){
        r->particles[i].x  = x[3*i]; r->particles[i].y  = x[3*i+1]; r->particles[i].z  = x[3*i+2];
        r->particles[i].vx = v[3*i]; r->particles[i].vy = v[3*i+1]; r->particles[i].vz = v[3*i+2];
        r->particles[i].ax = a[3*i]; r->particles[i].ay = a[3*i+1]; r->particles[i].az = a[3*i+2];
    }
    r->additional_forces(r);

    /* Everything but the accelerations must come back as it went in.
     * tmp_m is the masses this step handed the engine, which is what
     * REBOUND's gravity would have re-read at this node. */
    size_t i_bad = 0;
    const char *field = force_write_found(r, N, x, v, tmp_m, &i_bad);
    /* Both sentences fit REBOUND's message store whole at their widest
     * (src/cft_supported.c says why that matters; the arithmetic is in
     * round 6's R3 report). The long account of what REBOUND carries and
     * this port does not is the comment above cft_force_hook: a write at
     * the attempt's first call becomes the step's initial condition
     * (integrator_ias15.c:296, then :311), a velocity written at a node
     * survives to the next while force_is_velocity_dependent is clear
     * (:434), and gravity picks a mass up at the next node. */
    if (field && !strcmp(field, "N")){
        force_refused = 1;
        snprintf(force_refused_why, sizeof force_refused_why,
                 "the r->additional_forces routine changed the particle count from "
                 "%zu to %zu mid-step, which neither this port nor REBOUND's ias15 "
                 "can follow. Add and remove particles between steps. The step was "
                 "discarded.",
                 N, r->N);
        return;
    }
    if (field){
        force_refused = 1;
        snprintf(force_refused_why, sizeof force_refused_why,
                 "the r->additional_forces routine wrote r->particles[%zu].%s, which "
                 "REBOUND would carry into the step and this port cannot. Write only "
                 "ax, ay and az; edit particles in r->pre_timestep_modifications. The "
                 "step was discarded.",
                 i_bad, field);
        return;
    }

    for (size_t i = 0; i < N; i++){
        a[3*i] = r->particles[i].ax; a[3*i+1] = r->particles[i].ay; a[3*i+2] = r->particles[i].az;
    }
    /* The particles are deliberately left at the node, positions and
     * all: REBOUND leaves them there too until the end of step_try, and
     * the step below writes the accepted view over them afterwards. */
}

/* ------------------------------------------------------------------ */
/* The automatic archive's guard (round 6, R7, item 30; decision 17)    */
/* ------------------------------------------------------------------ */
/* WHERE A LONG IS 4 BYTES (Windows), REBOUND's simulationarchive.c works an
 * archive with long fseek and ftell and a stat() whose size is 32 bits. Past
 * 2^31 - 1 bytes its index stops short, so its "last" snapshot is an earlier
 * one, and its append finds no file (stat fails) and writes a new one over
 * the archive (MEASURED, R7's urgent-R7-rebound-2gib: a 2.18 GB archive
 * became a 56 MB file of one snapshot). Logan's decision 17: the drop-in
 * keeps REBOUND's AUTOMATIC archive below that size.
 *
 * WHEN REBOUND SAVES. READ, at the pin (simulation.c:392-459, 500-515):
 * reb_simulation_integrate() and reb_simulation_steps() run the user's
 * heartbeat, then { archive heartbeat; step; user's heartbeat } until done,
 * then synchronize and one more archive heartbeat. The archive heartbeat
 * (simulationarchive.c:379) saves at most once for each schedule it finds
 * set: _auto_interval against _next and t, _auto_walltime against _next
 * and walltime, _auto_step against _next_step and steps_done. So after a
 * step of this integrator and before its next one, at most 2 m saves are
 * made, m the schedules set: within a call, the heartbeat before the next
 * step; at a call's end, the heartbeat after its loop and the next call's
 * first.
 *
 * HOW BIG A SAVE IS. READ, simulationarchive.c:441-610 and binarydata.c's
 * reb_binarydata_diff(): an append adds the diff against the archive's
 * FIRST snapshot, an "end" field (16 + 4 bytes) and a blob (12). The diff
 * writes whole (16 + name + data) each field of the state that differs
 * from the first snapshot or is not in it, and for each field of the first
 * snapshot that the state lacks, its header and its name (16 + name). The
 * state's own stream (reb_binarydata_simulation_to_stream) is a 64-byte
 * header, the same fields whole, the end field and the blob. So an append
 * is at most that stream, less 64, plus V: the headers and names of every
 * field of the first snapshot, which guard_first_headers() reads from the
 * file by REBOUND's own walk.
 *
 * The heartbeat saves the state AFTER the step, and a step makes it larger
 * with no add: the first step publishes the wide state (before it,
 * REBOUND's writer skips every zero-length field), and the step after an
 * add or a remove publishes it at the new count, the high-water family
 * included (publish_state). So B, the bound, is the stream of the state as
 * it is, plus for each of this integrator's buffers what it may grow to by
 * the next publish (3N elements for the wide state, 3 max(mark, N) for the
 * alias family, one element for each of the clock's, the identity's
 * maximum), with a header and a name where it is absent now, plus V. Every
 * save before the next check is then at most B - 64.
 *
 * THE CHECK, before each step: S the archive's size in 64 bits, L the
 * limit. The step is taken only while S + 2 m B <= L, so that the saves
 * before the next step cannot pass L. Otherwise it is refused, by name,
 * and the automatic archive is stopped: its schedules are set to 0, so the
 * heartbeat after the refused step saves nothing. Stopped by its schedules
 * and not by its name, because the pin's heartbeat checks the name inside
 * (simulationarchive.c:380) and REBOUND's main (c3d71243) leaves that check
 * to its callers; with no schedule set, either saves nothing.
 *
 * WHAT IT DOES NOT SEE. A save the user calls. A call that takes no step,
 * whose heartbeat after the loop saves once. The first save of a call, when
 * it is due before the call's first step: a changed schedule (the setters
 * put _next at t or steps_done), a walltime schedule (always), a new
 * simulation saving to an existing archive, a resumed run whose saved
 * _next is behind t. No code of an integrator runs before that heartbeat,
 * so the guard cannot stop it. Below 2 GiB it appends and the guard refuses
 * at the next step; past 2 GiB REBOUND's stat() fails and the save REPLACES
 * the archive with one snapshot, which the guard then reads as a small
 * archive, and it does not refuse: it cannot tell (R7's
 * urgent-R7-guard-first-save, the lead's ruling). A change the user's
 * heartbeat makes other than an add (variational particles, names) is
 * measured at the next step, after the save it precedes.
 *
 * COST: B serialises the state, so it is not computed at every step. After
 * a check that allows, the next (L - S) / (2 m B) - 1 steps need none; a
 * change of the file, of the schedules, of N or of REBOUND's other counts,
 * or another simulation, forces one at the next step. An add checks at
 * once, from the last B and a bound for each body added, because a
 * heartbeat may add a body and then save before the next step. */
#define GUARD_LIMIT       2147483647LL
#define GUARD_TEST_LIMIT  1048576LL
static const struct cft_ias15_state *guard_st;   /* whose measurement */
static char        guard_file[512];               /* the file it was for */
static int         guard_modes;                   /* how many schedules */
static size_t      guard_N, guard_counts[3];       /* REBOUND's counts at it */
static int         guard_display;
static long long   guard_B;                       /* the bound it found */
static long long   guard_in_force;                /* the bound every save is held to now */
static uint64_t    guard_steps_left;              /* steps before the next check */
static const struct cft_ias15_state *guard_refused_st;   /* an add's refusal, said at the next step */
static struct { long long S, more, L; int cut; char tail[40]; } guard_why;   /* the refusal's numbers */

/* The limit, and whether the guard acts: where a long is 4 bytes, at
 * 2^31 - 1; and anywhere at 1 MiB when CFT_REBOUND_ARCHIVE_LIMIT=1, the
 * gate's test hook, which says so once on stderr. */
static long long guard_limit(int *active){
    static int said;
    const char *v = getenv("CFT_REBOUND_ARCHIVE_LIMIT");
    if (v && !strcmp(v, "1")){
        if (!said){
            fprintf(stderr, "cft-rebound: CFT_REBOUND_ARCHIVE_LIMIT is set: the automatic archive's limit "
                    "is %lld bytes, not %lld, on every platform (the archive guard's test hook; never set "
                    "it).\n", GUARD_TEST_LIMIT, GUARD_LIMIT);
            fflush(stderr);
            said = 1;
        }
        *active = 1;
        return GUARD_TEST_LIMIT;
    }
    *active = sizeof(long) < 8;
    return GUARD_LIMIT;
}
static int guard_modes_of(const struct reb_simulation *r){
    return (r->simulationarchive_auto_interval != 0.) + (r->simulationarchive_auto_walltime != 0.)
         + (r->simulationarchive_auto_step != 0);
}
/* REBOUND's counts of what else its stream carries at a variable length. */
static void guard_counts_of(const struct reb_simulation *r, size_t c[3], int *display){
    c[0] = r->N_var;
    c[1] = r->N_var_config;
    c[2] = r->N_name_list;
    *display = r->display_settings != NULL;
}
/* The archive's size in 64 bits; 0 when there is none yet. */
static long long guard_file_size(const char *name){
#ifdef _WIN32
    struct _stat64 s;
    return _stat64(name, &s) == 0 ? (long long)s.st_size : 0;
#else
    struct stat s;
    return stat(name, &s) == 0 ? (long long)s.st_size : 0;
#endif
}
/* V: the header and the name of every field of the archive's first
 * snapshot, read as REBOUND's append reads them (simulationarchive.c:
 * 444-466). 0 with no file, and when that walk fails, since REBOUND's
 * append then saves nothing. */
static long long guard_first_headers(const char *file){
    FILE *f = fopen(file, "rb");
    if (!f) return 0;
    long long v = 0;
    struct reb_binarydata_field fl;
    char name[REB_STRING_SIZE_MAX];
    if (fseek(f, 64, SEEK_SET)){ fclose(f); return 0; }
    for (;;){
        if (fread(&fl, sizeof fl, 1, f) != 1 || fl.size_name == 0 || fl.size_name > REB_STRING_SIZE_MAX
            || fread(name, (size_t)fl.size_name, 1, f) != 1){ v = 0; break; }
        name[fl.size_name - 1] = '\0';
        if (!strcmp(name, "end")) break;
        v += (long long)(sizeof fl + fl.size_name);
        if (fl.size_data > (uint64_t)LONG_MAX || fseek(f, (long)fl.size_data, SEEK_CUR)){ v = 0; break; }
    }
    fclose(f);
    return v;
}
/* What this integrator's buffers may add to the state's stream by the next
 * publish: each up to its largest length at this count, and a header and
 * a name, as output_fields_from_list() forms it, for each absent now. */
static long long guard_growth(const struct reb_simulation *r, const struct cft_ias15_state *st){
    const long long w = (long long)cft_format_size((cft_format)st->format);
    const long long n3 = 3LL * (long long)r->N;
    long long hi3 = 3LL * (long long)(engine_hiwater_N > r->N ? engine_hiwater_N : r->N);
    if ((long long)st->hiwater_n_elem > hi3) hi3 = (long long)st->hiwater_n_elem;
    const size_t pre = strlen("integrator.") + strlen(r->integrator.name) + 1;
    long long g = 0;
    for (const struct reb_binarydata_field_descriptor *d = cft_ias15_field_descriptor_list; d->name[0]; d++){
        if (d->dtype != REB_POINTER) continue;
        const long long now = (long long)(*(const size_t *)((const char *)st + d->offset_N) * d->element_size);
        long long most;
        if (CFT_IN_LENGTHS(blob_bytes, d->offset_N))             most = n3 * w;
        else if (CFT_IN_LENGTHS(alias_bytes, d->offset_N))       most = hi3 * w;
        else if (CFT_IN_LENGTHS(clock_field_bytes, d->offset_N)) most = w;
        else if (d->offset_N == CFT_OFF(identity_bytes))         most = IAS15_ENGINE_IDENTITY_MAX;
        else                                                     most = (n3 > hi3 ? n3 : hi3) * w;
        if (now > 0) g += most > now ? most - now : 0;
        else         g += (long long)(sizeof(struct reb_binarydata_field) + pre + strlen(d->name) + 1) + most;
    }
    return g;
}
/* B: the state's stream now, what this integrator's buffers may add to it
 * by the next publish, and V. */
static long long guard_measure(struct reb_simulation *r, const struct cft_ias15_state *st, const char *file){
    char *buf = NULL;
    size_t n = 0;
    reb_binarydata_simulation_to_stream(r, &buf, &n);
    if (buf) reb_free(buf);                         /* REBOUND's allocation */
    return (long long)n + guard_growth(r, st) + guard_first_headers(file);
}
/* What one add may grow the stream by before the next measurement: a
 * particle, three elements of each wide and alias buffer, and a header and
 * a name should the particles be a new field. */
static long long guard_per_body(const struct cft_ias15_state *st){
    const long long w = (long long)cft_format_size((cft_format)st->format);
    return (long long)sizeof(struct reb_particle) + (long long)(CFT_N_BLOBS + CFT_N_ALIAS_BLOBS) * 3 * w
         + (long long)sizeof(struct reb_binarydata_field) + REB_STRING_SIZE_MAX;
}
static void guard_record(const struct reb_simulation *r, const struct cft_ias15_state *st, const char *file,
                         int m, long long B){
    guard_st = st;
    guard_modes = m;
    guard_N = r->N;
    guard_counts_of(r, guard_counts, &guard_display);
    guard_B = B;
    guard_in_force = B;
    const size_t l = strlen(file);
    snprintf(guard_file, sizeof guard_file, "%s", l < sizeof guard_file ? file : "");
}
static int guard_same(const struct reb_simulation *r, const struct cft_ias15_state *st, const char *file, int m){
    size_t c[3];
    int display;
    guard_counts_of(r, c, &display);
    return guard_st == st && guard_modes == m && guard_N == r->N && !memcmp(c, guard_counts, sizeof c)
        && guard_display == display && strlen(file) < sizeof guard_file && !strcmp(guard_file, file);
}
/* The refusal: its numbers kept, the automatic archive stopped. */
static void guard_stop(struct reb_simulation *r, const char *file, long long S, long long more, long long L){
    const size_t l = strlen(file);
    guard_why.S = S;
    guard_why.more = more;
    guard_why.L = L;
    guard_why.cut = l > 32;
    snprintf(guard_why.tail, sizeof guard_why.tail, "%s", l > 32 ? file + l - 32 : file);
    r->simulationarchive_auto_interval = 0.;
    r->simulationarchive_auto_walltime = 0.;
    r->simulationarchive_auto_step = 0;
    guard_st = NULL;
    guard_file[0] = '\0';
    guard_steps_left = 0;
}
static void guard_refuse(struct reb_simulation *r){
    refuse(r, "ias15_cft: automatic archive %s%.32s is %lld bytes, and the next saves add up to %lld, "
              "past %lld. It is stopped: save to a new archive, or run where a long is 64 bits.",
           guard_why.cut ? "..." : "", guard_why.tail, guard_why.S, guard_why.more, guard_why.L);
}
/* Whether the saves before the next step stay within the limit; when they
 * may not, the archive is stopped and 0 returned. */
static int guard_ok(struct reb_simulation *r, const struct cft_ias15_state *st){
    const char *file = r->simulationarchive_filename;
    if (!file) return 1;
    const int m = guard_modes_of(r);
    if (!m) return 1;
    if (guard_steps_left > 0 && guard_same(r, st, file, m)){
        guard_steps_left--;
        return 1;
    }
    int active;
    const long long L = guard_limit(&active);
    if (!active){
        guard_record(r, st, file, m, 0);
        guard_steps_left = 1000000;
        return 1;
    }
    const long long S = guard_file_size(file), B = guard_measure(r, st, file);
    if (S <= L - 2LL * m * B){
        guard_record(r, st, file, m, B);
        guard_steps_left = B > 0 ? (uint64_t)((L - S) / (2LL * m * B)) - 1 : 0;
        return 1;
    }
    guard_stop(r, file, S, 2LL * m * B, L);
    return 0;
}
/* An add makes the next save larger, and a heartbeat may make that save
 * before the next step, so an add checks at once: from the last B and a
 * bound for each body since, or a measurement when there is none. A hook
 * cannot raise a refusal (item 26), so the archive is stopped here and the
 * refusal said at the next step. */
static void guard_after_add(struct reb_simulation *r, const struct cft_ias15_state *st){
    const char *file = r->simulationarchive_filename;
    if (!file) return;
    const int m = guard_modes_of(r);
    if (!m) return;
    guard_steps_left = 0;                           /* the next step measures */
    int active;
    const long long L = guard_limit(&active);
    if (!active || guard_refused_st) return;
    long long B;
    if (guard_st == st && guard_modes == m && r->N >= guard_N && strlen(file) < sizeof guard_file
        && !strcmp(guard_file, file)){
        size_t c[3];
        int display;
        guard_counts_of(r, c, &display);
        B = !memcmp(c, guard_counts, sizeof c) && display == guard_display
          ? guard_B + (long long)(r->N - guard_N) * guard_per_body(st) : -1;
    } else B = -1;
    if (B < 0){
        B = guard_measure(r, st, file);
        guard_record(r, st, file, m, B);
    }
    guard_in_force = B;
    const long long S = guard_file_size(file);
    if (S <= L - 2LL * m * B) return;
    guard_stop(r, file, S, 2LL * m * B, L);
    guard_refused_st = st;
}
/* The bound every save is held to now, or -1 when the guard holds none:
 * for tests/gate_real.c's sequence 21, which measures each save against it. */
long long cft_ias15_archive_guard_bound(void){
    return guard_st ? guard_in_force : -1;
}

/* ------------------------------------------------------------------ */
/* The step                                                            */
/* ------------------------------------------------------------------ */
static void cft_ias15_step(struct reb_simulation *r, void *p){
    struct cft_ias15_state *st = p;

    r->gravity_ignore_terms = REB_GRAVITY_IGNORE_TERMS_NONE;   /* as REBOUND's ias15 step does */

    if (!supported(r, st)) return;

    /* The automatic archive's guard (item 30): before any step after which
     * REBOUND's heartbeat could save past the limit. */
    if (guard_refused_st == st){                    /* an add stopped it */
        guard_refused_st = NULL;
        guard_refuse(r);
        return;
    }
    if (!guard_ok(r, st)){
        guard_refuse(r);
        return;
    }

    if (r->N == 0){                 /* REBOUND's own empty branch, verbatim */
        r->t += r->dt;
        r->dt_last_done = r->dt;
        return;
    }
    if (!bind_engine(r, st)) return;

    /* the body count changed under us: did_add_particle /
     * will_remove_particle set view_valid to 0 and the state was
     * invalidated there. Re-size and start the polynomial again. */
    if (view_N != r->N){
        if (r->N > ias15_engine_capacity()){
            refuse(r, "ias15_cft: the simulation grew to %zu particles and the engine was "
                      "allocated for %zu. Call cft_ias15_reserve(N) before the first step.",
                   r->N, ias15_engine_capacity());
            return;
        }
        /* REBOUND does not move its coefficient levels when the count
         * changes; it re-reads them at the new stride, because all
         * seven share one buffer that dpcast() slices at the current
         * N3. Here they are seven allocations, so that reading is
         * performed - before set_bodies, while the old count is still
         * the engine's. At accurate = 1 the state was already shifted
         * in will_remove_particle and must not be re-read. */
        if (!st->accurate) ias15_engine_alias_resize(r->N);
        if (ias15_engine_set_bodies(r->N) != 0){
            refuse(r, "ias15_cft: the engine refused %zu bodies.", r->N); return; }
        /* And zero only past the high-water mark, which is what
         * REBOUND's `if (N3 > N_allocated)` amounts to: realloc_dp7
         * zeroes the whole array, and nothing below the mark does.
         *
         * At accurate = 1 nothing is zeroed (round 6, R7, item 15): the
         * add hook has already given the new body a slot of zeros and the
         * promotion of what was added (ias15_engine_add_body), and every
         * other body keeps its polynomial, as at a removal. The mark still
         * rises, because it is REBOUND's N_allocated: what the archive
         * carries as cft_hiwater_n_elem, and what an accurate = 0 step
         * after a later change compares against. */
        if (r->N > engine_hiwater_N){
            if (!st->accurate){
                ias15_engine_reset_state();
                engine_mx_seen = 0;      /* reset_state zeroes the engine's counter */
            }
            engine_hiwater_N = r->N;
        }
        view_N = r->N;
        /* The view says what was rebuilt from binary64 below, and the
         * hooks have already said it: at accurate = 0 an add or a removal
         * invalidated it, so x, v, the clock and both steps are promoted
         * from r->particles, r->t, r->dt and r->dt_last_done - REBOUND's
         * behaviour, and at accurate = 0 not one bit of it moves here. At
         * accurate = 1 a removal shifted the wide state AND the view
         * (cft_ias15_will_remove_particle), and an add gave the new body
         * its own slot and its view (cft_ias15_did_add_particle), so the
         * view still describes the state; invalidating it again rebuilt
         * the wide clock, the exact-time pair and both steps from binary64
         * at every merge (ROADMAP item 7, measured by round 6's R3) and
         * every body at every add (R7). The guard below still promotes
         * whatever REBOUND did change - a merged survivor's coordinates,
         * an r->t the driver rewrote - and since 1.0 only that. */
        if (!st->accurate) view_valid = 0;
        publish(st);
    }

    const size_t N = r->N, N3 = 3 * N;

    /* --- masses and G, every step: cheap, and a user may change them - */
    for (size_t i = 0; i < N; i++) tmp_m[i] = r->particles[i].m;
    ias15_engine_set_masses_f64(tmp_m);
    ias15_engine_set_G_f64(r->G);
    /* Set every step for the same reason G and the masses are: a user
     * may change it between steps and should get what they asked for
     * rather than what the first step saw. */
    ias15_engine_set_softening_f64(r->softening);
    ias15_engine_set_min_dt_f64(st->min_dt);
    ias15_engine_set_adaptive_mode(st->adaptive_mode);
    /* And the three settings of the SUM, read where REBOUND's gravity
     * reads them - after the line at the top of this function that
     * writes NONE over gravity_ignore_terms, because that line is
     * reb_integrator_ias15_step() (integrator_ias15.c:875) and gravity
     * runs downstream of it. So r->gravity_ignore_terms is always NONE
     * by the time it is passed here, which is exactly what REBOUND's
     * IAS15 computes; it is read rather than hard-coded so that the
     * port follows the field rather than a claim about it. */
    ias15_engine_set_active(r->N_active, r->testparticle_type,
                            (int)r->gravity_ignore_terms);

    /* --- the particles ------------------------------------------------
     * The wide state is the truth. A component of r->particles is
     * promoted only where it differs, bit for bit, from the view this
     * integrator last wrote into it - which happens wherever the user, a
     * pre_timestep_modifications callback or REBOUND's merge edited a
     * coordinate - and then only that component: every other keeps its
     * wide value (round 6, R7, item 15; until 1.0 one changed component
     * re-promoted every body's x and v, so a merge or one write between
     * steps truncated the whole state to binary64 at a wide format).
     * Without a valid view - the first step, a new binding, a count
     * change at accurate = 0, a discarded step - every component is
     * promoted, as REBOUND's step re-reads every particle. At CFT_FP64
     * the two paths are the same bits, so the equivalence gate cannot
     * tell them apart; at CFT_FP128 and above, re-reading a view that
     * nobody touched would truncate the run to binary64 once a step,
     * which is exactly the mistake this guard exists to avoid. */
    for (size_t i = 0; i < N; i++){
        tmp_x[3*i] = r->particles[i].x; tmp_x[3*i+1] = r->particles[i].y; tmp_x[3*i+2] = r->particles[i].z;
        tmp_v[3*i] = r->particles[i].vx; tmp_v[3*i+1] = r->particles[i].vy; tmp_v[3*i+2] = r->particles[i].vz;
    }
    if (!view_valid)
        ias15_engine_put_xv_f64(tmp_x, tmp_v);
    else if (!same_bits(tmp_x, view_x, N3) || !same_bits(tmp_v, view_v, N3))
        ias15_engine_put_xv_changed_f64(tmp_x, view_x, tmp_v, view_v);

    /* --- the clock and the step ---------------------------------------
     * r->dt is REBOUND's, and the driver rewrites it to land exactly on
     * tmax when exact_finish_time is 1; r->dt_last_done is reset to 0 at
     * the top of every reb_simulation_integrate(), which is what tells
     * step_try not to predict e and b after a first-attempt rejection.
     * Both are adopted whenever they differ from what we last wrote. */
    if (!view_valid || memcmp(&r->t, &view_t, sizeof(double)) != 0)
        ias15_engine_put_t_f64(r->t);
    if (!view_valid || memcmp(&r->dt, &view_dt, sizeof(double)) != 0)
        ias15_engine_put_dt_f64(r->dt);
    if (!view_valid || memcmp(&r->dt_last_done, &view_dt_last, sizeof(double)) != 0)
        ias15_engine_put_dt_last_f64(r->dt_last_done);

    /* --- the force hook ------------------------------------------------
     * Registered every step, for the same reason G and the masses are
     * set every step: a user may attach or detach a routine between
     * steps, or flip force_is_velocity_dependent, and should get what
     * they asked for rather than what the first step saw. A NULL
     * routine removes the hook, so the no-force path costs one test of
     * a null pointer per Gauss-Radau node and nothing else. */
    force_t_beginning = r->t;
    force_refused = 0;
    ias15_engine_set_force_hook(r->additional_forces ? cft_force_hook : NULL, r,
                                r->force_is_velocity_dependent != 0);

    /* Enough of the entry state to put the simulation back if the
     * routine turns out to write something this port cannot carry. The
     * hook can only detect that mid-step, so the step runs to the end
     * and is then thrown away - see cft_force_hook's header for why
     * that, rather than handing the user a number the routine's writes
     * never reached. x, v and m are already in tmp_x, tmp_v and tmp_m;
     * only the accelerations need a copy, and it is taken under the
     * hook so the no-force path goes on paying nothing. */
    const double t_entry = r->t, dt_entry = r->dt, dtl_entry = r->dt_last_done;
    if (r->additional_forces)
        for (size_t i = 0; i < N; i++){
            tmp_a[3*i] = r->particles[i].ax;
            tmp_a[3*i+1] = r->particles[i].ay;
            tmp_a[3*i+2] = r->particles[i].az;
        }

    /* --- one accepted step -------------------------------------------- */
    double dt_done = 0;
    ias15_engine_step(&dt_done);

    if (force_refused){
        /* Put back what the routine left at a Gauss-Radau node, and the
         * clock the hook moved, so that nothing of this step survives.
         * The engine's wide state HAS advanced; view_valid = 0 is what
         * makes a caller that clears the status and steps again
         * re-promote from r->particles rather than continue from a
         * half-finished step it was never shown. */
        const size_t n_back = N < r->N ? N : r->N;   /* a routine that changed
                                                      * the count is refused too,
                                                      * and there is nothing to
                                                      * put the extra ones back to */
        for (size_t i = 0; i < n_back; i++){
            r->particles[i].x = tmp_x[3*i]; r->particles[i].y = tmp_x[3*i+1]; r->particles[i].z = tmp_x[3*i+2];
            r->particles[i].vx = tmp_v[3*i]; r->particles[i].vy = tmp_v[3*i+1]; r->particles[i].vz = tmp_v[3*i+2];
            r->particles[i].ax = tmp_a[3*i]; r->particles[i].ay = tmp_a[3*i+1]; r->particles[i].az = tmp_a[3*i+2];
            r->particles[i].m = tmp_m[i];
        }
        r->t = t_entry; r->dt = dt_entry; r->dt_last_done = dtl_entry;
        view_valid = 0;
        /* and swallow the non-convergences of the step being thrown
         * away, so they are neither counted now nor attributed to the
         * next step that folds. */
        engine_mx_seen = ias15_engine_max_exceeded();
        refuse(r, "ias15_cft: %s", force_refused_why);
        return;
    }

    /* After the discard above, deliberately. A step that is thrown
     * away must not leave a non-convergence behind - and must not
     * leave one for a LATER step to pick up either, which is what
     * returning without touching engine_mx_seen would do, since it is
     * a high-water mark against the engine's process-global counter.
     * The discard swallows the delta; this folds only what a step
     * that actually happened produced. */
    /* REBOUND counts a corrector that ran out of passes and warns once
     * at ten. The engine's counter is the process's; the state's is this
     * simulation's, monotonic, and archived. */
    fold_max_exceeded(r, st);

    /* --- the binary64 view -------------------------------------------- */
    ias15_engine_get_xv_f64(view_x, view_v);
    ias15_engine_get_a_f64(tmp_a);
    for (size_t i = 0; i < N; i++){
        r->particles[i].x = view_x[3*i]; r->particles[i].y = view_x[3*i+1]; r->particles[i].z = view_x[3*i+2];
        r->particles[i].vx = view_v[3*i]; r->particles[i].vy = view_v[3*i+1]; r->particles[i].vz = view_v[3*i+2];
        r->particles[i].ax = tmp_a[3*i]; r->particles[i].ay = tmp_a[3*i+1]; r->particles[i].az = tmp_a[3*i+2];
    }
    r->t = ias15_engine_get_t_f64();
    r->dt = ias15_engine_get_dt_f64();
    r->dt_last_done = dt_done;
    view_t = r->t; view_dt = r->dt; view_dt_last = r->dt_last_done;
    view_valid = 1;
    publish(st);
}

/* ------------------------------------------------------------------ */
/* create / free / the particle hooks                                  */
/* ------------------------------------------------------------------ */
/* REBOUND's create() takes no arguments - it cannot see r, and so it
 * cannot see r->N. Everything that depends on the body count is
 * therefore allocated at the first step, which is the first moment the
 * particle count is knowable. */
static void *cft_ias15_create(void){
    struct cft_ias15_state *st = calloc(1, sizeof *st);
    if (!st) return NULL;
    st->epsilon = 1e-9;              /* REBOUND's default */
    st->min_dt = 0.0;
    st->adaptive_mode = 2;           /* PRS23 */
    st->format = CFT_FP64;
    st->max_iter = 0;                /* 0 = the default for the format the
                                      * caller is about to choose; resolved
                                      * on the first step */
    st->arith_fma = 0;               /* REBOUND's sequence of roundings */
    st->E = 1;
    st->iterations_max_exceeded = 0; /* REBOUND's, per simulation and monotonic */
    st->hiwater_n_elem = 0;          /* the mark is the live count until it is not */
    st->provenance = CFT_PROV_NONE;  /* this run is its own origin */
    snprintf(st->cft_abi, sizeof st->cft_abi, "%u.%u",
             (unsigned)(cft_abi_version() >> 16), (unsigned)(cft_abi_version() & 0xffff));
    /* No version until this build publishes a wide state - the first step
     * does, and a promotion - which sets CFT_ARCHIVE_VERSION. So a save
     * before the first step says 0, and a load of an archive from before
     * 1.0, which carries none, leaves 0 here: that is how REBOUND's own
     * load, which runs no code of this library's until the first step,
     * tells such an archive from one of 1.0's (round 6, R7, item 19). Until
     * item 19 this was CFT_ARCHIVE_VERSION, and the two could not be told
     * apart on that path. */
    st->archive_version = 0;
    /* No re-read pending, and the field in every save from here on, this
     * one before the first step included (item 24). */
    st->reread = 0;
    return st;
}

static void cft_ias15_free(void *p){
    struct cft_ias15_state *st = p;
    if (!st) return;
    count_at_load_drop(st);
    /* The archive guard's countdown and any refusal it kept are this
     * simulation's (item 30). The guard knows a simulation by its state's
     * address, and the next state can be allocated where this one was:
     * MEASURED at fp256, a resumed run and a new simulation on the same
     * archive inherited a countdown and skipped their first check, and
     * neither was refused. */
    if (guard_st == st){
        guard_st = NULL;
        guard_file[0] = '\0';
        guard_steps_left = 0;
    }
    if (guard_refused_st == st) guard_refused_st = NULL;
    const int was_owner = (engine_owner == st);
    if (engine_owner == st){
        /* The engine's buffers are the process's and stay allocated;
         * releasing ownership is what lets the next simulation adopt
         * them. The state's blobs point into them and must not be
         * freed here. */
        engine_owner = NULL;
        view_valid = 0;
        view_N = 0;
        /* The hook holds the simulation that is being freed. Nothing
         * would call it - every step re-registers before it steps - but
         * a dangling pointer in a process-global is not something to
         * leave lying around for the next simulation to adopt. */
        if (ias15_engine_is_open()) ias15_engine_set_force_hook(NULL, NULL, 0);
    }else{
        /* Never bound, so any buffer it holds is one REBOUND's loader
         * allocated, or a promotion's (cft_ias15_own_alloc()) - see
         * adopt_loaded_state for why those are the only ways a non-owner
         * has one. Releasing them here, each to the heap it came from,
         * is what keeps a probe-and-discard load from leaking the whole
         * wide state; the blobs, the alias family, the clock and steps
         * and the identity alike. An owner's point into the engine and
         * must not be freed; adopt_loaded_state NULLs each loaded one as
         * it copies it in, so an owner has none of its own. */
        cft_ias15_release_all(st);
    }
    (void)was_owner;
    free(st);
}

/* Adding or removing a particle, at accurate = 0, invalidates the view:
 * the next step resizes the engine and re-promotes every coordinate
 * from r->particles.
 *
 * What happens to the polynomial is REBOUND's, in both directions.
 * Past the high-water mark reb_integrator_ias15_alloc() reallocates
 * and realloc_dp7 zeroes the whole array, which the step reproduces
 * with reset_state. Below the mark REBOUND reallocates nothing and
 * re-reads its seven levels at the new stride, which the step
 * reproduces with ias15_engine_alias_resize. So the binary64 gate's
 * add-a-particle case and its merge case are both bit-identical, and
 * for the same reason: the behaviour is performed, not guessed at.
 *
 * At a wide format accurate = 0 still costs the survivors their wide
 * coordinates, because after the shift the only thing describing them
 * is the binary64 view. Nothing is lost at CFT_FP64, where the view is
 * the state. Above it, set state->accurate = 1: a removal shifts the
 * wide state itself, and an add (round 6, R7, item 15) gives the new
 * body a slot of its own - zeros, and the promotion of what was added -
 * and leaves every other body, the clock and both steps as they were.
 *
 * ONLY FOR THE ENGINE'S OWNER (round 6, R7; VR3 found it). The view
 * and the engine are the process's, and these hooks fire for every
 * simulation using this integrator - including one built, filled and
 * never stepped while another runs, which until 1.0 invalidated the
 * running one's view and truncated its x, v and clock to binary64 at its
 * next step (VR3 MEASURED 40 of 40 steps differing). A simulation that
 * is not the owner has nothing here to change: its first step binds the
 * engine, and a new binding starts from an invalid view. If it holds a
 * loaded wide state, the count its particles had at the load is recorded
 * for that first step (count_at_load above; items 18 and 19). */
static void did_add_particle(struct reb_simulation *r, struct cft_ias15_state *st){
    if (engine_owner != st){
        if (!cft_ias15_holds_buffers(st) || r->N < 1) return;
        /* REBOUND has appended it, so the count before it is one less. At
         * accurate = 1 the loaded state is adopted first, at that count, and
         * the add taken below as in a running simulation (item 18's option
         * 1); otherwise the count is noted for the first step, and cft_reread
         * marked (hook_not_carried(), items 24 and 28). */
        int why_not;
        if (!adopt_early(r, st, r->N - 1, &why_not)){ hook_not_carried(st, r->N - 1, why_not); return; }
    }
    if (st->accurate && engine_ready && r->N >= 1 && r->N <= ias15_engine_capacity()){
        /* REBOUND appended it: particle.c's reb_simulation_add() writes
         * r->particles[r->N] and then increments N, then calls this. */
        const size_t k = r->N - 1;
        const struct reb_particle *p = &r->particles[k];
        const double xs[3] = { p->x, p->y, p->z }, vs[3] = { p->vx, p->vy, p->vz };
        if (ias15_engine_add_body(k, xs, vs) == 0){
            /* The new body's view is what it was added with, exactly
             * (binary64 is a subset of the wide format), so the step's
             * guard sees nothing to promote, there or anywhere. */
            memcpy(&view_x[3*k], xs, sizeof xs);
            memcpy(&view_v[3*k], vs, sizeof vs);
            /* And a checkpoint saved now carries the add (round 6, R7,
             * item 16): the mark rises here, as the next step's branch
             * would raise it - REBOUND's N_allocated rises inside its own
             * add - and the state is published at the new count, so the
             * next step has no count change left to take. */
            if (r->N > engine_hiwater_N) engine_hiwater_N = r->N;
            view_N = r->N;
            publish(st);
            return;
        }
    }
    view_valid = 0;
    reread_mark(st, 1);              /* a save before the next step says it (item 24) */
}
/* The add itself, then the archive guard's check of the larger snapshot
 * (item 30), whichever way the add was taken. */
static void cft_ias15_did_add_particle(struct reb_simulation *r){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    if (!st) return;
    did_add_particle(r, st);
    guard_after_add(r, st);
}

static void cft_ias15_will_remove_particle(struct reb_simulation *r, size_t index){
    /* REBOUND calls this BEFORE its own range check, so an index past
     * the end arrives here and is then refused without a particle ever
     * being removed (particle.c: the hook, then `if (index >= r->N)`).
     * Both built-in integrators that implement this hook guard against
     * it and so does this one: acting on it would shift the state for a
     * removal that never happened. */
    if (!r || index >= r->N) return;

    struct cft_ias15_state *st = cft_ias15_get_state(r);
    if (!st) return;
    if (engine_owner != st){                        /* not the engine's: see above */
        if (!cft_ias15_holds_buffers(st)) return;
        /* Before the removal, so the count is still the load's. At accurate
         * = 1 the loaded state is adopted first, at that count, and the
         * removal taken below as in a running simulation (item 18's option
         * 1); otherwise the count is noted for the first step, and cft_reread
         * marked (hook_not_carried(), items 24 and 28). */
        int why_not;
        if (!adopt_early(r, st, r->N, &why_not)){ hook_not_carried(st, r->N, why_not); return; }
    }
    if (st->accurate && engine_ready){
        /* Shift the wide state with the particles, so each survivor
         * keeps its own polynomial. Not what REBOUND does. */
        if (ias15_engine_remove_body(index) == 0){
            /* REBOUND removes the particle when this returns, so the
             * engine's count is set to the one to come here, and the state
             * published at it: a checkpoint saved before the next step -
             * REBOUND's own snapshot at the top of the next iteration,
             * after a collision merged two bodies, is one - carries the
             * removal (round 6, R7, item 16). The next step's branch would
             * have set the same count; it now has nothing to do. The last
             * body has no count to go to, and keeps the old way. */
            if (r->N > 1 && ias15_engine_set_bodies(r->N - 1) == 0){
                view_N = r->N - 1;
                ias15_engine_get_xv_f64(view_x, view_v);
                publish(st);
                return;
            }
            /* The view has to move with it, or the step compares
             * REBOUND's shifted particles against an unshifted view,
             * decides they changed, and re-promotes the whole vector -
             * which is the truncation this mode exists to avoid. */
            ias15_engine_get_xv_f64(view_x, view_v);
            return;
        }
    }
    view_valid = 0;
    reread_mark(st, 1);              /* a save before the next step says it (item 24) */
}

const struct reb_integrator cft_ias15_integrator = {
    .documentation =
        "IAS15 with every floating-point operation issued through libcft, the "
        "IEEE 754-2019 binary32/64/128/256 library of the cft-fp256 project, so "
        "that the same integrator runs at binary64, binary128 and binary256 with "
        "the same bits everywhere.\n\n"
        "At binary64 it is REBOUND's own IAS15 bit for bit: the sequence of "
        "roundings is integrator_ias15.c's, operation by operation. The wide "
        "state lives in struct cft_ias15_state; r->particles are the binary64 "
        "view of it, correctly rounded after every step, so every REBOUND "
        "output, callback and visualisation works unchanged.\n\n"
        "Set state->format to CFT_FP128 or CFT_FP256 for a wide run. Ghost boxes, "
        "boundaries, gravity modules other than REB_GRAVITY_BASIC, a custom "
        "gravity routine, r->map, variational particles and MEGNO are refused "
        "rather than approximated; the exact list is cft_support_rows in "
        "src/cft_supported.c, and every entry names itself when it refuses.\n\n"
        "Test particles are supported: set r->N_active to the number of massive "
        "bodies, with r->testparticle_type, and only an N_active greater than "
        "r->N is refused - REBOUND's own gravity loop reads past the end of "
        "r->particles there, so there is no behaviour to reproduce.\n\n"
        "Collisions and non-zero softening are supported, and were once on that "
        "list. Above binary64 a collision needs state->accurate = 1: a removal "
        "shifts r->particles, which are binary64, so at accurate = 0 the "
        "survivors would be re-promoted from them and lose every wide tail.\n\n"
        "r->additional_forces is called where REBOUND's IAS15 calls it: after "
        "gravity at the top of every step attempt and at each of the seven "
        "Gauss-Radau nodes, with r->t set to t_beginning + r->dt*h[n] and, when "
        "r->force_is_velocity_dependent is set, with the node's predicted "
        "velocities. THE ROUTINE MAY WRITE ax, ay AND az AND NOTHING ELSE. "
        "REBOUND goes on using a position, velocity or mass the routine leaves "
        "in r->particles - at the first call they become the step's initial "
        "condition - and this port reads back only the accelerations, so such a "
        "write is detected and refused, and the step it happened in is discarded. "
        "Edit coordinates from r->pre_timestep_modifications instead; REBOUND's "
        "own driver calls it between steps and this port carries it. The routine "
        "is evaluated at binary64 even in a wide run, because r->particles are "
        "binary64 and are the only interface REBOUND offers a callback: gravity "
        "stays wide, the user's force does not.",
    .step = cft_ias15_step,
    .synchronize = NULL,       /* IAS15 is not a DKD scheme; REBOUND's own is NULL too */
    .create = cft_ias15_create,
    .free = cft_ias15_free,
    .did_add_particle = cft_ias15_did_add_particle,
    .will_remove_particle = cft_ias15_will_remove_particle,
    .field_descriptor_list = cft_ias15_field_descriptor_list,
};

/* ------------------------------------------------------------------ */
/* The registration and the process-wide settings                      */
/* ------------------------------------------------------------------ */
static int registered;

/* One name (round 6, R7, item 8). The archive writes its fields under
 * "integrator.<name>." and every load reads them under
 * CFT_IAS15_INTEGRATOR_NAME, so a run registered under another name wrote
 * archives that its own load refused (R7a, MEASURED). And a second name is
 * a second custom registration, which REBOUND's scan does not survive (the
 * note in cft_ias15.h). So any other name is refused, before REBOUND is
 * asked, and nothing is registered. */
int cft_ias15_register(const char *name){
    if (!name) name = CFT_IAS15_INTEGRATOR_NAME;
    if (strcmp(name, CFT_IAS15_INTEGRATOR_NAME) != 0){
        fprintf(stderr, "cft_ias15_register: refusing \"%.64s\": this integrator registers only as \""
                CFT_IAS15_INTEGRATOR_NAME "\", the name its archives are written and read under.\n", name);
        fflush(stderr);
        return -1;
    }
    if (registered) return 0;                                   /* already done */
    reb_integrator_register(cft_ias15_integrator, CFT_IAS15_INTEGRATOR_NAME);
    registered = 1;
    return 0;
}

struct cft_ias15_state *cft_ias15_get_state(struct reb_simulation *r){
    if (!r || !r->integrator.name) return NULL;
    if (r->integrator.callbacks.step != cft_ias15_step) return NULL;
    return r->integrator.state;
}

int cft_ias15_default_max_iter(int format){
    /* REBOUND's 12 is right at binary64 and is part of what makes the
     * binary64 run REBOUND's own, bit for bit. Above it the measured
     * pass counts are 4-9 at binary128 and 10-20 at binary256
     * (docs/VALIDATION.md), so these sit clear of them. A converged
     * step exits early, so a cap costs nothing until it is reached. */
    switch (format){
        case CFT_FP256: return 60;
        case CFT_FP128: return 24;
        default:        return 12;
    }
}

int cft_ias15_format_code(const char *name){
    if (!name) return -1;
    if (!strcmp(name, "fp64"))  return CFT_FP64;
    if (!strcmp(name, "fp128")) return CFT_FP128;
    if (!strcmp(name, "fp256")) return CFT_FP256;
    return -1;
}

int cft_ias15_configure(struct reb_simulation *r, int format,
                        double epsilon, int max_iter){
    struct cft_ias15_state *st = cft_ias15_get_state(r);
    if (!st) return 1;
    if (format != CFT_FP64 && format != CFT_FP128 && format != CFT_FP256) return 2;
    if (epsilon < 0.0) return 3;
    if (max_iter < 0) return 4;
    if (max_iter == 0) max_iter = cft_ias15_default_max_iter(format);
    st->format   = format;
    st->epsilon  = epsilon;
    st->max_iter = max_iter;
    return 0;
}

void cft_ias15_reserve(size_t n){ reserve_N = n; }
void cft_ias15_set_artifact(const char *path){ artifact_path = path; }
void cft_ias15_set_pc_tol_shift(int shift){ pc_tol_shift = shift; }
uint32_t cft_ias15_flags_seen(void){ return ias15_engine_is_open() ? ias15_engine_flags() : 0; }
unsigned long long cft_ias15_library_calls(void){ return ias15_engine_is_open() ? ias15_engine_calls() : 0; }
