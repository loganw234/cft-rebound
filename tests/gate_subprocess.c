/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * THE GATE FOR THE SUBPROCESS API, which did not have one.
 *
 * `libcft_rebound.a` and include/cft_rebound.h are a shipped public
 * entry point: cft_rebound_check() says whether the port can integrate
 * a simulation and cft_rebound_steps() integrates it, by writing the
 * particles out as an exact binary64 problem file, running the
 * standalone `ias15_cft` program on it, and rounding the wide result
 * back into r->particles.
 *
 * Until this file, nothing `make check` runs touched either of them.
 * The only things that did were examples/roundtrip.c and
 * examples/dropin.c, under `make example`. That is how a flag went
 * unforwarded for a month: cft_rebound_check() READ the simulation's
 * adaptive_mode to decide whether to refuse it, and the command builder
 * then dropped it on the floor, so an AARSETH85 simulation was accepted
 * and integrated at PRS23 with nothing saying so. A silent wrong
 * answer, which is the one outcome this repository is built to prevent,
 * on the one path it never tested.
 *
 * Two halves:
 *
 *   1. EQUIVALENCE, per step criterion. One call of N steps from a
 *      fresh state is exactly REBOUND's N steps from a fresh state -
 *      the header's warning about splitting a run is about the SECOND
 *      call, which starts with the b coefficients zeroed. So a single
 *      call must agree with REBOUND's own ias15 BIT FOR BIT, at every
 *      one of the four criteria.
 *
 *      And the control, without which that proves nothing: the four
 *      criteria must DISAGREE WITH EACH OTHER. Four modes all matching
 *      REBOUND is also what you get when REBOUND and the port both
 *      ignore the flag, so the assertion that matters is that the flag
 *      changes the answer at all.
 *
 *   2. REFUSALS. Every row of cft_support_rows that names this path
 *      must actually refuse, and the walk fails by name on any row no
 *      case exercised - the same coverage check tools/check_dropin.c
 *      applies to the drop-in rows, which until now covered the
 *      subprocess rows not at all.
 *
 *   3. A RECORD LINE PAST 64 KiB (round 6). One step with enough bodies
 *      for a sample line longer than the old reader's buffer, held bit
 *      for bit to the program's own record of that run. binary256 in
 *      every tier; all three formats with --long-lines all, which
 *      `make check` passes.
 *
 *   4. WHEN THE PROGRAM FAILS (round 6, R7c, item 35). Each way the
 *      program can fail, each in a child process, so that a crash is a
 *      FAIL by name and not this gate's own death: the call must return
 *      non-zero, leave r byte for byte as it was, and print one line of
 *      its own. Until round 6 every one of them crashed the caller.
 *
 * This program needs the ias15_cft executable. It sets
 * CFT_REBOUND_IAS15 from --program, or --build, before running.
 */
/* putenv() is XSI. Under -std=c99, glibc declares it only with
 * _XOPEN_SOURCE, and mingw declares it regardless. That is the same
 * trap as ias15_cft.c's clock_gettime (2026-09-14). The Linux leg of
 * 2026-10-31 found it here as an implicit declaration, which gcc 14 and
 * later reject. This must come before any header. */
#ifndef _XOPEN_SOURCE
#define _XOPEN_SOURCE 600
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <stddef.h>

#include "rebound.h"
#include "cft_rebound.h"
#include "cft_supported.h"
#include "cft.h"

#ifdef _WIN32
#include <process.h>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>        /* section 4's child: GetModuleFileNameA, SetErrorMode */
#define GATE_PID _getpid
#else
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>       /* section 4's child: fork, waitpid */
#include <fcntl.h>
#include <signal.h>
#define GATE_PID getpid
#endif

static int failures;
static int verbose;

/* ------------------------------------------------------------------ */
/* A problem both sides are built from, so the initial conditions       */
/* cannot be the source of a difference.                                */
/* ------------------------------------------------------------------ */
struct body { double m, x, y, z, vx, vy, vz; };

/* The Kepler pair the rest of this repository's gates use: a = 1,
 * e = 1/2, barycentric, zero total momentum. */
static const struct body kepler[] = {
    { 1.0,  0.0,               0.0, 0.0,  0.0, -8.6645830828724809e-4, 0.0 },
    { 1e-3, 5.0e-1,            0.0, 0.0,  0.0,  8.6645830828724809e-1, 0.0 },
};

/* Three bodies, so a criterion that keys on the per-particle timescale
 * has more than one particle to choose between. */
static const struct body pythagorean[] = {
    { 3.0,  1.0,  3.0, 0.0,  0.0, 0.0, 0.0 },
    { 4.0, -2.0, -1.0, 0.0,  0.0, 0.0, 0.0 },
    { 5.0,  1.0, -1.0, 0.0,  0.0, 0.0, 0.0 },
};

static struct reb_simulation *build(const struct body *bs, size_t n,
                                    double dt, double epsilon, int mode){
    struct reb_simulation *r = reb_simulation_create();
    struct reb_integrator_ias15_state *s;
    r->G = 1.0;
    r->dt = dt;
    r->exact_finish_time = 1;
    s = reb_simulation_set_integrator(r, "ias15");
    if (!s){ fprintf(stderr, "gate_subprocess: ias15 missing\n"); exit(2); }
    s->epsilon = epsilon;
    s->adaptive_mode = mode;
    for (size_t i = 0; i < n; i++){
        struct reb_particle p;
        memset(&p, 0, sizeof p);
        p.m = bs[i].m;
        p.x = bs[i].x; p.y = bs[i].y; p.z = bs[i].z;
        p.vx = bs[i].vx; p.vy = bs[i].vy; p.vz = bs[i].vz;
        reb_simulation_add(r, p);
    }
    return r;
}

/* Bit patterns, never values - the same rule as every other gate. */
static int bits_differ(double a, double b){ return memcmp(&a, &b, sizeof a) != 0; }

/* How many of the 6N coordinates plus the clock differ. */
static int count_differences(struct reb_simulation *a, struct reb_simulation *b,
                             const char *label, int report){
    int bad = 0;
    if (a->N != b->N){
        if (report) printf("      N differs: %zu vs %zu\n", a->N, b->N);
        return 1000;
    }
    for (size_t i = 0; i < a->N; i++){
        const struct reb_particle *p = &a->particles[i], *q = &b->particles[i];
        const double pv[6] = { p->x, p->y, p->z, p->vx, p->vy, p->vz };
        const double qv[6] = { q->x, q->y, q->z, q->vx, q->vy, q->vz };
        static const char *nm[6] = { "x", "y", "z", "vx", "vy", "vz" };
        for (int c = 0; c < 6; c++)
            if (bits_differ(pv[c], qv[c])){
                bad++;
                if (report && (verbose || bad <= 2))
                    printf("      p%zu.%-2s  %a   vs %a\n", i, nm[c], pv[c], qv[c]);
            }
    }
    if (bits_differ(a->t, b->t)){
        bad++;
        if (report) printf("      t      %a   vs %a\n", a->t, b->t);
    }
    (void)label;
    return bad;
}

/* ------------------------------------------------------------------ */
/* 1. Equivalence, per criterion, with the control that says the flag   */
/*    travelled at all                                                  */
/* ------------------------------------------------------------------ */
static const char *mode_name(int m){
    switch (m){
        case 0: return "INDIVIDUAL";
        case 1: return "GLOBAL";
        case 2: return "PRS23";
        case 3: return "AARSETH85";
        default: return "?";
    }
}

static void case_modes(const char *label, const struct body *bs, size_t n,
                       double dt, double epsilon, long steps){
    struct reb_simulation *port[4] = { NULL, NULL, NULL, NULL };
    struct cft_rebound_options opt;
    int m;

    printf("%s (N = %zu, dt = %g, epsilon = %g, %ld steps in ONE call)\n",
           label, n, dt, epsilon, steps);

    memset(&opt, 0, sizeof opt);
    opt.format = CFT_REBOUND_FP64;
    opt.epsilon = epsilon;

    for (m = 0; m < 4; m++){
        struct reb_simulation *ref = build(bs, n, dt, epsilon, m);
        struct reb_simulation *sub = build(bs, n, dt, epsilon, m);
        int rc, bad;

        reb_simulation_steps(ref, steps);
        rc = cft_rebound_steps(sub, steps, &opt, NULL);
        if (rc != 0){
            printf("  FAIL %s at %s: cft_rebound_steps returned %d\n",
                   label, mode_name(m), rc);
            failures++;
            reb_simulation_free(ref); reb_simulation_free(sub);
            continue;
        }
        bad = count_differences(ref, sub, label, 1);
        if (bad){
            printf("  FAIL %s at %s (%d): %d values differ from REBOUND's own ias15\n",
                   label, mode_name(m), m, bad);
            failures++;
        }else{
            printf("  ok   %s at %-10s (%d): %zu particles x 6 values and the clock, "
                   "bit for bit\n", label, mode_name(m), m, sub->N);
        }
        reb_simulation_free(ref);
        port[m] = sub;                    /* kept for the control below */
    }

    /* THE CONTROL. Four criteria all matching REBOUND is also what a
     * dropped flag looks like, because REBOUND would be running its own
     * default on both sides. So the criteria have to disagree with each
     * other, and this is the assertion that a flag which never left this
     * process would fail. It is the check that was missing when
     * --adaptive-mode was not forwarded at all. */
    for (m = 0; m < 4; m++){
        int bad;
        if (m == 2 || !port[m] || !port[2]) continue;
        bad = count_differences(port[2], port[m], label, 0);
        if (bad == 0){
            printf("  FAIL %s: %s is bit-identical to PRS23, so the criterion did not\n"
                   "       reach the program - the run answered a different question\n"
                   "       from the one it was asked\n", label, mode_name(m));
            failures++;
        }else{
            printf("  ok   %s: %-10s differs from PRS23 in %d of %zu values\n",
                   label, mode_name(m), bad, 6 * port[2]->N + 1);
        }
    }
    for (m = 0; m < 4; m++) if (port[m]) reb_simulation_free(port[m]);
}

