/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * The packaging layer: cft_rebound_check() and cft_rebound_steps(),
 * declared in include/cft_rebound.h.
 *
 * THIS IS THE SUBPROCESS FORM. It writes the simulation's particles out
 * as an exact binary64 problem file, runs the `ias15_cft` program on it
 * at the requested format, and rounds the last recorded state back into
 * r->particles. Nothing is approximated on the way in - binary64 is a
 * subset of every wider format, and the problem file carries exact hex
 * floats - and the way out is one correctly rounded conversion per
 * value, done by libcft, which is the definition of the bits in this
 * project.
 *
 * IT IS STILL THE SUBPROCESS FORM, ON PURPOSE. ROADMAP parcel A landed
 * and the registration form exists - src/reb_integrator_cft.c,
 * include/cft_ias15.h, -lcft_ias15 - but this file was NOT rewritten as a
 * wrapper around it. The two are different products: there the engine
 * runs in the caller's address space and the wide state lives across
 * steps; here the caller keeps the engine out of its process and pays
 * one exec per call. A caller who wants the wide state to persist
 * should use the drop-in, which is what examples/dropin.c shows and
 * what the README's "The drop-in" section documents.
 *
 * What that means for a caller of THIS file is unchanged and is the
 * warning in include/cft_rebound.h: the wide state does not survive the
 * call, so ask for a whole run in one call.
 */

#include "cft_rebound.h"
#include "cft_supported.h"
#include "hexfloat.h"
#include "cft.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <process.h>
#define CFT_GETPID _getpid
#else
#include <unistd.h>
#include <sys/wait.h>
#define CFT_GETPID getpid
#endif

/* Where `make install` puts the program: $(PREFIX)/bin/ias15_cft. The
 * root Makefile defines this; if the file is not actually there - the
 * library was built for one prefix and moved, or is being used straight
 * out of the build tree - the search falls through to PATH. */
#ifndef CFT_REBOUND_IAS15_DEFAULT
#define CFT_REBOUND_IAS15_DEFAULT "ias15_cft"
#endif

const char *cft_rebound_format_name(enum cft_rebound_format f){
    switch (f){
        case CFT_REBOUND_FP64:  return "fp64";
        case CFT_REBOUND_FP128: return "fp128";
        case CFT_REBOUND_FP256: return "fp256";
    }
    return "?";
}

