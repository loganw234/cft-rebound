/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The one definition of the Simulationarchive field descriptors for
 * struct cft_ias15_state - the list the integrator registers with - and
 * the length check every load of a state runs.
 *
 * REBOUND writes a registered integrator's state by walking
 * r->integrator.callbacks.field_descriptor_list with
 * r->integrator.state as the base and "integrator.<name>." as the
 * prefix, so the archived names come out as
 *
 *     integrator.ias15_cft.cft_x0
 *
 * On READ it resolves each name against the simulation's list, then the
 * built-in integrators, then the registered custom ones
 * (binarydata.c, reb_binarydata_field_descriptor_for_name). All three of
 * those are whatever registration installed, so this list has to be a
 * real one or nothing is read back - which is what tests/gate_real.c
 * caught when this file held only a terminator.
 *
 * ONE LIST, EVERY FORMAT (round 6, R7). Every wide field is a byte field
 * with a length of its own (src/cft_ias15_fields.h says why), so the
 * same list writes and reads binary64, binary128 and binary256, and
 * there is nothing to bind. Until 1.0 there were three lists and the
 * registered one was binary64's; an unbound save above binary64 wrote
 * every blob short, and REBOUND's own load handed the shim buffers it
 * then over-read (R7a, MEASURED: a run that went on from a wrong state
 * with status 0).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cft_ias15_internal.h"

const struct reb_binarydata_field_descriptor cft_ias15_field_descriptor_list[] = CFT_FD_LIST;

/* cft_ias15_state.provenance in words: how the state was restored. Here
 * rather than in src/cft_archive.c because a caller holding a state may
 * want it and not every target that holds a state links the archive
 * module: DROPIN_OBJ in the Makefile is the engine, the shim, this file
 * and the refusal table, and build/check_dropin links exactly that. */
const char *cft_ias15_provenance_str(int provenance){
    switch (provenance){
        case CFT_PROV_NONE:     return "created here";
        case CFT_PROV_EXACT:    return "restored exactly";
        case CFT_PROV_PROMOTED: return "promoted from binary64";
        case CFT_PROV_EXACT_CLOCK_STEPS64:
            return "restored exactly, its clock and steps from binary64";
    }
    return "?";
}

/* ------------------------------------------------------------------ */
/* the lengths                                                          */
/* ------------------------------------------------------------------ */

/* The descriptor that names a member, for a sentence: the list is the
 * one place the archive's names are written. */
static const char *field_name_of(size_t offset){
    for (const struct reb_binarydata_field_descriptor *f = cft_ias15_field_descriptor_list;
         f->name[0]; f++)
        if (f->offset == offset) return f->name;
    return "?";
}

/* Each family, by its first member and its length array: the k-th
 * pointer member is counted by the k-th length (CFT_LEN_AT). */
#define BLOB_PTR(s, k)   ((unsigned char *const *)((const char *)(s) + CFT_OFF(CFT_BLOB_FIRST))  + (k))
#define ALIAS_PTR(s, k)  ((unsigned char *const *)((const char *)(s) + CFT_OFF(CFT_ALIAS_FIRST)) + (k))
#define CLOCK_PTR(s, k)  ((unsigned char *const *)((const char *)(s) + CFT_OFF(CFT_CLOCK_FIRST)) + (k))
#define BLOB_OFF(k)      (CFT_OFF(CFT_BLOB_FIRST)  + (size_t)(k) * sizeof(unsigned char *))
#define ALIAS_OFF(k)     (CFT_OFF(CFT_ALIAS_FIRST) + (size_t)(k) * sizeof(unsigned char *))
#define CLOCK_OFF(k)     (CFT_OFF(CFT_CLOCK_FIRST) + (size_t)(k) * sizeof(unsigned char *))

void cft_ias15_set_lengths(struct cft_ias15_state *s){
    const size_t w = cft_format_size((cft_format)s->format);
    for (int k = 0; k < CFT_N_BLOBS; k++)
        s->blob_bytes[k] = *BLOB_PTR(s, k) ? s->n_elem * w : 0;
    for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++)
        s->alias_bytes[k] = *ALIAS_PTR(s, k) ? s->hiwater_n_elem * w : 0;
    for (int k = 0; k < CFT_N_CLOCK_BLOBS; k++)
        s->clock_field_bytes[k] = *CLOCK_PTR(s, k) ? s->clock_bytes : 0;
    s->archive_version = CFT_ARCHIVE_VERSION;
}