/* ------------------------------------------------------------------ */
/* 2. Refusals, with the coverage walk the drop-in gate already has     */
/* ------------------------------------------------------------------ */
#define MAX_COVERED 64
static const char *covered[MAX_COVERED];
static int n_covered;

static void mark_covered(const char *row){
    if (!row) return;
    for (int i = 0; i < n_covered; i++) if (!strcmp(covered[i], row)) return;
    if (n_covered < MAX_COVERED) covered[n_covered++] = row;
}

static void refused(const char *row, const char *what,
                    void (*poison)(struct reb_simulation *)){
    struct reb_simulation *r = build(kepler, 2, 0.05, 1e-9, 2);
    char why[512];
    int rc;
    mark_covered(row);
    poison(r);
    why[0] = 0;
    rc = cft_rebound_check(r, why, sizeof why);
    if (rc != 0 && why[0])
        printf("  ok   %s refused: %.90s%s\n", what, why, strlen(why) > 90 ? "..." : "");
    else{
        printf("  FAIL %s was NOT refused (rc = %d, why = \"%s\")\n", what, rc, why);
        failures++;
    }
    reb_simulation_free(r);
}

static void nop_forces(struct reb_simulation *r){ (void)r; }
static void nop_gravity(struct reb_simulation *r){ (void)r; }
static size_t one_index[1] = { 0 };

static void p_none(struct reb_simulation *r){ while (r->N) reb_simulation_remove_particle(r, 0); }
static void p_gravcustom(struct reb_simulation *r){ r->gravity_custom = nop_gravity; }
static void p_var(struct reb_simulation *r){ reb_simulation_add_variation_1st_order(r, -1); }
/* The FLAG alone, and no variational particles - that is the whole
 * point. reb_simulation_init_megno() adds them, so poisoning it the
 * ordinary way trips the variational row and says nothing about this
 * one. Setting the flag by hand used to be ACCEPTED here and then
 * integrated as plain gravity, reporting neither MEGNO nor a refusal. */
static void p_megno(struct reb_simulation *r){ r->calculate_megno = 1; }
static void p_forces(struct reb_simulation *r){ r->additional_forces = nop_forces; }
static void p_tsmods(struct reb_simulation *r){ r->post_timestep_modifications = nop_forces; }
static void p_veldep(struct reb_simulation *r){ r->force_is_velocity_dependent = 1; }
static void p_gravity(struct reb_simulation *r){ r->gravity = REB_GRAVITY_COMPENSATED; }
static void p_collision(struct reb_simulation *r){ r->collision = REB_COLLISION_DIRECT; }
static void p_ghost(struct reb_simulation *r){ r->N_ghost_x = 1; }
static void p_boundary(struct reb_simulation *r){ r->boundary = REB_BOUNDARY_PERIODIC; }
static void p_map(struct reb_simulation *r){ r->map = one_index; r->N_map = 1; }
static void p_testp(struct reb_simulation *r){ r->N_active = 1; }
static void p_odes(struct reb_simulation *r){ reb_ode_create(r, 1); }
static void p_integrator(struct reb_simulation *r){ reb_simulation_set_integrator(r, "leapfrog"); }
static void p_mode(struct reb_simulation *r){
    struct reb_integrator_ias15_state *s = r->integrator.state;
    if (s) s->adaptive_mode = 4;
}

/* body_count wants more particles than the cap, which is 1024 - too
 * slow to build one at a time here for no gain, so it is the one row
 * this gate names as deliberately untested rather than exercising. The
 * drop-in has no equivalent row; tools/check_bodycount.py covers the
 * program's own refusal at the cap directly.
 *
 * There is no ignore_terms case, and that is not an omission: the row
 * is gone. reb_integrator_ias15_step() writes NONE over
 * r->gravity_ignore_terms at the top of every step, so nothing a user
 * sets reaches gravity and refusing it refused a run that would have
 * been correct. This gate had such a case on its first run, written
 * against the table as it stood a merge earlier, and the coverage walk
 * below caught it - "a case names row ignore_terms, which is not in
 * cft_support_rows". That direction of the check exists for exactly
 * this and found its first victim immediately. */
static const char *const SKIPPED[] = { "body_count", NULL };

static void case_refusals(void){
    printf("\nrefusals on the subprocess path: every row that names it, by name\n");
    refused("no_particles",      "an empty simulation",            p_none);
    refused("gravity_custom",    "a custom gravity routine",       p_gravcustom);
    refused("variational",       "variational particles",          p_var);
    refused("megno",             "calculate_megno without them",   p_megno);
    refused("additional_forces", "r->additional_forces",           p_forces);
    refused("timestep_mods",     "timestep modifications",         p_tsmods);
    refused("veldep_forces",     "velocity-dependent forces",      p_veldep);
    refused("gravity_module",    "REB_GRAVITY_COMPENSATED",        p_gravity);
    refused("collision",         "collision detection",            p_collision);
    refused("ghost_boxes",       "ghost boxes",                    p_ghost);
    refused("boundary",          "periodic boundaries",            p_boundary);
    refused("particle_map",      "r->map",                         p_map);
    refused("test_particles",    "test particles (N_active)",      p_testp);
    refused("odes",              "an attached ODE set",            p_odes);
    refused("integrator_name",   "a non-IAS15 integrator",         p_integrator);
    refused("adaptive_mode",     "a mode naming no criterion",     p_mode);

    /* The coverage walk. A subprocess row no case above names is a
     * FAILURE, by name - the same rule tools/check_dropin.c applies to
     * the drop-in rows, and which nothing applied to these until this
     * file existed. */
    {
        int missing = 0, rows = 0;
        for (const struct cft_support_row *row = cft_support_rows; row->name; row++){
            int skipped = 0;
            if (!(row->paths & CFT_PATH_SUBPROCESS)) continue;
            rows++;
            for (const char *const *s = SKIPPED; *s; s++)
                if (!strcmp(*s, row->name)) skipped = 1;
            if (skipped){
                printf("  --   %s: deliberately untested here, see SKIPPED\n", row->name);
                continue;
            }
            for (int i = 0; i < n_covered; i++)
                if (!strcmp(covered[i], row->name)) goto found;
            printf("  FAIL coverage: cft_support_rows has \"%s\" on the subprocess path\n"
                   "       and no case here exercises it\n", row->name);
            failures++; missing++;
            found: ;
        }
        for (int i = 0; i < n_covered; i++){
            int exists = 0;
            for (const struct cft_support_row *row = cft_support_rows; row->name; row++)
                if (!strcmp(row->name, covered[i])){ exists = 1; break; }
            if (!exists){
                printf("  FAIL coverage: a case names row \"%s\", which is not in\n"
                       "       cft_support_rows. Retire the case.\n", covered[i]);
                failures++; missing++;
            }
        }
        if (!missing)
            printf("  ok   coverage: all %d subprocess rows of cft_support_rows accounted for\n",
                   rows);
    }
}

/* ------------------------------------------------------------------ */
/* 3. A record line longer than the old reader's 64 KiB                 */
/* ------------------------------------------------------------------ */
/* cft_rebound_steps() reads the program's record back a line at a time,
 * and until round 6 it read through one buffer of 1 << 16 bytes
 * (src/cft_rebound_run.c, record_read). A sample line is every body's
 * six coordinates in the run's format - about 130 characters a body at
 * binary64, 220 at binary128 and 406 at binary256 - so it passed the
 * 65,535 characters fgets takes near 505, 297 and 162 bodies, all under
 * the 1,024 cap. The call then failed with "record has N fields,
 * expected M" (MEASURED, round 6's R3 ledger).
 *
 * Each case runs ONE step at one format with enough bodies for a sample
 * line past 65,536 characters, and holds the API's answer, bit for bit,
 * to the record of that very integration. The API is pointed at a
 * wrapper that runs the real program with the API's own arguments and
 * keeps a copy of what it writes: the record compared is the one of the
 * run the API asked for, with no second integration, and the gate reads
 * that copy itself, whole, and prints the line's length beside the bits.
 * Whether the body count is enough is not trusted: a line that does not
 * pass the old limit fails the case, which would otherwise pass against
 * the old reader. */
