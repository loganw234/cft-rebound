/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * cft-rebound as a REBOUND drop-in.
 *
 * REBOUND accepts user-provided integrators through a public API, so
 * this is a registration and not a patch. A user writes their simulation
 * exactly as they do now and changes one line:
 *
 *     #include "cft_ias15.h"
 *     ...
 *     cft_ias15_register("ias15_cft");
 *     struct cft_ias15_state* st = reb_simulation_set_integrator(r, "ias15_cft");
 *     st->format = CFT_FP128;          // optional; the default is CFT_FP64
 *
 * Everything else in REBOUND - particles, outputs, callbacks, the
 * visualisation - keeps working, because none of it is replaced.
 *
 * THE DIVISION OF STATE. struct reb_particle holds double x, y, z, vx,
 * vy, vz and always will, so a wide integration cannot live in it:
 *
 *   - REBOUND's particles are the binary64 VIEW, correctly rounded from
 *     the wide state after every step;
 *   - the wide state is the integrator's own, in struct cft_ias15_state.
 *
 * At CFT_FP64 the two are the same bits and the view costs nothing,
 * which is what the equivalence gate (tools/check_dropin.c) checks: the
 * same program with "ias15" and with "ias15_cft" must agree on every
 * particle value bit for bit.
 *
 * WHAT IS REFUSED. The list is not here, because a list in a comment
 * is a list that drifts: it is cft_support_rows in src/cft_supported.c,
 * one row per capability, and both entry points walk it. This paragraph
 * says only which rows apply HERE, and every row names itself in a
 * REBOUND error message rather than computing something wrong.
 *
 * Of the simulation's settings the drop-in refuses: a custom gravity
 * routine, any gravity module but REB_GRAVITY_BASIC, ghost boxes,
 * non-trivial boundaries, r->map subsets, variational particles, MEGNO,
 * an N_active GREATER than r->N (REBOUND itself reads past the end of
 * r->particles there, so there is no behaviour to reproduce), and a
 * collision above CFT_FP64 when accurate = 0 - see `accurate` below for
 * why that one is conditional. Of the state's own settings: an
 * adaptive_mode that is not one of REBOUND's four, a format that is not
 * one of the three, a max_iter below 0 (0 itself means the default for
 * the format), an E other than 1 (an ensemble is E independent systems
 * and a reb_simulation is one, docs/ENSEMBLE.md), and arith_fma = 1
 * together with a velocity-dependent force routine (the fma_veldep row
 * says why).
 *
 * WHAT THIS PATH DOES AND THE SUBPROCESS API DOES NOT. Everything that
 * needs something running in THIS process between or during the steps:
 * r->additional_forces and velocity-dependent forces, called at every
 * Gauss-Radau node exactly where REBOUND's IAS15 calls them;
 * pre_/post_timestep_modifications; collisions, because REBOUND's own
 * driver runs the search between steps here; and attached ODE sets,
 * which reb_simulation_step() integrates itself for every integrator
 * whose name is not "bs". cft_rebound_check() refuses all of those
 * because it writes a problem file and runs a program in another
 * process, which can see none of them.
 *
 * Test particles (r->N_active with r->testparticle_type), non-zero
 * softening, a non-zero min_dt and all four adaptive_mode criteria are
 * computed here too, and were on the refusal list until 2026-09-11.
 *
 * The callback hooks are a capability this path has, not a check it is
 * missing. Above binary64, know what one that writes a coordinate costs.
 *
 * r->particles are binary64 and always will be, so a coordinate a
 * callback, a merge or the caller edits between steps is promoted into
 * the wide state from its binary64 value at the next step: that
 * component, and since 1.0 only that one (round 6, R7, item 15) - every
 * other component of every body keeps its wide value. Until 1.0 the
 * whole array was promoted again when one component changed, so at
 * CFT_FP256 a REBOUNDx operator that nudged one coordinate truncated the
 * entire state to binary64 on every step. Now it costs the coordinates
 * it writes: those are binary64 values from the write on.
 * r->gravity_custom was in this paragraph too until 2026-09-10 and
 * should not have been: the engine issues REBOUND's basic pairwise
 * gravity itself, so a custom routine would never be called and the run
 * would answer a different problem. It is refused now.
 *
 * r->N_odes was in that sentence as well, and that was wrong in the
 * other direction: attached ODE sets are neither ignored nor refused on
 * this path. reb_simulation_step() integrates them itself, with a
 * private Bulirsch-Stoer state, for every integrator whose name is not
 * "bs" - so under the drop-in they are integrated exactly as they are
 * under REBOUND's own ias15. Only the subprocess API refuses them.
 */
