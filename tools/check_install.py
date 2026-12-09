#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""check_install (round 6, R6): what `make install` and `make uninstall` do
to a directory, and whether what they install runs outside the build's
own shell. check_headers holds the headers and the link lines; this holds
the rest.

    python tools/check_install.py --make "make OS=Windows_NT ..." \
        [--build build] [--reb third_party/rebound/src] [--cc cc] [--work DIR]
        [--up-to-date "all wave-host ..."] [--keep]

--make is the make command, with the variables the tree was built with; it
is split as a POSIX shell would. Every install is staged through DESTDIR
into a directory of its own under --work (default build/istage), so
nothing outside it is touched, and PREFIX is left alone, since it is
compiled into libcft_rebound.

  1. AN INSTALL OVER ONE FROM BEFORE 1.0. A pre-1.0 install put
     cft_ias15_state.h in INCLUDEDIR; 1.0 has no such header. That header,
     planted as such a build installed it (ff34c40^'s src/cft_ias15_state.h,
     the last of them, below), must be gone after the install, and the
     install's output must say so by its path. A file of that name that
     no install of ours wrote (no CFT_IAS15_STATE_ABI) must be left, and
     that said too.
  2. WAVE beside ias15_cft. BINDIR holds both programs, and each answers
     --version with "<name> (cft-rebound) <version>", one version.
  3. UNINSTALL. After an install over the pre-1.0 header, `make uninstall`
     leaves no file in the stage: everything either install put there is
     gone, wave and the old header included. Beside the foreign file it
     leaves that file only. Over a pre-1.0 header alone, with no 1.0
     install before it, `make uninstall` removes it too, and says so.
  4. THE PROGRAMS OUTSIDE THE BUILD'S SHELL. On Windows, every installed
     .exe, and a drop-in program built by the install's printed drop-in
     line (examples/dropin.c), imports no lib*.dll - MSYS2's runtime DLLs,
     which no other shell's search path has - read from `objdump -p`.
     Then each is run with PATH holding only the Windows directories:
     `ias15_cft --version`, `wave --version`, and the drop-in program,
     whose output must be what the same program prints in the build's
     shell. Elsewhere the drop-in program is built and run once, as a
     check of the printed line.
     4b. EXAMPLES/MAKEFILE, as a user copies it (round 6, R6, item 8): in a
     copy of examples/ under the work directory, `make PREFIX=<the stage's>`
     builds roundtrip (the subprocess line) and dropin (the drop-in line),
     with REBOUND from the build. On Windows neither imports a lib*.dll,
     and its dropin prints, in the build's shell and from a plain one,
     what the printed line's printed, byte for byte. roundtrip is built,
     not run.
  5. UP TO DATE (with --up-to-date GOALS): `make -q GOALS` returns 0 in
     the built tree, so a second `make` has nothing to do; if it does not,
     the rest of this step is not run, since in a suite tier a make here
     would build what a later leg reads. After a `make programs`, which
     rewrites every programs/*.cfta, it still returns 0, and
     `make -n GOALS` lists no command. Then the first gravity .cfta is made
     newer than the header that holds its image, as in a tree built before
     1.0: one `make GOALS` must settle that, with neither file's bytes
     changed, and `make -q GOALS` return 0 again. That make runs gravity's
     embedding, and on Windows every make here runs with
     NODEFAULTCURRENTDIRECTORYINEXEPATH=1 (make_env, item 9). Then
     tools/embed_programs.py and cft-asm are made newer, as a touch, a
     comment edit, a checkout or a pin move that rebuilds cft-asm leaves
     them, with what they write the same (item 13): one `make GOALS` must
     run both embeddings once, rewrite neither header, relink nothing, and
     leave `make -q GOALS` at 0 and `make -n GOALS` listing no command (a
     header recipe of `+@:` printed `:` there). The three files' times,
     and the two embedding stamps', are then put back as they were, and
     `make -q GOALS` must return 0 and `make -n GOALS` list no command.
     Each input is made newer 50 ms into the next whole second after the
     make before, and must be newer in whole seconds than the header or
     the stamps: GNU make 3.81 compares whole seconds, and on macOS it took
     an input set in the second the make before wrote a stamp in as not
     newer, so one embedding ran, not two (round 6, R8, M6).
  6. A TREE UNDER A PATH WITH A SPACE (round 6, R6, item 12). Items 9 and
     11 gave cft-asm by its absolute path, which holds the tree's, and in a
     tree under C:\\Users\\First Last\\ `make` split it at the space. So
     what `make all example` reads is copied under <work>/sp ace/, from
     clean (the clone's libcft.a and cft-asm included), and built there:
     `make all example` returns 0, which installs with a PREFIX holding the
     space and builds and runs both examples against it; both embedded
     headers are the tree's byte for byte; the install's four printed
     lines, split as a POSIX shell splits them, hold its include and lib
     directories one word each; the tiers' stage, `make
     $(B)/hstage/install.log`, returns 0 and stages the headers, since its
     DESTDIR is the tree's own path; `make install-python-lib` into that
     PREFIX returns 0 and puts the library in its lib/; neither of those
     two makes a directory at the part before the space, each charged
     only with what it made; and `make uninstall` with that PREFIX leaves
     no file. install-python-lib is given a stand-in
     file of the library's name, with `-o` so that make does not build
     it: on Windows the library links a REBOUND wheel, which nothing else
     here needs, and what is held is the rule's paths, not the library.
     Its name is the Makefile's, read from make's stdout alone, and a
     probe that names anything but the library and libcft fails and
     makes no file.
     About 2 min on the desktop, `make all example` most of it (MEASURED,
     2026-12-07: 127 s, 119 of them that make). It is a build from clean,
     so it slows with the machine's load: 95 to 133 s on a quiet desktop,
     and up to 359 s with every core busy (VR6, MEASURED). A slow step 6
     on a loaded host is not a hung one.

A leg of all three tiers, beside check_headers (round 6, R6, item 8; the
Makefile's IN_INSTALL names its inputs). Exit 0 when every check passes;
each line says what it held. --keep keeps the work directory.
"""
import argparse
import os
import re
import shlex
import shutil
import subprocess
import sys
import tempfile
import time

WINDOWS = os.name == "nt"
EXE = ".exe" if WINDOWS else ""

# ff34c40^:src/cft_ias15_state.h, byte for byte: the header every install
# before 1.0 put in INCLUDEDIR (git show ff34c40^:src/cft_ias15_state.h).
PRE10_STATE_H = """/* SPDX-License-Identifier: GPL-3.0-or-later
 *
 * cft_ias15_state.h - kept as the name the archive includes.
 *
 * The struct itself lives in cft_ias15.h, which the integrator shim
 * owns. This file held a second, byte-identical copy while the shim and
 * the archive were written in parallel; at integration the copies were
 * diffed, found identical, and this one removed. What remains is the
 * one helper the archive added and the include that reaches the real
 * definition.
 */
