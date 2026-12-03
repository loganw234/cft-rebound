/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * cft_archive.h - Simulationarchive support for the cft IAS15 integrator.
 *
 * REBOUND identifies archive fields by NAME, not by index, and an
 * integrator's own state is written from the field_descriptor_list its
 * `struct reb_integrator` carries, under the prefix
 * "integrator.<integrator name>.". Every name added here begins with
 * `cft_`, so it cannot collide with any present or future REBOUND field.
 *
 * Two things a reader of ROADMAP.md should know before reading further,
 * because the source says something narrower than the roadmap does:
 *
 *  1. binarydata.c's REB_FIELD_NOT_FOUND case warns, seeks past the
 *     field, and then `goto finish_fields` - it STOPS reading the
 *     snapshot; it does not continue to the next field. The cft_ fields
 *     are therefore only safe for a stock reader because REBOUND writes
 *     every simulation field (particles included) BEFORE any integrator
 *     field. What a stock reader loses is whatever follows: the
 *     "functionpointers" flag.
 *
 *  2. Integrator fields are additionally gated on the integrator NAME:
 *     an archive naming an integrator the reader has not registered
 *     produces "Integrator not found." from reb_simulation_set_integrator
 *     and then REB_BINARYDATA_WARNING_CORRUPTFILE at the first
 *     integrator-prefixed field - not the FIELD_UNKNOWN warning. The
 *     binary64 state still arrives intact. docs/VALIDATION.md records
 *     the verbatim output.
 */
#ifndef CFT_ARCHIVE_H
#define CFT_ARCHIVE_H

/* What this header promises (round 6, R7, item 1): enum
 * cft_archive_status and cft_archive_status_str(), CFT_ARCHIVE_VERSION,
 * CFT_ARCHIVE_IDENTITY_MAX, struct cft_archive_info, cft_archive_probe(),
 * cft_archive_bind() (a no-op since 1.0), cft_archive_load() and
 * cft_archive_finish_load(). The archive's walkers, allocators, self-test
 * and promotion helpers are internal since 1.0 (src/cft_ias15_internal.h,
 * not installed). Until 1.0 this header had no extern "C", so a C++
 * program could not link the four archive calls (R7a, MEASURED). */
#include <stdint.h>
#include "cft_ias15.h"        /* the state, CFT_IAS15_INTEGRATOR_NAME, and rebound.h and cft.h */

