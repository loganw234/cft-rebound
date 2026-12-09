# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""check_headers: what `make install` puts in a user's hands, from C and
from C++ (round 6, R7, items 1 to 3 and 14).

The tiers stage a real `make install` into build/hstage through DESTDIR
(PREFIX is compiled into libcft_rebound, so it is left alone) and keep its
output, which is where this reads the two link lines the install prints -
the subprocess API's and the C drop-in's. Nothing here is a second copy of
either line, of the installed header list, or of the public functions:

  - the installed headers are the repository's include/ directory, which
    is the install's glob;
  - REBOUND's public set is rebound.h and the files its own #include
    lines name, copied apart, so a header that needs anything else of
    REBOUND's (binarydata.h, say) fails to compile here as it would for a
    user who has only REBOUND's public headers; REBOUND's library is
    copied apart too, so nothing of the build directory is on a path;
  - the public functions are every cft_* prototype in the installed
    headers, read from them.

Then, each compiled against the stage at -Wall -Wextra:

  0. every installed header alone, as C and as C++, so none depends on
     what was included before it;
  1. every installed header included, and the address of every public
     function taken, as C and as C++, linked by both lines together; no
     warning may come from an installed header;
  2. the subprocess API, by its own line alone: a short binary128 run
     through the staged ias15_cft, and cft_rebound_check() accepting
     CFT_REBOUND_MAX_BODIES bodies and refusing one more (item 3);
  3. the drop-in, by its own line alone, as C: binary128 steps, a save,
     each of the archive's calls - bind, probe, load, finish_load after
     REBOUND's own load - and both resumed runs identical;
  4. the same drop-in source as C++.

