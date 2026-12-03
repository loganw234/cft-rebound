/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The Simulationarchive field descriptors for struct cft_ias15_state,
 * as macros, so that exactly one file defines the list and everything
 * else refers to it.
 *
 * They were in src/cft_archive.c as file-scope statics, which meant the
 * registered integrator could not name them: src/cft_ias15_fields.c is
 * linked into every drop-in target and src/cft_archive.c is not, so
 * registration installed an empty list and REBOUND could not resolve a
 * single cft_ field on read. tests/gate_real.c is the gate that caught
 * it.
 *
 * Adding a blob means adding one line to CFT_FD_BLOBS, and the same for
 * every other family. The counts are DERIVED from the lists - each is
 * the number of initialisers its macro expands to, CFT_FD_COUNT below -
 * so no count is written down anywhere, here included. Until 2026-11-02
 * they were literals beside the lists, declared once and checked by
 * cft_archive_selftest(), which still walks the list and holds each
 * family to its count, so a field put in the wrong family is caught.
 *
 * ONE LIST FOR EVERY FORMAT (round 6, R7). Until 1.0 a wide field's
 * element_size was the format's width, a compile-time constant, so there
 * were three lists and the right one had to be bound before a save - and
 * the integrator was registered with the binary64 one, so a save above
 * binary64 without cft_archive_bind() wrote every blob at a half or a
 * quarter of its length (R7a, MEASURED). Every wide field is now a BYTE
 * field: element_size 1, and a length member of its own that counts its
 * bytes. REBOUND's writer computes size_data as length x element_size and
 * writes no element size to disk (binarydata.c's REB_POINTER case), so
 * the bytes of every field are what the bound list wrote; its reader
 * leaves size_data / 1 in the length member, so after any load - through
 * cft_archive_load() or REBOUND's own - the length of every buffer the
 * loader allocated is in the state, where the length check
 * (cft_ias15_check_loaded(), src/cft_ias15_internal.h) holds it to the
 * format and the count before anything is copied.
 */
#ifndef CFT_IAS15_FIELDS_H
#define CFT_IAS15_FIELDS_H

#include <stddef.h>
#include "rebound.h"
#include "binarydata.h"
#include "cft_ias15.h"

#define CFT_OFF(m)   offsetof(struct cft_ias15_state, m)

/* THE LENGTH MEMBER OF A POINTER MEMBER, derived from the pointer member
 * itself: each family's pointers are consecutive members of the state
 * (x, v, x0, ..., csb[6]; alias[0][0], ..., alias_csv; t, ..., dt_last),
 * and each family's lengths an array in the same order, so the k-th
 * pointer of a family is counted by element k of its array. No index is
 * written down; the compile-time checks below and cft_archive_selftest()
 * hold each family's pointers to be consecutive and its array to be
 * exactly its count long. */
#define CFT_PTR_INDEX(MEMBER, FIRST) \
    ((CFT_OFF(MEMBER) - CFT_OFF(FIRST)) / sizeof(unsigned char *))
#define CFT_LEN_AT(ARR, MEMBER, FIRST) \
    (CFT_OFF(ARR) + CFT_PTR_INDEX(MEMBER, FIRST) * sizeof(size_t))
/* Is a descriptor's offset_N inside the length array ARR? */
#define CFT_IN_LENGTHS(ARR, OFF_N) \
    ((size_t)(OFF_N) >= CFT_OFF(ARR) && \
     (size_t)(OFF_N) < CFT_OFF(ARR) + sizeof(((struct cft_ias15_state *)0)->ARR))

/* the first pointer member of each family, in the state's member order */
#define CFT_BLOB_FIRST  x
#define CFT_ALIAS_FIRST alias[0][0]
#define CFT_CLOCK_FIRST t

#define CFT_FD_P(NAME, MEMBER) \
    { "", REB_POINTER, "cft_" NAME, CFT_OFF(MEMBER), \
      CFT_LEN_AT(blob_bytes, MEMBER, CFT_BLOB_FIRST), 1, 0 },

#define CFT_FD_L(NAME, MEMBER) \
    CFT_FD_P(NAME "0", MEMBER[0]) CFT_FD_P(NAME "1", MEMBER[1]) \
    CFT_FD_P(NAME "2", MEMBER[2]) CFT_FD_P(NAME "3", MEMBER[3]) \
    CFT_FD_P(NAME "4", MEMBER[4]) CFT_FD_P(NAME "5", MEMBER[5]) \
    CFT_FD_P(NAME "6", MEMBER[6])

/* the wide state, in the order an archive carries it */
#define CFT_FD_BLOBS \
    CFT_FD_P("x0",   x0) \
    CFT_FD_P("v0",   v0) \
    CFT_FD_P("a0",   a0) \
    CFT_FD_P("csx",  csx) \
    CFT_FD_P("csv",  csv) \
    CFT_FD_P("csa0", csa0) \
    CFT_FD_L("g",   g) \
    CFT_FD_L("b",   b) \
    CFT_FD_L("csb", csb) \
    CFT_FD_L("e",   e) \
    CFT_FD_L("br",  br) \
    CFT_FD_L("er",  er) \
    CFT_FD_P("x",   x) \
    CFT_FD_P("v",   v)

/* --------------------------------------------------------------------
 * The alias family: a SECOND blob family, counted separately.
 *
 * These are the arrays REBOUND holds at N_allocated rather than at the
 * live 3N - the six coefficient families read at the MARK's stride,
 * which is what ias15_engine_alias_resize() keeps in its shadow, and
 * the two compensated-summation carries whose tail a regrow reads back.
 * Nothing carried either until 2026-09-11; see the state struct.
 *
 * They are not part of CFT_FD_BLOBS and not reachable through
 * cft_archive_state_blob(), for one reason: their length is
 * hiwater_n_elem and not n_elem. Everything that walks "the blobs" -
 * cft_archive_state_alloc(), the stub in tests/cft_shim_stub.c, the
 * "did it reach memory" check - means blobs of n_elem, and pretending
 * these were more of those would have sized them wrong in four places.
 *
 * ORDER. g, b, e, csb, er, br: ias15_engine_alias_resize()'s fam[6],
 * which is the order the shim publishes into state->alias[][]. The
 * order is arbitrary as long as the two agree - what matters is that a
 * level of one family is never read as a level of another - and
 * cft_archive_selftest() checks the descriptors land on alias[0][0]
 * through alias[5][6] in sequence, so a list edited out of step with
 * the member is caught rather than silently swapping two families.
 * -------------------------------------------------------------------- */
#define CFT_FD_A(NAME, MEMBER) \
    { "", REB_POINTER, "cft_alias_" NAME, CFT_OFF(MEMBER), \
      CFT_LEN_AT(alias_bytes, MEMBER, CFT_ALIAS_FIRST), 1, 0 },

#define CFT_FD_AL(NAME, F) \
    CFT_FD_A(NAME "0", alias[F][0]) CFT_FD_A(NAME "1", alias[F][1]) \
    CFT_FD_A(NAME "2", alias[F][2]) CFT_FD_A(NAME "3", alias[F][3]) \
    CFT_FD_A(NAME "4", alias[F][4]) CFT_FD_A(NAME "5", alias[F][5]) \
    CFT_FD_A(NAME "6", alias[F][6])

#define CFT_FD_ALIAS \
    CFT_FD_AL("g",   0) \
    CFT_FD_AL("b",   1) \
    CFT_FD_AL("e",   2) \
    CFT_FD_AL("csb", 3) \
    CFT_FD_AL("er",  4) \
    CFT_FD_AL("br",  5) \
    CFT_FD_A("csx", alias_csx) \
    CFT_FD_A("csv", alias_csv)

/* The name every alias blob begins with, once, so that the classifier
 * in src/cft_archive.c and the names above cannot drift apart. */
#define CFT_ALIAS_PREFIX "cft_alias_"

#define CFT_FD_S(NAME, TYPE, MEMBER) \
    { "", TYPE, "cft_" NAME, CFT_OFF(MEMBER), 0, 0, 0 },

/* Configuration, what produced the wide bytes, and how the state was
 * restored (cft_provenance; see the member). cft_abi is a char[16] inside the
 * struct, not a char*: REB_STRING dereferences the field as a pointer
 * and REB_POINTER does the same, and no simple dtype is 16 bytes wide,
 * so the two halves go out as uint64 words at their own offsets. The
 * bytes on disk are the string's bytes, in order. */
#define CFT_FD_SCALARS \
    CFT_FD_S("epsilon",          REB_DOUBLE, epsilon) \
    CFT_FD_S("min_dt",           REB_DOUBLE, min_dt) \
    CFT_FD_S("adaptive_mode",    REB_INT,    adaptive_mode) \
    CFT_FD_S("format",           REB_INT,    format) \
    CFT_FD_S("max_iter",         REB_INT,    max_iter) \
    CFT_FD_S("arith_fma",        REB_INT,    arith_fma) \
    CFT_FD_S("accurate",         REB_INT,    accurate) \
    CFT_FD_S("E",                REB_SIZE_T, E) \
    CFT_FD_S("abi_0",            REB_UINT64, cft_abi[0]) \
    CFT_FD_S("abi_1",            REB_UINT64, cft_abi[8]) \
    CFT_FD_S("constants_digest", REB_UINT64, constants_digest) \
    CFT_FD_S("iterations_max_exceeded", REB_UINT64, iterations_max_exceeded) \
    CFT_FD_S("provenance",       REB_INT,    provenance) \
    CFT_FD_S("hiwater_n_elem",   REB_SIZE_T, hiwater_n_elem)
#define CFT_FD_LAST \
    CFT_FD_S("n_elem",           REB_SIZE_T, n_elem)      /* the last an older build knows: NOTE 3 */
/* cft_n_elem is the last field any build before item 24 knows - only
 * cft_reread, which no such build knows, follows it (CFT_FD_REREAD) - and
 * cft_hiwater_n_elem is among the scalars. Until
 * 1.0 that ordering was load-bearing: every blob's read wrote size_data/8
 * into n_elem, every alias blob's into hiwater_n_elem, and the scalar that
 * followed wrote the truth back. Since 1.0 no read writes either - each
 * wide field has its own length member - so the two scalars are simply
 * read; the order stays because an older build reads this list too
 * (NOTE 3 in src/cft_archive.c). cft_archive_finish_load() still checks
 * both against the file. */

/* THE ARCHIVE'S FORMAT VERSION (round 6, R7): 1, from this build on, in a
 * snapshot whose wide state it published, and 0 in one that holds none it
 * published - a save before the first step, or of a state loaded from
 * before 1.0 and not stepped since (item 19). An archive without it was
 * written before 1.0. Appended just before
 * cft_n_elem for the reason the byte fields below are: an older build's
 * reader stops at the first name it does not know, and in this place a
 * single snapshot loses only cft_n_elem there, which such a build repairs
 * from the file. */
#define CFT_FD_VERSION \
    CFT_FD_S("archive_version",  REB_UINT32, archive_version)

/* --------------------------------------------------------------------
 * The byte fields appended 2026-11-02: the clock family and the identity.
 * They were byte fields first, and every wide field is one now; what
 * stays particular to them is where they sit.
 *
 * THE CLOCK FAMILY is the engine's wide clock and steps, one element of
 * the format's width each, each counted by its own clock_field_bytes[]
 * since 1.0 (all five shared clock_bytes before, so a load saw only the
 * length of the last one read). Its ORDER is cft_archive_state_clock()'s,
 * and cft_archive_selftest() checks that the two agree, as it does for
 * the alias family. THE IDENTITY is the producer's statement of what it
 * ran on. The state struct says what each member means.
 *
 * WHERE THEY GO. Just before cft_archive_version and cft_n_elem, after
 * all the other fields of this list that an older build knows;
 * cft_archive_selftest() holds them there. An older build's reader stops
 * a snapshot at the first name it does not know (binarydata.c's
 * REB_FIELD_NOT_FOUND, `goto finish_fields`). So in this position, when
 * such a build reads a SINGLE SNAPSHOT with no function pointers set, it
 * loses, of the fields it knows, only cft_n_elem, which its
 * cft_archive_finish_load() has always repaired from the file. (REBOUND's
 * function-pointer flag, written after this list, goes unread too; with
 * none set it is 0 and says nothing.) That is all the position buys.
 * Three things go wrong regardless, as they would for any field appended
 * to this list:
 *   - on ANY snapshot, a single one included, REBOUND's function-pointer
 *     warning is lost there;
 *   - such a build appending to such an archive writes a snapshot that
 *     no build can read;
 *   - a snapshot this build appends after a removal is refused there.
 * tools/check_archive.py states that limit, with the measurements, and
 * what a user must not do.
 * -------------------------------------------------------------------- */
#define CFT_FD_B(NAME, MEMBER, LEN) \
    { "", REB_POINTER, "cft_" NAME, CFT_OFF(MEMBER), CFT_OFF(LEN), 1, 0 },
#define CFT_FD_C(NAME, MEMBER) \
    { "", REB_POINTER, "cft_" NAME, CFT_OFF(MEMBER), \
      CFT_LEN_AT(clock_field_bytes, MEMBER, CFT_CLOCK_FIRST), 1, 0 },

#define CFT_FD_CLOCK \
    CFT_FD_C("t",       t) \
    CFT_FD_C("t_hi",    t_hi) \
    CFT_FD_C("t_lo",    t_lo) \
    CFT_FD_C("dt",      dt) \
    CFT_FD_C("dt_last", dt_last)

#define CFT_FD_IDENTITY \
    CFT_FD_B("identity", identity, identity_bytes)

/* A RE-READ PENDING AT THE SAVE (round 6, R7, item 24): a scalar in every
 * save, as cft_archive_version is - 1 while a re-read is pending between
 * steps at accurate = 0, 0 otherwise (the state struct says why it is not
 * a buffer). It is the one field AFTER cft_n_elem: a build that does not
 * know it - every build before item 24, 1.0's own development builds among
 * them - reads every field it knows, cft_n_elem included, and stops its
 * reading of the snapshot here (NOTE 3 and NOTE 6 in src/cft_archive.c); a
 * build before 1.0 stops at cft_archive_version, earlier still. */
#define CFT_FD_REREAD \
    CFT_FD_S("reread",           REB_UINT32, reread)

/* The first member appended on 2026-11-02. Every field whose member is
 * at or past it is one an archive written before that day does not
 * carry: what cft_archive_selftest() holds to the end of each list, and
 * what tests/gate_real.c leaves out to write such an archive itself. */
#define CFT_OFF_APPENDED_2026_11_02 CFT_OFF(t)

#define CFT_FD_LIST { CFT_FD_BLOBS CFT_FD_ALIAS CFT_FD_SCALARS \
                      CFT_FD_CLOCK CFT_FD_IDENTITY CFT_FD_VERSION CFT_FD_LAST \
                      CFT_FD_REREAD { 0 } }

