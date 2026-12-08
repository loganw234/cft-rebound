/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * IAS15 with every floating-point operation issued through libcft.
 *
 * This is a re-implementation of the integrator published in REBOUND's
 * src/integrator_ias15.c (Rein & Spiegel 2015; Everhart 1985; the PRS23
 * step criterion of Pham, Rein & Spiegel 2024) in which no C arithmetic
 * operator ever touches a floating-point value. Every add, multiply,
 * divide, square root, comparison and classification is a cft.h call at
 * one of binary64, binary128 or binary256, on libcft's software backend
 * or, given an artifact, on the tile - the same bits either way.
 *
 * THE SEQUENCE OF ROUNDINGS IS REBOUND'S. The order of every operation
 * follows integrator_ias15.c and gravity.c exactly: C evaluates
 * `b6*7.*h/9.` as ((b6*7)*h)/9 and the code below issues those three
 * roundings in that order, no FMA is ever used where REBOUND has a
 * product and a sum, and the pairwise-gravity accumulation adds each
 * particle's partners in the order REBOUND's half-N^2 loop visits them.
 * The reason is the gate: at binary64 this program must agree with
 * REBOUND's own IAS15 bit for bit (tools/check_equivalence.py), and only
 * then is raising the format a controlled experiment. Where REBOUND's
 * double literals are integers or dyadic rationals they are recreated
 * here from their definitions (binomial coefficients, (j+1)/(j+3), and
 * so on), not typed; where they are the Gauss-Radau constants they come
 * from src/ias15_constants.h, derived at 130 digits.
 *
 * ENSEMBLES. A problem file may hold E independent systems of N bodies
 * (`system NAME` lines, docs/ENSEMBLE.md). They are integrated in ONE
 * run with their coordinates side by side in every vector - 3NE lanes
 * for the predictor and corrector, E N(N-1)/2 lanes for the gravity -
 * so that a two-body problem, one pair on its own, becomes E pairs.
 * Every system keeps its own adaptive step, its own corrector exit and
 * its own accept/reject decision: the vectors are shared, the scalar
 * control is per system, and a system that has left the corrector (or
 * rejected its step, or finished its sample block) is masked by a
 * snapshot taken at that moment and restored after the shared vector
 * work, byte for byte. Elementwise arithmetic is per element, so the
 * gate is exact: an ensemble of E systems must reproduce, bit for bit,
 * the records of those E systems run one at a time (`--member k`,
 * tools/check_ensemble.py). What the shared vector costs is idle lanes
 * whenever the systems disagree about how many corrector passes they
 * need, reported as pc_lane_efficiency in the trailer.
 *
 * WHAT IS NOT MIRRORED: variational particles, MEGNO, velocity-dependent
 * forces, ghost boxes, the tree code, softening other than zero, and the
 * pre-2024 GLOBAL/INDIVIDUAL step criteria. None of those touch the
 * arithmetic of the scheme itself.
 *
 * TWO KNOBS ARE FORMAT-DEPENDENT BY NECESSITY. The predictor-corrector
 * loop stops when its error estimate falls under 1e-16, REBOUND's
 * "machine precision"; here that threshold is 1e-16 * 2^(53-p), i.e. the
 * same number of ulps in every format (--pc-tol-shift overrides the
 * exponent). And --cs augmented replaces Kahan's compensated add_cs()
 * with the exact error term of IEEE 754-2019 9.5's augmentedAddition.
 *
 * Usage:
 *   ias15_cft --format fp64|fp128|fp256 --problem FILE [--dt DT]
 *             [--epsilon EPS] [--steps N] [--sample K] [--cs kahan|augmented]
 *             [--pc-tol-shift S] [--max-iter M] [--trace-pc N]
 *             [--arith rebound|fma] [--engine loop|program] [--programs DIR]
 *             [--no-flag-abort] [--artifact PATH] [--dump-constants] [--quiet]
 *             [--member K] [--dt-file FILE] [--dt-out FILE]
 *             [--attempts-out FILE] [--run-key]
 *             [--softening S] [--min-dt M] [--adaptive-mode 0|1|2|3]
 *             [--probe] [--door-selftest] [--corrector-selftest]
 *             [--zonal-selftest]
 *             [--record-iters FILE | --replay-iters FILE]
 *   ias15_cft --version
 *
 * --version prints "ias15_cft (cft-rebound) <version>" and exits 0
 * (include/cft_rebound_version.h); every record's `# identity` line
 * begins cft_rebound=<version> as well.
 *
 * --zonal-selftest evaluates the J2 and J4 term and its potential at fixed
 * points on its own constants, a synthetic R with Saturn's J2 and J4 (it
 * reads no problem), every operation traced, and exits;
 * tools/check_zonal.py is its gate.
 * --door-selftest holds each route engine_routes() can open against the
 * route it replaces, and exits; tools/check_door.py is its gate.
 *
 * --record-iters writes the corrector's pass count for every system in
 * every step attempt; --replay-iters runs exactly those and computes
 * neither the predictor-corrector error nor the exit test. A replay's
 * record must be its recording's, byte for byte. --corrector-selftest
 * holds pc_error() on both of its routes against a reference, and exits.
 * tools/check_corrector.py is the gate of all three (ROUND3.md, P2).
 *
 * --attempts-out writes one system's every step attempt, rejected ones
 * included: the dt it tried and whether it was accepted, and last the dt
 * the run takes next. --dt-file reads that form back by its first line and
 * replays it, a recorded rejection taken as the run took it (it needs
 * --epsilon 0, as the accepted-steps form does). The run itself replays bit
 * for bit through that record alone, on its own exit test; its schedule is
 * refused there, the replay's key differing in epsilon and dt_file. A test
 * particle alone with the run's massive bodies takes the run's passes too,
 * from the run's schedule re-keyed for it: tools/extract_particle.py writes
 * the two, and tools/check_replay.py is their gate (ROUND4.md, P3).
 * --run-key prints a run's key and exits.
 *
 * --artifact opens a tile instead of the software backend; with no flag
 * the program falls back to $CFT_REBOUND_ARTIFACT, which is how the
 * whole gate suite reaches a card without any gate taking a flag.
 */
/* clock_gettime and CLOCK_MONOTONIC, for the per-category wall clock in
 * the trailer. Under -std=c99 glibc declares neither without a POSIX
 * feature macro, and mingw declares both regardless - which is exactly
 * how the instrumentation compiled clean on Windows and broke the Linux
 * build (2026-09-14). 200112L rather than 199309L: cft-fp256 found the
 * older value hides snprintf on Darwin. Before any header, because the
 * first one pulls the system headers in. */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif
#include "cft.h"
#include "ias15_constants.h"
#include "ias15_limits.h"
/* The version (include/cft_rebound_version.h), and the engine's own
 * header for the one declaration both builds share, the identity's
 * (ias15_engine_identity()). */
#include "cft_rebound_version.h"
#include "ias15_engine.h"
/* Gravity's sequencer programs, compiled in (ROUND3.md, P1): the library
 * half loads nothing from disk, and gravity runs as programs in both
 * halves. Generated into build/ by tools/embed_programs.py from
 * programs/gravity-*.cfta; the Makefile puts build/ on the include path. */
#include "gravity_images.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <time.h>
#include <errno.h>

/* ------------------------------------------------------------------ */
/* The device, the format, and the accounting                          */
/* ------------------------------------------------------------------ */
static cft_device *dev;
static cft_format  F;

/* What the opened device carries, checked against what the run asked
 * for, BEFORE anything is issued. libcft already refuses an absent
 * format (cft_run answers CFT_ERR_UNSUPPORTED from CAPS[3:0], and the
 * tile itself would refuse with STATUS[3] if asked), but that refusal
 * arrives at the first operation as a bare status with no sentence -
 * die() would print "fma: operation or format not available on this
 * device ()", which names neither the artifact, nor what it does
 * carry, nor what was asked. A bitstream built without a rung
 * (docs/BITSTREAM.md: the f128 image has no binary256) is a
 * deliberate product, so its refusal is written out in full, once, at
 * open. eng_err holds the sentence for the library path, where there
 * is no stderr to own. */
static char eng_err[640];

/* A path or a user's word in a sentence, so that the sentence fits
 * REBOUND's message store whole at any length (round 6, R7): a path's
 * last characters, which name the file, after "..." when it is longer;
 * tools/check_refusals.py holds every sentence to the store at its
 * widest. The text goes into the sentence as "%s%.NNs" with
 * cut_mark(p, NN) and cut_tail(p, NN). */
static const char *cut_mark(const char *p, size_t nn){ return p && strlen(p) > nn ? "..." : ""; }
static const char *cut_tail(const char *p, size_t nn){
    const size_t l = p ? strlen(p) : 0;
    return !p ? "" : l > nn ? p + (l - nn) : p;
}

static int engine_check_format(const char *artifact){
    cft_caps c;
    char have[64] = "";
    int f;
    memset(&c, 0, sizeof c);
    c.struct_size = sizeof c;
    if (cft_get_caps(dev, &c) != CFT_OK){
        const char *a = artifact ? artifact : "the software backend";
        snprintf(eng_err, sizeof eng_err, "cft_get_caps() failed on %s%.48s: %.160s",
                 cut_mark(a, 48), cut_tail(a, 48), cft_last_error());
        return -1;
    }
    if (cft_supports(dev, CFT_FMA, F)) return 0;
    for (f = 0; f < 4; f++)
        if (c.format_mask & (1u << f)){
            size_t l = strlen(have);
            snprintf(have + l, sizeof have - l, "%s%s", l ? " " : "",
                     cft_format_name((cft_format)f));
        }
    /* The image's caps, tiles and contract are --probe's to print; the
     * sentence says what it carries, what was asked, and what to do, in
     * REBOUND's message store whole (round 6, R7). "and this run asked
     * for" stays word for word: hw/cardday-round3.sh greps for it. */
    {
        const char *a = artifact ? artifact : "the software backend";
        snprintf(eng_err, sizeof eng_err,
                 "%s%.40s carries %.24s and this run asked for %s, so nothing was computed. "
                 "Run at a format it carries, or on an image that carries %s; `ias15_cft "
                 "--probe` lists an image's formats.",
                 cut_mark(a, 40), cut_tail(a, 40), have[0] ? have : "no format",
                 cft_format_name(F), cft_format_name(F));
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The door to the calls the library added for this port               */
/* ------------------------------------------------------------------ */
/* ABI 0.12 to 0.14 added three ways of issuing a call that this port
 * asked for and has never used (docs/HARDWARE.md's asks; ROUND3.md, P0):
 *   - an operand that is ONE element applied to the whole run
 *     (scalar_mask);
 *   - operands read through an index table (idx_*);
 *   - a reduction that restarts every seg elements (cft_reduce_seg).
 *
 * Each sits behind a capability bit. Each also has an older route that
 * the contract makes give the same bits. For the first two, that route
 * is what the port does today: the broadcast vector and the host's
 * gather. For the third it is one cft_reduce per segment, which is
 * cft_reduce_seg's definition. The port has never reduced on the device
 * at all; today's pc_error() loops on the host.
 *
 * So each family is decided here, once, at open, for the program and
 * the library half alike:
 *   - unset, empty or auto: by the device's bit, in cft_caps.seq_features,
 *     unless the family is OPT-IN (route_def[].opt_in). auto leaves an
 *     opt-in family off even where the device publishes its bit, and says
 *     so as by=opt_in; a bit that is missing is still by=absent, and one
 *     hidden by=hidden. Gravity's two switches, indexed and pair_gather,
 *     are opt-in (ROUND3.md, P1). Measured on the rev8a tile on 2026-11-02
 *     (lead.md, 16:55): the same bits in all four combinations, but each
 *     made a step 22-40% slower at 64 to 512 bodies, and both together
 *     47-74%. Under auto a card publishing CFT_SEQ_FEAT_INDEXED would
 *     have taken both, so the owner made them opt-in. The reduce_seg family
 *     is opt-in too. Measured on the same tile on 2026-11-06 (lead.md,
 *     09:06): the same bits, and the device's exit test slower than the
 *     host's loop on all 12 rows of the bench, by a few percent. The scalar
 *     family (ROUND3.md, P5) measured neutral there (lead.md, 11:15). So
 *     today auto takes none of the four, and a family leaves this list
 *     when a card measures it winning;
 *   - CFT_REBOUND_ROUTE_<NAME>=off takes today's route whatever the
 *     device publishes. That is the fallback's own gate.
 *   - CFT_REBOUND_ROUTE_<NAME>=on demands the new route, and is how an
 *     opt-in family is taken. On a device without the bit it is REFUSED
 *     by name, never quietly fallen back.
 *   - CFT_REBOUND_HIDE_FEATURES=<name>[,<name>] makes the device look as
 *     if it lacked a bit. The software backend publishes every bit, so
 *     this test-only hook is what lets the fallback and the refusal run
 *     in the suite at all.
 *
 * Every call and every fallback is counted and printed on a `# route`
 * line of the trailer. The trailer is a comment, and no record
 * comparison reads comments. Without the line, a card run that took the
 * fallback would pass every gate looking like one that did not. */
enum { ROUTE_SCALAR, ROUTE_INDEXED, ROUTE_REDUCE_SEG, ROUTE_PAIR_GATHER, N_ROUTES };
static const struct {
    const char *name, *env;      /* the trailer's name, and its variable */
    uint32_t bit;                /* in cft_caps.seq_features */
    const char *bit_name;
    int opt_in;                  /* auto leaves it off, by=opt_in (above) */
} route_def[N_ROUTES] = {
    { "scalar",     "CFT_REBOUND_ROUTE_SCALAR",     CFT_SEQ_FEAT_SCALAR,  "CFT_SEQ_FEAT_SCALAR (CAPS2[7], ABI 0.12)", 1 },
    { "indexed",    "CFT_REBOUND_ROUTE_INDEXED",    CFT_SEQ_FEAT_INDEXED, "CFT_SEQ_FEAT_INDEXED (CAPS2[9], ABI 0.14)", 1 },
    { "reduce_seg", "CFT_REBOUND_ROUTE_REDUCE_SEG", CFT_FEAT_REDUCE_SEG,  "CFT_FEAT_REDUCE_SEG (CAPS2[8], ABI 0.13)", 1 },
    /* Gravity's second switch (ROUND3.md, P1): who gathers the pair
     * program's six inputs, the device through a table or the host. The
     * first is `indexed`, which carries gravity's accumulate fold. The two
     * share one bit, so hiding either name hides both. Both are opt-in. */
    { "pair_gather", "CFT_REBOUND_ROUTE_PAIR_GATHER", CFT_SEQ_FEAT_INDEXED, "CFT_SEQ_FEAT_INDEXED (CAPS2[9], ABI 0.14)", 1 },
};
static int route_on[N_ROUTES];           /* this run takes the new route */
static int route_have[N_ROUTES];         /* the device publishes it, unhidden */
static const char *route_by[N_ROUTES];   /* device, opt_in, absent, hidden or forced */
static unsigned long long route_calls[N_ROUTES], route_fallbacks[N_ROUTES];

/* The routes' names, or their variables, joined for a sentence. Built
 * from route_def[], never typed into a message. */
static const char *route_list(int env){
    static char buf[2][256];
    char *b = buf[env != 0];
    b[0] = 0;
    for (int r = 0; r < N_ROUTES; r++){
        size_t l = strlen(b);
        snprintf(b + l, sizeof buf[0] - l, "%s%s", r == 0 ? "" : r == N_ROUTES - 1 ? " and " : ", ",
                 env ? route_def[r].env : route_def[r].name);
    }
    return b;
}

/* The environment, to find a variable that only looks like a route's. */
#if defined(_WIN32)
#define DOOR_ENVIRON _environ
#else
extern char **environ;
#define DOOR_ENVIRON environ
#endif

static int engine_routes(const char *artifact){
    const char *dname = artifact ? artifact : "the software backend";
    const char *hide = getenv("CFT_REBOUND_HIDE_FEATURES");
    uint32_t hidden = 0;
    cft_caps c;
    memset(&c, 0, sizeof c);
    c.struct_size = sizeof c;
    if (cft_get_caps(dev, &c) != CFT_OK){
        snprintf(eng_err, sizeof eng_err, "cft_get_caps() failed on %s%.48s: %.160s",
                 cut_mark(dname, 48), cut_tail(dname, 48), cft_last_error());
        return -1;
    }
    /* A variable that looks like one of the door's but is not is refused
     * by name. A typo would otherwise leave its route on auto with no
     * sign of it. On a device without the bit, "indexed against dense"
     * would then compare dense against dense (V0, 2026-10-31).
     *
     * The prefix is matched without case, because Windows' getenv()
     * ignores case, and the whole name must then match exactly. */
    for (char **e = DOOR_ENVIRON; e && *e; e++){
        static const char *const pre[] = { "CFT_REBOUND_ROUTE_", "CFT_REBOUND_HIDE" };
        size_t l = strcspn(*e, "=");
        for (int q = 0; q < 2; q++){
            size_t k, pl = strlen(pre[q]);
            int r, known = 0;
            for (k = 0; k < pl && k < l; k++){
                char ch = (*e)[k];
                if (ch >= 'a' && ch <= 'z') ch = (char)(ch - 'a' + 'A');
                if (ch != pre[q][k]) break;
            }
            if (k < pl) continue;
            if (q == 1) known = l == strlen("CFT_REBOUND_HIDE_FEATURES") && !strncmp(*e, "CFT_REBOUND_HIDE_FEATURES", l);
            for (r = 0; q == 0 && r < N_ROUTES; r++)
                if (strlen(route_def[r].env) == l && !strncmp(*e, route_def[r].env, l)) known = 1;
            if (!known){
                char nm[48];
                snprintf(nm, sizeof nm, "%.*s", (int)(l < sizeof nm - 1 ? l : sizeof nm - 1), *e);
                snprintf(eng_err, sizeof eng_err, "%.47s%s is not one of the door's variables: "
                         "CFT_REBOUND_ROUTE_ and a route in capitals (%s), or CFT_REBOUND_HIDE_FEATURES, "
                         "exactly, case included",
                         nm, l > sizeof nm - 1 ? "..." : "", route_list(0));
                return -1;
            }
        }
    }
    for (const char *p = hide ? hide : ""; *p; ){
        size_t l = strcspn(p, ",");
        int r;
        for (r = 0; r < N_ROUTES; r++)
            if (strlen(route_def[r].name) == l && !strncmp(p, route_def[r].name, l)) break;
        if (l && r == N_ROUTES){
            char nm[48];
            snprintf(nm, sizeof nm, "%.*s", (int)(l < sizeof nm - 1 ? l : sizeof nm - 1), p);
            snprintf(eng_err, sizeof eng_err, "CFT_REBOUND_HIDE_FEATURES names \"%.47s%s\", which is not a "
                     "route: the routes are %s", nm, l > sizeof nm - 1 ? "..." : "", route_list(0));
            return -1;
        }
        if (l) hidden |= route_def[r].bit;
        p += l;
        if (*p == ',') p++;
    }
    for (int r = 0; r < N_ROUTES; r++){
        const char *want = getenv(route_def[r].env);
        int hid = (hidden & route_def[r].bit) != 0;
        route_have[r] = (c.seq_features & route_def[r].bit) && !hid;
        if (!want || !want[0] || !strcmp(want, "auto")){
            /* an opt-in family is off unless asked for, bit or no bit */
            route_on[r] = route_have[r] && !route_def[r].opt_in;
            route_by[r] = route_have[r] ? (route_def[r].opt_in ? "opt_in" : "device") : hid ? "hidden" : "absent";
        }else if (!strcmp(want, "off")){
            route_on[r] = 0; route_by[r] = "forced";
        }else if (!strcmp(want, "on")){
            if (!route_have[r]){
                snprintf(eng_err, sizeof eng_err, "%s=on asks for the %s route, and %s%.32s does not publish %s%s. "
                         "Refused, as the other route was not asked for.",
                         route_def[r].env, route_def[r].name, cut_mark(dname, 32), cut_tail(dname, 32),
                         route_def[r].bit_name, hid ? " (hidden)" : "");
                return -1;
            }
            route_on[r] = 1; route_by[r] = "forced";
        }else{
            snprintf(eng_err, sizeof eng_err, "%s=%.47s%s: expected on, off or auto", route_def[r].env, want,
                     strlen(want) > 47 ? "..." : "");
            return -1;
        }
    }
    return 0;
}

/* What the producer says it ran on (cft-fp256 docs/CERTIFICATES.md,
 * "Identity"): the library build and, where the device answers, the
 * image. It is read once at open, printed as the record's `# identity`
 * line, and handed to the archive (ROUND3.md, P3). An audit reports
 * both as stated and never as checked: every conforming build computes
 * the same bits, so the bits cannot say which build made them. The
 * software backend and a remote handle refuse cft_get_image_id by name,
 * and that refusal is recorded as "none", not as an error. */
static const char  *eng_build_id;
static cft_image_id eng_image;
static int          eng_have_image;
/* And the words both entry points print, formatted here and nowhere else
 * (round 6, R1; src/ias15_engine.h, ias15_engine_identity()): the
 * program's `# identity` line and the drop-in's state->identity were two
 * formatters until then, which differed at the edges - only the shim cut
 * at 512 bytes and only the shim mapped a missing build id to "unknown".
 * Both guards are kept, here. */
static char   eng_identity[IAS15_ENGINE_IDENTITY_MAX];
static size_t eng_identity_bytes;     /* with the terminator; 0 until formatted */
static void identity_put(size_t *n, const char *s, int commas){
    for (; *s && *n + 1 < sizeof eng_identity; s++)
        eng_identity[(*n)++] = (commas && *s == ' ') ? ',' : *s;
    eng_identity[*n] = '\0';
}
static void engine_identity(void){
    char part[96];
    size_t n = 0;
    eng_build_id = cft_build_id();
    memset(&eng_image, 0, sizeof eng_image);
    eng_image.struct_size = sizeof eng_image;
    eng_have_image = cft_get_image_id(dev, &eng_image) == CFT_OK;
    identity_put(&n, "cft_rebound=" CFT_REBOUND_VERSION " libcft_build=", 0);
    identity_put(&n, eng_build_id ? eng_build_id : "unknown", 1);
    if (eng_have_image){
        identity_put(&n, " image_sha256=", 0);
        for (int i = 0; i < 32; i++){
            snprintf(part, sizeof part, "%02x", (unsigned)eng_image.sha256[i]);
            identity_put(&n, part, 0);
        }
        snprintf(part, sizeof part, " image_bytes=%llu image_version=0x%x",
                 (unsigned long long)eng_image.image_bytes, (unsigned)eng_image.version);
        identity_put(&n, part, 0);
    }else identity_put(&n, " image=none", 0);
    eng_identity_bytes = n + 1;
}
const char *ias15_engine_identity(size_t *bytes){
    if (bytes) *bytes = eng_identity_bytes;
    return eng_identity_bytes ? eng_identity : NULL;
}

#ifndef IAS15_CFT_LIBRARY
/* --probe: the device's own word on itself, for a reader deciding
 * which image to load - one line per fact, nothing computed. The
 * standalone program's alone: the library has no stdout to own. */
static void probe_device(const char *artifact){
    cft_caps c;
    int f;
    memset(&c, 0, sizeof c);
    c.struct_size = sizeof c;
    printf("artifact: %s\n", artifact ? artifact : "(software backend)");
    if (cft_get_caps(dev, &c) != CFT_OK){
        printf("cft_get_caps: failed: %s\n", cft_last_error());
        return;
    }
    printf("backend: %s\ntiles: %u\ncontract: 0x%08x\nformats:", c.backend,
           (unsigned)c.tiles, (unsigned)c.device_version);
    for (f = 0; f < 4; f++)
        if (c.format_mask & (1u << f)) printf(" %s", cft_format_name((cft_format)f));
    printf("\nformat_mask: 0x%x\n", (unsigned)(c.format_mask & 0xFu));
    printf("supports %s: %s\n", cft_format_name(F),
           cft_supports(dev, CFT_FMA, F) ? "yes" : "NO - a run at this format is refused by name");
    printf("max_deposits: %lu\nmax_insns: %lu\nmax_consts: %lu\nmax_scratch: %lu\n"
           "seq_features: 0x%lx\nbuffers_resident: %d\n",
           (unsigned long)c.max_deposits, (unsigned long)c.max_insns,
           (unsigned long)c.max_consts, (unsigned long)c.max_scratch,
           (unsigned long)c.seq_features, (int)c.buffers_resident);
    /* The device's own word, so CFT_REBOUND_HIDE_FEATURES does not
     * apply here. */
    for (int r = 0; r < N_ROUTES; r++)
        printf("route %s: %s %s\n", route_def[r].name, route_def[r].bit_name,
               (c.seq_features & route_def[r].bit) ? "published" : "NOT published - today's route only");
}
#endif /* !IAS15_CFT_LIBRARY */
static int         FI;          /* 0 fp64, 1 fp128, 2 fp256 */
static size_t      ESZ;
static uint32_t    flags_union;
static int         flag_abort = 1;
static unsigned long long ncalls, ncalls_divsqrt;

/* Where a step's wall clock goes, by category - the measurement that
 * decides which of residency, call count and the gather is the wall
 * (docs/HARDWARE.md, "Moving the state onto the card"). Every library
 * call is timed and bucketed, gravity() is timed inclusively, and the
 * bytes each call presents to the library are summed as what a staged
 * backend would move: operands in, results out, at the format's width.
 * Wall time rather than clock(), because on a device the wait is the
 * point. Appended to the trailer as key=value; nothing else changes. */
static unsigned long long ncalls_program, nbytes_staged;
static double t_program, t_elem, t_divsqrt, t_gravity;
/* Segmented reductions, through the door's vreduce_seg() alone. Nothing
 * else in the engine reduces (2026-10-31). */
static double t_reduce;
/* Inside gravity(), split four ways so its inclusive time can be read
 * as host byte-copies (the pair gathers and the accumulate's scatter),
 * the accumulate half as a whole, the library calls it issues, and the
 * divide and square root among them. patch_profile.py's split points,
 * 2026-09-10, made permanent. */
static int in_gravity;
static double t_g_copy, t_g_accum, t_g_lib, t_g_divsqrt;
static double now_s(void){
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + 1e-9 * (double)ts.tv_nsec;
}

static void die(const char *fmt, ...){
    va_list ap; va_start(ap, fmt);
    fprintf(stderr, "ias15_cft: ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    exit(3);
}

#define CERT_FLAGS (CFT_FLAG_INVALID | CFT_FLAG_DIVBYZERO | CFT_FLAG_OVERFLOW | CFT_FLAG_UNDERFLOW)

/* Which of those actually stop the run. CERT_FLAGS until the step
 * criterion is known, then narrowed for the two that raise some of
 * them by design - see the note at dtnew_legacy() and where this is
 * set, after the arguments are parsed. */
static uint32_t cert_flags = CERT_FLAGS;

static void note(cft_status st, uint32_t fl, const char *what){
    ncalls++;
    if (st != CFT_OK) die("%s: %s (%s)", what, cft_strerror(st), cft_last_error());
    flags_union |= fl;
    if (flag_abort && (fl & cert_flags))
        die("%s raised 0x%02x - this workload can only raise inexact; invalid, "
            "divide-by-zero, overflow or underflow means the integration or the "
            "port is wrong (pass --no-flag-abort to continue anyway)", what, fl);
}

typedef unsigned char *V;
#define E(v, i) ((v) + (size_t)(i) * ESZ)

/* A capacity floor for every allocation, used only by the REBOUND shim
 * (IAS15_CFT_LIBRARY, src/reb_integrator_cft.c). REBOUND lets a user add
 * particles between steps, and several of the step's scratch vectors are
 * allocated lazily at their first call and never resized; sizing every
 * allocation for the largest body count the run may reach is what makes
 * a later resize safe without touching one line of the arithmetic. It is
 * 0 in the standalone program, where N is fixed by the problem file, so
 * there every allocation is exactly the size it always was. */
static size_t cap_elems;

static V valloc(size_t n){
    if (n < cap_elems) n = cap_elems;
    V v = calloc(n ? n : 1, ESZ);
    if (!v) die("out of memory");
    return v;
}
/* the same capacity floor for the one-byte class arrays */
static void *cbytes(size_t n){
    if (n < cap_elems) n = cap_elems;
    void *p = malloc(n ? n : 1);
    if (!p) die("out of memory");
    return p;
}

/* ------------------------------------------------------------------ */
/* Elementwise operations. d may alias any input (cft_run's rule).      */
/* ------------------------------------------------------------------ */
static void vfma(V d, const V a, const V b, const V c, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 4; cft_status st = cft_run(dev, CFT_FMA, F, CFT_RNE, a, b, c, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "fma"); }
static void vadd(V d, const V a, const V c, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 3; cft_status st = cft_run(dev, CFT_ADD, F, CFT_RNE, a, NULL, c, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "add"); }
static void vsub(V d, const V a, const V c, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 3; cft_status st = cft_run(dev, CFT_SUB, F, CFT_RNE, a, NULL, c, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "sub"); }
static void vcopysign(V d, const V a, const V b, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 3; cft_status st = cft_run(dev, CFT_COPYSIGN, F, CFT_RNE, a, b, NULL, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "copysign"); }
static void vmul(V d, const V a, const V b, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 3; cft_status st = cft_run(dev, CFT_MUL, F, CFT_RNE, a, b, NULL, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "mul"); }
static void vneg(V d, const V a, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 2; cft_status st = cft_run(dev, CFT_NEG, F, CFT_RNE, a, NULL, NULL, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "neg"); }
static void vabs(V d, const V a, size_t n){
    uint32_t fl = 0; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 2; cft_status st = cft_run(dev, CFT_ABS, F, CFT_RNE, a, NULL, NULL, d, n, &fl, NULL); { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; } note(st, fl, "abs"); }
static void vdiv(V d, const V a, const V b, size_t n){
    uint32_t fl = 0; ncalls_divsqrt++; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 3; cft_status st = cft_div(dev, F, CFT_RNE, a, b, d, n, &fl, NULL); { double _d = now_s() - _t0; t_divsqrt += _d; if (in_gravity){ t_g_lib += _d; t_g_divsqrt += _d; } } note(st, fl, "div"); }
static void vsqrt(V d, const V a, size_t n){
    uint32_t fl = 0; ncalls_divsqrt++; double _t0 = now_s(); nbytes_staged += (unsigned long long)n * ESZ * 2; cft_status st = cft_sqrt(dev, F, CFT_RNE, a, d, n, &fl, NULL); { double _d = now_s() - _t0; t_divsqrt += _d; if (in_gravity){ t_g_lib += _d; t_g_divsqrt += _d; } } note(st, fl, "sqrt"); }
static void vclass(uint8_t *cls, const V a, size_t n){
    ncalls++; cft_status st = cft_class(dev, F, a, cls, n);
    if (st != CFT_OK) die("class: %s", cft_strerror(st)); }
static void vaugadd(V r, V e, const V a, const V b, size_t n){
    uint32_t fl = 0; cft_status st = cft_augmented_add(dev, F, a, b, r, e, n, &fl); note(st, fl, "augmented_add"); }

/* ------------------------------------------------------------------ */
/* The door's wrappers. Each takes its route where engine_routes()      */
/* put it, or today's route, which gives the same bits by the contract. */
/* ------------------------------------------------------------------ */
/* vrun_k() carries the integration's constant operands where the scalar
 * route is on (ROUND3.md, P5; vmulk() and its kin, below, take today's call
 * where it is off), and vreduce_seg() the corrector's maximum (P2). Only
 * --door-selftest calls vrun_ix(): gravity gathers through vprog_ix()
 * instead (P1). So the library half would warn that it is unused, and it
 * keeps its DOOR_UNUSED until a call lands.
 *
 * Each counts as ONE call in ncalls, whichever route carries it: calls=
 * in the trailer is the integrator's operation count, and it has to
 * compare equal between a card that lacks a bit and a backend that has
 * it. The route line says which route ran. */
#if defined(__GNUC__)
#define DOOR_UNUSED __attribute__((unused))
#else
#define DOOR_UNUSED
#endif

/* Scratch for today's route, one per operand position: the broadcast
 * or gathered operand it needs. It grows and never shrinks. */
static V door_buf[3];
static size_t door_cap[3];
static V door_scratch(int k, size_t n){
    if (door_cap[k] < n){
        free(door_buf[k]);
        door_buf[k] = calloc(n ? n : 1, ESZ);
        if (!door_buf[k]) die("out of memory");
        door_cap[k] = n;
    }
    return door_buf[k];
}

/* d = op(a, b, c) over n elements. Each bit of smask (0 a, 1 b, 2 c,
 * as cft_elem_args) marks an operand that is ONE element applying to
 * every element of the run. This goes through cft_run_ex where the
 * scalar route is on: asked for by CFT_REBOUND_ROUTE_SCALAR=on, on a
 * device publishing CFT_SEQ_FEAT_SCALAR, since the family is opt-in
 * (engine_routes()). Otherwise each such operand is broadcast into
 * scratch and the run is today's cft_run: the same bits, because the
 * contract defines a scalar operand as element 0 applied to the whole
 * run. Timed and counted as the elementwise call it is.
 *
 * A scalar is read ONCE, before any element is written: it is copied
 * first, on both routes. If d overlapped it, the two routes would
 * otherwise disagree. libcft's software backend reads element 0 again
 * after writing it (cft-fp256 host/src/device.c, 2068-2086), while
 * today's route broadcasts first. V0 measured 3,838 to 4,095 of 4,096
 * lanes differing on 2026-10-31, and nothing refused the call. */
static void vrun_k(cft_op op, V d, const V a, const V b, const V c, size_t n,
                   uint32_t smask, const char *what){
    V in[3] = { a, b, c };
    uint64_t once[3][4];               /* each scalar, copied: 32 bytes, the widest element */
    unsigned nops = 0, nscal = 0;
    uint32_t fl = 0;
    cft_status st;
    double _t0 = now_s();
    for (int k = 0; k < 3; k++){
        nops += in[k] != NULL;
        if (in[k] && (smask >> k & 1u)){ nscal++; memcpy(once[k], in[k], ESZ); in[k] = (V)once[k]; }
    }
    if (route_on[ROUTE_SCALAR]){
        cft_elem_args ea;
        memset(&ea, 0, sizeof ea);
        ea.struct_size = sizeof ea;
        ea.a = in[0]; ea.b = in[1]; ea.c = in[2]; ea.d = d; ea.n = n;
        ea.scalar_mask = smask; ea.flags_out = &fl;
        nbytes_staged += (unsigned long long)ESZ * ((unsigned long long)n * (nops - nscal + 1) + nscal);
        st = cft_run_ex(dev, op, F, CFT_RNE, &ea);
        route_calls[ROUTE_SCALAR]++;
    }else{
        V v[3];
        for (int k = 0; k < 3; k++){
            v[k] = in[k];
            if (in[k] && (smask >> k & 1u)){
                v[k] = door_scratch(k, n);
                for (size_t i = 0; i < n; i++) memcpy(E(v[k], i), in[k], ESZ);
            }
        }
        nbytes_staged += (unsigned long long)n * ESZ * (nops + 1);
        st = cft_run(dev, op, F, CFT_RNE, v[0], v[1], v[2], d, n, &fl, NULL);
        route_fallbacks[ROUTE_SCALAR]++;
    }
    { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; }
    note(st, fl, what);
}

/* A constant operand. With the scalar route on it goes to the library as
 * ONE element, through vrun_k(). With the route off it is today's call on
 * the whole K vector, with no copy and no scratch, so a route that is off
 * costs nothing to have. That is one call in calls= and one fallback, as
 * vrun_k() would count it; its own fallback is --door-selftest's alone now.
 *
 * vmulk() and vfmak() take the constant as b, vkmul() as a, and vaddk() as
 * vadd()'s second operand, which cft_run calls c.
 *
 * The K in the names is a promise about k: it is the same for every lane
 * of every system. So it may be a K vector, or H, which is one, and never
 * a vector bcast_sys() fills. DTB, DTDB and RB hold one value a SYSTEM,
 * and D1B and D2B are built from DTB. With one system, or systems that
 * happen to share a step, each of them looks exactly like a scalar. In any
 * other ensemble the new route reads element 0, system 0's step, for every
 * system, and today's route reads each lane's own.
 *
 * So the two routes differ exactly there, and that is one of the two
 * things tools/check_scalar.py holds an ensemble to. The other is its
 * members run alone. Only a run with the route forced on can see this,
 * because today's route stays right. tools/check_seams.py forces it on an
 * adaptive ensemble too, but never on --engine loop --arith fma, where
 * D1B and D2B are read, so those two have tools/check_scalar.py alone.
 *
 * Nothing here ever writes a K vector, so no site's result overlaps its
 * scalar: the door's read-once rule is never what makes a site correct.
 * d may alias a, as cft_run allows. */
static void vmulk(V d, const V a, const V k, size_t n){
    if (!route_on[ROUTE_SCALAR]){ route_fallbacks[ROUTE_SCALAR]++; vmul(d, a, k, n); return; }
    vrun_k(CFT_MUL, d, a, k, NULL, n, 2u, "mul");
}
static void vfmak(V d, const V a, const V k, const V c, size_t n){
    if (!route_on[ROUTE_SCALAR]){ route_fallbacks[ROUTE_SCALAR]++; vfma(d, a, k, c, n); return; }
    vrun_k(CFT_FMA, d, a, k, c, n, 2u, "fma");
}
#ifndef IAS15_CFT_LIBRARY
/* energy_all()'s alone, which the library half does not have. */
static void vkmul(V d, const V k, const V b, size_t n){
    if (!route_on[ROUTE_SCALAR]){ route_fallbacks[ROUTE_SCALAR]++; vmul(d, k, b, n); return; }
    vrun_k(CFT_MUL, d, k, b, NULL, n, 1u, "mul");
}
static void vaddk(V d, const V a, const V k, size_t n){
    if (!route_on[ROUTE_SCALAR]){ route_fallbacks[ROUTE_SCALAR]++; vadd(d, a, k, n); return; }
    vrun_k(CFT_ADD, d, a, NULL, k, n, 4u, "add");
}
#endif

/* d = op(a[ia], b[ib], c[ic]) over n elements. An operand with a table
 * is read through it from a source of src elements; an operand without
 * one is dense, n elements, as cft_run's. CFT_IDX_NONE reads +0. This
 * goes through cft_run_ex's idx_* where the indexed route is on: asked
 * for by CFT_REBOUND_ROUTE_INDEXED=on, on a device publishing
 * CFT_SEQ_FEAT_INDEXED, since the family is opt-in (engine_routes()).
 * Otherwise the host gathers into scratch and the run is today's cft_run,
 * which is the software backend's own definition of the indexed call
 * (cft.h, cft_elem_args).
 *
 * Once any operand has a table, d may overlap NONE of the operands,
 * dense or indexed. cft.h's rule (P2's): a table makes the run a
 * program, whose deposit window is its own buffer role. The rule is
 * enforced here, by name, on both routes. Otherwise today's route would
 * compute a call the new route refuses (V0, 2026-10-31).
 *
 * An index at or past its source is refused by the library on the new
 * route, and by die() here on today's route. Neither route reads past a
 * source.
 *
 * Two more of cft.h's shape rules for tables are enforced the same way,
 * on both routes: a table on a NULL operand, and a table beside a
 * source of zero elements, are refused by name.
 *
 * One rule is not enforced here: a table on an operand the opcode does
 * not read. libcft exports no opcode's arity, and a table of arities
 * typed here would drift from libcft's. On the new route, libcft refuses
 * such a call by name. Today's route ignores the operand, so its result
 * is the one the opcode computes anyway. A stated limit (V0's re-check,
 * 2026-10-31). */
static DOOR_UNUSED void vrun_ix(cft_op op, V d, const V a, const uint32_t *ia, size_t asrc,
                                const V b, const uint32_t *ib, size_t bsrc,
                                const V c, const uint32_t *ic, size_t csrc, size_t n, const char *what){
    const V in[3] = { a, b, c };
    const uint32_t *ix[3] = { ia, ib, ic };
    const size_t src[3] = { asrc, bsrc, csrc };
    unsigned long long bytes = (unsigned long long)n * ESZ;    /* the result */
    uint32_t fl = 0;
    cft_status st;
    double _t0 = now_s();
    for (int k = 0; k < 3; k++){
        if (ix[k] && !in[k])
            die("%s: operand %c has an index table and no source, which cft_run_ex refuses (cft.h, cft_elem_args)",
                what, "abc"[k]);
        if (ix[k] && !src[k])
            die("%s: operand %c's index table is beside a source of zero elements, which cft_run_ex refuses "
                "(cft.h, cft_elem_args)", what, "abc"[k]);
    }
    int tables = (a && ia) || (b && ib) || (c && ic);
    for (int k = 0; k < 3 && tables; k++){
        size_t span = ix[k] ? src[k] : n;
        if (!in[k]) continue;
        if (d + n * ESZ > in[k] && in[k] + span * ESZ > d)
            die("%s: the result overlaps operand %c%s, and once any operand has an index table cft_run_ex "
                "refuses a result that overlaps any of them (cft.h, cft_elem_args)", what, "abc"[k],
                ix[k] ? "'s indexed source" : "");
    }
    if (route_on[ROUTE_INDEXED]){
        cft_elem_args ea;
        memset(&ea, 0, sizeof ea);
        ea.struct_size = sizeof ea;
        ea.a = a; ea.b = b; ea.c = c; ea.d = d; ea.n = n; ea.flags_out = &fl;
        ea.idx_a = ia; ea.idx_b = ib; ea.idx_c = ic;
        ea.idx_a_src = ia ? asrc : 0; ea.idx_b_src = ib ? bsrc : 0; ea.idx_c_src = ic ? csrc : 0;
        for (int k = 0; k < 3; k++)
            if (in[k]) bytes += ix[k] ? (unsigned long long)src[k] * ESZ + 4ull * n : (unsigned long long)n * ESZ;
        nbytes_staged += bytes;
        st = cft_run_ex(dev, op, F, CFT_RNE, &ea);
        route_calls[ROUTE_INDEXED]++;
    }else{
        V v[3];
        for (int k = 0; k < 3; k++){
            v[k] = in[k];
            if (!in[k]) continue;
            bytes += (unsigned long long)n * ESZ;
            if (!ix[k]) continue;
            v[k] = door_scratch(k, n);
            for (size_t i = 0; i < n; i++){
                if (ix[k][i] == CFT_IDX_NONE) memset(E(v[k], i), 0, ESZ);     /* +0, all bits clear */
                else if (ix[k][i] >= src[k]) die("%s: operand %c's index %lu at element %zu is past its source of %zu",
                                                 what, "abc"[k], (unsigned long)ix[k][i], i, src[k]);
                else memcpy(E(v[k], i), E(in[k], ix[k][i]), ESZ);
            }
        }
        nbytes_staged += bytes;
        st = cft_run(dev, op, F, CFT_RNE, v[0], v[1], v[2], d, n, &fl, NULL);
        route_fallbacks[ROUTE_INDEXED]++;
    }
    { double _d = now_s() - _t0; t_elem += _d; if (in_gravity) t_g_lib += _d; }
    note(st, fl, what);
}

/* d[s] = op over a[s*seg] .. a[(s+1)*seg - 1], for s < n/seg. b is as
 * cft_reduce's: NULL except for the two-operand reductions. This goes
 * through cft_reduce_seg where the route is on: asked for by
 * CFT_REBOUND_ROUTE_REDUCE_SEG=on, on a device publishing
 * CFT_FEAT_REDUCE_SEG, since the family is opt-in (engine_routes()).
 * Otherwise it issues one cft_reduce per segment. That IS
 * cft_reduce_seg's definition (cft.h: the same tree on each slice), so
 * the bits are the same by construction, and today's route costs n/seg
 * round trips. */
static void vreduce_seg(cft_op op, V d, const V a, const V b, size_t n, size_t seg,
                        const char *what){
    size_t ns;
    uint32_t fl = 0;
    cft_status st = CFT_OK;
    double _t0 = now_s();
    if (!seg || n % seg) die("%s: %zu elements are not whole segments of %zu", what, n, seg);
    ns = n / seg;
    nbytes_staged += (unsigned long long)ESZ * ((unsigned long long)n * (b ? 2 : 1) + ns);
    if (route_on[ROUTE_REDUCE_SEG]){
        st = cft_reduce_seg(dev, op, F, CFT_RNE, a, b, d, n, seg, &fl, NULL);
        route_calls[ROUTE_REDUCE_SEG]++;
    }else{
        for (size_t s = 0; s < ns && st == CFT_OK; s++){
            uint32_t f1 = 0;
            st = cft_reduce(dev, op, F, CFT_RNE, E(a, s * seg), b ? E(b, s * seg) : NULL, E(d, s), seg, &f1, NULL);
            fl |= f1;
        }
        route_fallbacks[ROUTE_REDUCE_SEG]++;
    }
    { double _d = now_s() - _t0; t_reduce += _d; if (in_gravity) t_g_lib += _d; }
    note(st, fl, what);
}

/* Scalars are vectors of one element. A predicate result is 1.0 or
 * +0.0; "nonzero bits" reads it without arithmetic. */
static int is_nonzero_bits(const V a){
    for (size_t i = 0; i < ESZ; i++) if (a[i]) return 1;
    return 0;
}
static int s_lt(const V a, const V b){ /* a < b */
    static V t; if (!t) t = valloc(1);
    uint32_t fl = 0; note(cft_run(dev, CFT_CMPLT, F, CFT_RNE, a, b, NULL, t, 1, &fl, NULL), fl, "cmplt");
    return is_nonzero_bits(t);
}
static int s_eq(const V a, const V b){
    static V t; if (!t) t = valloc(1);
    uint32_t fl = 0; note(cft_run(dev, CFT_CMPEQ, F, CFT_RNE, a, b, NULL, t, 1, &fl, NULL), fl, "cmpeq");
    return is_nonzero_bits(t);
}
/* Vector predicates: 1.0 or +0.0 per element, read by their bits. */
static void vcmplt(V d, const V a, const V b, size_t n){
    uint32_t fl = 0; cft_status st = cft_run(dev, CFT_CMPLT, F, CFT_RNE, a, b, NULL, d, n, &fl, NULL); note(st, fl, "cmplt"); }
static void vcmple(V d, const V a, const V b, size_t n){
    uint32_t fl = 0; cft_status st = cft_run(dev, CFT_CMPLE, F, CFT_RNE, a, b, NULL, d, n, &fl, NULL); note(st, fl, "cmple"); }
static int pred_at(const V p, size_t i){ return is_nonzero_bits(E(p, i)); }

static int is_normal_class(uint8_t c){
    return c == CFT_CLASS_NEG_NORM || c == CFT_CLASS_POS_NORM;
}

/* a > b for two NON-NEGATIVE values of the format, neither NaN, decided by
 * their bit patterns: with the sign bit clear, the order of IEEE binary
 * interchange encodings as unsigned integers is the numeric order, so
 * this is a selection - the element CFT_CMPLT would select, and the
 * same bits - not an arithmetic operation. The buffers are little-
 * endian, so the top byte is the last. Used for REBOUND's max over the
 * coordinates and min over the particles, which were two scalar compare
 * round trips per lane per pass and are now none. */
static int bits_gt(const unsigned char *a, const unsigned char *b){
    for (size_t i = ESZ; i-- > 0;) if (a[i] != b[i]) return a[i] > b[i];
    return 0;
}
static int s_isnormal(const V a){
    uint8_t c; vclass(&c, a, 1); return is_normal_class(c);
}

/* Host-side data movement: byte copies, never arithmetic. */
static void vcopy(V d, const V s, size_t n){ memcpy(d, s, n * ESZ); }
static void vbcast(V d, const V s, size_t n){ for (size_t i = 0; i < n; i++) memcpy(E(d, i), s, ESZ); }
static void vzero(V d, size_t n){ memset(d, 0, n * ESZ); }  /* +0 in every format */

/* ------------------------------------------------------------------ */
/* Constants: parsed, never typed, and cross-checked                   */
/* ------------------------------------------------------------------ */
static size_t NMAX;  /* every broadcast constant has this many elements */

static V from_text(const char *s, int hex){
    V v = valloc(1);
    const char *in[1] = { s };
    size_t bad = 0; uint32_t fl = 0;
    cft_status st = hex ? cft_from_hex_char(dev, F, CFT_RNE, in, v, 1, &bad, &fl)
                        : cft_from_decimal_char(dev, F, CFT_RNE, in, v, 1, &bad, &fl);
    if (st != CFT_OK) die("cannot parse '%s': %s", s, cft_strerror(st));
    return v;
}
#ifndef IAS15_CFT_LIBRARY
static int is_hex_text(const char *s){
    if (s && (*s == '-' || *s == '+')) s++;
    return s && s[0] == '0' && (s[1] == 'x' || s[1] == 'X');
}
#endif
static V kdec(const char *dec){  /* a broadcast constant from its decimal text */
    V s = from_text(dec, 0);
    V v = valloc(NMAX); vbcast(v, s, NMAX); free(s);
    return v;
}
static V kint(long x){ char buf[32]; sprintf(buf, "%ld", x); return kdec(buf); }

/* The derived Gauss-Radau constants: hex is the exact form, decimal the
 * 100-digit form; both must round to the same bits or the header lies. */
static V kderived(const char *hex, const char *dec, const char *name, int i, int *nchecked){
    V a = from_text(hex, 1);
    V b = from_text(dec, 0);
    if (memcmp(a, b, ESZ) != 0)
        die("constant %s[%d]: hex form %s and decimal form %s round to different %s bits",
            name, i, hex, dec, cft_format_name(F));
    (*nchecked)++;
    V v = valloc(NMAX); vbcast(v, a, NMAX); free(a); free(b);
    return v;
}

static V KH[8], KRR[28], KC[21], KD[21];
static V K0, K1, K2, K3, K4, K5, K6, K7, K10, K20, K0_1, K0_25, K1E2, K1E7, K1EM7, K5040, K1E300, K1E16, KINF;
static V KNUM[8], KDEN[8];      /* the predictor's (j+1)/(j+3) per level, j = 6..0 and the a0 level */
static V KPOS[8], KVEL[8];      /* the end-of-step divisors */
static V KY3[7], KY4[7], KY5[7];/* PRS23 coefficients (m+1), m(m+1), (m-1)m(m+1) */
static V KBIN[7][7];            /* binomial(j+1, m+1) for predict_next_step */
static V TOL;                   /* 1e-16 * 2^(53-p) */
/* the FMA form (--arith fma): reciprocals and per-substep factors, each
 * an exact rational rounded once */
static V KRINV[28];             /* 1/rr */
static V KHF[7][7];             /* h_n (j+1)/(j+3), [n-1][lvl], j = 6 - lvl */
static V KPOSR[8], KVELR[8];    /* 1/((m+2)(m+3)), 1/(m+2); [7] is a0's 1/2 and 1 */
static V KHALF;
static int arith_fma = 0;       /* 0: REBOUND's divisions; 1: the FMA form */
#ifndef IAS15_CFT_LIBRARY
static int engine_program = 0;  /* 1: predictor, corrector and predict_next_step as sequencer programs */
#endif
#ifndef IAS15_CFT_LIBRARY
static const char *programs_dir = "programs/out";
#endif

static long binom(long n, long k){ long r = 1; for (long i = 1; i <= k; i++) r = r * (n - k + i) / i; return r; }

static void make_constants(int tol_shift, int quiet){
    int nchecked = 0;
    for (int i = 0; i < 8;  i++) KH[i]  = kderived(ias15_h_hex[FI][i],  ias15_h_dec[i],  "h",  i, &nchecked);
    for (int i = 0; i < 28; i++) KRR[i] = kderived(ias15_rr_hex[FI][i], ias15_rr_dec[i], "rr", i, &nchecked);
    for (int i = 0; i < 21; i++) KC[i]  = kderived(ias15_c_hex[FI][i],  ias15_c_dec[i],  "c",  i, &nchecked);
    for (int i = 0; i < 21; i++) KD[i]  = kderived(ias15_d_hex[FI][i],  ias15_d_dec[i],  "d",  i, &nchecked);
    for (int i = 0; i < 28; i++) KRINV[i] = kderived(ias15_rinv_hex[FI][i], ias15_rinv_dec[i], "rinv", i, &nchecked);
    for (int n = 0; n < 7; n++) for (int l = 0; l < 7; l++)
        KHF[n][l] = kderived(ias15_hf_hex[FI][7 * n + l], ias15_hf_dec[7 * n + l], "hf", 7 * n + l, &nchecked);
    K0 = kint(0); K1 = kint(1); K2 = kint(2); K3 = kint(3); K4 = kint(4); K5 = kint(5); K6 = kint(6); K7 = kint(7);
    K10 = kint(10); K20 = kint(20); K5040 = kint(5040);
    K0_1 = kdec("0.1"); K0_25 = kdec("0.25"); K1E2 = kdec("1e2"); K1E7 = kdec("1e7"); K1EM7 = kdec("1e-7");
    K1E300 = kdec("1e300"); K1E16 = kdec("1e-16"); KINF = kdec("inf");
    /* predictor levels: index 0 is the b6 level ... 6 is the b0 level, 7 the a0 level.
     * The Taylor factor at the b_j level is (j+1)/(j+3); REBOUND writes it
     * reduced (3/4 for 6/8, 2/3 for 4/6, 1/2 for 2/4), so reduce by the gcd
     * here too and the sequence of roundings is literally the same. */
    for (int lvl = 0; lvl < 8; lvl++){
        long j = 6 - lvl;              /* b_j at this level; j = -1 is the a0 level */
        long num = j + 1, den = j + 3, g2 = num, h2 = den;
        while (h2){ long r = g2 % h2; g2 = h2; h2 = r; }
        KNUM[lvl] = kint(num / g2);
        KDEN[lvl] = kint(den / g2);
    }
    for (int m = 0; m < 7; m++){
        KPOS[m] = kint((m + 2) * (m + 3));   /* b_m / ((m+2)(m+3)) dt^2 */
        KVEL[m] = kint(m + 2);               /* b_m / (m+2) dt */
        KY3[m] = kint(m + 1);
        KY4[m] = kint((long)m * (m + 1));
        KY5[m] = kint((long)(m - 1) * m * (m + 1));
    }
    KPOS[7] = kint(2);   /* a0 / 2 dt^2 */
    KVEL[7] = kint(1);   /* a0 dt */
    /* the reciprocals of those small integers, correctly rounded by the
     * library's own divide, and one half */
    for (int m = 0; m < 8; m++){
        V s = valloc(1);
        vdiv(s, K1, KPOS[m], 1); KPOSR[m] = valloc(NMAX); vbcast(KPOSR[m], s, NMAX);
        vdiv(s, K1, KVEL[m], 1); KVELR[m] = valloc(NMAX); vbcast(KVELR[m], s, NMAX);
        free(s);
    }
    { V s = valloc(1); vdiv(s, K1, K2, 1); KHALF = valloc(NMAX); vbcast(KHALF, s, NMAX); free(s); }
    for (int m = 0; m < 7; m++)
        for (int j = 0; j < 7; j++)
            KBIN[m][j] = (j > m) ? kint(binom(j + 1, m + 1)) : NULL;
    /* the convergence tolerance: 1e-16 scaled by an exact power of two */
    TOL = valloc(NMAX);
    { uint32_t fl = 0; V s = valloc(1);
      cft_status st = cft_scaleb(dev, F, CFT_RNE, K1E16, (int64_t)(-tol_shift), s, 1, &fl, NULL);
      if (st != CFT_OK) die("scaleb: %s", cft_strerror(st));
      if (fl) die("the tolerance scaling was inexact (0x%x) - that must never happen", fl);
      vbcast(TOL, s, NMAX); free(s); }
    if (!quiet) fprintf(stderr, "constants: %d derived values, hex and decimal forms agree at %s\n",
                        nchecked, cft_format_name(F));
}

/* ------------------------------------------------------------------ */
/* The problem: E independent systems of N bodies each                 */
/* ------------------------------------------------------------------ */
/* The largest N this program accepts, per system.
 *
 * It was 64, and nothing in the code required that: valloc is calloc,
 * every array is sized from N at run time, and body_names is allocated
 * with the rest. What actually limits N is that gravity here is an
 * explicit pair list, so both the memory and the time grow as E*N^2.
 * Measured on one Windows host (peak working set, allocation plus one
 * energy evaluation, E = 1):
 *
 *        N     binary64   binary128   binary256
 *      512      283 MB      560 MB     1,113 MB
 *     1024    1,118 MB    2,223 MB     4,433 MB
 *     2048    4,454 MB    8,872 MB    17,707 MB
 *
 * 1024 is the largest power of two whose worst case still fits an
 * ordinary workstation. Time is the tighter constraint in practice:
 * one fixed binary64 step on that host, the program's own clock, was
 * 1.130 s at N = 64, 13.598 s at 256, 51.067 s at 512 and 195.546 s
 * at 1024. README "Scope" states both.
 *
 * The number itself is src/ias15_limits.h, because the subprocess API
 * checks it too and a cap written in two files is a cap that drifts. */

static size_t E = 1;       /* systems in this run */
static size_t N, NB, N3;   /* bodies per system, bodies in all, coordinates in all */
static size_t L;           /* lanes per system, 3N */
static size_t PS, P;       /* pairs per system, pairs in all */
static V mass;             /* NB */
static V G;                /* broadcast */
/* REBOUND's ias15->adaptive_mode. 2 is PRS23, its default since
 * January 2024 and this port's; 3 is AARSETH85, which shares every
 * sum with it and differs in one expression. 0 (INDIVIDUAL) and 1
 * (GLOBAL) take REBOUND's other error estimate entirely - a different
 * estimate in the step control (dtnew_legacy) AND a different
 * predictor-corrector error in the corrector (pc_error), which is the
 * half that is easy to miss. */
static int ADAPTIVE_MODE = 2;
static V SMINDT;           /* broadcast: the step-size floor, +0 by
                            * default - and at +0 the comparison below
                            * is false, so nothing is ever selected and
                            * the arithmetic is REBOUND's unchanged */
static V SOFT2;            /* broadcast: r->softening squared, +0 by
                            * default, so a simulation that sets none
                            * issues the same operation on the same
                            * bits it always did */
#ifndef IAS15_CFT_LIBRARY
static int member = -1;    /* --member k: run system k of an ensemble file alone */
static V X0, V0;           /* the initial condition as read (N3) */
static char problem_name[64];
#endif
static char (*body_names)[32];   /* NB */
static char (*sys_names)[32];    /* E */
/* A problem's `zonal` line (ROUND4.md, P0): body zonal_k of every system
 * is oblate about the z axis, with reference radius ZR and coefficients
 * ZJ2 and ZJ4, each exact in the run's format. read_problem() parses it,
 * round 4's P1 builds the term in src/ias15_zonal.inc, and zonal_on is
 * what gravity_body() asks. */
static int    zonal_on;
static size_t zonal_k;
static V      ZR, ZJ2, ZJ4;

#ifndef IAS15_CFT_LIBRARY
/* A problem's `active` line's n, or -1 when it has none (ROUND4.md, P0). */
static long prob_active = -1;

/* A problem file, one line each, every number a hex float (exact in every
 * format), `#` lines and blank lines skipped:
 *   name NAME           the record's label
 *   G HEX               the gravitational constant
 *   N n                 bodies a system (required for an ensemble)
 *   E e                 systems, which must equal the system lines
 *   system NAME         starts a system of an ensemble
 *   body NAME m x y z vx vy vz
 *   active n            the first n bodies of every system, 1 to N, are
 *                       massive and the rest test particles: REBOUND's
 *                       N_active, with testparticle_type 0, in the forces
 *                       and in the record's energy alike; one line, one field
 *   zonal k R J2 J4     body k of every system is oblate about the z axis,
 *                       with J2 and J4 at reference radius R (round 4's P1,
 *                       src/ias15_zonal.inc); k must be an active body; one
 *                       line, four fields
 * Anything else is refused by name: an unknown line, and on the active and
 * zonal lines a second line or a field past the last (a second oblate body
 * would otherwise replace the first, and a fifth field go unread). So an
 * inline comment is refused there, while on a body line anything after its
 * seventh field is ignored, as it was before round 4. */
/* A problem file's line, read the same way by both passes of read_problem()
 * (round 6, G3b; the wave kernel's src/wave/wave_main.cpp reads its files
 * with the same function, word for word). The first pass had counted body,
 * system and N lines by how they start - "body ", "system " or "system"
 * alone, "N " - and the second read every line's first word, split at
 * spaces, tabs and carriage returns. A line that one reading takes and the
 * other does not ("system<TAB>s1", a body line after a space) gave the
 * second pass more systems than the first had sized sys_names for, and it
 * wrote past them (G3b, READ; the same fault crashed wave, VG3 MEASURED).
 * Here a body, system or N line the counting would not count is refused by
 * name, so the second pass meets exactly the lines the first counted. An N
 * line's count must be a whole number, read as a long long on every host:
 * atol() had read "N 2x" as 2, "N -5" as no N line at all, and "N
 * 4294967298" as 2 where a long is 4 bytes and as 2^32 + 2 where it is 8.
 * Returns the word, with strtok left after it for the line's fields, or
 * NULL for a line both passes skip (a # line, a blank line, a line of
 * spaces); *nval is an N line's count. `orig` is the line before strtok cut
 * it. */
static char *problem_word(char *line, const char *orig, size_t ln, const char *path, long long *nval){
    if (line[0] == '#' || line[0] == '\n') return NULL;
    const int isN = !strncmp(line, "N ", 2);
    const int counted = !strncmp(line, "body ", 5) || !strncmp(line, "system ", 7) || !strcmp(line, "system\n") || isN;
    if (isN){
        const char *s = line + 2;
        char *end = NULL;
        errno = 0;
        *nval = strtoll(s, &end, 10);
        if (end == s || errno == ERANGE || (*end && !strchr(" \t\r\n", *end)))
            die("line %zu of %s: 'N %.*s' does not give N, the bodies a system, as a whole number", ln, path,
                (int)strcspn(s, "\r\n"), s);
    }
    char *w = strtok(line, " \t\r\n");
    if (w && !counted && (!strcmp(w, "body") || !strcmp(w, "system") || !strcmp(w, "N"))){
        const size_t at = (size_t)(w - line);
        const char c = orig[at + strlen(w)];
        die("line %zu of %s: '%s' %s; a body, system or N line starts at its first character with the word and a "
            "space, and a system with no name is 'system' alone on its line", ln, path, w,
            at ? "comes after a space, a tab or a carriage return" : c == '\t' ? "has a tab after it" :
            c == '\r' ? "has a carriage return after it" : c == '\n' ? "is alone on its line" :
            "ends the line, with no line end after it");
    }
    return w;
}

/* A problem file is text (round 6, G3b): a NUL byte or a Ctrl-Z (0x1A) is
 * refused by line and character, on every host, from the bytes as they are
 * on disk, before the file is read as text: strlen stops at a NUL, and
 * Windows' text mode ends a file at its first Ctrl-Z, so the rest of a line,
 * or of the file, had been dropped without a word (VG3, MEASURED). The line
 * and character are what each host's text reading counts. wave scans the
 * same way (src/wave/wave_main.cpp, problem_bytes()), in the same words. */
static void problem_bytes(const char *path){
    FILE *f = fopen(path, "rb");
    if (!f) return;               /* the reading after refuses it by name */
    size_t line = 1, col = 0;
    for (int c; (c = getc(f)) != EOF; ){
        col++;
        if (c == '\n'){ line++; col = 0; }
        else if (c == 0 || c == 0x1A)
            die("line %zu of %s has %s, character %zu: a problem file is text", line, path,
                c ? "a Ctrl-Z byte (0x1A)" : "a NUL byte", col);
    }
    fclose(f);
}

/* A problem file's value (round 6, G3b): hex at the run's format, through
 * the one library call from_text() makes, into one element as from_text()
 * allocates it, so a file that reads changes nothing, the library's calls
 * included. Text that does not parse is refused at every format with its
 * field and file named, in wave's words (src/wave/wave_main.cpp,
 * hexval_or_die()); a value not finite in the run's format - an infinity,
 * a NaN, or a number past the format's range, which rounds to an infinity -
 * is refused in the sentence wave shares, with the format named.
 * from_text() said only "cannot parse '1x': invalid argument", and a value
 * not finite ran and stopped at the first flag it raised (VG3, MEASURED).
 * Finite is read from the bits: the exponent field, below the sign bit, is
 * all ones only for an infinity or a NaN, and is 11, 15 or 19 bits wide at
 * binary64, binary128 and binary256. That is a selection, as bits_gt() is,
 * with no library call. wave holds binary64 only: a value past binary64's
 * range that binary128 or binary256 holds, such as 0x1p+2000, runs here at
 * those formats, and wave refuses it (check_wave part 8 holds both). */
static int finite_bits(const unsigned char *a){
    const unsigned w = ESZ == 8 ? 11 : ESZ == 16 ? 15 : 19;
    const uint32_t top = (uint32_t)a[ESZ - 1] << 16 | (uint32_t)a[ESZ - 2] << 8 | a[ESZ - 3];
    const uint32_t ones = (1u << w) - 1;
    return (top >> (23 - w) & ones) != ones;
}
static V problem_value(const char *s, const char *what, const char *path){
    V v = valloc(1);
    const char *in[1] = { s };
    size_t bad = 0; uint32_t fl = 0;
    if (cft_from_hex_char(dev, F, CFT_RNE, in, v, 1, &bad, &fl) != CFT_OK) die("cannot parse '%s' (%s in %s)", s, what, path);
    if (!finite_bits(v))
        die("'%s' (%s in %s) is not finite in %s", s, what, path, FI == 0 ? "binary64" : FI == 1 ? "binary128" : "binary256");
    return v;
}

static void read_problem(const char *path){
    /* the file is read once (round 6, G3b): both passes read its lines from
     * memory, each through problem_word(); a line longer than the buffer,
     * which fgets would hand on as two lines, is refused */
    char line[2048];
    char **txt = NULL;       /* the file's lines, as fgets gives them */
    size_t ntxt = 0, captxt = 0;
    problem_bytes(path);     /* no NUL and no Ctrl-Z: strlen and text mode see every byte */
    FILE *f = fopen(path, "r");
    if (f)
        while (fgets(line, sizeof line, f)){
            const size_t n = strlen(line);
            if (n == sizeof line - 1 && line[n - 1] != '\n'){
                const int c = getc(f);           /* a line of exactly 2047 characters ends here */
                if (c != '\n' && c != EOF) die("line %zu of %s is longer than %d characters", ntxt + 1, path, (int)sizeof line - 1);
            }
            if (ntxt == captxt){
                captxt = captxt ? 2 * captxt : 64;
                txt = realloc(txt, captxt * sizeof *txt);
                if (!txt) die("out of memory");
            }
            if (!(txt[ntxt] = malloc(n + 1))) die("out of memory");
            memcpy(txt[ntxt++], line, n + 1);
        }
    if (!f || ferror(f)){
        fprintf(stderr, "ias15_cft: --problem %s: %s\n", path, strerror(errno));
        exit(2);
    }
    fclose(f);
    /* first pass: count bodies and systems, find N */
    long nb = 0, ns = 0;
    long long nline = 0, nval = 0;
    int haveN = 0;
    for (size_t k = 0; k < ntxt; k++){
        memcpy(line, txt[k], strlen(txt[k]) + 1);
        const char *w = problem_word(line, txt[k], k + 1, path, &nval);
        if (!w) continue;
        if (!strcmp(w, "body")) nb++;
        else if (!strcmp(w, "system")) ns++;
        else if (!strcmp(w, "N")){ nline = nval; haveN = 1; }
    }
    size_t Efile = ns ? (size_t)ns : 1;
    if (!haveN){ if (Efile > 1) die("an ensemble file needs an N line (bodies per system)"); nline = nb; }
    if (nline < 1 || nline > CFT_MAX_BODIES)
        die("N = %lld bodies per system is outside 1..%d; memory and time here grow as E*N^2 (README, \"Scope\")",
            nline, CFT_MAX_BODIES);
    N = (size_t)nline;
    if ((size_t)nb != Efile * N) die("%ld body lines for %zu system(s) of %zu bodies in %s", nb, Efile, N, path);
    if (member >= 0){
        if ((size_t)member >= Efile) die("--member %d, but %s has %zu system(s)", member, path, Efile);
        E = 1;
    }else E = Efile;
    NB = E * N; N3 = 3 * NB; L = 3 * N; PS = N * (N - 1) / 2; P = E * PS;
    /* everything is allocated at the largest count any call uses */
    NMAX = N3 > P ? N3 : P; if (NMAX < 8) NMAX = 8;
    mass = valloc(NB);
    G = valloc(NMAX);
    SOFT2 = valloc(NMAX); vzero(SOFT2, NMAX);
    SMINDT = valloc(NMAX); vzero(SMINDT, NMAX);
    X0 = valloc(N3); V0 = valloc(N3);
    body_names = calloc(NB, sizeof *body_names);
    sys_names = calloc(E, sizeof *sys_names);
    if (!body_names || !sys_names) die("out of memory");
    /* second pass: parse. Hex floats are exact in every format. */
    long cur = -1;          /* the system the bodies being read belong to */
    long in_cur = 0;        /* bodies read in that system */
    size_t i = 0;           /* bodies kept */
    int have_G = 0;
    /* round 6, G3b: a name, G or E line with no value, and a body line with
     * no name, are refused by name; each had handed strtok's NULL on
     * (strncpy and from_text: a crash on a name or body line, MEASURED on
     * the twin; atol on an E line), and an E line's count is read as the N
     * line's is */
    for (size_t k = 0; k < ntxt; k++){
        memcpy(line, txt[k], strlen(txt[k]) + 1);
        char *tok = problem_word(line, txt[k], k + 1, path, &nval);
        free(txt[k]);
        if (!tok) continue;
        if (!strcmp(tok, "name")){
            const char *t = strtok(NULL, " \t\r\n");
            if (!t) die("a short name line in %s: it is 'name NAME'", path);
            strncpy(problem_name, t, 63);
        }
        else if (!strcmp(tok, "G")){
            const char *t = strtok(NULL, " \t\r\n");
            if (!t) die("a short G line in %s: it is 'G value'", path);
            V s = problem_value(t, "G", path); vbcast(G, s, NMAX); free(s); have_G = 1;
        }
        else if (!strcmp(tok, "N")){ /* counted in the first pass */ }
        else if (!strcmp(tok, "E")){
            const char *t = strtok(NULL, " \t\r\n");
            char *end = NULL;
            errno = 0;
            const long long e = t ? strtoll(t, &end, 10) : -1;
            if (!t || *end || errno == ERANGE || e != (long long)Efile) die("E line disagrees with the system count");
        }
        else if (!strcmp(tok, "system")){
            if (cur >= 0 && in_cur != (long)N) die("system %ld has %ld bodies, not %zu", cur, in_cur, N);
            cur++; in_cur = 0;
            /* the bound: the names were sized for the system lines the first pass counted */
            if (cur >= ns || (member < 0 && (size_t)cur >= E))
                die("system line %ld of %s is past the %ld the first pass counted: the two passes disagree", cur + 1,
                    path, ns);
            const char *nm = strtok(NULL, " \t\r\n");
            if (member < 0) strncpy(sys_names[cur], nm ? nm : "", 31);
            else if (cur == member) strncpy(sys_names[0], nm ? nm : "", 31);
        }
        else if (!strcmp(tok, "body")){
            if (ns && cur < 0) die("body line before the first system line in %s", path);
            in_cur++;
            if (member >= 0 && cur != member){ continue; }
            if (i >= NB) die("too many body lines");
            /* the name and seven fields, or one refusal: a body line
             * with no name, and one with a name and too few fields */
            const char *bn = strtok(NULL, " \t\r\n"), *fields[7] = { 0 };
            for (int k = 0; k < 7 && bn; k++) fields[k] = strtok(NULL, " \t\r\n");
            if (!fields[6]) die("short body line");
            strncpy(body_names[i], bn, 31);
            V s;
            s = problem_value(fields[0], "a body's mass", path); memcpy(E(mass, i), s, ESZ); free(s);
            for (int k = 0; k < 3; k++){ s = problem_value(fields[1 + k], "a body's position", path); memcpy(E(X0, 3 * i + k), s, ESZ); free(s); }
            for (int k = 0; k < 3; k++){ s = problem_value(fields[4 + k], "a body's velocity", path); memcpy(E(V0, 3 * i + k), s, ESZ); free(s); }
            i++;
        }
        else if (!strcmp(tok, "active")){
            const char *t = strtok(NULL, " \t\r\n");
            const char *more = t ? strtok(NULL, " \t\r\n") : NULL;
            char *end = NULL;
            long n = t ? strtol(t, &end, 10) : -1;
            if (prob_active >= 0) die("a second active line in %s: a problem has one N_active", path);
            if (more) die("'active %s %s' in %s: the line is 'active n', one field", t, more, path);
            /* not 0: with no massive body every acceleration is +0, and
             * the corrector's error is then 0/0 at the first step */
            if (!t || *end || n < 1 || (size_t)n > N)
                die("'active %s' in %s: it takes the count of massive bodies a system, 1 to N = %zu", t ? t : "", path, N);
            prob_active = n;
        }
        else if (!strcmp(tok, "zonal")){
            if (zonal_on) die("a second zonal line in %s: a problem has one oblate body, and the first zonal line named body %zu", path, zonal_k);
            const char *fields[4];
            for (int k = 0; k < 4; k++){ fields[k] = strtok(NULL, " \t\r\n"); if (!fields[k]) die("a short zonal line in %s: it is 'zonal k R J2 J4'", path); }
            const char *more = strtok(NULL, " \t\r\n");
            if (more) die("a zonal line in %s with a fifth field '%s': it is 'zonal k R J2 J4'", path, more);
            char *end = NULL;
            long k = strtol(fields[0], &end, 10);
            if (*end || k < 0 || (size_t)k >= N) die("'zonal %s' in %s: k is a body of each system, 0 to %zu", fields[0], path, N - 1);
            zonal_k = (size_t)k;
            ZR = problem_value(fields[1], "the zonal R", path); ZJ2 = problem_value(fields[2], "the zonal J2", path);
            ZJ4 = problem_value(fields[3], "the zonal J4", path);
            zonal_on = 1;
        }else die("unknown line '%s' in %s", tok, path);
    }
    free(txt);
    if (ns && in_cur != (long)N) die("the last system has %ld bodies, not %zu", in_cur, N);
    if (i != NB) die("read %zu bodies, expected %zu", i, NB);
    if (!have_G) die("no G line in %s", path);
    if (!ns) snprintf(sys_names[0], sizeof sys_names[0], "%.31s", problem_name);
}
#endif /* !IAS15_CFT_LIBRARY */

/* ------------------------------------------------------------------ */
/* State                                                                */
/* ------------------------------------------------------------------ */
static V x, v, a;                      /* the particles: position, velocity, acceleration (N3) */
static V x0, v0, a0, csx, csv, csa0, at; /* IAS15's step-start copies and compensations (N3) */
static V g[7], b[7], e[7], csb[7], er[7], br[7];
static V gcs;                            /* gravity_cs: always +0 for basic gravity */
static V T1, T2, T3, T4;                 /* scratch, NMAX */
/* per system, one scalar each (E elements) */
static V SDT, SDTLAST, STPLAIN, STHI, STLO, SPCE, SPCELAST, SDTNEW, SRATIO, SDTDONE;
/* per lane (N3): the owning system's dt, dt_done and step ratio */
static V DTB, DTDB, RB;
static V PE[7], PB[7];                   /* predict_next_step's inputs, gathered per system */
static int *active, *pc_active, *accepted, *pns_skip, *iters, *pc_max;
static long *done, *rejected, *max_exceeded;
static unsigned long long *pc_total;
static int cs_augmented = 0;
static int max_iter = 12;
static int trace_pc = 0;          /* --trace-pc N: print the corrector's error per iteration for N steps (system 0) */
static long steps_traced = 0;
static unsigned long long pc_lane_sum, pc_lane_max;   /* lane efficiency of the shared corrector loop */
static int adaptive;              /* epsilon > 0 */
/* --dt-file: a prescribed step sequence, shared by every system */
static V *dtlist; static long ndtlist;
static FILE *dt_out;
/* --dt-file in its attempts form, which --attempts-out writes (ROUND4.md,
 * P3): dtlist holds every attempt's dt in the order they were tried, then
 * the step the run took next, and att_ok[i] says whether attempt i was
 * accepted. att_at is the attempt being made. NULL in the accepted-steps
 * form, which reads and runs exactly as it always did. */
static unsigned char *att_ok; static long natt, att_at;
static FILE *att_out;

/* the per-lane state, as slices for masking */
#define NSLICE 52
static V slice_ptr[NSLICE];
static V *snap;                   /* E snapshot blocks of NSLICE * L elements */

/* pairs, in REBOUND's visiting order within each system: i = 1..N-1, j = 0..i-1 */
static size_t *pair_i, *pair_j;
/* Gravity's buffers, one element a pair unless they say otherwise:
 *   pmi, pmj     the pair's two masses, gathered once (alloc_pairs(),
 *                ias15_engine_set_masses_f64())
 *   ps, pr, pr3  the squared distance gravity-pair deposits, cft_sqrt's
 *                root of it, and gravity-cube's _r^3
 *   ppf          prefact = G/_r^3, cft_div's
 *   pdxyz        dx, dy, dz a pair (3P): gravity-pair's scratch out, and
 *                gravity-force's scratch in
 *   ppool        what each pair gives its two bodies (6P): gravity-force's
 *                deposits, the pool every fold run reads
 *   pzero        +0 a coordinate (N3): the sum the first fold run starts from
 *   psum         the sum between two fold runs (N3 each) */
static V pmi, pmj, ps, pr, pr3, ppf, pdxyz, ppool, pzero, psum[2];
#ifndef IAS15_CFT_LIBRARY
static V pxi, pxj, pdx, pdy, pdz;          /* energy_all()'s pair gather, and gravity_reference()'s */
#endif

/* ---- which pairs REBOUND computes, and who receives which of them ----
 *
 * reb_gravity_basic_calculate_acceleration() (gravity.c:167), OPENMP
 * off, is TWO loops and three settings, not one loop over the triangle:
 *
 *   active-active   i = starti .. N_active-1, j = startj .. i-1
 *                   mutual: i takes prefactj, j takes prefacti
 *   test-active     i = MAX(N_active, starti) .. N-1, j = startj .. N_active-1
 *                   one-way into i, and into j as well iff testparticle_type
 *
 * and gravity_ignore_terms is entirely two bounds (gravity.c:180-181):
 *
 *   NONE             starti 1, startj 0   every pair i > j
 *   BETWEEN_0_AND_1  starti 2, startj 0   only the (1,0) pair is dropped
 *   INVOLVING_0      starti 2, startj 1   every pair touching 0 is dropped
 *
 * What the port has to reproduce is not the SUM but the SEQUENCE: which
 * addends each particle receives and in what order. Working the loops
 * through, every particle still receives its partners in ASCENDING
 * partner index under all three settings and under testparticle_type -
 * as the `i` of its own pairs (j ascending, all below it), then as the
 * `j` of later pairs (i ascending, all above it), then the test-active
 * loop appending indices at or above N_active. So the shape of the
 * scatter below is the shape the port already had; what changes is the
 * membership of each particle's list.
 *
 * The list is held explicitly because the lengths now differ per
 * particle: `scat` holds, for particle p of the whole run, the pairs it
 * receives in order, each encoded as 2*l + side where l indexes the
 * pair vectors and side is 0 for "p is this pair's i, take pcx/y/zi"
 * and 1 for "p is its j, take pcx/y/zj".
 *
 * The PAIR VECTORS THEMSELVES stay the full triangle. A pair no list
 * names is computed and never read: that costs time on a run with many
 * test particles - N(N-1)/2 pair terms where REBOUND does far fewer -
 * and changes no bit of the answer, which is the trade taken here. What
 * it buys is that pair_i, pair_j, P and PS are exactly what they were,
 * so ias15_engine_set_masses_f64()'s gather through pair_i/pair_j and
 * energy()'s closed-form index s*PS + j*(j-1)/2 + i both keep meaning
 * what they meant. */
#define IGN_NONE            0    /* rebound.h:282-284, by value: this file */
#define IGN_BETWEEN_0_AND_1 1    /* may not include rebound.h (see         */
#define IGN_INVOLVING_0     2    /* src/ias15_engine.h for why).           */

static size_t eng_active = (size_t)-1;  /* r->N_active; -1 is "every particle" */
static int    eng_tptype;               /* r->testparticle_type */
static int    eng_ignore;               /* IGN_* above */
static size_t *scat;                    /* NB rows of scat_w, 2*l + side */
static size_t *scat_n;                  /* how many of each row are used */
static size_t  scat_w;                  /* row stride: the capacity's N - 1 */
static size_t  scat_max;                /* the longest row, so the shortest
                                         * scatter loop that covers them all */
static size_t  scat_pairs;              /* the pairs the rows fold, a system:
                                         * counted by the loops that build
                                         * them, for the record's `# active` */

static void build_gravity_tables(void);

static void build_scatter(void){
    const size_t na     = (eng_active == (size_t)-1 || eng_active > N) ? N : eng_active;
    const size_t starti = (eng_ignore == IGN_NONE) ? 1 : 2;
    const size_t startj = (eng_ignore == IGN_INVOLVING_0) ? 1 : 0;
    memset(scat_n, 0, NB * sizeof *scat_n);
    size_t np = 0;
    for (size_t s = 0; s < E; s++){
        const size_t base = s * N, pbase = s * PS;
        /* all active particle pairs; i > j throughout, so the pair's
         * index is the triangle's own */
        for (size_t i = starti; i < na; i++)
            for (size_t j = startj; j < i; j++){
                const size_t l = pbase + i * (i - 1) / 2 + j;
                scat[(base + i) * scat_w + scat_n[base + i]++] = 2 * l;
                scat[(base + j) * scat_w + scat_n[base + j]++] = 2 * l + 1;
                np += (s == 0);
            }
        /* interactions of test particles with active particles. i is at
         * or above N_active and j is below it, so i > j here too. */
        const size_t startitestp = na > starti ? na : starti;
        for (size_t i = startitestp; i < N; i++)
            for (size_t j = startj; j < na; j++){
                const size_t l = pbase + i * (i - 1) / 2 + j;
                scat[(base + i) * scat_w + scat_n[base + i]++] = 2 * l;
                if (eng_tptype)
                    scat[(base + j) * scat_w + scat_n[base + j]++] = 2 * l + 1;
                np += (s == 0);
            }
    }
    scat_pairs = np;
    scat_max = 0;
    for (size_t p = 0; p < NB; p++) if (scat_n[p] > scat_max) scat_max = scat_n[p];
    /* Gravity's index tables are this table and the pair list read
     * another way, so they are rebuilt here, at every call: wherever a
     * row or the pair list changes (ROUND3.md, P1). */
    build_gravity_tables();
}

/* ---- the tables gravity's program runs read through -----------------
 *
 * Built at the end of build_scatter(), which runs wherever the pair list
 * or a row can change: alloc_state(), ias15_engine_set_bodies() (after it
 * lists the pairs again) and ias15_engine_set_active(). A table built
 * for an old N would read the wrong partners, or past its source.
 *
 *   pair_tab  six entries a pair, lane-major: x_i, x_j, y_i, y_j, z_i
 *             and z_j, as indices into x. gravity-pair's six scratch-in
 *             slots.
 *   fold_tab  one table a fold run, end to end. Run q covers the entries
 *             fold_first[q] .. fold_first[q] + fold_width[q] - 1 of every
 *             row: lane 3p + k, slot t, is the (fold_first[q] + t)-th
 *             addend of particle p's row, coordinate k, as its index in
 *             the pool gravity-force deposits - six a pair, what its i
 *             receives in x, y and z, then what its j receives - or
 *             CFT_IDX_NONE past the row's end, which reads +0.
 *
 * The runs. A row has at most scat_max addends, and one run folds as many
 * as its program's width. The widths are the ones compiled in
 * (gravity-fold<K>, tools/gen_programs.py), and a device holds a program
 * to its own scratch depth (cft_caps.max_scratch), so the widest run is
 * the widest program the depth admits and the last is the narrowest that
 * holds what is left. Each run continues the sum the one before it
 * deposited. So the fold is ONE left fold from +0 in row order, cut into
 * runs: the order and the zero of REBOUND's `ax = 0; ax += ...`. The +0
 * past a row's end is exact, as the dense loop's was: the sum starts at
 * +0 and can never be -0, so x + (+0) is x's bits.
 *
 * The tables hold uint32 indices, cft.h's type, with CFT_IDX_NONE
 * reserved. So a pool of 2^32 - 1 elements or more - six a pair, so
 * 715,827,883 pairs - is refused by name. An ensemble has no width cap,
 * and that is where one would meet it. */
static uint32_t *pair_tab, *fold_tab;
static size_t    pair_tab_cap, fold_tab_cap;
static size_t    fold_runs, fold_runs_cap;
static size_t   *fold_first, *fold_width, *fold_off;
static int      *fold_wi;                  /* run q's width, as an index into fold_w[] */
static size_t    fold_w[32];               /* the compiled-in widths this device admits, narrowest first */
static int       n_fold_w = -1;            /* -1 until found */

/* The fold widths compiled in at this format that the device's scratch
 * depth admits, read from the compiled-in images themselves rather than
 * from a list. Found once: the format and the device are the run's. */
static void find_fold_widths(void){
    static const char pre[] = "gravity-fold";
    cft_caps c;
    if (n_fold_w >= 0) return;
    memset(&c, 0, sizeof c);
    c.struct_size = sizeof c;
    if (cft_get_caps(dev, &c) != CFT_OK) die("gravity: cft_get_caps failed: %s", cft_last_error());
    n_fold_w = 0;
    for (size_t i = 0; i < gravity_images_n; i++){
        const char *s = gravity_images[i].stem;
        size_t w;
        int k;
        if (strncmp(s, pre, sizeof pre - 1) || strcmp(gravity_images[i].format, cft_format_name(F))) continue;
        w = (size_t)strtoul(s + sizeof pre - 1, NULL, 10);
        if (!w || (c.max_scratch && w > c.max_scratch)) continue;   /* 0 is an unknown depth, which bounds nothing */
        if (n_fold_w == (int)(sizeof fold_w / sizeof fold_w[0])) die("gravity: more than %d fold widths compiled in", n_fold_w);
        for (k = n_fold_w++; k > 0 && fold_w[k - 1] > w; k--) fold_w[k] = fold_w[k - 1];
        fold_w[k] = w;
    }
    if (!n_fold_w)
        die("gravity: no compiled-in gravity-fold program at %s fits this device's %u scratch slots a lane "
            "(build/gravity_images.h)", cft_format_name(F), (unsigned)c.max_scratch);
}

static void *grow_table(void *t, size_t *cap, size_t need, size_t esz){
    if (need <= *cap) return t;
    free(t);
    t = malloc(need * esz);
    if (!t) die("out of memory");
    *cap = need;
    return t;
}

static void build_gravity_tables(void){
    size_t need = 0, wmax;
    find_fold_widths();
    wmax = fold_w[n_fold_w - 1];
    if (6 * P >= (size_t)CFT_IDX_NONE || 3 * NB >= (size_t)CFT_IDX_NONE)
        die("gravity: %zu pairs give a pool of %zu elements, and an index table's uint32 entries (cft.h) "
            "reach at most %lu", P, 6 * P, (unsigned long)CFT_IDX_NONE - 1);
    pair_tab = grow_table(pair_tab, &pair_tab_cap, 6 * P, sizeof *pair_tab);
    for (size_t l = 0; l < P; l++)
        for (size_t k = 0; k < 3; k++){
            pair_tab[6 * l + 2 * k]     = (uint32_t)(3 * pair_i[l] + k);
            pair_tab[6 * l + 2 * k + 1] = (uint32_t)(3 * pair_j[l] + k);
        }
    /* the runs: the widest admitted until what is left fits a narrower one */
    fold_runs = 0;
    for (size_t e0 = 0; e0 < scat_max; ){
        size_t left = scat_max - e0;
        int wi = n_fold_w - 1;
        if (left < wmax) for (wi = 0; fold_w[wi] < left; wi++) ;
        if (fold_runs == fold_runs_cap){
            fold_runs_cap = fold_runs_cap ? 2 * fold_runs_cap : 8;
            fold_first = realloc(fold_first, fold_runs_cap * sizeof *fold_first);
            fold_width = realloc(fold_width, fold_runs_cap * sizeof *fold_width);
            fold_off   = realloc(fold_off,   fold_runs_cap * sizeof *fold_off);
            fold_wi    = realloc(fold_wi,    fold_runs_cap * sizeof *fold_wi);
            if (!fold_first || !fold_width || !fold_off || !fold_wi) die("out of memory");
        }
        fold_first[fold_runs] = e0; fold_width[fold_runs] = fold_w[wi]; fold_wi[fold_runs] = wi; fold_off[fold_runs] = need;
        need += N3 * fold_w[wi];
        e0 += left < fold_w[wi] ? left : fold_w[wi];
        fold_runs++;
    }
    fold_tab = grow_table(fold_tab, &fold_tab_cap, need, sizeof *fold_tab);
    for (size_t q = 0; q < fold_runs; q++){
        const size_t w = fold_width[q];
        uint32_t *t = fold_tab + fold_off[q];
        for (size_t p = 0; p < NB; p++)
            for (size_t s = 0; s < w; s++){
                const size_t e = fold_first[q] + s;
                if (e >= scat_n[p]){
                    for (size_t k = 0; k < 3; k++) t[(3 * p + k) * w + s] = CFT_IDX_NONE;
                    continue;
                }
                const size_t enc = scat[p * scat_w + e], l = enc >> 1, side = enc & 1;
                for (size_t k = 0; k < 3; k++) t[(3 * p + k) * w + s] = (uint32_t)(6 * l + 3 * side + k);
            }
    }
}

static void alloc_pairs(void);

static void alloc_state(void){
    x = valloc(N3); v = valloc(N3); a = valloc(N3);
    x0 = valloc(N3); v0 = valloc(N3); a0 = valloc(N3); csx = valloc(N3); csv = valloc(N3); csa0 = valloc(N3); at = valloc(N3);
    for (int m = 0; m < 7; m++){ g[m] = valloc(N3); b[m] = valloc(N3); e[m] = valloc(N3); csb[m] = valloc(N3); er[m] = valloc(N3); br[m] = valloc(N3); }
    gcs = valloc(N3);
    T1 = valloc(NMAX); T2 = valloc(NMAX); T3 = valloc(NMAX); T4 = valloc(NMAX);
    SDT = valloc(E); SDTLAST = valloc(E); STPLAIN = valloc(E); STHI = valloc(E); STLO = valloc(E);
    SPCE = valloc(E); SPCELAST = valloc(E); SDTNEW = valloc(E); SRATIO = valloc(E); SDTDONE = valloc(E);
    DTB = valloc(NMAX); DTDB = valloc(NMAX); RB = valloc(NMAX);
    for (int m = 0; m < 7; m++){ PE[m] = valloc(N3); PB[m] = valloc(N3); }
    active = calloc(E, sizeof *active); pc_active = calloc(E, sizeof *pc_active); accepted = calloc(E, sizeof *accepted);
    pns_skip = calloc(E, sizeof *pns_skip); iters = calloc(E, sizeof *iters); pc_max = calloc(E, sizeof *pc_max);
    done = calloc(E, sizeof *done); rejected = calloc(E, sizeof *rejected); max_exceeded = calloc(E, sizeof *max_exceeded);
    pc_total = calloc(E, sizeof *pc_total);
    if (!active || !pc_active || !accepted || !pns_skip || !iters || !pc_max || !done || !rejected || !max_exceeded || !pc_total) die("out of memory");
    { int k = 0;
      slice_ptr[k++] = x; slice_ptr[k++] = v; slice_ptr[k++] = a; slice_ptr[k++] = x0; slice_ptr[k++] = v0; slice_ptr[k++] = a0;
      slice_ptr[k++] = csx; slice_ptr[k++] = csv; slice_ptr[k++] = csa0; slice_ptr[k++] = at;
      for (int m = 0; m < 7; m++){ slice_ptr[k++] = g[m]; slice_ptr[k++] = b[m]; slice_ptr[k++] = e[m]; slice_ptr[k++] = csb[m]; slice_ptr[k++] = er[m]; slice_ptr[k++] = br[m]; }
      if (k != NSLICE) die("slice table"); }
    snap = calloc(E, sizeof *snap); if (!snap) die("out of memory");
    for (size_t s = 0; s < E; s++) snap[s] = valloc(NSLICE * L);
    alloc_pairs();
}

/* The pair list, gravity's buffers and tables, and the scatter table:
 * everything gravity() reads but x, the masses, G and SOFT2. Separate
 * from alloc_state() so that --door-selftest can set up gravity alone. */
static void alloc_pairs(void){
    pair_i = calloc(P ? P : 1, sizeof *pair_i); pair_j = calloc(P ? P : 1, sizeof *pair_j);
    if (!pair_i || !pair_j) die("out of memory");
    size_t l = 0;
    for (size_t s = 0; s < E; s++)
        for (size_t i = 1; i < N; i++) for (size_t j = 0; j < i; j++){ pair_i[l] = s * N + i; pair_j[l] = s * N + j; l++; }
#ifndef IAS15_CFT_LIBRARY
    pxi = valloc(P); pxj = valloc(P); pdx = valloc(P); pdy = valloc(P); pdz = valloc(P);
#endif
    pmi = valloc(P); pmj = valloc(P); ps = valloc(P); pr = valloc(P); pr3 = valloc(P); ppf = valloc(P);
    pdxyz = valloc(3 * P); ppool = valloc(6 * P);
    pzero = valloc(N3); psum[0] = valloc(N3); psum[1] = valloc(N3);    /* valloc is calloc: pzero is +0 */
    for (l = 0; l < P; l++){ memcpy(E(pmi, l), E(mass, pair_i[l]), ESZ); memcpy(E(pmj, l), E(mass, pair_j[l]), ESZ); }
    /* The scatter table, sized for THIS N and never resized: the engine
     * allocates at its capacity and ias15_engine_set_bodies() only ever
     * shortens the run, so a fixed row stride keeps every row's address
     * valid as N falls. No particle can receive more than N - 1 pairs
     * under any of the settings above - active-active gives it at most
     * N_active - 1 and test-active at most N - N_active. */
    scat_w = N > 1 ? N - 1 : 1;
    scat = calloc(NB * scat_w, sizeof *scat);
    scat_n = calloc(NB, sizeof *scat_n);
    if (!scat || !scat_n) die("out of memory");
    build_scatter();
}

/* Masking. A system that must not change while the shared vectors do
 * is snapshotted before and restored after: byte copies, so what comes
 * back is exactly what went in. */
static void save_system(size_t s){
    for (int k = 0; k < NSLICE; k++) memcpy(E(snap[s], (size_t)k * L), E(slice_ptr[k], L * s), L * ESZ);
}
static void restore_system(size_t s){
    for (int k = 0; k < NSLICE; k++) memcpy(E(slice_ptr[k], L * s), E(snap[s], (size_t)k * L), L * ESZ);
}
/* a per-system scalar into every lane of that system */
static void bcast_sys(V dst, const V src){
    for (size_t s = 0; s < E; s++) for (size_t k = 0; k < L; k++) memcpy(E(dst, L * s + k), E(src, s), ESZ);
}
/* copy one system's slice of a per-lane vector */
static void copy_sys(V dst, const V src, size_t s){ memcpy(E(dst, L * s), E(src, L * s), L * ESZ); }
static void zero_sys(V dst, size_t s){ memset(E(dst, L * s), 0, L * ESZ); }

/* ------------------------------------------------------------------ */
/* Gravity, as REBOUND's reb_gravity_basic_calculate_acceleration       */
/* ------------------------------------------------------------------ */
/* One program run whose inputs may be read through index tables: the
 * indexed program-run wrapper, defined beside run_program() below. */
struct prog_io {
    cft_program *prog;
    size_t n;                    /* lanes */
    V in[4];                     /* streams a, b and c, then the scratch-in
                                  * block: n * n_scratch_in elements, or the
                                  * pool its table reads. Read, never written */
    const uint32_t *ix[4];       /* each input's table, or NULL for a dense one:
                                  * n entries a stream, n * n_scratch_in the block */
    size_t src[4];               /* the elements a tabled input's source holds */
    V sout, dep;                 /* n * n_scratch_out, and n * max_deposits */
};
static void vprog_ix(int r, const struct prog_io *io, const char *what);

/* Gravity's programs, compiled in (tools/gen_programs.py writes them,
 * tools/embed_programs.py compiles them into build/gravity_images.h), and
 * loaded at the first force evaluation. */
static cft_program *gravity_image(const char *stem){
    const char *fmt = cft_format_name(F);
    for (size_t i = 0; i < gravity_images_n; i++){
        const struct cft_embedded_image *im = &gravity_images[i];
        cft_program *p;
        cft_status st;
        if (strcmp(im->stem, stem) || strcmp(im->format, fmt)) continue;
        st = cft_program_load(dev, im->bytes, im->length, &p);
        if (st != CFT_OK)
            die("cft_program_load(%s-%s, compiled in): %s (%s)", stem, fmt, cft_strerror(st), cft_last_error());
        return p;
    }
    die("%s-%s is not among the gravity programs compiled in (build/gravity_images.h, which `make` "
        "builds from programs/gravity-*.cfta)", stem, fmt);
    return NULL;
}
static cft_program *g_pair, *g_cube, *g_force, *g_fold[sizeof fold_w / sizeof fold_w[0]];
static cft_program *fold_program(size_t q){
    const int i = fold_wi[q];
    if (!g_fold[i]){
        char stem[48];
        snprintf(stem, sizeof stem, "gravity-fold%zu", fold_w[i]);
        g_fold[i] = gravity_image(stem);
    }
    return g_fold[i];
}

/* REBOUND's gravity as a handful of program runs a force evaluation, in
 * place of 22 elementwise calls over the pairs and one more over every
 * coordinate per partner (ROUND3.md, P1). The order of every operation is
 * still REBOUND's; tools/gen_programs.py, "gravity", says how.
 *
 *   gravity-pair   dx, dy, dz and dx*dx + dy*dy + dz*dz + softening2,
 *                  its six coordinates gathered through pair_tab: by the
 *                  device, or by the host, as `pair_gather` says
 *   cft_sqrt       _r
 *   gravity-cube   _r*_r*_r
 *   cft_div        prefact = G/(_r*_r*_r)
 *   gravity-force  prefactj = -prefact*m_j and prefacti = prefact*m_i,
 *                  and the six products, into the pool
 *   gravity-fold   ax = 0, then each particle's addends in its row's order,
 *                  gathered from the pool through fold_tab: by the device,
 *                  or by the host, as `indexed` says
 *
 * On either route of either switch the same programs run on the same
 * bits; only who gathers differs. So the records, calls= and
 * program_calls= are the same on all four, and the `# route` lines say
 * which ran. Both switches are opt-in (engine_routes()): unless one is
 * forced on, the host gathers, because on the rev8a tile each device
 * gather made a step slower. The divide and the square root stay library
 * calls, as they were. */
/* J2 and J4 (ROUND4.md, P1): zonal_accel(), zonal_potential() and
 * zonal_record(), called below when a problem's zonal line was read. */
#include "ias15_zonal.inc"

static void gravity_body(void);
static void gravity(void){ double _t0 = now_s(); in_gravity = 1; gravity_body(); in_gravity = 0; t_gravity += now_s() - _t0; }
static void gravity_body(void){
    if (!g_pair){ g_pair = gravity_image("gravity-pair"); g_cube = gravity_image("gravity-cube"); g_force = gravity_image("gravity-force"); }
    if (P){
        const struct prog_io pairs = { g_pair, P, { SOFT2, NULL, NULL, x }, { NULL, NULL, NULL, pair_tab },
                                       { 0, 0, 0, N3 }, pdxyz, ps };
        const struct prog_io cube  = { g_cube, P, { pr, NULL, NULL, NULL }, { NULL, NULL, NULL, NULL },
                                       { 0, 0, 0, 0 }, NULL, pr3 };
        const struct prog_io force = { g_force, P, { ppf, pmi, pmj, pdxyz }, { NULL, NULL, NULL, NULL },
                                       { 0, 0, 0, 0 }, NULL, ppool };
        vprog_ix(ROUTE_PAIR_GATHER, &pairs, "gravity pair program");   /* SOFT2 rides as stream a: +0 unless a caller set one */
        vsqrt(pr, ps, P);                                               /* _r */
        vprog_ix(-1, &cube, "gravity cube program");
        vdiv(ppf, G, pr3, P);                                           /* prefact = G/(_r*_r*_r) */
        vprog_ix(-1, &force, "gravity force program");
    }
    /* ax = 0, then the rows: run q continues the sum run q - 1 deposited,
     * the first from pzero, the last into a. No run at all when no row
     * has an addend - N = 1, or N_active = 0 - and then a is +0, as
     * REBOUND's is. */
    double _a0 = now_s();
    if (!fold_runs) vzero(a, N3);
    for (size_t q = 0; q < fold_runs; q++){
        const struct prog_io fold = { fold_program(q), N3, { q ? psum[(q - 1) & 1] : pzero, NULL, NULL, ppool },
                                      { NULL, NULL, NULL, fold_tab + fold_off[q] }, { 0, 0, 0, 6 * P },
                                      NULL, q + 1 < fold_runs ? psum[q & 1] : a };
        vprog_ix(ROUTE_INDEXED, &fold, "gravity fold program");
    }
    t_g_accum += now_s() - _a0;
    /* a problem's zonal term, after the fold and so in every engine, at
     * every call site: predict and correct read only a0 and at */
    if (zonal_on) zonal_accel();
}

#ifndef IAS15_CFT_LIBRARY
/* The gravity this port issued until P1, verbatim: 22 elementwise calls
 * over the pairs, the host's gather before each subtraction, and one add
 * over the coordinates per partner, the host's scatter before each.
 * Nothing in the integration calls it now. --door-selftest holds every
 * route of gravity_body() against it, one force evaluation at a time and
 * at every format, so that the programs are held to the arithmetic every
 * record before P1 was made with, and not only to each other. Its
 * temporaries are its own, grown with P. */
static void gravity_reference(void){
    static V pt1, pt2, ppfi, ppfj, pcxi, pcyi, pczi, pcxj, pcyj, pczj, addend;
    static size_t cap_p, cap_n3;
    if (!pt1 || cap_p < P){
        V *t[] = { &pt1, &pt2, &ppfi, &ppfj, &pcxi, &pcyi, &pczi, &pcxj, &pcyj, &pczj };
        for (size_t k = 0; k < sizeof t / sizeof t[0]; k++){ free(*t[k]); *t[k] = valloc(P); }
        cap_p = P;
    }
    if (!addend || cap_n3 < N3){ free(addend); addend = valloc(N3); cap_n3 = N3; }
    if (P){
        /* per pair, in the order of REBOUND's loop, vectorised over pairs */
        { double _c0 = now_s(); for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l]), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l]), ESZ); } t_g_copy += now_s() - _c0; }
        vsub(pdx, pxi, pxj, P);                                   /* dx = x_i - x_j   (ghost box offset is +0: gb.x + x_i == x_i) */
        { double _c0 = now_s(); for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l] + 1), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l] + 1), ESZ); } t_g_copy += now_s() - _c0; }
        vsub(pdy, pxi, pxj, P);
        { double _c0 = now_s(); for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l] + 2), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l] + 2), ESZ); } t_g_copy += now_s() - _c0; }
        vsub(pdz, pxi, pxj, P);
        vmul(pt1, pdx, pdx, P);                                   /* dx*dx + dy*dy + dz*dz + softening2, left to right */
        vmul(pt2, pdy, pdy, P);
        vadd(ps, pt1, pt2, P);
        vmul(pt1, pdz, pdz, P);
        vadd(ps, ps, pt1, P);
        vadd(ps, ps, SOFT2, P);                                   /* + softening2; +0 unless a caller set one */
        vsqrt(pr, ps, P);                                         /* _r */
        vmul(pr3, pr, pr, P);                                     /* _r*_r*_r */
        vmul(pr3, pr3, pr, P);
        vdiv(ppf, G, pr3, P);                                     /* prefact = G/(_r*_r*_r) */
        vneg(pt1, ppf, P);                                        /* prefactj = -prefact*m_j */
        vmul(ppfj, pt1, pmj, P);
        vmul(ppfi, ppf, pmi, P);                                  /* prefacti = prefact*m_i */
        vmul(pcxi, ppfj, pdx, P); vmul(pcyi, ppfj, pdy, P); vmul(pczi, ppfj, pdz, P);   /* what particle i receives */
        vmul(pcxj, ppfi, pdx, P); vmul(pcyj, ppfi, pdy, P); vmul(pczj, ppfi, pdz, P);   /* what particle j receives */
    }
    /* ax = 0, then each particle's pairs in the order REBOUND's two
     * loops deliver them - build_scatter() above holds that order, one
     * row per particle; every system's particles at once, each with its
     * own row.
     *
     * The rows are no longer all the same length, so a particle whose
     * row has run out contributes +0 for the rest of the loop. That is
     * exact: the running sum starts at +0 (vzero is a memset) and can
     * never BE -0 - a cancellation rounds to +0 and +0 + -0 is +0 - so
     * x + (+0) returns x's bits for every value the sum can hold. */
    double _a0 = now_s();
    vzero(a, N3);
    for (size_t t = 0; t < scat_max; t++){
        double _c0 = now_s();
        for (size_t pg = 0; pg < NB; pg++){
            if (t >= scat_n[pg]){ memset(E(addend, 3 * pg), 0, 3 * ESZ); continue; }
            const size_t enc = scat[pg * scat_w + t], l = enc >> 1;
            V cx, cy, cz;
            if (enc & 1){ cx = pcxj; cy = pcyj; cz = pczj; }   /* pg is this pair's j */
            else        { cx = pcxi; cy = pcyi; cz = pczi; }   /* pg is its i */
            memcpy(E(addend, 3 * pg),     E(cx, l), ESZ);
            memcpy(E(addend, 3 * pg + 1), E(cy, l), ESZ);
            memcpy(E(addend, 3 * pg + 2), E(cz, l), ESZ);
        }
        t_g_copy += now_s() - _c0;
        vadd(a, a, addend, N3);
    }
    t_g_accum += now_s() - _a0;
}
#endif /* !IAS15_CFT_LIBRARY */

/* ------------------------------------------------------------------ */
/* Compensated summation: REBOUND's add_cs, or the exact 9.5 primitive  */
/* ------------------------------------------------------------------ */
static void add_cs(V p, V cs, const V inp, size_t n){
    /* y = inp - cs; t = p + y; cs = (t - p) - y; p = t */
    vsub(T3, inp, cs, n);
    if (!cs_augmented){
        vadd(T4, p, T3, n);
        vsub(T2, T4, p, n);
        vsub(cs, T2, T3, n);
        vcopy(p, T4, n);
    }else{
        /* (t, err) = augmentedAddition(p, y): t + err == p + y exactly,
         * so the compensation is exactly -err instead of Kahan's
         * estimate (t - p) - y, which is exact only when |p| >= |y|. */
        vaugadd(T4, T2, p, T3, n);
        vneg(cs, T2, n);
        vcopy(p, T4, n);
    }
}

/* ------------------------------------------------------------------ */
/* The predictor: positions at substep n from the b polynomial          */
/* ------------------------------------------------------------------ */
static V D1B[8], D2B[8];   /* fl(dt h_n) and its half, per lane, for the FMA form */

static void predict_positions(int n){
    V H = KH[n];
    if (arith_fma){
        /* t = b6; t = t*K_lvl + b_j down the levels; then + a0, then
         * fl(dt h/2) and v0, then * fl(dt h) - one rounding per level
         * instead of REBOUND's three */
        vcopy(T1, b[6], N3);
        for (int lvl = 0; lvl < 6; lvl++) vfmak(T1, T1, KHF[n - 1][lvl], b[5 - lvl], N3);
        vfmak(T1, T1, KHF[n - 1][6], a0, N3);
        vfma(T1, T1, D2B[n], v0, N3);
        vmul(T1, T1, D1B[n], N3);
        vsub(T1, T1, csx, N3);
        vadd(x, T1, x0, N3);
        return;
    }
    /* ((((((((b6*7*h/9 + b5)*3*h/4 + b4)*5*h/7 + b3)*2*h/3 + b2)*3*h/5 + b1)*h/2 + b0)*h/3 + a0)*dt*h/2 + v0)*dt*h,
     * each level as ((T*num)*h)/den with num/den = (j+1)/(j+3); the
     * levels REBOUND writes reduced (3/4, 2/3, 1/2) differ only by a
     * power of two, which rounds identically. The binary64 gate is what
     * proves that sentence. */
    /* the b6 level: (b6*7)*h/9; the numerator 1 of the b0 level is a
     * multiply by one, exact, kept so every level is the same code */
    vmulk(T1, b[6], KNUM[0], N3);
    for (int lvl = 0; lvl < 7; lvl++){
        if (lvl > 0) vmulk(T1, T1, KNUM[lvl], N3);
        vmulk(T1, T1, H, N3); vdiv(T1, T1, KDEN[lvl], N3);
        vadd(T1, T1, lvl < 6 ? b[5 - lvl] : a0, N3);
    }
    vmul(T1, T1, DTB, N3); vmulk(T1, T1, H, N3); vdiv(T1, T1, K2, N3); vadd(T1, T1, v0, N3);   /* *dt*h/2 + v0 */
    vmul(T1, T1, DTB, N3); vmulk(T1, T1, H, N3);                                              /* *dt*h */
    vsub(T1, T1, csx, N3);          /* xk = -csx + (...) */
    vadd(x, T1, x0, N3);            /* particle.x = xk + x0 */
}

/* ------------------------------------------------------------------ */
/* The corrector at substep n: improve g and b                          */
/* ------------------------------------------------------------------ */
static void pc_error(const V tmp);

/* The corrector's schedule (ROUND3.md, P2). --record-iters FILE writes
 * how many passes each system took in every step attempt; --replay-iters
 * FILE runs exactly those, and computes neither pc_error() nor the exit
 * test. The arithmetic is exactly reproducible, so a pass count is a
 * function of the input: the same passes over the same bits give the
 * same bits, and a replay's record must be its recording's, byte for
 * byte. That identity is the whole proof that skipping the test is exact.
 * The standalone program's alone: the library half never opens a
 * schedule, so both stay NULL there. sched_begin() and the rest are
 * beside step_attempt(). */
static FILE *sched_in, *sched_out;

static void correct(int n){
    /* gk = at; gk_cs = gravity_cs; add_cs(gk, gk_cs, -a0); add_cs(gk, gk_cs, csa0) */
    static V gk, gk_cs, tmp, neg_a0, gnew, told, y, t, u, prod;
    if (!gk){ gk = valloc(N3); gk_cs = valloc(N3); tmp = valloc(N3); neg_a0 = valloc(N3); gnew = valloc(N3); told = valloc(N3);
              y = valloc(N3); t = valloc(N3); u = valloc(N3); prod = valloc(N3); }
    vcopy(gk, at, N3);
    vcopy(gk_cs, gcs, N3);
    vneg(neg_a0, a0, N3);
    /* REBOUND applies add_cs twice here, Kahan's form regardless of --cs:
     * the compensation of the FORCE (gravity_cs) is a separate mechanism
     * from the compensation of the b coefficients, and with basic gravity
     * both inputs are +0. Written out so the roundings are its. */
    vsub(y, neg_a0, gk_cs, N3); vadd(t, gk, y, N3); vsub(u, t, gk, N3); vsub(gk_cs, u, y, N3); vcopy(gk, t, N3);
    vsub(y, csa0, gk_cs, N3);   vadd(t, gk, y, N3); vsub(u, t, gk, N3); vsub(gk_cs, u, y, N3); vcopy(gk, t, N3);
    /* g[n-1] = (((gk/rr[base] - g0)/rr[base+1] - g1)/... - g[n-2])/rr[base+n-1] */
    size_t base = (size_t)n * (n - 1) / 2;
    vcopy(told, g[n - 1], N3);
    if (arith_fma) vmulk(gnew, gk, KRINV[base], N3); else vdiv(gnew, gk, KRR[base], N3);
    for (int m = 1; m < n; m++){
        vsub(gnew, gnew, g[m - 1], N3);
        if (arith_fma) vmulk(gnew, gnew, KRINV[base + m], N3); else vdiv(gnew, gnew, KRR[base + m], N3);
    }
    vcopy(g[n - 1], gnew, N3);
    vsub(tmp, gnew, told, N3);                 /* tmp = g_new - g_old */
    size_t cbase = (size_t)(n - 1) * (n - 2) / 2;
    for (int m = 0; m < n - 1; m++){ vmulk(prod, tmp, KC[cbase + m], N3); add_cs(b[m], csb[m], prod, N3); }
    add_cs(b[n - 1], csb[n - 1], tmp, N3);
    if (n == 7 && !sched_in) pc_error(tmp);        /* a replay already knows the answer */
}

/* predictor_corrector_error, per system over its own coordinates.
 *
 * TWO forms, and which is REBOUND's depends on adaptive_mode - this is
 * the second place the mode reaches, integrator_ias15.c:580 and :598,
 * and the one that is easy to miss because it is in the CORRECTOR and
 * not in the step control. Every mode but INDIVIDUAL takes
 * max|tmp| / max|at| over the normal values; INDIVIDUAL takes the
 * largest per-coordinate fractional error |tmp/at|, the same shape of
 * estimate its step control uses. A port that implemented only the step
 * control would converge on a different iteration count and diverge at
 * the first step whose corrector stopped one pass earlier.
 *
 * ON THE DEVICE (ROUND3.md, P2). Every maximum here is REBOUND's, over
 * the NORMAL values from +0, and on the device it is two calls, as it is
 * on today's route:
 *   - cft-fp256's normalabs-<fmt> program: |x| where x is normal, and +0
 *     everywhere else - zero, subnormal, infinity, NaN - read off the
 *     encoding with integer instructions, so it raises nothing;
 *   - CFT_MAXALL over each system's L lanes, through the door's
 *     vreduce_seg(), which is cft_reduce_seg where the route is asked
 *     for, on a device publishing CFT_FEAT_REDUCE_SEG.
 * A maximum over those values is REBOUND's exactly. A masked lane is +0
 * and cannot raise it; a system with no normal coordinate gets +0, which
 * is REBOUND's maxak = 0; and 754's maximum selects an operand, so over
 * values that hold no NaN it raises nothing. INDIVIDUAL's divide comes
 * first, as it does on today's route, so its quotients are what the pair
 * reads.
 *
 * Today's route - |x|, a classify, and the host's loop over every
 * coordinate - is the fallback, wherever engine_routes() put the
 * reduce_seg family off. The door's own fallback, a cft_reduce a
 * segment, is not taken here: it costs a round trip a system, where the
 * host's loop costs none (cft.h, cft_reduce_seg).
 *
 * The accounting is the door's. Each maximum over every system is ONE
 * operation of the reduce_seg family, counted in its calls= on the
 * device (by vreduce_seg) and in its fallbacks= on today's route (here).
 * It is two library calls on either route, so calls= does not depend on
 * the route. The normalabs run is timed in t_elem, with the elementwise
 * calls it replaces, and is not counted in program_calls, so that key
 * does not depend on it either: the card-day normalisers keep both. */
static cft_program *prog_normalabs;

/* d = normalabs(a) over n lanes, one deposit a lane. Any STATUS is a
 * fault: the program has no scratch, no mark and one deposit. */
static void normalabs(V d, const V a, size_t n){
    cft_run_args ra;
    uint32_t fl = 0, bus = 0;
    cft_status st;
    double _t0 = now_s();
    if (!prog_normalabs) die("pc_error: the device route ran with no normalabs program loaded");
    memset(&ra, 0, sizeof ra);
    ra.struct_size = sizeof ra;
    ra.a = a; ra.n = n; ra.deposits = d; ra.flags_out = &fl; ra.bus_out = &bus;
    nbytes_staged += (unsigned long long)n * ESZ * 2;
    st = cft_program_run_ex(prog_normalabs, &ra);
    t_elem += now_s() - _t0;
    if (st == CFT_OK && bus) die("normalabs program: STATUS 0x%x, which this program never sets", (unsigned)bus);
    note(st, fl, "normalabs program");
}

static void pc_error(const V tmp){
    static V maxak, maxb6, aabs, tabs, fnum, fden, frac; static uint8_t *ca, *ct, *cf;
    const int device = route_on[ROUTE_REDUCE_SEG];
    if (!maxak){ maxak = valloc(E); maxb6 = valloc(E); aabs = valloc(N3); tabs = valloc(N3); ca = cbytes(N3); ct = cbytes(N3); }
    if (ADAPTIVE_MODE == 0){
        /* errork = fabs(tmp[k]/at[k]), the maximum of the normal ones,
         * from +0: REBOUND zeroes predictor_corrector_error at the top
         * of every pass and this runs at n = 7 only, so the maximum is
         * over this pass's N3 coordinates and nothing else.
         *
         * A system that has already left the corrector is not read, and
         * its lanes are given 1/1 so that they raise nothing - the same
         * sanitising the quotient below does with maxak and maxb6. Every
         * lane of a system still IN the corrector is divided, which is
         * exactly the N3 divisions REBOUND issues for it. */
        if (!frac){ fnum = valloc(N3); fden = valloc(N3); frac = valloc(N3); cf = cbytes(N3); if (!cf) die("out of memory"); }
        vcopy(fnum, tmp, N3); vcopy(fden, at, N3);
        for (size_t s = 0; s < E; s++){
            if (pc_active[s]) continue;
            for (size_t k = L * s; k < L * (s + 1); k++){ memcpy(E(fnum, k), K1, ESZ); memcpy(E(fden, k), K1, ESZ); }
        }
        vdiv(frac, fnum, fden, N3);
        if (device){
            /* |q| where q is normal, then each system's maximum, into SPCE */
            normalabs(tabs, frac, N3);
            vreduce_seg(CFT_MAXALL, SPCE, tabs, NULL, N3, L, "pc_error maximum");
            return;
        }
        vabs(frac, frac, N3);
        vclass(cf, frac, N3);
        for (size_t s = 0; s < E; s++){
            V m = E(SPCE, s);
            vzero(m, 1);
            for (size_t k = L * s; k < L * (s + 1); k++)
                if (is_normal_class(cf[k]) && bits_gt(E(frac, k), m)) memcpy(m, E(frac, k), ESZ);
        }
        route_fallbacks[ROUTE_REDUCE_SEG]++;
        return;
    }
    if (device){
        normalabs(aabs, at, N3); normalabs(tabs, tmp, N3);
        vreduce_seg(CFT_MAXALL, maxak, aabs, NULL, N3, L, "pc_error maximum");
        vreduce_seg(CFT_MAXALL, maxb6, tabs, NULL, N3, L, "pc_error maximum");
        for (size_t s = 0; s < E; s++)
            if (!pc_active[s]){ memcpy(E(maxak, s), K1, ESZ); memcpy(E(maxb6, s), K1, ESZ); }   /* unused: a harmless quotient */
    }else{
        vabs(aabs, at, N3); vabs(tabs, tmp, N3);
        vclass(ca, aabs, N3); vclass(ct, tabs, N3);
        for (size_t s = 0; s < E; s++){
            V ma = E(maxak, s), mb = E(maxb6, s);
            if (!pc_active[s]){ memcpy(ma, K1, ESZ); memcpy(mb, K1, ESZ); continue; }   /* unused: a harmless quotient */
            vzero(ma, 1); vzero(mb, 1);   /* +0, below every normal value, as REBOUND's maxak = 0 */
            for (size_t k = L * s; k < L * (s + 1); k++){
                if (is_normal_class(ca[k]) && bits_gt(E(aabs, k), ma)) memcpy(ma, E(aabs, k), ESZ);
                if (is_normal_class(ct[k]) && bits_gt(E(tabs, k), mb)) memcpy(mb, E(tabs, k), ESZ);
            }
        }
        route_fallbacks[ROUTE_REDUCE_SEG] += 2;
    }
    /* every system's quotient in one call: element s is what system s
     * would get from the scalar divide */
    vdiv(SPCE, maxb6, maxak, E);
}

/* The image the device route runs, at this run's format: compiled in
 * (Makefile, $(B)/normalabs_images.h, assembled from the pinned tree),
 * because the library half has no programs directory to read one from. */
#include "normalabs_images.h"
static const struct cft_embedded_image *corrector_image(void){
    for (size_t i = 0; i < normalabs_images_n; i++)
        if (!strcmp(normalabs_images[i].format, cft_format_name(F))) return &normalabs_images[i];
    return NULL;
}
static cft_status corrector_load(void){
    const struct cft_embedded_image *img = corrector_image();
    if (prog_normalabs) return CFT_OK;
    if (!img) return CFT_ERR_UNSUPPORTED;
    return cft_program_load(dev, img->bytes, img->length, &prog_normalabs);
}

/* Where the routes are decided, in main() and ias15_engine_open() alike.
 * With the route forced on, a device that publishes CFT_FEAT_REDUCE_SEG
 * but refuses the program the route needs is refused here, by name, as a
 * forced route the device lacks is - not at the first corrector pass.
 * Under auto the route is off, and no program is asked for. */
static int corrector_open(const char *artifact){
    cft_status st;
    if (!route_on[ROUTE_REDUCE_SEG]) return 0;
    st = corrector_load();
    if (st == CFT_OK) return 0;
    prog_normalabs = NULL;
    if (!corrector_image()){
        snprintf(eng_err, sizeof eng_err, "the reduce_seg route is on (by=%s), and this build carries no normalabs-%s "
                 "image for the corrector's exit test (normalabs_images.h)", route_by[ROUTE_REDUCE_SEG], cft_format_name(F));
    }else{
        const char *a = artifact ? artifact : "the software backend";
        snprintf(eng_err, sizeof eng_err, "the reduce_seg route is on (by=%s), and %s%.24s refuses the "
                 "corrector's program normalabs-%s: %.24s (%.40s). CFT_REBOUND_ROUTE_REDUCE_SEG=off "
                 "needs none.",
                 route_by[ROUTE_REDUCE_SEG], cut_mark(a, 24), cut_tail(a, 24), cft_format_name(F),
                 cft_strerror(st), cft_last_error());
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* The same two pieces as sequencer programs (--engine program)         */
/* ------------------------------------------------------------------ */
/* The standalone program's alone. The library half loads no programs -
 * load_programs() and load_one() read them from disk, which it does not
 * do - so it has no engine_program switch at all, and this whole path is
 * compiled out of it together with the switch's every use, rather than
 * left for the compiler to prove unreachable. Left in, gcc 13 with glibc's
 * fortified memcpy saw predict_positions_program()'s copy from prog_dep,
 * which only load_programs() allocates, and warned -Wnonnull on every
 * Linux build of the library (round 6: VR2 read it in CI's log, R4 and R7;
 * R7 reproduced it here with glibc's nonnull declaration of memcpy). */
#ifndef IAS15_CFT_LIBRARY
static cft_program *prog_predict, *prog_predict_ens, *prog_correct[8];
static V prog_bank, prog_sin, prog_sout, prog_dep;
static int use_ens_predict;   /* E > 1 with per-system steps: dt rides in the scratch block, not the bank */
static cft_program *prog_nextstep;   /* predict_next_step, once a step (predict_next_step_vec) */

static void *read_file(const char *path, size_t *len){
    FILE *f = fopen(path, "rb");
    if (!f) die("cannot open program image %s", path);
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    void *buf = malloc(n > 0 ? (size_t)n : 1);
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) die("short read on %s", path);
    fclose(f); *len = (size_t)n; return buf;
}

static cft_program *load_one(const char *stem){
    char path[512]; size_t len; void *img; cft_program *p;
    snprintf(path, sizeof path, "%s/%s-%s.cftp", programs_dir, stem, cft_format_name(F));
    img = read_file(path, &len);
    cft_status st = cft_program_load(dev, img, len, &p);
    if (st != CFT_OK) die("cft_program_load(%s): %s (%s)", path, cft_strerror(st), cft_last_error());
    free(img);
    return p;
}

static void load_programs(void){
    prog_predict = load_one("predict");
    if (use_ens_predict) prog_predict_ens = load_one("predict-ens");
    for (int n = 1; n < 8; n++){ char stem[16]; snprintf(stem, sizeof stem, "correct%d", n); prog_correct[n] = load_one(stem); }
    prog_nextstep = load_one("nextstep");
    prog_bank = valloc(16); prog_sin = valloc(N3 * 22); prog_sout = valloc(N3 * 22); prog_dep = valloc(N3);
}

static void run_program(cft_program *prog, const V a_, const V bb, const V c, size_t nbank,
                        size_t nsin, size_t nsout, const char *what){
    cft_run_args ra; memset(&ra, 0, sizeof ra);
    ra.struct_size = sizeof ra;
    ra.a = a_; ra.b = bb; ra.c = c; ra.n = N3;
    ra.bank = prog_bank; ra.bank_bytes = nbank * ESZ;
    ra.scratch_in = nsin ? prog_sin : NULL; ra.scratch_in_bytes = nsin * N3 * ESZ;
    ra.scratch_out = nsout ? prog_sout : NULL; ra.scratch_out_bytes = nsout * N3 * ESZ;
    ra.deposits = prog_dep; ra.counts = NULL;
    uint32_t fl = 0, bus = 0; ra.flags_out = &fl; ra.bus_out = &bus;
    ncalls_program++;
    nbytes_staged += (unsigned long long)ESZ * (3 * N3 + nbank + (nsin + nsout) * N3 + N3);
    double _t0 = now_s();
    cft_status st = cft_program_run_ex(prog, &ra);
    t_program += now_s() - _t0;
    if (st == CFT_OK && (bus & CFT_STATUS_DEPOSIT_OVERFLOW)) die("%s: deposit overflow", what);
    note(st, fl, what);
}
#endif /* !IAS15_CFT_LIBRARY: the program engine's state, its loader and run_program() */

/* The indexed program-run wrapper (ROUND3.md, P1). One run of io->prog
 * over io->n lanes, each of whose four inputs - the streams a, b and c,
 * and the scratch-in block - may be read through an index table
 * (cft_run_args.idx_*, ABI 0.14): with a table, input k's e-th element is
 * its source's [table[e]], and CFT_IDX_NONE reads +0. A stream's table has
 * n entries; the block's has n * n_scratch_in, lane-major as the block is.
 *
 * Route r decides, as the door decides every family (engine_routes()):
 *   - on: cft_program_run_ex with the tables, and the device gathers;
 *   - off, today's route: the host gathers every tabled input into
 *     scratch, and the same program runs dense. That is the indexed run's
 *     definition (cft.h, cft_run_args; the software backend's
 *     seq_load_in() reads one element through the table, or +0, where a
 *     dense run reads it at its own index), so the two give the same bits.
 * A run with no table has nothing to route. It is a plain run and counts
 * in neither of r's counters, and r is not read.
 *
 * ONE call in calls= and in program_calls= on either route, as every door
 * wrapper's, so that both compare equal across routes (check_door.py,
 * part 4). The run is timed in t_program, and inside gravity in t_g_lib
 * too. Today's route's gather is t_g_copy inside gravity, where the host
 * gathers it replaces were counted.
 *
 * The door's rules for a table, enforced here by name on BOTH routes, so
 * that today's route never computes what the new one refuses:
 *   - stream a may not be NULL: a run reads it into r0 in every lane;
 *   - a table on a NULL input, a table beside a source of zero elements,
 *     and a table on the block of a program that declares none are
 *     refused;
 *   - once any input has a table, neither the deposits nor the
 *     scratch-out block may overlap any input, dense or tabled;
 *   - an index at or past its source is refused, by libcft on the new
 *     route and by die() here on today's, so neither reads past a source.
 * The shape - slots in and out a lane, deposits a lane - is the program's
 * own, from cft_program_get_info(), never a number a caller wrote down. */
static V px_buf[4];
static size_t px_cap[4];
static V px_scratch(int k, size_t n){
    if (px_cap[k] < n){
        free(px_buf[k]);
        px_buf[k] = calloc(n ? n : 1, ESZ);
        if (!px_buf[k]) die("out of memory");
        px_cap[k] = n;
    }
    return px_buf[k];
}

static void vprog_ix(int r, const struct prog_io *io, const char *what){
    static const char *const inm[4] = { "stream a", "stream b", "stream c", "the scratch-in block" };
    static const char *const onm[2] = { "the deposits", "the scratch-out block" };
    cft_program_info pi;
    cft_run_args ra;
    cft_status st;
    uint32_t fl = 0, bus = 0;
    int tables = 0;
    double t0 = now_s(), tg = 0;
    memset(&pi, 0, sizeof pi);
    pi.struct_size = sizeof pi;
    if (cft_program_get_info(io->prog, &pi) != CFT_OK) die("%s: cft_program_get_info failed: %s", what, cft_last_error());
    const size_t n = io->n, nsin = pi.n_scratch_in, nsout = pi.n_scratch_out, ndep = pi.max_deposits;
    const size_t ent[4] = { n, n, n, n * nsin };                 /* a table's entries, a dense input's elements */
    unsigned long long bytes = (unsigned long long)ESZ * n * (ndep + nsout);     /* the outputs */
    if (!io->in[0]) die("%s: stream a is NULL, and a program run reads it into r0 in every lane (cft.h, cft_run_args)", what);
    for (int k = 0; k < 4; k++){
        if (!io->ix[k]) continue;
        if (!io->in[k])
            die("%s: %s has an index table and no source, which cft_program_run_ex refuses (cft.h, cft_run_args)", what, inm[k]);
        if (!io->src[k])
            die("%s: %s's index table is beside a source of zero elements, which cft_program_run_ex refuses "
                "(cft.h, cft_run_args)", what, inm[k]);
        if (k == 3 && !nsin)
            die("%s: the scratch-in block has an index table and the program declares no scratch input, "
                "which cft_program_run_ex refuses (cft.h, cft_run_args)", what);
        tables = 1;
    }
    for (int o = 0; o < 2 && tables; o++){
        const V out = o ? io->sout : io->dep;
        const size_t outn = o ? n * nsout : n * ndep;
        if (!out || !outn) continue;
        for (int k = 0; k < 4; k++){
            const size_t span = io->ix[k] ? io->src[k] : ent[k];
            if (!io->in[k] || !span) continue;
            if (out + outn * ESZ > io->in[k] && io->in[k] + span * ESZ > out)
                die("%s: %s overlap %s%s, and a run with an index table may write over none of its inputs "
                    "(cft.h, cft_run_args)", what, onm[o], inm[k], io->ix[k] ? "'s indexed source" : "");
        }
    }
    memset(&ra, 0, sizeof ra);
    ra.struct_size = sizeof ra;
    ra.n = n;
    ra.deposits = io->dep;
    ra.scratch_out = nsout ? io->sout : NULL; ra.scratch_out_bytes = n * nsout * ESZ;
    ra.flags_out = &fl; ra.bus_out = &bus;
    if (tables && route_on[r]){
        ra.a = io->in[0]; ra.b = io->in[1]; ra.c = io->in[2];
        ra.idx_a = io->ix[0]; ra.idx_b = io->ix[1]; ra.idx_c = io->ix[2];
        ra.idx_a_src = io->ix[0] ? io->src[0] : 0;
        ra.idx_b_src = io->ix[1] ? io->src[1] : 0;
        ra.idx_c_src = io->ix[2] ? io->src[2] : 0;
        ra.scratch_in = nsin ? io->in[3] : NULL;
        ra.scratch_in_bytes = io->ix[3] ? io->src[3] * ESZ : n * nsin * ESZ;
        ra.idx_scratch_in = io->ix[3];
        ra.idx_scratch_src = io->ix[3] ? io->src[3] : 0;
        for (int k = 0; k < 4; k++)
            if (io->in[k] && ent[k])
                bytes += io->ix[k] ? (unsigned long long)io->src[k] * ESZ + 4ull * ent[k] : (unsigned long long)ent[k] * ESZ;
        nbytes_staged += bytes;
        st = cft_program_run_ex(io->prog, &ra);
        route_calls[r]++;
    }else{
        V v[4];
        double g0 = now_s();
        for (int k = 0; k < 4; k++){
            v[k] = io->in[k];
            if (!io->in[k] || !ent[k]) continue;
            bytes += (unsigned long long)ent[k] * ESZ;
            if (!io->ix[k]) continue;
            v[k] = px_scratch(k, ent[k]);
            for (size_t e = 0; e < ent[k]; e++){
                const uint32_t t = io->ix[k][e];
                if (t == CFT_IDX_NONE) memset(E(v[k], e), 0, ESZ);     /* +0, all bits clear */
                else if (t >= io->src[k]) die("%s: %s's index %lu at entry %zu is past its source of %zu",
                                              what, inm[k], (unsigned long)t, e, io->src[k]);
                else memcpy(E(v[k], e), E(io->in[k], t), ESZ);
            }
        }
        tg = now_s() - g0;
        ra.a = v[0]; ra.b = v[1]; ra.c = v[2];
        ra.scratch_in = nsin ? v[3] : NULL; ra.scratch_in_bytes = n * nsin * ESZ;
        nbytes_staged += bytes;
        st = cft_program_run_ex(io->prog, &ra);
        if (tables) route_fallbacks[r]++;
    }
    ncalls_program++;
    {   double d = now_s() - t0 - tg;
        t_program += d;
        if (in_gravity){ t_g_lib += d; t_g_copy += tg; } else t_program += tg; }
    if (st == CFT_OK && (bus & CFT_STATUS_DEPOSIT_OVERFLOW)) die("%s: deposit overflow", what);
    note(st, fl, what);
}

/* The program engine's predictor and corrector: the standalone program's
 * alone, compiled out of the library half with its state above. */
#ifndef IAS15_CFT_LIBRARY
static void predict_positions_program(int n){
    for (int l = 0; l < 7; l++) memcpy(E(prog_bank, l), KHF[n - 1][l], ESZ);
    if (!use_ens_predict){
        /* bank: K0..K6, D2, D1 - one dt for the whole run, lane 0's */
        memcpy(E(prog_bank, 7), E(D2B[n], 0), ESZ);
        memcpy(E(prog_bank, 8), E(D1B[n], 0), ESZ);
        /* scratch in, lane-major: b0..b6, csx */
        for (size_t k = 0; k < N3; k++){
            for (int m = 0; m < 7; m++) memcpy(E(prog_sin, 8 * k + m), E(b[m], k), ESZ);
            memcpy(E(prog_sin, 8 * k + 7), E(csx, k), ESZ);
        }
        run_program(prog_predict, x0, v0, a0, 9, 8, 0, "predict program");
    }else{
        /* bank: K0..K6; scratch in: b0..b6, csx, then the lane's own D2, D1 */
        for (size_t k = 0; k < N3; k++){
            for (int m = 0; m < 7; m++) memcpy(E(prog_sin, 10 * k + m), E(b[m], k), ESZ);
            memcpy(E(prog_sin, 10 * k + 7), E(csx, k), ESZ);
            memcpy(E(prog_sin, 10 * k + 8), E(D2B[n], k), ESZ);
            memcpy(E(prog_sin, 10 * k + 9), E(D1B[n], k), ESZ);
        }
        run_program(prog_predict_ens, x0, v0, a0, 7, 10, 0, "predict-ens program");
    }
    vcopy(x, prog_dep, N3);
}

static void correct_program(int n){
    size_t base = (size_t)n * (n - 1) / 2, cbase = (size_t)(n - 1) * (n - 2) / 2;
    for (int m = 0; m < n; m++) memcpy(E(prog_bank, m), KRINV[base + m], ESZ);
    for (int m = 0; m < n - 1; m++) memcpy(E(prog_bank, n + m), KC[cbase + m], ESZ);
    for (size_t k = 0; k < N3; k++){
        memcpy(E(prog_sin, 22 * k), E(a0, k), ESZ);
        for (int m = 0; m < 7; m++){
            memcpy(E(prog_sin, 22 * k + 1 + m), E(g[m], k), ESZ);
            memcpy(E(prog_sin, 22 * k + 8 + m), E(b[m], k), ESZ);
            memcpy(E(prog_sin, 22 * k + 15 + m), E(csb[m], k), ESZ);
        }
    }
    run_program(prog_correct[n], at, NULL, NULL, (size_t)(2 * n - 1), 22, 22, "correct program");
    for (size_t k = 0; k < N3; k++){
        for (int m = 0; m < 7; m++){
            memcpy(E(g[m], k),   E(prog_sout, 22 * k + 1 + m), ESZ);
            memcpy(E(b[m], k),   E(prog_sout, 22 * k + 8 + m), ESZ);
            memcpy(E(csb[m], k), E(prog_sout, 22 * k + 15 + m), ESZ);
        }
    }
    if (n == 7 && !sched_in) pc_error(prog_dep);   /* a replay already knows the answer */
}
#endif /* !IAS15_CFT_LIBRARY: the program engine's path */

/* ------------------------------------------------------------------ */
/* predict_next_step, verbatim in structure, over every lane at once   */
/* ------------------------------------------------------------------ */
/* rb holds each lane's own step ratio; the powers q2..q7 are the same
 * six multiplications REBOUND does on its scalar, issued per lane. The
 * ratio > 20 branch (zero the prediction) is applied per system by the
 * caller after the fact - it is unreachable in REBOUND's own flow.
 *
 * Under --engine program all of it is ONE program run, nextstep-<fmt>
 * (tools/gen_programs.py): per lane the 69 operations below on the same
 * operands, so the same bits, at every format. rb is the run's stream
 * a and never a bank constant. In an ensemble each system keeps its own
 * step and so its own ratio: a ratio from the bank would be right for
 * one system, and for systems that happen to share one, and wrong for
 * every other (tools/check_program_engine.py's ensemble case is the one
 * that can tell). The scratch block carries _e and _b in and eo and bo
 * out, in place. The bank is each distinct binomial once, in the order
 * the loop below first meets it, which is the order nextstep_bank()
 * declares them in the generator.
 *
 * Each run is counted in the trailer's nextstep_calls, so the gate can
 * hold that the program ran, once per step that predicts: a comparison
 * of the two engines passes just as well if neither runs it. */
#ifndef IAS15_CFT_LIBRARY
static unsigned long long ncalls_nextstep;
#endif
static void predict_next_step_vec(const V rb, V *_e, V *_b, V *eo, V *bo){
#ifndef IAS15_CFT_LIBRARY
    if (engine_program){
        size_t nk = 0;
        ncalls_nextstep++;
        for (int m = 0; m < 7; m++)
            for (int j = 6; j > m; j--){
                size_t i = 0;
                while (i < nk && memcmp(E(prog_bank, i), KBIN[m][j], ESZ)) i++;
                if (i == nk) memcpy(E(prog_bank, nk++), KBIN[m][j], ESZ);
            }
        /* scratch, lane-major: e0..e6 in slots 0..6, b0..b6 in 7..13 */
        for (size_t k = 0; k < N3; k++)
            for (int m = 0; m < 7; m++){
                memcpy(E(prog_sin, 14 * k + m),     E(_e[m], k), ESZ);
                memcpy(E(prog_sin, 14 * k + 7 + m), E(_b[m], k), ESZ);
            }
        run_program(prog_nextstep, rb, NULL, NULL, nk, 14, 14, "nextstep program");
        for (size_t k = 0; k < N3; k++)
            for (int m = 0; m < 7; m++){
                memcpy(E(eo[m], k), E(prog_sout, 14 * k + m),     ESZ);
                memcpy(E(bo[m], k), E(prog_sout, 14 * k + 7 + m), ESZ);
            }
        return;
    }
#endif
    static V q[8], be[7], s, u;
    if (!s){ for (int i = 1; i < 8; i++) q[i] = valloc(N3); for (int m = 0; m < 7; m++) be[m] = valloc(N3); s = valloc(N3); u = valloc(N3); }
    vcopy(q[1], rb, N3);
    vmul(q[2], q[1], q[1], N3); vmul(q[3], q[1], q[2], N3); vmul(q[4], q[2], q[2], N3);
    vmul(q[5], q[2], q[3], N3); vmul(q[6], q[3], q[3], N3); vmul(q[7], q[3], q[4], N3);
    for (int m = 0; m < 7; m++) vsub(be[m], _b[m], _e[m], N3);
    for (int m = 0; m < 7; m++){
        /* e_m = q_{m+1} * (b6*C(7,m+1) + b5*C(6,m+1) + ... + b_{m+1}*C(m+2,m+1) + b_m), left to right */
        int first = 1;
        for (int j = 6; j > m; j--){
            vmulk(u, _b[j], KBIN[m][j], N3);
            if (first){ vcopy(s, u, N3); first = 0; } else vadd(s, s, u, N3);
        }
        if (first) vcopy(s, _b[m], N3); else vadd(s, s, _b[m], N3);
        vmul(eo[m], q[m + 1], s, N3);
    }
    for (int m = 0; m < 7; m++) vadd(bo[m], eo[m], be[m], N3);
}

/* ------------------------------------------------------------------ */
/* sqrt7 and the four step criteria                                     */
/* ------------------------------------------------------------------ */
static void sqrt7(V out, const V ain){
    V aa = valloc(1), scale = valloc(1), xx = valloc(1), x6 = valloc(1), q = valloc(1), d = valloc(1);
    vcopy(aa, ain, 1); vcopy(scale, K1, 1);
    while (s_lt(aa, K1EM7) && s_isnormal(aa)){ vmul(scale, scale, K0_1, 1); vmul(aa, aa, K1E7, 1); }
    while (s_lt(K1E2, aa) && s_isnormal(aa)){ vmul(scale, scale, K10, 1); vmul(aa, aa, K1EM7, 1); }
    vcopy(xx, K1, 1);
    for (int k = 0; k < 20; k++){
        vmul(x6, xx, xx, 1); vmul(x6, x6, xx, 1); vmul(x6, x6, xx, 1); vmul(x6, x6, xx, 1); vmul(x6, x6, xx, 1);
        vdiv(q, aa, x6, 1); vsub(d, q, xx, 1); vdiv(d, d, K7, 1); vadd(xx, xx, d, 1);
    }
    vmul(out, xx, scale, 1);
    free(aa); free(scale); free(xx); free(x6); free(q); free(d);
}

static V EPS, EPS5040;
/* sqrt7(epsilon 5040), broadcast. It depends only on epsilon, which is
 * fixed for a run of the standalone program - so it is computed once and
 * is the same bits at every step. The library shim (IAS15_CFT_LIBRARY)
 * may bind a second simulation with a different epsilon to the same
 * process-wide engine, and that, and only that, makes it stale. */
static V S7B;
static int s7_stale = 1;

/* ------------------------------------------------------------------ *
 * REBOUND's OTHER error estimate: adaptive_mode 0 and 1
 *
 * integrator_ias15.c:625-663. These two are not a branch inside the
 * PRS23 arm and could not be written as one: PRS23 and AARSETH85 share
 * every sum they use - a0 squared and four weighted sums of b - and
 * these two share none of them. They estimate the integrator error from
 * the LAST term of the series, b6, against the acceleration at the end
 * of the sequence, at, and then take
 *
 *     dt_new = sqrt7(epsilon / integrator_error) * dt_done
 *
 * or dt_done / safety_factor when that error is not normal.
 *
 * INDIVIDUAL (0) is the fractional error of every coordinate,
 * |b6[k]/at[k]|, maximised over the normal ones. Every coordinate is
 * divided, and so every lane's divide is one REBOUND issues too.
 *
 * GLOBAL (1) maximises |at[k]| and |b6[k]| SEPARATELY over the
 * coordinates of the particles whose motion this step resolves, and
 * divides the two maxima. REBOUND writes that divide inside the
 * particle loop, so it is issued once per particle it did not skip, on
 * the maxima so far, and the value that survives is the last one. The
 * loop below reproduces that - one divide per particle, all of them in
 * one call - rather than dividing once at the end. The two give the
 * same bits, because the maxima only grow; they do not raise the same
 * flags, and this file's rule is that a lane REBOUND computes is a lane
 * this port computes.
 *
 * Two places where REBOUND's own arithmetic raises, and this port must
 * raise with it rather than tidy up:
 *
 *   - GLOBAL's skip test divides by |x|^2, so a particle AT THE ORIGIN
 *     makes it 0/0. The quotient is NaN, NaN < 1e-16 is false, and the
 *     particle is therefore NOT skipped - the flag is REBOUND's
 *     estimate showing through, not a lane computed and never read.
 *   - INDIVIDUAL divides by at[k] for every coordinate, so a planar
 *     problem (az == 0 for all time) divides by zero on every z lane,
 *     every step. REBOUND gets an infinity or a NaN, isnormal() rejects
 *     it, and the coordinate drops out of the maximum. That is the
 *     failure REBOUND's own comment warns about at :620.
 *
 * So the standalone program's --no-flag-abort is not optional for these
 * two modes on most problems; the shim never aborts on flags.
 *
 * sqrt7 runs per system and per step here, because its argument is
 * epsilon/integrator_error and that changes every step - where PRS23's
 * is sqrt7(epsilon*5040), fixed for the run and cached in S7B. It is
 * issued only for a system whose error is normal, which is exactly when
 * REBOUND issues it. */
/* The velocities the step controller must read: the node's, when a
 * velocity-dependent force made the predictor run, and NULL for the
 * step's start otherwise. FVP is defined in the IAS15_CFT_LIBRARY
 * block below this function and cannot be named from here, so
 * step_attempt() points this at it. The standalone program never
 * assigns it - it has no force hook, so no velocity-dependent force is
 * reachable there and the step's start is always right. */
static V control_v;

static void dtnew_legacy(const V dtnB){
    static V qv, aabs, babs, sqc, comp, x2, v2, skq, dtp, PSKIP;
    static V runa, runb, pnum, pden, pq, errv, epsq, s7;
    static uint8_t *cq, *ca, *cb, *cerr;
    static size_t *lastp; static int *seen;
    if (!qv){
        qv = valloc(N3); aabs = valloc(N3); babs = valloc(N3); sqc = valloc(N3);
        comp = valloc(NB); x2 = valloc(NB); v2 = valloc(NB); skq = valloc(NB); dtp = valloc(NB);
        PSKIP = valloc(NB); pnum = valloc(NB); pden = valloc(NB); pq = valloc(NB);
        runa = valloc(E); runb = valloc(E); errv = valloc(E); epsq = valloc(1); s7 = valloc(1);
        cq = cbytes(N3); ca = cbytes(N3); cb = cbytes(N3); cerr = cbytes(E);
        lastp = calloc(E, sizeof *lastp); seen = calloc(E, sizeof *seen);
        if (!cq || !ca || !cb || !cerr || !lastp || !seen) die("out of memory");
    }
    if (ADAPTIVE_MODE == 0){
        /* errork = fabs(b6[k]/at[k]) for every coordinate; the maximum
         * of the normal ones within each system, from +0 */
        vdiv(qv, b[6], at, N3);
        vabs(qv, qv, N3);
        vclass(cq, qv, N3);
        for (size_t s = 0; s < E; s++){
            V m = E(errv, s);
            vzero(m, 1);                    /* integrator_error = 0.0 */
            for (size_t k = L * s; k < L * (s + 1); k++)
                if (is_normal_class(cq[k]) && bits_gt(E(qv, k), m)) memcpy(m, E(qv, k), ESZ);
        }
    }else{
        /* per particle, in REBOUND's order: (x*x + y*y) + z*z, and the
         * same for v. The position is the predictor's at h[7], which is
         * what r->particles hold when REBOUND reaches this.
         *
         * AND SO IS THE VELOCITY, WHEN A VELOCITY-DEPENDENT FORCE RAN.
         * REBOUND's node loop leaves the h[7]-PREDICTED velocities in
         * r->particles (integrator_ias15.c:446-449) whenever it predicts
         * them at all, nothing restores them before the step controller,
         * and this arm reads them at :632. So the velocities here must be
         * the node's and not the step's start - which is what control_v
         * carries, NULL meaning "no predictor ran, use v".
         *
         * This read the step's start until 2026-09-11, on a comment that
         * said the predictor runs only for a velocity-dependent force or
         * MEGNO and "neither is supported here". That was true until the
         * same day's work put velocity-dependent forces on the drop-in,
         * and then it was a live defect nobody owned: the force path and
         * the step criteria were separate parcels, and neither one's gate
         * crossed them. A documentation audit found the MECHANISM and
         * scanned 260 (speed, drag) configurations tuned to sit on the
         * skip threshold without flipping it, so it reported the
         * divergence as latent. It is not: tools/cases_seam.c runs the
         * combination the parcels' gates did not, and the pythagorean
         * problem under GLOBAL with a drag differs from REBOUND in 21 of
         * 21 values at about 1e-4 relative - a trajectory divergence, so
         * the step sequences parted rather than a last bit moving.
         *
         * Narrow, but only in where it enters: v2 feeds ONLY the skip
         * predicate fabs(v2*dt*dt/x2) < 1e-16, never the error estimate.
         * One flipped boolean on one step is enough, and a close
         * encounter reaches it where a tuned two-body problem does
         * not. */
        vmul(sqc, x, x, N3);
        for (size_t p = 0; p < NB; p++) memcpy(E(x2, p), E(sqc, 3 * p), ESZ);
        for (int c = 1; c < 3; c++){
            for (size_t p = 0; p < NB; p++) memcpy(E(comp, p), E(sqc, 3 * p + c), ESZ);
            vadd(x2, x2, comp, NB);
        }
        vmul(sqc, control_v ? control_v : v, control_v ? control_v : v, N3);
        for (size_t p = 0; p < NB; p++) memcpy(E(v2, p), E(sqc, 3 * p), ESZ);
        for (int c = 1; c < 3; c++){
            for (size_t p = 0; p < NB; p++) memcpy(E(comp, p), E(sqc, 3 * p + c), ESZ);
            vadd(v2, v2, comp, NB);
        }
        /* "Skip slowly varying accelerations":
         *   if (fabs(v2*r->dt*r->dt/x2) < 1e-16) continue;
         * r->dt is still dt_done where REBOUND evaluates this.
         *
         * The threshold is REBOUND's literal 1e-16 at every format, and
         * that is a decision rather than an oversight. The corrector's
         * tolerance IS scaled here (TOL = 1e-16 * 2^(53-p)) because it
         * asks "has this converged as far as the arithmetic can take
         * it"; this one asks "does the step move the particle at all",
         * a question about the problem and not about the precision. At
         * binary64 the two are the same bits, so the gate cannot tell
         * them apart and only the reasoning does. */
        for (size_t p = 0; p < NB; p++) memcpy(E(dtp, p), E(SDTDONE, p / N), ESZ);
        vmul(skq, v2, dtp, NB); vmul(skq, skq, dtp, NB); vdiv(skq, skq, x2, NB);
        vabs(skq, skq, NB);
        vcmplt(PSKIP, skq, K1E16, NB);
        vabs(aabs, at, N3); vabs(babs, b[6], N3);
        vclass(ca, aabs, N3); vclass(cb, babs, N3);
        for (size_t s = 0; s < E; s++){ vzero(E(runa, s), 1); vzero(E(runb, s), 1); seen[s] = 0; }
        for (size_t p = 0; p < NB; p++){
            size_t s = p / N;
            if (pred_at(PSKIP, p)){
                /* never read; 1/1 so that the lane raises nothing */
                memcpy(E(pnum, p), K1, ESZ); memcpy(E(pden, p), K1, ESZ);
                continue;
            }
            V ma = E(runa, s), mb = E(runb, s);
            for (size_t k = 3 * p; k < 3 * p + 3; k++){
                if (is_normal_class(ca[k]) && bits_gt(E(aabs, k), ma)) memcpy(ma, E(aabs, k), ESZ);
                if (is_normal_class(cb[k]) && bits_gt(E(babs, k), mb)) memcpy(mb, E(babs, k), ESZ);
            }
            memcpy(E(pnum, p), mb, ESZ); memcpy(E(pden, p), ma, ESZ);
            lastp[s] = p; seen[s] = 1;
        }
        vdiv(pq, pnum, pden, NB);           /* integrator_error = maxj/maxa */
        for (size_t s = 0; s < E; s++){
            /* the last non-skipped particle's quotient, or - if the step
             * resolved nobody's motion - the 0.0 REBOUND started from */
            if (seen[s]) memcpy(E(errv, s), E(pq, lastp[s]), ESZ);
            else vzero(E(errv, s), 1);
        }
    }
    vclass(cerr, errv, E);
    for (size_t s = 0; s < E; s++){
        if (!is_normal_class(cerr[s])){ memcpy(E(SDTNEW, s), E(dtnB, s), ESZ); continue; }
        vdiv(epsq, EPS, E(errv, s), 1);
        sqrt7(s7, epsq);
        vmul(E(SDTNEW, s), s7, E(SDTDONE, s), 1);
    }
}

/* PRS23 (2) and AARSETH85 (3): the criterion this port was written
 * around, and unchanged by the arrival of 0 and 1 above except that
 * dt_done/safety_factor, which all four need, is now computed by the
 * caller and handed in.
 *
 * The per-particle timescale is REBOUND's; every particle's is computed
 * in one call (a particle REBOUND would skip - a0^2 not normal - is
 * given the inputs 1 so that its lane raises nothing, and is never
 * read), the minimum within each system is a selection by bit pattern,
 * and the per-system step logic runs over all E systems at once, each
 * element the scalar operation the system would issue alone, both
 * branches computed and each system keeping its own. The step control's
 * call count is therefore independent of E here - which is exactly what
 * modes 0 and 1 cannot have, because sqrt7's argument is per system
 * there and its loop is data-dependent. */
static void dtnew_prs23(const V dtnB){
    static V sq, tmp, y[6], a0i, ts2, mints2, num, den;
    static V y1m, y2m, y3m, y4m, mim, r, dtnA; static uint8_t *cls, *cls2, *clsm;
    static V S[5];
    if (!sq){
        sq = valloc(N3); tmp = valloc(N3); for (int i = 0; i < 6; i++) y[i] = valloc(NB); a0i = valloc(NB); ts2 = valloc(NB);
        mints2 = valloc(E); num = valloc(NB); den = valloc(NB); cls = cbytes(NB); cls2 = cbytes(NB); clsm = cbytes(E);
        y1m = valloc(NB); y2m = valloc(NB); y3m = valloc(NB); y4m = valloc(NB); mim = valloc(E); r = valloc(E); dtnA = valloc(E);
        for (int i = 0; i < 5; i++) S[i] = valloc(N3);
        if (!cls || !cls2 || !clsm) die("out of memory");
    }
    if (s7_stale){
        if (!S7B) S7B = valloc(NMAX);
        V s7 = valloc(1); sqrt7(s7, EPS5040); vbcast(S7B, s7, NMAX); free(s7);
        s7_stale = 0;
    }
    /* per component: a0^2; (a0+b0+...+b6)^2; (sum (m+1) b_m)^2; (sum m(m+1) b_m)^2; (sum (m-1)m(m+1) b_m)^2 */
    V sums[5];
    vmul(S[0], a0, a0, N3);
    vadd(tmp, a0, b[0], N3); for (int m = 1; m < 7; m++) vadd(tmp, tmp, b[m], N3);
    vmul(S[1], tmp, tmp, N3);
    vcopy(tmp, b[0], N3); for (int m = 1; m < 7; m++){ vmul(sq, b[m], KY3[m], N3); vadd(tmp, tmp, sq, N3); }
    vmul(S[2], tmp, tmp, N3);
    vmul(tmp, b[1], KY4[1], N3); for (int m = 2; m < 7; m++){ vmul(sq, b[m], KY4[m], N3); vadd(tmp, tmp, sq, N3); }
    vmul(S[3], tmp, tmp, N3);
    vmul(tmp, b[2], KY5[2], N3); for (int m = 3; m < 7; m++){ vmul(sq, b[m], KY5[m], N3); vadd(tmp, tmp, sq, N3); }
    vmul(S[4], tmp, tmp, N3);
    /* per particle: sum of the three components, starting from 0, in order */
    for (int i = 0; i < 5; i++){
        sums[i] = (i == 0) ? a0i : y[i];
        vzero(sums[i], NB);
        for (int c = 0; c < 3; c++){
            for (size_t p = 0; p < NB; p++) memcpy(E(tmp, p), E(S[i], 3 * p + c), ESZ);
            vadd(sums[i], sums[i], tmp, NB);
        }
    }
    /* timescale2 = 2*y2/(y3 + sqrt(y4*y2)) for every particle at once.
     * REBOUND skips a particle whose a0^2 is not normal before dividing,
     * and a 0/0 here would raise a certificate flag for a particle it
     * never looks at: such a particle's inputs are replaced by 1 and
     * its lane is never read */
    vclass(cls, a0i, NB);
    for (size_t p = 0; p < NB; p++){
        if (is_normal_class(cls[p])){ memcpy(E(y1m, p), E(y[1], p), ESZ); memcpy(E(y2m, p), E(y[2], p), ESZ); memcpy(E(y3m, p), E(y[3], p), ESZ); memcpy(E(y4m, p), E(y[4], p), ESZ); }
        else { memcpy(E(y1m, p), K1, ESZ); memcpy(E(y2m, p), K1, ESZ); memcpy(E(y3m, p), K1, ESZ); memcpy(E(y4m, p), K1, ESZ); }
    }
    if (ADAPTIVE_MODE == 3){
        /* AARSETH85: (sqrt(y2*y4) + y3) / (sqrt(y3*y5) + y4), in this
         * file's names (y1m is REBOUND's y2, y2m its y3, y3m its y4,
         * y4m its y5). Every sum it needs was already computed for
         * PRS23; only y5 was going unread. */
        vmul(tmp, y1m, y3m, NB); vsqrt(tmp, tmp, NB); vadd(num, tmp, y2m, NB);
        vmul(tmp, y2m, y4m, NB); vsqrt(tmp, tmp, NB); vadd(den, tmp, y3m, NB);
    }else{
        /* PRS23: 2*y2 / (y3 + sqrt(y4*y2)) */
        vmul(num, K2, y1m, NB);
        vmul(tmp, y3m, y1m, NB); vsqrt(tmp, tmp, NB); vadd(den, y2m, tmp, NB);
    }
    vdiv(ts2, num, den, NB);
    vclass(cls2, ts2, NB);
    /* the minimum within each system over the particles REBOUND looks
     * at, from +inf, by bit pattern (all non-negative, none NaN) */
    for (size_t s = 0; s < E; s++) vcopy(E(mints2, s), KINF, 1);
    for (size_t p = 0; p < NB; p++){
        size_t s = p / N;
        if (!is_normal_class(cls[p]) || !is_normal_class(cls2[p])) continue;
        if (bits_gt(E(mints2, s), E(ts2, p))) memcpy(E(mints2, s), E(ts2, p), ESZ);
    }
    /* dt_new = sqrt(min_timescale2) * dt_done * sqrt7(epsilon 5040) when
     * the minimum is normal, else dt_done / safety_factor: both for
     * every system, each keeping its own branch's element */
    vclass(clsm, mints2, E);
    for (size_t s = 0; s < E; s++) memcpy(E(mim, s), is_normal_class(clsm[s]) ? E(mints2, s) : K1, ESZ);
    vsqrt(r, mim, E); vmul(r, r, SDTDONE, E); vmul(dtnA, r, S7B, E);
    for (size_t s = 0; s < E; s++) memcpy(E(SDTNEW, s), is_normal_class(clsm[s]) ? E(dtnA, s) : E(dtnB, s), ESZ);
}

/* For every active system: accepted[s] and SDTNEW[s], from SDTDONE[s].
 *
 * The error estimate is one of four and is chosen below. Everything
 * after it - REBOUND's min_dt floor, its rejection test and its growth
 * clamp - is the same three steps for all four, and is written once
 * here rather than once per criterion. */
static void choose_timestep(void){
    static V dtnB, dtnF, ad, rr, ar, P0, PR, PL, PI, INVB;
    if (!dtnB){
        dtnB = valloc(E); dtnF = valloc(E); ad = valloc(E); rr = valloc(E); ar = valloc(E);
        P0 = valloc(E); PR = valloc(E); PL = valloc(E); PI = valloc(E);
        /* 1/safety_factor depends on nothing at all: once, the same bits every step */
        { V inv = valloc(1); vdiv(inv, K1, K0_25, 1); INVB = valloc(NMAX); vbcast(INVB, inv, NMAX); free(inv); }
    }
    /* dt_done / safety_factor. Every one of the four criteria falls back
     * to it "in the rare case that the error estimate doesn't give a
     * finite number", and the clamp below raises to it; it depends on no
     * criterion, so it is computed once, here. */
    vdiv(dtnB, SDTDONE, K0_25, E);
    if (ADAPTIVE_MODE < 2) dtnew_legacy(dtnB);
    else                   dtnew_prs23(dtnB);
    /* REBOUND's floor:
     *   if (fabs(dt_new) < min_dt) dt_new = copysign(min_dt, dt_new);
     * At the default min_dt of +0 the comparison is false for every
     * system - including a dt_new of +-0, since 0 < 0 is false - so
     * nothing is selected and the step control is bit for bit what it
     * was before this existed. */
    vabs(ad, SDTNEW, E); vcmplt(P0, ad, SMINDT, E);
    vcopysign(dtnF, SMINDT, SDTNEW, E);
    for (size_t s = 0; s < E; s++)
        if (pred_at(P0, s)) memcpy(E(SDTNEW, s), E(dtnF, s), ESZ);
    /* fabs(dt_new/dt_done) < safety_factor -> reject; if it is larger
     * than 1/safety_factor, clamp to dt_done/safety_factor */
    vdiv(rr, SDTNEW, SDTDONE, E); vabs(ar, rr, E);
    vcmplt(PR, ar, K0_25, E);
    vcmplt(PL, K1, ar, E);
    vcmplt(PI, INVB, rr, E);
    for (size_t s = 0; s < E; s++){
        if (!active[s]) continue;
        int reject = pred_at(PR, s), larger = pred_at(PL, s);
        if (!reject && larger && pred_at(PI, s)) memcpy(E(SDTNEW, s), E(dtnB, s), ESZ);
        accepted[s] = !reject;
    }
}

/* ------------------------------------------------------------------ */
/* The force hook: r->additional_forces at every substage              */
/* ------------------------------------------------------------------ */
/* REBOUND's IAS15 never calls gravity directly. It calls
 * reb_simulation_update_acceleration(), which is gravity FOLLOWED BY
 * r->additional_forces(r) (simulation.c:643), at the top of every step
 * attempt and again at each of the seven Gauss-Radau nodes
 * (integrator_ias15.c:461) - and then reads particles[mk].ax straight
 * back into at[] at :467. So the port's two gravity() call sites are
 * the seam, and this is the half of it that lives in the engine.
 *
 * Library only. The standalone program has no caller to call back into,
 * and the compiled-out branch is what keeps the no-force path from
 * paying for a hook that can never be set. Under the library the cost
 * of "no forces" is one predictable test of a null pointer per node.
 *
 * The engine may not include rebound.h - src/ias15_cft.c builds both as
 * the program and, here, as a library half that knows nothing about
 * REBOUND, and that separation is load bearing - so the hook is a plain
 * callback over binary64 buffers. src/ias15_engine.h states the
 * contract; cft_force_hook() in src/reb_integrator_cft.c is the other
 * half, the one that knows what a particle is.
 */
#ifdef IAS15_CFT_LIBRARY
#include "ias15_engine.h"

static void eng_promote(V d, const double *s, size_t n);
static void eng_round(double *d, const V s, size_t n);

static ias15_engine_force_fn force_fn;
static void   *force_user;
static int     force_veldep;      /* r->force_is_velocity_dependent */
static double *fh_x, *fh_v, *fh_a, *fh_a_in;   /* the node, in binary64 */
static size_t  fh_cap;            /* coordinates the four buffers hold */
static V       FAW;               /* the routine's a, promoted back */
static V       FVP;               /* the node's predicted velocities */
static V       FT1;               /* the velocity predictor's accumulator */

/* The velocity predictor's Taylor factors, derived here rather than in
 * make_constants() so that adding this costs the constant table
 * nothing. The factor at the b_j level is (j+1)/(j+2), which is already
 * in lowest terms for every j (consecutive integers are coprime), and
 * is exactly how REBOUND writes it: 7/8, 6/7, 5/6, 4/5, 3/4, 2/3, 1/2.
 * Derived from the level index, never typed. */
static V KVNUM[7], KVDEN[7];

static void force_constants(void){
    if (KVNUM[0]) return;
    for (int lvl = 0; lvl < 7; lvl++){
        long j = 6 - lvl;                    /* b_j at this level */
        KVNUM[lvl] = kint(j + 1);
        KVDEN[lvl] = kint(j + 2);
    }
}

/* ONE PREDICTED VELOCITY SET PER NODE, and only when a
 * velocity-dependent force is registered.
 *
 * integrator_ias15.c:434 predicts velocities under
 *   r->calculate_megno || (r->additional_forces && r->force_is_velocity_dependent)
 * and not otherwise, so a velocity-INdependent force is handed the
 * step-start velocities - which is what v holds here, v being untouched
 * between vcopy(v0, v) at the top of the attempt and vcopy(v, v0) at
 * the bottom. MEGNO is refused by the shim, so this condition is the
 * force hook's own flag.
 *
 * REBOUND writes the result into particles[].v; nothing in IAS15 reads
 * it back except the force routine and, in adaptive_mode GLOBAL, the
 * step controller, and the end of the step recomputes every velocity
 * from v0. So the port keeps it in its own vector and leaves v alone.
 *
 * That is the same thing with one fewer way to go wrong for three of
 * the four criteria, and NOT the same thing for GLOBAL, which reads
 * r->particles[].v - the predicted ones, under a velocity-dependent
 * routine - where this port reads the step-start v. See the note in
 * dtnew_legacy() at the "per particle" branch for why that has not been
 * shown to change an answer and why nothing gates it.
 *
 *   vk = -csv + (((((((b6*7h/8 + b5)*6h/7 + b4)*5h/6 + b3)*4h/5
 *                    + b2)*3h/4 + b1)*2h/3 + b0)*h/2 + a0)*dt*h
 *   v_node = vk + v0
 *
 * Each level as ((T*num)*h)/den, the same shape as predict_positions,
 * because that is the shape REBOUND's expression has. The numerator 1
 * of the b0 level is a multiply by one - exact in every format - kept
 * so that every level is the same code.
 *
 * arith_fma IS NOT HONOURED HERE, and the combination is REFUSED
 * rather than left to disagree quietly. arith_fma is the form that
 * issues no correctly rounded divide - main() refuses
 * `--engine program` without it, saying so - and every level above
 * is a vdiv, so a step with this predictor in it is not that form. A
 * second KHF-shaped table would be a constant set with no gate behind
 * it: REBOUND has no FMA form to be equivalent to, and the standalone
 * program, where --arith fma IS gated, compiles the force hook out and
 * never reaches this function. So the shim refuses arith_fma = 1
 * together with a velocity-dependent routine - the fma_veldep row in
 * src/cft_supported.c - and this function runs only under arith_fma = 0.
 * arith_fma with a velocity-INdependent routine is supported and never
 * gets here. */
static void predict_velocities(int n){
    V H = KH[n];
    force_constants();
    if (!FVP){ FVP = valloc(N3); FT1 = valloc(N3); }
    vmulk(FT1, b[6], KVNUM[0], N3);
    for (int lvl = 0; lvl < 7; lvl++){
        if (lvl > 0) vmulk(FT1, FT1, KVNUM[lvl], N3);
        vmulk(FT1, FT1, H, N3); vdiv(FT1, FT1, KVDEN[lvl], N3);
        vadd(FT1, FT1, lvl < 6 ? b[5 - lvl] : a0, N3);
    }
    vmul(FT1, FT1, DTB, N3); vmulk(FT1, FT1, H, N3);  /* *dt*h */
    vsub(FT1, FT1, csv, N3);                          /* vk = -csv + (...) */
    vadd(FVP, FT1, v0, N3);                           /* particle.v = vk + v0 */
}

/* n = 0 is the call at the top of the attempt, where REBOUND's r->t is
 * still t_beginning; 1..7 are the nodes. `vnode` is what the routine
 * should see as the velocities.
 *
 * What comes back is binary64 and that is the ceiling: r->particles are
 * binary64 and it is the only interface REBOUND offers a callback, so a
 * component the routine wrote is binary64 from here on even in a
 * binary256 run. Gravity stays wide; the force does not. The bit
 * comparison below is what keeps that from spreading: a component the
 * routine did not change keeps its wide value exactly, so the no-force
 * path and a do-nothing routine are the same run, at every format. At
 * CFT_FP64 promote and round are memcpy and this is REBOUND's own
 * `at[k] = particles[mk].ax`, bit for bit, for any routine. */
static void apply_force_hook(int n, const V vnode){
    if (!force_fn) return;
    if (fh_cap < N3){
        free(fh_x); free(fh_v); free(fh_a); free(fh_a_in);
        /* cap_elems is valloc's floor - NMAX, at least 3 * the reserved
         * body count - so this allocates once however the count moves,
         * for the same reason every lazily allocated vector here does. */
        size_t want = cap_elems;
        if (want < N3) want = N3;
        fh_x = malloc(want * sizeof(double)); fh_v = malloc(want * sizeof(double));
        fh_a = malloc(want * sizeof(double)); fh_a_in = malloc(want * sizeof(double));
        if (!fh_x || !fh_v || !fh_a || !fh_a_in) die("out of memory");
        if (!FAW) FAW = valloc(N3);
        fh_cap = want;
    }
    eng_round(fh_x, x, N3);
    eng_round(fh_v, vnode, N3);
    eng_round(fh_a, a, N3);
    memcpy(fh_a_in, fh_a, N3 * sizeof(double));
    /* h[n] as REBOUND's own binary64 literal - tools/gen_constants.py
     * checks that the derived KH[] rounds to it bit for bit - and the
     * step this attempt is actually using, which a rejection changes
     * under a caller that only ever saw r->dt. */
    double h_n = 0.0, dt_now = 0.0;
    if (n) eng_round(&h_n, KH[n], 1);
    eng_round(&dt_now, SDT, 1);
    force_fn(force_user, n, h_n, dt_now, fh_x, fh_v, fh_a);
    eng_promote(FAW, fh_a, N3);
    for (size_t k = 0; k < N3; k++)
        if (memcmp(&fh_a[k], &fh_a_in[k], sizeof(double)) != 0)
            memcpy(E(a, k), E(FAW, k), ESZ);
}

void ias15_engine_set_force_hook(ias15_engine_force_fn fn, void *user, int velocity_dependent){
    force_fn = fn;
    force_user = fn ? user : NULL;
    force_veldep = fn ? (velocity_dependent != 0) : 0;
}
#else
/* The standalone program: no caller, no hook, and the node loop below
 * is the same source with this compiled away to nothing. */
#define apply_force_hook(n, vnode) ((void)0)
#endif /* IAS15_CFT_LIBRARY */

/* ------------------------------------------------------------------ */
/* The corrector's schedule: --record-iters and --replay-iters          */
/* ------------------------------------------------------------------ */
/* The unit is the step ATTEMPT, accepted or rejected, in the order they
 * happen: a schedule keyed on accepted steps would desync at the first
 * rejection. A line is one attempt and its fields are the systems: the
 * passes the system took, with c where the cap stopped it - that pass is
 * what iterations_max_exceeded counts, so a replay must count it too -
 * or - for a system not in the attempt. */
static int *sched_want, *sched_cap;
static long sched_attempts, sched_lineno;
static const char *sched_path;

/* The schedule's next line, or NULL at its end; comments and empty
 * lines are skipped unless raw. */
static char *sched_line(int raw){
    static char *buf;
    static size_t cap;
    for (;;){
        size_t n = 0;
        int c;
        if (!buf){ cap = 256; buf = malloc(cap); if (!buf) die("out of memory"); }
        while ((c = fgetc(sched_in)) != EOF && c != '\n'){
            if (n + 2 > cap){ cap *= 2; buf = realloc(buf, cap); if (!buf) die("out of memory"); }
            buf[n++] = (char)c;
        }
        if (c == EOF && n == 0) return NULL;
        if (n && buf[n - 1] == '\r') n--;
        buf[n] = 0;
        sched_lineno++;
        if (raw || (n && buf[0] != '#')) return buf;
    }
}

/* At the top of every attempt. Replaying, this attempt's line is read
 * and held to the run: a field for every system, a count for exactly the
 * systems in the attempt, and only counts the test itself could stop at.
 * Anything else is refused by name, never run. */
static void sched_begin(void){
    char *p;
    if (!sched_want){
        sched_want = calloc(E, sizeof *sched_want); sched_cap = calloc(E, sizeof *sched_cap);
        if (!sched_want || !sched_cap) die("out of memory");
    }
    sched_attempts++;
    memset(sched_cap, 0, E * sizeof *sched_cap);
    if (!sched_in) return;
    if (!(p = sched_line(0)))
        die("--replay-iters %s: the schedule ends after %ld step attempts, and this run makes more. "
            "A schedule replays only the run it was recorded from.", sched_path, sched_attempts - 1);
    for (size_t s = 0; s < E; s++){
        char *tok, *end;
        long n, stop = max_iter > 0 ? max_iter : 0;     /* where the cap stops a system */
        while (*p == ' ' || *p == '\t') p++;
        tok = p;
        while (*p && *p != ' ' && *p != '\t') p++;
        if (tok == p)
            die("--replay-iters %s: line %ld, step attempt %ld, has %zu fields, and this run has %zu systems",
                sched_path, sched_lineno, sched_attempts, s, E);
        if (*p) *p++ = 0;
        if (!strcmp(tok, "-")){
            if (active[s])
                die("--replay-iters %s: line %ld says system %zu was not in step attempt %ld, and it is",
                    sched_path, sched_lineno, s, sched_attempts);
            continue;
        }
        n = strtol(tok, &end, 10);
        if (*tok < '0' || *tok > '9' || end - tok > 6 || (*end && strcmp(end, "c")))
            die("--replay-iters %s: line %ld, field %zu: '%s' is not a pass count", sched_path, sched_lineno, s + 1, tok);
        if (!active[s])
            die("--replay-iters %s: line %ld gives system %zu %s in step attempt %ld, and it is not in that attempt",
                sched_path, sched_lineno, s, tok, sched_attempts);
        sched_cap[s] = *end == 'c';
        if (sched_cap[s] && n != stop)
            die("--replay-iters %s: line %ld says the cap stopped system %zu after %ld passes, and at --max-iter %d "
                "the cap stops a system after %ld", sched_path, sched_lineno, s, n, max_iter, stop);
        if (!sched_cap[s] && (n < 1 || n > max_iter))
            die("--replay-iters %s: line %ld gives system %zu %ld passes, and a system the cap did not stop leaves "
                "the corrector after 1 to %d", sched_path, sched_lineno, s, n, max_iter);
        sched_want[s] = (int)n;
    }
    while (*p == ' ' || *p == '\t') p++;
    if (*p)
        die("--replay-iters %s: line %ld, step attempt %ld, has more than %zu fields, and this run has %zu systems",
            sched_path, sched_lineno, sched_attempts, E, E);
}

/* One pass's decisions, replayed in place of the test: a system leaves
 * the corrector once it has run the recording's passes, and a cap the
 * recording hit is counted as it was there. It is the same save_system()
 * at the same pass as the test made, so an ensemble's masking is the
 * recording's as well. */
static int sched_pass(void){
    int any = 0;
    for (size_t s = 0; s < E; s++){
        if (!pc_active[s]) continue;
        if (iters[s] >= sched_want[s]){
            if (sched_cap[s]) max_exceeded[s]++;
            pc_active[s] = 0; save_system(s);
            continue;
        }
        iters[s]++;
        any = 1;
    }
    return any;
}

/* At the end of every attempt, recording: its line. */
static void sched_end(void){
    for (size_t s = 0; s < E; s++){
        if (s) fputc(' ', sched_out);
        if (!active[s]) fputc('-', sched_out);
        else fprintf(sched_out, "%d%s", iters[s], sched_cap[s] ? "c" : "");
    }
    fputc('\n', sched_out);
}

/* ------------------------------------------------------------------ */
/* One attempt at a step, for every active system at once:             */
/* REBOUND's reb_integrator_ias15_step_try                              */
/* ------------------------------------------------------------------ */
static void step_attempt(void){
    for (size_t s = 0; s < E; s++) if (!active[s]) save_system(s);
    /* reb_simulation_update_acceleration: gravity, then the user's
     * force. At this call REBOUND's r->t is still t_beginning and its
     * particles hold the step-start coordinates, so the hook is handed
     * v itself. a0 below is therefore the TOTAL acceleration, which is
     * what REBOUND copies out of particles[].a here. */
    gravity(); apply_force_hook(0, v);
    vcopy(x0, x, N3); vcopy(v0, v, N3); vcopy(a0, a, N3);
    vzero(csa0, N3);                             /* basic gravity: gravity_cs is csa0, always 0 */
    for (int m = 0; m < 7; m++) vzero(csb[m], N3);
    /* g from b */
    for (int m = 0; m < 6; m++){
        int first = 1;
        for (int j = 6; j > m; j--){
            vmulk(T2, b[j], KD[(size_t)j * (j - 1) / 2 + m], N3);
            if (first){ vcopy(T1, T2, N3); first = 0; } else vadd(T1, T1, T2, N3);
        }
        vadd(g[m], T1, b[m], N3);
    }
    vcopy(g[6], b[6], N3);
    if (arith_fma){
        /* fl(dt h_n) and its exact half, each lane with its system's dt */
        for (int n = 1; n < 8; n++){
            if (!D1B[n]){ D1B[n] = valloc(NMAX); D2B[n] = valloc(NMAX); }
            vmulk(D1B[n], DTB, KH[n], N3); vmulk(D2B[n], D1B[n], KHALF, N3);
        }
    }

    for (size_t s = 0; s < E; s++){
        vcopy(E(SPCE, s), K1E300, 1);
        vcopy(E(SPCELAST, s), K2, 1);
        iters[s] = 0;
        pc_active[s] = active[s];
    }
    if (sched_in || sched_out) sched_begin();      /* a replay's passes for this attempt, or refused */
    static V P_TOL, P_STALL; if (!P_TOL){ P_TOL = valloc(E); P_STALL = valloc(E); }
    int npass = 0;
    while (1){
        int any = 0;
        if (sched_in) any = sched_pass();          /* the recording's decisions, and no test */
        else{
            /* the two exit tests for every system at once; each element is
             * the scalar compare the system would issue alone */
            vcmplt(P_TOL, SPCE, TOL, E);
            vcmple(P_STALL, SPCELAST, SPCE, E);
            for (size_t s = 0; s < E; s++){
                if (!pc_active[s]) continue;
                V pce = E(SPCE, s), pce_last = E(SPCELAST, s);
                if (trace_pc && s == 0 && iters[s] > 0){
                    char buf[160]; size_t len = 0;
                    cft_to_decimal_char(dev, F, CFT_RNE, pce, 6, buf, sizeof buf, &len, NULL);
                    fprintf(stderr, "  step %ld iteration %d: predictor_corrector_error %s\n", steps_traced, iters[s], buf);
                }
                int stop = 0;
                if (pred_at(P_TOL, s)) stop = 1;
                else if (iters[s] > 2 && pred_at(P_STALL, s)) stop = 1;
                else if (iters[s] >= max_iter){ max_exceeded[s]++; if (sched_out) sched_cap[s] = 1; stop = 1; }
                if (stop){ pc_active[s] = 0; save_system(s); continue; }
                vcopy(pce_last, pce, 1);
                vzero(pce, 1);
                iters[s]++;
                any = 1;
            }
        }
        if (!any) break;
        npass++;
        for (int n = 1; n < 8; n++){
#ifndef IAS15_CFT_LIBRARY
            if (engine_program) predict_positions_program(n); else
#endif
            predict_positions(n);
#ifdef IAS15_CFT_LIBRARY
            /* REBOUND predicts the node's velocities only for a
             * velocity-dependent force (or MEGNO, which is refused);
             * without one the routine sees the step-start velocities,
             * which is what v still holds here. */
            if (force_fn && force_veldep) predict_velocities(n);
            gravity();
            apply_force_hook(n, (force_fn && force_veldep) ? FVP : v);
#else
            gravity();
#endif
            vcopy(at, a, N3);
#ifndef IAS15_CFT_LIBRARY
            if (engine_program) correct_program(n); else
#endif
            correct(n);
        }
        /* a system that left the corrector keeps the state it left with */
        for (size_t s = 0; s < E; s++) if (active[s] && !pc_active[s]) restore_system(s);
    }
    if (sched_out) sched_end();
    if (trace_pc){ steps_traced++; if (steps_traced >= trace_pc) trace_pc = 0; }
    for (size_t s = 0; s < E; s++){
        if (!active[s]) continue;
        pc_total[s] += (unsigned long long)iters[s];
        if (iters[s] > pc_max[s]) pc_max[s] = iters[s];
        pc_lane_sum += (unsigned long long)iters[s];
        pc_lane_max += (unsigned long long)npass;
    }

    for (size_t s = 0; s < E; s++) vcopy(E(SDTDONE, s), E(SDT, s), 1);
    if (adaptive){
#ifdef IAS15_CFT_LIBRARY
        /* The node loop has just ended at h[7]. If the predictor ran,
         * FVP holds exactly what REBOUND leaves in r->particles for its
         * step controller to read; if it did not, the step's start is
         * what REBOUND has too. Same condition as the hook above, so
         * the two cannot disagree about whether a prediction happened. */
        control_v = (force_fn && force_veldep) ? FVP : NULL;
#endif
        choose_timestep();
        for (size_t s = 0; s < E; s++){
            if (!active[s]) continue;
            if (!accepted[s]){
                /* reset particles to the step start */
                copy_sys(x, x0, s); copy_sys(v, v0, s); copy_sys(a, a0, s);
                rejected[s]++;
            }
            vcopy(E(SDT, s), E(SDTNEW, s), 1);
        }
    }else if (att_ok){
        /* --dt-file's attempts form (ROUND4.md, P3): the attempt's recorded
         * outcome in place of choose_timestep()'s, and the next attempt's
         * recorded dt in place of its dt_new. Everything else is the branch
         * above's, so a recorded rejection is taken as the run took it: the
         * step's start restored here, the end-of-step update skipped and
         * the next step's e and b predicted from er and br with ratio
         * dt / dt_last_done below (not at all before the first accepted
         * step). One system: main() refuses an ensemble. */
        if (att_at >= natt) die("--dt-file: the attempts record ends after %ld attempts, and this run makes more", natt);
        accepted[0] = att_ok[att_at];
        if (!accepted[0]){
            copy_sys(x, x0, 0); copy_sys(v, v0, 0); copy_sys(a, a0, 0);
            rejected[0]++;
        }
        vcopy(E(SDT, 0), dtlist[att_at + 1], 1);
        att_at++;
    }else{
        for (size_t s = 0; s < E; s++) accepted[s] = active[s];
    }
    /* positions and velocities at the end of the step, every lane; a
     * rejected system is restored afterwards, which is REBOUND's "skip" */
    for (size_t s = 0; s < E; s++) if (active[s] && !accepted[s]) save_system(s);
    bcast_sys(DTDB, SDTDONE);
    for (int m = 6; m >= 0; m--){
        if (arith_fma) vmulk(T1, b[m], KPOSR[m], N3); else vdiv(T1, b[m], KPOS[m], N3);
        vmul(T1, T1, DTDB, N3); vmul(T1, T1, DTDB, N3); add_cs(x0, csx, T1, N3);
    }
    if (arith_fma) vmulk(T1, a0, KPOSR[7], N3); else vdiv(T1, a0, KPOS[7], N3);
    vmul(T1, T1, DTDB, N3); vmul(T1, T1, DTDB, N3); add_cs(x0, csx, T1, N3);
    vmul(T1, v0, DTDB, N3); add_cs(x0, csx, T1, N3);
    for (int m = 6; m >= 0; m--){
        if (arith_fma) vmulk(T1, b[m], KVELR[m], N3); else vdiv(T1, b[m], KVEL[m], N3);
        vmul(T1, T1, DTDB, N3); add_cs(v0, csv, T1, N3);
    }
    vmul(T1, a0, DTDB, N3); add_cs(v0, csv, T1, N3);
    for (size_t s = 0; s < E; s++) if (active[s] && !accepted[s]) restore_system(s);

    /* t += dt_done for every accepted system at once - the plain sum
     * REBOUND keeps, and an exact one beside it. A system that did not
     * accept adds +0, which is exact, raises nothing, and leaves its
     * time bit for bit (no time here is ever -0: they start at +0 and
     * an augmented error term is +0 when the sum is exact). */
    static V DTADD, TR, TERR; if (!DTADD){ DTADD = valloc(E); TR = valloc(E); TERR = valloc(E); }
    for (size_t s = 0; s < E; s++){
        if (active[s] && accepted[s]) memcpy(E(DTADD, s), E(SDTDONE, s), ESZ); else memset(E(DTADD, s), 0, ESZ);
    }
    vadd(STPLAIN, STPLAIN, DTADD, E);
    vaugadd(TR, TERR, STHI, DTADD, E); vadd(STLO, STLO, TERR, E); vcopy(STHI, TR, E);
    /* --attempts-out: this attempt, accepted or not, with the dt it tried.
     * One system (main() refuses more), so system 0 is the attempt. */
    if (att_out && active[0]){
        char buf[160]; size_t len = 0;
        cft_to_hex_char(dev, F, E(SDTDONE, 0), buf, sizeof buf, &len);
        fprintf(att_out, "%s %c\n", buf, accepted[0] ? 'a' : 'r');
    }
    for (size_t s = 0; s < E; s++){
        if (!(active[s] && accepted[s])) continue;
        V dt_done = E(SDTDONE, s);
        vcopy(E(SDTLAST, s), dt_done, 1);
        if (dt_out) { char buf[160]; size_t len = 0; cft_to_hex_char(dev, F, dt_done, buf, sizeof buf, &len); fprintf(dt_out, "%s\n", buf); }
        done[s]++;
        if (dtlist && !att_ok){
            if (done[s] < ndtlist) vcopy(E(SDT, s), dtlist[done[s]], 1);
        }
    }
    vcopy(x, x0, N3); vcopy(v, v0, N3);
    for (size_t s = 0; s < E; s++){
        if (!(active[s] && accepted[s])) continue;
        for (int m = 0; m < 7; m++){ copy_sys(er[m], e[m], s); copy_sys(br[m], b[m], s); }
    }
    /* the prediction of the next step's e and b: from e, b with ratio
     * dt/dt_done after an accepted step; from er, br with ratio
     * dt/dt_last_done after a rejected one (not at all if it was the
     * first step); every active system's lanes in one pass */
    static V RDIV, P20; if (!RDIV){ RDIV = valloc(E); P20 = valloc(E); }
    int any_pns = 0;
    for (size_t s = 0; s < E; s++){
        pns_skip[s] = 1;
        memcpy(E(RDIV, s), K1, ESZ);               /* a harmless divisor for a system that predicts nothing */
        if (!active[s]) continue;
        if (accepted[s]){
            memcpy(E(RDIV, s), E(SDTDONE, s), ESZ);
            for (int m = 0; m < 7; m++){ copy_sys(PE[m], e[m], s); copy_sys(PB[m], b[m], s); }
            pns_skip[s] = 0;
        }else if (!s_eq(E(SDTLAST, s), K0)){
            memcpy(E(RDIV, s), E(SDTLAST, s), ESZ);
            for (int m = 0; m < 7; m++){ copy_sys(PE[m], er[m], s); copy_sys(PB[m], br[m], s); }
            pns_skip[s] = 0;
        }
        if (!pns_skip[s]) any_pns = 1;
    }
    if (any_pns){
        /* every system's ratio in one divide: dt / dt_done after an
         * accepted step, dt / dt_last_done after a rejected one */
        vdiv(SRATIO, SDT, RDIV, E);
        bcast_sys(RB, SRATIO);
        predict_next_step_vec(RB, PE, PB, e, b);
        vcmplt(P20, K20, SRATIO, E);               /* ratio > 20: do not predict */
        for (size_t s = 0; s < E; s++){
            if (pns_skip[s]) continue;
            if (pred_at(P20, s))
                for (int m = 0; m < 7; m++){ zero_sys(e[m], s); zero_sys(b[m], s); }
        }
        for (size_t s = 0; s < E; s++) if (active[s] && pns_skip[s]) restore_system(s);
    }
    for (size_t s = 0; s < E; s++) if (!active[s]) restore_system(s);
    bcast_sys(DTB, SDT);
}

/* ------------------------------------------------------------------ */
/* Energy, as REBOUND's reb_simulation_energy, every system at once     */
/* ------------------------------------------------------------------ */
#ifndef IAS15_CFT_LIBRARY
static void energy_all(V out){
    static V bvx, bvy, bvz, bt, bu, ekin, epot, half, halfb, tt, uu;
    if (!bvx){ bvx = valloc(NB); bvy = valloc(NB); bvz = valloc(NB); bt = valloc(NB); bu = valloc(NB);
               ekin = valloc(E); epot = valloc(E); half = valloc(1); halfb = valloc(NB); tt = valloc(P); uu = valloc(P); }
    vdiv(half, K1, K2, 1); vbcast(halfb, half, NB);
    /* 0.5 * m * (vx*vx + vy*vy + vz*vz), every body at once */
    for (size_t i = 0; i < NB; i++){ memcpy(E(bvx, i), E(v, 3 * i), ESZ); memcpy(E(bvy, i), E(v, 3 * i + 1), ESZ); memcpy(E(bvz, i), E(v, 3 * i + 2), ESZ); }
    vmul(bt, bvx, bvx, NB); vmul(bu, bvy, bvy, NB); vadd(bt, bt, bu, NB);
    vmul(bu, bvz, bvz, NB); vadd(bt, bt, bu, NB);
    vkmul(bu, halfb, mass, NB); vmul(bu, bu, bt, NB);
    /* - G m_i m_j / r for every pair at once (the pair list is (i > j);
     * the energy loop's (i < j) gives the same dx up to sign, and the
     * square is the same bits) */
    if (P){
        for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l]), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l]), ESZ); }
        vsub(pdx, pxi, pxj, P);
        for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l] + 1), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l] + 1), ESZ); }
        vsub(pdy, pxi, pxj, P);
        for (size_t l = 0; l < P; l++){ memcpy(E(pxi, l), E(x, 3 * pair_i[l] + 2), ESZ); memcpy(E(pxj, l), E(x, 3 * pair_j[l] + 2), ESZ); }
        vsub(pdz, pxi, pxj, P);
        vmul(tt, pdx, pdx, P); vmul(uu, pdy, pdy, P); vadd(tt, tt, uu, P); vmul(uu, pdz, pdz, P); vadd(tt, tt, uu, P); vsqrt(tt, tt, P);
        /* G*m_j*m_i with j the larger index, as reb_simulation_energy
         * multiplies it; the list's pair_i IS the larger index */
        vkmul(uu, G, pmi, P); vmul(uu, uu, pmj, P); vdiv(uu, uu, tt, P);
    }
    /* the sums, in REBOUND's order within each system, every system at
     * once: element s of each call is the scalar add system s would do.
     * With a problem's active line they run as reb_simulation_energy's
     * (tools.c) do: N_interact = N_active under testparticle_type 0, so
     * only the active bodies count, kinetic and potential alike. With no
     * active line every body is active, and these are the sums they
     * always were (ROUND4.md, P0; V0 found the first version counting
     * every body). */
    const size_t na = (eng_active == (size_t)-1 || eng_active > N) ? N : eng_active;
    const size_t ni = eng_tptype ? N : na;
    static V gat; if (!gat) gat = valloc(E);
    vzero(ekin, E); vzero(epot, E);
    for (size_t i = 0; i < ni; i++){
        for (size_t s = 0; s < E; s++) memcpy(E(gat, s), E(bu, s * N + i), ESZ);
        vadd(ekin, ekin, gat, E);
    }
    for (size_t i = 0; i < na; i++) for (size_t j = i + 1; j < ni; j++){
        for (size_t s = 0; s < E; s++) memcpy(E(gat, s), E(uu, s * PS + j * (j - 1) / 2 + i), ESZ);   /* pair (j > i) of the list */
        vsub(epot, epot, gat, E);
    }
    if (zonal_on) zonal_potential(epot);
    vadd(out, ekin, epot, E);
    vaddk(out, out, K0, E);  /* + energy_offset, which is 0 */
}
#endif /* !IAS15_CFT_LIBRARY */

/* ------------------------------------------------------------------ */
/* Records                                                              */
/* ------------------------------------------------------------------ */
#ifndef IAS15_CFT_LIBRARY
static void puthex(const V a_){
    char buf[160]; size_t len = 0;
    cft_status st = cft_to_hex_char(dev, F, a_, buf, sizeof buf, &len);
    if (st != CFT_OK) die("to_hex: %s", cft_strerror(st));
    printf(" %s", buf);
}

static void dump_constants(void){
    printf("# constants at %s (hex = exact bits)\n", cft_format_name(F));
    for (int i = 0; i < 8; i++){ printf("h[%d]", i); puthex(KH[i]); printf("\n"); }
    for (int i = 0; i < 28; i++){ printf("rr[%d]", i); puthex(KRR[i]); printf("\n"); }
    for (int i = 0; i < 21; i++){ printf("c[%d]", i); puthex(KC[i]); printf("\n"); }
    for (int i = 0; i < 21; i++){ printf("d[%d]", i); puthex(KD[i]); printf("\n"); }
    printf("pc_tol"); puthex(TOL); printf("\n");
}

/* The attempts form of a dt file (ROUND4.md, P3): what --attempts-out
 * writes, and what --dt-file replays when a file's first line is this. */
#define ATT_MAGIC "# cft-rebound attempts v1"

/* One line of an attempts record, of any length (its run line is a whole
 * run key), without its line end; NULL at the end of the file. */
static char *att_line(FILE *f, long *lineno){
    static char *buf;
    static size_t cap;
    size_t n = 0;
    int c;
    if (!buf){ cap = 256; buf = malloc(cap); if (!buf) die("out of memory"); }
    while ((c = fgetc(f)) != EOF && c != '\n'){
        if (n + 2 > cap){ cap *= 2; buf = realloc(buf, cap); if (!buf) die("out of memory"); }
        buf[n++] = (char)c;
    }
    if (c == EOF && n == 0) return NULL;
    if (n && buf[n - 1] == '\r') n--;
    buf[n] = 0;
    (*lineno)++;
    return buf;
}

/* The attempts form's body: a line an attempt, in the order the run tried
 * them, "<dt> a" where it was accepted and "<dt> r" where it was rejected,
 * each dt an exact hex float; then "<dt> next", the step the run took after
 * its last attempt, which ends the record. # lines and blank lines are
 * skipped. Anything else is refused by name, never run. */
static void read_attempts(FILE *f, const char *path, long steps, long lineno){
    long cap = 1024, n = 0, ok = 0;
    int ended = 0;
    char *l;
    dtlist = malloc(cap * sizeof *dtlist); att_ok = malloc((size_t)cap);
    if (!dtlist || !att_ok) die("out of memory");
    while ((l = att_line(f, &lineno))){
        char *dt, *what, *rest;
        if (l[0] == '#') continue;
        if (!(dt = strtok(l, " \t"))) continue;
        what = strtok(NULL, " \t"); rest = strtok(NULL, " \t");
        if (ended) die("--dt-file %s: line %ld follows the attempts record's next line, which ends it", path, lineno);
        if (!what || rest || !is_hex_text(dt) || (strcmp(what, "a") && strcmp(what, "r") && strcmp(what, "next")))
            die("--dt-file %s: line %ld is not an attempt: a line is '<dt, a hex float> a' for an accepted attempt, "
                "'<dt> r' for a rejected one, and last '<dt> next'", path, lineno);
        if (n == cap){
            cap *= 2;
            dtlist = realloc(dtlist, cap * sizeof *dtlist); att_ok = realloc(att_ok, (size_t)cap);
            if (!dtlist || !att_ok) die("out of memory");
        }
        dtlist[n] = from_text(dt, 1);
        if (!strcmp(what, "next")) ended = 1;
        else{ att_ok[n] = what[0] == 'a'; ok += att_ok[n]; }
        n++;
    }
    if (!ended) die("--dt-file %s: the attempts record has no next line, so it is cut short", path);
    natt = n - 1; ndtlist = n;
    if (ok < steps) die("--dt-file %s has %ld accepted attempts, the run needs %ld", path, ok, steps);
}

/* Whether a line as fgets() returned it is the attempts form's first line:
 * ATT_MAGIC and its line end, or ATT_MAGIC at the end of the file. */
static int is_attempts_line(const char *l){
    size_t m = strlen(ATT_MAGIC);
    return !strncmp(l, ATT_MAGIC, m) && (!l[m] || !strcmp(l + m, "\n") || !strcmp(l + m, "\r\n"));
}

static void read_dt_file(const char *path, long steps){
    FILE *f = fopen(path, "r");
    if (!f){ perror(path); exit(2); }
    /* The first line is read by the same fgets() the accepted-steps loop
     * below reads every line with. If it is the attempts form's, that form
     * is read from the next line; otherwise the loop starts from it. Nothing
     * is read twice and nothing is rewound, so a dt file through a pipe
     * reads exactly as it did before the attempts form existed (V3,
     * 2026-11-12: rewind() fails on a pipe, and the C runtime then drops
     * what it had buffered). */
    char line[256]; long cap = 1024, n = 0;
    int have = fgets(line, sizeof line, f) != NULL;
    if (have && is_attempts_line(line)){ read_attempts(f, path, steps, 1); fclose(f); return; }
    dtlist = malloc(cap * sizeof *dtlist);
    for (; have; have = fgets(line, sizeof line, f) != NULL){
        if (line[0] == '#' || line[0] == '\n') continue;
        char *tok = strtok(line, " \t\r\n"); if (!tok) continue;
        if (n == cap){ cap *= 2; dtlist = realloc(dtlist, cap * sizeof *dtlist); if (!dtlist) die("out of memory"); }
        dtlist[n++] = from_text(tok, 1);
    }
    fclose(f);
    if (n < steps) die("--dt-file %s has %ld steps, the run needs %ld", path, n, steps);
    ndtlist = n;
}

/* The trailer's instrumentation keys. They are printed from this table
 * and nowhere else (ROUND3.md, P0), so a key is one row, and a format
 * string and its arguments cannot drift apart. hw/ reads the keys by
 * pattern, not by list: every timing is a t_ key, plus wall_seconds. */
static double t_wall;
static const struct { const char *key; const double *dbl; const unsigned long long *ull; } trailer_keys[] = {
    { "wall_seconds",  &t_wall,      NULL },
    { "t_program",     &t_program,   NULL },
    { "t_elem",        &t_elem,      NULL },
    { "t_divsqrt",     &t_divsqrt,   NULL },
    { "t_gravity",     &t_gravity,   NULL },
    { "program_calls", NULL,         &ncalls_program },
    { "staged_bytes",  NULL,         &nbytes_staged },
    { "t_g_copy",      &t_g_copy,    NULL },
    { "t_g_accum",     &t_g_accum,   NULL },
    { "t_g_lib",       &t_g_lib,     NULL },
    { "t_g_divsqrt",   &t_g_divsqrt, NULL },
    { "t_reduce",      &t_reduce,    NULL },
    { "nextstep_calls", NULL,        &ncalls_nextstep },
};

/* --door-selftest: each of the door's new routes, and today's route,
 * held against a REFERENCE computed here, outside the wrappers and
 * straight from libcft. A defect the two routes share is then as
 * visible as one between them: a wrapper ignoring its mask, its n or
 * its table passed a route-against-route comparison (V0, 2026-10-31).
 * On the software backend each new route is the same primitive today's
 * route uses, so there this tests the wrappers; on a card publishing a
 * bit it tests the tile's route as well.
 *
 * Every wrapper call is also held to its accounting. It must add one
 * operation to calls=, whichever route carries it. Exactly one of the
 * route's two counters must move, the one meant, so the trailer's
 * `# route` line cannot lie.
 *
 * The data:
 *   - both zeros, one value in sixteen, and exponents from 2^-20 to
 *     2^20;
 *   - built from binary64 bit patterns and widened exactly. At
 *     binary128 and binary256, every mantissa bit binary64 cannot reach
 *     is then made random (zeros stay zeros), so a route that drops a
 *     wide operand's low words fails here;
 *   - a scalar of +0 and one of -0, for every scalar case at a shape of
 *     7.
 * No C arithmetic touches a floating-point value.
 *
 * The shapes. An ensemble has no width cap: CFT_MAX_BODIES bounds the
 * bodies of one system, not the number of systems. So no shape here is
 * "the largest the integrator presents". These are past every width
 * the port has been run at:
 *   - entry 37's 24,576 lanes;
 *   - V0's 49,152 lanes, 524,272 pairs and 101,472-element gather
 *     source (2026-10-31);
 *   - plus the edges of a beat, 1 and 7.
 *
 * Output is one line per case, read by tools/check_door.py with the
 * exit status. A route the device does not publish is reported as not
 * compared, never as a pass. --door-refuse NAME makes one call that
 * both routes must refuse, and dies when it is refused. */
static uint64_t door_lcg = 0x9e3779b97f4a7c15ull;
static uint64_t door_next(void){
    door_lcg = door_lcg * 6364136223846793005ull + 1442695040888963407ull;
    return door_lcg;
}
/* The bits below binary64's reach in this format's mantissa, from the
 * standard: an interchange format of k bits has p = k - 4 log2(k) + 13
 * (754-2019, 3.6), and widening leaves its low p - 53 bits zero. That is
 * 0 at binary64, 60 at binary128 and 184 at binary256. binary128's 60 is
 * seven bytes and a nibble: whole bytes alone left its bits 56-59 never
 * set, which a route could have dropped unseen (V0's F16). The layout is
 * little-endian with the sign in the last byte's top bit, measured on
 * 2026-10-31 by widening 1.0 and -0.0 and reading the bytes. */
static size_t door_low_bits(void){
    size_t k = 8 * ESZ, m = 0;
    while ((k >> m) > 1) m++;
    return k - 4 * m + 13 - 53;
}
/* The same count, MEASURED instead: binary64's last bit, 1 + 2^-52
 * widened, lands at this bit of the format's bytes. The data's checks
 * use this, so that door_low_bits() cannot vouch for itself. */
static size_t door_ulp_bit(void){
    static size_t bit = (size_t)-1;
    if (bit == (size_t)-1){
        uint64_t one_ulp = 0x3ff0000000000001ull;
        unsigned char w[32];
        uint32_t fl = 0;
        if (F == CFT_FP64) memcpy(w, &one_ulp, ESZ);
        else if (cft_convert(dev, CFT_FP64, F, CFT_RNE, &one_ulp, w, 1, &fl) != CFT_OK) die("door: widening failed");
        for (bit = 0; bit < 8 * ESZ && !(w[bit / 8] >> (bit % 8) & 1u); bit++) ;
    }
    return bit;
}
/* The data's own checks, which tools/check_door.py asserts:
 *   - At binary128 and binary256 every nonzero value carries bits below
 *     binary64's reach, and at binary64 none can. This is measured by a
 *     round trip through binary64 in libcft. V0's F4, door_low_bytes()
 *     returning 0, passed the gate before this check.
 *   - Every bit position below binary64's reach is set in some value.
 *     The positions are measured by door_ulp_bit(). V0's F15, an
 *     under-counted width, satisfied the first check alone.
 *   - Zeros of both signs occur. V0's F18, a generator making none,
 *     passed every other check. */
static unsigned long long door_values, door_values_beyond, door_zeros_pos, door_zeros_neg;
static unsigned char door_seen[32];
static void door_fill(V dst, size_t n){
    uint64_t *bits = malloc((n ? n : 1) * sizeof *bits);
    size_t low = door_low_bits();
    if (!bits) die("out of memory");
    for (size_t i = 0; i < n; i++){
        uint64_t r = door_next();
        bits[i] = r & (1ull << 63);                                 /* the sign */
        if ((r >> 56 & 15u) != 0)                                    /* else a zero of that sign */
            bits[i] |= (1003ull + (r >> 40) % 41) << 52 | (r & 0xfffffffffffffull);
    }
    if (F == CFT_FP64) memcpy(dst, bits, n * ESZ);
    else{
        uint32_t fl = 0;
        if (cft_convert(dev, CFT_FP64, F, CFT_RNE, bits, dst, n, &fl) != CFT_OK) die("door: widening failed");
        for (size_t i = 0; i < n; i++)
            if (bits[i] << 1){                                       /* not a zero */
                for (size_t j = 0; j < low / 8; j++) dst[i * ESZ + j] = (unsigned char)(door_next() >> 56);
                if (low % 8)                                         /* and the partial byte's low bits */
                    dst[i * ESZ + low / 8] |= (unsigned char)((door_next() >> 56) & ((1u << (low % 8)) - 1u));
            }
    }
    {   /* narrowed to binary64 and widened back: a value that comes back
         * different had bits binary64 cannot hold */
        unsigned char *back = malloc((n ? n : 1) * ESZ);
        uint32_t fl = 0;
        if (!back) die("out of memory");
        if (F == CFT_FP64) memcpy(back, dst, n * ESZ);     /* binary64 holds itself */
        else if (cft_convert(dev, F, CFT_FP64, CFT_RNE, dst, bits, n, &fl) != CFT_OK ||
                 cft_convert(dev, CFT_FP64, F, CFT_RNE, bits, back, n, &fl) != CFT_OK) die("door: the round trip failed");
        for (size_t i = 0; i < n; i++){
            int zero = 1;
            size_t ub = door_ulp_bit();
            for (size_t j = 0; j + 1 < ESZ && zero; j++) zero = dst[i * ESZ + j] == 0;
            if (zero && (dst[i * ESZ + ESZ - 1] & 0x7f) == 0){             /* +0 or -0 */
                if (dst[i * ESZ + ESZ - 1] & 0x80) door_zeros_neg++; else door_zeros_pos++;
                continue;
            }
            door_values++;
            door_values_beyond += memcmp(back + i * ESZ, dst + i * ESZ, ESZ) != 0;
            for (size_t j = 0; j < ub / 8; j++) door_seen[j] |= dst[i * ESZ + j];     /* the positions it sets */
            if (ub % 8) door_seen[ub / 8] |= (unsigned char)(dst[i * ESZ + ub / 8] & ((1u << (ub % 8)) - 1u));
        }
        free(back);
    }
    free(bits);
}
static void door_zero(V dst, int negative){
    memset(dst, 0, ESZ);
    if (negative) dst[ESZ - 1] = 0x80;
}
static uint32_t *door_table(size_t n, size_t src){
    uint32_t *t = malloc((n ? n : 1) * sizeof *t);
    if (!t) die("out of memory");
    for (size_t i = 0; i < n; i++){
        uint64_t r = door_next();
        t[i] = (r >> 60) == 0 ? CFT_IDX_NONE : (uint32_t)((r >> 20) % src);
    }
    return t;
}

static int door_same, door_differ, door_skipped, door_counts_bad, door_controls, door_controls_ok;
/* One case: the new route's output and today's against the reference,
 * bits and flags. */
static void door_case(const char *label, const V ref, uint32_t fr, const V d1, uint32_t f1,
                      const V d0, uint32_t f0, size_t n){
    size_t k1 = 0, k0 = 0;
    for (size_t i = 0; i < n; i++){
        k1 += memcmp(E(d1, i), E(ref, i), ESZ) != 0;
        k0 += memcmp(E(d0, i), E(ref, i), ESZ) != 0;
    }
    if (!k1 && !k0 && f1 == fr && f0 == fr){
        door_same++;
        printf("ok   %s: both routes equal the reference, flags 0x%02x\n", label, (unsigned)fr);
    }else{
        door_differ++;
        printf("DIFF %s: the new route differs from the reference in %zu of %zu (flags 0x%02x against 0x%02x), "
               "today's route in %zu (flags 0x%02x)\n", label, k1, n, (unsigned)f1, (unsigned)fr, k0, (unsigned)f0);
    }
}
static void door_control(const char *label, const V x, const V y, size_t n){
    size_t k = 0;
    for (size_t i = 0; i < n; i++) k += memcmp(E(x, i), E(y, i), ESZ) != 0;
    door_controls++;
    if (k){ door_controls_ok++; printf("control ok   %s: %zu of %zu differ, as they must\n", label, k, n); }
    else printf("CONTROL FAILED %s: identical, so this comparison cannot see a difference\n", label);
}

/* One wrapper call's accounting, around the call. */
static unsigned long long door_c0, door_r0, door_f0;
static void door_before(int r){ door_c0 = ncalls; door_r0 = route_calls[r]; door_f0 = route_fallbacks[r]; }
static void door_after(int r, int on, const char *label){
    unsigned long long dc = ncalls - door_c0, dr = route_calls[r] - door_r0, df = route_fallbacks[r] - door_f0;
    if (dc != 1 || dr != (unsigned long long)(on != 0) || df != (unsigned long long)(on == 0)){
        door_counts_bad++;
        printf("COUNT %s by %s: calls= moved %llu, the route's calls %llu and its fallbacks %llu "
               "(wanted 1, %d and %d)\n", label, on ? "the new route" : "today's route", dc, dr, df, on != 0, on == 0);
    }
}
static uint32_t door_k(int on, cft_op op, V d, const V a, const V b, const V c, size_t n, uint32_t m,
                       const char *label){
    route_on[ROUTE_SCALAR] = on; flags_union = 0; door_before(ROUTE_SCALAR);
    vrun_k(op, d, a, b, c, n, m, "door scalar");
    door_after(ROUTE_SCALAR, on, label);
    return flags_union;
}
static uint32_t door_ix(int on, cft_op op, V d, const V in[3], uint32_t *const t[3], const size_t src[3],
                        size_t n, const char *label){
    route_on[ROUTE_INDEXED] = on; flags_union = 0; door_before(ROUTE_INDEXED);
    vrun_ix(op, d, in[0], t[0], src[0], in[1], t[1], src[1], in[2], t[2], src[2], n, "door indexed");
    door_after(ROUTE_INDEXED, on, label);
    return flags_union;
}
static uint32_t door_rs(int on, cft_op op, V d, const V a, const V b, size_t n, size_t seg, const char *label){
    route_on[ROUTE_REDUCE_SEG] = on; flags_union = 0; door_before(ROUTE_REDUCE_SEG);
    vreduce_seg(op, d, a, b, n, seg, "door reduce_seg");
    door_after(ROUTE_REDUCE_SEG, on, label);
    return flags_union;
}

/* ---- the indexed program-run wrapper's cases (ROUND3.md, P1) ---- */
/* A program-run case's reference: every tabled input gathered HERE,
 * outside vprog_ix(), CFT_IDX_NONE as +0, and one dense run straight from
 * libcft. Its outputs land in dep and sout. */
static uint32_t door_px_ref(const struct prog_io *io, V dep, V sout){
    cft_program_info pi;
    cft_run_args ra;
    uint32_t fl = 0, bus = 0;
    V v[4];
    memset(&pi, 0, sizeof pi);
    pi.struct_size = sizeof pi;
    if (cft_program_get_info(io->prog, &pi) != CFT_OK) die("door: cft_program_get_info failed: %s", cft_last_error());
    const size_t ent[4] = { io->n, io->n, io->n, io->n * pi.n_scratch_in };
    for (int k = 0; k < 4; k++){
        v[k] = io->in[k];
        if (!io->ix[k]) continue;
        v[k] = valloc(ent[k]);
        for (size_t e = 0; e < ent[k]; e++)
            if (io->ix[k][e] != CFT_IDX_NONE) memcpy(E(v[k], e), E(io->in[k], io->ix[k][e]), ESZ);
    }
    memset(&ra, 0, sizeof ra);
    ra.struct_size = sizeof ra;
    ra.a = v[0]; ra.b = v[1]; ra.c = v[2]; ra.n = io->n;
    ra.scratch_in = pi.n_scratch_in ? v[3] : NULL; ra.scratch_in_bytes = ent[3] * ESZ;
    ra.scratch_out = pi.n_scratch_out ? sout : NULL; ra.scratch_out_bytes = io->n * pi.n_scratch_out * ESZ;
    ra.deposits = dep; ra.flags_out = &fl; ra.bus_out = &bus;
    if (cft_program_run_ex(io->prog, &ra) != CFT_OK) die("door: the reference program run failed: %s", cft_last_error());
    for (int k = 0; k < 4; k++) if (io->ix[k]) free(v[k]);
    return fl;
}
/* One wrapper call on one route, held to its accounting by door_after(). */
static uint32_t door_px(int on, int r, const struct prog_io *io, const char *label){
    route_on[r] = on; flags_union = 0; door_before(r);
    vprog_ix(r, io, "door program");
    door_after(r, on, label);
    return flags_union;
}
/* A copy of io whose outputs are dep and sout. */
static struct prog_io door_px_to(const struct prog_io *io, V dep, V sout){
    struct prog_io o = { io->prog, io->n, { io->in[0], io->in[1], io->in[2], io->in[3] },
                         { io->ix[0], io->ix[1], io->ix[2], io->ix[3] },
                         { io->src[0], io->src[1], io->src[2], io->src[3] }, sout, dep };
    return o;
}
/* One case: the wrapper on both routes against the reference, the
 * deposits and the scratch-out block compared as one buffer. */
static void door_px_case(int r, const struct prog_io *io, size_t ndep, size_t nsout, const char *label){
    const size_t n = io->n, tot = n * (ndep + nsout);
    V ref = valloc(tot), d1 = valloc(tot), d0 = valloc(tot);
    uint32_t fr, f1, f0;
    struct prog_io o;
    fr = door_px_ref(io, ref, E(ref, n * ndep));
    o = door_px_to(io, d1, E(d1, n * ndep)); f1 = door_px(1, r, &o, label);
    o = door_px_to(io, d0, E(d0, n * ndep)); f0 = door_px(0, r, &o, label);
    door_case(label, ref, fr, d1, f1, d0, f0, tot);
    free(ref); free(d1); free(d0);
}

/* ---- gravity, every route against the elementwise reference ---- */
/* Gravity's data: n values of ONE binade, [1, 2), at dst, dst + stride,
 * and so on. Signed unless `positive`; a zero of either sign one time in
 * `zero_one_in` (0: never); with `distinct`, element i carries i in its
 * LOW twenty mantissa bits, so that no two are equal while the high bits
 * still spread them over the binade. At binary128 and binary256 every bit
 * below binary64's reach is then filled, as door_fill() fills it.
 *
 * One binade, and not door_fill()'s 2^-20 to 2^20, because a sum's order
 * shows in its rounding only when its addends are of one size. Over forty
 * binades one addend of each sum dominates. Measured 2026-11-02, by the
 * order12 sabotage (a fold table with body 0's second and third addends
 * swapped): every gravity case passed it on door_fill()'s data, and again
 * with i in the TOP mantissa bits - which put every x of one sign within
 * 2^-20 N of the others, so that dx, and every x addend, was tiny. */
static void door_binade(V dst, size_t n, size_t stride, int positive, unsigned zero_one_in, int distinct){
    uint64_t *bits = malloc((n ? n : 1) * sizeof *bits);
    V w = valloc(n ? n : 1);
    size_t low = door_low_bits();
    if (!bits) die("out of memory");
    for (size_t i = 0; i < n; i++){
        uint64_t r = door_next();
        uint64_t sign = positive ? 0 : (r & 1ull << 63);
        if (zero_one_in && (r >> 56) % zero_one_in == 0){ bits[i] = sign; continue; }
        bits[i] = sign | 1023ull << 52 |
                  (distinct ? (r & 0xffffffffull) << 20 | (uint64_t)(i & 0xfffffu) : (r & 0xfffffffffffffull));
    }
    if (F == CFT_FP64) memcpy(w, bits, n * ESZ);
    else{
        uint32_t fl = 0;
        if (cft_convert(dev, CFT_FP64, F, CFT_RNE, bits, w, n, &fl) != CFT_OK) die("door: widening failed");
        for (size_t i = 0; i < n; i++){
            if (!(bits[i] << 1)) continue;                       /* a zero stays a zero */
            for (size_t j = 0; j < low / 8; j++) w[i * ESZ + j] = (unsigned char)(door_next() >> 56);
            if (low % 8) w[i * ESZ + low / 8] |= (unsigned char)((door_next() >> 56) & ((1u << (low % 8)) - 1u));
        }
    }
    for (size_t i = 0; i < n; i++) memcpy(E(dst, i * stride), E(w, i), ESZ);
    free(bits); free(w);
}
/* Whether an element is -0: the sign and nothing else. */
static int door_is_negzero(const unsigned char *v){
    for (size_t j = 0; j + 1 < ESZ; j++) if (v[j]) return 0;
    return v[ESZ - 1] == 0x80;
}
static int door_is_zero(const unsigned char *v){
    for (size_t j = 0; j + 1 < ESZ; j++) if (v[j]) return 0;
    return (v[ESZ - 1] & 0x7f) == 0;
}
/* One force evaluation through gravity(), on one combination of the two
 * switches, held to its accounting: calls= moves by the five pair calls
 * and one a fold run, program_calls= by the three pair programs and the
 * fold runs, and each switch's counter by the runs it carried. */
static uint32_t door_gravity_once(int fold_on, int gather_on, V out, const char *label){
    const unsigned long long c0 = ncalls, p0 = ncalls_program,
        ic = route_calls[ROUTE_INDEXED], ifb = route_fallbacks[ROUTE_INDEXED],
        gc = route_calls[ROUTE_PAIR_GATHER], gfb = route_fallbacks[ROUTE_PAIR_GATHER];
    const unsigned long long pr_ = P ? 1 : 0, fr_ = fold_runs;
    route_on[ROUTE_INDEXED] = fold_on; route_on[ROUTE_PAIR_GATHER] = gather_on;
    flags_union = 0;
    gravity();
    memcpy(out, a, N3 * ESZ);
    if (ncalls - c0 != 5 * pr_ + fr_ || ncalls_program - p0 != 3 * pr_ + fr_ ||
        route_calls[ROUTE_INDEXED] - ic != (fold_on ? fr_ : 0) || route_fallbacks[ROUTE_INDEXED] - ifb != (fold_on ? 0 : fr_) ||
        route_calls[ROUTE_PAIR_GATHER] - gc != (gather_on ? pr_ : 0) || route_fallbacks[ROUTE_PAIR_GATHER] - gfb != (gather_on ? 0 : pr_)){
        door_counts_bad++;
        printf("COUNT %s, indexed %s and pair_gather %s: calls= moved %llu, program_calls= %llu, indexed %llu/%llu, "
               "pair_gather %llu/%llu (wanted %llu, %llu, %llu/%llu, %llu/%llu)\n", label, fold_on ? "on" : "off",
               gather_on ? "on" : "off", ncalls - c0, ncalls_program - p0, route_calls[ROUTE_INDEXED] - ic,
               route_fallbacks[ROUTE_INDEXED] - ifb, route_calls[ROUTE_PAIR_GATHER] - gc,
               route_fallbacks[ROUTE_PAIR_GATHER] - gfb, 5 * pr_ + fr_, 3 * pr_ + fr_, fold_on ? fr_ : 0,
               fold_on ? 0 : fr_, gather_on ? pr_ : 0, gather_on ? 0 : pr_);
    }
    return flags_union;
}
/* One configuration: E systems of N bodies, its N_active, testparticle
 * type and ignore_terms, and softening or none. The four combinations of
 * the two switches are two cases, each against the reference: both on
 * against both off, then each on alone. Beside them, the physics this
 * evaluation had to have, ASSERTED (CLAUDE.md, "Bit-identity is not
 * validity"):
 *   - the accelerations are all zero exactly when no row has an addend;
 *   - none is -0, since the sum starts at +0 and cannot become -0;
 *   - the fold took one run per widest width a row needed, which past a
 *     width is more than one, so the runs' chaining is what was tested.
 *
 * The data is of one binade (door_binade(), which says why). The masses
 * are nonzero but for every eighth body from the eighth on, which is
 * massless with alternating signs: so -0 addends occur, as test particles
 * make them, and are rare enough that most of a row's order still shows.
 *
 * `negzero_row` builds the configuration the brief's first trap needs, and
 * checks that it got it: body 0 massive, and every other body massless
 * with the sign that makes each of body 0's x addends -0. REBOUND's
 * `ax = 0; ax += -0 ...` is +0. A fold that started from its first addend
 * would give -0, and only a configuration like this can show it - and only
 * if body 0's row FILLS its run. Past a row's end the run adds +0, and
 * -0 + +0 is +0, so padding repairs exactly this defect (measured: the
 * zero_first sabotage passed this case at N = 6, a row of 5 in a run of 8).
 * So the case also asserts that the row has no padding. */
static void door_gravity_case(const char *what, size_t nb, size_t ns, size_t n_active, int tp, int ign,
                              int soft, int negzero_row, int all_four){
    char act[32], label[240], l2[300];
    if (n_active == (size_t)-1) snprintf(act, sizeof act, "all");
    else snprintf(act, sizeof act, "%zu", n_active);
    snprintf(label, sizeof label, "gravity %s: N=%zu E=%zu N_active=%s tp=%d ignore=%d softening=%s",
             what, nb, ns, act, tp, ign, soft ? "on" : "+0");
    if (!route_have[ROUTE_INDEXED] || !route_have[ROUTE_PAIR_GATHER]){
        door_skipped += all_four ? 2 : 1;
        printf("skip %s, both on against both off: the routes are %s and %s\n", label, route_by[ROUTE_INDEXED], route_by[ROUTE_PAIR_GATHER]);
        if (all_four)
            printf("skip %s, each on alone: the routes are %s and %s\n", label, route_by[ROUTE_INDEXED], route_by[ROUTE_PAIR_GATHER]);
        return;
    }
    E = ns; N = nb; NB = E * N; N3 = 3 * NB; L = 3 * N; PS = N * (N - 1) / 2; P = E * PS;
    NMAX = N3 > P ? N3 : P; if (NMAX < 8) NMAX = 8;
    mass = valloc(NB); x = valloc(N3); a = valloc(N3); G = valloc(NMAX); SOFT2 = valloc(NMAX);
    door_binade(x, NB, 3, 0, 0, 1);                    /* x: distinct, so no pair is at distance zero */
    door_binade(E(x, 1), NB, 3, 0, 16, 0);             /* y and z: zeros of both signs among them */
    door_binade(E(x, 2), NB, 3, 0, 16, 0);
    door_binade(mass, NB, 1, 1, 0, 0);
    for (size_t i = 0; i < NB; i++)
        if (i % N >= 7 && i % 8 == 7) door_zero(E(mass, i), (int)(i / 8 % 2));
    if (negzero_row)
        for (size_t i = 1; i < N; i++)        /* x_i > x_0: dx > 0, so m_i = -0; else m_i = +0 */
            door_zero(E(mass, i), s_lt(E(x, 0), E(x, 3 * i)));
    {   V g = valloc(1); door_binade(g, 1, 1, 1, 0, 0); vbcast(G, g, NMAX); free(g); }
    if (soft){ V s = valloc(1); door_binade(s, 1, 1, 1, 0, 0); vbcast(SOFT2, s, NMAX); free(s); }
    eng_active = n_active; eng_tptype = tp; eng_ignore = ign;
    alloc_pairs();
    {
        static const int combo[4][2] = { { 1, 1 }, { 0, 0 }, { 1, 0 }, { 0, 1 } };
        const size_t wmax = fold_w[n_fold_w - 1], want_runs = (scat_max + wmax - 1) / wmax;
        V ref = valloc(N3), d[4];
        uint32_t fr, f[4];
        size_t nonzero = 0, negzero = 0, pool_negzero = 0, row0_negzero = 0;
        const int ncombo = all_four ? 4 : 2;
        flags_union = 0;
        gravity_reference();
        fr = flags_union;
        memcpy(ref, a, N3 * ESZ);
        for (int c = 0; c < ncombo; c++){ d[c] = valloc(N3); f[c] = door_gravity_once(combo[c][0], combo[c][1], d[c], label); }
        for (size_t i = 0; i < N3; i++){ nonzero += !door_is_zero(E(ref, i)); negzero += door_is_negzero(E(ref, i)); }
        for (size_t i = 0; i < 6 * P; i++) pool_negzero += door_is_negzero(E(ppool, i));
        for (size_t e = 0; e < scat_n[0]; e++){            /* body 0's x addends, as its row names them */
            const size_t enc = scat[e];
            row0_negzero += door_is_negzero(E(ppool, 6 * (enc >> 1) + 3 * (enc & 1)));
        }
        snprintf(l2, sizeof l2, "%s, both on against both off", label);
        door_case(l2, ref, fr, d[0], f[0], d[1], f[1], N3);
        if (all_four){
            snprintf(l2, sizeof l2, "%s, each on alone", label);
            door_case(l2, ref, fr, d[2], f[2], d[3], f[3], N3);
        }
        printf("door %s: %zu pairs, rows of at most %zu, %zu fold runs of at most %zu; %zu of %zu accelerations "
               "nonzero, %zu are -0; %zu of the pool's %zu addends are -0, %zu of body 0's %zu x addends\n", label, P,
               scat_max, fold_runs, wmax, nonzero, N3, negzero, pool_negzero, 6 * P, row0_negzero, scat_n[0]);
        if ((nonzero == 0) != (scat_max == 0) || negzero || fold_runs != want_runs ||
            (negzero_row && (row0_negzero != scat_n[0] || scat_n[0] < 2 || !door_is_zero(E(ref, 0)) ||
                             fold_runs != 1 || fold_width[0] != scat_n[0]))){
            door_differ++;
            printf("DIFF %s: not the physics this configuration must have - %zu nonzero accelerations with rows of at "
                   "most %zu, %zu of them -0, %zu fold runs where %zu were wanted%s\n", label, nonzero, scat_max, negzero,
                   fold_runs, want_runs, negzero_row ? ", or body 0's x row is not every addend -0, in one run it fills" : "");
        }
        free(ref); for (int c = 0; c < ncombo; c++) free(d[c]);
    }
    eng_active = (size_t)-1; eng_tptype = 0; eng_ignore = IGN_NONE;
}

static int door_selftest(const char *artifact){
    const size_t nel[] = { 1, 7, 3 * (size_t)CFT_MAX_BODIES, 24576, 24577, 49153 };
    const size_t npair[] = { 1, 7, (size_t)CFT_MAX_BODIES * (CFT_MAX_BODIES - 1) / 2, 524272, 524273 };
    const size_t SRC = 131072;     /* the gather's source, past V0's 101,472 */
    const size_t nmax = 524273;    /* the largest shape below */
    static const struct { cft_op op; const char *name; uint32_t reads; } sops[] = {
        { CFT_MUL, "mul", 3 }, { CFT_ADD, "add", 5 }, { CFT_SUB, "sub", 5 }, { CFT_FMA, "fma", 7 },
    };
    V a = valloc(nmax), b = valloc(nmax), c = valloc(nmax), d0 = valloc(nmax), d1 = valloc(nmax), ref = valloc(nmax);
    V rb[3] = { valloc(nmax), valloc(nmax), valloc(nmax) };
    uint32_t f0, f1, fr;
    char label[200];
    printf("door: %s on %s\n", cft_format_name(F), artifact ? artifact : "the software backend");
    for (int r = 0; r < N_ROUTES; r++)
        printf("door route %s=%s by=%s env=%s bit=%.*s\n", route_def[r].name, route_on[r] ? "on" : "off",
               route_by[r], route_def[r].env, (int)strcspn(route_def[r].bit_name, " "), route_def[r].bit_name);
    /* What this binary carries of gravity's programs at this format, as
     * libcft names a loaded image (cft_program_digest, no bank), so that
     * tools/check_gravity.py can hold it to programs/out/. A binary built
     * before `make programs` regenerated them is then caught by name. */
    for (size_t i = 0; i < gravity_images_n; i++){
        uint8_t h[32];
        if (strcmp(gravity_images[i].format, cft_format_name(F))) continue;
        cft_program *p = gravity_image(gravity_images[i].stem);
        if (cft_program_digest(p, NULL, 0, h) != CFT_OK) die("door: cft_program_digest failed: %s", cft_last_error());
        printf("door image %s-%s bytes=%zu sha256=", gravity_images[i].stem, gravity_images[i].format, gravity_images[i].length);
        for (int k = 0; k < 32; k++) printf("%02x", h[k]);
        printf("\n");
        cft_program_free(p);
    }

    /* The scalar family. Every way an operand of mul, add, sub or fma
     * can be the one-element one, with at least one operand left a
     * vector, at every shape. At 7, also with that scalar +0 and -0. */
    for (size_t o = 0; o < sizeof sops / sizeof sops[0]; o++)
        for (uint32_t m = 1; m < 8; m++){
            if ((m & ~sops[o].reads) || m == sops[o].reads) continue;
            for (size_t s = 0; s < sizeof nel / sizeof nel[0]; s++)
                for (int z = 0; z < (nel[s] == 7 ? 3 : 1); z++){
                    size_t n = nel[s];
                    V in[3] = { (sops[o].reads & 1) ? a : NULL, (sops[o].reads & 2) ? b : NULL, (sops[o].reads & 4) ? c : NULL };
                    snprintf(label, sizeof label, "scalar %s mask=%u n=%zu%s", sops[o].name, (unsigned)m, n,
                             z == 1 ? " scalar=+0" : z == 2 ? " scalar=-0" : "");
                    if (!route_have[ROUTE_SCALAR]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_SCALAR]); continue; }
                    door_fill(a, n); door_fill(b, n); door_fill(c, n);
                    for (int k = 0; k < 3; k++)
                        if (z && in[k] && (m >> k & 1u)) door_zero(in[k], z == 2);
                    {   /* the reference: each scalar broadcast here, then one cft_run */
                        V use[3];
                        for (int k = 0; k < 3; k++){
                            use[k] = in[k];
                            if (in[k] && (m >> k & 1u)){ use[k] = rb[k]; for (size_t i = 0; i < n; i++) memcpy(E(rb[k], i), in[k], ESZ); }
                        }
                        fr = 0;
                        if (cft_run(dev, sops[o].op, F, CFT_RNE, use[0], use[1], use[2], ref, n, &fr, NULL) != CFT_OK)
                            die("door: the reference run failed: %s", cft_last_error());
                    }
                    f1 = door_k(1, sops[o].op, d1, in[0], in[1], in[2], n, m, label);
                    f0 = door_k(0, sops[o].op, d0, in[0], in[1], in[2], n, m, label);
                    door_case(label, ref, fr, d1, f1, d0, f0, n);
                }
        }
    {
        /* The result aliasing the scalar operand. A scalar is read once,
         * before any element is written, on both routes. Like every case,
         * each is reported as not compared where the route is absent,
         * rather than left out of the count. */
        size_t n = 4096;
        static const struct { cft_op op; const char *name; uint32_t m; } al[] = { { CFT_MUL, "mul", 2 }, { CFT_FMA, "fma", 4 } };
        for (size_t q = 0; q < sizeof al / sizeof al[0]; q++){
            V in[3] = { a, b, al[q].op == CFT_FMA ? c : NULL };
            int sk = al[q].m == 2 ? 1 : 2;      /* which operand is the scalar */
            snprintf(label, sizeof label, "scalar %s mask=%u n=%zu, the result aliasing the scalar", al[q].name, (unsigned)al[q].m, n);
            if (!route_have[ROUTE_SCALAR]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_SCALAR]); continue; }
            door_fill(a, n); door_fill(b, n); door_fill(c, n);
            for (size_t i = 0; i < n; i++) memcpy(E(rb[sk], i), in[sk], ESZ);
            fr = 0;
            if (cft_run(dev, al[q].op, F, CFT_RNE, a, sk == 1 ? rb[1] : b, sk == 2 ? rb[2] : in[2], ref, n, &fr, NULL) != CFT_OK)
                die("door: the reference run failed: %s", cft_last_error());
            memcpy(d1, in[sk], n * ESZ);
            f1 = door_k(1, al[q].op, d1, a, sk == 1 ? d1 : b, sk == 2 ? d1 : in[2], n, al[q].m, label);
            memcpy(d0, in[sk], n * ESZ);
            f0 = door_k(0, al[q].op, d0, a, sk == 1 ? d0 : b, sk == 2 ? d0 : in[2], n, al[q].m, label);
            door_case(label, ref, fr, d1, f1, d0, f0, n);
        }
        /* The control: the same run with its scalar taken from element 1. */
        if (route_have[ROUTE_SCALAR]){
            n = nel[3];
            door_fill(a, n); door_fill(b, n);
            door_k(1, CFT_MUL, d0, a, b, NULL, n, 2, "scalar control");
            door_k(1, CFT_MUL, d1, a, b + ESZ, NULL, n, 2, "scalar control");
            door_control("scalar mul, the scalar from element 1 rather than 0", d0, d1, n);
        }
    }

    /* The gather. The pair shape dx = x[j] - x[i], a product with one
     * operand gathered, and an fma with all three, at every pair count. */
    {
        static const struct { cft_op op; const char *name; uint32_t gathered, reads; } gops[] = {
            { CFT_SUB, "sub", 5, 5 }, { CFT_MUL, "mul", 1, 3 }, { CFT_FMA, "fma", 7, 7 },
        };
        for (size_t o = 0; o < sizeof gops / sizeof gops[0]; o++)
            for (size_t s = 0; s < sizeof npair / sizeof npair[0]; s++){
                size_t n = npair[s];
                uint32_t *t[3] = { NULL, NULL, NULL };
                const V pool[3] = { a, b, c };
                V in[3], use[3];
                size_t src[3];
                snprintf(label, sizeof label, "indexed %s gathered=%u n=%zu src=%zu", gops[o].name, (unsigned)gops[o].gathered, n, SRC);
                if (!route_have[ROUTE_INDEXED]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_INDEXED]); continue; }
                for (int k = 0; k < 3; k++){
                    in[k] = (gops[o].reads >> k & 1u) ? pool[k] : NULL;
                    src[k] = (gops[o].gathered >> k & 1u) ? SRC : 0;
                    if (in[k]) door_fill(in[k], src[k] ? SRC : n);
                    if (src[k]) t[k] = door_table(n, SRC);
                    /* the reference: gathered here, CFT_IDX_NONE as +0 */
                    use[k] = in[k];
                    if (t[k]){
                        use[k] = rb[k];
                        for (size_t i = 0; i < n; i++){
                            if (t[k][i] == CFT_IDX_NONE) memset(E(rb[k], i), 0, ESZ);
                            else memcpy(E(rb[k], i), E(in[k], t[k][i]), ESZ);
                        }
                    }
                }
                fr = 0;
                if (cft_run(dev, gops[o].op, F, CFT_RNE, use[0], use[1], use[2], ref, n, &fr, NULL) != CFT_OK)
                    die("door: the reference run failed: %s", cft_last_error());
                f1 = door_ix(1, gops[o].op, d1, in, t, src, n, label);
                f0 = door_ix(0, gops[o].op, d0, in, t, src, n, label);
                door_case(label, ref, fr, d1, f1, d0, f0, n);
                if (o == 0 && s == 2){
                    /* The control: every index of a moved on by one partner.
                     * Moving one index could land a +0 on a -0, which a
                     * subtraction need not see. Moving them all cannot. */
                    for (size_t i = 0; i < n; i++)
                        if (t[0][i] != CFT_IDX_NONE) t[0][i] = (uint32_t)((t[0][i] + 1u) % SRC);
                    door_ix(1, gops[o].op, d0, in, t, src, n, "indexed control");
                    door_control("indexed sub, every index of a moved on by one partner", d0, d1, n);
                }
                for (int k = 0; k < 3; k++) free(t[k]);
            }
    }

    /* The segmented reduction: the per-system maximum's shape, a sum, and
     * a dot product. The dot product is a two-operand reduction, so each
     * segment of b is read too; V0's F11, the fallback ignoring b's
     * segment, passed the gate before it. The shapes:
     *   - segments of one;
     *   - six-lane systems (Kepler), past V0's widest ensemble;
     *   - V0's 1,057 systems of 32 bodies, and one more;
     *   - systems at the body cap. */
    {
        static const struct { cft_op op; const char *name; int two; } rops[] = {
            { CFT_MAXALL, "maxall", 0 }, { CFT_SUM, "sum", 0 }, { CFT_DOT, "dot", 1 },
        };
        static const struct { size_t seg, nseg; } shapes[] = {
            { 1, 7 }, { 6, 1 }, { 6, 8193 }, { 96, 1058 }, { 3 * (size_t)CFT_MAX_BODIES, 1 }, { 3 * (size_t)CFT_MAX_BODIES, 17 },
        };
        for (size_t o = 0; o < sizeof rops / sizeof rops[0]; o++)
            for (size_t s = 0; s < sizeof shapes / sizeof shapes[0]; s++){
                size_t n = shapes[s].seg * shapes[s].nseg;
                const V B = rops[o].two ? b : NULL;
                snprintf(label, sizeof label, "reduce_seg %s seg=%zu n=%zu", rops[o].name, shapes[s].seg, n);
                if (!route_have[ROUTE_REDUCE_SEG]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_REDUCE_SEG]); continue; }
                door_fill(a, n);
                if (B) door_fill(b, n);
                fr = 0;
                for (size_t q = 0; q < shapes[s].nseg; q++){   /* the reference: one cft_reduce a segment */
                    uint32_t fq = 0;
                    if (cft_reduce(dev, rops[o].op, F, CFT_RNE, E(a, q * shapes[s].seg), B ? E(b, q * shapes[s].seg) : NULL,
                                   E(ref, q), shapes[s].seg, &fq, NULL) != CFT_OK)
                        die("door: the reference reduction failed: %s", cft_last_error());
                    fr |= fq;
                }
                f1 = door_rs(1, rops[o].op, d1, a, B, n, shapes[s].seg, label);
                f0 = door_rs(0, rops[o].op, d0, a, B, n, shapes[s].seg, label);
                door_case(label, ref, fr, d1, f1, d0, f0, shapes[s].nseg);
                if (o == 0 && s == 2){
                    /* The control: the first system's first element raised
                     * to 2^30, past every other. */
                    uint64_t big = (1023ull + 30) << 52;
                    if (F == CFT_FP64) memcpy(a, &big, ESZ);
                    else{ uint32_t fl = 0; cft_convert(dev, CFT_FP64, F, CFT_RNE, &big, a, 1, &fl); }
                    door_rs(1, rops[o].op, d0, a, NULL, n, shapes[s].seg, "reduce_seg control");
                    door_control("reduce_seg maxall, one element raised past every other", d0, d1, shapes[s].nseg);
                }
            }
    }

    /* The indexed program-run wrapper (ROUND3.md, P1), on gravity's own
     * programs, each route against a reference gathered here:
     *   - the fold: the running sum as a dense stream, its addends
     *     through a table into a pool, at widths from 1 to the widest
     *     compiled in, past the 1,024-body run's 3,072 lanes;
     *   - the pair program: six coordinates a lane through a table, at 1,
     *     7 and 4,096 lanes, its deposits and its scratch-out block both
     *     compared (the 1,024-body triangle runs through gravity() below);
     *   - the force program with a table on all four inputs, and the cube
     *     program with one on its stream, which gravity never puts there:
     *     the wrapper takes them, so they are held too.
     * Each family's label starts with the route that carries it, so a
     * route the device does not publish reports its cases not compared. */
    {
        const size_t PXSRC = 131072;
        static const struct { size_t n, w; } fshapes[] = { { 1, 1 }, { 7, 2 }, { 3 * (size_t)CFT_MAX_BODIES, 0 }, { 24577, 16 } };
        V pool = valloc(PXSRC), sa = valloc(PXSRC), sb = valloc(PXSRC), sc = valloc(PXSRC);
        find_fold_widths();
        for (size_t s = 0; s < sizeof fshapes / sizeof fshapes[0]; s++){
            const size_t n = fshapes[s].n, w = fshapes[s].w ? fshapes[s].w : fold_w[n_fold_w - 1];
            char stem[48];
            int have = 0;
            for (int i = 0; i < n_fold_w; i++) have |= fold_w[i] == w;
            snprintf(label, sizeof label, "indexed program fold width=%zu n=%zu src=%zu", w, n, PXSRC);
            if (!route_have[ROUTE_INDEXED]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_INDEXED]); continue; }
            if (!have){ door_skipped++; printf("skip %s: no fold of that width fits this device\n", label); continue; }
            snprintf(stem, sizeof stem, "gravity-fold%zu", w);
            uint32_t *t = door_table(n * w, PXSRC);
            door_fill(sa, n); door_fill(pool, PXSRC);
            {
                const struct prog_io io = { gravity_image(stem), n, { sa, NULL, NULL, pool }, { NULL, NULL, NULL, t },
                                            { 0, 0, 0, PXSRC }, NULL, NULL };
                door_px_case(ROUTE_INDEXED, &io, 1, 0, label);
                if (s == 2){
                    /* The control: every index moved on by one partner. */
                    V c0 = valloc(n), c1 = valloc(n);
                    struct prog_io o = door_px_to(&io, c0, NULL);
                    door_px(1, ROUTE_INDEXED, &o, "indexed program control");
                    for (size_t e = 0; e < n * w; e++) if (t[e] != CFT_IDX_NONE) t[e] = (uint32_t)((t[e] + 1u) % PXSRC);
                    o = door_px_to(&io, c1, NULL);
                    door_px(1, ROUTE_INDEXED, &o, "indexed program control");
                    door_control("indexed program fold, every index moved on by one partner", c0, c1, n);
                    free(c0); free(c1);
                }
            }
            free(t);
        }
        /* the 1,024-body triangle's 523,776 pairs run below, through
         * gravity() itself */
        static const size_t pshapes[] = { 1, 7, 4096 };
        for (size_t s = 0; s < sizeof pshapes / sizeof pshapes[0]; s++){
            const size_t n = pshapes[s], xs = 3 * (size_t)CFT_MAX_BODIES;
            snprintf(label, sizeof label, "pair_gather program pair n=%zu src=%zu", n, xs);
            if (!route_have[ROUTE_PAIR_GATHER]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_PAIR_GATHER]); continue; }
            uint32_t *t = door_table(6 * n, xs);
            V st = valloc(n);
            door_fill(st, n); door_fill(pool, xs);
            {
                const struct prog_io io = { gravity_image("gravity-pair"), n, { st, NULL, NULL, pool }, { NULL, NULL, NULL, t },
                                            { 0, 0, 0, xs }, NULL, NULL };
                door_px_case(ROUTE_PAIR_GATHER, &io, 1, 3, label);
                if (s == 2){
                    V c0 = valloc(4 * n), c1 = valloc(4 * n);
                    struct prog_io o = door_px_to(&io, c0, E(c0, n));
                    door_px(1, ROUTE_PAIR_GATHER, &o, "pair_gather program control");
                    for (size_t e = 0; e < 6 * n; e++) if (t[e] != CFT_IDX_NONE) t[e] = (uint32_t)((t[e] + 1u) % xs);
                    o = door_px_to(&io, c1, E(c1, n));
                    door_px(1, ROUTE_PAIR_GATHER, &o, "pair_gather program control");
                    door_control("pair_gather program pair, every index moved on by one partner", c0, c1, 4 * n);
                    free(c0); free(c1);
                }
            }
            free(t); free(st);
        }
        static const size_t xshapes[] = { 7, 4096 };
        for (size_t s = 0; s < sizeof xshapes / sizeof xshapes[0]; s++){
            const size_t n = xshapes[s];
            snprintf(label, sizeof label, "pair_gather program force, a table on every input n=%zu src=%zu", n, PXSRC);
            if (!route_have[ROUTE_PAIR_GATHER]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_PAIR_GATHER]); continue; }
            uint32_t *ta = door_table(n, PXSRC), *tb = door_table(n, PXSRC), *tc = door_table(n, PXSRC), *tk = door_table(3 * n, PXSRC);
            door_fill(sa, PXSRC); door_fill(sb, PXSRC); door_fill(sc, PXSRC); door_fill(pool, PXSRC);
            {
                const struct prog_io io = { gravity_image("gravity-force"), n, { sa, sb, sc, pool }, { ta, tb, tc, tk },
                                            { PXSRC, PXSRC, PXSRC, PXSRC }, NULL, NULL };
                door_px_case(ROUTE_PAIR_GATHER, &io, 6, 0, label);
            }
            free(ta); free(tb); free(tc); free(tk);
        }
        {
            const size_t n = 7;
            snprintf(label, sizeof label, "indexed program cube, a table on its stream n=%zu src=%zu", n, PXSRC);
            if (!route_have[ROUTE_INDEXED]){ door_skipped++; printf("skip %s: the route is %s\n", label, route_by[ROUTE_INDEXED]); }
            else{
                uint32_t *ta = door_table(n, PXSRC);
                door_fill(sa, PXSRC);
                const struct prog_io io = { gravity_image("gravity-cube"), n, { sa, NULL, NULL, NULL }, { ta, NULL, NULL, NULL },
                                            { PXSRC, 0, 0, 0 }, NULL, NULL };
                door_px_case(ROUTE_INDEXED, &io, 1, 0, label);
                free(ta);
            }
        }
        free(pool); free(sa); free(sb); free(sc);
    }

    /* Gravity itself, one force evaluation through gravity() on all four
     * combinations of its two switches, against gravity_reference(): the
     * elementwise gravity every record before P1 was made with. The
     * configurations are the ones whose rows differ: test particles, both
     * testparticle types, all three ignore_terms, an ensemble, no source
     * at all, one body, the trap's signed zero, the widest fold's width
     * exactly and one past it, and the body cap. */
    door_gravity_case("two bodies", 2, 1, (size_t)-1, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("an ensemble", 5, 3, (size_t)-1, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("softened", 16, 1, (size_t)-1, 0, IGN_NONE, 1, 0, 1);
    door_gravity_case("test particles", 64, 1, 40, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("test particles that pull back, INVOLVING_0", 64, 1, 40, 1, IGN_INVOLVING_0, 0, 0, 1);
    door_gravity_case("BETWEEN_0_AND_1", 8, 1, (size_t)-1, 0, IGN_BETWEEN_0_AND_1, 0, 0, 1);
    door_gravity_case("nothing a source", 8, 1, 0, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("one body", 1, 1, (size_t)-1, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("every x addend of body 0 is -0, in a row that fills its run", 5, 1, (size_t)-1, 0, IGN_NONE, 0, 1, 1);
    door_gravity_case("rows exactly the widest fold", 257, 1, (size_t)-1, 0, IGN_NONE, 0, 0, 1);
    door_gravity_case("rows one past the widest fold", 258, 1, (size_t)-1, 0, IGN_NONE, 0, 0, 1);
    /* the body cap's one force evaluation, both switches on against both
     * off: the cases above take each alone */
    door_gravity_case("the body cap", (size_t)CFT_MAX_BODIES, 1, (size_t)-1, 0, IGN_NONE, 0, 0, 0);

    for (int r = 0; r < N_ROUTES; r++)
        printf("door route %s calls=%llu fallbacks=%llu\n", route_def[r].name, route_calls[r], route_fallbacks[r]);
    printf("door data: %llu of %llu nonzero values carry bits below binary64's reach\n", door_values_beyond, door_values);
    {
        size_t ub = door_ulp_bit(), seen = 0;
        for (size_t b = 0; b < ub; b++) seen += door_seen[b / 8] >> (b % 8) & 1u;
        printf("door data: %zu of %zu bit positions below binary64's reach are set in some value\n", seen, ub);
        printf("door data: zeros %llu positive and %llu negative\n", door_zeros_pos, door_zeros_neg);
    }
    printf("door: %d identical, %d differ, %d not compared, %d accounting errors; controls %d of %d\n",
           door_same, door_differ, door_skipped, door_counts_bad, door_controls_ok, door_controls);
    free(a); free(b); free(c); free(d0); free(d1); free(ref); free(rb[0]); free(rb[1]); free(rb[2]);
    return door_differ || door_counts_bad || door_controls_ok != door_controls ? 1 : 0;
}

/* --door-refuse NAME: one call that BOTH routes must refuse by name, so
 * that it never reaches the library, or never computes on today's route,
 * where the new route would refuse it. Reaching the end means it was
 * not refused. */
static int door_refuse(const char *name){
    const size_t n = 64, src = 256;
    V a = valloc(src), b = valloc(src), d = valloc(src);
    uint32_t *t = door_table(n, src);
    door_fill(a, src); door_fill(b, src);
    if (!strcmp(name, "ix-alias-dense"))           /* d is b, dense, while a has a table */
        vrun_ix(CFT_MUL, b, a, t, src, b, NULL, 0, NULL, NULL, 0, n, "door refuse");
    else if (!strcmp(name, "ix-alias-source"))     /* d overlaps a's indexed source */
        vrun_ix(CFT_SUB, a, a, t, src, NULL, NULL, 0, b, NULL, 0, n, "door refuse");
    else if (!strcmp(name, "ix-table-on-null"))    /* a table on b, which is NULL */
        vrun_ix(CFT_MUL, d, a, NULL, 0, NULL, t, src, NULL, NULL, 0, n, "door refuse");
    else if (!strcmp(name, "ix-zero-source"))      /* a table beside a source of zero elements */
        vrun_ix(CFT_MUL, d, a, t, 0, b, NULL, 0, NULL, NULL, 0, n, "door refuse");
    else if (!strcmp(name, "reduce-partial"))      /* not whole segments */
        vreduce_seg(CFT_SUM, d, a, NULL, n + 1, 8, "door refuse");
    else if (!strcmp(name, "px-alias-pool")){      /* a fold run depositing into the pool its table reads */
        const struct prog_io io = { gravity_image("gravity-fold1"), n, { a, NULL, NULL, b }, { NULL, NULL, NULL, t },
                                    { 0, 0, 0, src }, NULL, b };
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    /* vprog_ix()'s other rules, one case each (V1, 2026-11-02: only the
     * overlap rule had one). Each run is gravity's own shape, fold1 or the
     * cube, and wrong in exactly one way. */
    else if (!strcmp(name, "px-stream-a-null")){   /* stream a NULL, which r0 reads in every lane */
        const struct prog_io io = { gravity_image("gravity-cube"), n, { NULL, NULL, NULL, NULL }, { NULL, NULL, NULL, NULL },
                                    { 0, 0, 0, 0 }, NULL, d };
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    else if (!strcmp(name, "px-table-on-null")){   /* a table on the scratch-in block, which is NULL */
        const struct prog_io io = { gravity_image("gravity-fold1"), n, { a, NULL, NULL, NULL }, { NULL, NULL, NULL, t },
                                    { 0, 0, 0, src }, NULL, d };
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    else if (!strcmp(name, "px-zero-source")){     /* a table on the block, beside a source of zero elements */
        const struct prog_io io = { gravity_image("gravity-fold1"), n, { a, NULL, NULL, b }, { NULL, NULL, NULL, t },
                                    { 0, 0, 0, 0 }, NULL, d };
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    else if (!strcmp(name, "px-table-no-block")){  /* a table on the block of the cube, which declares none */
        const struct prog_io io = { gravity_image("gravity-cube"), n, { a, NULL, NULL, b }, { NULL, NULL, NULL, t },
                                    { 0, 0, 0, src }, NULL, d };
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    /* An index at its source's length, one past the last element. The two
     * routes refuse it in different words, the new one in libcft's and
     * today's in die()'s here, so tools/check_door.py holds each route to
     * its own: a route that says it is on while today's runs is caught by
     * the words (V1's m4_lie). One case for each of gravity's switches. */
    else if (!strcmp(name, "px-index-past-source")){
        const struct prog_io io = { gravity_image("gravity-fold1"), n, { a, NULL, NULL, b }, { NULL, NULL, NULL, t },
                                    { 0, 0, 0, src }, NULL, d };
        t[5] = (uint32_t)src;
        vprog_ix(ROUTE_INDEXED, &io, "door refuse");
    }
    else if (!strcmp(name, "px-pair-past-source")){
        uint32_t *t6 = door_table(6 * n, src);   /* the pair program reads six slots a lane */
        V so = valloc(3 * n);
        const struct prog_io io = { gravity_image("gravity-pair"), n, { a, NULL, NULL, b }, { NULL, NULL, NULL, t6 },
                                    { 0, 0, 0, src }, so, d };
        t6[6 * 3 + 4] = (uint32_t)src;
        vprog_ix(ROUTE_PAIR_GATHER, &io, "door refuse");
        free(t6); free(so);
    }
    else die("--door-refuse %s: the cases are ix-alias-dense, ix-alias-source, ix-table-on-null, "
             "ix-zero-source, reduce-partial, px-alias-pool, px-stream-a-null, px-table-on-null, "
             "px-zero-source, px-table-no-block, px-index-past-source and px-pair-past-source", name);
    printf("door refuse %s: NOT refused\n", name);
    free(a); free(b); free(d); free(t);
    return 1;
}

/* --corrector-selftest (ROUND3.md, P2): pc_error() on both of its routes,
 * held to a REFERENCE computed here from REBOUND's definition
 * (integrator_ias15.c:580-598) with libcft's own abs, classify, compare
 * and divide, called directly - nothing pc_error() calls on either
 * route. So a defect the two routes share is as visible as one between
 * them.
 *
 * Why it exists. The exit test reads only pce < tolerance and whether
 * pce stopped falling, and values far below the tolerance - +0, -0, a
 * subnormal - all pass the first. A route that broke the +0 identity or
 * let a subnormal through would leave every record and pass count as it
 * was on any problem the suite integrates: inert by construction. The
 * error's own bits are what can see those, so this holds the bits.
 *
 * The data is an ensemble whose systems are the cases. Each crafted one
 * is where one property of the device route shows:
 *   - no normal coordinate in at, in tmp, or in either: the +0 identity;
 *   - only subnormals and zeros in tmp or in at, and infinities and NaNs
 *     beside normals: the normal-only mask;
 *   - systems that have left the corrector, with lanes that would raise
 *     flags and lanes that would not: the 1/1 they are given;
 *   - a subnormal beside normals, which cannot win a maximum: the inert
 *     case, there so that it is not taken for a test of the mask.
 * Then random systems, every class at random and a fifth of them out of
 * the corrector. Every value is made by libcft's own parser and its class
 * is counted by cft_class, so the data checks itself. Every mode runs on
 * both routes, and each call's accounting is held: the same calls= on
 * both, and one reduce_seg operation per maximum on the counter meant.
 * The image the device route loaded is printed through
 * cft_program_digest() for tools/check_corrector.py to hold to the pinned
 * MANIFEST. */
enum { CS_NORM, CS_TINY, CS_ONE, CS_PZ, CS_NZ, CS_PSUB, CS_NSUB, CS_PINF, CS_NINF, CS_QNAN, CS_SNAN, CS_NCLS };
static const struct {
    const char *what;
    int left;                          /* 1: the system has left the corrector */
    signed char at[6], tmp[6];         /* each lane's class; the systems are two bodies */
} cs_cases[] = {
    { "every coordinate normal", 0,
      { CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM }, { CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY } },
    { "no normal coordinate in at (the +0 identity)", 0,
      { CS_PZ, CS_NZ, CS_PZ, CS_NZ, CS_NZ, CS_PZ }, { CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY } },
    { "no normal coordinate in tmp (the +0 identity)", 0,
      { CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM }, { CS_NZ, CS_PZ, CS_NZ, CS_NZ, CS_PZ, CS_PZ } },
    { "no normal coordinate in either (the +0 identity)", 0,
      { CS_PZ, CS_PZ, CS_NZ, CS_PZ, CS_NZ, CS_NZ }, { CS_NZ, CS_PZ, CS_PZ, CS_NZ, CS_PZ, CS_NZ } },
    { "tmp only subnormal or zero (normal-only)", 0,
      { CS_ONE, CS_ONE, CS_ONE, CS_ONE, CS_ONE, CS_ONE }, { CS_PSUB, CS_NZ, CS_NSUB, CS_PZ, CS_PSUB, CS_NSUB } },
    { "at only subnormal or zero (normal-only)", 0,
      { CS_PSUB, CS_NSUB, CS_PZ, CS_NSUB, CS_NZ, CS_PSUB }, { CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY } },
    { "infinities and NaNs beside normal coordinates (normal-only)", 0,
      { CS_NORM, CS_PINF, CS_NORM, CS_QNAN, CS_NINF, CS_SNAN }, { CS_TINY, CS_QNAN, CS_NINF, CS_TINY, CS_PINF, CS_SNAN } },
    { "a subnormal beside normal coordinates (inert: it cannot win)", 0,
      { CS_NORM, CS_PSUB, CS_NORM, CS_NORM, CS_NSUB, CS_NORM }, { CS_TINY, CS_NSUB, CS_TINY, CS_PSUB, CS_TINY, CS_TINY } },
    { "left the corrector, every coordinate zero (1/1)", 1,
      { CS_PZ, CS_NZ, CS_PZ, CS_PZ, CS_NZ, CS_PZ }, { CS_PZ, CS_PZ, CS_NZ, CS_NZ, CS_PZ, CS_NZ } },
    { "left the corrector, every coordinate normal (1/1)", 1,
      { CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM }, { CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY, CS_TINY } },
    { "left the corrector, infinities, NaNs and subnormals (1/1)", 1,
      { CS_PINF, CS_QNAN, CS_NZ, CS_NINF, CS_PSUB, CS_SNAN }, { CS_QNAN, CS_PINF, CS_PZ, CS_SNAN, CS_NINF, CS_NSUB } },
};
static uint64_t cs_lcg = 0x2545f4914f6cdd1dull;
static uint64_t cs_next(void){ cs_lcg = cs_lcg * 2862933555777941757ull + 3037000493ull; return cs_lcg >> 11; }

/* One value of a class, through libcft's own parser. */
static void cs_value(V dst, int cls){
    char text[96];
    const char *sign = (cs_next() & 1) ? "-" : "";
    size_t k = 8 * ESZ, m = 0;
    long emin;
    while ((k >> m) > 1) m++;
    emin = 2 - (1L << (4 * m - 13 - 1));         /* 754-2019 3.6: w = 4 log2 k - 13 */
    switch (cls){
    case CS_NORM: case CS_TINY: {
        size_t l = (size_t)snprintf(text, sizeof text, "%s0x1.", sign);
        for (int i = 0; i < 60; i++) text[l++] = "0123456789abcdef"[cs_next() & 15];
        snprintf(text + l, sizeof text - l, "p%ld", cls == CS_NORM ? (long)(cs_next() % 17) - 8 : -30 - (long)(cs_next() % 21));
        break;
    }
    case CS_ONE:  snprintf(text, sizeof text, "%s0x1p+%d", sign, (int)(cs_next() & 1)); break;
    case CS_PZ:   snprintf(text, sizeof text, "0x0p+0"); break;
    case CS_NZ:   snprintf(text, sizeof text, "-0x0p+0"); break;
    case CS_PSUB: case CS_NSUB:
        snprintf(text, sizeof text, "%s0x1.%04xp%ld", cls == CS_NSUB ? "-" : "", (unsigned)(cs_next() & 0xffff),
                 emin - 1 - (long)(cs_next() % 24));
        break;
    case CS_PINF: snprintf(text, sizeof text, "inf"); break;
    case CS_NINF: snprintf(text, sizeof text, "-inf"); break;
    case CS_QNAN: snprintf(text, sizeof text, "%snan", sign); break;
    default:      snprintf(text, sizeof text, "snan"); break;
    }
    {
        const char *in[1] = { text };
        size_t bad = 0;
        uint32_t fl = 0;
        if (cft_from_hex_char(dev, F, CFT_RNE, in, dst, 1, &bad, &fl) != CFT_OK)
            die("corrector: libcft would not read %s: %s", text, cft_last_error());
    }
}

/* m = |v| where |v| is normal and above m: libcft's abs, classify and
 * compare, one element each. */
static void cs_max_normal(V m, const V v){
    unsigned char a[32], lt[32];
    uint8_t c = 0;
    uint32_t fl = 0;
    if (cft_run(dev, CFT_ABS, F, CFT_RNE, v, NULL, NULL, a, 1, &fl, NULL) != CFT_OK ||
        cft_class(dev, F, a, &c, 1) != CFT_OK) die("corrector: the reference failed: %s", cft_last_error());
    if (c != CFT_CLASS_POS_NORM) return;
    if (cft_run(dev, CFT_CMPLT, F, CFT_RNE, m, a, NULL, lt, 1, &fl, NULL) != CFT_OK)
        die("corrector: the reference failed: %s", cft_last_error());
    for (size_t i = 0; i < ESZ; i++) if (lt[i]){ memcpy(m, a, ESZ); return; }
}

/* REBOUND's error for every system, and the flags its divide raises: the
 * maxima's quotient, or INDIVIDUAL's maximum quotient. A system out of
 * the corrector divides 1 by 1, as pc_error() gives it. */
static uint32_t cs_reference(int individual, const V tmp_, V ref){
    V num = valloc(N3), den = valloc(N3), q = valloc(N3);
    uint32_t fr = 0;
    for (size_t s = 0; s < E; s++){
        if (individual){
            for (size_t k = L * s; k < L * (s + 1); k++){
                memcpy(E(num, k), pc_active[s] ? E(tmp_, k) : K1, ESZ);
                memcpy(E(den, k), pc_active[s] ? E(at, k) : K1, ESZ);
            }
            continue;
        }
        memset(E(num, s), 0, ESZ); memset(E(den, s), 0, ESZ);
        if (!pc_active[s]){ memcpy(E(num, s), K1, ESZ); memcpy(E(den, s), K1, ESZ); continue; }
        for (size_t k = L * s; k < L * (s + 1); k++){ cs_max_normal(E(den, s), E(at, k)); cs_max_normal(E(num, s), E(tmp_, k)); }
    }
    if (cft_div(dev, F, CFT_RNE, num, den, individual ? q : ref, individual ? N3 : E, &fr, NULL) != CFT_OK)
        die("corrector: the reference divide failed: %s", cft_last_error());
    if (individual)
        for (size_t s = 0; s < E; s++){
            memset(E(ref, s), 0, ESZ);
            for (size_t k = L * s; k < L * (s + 1); k++) cs_max_normal(E(ref, s), E(q, k));
        }
    free(num); free(den); free(q);
    return fr;
}

/* pc_error() on one route, with SPCE first filled with a pattern no
 * route writes, and the call's accounting. */
static uint32_t cs_route(int device, int mode, const V tmp_, V out, unsigned long long cnt[4]){
    unsigned long long c0 = ncalls, r0 = route_calls[ROUTE_REDUCE_SEG], f0 = route_fallbacks[ROUTE_REDUCE_SEG];
    unsigned long long d0 = ncalls_divsqrt;
    ADAPTIVE_MODE = mode;
    route_on[ROUTE_REDUCE_SEG] = device;
    memset(SPCE, 0xa5, E * ESZ);
    flags_union = 0;
    pc_error(tmp_);
    memcpy(out, SPCE, E * ESZ);
    cnt[0] = ncalls - c0;
    cnt[1] = route_calls[ROUTE_REDUCE_SEG] - r0;
    cnt[2] = route_fallbacks[ROUTE_REDUCE_SEG] - f0;
    cnt[3] = ncalls_divsqrt - d0;
    return flags_union;
}

static int corrector_selftest(const char *artifact){
    const size_t ncase = sizeof cs_cases / sizeof cs_cases[0], nrand = 53;
    static const char *cls_name[] = { "normal", "+0", "-0", "subnormal", "infinite", "NaN" };
    unsigned long long cls_count[6] = { 0 }, cnt[2][4];
    int same = 0, differ = 0, skipped = 0, flags_bad = 0, counts_bad = 0, controls = 0, controls_ok = 0, left = 0;
    const int have = route_have[ROUTE_REDUCE_SEG];
    flag_abort = 0;                    /* the data divides by zero and NaN on purpose */
    E = ncase + nrand; N = 2; NB = E * N; N3 = 3 * NB; L = 3 * N;
    NMAX = N3 > 8 ? N3 : 8;
    K1 = kint(1);
    at = valloc(N3); SPCE = valloc(E);
    pc_active = calloc(E, sizeof *pc_active);
    if (!pc_active) die("out of memory");
    V tmp_ = valloc(N3), ref = valloc(E), out[2] = { valloc(E), valloc(E) };
    printf("corrector: %s on %s, %zu systems of %zu lanes\n", cft_format_name(F),
           artifact ? artifact : "the software backend", E, L);
    printf("corrector route %s=%s by=%s env=%s\n", route_def[ROUTE_REDUCE_SEG].name, route_on[ROUTE_REDUCE_SEG] ? "on" : "off",
           route_by[ROUTE_REDUCE_SEG], route_def[ROUTE_REDUCE_SEG].env);
    if (have){
        uint8_t dg[32];
        cft_status st = corrector_load();
        if (st != CFT_OK) die("corrector: %s refuses the normalabs-%s image: %s (%s)", artifact ? artifact : "the software backend",
                              cft_format_name(F), cft_strerror(st), cft_last_error());
        if (cft_program_digest(prog_normalabs, NULL, 0, dg) != CFT_OK) die("corrector: cft_program_digest: %s", cft_last_error());
        printf("corrector image normalabs-%s sha256=", cft_format_name(F));
        for (int i = 0; i < 32; i++) printf("%02x", dg[i]);
        printf("\n");
    }else printf("corrector image: none loaded, because the reduce_seg route is %s here\n", route_by[ROUTE_REDUCE_SEG]);
    for (size_t s = 0; s < E; s++){
        int lft = s < ncase ? cs_cases[s].left : (cs_next() % 5) == 0;
        pc_active[s] = !lft;
        left += lft;
        for (size_t j = 0; j < L; j++){
            int ca, ct;
            if (s < ncase){ ca = cs_cases[s].at[j]; ct = cs_cases[s].tmp[j]; }
            else{
                static const signed char pick[16] = { CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_NORM, CS_TINY,
                                                      CS_PZ, CS_NZ, CS_PSUB, CS_NSUB, CS_PINF, CS_NINF, CS_QNAN, CS_SNAN };
                ca = pick[cs_next() % 16]; ct = pick[cs_next() % 16];
            }
            cs_value(E(at, L * s + j), ca);
            cs_value(E(tmp_, L * s + j), ct);
        }
    }
    {   /* the data's classes, as libcft classifies them */
        uint8_t *cl = cbytes(N3);
        for (int v = 0; v < 2; v++){
            if (cft_class(dev, F, v ? tmp_ : at, cl, N3) != CFT_OK) die("corrector: cft_class: %s", cft_last_error());
            for (size_t k = 0; k < N3; k++){
                int c = cl[k];
                cls_count[c == CFT_CLASS_POS_NORM || c == CFT_CLASS_NEG_NORM ? 0 : c == CFT_CLASS_POS_ZERO ? 1 :
                          c == CFT_CLASS_NEG_ZERO ? 2 : c == CFT_CLASS_POS_SUB || c == CFT_CLASS_NEG_SUB ? 3 :
                          c == CFT_CLASS_POS_INF || c == CFT_CLASS_NEG_INF ? 4 : 5]++;
            }
        }
        free(cl);
        printf("corrector data:");
        for (int c = 0; c < 6; c++) printf(" %s %llu%s", cls_name[c], cls_count[c], c < 5 ? "," : ";");
        printf(" %d of %zu systems out of the corrector\n", left, E);
    }
    for (int mode = 0; mode < 4; mode++){
        const unsigned long long M = mode == 0 ? 1 : 2;   /* maxima a pass: INDIVIDUAL's one, or maxak and maxb6 */
        uint32_t fr = cs_reference(mode == 0, tmp_, ref), f[2] = { 0, 0 };
        for (int device = 1; device >= 0; device--){
            const char *rname = device ? "the device route" : "today's route";
            int bad = 0;
            if (device && !have){ skipped++; printf("skip mode %d on the device route: reduce_seg is %s\n", mode, route_by[ROUTE_REDUCE_SEG]); continue; }
            f[device] = cs_route(device, mode, tmp_, out[device], cnt[device]);
            for (size_t s = 0; s < E; s++){
                char h1[160], h2[160];
                size_t len;
                if (!memcmp(E(out[device], s), E(ref, s), ESZ)) continue;
                bad++;
                if (cft_to_hex_char(dev, F, E(out[device], s), h1, sizeof h1, &len) != CFT_OK) snprintf(h1, sizeof h1, "(no hex)");
                if (cft_to_hex_char(dev, F, E(ref, s), h2, sizeof h2, &len) != CFT_OK) snprintf(h2, sizeof h2, "(no hex)");
                printf("DIFF mode %d, %s, system %zu (%s): %s where the reference is %s\n", mode, rname, s,
                       s < ncase ? cs_cases[s].what : pc_active[s] ? "random" : "random, out of the corrector", h1, h2);
            }
            if (f[device] != fr){
                flags_bad++;
                printf("DIFF mode %d, %s: flags 0x%02x where the reference raises 0x%02x\n", mode, rname, (unsigned)f[device], (unsigned)fr);
            }
            if (bad || f[device] != fr){ differ++; continue; }
            same++;
            printf("ok   mode %d, %s: all %zu systems equal the reference, flags 0x%02x\n", mode, rname, E, (unsigned)fr);
            if (cnt[device][1] != (device ? M : 0) || cnt[device][2] != (device ? 0 : M)){
                counts_bad++;
                printf("COUNT mode %d, %s: the route's calls moved %llu and its fallbacks %llu (wanted %llu and %llu)\n", mode, rname,
                       cnt[device][1], cnt[device][2], device ? M : 0, device ? 0 : M);
            }
        }
        if (have && (cnt[0][0] != cnt[1][0] || cnt[0][3] != cnt[1][3])){
            counts_bad++;
            printf("COUNT mode %d: calls= moved %llu and divsqrt_calls= %llu on the device route, %llu and %llu on today's\n",
                   mode, cnt[1][0], cnt[1][3], cnt[0][0], cnt[0][3]);
        }else if (have) printf("ok   mode %d: calls= moved %llu and divsqrt_calls= %llu on each route\n", mode, cnt[1][0], cnt[1][3]);
    }
    /* The controls: each comparison above can see a change. One coordinate
     * of the first system raised to 1, past every other, must move its
     * error, on the device route at both of pc_error()'s two shapes. */
    if (have){
        unsigned char keep[32];
        memcpy(keep, E(tmp_, 0), ESZ);
        for (int mode = 0; mode < 3; mode += 2){
            controls++;
            cs_route(1, mode, tmp_, out[0], cnt[0]);
            memcpy(E(tmp_, 0), K1, ESZ);
            cs_route(1, mode, tmp_, out[1], cnt[1]);
            memcpy(E(tmp_, 0), keep, ESZ);
            if (memcmp(E(out[0], 0), E(out[1], 0), ESZ)){
                controls_ok++;
                printf("control ok   mode %d: one coordinate of tmp raised to 1 moves system 0's error, as it must\n", mode);
            }else printf("CONTROL FAILED mode %d: system 0's error did not move, so this comparison cannot see a difference\n", mode);
        }
    }
    printf("corrector: %d identical, %d differ, %d not compared, %d flag differences, %d accounting errors; controls %d of %d\n",
           same, differ, skipped, flags_bad, counts_bad, controls_ok, controls);
    free(tmp_); free(ref); free(out[0]); free(out[1]);
    return differ || flags_bad || counts_bad || controls_ok != controls || !same ? 1 : 0;
}

/* The run a corrector schedule belongs to, as one line: everything that
 * decides a pass count, and a hash of the initial state, so that two
 * problems of one name cannot share a schedule. The backend is not in it:
 * the software backend and a card give the same bits, so a schedule
 * recorded on one replays on the other - which is the card day's
 * comparison (ROUND3.md, "The card day", item 4). */
static void sched_key(char *out, size_t cap, long steps, long sample, int tol_shift){
    const V val[5] = { E(SDT, 0), EPS, SOFT2, SMINDT, G };
    char h[5][160];
    uint64_t hs = CFT_DIGEST_SEED;
    size_t len;
    for (int i = 0; i < 5; i++)
        if (cft_to_hex_char(dev, F, val[i], h[i], sizeof h[i], &len) != CFT_OK) die("to_hex: %s", cft_last_error());
    for (size_t k = 0; k < NB * ESZ; k++){ hs ^= mass[k]; hs *= 1099511628211ULL; }
    for (size_t k = 0; k < N3 * ESZ; k++){ hs ^= X0[k]; hs *= 1099511628211ULL; hs ^= V0[k]; hs *= 1099511628211ULL; }
    for (long i = 0; i < ndtlist; i++)
        for (size_t k = 0; k < ESZ; k++){ hs ^= dtlist[i][k]; hs *= 1099511628211ULL; }
    /* An attempts record's outcomes decide its replay as its steps do, so
     * they are hashed with them, and the key names the form (ROUND4.md,
     * P3). An accepted-steps file hashes and names what it always did. */
    for (long i = 0; att_ok && i < natt; i++){ hs ^= att_ok[i]; hs *= 1099511628211ULL; }
    int w = snprintf(out, cap, "format=%s problem=%s E=%zu N=%zu member=%d steps=%ld sample=%ld adaptive_mode=%d max_iter=%d "
             "pc_tol_shift=%d cs=%s arith=%s engine=%s dt0=%s epsilon=%s softening2=%s min_dt=%s G=%s dt_file=%s state=%016llx",
             cft_format_name(F), problem_name, E, N, member, steps, sample, ADAPTIVE_MODE, max_iter, tol_shift,
             cs_augmented ? "augmented" : "kahan", arith_fma ? "fma" : "rebound", engine_program ? "program" : "loop",
             h[0], h[1], h[2], h[3], h[4], dtlist ? (att_ok ? "attempts" : "yes") : "no", (unsigned long long)hs);
    /* A problem's active and zonal lines change the run, so they key it -
     * appended only when present, so that no older key moves (ROUND4.md,
     * P0). A schedule recorded with one N_active or one J2 is then refused
     * by name under another. */
    if (w > 0 && (size_t)w < cap && prob_active >= 0)
        w += snprintf(out + w, cap - (size_t)w, " active=%ld", prob_active);
    if (w > 0 && (size_t)w < cap && zonal_on){
        char z[3][160];
        const V zv[3] = { ZR, ZJ2, ZJ4 };
        for (int i = 0; i < 3; i++)
            if (cft_to_hex_char(dev, F, zv[i], z[i], sizeof z[i], &len) != CFT_OK) die("to_hex: %s", cft_last_error());
        w += snprintf(out + w, cap - (size_t)w, " zonal=%zu,%s,%s,%s", zonal_k, z[0], z[1], z[2]);
    }
    if (w < 0 || (size_t)w >= cap) die("the corrector schedule's run key does not fit its %zu bytes", cap);
}

static void sched_open(const char *rec, const char *play, const char *key, int quiet){
    if (rec){
        if (!(sched_out = fopen(rec, "w"))){ perror(rec); exit(2); }
        fprintf(sched_out, "# cft-rebound corrector schedule v1\n# run %s\n"
                "# a line a step attempt, a field a system: the corrector passes it took, c where the cap "
                "stopped it, - where it was not in the attempt\n", key);
    }
    if (play){
        char *l;
        if (!(sched_in = fopen(play, "r"))){ perror(play); exit(2); }
        sched_path = play;
        l = sched_line(1);
        if (!l || strcmp(l, "# cft-rebound corrector schedule v1"))
            die("--replay-iters %s is not a corrector schedule: its first line is not \"# cft-rebound corrector "
                "schedule v1\"", play);
        l = sched_line(1);
        if (!l || strncmp(l, "# run ", 6) || strcmp(l + 6, key))
            die("--replay-iters %s was recorded from a different run, and a schedule replays only its own.\n"
                "  it was recorded from: %s\n  this run is:          %s",
                play, l && !strncmp(l, "# run ", 6) ? l + 6 : "(no run line)", key);
        if (!quiet) fprintf(stderr, "replaying the corrector schedule %s: no predictor-corrector error and no exit test "
                            "is computed\n", play);
    }
}

/* After the last attempt. A replay that leaves lines unread was given a
 * schedule for a longer run, and is refused as one that runs short is. */
static void sched_close(void){
    if (sched_in){
        if (sched_line(0))
            die("--replay-iters %s: this run made %ld step attempts, and the schedule holds more (line %ld). "
                "A schedule replays only the run it was recorded from.", sched_path, sched_attempts, sched_lineno);
        fclose(sched_in); sched_in = NULL;
    }
    if (sched_out){
        if (fclose(sched_out)) die("--record-iters: the schedule could not be written");
        sched_out = NULL;
    }
}

int main(int argc, char **argv){
    const char *problem = NULL, *artifact = NULL, *fmtname = "fp64", *dt_file = NULL, *dt_out_path = NULL;
    const char *door_refuse_case = NULL;   /* --door-refuse NAME */
    const char *mindt_txt = NULL;  /* --min-dt; NULL is +0, which disables
                                    * the floor exactly as REBOUND's
                                    * default does */
    const char *soft_txt = NULL;   /* --softening; NULL is +0, which is
                                    * the addend the port always issued */
    const char *dt_txt = "0.01", *eps_txt = "1e-9";
    const char *iters_out = NULL, *iters_in = NULL;   /* --record-iters, --replay-iters */
    const char *att_out_path = NULL;                  /* --attempts-out */
    long steps = 1000, sample = 100;
    int tol_shift = -1, quiet = 0, do_dump = 0, do_probe = 0, do_door = 0, do_corr = 0;
    int do_zonal = 0;              /* --zonal-selftest: J2 and J4 at fixed points, every operation traced */
    int do_key = 0;                                   /* --run-key */
    for (int i = 1; i < argc; i++){
        /* One line, exit 0, nothing opened: the version this program was
         * compiled with (include/cft_rebound_version.h). The version after
         * the last space, as GNU's --version puts it. */
        if (!strcmp(argv[i], "--version")){ printf("ias15_cft (cft-rebound) %s\n", CFT_REBOUND_VERSION); return 0; }
        else if (!strcmp(argv[i], "--format") && i + 1 < argc) fmtname = argv[++i];
        else if (!strcmp(argv[i], "--problem") && i + 1 < argc) problem = argv[++i];
        else if (!strcmp(argv[i], "--dt") && i + 1 < argc) dt_txt = argv[++i];
        else if (!strcmp(argv[i], "--epsilon") && i + 1 < argc) eps_txt = argv[++i];
        else if (!strcmp(argv[i], "--softening") && i + 1 < argc) soft_txt = argv[++i];
        else if (!strcmp(argv[i], "--min-dt") && i + 1 < argc) mindt_txt = argv[++i];
        else if (!strcmp(argv[i], "--adaptive-mode") && i + 1 < argc){
            ADAPTIVE_MODE = atoi(argv[++i]);
            /* Validated here rather than left to fall into one of the two
             * arms: an unimplemented mode that silently ran a different
             * one is exactly the shape of wrong answer this program
             * refuses. All four of REBOUND's are implemented now, so what
             * is left to catch is a number that is not one of them.
             *
             * 0 and 1 divide by quantities that are legitimately zero -
             * see dtnew_legacy() - so on most problems they need
             * --no-flag-abort, which is REBOUND's own estimate showing
             * through and not a fault in this port. */
            if (ADAPTIVE_MODE < 0 || ADAPTIVE_MODE > 3)
                die("--adaptive-mode %d: REBOUND's modes are INDIVIDUAL (0), "
                    "GLOBAL (1), PRS23 (2, its default since January 2024) and "
                    "AARSETH85 (3)", ADAPTIVE_MODE);
        }
        else if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = atol(argv[++i]);
        else if (!strcmp(argv[i], "--sample") && i + 1 < argc) sample = atol(argv[++i]);
        else if (!strcmp(argv[i], "--cs") && i + 1 < argc){ const char *m = argv[++i]; if (!strcmp(m, "kahan")) cs_augmented = 0; else if (!strcmp(m, "augmented")) cs_augmented = 1; else die("--cs kahan|augmented"); }
        else if (!strcmp(argv[i], "--pc-tol-shift") && i + 1 < argc) tol_shift = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--max-iter") && i + 1 < argc) max_iter = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--trace-pc") && i + 1 < argc) trace_pc = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--record-iters") && i + 1 < argc) iters_out = argv[++i];
        else if (!strcmp(argv[i], "--replay-iters") && i + 1 < argc) iters_in = argv[++i];
        else if (!strcmp(argv[i], "--corrector-selftest")) do_corr = 1;
        else if (!strcmp(argv[i], "--zonal-selftest")) do_zonal = 1;
        else if (!strcmp(argv[i], "--arith") && i + 1 < argc){ const char *m = argv[++i]; if (!strcmp(m, "rebound")) arith_fma = 0; else if (!strcmp(m, "fma")) arith_fma = 1; else die("--arith rebound|fma"); }
        else if (!strcmp(argv[i], "--engine") && i + 1 < argc){ const char *m = argv[++i]; if (!strcmp(m, "loop")) engine_program = 0; else if (!strcmp(m, "program")) engine_program = 1; else die("--engine loop|program"); }
        else if (!strcmp(argv[i], "--programs") && i + 1 < argc) programs_dir = argv[++i];
        else if (!strcmp(argv[i], "--artifact") && i + 1 < argc) artifact = argv[++i];
        else if (!strcmp(argv[i], "--member") && i + 1 < argc) member = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--dt-file") && i + 1 < argc) dt_file = argv[++i];
        else if (!strcmp(argv[i], "--dt-out") && i + 1 < argc) dt_out_path = argv[++i];
        else if (!strcmp(argv[i], "--attempts-out") && i + 1 < argc) att_out_path = argv[++i];
        else if (!strcmp(argv[i], "--run-key")) do_key = 1;
        else if (!strcmp(argv[i], "--no-flag-abort")) flag_abort = 0;
        else if (!strcmp(argv[i], "--dump-constants")) do_dump = 1;
        else if (!strcmp(argv[i], "--probe")) do_probe = 1;
        else if (!strcmp(argv[i], "--door-selftest")) do_door = 1;
        else if (!strcmp(argv[i], "--door-refuse") && i + 1 < argc) door_refuse_case = argv[++i];
        else if (!strcmp(argv[i], "--quiet")) quiet = 1;
        else die("unknown argument %s", argv[i]);
    }
    if (!strcmp(fmtname, "fp64")){ F = CFT_FP64; FI = 0; if (tol_shift < 0) tol_shift = 0; }
    else if (!strcmp(fmtname, "fp128")){ F = CFT_FP128; FI = 1; if (tol_shift < 0) tol_shift = 113 - 53; }
    else if (!strcmp(fmtname, "fp256")){ F = CFT_FP256; FI = 2; if (tol_shift < 0) tol_shift = 237 - 53; }
    else die("--format fp64|fp128|fp256");
    if (iters_in && iters_out)
        die("--record-iters and --replay-iters together: a replay computes no exit test, so it has no schedule of its own to record");
    if (iters_in && trace_pc)
        die("--trace-pc and --replay-iters together: a replay computes no predictor-corrector error to trace");
    ESZ = cft_format_size(F);
    /* No --artifact? Let the environment name one, the same rule the
     * registered integrator and cft_rebound_steps() use. This is what
     * lets the whole gate suite run against a card unmodified. */
    if (!artifact){
        const char *e = getenv("CFT_REBOUND_ARTIFACT");
        if (e && e[0]) artifact = e;
    }
    cft_status st = cft_open(artifact, 0, &dev);
    if (st != CFT_OK) die("cft_open(%s): %s (%s)", artifact ? artifact : "software", cft_strerror(st), cft_last_error());
    /* --probe reports and never refuses: it is how a reader learns
     * which format an image would refuse. Everything else is refused
     * here, by name, before a constant is derived or a byte issued. */
    if (do_probe){ probe_device(artifact); return 0; }
    if (engine_check_format(artifact)) die("%s", eng_err);
    if (engine_routes(artifact)) die("%s", eng_err);
    engine_identity();
    if (do_door){ int rc = door_selftest(artifact); cft_close(dev); return rc; }
    if (door_refuse_case){ int rc = door_refuse(door_refuse_case); cft_close(dev); return rc; }
    if (do_corr){ int rc = corrector_selftest(artifact); cft_close(dev); return rc; }
    if (do_zonal){ int rc = zonal_selftest(); cft_close(dev); return rc; }
    if (!problem){
        if (do_dump){ NMAX = 8; make_constants(tol_shift, quiet); dump_constants(); return 0; }
        die("usage: ias15_cft --format F --problem FILE [--dt DT] [--epsilon EPS] [--steps N] [--sample K] [--cs kahan|augmented] [--member K] [--dt-file FILE]");
    }
    if (engine_program && !arith_fma) die("--engine program needs --arith fma: a correctly rounded divide is not a sequencer program (cft-fp256 docs/ORBITS.md)");
    if (engine_program && cs_augmented) die("--engine program carries Kahan's add_cs only; --cs augmented is a host operation");
    if (corrector_open(artifact)) die("%s", eng_err);
    /* The criterion is known by now, so narrow what aborts. INDIVIDUAL
     * divides by at[k] for every coordinate and GLOBAL by |x|^2, and
     * both quantities are legitimately zero - a planar problem, a
     * particle at the origin. REBOUND gets an infinity or a NaN,
     * isnormal() rejects it, and the coordinate drops out of the
     * maximum: its own estimate showing through, not a fault here.
     * dtnew_legacy() has the detail.
     *
     * Aborting on those made these two modes unusable on most
     * problems, which is not what "implemented" should mean. Only
     * INVALID and DIVBYZERO are dropped, and only for these two: an
     * overflow or an underflow here would still be a real fault and
     * still stops the run, and flags_seen in the trailer still
     * reports every flag raised. Only the abort changes. */
    if (ADAPTIVE_MODE == 0 || ADAPTIVE_MODE == 1)
        cert_flags &= ~(uint32_t)(CFT_FLAG_INVALID | CFT_FLAG_DIVBYZERO);

    read_problem(problem);
    /* the problem's active line, through the engine's own N_active - the
     * drop-in's, which reb_integrator_cft.c sets every step - before
     * alloc_state() builds the rows from it */
    if (prob_active >= 0){ eng_active = (size_t)prob_active; eng_tptype = 0; }
    if (zonal_on) zonal_ready();   /* the zonal term's constants, and its refusals, before anything is issued */
    make_constants(tol_shift, quiet);
    alloc_state();
    /* After alloc_state: the broadcast is NMAX wide and NMAX is not
     * known until the pair count is. A decimal or an exact hex float,
     * like --dt and --epsilon. */
    if (soft_txt){
        V t = from_text(soft_txt, is_hex_text(soft_txt));
        V q = valloc(1);
        vmul(q, t, t, 1);
        vbcast(SOFT2, q, NMAX);
        free(t); free(q);
    }
    if (mindt_txt){
        V t = from_text(mindt_txt, is_hex_text(mindt_txt));
        vbcast(SMINDT, t, NMAX);
        free(t);
    }

    /* dt and epsilon from their decimal text, correctly rounded in the
     * format - at binary64 the same bits a C literal would be - or from
     * a hex float, which is exact (a record's own dt0 fed back in) */
    EPS = from_text(eps_txt, is_hex_text(eps_txt));
    EPS5040 = valloc(1); vmul(EPS5040, EPS, K5040, 1);
    adaptive = s_lt(K0, EPS);
    if (dt_file){
        if (adaptive) die("--dt-file prescribes every step; it needs --epsilon 0");
        read_dt_file(dt_file, steps);
        if (att_ok && E != 1)
            die("--dt-file %s is an attempts record, which is one system's attempts; replay a system of an ensemble with --member",
                dt_file);
        for (size_t s = 0; s < E; s++) vcopy(E(SDT, s), dtlist[0], 1);
    }else{
        V s0 = from_text(dt_txt, is_hex_text(dt_txt));
        for (size_t s = 0; s < E; s++) vcopy(E(SDT, s), s0, 1);
        free(s0);
    }
    bcast_sys(DTB, SDT);
    /* --run-key: this run's key, as its corrector schedule's `# run` line and
     * its attempts record's would hold it, from the same sched_key() as
     * below. Nothing is integrated and no output file is opened; the problem
     * and any dt file have been read, as the key needs them. It is how a
     * tool re-keys a schedule without a copy of the key's hash (ROUND4.md,
     * P3). */
    if (do_key){
        char key[1536];
        sched_key(key, sizeof key, steps, sample, tol_shift);
        printf("%s\n", key);
        cft_close(dev);
        return 0;
    }
    if (dt_out_path){ if (E != 1) die("--dt-out records one system's steps; use --member"); dt_out = fopen(dt_out_path, "w"); if (!dt_out){ perror(dt_out_path); exit(2); } }
    if (att_out_path){
        if (E != 1) die("--attempts-out records one system's attempts; use --member");
        if (!(att_out = fopen(att_out_path, "w"))){ perror(att_out_path); exit(2); }
    }
    use_ens_predict = engine_program && E > 1 && adaptive;
    if (engine_program) load_programs();
    if (do_dump) dump_constants();
    vcopy(x, X0, N3); vcopy(v, V0, N3);
    vzero(csx, N3); vzero(csv, N3);
    vzero(SDTLAST, E); vzero(STPLAIN, E); vzero(STHI, E); vzero(STLO, E);
    vzero(gcs, N3);
    for (int m = 0; m < 7; m++){ vzero(g[m], N3); vzero(b[m], N3); vzero(e[m], N3); vzero(csb[m], N3); vzero(er[m], N3); vzero(br[m], N3); }
    if (iters_out || iters_in || att_out){
        char key[1536];
        sched_key(key, sizeof key, steps, sample, tol_shift);
        if (iters_out || iters_in) sched_open(iters_out, iters_in, key, quiet);
        /* the attempts record names the run it was written by, as a
         * schedule does, so a tool can hold the two to one run */
        if (att_out)
            fprintf(att_out, ATT_MAGIC "\n# run %s\n# a line a step attempt, in the order they were tried: the dt it tried, "
                    "then a where it was accepted or r where it was rejected; the last line is the dt the run takes next, "
                    "then next\n", key);
    }

    if (E == 1) printf("# cft-rebound ias15 record v1\n");
    else        printf("# cft-rebound ias15 ensemble record v1\n");
    printf("# program=cft impl=libcft-%u.%u format=%s backend=%s problem=%s",
           (unsigned)(cft_abi_version() >> 16), (unsigned)(cft_abi_version() & 0xffff), cft_format_name(F),
           artifact ? artifact : "software", problem_name);
    if (E > 1) printf(" E=%zu", E);
    printf(" N=%zu steps=%ld sample=%ld cs=%s arith=%s engine=%s pc_tol_shift=%d max_iter=%d",
           N, steps, sample, cs_augmented ? "augmented" : "kahan",
           arith_fma ? "fma" : "rebound", engine_program ? "program" : "loop", tol_shift, max_iter);
    if (member >= 0) printf(" member=%d system=%s", member, sys_names[0]);
    if (dt_file) printf(" dt_file=%s", dt_file);
    printf("\n");
    /* The producer's own word on what it ran on. It gets its own line so
     * that tools/check_records.py, which reads `# program=` back as the
     * run's arguments, never sees it. hw/'s normalisers drop it with the
     * `# route` lines. Its words are the drop-in's state->identity, byte
     * for byte, from the one function that formats both
     * (ias15_engine_identity(); tools/check_version.py holds the two
     * equal), and they begin with this tree's version. */
    {
        const char *id = ias15_engine_identity(NULL);
        if (!id) die("the identity was not formatted at open");
        printf("# identity %s\n", id);
    }
    printf("# dt0="); puthex(E(SDT, 0)); printf(" epsilon="); puthex(EPS); printf(" G="); puthex(G); printf(" pc_tol="); puthex(TOL); printf("\n");
    /* only for a problem that has the line, so no older record moves */
    if (prob_active >= 0)
        printf("# active %ld of %zu bodies a system: %zu pairs a force evaluation, a system\n", prob_active, N, scat_pairs);
    if (zonal_on) zonal_record();
    if (E == 1){
        for (size_t i = 0; i < N; i++){ printf("# body %zu %s m=", i, body_names[i]); puthex(E(mass, i)); printf("\n"); }
        printf("# columns: sample step t dt_next dt_last E then per body x y z vx vy vz ; then exact-time pair t_hi t_lo\n");
    }else{
        for (size_t s = 0; s < E; s++){
            printf("# system %zu %s\n", s, sys_names[s]);
            for (size_t i = 0; i < N; i++){ printf("# body %zu %s m=", i, body_names[s * N + i]); puthex(E(mass, s * N + i)); printf("\n"); }
        }
        printf("# columns: system s sample step t dt_next dt_last E then per body x y z vx vy vz ; then exact-time pair t_hi t_lo\n");
    }

    V Eo = valloc(E);
    clock_t c0 = clock(); double w0 = now_s();
    long k = 0, blocks_done = 0;
    while (1){
        energy_all(Eo);
        for (size_t s = 0; s < E; s++){
            if (E > 1) printf("system %zu ", s);
            printf("sample %ld %ld", k, done[s]);
            puthex(E(STPLAIN, s)); puthex(E(SDT, s)); puthex(E(SDTLAST, s)); puthex(E(Eo, s));
            for (size_t i = L * s; i < L * (s + 1); i += 3){ puthex(E(x, i)); puthex(E(x, i + 1)); puthex(E(x, i + 2)); puthex(E(v, i)); puthex(E(v, i + 1)); puthex(E(v, i + 2)); }
            printf(" |"); puthex(E(STHI, s)); puthex(E(STLO, s));
            printf("\n");
        }
        fflush(stdout);
        if (blocks_done >= steps) break;
        long todo = sample; if (blocks_done + todo > steps) todo = steps - blocks_done;
        long target = blocks_done + todo;
        while (1){
            int need = 0;
            for (size_t s = 0; s < E; s++){ active[s] = done[s] < target; need |= active[s]; }
            if (!need) break;
            step_attempt();
        }
        blocks_done = target;
        k++;
    }
    sched_close();
    double secs = (double)(clock() - c0) / CLOCKS_PER_SEC;
    long rej_all = 0, mx_all = 0, att_all = 0; unsigned long long pc_all = 0; int pcmax_all = 0;
    for (size_t s = 0; s < E; s++){
        rej_all += rejected[s]; mx_all += max_exceeded[s]; att_all += done[s] + rejected[s]; pc_all += pc_total[s];
        if (pc_max[s] > pcmax_all) pcmax_all = pc_max[s];
        if (E > 1)
            printf("# system %zu steps_done=%ld iterations_max_exceeded=%ld steps_rejected=%ld mean_pc_iterations=%.3f max_pc_iterations=%d\n",
                   s, done[s], max_exceeded[s], rejected[s],
                   done[s] + rejected[s] ? (double)pc_total[s] / (double)(done[s] + rejected[s]) : 0.0, pc_max[s]);
    }
    printf("# steps_done=%ld iterations_max_exceeded=%ld steps_rejected=%ld mean_pc_iterations=%.3f max_pc_iterations=%d flags_seen=0x%02x calls=%llu divsqrt_calls=%llu seconds=%.3f steps_per_s=%.2f",
           done[0], mx_all, rej_all,
           att_all ? (double)pc_all / (double)att_all : 0.0, pcmax_all,
           flags_union, ncalls, ncalls_divsqrt, secs, secs > 0 ? done[0] / secs : 0.0);
    t_wall = now_s() - w0;
    for (size_t k = 0; k < sizeof trailer_keys / sizeof trailer_keys[0]; k++){
        if (trailer_keys[k].ull) printf(" %s=%llu", trailer_keys[k].key, *trailer_keys[k].ull);
        else printf(" %s=%.3f", trailer_keys[k].key, *trailer_keys[k].dbl);
    }
    if (E > 1) printf(" E=%zu system_steps_per_s=%.2f pc_lane_efficiency=%.3f", E, secs > 0 ? (double)done[0] * (double)E / secs : 0.0,
                      pc_lane_max ? (double)pc_lane_sum / (double)pc_lane_max : 0.0);
    printf("\n");
    for (int r = 0; r < N_ROUTES; r++)
        printf("# route %s=%s by=%s calls=%llu fallbacks=%llu\n", route_def[r].name,
               route_on[r] ? "on" : "off", route_by[r], route_calls[r], route_fallbacks[r]);
    if (!quiet) fprintf(stderr, "done: %ld steps%s, %llu library calls, %.1f s, flags 0x%02x\n", done[0], E > 1 ? " per system" : "", ncalls, secs, flags_union);
    if (dt_out){
        /* the step the run would take next, so that a replay of this
         * file forms the same final prediction ratio and reports the
         * same dt_next: steps + 1 lines in all */
        char buf[160]; size_t len = 0; cft_to_hex_char(dev, F, E(SDT, 0), buf, sizeof buf, &len); fprintf(dt_out, "%s\n", buf);
        fclose(dt_out);
    }
    if (att_out){
        /* the step the run would take next, which a replay of the record
         * reports as its last dt_next; it ends the record */
        char buf[160]; size_t len = 0; cft_to_hex_char(dev, F, E(SDT, 0), buf, sizeof buf, &len);
        fprintf(att_out, "%s next\n", buf);
        if (fclose(att_out)) die("--attempts-out: the attempts record could not be written");
    }
    cft_close(dev);
    return 0;
}
#endif /* !IAS15_CFT_LIBRARY */

#ifdef IAS15_CFT_LIBRARY
/* ==================================================================== */
/* The engine, as a library: everything above, driven by a caller that   */
/* holds the particles rather than by a problem file.                    */
/*                                                                       */
/* src/reb_integrator_cft.c is that caller. Nothing below issues a       */
/* floating-point operation of its own: promotion and rounding are       */
/* cft_convert (5.4.2), and one step is exactly the step_attempt() above */
/* repeated until the step is accepted, which is what REBOUND's          */
/* reb_integrator_ias15_step does with reb_integrator_ias15_step_try.    */
/*                                                                       */
/* ONE ENGINE PER PROCESS. Every buffer above is a file-scope static, so */
/* two simulations cannot use this integrator at the same time; the shim */
/* detects that and refuses.                                             */
/* ==================================================================== */
#include "ias15_engine.h"

static int   eng_open;
static size_t eng_cap;          /* bodies the allocation can reach */
static int   eng_have_eps;
static uint64_t eng_digest;

static void eng_promote(V d, const double *s, size_t n){
    if (!n) return;
    if (F == CFT_FP64){ memcpy(d, s, n * ESZ); return; }   /* the same bits, no operation */
    uint32_t fl = 0;
    cft_status st = cft_convert(dev, CFT_FP64, F, CFT_RNE, s, d, n, &fl);
    if (st != CFT_OK) die("convert to %s: %s", cft_format_name(F), cft_strerror(st));
    /* widening is exact and silent (754-2019 5.4.2); nothing to record */
}
static void eng_round(double *d, const V s, size_t n){
    if (!n) return;
    if (F == CFT_FP64){ memcpy(d, s, n * ESZ); return; }
    uint32_t fl = 0;
    cft_status st = cft_convert(dev, F, CFT_FP64, CFT_RNE, s, d, n, &fl);
    if (st != CFT_OK) die("convert from %s: %s", cft_format_name(F), cft_strerror(st));
    /* narrowing to the binary64 VIEW rounds and may be inexact by
     * construction; that is the point of the view and is not a
     * certificate failure, so its flags are deliberately not ORed into
     * flags_union. */
}

int ias15_engine_open(int fmt, const char *artifact){
    if (eng_open) return -1;
    switch (fmt){
        case CFT_FP64:  F = CFT_FP64;  FI = 0; break;
        case CFT_FP128: F = CFT_FP128; FI = 1; break;
        case CFT_FP256: F = CFT_FP256; FI = 2; break;
        default: return -2;
    }
    ESZ = cft_format_size(F);
    eng_err[0] = 0;
    if (cft_open(artifact, 0, &dev) != CFT_OK) return -3;
    if (engine_check_format(artifact)){
        /* The device is real and lacks the format: close it, say so in
         * ias15_engine_error(), and let the caller refuse by name. */
        cft_close(dev); dev = NULL;
        return -4;
    }
    /* The door's routes, decided as the program decides them. A route
     * forced on against a device without its bit is refused in the same
     * way as an absent format, with its own sentence in
     * ias15_engine_error(). */
    if (engine_routes(artifact)){
        cft_close(dev); dev = NULL;
        return -4;
    }
    /* and the program the corrector's exit test runs on the device, which
     * a device that publishes the route's bit may still refuse (pc_error) */
    if (corrector_open(artifact)){
        cft_close(dev); dev = NULL;
        return -4;
    }
    engine_identity();
    /* A REBOUND user's process must not be killed by an underflow that
     * REBOUND's own IAS15 would have taken silently. The flags are still
     * accumulated and readable through ias15_engine_flags(). */
    flag_abort = 0;
    eng_open = 1;
    return 0;
}

int ias15_engine_is_open(void){ return eng_open; }
const char *ias15_engine_error(void){ return eng_err; }
int ias15_engine_format(void){ return (int)F; }
size_t ias15_engine_capacity(void){ return eng_cap; }
uint32_t ias15_engine_flags(void){ return flags_union; }
unsigned long long ias15_engine_calls(void){ return ncalls; }
uint64_t ias15_engine_constants_digest(void){ return eng_digest; }

/* What the producer says it ran on is ias15_engine_identity()'s, below:
 * the build id and the image's digest went into the one formatter in
 * round 6 (R1), and the two getters that handed them out one at a time
 * went in R7, with nothing left calling them. */
/* Which route each of the door's families took, and how often, so that
 * the library half's gates can see a fallback as the program's trailer
 * does (V0, 2026-10-31). Returns -1 past the last route. */
int ias15_engine_route(int r, struct ias15_engine_route *out){
    if (r < 0 || r >= N_ROUTES) return -1;
    out->name = route_def[r].name;
    out->on = route_on[r];
    out->by = route_by[r] ? route_by[r] : "unopened";
    out->calls = route_calls[r];
    out->fallbacks = route_fallbacks[r];
    return 0;
}
unsigned long long ias15_engine_max_exceeded(void){ return eng_open && max_exceeded ? (unsigned long long)max_exceeded[0] : 0; }

/* A 64-bit FNV-STYLE hash over the exact bytes of the derived
 * Gauss-Radau arrays at this format: what the run actually used, not
 * what a table says it used.
 *
 * FNV-style and not FNV-1a, which this comment used to claim. The
 * prime is FNV's 1099511628211; the offset basis is NOT - FNV-1a's is
 * 14695981039346656037 and the seed below has its last decimal digit
 * missing. Found by a verifier, and left alone deliberately: the value
 * is archived as cft_constants_digest, so correcting the seed would
 * change every digest a stored archive carries, to no end. Nothing
 * here ever compares against an independent implementation - the
 * digest's whole job is to match itself across a save and a load. So
 * the name is what was wrong, not the number.
 *
 * The seed lives in src/ias15_limits.h because it is now needed in two
 * files, and a constant written twice is a constant that drifts. */
static uint64_t digest_constants(void){
    uint64_t h = CFT_DIGEST_SEED;
    V sets[4 + 8 + 28 + 21 + 21];
    size_t n = 0;
    for (int i = 0; i < 8;  i++) sets[n++] = KH[i];
    for (int i = 0; i < 28; i++) sets[n++] = KRR[i];
    for (int i = 0; i < 21; i++) sets[n++] = KC[i];
    for (int i = 0; i < 21; i++) sets[n++] = KD[i];
    for (size_t k = 0; k < n; k++)
        for (size_t j = 0; j < ESZ; j++){ h ^= sets[k][j]; h *= 1099511628211ULL; }
    return h;
}

int ias15_engine_alloc(size_t n_cap, int max_iter_, int arith_fma_, int cs_aug, int tol_shift, int quiet){
    if (!eng_open || eng_cap) return -1;
    if (n_cap < 1) return -2;
    /* No engine_program here: the program engine's path is the
     * standalone program's alone and is compiled out of this half. */
    max_iter = max_iter_; arith_fma = arith_fma_; cs_augmented = cs_aug;
    /* size everything for n_cap bodies, one system */
    E = 1; N = n_cap; NB = n_cap; N3 = 3 * NB; L = 3 * N;
    PS = N * (N - 1) / 2; P = E * PS;
    NMAX = N3 > P ? N3 : P; if (NMAX < 8) NMAX = 8;
    mass = valloc(NB);
    G = valloc(NMAX);
    SOFT2 = valloc(NMAX); vzero(SOFT2, NMAX);
    SMINDT = valloc(NMAX); vzero(SMINDT, NMAX);
    body_names = calloc(NB, sizeof *body_names);
    sys_names = calloc(E, sizeof *sys_names);
    if (!body_names || !sys_names) die("out of memory");
    make_constants(tol_shift, quiet);       /* scalars here are still one element */
    eng_digest = digest_constants();
    cap_elems = NMAX;                       /* from here on nothing is smaller */
    alloc_state();
    vzero(csx, N3); vzero(csv, N3); vzero(gcs, N3);
    vzero(SDT, E); vzero(SDTLAST, E); vzero(STPLAIN, E); vzero(STHI, E); vzero(STLO, E);
    for (int m = 0; m < 7; m++){ vzero(g[m], N3); vzero(b[m], N3); vzero(e[m], N3); vzero(csb[m], N3); vzero(er[m], N3); vzero(br[m], N3); }
    vzero(x, N3); vzero(v, N3); vzero(a, N3);
    eng_cap = n_cap;
    return 0;
}


/* ---- REBOUND's body-count change, which is a re-reading, not a move --
 *
 * REBOUND's seven coefficient levels share ONE flat allocation that
 * dpcast() slices at the CURRENT 3N on every step - p[m] = dp + m*N3,
 * integrator_ias15.c:217. So when the count changes below the
 * high-water mark, where reb_integrator_ias15_alloc() does not
 * reallocate, the buffer is left alone and every level above 0 is read
 * at an offset that moved. Measured against a merge from three bodies
 * to two: level 0 is unchanged, and REBOUND's b[1][3] is bit for bit
 * what its level 1 element 0 becomes - every level displaced by
 * old_N3 - new_N3, level 1 reading the tail of level 0 and so on up.
 *
 * Each level is its own allocation here, so the reading has to be
 * performed. Through a flat shadow, for two reasons. In place is wrong:
 * at 9 -> 6, level 2's element 0 is flat index 12, which is level 1's
 * element 3, already overwritten. And the shadow keeps the tail above
 * the live region that a shrink leaves behind - the part of REBOUND's
 * buffer no stride reaches while the count is small, and that a regrow
 * under the mark reads straight back.
 *
 * Only for a caller reproducing REBOUND. ias15_engine_remove_body() is
 * the other half of the choice: shift, and keep each survivor its own
 * polynomial. */
static V alias_flat[6];
static size_t alias_flat_n;

/* The live region of the shadow, in elements: REBOUND's realloc_dp7
 * zeroes all 7*N3 of a newly grown buffer, and reset_state is called on
 * exactly the grow that triggers it. */
static void alias_zero(size_t n3){
    for (int f = 0; f < 6; f++)
        if (alias_flat[f]) vzero(alias_flat[f], 7 * n3 < alias_flat_n ? 7 * n3 : alias_flat_n);
}

/* The shadow, allocated at its full extent the first time anything
 * needs it. Factored out of alias_resize() unchanged so that
 * ias15_engine_alias_view() can hand the same buffers to the archive;
 * the allocation, its size and the zero it starts from are exactly what
 * alias_resize() did inline. */
static void alias_need(void){
    if (alias_flat[0] || !eng_cap) return;
    alias_flat_n = 7 * 3 * eng_cap;         /* valloc is calloc: REBOUND's buffer starts zeroed */
    for (int f = 0; f < 6; f++) alias_flat[f] = valloc(alias_flat_n);
}

void ias15_engine_alias_view(struct ias15_engine_alias_view *o, int create){
    memset(o, 0, sizeof *o);
    if (create) alias_need();
    if (!alias_flat[0]) return;             /* never resized, or not allocated yet */
    for (int f = 0; f < 6; f++) o->flat[f] = alias_flat[f];
    o->n_elem = alias_flat_n;
    o->elem_size = ESZ;
}

void ias15_engine_alias_resize(size_t n_new){
    if (E != 1 || !eng_cap) return;         /* REBOUND has no ensembles */
    if (n_new < 1 || n_new > eng_cap) return;
    const size_t s_old = N3, s_new = 3 * n_new;
    if (s_new == s_old) return;
    V *fam[6] = { g, b, e, csb, er, br };
    alias_need();
    for (int f = 0; f < 6; f++){
        for (int m = 0; m < 7; m++) vcopy(E(alias_flat[f], (size_t)m * s_old), fam[f][m], s_old);
        for (int m = 0; m < 7; m++) vcopy(fam[f][m], E(alias_flat[f], (size_t)m * s_new), s_new);
    }
}

/* The IAS15 state proper, zeroed. Called when the body count changes:
 * b, e and the compensations describe a particle set that no longer
 * exists, and REBOUND's own integrators discard them for the same
 * reason. */
void ias15_engine_reset_state(void){
    alias_zero(N3);                     /* realloc_dp7 zeroes the whole flat array */
    vzero(csx, N3); vzero(csv, N3); vzero(csa0, N3); vzero(gcs, N3); vzero(at, N3);
    for (int m = 0; m < 7; m++){ vzero(g[m], N3); vzero(b[m], N3); vzero(e[m], N3); vzero(csb[m], N3); vzero(er[m], N3); vzero(br[m], N3); }
    done[0] = 0; rejected[0] = 0; max_exceeded[0] = 0; pc_total[0] = 0; pc_max[0] = 0;
}

int ias15_engine_set_bodies(size_t n){
    if (!eng_cap) return -1;
    if (n > eng_cap) return -2;             /* the caller must reserve more and start again */
    if (n < 1) return -3;
    N = n; NB = n; N3 = 3 * NB; L = 3 * N;
    PS = N * (N - 1) / 2; P = E * PS;
    size_t l = 0;
    for (size_t s = 0; s < E; s++)
        for (size_t i = 1; i < N; i++) for (size_t j = 0; j < i; j++){ pair_i[l] = s * N + i; pair_j[l] = s * N + j; l++; }
    build_scatter();                        /* the rows depend on N too */
    /* DTB is every lane's copy of its system's step (bcast_sys), refreshed
     * at the end of each step over the lanes that step had. Lanes a larger
     * count adds held whatever they held, and the next step's predictor
     * reads them, so the copy is made again over the new count. Every lane
     * that already existed holds SDT, so this moves none of them; a caller
     * that puts a new step afterwards, as every binding and every count
     * change at accurate = 0 does, overwrites it the same way. Until round
     * 6 nothing grew the count without putting a step after it; an add at
     * accurate = 1 keeps the step (R7, item 15), and its new body was
     * predicted with a stale step (MEASURED: its run left the reference at
     * the first step). */
    if (DTB && SDT) bcast_sys(DTB, SDT);
    return 0;
}

/* REBOUND's three gravity restrictions, which are settings of the SUM
 * and not of the particles: how many of them are active, whether the
 * inactive ones pull back, and which pairs are dropped outright. All
 * three reach gravity through one table, so they are set together and
 * the table is rebuilt once.
 *
 *   n_active            r->N_active; (size_t)-1, REBOUND's SIZE_MAX
 *                       default, means every particle. Clamped to N.
 *   testparticle_type   r->testparticle_type: 0, the inactive ones do
 *                       not pull on the active ones; 1, they do.
 *   ignore_terms        r->gravity_ignore_terms: 0 NONE,
 *                       1 BETWEEN_0_AND_1, 2 INVOLVING_0.
 *
 * REBOUND's own IAS15 writes NONE over gravity_ignore_terms at the top
 * of every step (integrator_ias15.c:875), so a caller reproducing IAS15
 * will only ever pass 0 here; the argument exists because the value is
 * READ from the simulation rather than assumed, and because gravity's
 * job is to be gravity.
 *
 * Cheap to call every step: it returns without touching anything when
 * nothing changed, which is the common case. Returns 0, or -1 if the
 * engine has not been allocated. */
int ias15_engine_set_active(size_t n_active, int testparticle_type, int ignore_terms){
    if (!eng_cap) return -1;
    if (ignore_terms != IGN_NONE && ignore_terms != IGN_BETWEEN_0_AND_1 &&
        ignore_terms != IGN_INVOLVING_0) return -2;
    if (n_active == eng_active && testparticle_type == eng_tptype &&
        ignore_terms == eng_ignore) return 0;
    eng_active = n_active;
    eng_tptype = testparticle_type;
    eng_ignore = ignore_terms;
    build_scatter();
    return 0;
}

/* One gravity evaluation over the x, the masses and the restrictions the
 * engine holds now, leaving the answer where ias15_engine_get_a_f64()
 * reads it. Not part of a step: it exists so that a gate can put the
 * port's gravity beside REBOUND's own
 * reb_gravity_basic_calculate_acceleration() for one configuration at a
 * time, which is the only way to reach a setting REBOUND's IAS15
 * overwrites before it ever reaches gravity. */
void ias15_engine_gravity(void){ if (eng_cap) gravity(); }

int ias15_engine_set_epsilon_f64(double eps){
    if (!eng_cap) return -1;
    if (!EPS){ EPS = valloc(1); EPS5040 = valloc(1); }
    eng_promote(EPS, &eps, 1);
    vmul(EPS5040, EPS, K5040, 1);
    adaptive = s_lt(K0, EPS);
    s7_stale = 1;                           /* sqrt7(epsilon 5040) must be derived again */
    eng_have_eps = 1;
    return 0;
}
void ias15_engine_set_max_iter(int n){ max_iter = n; }
void ias15_engine_set_arith_fma(int on){ arith_fma = on; }
int ias15_engine_adaptive(void){ return adaptive; }

void ias15_engine_set_G_f64(double g_){
    V s = valloc(1); eng_promote(s, &g_, 1); vbcast(G, s, NMAX); free(s);
}

/* 0 = INDIVIDUAL, 1 = GLOBAL, 2 = PRS23, 3 = AARSETH85: all four of
 * REBOUND's, all implemented. A number outside 0..3 is refused by the
 * caller - main() for the standalone program, the adaptive_mode row in
 * src/cft_supported.c for both entry points - and this only records it. */
void ias15_engine_set_adaptive_mode(int mode){ ADAPTIVE_MODE = mode; }

/* Remove one body from the wide state, shifting every vector down.
 *
 * The alternative - and the default - is REBOUND's: shift nothing and
 * let each survivor inherit its neighbour's polynomial. This is what
 * cft_ias15_state.accurate asks for instead, and it is deliberately
 * NOT what REBOUND computes.
 *
 * Returns 0, or non-zero if the request cannot be honoured. */
int ias15_engine_remove_body(size_t index){
    if (E != 1) return 1;              /* an ensemble's pair list is shared */
    size_t n = NB;                      /* bodies, with E == 1 */
    if (index >= n || n == 0) return 2;
    size_t tail = n - index - 1;        /* bodies above the removed one */
    if (tail){
        size_t dst = 3 * index, src = 3 * (index + 1), cnt = 3 * tail;
        V all[] = { x, v, a, at, x0, v0, a0, csx, csv, csa0 };
        for (size_t k = 0; k < sizeof all / sizeof *all; k++)
            memmove(E(all[k], dst), E(all[k], src), cnt * ESZ);
        for (int m = 0; m < 7; m++){
            V arr[] = { g[m], b[m], e[m], csb[m], er[m], br[m] };
            for (size_t k = 0; k < sizeof arr / sizeof *arr; k++)
                memmove(E(arr[k], dst), E(arr[k], src), cnt * ESZ);
        }
    }
    /* The vacated top body is left as it is: set_bodies() shortens the
     * run and nothing reads past it. Zeroing would cost a pass over the
     * state to no effect. */
    return 0;
}

/* REBOUND's ias15->min_dt: a floor on |dt|, 0 to disable, which is
 * REBOUND's own default and the value every gate here runs. */
void ias15_engine_set_min_dt_f64(double m_){
    V s = valloc(1); eng_promote(s, &m_, 1); vbcast(SMINDT, s, NMAX); free(s);
}

/* softening SQUARED, taken in the run's format. At binary64 that is
 * REBOUND's own fl64(s*s); above it, the more accurate square, which
 * is what a caller asking for a wide format is asking for. */
void ias15_engine_set_softening_f64(double s_){
    V a = valloc(1), b = valloc(1);
    eng_promote(a, &s_, 1);
    vmul(b, a, a, 1);
    vbcast(SOFT2, b, NMAX);
    free(a); free(b);
}

void ias15_engine_set_masses_f64(const double *m){
    eng_promote(mass, m, NB);
    for (size_t l = 0; l < P; l++){ memcpy(E(pmi, l), E(mass, pair_i[l]), ESZ); memcpy(E(pmj, l), E(mass, pair_j[l]), ESZ); }
}

void ias15_engine_put_xv_f64(const double *xs, const double *vs){ eng_promote(x, xs, N3); eng_promote(v, vs, N3); }

/* THE COMPONENTS THAT CHANGED, AND NO OTHER (round 6, R7, item 15).
 * xs and vs are r->particles' coordinates now; x_view and v_view are the
 * binary64 view this engine last handed out. A component whose bits are
 * the view's keeps its wide value; one that differs is promoted from what
 * it now is. Until 1.0 the shim promoted the whole of x and v whenever one
 * component differed, so one edit between steps - a merge's survivor, a
 * pre_timestep_modifications callback, a user's write - rebuilt every
 * body's x and v from binary64 at a wide format (VR3 MEASURED the cost of
 * a merge: 7.8e-18 relative in a body that took no part, 4.0e-15 after
 * 512 steps). One promotion a vector, into scratch, and then a copy of the
 * elements that changed: each libcft call is a launch on a device.
 * At binary64 the view IS the wide state, so the whole copy is the same
 * bits and is what is done. */
static V XVW;
void ias15_engine_put_xv_changed_f64(const double *xs, const double *x_view,
                                     const double *vs, const double *v_view){
    if (F == CFT_FP64){ ias15_engine_put_xv_f64(xs, vs); return; }
    if (!XVW) XVW = valloc(N3);
    eng_promote(XVW, xs, N3);
    for (size_t k = 0; k < N3; k++)
        if (memcmp(&xs[k], &x_view[k], sizeof(double)) != 0) memcpy(E(x, k), E(XVW, k), ESZ);
    eng_promote(XVW, vs, N3);
    for (size_t k = 0; k < N3; k++)
        if (memcmp(&vs[k], &v_view[k], sizeof(double)) != 0) memcpy(E(v, k), E(XVW, k), ESZ);
}

/* ADD ONE BODY to the wide state at index, leaving every other body as it
 * is (round 6, R7, item 15): the opposite of what REBOUND's add does to
 * IAS15, and so, like ias15_engine_remove_body(), only for a caller that
 * has asked for accuracy over equivalence (cft_ias15_state.accurate = 1).
 *
 * Every per-body vector's slot at index starts at zero - the polynomial,
 * the compensations, the step's start copies - and x and v are the
 * promotion of what was added. Below the high-water mark the slot would
 * otherwise hold what the last removal left there: the old top body's
 * values, which ias15_engine_remove_body()'s shift duplicates rather than
 * clears (R7 MEASURED, b4df656: a new body after a removal started with
 * that body's polynomial, 90 of 90 components). Past the mark REBOUND
 * zeroes every body (realloc_dp7), and this zeroes the new one only.
 *
 * The engine's live count follows REBOUND's at once, so that a removal
 * before the next step shifts the new body with the rest. Returns 0, or
 * non-zero (nothing changed) for an ensemble or an index past the
 * allocation. */
int ias15_engine_add_body(size_t index, const double xs[3], const double vs[3]){
    if (E != 1) return 1;              /* an ensemble's pair list is shared */
    if (!eng_cap || index >= eng_cap) return 2;
    for (size_t k = 0; k < NSLICE; k++) vzero(E(slice_ptr[k], 3 * index), 3);
    vzero(E(gcs, 3 * index), 3);
    eng_promote(E(x, 3 * index), xs, 3);
    eng_promote(E(v, 3 * index), vs, 3);
    if (index + 1 > NB) return ias15_engine_set_bodies(index + 1) ? 3 : 0;
    return 0;
}
void ias15_engine_get_xv_f64(double *xs, double *vs){ eng_round(xs, x, N3); eng_round(vs, v, N3); }
void ias15_engine_get_a_f64(double *as){ eng_round(as, a, N3); }
void ias15_engine_put_dt_f64(double dt){ eng_promote(SDT, &dt, 1); bcast_sys(DTB, SDT); }
void ias15_engine_put_dt_last_f64(double dtl){ eng_promote(SDTLAST, &dtl, 1); }
double ias15_engine_get_dt_f64(void){ double d; eng_round(&d, SDT, 1); return d; }
double ias15_engine_get_dt_last_f64(void){ double d; eng_round(&d, SDTLAST, 1); return d; }
void ias15_engine_put_dt_wide(const unsigned char *dt){ memcpy(SDT, dt, ESZ); bcast_sys(DTB, SDT); }
void ias15_engine_put_dt_last_wide(const unsigned char *dtl){ memcpy(SDTLAST, dtl, ESZ); }
void ias15_engine_put_t_f64(double t){ eng_promote(STPLAIN, &t, 1); vcopy(STHI, STPLAIN, 1); vzero(STLO, 1); }
double ias15_engine_get_t_f64(void){ double d; eng_round(&d, STPLAIN, 1); return d; }

/* One REBOUND step: attempts until one is accepted, exactly as
 * reb_integrator_ias15_step's `while(!step_try(...))`. Returns the
 * number of attempts; *dt_done_out is the step that was taken. */
long ias15_engine_step(double *dt_done_out){
    long attempts = 0;
    long before = done[0];
    active[0] = 1;
    while (done[0] == before){
        step_attempt();
        attempts++;
        if (attempts > 1000000) die("no step accepted in a million attempts");
    }
    if (dt_done_out) eng_round(dt_done_out, SDTDONE, 1);
    return attempts;
}

void ias15_engine_view(struct ias15_engine_view *o){
    memset(o, 0, sizeof *o);
    o->x = x; o->v = v; o->a = a; o->at = at;
    o->x0 = x0; o->v0 = v0; o->a0 = a0;
    o->csx = csx; o->csv = csv; o->csa0 = csa0;
    for (int m = 0; m < 7; m++){ o->g[m] = g[m]; o->b[m] = b[m]; o->e[m] = e[m]; o->csb[m] = csb[m]; o->er[m] = er[m]; o->br[m] = br[m]; }
    o->n_elem = N3;
    o->elem_size = ESZ;
    o->n_bodies = N;
    o->t = STPLAIN; o->t_hi = STHI; o->t_lo = STLO;
    o->dt = SDT; o->dt_last = SDTLAST;
}
#endif /* IAS15_CFT_LIBRARY */