And R7a's four controls, each a copy of the stage, each of which must FAIL
the way it names or this leg fails: cft_archive.h without its extern "C"
(the C++ drop-in no longer links); cft_ias15.h including REBOUND's
binarydata.h again (it no longer compiles against REBOUND's public set);
the subprocess line used for the drop-in (it no longer links); a public
declaration with no definition (the address program no longer links).
Each control's edit must land exactly once, or it is not run and the leg
fails. The three that must not link read the names left undefined in GNU
ld's words and in Apple ld64's, C and C++ (round 6, R8), and that reader is
held first to what each linker printed for the same links.

The install's own directories are read from the lines it printed and found
in the stage, never passed in: MSYS2 rewrites an argument that looks like a
POSIX path on its way to a Windows program, and the lines are what a user
copies anyway.

The -L rule (round 6, R7, items 31 and 34). Each LDLIBS line names the
install's own library directory exactly once. The match is exact: the stage
joined with the printed path is where the stage holds the libraries. No -L
of an install's line may be relative. Any other -L - the HIP runtime's,
which a HIP=1 install prints beside its own - is allowed only outside the
source tree, the build tree and the stage, and is said beside the libraries
it is for. The directories are read from -L<dir>, -L <dir>, and ld's
--library-path, whether given to the compiler, inside -Wl,... or after
-Xlinker.

The -I rule (item 34b). Each CFLAGS line names exactly one include
directory, the install's own, matched exactly in the same way: the stage
joined with the printed path is where the stage holds the public headers.
No build prints a second. A relative one, and any second one, are refused
by name. The forms read are -I, --include-directory[=],
--include-directory-after[=], -isystem, -iquote and -idirafter, given to
the compiler, inside -Wp,... or after -Xpreprocessor (each MEASURED to add
a directory with gcc 16.1). The placeholder -I<REBOUND's src> names no
directory.

On planted copies of the lines, the HIP=1 shape must pass, and ten
controls must each be refused by name:
  (e) the install's own -L wrong;
  (f) a second -L inside the build tree;
  (g) the install's own -L missing;
  (h) the install's own -L printed as a shorter suffix of it;
  (i) the install's own -L printed relative;
  (j) a second -L relative into the build tree;
  (k) a second -L inside the build tree, hidden in -Wl,-L;
  (l) the install's own -I printed as a shorter suffix of it (-I/include);
  (m) the install's own -I printed relative;
  (n) a second include directory inside the build tree, hidden in -Wp,-I.

Usage (the tiers):  python tools/check_headers.py --build build --stage build/hstage
                        --reb third_party/rebound/src --cc cc --cxx g++
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = ".exe" if os.name == "nt" else ""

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


# The names a failed link left undefined, in each linker's words (round 6,
# R8, M2). Controls (a), (c) and (d) read only GNU ld's, so on macOS each
# caught "0 undefined ()" and failed (MEASURED by the lead).
#   GNU ld (Linux, mingw-w64): undefined reference to `cft_x', and for a C++
#     reference the demangled `cft_x(reb_simulation*, char const*)'.
#   Apple's ld64: under "Undefined symbols for architecture <arch>:", the
#     line   "_cft_x", referenced from:   for a C name, with the platform's
#     leading underscore, and   "cft_x(reb_simulation*, char const*)",
#     referenced from:   for a C++ one, demangled, with none.
# Each gives the bare name, cft_x.
UNDEF_GNU = re.compile(r"undefined reference to `(cft_\w+)")
UNDEF_LD64 = re.compile(r'^[ \t]*"_?(cft_\w+)[^"\n]*", referenced from:', re.M)


def undefined(log):
    """The cft_ names a link's output reports undefined, by either linker."""
    return sorted(set(UNDEF_GNU.findall(log)) | set(UNDEF_LD64.findall(log)))


# What each linker printed for the same links, a C program calling
# cft_archive_probe2 and control (d)'s planted name, and a C++ one calling
# cft_archive_load declared without extern "C": GNU ld's captured on the
# project's desktop (mingw-w64's, and a glibc 2.39 cross toolchain's), ld64's
# on macOS 26.6.2 arm64 (the lead's, round 6). The paths of the linker, the
# temporary directory and the user are shortened; the rest is as printed.
UNDEF_SAMPLES = (
    ("GNU ld, mingw-w64, C",
     "C:/msys64/mingw64/bin/../lib/gcc/x86_64-w64-mingw32/16.1.0/../../../../x86_64-w64-mingw32/bin/ld.exe: "
     "C:\\Users\\u\\AppData\\Local\\Temp\\ccwcaA1u.o:u.c:(.text+0x11): undefined reference to `cft_archive_probe2'\n"
     "C:/msys64/mingw64/bin/../lib/gcc/x86_64-w64-mingw32/16.1.0/../../../../x86_64-w64-mingw32/bin/ld.exe: "
     "C:\\Users\\u\\AppData\\Local\\Temp\\ccwcaA1u.o:u.c:(.text+0x18): undefined reference to "
     "`cft_ias15_planted_nowhere'\n"
     "collect2.exe: error: ld returned 1 exit status\n",
     ["cft_archive_probe2", "cft_ias15_planted_nowhere"]),
    ("GNU ld, mingw-w64, C++",
     "C:/msys64/mingw64/bin/../lib/gcc/x86_64-w64-mingw32/16.1.0/../../../../x86_64-w64-mingw32/bin/ld.exe: "
     "C:\\Users\\u\\AppData\\Local\\Temp\\ccylqTTc.o:m.cpp:(.text+0x18): undefined reference to "
     "`cft_archive_load(reb_simulation*, char const*)'\n"
     "collect2.exe: error: ld returned 1 exit status\n",
     ["cft_archive_load"]),
    ("GNU ld, glibc, C",
     "/usr/bin/ld: /tmp/ccw3lg2Y.o: in function `main':\n"
     "u.c:(.text+0xc): undefined reference to `cft_archive_probe2'\n"
     "/usr/bin/ld: u.c:(.text+0x14): undefined reference to `cft_ias15_planted_nowhere'\n"
     "collect2: error: ld returned 1 exit status\n",
     ["cft_archive_probe2", "cft_ias15_planted_nowhere"]),
    ("ld64, macOS, C",
     "Undefined symbols for architecture arm64:\n"
     "  \"_cft_archive_probe2\", referenced from:\n"
     "      _main in u-ffad57.o\n"
     "  \"_cft_ias15_planted_nowhere\", referenced from:\n"
     "      _main in u-ffad57.o\n"
     "ld: symbol(s) not found for architecture arm64\n"
     "clang: error: linker command failed with exit code 1 (use -v to see invocation)\n",
     ["cft_archive_probe2", "cft_ias15_planted_nowhere"]),
    ("ld64, macOS, C++",
     "Undefined symbols for architecture arm64:\n"
     "  \"cft_archive_load(reb_simulation*, char const*)\", referenced from:\n"
     "      _main in m-4374bd.o\n"
     "ld: symbol(s) not found for architecture arm64\n"
     "clang++: error: linker command failed with exit code 1 (use -v to see invocation)\n",
     ["cft_archive_load"]),
    ("either linker, nothing undefined",
     "collect2: error: ld returned 1 exit status\nld: symbol(s) not found for architecture arm64\n", []),
)


def undefined_self_test():
    """The reader on each sample: exactly the names the link left undefined,
    and control (d)'s planted name by itself, not as a prefix of another."""
    print("check_headers: the undefined-name reader on GNU ld's and ld64's words (round 6, R8)", flush=True)
    for what, text, want in UNDEF_SAMPLES:
        got = undefined(text)
        verdict(got == want, "%s: %d undefined (%s)" % (what, len(got), ", ".join(got) or "none"))
    near = UNDEF_SAMPLES[3][1].replace("_cft_ias15_planted_nowhere\"", "_cft_ias15_planted_nowhere2\"")
    got = undefined(near)
    verdict(near != UNDEF_SAMPLES[3][1] and "cft_ias15_planted_nowhere" not in got
            and "cft_ias15_planted_nowhere2" in got,
            "ld64, a name the planted one is a prefix of, read as itself: %s" % ", ".join(got))


# The libraries a printed line names that the install or the system
# provides: what another -L directory is never said to be "for".
OURS_L = {"-lcft_rebound", "-lcft_ias15", "-lcft", "-lrebound"}
SYSTEM_L = {"-lm", "-lc", "-lgcc", "-lstdc++", "-lpthread", "-ldl", "-lrt", "-luuid", "-lws2_32"}


def norm(p):
    """A path to compare: forward slashes, no trailing slash, and on Windows
    MSYS2's /c/... read as c:/..., in one case."""
    p = p.replace("\\", "/").rstrip("/")
    if os.name == "nt":
        m = re.match(r"^/([a-zA-Z])(/.*)?$", p)
        if m:
            p = m.group(1) + ":" + (m.group(2) or "")
        p = p.lower()
    return p


def inside(d, root):
    n, r = norm(d), norm(root)
    return n == r or n.startswith(r + "/")


def linker_args(ldlibs):
    """What a printed LDLIBS line hands the linker, in order: its own words,
    and the arguments inside each -Wl,a,b,... and after each -Xlinker, which
    reach ld as words of their own (round 6, R7, item 34: VR7 hid a second
    -L in -Wl,-L, and it passed)."""
    out, it = [], iter(ldlibs)
    for f in it:
        if f.startswith("-Wl,"):
            out.extend(a for a in f[4:].split(",") if a)
        elif f == "-Xlinker":
            nxt = next(it, None)
            if nxt is not None:
                out.append(nxt)
        else:
            out.append(f)
    return out


def l_dirs(ldlibs):
    """A printed LDLIBS line's library directories in order - -L<dir> and
    -L <dir>, and ld's --library-path=<dir> and --library-path <dir>, given
    to the compiler or inside -Wl, and -Xlinker - each with the -l flags
    after it, up to the next, that are neither the install's nor the
    system's."""
    out, args, i = [], linker_args(ldlibs), 0
    while i < len(args):
        f, d = args[i], None
        if f in ("-L", "--library-path") and i + 1 < len(args):
            d = args[i + 1]
            i += 1
        elif f.startswith("--library-path="):
            d = f[len("--library-path="):]
        elif f.startswith("-L"):
            d = f[2:]
        elif f.startswith("-l") and out and f not in OURS_L and f not in SYSTEM_L:
            out[-1][1].append(f)
        if d is not None:
            out.append((d, []))
        i += 1
    return out


def absolute(d):
    """A directory named absolutely: /..., \\..., or a drive's C:/... or C:\\..."""
    return d.startswith(("/", "\\")) or bool(re.match(r"^[A-Za-z]:[/\\]", d))


def under_stage(stage, d):
    """Where the stage holds a printed path, the install's DESTDIR being the
    stage: the stage joined with it, for an absolute POSIX path; None for a
    drive's, which DESTDIR cannot be put in front of."""
    n = norm(d)
    if not n.startswith("/") or re.match(r"^[a-z]:", n):
        return None
    return norm(os.path.join(stage, *[p for p in n.split("/") if p]))


def judge_l(lines, found, trees):
    """THE -L RULE (round 6, R7, item 31). Each printed line names the
    install's own library directory, the one the stage holds libcft_ias15.a
    at (`found`), exactly once; and any other -L only outside the source
    tree, the build tree and the stage (`trees`, each named, the innermost
    first), each said beside the libraries it is for. A HIP=1 install
    prints the HIP runtime's directory beside its own -
    "-L/usr/local/lib ... -L/opt/rocm/lib -Wl,-rpath,/opt/rocm/lib
    -lamdhip64 -lstdc++" (G1, MEASURED on nvidia-box, 2026-12-03) - which
    the leg had refused for naming two.

    Tightened by item 34 (VR7's sixth look, MEASURED): the install's own is
    matched exactly - the stage joined with the printed path is where the
    stage holds the library - where it had been any printed suffix of it, so
    "-L/lib" and "-Llocal/lib" had passed as the install's own; no -L of an
    install's line may be relative, since a relative one names a directory
    of wherever the user builds; and the directories ld is handed inside
    -Wl, and after -Xlinker are judged as -L's are, where "-Wl,-L" into the
    build tree had passed. Returns (ok, the own directories as printed, the
    others said, the faults)."""
    own, others, faults = set(), [], []
    stage = trees[0][1]
    for which in ("dropin", "subprocess"):
        ds = l_dirs(lines[which]["LDLIBS"])
        for d, _ in ds:
            if not absolute(d):
                faults.append("-L%s, on the %s line, is relative: an install's line names every library "
                              "directory absolutely" % (d, which))
        mine = [d for d, _ in ds if absolute(d) and len(found) == 1 and under_stage(stage, d) == norm(found[0])]
        if len(mine) != 1:
            faults.append("the %s line names the install's own library directory (where the stage holds "
                          "libcft_ias15.a, %s) %d times; its -L: %s"
                          % (which, found[0] if len(found) == 1 else "%d places" % len(found), len(mine),
                             " ".join("-L" + d for d, _ in ds) or "none"))
        own.update(mine)
        for d, libs in ds:
            if d in mine or not absolute(d):
                continue
            # a printed path the stage holds under DESTDIR, as the install's
            # own is, is the stage's too; a drive letter is never under it
            u = under_stage(stage, d)
            staged = u is not None and os.path.isdir(u)
            where = "the stage" if staged else next((name for name, root in trees if inside(d, root)), None)
            if where:
                faults.append("-L%s, on the %s line, is inside %s" % (d, which, where))
            else:
                others.append("-L%s for %s" % (d, " ".join(libs) if libs else "no library of its own"))
    return not faults, sorted(own), sorted(set(others)), faults


PLACEHOLDER_I = "-I<REBOUND's src>"
# The driver's forms that add an include directory, with their argument
# separate or attached (MEASURED, round 6, R7, item 34b: gcc 16.1 on this
# desktop found a header through each, through none without one).
I_FORMS = ("--include-directory-after", "--include-directory", "-idirafter", "-isystem", "-iquote", "-I")


def include_dirs(cflags):
    """A printed CFLAGS line's include directories in order, as (form, dir):
    -I<dir> and -I <dir>, --include-directory[=]<dir>,
    --include-directory-after[=]<dir>, -isystem, -iquote and -idirafter -
    given to the compiler, inside -Wp,a,b,... or after -Xpreprocessor. The
    placeholder -I<REBOUND's src> names no directory and is left out."""
    args, it = [], iter(cflags)
    for f in it:
        if f.startswith("-Wp,"):
            args.extend(a for a in f[4:].split(",") if a)
        elif f == "-Xpreprocessor":
            nxt = next(it, None)
            if nxt is not None:
                args.append(nxt)
        else:
            args.append(f)
    out, i = [], 0
    while i < len(args):
        f, d = args[i], None
        form = next((p for p in I_FORMS if f.startswith(p)), None)
        if f == PLACEHOLDER_I or f == "-I-" or form is None:
            pass
        elif f == form and i + 1 < len(args):
            d = args[i + 1]
            i += 1
        else:
            d = f[len(form):]
            if form.startswith("--") and d.startswith("="):
                d = d[1:]
        if d:
            out.append((form, d))
        i += 1
    return out


def judge_i(lines, found, trees):
    """THE -I RULE (round 6, R7, item 34b; the lead's ruling, 20:1x). Each
    printed CFLAGS line names exactly one include directory, the install's
    own: the one whose path, joined to the stage, is where the stage holds
    the public headers (`found`). The install prints CFLAGS as
    -I$(INCLUDEDIR), the placeholder and $(REB_USEFLAGS) (READ), so no build
    prints a second. A relative one, and any second one - in -I or in any
    other form above, given to the compiler or hidden in -Wp, or after
    -Xpreprocessor - is refused by name. Until item 34b the -I was matched
    as any suffix of where the stage holds the headers, so "-I/include"
    passed. Returns (ok, the own directory as printed, the faults)."""
    own, faults = set(), []
    stage = trees[0][1]
    for which in ("dropin", "subprocess"):
        ids = include_dirs(lines[which]["CFLAGS"])
        for form, d in ids:
            if not absolute(d):
                faults.append("%s%s, on the %s line, is relative: an install's line names every include "
                              "directory absolutely" % (form, d, which))
        mine = [d for form, d in ids
                if form == "-I" and absolute(d) and len(found) == 1 and under_stage(stage, d) == norm(found[0])]
        if len(mine) != 1:
            faults.append("the %s line names the install's own include directory (where the stage holds "
                          "cft_ias15.h, %s) %d times; its include directories: %s"
                          % (which, found[0] if len(found) == 1 else "%d places" % len(found), len(mine),
                             " ".join(f + d for f, d in ids) or "none"))
        own.update(mine)
        for form, d in ids:
            if (form == "-I" and d in mine) or not absolute(d):
                continue
            where = next((name for name, root in trees if inside(d, root)), None)
            faults.append("%s%s, on the %s line, is a second include directory%s: the install prints one"
                          % (form, d, which, (", inside " + where) if where else ""))
    return not faults, sorted(own), faults


def i_rule(lines, found, trees, build):
    """The -I rule on planted lines (round 6, R7, item 34b): three controls,
    each a planted CFLAGS line that must be refused by name - the install's
    own -I printed as a shorter suffix of it ("-I/include"), printed
    relative, and a second include directory hidden in -Wp,-I. Planted into
    copies of the printed lines, in memory."""
    print("check_headers: the -I rule on planted lines (round 6, R7, item 34b)", flush=True)
    stage = trees[0][1]
    own = [d for form, d in include_dirs(lines["dropin"]["CFLAGS"])
           if form == "-I" and absolute(d) and len(found) == 1 and under_stage(stage, d) == norm(found[0])]
    if len(own) != 1:
        verdict(False, "the -I rule, planted: the printed drop-in line names the install's own -I %d times, "
                "so nothing could be planted" % len(own))
        return
    flag = "-I" + own[0]

    def planted(edit):
        return {k: {"CFLAGS": edit(list(v["CFLAGS"])), "LDLIBS": list(v["LDLIBS"])} for k, v in lines.items()}

    cases = (
        ("(l)", "the install's own -I printed as a shorter suffix of it (-I/include)",
         planted(lambda c: [("-I/include" if f == flag else f) for f in c]), "0 times"),
        ("(m)", "the install's own -I printed relative (-Ilocal/include)",
         planted(lambda c: [("-Ilocal/include" if f == flag else f) for f in c]), "is relative"),
        ("(n)", "a second include directory inside the build tree, hidden in -Wp,-I",
         planted(lambda c: c + ["-Wp,-I" + os.path.join(build, "planted").replace("\\", "/")]),
         "is a second include directory, inside the build tree"),
    )
    for tag, what, cp, phrase in cases:
        ok, _, faults = judge_i(cp, found, trees)
        named = [f for f in faults if phrase in f]
        verdict(not ok and bool(named), "control %s, %s: refused by name: %s"
                % (tag, what, named[0] if named else "NOT refused" if ok else "; ".join(faults)))


def l_rule(lines, found, trees, build):
    """The -L rule on planted lines (round 6, R7, items 31 and 34): the HIP=1
    shape passes, the HIP runtime's directory said with its library; and
    seven controls, each a planted line that must be refused by name - the
    install's own -L wrong, a second -L inside the build tree, the install's
    own -L missing (item 31); the install's own printed as a shorter
    suffix of it, or relative; a second -L relative into the build tree, or
    hidden in -Wl,-L (item 34, VR7's sixth look). Planted into copies of the
    printed lines, in memory: the rule reads nothing else."""
    print("check_headers: the -L rule on planted lines (round 6, R7, items 31 and 34)", flush=True)
    stage = trees[0][1]
    own = [d for d, _ in l_dirs(lines["dropin"]["LDLIBS"])
           if absolute(d) and len(found) == 1 and under_stage(stage, d) == norm(found[0])]
    if len(own) != 1:
        verdict(False, "the -L rule, planted: the printed drop-in line names the install's own -L %d times, "
                "so nothing could be planted" % len(own))
        return
    flag = "-L" + own[0]

    def planted(edit):
        return {k: {"CFLAGS": list(v["CFLAGS"]), "LDLIBS": edit(list(v["LDLIBS"]))} for k, v in lines.items()}

    # The others the planted line must give are the printed lines' own plus
    # the planted ROCm one: a HIP=1 NVIDIA install already prints
    # -L<cuda>/lib64 for -lcudart, and the expectation of the ROCm one alone
    # failed there (round 6, R6, item 7, MEASURED on the 5060 Ti).
    _, _, printed_others, _ = judge_l(lines, found, trees)
    want = sorted(set(printed_others + ["-L/opt/rocm/lib for -lamdhip64"]))
    hip = planted(lambda l: l + ["-L/opt/rocm/lib", "-Wl,-rpath,/opt/rocm/lib", "-lamdhip64", "-lstdc++"])
    ok, own_h, others, faults = judge_l(hip, found, trees)
    verdict(ok and own_h == own and others == want,
            "the HIP=1 shape (G1's line: the install's own -L, then -L/opt/rocm/lib -Wl,-rpath,/opt/rocm/lib "
            "-lamdhip64 -lstdc++) passes: the install's own -L%s, and %s (the printed lines' own: %s)%s"
            % (own_h[0] if own_h else " (none)", ", ".join(others) or "nothing else",
               ", ".join(printed_others) or "none", "".join("\n           " + f for f in faults)
               + ("" if others == want else "\n           where it must give: %s" % ", ".join(want))))
    cases = (
        ("(e)", "the install's own -L wrong (-L/usr/local/lib64)",
         planted(lambda l: [("-L/usr/local/lib64" if f == flag else f) for f in l]), "0 times"),
        ("(f)", "a second -L inside the build tree",
         planted(lambda l: l + ["-L" + os.path.join(build, "planted").replace("\\", "/"), "-lplanted"]),
         "is inside the build tree"),
        ("(g)", "the install's own -L missing",
         planted(lambda l: [f for f in l if f != flag]), "0 times"),
        ("(h)", "the install's own -L printed as a shorter suffix of it (-L/lib)",
         planted(lambda l: [("-L/lib" if f == flag else f) for f in l]), "0 times"),
        ("(i)", "the install's own -L printed relative (-Llocal/lib)",
         planted(lambda l: [("-Llocal/lib" if f == flag else f) for f in l]), "is relative"),
        ("(j)", "a second -L relative into the build tree (-Lbuild/planted)",
         planted(lambda l: l + ["-Lbuild/planted", "-lplanted"]), "is relative"),
        ("(k)", "a second -L inside the build tree, hidden in -Wl,-L",
         planted(lambda l: l + ["-Wl,-L" + os.path.join(build, "planted").replace("\\", "/"), "-lplanted"]),
         "is inside the build tree"),
    )
    for tag, what, cp, phrase in cases:
        ok, _, _, faults = judge_l(cp, found, trees)
        named = [f for f in faults if phrase in f]
        verdict(not ok and bool(named), "control %s, %s: refused by name: %s"
                % (tag, what, named[0] if named else "NOT refused" if ok else "; ".join(faults)))


def printed_lines(log):
    """The install's two pairs of lines, by the heading above each."""
    out = {}
    which = None
    for line in open(log, encoding="utf-8", errors="replace").read().splitlines():
        if line.startswith("  the subprocess API"):
            which = "subprocess"
        elif line.startswith("  the C drop-in"):
            which = "dropin"
        m = re.match(r"^\s+(CFLAGS|LDLIBS)\s+\+=\s+(.*)$", line)
        if m and which:   # a placeholder such as -I<REBOUND's src> is one word
            out.setdefault(which, {})[m.group(1)] = re.findall(r"-I<[^>]*>|\S+", m.group(2))
    return out


def rebound_public(reb, dst):
    """rebound.h and every header its own #include "..." lines name."""
    os.makedirs(dst, exist_ok=True)
    names = ["rebound.h"]
    for line in open(os.path.join(reb, "rebound.h"), encoding="utf-8", errors="replace"):
        m = re.match(r'^\s*#\s*include\s+"([^"]+)"', line)
        if m:
            names.append(m.group(1))
    for n in names:
        shutil.copy(os.path.join(reb, n), os.path.join(dst, n))
    return names


def strip_comments(text):
    text = re.sub(r"/\*.*?\*/", " ", text, flags=re.S)
    text = re.sub(r"//[^\n]*", " ", text)
    return "\n".join(l for l in text.splitlines() if not l.lstrip().startswith("#"))


def public_functions(incdir, headers):
    """Every cft_* function a header declares at file scope: a name, a
    parenthesised list, a semicolon. Function pointers and typedefs are
    not functions."""
    names = []
    for h in headers:
        body = strip_comments(open(os.path.join(incdir, h), encoding="utf-8").read())
        for m in re.finditer(r"\b(cft_\w+)\s*\(([^;{}()]*)\)\s*;", body):
            before = body[max(0, body.rfind(";", 0, m.start()), body.rfind("}", 0, m.start())):m.start()]
            if "typedef" in before or before.rstrip().endswith("(*"):
                continue
            if m.group(1) not in names:
                names.append(m.group(1))
    return names


# The table has external linkage on purpose. A static one whose entries are
# only tested against NULL is folded away at -O1 - a function's address is
# never NULL - and with it every reference, so a declaration with nothing
# behind it linked; control (d) caught exactly that in this leg's first
# version. An external table must be emitted, and every entry relocated.
ADDR_C = r"""/* check_headers: every installed header, every public function's address */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
%(includes)s
typedef void (*cft_fn)(void);
const cft_fn check_headers_fns[] = {
%(fns)s
};
int main(void){
    const size_t n = sizeof check_headers_fns / sizeof check_headers_fns[0];
    uint64_t mix = 0;
    for (size_t i = 0; i < n; i++){
        uintptr_t u; memcpy(&u, &check_headers_fns[i], sizeof u);
        mix = mix * 1099511628211ULL + (uint64_t)u;
    }
    printf("%%d public functions linked (addresses mixed: %%016llx); version %%s, max bodies %%d, "
           "archive version %%d, identity cap %%d, integrator \"%%s\"\n", (int)n, (unsigned long long)mix,
           CFT_REBOUND_VERSION, CFT_REBOUND_MAX_BODIES, CFT_ARCHIVE_VERSION,
           CFT_ARCHIVE_IDENTITY_MAX, CFT_IAS15_INTEGRATOR_NAME);
    return 0;
}
"""

SUB_C = r"""/* check_headers: the subprocess API, by its own printed line */
#include <stdio.h>
#include <string.h>
#include "cft_rebound.h"
static struct reb_simulation *bodies(size_t n){
    struct reb_simulation *r = reb_simulation_create();
    r->G = 1.0; r->dt = 0.01;
    struct reb_particle p; memset(&p, 0, sizeof p);
    p.m = 1.0; reb_simulation_add(r, p);
    for (size_t i = 1; i < n; i++){
        memset(&p, 0, sizeof p);
        p.x = 1.0 + (double)i; p.vy = 1.0 / p.x;
        reb_simulation_add(r, p);
    }
    return r;
}
int main(void){
    char why[512] = "";
    struct reb_simulation *r = bodies(2);
    r->particles[1].m = 1e-3;
    struct cft_rebound_options o; memset(&o, 0, sizeof o);
    o.format = CFT_REBOUND_FP128; o.epsilon = 0.0;
    struct cft_rebound_result res; memset(&res, 0, sizeof res);
    const int rc = cft_rebound_steps(r, 5, &o, &res);
    printf("%s: 5 binary128 steps, rc %d, steps_done %ld, t %.17g, through %s\n",
           cft_rebound_version(), rc, res.steps_done, r->t, cft_rebound_program_path(&o));
    reb_simulation_free(r);
    r = bodies(CFT_REBOUND_MAX_BODIES);
    const int at_cap = cft_rebound_check(r, why, sizeof why);
    reb_simulation_add(r, r->particles[r->N - 1]);
    const int past = cft_rebound_check(r, why, sizeof why);
    printf("CFT_REBOUND_MAX_BODIES %d: check %d at the cap, %d one past it: %.120s\n",
           CFT_REBOUND_MAX_BODIES, at_cap, past, why);
    reb_simulation_free(r);
    return rc != 0 || res.steps_done != 5 || at_cap != 0 || past == 0;
}
"""

DROPIN_C = r"""/* check_headers: the drop-in, by its own printed line; as C and as C++ */
#include <stdio.h>
#include <string.h>
#include "cft_ias15.h"
#include "cft_archive.h"
static char path[] = "check_headers_dropin.bin";
int main(void){
    const int fmt = cft_ias15_format_code("fp128");
    cft_ias15_register(CFT_IAS15_INTEGRATOR_NAME);
    struct reb_simulation *r = reb_simulation_create();
    r->G = 1.0; r->dt = 0.01;
    struct cft_ias15_state *s = (struct cft_ias15_state *)
        reb_simulation_set_integrator(r, CFT_IAS15_INTEGRATOR_NAME);
    if (!s || cft_ias15_configure(r, fmt, 0.0, 0) || cft_archive_bind(r)){ puts("no state"); return 2; }
    struct reb_particle p; memset(&p, 0, sizeof p);
    p.m = 1.0; reb_simulation_add(r, p);
    p.m = 1e-3; p.x = 1.0; p.vy = 1.0; reb_simulation_add(r, p);
    p.m = 1e-6; p.x = 0.0; p.y = 2.0; p.vx = -0.7; p.vy = 0.0; reb_simulation_add(r, p);
    reb_simulation_steps(r, 10);
    remove(path);
    reb_simulation_save_to_file(r, path);
    reb_simulation_steps(r, 5);
    const double x = r->particles[2].x, vy = r->particles[1].vy;
    reb_simulation_free(r);
    /* the archive's own load */
    enum cft_archive_status st;
    struct reb_simulation *a = cft_archive_load(path, 0, fmt, NULL, &st);
    if (!a){ printf("cft_archive_load: %s\n", cft_archive_status_str(st)); return 3; }
    const char *prov = cft_ias15_provenance_str(cft_ias15_get_state(a)->provenance);
    reb_simulation_steps(a, 5);
    const int a_same = a->particles[2].x == x && a->particles[1].vy == vy;
    reb_simulation_free(a);
    /* REBOUND's own load, then the archive's decision */
    struct cft_archive_info info;
    if (cft_archive_probe(path, 0, &info)){ puts("cft_archive_probe failed"); return 4; }
    struct reb_simulation *b = reb_simulation_create_from_file(path, 0);
    if (!b){ puts("REBOUND's load failed"); return 5; }
    const enum cft_archive_status st2 = cft_archive_finish_load(b, &info, fmt, NULL);
    reb_simulation_steps(b, 5);
    const int b_same = b->particles[2].x == x && b->particles[1].vy == vy;
    printf("3 particles at binary128, saved at step 10: cft_archive_load %s (%s), REBOUND's load and "
           "finish_load %s; 5 steps on, both %s the uninterrupted run\n", cft_archive_status_str(st), prov,
           cft_archive_status_str(st2), a_same && b_same ? "identical to" : "DIFFER from");
    const int bad = st != CFT_ARCHIVE_EXACT || st2 != CFT_ARCHIVE_EXACT || !a_same || !b_same ||
                    b->status == REB_STATUS_GENERIC_ERROR;
    reb_simulation_free(b);
    remove(path);
    return bad;
}
"""


def staged_dirs(stage, name, skip):
    """Every directory of the stage that holds `name`, outside this leg's own."""
    hits = []
    for dp, dn, fn in os.walk(stage):
        dn[:] = [d for d in dn if os.path.join(dp, d) not in skip]
        if name in fn:
            hits.append(dp)
    return hits


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default="build")
    ap.add_argument("--stage", default="build/hstage")
    ap.add_argument("--reb", default="third_party/rebound/src")
    ap.add_argument("--cc", default="cc")
    ap.add_argument("--cxx", default="g++")
    a = ap.parse_args()
    stage = os.path.abspath(a.stage)
    work = os.path.join(stage, "check")
    rebinc = os.path.join(stage, "rebound_public")
    reblib = os.path.join(stage, "rebound_lib")
    for d in (work, rebinc, reblib):
        shutil.rmtree(d, ignore_errors=True)
    cc = shutil.which(a.cc) or a.cc
    cxx = shutil.which(a.cxx) or a.cxx
    _, mach = run([cc, "-dumpmachine"])
    _, xmach = run([cxx, "-dumpmachine"])
    print("check_headers: the install staged in %s; C %s (%s), C++ %s (%s)"
          % (a.stage, cc, mach.strip(), cxx, xmach.strip()), flush=True)

    lines = printed_lines(os.path.join(stage, "install.log"))
    have = all(k in lines and "CFLAGS" in lines[k] and "LDLIBS" in lines[k] for k in ("subprocess", "dropin"))
    verdict(have, "the install printed a CFLAGS and an LDLIBS line for the subprocess API and for the drop-in")
    if not have:
        print("RESULT: FAIL")
        return 1
    for k in ("subprocess", "dropin"):
        print("      %-10s CFLAGS += %s\n                 LDLIBS += %s"
              % (k, " ".join(lines[k]["CFLAGS"]), " ".join(lines[k]["LDLIBS"])))
    d_l, s_l = lines["dropin"]["LDLIBS"], lines["subprocess"]["LDLIBS"]
    verdict("-lcft_ias15" in d_l and "-lcft_ias15" not in s_l and "-lcft_rebound" in s_l
            and "-lrebound" in d_l and "-lrebound" in s_l
            and (os.name != "nt" or all("-DBUILDINGLIBREBOUND" in lines[k]["CFLAGS"] for k in lines)),
            "the lines name REBOUND's library, each its own cft-rebound library%s"
            % (", and -DBUILDINGLIBREBOUND" if os.name == "nt" else ""))

    # The install's directories as it printed them - read from its lines,
    # not passed in, so no shell rewrites them on the way - and where the
    # stage holds them. Both lines must name the same two.
    skip = {work, rebinc, reblib}
    hi, hl = staged_dirs(stage, "cft_ias15.h", skip), staged_dirs(stage, "libcft_ias15.a", skip)
    hb = staged_dirs(stage, "ias15_cft" + EXE, skip)

    # -I stays exactly one: the install prints CFLAGS as -I$(INCLUDEDIR),
    # the placeholder and $(REB_USEFLAGS) (Makefile, the install recipe),
    # and $(LIBS), where HIP=1 adds its directory, reaches only LDLIBS - so
    # a HIP=1 install prints no second -I (READ, round 6, R7, item 31). It
    # is matched exactly under the stage, as -L is (item 34b).
    trees = (("the stage", stage), ("the build tree", os.path.abspath(a.build)), ("the source tree", ROOT))
    i_ok, i_own, i_faults = judge_i(lines, hi, trees)
    l_ok, l_own, l_others, l_faults = judge_l(lines, hl, trees)
    i_rule(lines, hi, trees, os.path.abspath(a.build))
    l_rule(lines, hl, trees, os.path.abspath(a.build))
    if not verdict(i_ok and len(i_own) == 1 and l_ok and len(l_own) == 1 and len(hb) == 1,
                   "the printed -I%s and -L%s are where the install put the headers and the libraries, under "
                   "DESTDIR, and the program is in %s%s%s"
                   % ("/".join(i_own) or " (none)", "/".join(l_own) or " (none)",
                      os.path.relpath(hb[0], stage) if len(hb) == 1 else "%d places" % len(hb),
                      ("; outside the trees beside it: " + ", ".join(l_others)) if l_others else "",
                      "".join("\n           " + f for f in i_faults + l_faults))):
        print("RESULT: FAIL")
        return 1
    incd, libd = i_own[0], l_own[0]
    sinc, slib, sbin = hi[0], hl[0], hb[0]

    ours = sorted(f for f in os.listdir(os.path.join(ROOT, "include")) if f.endswith(".h"))
    staged = sorted(os.listdir(sinc))
    from_src = [f for f in staged if os.path.exists(os.path.join(ROOT, "src", f))]
    verdict(all(f in staged for f in ours) and not from_src
            and os.path.isfile(os.path.join(slib, "libcft_rebound.a")),
            "the install put every header of include/ (%d: %s), none of src/'s%s, and both libraries"
            % (len(ours), " ".join(ours), (" (but %s)" % " ".join(from_src)) if from_src else ""))

    os.makedirs(work)
    rnames = rebound_public(a.reb, rebinc)
    os.makedirs(reblib)
    shutil.copy(os.path.join(a.build, "librebound.a"), reblib)
    print("      REBOUND's public set, from rebound.h's own includes: %d headers; its library copied apart"
          % len(rnames))

    def flags(which, inc_dir):
        """A printed pair, the install's paths where the stage holds them,
        <REBOUND's src> its public set, and -lrebound found apart."""
        cf = [("-I" + inc_dir) if f == "-I" + incd else ("-I" + rebinc) if f == "-I<REBOUND's src>" else f
              for f in lines[which]["CFLAGS"]]
        lf = []
        for f in lines[which]["LDLIBS"]:
            lf += ["-L" + slib, "-L" + reblib] if f == "-L" + libd else [f]
        return cf, lf

    def union_libs():
        """Both lines' libraries in one link: each line's own library, then
        what they share, in the printed order."""
        d, s = flags("dropin", sinc)[1], flags("subprocess", sinc)[1]
        return ([f for f in d if f.startswith("-L")] + [f for f in d if f not in s] +
                [f for f in s if f not in d] + [f for f in d if f in s and not f.startswith("-L")])

    def build(src_name, text, lang, which, out, inc_dir=sinc, libs=None, extra=()):
        src = os.path.join(work, src_name)
        open(src, "w", encoding="utf-8").write(text)
        cf, lf = flags(which, inc_dir)
        if libs is not None:
            lf = libs
        comp = [cxx, "-std=c++11", "-x", "c++"] if lang == "c++" else [cc, "-std=c99"]
        cmd = comp + ["-O1", "-Wall", "-Wextra"] + list(extra) + cf + ["-o", out, src] + lf
        return run(cmd)

    def ours_warned(log, inc_dir):
        """Warnings whose location is an installed header."""
        return [l for l in log.splitlines() if "warning" in l and
                any(os.path.join(inc_dir, h).replace("\\", "/") in l.replace("\\", "/") or
                    l.startswith(h + ":") for h in ours)]

    env = dict(os.environ, CFT_REBOUND_IAS15=os.path.join(sbin, "ias15_cft" + EXE))

    # 0. each installed header alone
    alone_bad = []
    for lang in ("c", "c++"):
        for h in ours:
            rc, log = build("alone_%s.%s" % (h[:-2], "cpp" if lang == "c++" else "c"), '#include "%s"\n' % h,
                            lang, "dropin", os.path.join(work, "alone.o"), libs=[], extra=("-fsyntax-only",))
            if rc or ours_warned(log, sinc):
                alone_bad.append("%s as %s: %s" % (h, lang.upper(), log.strip().splitlines()[0][:160]
                                                   if log.strip() else "rc %d" % rc))
    verdict(not alone_bad, "each of the %d installed headers compiles alone, as C and as C++, with no warning "
            "of its own%s" % (len(ours), "".join("\n           " + b for b in alone_bad)))

    # 1. every header, every function, C and C++, linked by both lines
    funcs = public_functions(sinc, ours)
    incl = "\n".join('#include "%s"' % h for h in ours)
    addr = ADDR_C % {"includes": incl, "fns": ",\n".join("    (cft_fn)%s" % f for f in funcs)}
    for lang in ("c", "c++"):
        out = os.path.join(work, "addr_%s%s" % ("cxx" if lang == "c++" else "c", EXE))
        rc, log = build("addr.%s" % ("cpp" if lang == "c++" else "c"), addr, lang, "dropin", out, libs=union_libs())
        warned = ours_warned(log, sinc)
        ok = rc == 0 and not warned
        if rc == 0:
            rc, log = run([out], env=env)
            ok = ok and rc == 0
        verdict(ok, "%s: every installed header included and all %d public functions' addresses taken, linked "
                "by both printed lines%s: %s" % (lang.upper(), len(funcs), (", but %d warnings of ours" % len(warned))
                                                 if warned else "", log.strip().splitlines()[-1][:170]
                                                 if log.strip() else "(nothing)"))
        if not ok:
            print(log[-2000:])
    print("      the public functions, read from the headers: %s" % " ".join(funcs))

    # 2. the subprocess API by its own line
    out = os.path.join(work, "sub" + EXE)
    rc, log = build("sub.c", SUB_C, "c", "subprocess", out)
    if rc == 0:
        rc, log = run([out], env=env, cwd=work)
    verdict(rc == 0, "the subprocess API, linked by its own line, run through the staged ias15_cft:\n           %s"
            % "\n           ".join(l[:200] for l in log.strip().splitlines()[-2:]))
    if rc:
        print(log[-2000:])

    # 3 and 4. the drop-in by its own line, C and C++
    for lang in ("c", "c++"):
        out = os.path.join(work, "dropin_%s%s" % ("cxx" if lang == "c++" else "c", EXE))
        rc, log = build("dropin.%s" % ("cpp" if lang == "c++" else "c"), DROPIN_C, lang, "dropin", out)
        if rc == 0:
            rc, log = run([out], env=env, cwd=work)
        verdict(rc == 0, "the drop-in as %s, linked by its own line:\n           %s"
                % (lang.upper(), log.strip().splitlines()[-1][:260] if log.strip() else "(nothing)"))
        if rc:
            print(log[-2000:])

    # the reader (a), (c) and (d) use, on both linkers' words first
    undefined_self_test()

    # the controls, each from a copy of the stage's headers
    print("check_headers: R7a's four controls, each a copy that must fail")

    def copy_inc(tag, header, edits):
        d = os.path.join(work, "ctl_" + tag)
        shutil.copytree(sinc, d)
        p = os.path.join(d, header)
        t = open(p, encoding="utf-8").read()
        for old, new in edits:
            n = t.count(old)
            if n != 1:
                verdict(False, "control %s: an edit lands %d times in %s, not once, so it was not run"
                        % (tag, n, header))
                return None
            t = t.replace(old, new)
        open(p, "w", encoding="utf-8").write(t)
        return d

    # (a) cft_archive.h without its extern "C": the C++ drop-in must not link
    d = copy_inc("no_extern_c", "cft_archive.h", [
        ('#ifdef __cplusplus\nextern "C" {\n#endif\n\n/* The name this project', '/* The name this project'),
        ('#ifdef __cplusplus\n}\n#endif\n#endif /* CFT_ARCHIVE_H */', '#endif /* CFT_ARCHIVE_H */')])
    if d:
        rc, log = build("ctl_a.cpp", DROPIN_C, "c++", "dropin", os.path.join(work, "ctl_a" + EXE), inc_dir=d)
        undef = undefined(log)
        verdict(rc != 0 and undef and all(u.startswith("cft_archive_") for u in undef),
                "control (a), cft_archive.h without extern \"C\": the C++ drop-in does not link, the %d archive "
                "calls it makes undefined (%s)" % (len(undef), ", ".join(undef)))
    # (b) binarydata.h again in cft_ias15.h: it no longer compiles against REBOUND's public set
    d = copy_inc("binarydata", "cft_ias15.h", [('#include "cft.h"                   /* CFT_FP64',
                                                '#include "binarydata.h"\n#include "cft.h"                   /* CFT_FP64')])
    if d:
        rc, log = build("ctl_b.c", DROPIN_C, "c", "dropin", os.path.join(work, "ctl_b" + EXE), inc_dir=d)
        m = re.search(r"cft_ias15\.h:\d+:\d+:[^\n]*binarydata\.h[^\n]*", log)
        verdict(rc != 0 and m is not None, "control (b), cft_ias15.h including REBOUND's binarydata.h: the "
                "drop-in does not compile against REBOUND's public set (%s)"
                % (m.group(0).strip() if m else "no such error, rc %d" % rc))
    # (c) the subprocess line used for the drop-in: it must not link
    rc, log = build("ctl_c.c", DROPIN_C, "c", "subprocess", os.path.join(work, "ctl_c" + EXE))
    undef = undefined(log)
    verdict(rc != 0 and len(undef) > 0, "control (c), the drop-in linked by the subprocess API's line: "
            "%d undefined (%s)" % (len(undef), ", ".join(undef)))
    # (d) a public declaration with no definition: the address program must not link
    d = copy_inc("planted", "cft_ias15.h", [("void cft_ias15_set_artifact(const char *path);",
                                             "void cft_ias15_set_artifact(const char *path);\n"
                                             "int cft_ias15_planted_nowhere(void);")])
    if d:
        f2 = public_functions(d, ours)
        addr2 = ADDR_C % {"includes": incl, "fns": ",\n".join("    (cft_fn)%s" % f for f in f2)}
        rc, log = build("ctl_d.c", addr2, "c", "dropin", os.path.join(work, "ctl_d" + EXE), inc_dir=d,
                        libs=union_libs())
        planted = "cft_ias15_planted_nowhere"
        undef = undefined(log)
        verdict(rc != 0 and planted in f2 and planted in undef,
                "control (d), a declaration with no definition: read as public function %d of %d, and the "
                "address program does not link (%s)" % (f2.index(planted) + 1 if planted in f2 else 0, len(f2),
                                                         "undefined: %s" % ", ".join(undef)
                                                         if undef else "nothing undefined read, rc %d" % rc))

    print("RESULT: %s" % ("PASS" if failures == 0 else "FAIL (%d)" % failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