#define OLD_LINE_LIMIT 65536      /* the old reader's buffer, 1 << 16 */

static char ias15_path[1024];      /* the program, as main() resolved it */
static const char *work_dir = ".";

/* A star and n-1 light planets, built with +, -, *, / and sqrt alone,
 * which IEEE 754 rounds the same everywhere: no libm function whose last
 * bit a platform chooses. Each planet a little further out than the
 * last, at its own angle on a rational parametrisation of the circle,
 * and a little out of the plane. */
static struct reb_simulation *build_many(size_t n){
    struct reb_simulation *r = reb_simulation_create();
    struct reb_integrator_ias15_state *s;
    struct reb_particle p;
    r->G = 1.0;
    r->dt = 0x1p-20;
    r->exact_finish_time = 1;
    s = reb_simulation_set_integrator(r, "ias15");
    if (!s){ fprintf(stderr, "gate_subprocess: ias15 missing\n"); exit(2); }
    s->epsilon = 0.0;
    s->adaptive_mode = 2;
    memset(&p, 0, sizeof p);
    p.m = 1.0;
    reb_simulation_add(r, p);
    for (size_t i = 1; i < n; i++){
        const double a = 1.0 + 0.05 * (double)i;
        const double u = (double)((i * 37) % 101) / 50.5 - 1.0;
        const double c = (1.0 - u * u) / (1.0 + u * u), sn = 2.0 * u / (1.0 + u * u);
        const double v = sqrt(1.0 / a);
        memset(&p, 0, sizeof p);
        p.m = 1e-9;
        p.x = a * c; p.y = a * sn; p.z = a * 0.01 * (double)((int)(i % 7) - 3);
        p.vx = -v * sn; p.vy = v * c;
        reb_simulation_add(r, p);
    }
    return r;
}

static void native_path(char *dst, size_t n, const char *src){
    snprintf(dst, n, "%s", src);
#ifdef _WIN32
    for (char *q = dst; *q; q++) if (*q == '/') *q = '\\';   /* cmd's `type` reads / as a switch */
#endif
}

/* The wrapper: the real program with exactly the API's arguments, its
 * record kept as `copy` and handed on unchanged. */
static int write_wrapper(const char *wrap, const char *copy){
    char prog[1024], cp[1024];
    FILE *f = fopen(wrap, "w");
    if (!f) return 1;
    native_path(prog, sizeof prog, ias15_path);
    native_path(cp, sizeof cp, copy);
#ifdef _WIN32
    fprintf(f, "@echo off\n\"%s\" %%* > \"%s\"\nif errorlevel 1 exit /b 1\ntype \"%s\"\n", prog, cp, cp);
    fclose(f);
#else
    fprintf(f, "#!/bin/sh\n\"%s\" \"$@\" > \"%s\" || exit 1\ncat \"%s\"\n", prog, cp, cp);
    fclose(f);
    chmod(wrap, 0755);
#endif
    return 0;
}

/* A whole file, NUL-terminated, whatever its line lengths. */
static char *slurp(const char *path, size_t *len){
    FILE *f = fopen(path, "rb");
    size_t cap = 1 << 20, n = 0;
    char *b;
    if (!f) return NULL;
    b = malloc(cap);
    while (b){
        size_t k = fread(b + n, 1, cap - n - 1, f);
        n += k;
        if (k == 0) break;
        if (n + 1 >= cap){
            char *nb = realloc(b, cap *= 2);
            if (!nb){ free(b); b = NULL; }
            else b = nb;
        }
    }
    fclose(f);
    if (b){ b[n] = 0; *len = n; }
    return b;
}

static void case_long_line(enum cft_rebound_format format, size_t n){
    const char *fname = cft_rebound_format_name(format);
    char wrap[1100], copy[1100], wrap_native[1100];
    struct cft_rebound_options opt;
    struct cft_rebound_result res;
    struct reb_simulation *r;
    int rc, bad = 0, ok = 1;
    size_t flen = 0, nvals = 4 + 6 * n + 2;
    char *text, *line = NULL, *tail = NULL;

    printf("\n%s, %zu bodies, one step: a record line past the old reader's 65,536\n", fname, n);
#ifdef _WIN32
    snprintf(wrap, sizeof wrap, "%s/gate_subprocess_wrap_%d.cmd", work_dir, (int)GATE_PID());
#else
    snprintf(wrap, sizeof wrap, "%s/gate_subprocess_wrap_%d.sh", work_dir, (int)GATE_PID());
#endif
    snprintf(copy, sizeof copy, "%s/gate_subprocess_copy_%d.rec", work_dir, (int)GATE_PID());
    native_path(wrap_native, sizeof wrap_native, wrap);
    remove(copy);
    if (write_wrapper(wrap, copy)){
        printf("  FAIL %s long line: cannot write the wrapper %s\n", fname, wrap);
        failures++; return;
    }
    r = build_many(n);
    memset(&opt, 0, sizeof opt);
    opt.format = format;
    opt.epsilon = 0.0;                 /* a fixed step: the dt below, exactly */
    opt.program = wrap_native;
    opt.workdir = work_dir;
    memset(&res, 0, sizeof res);
    rc = cft_rebound_steps(r, 1, &opt, &res);
    remove(wrap);
    text = slurp(copy, &flen);
    remove(copy);
    if (rc != 0){
        printf("  FAIL %s long line: cft_rebound_steps returned %d - it could not read back the\n"
               "       record of its own run (its reason is on stderr above)\n", fname, rc);
        failures++; ok = 0;
    }
    if (!text){
        printf("  FAIL %s long line: the program's own record was not kept\n", fname);
        failures++; reb_simulation_free(r); return;
    }
    /* the last sample line and the trailer, CR and LF both ends of a line */
    for (char *p = text; *p; ){
        char *e = p + strcspn(p, "\r\n");
        char save = *e;
        *e = 0;
        if (!strncmp(p, "sample ", 7)) line = p;
        else if (!strncmp(p, "# steps_done=", 13)) tail = p;
        p = save ? e + 1 : e;
        if (save == '\r' && *p == '\n') p++;
    }
    if (!line || !tail){
        printf("  FAIL %s long line: the record has no sample line or no trailer\n", fname);
        failures++; free(text); reb_simulation_free(r); return;
    }
    const size_t L = strlen(line);
    printf("    a sample line of %zu characters, %s the old %d\n", L,
           L > OLD_LINE_LIMIT ? "over" : "NOT over", OLD_LINE_LIMIT);
    if (L <= OLD_LINE_LIMIT){
        printf("  FAIL %s long line: %zu bodies make a line of %zu characters, which the old\n"
               "       reader took whole - this case would pass against it\n", fname, n, L);
        failures++; ok = 0;
    }

    /* the line's words: three labels, then every value, the bar skipped */
    const char **in = malloc(nvals * sizeof *in);
    double *vals = malloc(nvals * sizeof *vals);
    size_t k = 0, words = 0;
    for (char *t = strtok(line, " \t"); t; t = strtok(NULL, " \t")){
        if (!strcmp(t, "|")) continue;
        if (words++ < 3) continue;
        if (k < nvals) in[k] = t;
        k++;
    }
    if (k != nvals){
        printf("  FAIL %s long line: the record's line has %zu values, and %zu bodies want %zu\n",
               fname, k, n, nvals);
        failures++; ok = 0;
    }else if (rc == 0){
        cft_device *dev = NULL;
        size_t bad_index = 0;
        uint32_t fl = 0;
        if (cft_open(NULL, 0, &dev) != CFT_OK ||
            cft_from_hex_char(dev, CFT_FP64, CFT_RNE, in, vals, nvals, &bad_index, &fl) != CFT_OK){
            printf("  FAIL %s long line: libcft could not read the record's values\n", fname);
            failures++; ok = 0;
        }else{
            /* the API's answer against the record's own words, every one */
            const double api[6] = { r->t, r->dt, r->dt_last_done, res.energy, res.t_hi, res.t_lo };
            const double rec[6] = { vals[0], vals[1], vals[2], vals[3], vals[nvals - 2], vals[nvals - 1] };
            for (int q = 0; q < 6; q++) if (bits_differ(api[q], rec[q])) bad++;
            if (bits_differ(res.t, vals[0]) || bits_differ(res.dt_next, vals[1]) ||
                bits_differ(res.dt_last, vals[2])) bad++;
            if (strcmp(res.energy_hex, in[3])) bad++;
            for (size_t i = 0; i < n; i++){
                const struct reb_particle *pp = &r->particles[i];
                const double pv[6] = { pp->x, pp->y, pp->z, pp->vx, pp->vy, pp->vz };
                for (int c = 0; c < 6; c++) if (bits_differ(pv[c], vals[4 + 6 * i + c])) bad++;
            }
            {
                const char *sd = strstr(tail, "steps_done="), *mx = strstr(tail, "iterations_max_exceeded="),
                           *rj = strstr(tail, "steps_rejected="), *mp = strstr(tail, "max_pc_iterations=");
                if (!sd || !mx || !rj || !mp ||
                    res.steps_done != atol(sd + 11) ||
                    res.iterations_max_exceeded != atol(mx + 24) ||
                    res.steps_rejected != atol(rj + 15) ||
                    res.max_pc_iterations != atoi(mp + 18)) bad++;
            }
            printf("    one step of 2^-20 at %s: t = %a, the record's energy %.17g, at most %d\n"
                   "      corrector passes; compared: %zu coordinates, t, dt_next, dt_last, the\n"
                   "      energy and its hex word, t_hi, t_lo and four trailer counters\n",
                   fname, r->t, vals[3], res.max_pc_iterations, 6 * n);
            if (bad){
                printf("  FAIL %s long line: %d of them differ from the program's own record\n", fname, bad);
                failures++; ok = 0;
            }
        }
        if (dev) cft_close(dev);
    }
    if (ok)
        printf("  ok   %s long line: %zu bodies, a sample line of %zu characters, over the old\n"
               "       %d: the API's answer is the program's own record, bit for bit\n",
               fname, n, L, OLD_LINE_LIMIT);
    free(in); free(vals); free(text);
    reb_simulation_free(r);
}

