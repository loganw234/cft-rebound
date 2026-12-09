/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The gate nobody wrote: the REAL integrator through an archive.
 *
 * The four archive gates all drive tests/cft_shim_stub.c, whose own
 * header says "when parcel A lands, the gates should be re-pointed at
 * the real integrator". Parcel A landed. Nothing was re-pointed, and
 * nothing else in the suite archived anything, so the seam between the
 * two halves - a real IAS15 state written to a Simulationarchive and
 * read back - had never been executed. This file is that gate; `make
 * check` and `make check-quick` both run it at all three formats.
 *
 * It is a seam worth a gate because the two halves hold their state
 * differently. The stub OWNS its 50 blobs. The real shim does not:
 * publish_state() in src/reb_integrator_cft.c points the state at the
 * engine's live buffers, which are file-scope statics in
 * src/ias15_cft.c. So a load that fills the state's pointers with
 * archived bytes is filling something the next step may simply
 * overwrite.
 *
 * THREE SEQUENCES now, and they test three different things.
 *
 * 1. The plain checkpoint:
 *
 *     steps_a + steps_b straight     ==     steps_a steps, save, exit,
 *                                           load, steps_b steps
 *
 *    which by default is 180 against 60 + 120 (--steps-a, --steps-b).
 *    It was 20 + 10 when written; see the note beside the defaults
 *    below for why that was not enough margin.
 *
 * 2. A particle REMOVED, then a checkpoint, then one added back below
 *    the original high-water mark. REBOUND keeps its seven coefficient
 *    levels in one flat allocation that dpcast() re-slices at the
 *    current 3N, so a shrink strands a tail above the live region and
 *    a regrow under N_allocated reads it straight back. Within one
 *    process ias15_engine_alias_resize() reproduces that; across a
 *    save, until 2026-09-11, NEITHER the tail NOR the mark was carried,
 *    and a resumed run therefore zeroed its polynomial where REBOUND
 *    aliases it. ROADMAP.md, "What the collision work leaves open,
 *    across a checkpoint", is the record. --regrow selects it.
 *
 *    The engine is one process-wide instance, so a load in THIS process
 *    inherits whatever the previous simulation left in the shadow - and
 *    what the previous simulation left is very nearly the right answer.
 *    So the in-process form of this sequence scrubs the shadow with an
 *    unrelated shrink between the save and the load, and the sequence
 *    is ALSO run across three processes by tools/check_checkpoint.py,
 *    which inherits nothing at all. Its CFT_REBOUND_NO_ALIAS control
 *    drops the mark and the shadow on the restore and must diverge.
 *
 * 3. The corrector's pass cap, and REBOUND's warning off it. REBOUND
 *    counts every predictor-corrector loop that runs out of passes in
 *    ias15->iterations_max_exceeded, archives it as REB_UINT64 and
 *    warns once when it reaches ten (integrator_ias15.c:394). The
 *    engine counts it too and nothing carried it into the state, so the
 *    warning never fired and a checkpoint lost the count. --maxiter
 *    selects it; it runs with max_iter = 1 so that the cap is reached
 *    on every step and the counter is not a matter of luck.
 *
 * 4. Sequence 1 at an ADAPTIVE step, epsilon 1e-9, over a shorter run
 *    (ADAPT_STEPS_A + ADAPT_STEPS_B). The step control computes dt in
 *    the run's format, so above binary64 the engine's dt and dt_last
 *    carry bits that r->dt and r->dt_last_done cannot. Until 2026-11-02
 *    a load rebuilt both from those binary64 views, and an adaptive
 *    binary128 checkpoint moved a particle by one binary64 ulp; nothing
 *    in the suite had ever checkpointed an adaptive run.
 *
 * 5. REBOUND's binary64 fields still win where an uninterrupted run's
 *    step guard would let them: reb_simulation_integrate() across a
 *    checkpoint, and an edit of r->t after one.
 *
 * 6. The first attempt after the load REJECTED, the one moment dt_last
 *    is read, continued by integrate() and by plain steps; at binary64
 *    also against REBOUND's own ias15 across its own checkpoint.
 *
 * 7. A registration whose field list lacks the blob, the alias or the
 *    clock family must refuse a file that has it, rather than restore
 *    from defaults. That is cft_archive_finish_load()'s "reached memory"
 *    refusal, family by family.
 *
 * 8. What a load refuses, or says, by name (round 6, R7): an unbound
 *    save from before 1.0 at every load path, the archive's format
 *    version, its libcft ABI and its constants digest, each planted into
 *    a real archive; and the probe's identity at its cap.
 *
 * Sequences 1, 2, 4, 5 and 6 compare bit for bit: the particles and r->t, the
 * wide state's digest, and THE ENGINE'S CLOCK AND STEPS - t, t_hi, t_lo,
 * dt and dt_last - read as wide bytes through ias15_engine_view(). The
 * last are there because r->t is t's binary64 view, and comparing the
 * view is vacuous through the observable: a binary128 resume that lost
 * t's low bits showed in r->t on 2 of 40 step splits and in t's bytes
 * on 34 (tools/check_checkpoint.py, which sweeps the 40). Anything less
 * than identical is a checkpoint that silently changes the run, which
 * for this repository is the same as a broken one.
 *
 * Each in-process sequence also runs an unrelated simulation between
 * the save and the load (scrub_time(), and scrub_shadow() for sequence
 * 2), because the engine is one process-wide instance: its clock and
 * steps outlive the simulation that set them, and the save run leaves
 * exactly the values the load is meant to restore.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/stat.h>   /* item 30: an archive's size in 64 bits */

#include "rebound.h"
#include "cft.h"
#include "cft_ias15.h"
#include "cft_archive.h"
#include "cft_ias15_fields.h"
#include "cft_ias15_internal.h"   /* the ABI as the state carries it */
#include "ias15_limits.h"    /* CFT_DIGEST_SEED, so the seed is not retyped */
#include "ias15_engine.h"    /* the engine's view: its wide clock and steps */
#include "simulationarchive.h"   /* nblobs: which snapshot REBOUND's own caught */
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winioctl.h>   /* FSCTL_SET_SPARSE: item 25(b)'s files past 2 GiB, made in a moment */
#endif

/* How many strings REBOUND's r->messages holds. Taken from the symbol
 * rather than written down here: it is a plain const in rebound.c and
 * this file already links librebound. */
extern const size_t reb_messages_max_N;

/* Long enough that the wide bits reach the binary64 output. At 20 + 10
 * steps only 2 of the 14 dumped lines differ between fp64 and fp256, so
 * a restart that had truncated the wide state to binary64 could pass on
 * the other 12; at 60 + 120 the difference is broad and the comparison
 * has margin. In software this is still milliseconds; on a card it is
 * about two minutes a format, which is the reason it is not larger. */
static long steps_a = 60;    /* before the checkpoint; --steps-a */
static long steps_b = 120;   /* after it;            --steps-b */
/* Sequence 2 only: steps at the SHRUNKEN count, run once on each side
 * of the checkpoint so that both sides step a three-body system. */
static long steps_m = 40;    /* --steps-m */
/* The three-process phases only. --epsilon makes the step adaptive, as
 * tools/check_checkpoint.py's adaptive sequence asks; --dump-from K has
 * --straight dump after every step from K on, each dump preceded by
 * "at <step>"; --save-each PREFIX has the save phase write PREFIX<n>.bin
 * after every step n of steps_a. The last two are its 40-split sweep:
 * one straight run and one saving run serve all forty resumes. */
static double epsilon_arg = 0.0;
static long dump_from = 0;
static const char *save_each = NULL;
/* Sequence 4, in process: an adaptive checkpoint. Short, because the
 * difference it looks for appears at the first adaptive step after the
 * load; measured at binary128 on af2f400, 20 + 20 moved a particle by
 * one binary64 ulp. */
#define ADAPT_EPS     1e-9
#define ADAPT_STEPS_A 20
#define ADAPT_STEPS_B 20
#define NBODY      4
/* Four bodies so the mark is 4, a removal leaves 3, and the one added
 * back lands UNDER the mark - which is the re-reading path rather than
 * the zeroing one. tools/cases_core.c's case_remove_then_add makes the
 * same choice for the same reason. */
#define REMOVE_INDEX 2

static const char *ARCHIVE = "gate_real.bin";

/* A sun and three planets, spaced so the step control has something to
 * do without any close encounter. Exact binary64 values, so the two
 * runs start from identical bits. */
static void add_bodies(struct reb_simulation *r){
    struct reb_particle p;
    static const double m[NBODY]  = { 1.0,      1.0e-3,   5.0e-4,   2.0e-4 };
    static const double x[NBODY]  = { 0.0,      1.0,      2.5,      5.5    };
    static const double vy[NBODY] = { 0.0,      1.0,      0.6324555320336759, 0.4264014327112209 };
    for (int i = 0; i < NBODY; i++){
        memset(&p, 0, sizeof p);
        p.m = m[i]; p.x = x[i]; p.vy = vy[i];
        reb_simulation_add(r, p);
    }
}

/* The body that comes back after the removal. Exact binary64 values
 * again, and a different orbit from the one that left, so that a
 * survivor inheriting the departed body's polynomial - which is what
 * REBOUND does - is visible in the trajectory. */
static void add_extra(struct reb_simulation *r){
    struct reb_particle p;
    memset(&p, 0, sizeof p);
    p.m = 3.0e-4; p.x = -3.25; p.vy = -0.5547001962252291; p.vz = 0.00390625;
    reb_simulation_add(r, p);
}

static struct reb_simulation *build_cfg(int format, double dt, int max_iter, double eps){
    struct reb_simulation *r = reb_simulation_create();
    r->G  = 1.0;
    r->dt = dt;
    add_bodies(r);
    struct cft_ias15_state *s = reb_simulation_set_integrator(r, CFT_IAS15_INTEGRATOR_NAME);
    if (!s){ fprintf(stderr, "gate_real: set_integrator failed\n"); exit(2); }
    s->epsilon = eps;        /* 0, a fixed dt, everywhere but sequence 4 and --epsilon */
    s->format  = format;
    s->max_iter = max_iter;  /* 0 = the default for the format */
    return r;
}

static struct reb_simulation *build(int format, double dt){
    return build_cfg(format, dt, 0, 0.0);
}

/* The particles as raw bytes, plus t and dt. This is what a user sees;
 * if these agree the checkpoint kept the trajectory. */
static unsigned char *snap(struct reb_simulation *r, size_t *len){
    size_t n = sizeof(double) * (size_t)(7 * r->N + 2);
    unsigned char *b = malloc(n);
    double *d = (double*)b;
    size_t k = 0;
    for (size_t i = 0; i < (size_t)r->N; i++){
        const struct reb_particle *p = &r->particles[i];
        d[k++] = p->m;  d[k++] = p->x;  d[k++] = p->y;  d[k++] = p->z;
        d[k++] = p->vx; d[k++] = p->vy; d[k++] = p->vz;
    }
    d[k++] = r->t; d[k++] = r->dt;
    *len = n;
    return b;
}

/* FNV-1a over every byte of the WIDE state: all CFT_N_BLOBS blobs at
 * n_elem elements, in the walker's order, plus the two counts.
 *
 * The particles are the binary64 VIEW, and above binary64 the view is
 * not sensitive to everything the state carries: a corrector that
 * starts from different b coefficients re-converges to within 1e-34 at
 * binary128, and the binary64 rounding of that is the same bits. Two
 * runs can therefore dump identical particles from states that differ
 * in thirty digits - which is exactly what the NO_ALIAS control did at
 * fp128 and fp256 before this line existed, leaving the comparison
 * passing and proving nothing. Hashing the wide bytes is what makes
 * the dump say what the state is rather than what it rounds to. */
static uint64_t wide_digest(struct reb_simulation *r){
    struct cft_ias15_state *s = (struct cft_ias15_state*)r->integrator.state;
    uint64_t h = CFT_DIGEST_SEED;   /* src/ias15_limits.h, not retyped */
    size_t w;
    if (!s) return 0;
    w = cft_format_size((cft_format)s->format);
    for (int i = 0; i < CFT_N_BLOBS; i++){
        unsigned char **b = cft_archive_state_blob(s, i);
        if (!b || !*b) continue;
        for (size_t k = 0; k < s->n_elem * w; k++){ h ^= (*b)[k]; h *= 1099511628211ULL; }
    }
    for (size_t v = s->n_elem, k = 0; k < sizeof v; k++){ h ^= (v >> (8*k)) & 0xff; h *= 1099511628211ULL; }
    for (size_t v = s->hiwater_n_elem, k = 0; k < sizeof v; k++){ h ^= (v >> (8*k)) & 0xff; h *= 1099511628211ULL; }
    return h;
}

/* THE ENGINE'S CLOCK AND STEPS, as wide bytes: t, t_hi, t_lo, dt and
 * dt_last, one element each, read through ias15_engine_view() - the
 * engine's own, not the state's copy of them, so that this reads the
 * same thing on a tree that archives them and on one that does not.
 *
 * Not folded into wide_digest(), deliberately: that digest is the one
 * docs/VALIDATION.md has carried across rounds (entry 38's six), and a
 * value that moves when a definition grows cannot be compared with
 * itself. These are their own line instead.
 *
 * The digest above could not see them. The particles do not depend on
 * the clock at a fixed step, and r->t is only t's binary64 view: a
 * binary128 resume that dropped t's low bits changed t's bytes on 34 of
 * tools/check_checkpoint.py's 40 step splits and r->t on 2 of them,
 * measured on af2f400. */
#define N_TIME 5
static const char *const time_name[N_TIME] = { "t", "t_hi", "t_lo", "dt", "dt_last" };
static size_t time_bytes(unsigned char out[N_TIME * 32]){
    struct ias15_engine_view w;
    ias15_engine_view(&w);
    const unsigned char *p[N_TIME] = { w.t, w.t_hi, w.t_lo, w.dt, w.dt_last };
    memset(out, 0, N_TIME * 32);
    if (w.elem_size == 0 || w.elem_size > 32) return 0;
    for (int k = 0; k < N_TIME; k++)
        if (p[k]) memcpy(out + (size_t)k * w.elem_size, p[k], w.elem_size);
    return w.elem_size;
}

/* One wide element, most significant byte first, so that it reads as a
 * bit pattern - sign and exponent leading - rather than as memory. */
static void put_wide(FILE *f, const unsigned char *b, size_t w){
    for (size_t i = w; i-- > 0;) fprintf(f, "%02x", b[i]);
}

/* Which of the five differ between two time_bytes() results, as names,
 * with both values; returns how many. */
static int time_diff(const char *fname, const unsigned char *a, const unsigned char *b, size_t w){
    int n = 0;
    for (int k = 0; k < N_TIME; k++){
        if (!memcmp(a + (size_t)k * w, b + (size_t)k * w, w)) continue;
        printf("         %-7s straight ", time_name[k]); put_wide(stdout, a + (size_t)k * w, w);
        printf("\n         %-7s restarted ", ""); put_wide(stdout, b + (size_t)k * w, w);
        printf("  (%s)\n", fname);
        n++;
    }
    return n;
}

/* THE FIELD LIST AS IT WAS BEFORE 2026-11-02: this format's, less every
 * field whose member was appended that day (CFT_OFF_APPENDED_2026_11_02
 * in src/cft_ias15_fields.h) - derived from where the members start, not
 * from a list of names. Bound in place of the real one before a save, it
 * writes the archive a build from before then wrote: measured field for
 * field against af2f400's own, identical but for the four fields any two
 * REBOUND runs differ in (tools/check_archive.py's docstring). That is
 * how the suite holds "old archives still load" without keeping a
 * binary file in the tree. --old-list selects it for the save phase. */
static int old_fields = 0;
static const struct reb_binarydata_field_descriptor *old_list(int format){
    static struct reb_binarydata_field_descriptor l[512];
    const struct reb_binarydata_field_descriptor *f = cft_archive_descriptor_list(format);
    int n = 0;
    for (; f && f->name[0] && n < 511; f++)
        if (f->offset < CFT_OFF_APPENDED_2026_11_02) l[n++] = *f;
    memset(&l[n], 0, sizeof l[n]);
    return l;
}

/* WHAT A SOFTWARE-BACKEND ARCHIVE MUST SAY IT RAN ON, from libcft itself
 * rather than from the shim that formats it: the standalone record's
 * `# identity` words (the state struct's `identity`), with the image
 * refused by name, as the software backend and a remote handle always
 * refuse it. Since round 6 they begin with this tree's version, from the
 * header this gate is compiled against (include/cft_rebound_version.h). */
static void expected_identity(char *buf, size_t cap){
    size_t n = 0;
    const char *p;
    for (p = "cft_rebound=" CFT_REBOUND_VERSION " libcft_build="; *p && n + 1 < cap; p++) buf[n++] = *p;
    for (p = cft_build_id(); *p && n + 1 < cap; p++) buf[n++] = (*p == ' ') ? ',' : *p;
    for (p = " image=none"; *p && n + 1 < cap; p++) buf[n++] = *p;
    buf[n] = '\0';
}

/* The archive's identity held to that. With an xclbin in
 * CFT_REBOUND_ARTIFACT the image must instead be named, by a 64-digit
 * SHA-256 - a card-written archive, which is the card day's to run. A GPU,
 * hip:N, loads no device image: libcft refuses cft_get_image_id there as the
 * software backend does, so its archive says image=none and is held to the
 * same words (round 6, G1; P1's open note, entry 55). */
static int identity_ok(const char *fname, const struct cft_archive_info *info){
    const char *art = getenv("CFT_REBOUND_ARTIFACT");
    const int named = art && art[0] && strncmp(art, "cft://", 6) != 0 && strncmp(art, "hip:", 4) != 0;
    char want[CFT_ARCHIVE_IDENTITY_MAX];
    expected_identity(want, sizeof want);
    if (!named){
        if (strcmp(info->identity, want) != 0 || info->identity_bytes != strlen(want) + 1){
            printf("  %-6s FAIL  the archive says it ran on \"%s\" (%llu bytes); this build on "
                   "this backend must say \"%s\"\n", fname, info->identity,
                   (unsigned long long)info->identity_bytes, want);
            return 0;
        }
        return 1;
    }
    const size_t k = strlen(want) - strlen(" image=none");
    const char *d = info->identity + k;
    int hex = strncmp(info->identity, want, k) == 0 && strncmp(d, " image_sha256=", 14) == 0;
    for (int i = 0; hex && i < 64; i++)
        hex = (d[14 + i] >= '0' && d[14 + i] <= '9') || (d[14 + i] >= 'a' && d[14 + i] <= 'f');
    if (!hex){
        printf("  %-6s FAIL  the archive says it ran on \"%s\"; on %s it must name this build "
               "and the image's SHA-256\n", fname, info->identity, art);
        return 0;
    }
    return 1;
}

/* The in-process sequences' answer to the engine outliving a
 * simulation: between a save and its load, an unrelated run that leaves
 * a different clock, a different dt and a different dt_last in the
 * engine - a fixed step of 2^-7, three steps - so that a load which
 * restored none of them cannot inherit the saving run's by accident. */
static void scrub_time(int format){
    struct reb_simulation *z = build(format, 0.0078125);
    reb_simulation_steps(z, 3);
    reb_simulation_free(z);
}

/* The same values snap() collects, as exact hex floats, one per line
 * and named, then the engine's clock and steps as wide bytes, then the
 * wide state's digest. Two processes' dumps are compared line by line,
 * so the comparison is over bits: %a is exact and reversible, and a
 * difference in the last bit shows as a different line rather than
 * rounding to the same 17 digits. The `clock` and `steps` lines are
 * what make the `t` and `dt` lines more than a binary64 view. */
static void dump(struct reb_simulation *r){
    unsigned char tb[N_TIME * 32];
    size_t w;
    for (size_t i = 0; i < (size_t)r->N; i++){
        const struct reb_particle *q = &r->particles[i];
        printf("p%lu m  %a\n",  (unsigned long)i, q->m);
        printf("p%lu x  %a %a %a\n", (unsigned long)i, q->x,  q->y,  q->z);
        printf("p%lu v  %a %a %a\n", (unsigned long)i, q->vx, q->vy, q->vz);
    }
    printf("t  %a\n", r->t);
    printf("dt %a\n", r->dt);
    w = time_bytes(tb);
    printf("clock");                          /* t, t_hi, t_lo */
    for (int k = 0; k < 3; k++){ printf(" %s ", time_name[k]); put_wide(stdout, tb + (size_t)k * w, w); }
    printf("\nsteps");                        /* dt, dt_last */
    for (int k = 3; k < N_TIME; k++){ printf(" %s ", time_name[k]); put_wide(stdout, tb + (size_t)k * w, w); }
    printf("\n");
    printf("wide %016llx\n", (unsigned long long)wide_digest(r));
}

/* ------------------------------------------------------------------ */
/* Sequence 2: the two halves of the remove-checkpoint-regrow run       */
/* ------------------------------------------------------------------ */
/* Up to the checkpoint: run, remove one, run at the smaller count. */
static int shrink_phase1(struct reb_simulation *r){
    reb_simulation_steps(r, steps_a);
    if (reb_simulation_remove_particle(r, REMOVE_INDEX) != 0){   /* 0 is success */
        fprintf(stderr, "gate_real: REBOUND refused the removal\n");
        return 2;
    }
    reb_simulation_steps(r, steps_m);
    return 0;
}

/* From the checkpoint on: more steps at the smaller count, then one
 * body back UNDER the mark, then the steps that make the divergence
 * visible in the particles. */
static int shrink_phase2(struct reb_simulation *r){
    reb_simulation_steps(r, steps_m);
    add_extra(r);
    if ((size_t)r->N != (size_t)NBODY){
        fprintf(stderr, "gate_real: N is %zu after the add, so it passed the mark and "
                        "this sequence exercises the zeroing path rather than the "
                        "re-reading one\n", r->N);
        return 2;
    }
    reb_simulation_steps(r, steps_b);
    return 0;
}

/* The engine is one process-wide instance and its coefficient shadow
 * outlives the simulation that filled it, so an in-process load would
 * otherwise inherit very nearly the tail it is supposed to be restoring
 * from the file. This writes a DIFFERENT tail over it: four bodies on
 * perturbed orbits, a removal, and enough steps that nothing of the
 * previous run is left below the mark either. */
static void scrub_shadow(int format, double dt){
    struct reb_simulation *z = build(format, dt);
    for (size_t i = 0; i < (size_t)z->N; i++){
        z->particles[i].vy *= 1.125;
        z->particles[i].z  += 0.015625 * (double)(i + 1);
    }
    reb_simulation_steps(z, 25);
    if (reb_simulation_remove_particle(z, 1) == 0)
        reb_simulation_steps(z, 25);
    reb_simulation_free(z);
}

/* --routes: each phase says on stderr which route each of the door's
 * families took in its process, and what that route carried. A seam
 * crossed on a route that carried no call passes vacuously, so
 * tools/check_seams.py reads these lines and asserts them. */
static int report_routes = 0;
static void print_routes(void){
    struct ias15_engine_route ro;
    if (!report_routes) return;
    for (int i = 0; ias15_engine_route(i, &ro) == 0; i++)
        fprintf(stderr, "gate_real: route %s=%s by=%s calls=%llu fallbacks=%llu\n",
                ro.name, ro.on ? "on" : "off", ro.by, ro.calls, ro.fallbacks);
}

/* ------------------------------------------------------------------ */
/* One process of a multi-process checkpoint                           */
/* ------------------------------------------------------------------ */
/* Each returns 0 on success so a shell can chain them; the comparison
 * is the shell's, because the point is that nothing is shared between
 * the runs. */
static int phase_straight(int format, double dt, int regrow){
    struct reb_simulation *r = build_cfg(format, dt, 0, epsilon_arg);
    if (regrow){
        if (dump_from > 0){ fprintf(stderr, "gate_real: --dump-from is for the plain sequence\n"); return 2; }
        if (shrink_phase1(r) || shrink_phase2(r)){ reb_simulation_free(r); return 2; }
    }else if (dump_from > 0){
        /* One step at a time is the same run: reb_simulation_steps()
         * adds only a synchronize, and this integrator has none. */
        for (long n = 1; n <= steps_a + steps_b; n++){
            reb_simulation_steps(r, 1);
            if (n >= dump_from){ printf("at %ld\n", n); dump(r); }
        }
        print_routes();
        reb_simulation_free(r);
        return 0;
    }else{
        reb_simulation_steps(r, steps_a + steps_b);
    }
    dump(r);
    print_routes();
    reb_simulation_free(r);
    return 0;
}

static int phase_save(int format, double dt, const char *path, int regrow){
    struct reb_simulation *r = build_cfg(format, dt, 0, epsilon_arg);
    if (save_each){
        /* --save-each: a checkpoint after EVERY step of steps_a, each in
         * its own file, so one run serves a whole sweep of splits. A save
         * only serializes (simulationarchive.c, reb_simulation_save_to_file),
         * so the run it interrupts goes on unchanged. */
        char p[1024];
        if (regrow){ fprintf(stderr, "gate_real: --save-each is for the plain sequence\n"); return 2; }
        if (cft_archive_bind(r)){ fprintf(stderr, "gate_real: bind failed\n"); return 2; }
        for (long n = 1; n <= steps_a; n++){
            reb_simulation_steps(r, 1);
            snprintf(p, sizeof p, "%s%ld.bin", save_each, n);
            remove(p);
            reb_simulation_save_to_file(r, p);
        }
        fprintf(stderr, "gate_real: wrote %s1.bin .. %s%ld.bin, one after each step, last at t=%.17g\n",
                save_each, save_each, steps_a, r->t);
        print_routes();
        reb_simulation_free(r);
        return 0;
    }
    if (regrow){
        if (shrink_phase1(r)){ reb_simulation_free(r); return 2; }
    }else{
        reb_simulation_steps(r, steps_a);
    }
    if (cft_archive_bind(r)){ fprintf(stderr, "gate_real: bind failed\n"); return 2; }
    if (old_fields) r->integrator.callbacks.field_descriptor_list = old_list(format);
    remove(path);
    reb_simulation_save_to_file(r, path);
    fprintf(stderr, "gate_real: wrote %s at t=%.17g with %zu particles after %ld steps%s\n",
            path, r->t, r->N, regrow ? steps_a + steps_m : steps_a,
            old_fields ? ", with the field list as it was before 2026-11-02" : "");
    print_routes();
    reb_simulation_free(r);
    return 0;
}

