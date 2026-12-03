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
        s->alias_bytes[k] = *ALIAS_PTR(s, k) && CFT_IAS15_HAS_MARK(s) ? s->hiwater_n_elem * w : 0;
    for (int k = 0; k < CFT_N_CLOCK_BLOBS; k++)
        s->clock_field_bytes[k] = *CLOCK_PTR(s, k) ? s->clock_bytes : 0;
    s->archive_version = CFT_ARCHIVE_VERSION;
}

/* WHICH HEAP (round 6, R7). On Windows REBOUND's Python wheel is built
 * against the UCRT and this library against msvcrt, so a buffer REBOUND's
 * loader allocated must go back through reb_free() and one this library
 * allocated through free(): the wrong one crashed every resume from Python
 * (R7a). The choice was a member of the state, own_buffers, until VR7
 * wrote it from a file: REBOUND's reader copies a scalar field's whole
 * length into the struct unchecked, and an 8-byte cft_archive_version
 * reached the member after it. So the record is kept here instead, out of
 * every struct REBOUND writes: every buffer this library allocates for a
 * state is listed until it is released, and anything not listed is the
 * loader's. */
static void  **owned;
static size_t  n_owned, cap_owned;

void *cft_ias15_own_alloc(size_t n, size_t size){
    void *p = calloc(n ? n : 1, size ? size : 1);
    if (!p) return NULL;
    if (n_owned == cap_owned){
        size_t c = cap_owned ? 2 * cap_owned : 64;
        void **g = realloc(owned, c * sizeof *g);
        if (!g){ free(p); return NULL; }
        owned = g;
        cap_owned = c;
    }
    owned[n_owned++] = p;
    return p;
}

int cft_ias15_is_own(const void *p){
    for (size_t i = 0; p && i < n_owned; i++) if (owned[i] == p) return 1;
    return 0;
}