#ifndef CFT_IAS15_H
#define CFT_IAS15_H

/* What this header promises (round 6, R7, item 1): the state struct, the
 * provenance enum and cft_ias15_provenance_str(), cft_ias15_register(),
 * CFT_IAS15_INTEGRATOR_NAME, cft_ias15_get_state(), cft_ias15_configure(),
 * cft_ias15_format_code(), cft_ias15_default_max_iter(),
 * cft_ias15_reserve() and cft_ias15_set_artifact(). Everything else the
 * libraries export is unpromised plumbing. It includes rebound.h (REBOUND's
 * public set: rebound.h and its integrator_*.h, nothing else), libcft's
 * cft.h, and cft-rebound's version and limits; and from C++ too. */
#include <stddef.h>
#include <stdint.h>
#include "cft_rebound_reb.h"       /* rebound.h, so that C++ compiles and links it */
#include "cft.h"                   /* CFT_FP64, CFT_FP128, CFT_FP256 */
#include "cft_rebound_version.h"   /* CFT_REBOUND_VERSION, cft_rebound_version() */
#include "cft_rebound_limits.h"    /* CFT_REBOUND_MAX_BODIES */

struct reb_simulation;

#ifdef __cplusplus
extern "C" {
#endif

/* THE TWO NUMBERINGS OF THE FORMATS (round 6, R7, item 10). Everything
 * this header and cft_archive.h take or return as a format is libcft's
 * numbering - CFT_FP64 = 1, CFT_FP128 = 2, CFT_FP256 = 3 (cft.h) - and not
 * cft_rebound.h's enum cft_rebound_format, which counts 0, 1, 2. So
 * Python's `sim.integrator.cft_format = 2` is binary128, and an archive's
 * cft_format field stores this number. To go from the subprocess API's
 * numbering to this one, convert by name:
 * cft_ias15_format_code(cft_rebound_format_name(f)). */

/* --------------------------------------------------------------------
 * The state, as ROADMAP.md defines it.
 *
 * THREE KINDS OF MEMBER, and only the first is a caller's to write
 * (round 6, R7, item 1). The layout itself is the archive's contract and
 * only ever grows at the end:
 *   - SETTINGS, which a caller sets before the first step and may change
 *     between steps: epsilon, min_dt, adaptive_mode, format (before the
 *     first step only), max_iter, arith_fma and accurate;
 *   - REPORTS, which a caller may read: iterations_max_exceeded,
 *     provenance, identity and identity_bytes, cft_abi,
 *     constants_digest, n_elem and E;
 *   - THE ENGINE'S OWN, which the shim and a load write and a caller
 *     neither reads nor writes: every wide pointer (x, v, x0, v0, a0,
 *     csx, csv, csa0, g, b, e, br, er, csb), the high-water family
 *     (alias, alias_csx, alias_csv, hiwater_n_elem), the wide clock (t,
 *     t_hi, t_lo, dt, dt_last, clock_bytes), and everything appended for
 *     1.0 (the byte lengths and archive_version).
 *
 * This struct is the contract between the integrator (parcel A) and the
 * Simulationarchive support (parcel B): src/cft_ias15_fields.c writes
 * the descriptor list against these offsets with offsetof, so a field
 * may be added but the meaning of an existing one may not change under
 * an archive already written.
 *
 * ROADMAP.md's first version of this struct was wrong in one place and
 * both parcels inherited it: it had no x and v, so a checkpoint carried
 * the previous step's starting copy instead of the live coordinates and
 * silently truncated position and velocity to binary64 above binary64.
 * They are here now and the blob count is 50 (CFT_N_BLOBS in
 * src/cft_ias15_fields.h). docs/VALIDATION.md entry 25.
 *
 * W is the wide element width in bytes - cft_format_size(format), 8, 16
 * or 32. The byte blobs hold n_elem elements each; the seven-fold arrays
 * hold n_elem elements per level.
 * -------------------------------------------------------------------- */
struct cft_ias15_state {
    /* configuration, plain doubles, archived as REB_DOUBLE */
    double   epsilon;          /* as REBOUND's */
    double   min_dt;
    int      adaptive_mode;
    int      format;           /* CFT_FP64 | CFT_FP128 | CFT_FP256 */
    int      max_iter;         /* the corrector's pass cap. 0 means the
                                * default for this format, resolved on the
                                * first step and written back here; see
                                * cft_ias15_default_max_iter() */
    int      arith_fma;        /* 0 = REBOUND's roundings, 1 = the FMA form */
    int      accurate;         /* 0 (default) = be REBOUND, bit for bit, even
                                * where REBOUND is worse - across a particle
                                * removal too, where its seven coefficient
                                * levels are re-read at the new stride and
                                * mix (ias15_engine_alias_resize()). 1 =
                                * where this port can be more accurate than
                                * REBOUND, be so, and accept that the
                                * equivalence gate does not cover the
                                * affected step.
                                *
                                * A body-count change is what it governs, and
                                * only above binary64 does it change what is
                                * possible rather than what is chosen: there
                                * a removal or an add at 0 re-promotes every
                                * body from the binary64 r->particles and
                                * loses every wide tail, so a collision is
                                * refused. At 1 a removal shifts the wide
                                * state with the particles, so each survivor
                                * keeps its own polynomial, and an add
                                * (since 1.0) keeps every existing body's
                                * wide state and the wide clock and starts
                                * the new body from what was added and
                                * zeros; see ias15_engine_remove_body() and
                                * ias15_engine_add_body(). A merge keeps
                                * every body but the survivor, which is
                                * REBOUND's binary64 merge.
                                *
                                * A checkpoint saved between a count change
                                * and the next step - REBOUND's own snapshot
                                * after a step whose collision merged two
                                * bodies is one - resumes at either setting
                                * since 1.0 (round 6, R7, item 16): at 1 the
                                * hooks publish the changed state; at 0 a
                                * load takes the state at the count it was
                                * saved at, and the first step takes the
                                * change, as REBOUND's own resume does. */

    /* the wide state: byte blobs of n_elem elements of W bytes, 3N or
     * 3N*E elements. Archived as REB_POINTER byte fields since 1.0, each
     * counted by its own blob_bytes[] (appended below). */
    unsigned char *x, *v;                  /* the live coordinates: what a
                                            * restart continues FROM. x0/v0/a0
                                            * are the step's starting copy and
                                            * are refreshed from these at the
                                            * top of every step. */
    unsigned char *x0, *v0, *a0;      /* NOT the live position, velocity and
                                       * acceleration, whatever their names
                                       * suggest: step_attempt() sets these
                                       * FROM x/v at the top of a step, so
                                       * after a completed step x0 is the
                                       * PREVIOUS step's start. Calling them
                                       * "position, velocity, acceleration"
                                       * here is what made two parcels archive
                                       * them and not x/v - VALIDATION 25. */
    unsigned char *csx, *csv, *csa0;  /* compensated-summation carries */
    unsigned char *g[7], *b[7], *e[7], *br[7], *er[7], *csb[7];
    size_t   n_elem;           /* 3N, or 3NE for an ensemble */
    size_t   E;                /* ensemble members, 1 for a plain sim */

    /* what produced the wide bytes: the libcft ABI and the Gauss-Radau
     * constants. The library BUILD and the device image came later and
     * are `identity`, appended 2026-11-02 below. */
    char     cft_abi[16];      /* e.g. "0.11" */
    uint64_t constants_digest; /* the Gauss-Radau set the run used */

    /* ---- appended 2026-09-11 ---------------------------------------
     * APPEND ONLY. src/cft_ias15_fields.c points its descriptors at
     * these with offsetof and an archive already written names each
     * field by NAME, so a member may be added here but an existing one
     * may never be reordered, renamed or removed.
     *
     * ROADMAP.md's "What the collision work leaves open, across a
     * checkpoint" and PARCELS.md's P4 are the three gaps these close. */

    /* REBOUND's ias15->iterations_max_exceeded: how many times THIS
     * simulation's predictor-corrector loop ran out of passes
     * (integrator_ias15.c:394). Per-simulation and monotonic, so it is
     * accumulated as a DELTA from the engine's own counter, which is
     * process-global and which ias15_engine_reset_state() zeroes. The
     * shim fires REBOUND's warning off it at the same threshold and,
     * as REBOUND does, exactly once - on the increment that reaches
     * ten, so a restart above ten never fires it again. */
    uint64_t iterations_max_exceeded;

    /* THE HIGH-WATER MARK, and everything that lives above the live
     * region because of it.
     *
     * REBOUND's reb_integrator_ias15_alloc() reallocates only when 3N
     * exceeds N_allocated, so a shrink leaves every array at its old
     * length with its old contents, and a regrow under the mark reads
     * those contents straight back. Two kinds of array are affected:
     *
     *  - the six seven-level coefficient families. REBOUND keeps each
     *    as ONE allocation of 7*N_allocated doubles that dpcast()
     *    re-slices at the CURRENT 3N every step, so a shrink strands a
     *    tail no stride reaches. ias15_engine_alias_resize() keeps that
     *    in a flat shadow; alias[f][m] is family f's level m read at
     *    the MARK's stride, which is what REBOUND's own buffer holds.
     *
     *  - the compensated-summation carries csx and csv, the only two
     *    flat arrays whose value above the live region is read before
     *    it is written. x0, v0, a0, csa0, csb and g are all written at
     *    the top of every attempt, and x and v are re-promoted from
     *    r->particles whenever the body count changes, so their tails
     *    are dead; measured, not assumed - tests/gate_real.c's second
     *    sequence differs in the last bit of exactly the coordinates a
     *    stale carry would touch when they are missing.
     *
     * This port stores each level as its own blob of 3N and had no
     * N_allocated at all, so until 2026-09-11 a run that removed a
     * particle, checkpointed, resumed and then added one back below the
     * ORIGINAL mark diverged twice over: the resumed run took r->N for
     * its mark, so it zeroed where REBOUND aliases, and it would have
     * read zeros where REBOUND reads the tail even if the mark had been
     * right. ROADMAP.md, "What the collision work leaves open, across a
     * checkpoint".
     *
     * hiwater_n_elem is 3*N_allocated, in elements - so the mark itself
     * is hiwater_n_elem/3 bodies. REBOUND recovers its own N_allocated
     * exactly this way: its descriptor list archives no N_allocated
     * field, every pointer names it as offset_N, and the reader divides
     * size_data by element_size.
     *
     * hiwater_n_elem is 0, and every pointer NULL, until the mark first
     * rises above the live count - so in every run that never shrank.
     * Once it has, the mark and the family stay for the rest of the
     * binding, even when the live count grows back to the mark: a diff
     * cannot say that a field has gone (publish_state). REBOUND's
     * writer skips a REB_POINTER field whose length is zero (its test is
     * on size_data, derived from offset_N, not on the pointer:
     * binarydata.c:584), so such an archive carries none of the 44 alias
     * blobs and the mark is n_elem/3 by construction.
     *
     * It is NOT byte for byte what this project wrote before these
     * members existed, which an earlier draft of this comment claimed
     * and a verifier disproved with the bytes: the three SCALARS are
     * written unconditionally, so a whole snapshot grew by exactly 193
     * bytes and from 62 named cft_ fields to 65. What does hold, and is
     * the half that matters, is that 123 fields are byte-identical, the
     * shared-name order is unchanged, and an archive written before this
     * commit resumes under it bit-identically including the wide
     * digest. */
    unsigned char *alias[6][7];   /* g, b, e, csb, er, br - THAT order */
    unsigned char *alias_csx, *alias_csv;
    size_t   hiwater_n_elem;      /* 3*N_allocated, or 0 - see above. A
                                   * length in elements, never a sentinel:
                                   * the 2^64-1 some of R7's development
                                   * builds wrote for a save before the
                                   * first step is read as 0 by every load
                                   * path. The alias blobs beside a mark of
                                   * 0 are refused as damaged (round 6,
                                   * VR7's A). */

    /* How this state was RESTORED - how the wide bytes in it arrived:
     * one of the cft_ias15_provenance values below. Until this existed
     * only the return value of cft_archive_finish_load() said whether a
     * state had been restored exactly or promoted from binary64, and a
     * caller may discard a return value (ROADMAP.md line 404).
     *
     * NOT cft-fp256's certificate Provenance. There, provenance is a
     * certificate's reported lines - who issued it, when, on what host,
     * on which device (its docs/CERTIFICATES.md, "Provenance"). This
     * records one fact about a load, and the nearest thing here to the
     * certificate's device lines is `identity`, below. The name predates
     * the collision and is on disk as cft_provenance in every archive
     * written since 2026-09-11, so it stays.
     *
     * It describes the state IN MEMORY, and cft_archive_finish_load()
     * writes it last on every load, so it is always about THIS load
     * rather than a lineage. The copy that reaches an archive is
     * therefore how the WRITING run's state had arrived, which is the
     * one thing a probe of the file could not otherwise know. */
    int      provenance;

    /* ---- appended 2026-11-02 (round 3, P3) --------------------------
     * APPEND ONLY, for the reason the 2026-09-11 block gives. An archive
     * written before 2026-11-02 carries none of what follows;
     * CFT_OFF_APPENDED_2026_11_02 in src/cft_ias15_fields.h is where it
     * starts, and cft_archive_selftest() holds every field from it to
     * the end of each list, before cft_n_elem.
     *
     * THE WIDE CLOCK AND STEPS. The engine carries five scalars from one
     * step to the next in the run's format, and nothing archived them:
     *   t        the clock the step advances;
     *   t_hi     with t_lo, the exact-time pair beside it, which the
     *   t_lo     standalone record prints;
     *   dt       the step the next attempt takes, which an adaptive step
     *            control computes in the run's format;
     *   dt_last  the step last taken.
     * REBOUND's own fields carry only their binary64 views - r->t, r->dt
     * and r->dt_last_done - and until these existed a load rebuilt all
     * five from those (src/ias15_engine.h, put_t_f64, put_dt_f64 and
     * put_dt_last_f64). Measured on af2f400, a resumed run differed from
     * the straight one at binary128: at a fixed step in t's bytes on 34
     * of 40 step splits, and in r->t on 2 of them (ROADMAP.md, "What
     * round 2 leaves open: the wide clock"); at an adaptive step in a
     * particle coordinate. At every format t_lo restarted from zero.
     *
     * One element each, and their LENGTH IS IN BYTES, not elements:
     * REBOUND's reader writes size_data/element_size into the length
     * member, and with element_size 1 that is exact at every format.
     * Since 1.0 each of the five has its own length, clock_field_bytes[]
     * below, so a load sees every one; clock_bytes is the format's width
     * while all five are carried, set by the shim and by the load's
     * length check.
     *
     * Published like the blobs: borrowed from the engine once it is
     * bound, NULL with clock_bytes 0 before. A loaded state owns what
     * REBOUND's loader allocated until adopt_loaded_state() copies it
     * in. A load of an archive that carries none of them says so:
     * CFT_PROV_EXACT_CLOCK_STEPS64 below. */
    unsigned char *t, *t_hi, *t_lo, *dt, *dt_last;
    size_t   clock_bytes;      /* the format's width while carried, 0 while not */

    /* IDENTITY: what the producer says it ran on - the archive's copy of
     * the standalone record's `# identity` line, in the same words:
     *     cft_rebound=<version> libcft_build=<cft_build_id(), spaces as commas> image=none
     * or, where the device named its image,
     *     ... image_sha256=<64 hex> image_bytes=<n> image_version=0x<v>
     * The version (CFT_REBOUND_VERSION) is the first word, so no cut can
     * lose it; the words are cut at CFT_ARCHIVE_IDENTITY_MAX - 1
     * characters, and the longest this project writes is about 277.
     * The software backend and a remote handle always refuse to name an
     * image, so an archive they write says image=none.
     *
     * STATED, NOT CHECKED: every conforming build computes the same
     * bits, so the bits cannot say which build made them (cft-fp256
     * docs/CERTIFICATES.md, "Identity"). It is therefore the one member
     * that differs between two builds that agree on every other byte,
     * and anything that compares whole archives across builds or pins
     * must leave it out, by its name: cft_identity.
     *
     * It describes the run that produced the state's current bytes. A
     * load hands the writer's to the state, and the first step of the
     * run that adopted it replaces it with its own; cft_archive_probe()
     * is where to read the writer's. NUL-terminated, the terminator
     * counted in identity_bytes, on clock_bytes' terms. */
    char    *identity;
    size_t   identity_bytes;   /* strlen(identity) + 1 while carried, 0 while not */

    /* ---- appended for 1.0 (round 6, R7) -----------------------------
     * APPEND ONLY, for the reason the 2026-09-11 block gives, and the
     * ENGINE'S OWN like every member since `x`: the shim and a load write
     * them, the load's length check reads them, and a caller has no use
     * for them.
     *
     * THE BYTE LENGTH OF EVERY WIDE BUFFER. Until 1.0 the 50 blobs and the
     * 44 alias blobs were described with element_size = W, the format's
     * width, and counted by n_elem and hiwater_n_elem. A descriptor's
     * element_size is a compile-time constant, so there were three lists
     * and the right one had to be bound before a save; the integrator was
     * registered with the binary64 one, so a save above binary64 without
     * cft_archive_bind() wrote every blob at half or a quarter of its
     * length, and a load could not see that (round 6, R7a). Now every
     * wide field is described byte by byte, element_size 1, and each has
     * a length of its own here, as the clock family and the identity
     * always had: one list serves every format, and REBOUND's reader
     * leaves behind the length of every buffer it allocated, which the
     * length check (src/cft_ias15_fields.c) holds to the format and the
     * count before anything is copied. REBOUND writes no element size to
     * disk, so the bytes an archive carries are what they were.
     *
     * Each array is in the order of the pointers it counts, as they are
     * declared above: blob_bytes counts x, v, x0, v0, a0, csx, csv, csa0,
     * g[0..6], b[], e[], br[], er[] and csb[], fifty in all; alias_bytes
     * counts alias[0][0] .. alias[5][6], alias_csx and alias_csv;
     * clock_field_bytes counts t, t_hi, t_lo, dt and dt_last.
     * src/cft_ias15_fields.h derives each length's place from its
     * pointer's and checks the three counts at compile time. clock_bytes
     * above stays what it was: the format's width while the clock is
     * carried, 0 while not. */
    size_t   blob_bytes[50];
    size_t   alias_bytes[44];
    size_t   clock_field_bytes[5];

    /* The archive's format version, cft_archive_version: 1 for a wide
     * state this build has published - every snapshot saved after a step
     * or a promotion, since 1.0 - and 0 before that: a save before the
     * first step says 0, and so does a save of a state loaded from before
     * 1.0 and not stepped since. An archive without the field was written
     * before 1.0 and loads as before, but for a save between a body-count
     * change and the next step above binary64, which is refused by name
     * (round 6, R7, item 19). One that says anything but 0 or 1 is refused
     * by name. */
    uint32_t archive_version;

    /* What an 8-byte cft_archive_version writes past the version (VR7's
     * C): padding until item 24, a member that no field names since, so
     * that it stays harmless. */
    uint32_t archive_version_pad;

    /* A RE-READ PENDING AT THE SAVE (round 6, R7, item 24), the archive's
     * cft_reread: 1 while the next step is to re-read every particle, the
     * clock and both steps from binary64 - at accurate = 0, after a
     * body-count change and before the step that takes it - and 0
     * otherwise. A scalar, 0 from create(), so that every save carries it,
     * as every save carries cft_archive_version: a field that left an
     * archive's later saves would be written by REBOUND's append as a name
     * with no data, which damages the archive (item 17). Not a buffer:
     * REBOUND's loader reallocates a pointer field the state already
     * holds, and from Python that is the wheel's UCRT realloc on this
     * library's msvcrt block (WHICH HEAP, src/cft_ias15_fields.c). Every
     * load path reads a 1 and leaves the first step to re-read, as the run
     * that saved it did; any value but 0 or 1 is refused by name. The
     * engine's own, like the members above. */
    uint32_t reread;
    /* What an 8-byte cft_reread writes past it: no field names it. */
    uint32_t reread_pad;

    /* Which heap a loaded state's buffers came from is NOT a member: an
     * 8-byte cft_archive_version wrote the member that said so, because
     * REBOUND's reader copies a scalar field's whole length into the struct
     * unchecked, and the next release crashed (round 6, VR7's C). The
     * record of what this library allocated is src/cft_ias15_fields.c's,
     * out of every struct REBOUND writes. */
};

/* How a state was restored: what cft_ias15_state.provenance holds. The
 * name is not cft-fp256's Provenance; see the member. */
enum cft_ias15_provenance {
    CFT_PROV_NONE     = 0,  /* created here: the run is its own origin */
    CFT_PROV_EXACT    = 1,  /* an archive carried the wide bytes and they were restored */
    CFT_PROV_PROMOTED = 2,  /* no cft_ wide state: REBOUND's binary64 state was promoted */
    CFT_PROV_EXACT_CLOCK_STEPS64 = 3
                            /* an archive carried the wide state but not its wide
                             * clock and steps - every archive written before
                             * 2026-11-02 - so the state was restored exactly and
                             * t, t_hi, t_lo, dt and dt_last were rebuilt from
                             * r->t, r->dt and r->dt_last_done, as every load did
                             * before then. Above binary64 the run continues from
                             * a clock and steps rounded to binary64, and an
                             * adaptive run's trajectory with them. At binary64 t,
                             * dt and dt_last ARE binary64 values, so only the
                             * exact-time pair can lose anything, and nothing in
                             * the library half reads the pair */
};

/* "created here", "restored exactly", "promoted from binary64",
 * "restored exactly, its clock and steps from binary64", or "?".
 * Defined in src/cft_ias15_fields.c, which every target holding a state
 * links; src/cft_archive.c is not one of them. */
const char *cft_ias15_provenance_str(int provenance);

/* --------------------------------------------------------------------
 * The integrator
 * -------------------------------------------------------------------- */

/* Register the integrator under CFT_IAS15_INTEGRATOR_NAME, "ias15_cft",
 * which is the one name it takes (NULL means that name). Returns 0 when it
 * is registered, by this call or an earlier one: a second call is a no-op,
 * because registering a name twice is a REBOUND error. Any other name is
 * refused, with one line on stderr, before REBOUND is asked, and -1 is
 * returned (since 1.0; it returned nothing and registered any name, and a
 * run under another name wrote archives that its own load refused, R7a).
 * Call it, not REBOUND's own reb_integrator_register(): the callbacks are
 * not declared here since 1.0, so that no second way past this function's
 * checks exists.
 *
 * ONE CUSTOM INTEGRATOR PER PROCESS, and that is upstream's limit, not
 * this one. rebound.c's reb_integrator_register scans the existing list
 * with
 *
 *     while (list[N].name){ N++; if (strcmp(list[N].name, name)==0) ... }
 *
 * which reads list[N].name AFTER the increment, so a SECOND registration
 * reaches the {0} terminator and passes its NULL name to strcmp. On this
 * host (REBOUND bdfda4bd, mingw64) the call never returns. So do not
 * register another custom integrator alongside this one until upstream
 * moves the increment. */
int cft_ias15_register(const char *name);

/* The name this integrator is registered under, the only one
 * cft_ias15_register() takes since 1.0, and the one the
 * Simulationarchive's field prefix is built from. Lower case is not a
 * style choice: REBOUND's Python layer lower-cases what you assign to
 * sim.integrator before it reaches the C strcmp, so a name with a
 * capital in it could never be selected from Python. */
#define CFT_IAS15_INTEGRATOR_NAME "ias15_cft"

/* The state of a simulation using this integrator, or NULL if it is
 * using another one. Same pointer reb_simulation_set_integrator returns. */
struct cft_ias15_state *cft_ias15_get_state(struct reb_simulation *r);

/* The same settings by value, for a caller that holds a simulation and
 * not the state - which is every ctypes caller. REBOUND resolves
 * sim.integrator.<field> against the registered field_descriptor_list,
 * and every name in ours is cft_-prefixed, so the spellings a REBOUND
 * user knows (sim.integrator.epsilon) do not resolve here. Without
 * these, Python can select the integrator and never reach the format.
 *
 *   format    CFT_FP64 | CFT_FP128 | CFT_FP256
 *   epsilon   as REBOUND's: 0 is a fixed step
 *   max_iter  the corrector's pass cap; 0 means the default for the
 *             format, which is REBOUND's 12 at binary64 and more above
 *             it because the corrector needs about 6 passes at
 *             binary128 and 18-22 at binary256 - see docs/VALIDATION.md
 *
 * Returns 0, or non-zero if r is not using this integrator or a value
 * is not one this integrator accepts. Settings that are refused leave
 * the state unchanged; nothing is applied partially. */
int cft_ias15_configure(struct reb_simulation *r, int format,
                        double epsilon, int max_iter);

/* "fp64", "fp128", "fp256" to the matching CFT_FP* value, or -1.
 * So a ctypes caller need not hard-code an enumerator that belongs to
 * libcft and could be renumbered there. */
int cft_ias15_format_code(const char *name);

/* The corrector's pass cap for a format when the caller has not chosen
 * one: 12 at binary64, which is REBOUND's own and part of what makes
 * the binary64 run bit-identical to it, and more above it because the
 * corrector needs more passes there. state->max_iter of 0 means this,
 * resolved on the first step and written back. */
int cft_ias15_default_max_iter(int format);

/* --------------------------------------------------------------------
 * Two things the state struct cannot carry
 *
 * The engine in src/ias15_cft.c is one global instance - every buffer in
 * it is a file-scope static - so the settings below are the process's,
 * not a simulation's, and they must be made before the first step.
 * -------------------------------------------------------------------- */

/* Reserve room for up to n bodies. Several of the step's scratch vectors
 * are allocated at their first use and never resized, so a simulation
 * that will grow past its starting N must say so before it starts. The
 * default is the N of the first step; a later reb_simulation_add() past
 * the reserved count is refused, not silently mis-sized. */
void cft_ias15_reserve(size_t n);

/* The libcft artifact to open, or NULL (the default) for the software
 * backend. It names a libcft backend: "hip:N" for a GPU, or a card's
 * .xclbin, and the card is not part of 1.0. An explicit setting here
 * wins; otherwise $CFT_REBOUND_ARTIFACT names one, which is what lets
 * the gate suite reach a card without a flag of its own. Empty is
 * treated as unset. The bits are the same either way - docs/VALIDATION.md
 * entry 27 ran check_dropin and gate_real on a U50C quad tile at every
 * format and diffed the output against the software backend's:
 * identical. */
void cft_ias15_set_artifact(const char *path);

/* Not here since 1.0, and not promised (src/cft_ias15_internal.h, which
 * is not installed): the callbacks cft_ias15_integrator, the corrector's
 * tolerance knob, the engine's two diagnostics and the archive's
 * descriptor list. The libraries still export them; only the names in
 * the installed headers, and Python's __all__, are cft-rebound's
 * promise. */

#ifdef __cplusplus
}
#endif
#endif /* CFT_IAS15_H */
