/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * The version a library was compiled with (include/cft_rebound_version.h).
 * One object, linked into libcft_ias15.a, libcft_rebound.a and the
 * Python shared library alike, as src/cft_supported.c is: so whichever
 * of them a program links, cft_rebound_version() answers for that one.
 */
#include "cft_rebound_version.h"

const char *cft_rebound_version(void){
    return CFT_REBOUND_VERSION;
}
