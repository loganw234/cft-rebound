/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * cft_ias15_internal.h - what the library's own files and its gates share
 * and a user of the library does not. NOT INSTALLED (round 6, R7).
 *
 * The installed headers (include/) are the promise 1.0 makes. Everything
 * here may change in any release: the archive's descriptor list and its
 * walkers, the length check every load runs, the allocation helpers, the
 * self-test, and the engine's diagnostics. src/reb_integrator_cft.c,
 * src/cft_archive.c, src/cft_ias15_fields.c and the gates under tests/
 * and tools/ include it; nothing a user compiles should.
 */
#ifndef CFT_IAS15_INTERNAL_H
#define CFT_IAS15_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include "rebound.h"
#include "binarydata.h"
#include "cft.h"
#include "cft_ias15.h"
#include "cft_archive.h"
#include "cft_ias15_fields.h"

#ifdef __cplusplus
extern "C" {
#endif

/* REBOUND's own free (rebound.c:283, "Wrapper to free pointers from
 * python"), declared upstream in rebound_internal.h:92 with this very
 * line. That header is not included here: on Windows it pulls in
 * windows.h and WinSock2.h. Every buffer REBOUND's loader allocated is
 * released through this, never through this library's free(): REBOUND's
 * Python wheel on Windows allocates with the UCRT and this library
 * frees with msvcrt, and a block freed into the other heap was an access
 * violation on every resume from Python (round 6, R7a, MEASURED). */
REB_API void reb_free(void *p);

/* ---- the length check every load runs ------------------------------
 *
 * One function, called by cft_archive_finish_load() and by the shim's
 * adoption of a loaded state at its first step - and so reached by
 * REBOUND's own load, which never calls the former. It reads only the
 * state: the lengths REBOUND's reader left in blob_bytes[],
 * alias_bytes[] and clock_field_bytes[] (one per buffer it allocated),
 * the format, cft_n_elem, cft_hiwater_n_elem and cft_archive_version. It
 * copies nothing and frees nothing.
 *
 * engine_digest is the Gauss-Radau constants' digest of the engine that
 * is about to adopt the state, at the state's format; 0 when no engine is
 * open (cft_archive_finish_load()), in which case the digest is not
 * checked here and the first step checks it.
 *
 * n_elem_now is the count the archive's particles take, 3 N - at the first
 * step, the count they had at the load when the caller has changed it
 * since: a state whose own count differs from it at accurate = 0 is a save
 * between a body-count change and the next step, refused above binary64
 * when a build before 1.0 wrote it (cft_archive_version 0 or absent; round
 * 6, R7, item 19). 0 leaves that out, for sizing an engine before the
 * count is held.
 *
 * Returns 0 when the state may be adopted. Otherwise writes one sentence
 * into why (without the "ias15_cft: " prefix, and short enough with it to
 * fit REBOUND's message store whole) and returns one of: */
/* What R7's builds from 7d8b1db to 2701e2d wrote as cft_hiwater_n_elem for
 * a save before the first step. Nothing writes it now - a state with no
 * mark holds 0, as at b4df656, and a save writes 0 (the lead's ruling 2 on
 * VR7's second look) - and every path reads it as no mark. It is never a
 * length. */
#define CFT_IAS15_HIWATER_ABSENT ((size_t)-1)
/* A mark above nothing: present, and not 0. */
#define CFT_IAS15_HAS_MARK(s) \
    ((s)->hiwater_n_elem != 0 && (s)->hiwater_n_elem != CFT_IAS15_HIWATER_ABSENT)
/* The most elements a count or a mark of this build's can be: three
 * coordinates of CFT_REBOUND_MAX_BODIES bodies. The engine never holds
 * more, so its high-water mark - REBOUND's N_allocated here - cannot rise
 * past it either. Every count an archive carries is held to it BEFORE it
 * multiplies a width: a count larger by 3 x 2^64/w gives the same product
 * (round 6, R7; the lead's READ of 2026-12-02). */
#define CFT_IAS15_MAX_ELEM ((size_t)3 * (size_t)CFT_REBOUND_MAX_BODIES)

enum cft_ias15_check {
    CFT_CHECK_OK       = 0,
    CFT_CHECK_FORMAT   = 1,  /* cft_format is not one of libcft's three */
    CFT_CHECK_VERSION  = 2,  /* cft_archive_version is not one this build reads */
    CFT_CHECK_LENGTH   = 3,  /* a buffer is missing, or its length is not its count's;
                              * or a count that cannot be trusted (item 19, above) */
    CFT_CHECK_DIGEST   = 4,  /* the constants are not this build's at this format */
    CFT_CHECK_VALUE    = 5   /* a field says what no build writes: cft_reread
                              * not 0 or 1 (item 24). A load returns
                              * CFT_ARCHIVE_BAD for it */
};
int cft_ias15_check_loaded(const struct cft_ias15_state *s, uint64_t engine_digest,
                           size_t n_elem_now, char *why, size_t n);

/* This build's libcft ABI as the state carries it, "<major>.<minor>",
 * into now; returns whether the state's cft_abi differs from it. A load
 * warns when it does and then refreshes the state's (round 6, R7, item 7):
 * the wide values are IEEE formats and load unchanged across libcft ABIs. */
int cft_ias15_abi_differs(const struct cft_ias15_state *s, char *now, size_t n);

/* The REBOUND warning for that, into why (fits REBOUND's store whole). */
void cft_ias15_abi_sentence(const struct cft_ias15_state *s, const char *now,
                            char *why, size_t n);

/* ---- writing the lengths --------------------------------------------
 *
 * REBOUND's writer computes each field's size as its length member times
 * element_size, 1 for every wide field, so a state is written right only
 * when every length says how many bytes its buffer holds - and 0 where
 * the pointer is NULL, or the writer would read through it. This sets all
 * of them from n_elem, hiwater_n_elem, clock_bytes and the format, and
 * sets archive_version to CFT_ARCHIVE_VERSION: the state is this build's
 * from here on. Everything that hands a state this library made to
 * REBOUND's writer calls it: the shim after every step, and the promotion
 * and allocation helpers below. A state create() made, or one loaded and
 * not stepped since, keeps the version it has - 0 until then, and 0 for
 * one loaded from before 1.0 (round 6, R7, item 19). */
void cft_ias15_set_lengths(struct cft_ias15_state *s);

/* Release one buffer of a state that is not the engine's: through free()
 * when this library allocated it (cft_ias15_own_alloc(), which records
 * it), and through REBOUND's reb_free() otherwise, since then REBOUND's
 * loader did. The record is kept apart from the state, which REBOUND's
 * reader writes (round 6, R7; VR7's C). */
void *cft_ias15_own_alloc(size_t n, size_t size);   /* calloc, recorded */
int   cft_ias15_is_own(const void *p);
void  cft_ias15_release(const struct cft_ias15_state *s, void *p);

/* Whether a state holds any wide buffer at all (a blob, an alias blob, a
 * clock field or the identity), and every one of them released, by the
 * rule above, NULLed and its length zeroed: for a state that is not the
 * engine's - a loaded or promoted one being discarded or freed. */
int  cft_ias15_holds_buffers(const struct cft_ias15_state *s);
void cft_ias15_release_all(struct cft_ias15_state *s);

/* How much of an identity field of `bytes` bytes a buffer of `cap`
 * bytes takes whole, and whether it is cut: a field of at most cap bytes
 * (terminator included) is whole. cft_archive_probe() reads the identity
 * through this. Until round 6 the probe called a field of exactly cap
 * bytes cut, though it fits (VR1, MEASURED with a 511-character
 * identity). */
size_t cft_ias15_identity_take(uint64_t bytes, size_t cap, int *cut);

/* ---- the shim's plumbing (src/reb_integrator_cft.c), not promised ---- */

/* The callbacks. Internal since 1.0: cft_ias15_register() is the one way
 * to register, and it is where the name is checked (item 8); handing
 * these to reb_integrator_register() directly would be a second way past
 * that check. */
extern const struct reb_integrator cft_ias15_integrator;

/* The predictor-corrector tolerance exponent: the loop stops under
 * 1e-16 * 2^-shift. -1 (the default) means REBOUND's 1e-16 at binary64
 * and the same number of ulps in the wider formats (53-p). A tuning knob
 * that changes bits; nothing in the repository calls it. */
void cft_ias15_set_pc_tol_shift(int shift);

/* Diagnostics from the engine: the OR of the IEEE flags it has seen, and
 * how many libcft calls it has made. Nothing outside the shim calls
 * them. */
uint32_t           cft_ias15_flags_seen(void);
unsigned long long cft_ias15_library_calls(void);

/* The bound the automatic archive's guard holds every save to now, or -1
 * when it holds none (round 6, R7, item 30): tests/gate_real.c measures
 * each save against it. */
long long cft_ias15_archive_guard_bound(void);

/* What cft_reread says of a state between steps (round 6, R7, items 24,
 * 28 and 32): 0 when nothing is pending; otherwise the setting it is
 * saved at - 1, a re-read pending at accurate = 0; 2, a count change the
 * state did not take at accurate = 1. */
static inline uint32_t cft_ias15_reread_mark(const struct cft_ias15_state *s, int pending){
    return !pending ? 0u : s->accurate ? 2u : 1u;
}

/* ---- the archive's own walkers and helpers (src/cft_archive.c) ------ */

/* Check the shape of the descriptor list (names, widths, order, the
 * length members). 0 if sound, otherwise the number of complaints, each
 * on stderr. */
int cft_archive_selftest(void);

/* The high-water body count an archive implies: hiwater_n_elem/3 when
 * it carries the alias family, and otherwise the live count. */
uint64_t cft_archive_hiwater_N(const struct cft_archive_info *info);

/* The descriptor list. Since 1.0 there is one, for every format; this
 * returns it for any of libcft's three formats and NULL otherwise. */
const struct reb_binarydata_field_descriptor *cft_archive_descriptor_list(int format);

/* The i'th wide blob of a state, by the order of CFT_FD_BLOBS, or NULL
 * past the end. The one walker: anything that iterates the blobs uses
 * this, so a list that grows cannot leave a second copy behind. */
unsigned char **cft_archive_state_blob(struct cft_ias15_state *s, int i);

/* The i'th blob of the ALIAS family, by the order of CFT_FD_ALIAS, or
 * NULL past the end: alias[0][0..6] through alias[5][0..6], then
 * alias_csx and alias_csv. Sized by hiwater_n_elem, not n_elem. */
unsigned char **cft_archive_state_alias(struct cft_ias15_state *s, int i);

/* The i'th member of the CLOCK family, by the order of CFT_FD_CLOCK, or
 * NULL past the end: t, t_hi, t_lo, dt, dt_last. One element each. */
unsigned char **cft_archive_state_clock(struct cft_ias15_state *s, int i);

/* Allocate or free a state's wide arrays, n_elem elements at the state's
 * format, zero-filled (+0 in every format). Allocation marks the state's
 * buffers as this library's (cft_ias15_own_alloc()) and sets every length. */
int  cft_archive_state_alloc(struct cft_ias15_state *s, size_t n_elem);
void cft_archive_state_free(struct cft_ias15_state *s);

/* Promote n binary64 values into fmt, exactly (binary64 is a subset of
 * every wider format), or round n wide values back to binary64 once, to
 * nearest-even. dev may be NULL for the software backend. */
int cft_archive_promote_doubles(cft_device *dev, int fmt, const double *src,
                                unsigned char *dst, size_t n);
int cft_archive_demote_doubles(cft_device *dev, int fmt, const unsigned char *src,
                               double *dst, size_t n);

#ifdef __cplusplus
}
#endif
#endif /* CFT_IAS15_INTERNAL_H */
