/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * cft-rebound's version: the one place it is written (ROUND6.md, D9).
 *
 * Semantic versioning, MAJOR.MINOR.PATCH with an optional pre-release
 * after a hyphen: "MAJOR.MINOR.PATCH-dev" until the release candidate's
 * commit, which sets the suffix to "" and so makes it "MAJOR.MINOR.PATCH".
 * The examples below write the string as <version>. Edit the four
 * macros below and nothing else: every other place the version appears
 * derives from them.
 *
 *   CFT_REBOUND_VERSION    the string, <version>, assembled below from
 *                          the four, so the string and the numbers cannot
 *                          disagree
 *   cft_rebound_version()  the same string, compiled into libcft_ias15,
 *                          libcft_rebound and the Python shared library:
 *                          a program compares the library it linked with
 *                          the header it compiled against by
 *                          strcmp(cft_rebound_version(), CFT_REBOUND_VERSION)
 *   ias15_cft --version    "ias15_cft (cft-rebound) <version>"
 *   wave --version         "wave (cft-rebound) <version>"
 *   the identity           cft_rebound=<version>, the first word of the
 *                          record's `# identity` line and of the archive's
 *                          cft_identity (src/ias15_engine.h,
 *                          ias15_engine_identity()), and of wave's
 *   cft_rebound.__version__  Python's, read from this file at import
 *
 * tools/check_version.py reads this file and holds every one of those
 * to it, in every tier.
 *
 * Installed by `make install` beside cft_rebound.h, which includes it,
 * as does cft_ias15.h; so a program that includes either has the macros
 * and the declaration. Not libcft's version, which is its own ABI
 * (cft_abi_version(), the record's impl=libcft-<major>.<minor>).
 */
#ifndef CFT_REBOUND_VERSION_H
#define CFT_REBOUND_VERSION_H

#define CFT_REBOUND_VERSION_MAJOR  1
#define CFT_REBOUND_VERSION_MINOR  0
#define CFT_REBOUND_VERSION_PATCH  0
/* "" at a release; otherwise a hyphen and a semantic-versioning
 * pre-release, such as "-dev" or "-rc.1" */
#define CFT_REBOUND_VERSION_SUFFIX ""

#define CFT_REBOUND_VERSION_STR_(x) #x
#define CFT_REBOUND_VERSION_STR(x)  CFT_REBOUND_VERSION_STR_(x)
#define CFT_REBOUND_VERSION                              \
    CFT_REBOUND_VERSION_STR(CFT_REBOUND_VERSION_MAJOR) "." \
    CFT_REBOUND_VERSION_STR(CFT_REBOUND_VERSION_MINOR) "." \
    CFT_REBOUND_VERSION_STR(CFT_REBOUND_VERSION_PATCH)     \
    CFT_REBOUND_VERSION_SUFFIX

#ifdef __cplusplus
extern "C" {
#endif

/* CFT_REBOUND_VERSION as the library was compiled: static storage,
 * never NULL. */
const char *cft_rebound_version(void);

#ifdef __cplusplus
}
#endif

#endif /* CFT_REBOUND_VERSION_H */