#ifndef CFT_IAS15_STATE_H
#define CFT_IAS15_STATE_H

#include <stddef.h>
#include <stdint.h>
#include "cft.h"
#include "cft_ias15.h"

#define CFT_IAS15_STATE_ABI 1

static inline size_t cft_ias15_state_width(const struct cft_ias15_state *s){
    return cft_format_size((cft_format)s->format);
}

#endif /* CFT_IAS15_STATE_H */
"""
FOREIGN_STATE_H = "/* a file of this name that no install of cft-rebound wrote */\n"

failures = 0


def verdict(ok, what):
    global failures
    print("  %s %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        failures += 1
    return ok


def run(cmd, env=None, cwd=None):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, cwd=cwd)
    return p.returncode, p.stdout.decode("utf-8", "replace")


def make_env():
    """The environment make is run in. On Windows it holds
    NODEFAULTCURRENTDIRECTORYINEXEPATH=1, whoever started this. Make run from
    a native Python that has the variable (it spells every name in capitals)
    hands it to its children, and with it the gravity embedding's Python did
    not find cft-asm by the relative path the Makefile gave it
    (FileNotFoundError, MEASURED, R6). The Makefile gives the absolute path
    now (round 6, R6, item 9). Set here and not merely passed on, a relative
    path back in that rule fails step 5 wherever this runs, whether or not
    the shell that started it had the variable."""
    env = dict(os.environ)
    if WINDOWS:
        env = {k: v for k, v in env.items() if k.upper() != "NODEFAULTCURRENTDIRECTORYINEXEPATH"}
        env["NODEFAULTCURRENTDIRECTORYINEXEPATH"] = "1"
    return env


def make_said(line):
    """A line make itself printed (make[1]: Nothing to be done...), by
    whatever name the make was run."""
    return re.match(r"^\S*make(\.exe)?(\[\d+\])?: ", line) is not None


def run_make(cmd):
    return run(cmd, env=make_env())


def make_says(cmd):
    """A make whose output is read as data, a rule's echo: its stdout
    alone, its stderr apart. Merged, a tree that no git checkout holds put
    `fatal: not a git repository` among the names (the GITHASH $(shell),
    before it was silenced), and each word became a file name (VR6,
    MEASURED, round 6, R6, item 12)."""
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=make_env())
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace")


def make_echo(make, words, cdir=None):
    """What the Makefile's variables expand to: WORDS (make syntax, such as
    "$(B)/$(SHLIB)") echoed by a one-rule makefile read after the tree's
    own, `make -f Makefile -f <that file> <its goal>`, run in CDIR (-C) or
    here; make_says reads it. GNU make 3.81, macOS's, has no --eval, which
    came in 4.0, and refused the option there (round 6, R8, M3; MEASURED by
    the lead). -f is in every GNU make, and unlike --eval no -f reaches a
    sub-make through MAKEFLAGS. The file is written under a directory of
    its own and removed after."""
    d = tempfile.mkdtemp(prefix="check_install_echo_")
    mk = os.path.join(d, "echo.mk")
    try:
        with open(mk, "w", encoding="ascii") as f:
            f.write("check-install-echo: ; @echo %s\n" % words)
        return make_says(make + ["--no-print-directory", "-s"] + (["-C", cdir] if cdir else []) +
                         ["-f", "Makefile", "-f", mk.replace("\\", "/"), "check-install-echo"])
    finally:
        shutil.rmtree(d, ignore_errors=True)


def a_second_on():
    """The time to make an input newer by, for step 5: 50 ms into the next
    whole second. GNU make 3.81, macOS's, compares whole seconds, so an
    input set to a time in the second a file was written in is not newer
    than that file to it. On the Mac the make that settles a .cfta made
    newer rewrote the gravity embedding's stamp, the script and cft-asm were
    then set to time.time() in that same second, and one embedding ran, not
    two (round 6, R8, M6; MEASURED by the lead). Every make before this has
    returned, so whatever it wrote is in an earlier second than this."""
    time.sleep(1.0 - time.time() % 1.0 + 0.05)
    return time.time()


def files_under(d):
    out = []
    for root, _, names in os.walk(d):
        out += [os.path.relpath(os.path.join(root, n), d).replace("\\", "/") for n in names]
    return sorted(out)


def plain_env():
    """The environment of a shell outside MSYS2: PATH the Windows directories
    only. Elsewhere the caller's own."""
    if not WINDOWS:
        return dict(os.environ)
    root = os.environ.get("SYSTEMROOT", r"C:\Windows")
    env = {k: os.environ[k] for k in ("SYSTEMROOT", "TEMP", "TMP", "USERPROFILE") if k in os.environ}
    env["PATH"] = os.pathsep.join([os.path.join(root, "System32"), root])
    return env