static int phase_resume(int format, const char *path, int regrow){
    enum cft_archive_status st;
    struct reb_simulation *r = cft_archive_load(path, 0, format, NULL, &st);
    if (!r){
        fprintf(stderr, "gate_real: load failed: %s\n", cft_archive_status_str(st));
        return 2;
    }
    struct cft_ias15_state *s = (struct cft_ias15_state*)r->integrator.state;
    struct cft_archive_info pi;
    memset(&pi, 0, sizeof pi);
    cft_archive_probe(path, 0, &pi);
    fprintf(stderr, "gate_real: loaded %s (%s, provenance \"%s\") at t=%.17g, written on \"%s\"\n",
            path, cft_archive_status_str(st),
            cft_ias15_provenance_str(s ? s->provenance : -1), r->t,
            pi.identity_bytes ? pi.identity : "(no identity)");
    if (regrow){
        if (shrink_phase2(r)){ reb_simulation_free(r); return 2; }
    }else{
        reb_simulation_steps(r, steps_b);
    }
    dump(r);
    print_routes();
    reb_simulation_free(r);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Sequence 1, in one process                                          */
/* ------------------------------------------------------------------ */
/* THE OTHER LOAD PATH. cft_archive_load() is one call; a caller already
 * holding a simulation uses the two-call form instead: REBOUND's own
 * reb_simulation_create_from_file(), then cft_archive_finish_load() with
 * the same file's probe. Both must give the same status, and the state
 * must say the same about how it was restored. The simulation is freed
 * unstepped, so it never binds the engine and needs no scrub. */
static int load_two_call(const char *fname, const char *path, int format,
                         enum cft_archive_status want_st, int want_prov){
    struct cft_archive_info i2;
    enum cft_archive_status st2 = CFT_ARCHIVE_BAD;
    struct reb_simulation *b2 = reb_simulation_create_from_file((char*)path, 0);
    if (b2 && cft_archive_probe(path, 0, &i2) == 0)
        st2 = cft_archive_finish_load(b2, &i2, format, NULL);
    struct cft_ias15_state *s2 = b2 ? (struct cft_ias15_state*)b2->integrator.state : NULL;
    int good = b2 && s2 && st2 == want_st && s2->provenance == want_prov;
    printf("  %-6s %s  the two-call load (create_from_file, then finish_load): %s, state says "
           "\"%s\"%s\n", fname, good ? "ok  " : "FAIL", cft_archive_status_str(st2),
           cft_ias15_provenance_str(s2 ? s2->provenance : -1),
           good ? "" : "; it must say what cft_archive_load() said");
    if (b2) reb_simulation_free(b2);
    return good;
}
/* Sequence 1 at a fixed step (eps 0, steps_a + steps_b), and sequence 4
 * at an adaptive one (eps ADAPT_EPS, ADAPT_STEPS_A + ADAPT_STEPS_B). */
static int one_format(int format, const char *fname, double dt, double eps, long na, long nb){
    int ok = 1;

    /* ---- the reference: na + nb in one go ---- */
    struct reb_simulation *ref = build_cfg(format, dt, 0, eps);
    reb_simulation_steps(ref, na + nb);
    size_t nref; unsigned char *sref = snap(ref, &nref);
    double tref = ref->t;
    uint64_t dref = wide_digest(ref);
    unsigned char tbref[N_TIME * 32];
    size_t tw = time_bytes(tbref);     /* before the free: the engine outlives it */
    /* The physics counter beside the comparison: an adaptive case whose
     * step control never moved dt would be a fixed-step case passing
     * for the wrong reason. */
    if (eps > 0.0){
        int moved = memcmp(&ref->dt, &dt, sizeof dt) != 0;
        printf("  %-6s %s  the step control moved dt from %a to %a in %ld steps\n",
               fname, moved ? "ok  " : "FAIL", dt, ref->dt, na + nb);
        if (!moved) ok = 0;
    }
    reb_simulation_free(ref);          /* releases the engine for the next owner */

    /* ---- the checkpoint: na, save, free ---- */
    struct reb_simulation *a = build_cfg(format, dt, 0, eps);
    reb_simulation_steps(a, na);
    if (cft_archive_bind(a)){ printf("  %-6s FAIL  cft_archive_bind\n", fname); return 0; }
    remove(ARCHIVE);
    reb_simulation_save_to_file(a, ARCHIVE);
    double tsaved = a->t;
    reb_simulation_free(a);

    /* What actually reached the file. A gate that restores nothing and
     * compares nothing would pass; this is the guard against that. */
    struct cft_archive_info info;
    memset(&info, 0, sizeof info);
    if (cft_archive_probe(ARCHIVE, 0, &info)){
        printf("  %-6s FAIL  probe\n", fname); return 0;
    }
    printf("  %-6s archive: integrator=\"%s\" has_cft=%d cft_fields=%d blobs=%d/%d "
           "alias=%d/%d n_elem=%llu hiwater_n_elem=%llu provenance=\"%s\"\n",
           fname, info.integrator, info.has_cft, info.n_cft_fields,
           info.n_blobs_seen, CFT_N_BLOBS,
           info.n_alias_blobs_seen, CFT_N_ALIAS_BLOBS,
           (unsigned long long)info.n_elem, (unsigned long long)info.hiwater_n_elem,
           cft_ias15_provenance_str(info.provenance));
    if (!info.has_cft){
        printf("  %-6s FAIL  the real integrator wrote no cft_ fields; the wide state is not in the archive\n", fname);
        ok = 0;
    }
    /* Nothing was ever removed here, so the mark is the live count and
     * the alias family must be absent - which is also what keeps this
     * archive byte for byte what the project wrote before that family
     * existed. */
    if (info.hiwater_n_elem || info.n_alias_blobs_seen){
        printf("  %-6s FAIL  a run that never shrank wrote %d high-water blobs and "
               "cft_hiwater_n_elem=%llu; it should carry neither\n",
               fname, info.n_alias_blobs_seen, (unsigned long long)info.hiwater_n_elem);
        ok = 0;
    }
    /* The clock family, whole and at this format's width, and what the
     * writer said it ran on. */
    printf("  %-6s archive: clock and steps %d/%d at %llu bytes, identity \"%s\"\n",
           fname, info.n_clock_seen, CFT_N_CLOCK_BLOBS, (unsigned long long)info.clock_bytes,
           info.identity);
    if (info.n_clock_seen != CFT_N_CLOCK_BLOBS || !info.clock_lengths_agree
            || info.clock_bytes != (uint64_t)cft_format_size((cft_format)format)){
        printf("  %-6s FAIL  the archive carries %d of %d clock and step fields at %llu "
               "bytes; at %s each is %zu\n", fname, info.n_clock_seen, CFT_N_CLOCK_BLOBS,
               (unsigned long long)info.clock_bytes, cft_format_name((cft_format)format),
               cft_format_size((cft_format)format));
        ok = 0;
    }
    if (!identity_ok(fname, &info)) ok = 0;

    /* The engine outlives the saving run and still holds its clock and
     * steps, which are exactly what the load must restore: overwrite
     * them, so that only the file can supply them. */
    scrub_time(format);

    /* ---- the restart ---- */
    enum cft_archive_status st;
    struct reb_simulation *b = cft_archive_load(ARCHIVE, 0, format, NULL, &st);
    if (!b){
        printf("  %-6s FAIL  load: %s\n", fname, cft_archive_status_str(st));
        return 0;
    }
    struct cft_ias15_state *bs = (struct cft_ias15_state*)b->integrator.state;
    printf("  %-6s load: %s, t=%.17g (saved %.17g), state says \"%s\"\n",
           fname, cft_archive_status_str(st), b->t, tsaved,
           cft_ias15_provenance_str(bs ? bs->provenance : -1));
    /* The return value said "restored exactly". The STATE has to say so
     * too, because a caller may discard a return value and nothing else
     * in the state recorded it - ROADMAP.md line 404. */
    if (!bs || bs->provenance != CFT_PROV_EXACT || st != CFT_ARCHIVE_EXACT){
        printf("  %-6s FAIL  the load returned %s and the state's provenance is \"%s\"\n",
               fname, cft_archive_status_str(st),
               cft_ias15_provenance_str(bs ? bs->provenance : -1));
        ok = 0;
    }
    if (!load_two_call(fname, ARCHIVE, format, CFT_ARCHIVE_EXACT, CFT_PROV_EXACT)) ok = 0;
    reb_simulation_steps(b, nb);
    size_t nsb; unsigned char *sb = snap(b, &nsb);
    uint64_t db = wide_digest(b);
    unsigned char tbres[N_TIME * 32];
    time_bytes(tbres);

    /* The particles are the binary64 view; above binary64 they are not
     * sensitive to everything the state carries. See wide_digest(). */
    if (db != dref){
        printf("  %-6s FAIL  the WIDE state differs across the checkpoint: "
               "%016llx straight, %016llx restarted\n",
               fname, (unsigned long long)dref, (unsigned long long)db);
        ok = 0;
    }
    /* And the clock and steps, which neither the digest nor the particles
     * see. Compared as bytes; r->t, the only view of them in snap(), is
     * vacuous through the observable. */
    if (!tw || memcmp(tbref, tbres, N_TIME * tw) != 0){
        printf("  %-6s FAIL  the engine's clock or steps differ across the checkpoint:\n", fname);
        if (tw) time_diff(fname, tbref, tbres, tw);
        else printf("         the engine's view gave no element width\n");
        ok = 0;
    }
    if (nsb != nref || memcmp(sb, sref, nsb) != 0){
        printf("  %-6s FAIL  restart differs from the straight run\n", fname);
        printf("         t   straight %.17g   restarted %.17g\n", tref, b->t);
        const double *dr = (const double*)sref, *db = (const double*)sb;
        size_t nd = nref / sizeof(double), shown = 0;
        for (size_t i = 0; i < nd && shown < 4; i++){
            if (memcmp(&dr[i], &db[i], sizeof(double)) != 0){
                printf("         value %2lu  straight %.17g   restarted %.17g\n",
                       (unsigned long)i, dr[i], db[i]);
                shown++;
            }
        }
        ok = 0;
    } else if (ok) {
        printf("  %-6s PASS  %lu values, the wide state (%016llx) and the engine's clock "
               "and steps identical across the checkpoint\n",
               fname, (unsigned long)(nref / sizeof(double)), (unsigned long long)dref);
    }
    free(sb);
    reb_simulation_free(b);

    /* AN ARCHIVE WRITTEN BEFORE 2026-11-02 STILL LOADS, and says what it
     * concedes. old_list() writes one; the load must restore the wide
     * state exactly, on both load paths, and say that its clock and
     * steps came from binary64. At a fixed step the trajectory does not
     * depend on the clock, so the particles and the wide state must
     * still be the straight run's - only the clock is not, and
     * tools/check_checkpoint.py's "old" sequence holds the clock to a
     * resume that rebuilt it from binary64 on purpose. Only at the fixed
     * step: at an adaptive one the steps feed the trajectory. */
    if (eps == 0.0){
        static const char *OLD = "gate_real_old.bin";
        struct reb_simulation *o = build_cfg(format, dt, 0, eps);
        reb_simulation_steps(o, na);
        if (cft_archive_bind(o)){ printf("  %-6s FAIL  cft_archive_bind\n", fname); free(sref); return 0; }
        o->integrator.callbacks.field_descriptor_list = old_list(format);
        remove(OLD);
        reb_simulation_save_to_file(o, OLD);
        reb_simulation_free(o);

        struct cft_archive_info oi;
        memset(&oi, 0, sizeof oi);
        if (cft_archive_probe(OLD, 0, &oi)){ printf("  %-6s FAIL  probe of the old archive\n", fname); free(sref); return 0; }
        printf("  %-6s old archive: cft_fields=%d blobs=%d/%d clock=%d identity=%llu bytes\n",
               fname, oi.n_cft_fields, oi.n_blobs_seen, CFT_N_BLOBS, oi.n_clock_seen,
               (unsigned long long)oi.identity_bytes);
        if (!oi.has_cft || oi.n_clock_seen || oi.identity_bytes){
            printf("  %-6s FAIL  the old list wrote %d clock fields and an identity of %llu "
                   "bytes; it should write neither\n", fname, oi.n_clock_seen,
                   (unsigned long long)oi.identity_bytes);
            ok = 0;
        }
        scrub_time(format);
        enum cft_archive_status ost;
        struct reb_simulation *ob = cft_archive_load(OLD, 0, format, NULL, &ost);
        struct cft_ias15_state *os = ob ? (struct cft_ias15_state*)ob->integrator.state : NULL;
        printf("  %-6s old archive load: %s, state says \"%s\"\n", fname,
               cft_archive_status_str(ost), cft_ias15_provenance_str(os ? os->provenance : -1));
        if (!ob || !os || ost != CFT_ARCHIVE_EXACT_CLOCK_STEPS64
                || os->provenance != CFT_PROV_EXACT_CLOCK_STEPS64){
            printf("  %-6s FAIL  an archive with no clock family must load, and say \"%s\"\n",
                   fname, cft_ias15_provenance_str(CFT_PROV_EXACT_CLOCK_STEPS64));
            ok = 0;
        }
        if (!load_two_call(fname, OLD, format, CFT_ARCHIVE_EXACT_CLOCK_STEPS64,
                           CFT_PROV_EXACT_CLOCK_STEPS64)) ok = 0;
        if (ob){
            reb_simulation_steps(ob, nb);
            size_t nso; unsigned char *so = snap(ob, &nso);
            uint64_t dold = wide_digest(ob);
            /* The particles: 7 doubles a body, before snap()'s t and dt. */
            const size_t np = sizeof(double) * 7 * (size_t)ob->N;
            if (dold != dref || nso != nref || memcmp(so, sref, np) != 0){
                printf("  %-6s FAIL  the old archive's continuation is not the straight run's: "
                       "wide state %016llx against %016llx\n", fname,
                       (unsigned long long)dold, (unsigned long long)dref);
                ok = 0;
            }else{
                printf("  %-6s ok    the old archive's continuation: %lu particle values and "
                       "the wide state (%016llx) the straight run's, the clock and steps from "
                       "binary64\n", fname, (unsigned long)(np / sizeof(double)),
                       (unsigned long long)dold);
            }
            free(so);
            /* And the run goes on appending to the file it resumed, as a
             * Simulationarchive is used: snapshot 0 is the old writer's
             * and has no clock family, and the snapshot appended now is a
             * diff in which all six of NOTE 6's fields APPEAR. A diff
             * writes an appearing field whole, so that snapshot must load
             * exactly, with this run's identity - which needs the probe
             * to see fields an overlay carries and its base does not. */
            reb_simulation_save_to_file(ob, OLD);
            struct cft_archive_info ai;
            memset(&ai, 0, sizeof ai);
            enum cft_archive_status ast = CFT_ARCHIVE_BAD;
            struct reb_simulation *ab = NULL;
            if (cft_archive_probe(OLD, -1, &ai) == 0)
                ab = cft_archive_load(OLD, -1, format, NULL, &ast);
            struct cft_ias15_state *as = ab ? (struct cft_ias15_state*)ab->integrator.state : NULL;
            char want_id[CFT_ARCHIVE_IDENTITY_MAX];
            expected_identity(want_id, sizeof want_id);
            const char *art = getenv("CFT_REBOUND_ARTIFACT");
            const int id_known = !(art && art[0] && strncmp(art, "cft://", 6) != 0 && strncmp(art, "hip:", 4) != 0);
            printf("  %-6s appended to the old archive: %lld snapshots, the last with %d/%d "
                   "clock fields and identity \"%s\", loads %s\n", fname,
                   (long long)ai.n_snapshots, ai.n_clock_seen, CFT_N_CLOCK_BLOBS, ai.identity,
                   cft_archive_status_str(ast));
            if (!as || ast != CFT_ARCHIVE_EXACT || as->provenance != CFT_PROV_EXACT
                    || ai.n_clock_seen != CFT_N_CLOCK_BLOBS || ai.n_snapshots != 2
                    || (id_known && strcmp(ai.identity, want_id))){
                printf("  %-6s FAIL  a snapshot this build appended to an old archive must "
                       "carry the clock family and this run's identity, and load exactly\n",
                       fname);
                ok = 0;
            }
            if (ab) reb_simulation_free(ab);
            reb_simulation_free(ob);
        }
        remove(OLD);
    }

    free(sref);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 5: REBOUND's binary64 fields still win, in one process      */
/* ------------------------------------------------------------------ */
/* A load adopts the archived wide clock and steps only where REBOUND's
 * own r->t, r->dt and r->dt_last_done still round from them, because an
 * uninterrupted run's step guard promotes those fields whenever they
 * changed under it (adopt_loaded_state()). Two flows change them, and a
 * checkpoint in the middle of either must continue as if there had been
 * none:
 *   a. reb_simulation_integrate() to a time, at an adaptive step: it
 *      zeroes r->dt_last_done on entry, shrinks the last step to land on
 *      the time, and writes r->dt back to the last full step after;
 *   b. a user's edit of r->t between the save and the next step.
 * Each run is compared with the same flow uninterrupted: particles, t,
 * the wide digest, and the engine's clock and steps as bytes. */
static int edits_case(int format, const char *fname, const char *what, int adaptive){
    int ok = 1;
    unsigned char ta[N_TIME * 32], tb[N_TIME * 32];
    size_t na, nb2, tw;
    uint64_t da, db;
    unsigned char *sa, *sb;
    struct reb_simulation *r = build_cfg(format, 0.01, 0, adaptive ? ADAPT_EPS : 0.0);
    /* uninterrupted */
    if (adaptive){ reb_simulation_integrate(r, 0.3); reb_simulation_integrate(r, 0.6); }
    else{ reb_simulation_steps(r, 10); r->t += 0.25; reb_simulation_steps(r, 10); }
    sa = snap(r, &na); da = wide_digest(r); tw = time_bytes(ta);
    reb_simulation_free(r);
    /* with a checkpoint where the first half ends */
    r = build_cfg(format, 0.01, 0, adaptive ? ADAPT_EPS : 0.0);
    if (adaptive) reb_simulation_integrate(r, 0.3); else reb_simulation_steps(r, 10);
    if (cft_archive_bind(r)){ printf("  %-6s FAIL  cft_archive_bind\n", fname); return 0; }
    remove(ARCHIVE);
    reb_simulation_save_to_file(r, ARCHIVE);
    reb_simulation_free(r);
    scrub_time(format);
    enum cft_archive_status st;
    r = cft_archive_load(ARCHIVE, 0, format, NULL, &st);
    if (!r){ printf("  %-6s FAIL  load: %s\n", fname, cft_archive_status_str(st)); free(sa); return 0; }
    if (adaptive) reb_simulation_integrate(r, 0.6);
    else{ r->t += 0.25; reb_simulation_steps(r, 10); }
    sb = snap(r, &nb2); db = wide_digest(r); time_bytes(tb);
    if (st != CFT_ARCHIVE_EXACT || da != db || na != nb2 || memcmp(sa, sb, na) != 0
            || !tw || memcmp(ta, tb, N_TIME * tw) != 0){
        printf("  %-6s FAIL  %s, across a checkpoint, is not the uninterrupted run "
               "(load %s; wide state %016llx against %016llx)\n", fname, what,
               cft_archive_status_str(st), (unsigned long long)da, (unsigned long long)db);
        if (tw) time_diff(fname, ta, tb, tw);
        ok = 0;
    }else{
        printf("  %-6s PASS  %s, across a checkpoint: %lu values, the wide state (%016llx) "
               "and the clock and steps the uninterrupted run's\n", fname, what,
               (unsigned long)(na / sizeof(double)), (unsigned long long)da);
    }
    free(sa); free(sb);
    reb_simulation_free(r);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 6: the first attempt after the load is REJECTED            */
/* ------------------------------------------------------------------ */
/* dt_last is read at one moment only: after a rejected attempt, where the
 * next attempt's start is predicted by the ratio of dt to dt_last
 * (src/ias15_cft.c, where step_attempt() rejects; REBOUND's
 * predict_next_step). No other sequence rejects the first attempt after
 * a load, so until this one nothing saw how dt_last is restored. V3
 * measured three defects in it passing every leg (2026-11-02): REBOUND's
 * r->dt_last_done guard dropped, dt_last not restored, and
 * ias15_engine_put_dt_last_wide() made a no-op.
 *
 * The adaptive problem runs REJ_STEPS_A steps, takes a checkpoint, then
 * asks for a step of REJ_DT, far too large, so the first attempt after
 * the load is rejected. Two continuations, each a different half of the
 * restore:
 *   a. reb_simulation_integrate() to t + 1, which zeroes r->dt_last_done
 *      on entry, so nothing is predicted after the rejection. REBOUND's
 *      field must win over the archived wide dt_last.
 *   b. REJ_STEPS_B plain steps, which leave r->dt_last_done as the file
 *      had it, so the archived wide dt_last is what the prediction uses.
 * Each is compared with the same flow uninterrupted. At binary64 each is
 * also compared with REBOUND's own ias15 across REBOUND's own checkpoint,
 * which says what the answer is without the port.
 *
 * The physics counter, in (b): the first step taken after asking for
 * REJ_DT. A rejected first attempt makes it shorter than REJ_DT, and
 * unlike the step taken with no request, which a third run measures; the
 * resumed run's must then be the uninterrupted run's, bit for bit.
 * Shorter alone proves nothing. A resume that never sees the request
 * takes the unrequested step, which is shorter too: V3 dropped adopt's
 * r->dt guard (S5, 2026-11-02) and this counter, which then held only
 * "shorter", still printed "rejected". */
#define REJ_STEPS_A 37
#define REJ_DT      0.75
#define REJ_STEPS_B 20
/* The problem is add_bodies()'s with body 2 lifted out of the plane, as in
 * V3's driver. In the plane, the corrector re-converged to the same bits
 * from a dt_last off in its low bits, so a put_dt_last_wide() made a
 * no-op passed at fp64 and fp128 (measured, P3). With the lift it does
 * not. add_bodies() itself stays as it is: the recorded digests are its. */
#define REJ_VZ2     0.001

static struct reb_simulation *build_rejected(int format){
    struct reb_simulation *r = build_cfg(format, 0.01, 0, ADAPT_EPS);
    r->particles[2].vz = REJ_VZ2;
    return r;
}

static void rej_second_part(struct reb_simulation *r, int via_integrate, double *first_dt_done){
    r->dt = REJ_DT;
    if (via_integrate){
        reb_simulation_integrate(r, r->t + 1.0);
        return;
    }
    reb_simulation_steps(r, 1);
    if (first_dt_done) *first_dt_done = r->dt_last_done;
    reb_simulation_steps(r, REJ_STEPS_B - 1);
}

/* The counter's third run: the same first part, then one step with
 * nothing asked for, so r->dt is what the integrator left. */
static double rej_unrequested_first(int format){
    struct reb_simulation *r = build_rejected(format);
    reb_simulation_steps(r, REJ_STEPS_A);
    reb_simulation_steps(r, 1);
    double d = r->dt_last_done;
    reb_simulation_free(r);
    return d;
}

/* REBOUND's own ias15 - its default integrator, epsilon 1e-9 and PRS23,
 * which ADAPT_EPS and the shim's default adaptive_mode match - through
 * its own Simulationarchive. Binary64 only: it is the binary64 oracle. */
static unsigned char *rebound_rejected(int via_integrate, size_t *len){
    static const char *REB = "gate_real_reb.bin";
    struct reb_simulation *r = reb_simulation_create();
    r->G = 1.0;
    r->dt = 0.01;
    add_bodies(r);
    r->particles[2].vz = REJ_VZ2;
    reb_simulation_steps(r, REJ_STEPS_A);
    remove(REB);
    reb_simulation_save_to_file(r, REB);
    reb_simulation_free(r);
    r = reb_simulation_create_from_file((char*)REB, 0);
    if (!r){ *len = 0; return NULL; }
    rej_second_part(r, via_integrate, NULL);
    unsigned char *s = snap(r, len);
    reb_simulation_free(r);
    remove(REB);
    return s;
}

static int rejected_case(int format, const char *fname, int via_integrate){
    const char *what = via_integrate
        ? "a rejected first attempt after the load, then integrate to t + 1"
        : "a rejected first attempt after the load, then 20 steps";
    int ok = 1;
    double first_a = 0, first_b = 0;
    unsigned char ta[N_TIME * 32], tb[N_TIME * 32];
    size_t na, nb2, tw;
    uint64_t da, db;

    /* uninterrupted */
    struct reb_simulation *r = build_rejected(format);
    reb_simulation_steps(r, REJ_STEPS_A);
    rej_second_part(r, via_integrate, &first_a);
    unsigned char *sa = snap(r, &na);
    da = wide_digest(r);
    tw = time_bytes(ta);
    reb_simulation_free(r);

    /* with the checkpoint where the first part ends */
    r = build_rejected(format);
    reb_simulation_steps(r, REJ_STEPS_A);
    if (cft_archive_bind(r)){ printf("  %-6s FAIL  cft_archive_bind\n", fname); free(sa); return 0; }
    remove(ARCHIVE);
    reb_simulation_save_to_file(r, ARCHIVE);
    reb_simulation_free(r);
    scrub_time(format);
    enum cft_archive_status st;
    r = cft_archive_load(ARCHIVE, 0, format, NULL, &st);
    if (!r){ printf("  %-6s FAIL  load: %s\n", fname, cft_archive_status_str(st)); free(sa); return 0; }
    rej_second_part(r, via_integrate, &first_b);
    unsigned char *sb = snap(r, &nb2);
    db = wide_digest(r);
    time_bytes(tb);
    reb_simulation_free(r);

    if (!via_integrate){
        double first_n = rej_unrequested_first(format);
        int shorter = first_a > 0 && first_a < REJ_DT;
        int heeded  = memcmp(&first_a, &first_n, sizeof first_a) != 0;
        int same    = memcmp(&first_a, &first_b, sizeof first_a) == 0;
        int rejected = shorter && heeded && same;
        const char *why =
              rejected ? ": its first attempt was rejected, in both runs"
            : !shorter ? ": NOT a rejection, so this proves nothing"
            : !heeded  ? ": the request changed nothing, so this proves nothing"
            : memcmp(&first_b, &first_n, sizeof first_b) == 0
                       ? ": the resumed run took the step with no request - it never saw the request"
                       : ": the resumed run's first step is not the uninterrupted run's";
        printf("  %-6s %s  asked for dt %a after the load, the first step taken was %a "
               "(uninterrupted) and %a (resumed), against %a with no request%s\n", fname,
               rejected ? "ok  " : "FAIL", (double)REJ_DT, first_a, first_b, first_n, why);
        if (!rejected) ok = 0;
    }
    if (st != CFT_ARCHIVE_EXACT || da != db || na != nb2 || memcmp(sa, sb, na) != 0
            || !tw || memcmp(ta, tb, N_TIME * tw) != 0){
        printf("  %-6s FAIL  %s, across a checkpoint, is not the uninterrupted run (load %s; "
               "wide state %016llx against %016llx)\n", fname, what, cft_archive_status_str(st),
               (unsigned long long)da, (unsigned long long)db);
        if (tw) time_diff(fname, ta, tb, tw);
        ok = 0;
    }else{
        printf("  %-6s PASS  %s, across a checkpoint: %lu values, the wide state (%016llx) and "
               "the clock and steps the uninterrupted run's\n", fname, what,
               (unsigned long)(na / sizeof(double)), (unsigned long long)da);
    }

    /* And at binary64 the answer from REBOUND alone. */
    if (format == CFT_FP64){
        size_t nr = 0;
        unsigned char *sr = rebound_rejected(via_integrate, &nr);
        int same = sr && nr == nb2 && memcmp(sr, sb, nr) == 0;
        printf("  %-6s %s  the resume is REBOUND's own ias15 across its own checkpoint, %lu "
               "values bit for bit%s\n", fname, same ? "ok  " : "FAIL",
               (unsigned long)(nb2 / sizeof(double)), same ? "" : " - IT IS NOT");
        if (!same){
            const double *x = (const double*)sr, *y = (const double*)sb;
            for (size_t i = 0, shown = 0; sr && i < nr / sizeof(double) && shown < 3; i++)
                if (memcmp(&x[i], &y[i], sizeof(double))){
                    printf("         value %2lu  REBOUND %a   resumed %a\n", (unsigned long)i, x[i], y[i]);
                    shown++;
                }
            ok = 0;
        }
        free(sr);
    }
    free(sa); free(sb);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 7: a registration whose field list does not match the file */
/* ------------------------------------------------------------------ */
/* cft_archive_finish_load() refuses a file whose fields did not reach
 * memory, one family at a time: the blobs (docs/VALIDATION.md entry 25,
 * where such a load was once certified "restored exactly"), the alias
 * family, and the clock family. Each is reachable only through a
 * registration whose descriptor list lacks names the file carries:
 * REBOUND's reader stops at the first one it cannot resolve. Until this
 * sequence none of the three refusals had a case (V3, 2026-11-02).
 *
 * The list the registered integrator reads with is swapped for this
 * format's list less one family, named by its length member, for one
 * load, and put back. Every such load must be refused. For the blob and
 * alias families above binary64 an earlier check refuses first - REBOUND
 * stops before cft_format, so the state keeps create()'s binary64 - and
 * the load is still refused; at binary64 it is the memory check that
 * refuses, and at every format for the clock family. */
extern struct reb_integrator_configuration *reb_integrator_configurations_custom;

static const struct reb_binarydata_field_descriptor **registered_list(void){
    for (size_t i = 0; reb_integrator_configurations_custom
                       && reb_integrator_configurations_custom[i].name; i++)
        if (!strcmp(reb_integrator_configurations_custom[i].name, CFT_IAS15_INTEGRATOR_NAME))
            return &reb_integrator_configurations_custom[i].callbacks.field_descriptor_list;
    return NULL;
}

/* The list the integrator is registered with - one for every format since
 * round 6's R7 - less every REB_POINTER field of one family, named by the
 * length array its fields are counted in (src/cft_ias15_fields.h). */
enum { FAM_BLOB, FAM_ALIAS, FAM_CLOCK };
static const struct reb_binarydata_field_descriptor *list_without(int fam){
    static struct reb_binarydata_field_descriptor l[512];
    const struct reb_binarydata_field_descriptor *f = cft_archive_descriptor_list(CFT_FP64);
    int n = 0;
    for (; f && f->name[0] && n < 511; f++){
        int in = f->dtype == REB_POINTER
              && (fam == FAM_BLOB  ? CFT_IN_LENGTHS(blob_bytes, f->offset_N)
                : fam == FAM_ALIAS ? CFT_IN_LENGTHS(alias_bytes, f->offset_N)
                :                    CFT_IN_LENGTHS(clock_field_bytes, f->offset_N));
        if (!in) l[n++] = *f;
    }
    memset(&l[n], 0, sizeof l[n]);
    return l;
}

static int mismatched_case(int format, const char *fname, const char *family, int fam,
                           const char *path){
    const struct reb_binarydata_field_descriptor **reg = registered_list();
    if (!reg){ printf("  %-6s FAIL  the integrator is not registered under \"%s\"\n",
                      fname, CFT_IAS15_INTEGRATOR_NAME); return 0; }
    const struct reb_binarydata_field_descriptor *saved = *reg;
    enum cft_archive_status st = CFT_ARCHIVE_EXACT;
    *reg = list_without(fam);
    struct reb_simulation *b = cft_archive_load(path, 0, format, NULL, &st);
    *reg = saved;
    int good = !b && st == CFT_ARCHIVE_BAD;
    printf("  %-6s %s  a registration without the %s family, loading a file that has it: %s\n",
           fname, good ? "ok  " : "FAIL", family,
           good ? "refused" : cft_archive_status_str(st));
    if (b) reb_simulation_free(b);
    return good;
}

/* Writes the archive one case loads: plain or after a removal, and with
 * this tree's field list or the one before 2026-11-02 (old_list()). */
static int write_mm(int format, const char *path, int removal, int old){
    struct reb_simulation *r = build(format, 0.01);
    reb_simulation_steps(r, 3);
    if (removal){
        reb_simulation_remove_particle(r, REMOVE_INDEX);
        reb_simulation_steps(r, 3);
    }
    if (cft_archive_bind(r)){ reb_simulation_free(r); return 0; }
    if (old) r->integrator.callbacks.field_descriptor_list = old_list(format);
    remove(path);
    reb_simulation_save_to_file(r, path);
    reb_simulation_free(r);
    return 1;
}

/* Each family's refusal is held where it is the LAST line of defence.
 * REBOUND stops at the first name it cannot resolve, so a registration
 * missing the blobs loses every family after them too, and in a file of
 * today's the clock family's refusal would catch it first. So the blob
 * and alias cases load archives written with the field list before
 * 2026-11-02, which have no clock family, and only the clock case loads
 * today's. */
static int mismatched_all(int format, const char *fname){
    static const char *MM = "gate_real_mm.bin", *MMO = "gate_real_mm_old.bin",
                      *MMA = "gate_real_mm_alias_old.bin";
    int ok = 1;
    if (!write_mm(format, MM, 0, 0) || !write_mm(format, MMO, 0, 1) || !write_mm(format, MMA, 1, 1)){
        printf("  %-6s FAIL  could not write the archives these cases load\n", fname);
        return 0;
    }
    ok = mismatched_case(format, fname, "clock", FAM_CLOCK, MM) && ok;
    ok = mismatched_case(format, fname, "blob", FAM_BLOB, MMO) && ok;
    ok = mismatched_case(format, fname, "alias", FAM_ALIAS, MMA) && ok;
    remove(MM);
    remove(MMO);
    remove(MMA);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 8: what a load refuses, or says, by name (round 6, R7)     */
/* ------------------------------------------------------------------ */
/* Item 6. AN UNBOUND SAVE FROM BEFORE 1.0. A build before 1.0 registered
 * its integrator with the binary64 list, so a save above binary64 without
 * cft_archive_bind() wrote every wide blob at 8 bytes an element; REBOUND's
 * own load then handed the shim those short buffers, and the shim copied a
 * whole format's worth out of each: a heap over-read and a run that went
 * on from a wrong state with status 0 (R7a, MEASURED). pre10_unbound_list()
 * is that list, derived from this build's one list as old_list() derives
 * the list before 2026-11-02, so the file is the one such a build wrote.
 * Above binary64 every load path must refuse it by name - cft_archive_load,
 * REBOUND's own load at its first step (the shim's length check, which is
 * the only thing REBOUND's load reaches), and REBOUND's load followed by
 * cft_archive_finish_load. At binary64 the same save is the bound one and
 * must load exactly.
 *
 * Item 7. THE ARCHIVE'S OWN CHECKS, each by a planted mismatch written
 * into a real archive: cft_archive_version 2 is refused at both load paths;
 * a cft_abi of 0.17 loads, says so once as a REBOUND warning, and the
 * state takes this build's; a constants digest one bit off is refused by
 * the first step, whichever path loaded it. And the probe's identity: a
 * field of exactly CFT_ARCHIVE_IDENTITY_MAX bytes, its terminator
 * included, is whole, and one byte more is cut (VR1 measured the first
 * called cut).
 *
 * Every refusal is held by its sentence, not by its status alone, and the
 * sentence by its whole length, under REBOUND's store. */
extern const size_t reb_messages_max_N;

static const struct reb_binarydata_field_descriptor *pre10_unbound_list(void){
    static struct reb_binarydata_field_descriptor l[512];
    const struct reb_binarydata_field_descriptor *f = cft_archive_descriptor_list(CFT_FP64);
    int n = 0;
    for (; f && f->name[0] && n < 511; f++){
        if (!strcmp(f->name, "cft_archive_version")) continue;     /* none before 1.0 */
        l[n] = *f;
        if (f->dtype == REB_POINTER && CFT_IN_LENGTHS(blob_bytes, f->offset_N)){
            l[n].element_size = 8; l[n].offset_N = CFT_OFF(n_elem);
        }else if (f->dtype == REB_POINTER && CFT_IN_LENGTHS(alias_bytes, f->offset_N)){
            l[n].element_size = 8; l[n].offset_N = CFT_OFF(hiwater_n_elem);
        }
        n++;
    }
    memset(&l[n], 0, sizeof l[n]);
    return l;
}

/* The first stored error, without its type byte, and how many there are. */
static const char *first_error(struct reb_simulation *r, int *n_err){
    const char *e = NULL;
    *n_err = 0;
    for (size_t i = 0; r->messages && i < reb_messages_max_N; i++)
        if (r->messages[i] && r->messages[i][0] == 'e'){ if (!e) e = r->messages[i] + 1; (*n_err)++; }
    return e;
}
static const char *first_warning(struct reb_simulation *r){
    for (size_t i = 0; r->messages && i < reb_messages_max_N; i++)
        if (r->messages[i] && r->messages[i][0] == 'w') return r->messages[i] + 1;
    return NULL;
}

/* A planted archive: 3 steps, then `plant` writes into the state, then
 * the save. plant 0 is none. */
enum { PLANT_NONE, PLANT_UNBOUND, PLANT_VERSION, PLANT_ABI, PLANT_DIGEST };
static int write_planted(int format, const char *path, int plant){
    struct reb_simulation *r = build(format, 0.01);
    reb_simulation_steps(r, 3);
    struct cft_ias15_state *s = cft_ias15_get_state(r);
    if (!s || r->status == REB_STATUS_GENERIC_ERROR){ reb_simulation_free(r); return 0; }
    if (plant == PLANT_UNBOUND) r->integrator.callbacks.field_descriptor_list = pre10_unbound_list();
    if (plant == PLANT_VERSION) s->archive_version = 2;
    if (plant == PLANT_ABI){ memset(s->cft_abi, 0, sizeof s->cft_abi); memcpy(s->cft_abi, "0.17", 4); }
    if (plant == PLANT_DIGEST) s->constants_digest ^= 1;
    remove(path);
    reb_simulation_save_to_file(r, path);
    reb_simulation_free(r);
    return 1;
}

/* REBOUND's own load and one step, with the store on: what the step did. */
static int reb_load_step(const char *path, int *status, const char **err, int *n_err,
                         const char **warn, double *t0, double *t1, char *keep, size_t nkeep){
    struct reb_simulation *r = reb_simulation_create_from_file((char*)path, 0);
    if (!r) return 0;
    r->save_messages = 1;
    *t0 = r->t;
    reb_simulation_steps(r, 1);
    *t1 = r->t;
    *status = (int)r->status;
    const char *e = first_error(r, n_err), *w = first_warning(r);
    keep[0] = '\0';
    if (e) snprintf(keep, nkeep, "%s", e);
    else if (w) snprintf(keep, nkeep, "%s", w);
    *err = e ? keep : NULL;
    *warn = (!e && w) ? keep : NULL;
    reb_simulation_free(r);
    return 1;
}

/* A copy of a one-snapshot archive with one field of it rewritten (round 6,
 * R7; VR7's A, B and C): its data replaced by n bytes of data, or the field
 * taken out when n < 0. Snapshot 0's blob is all zeros, so no offset moves.
 * Returns 1 when the field was found, once. */
static int plant_field(const char *in, const char *out, const char *field, const void *data, long n){
    FILE *f = fopen(in, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)size), *o = malloc((size_t)size + (n > 0 ? (size_t)n : 0) + 64);
    if (!b || !o || fread(b, (size_t)size, 1, f) != 1){ fclose(f); free(b); free(o); return 0; }
    fclose(f);
    size_t i = 64, k = 64;                    /* the header */
    int found = 0;
    memcpy(o, b, 64);
    while (i + sizeof(struct reb_binarydata_field) <= (size_t)size){
        struct reb_binarydata_field fl;
        memcpy(&fl, b + i, sizeof fl);
        const char *name = (const char *)b + i + sizeof fl;
        const size_t whole = sizeof fl + (size_t)fl.size_name + (size_t)fl.size_data;
        if (!strcmp(name, field)){
            found++;
            if (n >= 0){
                struct reb_binarydata_field nf = fl;
                nf.size_data = (uint64_t)n;
                memcpy(o + k, &nf, sizeof nf); k += sizeof nf;
                memcpy(o + k, name, (size_t)fl.size_name); k += (size_t)fl.size_name;
                if (n) memcpy(o + k, data, (size_t)n);
                k += (size_t)n;
            }
        }else{
            memcpy(o + k, b + i, whole); k += whole;
        }
        i += whole;
        if (!strcmp(name, "end")){ memcpy(o + k, b + i, (size_t)size - i); k += (size_t)size - i; break; }
    }
    f = found == 1 ? fopen(out, "wb") : NULL;
    if (f){ fwrite(o, k, 1, f); fclose(f); }
    free(b); free(o);
    return found == 1 && f != NULL;
}

/* A copy of a one-snapshot archive with one field added just before "end"
 * (round 6, R7; item 6). Snapshot 0's blob is all zeros, so no offset
 * moves. Returns 1 when the copy was written. */
static int add_field(const char *in, const char *out, const char *field, const void *data, size_t n){
    FILE *f = fopen(in, "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    const size_t ln = strlen(field) + 1;
    unsigned char *b = malloc((size_t)size), *o = malloc((size_t)size + sizeof(struct reb_binarydata_field) + ln + n);
    if (!b || !o || fread(b, (size_t)size, 1, f) != 1){ fclose(f); free(b); free(o); return 0; }
    fclose(f);
    size_t i = 64, k = 64;
    int done = 0;
    memcpy(o, b, 64);
    while (i + sizeof(struct reb_binarydata_field) <= (size_t)size){
        struct reb_binarydata_field fl;
        memcpy(&fl, b + i, sizeof fl);
        const char *name = (const char *)b + i + sizeof fl;
        const size_t whole = sizeof fl + (size_t)fl.size_name + (size_t)fl.size_data;
        if (!strcmp(name, "end")){
            struct reb_binarydata_field nf = fl;
            nf.size_name = ln;
            nf.size_data = n;
            memcpy(o + k, &nf, sizeof nf); k += sizeof nf;
            memcpy(o + k, field, ln); k += ln;
            memcpy(o + k, data, n); k += n;
            memcpy(o + k, b + i, (size_t)size - i); k += (size_t)size - i;
            done = 1;
            break;
        }
        memcpy(o + k, b + i, whole); k += whole;
        i += whole;
    }
    f = done ? fopen(out, "wb") : NULL;
    if (f){ fwrite(o, k, 1, f); fclose(f); }
    free(b); free(o);
    return done && f != NULL;
}

/* A copy of a one-snapshot archive with every field of this integrator's
 * taken out but cft_format and cft_archive_version (round 6, R7; VR7's
 * second look, item 3). Returns how many were taken out, or -1. */
static int strip_cft_fields(const char *in, const char *out){
    FILE *f = fopen(in, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)size), *o = malloc((size_t)size);
    if (!b || !o || fread(b, (size_t)size, 1, f) != 1){ fclose(f); free(b); free(o); return -1; }
    fclose(f);
    const char *pre = "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_";
    const size_t lp = strlen(pre);
    size_t i = 64, k = 64;
    int taken = 0, done = 0;
    memcpy(o, b, 64);
    while (i + sizeof(struct reb_binarydata_field) <= (size_t)size){
        struct reb_binarydata_field fl;
        memcpy(&fl, b + i, sizeof fl);
        const char *fld = (const char *)b + i + sizeof fl;
        const size_t whole = sizeof fl + (size_t)fl.size_name + (size_t)fl.size_data;
        if (!strncmp(fld, pre, lp) && strcmp(fld + lp, "format") && strcmp(fld + lp, "archive_version"))
            taken++;
        else{
            memcpy(o + k, b + i, whole);
            k += whole;
        }
        i += whole;
        if (!strcmp(fld, "end")){ memcpy(o + k, b + i, (size_t)size - i); k += (size_t)size - i; done = 1; break; }
    }
    int ret = -1;
    if (done && (f = fopen(out, "wb")) != NULL){ fwrite(o, k, 1, f); fclose(f); ret = taken; }
    free(b); free(o);
    return ret;
}

/* A copy of a one-snapshot archive in which every field of one family -
 * the integrator's REB_POINTER fields whose length member lies in [lo, hi)
 * of the state, read from the descriptor list - is grown or cut to
 * `bytes` (its data kept, zeros after), and the size_t field `name` is set
 * to `value` (round 6, R7; the bounds). Returns how many family fields
 * were rewritten, or -1 when `name` was not found once. */
static int resize_family(const char *in, const char *out, size_t lo, size_t hi, uint64_t bytes,
                         const char *name, size_t value){
    FILE *f = fopen(in, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)size);
    if (!b || fread(b, (size_t)size, 1, f) != 1){ fclose(f); free(b); return -1; }
    fclose(f);
    unsigned char *o = malloc((size_t)size + 128 * (size_t)bytes + 64);
    if (!o){ free(b); return -1; }
    const char *pre = "integrator." CFT_IAS15_INTEGRATOR_NAME ".";
    const size_t lp = strlen(pre);
    size_t i = 64, k = 64;
    int n_fam = 0, n_set = 0, done = 0;
    memcpy(o, b, 64);
    while (i + sizeof(struct reb_binarydata_field) <= (size_t)size){
        struct reb_binarydata_field fl;
        memcpy(&fl, b + i, sizeof fl);
        const char *fld = (const char *)b + i + sizeof fl;
        const unsigned char *data = b + i + sizeof fl + (size_t)fl.size_name;
        const size_t whole = sizeof fl + (size_t)fl.size_name + (size_t)fl.size_data;
        const int ours = !strncmp(fld, pre, lp);
        int fam = 0;
        for (const struct reb_binarydata_field_descriptor *d = cft_ias15_field_descriptor_list;
             ours && d->name[0]; d++)
            if (d->dtype == REB_POINTER && !strcmp(d->name, fld + lp) && d->offset_N >= lo && d->offset_N < hi){
                fam = 1;
                break;
            }
        if (fam){
            struct reb_binarydata_field nf = fl;
            const size_t keep = fl.size_data < bytes ? (size_t)fl.size_data : (size_t)bytes;
            nf.size_data = bytes;
            memcpy(o + k, &nf, sizeof nf); k += sizeof nf;
            memcpy(o + k, fld, (size_t)fl.size_name); k += (size_t)fl.size_name;
            memcpy(o + k, data, keep);
            memset(o + k + keep, 0, (size_t)bytes - keep);
            k += (size_t)bytes;
            n_fam++;
        }else if (ours && !strcmp(fld + lp, name) && fl.size_data == sizeof value){
            memcpy(o + k, b + i, sizeof fl + (size_t)fl.size_name); k += sizeof fl + (size_t)fl.size_name;
            memcpy(o + k, &value, sizeof value); k += sizeof value;
            n_set++;
        }else{
            memcpy(o + k, b + i, whole); k += whole;
        }
        i += whole;
        if (!strcmp(fld, "end")){ memcpy(o + k, b + i, (size_t)size - i); k += (size_t)size - i; done = 1; break; }
    }
    int ret = -1;
    if (done && n_set == 1 && (f = fopen(out, "wb")) != NULL){ fwrite(o, k, 1, f); fclose(f); ret = n_fam; }
    free(b); free(o);
    return ret;
}

static int sentence_ok(const char *fname, const char *what, const char *s, const char *must){
    const size_t cut = (size_t)REB_STRING_SIZE_MAX - 2;      /* REBOUND's store keeps this many */
    int good = s && strstr(s, must) && strlen(s) < cut;
    printf("  %-6s %s  %s: %s\n", fname, good ? "ok  " : "FAIL", what,
           s ? s : "(no message at all)");
    if (s && strlen(s) >= cut)
        printf("  %-6s FAIL  that sentence is %zu characters, and REBOUND's store keeps %zu\n",
               fname, strlen(s), cut);
    return good;
}

/* Every load path refuses the archive at P: cft_archive_load, REBOUND's own
 * load and a step (by its sentence, which must carry `must`), and REBOUND's
 * load plus cft_archive_finish_load. */
static int three_paths_refuse(const char *fname, const char *what, const char *P, int format,
                              const char *must){
    int ok = 1, status, n_err;
    const char *err, *warn;
    double t0, t1;
    char keep[600], label[300];
    enum cft_archive_status st;
    struct reb_simulation *b = cft_archive_load(P, 0, format, NULL, &st);
    {
        int good = !b && (int)st < 0;
        printf("  %-6s %s  %s, cft_archive_load: %s\n", fname, good ? "ok  " : "FAIL", what,
               cft_archive_status_str(st));
        ok = good && ok;
        if (b) reb_simulation_free(b);
    }
    if (reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
        int good = status == REB_STATUS_GENERIC_ERROR && t0 == t1;
        snprintf(label, sizeof label, "%s, REBOUND's own load and a step, refused", what);
        ok = sentence_ok(fname, label, err, must) && good && ok;
    }else{
        printf("  %-6s FAIL  %s: REBOUND's own load returned no simulation\n", fname, what);
        ok = 0;
    }
    {
        struct reb_simulation *r = reb_simulation_create_from_file((char*)P, 0);
        struct cft_archive_info info;
        enum cft_archive_status fs = CFT_ARCHIVE_BAD;
        if (r && !cft_archive_probe(P, 0, &info)) fs = cft_archive_finish_load(r, &info, format, NULL);
        int good = r && (int)fs < 0;
        printf("  %-6s %s  %s, REBOUND's own load then cft_archive_finish_load: %s\n", fname,
               good ? "ok  " : "FAIL", what, cft_archive_status_str(fs));
        ok = good && ok;
        if (r) reb_simulation_free(r);
    }
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 16 (round 6, R7; decision 14): a checkpoint saved between a
 * body-count change and the next step resumes, bit for bit, by every
 * load path.
 *
 *   an add:    one removed, 3 steps, then two added, the second past the
 *              mark (4 particles became 3, then 5), saved at once;
 *   a removal: 5 steps, one removed (4 became 3), saved at once;
 *   a merge:   VR3's four bodies, two of which meet; REBOUND's own
 *              collision search merges them inside the step, and REBOUND's
 *              own snapshot (simulationarchive_auto_step), armed before
 *              the first step, catches the state after it - which is how a
 *              user meets this.
 *
 * At accurate = 0 and at 1, but the merge at accurate = 0 above binary64,
 * which the drop-in refuses by design. Each save is loaded by
 * cft_archive_load, by REBOUND's own load and a step, and by REBOUND's load
 * plus cft_archive_finish_load, and CC_HOLD steps are taken: every step's
 * particles, wide digest and engine clock are held to the uninterrupted
 * run's. Then a copy of the accurate = 0 removal's save whose cft_n_elem
 * disagrees with its own blobs is refused by every path. */
#define CC_HOLD 10
enum { CC_ADD, CC_REMOVE, CC_MERGE, CC_EVENTS };
static const char *const cc_name[CC_EVENTS] = { "an add", "a removal", "a merge" };
struct cc_rec { unsigned char *snap; size_t len; uint64_t digest; unsigned char clock[N_TIME * 32]; size_t cw; };

static void cc_take(struct reb_simulation *r, struct cc_rec *out, int with_clock){
    out->snap = snap(r, &out->len);
    out->digest = wide_digest(r);
    memset(out->clock, 0, sizeof out->clock);
    out->cw = with_clock ? time_bytes(out->clock) : 0;
}
static int cc_same(const struct cc_rec *a, const struct cc_rec *b){
    return a->len == b->len && !memcmp(a->snap, b->snap, a->len) && a->digest == b->digest
        && a->cw == b->cw && !memcmp(a->clock, b->clock, sizeof a->clock);
}

static struct reb_simulation *cc_build(int format, int accurate, int event){
    struct reb_simulation *r = reb_simulation_create();
    r->G = 1.0;
    r->dt = 0.01;
    if (event == CC_MERGE){
        /* VR3's system (tools/cases_view.c's meet4): a star, two planets
         * that meet - the second 0.1 rad behind and 5% faster - and an
         * outer planet that takes no part */
        static const double b[4][7] = {
            { 1.0,    0.0,                  0.0,                  0.0, 0.0,           0.0,                0.0 },
            { 1.0e-3, 1.0,                  0.0,                  0.0, 0.0,           1.0,                0.0 },
            { 1.0e-3, 0.99500416527802582, -0.099833416646828155, 0.0, 0.10482508748, 1.0447543735419271, 0.0 },
            { 1.0e-3, 3.0,                  0.0,                  0.0, 0.0,           0.57735026918962573, 0.0 },
        };
        for (int i = 0; i < 4; i++){
            struct reb_particle p;
            memset(&p, 0, sizeof p);
            p.m = b[i][0]; p.x = b[i][1]; p.y = b[i][2]; p.z = b[i][3];
            p.vx = b[i][4]; p.vy = b[i][5]; p.vz = b[i][6];
            p.r = i < 3 ? 0.02 : 0.0;
            reb_simulation_add(r, p);
        }
        r->collision = REB_COLLISION_DIRECT;
        r->collision_resolve = reb_collision_resolve_merge;
    }else add_bodies(r);
    struct cft_ias15_state *s = reb_simulation_set_integrator(r, CFT_IAS15_INTEGRATOR_NAME);
    if (!s){ fprintf(stderr, "gate_real: set_integrator failed\n"); exit(2); }
    s->epsilon = 0.0;
    s->format = format;
    s->accurate = accurate;
    return r;
}

/* To the event, and through it. With `path`, the state just after it is
 * saved there: at once for an add and a removal, and by REBOUND's own
 * snapshot for the merge, armed before the first step. Returns the
 * snapshot that holds it, or -1 on a refusal or no event. */
static long cc_to_event(struct reb_simulation *r, int event, const char *path, size_t n[3]){
    n[0] = n[1] = n[2] = r->N;
    if (event == CC_ADD){
        reb_simulation_steps(r, 3);
        reb_simulation_remove_particle(r, 1);
        n[1] = r->N;
        reb_simulation_steps(r, 3);
        add_extra(r);
        struct reb_particle p;
        memset(&p, 0, sizeof p);
        p.m = 1.0e-6; p.x = 0.0; p.y = 7.0; p.vx = -0.3779644730092272;   /* past the mark */
        reb_simulation_add(r, p);
        n[2] = r->N;
    }else if (event == CC_REMOVE){
        reb_simulation_steps(r, 5);
        reb_simulation_remove_particle(r, 1);
        n[1] = n[2] = r->N;
    }else{
        /* Armed before the first step, as a user arms it: snapshot 0 then
         * holds no wide state, and the merge's snapshot is a diff over it
         * - item 6's case too (round 6, R7; snapshot0_case below). */
        if (path){ remove(path); reb_simulation_save_to_file_step(r, path, 1); }
        reb_simulation_steps(r, 5);
        for (int s = 0; s < 400 && r->status != REB_STATUS_GENERIC_ERROR; s++){
            const size_t before = r->N;
            reb_simulation_steps(r, 1);
            if (r->N < before){ n[0] = before; n[1] = n[2] = r->N; break; }
        }
        if (n[1] == n[0]) return -1;
        if (!path) return 0;
        struct reb_simulationarchive *sa = reb_simulationarchive_create_from_file(path);
        const long last = sa ? (long)sa->nblobs - 1 : -1;
        if (sa) reb_simulationarchive_free(sa);
        return r->status == REB_STATUS_GENERIC_ERROR ? -1 : last;
    }
    if (r->status == REB_STATUS_GENERIC_ERROR) return -1;
    if (path){ remove(path); reb_simulation_save_to_file(r, path); }
    return 0;
}

static int count_change_case(int format, const char *fname){
    static const char *P = "gate_real_cc.bin";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    int ok = 1;
    for (int accurate = 0; accurate <= 1; accurate++)
    for (int event = 0; event < CC_EVENTS; event++){
        if (event == CC_MERGE && !accurate && format != CFT_FP64){
            printf("  %-6s ..    item 16, accurate = 0, %s: refused above binary64 by design "
                   "(a collision needs accurate = 1 there), and held at binary64\n", fname, cc_name[event]);
            continue;
        }
        /* the uninterrupted run */
        struct cc_rec u[CC_HOLD + 1], g[CC_HOLD + 1];
        size_t n[3];
        struct reb_simulation *r = cc_build(format, accurate, event);
        if (cc_to_event(r, event, NULL, n) < 0){
            printf("  %-6s FAIL  item 16, accurate = %d, %s: the uninterrupted run was refused or "
                   "never met its event\n", fname, accurate, cc_name[event]);
            reb_simulation_free(r); ok = 0; continue;
        }
        cc_take(r, &u[0], 0);
        for (int k = 1; k <= CC_HOLD; k++){ reb_simulation_steps(r, 1); cc_take(r, &u[k], 1); }
        reb_simulation_free(r);
        /* the run that saves at that moment */
        size_t nc[3];
        r = cc_build(format, accurate, event);
        const long sn = cc_to_event(r, event, P, nc);
        reb_simulation_free(r);
        const int physics = event == CC_ADD ? n[1] == n[0] - 1 && n[2] == n[0] + 1 : n[1] == n[0] - 1;
        char what[160];
        if (event == CC_ADD)
            snprintf(what, sizeof what, "%zu particles became %zu, then %zu, past the mark, saved at once", n[0], n[1], n[2]);
        else if (event == CC_REMOVE)
            snprintf(what, sizeof what, "a removal: %zu particles became %zu, saved at once", n[0], n[1]);
        else
            snprintf(what, sizeof what, "a merge removed one: %zu particles became %zu, caught by REBOUND's own "
                     "snapshot %ld", n[0], n[1], sn);
        int same_all = sn >= 0 && physics && nc[0] == n[0] && nc[1] == n[1] && nc[2] == n[2];
        char said[3][48];
        for (int pth = 0; pth < 3; pth++){
            struct reb_simulation *b = NULL;
            int bad = 0;
            if (pth == 0){
                enum cft_archive_status st;
                b = sn >= 0 ? cft_archive_load(P, sn, format, NULL, &st) : NULL;
                bad = !b || st != CFT_ARCHIVE_EXACT;
            }else{
                b = sn >= 0 ? reb_simulation_create_from_file((char*)P, sn) : NULL;
                bad = !b;
                if (b && pth == 2){
                    struct cft_archive_info info;
                    bad = cft_archive_probe(P, sn, &info) ||
                          cft_archive_finish_load(b, &info, format, NULL) != CFT_ARCHIVE_EXACT;
                }
            }
            int same = 0;
            if (b && !bad){
                b->save_messages = 1;
                cc_take(b, &g[0], 0);
                same = cc_same(&u[0], &g[0]);
                free(g[0].snap);
                for (int k = 1; k <= CC_HOLD; k++){
                    reb_simulation_steps(b, 1);
                    cc_take(b, &g[k], 1);
                    same += cc_same(&u[k], &g[k]);
                    free(g[k].snap);
                }
                if (b->status == REB_STATUS_GENERIC_ERROR) same = -1;
            }
            if (b) reb_simulation_free(b);
            if (bad || same < 0) snprintf(said[pth], sizeof said[pth], "REFUSED");
            else snprintf(said[pth], sizeof said[pth], "%d of %d", same, CC_HOLD + 1);
            same_all = same_all && !bad && same == CC_HOLD + 1;
        }
        printf("  %-6s %s  item 16, accurate = %d, %s; identical to the run through it, at the "
               "load and %d steps on (particles, wide state, clock): %s %s, %s %s, %s %s\n",
               fname, same_all ? "ok  " : "FAIL", accurate, what, CC_HOLD,
               path_name[0], said[0], path_name[1], said[1], path_name[2], said[2]);
        ok = same_all && ok;
        for (int k = 0; k <= CC_HOLD; k++) free(u[k].snap);
        /* the copy whose own fields disagree (item 16's fifth control) */
        if (!accurate && event == CC_REMOVE && sn >= 0){
            static const char *Q = "gate_real_cc_bad.bin";
            char field[128];
            snprintf(field, sizeof field, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_n_elem");
            const size_t wrong = 3 * (n[0] + 1);
            const int planted = plant_field(P, Q, field, &wrong, (long)sizeof wrong);
            printf("  %-6s %s  item 16: that save with cft_n_elem %zu, against its own blobs of %zu bodies\n",
                   fname, planted ? "..  " : "FAIL", wrong, n[0]);
            ok = planted && three_paths_refuse(fname, "item 16, its own fields disagreeing", Q, format,
                                               "the archive's") && ok;
            remove(Q);
        }
    }
    remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 6: REBOUND's own snapshots, armed before the first step (round 6,
 * R7; the lead's ruling of 2026-12-02). Its interval and step snapshots
 * take snapshot 0 at their first heartbeat, before any step, when the
 * state holds no wide field at all, and every later snapshot is a diff
 * over it. Until 1.0 cft_archive_load and load + finish_load refused
 * every one of them, snapshot 0 included.
 *
 * Each kind is armed before the first step - the interval at an adaptive
 * step (epsilon 1e-9, REBOUND's default), the step one every SN_EVERY
 * steps at a fixed one - and the run takes SN_STEPS steps, each recorded
 * (particles, wide digest, the engine's clock). Every snapshot, 0
 * included, is loaded by all three paths and run on to SN_STEPS, held at
 * the load (particles and wide digest) and at every step after (and the
 * clock) to the run's record at the snapshot's own steps_done. */
#define SN_STEPS 40
#define SN_EVERY 10
#define SN_INTERVAL 1.0
static int snapshot0_case(int format, const char *fname){
    static const char *P = "gate_real_sn.bin";
    static const char *const kind[2] = { "REBOUND's interval snapshot (every 1.0), an adaptive step",
                                         "REBOUND's step snapshot (every 10), a fixed step" };
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    int ok = 1;
    for (int k = 0; k < 2; k++){
        struct cc_rec u[SN_STEPS + 1];
        struct reb_simulation *r = cc_build(format, 0, CC_REMOVE);
        if (k == 0) cft_ias15_get_state(r)->epsilon = 1e-9;
        remove(P);
        if (k == 0) reb_simulation_save_to_file_interval(r, P, SN_INTERVAL);
        else        reb_simulation_save_to_file_step(r, P, SN_EVERY);
        cc_take(r, &u[0], 0);
        for (int i = 1; i <= SN_STEPS; i++){ reb_simulation_steps(r, 1); cc_take(r, &u[i], 1); }
        const int run_ok = r->status != REB_STATUS_GENERIC_ERROR && r->steps_done == SN_STEPS;
        reb_simulation_free(r);
        struct reb_simulationarchive *sa = reb_simulationarchive_create_from_file(P);
        const long n = sa ? (long)sa->nblobs : 0;
        if (sa) reb_simulationarchive_free(sa);
        long resumed = 0, first_j = -1, at_zero = 0;
        int first_pth = -1;
        char first_said[64] = "";
        for (long j = 0; j < n; j++) for (int pth = 0; pth < 3; pth++){
            struct reb_simulation *b = NULL;
            enum cft_archive_status st = CFT_ARCHIVE_BAD;
            /* snapshot 0 holds no wide state: promoted, never "restored
             * exactly" (the lead's ruling 1 on VR7's second look) */
            const enum cft_archive_status want = j == 0 ? CFT_ARCHIVE_PROMOTED : CFT_ARCHIVE_EXACT;
            int bad = 0;
            if (pth == 0){
                b = cft_archive_load(P, j, format, NULL, &st);
                bad = !b || st != want;
            }else{
                b = reb_simulation_create_from_file((char*)P, j);
                bad = !b;
                if (b && pth == 2){
                    struct cft_archive_info info;
                    st = CFT_ARCHIVE_BAD;
                    if (!cft_archive_probe(P, j, &info)) st = cft_archive_finish_load(b, &info, format, NULL);
                    bad = st != want;
                }
            }
            int same = 0;
            const char *said = bad ? (pth == 1 ? "no simulation" : cft_archive_status_str(st)) : "";
            if (b && !bad){
                b->save_messages = 1;
                const uint64_t s0 = b->steps_done;
                if (s0 <= SN_STEPS){
                    struct cc_rec g;
                    cc_take(b, &g, 0);
                    same = g.len == u[s0].len && !memcmp(g.snap, u[s0].snap, g.len) && g.digest == u[s0].digest;
                    free(g.snap);
                    if (!same) said = "differs at the load";
                    for (uint64_t i = s0 + 1; i <= SN_STEPS && same; i++){
                        reb_simulation_steps(b, 1);
                        cc_take(b, &g, 1);
                        same = cc_same(&u[i], &g) && b->status != REB_STATUS_GENERIC_ERROR;
                        free(g.snap);
                        if (!same) said = b->status == REB_STATUS_GENERIC_ERROR ? "refused at a step"
                                                                               : "differs after a step";
                    }
                    if (same && s0 == 0) at_zero++;
                }else said = "steps_done past the run";
            }
            if (b) reb_simulation_free(b);
            if (same) resumed++;
            else if (first_j < 0){ first_j = j; first_pth = pth; snprintf(first_said, sizeof first_said, "%s", said); }
        }
        for (int i = 0; i <= SN_STEPS; i++) free(u[i].snap);
        /* the physics the case is named for: snapshots taken, 0 among them
         * before any step, and every one of them resumed by every path */
        const int good = run_ok && n >= 4 && resumed == 3 * n && at_zero == 3;
        printf("  %-6s %s  item 6, %s, armed before the first step: %ld snapshots, %ld of %ld loads "
               "(three paths each) resumed identical to the run to step %d, snapshot 0's by %ld of 3 "
               "(particles, wide state, clock); snapshot 0 promoted, the rest restored exactly\n",
               fname, good ? "ok  " : "FAIL", kind[k], n, resumed, 3 * n, SN_STEPS, at_zero);
        if (first_j >= 0)
            printf("  %-6s        the first that did not: snapshot %ld by %s: %s\n", fname, first_j,
                   path_name[first_pth], first_said);
        ok = good && ok;
    }
    remove(P);

    /* And a state that is not "none" but is not whole either is refused by
     * name at every path: a save before the first step with one wide field
     * added (some wide fields, not all), and one with a count and no wide
     * field. */
    {
        static const char *Q = "gate_real_sn0.bin", *Qb = "gate_real_sn0_bad.bin";
        struct reb_simulation *r = cc_build(format, 0, CC_REMOVE);
        const size_t n3 = 3 * r->N, w = cft_format_size((cft_format)format);
        remove(Q);
        reb_simulation_save_to_file(r, Q);
        reb_simulation_free(r);
        char field[128];
        unsigned char tw[32];
        memset(tw, 0, sizeof tw);
        snprintf(field, sizeof field, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_t");
        int planted = add_field(Q, Qb, field, tw, w);
        printf("  %-6s %s  item 6: a save before the first step with cft_t added, alone\n",
               fname, planted ? "..  " : "FAIL");
        ok = planted && three_paths_refuse(fname, "item 6, one wide field and not the rest", Qb, format,
                                           "the file is damaged") && ok;
        snprintf(field, sizeof field, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_n_elem");
        planted = plant_field(Q, Qb, field, &n3, (long)sizeof n3);
        printf("  %-6s %s  item 6: a save before the first step with cft_n_elem %zu and no wide field\n",
               fname, planted ? "..  " : "FAIL", n3);
        ok = planted && three_paths_refuse(fname, "item 6, a count and no wide field", Qb, format,
                                           "the file is damaged") && ok;
        remove(Q); remove(Qb);
    }

    /* An archive saved after 7 steps with its wide state taken out - every
     * cft_ field but cft_format and cft_archive_version - cannot be told
     * from a save before the first step, and both library paths say what
     * they do with it: promoted, with that provenance, never "restored
     * exactly" (VR7's second look, item 3; the lead's ruling 1). */
    {
        static const char *Q = "gate_real_strip0.bin", *Qs = "gate_real_strip.bin";
        struct reb_simulation *r = cc_build(format, 0, CC_REMOVE);
        reb_simulation_steps(r, 7);
        const double t_saved = r->t;
        remove(Q);
        reb_simulation_save_to_file(r, Q);
        reb_simulation_free(r);
        const int taken = strip_cft_fields(Q, Qs);
        enum cft_archive_status st = CFT_ARCHIVE_BAD, fs = CFT_ARCHIVE_BAD;
        int prov1 = -1, prov3 = -1;
        struct reb_simulation *b = cft_archive_load(Qs, 0, format, NULL, &st);
        if (b){
            struct cft_ias15_state *bs = cft_ias15_get_state(b);
            prov1 = bs ? bs->provenance : -1;
            reb_simulation_free(b);
        }
        struct reb_simulation *c = reb_simulation_create_from_file((char*)Qs, 0);
        if (c){
            struct cft_archive_info info;
            if (!cft_archive_probe(Qs, 0, &info)) fs = cft_archive_finish_load(c, &info, format, NULL);
            struct cft_ias15_state *cs = cft_ias15_get_state(c);
            prov3 = cs ? cs->provenance : -1;
            reb_simulation_free(c);
        }
        const int good = taken > 0 && t_saved > 0.0 && st == CFT_ARCHIVE_PROMOTED && fs == CFT_ARCHIVE_PROMOTED
                         && prov1 == CFT_PROV_PROMOTED && prov3 == CFT_PROV_PROMOTED;
        printf("  %-6s %s  item 6: an archive saved at t = %g with its wide state taken out (%d cft_ "
               "fields, cft_format and cft_archive_version kept): cft_archive_load %s, load + "
               "finish_load %s, provenance \"%s\" and \"%s\"\n", fname, good ? "ok  " : "FAIL", t_saved,
               taken, cft_archive_status_str(st), cft_archive_status_str(fs),
               prov1 >= 0 ? cft_ias15_provenance_str(prov1) : "?",
               prov3 >= 0 ? cft_ias15_provenance_str(prov3) : "?");
        ok = good && ok;
        remove(Q); remove(Qs);
    }
    return ok;
}

/* ------------------------------------------------------------------ */
/* Every count bounded before it multiplies a width (round 6, R7; the
 * lead's READ of 2026-12-02, at a6f7b2f). Each length check compares a
 * blob's bytes with a count times the width, and a count larger by
 * 3 x 2^64/w gives the same product: at fp128, 3 x 2^60 + 12 elements
 * "take" 192 bytes, the length of 12. Planted at accurate = 0, where a
 * load adopts the archive at its own count (item 16): cft_n_elem, and
 * then a removal's mark, each refused as damaged at every path.
 *
 * And the largest legal archive still loads: copies grown to
 * CFT_REBOUND_MAX_BODIES bodies - every state blob at that length, and
 * then a mark of that many bodies with every high-water array at its
 * length, the most the engine's mark (REBOUND's N_allocated here) can
 * reach - each loaded "restored exactly" by cft_archive_load and by load
 * + finish_load, and passed by the one check REBOUND's own load meets at
 * its first step; and one body more is refused at every path. This
 * process's engine is reserved for NBODY + 1 bodies, so the grown copies
 * are not stepped here: their step would be refused by the engine's
 * capacity, which is what cft_ias15_reserve() is for, and is not the
 * check under test. */
static int bounds_case(int format, const char *fname){
    static const char *P0 = "gate_real_bnd0.bin", *P1 = "gate_real_bnd1.bin", *P = "gate_real_bnd.bin";
    const char *pre = "integrator." CFT_IAS15_INTEGRATOR_NAME ".";
    const size_t w = cft_format_size((cft_format)format);
    const size_t lap = (size_t)3 * (SIZE_MAX / w + 1);                 /* 3 x 2^64/w */
    const size_t cap3 = (size_t)3 * (size_t)CFT_REBOUND_MAX_BODIES;
    const size_t blo = offsetof(struct cft_ias15_state, blob_bytes);
    const size_t bhi = blo + sizeof(((struct cft_ias15_state *)0)->blob_bytes);
    const size_t alo = offsetof(struct cft_ias15_state, alias_bytes);
    const size_t ahi = alo + sizeof(((struct cft_ias15_state *)0)->alias_bytes);
    char field[128];
    int ok = 1;

    /* the two archives: 4 bodies after 3 steps; a removal's, mark 4, live 3 */
    struct reb_simulation *r = build(format, 0.01);
    reb_simulation_steps(r, 3);
    const size_t n0 = 3 * r->N;
    remove(P0);
    reb_simulation_save_to_file(r, P0);
    reb_simulation_free(r);
    r = build(format, 0.01);
    reb_simulation_steps(r, 3);
    reb_simulation_remove_particle(r, 1);
    reb_simulation_steps(r, 2);
    struct cft_ias15_state *s = cft_ias15_get_state(r);
    const size_t n1 = 3 * r->N, h1 = s && CFT_IAS15_HAS_MARK(s) ? s->hiwater_n_elem : 0;
    remove(P1);
    reb_simulation_save_to_file(r, P1);
    reb_simulation_free(r);

    /* the count, wrapped */
    {
        const size_t v = n0 + lap;
        snprintf(field, sizeof field, "%scft_n_elem", pre);
        const int planted = plant_field(P0, P, field, &v, (long)sizeof v) && v * w == n0 * w;
        printf("  %-6s %s  bounds: cft_n_elem %zu planted as %zu, which times %zu bytes wraps to the "
               "blobs' own %zu\n", fname, planted ? "..  " : "FAIL", n0, v, w, n0 * w);
        ok = planted && three_paths_refuse(fname, "bounds, a count that wraps", P, format,
                                           "the file is damaged") && ok;
    }
    /* the mark, wrapped */
    {
        const size_t v = h1 + lap;
        snprintf(field, sizeof field, "%scft_hiwater_n_elem", pre);
        const int planted = h1 > n1 && plant_field(P1, P, field, &v, (long)sizeof v) && v * w == h1 * w;
        printf("  %-6s %s  bounds: a removal's mark of %zu (live %zu) planted as %zu, which times %zu "
               "bytes wraps to the arrays' own %zu\n", fname, planted ? "..  " : "FAIL", h1, n1, v, w, h1 * w);
        ok = planted && three_paths_refuse(fname, "bounds, a mark that wraps", P, format,
                                           "the file is damaged") && ok;
    }
    /* the largest legal archive, and one body more */
    for (int k = 0; k < 4; k++){
        const int mark = k >= 2, over = k & 1;
        const size_t v = cap3 + (over ? 3 : 0);
        const int n = mark ? resize_family(P1, P, alo, ahi, (uint64_t)v * w, "cft_hiwater_n_elem", v)
                           : resize_family(P0, P, blo, bhi, (uint64_t)v * w, "cft_n_elem", v);
        const int want_n = mark ? CFT_N_ALIAS_BLOBS : CFT_N_BLOBS;
        char what[160];
        snprintf(what, sizeof what, "bounds, %s of %zu bodies (%s)", mark ? "a mark" : "a count", v / 3,
                 over ? "one past the cap" : "the cap");
        printf("  %-6s %s  %s: %d of the %d %s fields grown to %zu bytes\n", fname,
               n == want_n ? "..  " : "FAIL", what, n, want_n, mark ? "high-water" : "state", v * w);
        if (n != want_n){ ok = 0; continue; }
        if (over){
            ok = three_paths_refuse(fname, what, P, format, "the file is damaged") && ok;
            continue;
        }
        enum cft_archive_status st = CFT_ARCHIVE_BAD, fs = CFT_ARCHIVE_BAD;
        struct reb_simulation *b = cft_archive_load(P, 0, format, NULL, &st);
        const int loaded = b != NULL;
        if (b) reb_simulation_free(b);
        char why[512] = "";
        int ck = -1;
        struct reb_simulation *c = reb_simulation_create_from_file((char*)P, 0);
        if (c){
            struct cft_archive_info info;
            /* what REBOUND's own load meets at its first step, before
             * finish_load touches the state */
            ck = cft_ias15_check_loaded(cft_ias15_get_state(c), 0, 3 * c->N, why, sizeof why);
            if (!cft_archive_probe(P, 0, &info)) fs = cft_archive_finish_load(c, &info, format, NULL);
            reb_simulation_free(c);
        }
        const int good = loaded && st == CFT_ARCHIVE_EXACT && ck == CFT_CHECK_OK && fs == CFT_ARCHIVE_EXACT;
        printf("  %-6s %s  %s: cft_archive_load %s; the one check, on REBOUND's own load: %s; "
               "load + finish_load %s\n", fname, good ? "ok  " : "FAIL", what, cft_archive_status_str(st),
               ck == CFT_CHECK_OK ? "passes" : why, cft_archive_status_str(fs));
        ok = good && ok;
    }
    remove(P0); remove(P1); remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* The mark's bytes (round 6, R7; the lead's ruling 2 on VR7's second
 * look). A save before the first step writes cft_hiwater_n_elem as 0, as
 * b4df656 did: a state with no mark holds 0. The 2^64-1 that R7's builds
 * from 7d8b1db to 2701e2d wrote there is read as no mark by every path:
 * a stepped archive with no high-water arrays and that mark loads by all
 * three, and the high-water arrays beside it, or beside a mark of 0, are
 * refused by all three, as beside an absent mark (VR7's A). */
static int mark_case(int format, const char *fname){
    static const char *P0 = "gate_real_mk0.bin", *P = "gate_real_mk.bin";
    char field[128];
    int ok = 1;
    snprintf(field, sizeof field, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_hiwater_n_elem");
    /* a save before the first step */
    {
        struct reb_simulation *r = build(format, 0.01);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        struct cft_archive_info info;
        memset(&info, 0, sizeof info);
        const int good = !cft_archive_probe(P0, 0, &info) && info.has_hiwater && info.hiwater_n_elem == 0;
        printf("  %-6s %s  the mark: a save before the first step writes cft_hiwater_n_elem %llu "
               "(present %d), b4df656's 0\n", fname, good ? "ok  " : "FAIL",
               (unsigned long long)info.hiwater_n_elem, info.has_hiwater);
        ok = good && ok;
    }
    /* a stepped archive with no high-water arrays, its mark 2^64-1 */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        const size_t v = (size_t)-1;
        const int planted = plant_field(P0, P, field, &v, (long)sizeof v);
        enum cft_archive_status st = CFT_ARCHIVE_BAD, fs = CFT_ARCHIVE_BAD;
        int s1 = 0, s2 = 0, s3 = 0;
        struct reb_simulation *b = cft_archive_load(P, 0, format, NULL, &st);
        if (b){
            reb_simulation_steps(b, 1);
            s1 = b->status != REB_STATUS_GENERIC_ERROR;
            reb_simulation_free(b);
        }
        struct reb_simulation *c = reb_simulation_create_from_file((char*)P, 0);
        if (c){
            c->save_messages = 1;
            reb_simulation_steps(c, 1);
            s2 = c->status != REB_STATUS_GENERIC_ERROR;
            reb_simulation_free(c);
        }
        struct reb_simulation *d = reb_simulation_create_from_file((char*)P, 0);
        if (d){
            struct cft_archive_info info;
            if (!cft_archive_probe(P, 0, &info)) fs = cft_archive_finish_load(d, &info, format, NULL);
            if (fs == CFT_ARCHIVE_EXACT){
                reb_simulation_steps(d, 1);
                s3 = d->status != REB_STATUS_GENERIC_ERROR;
            }
            reb_simulation_free(d);
        }
        const int good = planted && st == CFT_ARCHIVE_EXACT && s1 && s2 && fs == CFT_ARCHIVE_EXACT && s3;
        printf("  %-6s %s  the mark: a 3-step archive, no high-water arrays, its mark planted as "
               "2^64-1: cft_archive_load %s%s; REBOUND's own load %s; load + finish_load %s%s\n",
               fname, good ? "ok  " : "FAIL", cft_archive_status_str(st), s1 ? ", a step" : "",
               s2 ? "and a step" : "REFUSED its step", cft_archive_status_str(fs), s3 ? ", a step" : "");
        ok = good && ok;
    }
    /* a removal's high-water arrays beside a mark of 0, and of 2^64-1 */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        reb_simulation_remove_particle(r, 1);
        reb_simulation_steps(r, 2);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        for (int k = 0; k < 2; k++){
            const size_t v = k ? (size_t)-1 : 0;
            char what[128];
            snprintf(what, sizeof what, "the mark: a removal's high-water arrays beside a mark of %s",
                     k ? "2^64-1" : "0");
            const int planted = plant_field(P0, P, field, &v, (long)sizeof v);
            printf("  %-6s %s  %s, planted\n", fname, planted ? "..  " : "FAIL", what);
            ok = planted && three_paths_refuse(fname, what, P, format, "no high-water mark") && ok;
        }
    }
    remove(P0); remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 19 (round 6, R7; the lead's ruling of 2026-12-03). A save between a
 * body-count change and the next step that a build before 1.0 wrote above
 * binary64 is refused by name on every path at accurate = 0, as b4df656
 * refused every such save. A build before 1.0 read a load's wide fields
 * with 8-byte elements, so a save it appended after a load could carry
 * twice its state's count at binary128 and four times at binary256, over
 * blobs whole at that count - VR7's c5_old3.bin, snapshot 10 - and nothing
 * in the file tells that from a real one. Held here:
 *
 *   the version: a save before the first step writes cft_archive_version
 *   0, and a stepped one 1 - how REBOUND's own load tells an archive from
 *   before 1.0, which carries none, from one of 1.0's;
 *
 *   1.0's own saves at once after a removal and an add (item 16's), and at
 *   binary64 a merge's: resumed by every path, held CC_HOLD steps to the
 *   run through them (particles, wide state, clock);
 *
 *   the same saves with cft_archive_version taken out - what a build before
 *   1.0 wrote for them, field for field (VR7's merge gap snapshot among
 *   them): at binary64, where such a build read 8-byte elements rightly,
 *   resumed the same; above it, refused by name on every path;
 *
 *   a change made after a load and before the first step is the caller's,
 *   not the file's: a stepped save from before 1.0, loaded, a body removed
 *   or added, resumes on every path at every format as the run that did the
 *   same - the first step holds the state to the count its particles had at
 *   the load, which the hooks record;
 *
 *   the chain's shape above binary64, built as b4df656 built it: a stepped
 *   save with no count change, its version taken out, cft_n_elem w/8 times
 *   its particles' count, every blob grown to it with zeros past the true
 *   elements, as b4df656's over-read left them: refused by name on every
 *   path, and still with a body added after REBOUND's own load of it.
 *
 * A refusal at load is CFT_ARCHIVE_COUNT_MISMATCH, and the sentence there is
 * the one check's on the state REBOUND's reader left, which load +
 * finish_load and cft_archive_load print; REBOUND's own load says it at its
 * first step, in REBOUND's store, whole. */
#define PG_PHRASE "a save between a count change and a step by a build before 1.0"

static int pg_refused(const char *fname, const char *what, const char *P, int format){
    int ok = 1;
    char label[300];
    {
        enum cft_archive_status st = CFT_ARCHIVE_BAD;
        struct reb_simulation *b = cft_archive_load(P, 0, format, NULL, &st);
        const int good = !b && st == CFT_ARCHIVE_COUNT_MISMATCH;
        printf("  %-6s %s  %s, cft_archive_load: %s\n", fname, good ? "ok  " : "FAIL", what,
               cft_archive_status_str(st));
        ok = good && ok;
        if (b) reb_simulation_free(b);
    }
    {
        int status, n_err;
        const char *err, *warn;
        double t0, t1;
        char keep[600];
        if (reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
            const int good = status == REB_STATUS_GENERIC_ERROR && t0 == t1;
            snprintf(label, sizeof label, "%s, REBOUND's own load and a step, refused", what);
            ok = sentence_ok(fname, label, err, PG_PHRASE) && good && ok;
        }else{
            printf("  %-6s FAIL  %s: REBOUND's own load returned no simulation\n", fname, what);
            ok = 0;
        }
    }
    {
        struct reb_simulation *r = reb_simulation_create_from_file((char*)P, 0);
        struct cft_archive_info info;
        enum cft_archive_status fs = CFT_ARCHIVE_BAD;
        char why[512] = "";
        if (r){
            cft_ias15_check_loaded(cft_ias15_get_state(r), 0, 3 * r->N, why, sizeof why);
            if (!cft_archive_probe(P, 0, &info)) fs = cft_archive_finish_load(r, &info, format, NULL);
        }
        snprintf(label, sizeof label, "%s, REBOUND's own load then cft_archive_finish_load: %s; what it "
                 "and cft_archive_load print", what, cft_archive_status_str(fs));
        ok = sentence_ok(fname, label, why[0] ? why : NULL, PG_PHRASE)
             && r && fs == CFT_ARCHIVE_COUNT_MISMATCH && ok;
        if (r) reb_simulation_free(r);
    }
    return ok;
}

/* The save at P by every path, CC_HOLD steps each: how many of the CC_HOLD
 * + 1 records equal the run's u, per path, into said. 1 when every one
 * does on every path. change: 0 none; 1 particle 1 removed and 2
 * add_extra()'s body added, after the load and before the first step. */
static int pg_resumes(const char *P, int format, int change, const struct cc_rec *u, char said[3][48]){
    int all = 1;
    for (int pth = 0; pth < 3; pth++){
        struct reb_simulation *b = NULL;
        int bad = 0, same = 0;
        struct cc_rec g;
        if (pth == 0){
            enum cft_archive_status st;
            b = cft_archive_load(P, 0, format, NULL, &st);
            bad = !b || st != CFT_ARCHIVE_EXACT;
        }else{
            b = reb_simulation_create_from_file((char*)P, 0);
            bad = !b;
            if (b && pth == 2){
                struct cft_archive_info info;
                bad = cft_archive_probe(P, 0, &info) ||
                      cft_archive_finish_load(b, &info, format, NULL) != CFT_ARCHIVE_EXACT;
            }
        }
        if (b && !bad){
            b->save_messages = 1;
            if (change == 1) reb_simulation_remove_particle(b, 1);
            if (change == 2) add_extra(b);
            cc_take(b, &g, 0);
            same = cc_same(&u[0], &g);
            free(g.snap);
            for (int k = 1; k <= CC_HOLD; k++){
                reb_simulation_steps(b, 1);
                cc_take(b, &g, 1);
                same += cc_same(&u[k], &g);
                free(g.snap);
            }
            if (b->status == REB_STATUS_GENERIC_ERROR) same = -1;
        }
        if (b) reb_simulation_free(b);
        if (bad || same < 0) snprintf(said[pth], sizeof said[pth], "REFUSED");
        else snprintf(said[pth], sizeof said[pth], "%d of %d", same, CC_HOLD + 1);
        all = all && !bad && same == CC_HOLD + 1;
    }
    return all;
}

static int pre10_gap_case(int format, const char *fname){
    static const char *P = "gate_real_pg.bin", *Q = "gate_real_pg10.bin", *Q0 = "gate_real_pg0.bin";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    const size_t w = cft_format_size((cft_format)format);
    char vfield[128];
    snprintf(vfield, sizeof vfield, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_archive_version");
    int ok = 1;

    /* the version: 0 before the first step, 1 after it */
    {
        struct cft_archive_info i0, i1;
        memset(&i0, 0, sizeof i0);
        memset(&i1, 0, sizeof i1);
        struct reb_simulation *r = build(format, 0.01);
        remove(Q0);
        reb_simulation_save_to_file(r, Q0);
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const int good = !cft_archive_probe(Q0, 0, &i0) && !cft_archive_probe(P, 0, &i1)
                         && i0.has_archive_version && i0.archive_version == 0
                         && i1.has_archive_version && i1.archive_version == CFT_ARCHIVE_VERSION;
        printf("  %-6s %s  item 19: a save before the first step writes cft_archive_version %u (present "
               "%d), and one after 3 steps %u (present %d)\n", fname, good ? "ok  " : "FAIL",
               (unsigned)i0.archive_version, i0.has_archive_version, (unsigned)i1.archive_version,
               i1.has_archive_version);
        ok = good && ok;
    }

    /* the saves between a count change and a step */
    for (int event = 0; event < CC_EVENTS; event++){
        if (event == CC_MERGE && format != CFT_FP64){
            printf("  %-6s ..    item 19, %s: none above binary64 at accurate = 0, where the drop-in "
                   "refuses collision search by design\n", fname, cc_name[event]);
            continue;
        }
        struct cc_rec u[CC_HOLD + 1];
        size_t n[3], nc[3];
        struct reb_simulation *r = cc_build(format, 0, event);
        if (cc_to_event(r, event, NULL, n) < 0){
            printf("  %-6s FAIL  item 19, %s: the uninterrupted run was refused or never met its "
                   "event\n", fname, cc_name[event]);
            reb_simulation_free(r);
            ok = 0;
            continue;
        }
        cc_take(r, &u[0], 0);
        for (int k = 1; k <= CC_HOLD; k++){ reb_simulation_steps(r, 1); cc_take(r, &u[k], 1); }
        reb_simulation_free(r);
        r = cc_build(format, 0, event);
        const long sn = cc_to_event(r, event, NULL, nc);
        if (sn >= 0){ remove(P); reb_simulation_save_to_file(r, P); }
        reb_simulation_free(r);
        const int physics = event == CC_ADD ? n[1] == n[0] - 1 && n[2] == n[0] + 1 : n[1] == n[0] - 1;
        const int made = sn >= 0 && physics && nc[0] == n[0] && nc[1] == n[1] && nc[2] == n[2];
        char what[200], said[3][48];
        if (event == CC_ADD)
            snprintf(what, sizeof what, "an add: %zu particles became %zu, then %zu, past the mark, saved at once",
                     n[0], n[1], n[2]);
        else if (event == CC_REMOVE)
            snprintf(what, sizeof what, "a removal: %zu particles became %zu, saved at once", n[0], n[1]);
        else
            snprintf(what, sizeof what, "a merge removed one: %zu particles became %zu, saved at once",
                     n[0], n[1]);
        /* 1.0's own */
        int same = made && pg_resumes(P, format, 0, u, said);
        printf("  %-6s %s  item 19, accurate = 0, %s, cft_archive_version 1: identical to the run through "
               "it, at the load and %d steps on: %s %s, %s %s, %s %s\n", fname, same ? "ok  " : "FAIL",
               what, CC_HOLD, path_name[0], said[0], path_name[1], said[1], path_name[2], said[2]);
        ok = same && ok;
        /* the same, as a build before 1.0 wrote it */
        const int planted = made && plant_field(P, Q, vfield, NULL, -1);
        if (format == CFT_FP64){
            same = planted && pg_resumes(Q, format, 0, u, said);
            printf("  %-6s %s  item 19, accurate = 0, %s, cft_archive_version taken out (before 1.0) at "
                   "binary64: identical to the run through it, at the load and %d steps on: %s %s, %s %s, "
                   "%s %s\n", fname, same ? "ok  " : "FAIL", what, CC_HOLD, path_name[0], said[0],
                   path_name[1], said[1], path_name[2], said[2]);
            ok = same && ok;
        }else{
            char label[240];
            snprintf(label, sizeof label, "item 19, accurate = 0, %s, cft_archive_version taken out (before 1.0)",
                     cc_name[event]);
            printf("  %-6s %s  %s: %s\n", fname, planted ? "..  " : "FAIL", label, what);
            ok = planted && pg_refused(fname, label, Q, format) && ok;
        }
        for (int k = 0; k <= CC_HOLD; k++) free(u[k].snap);
    }

    /* a change made after a load, before the first step: the caller's, not
     * the file's, so not refused - a 3-step save from before 1.0, loaded, a
     * body removed or added, held to the run that saved it and did the same */
    for (int change = 1; change <= 2; change++){
        struct cc_rec u[CC_HOLD + 1];
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        const size_t n0 = r->N;
        if (change == 1) reb_simulation_remove_particle(r, 1);
        else add_extra(r);
        const size_t n1 = r->N;
        cc_take(r, &u[0], 0);
        for (int k = 1; k <= CC_HOLD; k++){ reb_simulation_steps(r, 1); cc_take(r, &u[k], 1); }
        reb_simulation_free(r);
        char said[3][48];
        const int planted = plant_field(P, Q, vfield, NULL, -1);
        const int same = planted && n1 == (change == 1 ? n0 - 1 : n0 + 1)
                         && pg_resumes(Q, format, change, u, said);
        printf("  %-6s %s  item 19, accurate = 0, a 3-step save from before 1.0 (cft_archive_version taken "
               "out), loaded, then %s (%zu particles became %zu) before the first step: the change "
               "carried, identical to the run that did the same, at the load and %d steps on: %s %s, "
               "%s %s, %s %s\n", fname, same ? "ok  " : "FAIL", change == 1 ? "a removal" : "an add",
               n0, n1, CC_HOLD, path_name[0], planted ? said[0] : "-", path_name[1], planted ? said[1] : "-",
               path_name[2], planted ? said[2] : "-");
        ok = same && ok;
        for (int k = 0; k <= CC_HOLD; k++) free(u[k].snap);
    }

    /* the chain's shape */
    if (format != CFT_FP64){
        const size_t blo = offsetof(struct cft_ias15_state, blob_bytes);
        const size_t bhi = blo + sizeof(((struct cft_ias15_state *)0)->blob_bytes);
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 2);
        const size_t n3 = 3 * r->N, x = w / 8;
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const int planted = plant_field(P, Q0, vfield, NULL, -1)
                            && resize_family(Q0, Q, blo, bhi, (uint64_t)(x * n3 * w), "cft_n_elem", x * n3)
                               == CFT_N_BLOBS;
        printf("  %-6s %s  item 19, the chain's shape (VR7's c5_old3.bin, snapshot 10: b4df656's save "
               "right after REBOUND's own load): a 2-step save of %zu bodies, cft_archive_version taken "
               "out, cft_n_elem %zu, all %d blobs grown to it, zeros past the true %zu elements\n", fname,
               planted ? "..  " : "FAIL", n3 / 3, x * n3, CFT_N_BLOBS, n3);
        ok = planted && pg_refused(fname, "item 19, the chain's shape", Q, format) && ok;
        /* and a body added after REBOUND's own load of it: still the file's
         * count that is wrong, held to its particles' count at the load */
        if (planted){
            char must[96], label[200];
            snprintf(must, sizeof must, "is %zu bodies and its particles %zu:", x * n3 / 3, n3 / 3);
            struct reb_simulation *c = reb_simulation_create_from_file((char*)Q, 0);
            const char *err = NULL;
            int n_err = 0, refused = 0;
            char keep[600] = "";
            if (c){
                c->save_messages = 1;
                add_extra(c);
                const double t0 = c->t;
                reb_simulation_steps(c, 1);
                refused = c->status == REB_STATUS_GENERIC_ERROR && c->t == t0;
                err = first_error(c, &n_err);
                if (err){ snprintf(keep, sizeof keep, "%s", err); err = keep; }
                reb_simulation_free(c);
            }
            snprintf(label, sizeof label, "item 19, the chain's shape, a body added after REBOUND's own load, "
                     "refused at the first step, held to the load's %zu particles", n3 / 3);
            ok = sentence_ok(fname, label, err && strstr(err, must) ? err : NULL, PG_PHRASE) && refused && ok;
            if (err && !strstr(err, must))
                printf("  %-6s FAIL  that sentence does not say \"%s\": %s\n", fname, must, err);
        }
    }
    remove(P); remove(Q); remove(Q0);
    return ok;
}

/* ------------------------------------------------------------------ */
/* A body-count change made after a load and before the first step (round
 * 6, R7; item 18, option 1 - decision 16, Logan 2026-12-03: carry it). A
 * removal, an add, and a removal and an add that bring the count back,
 * after a load by every path, at accurate 0 and 1: carried, the resume
 * held bit for bit to the run that made the same change, at the change and
 * AL_STEPS steps on. And VR7's fourth look, note 1: the same change, a save
 * at once, before the first step, and that save resumed by every path,
 * held to the same run. A file whose own count already disagrees at load
 * (a pre-1.0 save between a change and a step, planted here) keeps its own
 * sentence: refused at load by the two library paths, and at the first
 * step by REBOUND's own load, "by a build before 1.0" - also when a body
 * added after that load makes the counts agree; the same file saying
 * cft_archive_version 1 is refused without blaming a build before 1.0. And
 * a change made while another simulation held the engine, which the hook
 * cannot adopt, is refused at the first step naming that. */
#define AL_STEPS 6
static struct reb_simulation *al_load_at(const char *P, int64_t snapshot, int path, int format,
                                         enum cft_archive_status *st){
    *st = CFT_ARCHIVE_BAD;
    if (path == 0) return cft_archive_load(P, snapshot, format, NULL, st);
    struct reb_simulation *b = reb_simulation_create_from_file((char*)P, snapshot);
    if (b && path == 2){
        struct cft_archive_info info;
        if (!cft_archive_probe(P, snapshot, &info)) *st = cft_archive_finish_load(b, &info, format, NULL);
        if ((int)*st < 0){ reb_simulation_free(b); return NULL; }
    }else if (b) *st = CFT_ARCHIVE_EXACT;    /* REBOUND's own load says nothing */
    return b;
}
static struct reb_simulation *al_load(const char *P, int path, int format, enum cft_archive_status *st){
    return al_load_at(P, 0, path, format, st);
}
/* add: 0 a removal, 1 an add, 2 a removal and then an add */
static void al_event(struct reb_simulation *r, int add){
    if (add != 1) reb_simulation_remove_particle(r, 1);
    if (add){
        struct reb_particle p;
        memset(&p, 0, sizeof p);
        p.m = 1.0e-7; p.x = 0.0; p.y = 6.0; p.vx = -0.4082482904638631;
        reb_simulation_add(r, p);
    }
}
static const char *const al_name[3] = { "a removal", "an add", "a removal and an add" };
/* b, just changed, held to the run's records at the change and AL_STEPS
 * steps on; says how into line. */
static int al_same_as_run(struct reb_simulation *b, const struct cc_rec *u, char *line, size_t n){
    struct cc_rec g;
    cc_take(b, &g, 0);
    int same = g.len == u[0].len && !memcmp(g.snap, u[0].snap, g.len) && g.digest == u[0].digest;
    free(g.snap);
    for (int k = 1; k <= AL_STEPS && same; k++){
        reb_simulation_steps(b, 1);
        cc_take(b, &g, 1);
        same = cc_same(&u[k], &g);
        free(g.snap);
    }
    if (b->status == REB_STATUS_GENERIC_ERROR) same = 0;
    snprintf(line, n, "the change carried, identical to the run with it at the load and %d steps on: %s",
             AL_STEPS, same ? "yes" : "NO");
    return same;
}
static int after_load_case(int format, const char *fname){
    static const char *P = "gate_real_al.bin", *Q = "gate_real_al_bad.bin";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    int ok = 1;
    for (int accurate = 0; accurate <= 1; accurate++)
    for (int add = 0; add <= 2; add++){
        /* the run: 5 steps, saved, the change, AL_STEPS steps on */
        struct cc_rec u[AL_STEPS + 1];
        struct reb_simulation *r = cc_build(format, accurate, CC_REMOVE);
        reb_simulation_steps(r, 5);
        remove(P);
        reb_simulation_save_to_file(r, P);
        const size_t n0 = r->N;
        al_event(r, add);
        const size_t n1 = r->N;
        cc_take(r, &u[0], 0);
        for (int k = 1; k <= AL_STEPS; k++){ reb_simulation_steps(r, 1); cc_take(r, &u[k], 1); }
        reb_simulation_free(r);
        for (int pth = 0; pth < 3; pth++){
            enum cft_archive_status st;
            struct reb_simulation *b = al_load(P, pth, format, &st);
            char line[600];
            int good = 0;
            if (!b || st != CFT_ARCHIVE_EXACT){
                snprintf(line, sizeof line, "the load said %s", cft_archive_status_str(st));
            }else{
                b->save_messages = 1;
                al_event(b, add);
                /* VR7's fourth look, note 1: saved now, before the first
                 * step, and resumed from that save by every path below */
                static const char *R = "gate_real_al_note1.bin";
                remove(R);
                reb_simulation_save_to_file(b, R);
                good = al_same_as_run(b, u, line, sizeof line);
                reb_simulation_free(b);
                b = NULL;
                int resumed = 0;
                char said[3][24];
                for (int q = 0; q < 3; q++){
                    enum cft_archive_status sq;
                    struct reb_simulation *c = al_load(R, q, format, &sq);
                    char l2[600];
                    const int same = c && sq == CFT_ARCHIVE_EXACT && al_same_as_run(c, u, l2, sizeof l2);
                    snprintf(said[q], sizeof said[q], "%s", same ? "yes" : (c ? "NO" : "REFUSED"));
                    if (c) reb_simulation_free(c);
                    resumed += same;
                }
                remove(R);
                const size_t k0 = strlen(line);
                /* At accurate = 0 a removal and an add that bring the count
                 * back leave a save whose count is its particles': only its
                 * cft_reread says that the next step is to re-read every
                 * particle and the clock from binary64, as the run does
                 * (item 24). Held, as every other line here. */
                snprintf(line + k0, sizeof line - k0, "; saved before the first step and resumed from "
                         "that save, identical to the run: %s %s, %s %s, %s %s", path_name[0], said[0],
                         path_name[1], said[1], path_name[2], said[2]);
                good = good && resumed == 3;
            }
            if (b) reb_simulation_free(b);
            printf("  %-6s %s  after a load, accurate = %d: %s (%zu particles became %zu) before the first "
                   "step, %s: %s\n", fname, good ? "ok  " : "FAIL", accurate, al_name[add],
                   n0, n1, path_name[pth], line);
            ok = good && ok;
        }
        for (int k = 0; k <= AL_STEPS; k++) free(u[k].snap);
    }
    /* a file whose count already disagrees at load: the pre-1.0 shape */
    {
        static const char *Q0 = "gate_real_al_bad0.bin";
        char vfield[128];
        snprintf(vfield, sizeof vfield, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_archive_version");
        struct reb_simulation *r = cc_build(format, 1, CC_REMOVE);
        reb_simulation_steps(r, 5);
        remove(P);
        reb_simulation_save_to_file(r, P);
        const size_t n = r->N, w = cft_format_size((cft_format)format);
        reb_simulation_free(r);
        const size_t v = 3 * (n + 1);
        const size_t lo = offsetof(struct cft_ias15_state, blob_bytes);
        const size_t hi = lo + sizeof(((struct cft_ias15_state *)0)->blob_bytes);
        const int grown = resize_family(P, Q0, lo, hi, (uint64_t)v * w, "cft_n_elem", v);
        const int planted = grown == CFT_N_BLOBS && plant_field(Q0, Q, vfield, NULL, -1);
        printf("  %-6s %s  after a load: an accurate = 1 save with cft_n_elem %zu beside %zu particles, its "
               "blobs at that count (%d of %d grown), cft_archive_version taken out: the pre-1.0 shape\n",
               fname, planted ? "..  " : "FAIL", v, n, grown, CFT_N_BLOBS);
        ok = planted && three_paths_refuse(fname, "after a load, a count that disagrees at load",
                                           Q, format, "by a build before 1.0") && ok;
        /* and a body added after REBOUND's own load of it, so that the
         * counts agree at the first step: still the file's own sentence */
        if (planted){
            struct reb_simulation *c = reb_simulation_create_from_file((char*)Q, 0);
            const char *err = NULL;
            int n_err = 0, refused = 0;
            char keep[600] = "";
            size_t nn = 0;
            if (c){
                c->save_messages = 1;
                al_event(c, 1);
                nn = c->N;
                const double t0 = c->t;
                reb_simulation_steps(c, 1);
                refused = c->status == REB_STATUS_GENERIC_ERROR && c->t == t0;
                err = first_error(c, &n_err);
                if (err){ snprintf(keep, sizeof keep, "%s", err); err = keep; }
                reb_simulation_free(c);
            }
            char label[200];
            snprintf(label, sizeof label, "after a load, that file, an add after REBOUND's own load (%zu "
                     "particles became %zu, the file's own count), refused at the first step", n, nn);
            ok = sentence_ok(fname, label, err, "by a build before 1.0") && refused && nn == n + 1 && ok;
        }
        /* The same file with cft_archive_version 1 kept: a save after a
         * change the state did not take, which a build since 1.0 can write
         * (VR7's fourth look, note 1). Refused, and not blamed on a build
         * before 1.0. */
        if (grown == CFT_N_BLOBS)
            ok = three_paths_refuse(fname, "after a load, a count that disagrees at load, cft_archive_version 1",
                                    Q0, format, "that the state did not take") && ok;
        remove(Q0);
    }
    /* A change after a load while another simulation held the engine: the
     * hook cannot adopt the state then, and the first step, once the engine
     * is free, says the change was not carried. */
    {
        struct reb_simulation *r = cc_build(format, 1, CC_REMOVE);
        reb_simulation_steps(r, 5);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        for (int pth = 0; pth < 3; pth++){
            struct reb_simulation *a = build(format, 0.01);
            reb_simulation_steps(a, 1);                  /* a holds the engine */
            enum cft_archive_status st;
            struct reb_simulation *b = al_load(P, pth, format, &st);
            const char *err = NULL;
            char keep[600] = "", label[240];
            int n_err = 0, refused = 0;
            if (b){
                b->save_messages = 1;
                al_event(b, 0);                          /* a removal while a holds it */
                reb_simulation_free(a);                  /* then the engine is free */
                a = NULL;
                const double t0 = b->t;
                reb_simulation_steps(b, 1);
                refused = b->status == REB_STATUS_GENERIC_ERROR && b->t == t0;
                err = first_error(b, &n_err);
                if (err){ snprintf(keep, sizeof keep, "%s", err); err = keep; }
                reb_simulation_free(b);
            }
            if (a) reb_simulation_free(a);
            snprintf(label, sizeof label, "after a load by %s, a removal while another simulation held the "
                     "engine, then the first step once it was free", path_name[pth]);
            ok = sentence_ok(fname, label, err, "while another simulation held the engine") && refused && ok;
        }
    }
    remove(P); remove(Q);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 17 (round 6, R7; decision 15). An archive appended across
 * reb_simulation_set_integrator() mid-run - a switch, or the same
 * integrator set again - is damaged by REBOUND's own append, which writes
 * a field the first snapshot had and the state no longer has with its
 * header and name and no data, and every reader died on it, snapshot 0
 * included. This library's two load paths now walk the file first and
 * refuse it by name: the first damaged snapshot and its first data-less
 * field. The shapes are made here, at run time:
 *
 *   VR7's first: a removal, a save carrying the high-water family, a
 *   switch to "ias15" and back, then saves;
 *   (a) a save while switched away, without and with a removal;
 *   (b) a save right after switching back, before a step;
 *   (c) REBOUND alone: ias15, a save, whfast, a save;
 *
 * and two that are not damaged that way: an archive with no switch, every
 * snapshot of which loads as before, and that archive cut short inside its
 * last snapshot, whose earlier snapshot still loads and whose cut one is
 * refused by name.
 *
 * Every load of a damaged shape runs in a child process (this program, in
 * --switch-child mode), so that a reader that dies is a FAIL by name here
 * and not the end of the gate: the child must exit 0, having been refused,
 * with the snapshot and the field named. REBOUND's own load stays
 * upstream's; what it does is said, in a child of its own, and not held. */
static const char *gate_self;     /* argv[0], to run this program again as a child */

static int sw_child(const char *mode, const char *P, long k, const char *out){
    char cmd[2048], wrapped[2100];
    snprintf(cmd, sizeof cmd, "\"%s\" %s \"%s\" %ld > \"%s\" 2>&1", gate_self, mode, P, k, out);
    fflush(stdout);
#ifdef _WIN32
    /* cmd.exe takes off an outer pair of quotes (src/cft_rebound_run.c) */
    snprintf(wrapped, sizeof wrapped, "\"%s\"", cmd);
    return system(wrapped);
#else
    (void)wrapped;
    return system(cmd);
#endif
}

/* The child's output, whole, into buf. */
static void sw_read(const char *out, char *buf, size_t n){
    FILE *f = fopen(out, "rb");
    size_t got = f ? fread(buf, 1, n - 1, f) : 0;
    buf[got] = '\0';
    if (f) fclose(f);
}

/* The first line of buf that holds `what`, into line. */
static const char *sw_line(const char *buf, const char *what, char *line, size_t n){
    const char *p = strstr(buf, what);
    line[0] = '\0';
    if (!p) return NULL;
    while (p > buf && p[-1] != '\n') p--;
    size_t i = 0;
    while (p[i] && p[i] != '\n' && p[i] != '\r' && i + 1 < n){ line[i] = p[i]; i++; }
    line[i] = '\0';
    return line;
}

/* One damaged shape at snapshot k, by both of this library's paths, in a
 * child: refused by name, the damaged snapshot and its first data-less
 * field named, and the child alive. */
/* Item 25(c): the byte the refusal names is where the damaged snapshot's
 * first record begins in P - a record header whose name is a name, which
 * a byte either side of it is not - and the copy of P cut there holds
 * snapshots 0 to bad - 1, whole, each of which loads by
 * cft_archive_load(); the probe finds bad snapshots in it and refuses
 * none. *n_loaded is how many loaded, *at_rec whether a record begins at
 * that byte. */
static int sw_cut_loads(const char *P, unsigned long long cut, int bad, int *n_loaded, int *at_rec,
                        long long *n_whole){
    static const char *C = "gate_real_sw_cut.bin";
    *n_loaded = 0;
    *at_rec = 0;
    *n_whole = -1;
    FILE *f = fopen(P, "rb");
    if (!f) return 0;
    int at_record = 0;
    {
        struct reb_binarydata_field h;
        char name[REB_STRING_SIZE_MAX + 1];
        if (!fseek(f, (long)cut, SEEK_SET) && fread(&h, sizeof h, 1, f) == 1
                && h.size_name >= 2 && h.size_name <= REB_STRING_SIZE_MAX
                && fread(name, (size_t)h.size_name, 1, f) == 1 && name[h.size_name - 1] == '\0'
                && strlen(name) == (size_t)h.size_name - 1){
            at_record = 1;
            for (size_t i = 0; name[i]; i++) if (name[i] < 0x21 || name[i] > 0x7e) at_record = 0;
        }
    }
    *at_rec = at_record;
    if (!at_record){ fclose(f); return 0; }
    fseek(f, 0, SEEK_SET);
    unsigned char *b = cut ? malloc((size_t)cut) : NULL;
    const int got = b && fread(b, (size_t)cut, 1, f) == 1;
    fclose(f);
    FILE *o = got ? fopen(C, "wb") : NULL;
    if (o){ fwrite(b, (size_t)cut, 1, o); fclose(o); }
    free(b);
    if (!o) return 0;
    struct cft_archive_info info;
    const int prc = cft_archive_probe(C, -1, &info);
    if (!prc) *n_whole = (long long)info.n_snapshots;
    const int counted = !prc && info.n_snapshots == bad;
    for (int s = 0; s < bad; s++){
        enum cft_archive_status st = CFT_ARCHIVE_BAD;
        struct reb_simulation *r = cft_archive_load(C, s, -1, NULL, &st);
        if (r && (int)st >= 0) (*n_loaded)++;
        if (r) reb_simulation_free(r);
    }
    remove(C);
    return counted && *n_loaded == bad;
}

static int sw_refused(const char *fname, const char *what, const char *P, long k, int bad, const char *field){
    static const char *out = "gate_real_sw_child.txt";
    char buf[16384], line[1024], must[160];
    remove(out);
    const int rc = sw_child("--switch-child", P, k, out);
    sw_read(out, buf, sizeof buf);
    snprintf(must, sizeof must, "its snapshot %d is damaged: %s declares", bad, field);
    const int probe = strstr(buf, "switch-child: probe -1;") != NULL;
    const int load = strstr(buf, "cft_archive_load refused: unreadable or inconsistent archive") != NULL;
    const int named = strstr(buf, must) && strstr(buf, "and carries none");
    /* item 25(c): both causes named, and where the whole snapshots end */
    char keep[96];
    if (bad > 1) snprintf(keep, sizeof keep, "Snapshots 0 to %d are whole and end at byte ", bad - 1);
    else         snprintf(keep, sizeof keep, "Snapshot 0 is whole and ends at byte ");
    const int causes = strstr(buf, "after reb_simulation_set_integrator() in mid-run, or from a build that "
                                   "does not know the field") != NULL;
    const char *kp = strstr(buf, keep);
    unsigned long long cut = 0;
    const int has_cut = kp && sscanf(kp + strlen(keep), "%llu", &cut) == 1;
    const int good = rc == 0 && probe && load && named && causes && has_cut;
    printf("  %-6s %s  item 17, %s, snapshot %ld, in a child: %s; %s\n", fname, good ? "ok  " : "FAIL",
           what, k, rc ? "the child DIED" : "the child exits 0",
           sw_line(buf, "is damaged", line, sizeof line) ? line : (buf[0] ? buf : "(no output)"));
    if (!good && rc)
        printf("  %-6s FAIL  that child's status was %d (0x%x): a reader died on the file\n", fname, rc, (unsigned)rc);
    else if (!good)
        printf("  %-6s FAIL  that child did not refuse it naming snapshot %d and %s, both causes and where its "
               "whole snapshots end: probe %s, load %s, causes %s, the byte %s\n", fname, bad, field,
               probe ? "refused" : "NOT refused", load ? "refused" : "NOT refused", causes ? "named" : "NOT named",
               has_cut ? "named" : "NOT named");
    /* item 25(c): a copy cut at that byte keeps the whole snapshots, each
     * loaded by this library (for the shapes whose snapshot 0 is its own) */
    if (good && strstr(field, ".cft_")){
        int n_loaded = 0, at_rec = 0;
        long long n_whole = -1;
        const int kept = sw_cut_loads(P, cut, bad, &n_loaded, &at_rec, &n_whole);
        if (at_rec)
            printf("  %-6s %s  item 25(c), %s: at byte %llu, as the refusal says, the damaged snapshot's first "
                   "record begins; a copy cut there holds %lld whole snapshot(s) by the probe (%d wanted), and "
                   "cft_archive_load takes %d of them\n", fname, kept ? "ok  " : "FAIL", what, cut, n_whole, bad,
                   n_loaded);
        else
            printf("  %-6s FAIL  item 25(c), %s: at byte %llu, as the refusal says, NO record begins, so no "
                   "copy was cut\n", fname, what, cut);
        remove(out);
        return kept;
    }
    remove(out);
    return good;
}

/* What REBOUND's own load does with it, in a child: said, not held. */
static void sw_rebound(const char *fname, const char *what, const char *P){
    static const char *out = "gate_real_sw_reb.txt";
    char buf[8192], line[512];
    remove(out);
    const int rc = sw_child("--switch-rebound", P, 0, out);
    sw_read(out, buf, sizeof buf);
    printf("  %-6s ..    item 17, %s: REBOUND's own load of snapshot 0 (upstream's, not held): %s\n", fname,
           what, rc ? "the reader died" : (sw_line(buf, "switch-rebound:", line, sizeof line) ? line : "(no output)"));
    if (rc) printf("  %-6s ..    (status %d, 0x%x)\n", fname, rc, (unsigned)rc);
    remove(out);
}

/* Back to this integrator after a switch away, set as build() sets it. */
static void sw_back(struct reb_simulation *r, int format){
    struct cft_ias15_state *s = reb_simulation_set_integrator(r, CFT_IAS15_INTEGRATOR_NAME);
    if (!s){ fprintf(stderr, "gate_real: set_integrator failed\n"); exit(2); }
    s->epsilon = 0.0;
    s->format = format;
    s->max_iter = 0;
}

static int switch_case(int format, const char *fname){
    static const char *P = "gate_real_sw.bin";
    int ok = 1;
    /* VR7's first shape */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        reb_simulation_remove_particle(r, REMOVE_INDEX);
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_set_integrator(r, "ias15");
        sw_back(r, format);
        reb_simulation_steps(r, 3);
        reb_simulation_save_to_file(r, P);
        reb_simulation_steps(r, 3);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const char *what = "VR7's first shape (a removal, a save with the high-water family, \"ias15\" and back, "
                           "two saves)";
        for (long k = 0; k <= 2; k++)
            ok = sw_refused(fname, what, P, k, 1, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_alias_g0") && ok;
        sw_rebound(fname, what, P);
    }
    /* (a), without and with a removal */
    for (int removal = 0; removal <= 1; removal++){
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        if (removal){ reb_simulation_remove_particle(r, REMOVE_INDEX); reb_simulation_steps(r, 3); }
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_set_integrator(r, "ias15");
        reb_simulation_steps(r, 3);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const char *what = removal ? "(a) a save while switched away to \"ias15\", after a removal"
                                   : "(a) a save while switched away to \"ias15\"";
        for (long k = 0; k <= 1; k++)
            ok = sw_refused(fname, what, P, k, 1, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_x0") && ok;
        sw_rebound(fname, what, P);
    }
    /* (b) */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_set_integrator(r, "ias15");
        sw_back(r, format);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const char *what = "(b) a save right after switching back, before a step";
        for (long k = 0; k <= 1; k++)
            ok = sw_refused(fname, what, P, k, 1, "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_x0") && ok;
        sw_rebound(fname, what, P);
    }
    /* (c), REBOUND alone; once, at binary64 */
    if (format == CFT_FP64){
        struct reb_simulation *r = reb_simulation_create();
        r->G = 1.0;
        r->dt = 0.01;
        add_bodies(r);
        reb_simulation_set_integrator(r, "ias15");
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_set_integrator(r, "whfast");
        reb_simulation_steps(r, 3);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const char *what = "(c) REBOUND alone, ias15 then whfast, a save on each side";
        for (long k = 0; k <= 1; k++)
            ok = sw_refused(fname, what, P, k, 1, "integrator.ias15.epsilon") && ok;
        sw_rebound(fname, what, P);
    }
    /* No switch: every snapshot loads as before. Then the same file cut
     * short inside its last snapshot. */
    {
        static const char *Q = "gate_real_sw_cut.bin";
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_steps(r, 3);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        int whole = 1;
        char said[2][64];
        for (long k = 0; k <= 1; k++){
            enum cft_archive_status st = CFT_ARCHIVE_BAD;
            struct cft_archive_info info;
            const int prc = cft_archive_probe(P, k, &info);
            struct reb_simulation *b = cft_archive_load(P, k, format, NULL, &st);
            const int good = !prc && info.n_snapshots == 2 && b && st == CFT_ARCHIVE_EXACT;
            snprintf(said[k], sizeof said[k], "%s", cft_archive_status_str(st));
            if (b){
                reb_simulation_steps(b, 1);
                whole = whole && b->status != REB_STATUS_GENERIC_ERROR;
                reb_simulation_free(b);
            }
            whole = whole && good;
        }
        printf("  %-6s %s  item 17, an archive with no switch, 2 snapshots: snapshot 0 %s, snapshot 1 %s, "
               "each stepped once\n", fname, whole ? "ok  " : "FAIL", said[0], said[1]);
        ok = whole && ok;
        /* cut 40 bytes into the second snapshot's records */
        FILE *f = fopen(P, "rb");
        long size = -1;
        unsigned char *bytes = NULL;
        if (f && !fseek(f, 0, SEEK_END) && (size = ftell(f)) > 0 && !fseek(f, 0, SEEK_SET)){
            bytes = malloc((size_t)size);
            if (bytes && fread(bytes, (size_t)size, 1, f) != 1){ free(bytes); bytes = NULL; }
        }
        if (f) fclose(f);
        struct reb_simulationarchive *sa = reb_simulationarchive_create_from_file(P);
        const long cut = sa && sa->nblobs == 2 ? (long)sa->offset[1] + 40 : -1;
        if (sa) reb_simulationarchive_free(sa);
        int made = 0;
        if (bytes && cut > 0 && cut < size && (f = fopen(Q, "wb")) != NULL){
            made = fwrite(bytes, (size_t)cut, 1, f) == 1;
            fclose(f);
        }
        free(bytes);
        enum cft_archive_status s0 = CFT_ARCHIVE_BAD;
        struct reb_simulation *b0 = made ? cft_archive_load(Q, 0, format, NULL, &s0) : NULL;
        if (b0) reb_simulation_free(b0);
        const int first = made && s0 == CFT_ARCHIVE_EXACT;
        printf("  %-6s %s  item 17, that archive cut %ld bytes in, 40 into its snapshot 1: snapshot 0 %s\n",
               fname, first ? "ok  " : "FAIL", cut, cft_archive_status_str(s0));
        ok = first && ok;
        static const char *out = "gate_real_sw_child.txt";
        char buf[8192], line[1024];
        remove(out);
        const int rc = made ? sw_child("--switch-child", Q, 1, out) : -1;
        sw_read(out, buf, sizeof buf);
        const int good = made && rc == 0 && strstr(buf, "switch-child: probe -1;")
                         && strstr(buf, "the file ends inside its snapshot 1");
        printf("  %-6s %s  item 17, that archive's snapshot 1, in a child: %s\n", fname, good ? "ok  " : "FAIL",
               sw_line(buf, "ends inside", line, sizeof line) ? line : (buf[0] ? buf : "(no output)"));
        ok = good && ok;
        remove(out);
        remove(Q);
    }
    remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 24 (round 6, R7; the lead's ruling of 2026-12-03). At accurate = 0
 * a removal and an add that leave the count where it was mark the next
 * step to re-read every particle, the clock and both steps from binary64,
 * and a save in between carries that in cft_reread; every load path then
 * leaves the first step to re-read, as the run does. Held here, at the
 * format of the run (the shape after a load is sequence 15's note 1):
 *
 *   the run's own save between such a change and the next step says 1,
 *   and resumes by every path as the run, at the save and CC_HOLD steps on;
 *   the run with that save is the run without it, bit for bit;
 *   the run's own archive, that save and one appended a step on, when the
 *   step has taken the re-read: each snapshot resumes by every path as the
 *   run. The field is in both, 1 and then 0, as it is in every save (the
 *   lead's ruling): a field that left would be written by REBOUND's append
 *   as a name with no data, and the archive refused as damaged (item 17);
 *   a copy of that save whose cft_reread is 2, refused by name by every
 *   path, and after REBOUND's own load with a removal and an add before the
 *   first step; copies whose cft_reread is 8 bytes, refused by name by this
 *   library's two paths, and by REBOUND's own at the first step when the
 *   pad word after the member is not 0 (item 29) - one whose pad is 0
 *   resumes as the save it was copied from; one of 1 byte, named with its
 *   length by cft_archive_load and the probe (item 29);
 *   the same change, then a step, then a save: it says 0, and the save
 *   resumes by every path as the run;
 *   a run that never had a re-read pending, and a save before the first
 *   step: each says 0;
 *   an archive from before item 24 - its first snapshot carries neither
 *   cft_archive_version nor cft_reread, as b4df656's do - appended to by
 *   this build: the appended snapshot carries both, and every snapshot
 *   loads by every path. */
#define RR_FIELD "integrator." CFT_IAS15_INTEGRATOR_NAME ".cft_reread"

/* cft_reread in a one-snapshot archive: the first byte of its value (a
 * little-endian uint32), -1 when the archive has no such field, -2 when it
 * cannot be read. */
static int rr_byte(const char *P){
    FILE *f = fopen(P, "rb");
    if (!f) return -2;
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *b = size > 0 ? malloc((size_t)size) : NULL;
    int got = b && fread(b, (size_t)size, 1, f) == 1;
    fclose(f);
    int out = -2;
    for (size_t i = 64; got && i + sizeof(struct reb_binarydata_field) <= (size_t)size; ){
        struct reb_binarydata_field fl;
        memcpy(&fl, b + i, sizeof fl);
        const char *name = (const char *)b + i + sizeof fl;
        const size_t whole = sizeof fl + (size_t)fl.size_name + (size_t)fl.size_data;
        if (!strcmp(name, RR_FIELD)){ out = fl.size_data ? b[i + sizeof fl + fl.size_name] : -2; break; }
        if (!strcmp(name, "end")){ out = -1; break; }
        i += whole;
    }
    free(b);
    return out;
}

static void rr_change(struct reb_simulation *r){
    reb_simulation_remove_particle(r, 1);       /* 4 bodies, then 3 */
    add_extra(r);                               /* and 4 again */
}

/* Snapshot snap of P by every path, held to the run's records u; the count
 * of paths identical at the load and hold steps on, each said into said. */
static int rr_resumes_at(const char *P, int64_t snap, int format, const struct cc_rec *u, int hold,
                         char said[3][24]){
    int n = 0;
    for (int pth = 0; pth < 3; pth++){
        enum cft_archive_status st;
        struct reb_simulation *b = al_load_at(P, snap, pth, format, &st);
        int same = 0;
        if (b && st == CFT_ARCHIVE_EXACT){
            struct cc_rec g;
            cc_take(b, &g, 0);
            same = cc_same(&u[0], &g) || (g.len == u[0].len && !memcmp(g.snap, u[0].snap, g.len)
                                          && g.digest == u[0].digest);
            free(g.snap);
            for (int k = 1; k <= hold && same; k++){
                reb_simulation_steps(b, 1);
                cc_take(b, &g, 1);
                same = cc_same(&u[k], &g);
                free(g.snap);
            }
            if (b->status == REB_STATUS_GENERIC_ERROR) same = 0;
        }
        if (b) reb_simulation_free(b);
        snprintf(said[pth], sizeof said[pth], "%s", same ? "yes" : (b ? "NO" : "REFUSED"));
        n += same;
    }
    return n;
}
static int rr_resumes(const char *P, int format, const struct cc_rec *u, char said[3][24]){
    return rr_resumes_at(P, 0, format, u, CC_HOLD, said);
}

static int reread_case(int format, const char *fname){
    static const char *P = "gate_real_rr.bin", *Q = "gate_real_rr2.bin";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    int ok = 1;
    char said[3][24];
    struct cc_rec u[CC_HOLD + 1], v[CC_HOLD + 1];
    /* the run with a save between the change and the next step - at P, and
     * as the first snapshot of the run's own archive Q, whose second is
     * appended a step on ... */
    struct reb_simulation *r = build(format, 0.01);
    reb_simulation_steps(r, 5);
    rr_change(r);
    const size_t n1 = r->N;
    remove(P);
    remove(Q);
    reb_simulation_save_to_file(r, P);
    reb_simulation_save_to_file(r, Q);
    cc_take(r, &u[0], 0);
    for (int k = 1; k <= CC_HOLD; k++){
        reb_simulation_steps(r, 1);
        if (k == 1) reb_simulation_save_to_file(r, Q);
        cc_take(r, &u[k], 1);
    }
    reb_simulation_free(r);
    /* ... and the same run without it */
    r = build(format, 0.01);
    reb_simulation_steps(r, 5);
    rr_change(r);
    cc_take(r, &v[0], 0);
    for (int k = 1; k <= CC_HOLD; k++){ reb_simulation_steps(r, 1); cc_take(r, &v[k], 1); }
    reb_simulation_free(r);
    int uv = 0;
    for (int k = 0; k <= CC_HOLD; k++) uv += cc_same(&u[k], &v[k]) || (k == 0 && u[0].len == v[0].len
                                               && !memcmp(u[0].snap, v[0].snap, u[0].len) && u[0].digest == v[0].digest);
    printf("  %-6s %s  item 24, accurate = 0, a removal and an add (4 particles became %zu): the run with saves "
           "between the change and the next step, and one a step on, is the run without them, at the change "
           "and %d steps on: %d of %d\n", fname, uv == CC_HOLD + 1 ? "ok  " : "FAIL", n1, CC_HOLD, uv, CC_HOLD + 1);
    ok = uv == CC_HOLD + 1 && ok;
    {
        const int byte = rr_byte(P);
        const int n = rr_resumes(P, format, u, said);
        const int good = byte == 1 && n == 3;
        printf("  %-6s %s  item 24, that save says cft_reread %d, and resumed it is the run, at the load and %d "
               "steps on: %s %s, %s %s, %s %s\n", fname, good ? "ok  " : "FAIL", byte, CC_HOLD,
               path_name[0], said[0], path_name[1], said[1], path_name[2], said[2]);
        ok = good && ok;
    }
    {
        /* the run's own archive: snapshot 0 is that save, snapshot 1 the
         * one a step on, held to the run from there */
        char said1[3][24];
        const int a = rr_resumes_at(Q, 0, format, u, CC_HOLD, said);
        const int b = rr_resumes_at(Q, 1, format, u + 1, CC_HOLD - 1, said1);
        const int good = a == 3 && b == 3;
        printf("  %-6s %s  item 24, the run's own archive, that save and one appended a step on (the field in "
               "both, 1 then 0): each resumed is the run, by %s, %s and %s: snapshot 0 %s %s %s, snapshot 1 "
               "%s %s %s\n", fname, good ? "ok  " : "FAIL", path_name[0], path_name[1], path_name[2],
               said[0], said[1], said[2], said1[0], said1[1], said1[2]);
        ok = good && ok;
    }
    {
        /* Item 32 (the lead's ruling; VR7's fifth look): that save, made at
         * accurate = 0 with a re-read pending, loaded by every path and set
         * to accurate = 1 before its first step. 2ce1492 refused it saying
         * a change the state did not take at accurate = 1; it was saved at
         * 0, so the sentence names the switch. Refused, the clock still. */
        int n_named = 0;
        char said32[3][24], last32[600] = "(none)";
        for (int pth = 0; pth < 3; pth++){
            enum cft_archive_status st;
            struct reb_simulation *b = al_load_at(P, 0, pth, format, &st);
            const int loaded = b != NULL;
            int named = 0;
            if (b){
                int n_err = 0;
                b->save_messages = 1;
                cft_ias15_get_state(b)->accurate = 1;
                const double t0 = b->t;
                reb_simulation_steps(b, 1);
                const char *e = first_error(b, &n_err);
                named = b->status == REB_STATUS_GENERIC_ERROR && b->t == t0 && e
                        && strstr(e, "was saved at accurate = 0 with a re-read pending")
                        && strstr(e, "step once at accurate = 0 before switching");
                if (e) snprintf(last32, sizeof last32, "%s", e);
                reb_simulation_free(b);
            }
            snprintf(said32[pth], sizeof said32[pth], "%s", named ? "yes" : loaded ? "NO" : "no load");
            n_named += named;
        }
        printf("  %-6s %s  item 32, that save set to accurate = 1 before its first step: refused, the switch "
               "named, by %s %s, %s %s, %s %s: %s\n", fname, n_named == 3 ? "ok  " : "FAIL",
               path_name[0], said32[0], path_name[1], said32[1], path_name[2], said32[2], last32);
        ok = n_named == 3 && ok;
    }
    {
        /* a copy of that save whose cft_reread is 3: the file's damage,
         * refused by name by every path - and after REBOUND's own load with
         * a removal and an add before the first step, whose hooks see the
         * loaded value before the one check does */
        static const char *R = "gate_real_rr_bad.bin";
        static const unsigned char two[4] = { 3, 0, 0, 0 };   /* 2 is item 28's mark at accurate = 1 (item 32) */
        const char *what = "item 24, a copy of that save whose cft_reread is 3";
        remove(R);
        if (!plant_field(P, R, RR_FIELD, two, 4)){
            printf("  %-6s FAIL  %s: not planted\n", fname, what);
            ok = 0;
        }else{
            ok = three_paths_refuse(fname, what, R, format, "cft_reread is 3") && ok;
            struct reb_simulation *b = reb_simulation_create_from_file((char*)R, 0);
            char keep[600] = "(REBOUND's own load returned no simulation)";
            int refused = 0;
            if (b){
                int n_err = 0;
                b->save_messages = 1;
                rr_change(b);
                reb_simulation_steps(b, 1);
                const char *e = first_error(b, &n_err);
                refused = b->status == REB_STATUS_GENERIC_ERROR && e != NULL;
                snprintf(keep, sizeof keep, "%s", e ? e : "(no message at all)");
                reb_simulation_free(b);
            }
            char label[160];
            snprintf(label, sizeof label, "%s, REBOUND's own load, a removal and an add, and a step, refused", what);
            ok = sentence_ok(fname, label, refused ? keep : NULL, "cft_reread is 3") && ok;
        }
        /* and copies whose cft_reread is 8 bytes (item 29; VR7's F6).
         * REBOUND's own reader copies all 8 into cft_reread and the pad
         * word after it, which no field names: a pad that is not 0 is
         * refused by name at the first step; a pad of 0 leaves the low
         * half, which resumes as the save it was copied from. This
         * library's two paths refuse every 8-byte one from the file. */
        static const unsigned char v8s[3][8] = { { 1, 0, 0, 0, 1, 0, 0, 0 }, { 0, 0, 0, 0, 1, 0, 0, 0 },
                                                 { 1, 0, 0, 0, 0, 0, 0, 0 } };
        static const char *const v8name[3] = { "01000000 01000000", "00000000 01000000 (VR7's F6)",
                                               "01000000 00000000" };
        for (int v = 0; v < 3; v++){
            remove(R);
            if (!plant_field(P, R, RR_FIELD, v8s[v], 8)){
                printf("  %-6s FAIL  item 29, a copy of that save whose cft_reread is 8 bytes, %s: not "
                       "planted\n", fname, v8name[v]);
                ok = 0;
                continue;
            }
            enum cft_archive_status s1 = CFT_ARCHIVE_EXACT, s3 = CFT_ARCHIVE_EXACT;
            struct reb_simulation *b = cft_archive_load(R, 0, format, NULL, &s1);
            const int r1 = !b && (int)s1 < 0;
            if (b) reb_simulation_free(b);
            b = al_load_at(R, 0, 2, format, &s3);
            const int r3 = !b && (int)s3 < 0;
            if (b) reb_simulation_free(b);
            int good = r1 && r3, status = 0, n_err = 0;
            char said2[3][24], keep[600], own[320];
            const char *err = NULL, *warn = NULL;
            double t0 = 0, t1 = 0;
            if (v < 2){
                const int stepped = reb_load_step(R, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep);
                const int named = stepped && status == REB_STATUS_GENERIC_ERROR && t0 == t1 && err
                                  && strstr(err, "cft_reread is longer than its 4 bytes");
                snprintf(own, sizeof own, "refuses it at the first step: %.200s", named ? err : "NO");
                good = good && named;
            }else{
                const int n2 = rr_resumes_at(R, 0, format, u, CC_HOLD, said2);
                (void)n2;
                snprintf(own, sizeof own, "resumes it as the save it was copied from, at the load and %d steps "
                         "on: %s", CC_HOLD, said2[1]);
                good = good && !strcmp(said2[1], "yes");
            }
            printf("  %-6s %s  item 29, a copy of that save whose cft_reread is 8 bytes, %s: refused by %s (%s) "
                   "and %s (%s); %s %s\n", fname, good ? "ok  " : "FAIL", v8name[v], path_name[0],
                   cft_archive_status_str(s1), path_name[2], cft_archive_status_str(s3), path_name[1], own);
            ok = good && ok;
        }
        /* and one whose cft_reread is 1 byte: this library's two paths name
         * the field and its length, in a child, whose stderr carries them;
         * REBOUND's own load takes the 1 byte and resumes as the save */
        {
            static const unsigned char one[1] = { 1 };
            static const char *out1 = "gate_real_rr_one.txt";
            remove(R);
            if (!plant_field(P, R, RR_FIELD, one, 1)){
                printf("  %-6s FAIL  item 29, a copy of that save whose cft_reread is 1 byte: not planted\n", fname);
                ok = 0;
            }else{
                char b1[8192], line[1024];
                remove(out1);
                const int rc = sw_child("--big-child", R, 0, out1);
                sw_read(out1, b1, sizeof b1);
                remove(out1);
                int said = 0;
                for (const char *q = b1; (q = strstr(q, "its field " RR_FIELD " is 1 bytes, where it is 4")) != NULL; q++)
                    said++;
                const int named = rc == 0 && said == 2 && strstr(b1, "big-child: cft_archive_load refused")
                                  && strstr(b1, "the probe -1");
                char said2[3][24];
                const int n2 = rr_resumes_at(R, 0, format, u, CC_HOLD, said2);
                (void)n2;
                const int good = named && !strcmp(said2[1], "yes");
                printf("  %-6s %s  item 29, a copy of that save whose cft_reread is 1 byte: cft_archive_load and "
                       "the probe name it and its length, in a child (%d of 2): %s; REBOUND's own load resumes it "
                       "as the save it was copied from: %s\n", fname, good ? "ok  " : "FAIL", said,
                       sw_line(b1, "where it is 4", line, sizeof line) ? line : (b1[0] ? b1 : "(no output)"),
                       said2[1]);
                ok = good && ok;
            }
        }
        remove(R);
    }
    remove(Q);
    for (int k = 0; k <= CC_HOLD; k++){ free(u[k].snap); free(v[k].snap); }
    /* the same change, then a step, then a save */
    {
        r = build(format, 0.01);
        reb_simulation_steps(r, 5);
        rr_change(r);
        reb_simulation_steps(r, 1);
        remove(P);
        reb_simulation_save_to_file(r, P);
        cc_take(r, &u[0], 0);
        for (int k = 1; k <= CC_HOLD; k++){ reb_simulation_steps(r, 1); cc_take(r, &u[k], 1); }
        reb_simulation_free(r);
        const int byte = rr_byte(P);
        const int n = rr_resumes(P, format, u, said);
        const int good = byte == 0 && n == 3;
        printf("  %-6s %s  item 24, the same change, then a step, then a save: cft_reread %d, and resumed it "
               "is the run: %s %s, %s %s, %s %s\n", fname,
               good ? "ok  " : "FAIL", byte, path_name[0], said[0], path_name[1], said[1], path_name[2], said[2]);
        ok = good && ok;
        for (int k = 0; k <= CC_HOLD; k++) free(u[k].snap);
    }
    /* a run that never had a re-read pending, and a save before the first
     * step */
    {
        r = build(format, 0.01);
        remove(P);
        reb_simulation_save_to_file(r, P);
        const int before = rr_byte(P);
        reb_simulation_steps(r, 5);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        const int byte = rr_byte(P);
        const int good = before == 0 && byte == 0;
        printf("  %-6s %s  item 24, in every save: a save before the first step says cft_reread %d, and a run "
               "with no re-read ever pending, 5 steps on, %d\n", fname, good ? "ok  " : "FAIL", before, byte);
        ok = good && ok;
    }
    /* an archive from before item 24, appended to by this build: snapshot 0
     * without cft_archive_version and cft_reread, as b4df656 wrote it (each
     * taken out of a copy); this build loads it, steps twice and appends */
    {
        static const char *O = "gate_real_rr_old.bin";
        const char *pre = "integrator." CFT_IAS15_INTEGRATOR_NAME ".";
        char vf[128];
        snprintf(vf, sizeof vf, "%scft_archive_version", pre);
        r = build(format, 0.01);
        reb_simulation_steps(r, 5);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        remove(Q);
        remove(O);
        int made = plant_field(P, Q, vf, NULL, -1) && plant_field(Q, O, RR_FIELD, NULL, -1)
                   && rr_byte(O) == -1;
        enum cft_archive_status st = CFT_ARCHIVE_BAD;
        struct reb_simulation *b = made ? cft_archive_load(O, 0, format, NULL, &st) : NULL;
        if (b){
            reb_simulation_steps(b, 2);
            reb_simulation_save_to_file(b, O);
            reb_simulation_free(b);
        }else made = 0;
        int loads = 0;
        char said3[2][3][24];
        for (int snap = 0; snap < 2; snap++)
            for (int pth = 0; pth < 3; pth++){
                enum cft_archive_status s2;
                struct reb_simulation *c = made ? al_load_at(O, snap, pth, format, &s2) : NULL;
                int good = 0;
                if (c && s2 == CFT_ARCHIVE_EXACT){
                    reb_simulation_steps(c, 2);
                    good = c->status != REB_STATUS_GENERIC_ERROR;
                }
                if (c) reb_simulation_free(c);
                snprintf(said3[snap][pth], sizeof said3[snap][pth], "%s", good ? "yes" : (c ? "NO" : "REFUSED"));
                loads += good;
            }
        const int good = made && loads == 6;
        printf("  %-6s %s  item 24, an archive from before it (snapshot 0 with neither cft_archive_version "
               "nor cft_reread) loaded, stepped and appended to by this build: each snapshot loads and steps, "
               "by %s, %s and %s: snapshot 0 %s %s %s, snapshot 1 %s %s %s\n", fname, good ? "ok  " : "FAIL",
               path_name[0], path_name[1], path_name[2], said3[0][0], said3[0][1], said3[0][2],
               said3[1][0], said3[1][1], said3[1][2]);
        ok = good && ok;
        remove(O);
        remove(Q);
    }
    remove(P);
    return ok;
}

/* --switch-child PATH K: this library's two paths, and nothing of
 * REBOUND's own, on snapshot K. --switch-rebound PATH K: REBOUND's own
 * load of it. Each says what happened on stdout, and exits 0 when it lives. */
static int switch_child_main(const char *mode, const char *P, long k){
    if (!strcmp(mode, "--switch-child")){
        struct cft_archive_info info;
        const int prc = cft_archive_probe(P, k, &info);
        enum cft_archive_status st = CFT_ARCHIVE_BAD;
        struct reb_simulation *b = cft_archive_load(P, k, -1, NULL, &st);
        printf("switch-child: probe %d; cft_archive_load %s\n", prc, cft_archive_status_str(st));
        if (b) reb_simulation_free(b);
        return 0;
    }
    struct reb_simulation *b = reb_simulation_create_from_file((char*)P, k);
    struct reb_simulationarchive *sa = reb_simulationarchive_create_from_file(P);
    printf("switch-rebound: %s, its index %ld snapshot(s)\n", b ? "loaded" : "no simulation",
           sa ? (long)sa->nblobs : -1L);
    if (sa) reb_simulationarchive_free(sa);
    if (b) reb_simulation_free(b);
    return 0;
}

/* ------------------------------------------------------------------ */
/* Item 26 (round 6, R7; VR7's risk 4). At accurate = 1 the add and remove
 * hooks adopt a loaded state early (item 18's option 1), and a refusal that
 * only adoption raises - a constants digest one bit off - landed there,
 * inside reb_simulation_add() and _remove_particle(), with the status set.
 * Now nothing is said or set at the hook, the state stays as the load left
 * it, and the first step refuses as the same file does with no change.
 * Held at the format, by every load path, for an add and a removal; and
 * once more in a child process that reserved nothing, as a user's, whose
 * first step must still give the digest's sentence and not the engine's
 * capacity. */

/* --hook-make PATH K: in a process that reserved nothing, a run at
 * accurate = 1 at format K (0, 1, 2) of seven bodies, three steps, three
 * removed, two steps, saved: four bodies under a mark of seven, more than
 * the gate's own engine holds. */
static int hook_make_main(const char *P, long k){
    static const int fm[3] = { CFT_FP64, CFT_FP128, CFT_FP256 };
    struct reb_simulation *r = build(fm[k >= 0 && k < 3 ? k : 0], 0.01);
    cft_ias15_get_state(r)->accurate = 1;
    static const double vc[3] = { 0.37796447300922725, 0.33333333333333333, 0.30151134457776363 };
    for (int i = 0; i < 3; i++){            /* circular at x = 7, 9 and 11 */
        struct reb_particle p;
        memset(&p, 0, sizeof p);
        p.m = 1.0e-7; p.x = 7.0 + 2.0 * i; p.vy = vc[i];
        reb_simulation_add(r, p);
    }
    reb_simulation_steps(r, 3);
    for (int i = 0; i < 3; i++) reb_simulation_remove_particle(r, r->N - 1);
    reb_simulation_steps(r, 2);
    const struct cft_ias15_state *s = cft_ias15_get_state(r);
    printf("hook-make: %d bodies, the mark %zu, status %d\n", (int)r->N, s ? s->hiwater_n_elem / 3 : 0,
           (int)r->status);
    remove(P);
    reb_simulation_save_to_file(r, P);
    reb_simulation_free(r);
    return 0;
}

/* --hook-child PATH K: REBOUND's own load of PATH, an add (K = 1) or a
 * removal (K = 0) before the first step, then the step; what each left,
 * on stdout. main() runs it before it reserves anything. */
static int hook_child_main(const char *P, long k){
    struct reb_simulation *b = reb_simulation_create_from_file((char*)P, 0);
    if (!b){ printf("hook-child: no simulation\n"); return 0; }
    b->save_messages = 1;
    al_event(b, k ? 1 : 0);
    int n_err = 0;
    (void)first_error(b, &n_err);
    printf("hook-child: after the change status %d and %d error(s)\n", (int)b->status, n_err);
    reb_simulation_steps(b, 1);
    const char *e = first_error(b, &n_err);
    printf("hook-child: the first step status %d: %s\n", (int)b->status, e ? e : "(no message)");
    reb_simulation_free(b);
    return 0;
}

static int hook_refusal_case(int format, const char *fname){
    static const char *P = "gate_real_hook.bin";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    static const char *const what[3] = { "no change", "an add", "a removal" };
    int ok = 1;
    {
        struct reb_simulation *r = build(format, 0.01);
        cft_ias15_get_state(r)->accurate = 1;
        reb_simulation_steps(r, 3);
        cft_ias15_get_state(r)->constants_digest ^= 1;
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
    }
    for (int pth = 0; pth < 3; pth++){
        char base[600] = "";
        for (int ch = 0; ch < 3; ch++){
            enum cft_archive_status st;
            struct reb_simulation *b = al_load(P, pth, format, &st);
            if (!b){
                printf("  %-6s FAIL  item 26, %s, %s: no simulation (%s)\n", fname, path_name[pth], what[ch],
                       cft_archive_status_str(st));
                ok = 0;
                continue;
            }
            b->save_messages = 1;
            if (ch) al_event(b, ch == 1 ? 1 : 0);
            int n_err = 0;
            (void)first_error(b, &n_err);
            const int status_after = (int)b->status;
            const struct cft_ias15_state *s = cft_ias15_get_state(b);
            const int held = s && s->x && s->n_elem == 3 * NBODY;
            const double t0 = b->t;
            reb_simulation_steps(b, 1);
            int n2 = 0;
            const char *e = first_error(b, &n2);
            char said[600];
            snprintf(said, sizeof said, "%s", e ? e : "(no message)");
            const int refused = b->status == REB_STATUS_GENERIC_ERROR && b->t == t0
                                && strstr(said, "Gauss-Radau constants") != NULL;
            reb_simulation_free(b);
            if (!ch) snprintf(base, sizeof base, "%s", said);
            const int good = refused && held && status_after != REB_STATUS_GENERIC_ERROR && n_err == 0
                             && !strcmp(said, base);
            printf("  %-6s %s  item 26, accurate = 1, a constants digest one bit off, %s, %s: after it status "
                   "%d and %d error(s), the state %s; the first step refused%s: %.120s\n", fname,
                   good ? "ok  " : "FAIL", path_name[pth], what[ch], status_after, n_err,
                   held ? "as the load left it" : "NOT as the load left it",
                   ch ? (strcmp(said, base) ? " - NOT as with no change" : " as with no change") : "",
                   said);
            ok = good && ok;
        }
    }
    {
        static const char *out = "gate_real_hook_child.txt";
        char buf[4096], line1[1024], line2[1024];
        remove(out);
        const int rc = sw_child("--hook-child", P, 1, out);
        sw_read(out, buf, sizeof buf);
        sw_line(buf, "hook-child: after the change", line1, sizeof line1);
        sw_line(buf, "hook-child: the first step", line2, sizeof line2);
        const int good = rc == 0 && strstr(line1, "status 1 ") == NULL && strstr(line1, " and 0 error(s)")
                         && strstr(line2, "the first step status 1: ias15_cft: the archive's Gauss-Radau constants");
        printf("  %-6s %s  item 26, the same file in a child that reserved nothing, REBOUND's own load and an "
               "add: %s; %.200s\n", fname, good ? "ok  " : "FAIL", line1[0] ? line1 : "(nothing said)",
               line2[0] ? line2 : "(nothing said)");
        ok = good && ok;
        remove(out);
    }
    /* A refusal adoption raises only after it has moved the state into the
     * engine - a mark past the engine this process holds - is asked before
     * the hook adopts, so the hook leaves the state whole and the first
     * step says what it says with no change. The file is made in a child,
     * which reserved nothing: four bodies under a mark of seven. */
    {
        static const char *M = "gate_real_hook_mark.bin", *out = "gate_real_hook_make.txt";
        char buf[2048], line[1024], base[600] = "";
        const long k = format == CFT_FP128 ? 1 : format == CFT_FP256 ? 2 : 0;
        remove(out);
        const int rc = sw_child("--hook-make", M, k, out);
        sw_read(out, buf, sizeof buf);
        sw_line(buf, "hook-make:", line, sizeof line);
        const int made = rc == 0 && strstr(line, "hook-make: 4 bodies, the mark 7, status") != NULL;
        if (!made){
            printf("  %-6s FAIL  item 26, the file under a mark of 7 was not made: %s\n", fname,
                   line[0] ? line : "(nothing said)");
            ok = 0;
        }
        for (int ch = 0; made && ch < 2; ch++){
            struct reb_simulation *b = reb_simulation_create_from_file((char*)M, 0);
            if (!b){ printf("  %-6s FAIL  item 26, the mark file: no simulation\n", fname); ok = 0; break; }
            b->save_messages = 1;
            if (ch) al_event(b, 1);
            int n_err = 0;
            (void)first_error(b, &n_err);
            const int status_after = (int)b->status;
            const struct cft_ias15_state *s = cft_ias15_get_state(b);
            const int held = s && s->x && s->n_elem == 12;
            reb_simulation_steps(b, 1);
            int n2 = 0;
            const char *e = first_error(b, &n2);
            char said[600];
            snprintf(said, sizeof said, "%s", e ? e : "(no message)");
            const int refused = b->status == REB_STATUS_GENERIC_ERROR && strstr(said, "high-water mark is 7");
            reb_simulation_free(b);
            if (!ch) snprintf(base, sizeof base, "%s", said);
            const int good = refused && held && status_after != REB_STATUS_GENERIC_ERROR && n_err == 0
                             && !strcmp(said, base);
            printf("  %-6s %s  item 26, accurate = 1, four bodies under a mark of 7 in an engine of %zu, "
                   "REBOUND's own load, %s: after it status %d and %d error(s), the state %s; the first step "
                   "refused%s: %.110s\n", fname, good ? "ok  " : "FAIL", ias15_engine_capacity(),
                   ch ? "an add" : "no change", status_after, n_err,
                   held ? "as the load left it" : "NOT as the load left it",
                   ch ? (strcmp(said, base) ? " - NOT as with no change" : " as with no change") : "", said);
            ok = good && ok;
        }
        remove(M);
        remove(out);
    }
    remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 25(b) (round 6, R7; the lead's ruling of 2026-12-03). On Windows a
 * long is 4 bytes, and past 2 GiB the C library's long fseek and ftell
 * fail (MEASURED, mingw64 and msvcrt): ftell = -1 after a good
 * fseek(SEEK_END) from 2 GiB to 4 GiB, and from 4 GiB fseek(SEEK_END)
 * itself fails and ftell then gives 0. REBOUND's own index stops early
 * there, and its own append replaced a 2.18 GB archive with a new one.
 * This library's two paths refuse such a file by name, with its size and
 * the limit. Held on sparse files - an archive, then a hole - of 2 GiB +
 * 100 bytes and 4 GiB + 100 bytes, one shape each: cft_archive_load(), and
 * REBOUND's load then the probe, in a child whose stderr carries both
 * refusals; each file deleted after. Where a long is 8 bytes the line says
 * that it does not apply. */
#define BIG_LIMIT "on this platform this library and REBOUND's reader address a file only up to 2 GiB - 1 (2147483647 bytes)"

/* --big-child PATH K: cft_archive_load(), then REBOUND's load, the probe
 * and finish_load, of snapshot 0 of PATH; what each did, on stdout, their
 * refusals on stderr beside it. */
static int big_child_main(const char *P){
    enum cft_archive_status st = CFT_ARCHIVE_EXACT;
    struct reb_simulation *b = cft_archive_load(P, 0, -1, NULL, &st);
    printf("big-child: cft_archive_load %s\n", cft_archive_status_str(st));
    fflush(stdout);
    if (b) reb_simulation_free(b);
    b = reb_simulation_create_from_file((char*)P, 0);
    struct cft_archive_info info;
    const int prc = b ? cft_archive_probe(P, 0, &info) : -9;
    st = CFT_ARCHIVE_BAD;
    if (b && !prc) st = cft_archive_finish_load(b, &info, -1, NULL);
    printf("big-child: REBOUND's load %s; the probe %d; cft_archive_finish_load %s\n",
           b ? "made a simulation" : "made none", prc, prc ? "not called" : cft_archive_status_str(st));
    if (b) reb_simulation_free(b);
    return 0;
}

#ifdef _WIN32
/* A sparse file of `size` bytes whose first bytes are src's: a moment's
 * work and no disk, on NTFS. */
static int big_make(const char *src, const char *path, long long size){
    FILE *s = fopen(src, "rb");
    if (!s) return 0;
    fseek(s, 0, SEEK_END);
    const long n = ftell(s);
    fseek(s, 0, SEEK_SET);
    char *buf = n > 0 ? malloc((size_t)n) : NULL;
    const int got = buf && fread(buf, (size_t)n, 1, s) == 1;
    fclose(s);
    if (!got){ free(buf); return 0; }
    HANDLE h = CreateFileA(path, GENERIC_READ | GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE){ free(buf); return 0; }
    DWORD out = 0, wrote = 0;
    LARGE_INTEGER end, zero;
    end.QuadPart = size;
    zero.QuadPart = 0;
    const int ok = DeviceIoControl(h, FSCTL_SET_SPARSE, NULL, 0, NULL, 0, &out, NULL)
                   && SetFilePointerEx(h, end, NULL, FILE_BEGIN) && SetEndOfFile(h)
                   && SetFilePointerEx(h, zero, NULL, FILE_BEGIN)
                   && WriteFile(h, buf, (DWORD)n, &wrote, NULL) && wrote == (DWORD)n;
    CloseHandle(h);
    free(buf);
    if (!ok) remove(path);
    return ok;
}
#endif

static int big_case(int format, const char *fname){
#ifdef _WIN32
    if (sizeof(long) < 8){
        static const char *P0 = "gate_real_big0.bin", *P = "gate_real_big.bin", *out = "gate_real_big_child.txt";
        static const long long sizes[2] = { 2147483648LL + 100, 4294967296LL + 100 };
        static const char *const shape[2] = { "a good fseek(SEEK_END), then ftell -1",
                                              "fseek(SEEK_END) failing, then ftell 0" };
        int ok = 1;
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        for (int i = 0; i < 2; i++){
            char buf[8192], size_said[64];
            if (!big_make(P0, P, sizes[i])){
                printf("  %-6s FAIL  item 25(b), a sparse file of %lld bytes could not be made\n", fname, sizes[i]);
                ok = 0;
                continue;
            }
            remove(out);
            const int rc = sw_child("--big-child", P, 0, out);
            sw_read(out, buf, sizeof buf);
            remove(P);
            snprintf(size_said, sizeof size_said, "it is %lld bytes, and ", sizes[i]);
            int said = 0;
            for (const char *q = buf; (q = strstr(q, BIG_LIMIT)) != NULL; q++) said++;
            const int good = rc == 0 && said == 2 && strstr(buf, size_said)
                             && strstr(buf, "replaces the archive with a new one")
                             && strstr(buf, "big-child: cft_archive_load refused")
                             && strstr(buf, "the probe -1; cft_archive_finish_load not called");
            char line[1024];
            printf("  %-6s %s  item 25(b), a file of %lld bytes (%s), by cft_archive_load and by REBOUND's "
                   "load and the probe, in a child: %d of 2 refusals name the size and the limit; %s\n", fname,
                   good ? "ok  " : "FAIL", sizes[i], shape[i], said,
                   sw_line(buf, "it is ", line, sizeof line) ? line : (buf[0] ? buf : "(no output)"));
            ok = good && ok;
        }
        remove(P0);
        remove(out);
        return ok;
    }
#endif
    printf("  %-6s n/a   item 25(b), files past 2 GiB: does not apply here - a long is %u bytes, and the "
           "walk and REBOUND's reader address such a file\n", fname, (unsigned)sizeof(long));
    (void)format;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Item 28 (round 6, R7; VR7's F5, the lead's ruling of 2026-12-03). At
 * accurate = 1 an add or a removal after a load that the hook cannot carry -
 * here because the environment names a route variable the door does not
 * have, so the engine will not open - is left to the first step, which said
 * "another simulation held the engine" whatever the cause; and a save made in
 * between, after a removal and an add that keep the count, held the loaded
 * state beside the shifted particles with nothing to say so, and resumed off
 * the run. Now the step names what stopped the hook, and the hooks mark
 * cft_reread at both settings, so every load path refuses such a save by
 * name. Each path in a child, fresh as a user's process, where the engine
 * opens for the first time; the same change with the environment right is
 * carried, and its save says 0 and loads by every path. */
#define ENV_BAD "CFT_REBOUND_ROUTE_SCALR"

static void gate_setenv(const char *name, const char *value){
#ifdef _WIN32
    _putenv_s(name, value ? value : "");
#else
    /* POSIX's, in <stdlib.h>, where glibc hides them under -std=c99 and
     * GCC 14 refuses an undeclared call. Declared here rather than by a
     * feature macro, which would reach every header this file includes. */
    int setenv(const char *, const char *, int);
    int unsetenv(const char *);
    if (value) setenv(name, value, 1); else unsetenv(name);
#endif
}
static const char *last_error(struct reb_simulation *r){
    const char *e = NULL;
    for (size_t i = 0; r->messages && i < reb_messages_max_N; i++)
        if (r->messages[i] && r->messages[i][0] == 'e') e = r->messages[i] + 1;
    return e;
}

/* --env-child PATH K: PATH loaded by path K (0, 1, 2) with ENV_BAD set; a
 * removal and an add; a save to PATH.env; a step; ENV_BAD unset; a step.
 * What each left, on stdout. */
static int env_child_main(const char *P, long k){
    char Q[600];
    snprintf(Q, sizeof Q, "%s.env", P);
    gate_setenv(ENV_BAD, "1");
    enum cft_archive_status st;
    struct reb_simulation *b = al_load_at(P, 0, (int)k, -1, &st);
    if (!b){ printf("env-child: no simulation (%s)\n", cft_archive_status_str(st)); return 0; }
    b->save_messages = 1;
    al_event(b, 2);
    int n_err = 0;
    (void)first_error(b, &n_err);
    printf("env-child: after the removal and the add status %d and %d error(s), %zu particles\n",
           (int)b->status, n_err, (size_t)b->N);
    remove(Q);
    reb_simulation_save_to_file(b, Q);
    reb_simulation_steps(b, 1);
    const char *e = last_error(b);
    printf("env-child: the first step: %s\n", e ? e : "(no message)");
    gate_setenv(ENV_BAD, NULL);
    reb_simulation_steps(b, 1);
    e = last_error(b);
    printf("env-child: the environment put right, the next step: %s\n", e ? e : "(no message)");
    reb_simulation_free(b);
    return 0;
}

static int env_case(int format, const char *fname){
    static const char *P = "gate_real_env.bin", *R = "gate_real_env_carried.bin", *out = "gate_real_env_child.txt";
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    char Q[64];
    snprintf(Q, sizeof Q, "%s.env", P);
    int ok = 1;
    {
        struct reb_simulation *r = build(format, 0.01);
        cft_ias15_get_state(r)->accurate = 1;
        reb_simulation_steps(r, 3);
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
    }
    for (long k = 0; k < 3; k++){
        char buf[8192], l1[1024], l2[1024], l3[1024];
        remove(out);
        remove(Q);
        const int rc = sw_child("--env-child", P, k, out);
        sw_read(out, buf, sizeof buf);
        sw_line(buf, "env-child: after the removal", l1, sizeof l1);
        sw_line(buf, "env-child: the first step", l2, sizeof l2);
        sw_line(buf, "env-child: the environment put right", l3, sizeof l3);
        const int quiet = strstr(l1, "status 1 ") == NULL && strstr(l1, " and 0 error(s)") != NULL;
        const int env_said = strstr(l2, ENV_BAD) != NULL;
        const int named = strstr(l3, "while the engine could not be opened") != NULL
                          && strstr(l3, "another simulation") == NULL;
        const int good_a = rc == 0 && quiet && env_said && named;
        const char *said3 = strstr(l3, "ias15_cft:");
        printf("  %-6s %s  item 28(a), accurate = 1, %s with %s set, a removal and an add: in a child, the "
               "hook said nothing; the first step named the variable; put right, the next step names the "
               "engine and no other simulation: %.260s\n", fname, good_a ? "ok  " : "FAIL", path_name[k],
               ENV_BAD, said3 ? said3 : (l3[0] ? l3 : (buf[0] ? buf : "(no output)")));
        ok = good_a && ok;
        /* (b): the save made in between, where the environment is right */
        const int byte = rr_byte(Q);
        int refused_named = 0;
        {
            char b2[8192];
            remove(out);
            const int rc2 = sw_child("--big-child", Q, 0, out);
            sw_read(out, b2, sizeof b2);
            int said = 0;
            for (const char *q = b2; (q = strstr(q, "a save made after a count change that the state did not take")) != NULL; q++) said++;
            refused_named = rc2 == 0 && said == 2 && strstr(b2, "big-child: cft_archive_load refused")
                            && strstr(b2, "cft_archive_finish_load refused");
        }
        int status = 0, n_err = 0;
        const char *err = NULL, *warn = NULL;
        double t0 = 0, t1 = 0;
        char keep[600];
        const int stepped = reb_load_step(Q, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep);
        const int own_named = stepped && status == REB_STATUS_GENERIC_ERROR && t0 == t1 && err
                              && strstr(err, "a save made after a count change that the state did not take");
        const int good_b = byte == 2 && refused_named && own_named;   /* 2 at accurate = 1 (item 32) */
        printf("  %-6s %s  item 28(b), that save (made between the hook and the refused step): cft_reread "
               "%d; refused by name where the environment is right, by cft_archive_load and load + "
               "finish_load %s, by REBOUND's own load and a step %s\n", fname, good_b ? "ok  " : "FAIL",
               byte, refused_named ? "yes" : "NO", own_named ? "yes" : "NO");
        ok = good_b && ok;
        remove(Q);
    }
    /* the same change with the environment right is carried: its save says
     * 0, and loads and steps by every path */
    {
        enum cft_archive_status st;
        struct reb_simulation *b = al_load_at(P, 0, 0, format, &st);
        int byte = -2, loads = 0;
        if (b){
            al_event(b, 2);
            remove(R);
            reb_simulation_save_to_file(b, R);
            reb_simulation_free(b);
            byte = rr_byte(R);
            for (int pth = 0; pth < 3; pth++){
                enum cft_archive_status s2;
                struct reb_simulation *c = al_load_at(R, 0, pth, format, &s2);
                if (c && s2 == CFT_ARCHIVE_EXACT){
                    reb_simulation_steps(c, 2);
                    loads += c->status != REB_STATUS_GENERIC_ERROR;
                }
                if (c) reb_simulation_free(c);
            }
        }
        const int good = byte == 0 && loads == 3;
        printf("  %-6s %s  item 28, the same removal and add with the environment right, carried: its save "
               "says cft_reread %d, and %d of 3 paths load and step it\n", fname, good ? "ok  " : "FAIL",
               byte, loads);
        ok = good && ok;
        remove(R);
    }
    remove(P);
    remove(out);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Item 30 (round 6, R7; Logan's decision 17, "Also add a guard"). Where a
 * long is 4 bytes REBOUND's archive code fails past 2^31 - 1 bytes, so the
 * drop-in keeps REBOUND's AUTOMATIC archive below that: a step after which
 * the heartbeat's saves could pass the limit is refused by name, and the
 * automatic archive is stopped (src/reb_integrator_cft.c, the guard). Held
 * with the test hook CFT_REBOUND_ARCHIVE_LIMIT=1, which lowers the limit to
 * 1 MiB on every platform, in a child process each:
 *   - a save every step (interval mode) at accurate 0 and 1, the same in
 *     step mode, adds made by a heartbeat at accurate 0 and 1, and eight
 *     made at once near the limit, at accurate 0 and 1, which an add's own
 *     check refuses: the step (or the add) whose saves could pass the
 *     limit is refused by name; the
 *     archive is stopped and no larger than the limit; every save was
 *     within the bound the guard held it to; every snapshot loads by every
 *     path, and the last is the run's state at its save and resumes as the
 *     run; the run up to the refusal is the run with no archive;
 *   - an archive already past the limit, resumed from its own last
 *     snapshot with its schedule unchanged: refused at the first step, the
 *     archive untouched;
 *   - the same archive given a new schedule: REBOUND's first save, made
 *     before the first step, appends one snapshot, and the guard refuses at
 *     that step (below 2 GiB; past it, the real-limit lines).
 * And at the real limit, where a long is 4 bytes, on sparse files: 10,000
 * bytes short of 2^31 - 1 refused at the first step and 64 MiB short not,
 * each file untouched; 100,000 bytes past it, refused at the first step,
 * the file untouched; and past it with a new schedule, REBOUND's first save
 * REPLACES the file with one snapshot (its stat() fails), and the guard,
 * reading a small archive after it, does not refuse: it cannot tell.
 * Item 37: an archive's size counts REBOUND's wall-clock entries, which
 * are wall time's, so each child holds both fields at 0 before every save
 * and no append writes them: its archive's size, and so every decision of
 * the guard, is the run's. No line prints an archive's size. */
#define GUARD_FILE_LIMIT 1048576LL
#define GUARD_SAVE_EVERY 1000.0     /* kind 2's schedule: one save, at its start */

static long long gate_file_size(const char *name){
#ifdef _WIN32
    struct _stat64 s;
    return _stat64(name, &s) == 0 ? (long long)s.st_size : -1;
#else
    struct stat s;
    return stat(name, &s) == 0 ? (long long)s.st_size : -1;
#endif
}
static long long gc_size(const char *name){
    const long long s = gate_file_size(name);
    return s > 0 ? s : 0;
}
static long long gc_snapshots(const char *name){
    struct cft_archive_info info;
    return cft_archive_probe(name, -1, &info) ? -1 : (long long)info.n_snapshots;
}

/* Item 37 (round 6, R7; G2's urgent of 2026-12-07). REBOUND's two
 * wall-clock fields, walltime and walltime_last_steps (binarydata.c:97-98).
 * A step sets walltime_last_steps only once the steps' summed wall time
 * passes 0.1 s (simulation.c:595-600), and an append writes each field that
 * differs from the archive's FIRST snapshot (simulationarchive.c:483-495),
 * so each entry is in every snapshot after the step where its value first
 * moved - and that step is wall time's. MEASURED: on the RX, the device's
 * first step (about a second, opening it) moved walltime_last_steps at
 * snapshot 1 and software's at snapshot 2, and the archive was 44 bytes
 * larger (16 + 20 + 8). And a decision of the guard moves with them: from
 * both entries in every snapshot to neither after the first, an archive of
 * about 120 snapshots here differs by some 9,200 bytes, more than the
 * 8,300 or so one step adds, so no placement of the limit's line keeps
 * every refusal at its step (MEASURED, round 6: the refusal of a save every
 * step at binary64 is 6,021 bytes past its line, and 3,142 short of it with
 * neither entry). So each child holds both fields at 0 - the first
 * snapshot's, a state's stream writing every field - before every save:
 * in the run's heartbeat (REBOUND runs one after every step and before
 * every save, simulation.c:504-513), and by hand before each save made by
 * hand after a step. No append writes them, and the archive's size and
 * records are the run's. rand_seed, drawn at creation from the time and
 * the pid (tools.c:58-62), is the first snapshot's alone: its value
 * differs between runs and its size does not, and kind 4, whose run
 * appends to the builder's archive, takes the builder's (below). The
 * guard's bound counts both entries in every save (a state's
 * stream), and so does each save measured here. Nothing printed counts an
 * archive's size all the same. */
static const char *const gc_wall_name[2] = { "walltime", "walltime_last_steps" };
static long long gc_wall_entries(void){         /* both entries, as REBOUND writes each */
    long long n = 0;
    for (int i = 0; i < 2; i++)
        n += (long long)(sizeof(struct reb_binarydata_field) + strlen(gc_wall_name[i]) + 1 + sizeof(double));
    return n;
}
/* The bytes of those entries in P from `from` - 0, or where a snapshot
 * begins - to its end, by REBOUND's walk of records (each "end" followed by
 * its blob); 0 with no file, -1 when the walk fails. */
static long long gc_wall(const char *P, long long from){
    FILE *f = fopen(P, "rb");
    if (!f) return 0;
    long long w = 0;
    struct reb_binarydata_field h;
    char name[REB_STRING_SIZE_MAX + 1];
    if (fseek(f, (long)(from > 0 ? from : 64), SEEK_SET)) w = -1;
    while (w >= 0 && fread(&h, sizeof h, 1, f) == 1){
        if (h.size_name == 0 || h.size_name > REB_STRING_SIZE_MAX || fread(name, (size_t)h.size_name, 1, f) != 1){
            w = -1;
            break;
        }
        name[h.size_name] = '\0';
        if (!strcmp(name, "end")){
            if (fseek(f, (long)sizeof(struct reb_simulationarchive_blob), SEEK_CUR)) w = -1;
            continue;
        }
        for (int i = 0; i < 2; i++)
            if (!strcmp(name, gc_wall_name[i])) w += (long long)(sizeof h + h.size_name + h.size_data);
        if (h.size_data > 0x7fffffffu || fseek(f, (long)h.size_data, SEEK_CUR)) w = -1;
    }
    fclose(f);
    return w;
}
/* The hold: both fields at the first snapshot's 0, as a heartbeat. */
static void gc_hold(struct reb_simulation *r){
    r->walltime = 0.;
    r->walltime_last_steps = 0.;
}
static void guard_line(struct reb_simulation *r, char *out, size_t n){
    size_t len = 0;
    unsigned char *b = snap(r, &len);
    uint64_t h = 14695981039346656037ull;
    for (size_t i = 0; i < len; i++){ h ^= b[i]; h *= 1099511628211ull; }
    free(b);
    snprintf(out, n, "%016llx/%016llx", (unsigned long long)h, (unsigned long long)wide_digest(r));
}

/* The child's heartbeat: REBOUND's wall-clock fields held at 0 (item 37);
 * when asked, an add every 25 steps while N < 40 (never after a refused
 * step, which REBOUND counts too); and, after the step and before the save
 * after the loop, the archive's size and the bound the guard holds the
 * next save to. */
static const char *gc_P;
static int gc_adds;
static uint64_t gc_last_add;
static long long gc_S_start;            /* the archive's size before the call */
static long long gc_S_mid, gc_B_mid, gc_W_mid;
static int gc_burst, gc_burst_done;     /* kind 5: eight adds at once */
static uint64_t gc_burst_at;            /* at this step; 0: when the room is under three bounds */
static long long gc_burst_size;         /* the archive's size then */
static int gc_add_stopped;              /* an add's own check stopped the archive */
static long long gc_add_S;              /* the archive's size at that check */
static void guard_heartbeat_said(struct reb_simulation *r){
    if (gc_P && r->simulationarchive_auto_interval == 0. && r->simulationarchive_auto_walltime == 0.
        && r->simulationarchive_auto_step == 0 && !gc_add_stopped){
        gc_add_stopped = 1;
        gc_add_S = gc_size(gc_P);
    }
}
static void guard_heartbeat(struct reb_simulation *r){
    gc_hold(r);
    if (gc_burst && !gc_burst_done && r->status != REB_STATUS_GENERIC_ERROR){
        int now = 0;
        if (gc_burst_at) now = r->steps_done == gc_burst_at;
        else if (gc_P){
            const long long Bf = cft_ias15_archive_guard_bound();
            now = Bf > 0 && GUARD_FILE_LIMIT - gc_size(gc_P) < 3 * Bf;
        }
        if (now){
            gc_burst_at = r->steps_done;
            gc_burst_done = 1;
            gc_burst_size = gc_P ? gc_size(gc_P) : 0;
            for (int i = 0; i < 8; i++){
                struct reb_particle p;
                memset(&p, 0, sizeof p);
                p.m = 1.0e-9; p.x = 8.0 + 0.1 * (double)r->N; p.vy = 0.35;
                reb_simulation_add(r, p);
            }
            guard_heartbeat_said(r);
        }
    }
    if (gc_adds && r->status != REB_STATUS_GENERIC_ERROR && r->steps_done > 0 && r->steps_done % 25 == 0
        && r->steps_done != gc_last_add && r->N < 40){
        struct reb_particle p;
        memset(&p, 0, sizeof p);
        p.m = 1.0e-9; p.x = 8.0 + 0.1 * (double)r->N; p.vy = 0.35;
        gc_last_add = r->steps_done;
        reb_simulation_add(r, p);
        guard_heartbeat_said(r);
    }
    if (gc_P){
        gc_S_mid = gc_size(gc_P);
        gc_B_mid = cft_ias15_archive_guard_bound();
        /* REBOUND's wall-clock entries in the save before the step */
        gc_W_mid = gc_S_mid > gc_S_start ? gc_wall(gc_P, gc_S_start) : 0;
    }
}
/* The run with no archive: steps calls of one step, a heartbeat's adds as
 * in the child's run. */
static struct reb_simulation *guard_replay(int format, int accurate, int adds, uint64_t burst_at, long steps){
    struct reb_simulation *u = build(format, 0.01);
    cft_ias15_get_state(u)->accurate = accurate;
    gc_P = NULL;
    gc_adds = adds;
    gc_last_add = 0;
    gc_burst = burst_at > 0;
    gc_burst_at = burst_at;
    gc_burst_done = 0;
    u->heartbeat = guard_heartbeat;
    for (long i = 0; i < steps; i++) reb_simulation_steps(u, 1);
    u->heartbeat = NULL;
    gc_adds = 0;
    gc_burst = 0;
    return u;
}

/* --guard-child PATH K: K = 100 * format + 10 * accurate + kind. Kinds: 0 a
 * save every step (interval mode), 1 the same in step mode, 2 an archive
 * already past the limit, resumed from its last snapshot with its schedule
 * unchanged, 3 adds made by a heartbeat, a save every step, 4 an archive
 * already past the limit given a new schedule, 5 eight bodies added at
 * once by a heartbeat when the room left is under three bounds, a save
 * every step, so that an add's own check refuses. Steps until the guard
 * refuses (at most 3000), each save measured against the bound the guard
 * held it to; what each left, on stdout. */
static int guard_child_main(const char *P, long k){
    static const int fm[3] = { CFT_FP64, CFT_FP128, CFT_FP256 };
    const int format = fm[(k / 100) % 3], accurate = (int)((k / 10) % 10), kind = (int)(k % 10);
    char line[128], last[128], prev[128];
    long long before = -1, snaps_before = -1;
    unsigned int seed_w = 0;               /* the builder's rand_seed, for kind 4 */
    struct reb_simulation *r;
    cft_ias15_reserve(64);
    remove(P);
    gc_P = NULL;
    gc_adds = 0;
    if (kind == 2 || kind == 4){
        /* past the limit before the first step: a run saving by hand with no
         * test hook until it is - for kind 2 with a schedule too, which
         * saved once at its start, so that every snapshot carries it. Each
         * archive's first snapshot is made before the first step, as a
         * schedule makes it: one made after it carries the wide state, and
         * a later simulation's save before its own first step would lack
         * those fields, which REBOUND's append writes as a damaged record
         * (src/cft_archive.c names it). */
        struct reb_simulation *w = build(format, 0.01);
        cft_ias15_get_state(w)->accurate = accurate;
        if (kind == 2) reb_simulation_save_to_file_interval(w, P, GUARD_SAVE_EVERY);
        else reb_simulation_save_to_file(w, P);
        while (gc_size(P) <= GUARD_FILE_LIMIT + 4096){
            reb_simulation_steps(w, 1);
            /* item 37: the hold, here by hand. Each save before it (the
             * first, and kind 2's schedule's, at t = 0) is before any step.
             * No heartbeat: REBOUND marks a snapshot saved with one, and its
             * every load warns that function pointers must be reset */
            gc_hold(w);
            reb_simulation_save_to_file(w, P);
        }
        seed_w = w->rand_seed;
        reb_simulation_free(w);
        before = gc_size(P);
        snaps_before = gc_snapshots(P);
    }
    /* no size printed (item 37) */
    printf("guard-child: before, the archive %s, %lld snapshots\n", before < 0 ? "none" :
           before > GUARD_FILE_LIMIT ? "past the limit" : "NOT past the limit", snaps_before);
    gate_setenv("CFT_REBOUND_ARCHIVE_LIMIT", "1");
    if (kind == 2){
        enum cft_archive_status st;
        r = al_load_at(P, snaps_before - 1, 0, -1, &st);
        if (!r){
            printf("guard-child: the last snapshot did not load (%d)\n", (int)st);
            return 1;
        }
    }else r = build(format, 0.01);
    /* item 37: kind 4's run appends to the builder's archive, and REBOUND's
     * append writes rand_seed when it differs from the first snapshot's
     * (simulationarchive.c:483-495). Each simulation draws it at creation
     * from the time and the pid (tools.c:58-62), on Windows the time's
     * milliseconds alone (rebound.c:402-408), so whether the two drew the
     * same one, and the archive's size, would be the clock's. Kind 2 loads
     * the builder's from the archive. */
    if (kind == 4) r->rand_seed = seed_w;
    cft_ias15_get_state(r)->accurate = accurate;
    r->save_messages = 1;
    if (kind == 1) reb_simulation_save_to_file_step(r, P, 1);
    else reb_simulation_save_to_file_interval(r, P, kind == 2 ? GUARD_SAVE_EVERY : 0.01);
    gc_P = P;
    gc_adds = kind == 3;
    gc_last_add = 0;
    gc_burst = kind == 5;
    gc_burst_at = 0;
    gc_burst_done = 0;
    gc_add_stopped = 0;
    gc_add_S = -1;
    r->heartbeat = guard_heartbeat;
    guard_line(r, prev, sizeof prev);                 /* the state after `done` steps */
    snprintf(last, sizeof last, "%s", prev);          /* kind 2: the snapshot it was loaded from */
    long done = 0, saves = 0, unbounded = 0, last_step = 0;
    long long big = 0, big_b = 0, slack = 0, S_refused = -1;
    int have_slack = 0;
    int bounded = 1, refused = 0, at_add = 0, walked = 1;
    /* Each save is measured with REBOUND's two wall-clock entries counted
     * in it, written or not (item 37): the save a run that did not hold
     * them could make, which the bound counts (a state's stream writes
     * every field). */
    const long long both = gc_wall_entries();
    while (done < 3000 && gc_size(P) <= 2 * GUARD_FILE_LIMIT){   /* twice the limit: a guard that failed */
        const long long Bp = cft_ias15_archive_guard_bound(), S0 = gc_size(P);
        gc_S_start = S0;
        gc_S_mid = -1;
        gc_B_mid = -1;
        gc_W_mid = 0;
        reb_simulation_steps(r, 1);
        const long long S1 = gc_size(P), Sm = gc_S_mid >= 0 ? gc_S_mid : S0;
        refused = r->status == REB_STATUS_GENERIC_ERROR;
        /* the save before the step: the state after `done` steps */
        if (Sm > S0){
            saves++;
            if (gc_W_mid < 0) walked = 0;
            if (Bp < 0) unbounded++;                  /* no bound in force: the call's first save */
            else {
                const long long g = Sm - S0 - gc_W_mid + both, s = Bp - 64 - g;
                if (s < 0) bounded = 0;
                if (!have_slack || s < slack) slack = s;
                have_slack = 1;
                if (g > big){ big = g; big_b = Bp; }
            }
            snprintf(last, sizeof last, "%s", prev);
            last_step = done;
        }
        if (refused){
            /* by the step's own check, or by an add's, which stopped the
             * archive in its hook and left the refusal to this step; the
             * step's check read the archive as the heartbeat after it did */
            at_add = gc_add_stopped;
            S_refused = at_add ? gc_add_S : Sm;
            break;
        }
        done++;
        guard_line(r, prev, sizeof prev);
        /* the save after the loop: the state after this step and its heartbeat */
        if (S1 > Sm){
            const long long w = gc_wall(P, Sm);
            saves++;
            if (w < 0) walked = 0;
            if (gc_B_mid < 0) unbounded++;
            else {
                const long long g = S1 - Sm - w + both, s = gc_B_mid - 64 - g;
                if (s < 0) bounded = 0;
                if (!have_slack || s < slack) slack = s;
                have_slack = 1;
                if (g > big){ big = g; big_b = gc_B_mid; }
            }
            snprintf(last, sizeof last, "%s", prev);
            last_step = done;
        }
    }
    r->heartbeat = NULL;
    gc_P = NULL;
    gc_adds = 0;
    gc_burst = 0;
    const uint64_t burst_at = kind == 5 && gc_burst_done ? gc_burst_at : 0;
    /* in the last save only if the archive grew after them: an add's own
     * check stops it, and the burst may come after the save it follows */
    const uint64_t burst_last = burst_at && gc_size(P) > gc_burst_size ? burst_at : 0;
    if (kind == 5) printf("guard-child: eight adds at step %llu, %s the last save\n", (unsigned long long)burst_at,
                          burst_last ? "before" : "after");
    const char *e = last_error(r);
    const int stopped = r->simulationarchive_auto_interval == 0. && r->simulationarchive_auto_walltime == 0.
                        && r->simulationarchive_auto_step == 0 && r->simulationarchive_filename;
    /* The refusal names the archive's size: held to the size at the check
     * that refused, and printed without it (item 37). */
    long long S_named = -1, more = -1, L_named = -1;
    char said[600];
    snprintf(said, sizeof said, "%s", e ? e : "(no message)");
    {
        const char *a = e ? strstr(e, "automatic archive ") : NULL;
        const char *is = a ? strstr(a, " is ") : NULL;
        if (is && sscanf(is + 4, "%lld bytes, and the next saves add up to %lld, past %lld", &S_named, &more,
                         &L_named) == 3){
            const char *end = is + 4;
            while (*end >= '0' && *end <= '9') end++;
            snprintf(said, sizeof said, "%.*s(its size at that check)%s", (int)(is + 4 - e), e, end);
        }
    }
    printf("guard-child: %s after %ld steps: %s\n", refused ? "refused" : "NOT refused", done, said);
    printf("guard-child: the check that refused: %s\n", !refused ? "none" : at_add ? "an add's, in its hook" :
           "the step's own");
    printf("guard-child: the size the refusal names is the archive's at that check: %s\n",
           !refused ? "no refusal" : S_named >= 0 && S_named == S_refused ? "yes" : "NO");
    {
        const long long size = gc_size(P);
        printf("guard-child: the archive %lld snapshots, %s the limit%s; its schedules %s\n", gc_snapshots(P),
               size <= GUARD_FILE_LIMIT ? "within" : "past", before < 0 ? "" : size == before ? ", its size unchanged"
               : size > before ? ", grown" : ", SHRUNK", stopped ? "stopped" : "still set");
    }
    guard_line(r, line, sizeof line);
    printf("guard-child: at the refusal %s\n", line);
    if (saves > unbounded)
        printf("guard-child: saves %ld, %ld with no bound in force; every other within its bound: %s; the "
               "largest %lld bytes (REBOUND's two wall-clock entries counted in each, written or not) against "
               "a bound of %lld; the least room %lld bytes%s\n", saves, unbounded, bounded ? "yes" : "NO", big,
               big_b, slack, walked ? "" : "; a walk of the archive FAILED");
    else
        printf("guard-child: saves %ld, %ld with no bound in force; every other within its bound: yes, as "
               "there is none\n", saves, unbounded);
    /* Item 37: the hold. Every snapshot after the first wrote neither of
     * REBOUND's wall-clock fields, and the first both (a state's stream):
     * so the archive's size is the run's, and each decision of the guard,
     * which reads it, the same in every run of the case. */
    {
        const long long w = gc_wall(P, 0);
        if (w == both)
            printf("guard-child: REBOUND's wall-clock fields, held at 0 before every save: in the first snapshot "
                   "alone: yes\n");
        else
            printf("guard-child: REBOUND's wall-clock fields, held at 0 before every save: in the first snapshot "
                   "alone: NO - %lld bytes of them in the archive, not %lld%s\n", w, both,
                   w < 0 ? " (its walk FAILED)" : "");
    }
    printf("guard-child: the last save, after %ld steps: %s\n", last_step, last);
    /* On from the last save. Kinds 2 and 4 are there, no step taken; the
     * others replay the run with no archive to it, r freed first: one
     * simulation at a time (decision 13). */
    struct reb_simulation *c = r;
    if (kind != 2 && kind != 4){
        reb_simulation_free(r);
        c = guard_replay(format, accurate, kind == 3, burst_last, last_step);
        guard_line(c, line, sizeof line);
        printf("guard-child: the run with no archive at the last save: %s\n", line);
    }
    for (int i = 1; i <= 5; i++){
        reb_simulation_steps(c, 1);
        guard_line(c, line, sizeof line);
        printf("guard-child: on %d %s\n", i, line);
    }
    reb_simulation_free(c);
    if (kind != 2 && kind != 4){
        struct reb_simulation *u = guard_replay(format, accurate, kind == 3, burst_at, done);
        guard_line(u, line, sizeof line);
        printf("guard-child: the run with no archive, %ld steps: %s\n", done, line);
        reb_simulation_free(u);
    }
    return 0;
}

/* --guard-resume PATH A: the archive's last snapshot, loaded by
 * cft_archive_load() in a process of its own whose engine is reserved as
 * the run's was, at accurate A, and 5 steps on. */
static int guard_resume_main(const char *P, long a){
    char line[128];
    cft_ias15_reserve(64);
    const long long n = gc_snapshots(P);
    enum cft_archive_status st;
    struct reb_simulation *b = n > 0 ? al_load_at(P, n - 1, 0, -1, &st) : NULL;
    if (!b){
        printf("guard-resume: the last snapshot did not load\n");
        return 1;
    }
    cft_ias15_get_state(b)->accurate = (int)a;
    guard_line(b, line, sizeof line);
    printf("guard-resume: at the load %s\n", line);
    for (int i = 1; i <= 5; i++){
        reb_simulation_steps(b, 1);
        guard_line(b, line, sizeof line);
        printf("guard-resume: on %d %s\n", i, line);
    }
    reb_simulation_free(b);
    return 0;
}

static int guard_case(int format, const char *fname){
    static const char *P = "gate_real_guard.bin", *out = "gate_real_guard_child.txt";
    static const char *const kind_name[6] = {
        "a save every step", "a save every step, in step mode",
        "an archive already past the limit, resumed with its schedule unchanged",
        "adds by a heartbeat, a save every step",
        "an archive already past the limit, given a new schedule",
        "eight adds at once by a heartbeat near the limit, a save every step" };
    static const int cases[9][2] = { { 0, 0 }, { 0, 1 }, { 1, 0 }, { 3, 0 }, { 3, 1 }, { 5, 0 }, { 5, 1 },
                                     { 2, 0 }, { 4, 0 } };
    static const char *const path_name[3] = { "cft_archive_load", "REBOUND's own load", "load + finish_load" };
    const long fk = format == CFT_FP128 ? 1 : format == CFT_FP256 ? 2 : 0;
    int ok = 1;
    for (int c = 0; c < 9; c++){
        const int kind = cases[c][0], acc = cases[c][1], past = kind == 2 || kind == 4;
        char buf[16384], l0[256], l1[1024], l2[512], l3[512], l4[512], l5[512], l6[512], l7[512], l8[256];
        char l9[256], l10[512], want[6][128], got[1100];
        remove(out);
        remove(P);
        const int rc = sw_child("--guard-child", P, fk * 100 + acc * 10 + kind, out);
        /* item 40: the parent counts REBOUND's wall-clock entries in the
         * archive itself, by its own walk of the records; the child's line
         * is the child's statement and not the check (VR7, MEASURED: a
         * child that said yes over an archive carrying wall time passed) */
        const long long wall = gc_wall(P, 0), wall_want = gc_wall_entries();
        const int counted = wall == wall_want;
        sw_read(out, buf, sizeof buf);
        sw_line(buf, "guard-child: before, the archive", l0, sizeof l0);
        if (!sw_line(buf, "guard-child: refused after", l1, sizeof l1))
            sw_line(buf, "guard-child: NOT refused", l1, sizeof l1);
        sw_line(buf, "guard-child: the archive ", l2, sizeof l2);
        sw_line(buf, "guard-child: at the refusal", l3, sizeof l3);
        sw_line(buf, "guard-child: the run with no archive, ", l4, sizeof l4);
        sw_line(buf, "guard-child: saves ", l5, sizeof l5);
        sw_line(buf, "guard-child: the last save, after", l6, sizeof l6);
        sw_line(buf, "guard-child: the run with no archive at the last save", l7, sizeof l7);
        sw_line(buf, "guard-child: the check that refused: ", l8, sizeof l8);
        sw_line(buf, "guard-child: the size the refusal names", l9, sizeof l9);
        sw_line(buf, "guard-child: REBOUND's wall-clock fields", l10, sizeof l10);
        const char *which = strstr(l8, "refused: ");
        which = which ? which + 9 : "unknown";
        long steps = -1, last_step = -1;
        long long snaps_before = -1, snaps = -1;
        /* no size of the archive: the child says where it stands against
         * the limit and how it changed, and counts its snapshots (item 37) */
        const char *q = strrchr(l0, ',');
        if (q) sscanf(q + 1, "%lld", &snaps_before);
        const int was_past = strstr(l0, "the archive past the limit,") != NULL;
        q = strstr(l1, "after ");
        if (q) steps = atol(q + 6);
        q = strstr(l2, "the archive ");
        if (q) sscanf(q + 12, "%lld", &snaps);
        q = strstr(l6, "after ");
        if (q) last_step = atol(q + 6);
        const char *last = strstr(l6, "steps: ");
        last = last ? last + 7 : "";
        const int named = strstr(l1, "guard-child: refused after") && strstr(l1, "automatic archive")
                          && strstr(l1, "past 1048576") && strstr(l1, "It is stopped");
        const int stopped = strstr(l2, "its schedules stopped") != NULL;
        const int within = strstr(l2, "snapshots, within the limit") != NULL;
        const int unchanged = strstr(l2, "the limit, its size unchanged;") != NULL;
        const int grown = strstr(l2, "the limit, grown;") != NULL;
        const int names_size = strstr(l9, "at that check: yes") != NULL;
        const int clear = strstr(l10, "in the first snapshot alone: yes") != NULL;
        const int bounded = strstr(l5, "every other within its bound: yes") != NULL;
        const char *at = strstr(l3, "refusal ");
        const char *un = strstr(l4, "steps: ");
        const int same_run = at && un && !strcmp(at + 8, un + 7);
        const char *rl = strstr(l7, "save: ");
        const int replayed = past || (rl && !strcmp(rl + 6, last));
        for (int i = 1; i <= 5; i++){
            char key[48];
            snprintf(key, sizeof key, "guard-child: on %d ", i);
            want[i][0] = '\0';
            const char *w = strstr(buf, key);
            if (w) sscanf(w + strlen(key), "%127s", want[i]);
        }
        /* the archive, intact: every snapshot by every path; the last is the
         * run's state at its save, and resumes as the run - stepped in a
         * child, whose engine is reserved as the run's was (this process's
         * holds NBODY + 1 bodies, and the adds take a run past it) */
        int n_snap = 0, loads = 0, resumes = 0, is_last = 0;
        {
            n_snap = (int)gc_snapshots(P);
            for (int s = 0; s < n_snap; s++)
                for (int pth = 0; pth < 3; pth++){
                    enum cft_archive_status st;
                    struct reb_simulation *b = al_load_at(P, s, pth, -1, &st);
                    loads += b && (int)st >= 0;
                    if (b) reb_simulation_free(b);
                }
            static const char *out2 = "gate_real_guard_resume.txt";
            char rbuf[4096], ra[256];
            remove(out2);
            sw_child("--guard-resume", P, acc, out2);
            sw_read(out2, rbuf, sizeof rbuf);
            sw_line(rbuf, "guard-resume: at the load ", ra, sizeof ra);
            const char *al = strstr(ra, "load ");
            is_last = al && !strcmp(al + 5, last);
            for (int i = 1; i <= 5; i++){
                char key[48], tok[128] = "";
                snprintf(key, sizeof key, "guard-resume: on %d ", i);
                const char *w = strstr(rbuf, key);
                if (w) sscanf(w + strlen(key), "%127s", tok);
                resumes += tok[0] && !strcmp(tok, want[i]);
            }
            remove(out2);
        }
        const int intact = n_snap > 0 && loads == 3 * n_snap && is_last && resumes == 5;
        int good = rc == 0 && named && stopped && intact && names_size && clear && counted;
        if (kind == 2)      good = good && steps == 0 && was_past && unchanged && snaps == snaps_before;
        else if (kind == 4) good = good && steps == 0 && was_past && grown && snaps == snaps_before + 1;
        else                good = good && within && bounded && same_run && replayed
                                   && (kind != 5 || strstr(which, "an add's"));
        char held[240];
        snprintf(held, sizeof held, "the size it names %s the archive's at that check; REBOUND's wall-clock "
                 "fields, held at 0, %s", names_size ? "is" : "is NOT", clear && counted ? "in its first "
                 "snapshot alone" : counted ? "NOT in its first snapshot alone, by the child's word"
                 : "NOT in its first snapshot alone, by the archive's own count");
        if (!past)
            snprintf(got, sizeof got, "%s after %ld steps (the check: %s); %s; the archive %lld snapshots, %s the "
                     "limit, %s; %d of %d loads by %s, %s and %s; the last (after %ld steps) %s the run's state "
                     "there, resumed as the run %d of 5; the run to the refusal is the run with no archive: %s; "
                     "%.300s", named ? "refused by name" : "NOT refused by name", steps, which, held, snaps,
                     within ? "within" : "PAST", stopped ? "stopped" : "NOT stopped", loads, 3 * n_snap,
                     path_name[0], path_name[1], path_name[2], last_step, is_last && replayed ? "is" : "is NOT",
                     resumes, same_run ? "yes" : "NO", l5 + 13);
        else
            snprintf(got, sizeof got, "%s after %ld steps; %s; the archive %s the limit, %lld snapshots before "
                     "and %lld after (%s), %s; %d of %d loads by %s, %s and %s; the last %s the state refused, "
                     "resumed as it %d of 5", named ? "refused by name" : "NOT refused by name", steps, held,
                     was_past ? "past" : "NOT past", snaps_before, snaps, kind == 2 ? (unchanged ? "its size "
                     "unchanged, as it must be" : "its size CHANGED") : grown ? "one snapshot more: REBOUND's "
                     "first save, due before the first step, which the guard cannot stop" : "NOT grown",
                     stopped ? "stopped" : "NOT stopped", loads, 3 * n_snap, path_name[0], path_name[1],
                     path_name[2], is_last ? "is" : "is NOT", resumes);
        printf("  %-6s %s  item 30, accurate = %d, %s, the limit 1 MiB (the test hook, in a child): %s\n", fname,
               good ? "ok  " : "FAIL", acc, kind_name[kind], got);
        if (!counted)
            printf("  %-6s FAIL  item 30, that case's archive carries wall time, by its own count: %lld bytes of "
                   "REBOUND's wall-clock entries in it, not %lld%s; the child said: %.200s\n", fname, wall,
                   wall_want, wall < 0 ? " (the walk FAILED)" : "", l10[0] ? l10 + 13 : "(nothing)");
        else if (!clear)
            printf("  %-6s FAIL  item 30, that case's archive carries wall time: %.300s\n", fname, l10[0] ? l10 + 13
                   : "(the child did not say)");
        ok = good && ok;
    }
    remove(P);
    remove(out);
    /* The countdown is its simulation's: once freed, no bound is in force.
     * The guard knows a simulation by its state's address, and the next
     * state can be allocated there (MEASURED before the fix, at fp256: a
     * resumed run and a new simulation on the same archive inherited a
     * countdown, skipped their first check, and were not refused). */
    {
        static const char *PF = "gate_real_guard_free.bin";
        remove(PF);
        struct reb_simulation *a = build(format, 0.01);
        reb_simulation_save_to_file_interval(a, PF, 0.01);
        reb_simulation_steps(a, 2);
        const long long before = cft_ias15_archive_guard_bound();
        reb_simulation_free(a);
        const long long after = cft_ias15_archive_guard_bound();
        remove(PF);
        const int good = before >= 0 && after == -1;
        printf("  %-6s %s  item 30, the countdown is its simulation's: the bound in force %lld while it runs "
               "with an automatic archive, %lld once it is freed\n", fname, good ? "ok  " : "FAIL", before, after);
        ok = good && ok;
    }
#ifdef _WIN32
    /* At the real limit, on sparse files. Lines 1 to 3: REBOUND's heartbeat
     * held off by putting the next save in the future, so that only the
     * guard reads the file. Line 4: the next save due at once, as a new
     * schedule puts it - REBOUND's own first save, before the first step. */
    if (sizeof(long) < 8){
        static const char *P0 = "gate_real_guard0.bin", *F = "gate_real_guard_big.bin";
        static const long long size_of[4] = { 2147483647LL - 10000, 2147483647LL - (64LL << 20),
                                              2147483647LL + 100000, 2147483647LL + 100000 };
        {
            struct reb_simulation *w = build(format, 0.01);
            reb_simulation_steps(w, 2);
            remove(P0);
            reb_simulation_save_to_file(w, P0);
            reb_simulation_free(w);
        }
        for (int i = 0; i < 4; i++){
            const long long size = size_of[i];
            if (!big_make(P0, F, size)){
                printf("  %-6s FAIL  item 30, a sparse file of %lld bytes could not be made\n", fname, size);
                ok = 0;
                continue;
            }
            struct reb_simulation *r = build(format, 0.01);
            r->save_messages = 1;
            reb_simulation_save_to_file_interval(r, F, 0.01);
            if (i < 3) r->simulationarchive_next = r->t + 1000.0;
            reb_simulation_steps(r, 1);
            const int refused = r->status == REB_STATUS_GENERIC_ERROR;
            const char *e = last_error(r);
            const int named = refused && e && strstr(e, "past 2147483647");
            const long long after = gate_file_size(F), snaps = gc_snapshots(F);
            int good;
            char what[400];
            if (i == 3){
                /* what the user is told: nothing - no refusal, and nothing
                 * of REBOUND's, whose "already exists" warning needs its
                 * stat() to succeed (simulationarchive.c:633) */
                int said = 0;
                for (size_t m = 0; r->messages && m < reb_messages_max_N; m++) said += r->messages[m] != NULL;
                good = !refused && after > 0 && after < (64LL << 20) && snaps == 2 && said == 0;
                /* no size: its second snapshot's counts REBOUND's
                 * wall-clock entries (item 37) */
                snprintf(what, sizeof what, "with a new schedule, REBOUND's first save, before the first step, "
                         "REPLACED it (its stat() fails past 2^31 - 1): %s 64 MiB and %lld snapshots after; "
                         "the guard, reading that, %s - it cannot tell - and %d message%s in REBOUND's store "
                         "(the upstream report, issue 1)", after > 0 && after < (64LL << 20) ? "under" : "NOT under",
                         snaps, refused ? "REFUSED" : "did not refuse", said, said == 1 ? "" : "s");
            }else{
                good = (i == 1 ? !refused : named) && after == size;
                snprintf(what, sizeof what, "%s; the file %lld bytes after%s%.170s",
                         refused ? "refused at the first step" : "the step taken", after, e && refused ? ": " : "",
                         e && refused ? e : "");
            }
            printf("  %-6s %s  item 30, at the real limit: an automatic archive of %lld bytes (sparse), %s "
                   "2^31 - 1 by %lld: %s\n", fname, good ? "ok  " : "FAIL", size, i < 2 ? "short of" : "past",
                   i < 2 ? 2147483647LL - size : size - 2147483647LL, what);
            ok = good && ok;
            reb_simulation_free(r);
            remove(F);
        }
        remove(P0);
        return ok;
    }
#endif
    printf("  %-6s n/a   item 30, at the real limit: does not apply here - a long is %u bytes, and REBOUND's "
           "archive code addresses a file past 2 GiB\n", fname, (unsigned)sizeof(long));
    return ok;
}

/* VR7's A, B and C (round 6, R7), each by a planted copy of a real archive. */
static int planted_fields_case(int format, const char *fname){
    static const char *P0 = "gate_real_plant0.bin", *P = "gate_real_plant1.bin";
    const char *pre = "integrator." CFT_IAS15_INTEGRATOR_NAME ".";
    char field[128];
    int ok = 1;

    /* --- A: the high-water arrays and no mark ------------------------- */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        const size_t n0 = r->N;
        reb_simulation_remove_particle(r, 1);
        reb_simulation_steps(r, 2);
        struct cft_ias15_state *s = cft_ias15_get_state(r);
        const int live = s && CFT_IAS15_HAS_MARK(s) && s->alias[0][0];
        const size_t n1 = r->N, mark = s ? s->hiwater_n_elem / 3 : 0;
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        snprintf(field, sizeof field, "%scft_hiwater_n_elem", pre);
        const int planted = live && n1 == n0 - 1 && plant_field(P0, P, field, NULL, -1);
        printf("  %-6s %s  A: a removal at accurate = 0, %zu particles became %zu with the mark at %zu "
               "and its arrays saved, then cft_hiwater_n_elem taken out of the copy\n",
               fname, planted ? "..  " : "FAIL", n0, n1, mark);
        ok = planted && three_paths_refuse(fname, "A, the high-water arrays and no mark", P, format,
                                           "no high-water mark") && ok;
    }
    /* --- B: an identity of length 0 ---------------------------------- */
    {
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        snprintf(field, sizeof field, "%scft_identity", pre);
        const int planted = plant_field(P0, P, field, "", 0);
        printf("  %-6s %s  B: cft_identity of 0 bytes in a copy of a 3-step archive\n", fname,
               planted ? "..  " : "FAIL");
        ok = planted && three_paths_refuse(fname, "B, a cft_identity of 0 bytes", P, format,
                                           "present and empty") && ok;
    }
    /* --- C: an 8-byte cft_archive_version, and a 16-byte cft_epsilon -- */
    {
        static const unsigned char v8[8] = { 1, 0, 0, 0, 1, 0, 0, 0 };
        static const unsigned char a16[16] = { 0 };
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 3);
        remove(P0);
        reb_simulation_save_to_file(r, P0);
        reb_simulation_free(r);
        snprintf(field, sizeof field, "%scft_archive_version", pre);
        int planted = plant_field(P0, P, field, v8, 8);
        enum cft_archive_status st;
        struct reb_simulation *b = cft_archive_load(P, 0, format, NULL, &st);
        int good = planted && !b && st == CFT_ARCHIVE_BAD;
        printf("  %-6s %s  C: cft_archive_version of 8 bytes, 01000000 01000000: cft_archive_load "
               "refuses it from the field table, before REBOUND reads it: %s\n", fname,
               good ? "ok  " : "FAIL", cft_archive_status_str(st));
        ok = good && ok;
        if (b) reb_simulation_free(b);
        /* REBOUND's own load copies the 8 bytes over the version and the
         * pad after it, which the one check holds to 0 (round 6, R7, item
         * 33; VR7's fifth look: until item 33 this resumed, nothing reading
         * that word): refused at the first step, by name, the clock still. */
        {
            int status = 0, n_err = 0;
            const char *err = NULL, *warn = NULL;
            double t0 = 0, t1 = 0;
            char keep[600];
            const int stepped = reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep);
            const int refused = stepped && status == REB_STATUS_GENERIC_ERROR && t0 == t1;
            ok = sentence_ok(fname, "C: the same file through REBOUND's own load and a step, refused (item 33)",
                             refused ? err : NULL, "cft_archive_version is longer than its 4 bytes") && ok;
        }
        /* Item 33: each other 4-byte scalar of ours 8 bytes in the file -
         * its value, then 1 - through REBOUND's own load, resumes as the
         * unplanted archive does, 5 steps on: the 4 bytes after
         * cft_adaptive_mode, cft_format, cft_max_iter and cft_arith_fma
         * are the next of them, which their own fields, later in the file,
         * write again; after cft_accurate and cft_provenance, padding. So
         * none needs its word held (src/cft_ias15_fields.c says each). */
        {
            struct reb_simulation *w = build(format, 0.01);
            reb_simulation_steps(w, 3);
            const struct cft_ias15_state *ws = cft_ias15_get_state(w);
            const char *const f4[6] = { "cft_adaptive_mode", "cft_format", "cft_max_iter", "cft_arith_fma",
                                        "cft_accurate", "cft_provenance" };
            const int v4[6] = { ws->adaptive_mode, ws->format, ws->max_iter, ws->arith_fma, ws->accurate,
                                ws->provenance };
            reb_simulation_free(w);
            for (int i = 0; i < 6; i++){
                unsigned char v8b[8] = { 0, 0, 0, 0, 1, 0, 0, 0 };
                memcpy(v8b, &v4[i], 4);
                snprintf(field, sizeof field, "%s%s", pre, f4[i]);
                const int pl = plant_field(P0, P, field, v8b, 8);
                int same4 = 0;
                struct reb_simulation *p = pl ? reb_simulation_create_from_file((char*)P, 0) : NULL;
                if (p){
                    reb_simulation_steps(p, 5);
                    size_t lp = 0, lq = 0;
                    unsigned char *sp = snap(p, &lp);
                    const uint64_t dp = wide_digest(p);
                    const int pst = (int)p->status;
                    reb_simulation_free(p);          /* one simulation steps at a time */
                    struct reb_simulation *q = reb_simulation_create_from_file((char*)P0, 0);
                    if (q){
                        reb_simulation_steps(q, 5);
                        unsigned char *sq = snap(q, &lq);
                        same4 = pst != REB_STATUS_GENERIC_ERROR && lp == lq && !memcmp(sp, sq, lp)
                                && dp == wide_digest(q);
                        free(sq);
                        reb_simulation_free(q);
                    }
                    free(sp);
                }
                printf("  %-6s %s  item 33, %s of 8 bytes (%d, then 1) through REBOUND's own load: resumes as "
                       "the unplanted archive does, 5 steps on - the 4 bytes after it %s: %s\n", fname,
                       pl && same4 ? "ok  " : "FAIL", f4[i], v4[i], i < 4 ? "are the next field's, written again"
                       : "are padding", !pl ? "NOT planted" : same4 ? "identical, particles and wide state"
                       : "DIFFERS or refused");
                ok = pl && same4 && ok;
            }
            /* and that the comparison sees a spill that stays: cft_max_iter
             * of 8 bytes (its value, then 1) in a copy without cft_arith_fma,
             * so that nothing writes arith_fma again - it reads 1, the FMA
             * form, and the run must differ */
            {
                static const char *P2 = "gate_real_planted2.bin";
                unsigned char v8b[8] = { 0, 0, 0, 0, 1, 0, 0, 0 };
                memcpy(v8b, &v4[2], 4);
                char f2[200];
                snprintf(field, sizeof field, "%scft_arith_fma", pre);
                snprintf(f2, sizeof f2, "%scft_max_iter", pre);
                remove(P2);
                const int pl = plant_field(P0, P2, field, NULL, -1) && plant_field(P2, P, f2, v8b, 8);
                int differs = 0, fma = -1, refused = 0;
                struct reb_simulation *p = pl ? reb_simulation_create_from_file((char*)P, 0) : NULL;
                if (p){
                    const struct cft_ias15_state *ps = cft_ias15_get_state(p);
                    fma = ps ? ps->arith_fma : -1;
                    reb_simulation_steps(p, 5);
                    refused = p->status == REB_STATUS_GENERIC_ERROR;
                    size_t lp = 0, lq = 0;
                    unsigned char *sp = snap(p, &lp);
                    const uint64_t dp = wide_digest(p);
                    reb_simulation_free(p);
                    struct reb_simulation *q = reb_simulation_create_from_file((char*)P0, 0);
                    if (q){
                        reb_simulation_steps(q, 5);
                        unsigned char *sq = snap(q, &lq);
                        differs = lp != lq || memcmp(sp, sq, lp) || dp != wide_digest(q);
                        free(sq);
                        reb_simulation_free(q);
                    }
                    free(sp);
                }
                remove(P2);
                printf("  %-6s %s  item 33, the comparison's own check: cft_max_iter of 8 bytes in a copy "
                       "without cft_arith_fma, whose member then reads %d, through REBOUND's own load: the run "
                       "%s, 5 steps on\n", fname, pl && fma == 1 && differs ? "ok  " : "FAIL", fma,
                       !pl ? "was NOT planted" : refused ? "is refused, so differs" : differs ?
                       "differs from the unplanted archive's" : "is the SAME as the unplanted archive's");
                ok = pl && fma == 1 && differs && ok;
            }
        }
        /* A setting's longer field, read by REBOUND's own reader, writes
         * past it before any of this library's code runs - cft_accurate's
         * next member is the x pointer - and that reader is upstream's.
         * cft_archive_load's probe refuses any scalar of this list at a
         * size other than its type's, from the field table, first. Held
         * here with cft_epsilon, whose overflow lands on min_dt, which its
         * own field then rewrites: without the probe's check this file
         * would load, so the case can fail. */
        snprintf(field, sizeof field, "%scft_epsilon", pre);
        planted = plant_field(P0, P, field, a16, 16);
        b = cft_archive_load(P, 0, format, NULL, &st);
        good = planted && !b && st == CFT_ARCHIVE_BAD;
        printf("  %-6s %s  C: cft_epsilon of 16 bytes: cft_archive_load refuses it from the field "
               "table, before REBOUND reads it: %s\n", fname, good ? "ok  " : "FAIL",
               cft_archive_status_str(st));
        ok = good && ok;
        if (b) reb_simulation_free(b);
    }
    remove(P0);
    remove(P);
    return ok;
}

static int refusals_case(int format, const char *fname){
    static const char *P = "gate_real_planted.bin";
    const int wide = format != CFT_FP64;
    int ok = 1, status, n_err;
    const char *err, *warn;
    double t0, t1;
    char keep[600];
    enum cft_archive_status st;
    struct reb_simulation *b;

    /* --- an unbound save from before 1.0 ----------------------------- */
    if (!write_planted(format, P, PLANT_UNBOUND)){ printf("  %-6s FAIL  could not write\n", fname); return 0; }
    {
        struct cft_archive_info info;
        cft_archive_probe(P, 0, &info);
        printf("  %-6s ..    a save through the list a build before 1.0 registered: %d blobs of %llu "
               "bytes, %llu elements at %zu bytes needing %llu\n", fname, info.n_blobs_seen,
               (unsigned long long)info.blob_bytes, (unsigned long long)info.n_elem,
               cft_format_size((cft_format)format),
               (unsigned long long)(info.n_elem * cft_format_size((cft_format)format)));
    }
    b = cft_archive_load(P, 0, format, NULL, &st);
    if (wide){
        int good = !b && st == CFT_ARCHIVE_COUNT_MISMATCH;
        printf("  %-6s %s  cft_archive_load of it: %s\n", fname, good ? "ok  " : "FAIL",
               cft_archive_status_str(st));
        ok = good && ok;
    }else{
        int good = b && st == CFT_ARCHIVE_EXACT;
        printf("  %-6s %s  cft_archive_load of it at binary64, where it is the bound save: %s\n",
               fname, good ? "ok  " : "FAIL", cft_archive_status_str(st));
        ok = good && ok;
    }
    if (b) reb_simulation_free(b);
    if (!reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
        printf("  %-6s FAIL  REBOUND's own load of it returned no simulation\n", fname); ok = 0;
    }else if (wide){
        int good = status == REB_STATUS_GENERIC_ERROR && n_err == 1 && t0 == t1;
        printf("  %-6s %s  REBOUND's own load of it, then a step: status %d, %d error(s), t %s\n",
               fname, good ? "ok  " : "FAIL", status, n_err, t0 == t1 ? "unmoved" : "MOVED");
        ok = sentence_ok(fname, "refused by name", err,
                         "without cft_archive_bind() before 1.0") && good && ok;
    }else{
        int good = status != REB_STATUS_GENERIC_ERROR && t1 > t0;
        printf("  %-6s %s  REBOUND's own load of it at binary64, then a step: status %d\n",
               fname, good ? "ok  " : "FAIL", status);
        ok = good && ok;
    }
    if (wide){
        struct reb_simulation *r = reb_simulation_create_from_file((char*)P, 0);
        struct cft_archive_info info;
        enum cft_archive_status fs = CFT_ARCHIVE_BAD;
        if (r && !cft_archive_probe(P, 0, &info)) fs = cft_archive_finish_load(r, &info, format, NULL);
        int good = fs == CFT_ARCHIVE_COUNT_MISMATCH;
        printf("  %-6s %s  REBOUND's own load, then cft_archive_finish_load: %s\n",
               fname, good ? "ok  " : "FAIL", cft_archive_status_str(fs));
        ok = good && ok;
        if (r) reb_simulation_free(r);
    }

    /* --- cft_archive_version 2 --------------------------------------- */
    if (!write_planted(format, P, PLANT_VERSION)){ printf("  %-6s FAIL  could not write\n", fname); return 0; }
    b = cft_archive_load(P, 0, format, NULL, &st);
    {
        int good = !b && st == CFT_ARCHIVE_UNKNOWN_VERSION;
        printf("  %-6s %s  cft_archive_version 2, cft_archive_load: %s\n", fname,
               good ? "ok  " : "FAIL", cft_archive_status_str(st));
        ok = good && ok;
        if (b) reb_simulation_free(b);
    }
    if (reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
        int good = status == REB_STATUS_GENERIC_ERROR && t0 == t1;
        ok = sentence_ok(fname, "cft_archive_version 2, REBOUND's own load and a step, refused",
                         err, "archive format 2") && good && ok;
    }else ok = 0;

    /* --- a libcft ABI other than this build's -------------------------- */
    if (!write_planted(format, P, PLANT_ABI)){ printf("  %-6s FAIL  could not write\n", fname); return 0; }
    b = cft_archive_load(P, 0, format, NULL, &st);
    {
        struct cft_ias15_state *s = b ? cft_ias15_get_state(b) : NULL;
        char now[32];
        int fresh = s && !cft_ias15_abi_differs(s, now, sizeof now);
        if (b) b->save_messages = 0;
        int good = b && st == CFT_ARCHIVE_EXACT && fresh;
        printf("  %-6s %s  cft_abi 0.17, cft_archive_load: %s, and the state's cft_abi is %s\n",
               fname, good ? "ok  " : "FAIL", cft_archive_status_str(st),
               fresh ? "this build's" : "STILL THE ARCHIVE'S");
        ok = good && ok;
        if (b) reb_simulation_free(b);
    }
    if (reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
        int good = status != REB_STATUS_GENERIC_ERROR && t1 > t0 && !err;
        printf("  %-6s %s  cft_abi 0.17, REBOUND's own load and a step: status %d, the step %s\n",
               fname, good ? "ok  " : "FAIL", status, t1 > t0 ? "taken" : "NOT TAKEN");
        ok = sentence_ok(fname, "said once, as a warning", warn, "libcft ABI 0.17") && good && ok;
    }else ok = 0;

    /* --- a constants digest one bit off ------------------------------- */
    if (!write_planted(format, P, PLANT_DIGEST)){ printf("  %-6s FAIL  could not write\n", fname); return 0; }
    b = cft_archive_load(P, 0, format, NULL, &st);
    {
        int loaded = b && st == CFT_ARCHIVE_EXACT;
        status = -1; t0 = t1 = 0;
        if (b){
            b->save_messages = 1;
            t0 = b->t;
            reb_simulation_steps(b, 1);
            t1 = b->t;
            status = (int)b->status;
            const char *e = first_error(b, &n_err);
            snprintf(keep, sizeof keep, "%s", e ? e : "");
            reb_simulation_free(b);
        }
        int good = loaded && status == REB_STATUS_GENERIC_ERROR && t0 == t1;
        printf("  %-6s %s  constants digest one bit off, cft_archive_load: %s, then the first step: status %d\n",
               fname, good ? "ok  " : "FAIL", cft_archive_status_str(st), status);
        ok = sentence_ok(fname, "refused by name", keep[0] ? keep : NULL, "Gauss-Radau constants")
             && good && ok;
    }
    if (reb_load_step(P, &status, &err, &n_err, &warn, &t0, &t1, keep, sizeof keep)){
        int good = status == REB_STATUS_GENERIC_ERROR && t0 == t1;
        ok = sentence_ok(fname, "constants digest one bit off, REBOUND's own load and a step, refused",
                         err, "Gauss-Radau constants") && good && ok;
    }else ok = 0;

    /* --- the probe's identity, at the cap and one past it ------------- */
    for (int extra = 0; extra < 2; extra++){
        static char id[CFT_ARCHIVE_IDENTITY_MAX + 2];
        const size_t chars = CFT_ARCHIVE_IDENTITY_MAX - 1 + (size_t)extra;
        struct reb_simulation *r = build(format, 0.01);
        reb_simulation_steps(r, 1);
        struct cft_ias15_state *s = cft_ias15_get_state(r);
        memset(id, 'i', chars); id[chars] = '\0';
        s->identity = id;
        s->identity_bytes = chars + 1;
        remove(P);
        reb_simulation_save_to_file(r, P);
        reb_simulation_free(r);
        struct cft_archive_info info;
        int prc = cft_archive_probe(P, 0, &info);
        int good = !prc && info.identity_bytes == chars + 1 && info.identity_cut == extra
                && strlen(info.identity) == (extra ? CFT_ARCHIVE_IDENTITY_MAX - 1 : chars);
        printf("  %-6s %s  an identity of %zu characters (%zu bytes with its terminator, the cap is %d): "
               "the probe says %s, %zu characters\n", fname, good ? "ok  " : "FAIL", chars, chars + 1,
               CFT_ARCHIVE_IDENTITY_MAX, info.identity_cut ? "cut" : "whole", strlen(info.identity));
        ok = good && ok;
    }
    remove(P);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 2, in one process                                          */
/* ------------------------------------------------------------------ */
static int one_format_regrow(int format, const char *fname, double dt){
    int ok = 1;

    /* ---- the reference: the whole sequence in one go ---- */
    struct reb_simulation *ref = build(format, dt);
    if (shrink_phase1(ref) || shrink_phase2(ref)){
        printf("  %-6s FAIL  the straight sequence would not run\n", fname);
        reb_simulation_free(ref); return 0;
    }
    size_t nref; unsigned char *sref = snap(ref, &nref);
    double tref = ref->t;
    uint64_t dref = wide_digest(ref);
    unsigned char tbref[N_TIME * 32];
    size_t tw = time_bytes(tbref);
    reb_simulation_free(ref);

    /* ---- run to the checkpoint and save ---- */
    struct reb_simulation *a = build(format, dt);
    if (shrink_phase1(a)){
        printf("  %-6s FAIL  the checkpoint run would not reach the save\n", fname);
        free(sref); reb_simulation_free(a); return 0;
    }
    if (cft_archive_bind(a)){ printf("  %-6s FAIL  cft_archive_bind\n", fname);
                              free(sref); reb_simulation_free(a); return 0; }
    remove(ARCHIVE);
    reb_simulation_save_to_file(a, ARCHIVE);
    double tsaved = a->t;
    size_t nsaved = a->N;
    reb_simulation_free(a);

    struct cft_archive_info info;
    memset(&info, 0, sizeof info);
    if (cft_archive_probe(ARCHIVE, 0, &info)){
        printf("  %-6s FAIL  probe\n", fname); free(sref); return 0;
    }
    unsigned long long mark = cft_archive_hiwater_N(&info);
    printf("  %-6s archive: %zu live particles (n_elem %llu), mark %llu, alias=%d/%d "
           "blobs of %llu elements (cft_hiwater_n_elem=%llu)\n",
           fname, nsaved, (unsigned long long)info.n_elem, mark,
           info.n_alias_blobs_seen, CFT_N_ALIAS_BLOBS,
           (unsigned long long)(info.alias_blob_bytes /
               (info.format > 0 ? cft_format_size((cft_format)info.format) : 1)),
           (unsigned long long)info.hiwater_n_elem);

    /* This sequence is only a test of anything if the file actually
     * records a mark ABOVE the live count. If it does not, the resumed
     * run would take r->N for its mark and be right by accident. */
    if (mark != (unsigned long long)NBODY || info.n_alias_blobs_seen != CFT_N_ALIAS_BLOBS){
        printf("  %-6s FAIL  the archive records a high-water mark of %llu and %d of %d "
               "coefficient blobs; without both this sequence proves nothing\n",
               fname, mark, info.n_alias_blobs_seen, CFT_N_ALIAS_BLOBS);
        ok = 0;
    }

    /* Make sure the load has to get the tail from the FILE. */
    scrub_shadow(format, dt);

    /* ---- resume, step, and grow back under the mark ---- */
    enum cft_archive_status st;
    struct reb_simulation *b = cft_archive_load(ARCHIVE, 0, format, NULL, &st);
    if (!b){
        printf("  %-6s FAIL  load: %s\n", fname, cft_archive_status_str(st));
        free(sref); return 0;
    }
    printf("  %-6s load: %s, t=%.17g (saved %.17g), %zu particles\n",
           fname, cft_archive_status_str(st), b->t, tsaved, b->N);
    if (shrink_phase2(b)){
        printf("  %-6s FAIL  the resumed sequence would not run\n", fname);
        free(sref); reb_simulation_free(b); return 0;
    }
    size_t nb; unsigned char *sb = snap(b, &nb);
    uint64_t db = wide_digest(b);
    unsigned char tbres[N_TIME * 32];
    time_bytes(tbres);

    if (db != dref){
        printf("  %-6s FAIL  the WIDE state differs across the regrown checkpoint: "
               "%016llx straight, %016llx restarted\n",
               fname, (unsigned long long)dref, (unsigned long long)db);
        ok = 0;
    }
    /* Held to the same bytes, though here it is a consistency check and
     * not a sensitive one: the add after the load invalidates the view,
     * and the next step rebuilds the clock from r->t in BOTH runs
     * (src/reb_integrator_cft.c, the step's "has it changed" guard). */
    if (!tw || memcmp(tbref, tbres, N_TIME * tw) != 0){
        printf("  %-6s FAIL  the engine's clock or steps differ across the regrown checkpoint:\n", fname);
        if (tw) time_diff(fname, tbref, tbres, tw);
        ok = 0;
    }
    if (nb != nref || memcmp(sb, sref, nb) != 0){
        printf("  %-6s FAIL  the regrown restart differs from the straight run\n", fname);
        printf("         t   straight %.17g   restarted %.17g\n", tref, b->t);
        const double *dr = (const double*)sref, *db = (const double*)sb;
        size_t nd = nref / sizeof(double), shown = 0;
        for (size_t i = 0; i < nd && shown < 4; i++){
            if (memcmp(&dr[i], &db[i], sizeof(double)) != 0){
                printf("         value %2lu  straight %.17g   restarted %.17g\n",
                       (unsigned long)i, dr[i], db[i]);
                shown++;
            }
        }
        ok = 0;
    } else if (ok) {
        printf("  %-6s PASS  %lu values and the wide state (%016llx) identical across a "
               "removal, a checkpoint and a regrow under the mark\n",
               fname, (unsigned long)(nref / sizeof(double)), (unsigned long long)dref);
    }

    /* And the corner an APPENDED snapshot opens, which is what a real
     * Simulationarchive is: snapshot 0 here holds three particles with
     * a mark of four, and the snapshot appended now holds four of each.
     * Two things could go wrong and both were live possibilities.
     *
     * The high-water family must still be there. REBOUND stores an
     * append as a DIFF, and binarydata.c writes a header and a name but
     * no DATA for a field that the new snapshot no longer has, so a
     * family that appeared and then vanished would corrupt the append -
     * which is why publish_state keeps publishing it once the mark has
     * been above the live count, even after a regrow levels the two.
     *
     * And the snapshot must LOAD. Its fifty live blobs are twelve
     * elements against snapshot 0's nine, and reading that as a file
     * disagreeing with itself refused every archive appended after a
     * particle was removed. */
    {
        struct cft_archive_info app;
        reb_simulation_save_to_file(b, ARCHIVE);
        memset(&app, 0, sizeof app);
        if (cft_archive_probe(ARCHIVE, -1, &app)){
            printf("  %-6s FAIL  probe of the appended snapshot\n", fname);
            ok = 0;
        }else{
            printf("  %-6s appended snapshot: %lld snapshots, n_elem %llu (base 9), "
                   "has_hiwater=%d cft_hiwater_n_elem=%llu, alias=%d/%d\n",
                   fname, (long long)app.n_snapshots, (unsigned long long)app.n_elem,
                   app.has_hiwater, (unsigned long long)app.hiwater_n_elem,
                   app.n_alias_blobs_seen, CFT_N_ALIAS_BLOBS);
            if (!app.has_hiwater || app.n_alias_blobs_seen != CFT_N_ALIAS_BLOBS){
                printf("  %-6s FAIL  the high-water family left the archive when the "
                       "regrow levelled the mark (%d of %d blobs, cft_hiwater_n_elem "
                       "present=%d); a diff cannot express a field that has gone\n",
                       fname, app.n_alias_blobs_seen, CFT_N_ALIAS_BLOBS, app.has_hiwater);
                ok = 0;
            }
            enum cft_archive_status sa;
            struct reb_simulation *d = cft_archive_load(ARCHIVE, -1, format, NULL, &sa);
            if (!d || sa != CFT_ARCHIVE_EXACT){
                printf("  %-6s FAIL  the appended snapshot would not load: %s\n",
                       fname, cft_archive_status_str(sa));
                ok = 0;
            }else{
                struct cft_ias15_state *ds = (struct cft_ias15_state*)d->integrator.state;
                unsigned long long dm = cft_archive_hiwater_N(&app);
                printf("  %-6s the appended snapshot loads: %s, %zu particles, mark %llu\n",
                       fname, cft_archive_status_str(sa), d->N, dm);
                if (!ds || ds->n_elem != 3 * d->N || dm != (unsigned long long)NBODY){
                    printf("  %-6s FAIL  it came back with n_elem %zu for %zu particles "
                           "and a mark of %llu\n", fname, ds ? ds->n_elem : 0, d->N, dm);
                    ok = 0;
                }
            }
            if (d) reb_simulation_free(d);
        }
    }

    free(sb); free(sref);
    reb_simulation_free(b);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Sequence 3: iterations_max_exceeded and REBOUND's warning           */
/* ------------------------------------------------------------------ */
/* How many stored messages carry REBOUND's non-convergence sentence.
 * r->messages[i][0] is a type byte, so the text starts at + 1. */
static int count_warnings(struct reb_simulation *r){
    int n = 0;
    if (!r->messages) return 0;
    for (size_t i = 0; i < reb_messages_max_N; i++){
        const char *m = r->messages[i];
        if (!m) break;
        if (strstr(m + 1, "predictor corrector loops in IAS15 did not converge")) n++;
    }
    return n;
}

static int one_format_maxiter(int format, const char *fname, double dt){
    int ok = 1;

    /* max_iter = 1 reaches the cap on every step, so the counter is
     * arithmetic rather than luck and the warning's threshold of ten is
     * crossed inside steps_a. The trajectory is a truncated corrector's
     * and this sequence does not compare it to anything. */
    struct reb_simulation *a = build_cfg(format, dt, 1, 0.0);
    a->save_messages = 1;              /* collect rather than print */
    reb_simulation_steps(a, steps_a);
    struct cft_ias15_state *as = (struct cft_ias15_state*)a->integrator.state;
    unsigned long long counted = as ? as->iterations_max_exceeded : 0;
    int warned = count_warnings(a);
    printf("  %-6s max_iter=1: %ld steps counted %llu non-convergences, %d warning(s)\n",
           fname, steps_a, counted, warned);
    if (counted < 10){
        printf("  %-6s FAIL  the cap was reached %llu times in %ld steps; this sequence "
               "needs it above ten or the warning's threshold is never crossed\n",
               fname, counted, steps_a);
        ok = 0;
    }
    if (warned != 1){
        printf("  %-6s FAIL  REBOUND warns exactly once, on the increment that reaches "
               "ten; this run warned %d times\n", fname, warned);
        ok = 0;
    }

    if (cft_archive_bind(a)){ printf("  %-6s FAIL  cft_archive_bind\n", fname);
                              reb_simulation_free(a); return 0; }
    remove(ARCHIVE);
    reb_simulation_save_to_file(a, ARCHIVE);
    reb_simulation_free(a);

    struct cft_archive_info info;
    memset(&info, 0, sizeof info);
    if (cft_archive_probe(ARCHIVE, 0, &info)){
        printf("  %-6s FAIL  probe\n", fname); return 0;
    }
    if (info.iterations_max_exceeded != counted){
        printf("  %-6s FAIL  the state counted %llu and the archive says %llu\n",
               fname, counted, (unsigned long long)info.iterations_max_exceeded);
        ok = 0;
    }

    enum cft_archive_status st;
    struct reb_simulation *b = cft_archive_load(ARCHIVE, 0, format, NULL, &st);
    if (!b){
        printf("  %-6s FAIL  load: %s\n", fname, cft_archive_status_str(st));
        return 0;
    }
    b->save_messages = 1;
    struct cft_ias15_state *bs = (struct cft_ias15_state*)b->integrator.state;
    if (!bs || bs->iterations_max_exceeded != counted){
        printf("  %-6s FAIL  the count did not survive the checkpoint: %llu, wanted %llu\n",
               fname, (unsigned long long)(bs ? bs->iterations_max_exceeded : 0), (unsigned long long)counted);
        ok = 0;
    }
    reb_simulation_steps(b, 10);
    unsigned long long after = bs ? bs->iterations_max_exceeded : 0;
    int warned_again = count_warnings(b);
    printf("  %-6s after a checkpoint and 10 more steps: %llu (was %llu), %d new warning(s)\n",
           fname, after, counted, warned_again);
    if (after <= counted){
        printf("  %-6s FAIL  the counter did not advance after the restart; it is the "
               "SIMULATION's and monotonic, not the process's\n", fname);
        ok = 0;
    }
    /* REBOUND fires on the increment that EQUALS ten, so a run resumed
     * above ten never fires again. */
    if (warned_again != 0){
        printf("  %-6s FAIL  the warning fired %d more time(s) after a restart already "
               "above the threshold\n", fname, warned_again);
        ok = 0;
    }
    if (ok) printf("  %-6s PASS  the count is the simulation's, survives a checkpoint, "
                   "and the warning fires once\n", fname);
    reb_simulation_free(b);
    return ok;
}

int main(int argc, char **argv){
    int fmts[3] = { CFT_FP64, CFT_FP128, CFT_FP256 };
    const char *names[3] = { "fp64", "fp128", "fp256" };
    int only = -1;
    int phase = 0;                  /* 0 self-contained, 1 straight, 2 save, 3 resume */
    int regrow = 0;                 /* --regrow: sequence 2 rather than sequence 1 */
    int maxiter = 0;                /* --maxiter: sequence 3 only */
    const char *path = NULL;
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--fp64"))  only = 0;
        if (!strcmp(argv[i], "--fp128")) only = 1;
        if (!strcmp(argv[i], "--fp256")) only = 2;
        if (!strcmp(argv[i], "--straight")) phase = 1;
        if (!strcmp(argv[i], "--regrow"))   regrow = 1;
        if (!strcmp(argv[i], "--maxiter"))  maxiter = 1;
        if (!strcmp(argv[i], "--save")   && i + 1 < argc){ phase = 2; path = argv[++i]; }
        if (!strcmp(argv[i], "--resume") && i + 1 < argc){ phase = 3; path = argv[++i]; }
        if (!strcmp(argv[i], "--steps-a") && i + 1 < argc) steps_a = atol(argv[++i]);
        if (!strcmp(argv[i], "--steps-b") && i + 1 < argc) steps_b = atol(argv[++i]);
        if (!strcmp(argv[i], "--steps-m") && i + 1 < argc) steps_m = atol(argv[++i]);
        if (!strcmp(argv[i], "--epsilon") && i + 1 < argc) epsilon_arg = atof(argv[++i]);
        if (!strcmp(argv[i], "--dump-from") && i + 1 < argc) dump_from = atol(argv[++i]);
        if (!strcmp(argv[i], "--save-each") && i + 1 < argc){ phase = 2; save_each = argv[++i]; }
        if (!strcmp(argv[i], "--old-list")) old_fields = 1;
        if (!strcmp(argv[i], "--routes"))   report_routes = 1;
    }
    if (only < 0) only = 0;

    cft_ias15_register(CFT_IAS15_INTEGRATOR_NAME);
    /* A child of sequence 18 (item 26), before anything is reserved, as a
     * user's process: one load, a change and a step, said on stdout. */
    for (int i = 1; i + 2 < argc; i++){
        if (!strcmp(argv[i], "--hook-child")) return hook_child_main(argv[i + 1], atol(argv[i + 2]));
        if (!strcmp(argv[i], "--hook-make"))  return hook_make_main(argv[i + 1], atol(argv[i + 2]));
    }
    /* Sequence 2 resumes a THREE-body archive and then grows back to
     * four, and several of the engine's scratch vectors - the
     * coefficient shadow among them - are sized once at their first
     * use. A resumed process that has not reserved the mark cannot hold
     * it, and is refused by name rather than silently mis-sized. */
    cft_ias15_reserve(NBODY + 1);   /* + 1: item 16's add goes past the mark */

    /* A child of sequence 16 (item 17): one load, said on stdout; and one
     * of sequence 19 (item 25(b)): a file past 2 GiB by two paths. */
    gate_self = argv[0];
    for (int i = 1; i + 2 < argc; i++){
        if (!strcmp(argv[i], "--switch-child") || !strcmp(argv[i], "--switch-rebound"))
            return switch_child_main(argv[i], argv[i + 1], atol(argv[i + 2]));
        if (!strcmp(argv[i], "--big-child")) return big_child_main(argv[i + 1]);
        if (!strcmp(argv[i], "--env-child")) return env_child_main(argv[i + 1], atol(argv[i + 2]));
        if (!strcmp(argv[i], "--guard-child")) return guard_child_main(argv[i + 1], atol(argv[i + 2]));
        if (!strcmp(argv[i], "--guard-resume")) return guard_resume_main(argv[i + 1], atol(argv[i + 2]));
    }

    /* A phase writes only its dump to stdout, so a shell can diff two
     * processes' output directly. Everything else goes to stderr. */
    if (phase == 1) return phase_straight(fmts[only], 0.01, regrow);
    if (phase == 2) return phase_save(fmts[only], 0.01, path, regrow);
    if (phase == 3) return phase_resume(fmts[only], path, regrow);

    printf("gate_real: the registered integrator through a Simulationarchive\n");
    printf("           1. %ld steps, checkpoint, %ld more, against %ld straight\n",
           steps_a, steps_b, steps_a + steps_b);
    printf("           2. %ld steps, a particle removed, %ld, checkpoint, %ld, one added "
           "back under the mark, %ld\n", steps_a, steps_m, steps_m, steps_b);
    printf("           3. max_iter = 1: the corrector's count and REBOUND's warning, "
           "across the same checkpoint\n");
    printf("           4. 1 at epsilon %g: %d steps, checkpoint, %d more, against %d straight\n",
           ADAPT_EPS, ADAPT_STEPS_A, ADAPT_STEPS_B, ADAPT_STEPS_A + ADAPT_STEPS_B);
    printf("           5. REBOUND's fields still win: integrate to a time across a checkpoint, "
           "and r->t edited after one\n");
    printf("           6. at epsilon %g: %d steps, checkpoint, then dt = %g so the first attempt "
           "after the load is rejected; integrate to t + 1, and %d steps; at fp64 also "
           "against REBOUND's own resume\n", ADAPT_EPS, REJ_STEPS_A, REJ_DT, REJ_STEPS_B);
    printf("           7. a registration without the blob, alias or clock family must refuse "
           "a file that has it\n");
    printf("           8. by name: an unbound save from before 1.0 at every load path, "
           "cft_archive_version 2, a cft_abi of 0.17 (a warning), a constants digest one bit "
           "off; and the probe's identity at its cap and one past it\n");
    printf("           9. planted copies (round 6, VR7): the high-water arrays and no mark, a "
           "cft_identity of 0 bytes, an 8-byte cft_archive_version (refused by every path, item 33), "
           "each other 4-byte scalar of 8 bytes (resumed as the run through REBOUND's own load: the "
           "word after it is the next field's or padding, item 33), a 16-byte cft_epsilon\n");
    printf("          10. item 16: a save between a body-count change and the next step - an add, a "
           "removal, a merge caught by REBOUND's own snapshot - at accurate 0 and 1, resumed by "
           "every load path, held to the run through it\n");
    printf("          11. item 6: REBOUND's interval and step snapshots armed before the first step; "
           "every snapshot, 0 included, by every load path, held to the run\n");
    printf("          12. bounds: a count and a mark whose product with the width wraps, refused; "
           "the largest legal count and mark, loaded; one body more, refused\n");
    printf("          13. the mark: 0 in a save before the first step; a file's 2^64-1 read as no mark "
           "by every path; high-water arrays beside no mark refused by every path\n");
    printf("          14. item 19: a save between a body-count change and a step from before 1.0 - "
           "resumed at binary64, refused by name above it, the chain's shape too; 1.0's own resumed "
           "at every format\n");
    printf("          15. a body-count change after a load, before the first step, at accurate 0 and 1: "
           "carried, and a save after it resumed, as the run; a count that disagrees at load refused by name\n");
    printf("          16. item 17: archives appended across reb_simulation_set_integrator(), loaded in a "
           "child: refused by name, no reader dead; one with no switch loads, one cut short loads up to "
           "the cut\n");
    printf("          17. item 24: at accurate 0, a removal and an add that keep the count, a save before "
           "the next step: cft_reread 1, and resumed as the run by every path; the save leaves the run as "
           "it was; the run's own archive, with one appended a step on, resumed as the run at each "
           "snapshot; that save set to accurate 1 before its first step refused by every path, the switch "
           "named (item 32); a cft_reread of 3 refused by name, 8 bytes by this library's paths and by "
           "REBOUND's own "
           "where the pad is not 0, 1 byte named with its length (item 29); a step "
           "first, and it says 0; 0 in every other save, one before the first step included; an archive "
           "from before it, appended to by this build, loaded at each snapshot\n");
    printf("          18. item 26: at accurate 1, a constants digest one bit off, an add or a removal after "
           "the load: nothing said or set at the hook, the state as the load left it, and the first step "
           "refusing as with no change - by every path, and in a child that reserved nothing; a mark past "
           "the engine, likewise\n");
    printf("          19. item 25(b): on Windows, files past 2 GiB (sparse: 2 GiB + 100 bytes and 4 GiB + 100 "
           "bytes) refused by cft_archive_load and by REBOUND's load and the probe, naming the size and the "
           "limit; where a long is 8 bytes, said not to apply. 16 also holds item 25(c): both causes, and "
           "where the whole snapshots end, a copy cut there loaded\n");
    printf("          20. item 28: at accurate 1, a removal and an add after a load that the hook cannot carry "
           "(a misspelt route variable, in a child): the step names the engine, not another simulation; a "
           "save made between says cft_reread 2 (item 32) and is refused by name by every path; carried, it says 0\n");
    printf("          21. item 30: the automatic archive's guard, with its test hook's limit of 1 MiB, in a child: "
           "the step or add whose saves could pass it refused by name, the archive stopped, intact and within "
           "it, every save within the guard's bound, the last snapshot the run's and resumed as it - a save every "
           "step at accurate 0 and 1, in step mode, adds by a heartbeat at accurate 0 and 1 (eight at once near "
           "the limit, refused by the add's own check); an archive already "
           "past, resumed (untouched) and given a new schedule (REBOUND's first save, which the guard cannot "
           "stop); the countdown freed with its simulation; at the real limit on sparse files where a long is "
           "4 bytes, n/a elsewhere. Each child holds REBOUND's wall-clock fields at 0 before every save, so no "
           "snapshot after the first writes them, and no archive's size is printed (item 37)\n");
    printf("           1, 2, 4, 5 and 6 compare the particles, t, the wide digest, and the engine's "
           "wide clock and steps (t, t_hi, t_lo, dt, dt_last) as bytes\n");

    /* One format per process. The engine opens once and sync_config()
     * refuses a format change, so a loop over all three would fail on
     * the second for a reason that is not about archives. The Makefile
     * runs this three times - which is also what a checkpoint is. */
    int ok = 1;
    if (!maxiter){
        char alabel[32];
        snprintf(alabel, sizeof alabel, "%s/adaptive", names[only]);
        ok = one_format(fmts[only], names[only], 0.01, 0.0, steps_a, steps_b) && ok;
        ok = one_format_regrow(fmts[only], names[only], 0.01) && ok;
        ok = one_format(fmts[only], alabel, 0.01, ADAPT_EPS, ADAPT_STEPS_A, ADAPT_STEPS_B) && ok;
        ok = edits_case(fmts[only], alabel, "integrate to 0.3 then to 0.6", 1) && ok;
        ok = edits_case(fmts[only], names[only], "10 steps, r->t += 0.25, 10 more", 0) && ok;
        ok = rejected_case(fmts[only], alabel, 1) && ok;
        ok = rejected_case(fmts[only], alabel, 0) && ok;
        ok = mismatched_all(fmts[only], names[only]) && ok;
        ok = refusals_case(fmts[only], names[only]) && ok;
        ok = planted_fields_case(fmts[only], names[only]) && ok;
        ok = count_change_case(fmts[only], names[only]) && ok;
        ok = snapshot0_case(fmts[only], names[only]) && ok;
        ok = bounds_case(fmts[only], names[only]) && ok;
        ok = mark_case(fmts[only], names[only]) && ok;
        ok = pre10_gap_case(fmts[only], names[only]) && ok;
        ok = after_load_case(fmts[only], names[only]) && ok;
        ok = switch_case(fmts[only], names[only]) && ok;
        ok = reread_case(fmts[only], names[only]) && ok;
        ok = hook_refusal_case(fmts[only], names[only]) && ok;
        ok = big_case(fmts[only], names[only]) && ok;
        ok = env_case(fmts[only], names[only]) && ok;
        ok = guard_case(fmts[only], names[only]) && ok;
    }
    ok = one_format_maxiter(fmts[only], names[only], 0.01) && ok;
    printf("gate_real: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
