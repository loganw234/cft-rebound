/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * cft-rebound's limits, for a caller: the one number that bounds what
 * either entry point integrates (round 6, R7, item 3).
 *
 * Dependency-free on purpose - no rebound.h, no cft.h - because the
 * engine includes it too (src/ias15_limits.h derives its own cap from it,
 * and the engine cannot include rebound.h), and a caller may want the
 * number without either library's headers. Installed by `make install`.
 */
#ifndef CFT_REBOUND_LIMITS_H
#define CFT_REBOUND_LIMITS_H

/* The most bodies one system may have, at every format and through every
 * entry point: the drop-in, the subprocess API and the standalone program
 * refuse a simulation with more, by name (cft_rebound_check(), the
 * drop-in's refusal, the program's problem reader). For an ensemble it
 * bounds each system. */
#define CFT_REBOUND_MAX_BODIES 1024

#endif /* CFT_REBOUND_LIMITS_H */
