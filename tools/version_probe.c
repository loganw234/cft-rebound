/* SPDX-License-Identifier: GPL-3.0-or-later
 * Copyright 2026 the cft-rebound contributors.
 *
 * What tools/check_version.py asks of a LIBRARY (round 6, R1): the
 * version it was compiled with, cft_rebound_version(), beside the header
 * this program was compiled against, CFT_REBOUND_VERSION; and, linked with
 * the drop-in, the identity a drop-in run archives as cft_identity.
 *
 * Built twice from this file (the Makefile's VERSION_PROBES):
 *
 *   build/version_probe          linked with libcft_ias15.a, the drop-in.
 *                                With --format F --archive PATH it also
 *                                registers the integrator, runs a two-body
 *                                orbit at F for --steps steps (4), binds,
 *                                saves PATH and probes what reached it.
 *   build/version_probe_rebound  linked with libcft_rebound.a, the
 *                                subprocess API's library
 *                                (-DVERSION_PROBE_REBOUND): the versions
 *                                only, and one call into the API, so that
 *                                the version is the API library's.
 *
 * One fact a line, its key first; an identity as hex, so that the
 * comparison is of bytes and not of what a console makes of them:
 *
 *   header <CFT_REBOUND_VERSION, as this program was compiled>
 *   library <cft_rebound_version(), from the library it linked>
 *   api format_name=<cft_rebound_format_name(CFT_REBOUND_FP128)>     (rebound only)
 *   run format=<F> status=<r->status> steps_done=<n> N=<n> t=<%a>      (--archive only)
 *   state_identity bytes=<identity_bytes> terminated=<0|1> hex=<the bytes before the terminator>
 *   archive has_cft=<0|1> format=<cft_format> snapshots=<n> provenance=<words>
 *   archive_identity bytes=<identity_bytes> cut=<0|1> hex=<what the probe read>
 *
 * Exit 0 when it ran; 2 when it could not (a usage error, a refused
 * step, a save or probe that failed), with the reason on stderr. It
 * judges nothing: tools/check_version.py does.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cft_rebound_version.h"
#ifdef VERSION_PROBE_REBOUND
#include "cft_rebound.h"
#else
#include "rebound.h"
#include "cft_ias15.h"
#include "cft_archive.h"
#endif

#ifndef VERSION_PROBE_REBOUND
static void put_hex(const char *s, size_t n){
    for (size_t i = 0; i < n; i++) printf("%02x", (unsigned)(unsigned char)s[i]);
}

/* A star and a planet on a circular orbit, exact binary64 values, as
 * tests/gate_real.c's first two bodies. */
static int run_dropin(const char *fmt, const char *path, long steps){
    const int code = cft_ias15_format_code(fmt);
    if (code < 0){
        fprintf(stderr, "version_probe: --format %s: fp64, fp128 or fp256\n", fmt);
        return 2;
    }
    cft_ias15_register(NULL);
    struct reb_simulation *r = reb_simulation_create();
    r->G = 1.0;
    r->dt = 0.0078125;
    struct reb_particle p;
    memset(&p, 0, sizeof p); p.m = 1.0;                          reb_simulation_add(r, p);
    memset(&p, 0, sizeof p); p.m = 1.0e-3; p.x = 1.0; p.vy = 1.0; reb_simulation_add(r, p);
    struct cft_ias15_state *s = reb_simulation_set_integrator(r, CFT_IAS15_INTEGRATOR_NAME);
    if (!s){
        fprintf(stderr, "version_probe: reb_simulation_set_integrator(\"%s\") failed\n", CFT_IAS15_INTEGRATOR_NAME);
        return 2;
    }
    if (cft_ias15_configure(r, code, 0.0, 0)){
        fprintf(stderr, "version_probe: cft_ias15_configure(%s) refused\n", fmt);
        return 2;
    }
    reb_simulation_steps(r, (size_t)steps);
    printf("run format=%s status=%d steps_done=%llu N=%d t=%a\n", fmt, (int)r->status,
           (unsigned long long)r->steps_done, (int)r->N, r->t);
    if (r->status != REB_STATUS_SUCCESS){
        fprintf(stderr, "version_probe: the run stopped with status %d\n", (int)r->status);
        return 2;
    }
    /* The state's own identity, as publish_state() left it. */
    printf("state_identity bytes=%llu terminated=%d hex=", (unsigned long long)s->identity_bytes,
           s->identity && s->identity_bytes && s->identity[s->identity_bytes - 1] == '\0');
    if (s->identity && s->identity_bytes) put_hex(s->identity, s->identity_bytes - 1);
    printf("\n");
    if (cft_archive_bind(r)){
        fprintf(stderr, "version_probe: cft_archive_bind failed\n");
        return 2;
    }
    remove(path);
    reb_simulation_save_to_file(r, path);
    reb_simulation_free(r);
    /* And what reached the file, read back from it. */
    struct cft_archive_info info;
    memset(&info, 0, sizeof info);
    if (cft_archive_probe(path, 0, &info)){
        fprintf(stderr, "version_probe: cft_archive_probe(%s) failed\n", path);
        return 2;
    }
    printf("archive has_cft=%d format=%d snapshots=%lld provenance=%s\n", info.has_cft, info.format,
           (long long)info.n_snapshots, cft_ias15_provenance_str(info.provenance));
    printf("archive_identity bytes=%llu cut=%d hex=", (unsigned long long)info.identity_bytes, info.identity_cut);
    put_hex(info.identity, strlen(info.identity));
    printf("\n");
    return 0;
}
#endif

int main(int argc, char **argv){
    const char *fmt = NULL, *path = NULL;
    long steps = 4;
    for (int i = 1; i < argc; i++){
        if (!strcmp(argv[i], "--format") && i + 1 < argc) fmt = argv[++i];
        else if (!strcmp(argv[i], "--archive") && i + 1 < argc) path = argv[++i];
        else if (!strcmp(argv[i], "--steps") && i + 1 < argc) steps = atol(argv[++i]);
        else{
            fprintf(stderr, "version_probe: unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    printf("header %s\n", CFT_REBOUND_VERSION);
    printf("library %s\n", cft_rebound_version());
#ifdef VERSION_PROBE_REBOUND
    printf("api format_name=%s\n", cft_rebound_format_name(CFT_REBOUND_FP128));
    (void)steps;
    if (fmt || path){
        fprintf(stderr, "version_probe: this build links the subprocess API's library, which has no drop-in\n");
        return 2;
    }
    return 0;
#else
    if (!fmt != !path || steps < 1){
        fprintf(stderr, "version_probe: --format and --archive go together, with --steps of 1 or more\n");
        return 2;
    }
    return fmt ? run_dropin(fmt, path, steps) : 0;
#endif
}