/* The counts, each derived from its own list: the number of initialisers
 * the macro expands to. An integer constant expression - the compound
 * literal is the operand of sizeof and is never evaluated - so it can
 * size an array. */
#define CFT_FD_COUNT(...) \
    ((int)(sizeof((const struct reb_binarydata_field_descriptor[]){ __VA_ARGS__ }) \
           / sizeof(struct reb_binarydata_field_descriptor)))

/* Blobs of n_elem elements - CFT_FD_BLOBS, and what
 * cft_archive_state_blob() walks. */
#define CFT_N_BLOBS       CFT_FD_COUNT(CFT_FD_BLOBS)
/* Blobs of hiwater_n_elem elements - CFT_FD_ALIAS: six families of
 * seven levels, plus csx and csv. A separate count because it is a
 * separate length; see the comment above CFT_FD_A. */
#define CFT_N_ALIAS_BLOBS CFT_FD_COUNT(CFT_FD_ALIAS)
/* The plain scalars, cft_archive_version, cft_n_elem and cft_reread
 * included. */
#define CFT_N_SCALARS     CFT_FD_COUNT(CFT_FD_SCALARS CFT_FD_VERSION CFT_FD_LAST CFT_FD_REREAD)
/* The clock family, and the identity's one field. */
#define CFT_N_CLOCK_BLOBS CFT_FD_COUNT(CFT_FD_CLOCK)
#define CFT_N_IDENTITY    CFT_FD_COUNT(CFT_FD_IDENTITY)