/* ------------------------------------------------------------------ */
/* 4. When the program fails                                            */
/* ------------------------------------------------------------------ */
/* include/cft_rebound.h: "On failure returns non-zero, leaves `r`
 * untouched, and prints one line to stderr". From 2436833 (2026-09-10) to
 * round 6 every failure of the program crashed the caller instead, exit 139
 * (MEASURED by R5): cft_rebound_steps() declared its record uninitialised,
 * the failure branch went to the cleanup before the record was read, and
 * the cleanup freed stack garbage. And it printed two lines. Nothing here
 * had the program fail after the API started it.
 *
 * So each way the program can fail is a case, and each runs in a CHILD:
 * a crash is then a FAIL by name, with its signal or status, and not this
 * gate's own death. The child builds the simulation, copies r's bytes and
 * its particles' bytes, makes the call, and reports what came back: rc,
 * how many of those bytes differ, and its pid, so that the parent can read
 * the record the call left behind (the API leaves it on a failure, and its
 * line points at it) and then remove it. The parent holds, for each case:
 *
 *   - the child exited 0, which it does only if the call returned;
 *   - rc non-zero;
 *   - r unchanged, every byte of struct reb_simulation and of its particles;
 *   - exactly one stderr line beginning "cft_rebound: ", naming the program
 *     and the record file; and the program's own line where the case has
 *     one (its refusal of the artifact, its stop mid-run), or none where the
 *     program never ran or exited cleanly;
 *   - what the program did, from its record: nothing, its first sample line
 *     and no trailer, or a whole run.
 *
 * The child's stderr is passed on to this program's own, whole, after the
 * case's header line: a reader sees what a caller would, and on a GPU host
 * a device line the program printed in a child stays in this driver's
 * stderr, where tools/check_gpu.py counts its children's (DRIVERS).
 *
 * The child is a fork on POSIX, not this program run again through
 * argv[0]: check_gpu.py witnesses gate_subprocess, and an argv[0] child
 * would come back through a witness of its own with no device line and no
 * software twin. On Windows, which has no fork and where check_gpu never
 * runs, it is this program again through cmd.exe, as gate_real's children
 * are, in --failure-child mode.
 *
 * Before the call the child fills the stack below it with 0xA5. A variable
 * the call leaves uninitialised then holds garbage rather than whatever an
 * earlier call happened to leave there, so the defect crashes every time
 * and not by luck: the control (the initialiser taken out of a copy of
 * src/cft_rebound_run.c) must FAIL each case by name, and does.
 *
 * And the comparison's own control, without which "r unchanged" proves
 * nothing: the mid-run case's problem for the 12 steps it runs cleanly,
 * which must return 0, change r, and land on t = 12 after 12 steps.
 *
 * Those four cases are the program exiting non-zero. The call also fails
 * on its own, and until round 6's batch 2 no case reached those paths:
 * VR7c planted a write to r on the "no record" path and on the field-count
 * path, and a second line on the first, and all three passed. So, held the
 * same way, each in a child, with the line each path prints in full:
 *
 *   - after a status of 0, a record the call cannot use: none (an empty
 *     file), a sample line too short or too long, a word that is not hex.
 *     A wrapper hands on a record this file writes and exits 0, so the
 *     program never runs. Too long is VR7c's line, a third body's words
 *     for two bodies, which the call accepted until round 6's batch 3:
 *     rc 0, r written, t_hi and t_lo the third body's x and y;
 *   - the same empty record with opt.verbose set, whose echo of the command
 *     must not begin "cft_rebound: " (VR7c's finding 1);
 *   - the four returns before the program runs: nsteps < 0, a simulation
 *     the API refuses, a command line too long, a workdir it cannot write.
 *
 * In these the call's stderr is its own, the wrapper printing nothing
 * (MEASURED on both CI systems at ec3a1b6), so the whole of it is held:
 * exactly one line, or two with the echo. A second line not beginning
 * "cft_rebound: " is then caught too (VR7c's plant). Where the program or
 * the shell prints first, only the lines beginning "cft_rebound: " are
 * counted, and the program's own are held by what they say.
 *
 * "r unchanged" is every byte of struct reb_simulation and of its
 * particles: not what its other pointers point at (the integrator's
 * state, ODEs and the like), which the call does not write either.
 *
 * Three paths stay unheld, each right by reading (VR7c's finding 1): the
 * software backend's cft_open() failing, and memory running out reading
 * the record or for its values. Nothing reaches them but malloc failing. */
enum fail_case { FC_MISSING, FC_ARTIFACT, FC_MIDRUN, FC_AFTER,
                 FC_EMPTY, FC_SHORT, FC_LONG, FC_BADHEX, FC_VERBOSE,
                 FC_NEGATIVE, FC_REFUSED, FC_LONGCMD, FC_NODIR,
                 FC_CONTROL, FC_N };
static const struct { const char *name, *what; } FAIL_CASES[FC_N] = {
    { "missing-program",  "a missing program: opt.program names no file" },
    { "artifact-refused", "an artifact refused at open: opt.artifact names no image" },
    { "mid-run",          "a program that stops mid-run: 16 steps asked, and the 13th underflows" },
    { "after-record",     "a program that writes its whole record and then exits 3" },
    { "empty-record",     "a program that exits 0 and writes no record: an empty file" },
    { "short-record",     "a program that exits 0 with a sample line of 9 words, where 2 bodies make 21" },
    { "long-record",      "a program that exits 0 with a sample line of 27 words, a third body's, where 2 bodies make 21" },
    { "bad-hex",          "a program that exits 0 with a whole record, one of whose words is not hex" },
    { "verbose",          "the empty record with opt.verbose set: the command is echoed first" },
    { "negative-steps",   "nsteps = -1, before anything runs" },
    { "refused",          "a simulation the API refuses (r->additional_forces), before anything runs" },
    { "long-command",     "a program path of 3,950 characters, too long for the command line" },
    { "no-workdir",       "opt.workdir names a directory that does not exist" },
    { "control",          "the comparison's control: the mid-run problem for the 12 steps it runs" },
};
#define MIDRUN_STEPS  16
#define CONTROL_STEPS 12
#define KEPLER_STEPS  10
#define LONG_PROGRAM  3950
/* the bad-hex record's odd word, and the short record's length: kepler's
 * 2 bodies make 3 words of label, 4 values, 6 a body and the 2 after the bar */
#define BAD_WORD      "not-hex"
#define SHORT_WORDS   9
#define LONG_WORDS    27
#define KEPLER_WORDS  (3 + 4 + 6 * 2 + 2)

/* What the wrapper of the empty, short, bad-hex and verbose cases hands on
 * as its record: written by the parent, read by the wrapper, kept by the
 * call (it removes the record only on success) for the parent to read. */
static const char *record_text(int c){
    switch (c){
        case FC_SHORT:
            return "# cft-rebound ias15 record v1\n"
                   "sample 1 10 0x1p-1 0x1.999999999999ap-5 0x1.999999999999ap-5 -0x1p-11 | 0x1p-1 0x0p+0\n";
        case FC_LONG:   /* VR7c's line (scratchpad\vr7c\probe\longrec.txt): body 2's x and y 3 and 7 */
            return "# cft-rebound ias15 record v1\n"
                   "sample 1 10 0x1p-1 0x1.999999999999ap-5 0x1.999999999999ap-5 -0x1p-11"
                   " 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0"
                   " 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0"
                   " 0x1.8p+1 0x1.cp+2 0x0p+0 0x0p+0 0x0p+0 0x0p+0 | 0x1p-1 0x0p+0\n"
                   "# steps_done=10 iterations_max_exceeded=0 steps_rejected=0\n";
        case FC_BADHEX:
            return "# cft-rebound ias15 record v1\n"
                   "sample 1 10 0x1p-1 0x1.999999999999ap-5 0x1.999999999999ap-5 -0x1p-11"
                   " 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0"
                   " " BAD_WORD " 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0 | 0x1p-1 0x0p+0\n"
                   "# steps_done=10 iterations_max_exceeded=0 steps_rejected=0\n";
        default:
            return "";
    }
}