void cft_ias15_release(const struct cft_ias15_state *s, void *p){
    if (!p) return;
    if (s->own_buffers) free(p);
    else reb_free(p);
}

int cft_ias15_holds_buffers(const struct cft_ias15_state *s){
    for (int k = 0; k < CFT_N_BLOBS; k++)       if (*BLOB_PTR(s, k))  return 1;
    for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++) if (*ALIAS_PTR(s, k)) return 1;
    for (int k = 0; k < CFT_N_CLOCK_BLOBS; k++) if (*CLOCK_PTR(s, k)) return 1;
    return s->identity != NULL;
}

void cft_ias15_release_all(struct cft_ias15_state *s){
    for (int k = 0; k < CFT_N_BLOBS; k++){
        unsigned char **p = (unsigned char **)BLOB_PTR(s, k);
        cft_ias15_release(s, *p); *p = NULL;
    }
    for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++){
        unsigned char **p = (unsigned char **)ALIAS_PTR(s, k);
        cft_ias15_release(s, *p); *p = NULL;
    }
    for (int k = 0; k < CFT_N_CLOCK_BLOBS; k++){
        unsigned char **p = (unsigned char **)CLOCK_PTR(s, k);
        cft_ias15_release(s, *p); *p = NULL;
    }
    cft_ias15_release(s, s->identity);
    s->identity = NULL;
    s->identity_bytes = 0;
    s->clock_bytes = 0;
    s->hiwater_n_elem = 0;
    cft_ias15_set_lengths(s);
}

size_t cft_ias15_identity_take(uint64_t bytes, size_t cap, int *cut){
    if (bytes <= (uint64_t)cap){ *cut = 0; return (size_t)bytes; }
    *cut = 1;
    return cap ? cap - 1 : 0;
}

/* The format's name as the sentences give it: libcft's own. */
static const char *fname(int format){
    const char *n = cft_format_name((cft_format)format);
    return n ? n : "?";
}