/* Each family's length array is exactly its count long, and each
 * family's pointers are consecutive members, so that CFT_LEN_AT() maps
 * the k-th pointer onto the k-th length and nothing past the array: held
 * at compile time (C99 has no _Static_assert; an array of negative size
 * is the error) and again by cft_archive_selftest() at run time. */
#define CFT_LEN_COUNT(ARR) (sizeof(((struct cft_ias15_state *)0)->ARR) / sizeof(size_t))
#define CFT_CHECK(NAME, COND) typedef char NAME[(COND) ? 1 : -1]
CFT_CHECK(cft_check_blob_bytes,  CFT_LEN_COUNT(blob_bytes)        == (size_t)CFT_N_BLOBS);
CFT_CHECK(cft_check_alias_bytes, CFT_LEN_COUNT(alias_bytes)       == (size_t)CFT_N_ALIAS_BLOBS);
CFT_CHECK(cft_check_clock_bytes, CFT_LEN_COUNT(clock_field_bytes) == (size_t)CFT_N_CLOCK_BLOBS);
CFT_CHECK(cft_check_blob_span,   CFT_PTR_INDEX(csb[6], CFT_BLOB_FIRST)   == (size_t)CFT_N_BLOBS - 1);
CFT_CHECK(cft_check_alias_span,  CFT_PTR_INDEX(alias_csv, CFT_ALIAS_FIRST) == (size_t)CFT_N_ALIAS_BLOBS - 1);
CFT_CHECK(cft_check_clock_span,  CFT_PTR_INDEX(dt_last, CFT_CLOCK_FIRST) == (size_t)CFT_N_CLOCK_BLOBS - 1);

/* The one list, defined in src/cft_ias15_fields.c: the integrator
 * registers it, and every save and every load at every format goes
 * through it. */
extern const struct reb_binarydata_field_descriptor cft_ias15_field_descriptor_list[];

#endif /* CFT_IAS15_FIELDS_H */