static const char *build_dir_arg, *program_arg;   /* main()'s, handed on to a child */
static char case_path[1100];   /* the case's missing program, absent image or wrapper */

/* Two unit masses at x = -1/2 and +1/2, flying apart at 2^336 each, G = 1,
 * a fixed step of 1. The force's divide, of order 1/r^3, falls below
 * binary64's normal range past r = 2^340.67, which the pair reaches in the
 * 13th step: twelve run cleanly, and the 13th's divide raises underflow
 * ("div raised 0x18", underflow and inexact), which the program stops on
 * (its certificate, src/ias15_cft.c note()), with rc 3 and no trailer.
 * Every value is a power of two; MEASURED with the program at 4f53e4d,
 * steps 12 and 16 with a sample a step. Binary64 only: the wider formats'
 * range carries the pair through (binary128 ran a pair eight times as
 * fast, 2^339, for 8 steps clean, where binary64 stopped in its 2nd). */
static struct reb_simulation *build_receding(void){
    struct reb_simulation *r = reb_simulation_create();
    struct reb_integrator_ias15_state *s;
    struct reb_particle p;
    r->G = 1.0;
    r->dt = 1.0;
    s = reb_simulation_set_integrator(r, "ias15");
    if (!s){ fprintf(stderr, "gate_subprocess: ias15 missing\n"); exit(2); }
    s->epsilon = 0.0;
    s->adaptive_mode = 2;
    for (int k = 0; k < 2; k++){
        memset(&p, 0, sizeof p);
        p.m = 1.0;
        p.x  = k ? 0.5 : -0.5;
        p.vx = k ? 0x1p336 : -0x1p336;
        reb_simulation_add(r, p);
    }
    return r;
}

/* Fills the stack below its caller with 0xA5. Called through a volatile
 * pointer, so that it is never inlined into its caller's frame: the call
 * after it must find the garbage in its own. */
static void poison_below(void){
    volatile unsigned char pad[1 << 16];
    for (size_t i = 0; i < sizeof pad; i++) pad[i] = 0xA5;
}
static void (*volatile poison_stack)(void) = poison_below;

#define SIM_FIELD(f) { "r->" #f, offsetof(struct reb_simulation, f), sizeof(((struct reb_simulation *)0)->f) }
static const struct { const char *name; size_t off, len; } SIM_FIELDS[] = {
    SIM_FIELD(t), SIM_FIELD(dt), SIM_FIELD(dt_last_done), SIM_FIELD(steps_done),
    SIM_FIELD(N), SIM_FIELD(particles), SIM_FIELD(G),
};

/* The child: one case's call, and what came back, on stdout. Its stdout
 * and stderr are files the parent reads. */
static int failure_child(int c){
    struct reb_simulation *r, *snap;
    struct reb_particle *psnap = NULL;
    struct cft_rebound_options opt;
    struct cft_rebound_result res;
    size_t N, compared = 0, differ = 0;
    long steps = KEPLER_STEPS;
    char first[160] = "-";
    uint64_t tbits;
    int rc;

    /* the pid first and alone, so that a crash leaves the parent its name
     * for the files the call writes (cft_rebound_<pid>.problem, .record) */
    printf("pid %d\n", (int)GATE_PID());
    fflush(stdout);

    memset(&opt, 0, sizeof opt);
    opt.format = CFT_REBOUND_FP64;
    opt.epsilon = 0.0;
    opt.workdir = work_dir;
    switch (c){
        case FC_MISSING:  r = build(kepler, 2, 0.05, 0.0, 2); opt.program  = case_path; break;
        case FC_ARTIFACT: r = build(kepler, 2, 0.05, 0.0, 2); opt.artifact = case_path; break;
        case FC_AFTER:
        case FC_EMPTY:
        case FC_SHORT:
        case FC_LONG:
        case FC_BADHEX:   r = build(kepler, 2, 0.05, 0.0, 2); opt.program  = case_path; break;
        case FC_VERBOSE:  r = build(kepler, 2, 0.05, 0.0, 2); opt.program  = case_path; opt.verbose = 1; break;
        case FC_NEGATIVE: r = build(kepler, 2, 0.05, 0.0, 2); steps = -1; break;
        case FC_REFUSED:  r = build(kepler, 2, 0.05, 0.0, 2); r->additional_forces = nop_forces; break;
        case FC_LONGCMD:{
            static char longp[LONG_PROGRAM + 1];
            size_t k = (size_t)snprintf(longp, sizeof longp, "%s/", work_dir);
            while (k < LONG_PROGRAM) longp[k++] = 'a';
            longp[k] = 0;
            r = build(kepler, 2, 0.05, 0.0, 2); opt.program = longp;
            break;
        }
        case FC_NODIR:    r = build(kepler, 2, 0.05, 0.0, 2); opt.workdir  = case_path; break;
        case FC_MIDRUN:   r = build_receding(); steps = MIDRUN_STEPS;  break;
        default:          r = build_receding(); steps = CONTROL_STEPS; break;
    }

    /* r's bytes before the call: the struct, and the particles it points at */
    N = r->N;
    snap = malloc(sizeof *snap);
    psnap = malloc(N * sizeof *psnap + 1);
    if (!snap || !psnap){ printf("oom\n"); return 2; }
    memcpy(snap, r, sizeof *snap);
    memcpy(psnap, r->particles, N * sizeof *psnap);
    memset(&res, 0x5a, sizeof res);

    poison_stack();
    rc = cft_rebound_steps(r, steps, &opt, &res);

    compared = sizeof *r + N * sizeof *psnap;
    for (size_t i = 0; i < sizeof *r; i++){
        if (((const unsigned char *)r)[i] == ((const unsigned char *)snap)[i]) continue;
        if (!differ++){
            snprintf(first, sizeof first, "byte %zu of struct reb_simulation", i);
            for (size_t f = 0; f < sizeof SIM_FIELDS / sizeof SIM_FIELDS[0]; f++)
                if (i >= SIM_FIELDS[f].off && i < SIM_FIELDS[f].off + SIM_FIELDS[f].len)
                    snprintf(first, sizeof first, "%s", SIM_FIELDS[f].name);
        }
    }
    if (r->N == N && r->particles == snap->particles){
        const unsigned char *a = (const unsigned char *)r->particles, *b = (const unsigned char *)psnap;
        for (size_t i = 0; i < N * sizeof *psnap; i++)
            if (a[i] != b[i] && !differ++)
                snprintf(first, sizeof first, "r->particles[%zu], its byte %zu",
                         i / sizeof *psnap, i % sizeof *psnap);
    }
    memcpy(&tbits, &r->t, sizeof tbits);
    printf("rc %d\n", rc);
    printf("bytes %lu %lu\n", (unsigned long)compared, (unsigned long)differ);
    printf("first %s\n", first);
    printf("t_bits %08lx%08lx\n", (unsigned long)(tbits >> 32), (unsigned long)(tbits & 0xffffffffu));
    printf("steps_done %lu\n", (unsigned long)r->steps_done);
    fflush(stdout);
    free(snap); free(psnap);
    reb_simulation_free(r);
    return 0;
}

/* Runs case c in a child, its stdout and stderr into files. 0 when the
 * child exited 0; otherwise how it ended, in words, into how. */