int cft_ias15_check_loaded(const struct cft_ias15_state *s, uint64_t engine_digest,
                           char *why, size_t n){
    const size_t w = cft_format_size((cft_format)s->format);
    if (n) why[0] = '\0';
    if (!w){
        snprintf(why, n, "the archive's cft_format is %d, which is not one of libcft's "
                         "three formats: the file is damaged, or not this integrator's.",
                 s->format);
        return CFT_CHECK_FORMAT;
    }
    /* Absent, the version is create()'s CFT_ARCHIVE_VERSION: an archive
     * from before 1.0, which loads as it always did. */
    if (s->archive_version != CFT_ARCHIVE_VERSION){
        snprintf(why, n, "the archive is in archive format %u and this build reads format %u "
                         "and the archives from before 1.0, which carry none. Load it with "
                         "the build that wrote it.",
                 (unsigned)s->archive_version, (unsigned)CFT_ARCHIVE_VERSION);
        return CFT_CHECK_VERSION;
    }
    if (!s->n_elem || s->n_elem % 3){
        snprintf(why, n, "the archive's cft_n_elem is %zu, which is not three coordinates a "
                         "body: the file is damaged.", s->n_elem);
        return CFT_CHECK_LENGTH;
    }
    /* Every blob, before anything reads one. A save above binary64
     * without cft_archive_bind(), by a build from before 1.0, wrote all
     * fifty at 8 bytes an element: that is what this refuses by name. */
    for (int k = 0; k < CFT_N_BLOBS; k++){
        const size_t want = s->n_elem * w;
        if (!*BLOB_PTR(s, k) || s->blob_bytes[k] != want){
            snprintf(why, n, "the archive's %s is %zu bytes, and %zu elements at %s take %zu: "
                             "an archive saved above binary64 without cft_archive_bind() "
                             "before 1.0 is short so, and cannot be resumed.",
                     field_name_of(BLOB_OFF(k)), *BLOB_PTR(s, k) ? s->blob_bytes[k] : 0,
                     s->n_elem, fname(s->format), want);
            return CFT_CHECK_LENGTH;
        }
    }
    /* The alias family is optional; when the mark is above the live
     * count it is whole, at the mark's length. With no mark, whatever an
     * earlier snapshot left of it is dead weight and is not read. */
    if (s->hiwater_n_elem){
        if (s->hiwater_n_elem % 3 || s->hiwater_n_elem < s->n_elem){
            snprintf(why, n, "the archive's high-water mark cft_hiwater_n_elem is %zu against "
                             "cft_n_elem %zu; it is three coordinates a body and never below "
                             "the live count: the file is damaged.",
                     s->hiwater_n_elem, s->n_elem);
            return CFT_CHECK_LENGTH;
        }
        for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++){
            const size_t want = s->hiwater_n_elem * w;
            if (!*ALIAS_PTR(s, k) || s->alias_bytes[k] != want){
                snprintf(why, n, "the archive's %s is %zu bytes, and its high-water mark of "
                                 "%zu elements at %s takes %zu: an archive saved above binary64 "
                                 "without cft_archive_bind() before 1.0 is short so.",
                         field_name_of(ALIAS_OFF(k)), *ALIAS_PTR(s, k) ? s->alias_bytes[k] : 0,
                         s->hiwater_n_elem, fname(s->format), want);
                return CFT_CHECK_LENGTH;
            }
        }
    }
    /* The clock family is optional - every archive written before
     * 2026-11-02 lacks it - and whole when present. */
    {
        int seen = 0;
        for (int k = 0; k < CFT_N_CLOCK_BLOBS; k++) if (*CLOCK_PTR(s, k)) seen++;
        for (int k = 0; seen && k < CFT_N_CLOCK_BLOBS; k++)
            if (!*CLOCK_PTR(s, k) || s->clock_field_bytes[k] != w){
                snprintf(why, n, "the archive carries %d of the %d wide clock and step fields, "
                                 "and %s is %zu bytes where %s takes %zu: the file is damaged.",
                         seen, CFT_N_CLOCK_BLOBS, field_name_of(CLOCK_OFF(k)),
                         *CLOCK_PTR(s, k) ? s->clock_field_bytes[k] : 0, fname(s->format), w);
                return CFT_CHECK_LENGTH;
            }
    }
    if (s->identity && !s->identity_bytes){
        snprintf(why, n, "the archive's cft_identity is present and empty: the file is damaged.");
        return CFT_CHECK_LENGTH;
    }
    /* The constants, where an engine is there to say what this build's
     * are. A digest of 0 is one the state never carried (a promotion
     * writes none), so it is not held. */
    if (engine_digest && s->constants_digest && s->constants_digest != engine_digest){
        snprintf(why, n, "the archive's Gauss-Radau constants (digest %016llx) are not this "
                         "build's at %s (%016llx), so its coefficients belong to other nodes. "
                         "Load it with the build that wrote it, or start a new run from its "
                         "particles.",
                 (unsigned long long)s->constants_digest, fname(s->format),
                 (unsigned long long)engine_digest);
        return CFT_CHECK_DIGEST;
    }
    return CFT_CHECK_OK;
}

int cft_ias15_abi_differs(const struct cft_ias15_state *s, char *now, size_t n){
    const unsigned v = (unsigned)cft_abi_version();
    snprintf(now, n, "%u.%u", v >> 16, v & 0xffffu);
    char have[sizeof s->cft_abi + 1];
    memcpy(have, s->cft_abi, sizeof s->cft_abi);
    have[sizeof s->cft_abi] = '\0';
    return strcmp(have, now) != 0;
}

void cft_ias15_abi_sentence(const struct cft_ias15_state *s, const char *now,
                            char *why, size_t n){
    char have[sizeof s->cft_abi + 1];
    memcpy(have, s->cft_abi, sizeof s->cft_abi);
    have[sizeof s->cft_abi] = '\0';
    snprintf(why, n, "ias15_cft: the archive was written with libcft ABI %.16s and this build "
                     "has %s. Its wide values are IEEE formats and load unchanged; the "
                     "continued run is this build's.", have, now);
}