#ifdef __cplusplus
extern "C" {
#endif

/* The name this project registers its integrator under. The archive
 * writes its fields as "integrator.<CFT_IAS15_INTEGRATOR_NAME>.cft_*".
 * The name itself is the integrator's, and is defined in cft_ias15.h
 * beside the call that registers it. */

/* What a load did. Every value at or above 0 is a load that happened;
 * the state's own provenance member says the same, and outlives the
 * return value. */
enum cft_archive_status {
    CFT_ARCHIVE_EXACT           =  0, /* cft_ fields present and consistent: the wide state was restored bit for bit */
    CFT_ARCHIVE_PROMOTED        =  1, /* no cft_ wide state: REBOUND's binary64 state was promoted */
    CFT_ARCHIVE_EXACT_CLOCK_STEPS64 = 2, /* the wide state restored bit for bit, but the archive
                                       * carried no wide clock and steps - every archive written
                                       * before 2026-11-02 - so t, t_hi, t_lo, dt and dt_last
                                       * were rebuilt from binary64, as every load did then.
                                       * CFT_PROV_EXACT_CLOCK_STEPS64 says what that concedes */
    CFT_ARCHIVE_FORMAT_MISMATCH = -1, /* the archive's cft_format is not the run's format: refused */
    CFT_ARCHIVE_COUNT_MISMATCH  = -2, /* the element count and the blob lengths disagree: refused.
                                       * Among them every archive a build before 1.0 saved above
                                       * binary64 without cft_archive_bind(): its blobs are short;
                                       * and a save it made above binary64 between a body-count
                                       * change and the next step, whose count cannot be trusted */
    CFT_ARCHIVE_NO_FILE         = -3,
    CFT_ARCHIVE_BAD             = -4, /* unreadable or corrupt */
    CFT_ARCHIVE_UNKNOWN_VERSION = -5  /* cft_archive_version is not one this build reads: refused */
};

/* The archive format this build writes, in the cft_archive_version of every
 * snapshot that holds a wide state it published, and the one it reads. A
 * save before the first step writes 0, as does a save of a state loaded
 * from before 1.0 and not stepped since. An archive without the field was
 * written before 1.0 and loads as it always did, but for a save between a
 * body-count change and the next step above binary64, which is refused at
 * accurate = 0 as at 1 (round 6, R7, item 19). */
#define CFT_ARCHIVE_VERSION 1

const char *cft_archive_status_str(enum cft_archive_status s);

/* The longest identity a probe reports whole, its terminator included:
 * the engine's own cap (IAS15_ENGINE_IDENTITY_MAX), so every identity
 * this project writes fits. The longest it writes is about 277 bytes:
 * cft_rebound=<version>, libcft_build= and a 64-digit commit, then a
 * 64-digit image digest, a byte count and a version. */
#define CFT_ARCHIVE_IDENTITY_MAX 512

/* What one snapshot of an archive says about itself, read from the file
 * itself rather than inferred from a loaded simulation. For a snapshot
 * other than 0 the answer is snapshot 0 overlaid with that snapshot's
 * diff, which is what REBOUND's own loader reconstructs. */
struct cft_archive_info {
    char     integrator[256];  /* the archive's integrator.name, "" if absent */
    int      has_cft;          /* at least one integrator.<name>.cft_* field */
    int      n_cft_fields;
    int      format;           /* cft_format, -1 if absent */
    uint64_t n_elem;           /* cft_n_elem, 0 if absent */
    uint64_t E;                /* cft_E, 0 if absent */
    uint64_t blob_bytes;       /* size_data of cft_x0, 0 if absent */
    int      n_blobs_seen;     /* how many of the 50 wide blobs are present */
    int      blob_lengths_agree;
    char     abi[17];          /* cft_abi, NUL terminated */
    uint64_t constants_digest;
    int64_t  n_snapshots;

    /* The alias family, counted apart from the blobs above because its
     * length is a different member (see CFT_FD_A in
     * src/cft_ias15_fields.h). Every one of them is 0 for an archive
     * written by a run that never removed a particle - and so for every
     * archive this project wrote before 2026-09-11, which is why the
     * family is optional on read rather than required. */
    uint64_t hiwater_n_elem;   /* cft_hiwater_n_elem: 3*N_allocated, or 0 */
    int      has_hiwater;      /* the field is NAMED, whatever its value.
                                * A zero value and an absent field are
                                * different facts: an appended snapshot is
                                * a diff, so a mark that has risen back to
                                * the live count writes a 0 there while the
                                * base snapshot's blobs stay in the file. */
    uint64_t alias_blob_bytes; /* size_data of cft_alias_g0 */
    int      n_alias_blobs_seen;
    int      alias_lengths_agree;

    /* What the WRITING run's state said about itself. provenance is a
     * cft_ias15_provenance - how that state had been restored; -1 when
     * the archive names no such field, which every archive written
     * before 2026-09-11 does. */
    int      provenance;
    uint64_t iterations_max_exceeded;

    /* The clock family, appended 2026-11-02: cft_t, cft_t_hi, cft_t_lo,
     * cft_dt and cft_dt_last, one element of the format's width each.
     * Counted like the alias family, and like it OPTIONAL, because
     * every archive written before 2026-11-02 has none. */
    int      n_clock_seen;      /* how many of the 5 clock and step fields are present */
    uint64_t clock_bytes;       /* their size_data, which must be the format's width */
    int      clock_lengths_agree;

    /* The WRITING run's identity, cft_identity: what it said it ran on,
     * stated and not checked (the state struct's `identity`). "" when
     * the archive carries none - every archive written before
     * 2026-11-02, and every one the gates' stub integrator writes.
     * identity_bytes is its size_data, terminator included; a longer one
     * than fits here is cut, and identity_cut says so. */
    char     identity[CFT_ARCHIVE_IDENTITY_MAX];
    uint64_t identity_bytes;
    int      identity_cut;

    /* cft_archive_version (round 6, R7): CFT_ARCHIVE_VERSION for a snapshot
     * whose wide state a build since 1.0 published; 0 with
     * has_archive_version 1 for a save before the first step, or of a state
     * loaded from before 1.0 and not stepped since (item 19); and 0 with
     * has_archive_version 0 for one written before 1.0. */
    uint32_t archive_version;
    int      has_archive_version;
};

/* Read one snapshot's field table. Returns 0 on success. */
int cft_archive_probe(const char *filename, int64_t snapshot,
                      struct cft_archive_info *out);

/* A no-op since 1.0, kept so that a program written for an earlier
 * build still compiles, links and behaves. It used to point r's
 * integrator at the descriptor list for the state's format, and a save
 * above binary64 without it wrote every wide blob short; one list now
 * serves every format, and every save is whole. Returns 0 when r uses
 * this integrator's state, -1 otherwise, and changes nothing. */
int cft_archive_bind(struct reb_simulation *r);

/* Load a simulation from an archive.
 *
 *   want_format  one of CFT_FP64/FP128/FP256, or -1 to adopt whatever
 *                the archive says (and CFT_FP64 when it says nothing).
 *   dev          a device for the promotion path; NULL opens and closes
 *                a software one.
 *
 * If the archive carries cft_ fields and the format and element count
 * agree, the wide state is restored exactly (CFT_ARCHIVE_EXACT). The count
 * is the archive's own, held to its own blobs: at accurate = 0 a save
 * made between a body-count change and the next step holds the count
 * before the change, and the first step takes the change, as the run that
 * saved it would have (since 1.0; at accurate = 1 such a save holds the
 * count after it). Such a save that a build before 1.0 made above
 * binary64 is refused, CFT_ARCHIVE_COUNT_MISMATCH: its count cannot be
 * trusted. Its binary64 ones load.
 * A snapshot saved before the first step - REBOUND's interval and step
 * snapshots take snapshot 0 so - holds no wide state at all, and neither
 * does an archive whose wide fields were taken out: each loads
 * CFT_ARCHIVE_PROMOTED, with the format and version it names, and its
 * first step promotes the binary64 particles - for a save before the
 * first step, as the run's own first step did. Every snapshot appended to
 * such a snapshot 0 loads as any other (since 1.0; before, it and every
 * snapshot after it were refused). A state with some wide fields and not
 * all is refused.
 * If it carries none, REBOUND's binary64 state - the particles, and
 * REBOUND's own IAS15 arrays when the archive was written by "ias15" -
 * is promoted into the wide arrays (CFT_ARCHIVE_PROMOTED).
 * A disagreement is refused: a message on stderr and NULL, never a
 * silently reinterpreted state.
 *
 * Returns NULL on every negative status. *status is always written. */
struct reb_simulation *cft_archive_load(const char *filename, int64_t snapshot,
                                        int want_format, cft_device *dev,
                                        enum cft_archive_status *status);

/* The same decision applied to a simulation the caller has already
 * loaded (with reb_simulation_create_from_file, say). `info` must come
 * from cft_archive_probe on the same file and snapshot. */
enum cft_archive_status cft_archive_finish_load(struct reb_simulation *r,
                                                const struct cft_archive_info *info,
                                                int want_format, cft_device *dev);

#ifdef __cplusplus
}
#endif
#endif /* CFT_ARCHIVE_H */