def printed(log):
    """The install's printed lines: {"subprocess"|"dropin": {"CFLAGS": [...],
    "LDLIBS": [...]}}, and the line naming wave."""
    out, which = {}, None
    for line in log.splitlines():
        if line.startswith("  the subprocess API"):
            which = "subprocess"
        elif line.startswith("  the C drop-in"):
            which = "dropin"
        m = re.match(r"^\s+(CFLAGS|LDLIBS)\s+\+=\s+(.*)$", line)
        if m and which:
            out.setdefault(which, {})[m.group(1)] = re.findall(r"-I<[^>]*>|\S+", m.group(2))
    return out


def install(make, stage, what="install"):
    rc, log = run_make(make + ["--no-print-directory", what, "DESTDIR=" + stage.replace("\\", "/")])
    return rc, log


def staged_dir(stage, name):
    """Where the stage holds a file the install put there, by its name."""
    for root, _, names in os.walk(stage):
        if name in names:
            return root
    return None


# Step 6's copy: what `make all example` reads (MEASURED: it builds from
# these alone), every .git left out, and in the pinned clone's host/ its
# build products, so the copy builds the clone's part too, from clean.
TREE_PARTS = ("Makefile", "src", "include", "ref", "tools", "programs", "examples", "third_party")
CLONE_HOST = os.path.join("third_party", "cft-fp256", "host")
CLONE_PRODUCTS = ("libcft.a", "cft-asm", "cft-asm.exe", "gen")


def copy_tree(dst):
    def ignore(d, names):
        out = {n for n in names if n == ".git"}
        rel = os.path.normcase(os.path.relpath(d))
        if rel == os.path.normcase(CLONE_HOST) or rel.startswith(os.path.normcase(CLONE_HOST) + os.sep):
            out |= {n for n in names if n in CLONE_PRODUCTS or n.endswith(".o")}
        return out
    os.makedirs(dst)
    for part in TREE_PARTS:
        if os.path.isdir(part):
            shutil.copytree(part, os.path.join(dst, part), ignore=ignore)
        else:
            shutil.copy2(part, os.path.join(dst, part))