void cft_ias15_release(const struct cft_ias15_state *s, void *p){
    (void)s;
    if (!p) return;
    for (size_t i = 0; i < n_owned; i++)
        if (owned[i] == p){
            owned[i] = owned[--n_owned];
            free(p);
            return;
        }
    reb_free(p);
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
                           size_t n_elem_now, char *why, size_t n){
    const size_t w = cft_format_size((cft_format)s->format);
    if (n) why[0] = '\0';
    if (!w){
        snprintf(why, n, "the archive's cft_format is %d, which is not one of libcft's "
                         "three formats: the file is damaged, or not this integrator's.",
                 s->format);
        return CFT_CHECK_FORMAT;
    }
    /* Absent, the version is create()'s 0: an archive from before 1.0,
     * which loads as it always did, but for the save refused below. 0 is
     * also what a save before the first step says, and a save of a state
     * loaded from before 1.0 and not stepped since (round 6, R7, item 19). */
    if (s->archive_version && s->archive_version != CFT_ARCHIVE_VERSION){
        snprintf(why, n, "the archive is in archive format %u and this build reads format %u "
                         "and the archives from before 1.0, which carry none. Load it with "
                         "the build that wrote it.",
                 (unsigned)s->archive_version, (unsigned)CFT_ARCHIVE_VERSION);
        return CFT_CHECK_VERSION;
    }
    /* Every count bounded before it multiplies a width below: at fp128 a
     * cft_n_elem of 3 x 2^60 + 12 times 16 bytes is 192, the length of 12
     * elements, and passed (round 6, R7; the lead's READ of 2026-12-02). */
    if (s->n_elem > CFT_IAS15_MAX_ELEM){
        snprintf(why, n, "the archive's cft_n_elem is %zu, and %d bodies, the most this build holds, "
                         "are %zu: the file is damaged.",
                 s->n_elem, (int)CFT_REBOUND_MAX_BODIES, CFT_IAS15_MAX_ELEM);
        return CFT_CHECK_LENGTH;
    }
    if (s->hiwater_n_elem != CFT_IAS15_HIWATER_ABSENT && s->hiwater_n_elem > CFT_IAS15_MAX_ELEM){
        snprintf(why, n, "the archive's high-water mark cft_hiwater_n_elem is %zu, and %d bodies, the "
                         "most this build holds, are %zu: the file is damaged.",
                 s->hiwater_n_elem, (int)CFT_REBOUND_MAX_BODIES, CFT_IAS15_MAX_ELEM);
        return CFT_CHECK_LENGTH;
    }
    /* The 4 bytes after cft_reread (round 6, R7, item 29; VR7's F6). READ:
     * REBOUND's own reader copies a scalar field's whole stored length into
     * the state (binarydata.c, the simple types: fread(pointer,
     * field.size_data, 1, inf)), so a cft_reread of 5 to 8 bytes writes its
     * last bytes into reread_pad, which no field names and create() zeroes.
     * This library's two paths refuse such a field from the file, by name,
     * before REBOUND reads it; REBOUND's own load meets it only here. One
     * of 9 bytes or more writes past the struct - REBOUND's, upstream, as
     * for every scalar (the lead's ruling 3). */
    if (s->reread_pad){
        snprintf(why, n, "the archive's cft_reread is longer than its 4 bytes: the 4 after them read "
                         "%u, not 0. The file is damaged.", (unsigned)s->reread_pad);
        return CFT_CHECK_VALUE;
    }
    /* The same for cft_archive_version (round 6, R7, item 33; VR7's fifth
     * look: REBOUND's own load resumed one of 8 bytes, 1 in its high half,
     * because nothing read the word after it). The ruling: hold the word
     * after every scalar of ours that REBOUND copies by stored length, or
     * say why it needs none. The 8-byte ones - cft_epsilon, cft_min_dt,
     * cft_E, cft_abi_0 and _1, cft_constants_digest,
     * cft_iterations_max_exceeded, cft_hiwater_n_elem, cft_n_elem - are
     * longer only at 9 bytes or more, upstream's (the lead's ruling 3).
     * Of the 4-byte ones (offsets MEASURED by offsetof on the 64-bit
     * builds, tests/gate_real.c's item 33 lines holding each):
     *   - cft_adaptive_mode, cft_format, cft_max_iter and cft_arith_fma:
     *     the 4 bytes after each are the next of these and then
     *     cft_accurate, whose own field every save writes later, so
     *     REBOUND's reader writes them again;
     *   - cft_accurate and cft_provenance: the 4 bytes after each are
     *     padding before a pointer (offsets 36 and 852), which no member
     *     uses;
     *   - cft_archive_version and cft_reread: the 4 bytes after each are
     *     a pad member that create() zeroes and no field names, held to 0
     *     here. */
    if (s->archive_version_pad){
        snprintf(why, n, "the archive's cft_archive_version is longer than its 4 bytes: the 4 after "
                         "them read %u, not 0. The file is damaged.", (unsigned)s->archive_version_pad);
        return CFT_CHECK_VALUE;
    }
    /* The re-read is 0, 1 or 2 (round 6, R7, items 24 and 32). */
    if (s->reread > 2){
        snprintf(why, n, "the archive's cft_reread is %u, which is not 0, 1 or 2: the file is "
                         "damaged.", (unsigned)s->reread);
        return CFT_CHECK_VALUE;
    }
    /* Judged by the setting the file was saved at, which the mark says
     * (round 6, R7, item 32; the lead's ruling): 1 is a re-read pending at
     * accurate = 0, 2 a change saved at accurate = 1. At accurate = 1 a
     * change the state took leaves nothing to re-read - the hooks carry
     * it - so a 2 is a change it did not take: a hook that could not adopt
     * the loaded state marks it (item 28; VR7's F5). Such a save holds the
     * state from before the change beside the particles from after it. A
     * 1 met at accurate = 1 is a file saved at accurate = 0 and switched
     * before its first step (VR7's fifth look: 2ce1492 gave it the 2's
     * sentence), whose re-read accurate = 1 never takes. Before item 32
     * the hooks marked 1 at accurate = 1 too; such a file from those builds
     * is given the switch's sentence - refused either way. */
    if (s->accurate && s->reread == 2){
        snprintf(why, n, "the archive's cft_reread is 2 at accurate = 1: a save made after a count "
                         "change that the state did not take. Load one saved after a step, or the "
                         "snapshot before it.");
        return CFT_CHECK_LENGTH;
    }
    if (s->accurate && s->reread == 1){
        snprintf(why, n, "the archive was saved at accurate = 0 with a re-read pending (cft_reread "
                         "1), and the state is now at accurate = 1: step once at accurate = 0 "
                         "before switching, or load the snapshot before the change.");
        return CFT_CHECK_LENGTH;
    }
    /* No wide state at all: a simulation that has not stepped - one just
     * made, or a save before its first step, as REBOUND's interval and step
     * snapshots take snapshot 0. Its first step promotes the binary64
     * particles, as the run's own first step did (round 6, R7; item 6). */
    if (!s->n_elem && !cft_ias15_holds_buffers(s)
            && (!s->hiwater_n_elem || s->hiwater_n_elem == CFT_IAS15_HIWATER_ABSENT))
        return CFT_CHECK_OK;
    if (s->n_elem && !cft_ias15_holds_buffers(s)){
        snprintf(why, n, "the archive's cft_n_elem is %zu and it carries no wide field at all: the "
                         "file is damaged.", s->n_elem);
        return CFT_CHECK_LENGTH;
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
            snprintf(why, n, "the archive's %.32s is %zu bytes; %zu elements at %s take %zu. "
                             "A save above binary64 without cft_archive_bind() before 1.0 is "
                             "short so: it cannot be resumed.",
                     field_name_of(BLOB_OFF(k)), *BLOB_PTR(s, k) ? s->blob_bytes[k] : 0,
                     s->n_elem, fname(s->format), want);
            return CFT_CHECK_LENGTH;
        }
    }
    /* The alias family is optional, and whole at the mark's length when
     * there is a mark. No mark - 0, or the 2^64-1 R7's builds from 7d8b1db
     * to 2701e2d wrote for a save before the first step, which is never a
     * length - with high-water arrays beside it is a file that disagrees
     * with itself: no build writes the family without its mark
     * (publish_state keeps both for the rest of a binding once they
     * appear), and REBOUND re-reads those arrays at a count change (round
     * 6, R7; VR7's A). Refused here on every path, REBOUND's own load
     * included, which cannot tell an absent field from a 0. */
    const size_t mark = s->hiwater_n_elem == CFT_IAS15_HIWATER_ABSENT ? 0 : s->hiwater_n_elem;
    if (!mark){
        for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++)
            if (*ALIAS_PTR(s, k) && s->alias_bytes[k]){
                snprintf(why, n, "the archive carries the high-water arrays (%.32s among them) and "
                                 "no high-water mark, cft_hiwater_n_elem: the file is damaged.",
                         field_name_of(ALIAS_OFF(k)));
                return CFT_CHECK_LENGTH;
            }
    }else{
        if (mark % 3 || mark < s->n_elem){
            snprintf(why, n, "the archive's high-water mark cft_hiwater_n_elem is %zu against "
                             "cft_n_elem %zu; it is three coordinates a body and never below "
                             "the live count: the file is damaged.",
                     mark, s->n_elem);
            return CFT_CHECK_LENGTH;
        }
        for (int k = 0; k < CFT_N_ALIAS_BLOBS; k++){
            const size_t want = mark * w;
            if (!*ALIAS_PTR(s, k) || s->alias_bytes[k] != want){
                snprintf(why, n, "the archive's %.32s is %zu bytes; its high-water mark of "
                                 "%zu elements at %s takes %zu. A save above binary64 without "
                                 "cft_archive_bind() before 1.0 is short so.",
                         field_name_of(ALIAS_OFF(k)), *ALIAS_PTR(s, k) ? s->alias_bytes[k] : 0,
                         mark, fname(s->format), want);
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
                                 "and %.32s is %zu bytes where %s takes %zu: the file is damaged.",
                         seen, CFT_N_CLOCK_BLOBS, field_name_of(CLOCK_OFF(k)),
                         *CLOCK_PTR(s, k) ? s->clock_field_bytes[k] : 0, fname(s->format), w);
                return CFT_CHECK_LENGTH;
            }
    }
    if (s->identity && !s->identity_bytes){
        snprintf(why, n, "the archive's cft_identity is present and empty: the file is damaged.");
        return CFT_CHECK_LENGTH;
    }
    /* A SAVE BETWEEN A BODY-COUNT CHANGE AND THE NEXT STEP, ABOVE BINARY64,
     * BY A BUILD BEFORE 1.0 (round 6, R7, item 19; the lead's ruling of
     * 2026-12-03). At accurate = 0 such a save holds the state at its count
     * before the change, and 1.0 resumes it at that count (item 16). But a
     * build before 1.0 read every wide field of a load with 8-byte elements
     * (NOTE 3 in src/cft_archive.c), so a save it appended after a load could
     * carry a count that was not its state's - twice it at binary128, four
     * times at binary256, and again at every further load and save - over
     * blobs whole at that count, and nothing in the file tells that save
     * from a real one: VR7's c5_old3.bin, snapshot 10, resumed wrong by every
     * path at 470c8d6 (MEASURED). So such a save is refused, as b4df656
     * refused every save between a count change and a step. 1.0's own carry
     * cft_archive_version 1 and resume - all but one whose state was loaded
     * from before 1.0 and not stepped since, which says 0 and is refused
     * with them, since that state is the old file's - and so does one from
     * before 1.0 at binary64, whose elements were 8 bytes. n_elem_now is
     * the count the archive's particles take - at the first step, the count
     * they had at the load, when the caller has changed it since (the
     * shim's count_at_load) - and 0 leaves this out (an engine being sized,
     * before the count is held). At accurate = 1 a count that differs is
     * refused by the caller, with its own sentence. */
    if (n_elem_now && s->n_elem != n_elem_now && !s->accurate && w > 8 && !s->archive_version){
        snprintf(why, n, "the archive's state is %zu bodies and its particles %zu: above binary64, "
                         "a save between a count change and a step by a build before 1.0 can be "
                         "wrong. Load the snapshot before it, or one saved after a step.",
                 s->n_elem / 3, n_elem_now / 3);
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