static int exists(const char *path){
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

const char *cft_rebound_program_path(const struct cft_rebound_options *opt){
    const char *p;
    if (opt && opt->program && opt->program[0]) return opt->program;
    p = getenv("CFT_REBOUND_IAS15");
    if (p && p[0]) return p;
    if (exists(CFT_REBOUND_IAS15_DEFAULT)) return CFT_REBOUND_IAS15_DEFAULT;
    return "ias15_cft";     /* let PATH decide */
}

/* opt->artifact, then $CFT_REBOUND_ARTIFACT, then NULL for software.
 * src/reb_integrator_cft.c resolve_artifact() is the same rule for the
 * registered integrator; keep them together if either changes. */
static const char *artifact_of(const struct cft_rebound_options *opt){
    const char *p;
    if (opt && opt->artifact && opt->artifact[0]) return opt->artifact;
    p = getenv("CFT_REBOUND_ARTIFACT");
    if (p && p[0]) return p;
    return NULL;
}

static const char *workdir_of(const struct cft_rebound_options *opt){
    const char *p;
    if (opt && opt->workdir && opt->workdir[0]) return opt->workdir;
    if ((p = getenv("TMPDIR")) && p[0]) return p;
    if ((p = getenv("TEMP"))   && p[0]) return p;
    if ((p = getenv("TMP"))    && p[0]) return p;
    return ".";
}

static void say(char *why, size_t n, const char *msg){
    if (why && n){
        size_t k = strlen(msg);
        if (k >= n) k = n - 1;
        memcpy(why, msg, k);
        why[k] = 0;
    }
}

/* ------------------------------------------------------------------ */
/* The refusal list                                                    */
/* ------------------------------------------------------------------ */
/* The list itself is src/cft_supported.c, shared with the registered
 * integrator. The two paths still refuse different sets - this one has
 * no REBOUND driver running between its steps, so collisions and
 * attached ODE sets are out where the drop-in takes them - and that
 * difference is now one column of the table rather than the emergent
 * result of two functions written months apart. README "Scope" is the
 * same list in prose. */
int cft_rebound_check(const struct reb_simulation *r, char *why, size_t n){
    if (!r){ say(why, n, "no simulation"); return 1; }

    struct cft_support_ctx c;
    memset(&c, 0, sizeof c);
    c.r          = r;
    c.have_state = 0;            /* no cft_ias15_state on this path */
    c.E          = 1;
    /* The step criterion the run will actually use, when it can be read
     * at all. This path hands the problem to the standalone program,
     * which takes REBOUND's own ias15 settings; a simulation whose
     * integrator is not "ias15" has none to take, and gets 2 (PRS23) -
     * a supported value, so it refuses nothing and the integrator_name
     * row refuses the simulation first. */
    c.adaptive_mode = 2;
    if (r->integrator.state && r->integrator.name &&
        strcmp(r->integrator.name, "ias15") == 0){
        const struct reb_integrator_ias15_state *s = r->integrator.state;
        c.adaptive_mode = s->adaptive_mode;
    }

    const struct cft_support_row *row =
        cft_support_first_refusal(&c, CFT_PATH_SUBPROCESS);
    if (row){
        char b[768];
        row->say(&c, b, sizeof b);
        say(why, n, b);
        return 1;
    }
    say(why, n, "");
    return 0;
}

/* ------------------------------------------------------------------ */
/* Reading a record back: wide hex text -> correctly rounded binary64  */
/* ------------------------------------------------------------------ */
/* src/hexfloat.h reads binary64 hex text only, and refuses anything
 * that would need rounding - deliberately, because a binary64 record
 * must never hold a value that does. A binary128 or binary256 record
 * does, on almost every line, so the conversion here goes through
 * libcft's own cft_from_hex_char at CFT_FP64 with roundTiesToEven. That
 * is the "binary64 VIEW" of ROADMAP.md, produced by the library that
 * defines what the bits mean rather than by a parser written twice. */
static int widehex_to_double(cft_device *dev, const char *const *in, double *out,
                             size_t n, const char **bad){
    size_t bad_index = 0;
    uint32_t flags = 0;
    cft_status st = cft_from_hex_char(dev, CFT_FP64, CFT_RNE, in, out, n, &bad_index, &flags);
    if (st != CFT_OK){ if (bad) *bad = in[bad_index]; return 1; }
    return 0;
}

/* the tokens of the last "sample" line, and the trailing summary */
struct record {
    char  **tok;      /* tokens of the last sample line */
    size_t  ntok;
    char    tail[512];
};

static void record_free(struct record *rec){
    size_t i;
    if (!rec->tok) return;
    for (i = 0; i < rec->ntok; i++) free(rec->tok[i]);
    free(rec->tok);
    rec->tok = NULL; rec->ntok = 0;
}

/* One line of any length into *buf, growing it as it goes; NULL at the
 * end of the file or if memory runs out (*oom says which).
 *
 * Until round 6 the record was read through one fgets() buffer of
 * 1 << 16 bytes. A sample line is every body's six coordinates in the
 * run's format, about 130 characters a body at binary64, 220 at binary128
 * and 406 at binary256, so it passed that buffer near 505, 297 and 162
 * bodies, all under the 1,024 cap: the first piece still began "sample ",
 * and the call failed with "record has N fields, expected M" (MEASURED,
 * round 6's R3). mingw64 has no POSIX getline(), so this is fgets() in a
 * loop that doubles the buffer until a newline arrives. */
static char *read_line(FILE *f, char **buf, size_t *cap, int *oom){
    size_t n = 0;
    *oom = 0;
    for (;;){
        size_t room = *cap - n;
        if (room > (size_t)0x7fffffff) room = 0x7fffffff;   /* fgets takes an int */
        if (!fgets(*buf + n, (int)room, f)) return n ? *buf : NULL;
        n += strlen(*buf + n);
        if (n && (*buf)[n - 1] == '\n') return *buf;
        if (n + 1 < *cap) return *buf;            /* the last line, with no newline */
        {
            size_t nc = *cap * 2;
            char *nb = realloc(*buf, nc);
            if (!nb){ *oom = 1; return NULL; }
            *buf = nb;
            *cap = nc;
        }
    }
}

/* 0 with the last sample line's words in *rec, at most nfields of them,
 * and in *nwords how many words that line has; 1 if there is no file or
 * no sample line; 2 if memory ran out, on a line or on a word. It prints
 * nothing: the caller's one line says which (round 6, R7c, item 35 - this
 * printed a line of its own on the way out, and the caller a second).
 *
 * Every word is counted, kept or not. Until round 6 the count stopped
 * where the keeping did, so a line with more words than nfields - a third
 * body's for two - passed the caller's count, its first nfields words
 * were read as the run, and the exact-time pair after the bar was dropped
 * (MEASURED by VR7c: rc 0, r written, t_hi and t_lo the third body's x and
 * y). The program never writes one; another version of it might. */
static int record_read(const char *path, struct record *rec, size_t nfields, size_t *nwords){
    FILE *f = fopen(path, "r");
    char *line;
    size_t cap = 1 << 16;
    int oom = 0;
    memset(rec, 0, sizeof *rec);
    *nwords = 0;
    if (!f) return 1;
    line = malloc(cap);
    if (!line){ fclose(f); return 2; }
    while (read_line(f, &line, &cap, &oom)){
        if (!strncmp(line, "sample ", 7)){
            char *save = line, *t;
            size_t k = 0, words = 0;
            record_free(rec);
            rec->tok = malloc(nfields * sizeof *rec->tok);
            if (!rec->tok){ oom = 1; break; }
            for (t = strtok(save, " \t\r\n"); t; t = strtok(NULL, " \t\r\n")){
                if (!strcmp(t, "|")) break;          /* the exact-time pair follows */
                words++;
                if (k >= nfields) continue;
                rec->tok[k] = malloc(strlen(t) + 1);
                if (!rec->tok[k]){ oom = 1; break; }
                strcpy(rec->tok[k], t);
                k++;
            }
            /* the two exact-time words after the bar, appended */
            for (t = oom ? NULL : strtok(NULL, " \t\r\n"); t; t = strtok(NULL, " \t\r\n")){
                words++;
                if (k >= nfields) continue;
                rec->tok[k] = malloc(strlen(t) + 1);
                if (!rec->tok[k]){ oom = 1; break; }
                strcpy(rec->tok[k], t);
                k++;
            }
            rec->ntok = k;                           /* the words held, freed by record_free */
            *nwords = words;                         /* the words the line has */
            if (oom) break;
        }else if (!strncmp(line, "# steps_done=", 13)){
            strncpy(rec->tail, line + 2, sizeof rec->tail - 1);
            rec->tail[sizeof rec->tail - 1] = 0;
        }
    }
    free(line);
    fclose(f);
    if (oom){
        record_free(rec);
        return 2;
    }
    return rec->ntok ? 0 : 1;
}

/* What system() said about the program, in words, for the one line a
 * failure prints. POSIX hands back a wait status; cmd.exe hands back the
 * program's own exit code, which is an NTSTATUS (0xC0000005 and the like)
 * when the program crashed. */
static void describe_status(int status, char *b, size_t n){
#ifdef _WIN32
    if (status == -1) snprintf(b, n, "could not be started: no command processor ran it");
    else if (status < 0 || status > 255) snprintf(b, n, "exited with status 0x%08X", (unsigned)status);
    else snprintf(b, n, "exited with status %d", status);
#else
    if (status == -1) snprintf(b, n, "could not be started: no shell ran it");
    else if (WIFEXITED(status)) snprintf(b, n, "exited with status %d", WEXITSTATUS(status));
    else if (WIFSIGNALED(status)) snprintf(b, n, "was ended by signal %d", WTERMSIG(status));
    else snprintf(b, n, "ended with wait status %d", status);
#endif
}

static long tail_long(const char *tail, const char *key, long dflt){
    const char *p = strstr(tail, key);
    return p ? atol(p + strlen(key)) : dflt;
}
static double tail_double(const char *tail, const char *key, double dflt){
    const char *p = strstr(tail, key);
    return p ? atof(p + strlen(key)) : dflt;
}

/* ------------------------------------------------------------------ */
/* The call                                                            */
/* ------------------------------------------------------------------ */
int cft_rebound_steps(struct reb_simulation *r, long nsteps,
                      const struct cft_rebound_options *opt,
                      struct cft_rebound_result *res){
    struct cft_rebound_options defaults;
    char why[256];
    char probpath[1024], recpath[1024], cmd[4096];
    const char *dir, *prog, *art;
    FILE *f;
    size_t i, N, nfields, nvals, nwords = 0;
    cft_device *dev = NULL;
    cft_status st;
    /* Initialised here, because `out:` frees it on every path, and the
     * program's failure reaches `out:` before record_read() fills it. From
     * 2436833 (2026-09-10) to round 6 it was not: every failed program run
     * freed stack garbage and crashed the caller, exit 139 (round 6, R5,
     * MEASURED; R7c's item 35, which tests/gate_subprocess.c section 4
     * holds, a crash failing by name in a child). */
    struct record rec = { NULL, 0, "" };
    double *vals = NULL;
    const char **in = NULL;
    const char *bad = NULL;
    int rc = 1;

    if (!opt){ memset(&defaults, 0, sizeof defaults); opt = &defaults; }
    if (nsteps < 0){ fprintf(stderr, "cft_rebound: nsteps must not be negative\n"); return 1; }
    if (cft_rebound_check(r, why, sizeof why)){
        fprintf(stderr, "cft_rebound: %s\n", why);
        return 1;
    }
    N = r->N;
    dir  = workdir_of(opt);
    prog = cft_rebound_program_path(opt);
    art  = artifact_of(opt);
    sprintf(probpath, "%.900s/cft_rebound_%d.problem", dir, (int)CFT_GETPID());
    sprintf(recpath,  "%.900s/cft_rebound_%d.record",  dir, (int)CFT_GETPID());
    /* prog comes from the caller or the environment and is otherwise
     * unbounded; 200 covers the flags and their arguments. Fail rather
     * than truncate - a truncated path is a wrong path. */
    if (strlen(prog) + strlen(probpath) + strlen(recpath)
        + (art ? strlen(art) : 0) + 200 > sizeof cmd){
        fprintf(stderr, "cft_rebound: the command line would not fit in %lu bytes;"
                        " use a shorter program or workdir path\n", (unsigned long)sizeof cmd);
        return 1;
    }

    /* the problem: exact binary64 hex, so nothing is rounded going in */
    f = fopen(probpath, "w");
    if (!f){ fprintf(stderr, "cft_rebound: cannot write %s\n", probpath); return 1; }
    fprintf(f, "# written by cft_rebound_steps()\n");
    { char b[40]; hexfloat_print(r->G, b); fprintf(f, "name rebound\nG %s\nN %lu\n", b, (unsigned long)N); }
    for (i = 0; i < N; i++){
        const struct reb_particle *p = &r->particles[i];
        char m[40], x[40], y[40], z[40], vx[40], vy[40], vz[40];
        hexfloat_print(p->m, m);   hexfloat_print(p->x, x);   hexfloat_print(p->y, y);
        hexfloat_print(p->z, z);   hexfloat_print(p->vx, vx); hexfloat_print(p->vy, vy);
        hexfloat_print(p->vz, vz);
        fprintf(f, "body p%lu %s %s %s %s %s %s %s\n", (unsigned long)i, m, x, y, z, vx, vy, vz);
    }
    fclose(f);

    /* the run. dt and epsilon go across as exact hex floats, so the
     * program starts from the same bits this process holds. */
    {
        char dtb[40], epsb[40];
        int k;
        hexfloat_print(r->dt, dtb);
        hexfloat_print(opt->epsilon, epsb);
        k = sprintf(cmd, "\"%s\" --format %s --problem \"%s\" --dt %s --epsilon %s"
                         " --steps %ld --sample %ld --quiet",
                    prog, cft_rebound_format_name(opt->format), probpath, dtb, epsb,
                    nsteps, nsteps > 0 ? nsteps : 1);
        /* The corrector's pass cap. ias15_cft defaults to REBOUND's 12 at
         * every format, and that is right at binary64 - it is part of what
         * makes the binary64 run REBOUND's own, bit for bit - but wrong
         * above it: docs/VALIDATION.md measures 2-3 passes a step at
         * binary64, 4-9 at binary128 and 10-20 at binary256, so at
         * binary256 a cap of 12 is hit on essentially every step and the
         * corrector is truncated rather than converged. The caps below sit
         * clear of those measured counts (60 is what this repository's own
         * binary256 runs use); a converged step exits early, so a cap only
         * costs anything when it is actually reached, and the result says
         * when it was. */
        {
            int mi = opt->max_iter;
            if (mi <= 0) mi = (opt->format == CFT_REBOUND_FP256) ? 60
                            : (opt->format == CFT_REBOUND_FP128) ? 24
                            : 0;    /* binary64: leave REBOUND's 12 alone */
            if (mi > 0) k += sprintf(cmd + k, " --max-iter %d", mi);
        if (r->softening != 0.0){
            char sb[40];
            hexfloat_print(r->softening, sb);
            k += sprintf(cmd + k, " --softening %s", sb);
        }
        if (opt->min_dt != 0.0){
            char mb[40];
            hexfloat_print(opt->min_dt, mb);
            k += sprintf(cmd + k, " --min-dt %s", mb);
        }
        }
        /* The step criterion. It comes from the SIMULATION rather than
         * from opt, the way epsilon and max_iter do, because it is
         * REBOUND's own ias15 setting and cft_rebound_check() already
         * reads it there to decide whether to refuse it.
         *
         * It was not forwarded at all until 2026-09-11, which made the
         * refusal check a liar: a simulation asking for AARSETH85 was
         * accepted and then integrated at PRS23, with nothing saying
         * so. The default is 2 and passing it explicitly costs nothing,
         * so it goes across unconditionally rather than only when it
         * differs - a flag that is sometimes absent is a flag whose
         * absence has to mean something. */
        {
            int am = 2;
            if (r->integrator.state && r->integrator.name &&
                strcmp(r->integrator.name, "ias15") == 0){
                const struct reb_integrator_ias15_state *s = r->integrator.state;
                am = s->adaptive_mode;
            }
            k += sprintf(cmd + k, " --adaptive-mode %d", am);
        }
        if (art) k += sprintf(cmd + k, " --artifact \"%s\"", art);
        k += sprintf(cmd + k, " > \"%s\"", recpath);
        (void)k;
    }
    /* Not "cft_rebound: ", which begins the one line a failure prints: with
     * this echo it began two, and a caller who took the first got the
     * command, not the failure (round 6, VR7c's finding 1; R7c). */
    if (opt->verbose) fprintf(stderr, "cft_rebound runs: %s\n", cmd);
    {
        /* cmd.exe eats the outer pair of quotes when the string starts
         * with one, so a quoted program path needs a second pair. */
        int status;
#ifdef _WIN32
        char wrapped[4200];
        sprintf(wrapped, "\"%s\"", cmd);
        status = system(wrapped);
#else
        status = system(cmd);
#endif
        /* ONE line, as the header promises: until round 6 (R7c, item 35)
         * this was two, a "failed" line and a question. Whatever the
         * program or the shell printed comes before it, theirs. */
        if (status != 0){
            char how[96];
            describe_status(status, how, sizeof how);
            fprintf(stderr, "cft_rebound: %s failed: it %s (see the record file %s; if it did not"
                            " start, is ias15_cft on PATH, or CFT_REBOUND_IAS15 set?)\n", prog, how, recpath);
            goto out;
        }
    }

    /* "sample" k step | t dt_next dt_last E | 6 per body | t_hi t_lo:
     * three words of label, then every number of the line. */
    nfields = 3 + 4 + 6 * N + 2;
    nvals   = nfields - 3;
    {
        const int got = record_read(recpath, &rec, nfields, &nwords);
        if (got == 2){
            fprintf(stderr, "cft_rebound: out of memory reading the record %s\n", recpath);
            goto out;
        }
        if (got){
            fprintf(stderr, "cft_rebound: no record in %s\n", recpath);
            goto out;
        }
    }
    /* every word of the line counted, so too long fails as too short does */
    if (nwords != nfields){
        fprintf(stderr, "cft_rebound: record has %lu fields, expected %lu\n",
                (unsigned long)nwords, (unsigned long)nfields);
        goto out;
    }

    st = cft_open(NULL, 0, &dev);   /* software backend: no card is touched */
    if (st != CFT_OK){
        fprintf(stderr, "cft_rebound: cft_open: %s\n", cft_strerror(st));
        goto out;
    }
    /* every hex word of the line at once, correctly rounded to binary64 */
    vals = malloc(nvals * sizeof *vals);
    in   = malloc(nvals * sizeof *in);
    if (!vals || !in){ fprintf(stderr, "cft_rebound: out of memory\n"); goto out; }
    for (i = 3; i < nfields; i++) in[i - 3] = rec.tok[i];
    if (widehex_to_double(dev, in, vals, nvals, &bad)){
        fprintf(stderr, "cft_rebound: cannot read \"%s\" from the record\n", bad ? bad : "?");
        goto out;
    }

    /* the binary64 view, back into REBOUND */
    for (i = 0; i < N; i++){
        struct reb_particle *p = &r->particles[i];
        const double *b = vals + 4 + 6 * i;
        p->x  = b[0]; p->y  = b[1]; p->z  = b[2];
        p->vx = b[3]; p->vy = b[4]; p->vz = b[5];
    }
    r->t            = vals[0];
    r->dt           = vals[1];
    r->dt_last_done = vals[2];
    r->steps_done  += (uint64_t)atol(rec.tok[2]);

    if (res){
        memset(res, 0, sizeof *res);
        res->t        = vals[0];
        res->dt_next  = vals[1];
        res->dt_last  = vals[2];
        res->energy   = vals[3];
        strncpy(res->energy_hex, rec.tok[6], sizeof res->energy_hex - 1);
        res->energy_hex[sizeof res->energy_hex - 1] = 0;
        res->t_hi     = vals[nvals - 2];
        res->t_lo     = vals[nvals - 1];
        res->steps_done          = tail_long(rec.tail, "steps_done=", 0);
        res->steps_rejected      = tail_long(rec.tail, "steps_rejected=", 0);
        res->iterations_max_exceeded = tail_long(rec.tail, "iterations_max_exceeded=", 0);
        res->mean_pc_iterations  = tail_double(rec.tail, "mean_pc_iterations=", 0.0);
        res->max_pc_iterations   = (int)tail_long(rec.tail, "max_pc_iterations=", 0);
        res->seconds             = tail_double(rec.tail, "seconds=", 0.0);
    }
    rc = 0;

out:
    if (dev) cft_close(dev);
    free(vals);
    free((void *)in);
    record_free(&rec);
    remove(probpath);
    if (rc == 0) remove(recpath);
    return rc;
}