def spaced_tree(make, build, work):
    """6. A copy of the tree under a path with a space, built from clean."""
    print("check_install: a copy of the tree under a path with a space", flush=True)
    copy = os.path.join(work, "sp ace", "tree")
    t0 = time.time()
    copy_tree(copy)
    # -j1: a parent's jobserver would race the clone's two sub-makes in a
    # fresh tree (CLAUDE.md), and this one is fresh.
    rc, out = run_make(make + ["--no-print-directory", "-j1", "-C", copy.replace("\\", "/"), "all", "example"])
    behind = [l.strip() for l in out.splitlines() if l.startswith("(the program behind this call:")]
    if not verdict(rc == 0, "`make all example` from clean in a copy under %s: rc %d in %.0f s%s"
                   % (copy, rc, time.time() - t0, ", roundtrip's line " + behind[0] if behind else "")):
        print("\n".join(out.splitlines()[-40:]))
        return
    cb = os.path.join(copy, os.path.relpath(build))
    same = [n for n in ("gravity_images.h", "normalabs_images.h")
            if open(os.path.join(cb, n), "rb").read() == open(os.path.join(build, n), "rb").read()]
    verdict(len(same) == 2, "both embeddings there, cft-asm by a path with a space: gravity_images.h and "
            "normalabs_images.h byte for byte the tree's (%d of 2)" % len(same))
    m = re.search(r"^installed into (.*)\. In your own build", out, re.M)
    prefix = m.group(1) if m else ""
    words, which = {}, None
    for line in out.splitlines():
        if line.startswith("  the subprocess API"):
            which = "subprocess"
        elif line.startswith("  the C drop-in"):
            which = "dropin"
        w = re.match(r"^\s+(CFLAGS|LDLIBS)\s+\+=\s+(.*)$", line)
        if w and which:
            try:
                words[(which, w.group(1))] = shlex.split(w.group(2).replace("<REBOUND's src>", "REB"))
            except ValueError:      # a quote not closed
                words[(which, w.group(1))] = []
    want = {k: ("-I%s/include" if k[1] == "CFLAGS" else "-L%s/lib") % prefix
            for k in [(x, y) for x in ("subprocess", "dropin") for y in ("CFLAGS", "LDLIBS")]}
    bad = ["%s %s" % k for k in sorted(want) if want[k] not in words.get(k, [])]
    verdict(" " in prefix and not bad, "the example's install there, PREFIX %s, printed its four lines with the "
            "include and lib directories one word each, split as a POSIX shell splits them%s"
            % (prefix or "NOT SAID", "" if not bad else ": NOT in " + ", ".join(bad)))
    cfwd = copy.replace("\\", "/")

    def strays():
        """What a path split at its space makes: a directory at the part
        before it, or one under the copy named for the part after. Each
        check below counts only those made since it began, so a stray is
        charged to the make that made it."""
        return set(p for p in (os.path.join(work, "sp"), os.path.join(copy, "ace")) if os.path.exists(p))

    def no_stray(new):
        return "no directory at the part before the space" if not new else "STRAY " + " ".join(sorted(new))

    # The tiers' stage, whose rule gives DESTDIR the tree's own path.
    hlog = os.path.relpath(build).replace("\\", "/") + "/hstage/install.log"
    before = strays()
    rc, hout = run_make(make + ["--no-print-directory", "-C", cfwd, hlog])
    staged = files_under(os.path.join(cb, "hstage"))
    new = strays() - before
    if not verdict(rc == 0 and any(f.endswith("/include/cft_rebound.h") for f in staged) and not new,
                   "the tiers' stage there, `make %s`: rc %d, %d files under it, %s"
                   % (hlog, rc, len(staged), no_stray(new))):
        print("\n".join(hout.splitlines()[-10:]))
    # install-python-lib into the same PREFIX, given a stand-in of each file
    # it copies that this copy has not built (the docstring says why).
    rc, said, err = make_echo(make, "$(B)/$(SHLIB) $(CFT_SHLIB_EXTRA)", cfwd)
    names = said.split() if rc == 0 else []
    # No word but the library's name, and libcft's where it has one, is
    # written as a file.
    brel = os.path.relpath(build).replace("\\", "/")
    if not verdict(1 <= len(names) <= 2 and names[0].startswith(brel + "/libcft_ias15.")
                   and all(n.startswith("third_party/cft-fp256/host/libcft.") for n in names[1:]),
                   "the Makefile names install-python-lib's files (rc %d): %s" % (rc, " ".join(names)[:200] or "none")):
        print("\n".join(err.splitlines()[-5:]))
        print("           so install-python-lib is not run here")
        names = []
    for n in names:
        if not os.path.exists(os.path.join(copy, n)):
            with open(os.path.join(copy, n), "w") as f:
                f.write("a stand-in: check_install holds install-python-lib's paths, not this file\n")
    if names:
        before = strays()
        rc, pout = run_make(make + ["--no-print-directory", "-C", cfwd] + ["--old-file=" + n for n in names] +
                            ["install-python-lib", "PREFIX=" + prefix])
        lib = os.path.join(cb, "stage", "lib", os.path.basename(names[0]))
        new = strays() - before
        if not verdict(rc == 0 and os.path.isfile(lib) and not new,
                       "`make install-python-lib` there with that PREFIX, a stand-in for %s: rc %d, %s in its lib/, %s"
                       % (" ".join(names), rc, os.path.basename(lib) if os.path.isfile(lib) else "NOTHING",
                          no_stray(new))):
            print("\n".join(pout.splitlines()[-10:]))
    stage = os.path.join(cb, "stage")
    held = files_under(stage)
    rc, uout = run_make(make + ["--no-print-directory", "-C", copy.replace("\\", "/"), "uninstall",
                                "PREFIX=" + prefix])
    left = files_under(stage)
    verdict(rc == 0 and held and not left, "`make uninstall` there with that PREFIX: rc %d, %d files before, %s"
            % (rc, len(held), "none left" if not left else "left: " + " ".join(left)))


