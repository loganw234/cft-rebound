/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * cft_rebound_reb.h - how cft-rebound's installed headers include
 * REBOUND's rebound.h, so that a C++ program compiles and links against
 * them (round 6, R7, item 1). Not an interface of its own: it declares
 * nothing, and cft_rebound.h and cft_ias15.h include it.
 *
 * REBOUND's headers are C99 and nothing more (R7a, MEASURED at REBOUND
 * bdfda4bd, which is 5.1.1 and six commits):
 *   - rebound.h has no `extern "C"`, so C++ mangles every reb_* name it
 *     declares and the link finds none of them;
 *   - integrator_whfast.h:69, which rebound.h includes, uses C99's bare
 *     `restrict`, which no C++ compiler accepts.
 * So rebound.h is included here inside `extern "C"`, with `restrict`
 * mapped to the compiler's own spelling for exactly as long as it takes
 * and unmapped after. Its three standard headers come first, outside the
 * block, so they are C++'s own. A C++ program that includes rebound.h
 * itself before any of cft-rebound's headers gets REBOUND's unwrapped
 * declarations; include one of cft-rebound's first, or wrap rebound.h the
 * same way.
 */
#ifndef CFT_REBOUND_REB_H
#define CFT_REBOUND_REB_H

#include <stdlib.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
#  ifndef restrict
#    if defined(_MSC_VER)
#      define restrict __restrict
#    else
#      define restrict __restrict__
#    endif
#    define CFT_REBOUND_REB_MAPPED_RESTRICT
#  endif
extern "C" {
#endif

#include "rebound.h"

#ifdef __cplusplus
}
#  ifdef CFT_REBOUND_REB_MAPPED_RESTRICT
#    undef restrict
#    undef CFT_REBOUND_REB_MAPPED_RESTRICT
#  endif
#endif

#endif /* CFT_REBOUND_REB_H */