static int run_child(int c, const char *outp, const char *errp, char *how, size_t n){
    fflush(stdout);
    fflush(stderr);
#ifdef _WIN32
    {
        char self[1100], cmd[4600], wrapped[4700];
        int k, st;
        DWORD got = GetModuleFileNameA(NULL, self, sizeof self);
        if (!got || got >= sizeof self){ snprintf(how, n, "could not be started: no path to this program"); return 1; }
        k = snprintf(cmd, sizeof cmd, "\"%s\" --failure-child %s \"%s\"", self, FAIL_CASES[c].name,
                     case_path[0] ? case_path : "-");
        if (build_dir_arg) k += snprintf(cmd + k, sizeof cmd - k, " --build \"%s\"", build_dir_arg);
        if (program_arg)   k += snprintf(cmd + k, sizeof cmd - k, " --program \"%s\"", program_arg);
        snprintf(cmd + k, sizeof cmd - k, " > \"%s\" 2> \"%s\"", outp, errp);
        snprintf(wrapped, sizeof wrapped, "\"%s\"", cmd);   /* cmd.exe takes off an outer pair */
        st = system(wrapped);
        if (st == 0) return 0;
        {
            const unsigned u = (unsigned)st;
            const char *name = u == 0xC0000005u ? " (an access violation)"
                             : u == 0xC0000374u ? " (heap corruption)"
                             : u == 0xC0000409u ? " (a fail-fast: a stack buffer overrun or an invalid parameter)"
                             : u == 0xC00000FDu ? " (a stack overflow)" : "";
            if (u >= 0xC0000000u) snprintf(how, n, "ended with status 0x%08X%s", u, name);
            else snprintf(how, n, "exited with status %d", st);
        }
        return 1;
    }
#else
    {
        int st;
        pid_t pid = fork();
        if (pid < 0){ snprintf(how, n, "could not be started: fork failed"); return 1; }
        if (pid == 0){
            int fo = open(outp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            int fe = open(errp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fo < 0 || fe < 0) _exit(4);
            dup2(fo, 1); dup2(fe, 2); close(fo); close(fe);
            st = failure_child(c);
            fflush(stdout); fflush(stderr);
            _exit(st);
        }
        if (waitpid(pid, &st, 0) != pid){ snprintf(how, n, "was lost: waitpid failed"); return 1; }
        if (WIFEXITED(st) && WEXITSTATUS(st) == 0) return 0;
        if (WIFEXITED(st)) snprintf(how, n, "exited with status %d", WEXITSTATUS(st));
        else if (WIFSIGNALED(st)){
            const int sg = WTERMSIG(st);
            snprintf(how, n, "was killed by signal %d%s", sg,
                     sg == SIGSEGV ? " (a segmentation fault)" : sg == SIGABRT ? " (an abort)"
                     : sg == SIGBUS ? " (a bus error)" : "");
        }else snprintf(how, n, "ended with wait status %d", st);
        return 1;
    }
#endif
}

/* The exit-3 wrapper: the real program with exactly the API's arguments,
 * its whole record handed on, and then a non-zero exit of its own. */
static int write_exit3_wrapper(const char *wrap){
    char prog[1024];
    FILE *f = fopen(wrap, "w");
    if (!f) return 1;
    native_path(prog, sizeof prog, ias15_path);
#ifdef _WIN32
    fprintf(f, "@echo off\n\"%s\" %%*\nif errorlevel 1 exit /b 1\nexit /b 3\n", prog);
    fclose(f);
#else
    fprintf(f, "#!/bin/sh\n\"%s\" \"$@\" || exit 1\nexit 3\n", prog);
    fclose(f);
    chmod(wrap, 0755);
#endif
    return 0;
}

/* The record wrapper: no program, the API's arguments ignored, the file
 * `text` handed on as the record, and an exit of 0. */
static int write_record_wrapper(const char *wrap, const char *text){
    char nat[1100];
    FILE *f = fopen(wrap, "w");
    if (!f) return 1;
    native_path(nat, sizeof nat, text);
#ifdef _WIN32
    fprintf(f, "@echo off\ntype \"%s\"\nexit /b 0\n", nat);
    fclose(f);
#else
    fprintf(f, "#!/bin/sh\ncat \"%s\"\nexit 0\n", nat);
    fclose(f);
    chmod(wrap, 0755);
#endif
    return 0;
}

/* The value after `key ` on its own line of text, or NULL; the rest of the
 * text follows it, so a caller that prints it takes the line (line_of). */
static const char *field(const char *text, const char *key){
    const size_t k = strlen(key);
    for (const char *p = text; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (!strncmp(p, key, k) && p[k] == ' ') return p + k + 1;
    return NULL;
}
static const char *line_of(const char *text, const char *key, char *buf, size_t n){
    const char *v = field(text, key);
    size_t i = 0;
    if (!v) v = "?";
    while (v[i] && v[i] != '\n' && v[i] != '\r' && i + 1 < n){ buf[i] = v[i]; i++; }
    buf[i] = 0;
    return buf;
}

static void case_failure(int c){
    const char *name = FAIL_CASES[c].name;
    const int pid = (int)GATE_PID();
    char outp[1100], errp[1100], how[200] = "", recp[1100], probp[1100], api[2048] = "", prog_line[2048] = "";
    char echo[2048] = "", textp[1100] = "", want[1300] = "";
    char firstb[160];
    char *out, *err, *rtext;
    size_t olen = 0, elen = 0, rlen = 0;
    int crashed, reported, n_lines = 0, n_api = 0, n_prog = 0, n_echo = 0, echo_first = 0;
    int child = -1, rc = 0, ok = 1;
    unsigned long compared = 0, differ = 0, steps_done = 0;
    const char *prog_path;
    const int own = c >= FC_EMPTY && c <= FC_NODIR;      /* the call's own failure, not the program's */
    const int wrapped = c >= FC_EMPTY && c <= FC_VERBOSE;  /* a record wrapper runs, exit 0 */
    long samples = 0;
    const char *tail = NULL;

    printf("\n%s, in a child\n", FAIL_CASES[c].what);
    case_path[0] = 0;
    if (wrapped){
        FILE *f;
        snprintf(textp, sizeof textp, "%s/gate_subprocess_record_%d.txt", work_dir, pid);
#ifdef _WIN32
        snprintf(case_path, sizeof case_path, "%s/gate_subprocess_record_%d.cmd", work_dir, pid);
#else
        snprintf(case_path, sizeof case_path, "%s/gate_subprocess_record_%d.sh", work_dir, pid);
#endif
        f = fopen(textp, "w");
        if (!f || fputs(record_text(c), f) < 0 || fclose(f) || write_record_wrapper(case_path, textp)){
            printf("  FAIL %s: cannot write the wrapper %s or its record %s\n", name, case_path, textp);
            failures++; return;
        }
        {   /* cmd.exe runs a wrapper by its native path */
            char nat[1100];
            native_path(nat, sizeof nat, case_path);
            snprintf(case_path, sizeof case_path, "%s", nat);
        }
    }
    /* a directory never made: were one left there, the call would write
     * its problem and the case would FAIL by its line, by name */
    if (c == FC_NODIR)
        snprintf(case_path, sizeof case_path, "%s/gate_subprocess_nodir_%d", work_dir, pid);
    switch (c){
        case FC_MISSING:
            snprintf(case_path, sizeof case_path, "%s/gate_subprocess_absent_%d%s", work_dir, pid,
#ifdef _WIN32
                     ".exe"
#else
                     ""
#endif
                     );
            remove(case_path);
            break;
        case FC_ARTIFACT:
            snprintf(case_path, sizeof case_path, "%s/gate_subprocess_absent_%d.xclbin", work_dir, pid);
            remove(case_path);
            break;
        case FC_AFTER:
#ifdef _WIN32
            snprintf(case_path, sizeof case_path, "%s/gate_subprocess_exit3_%d.cmd", work_dir, pid);
#else
            snprintf(case_path, sizeof case_path, "%s/gate_subprocess_exit3_%d.sh", work_dir, pid);
#endif
            if (write_exit3_wrapper(case_path)){
                printf("  FAIL %s: cannot write the wrapper %s\n", name, case_path);
                failures++; return;
            }
            {   /* cmd.exe runs a wrapper by its native path */
                char nat[1100];
                native_path(nat, sizeof nat, case_path);
                snprintf(case_path, sizeof case_path, "%s", nat);
            }
            break;
        default: break;
    }
    /* the program the call runs, as its one line must name it */
    prog_path = (c == FC_MISSING || c == FC_AFTER) ? case_path : ias15_path;

    snprintf(outp, sizeof outp, "%s/gate_subprocess_child_%d.out", work_dir, pid);
    snprintf(errp, sizeof errp, "%s/gate_subprocess_child_%d.err", work_dir, pid);
    remove(outp); remove(errp);
    crashed = run_child(c, outp, errp, how, sizeof how);
    out = slurp(outp, &olen);
    err = slurp(errp, &elen);
    remove(outp); remove(errp);
    if (c == FC_AFTER || wrapped) remove(case_path);
    if (wrapped) remove(textp);

    /* what the call printed, passed on whole, and its lines counted */
    if (err && elen){
        for (const char *p = err; *p; p++) if (*p == '\n') n_lines++;
        if (err[elen - 1] != '\n') n_lines++;
        printf("    its stderr, %d line(s), passed on below:\n", n_lines);
        fflush(stdout);
        fputs(err, stderr);
        if (err[elen - 1] != '\n') fputc('\n', stderr);
        fflush(stderr);
        for (char *p = err; *p; ){
            char *e = p + strcspn(p, "\r\n");
            const char save = *e;
            *e = 0;
            if (!strncmp(p, "cft_rebound: ", 13)){ if (!n_api++) snprintf(api, sizeof api, "%s", p); }
            else if (!strncmp(p, "cft_rebound runs: ", 18)){
                if (!n_echo++){ snprintf(echo, sizeof echo, "%s", p); echo_first = !n_api; }
            }
            else if (!strncmp(p, "ias15_cft: ", 11)){ if (!n_prog++) snprintf(prog_line, sizeof prog_line, "%s", p); }
            p = save ? e + 1 : e;
            if (save == '\r' && *p == '\n') p++;
        }
    }else printf("    its stderr: nothing\n");

    if (out){
        const char *v;
        if ((v = field(out, "pid")))   child = atoi(v);
        if ((v = field(out, "rc")))    rc = atoi(v);
        if ((v = field(out, "bytes"))) sscanf(v, "%lu %lu", &compared, &differ);
        if ((v = field(out, "steps_done"))) steps_done = strtoul(v, NULL, 10);
    }

    /* the record the call left behind (it removes it only on success), and
     * the problem file it removes on every path it returns by */
    if (child > 0){
        const char *dir = c == FC_NODIR ? case_path : work_dir;
        snprintf(recp,  sizeof recp,  "%s/cft_rebound_%d.record",  dir, child);
        snprintf(probp, sizeof probp, "%s/cft_rebound_%d.problem", dir, child);
    }else recp[0] = probp[0] = 0;
    rtext = recp[0] ? slurp(recp, &rlen) : NULL;
    if (rtext){
        for (const char *p = rtext; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
            if (!strncmp(p, "sample ", 7)) samples++;
        tail = strstr(rtext, "# steps_done=");
    }
    printf("    its record: %s", !rtext ? "none" : !rlen ? "an empty file" : "");
    if (rtext && rlen){
        if (tail) printf("%ld sample line(s) and its trailer, steps_done=%ld", samples, atol(tail + 13));
        else printf("%ld sample line(s) and no trailer", samples);
    }
    printf("\n");

    /* the call's own outcome, where the child lived to report it */
    reported = !crashed && out && child > 0 && field(out, "rc");
    if (crashed){
        printf("  FAIL %s: the call crashed its caller: the child %s,\n"
               "       where it must return non-zero with r untouched (include/cft_rebound.h)\n", name, how);
        failures++; ok = 0;
    }else if (!reported){
        printf("  FAIL %s: the child exited 0 and reported nothing\n", name);
        failures++; ok = 0;
    }
    /* the echo: one, first, naming the program, with opt.verbose set; none
     * without it. Its own prefix, so a failure's one line is still one. */
    if (c == FC_VERBOSE){
        if (n_echo != 1 || !echo_first || !strstr(echo, case_path)){
            printf("  FAIL %s: %d line(s) begin \"cft_rebound runs: \", where one must, first, naming\n"
                   "       the program %s: \"%.300s\"\n", name, n_echo, case_path, echo);
            failures++; ok = 0;
        }
    }else if (n_echo){
        printf("  FAIL %s: the command echoed without opt.verbose: \"%.300s\"\n", name, echo);
        failures++; ok = 0;
    }
    /* the call removes its problem file on every path it returns by */
    if (reported && probp[0]){
        FILE *pf = fopen(probp, "r");
        if (pf){
            fclose(pf);
            printf("  FAIL %s: the call returned and left its problem file %s\n", name, probp);
            failures++; ok = 0;
        }
    }
    if (c == FC_CONTROL){
        if (reported){
            const char *tb = field(out, "t_bits");
            const int t_ok = tb && !strncmp(tb, "4028000000000000", 16);   /* 12.0 */
            if (rc != 0){ printf("  FAIL %s: the call returned %d\n", name, rc); failures++; ok = 0; }
            if (!differ){
                printf("  FAIL %s: r is unchanged after %d steps: the comparison the other cases rely on\n"
                       "       saw nothing\n", name, CONTROL_STEPS);
                failures++; ok = 0;
            }
            if (!t_ok || steps_done != CONTROL_STEPS){
                printf("  FAIL %s: t bits %.16s and steps_done %lu, where 12 steps of 1 make t = 12\n",
                       name, tb ? tb : "?", steps_done);
                failures++; ok = 0;
            }
        }
        if (n_api){ printf("  FAIL %s: %d cft_rebound: line(s) from a call that succeeded\n", name, n_api); failures++; ok = 0; }
        if (ok)
            printf("  ok   %s: rc 0, %d steps, t = 12 bit for bit, and r changed in %lu of the %lu\n"
                   "       bytes compared, the first %s: the comparison sees a change\n",
                   name, CONTROL_STEPS, differ, compared, line_of(out, "first", firstb, sizeof firstb));
    }else{
        /* rc and r where the child reported them; its stderr and the
         * program's record whether or not it lived */
        int api_ok, exact = 1;
        if (own){
            /* the call's own failure: the line its path prints, in full
             * where nothing in it varies but the paths */
            switch (c){
                case FC_EMPTY:
                case FC_VERBOSE:  snprintf(want, sizeof want, "cft_rebound: no record in %s", recp); break;
                case FC_SHORT:    snprintf(want, sizeof want, "cft_rebound: record has %d fields, expected %d",
                                           SHORT_WORDS, KEPLER_WORDS); break;
                case FC_LONG:     snprintf(want, sizeof want, "cft_rebound: record has %d fields, expected %d",
                                           LONG_WORDS, KEPLER_WORDS); break;
                case FC_BADHEX:   snprintf(want, sizeof want, "cft_rebound: cannot read \"%s\" from the record",
                                           BAD_WORD); break;
                case FC_NEGATIVE: snprintf(want, sizeof want, "cft_rebound: nsteps must not be negative"); break;
                case FC_REFUSED:  snprintf(want, sizeof want, "cft_rebound: r->additional_forces is not supported");
                                  exact = 0; break;
                case FC_LONGCMD:  snprintf(want, sizeof want, "cft_rebound: the command line would not fit in ");
                                  exact = 0; break;
                default:          snprintf(want, sizeof want, "cft_rebound: cannot write %s", probp); break;
            }
            api_ok = n_api == 1 && recp[0]
                  && (exact ? !strcmp(api, want) : !strncmp(api, want, strlen(want)));
        }else
            api_ok = n_api == 1 && strstr(api, prog_path) && strstr(api, " failed: it ")
                  && recp[0] && strstr(api, recp);
        if (reported && rc == 0){ printf("  FAIL %s: the call returned 0\n", name); failures++; ok = 0; }
        if (reported && differ){
            printf("  FAIL %s: r changed in %lu of %lu bytes, the first %s; the header promises\n"
                   "       it untouched\n", name, differ, compared, line_of(out, "first", firstb, sizeof firstb));
            failures++; ok = 0;
        }
        if (!api_ok && own){
            printf("  FAIL %s: %d stderr line(s) begin \"cft_rebound: \", where one must, %s\n"
                   "       \"%s\": \"%.300s\"\n", name, n_api, exact ? "and be" : "beginning", want, api);
            failures++; ok = 0;
        }else if (!api_ok){
            printf("  FAIL %s: %d stderr line(s) begin \"cft_rebound: \", where one must, naming the\n"
                   "       program %s and the record %s: \"%.300s\"\n", name, n_api, prog_path, recp, api);
            failures++; ok = 0;
        }
        if (own && n_prog){
            printf("  FAIL %s: no program runs in this case, and \"%s\" was printed\n", name, prog_line);
            failures++; ok = 0;
        }
        /* the call's own failure: its stderr is the call's alone, and the
         * whole of it is held, not only the lines that begin "cft_rebound: " */
        if (own && n_lines != (c == FC_VERBOSE ? 2 : 1)){
            printf("  FAIL %s: %d stderr line(s) in all, where the call prints its one line%s and\n"
                   "       nothing else\n", name, n_lines, c == FC_VERBOSE ? ", after its echo," : "");
            failures++; ok = 0;
        }
        switch (c){
            case FC_MISSING:
                if (n_prog){ printf("  FAIL %s: the program never existed, and printed \"%s\"\n", name, prog_line); failures++; ok = 0; }
                if (rtext && (samples || tail)){ printf("  FAIL %s: a record with samples, from no program\n", name); failures++; ok = 0; }
                break;
            case FC_ARTIFACT:
                if (n_prog != 1 || strncmp(prog_line, "ias15_cft: cft_open(", 20) || !strstr(prog_line, case_path)){
                    printf("  FAIL %s: the program's refusal at open, naming %s, is not its one line: \"%s\"\n",
                           name, case_path, prog_line);
                    failures++; ok = 0;
                }
                if (samples || tail){ printf("  FAIL %s: the record has %ld sample line(s), from a refused open\n", name, samples); failures++; ok = 0; }
                break;
            case FC_MIDRUN:
                if (n_prog != 1 || !strstr(prog_line, " raised 0x")){
                    printf("  FAIL %s: the program's stop, a flag raised, is not its one line: \"%s\"\n", name, prog_line);
                    failures++; ok = 0;
                }
                if (samples != 1 || tail){
                    printf("  FAIL %s: the record has %ld sample line(s) and %s trailer, where a stop\n"
                           "       mid-run leaves its first sample and none\n", name, samples, tail ? "a" : "no");
                    failures++; ok = 0;
                }
                if (!strstr(api, "exited with status 3")){ printf("  FAIL %s: the line does not say the program's status, 3\n", name); failures++; ok = 0; }
                break;
            case FC_AFTER:
                if (n_prog){ printf("  FAIL %s: the program ran cleanly, and printed \"%s\"\n", name, prog_line); failures++; ok = 0; }
                if (samples != 2 || !tail || atol(tail + 13) != KEPLER_STEPS){
                    printf("  FAIL %s: the record is not the whole run of %d steps the wrapper handed on\n",
                           name, KEPLER_STEPS);
                    failures++; ok = 0;
                }
                if (!strstr(api, "exited with status 3")){ printf("  FAIL %s: the line does not say the wrapper's status, 3\n", name); failures++; ok = 0; }
                break;
            case FC_EMPTY:
            case FC_VERBOSE:
                if (!rtext || rlen){
                    printf("  FAIL %s: the record is %s, not the empty file the wrapper handed on\n",
                           name, rtext ? "not empty" : "not there");
                    failures++; ok = 0;
                }
                break;
            case FC_SHORT:
                if (samples != 1 || tail){
                    printf("  FAIL %s: the record has %ld sample line(s) and %s trailer, not the one short\n"
                           "       line and no trailer the wrapper handed on\n", name, samples, tail ? "a" : "no");
                    failures++; ok = 0;
                }
                break;
            case FC_LONG:
            case FC_BADHEX:
                if (samples != 1 || !tail || atol(tail + 13) != KEPLER_STEPS){
                    printf("  FAIL %s: the record is not the one line and trailer the wrapper handed on\n", name);
                    failures++; ok = 0;
                }
                break;
            case FC_NEGATIVE:
            case FC_REFUSED:
            case FC_LONGCMD:
            case FC_NODIR:
                if (rtext){
                    printf("  FAIL %s: the call returns before it runs anything, and left a record %s\n", name, recp);
                    failures++; ok = 0;
                }
                break;
            default: break;
        }
        if (ok && own){
            const char *did = c == FC_EMPTY   ? "the wrapper exited 0 and handed on an empty record"
                            : c == FC_SHORT   ? "the wrapper exited 0 and handed on one sample line, 9 words"
                            : c == FC_LONG    ? "the wrapper exited 0 and handed on a whole record, 27 words a line"
                            : c == FC_BADHEX  ? "the wrapper exited 0 and handed on a whole record, 21 words a line"
                            : c == FC_VERBOSE ? "and the command echoed before it, on its own prefix"
                            :                   "nothing ran, and no record or problem file is left";
            printf("  ok   %s: no crash, rc %d, r unchanged in all %lu bytes, one cft_rebound: line,\n"
                   "       \"%.150s%s\"; %s\n", name, rc, compared, api, strlen(api) > 150 ? "..." : "", did);
        }else if (ok){
            const char *did = c == FC_MISSING  ? "the program never ran"
                            : c == FC_ARTIFACT ? "the program refused the image at open, by its path"
                            : c == FC_MIDRUN   ? "the program wrote its first sample and stopped on a raised flag, no trailer"
                            :                    "a whole record of 10 steps was there, and not read";
            printf("  ok   %s: no crash, rc %d, r unchanged in all %lu bytes, one cft_rebound: line\n"
                   "       naming the program and its record; %s\n", name, rc, compared, did);
        }
    }
    free(out); free(err); free(rtext);
    if (recp[0]) remove(recp);
    if (probp[0]) remove(probp);      /* left only if the call never reached its cleanup */
}

/* The artifact case names its own image in place of the run's. In a run
 * pointed at a device (CFT_REBOUND_ARTIFACT set) that is not the device the
 * leg was pointed at, and under tools/check_gpu.py's witness the program's
 * software replay drops --artifact and succeeds where the refusal is the
 * case's own design. So it runs on the software backend, which every tier
 * of every host runs, and says so by name elsewhere. */
static void case_failures(void){
    const char *dev = getenv("CFT_REBOUND_ARTIFACT");
    printf("\nwhen the program fails: each way, in a child, so that a crash fails by name\n");
    for (int c = 0; c < FC_N; c++){
        if (c == FC_EMPTY)
            printf("\nwhen the call fails on its own: a record it cannot use after an exit of 0, and\n"
                   "the returns before it runs the program; each in a child, the line its path prints\n");
        if (c == FC_ARTIFACT && dev && dev[0]){
            printf("\n%s\n  --   %s: not run in a run pointed at a device (CFT_REBOUND_ARTIFACT=%s):\n"
                   "       it names its own image in place of the device's; the software backend runs it\n",
                   FAIL_CASES[c].what, FAIL_CASES[c].name, dev);
            continue;
        }
        case_failure(c);
    }
}

/* ------------------------------------------------------------------ */
int main(int argc, char **argv){
    const char *build_dir = NULL, *program = NULL;
    /* Which formats get a line past the old 64 KiB. One step of a
     * hundreds-of-bodies problem is this gate's whole cost, so `make check`
     * names all three and the cheaper tiers binary256's alone, which needs
     * the fewest bodies (the Makefile's legs). */
    const char *long_lines = "fp256";
    int child = -1;           /* section 4's case, in --failure-child mode (Windows) */
    /* Each line whole and in its place beside stderr, where section 4 passes
     * a child's on. Microsoft's C runtime takes _IOLBF as full buffering, so
     * on Windows nothing is buffered (round 6, R7c, item 36's reason). */
#ifdef _WIN32
    setvbuf(stdout, NULL, _IONBF, 0);
#else
    setvbuf(stdout, NULL, _IOLBF, 0);
#endif

    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "-v")) verbose = 1;
        else if (!strcmp(argv[i], "--build") && i + 1 < argc) build_dir = argv[++i];
        else if (!strcmp(argv[i], "--program") && i + 1 < argc) program = argv[++i];
        else if (!strcmp(argv[i], "--long-lines") && i + 1 < argc) long_lines = argv[++i];
        else if (!strcmp(argv[i], "--failure-child") && i + 2 < argc){
            /* run_child()'s, on Windows: a case's name, and its path or "-" */
            for (int c = 0; c < FC_N; c++) if (!strcmp(argv[i + 1], FAIL_CASES[c].name)) child = c;
            if (child < 0){ fprintf(stderr, "gate_subprocess: no case \"%s\"\n", argv[i + 1]); return 2; }
            snprintf(case_path, sizeof case_path, "%s", strcmp(argv[i + 2], "-") ? argv[i + 2] : "");
            i += 2;
        }
        else { fprintf(stderr, "usage: gate_subprocess [-v] [--build DIR] "
                               "[--program PATH] [--long-lines all|fp256|none]\n"); return 2; }
    }
    build_dir_arg = build_dir;
    program_arg = program;
    if (strcmp(long_lines, "all") && strcmp(long_lines, "fp256") && strcmp(long_lines, "none")){
        fprintf(stderr, "gate_subprocess: --long-lines is all, fp256 or none, not \"%s\"\n", long_lines);
        return 2;
    }

    /* The API finds the program through $CFT_REBOUND_IAS15 before it
     * tries the install path or PATH, so pointing it at the tree's own
     * build is one variable and needs no installed copy. */
    if (program || build_dir){
        static char buf[1024];
        if (program) snprintf(buf, sizeof buf, "CFT_REBOUND_IAS15=%s", program);
        else snprintf(buf, sizeof buf, "CFT_REBOUND_IAS15=%s/ias15_cft%s", build_dir,
#ifdef _WIN32
                      ".exe"
#else
                      ""
#endif
                      );
        putenv(buf);
    }
    /* the program the long-line wrapper runs: the one the API would */
    snprintf(ias15_path, sizeof ias15_path, "%s", cft_rebound_program_path(NULL));
    if (build_dir) work_dir = build_dir;

#ifdef _WIN32
    if (child >= 0){
        /* a crash ends this child with its status, never a dialog that waits */
        SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
        return failure_child(child);
    }
#else
    if (child >= 0){ fprintf(stderr, "gate_subprocess: --failure-child is Windows' (POSIX forks)\n"); return 2; }
#endif

    printf("gate_subprocess: the subprocess API against REBOUND's own ias15,\n"
           "                 one call per run, at every step criterion\n\n");

    case_modes("kepler",      kepler, 2,      0.05, 1e-9, 120);
    case_modes("pythagorean", pythagorean, 3, 0.01, 1e-9, 120);
    case_refusals();
    case_failures();
    /* Body counts with room over the measured thresholds of 505, 297 and
     * 162: case_long_line() fails rather than passes if one falls short. */
    if (!strcmp(long_lines, "all")){
        case_long_line(CFT_REBOUND_FP64, 520);
        case_long_line(CFT_REBOUND_FP128, 305);
    }
    if (strcmp(long_lines, "none")) case_long_line(CFT_REBOUND_FP256, 168);

    printf("\n");
    if (failures){ printf("gate_subprocess: %d FAILURES\n", failures); return 1; }
    printf("gate_subprocess: PASS\n");
    return 0;
}