def up_to_date(make, build, goals):
    """5. Up to date after itself, in the built tree (the docstring's 5)."""
    print("check_install: up to date after itself (%s)" % " ".join(goals), flush=True)
    rc, out = run_make(make + ["-q"] + goals)
    if not verdict(rc == 0, "`make -q %s` in the built tree: rc %d (0: nothing to do)" % (" ".join(goals), rc)):
        # Not settled: the makes below would build what a later leg of a
        # tier reads, mid-suite. Say what make would do, and stop.
        rc, out = run_make(make + ["-n"] + goals)
        cmds = [l for l in out.splitlines() if l.strip() and not make_said(l)]
        print("           `make -n` lists %d command(s)%s; the rest of this step is not run, since a make here "
              "would build what a later leg reads" % (len(cmds), ", the first: " + cmds[0][:160] if cmds else ""))
        return
    # The embedding stamps' times as the build left them, put back at the end
    # (item 13): the makes below touch them.
    stamps = [(p, os.stat(p)) for p in (os.path.join(build, n + "_images.stamp") for n in ("gravity", "normalabs"))
              if os.path.exists(p)]
    rc, out = run_make(make + ["--no-print-directory", "programs"])
    rc2, out2 = run_make(make + ["-q"] + goals)
    if not verdict(rc == 0 and rc2 == 0, "and again after `make programs` rewrote every programs/*.cfta: "
                   "rc %d" % rc2) and rc:
        print(out[-2000:])
    rc, out = run_make(make + ["-n"] + goals)
    cmds = [l for l in out.splitlines() if l.strip() and not make_said(l)]
    verdict(rc == 0 and cmds == [], "`make -n %s` lists no command%s" % (" ".join(goals),
            "" if not cmds else ": %d, the first %s" % (len(cmds), cmds[0][:100])))
    # A tree built before these rules: a gravity .cfta newer than the header
    # that already holds its image. One make must settle it, bytes unchanged.
    rc, out, _ = make_echo(make, "$(GRAVITY_CFTA)")
    cfta = out.split()[0] if rc == 0 and out.split() else None
    cfta_st = None
    header = os.path.join(build, "gravity_images.h")
    if verdict(cfta is not None and cfta.endswith(".cfta") and os.path.exists(header),
               "the gravity programs, read from the Makefile: %s, the first of %d" % (cfta, len(out.split()))):
        before = open(cfta, "rb").read(), open(header, "rb").read()
        cfta_st = os.stat(cfta)
        now = a_second_on()
        os.utime(cfta, (now, now))
        # newer in whole seconds, as make 3.81 compares them (M6)
        newer = int(os.path.getmtime(cfta)) > int(os.path.getmtime(header))
        rc, out = run_make(make + ["--no-print-directory"] + goals)
        rc2, out2 = run_make(make + ["-q"] + goals)
        same = (open(cfta, "rb").read(), open(header, "rb").read()) == before
        if not verdict(newer and rc == 0 and rc2 == 0 and same,
                       "%s made newer than the header%s, as a tree built before 1.0 has it: one `make` settles "
                       "it (rc %d), then `make -q` rc %d, both files' bytes %s"
                       % (cfta, "" if newer else " (NOT by a whole second, which make 3.81 does not see)",
                          rc, rc2, "unchanged" if same else "CHANGED")) and rc:
            print(out[-2000:])
    # A change that leaves both headers' bytes as they were (round 6, R6,
    # item 13; VR6 finding 5): the embedding's script and the assembler made
    # newer, as a touch, a comment edit, a checkout or a pin move that
    # rebuilds cft-asm leaves them. Before item 13's stamps every later make
    # ran both embeddings and `make -q` stayed at 1. One make must run each
    # embedding once, rewrite neither header and relink nothing, and leave
    # `make -q` at 0. Both embeddings run here, with make_env's variable set,
    # so a relative cft-asm back in either rule fails this too.
    rc, said, _ = make_echo(make, "$(ASM)")
    asm = said.split()[0] if rc == 0 and len(said.split()) == 1 else None
    script = os.path.join("tools", "embed_programs.py")
    built = [os.path.join(build, n) for n in ("gravity_images.h", "normalabs_images.h", "ias15_cft" + EXE,
                                              "libcft_ias15.a", "ias15_cft_lib.o")]
    if verdict(asm is not None and os.path.basename(asm) == "cft-asm" + EXE and os.path.isfile(asm)
               and os.path.isfile(script) and all(os.path.isfile(p) for p in built),
               "the assembler, read from the Makefile: %s" % asm):
        saved = [(p, os.stat(p)) for p in (script, asm)]

        def state(p):
            if not os.path.exists(p):
                return None
            with open(p, "rb") as f:
                return os.stat(p).st_mtime_ns, f.read()
        was = {p: state(p) for p in built}
        now = a_second_on()
        for p, _ in saved:
            os.utime(p, (now, now))
        # Newer than each embedding's stamp in whole seconds, as make 3.81
        # compares them (M6): the make above rewrote the gravity one's.
        late = [os.path.basename(p) for p, _ in stamps
                if os.path.exists(p) and int(os.path.getmtime(p)) >= int(now)]
        rc, out = run_make(make + ["--no-print-directory"] + goals)
        rc2, _ = run_make(make + ["-q"] + goals)
        # And `make -n` there, before any time is put back: what a developer
        # sees after a pin move. A header recipe of `+@:` printed its `:`.
        rc3, nout = run_make(make + ["-n"] + goals)
        ncmds = [l for l in nout.splitlines() if l.strip() and not make_said(l)]
        runs = len([l for l in out.splitlines() if l.startswith("embed_programs: ")])
        moved = [os.path.basename(p) for p in built if state(p) != was[p]]
        if not verdict(not late and rc == 0 and rc2 == 0 and rc3 == 0 and not ncmds and runs == 2 and not moved,
                       "tools/embed_programs.py and %s made newer%s, what they write the same: one `make` runs the "
                       "two embeddings (%d run) and settles it (rc %d), then `make -q` rc %d and `make -n` lists %s; %s"
                       % (os.path.basename(asm),
                          "" if not late else " (NOT by a whole second than %s, which make 3.81 does not see)"
                          % " or ".join(late), runs, rc, rc2,
                          "no command" if not ncmds else "%d, the first %s" % (len(ncmds), ncmds[0][:100]),
                          "no header rewritten and nothing relinked"
                          if not moved else "REWRITTEN OR RELINKED: " + " ".join(moved))) and rc:
            print(out[-2000:])
        # Their times put back, and the .cfta's above, and the stamps', so the
        # leg moves no time but the .cftp's: every input and stamp as old as
        # it was. A failed embedding removes its stamp: that one is left gone,
        # and the check below fails on it (os.utime on it had died with a
        # traceback, MEASURED with a relative cft-asm planted).
        for p, st in saved + ([(cfta, cfta_st)] if cfta_st else []) + stamps:
            if os.path.exists(p):
                os.utime(p, ns=(st.st_atime_ns, st.st_mtime_ns))
        rc, _ = run_make(make + ["-q"] + goals)
        rc2, out = run_make(make + ["-n"] + goals)
        cmds = [l for l in out.splitlines() if l.strip() and not make_said(l)]
        verdict(rc == 0 and rc2 == 0 and cmds == [],
                "their times put back, and %s's and the stamps': `make -q` rc %d, and `make -n` lists %s"
                % (cfta, rc, "no command" if not cmds else "%d, the first %s" % (len(cmds), cmds[0][:100])))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--make", required=True)
    ap.add_argument("--build", default="build")
    ap.add_argument("--reb", default="third_party/rebound/src")
    ap.add_argument("--cc", default="cc")
    ap.add_argument("--work")
    ap.add_argument("--up-to-date", dest="goals")
    ap.add_argument("--keep", action="store_true")
    a = ap.parse_args()
    make = shlex.split(a.make)
    work = os.path.abspath(a.work or os.path.join(a.build, "istage"))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)

    # 1. over a pre-1.0 install
    print("check_install: an install over one from before 1.0 (the stage %s)" % work, flush=True)
    s1 = os.path.join(work, "over")
    rc, log = install(make, os.path.join(work, "probe"))
    lines = printed(log)
    inc_dir = staged_dir(os.path.join(work, "probe"), "cft_rebound.h")
    if not verdict(rc == 0 and inc_dir is not None, "make install into an empty stage: rc %d" % rc):
        print(log)
        return 1
    rel_inc = os.path.relpath(inc_dir, os.path.join(work, "probe"))
    old = os.path.join(s1, rel_inc, "cft_ias15_state.h")
    os.makedirs(os.path.dirname(old))
    with open(old, "w", newline="\n") as f:
        f.write(PRE10_STATE_H)
    rc, log = install(make, s1)
    said = [l for l in log.splitlines() if l.startswith("removed ") and l.rstrip().endswith(
        "an install before 1.0 put it there, and 1.0 has no such header")]
    verdict(rc == 0 and not os.path.exists(old),
            "the pre-1.0 cft_ias15_state.h planted in %s is gone after the install (rc %d)" % (rel_inc, rc))
    verdict(len(said) == 1 and "cft_ias15_state.h" in said[0], "the install says so, once: %s"
            % (said[0] if said else "NOT SAID"))

    s2 = os.path.join(work, "foreign")
    other = os.path.join(s2, rel_inc, "cft_ias15_state.h")
    os.makedirs(os.path.dirname(other))
    with open(other, "w", newline="\n") as f:
        f.write(FOREIGN_STATE_H)
    rc, log2 = install(make, s2)
    said2 = [l for l in log2.splitlines() if l.startswith("left ")]
    verdict(rc == 0 and open(other).read() == FOREIGN_STATE_H and len(said2) == 1,
            "a cft_ias15_state.h no install wrote is left as it was, and that said: %s"
            % (said2[0] if said2 else "NOT SAID"))

    # 2. wave beside ias15_cft
    print("check_install: wave beside ias15_cft", flush=True)
    bin_dir = staged_dir(s1, "ias15_cft" + EXE)
    ver = {}
    for prog in ("ias15_cft", "wave"):
        path = os.path.join(bin_dir or s1, prog + EXE)
        rc, out = run([path, "--version"], env=plain_env()) if os.path.exists(path) else (None, "")
        ver[prog] = out.strip()
        verdict(rc == 0 and re.fullmatch(r"%s \(cft-rebound\) \S+" % prog, out.strip()) is not None,
                "BINDIR holds %s%s, and `%s --version`%s says %r (rc %s)"
                % (prog, EXE, prog, " from a plain shell" if WINDOWS else "", out.strip(), rc))
    verdict(ver["ias15_cft"].split()[-1:] == ver["wave"].split()[-1:] and ver["wave"] != "",
            "one version: %s" % (ver["wave"].split()[-1] if ver["wave"] else "none"))
    wl = [l for l in log.splitlines() if "is the wave kernel's program" in l]
    verdict(len(wl) == 1, "the install names wave's form: %s"
            % (" ".join(log.splitlines()[log.splitlines().index(wl[0]):][:2]).strip() if wl else "NOT SAID"))

    # 3. uninstall
    print("check_install: uninstall", flush=True)
    rc, ulog = install(make, s1, "uninstall")
    left = files_under(s1)
    verdict(rc == 0 and left == [], "make uninstall after the install over the pre-1.0 one leaves no file "
            "(rc %d): %s" % (rc, " ".join(left) if left else "none left"))
    rc, ulog = install(make, s2, "uninstall")
    left = files_under(s2)
    verdict(rc == 0 and left == [rel_inc.replace("\\", "/") + "/cft_ias15_state.h"],
            "and beside the file no install wrote, leaves that file only: %s" % " ".join(left))
    # uninstall over an install from before 1.0 that 1.0's install never ran over
    s3 = os.path.join(work, "old-only")
    old3 = os.path.join(s3, rel_inc, "cft_ias15_state.h")
    os.makedirs(os.path.dirname(old3))
    with open(old3, "w", newline="\n") as f:
        f.write(PRE10_STATE_H)
    rc, ulog = install(make, s3, "uninstall")
    said3 = [l for l in ulog.splitlines() if l.startswith("removed ") and l.rstrip().endswith(
        "an install before 1.0 put it there, and 1.0 has no such header")]
    verdict(rc == 0 and not os.path.exists(old3) and len(said3) == 1,
            "make uninstall over a pre-1.0 install alone removes its cft_ias15_state.h, and says so once: %s"
            % (said3[0] if said3 else "NOT SAID"))

    # 4. the programs outside the build's shell
    print("check_install: the programs outside the build's shell", flush=True)
    stage = os.path.join(work, "probe")
    sbin = staged_dir(stage, "ias15_cft" + EXE)
    d = lines.get("dropin", {})
    if not verdict("CFLAGS" in d and "LDLIBS" in d, "the install printed the drop-in's CFLAGS and LDLIBS"):
        return 1
    lib_dir = staged_dir(stage, "libcft_ias15.a")
    librebound = os.path.abspath(os.path.join(a.build, "librebound.a"))

    def place(w):   # a printed path, where the stage holds it
        if w == "-I<REBOUND's src>":
            return "-I" + os.path.abspath(a.reb)
        if w == "-lrebound":
            return librebound
        for flag, real in (("-I", inc_dir), ("-L", lib_dir)):
            if w.startswith(flag) and real.replace("\\", "/").endswith(w[2:]):
                return flag + real
        return w
    cflags = [place(w) for w in d["CFLAGS"]]
    ldlibs = [place(w) for w in d["LDLIBS"]]
    exe = os.path.join(work, "dropin" + EXE)
    rc, out = run([a.cc, "-std=c99", "-O2"] + cflags + ["-o", exe, "examples/dropin.c"] + ldlibs)
    if not verdict(rc == 0, "examples/dropin.c built by the printed drop-in line (rc %d)" % rc):
        print(out)
        return 1
    if WINDOWS:
        for path in [os.path.join(sbin, n) for n in sorted(os.listdir(sbin)) if n.endswith(".exe")] + [exe]:
            rc, dump = run(["objdump", "-p", path])
            dlls = sorted(set(re.findall(r"DLL Name: (\S+)", dump)))
            bad = [x for x in dlls if re.fullmatch(r"lib.*\.dll", x, re.I)]
            verdict(rc == 0 and dlls and not bad, "%s imports %s%s" % (os.path.basename(path), " ".join(dlls),
                    "" if not bad else " - %s is MSYS2's, on no search path outside its shell" % " ".join(bad)))
    runs = {}
    for name, env in (("the build's shell", dict(os.environ)), ("a plain shell", plain_env())):
        wd = os.path.join(work, "run-" + name.split()[-2])
        os.makedirs(wd, exist_ok=True)
        rc, out = run([exe], env=env, cwd=wd)
        runs[name] = (rc, out)
    rc_b, out_b = runs["the build's shell"]
    rc_p, out_p = runs["a plain shell"]
    verdict(rc_b == 0 and out_b.count("\n") >= 3, "the drop-in program in the build's shell: rc %d, %d lines"
            % (rc_b, out_b.count("\n")))
    if WINDOWS:
        verdict(rc_p == 0 and out_p == out_b, "the drop-in program from a plain shell (PATH %s): rc %d (0x%08X), "
                "%s" % (plain_env()["PATH"], rc_p, rc_p & 0xFFFFFFFF,
                        "its output the same" if out_p == out_b else "its output DIFFERENT"))

    # 4b. examples/Makefile, as a user copies it, against the install
    print("check_install: examples/Makefile against the install", flush=True)
    prefix = os.path.dirname(inc_dir)
    if not verdict(os.path.normcase(os.path.join(prefix, "lib")) == os.path.normcase(lib_dir),
                   "the stage's PREFIX, which examples/Makefile takes: %s, with include/ and lib/ under it" % prefix):
        return 1
    ex = os.path.join(work, "examples")
    os.makedirs(ex)
    for n in ("Makefile", "dropin.c", "roundtrip.c"):
        shutil.copy2(os.path.join("examples", n), os.path.join(ex, n))

    def fwd(p):     # from the copy, as `make -C` runs there
        p = os.path.abspath(p)
        try:
            p = os.path.relpath(p, ex)
        except ValueError:      # another drive
            pass
        return p.replace("\\", "/")
    # Each path relative to the copy where it can be, since examples/Makefile
    # takes them unquoted, as a make variable must, and a tree under a path
    # with a space put one in each absolute path (round 6, R6, item 12).
    # `all` by name: run inside another make, this one reads that make's
    # MAKEFLAGS, and a rule an --eval there defined would be its first target
    # (MEASURED: it ran that rule and built nothing).
    rc, out = run_make(make + ["--no-print-directory", "-C", ex.replace("\\", "/"), "PREFIX=" + fwd(prefix),
                               "CC=" + a.cc, "REBOUND_INCLUDE=" + fwd(a.reb), "REBOUND_LIB=" + fwd(librebound),
                               "all"])
    built = [os.path.join(ex, n + EXE) for n in ("roundtrip", "dropin")]
    if not verdict(rc == 0 and all(os.path.exists(p) for p in built),
                   "make in a copy of examples/, PREFIX the stage's, builds roundtrip%s (the subprocess line) and "
                   "dropin%s (the drop-in line); roundtrip is not run here (rc %d)" % (EXE, EXE, rc)):
        print(out[-3000:])
        return 1
    if WINDOWS:
        for path in built:
            rc, dump = run(["objdump", "-p", path])
            dlls = sorted(set(re.findall(r"DLL Name: (\S+)", dump)))
            bad = [x for x in dlls if re.fullmatch(r"lib.*\.dll", x, re.I)]
            verdict(rc == 0 and dlls and not bad, "examples/Makefile's %s imports %s%s" % (
                    os.path.basename(path), " ".join(dlls),
                    "" if not bad else " - %s is MSYS2's, on no search path outside its shell" % " ".join(bad)))
    shells = (("the build's shell", dict(os.environ)),) + ((("a plain shell", plain_env()),) if WINDOWS else ())
    for name, env in shells:
        wd = os.path.join(ex, "run-" + name.split()[-2])
        os.makedirs(wd, exist_ok=True)
        rc, out = run([built[1]], env=env, cwd=wd)
        verdict(rc == 0 and out == out_b, "examples/Makefile's dropin%s in %s: rc %d (0x%08X), its output %s"
                % (EXE, name, rc, rc & 0xFFFFFFFF, "the printed line's, byte for byte" if out == out_b
                   else "NOT the printed line's"))

    # 5. up to date
    if a.goals:
        up_to_date(make, a.build, a.goals.split())

    # 6. a tree under a path with a space
    spaced_tree(make, a.build, work)

    if not a.keep:
        shutil.rmtree(work, ignore_errors=True)
    print("RESULT: %s" % ("PASS" if failures == 0 else "FAIL (%d)" % failures))
    return 0 if failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
