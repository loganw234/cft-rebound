#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# check_version (round 6, R1): the version is written once, in
# include/cft_rebound_version.h, and every place it is printed is held to
# it; and the identity - the record's `# identity` line and the drop-in's
# archived cft_identity, which one function formats - is held byte for
# byte across the two.
#
#   python tools/check_version.py [--build build] [--header FILE]
#       [--program EXE] [--wave EXE] [--probe EXE] [--probe-rebound EXE]
#       [--python-module FILE] [--problem FILE] [--steps N]
#       [--python-lib FILE] [--work DIR] [--keep]
#
# Every artifact defaults to the one the build directory holds, and the
# options exist so that a control can put one changed copy in its place.
#
# 1. THE HEADER. Its four macros - MAJOR, MINOR and PATCH, decimal with no
#    leading zero, and SUFFIX, "" or a hyphen and a semantic-versioning
#    pre-release - each defined exactly once. They give the version V, put
#    together as the header puts CFT_REBOUND_VERSION together. The probe
#    prints CFT_REBOUND_VERSION as the C compiler put it together, and that
#    must be V too, so this reading is held to the compiler's.
# 2. EVERY PLACE V IS PRINTED, each held to V and named when it is not:
#    - `ias15_cft --version` and `wave --version`, each run with no other
#      argument: rc 0, nothing on stderr, and exactly one line,
#      "ias15_cft (cft-rebound) V" and "wave (cft-rebound) V". wave is the
#      host twin the tiers build (make wave-host);
#    - cft_rebound_version() in libcft_ias15.a and in libcft_rebound.a,
#      through the two probes the tiers build from tools/version_probe.c,
#      each linked with one of them;
#    - Python's cft_rebound.__version__, imported in an isolated process
#      of its own (-I), which loads no library to answer;
#    - the identity token: the first word of the program's `# identity`
#      line, cft_rebound=V, in a short record at every format below; and
#      of wave's `# identity` line, in a short record of its own;
#    - the first word of the drop-in archive's cft_identity, at every
#      format below;
#    - with --python-lib, cft_rebound_version() in the Python shared
#      library, loaded through cft_rebound.load(). It needs the REBOUND
#      wheel, so no tier passes it.
# 3. THE IDENTITY, at fp64, fp128 and fp256, on the artifact
#    CFT_REBOUND_ARTIFACT names (the software backend when it is unset):
#    the program's `# identity` line with its prefix removed, and the
#    drop-in's cft_identity as cft_archive_probe() reads it from the file
#    the drop-in saved, are the same bytes; the archive's identity_bytes is
#    their length and its terminator, and it was not cut; and the state's
#    own identity, before the save, is the same bytes again. Beside each,
#    the two runs' physics: the steps each took and the time it reached.
#
# Each artifact is printed with its size and build time, and the header
# with its own: the tell for a consumer that was not rebuilt (METHOD.md
# section 5, a stale binary). A disagreement says which was built before
# the header was last written.
#
#   exit 0: every check passes; 1: a FAIL, by name; 2: it could not run.

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
EXE = ".exe" if os.name == "nt" else ""
FORMATS = ("fp64", "fp128", "fp256")
# The header's four macros and what each must look like (semantic
# versioning 2.0.0: no leading zero; a pre-release is dot-separated
# identifiers of [0-9A-Za-z-]).
NUM = r"(0|[1-9][0-9]*)"
MACROS = (("MAJOR", NUM), ("MINOR", NUM), ("PATCH", NUM),
          ("SUFFIX", r'"((?:-[0-9A-Za-z-]+(?:\.[0-9A-Za-z-]+)*)?)"'))
PREFIX = b"# identity "


class Refused(Exception):
    """Cannot run at all: exit 2."""


def stamp(path):
    try:
        st = os.stat(path)
    except OSError:
        return "MISSING"
    return "%d bytes, built %s" % (st.st_size, time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(st.st_mtime)))


def header_version(path):
    """V from the header's text, and the lines it came from."""
    try:
        text = open(path, encoding="ascii").read()
    except (OSError, ValueError) as e:
        raise Refused("cannot read the version header %s: %s" % (path, e))
    part, lines = {}, []
    for name, form in MACROS:
        hits = re.findall(r"^[ \t]*#[ \t]*define[ \t]+(CFT_REBOUND_VERSION_%s)[ \t]+(.*?)[ \t]*$" % name, text, re.M)
        if len(hits) != 1:
            raise Refused("%s defines CFT_REBOUND_VERSION_%s %d times; it must be once" % (path, name, len(hits)))
        m = re.fullmatch(form, hits[0][1])
        if not m:
            raise Refused("%s: CFT_REBOUND_VERSION_%s is %s, which is not %s" % (path, name, hits[0][1], form))
        part[name] = m.group(1)
        lines.append("%s %s" % hits[0])
    return "%s.%s.%s%s" % (part["MAJOR"], part["MINOR"], part["PATCH"], part["SUFFIX"]), lines


def run(cmd, cwd=None):
    """rc, stdout as bytes, stderr as text."""
    try:
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=cwd)
    except OSError as e:
        return None, b"", "cannot run %s: %s" % (cmd[0], e)
    return p.returncode, p.stdout, p.stderr.decode("utf-8", "replace")


def lines_of(out):
    """Lines as bytes, each without its line ending (a Windows program's
    stdout is in text mode, so CRLF)."""
    ls = out.split(b"\n")
    if ls and ls[-1] == b"":
        ls.pop()
    return [l[:-1] if l.endswith(b"\r") else l for l in ls]


def fields(line):
    """A probe line's key=value words after its first word."""
    return dict(w.split("=", 1) for w in line.split()[1:] if "=" in w)


def show(b):
    return b.decode("ascii", "backslashreplace")


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--build", default=os.path.join(root, "build"))
    ap.add_argument("--header", default=os.path.join(root, "include", "cft_rebound_version.h"))
    ap.add_argument("--program")
    ap.add_argument("--wave")
    ap.add_argument("--probe")
    ap.add_argument("--probe-rebound")
    ap.add_argument("--python-module", default=os.path.join(root, "python", "cft_rebound.py"))
    ap.add_argument("--problem", default=os.path.join(root, "data", "problems", "kepler.txt"))
    ap.add_argument("--steps", type=int, default=4)
    ap.add_argument("--python-lib", help="also the Python shared library's cft_rebound_version(); needs the REBOUND wheel")
    ap.add_argument("--work", help="where the drop-in's archives go (default: a temporary directory, removed after)")
    ap.add_argument("--keep", action="store_true", help="keep the work directory")
    a = ap.parse_args()
    b = a.build
    program = a.program or os.path.join(b, "ias15_cft" + EXE)
    wave = a.wave or os.path.join(b, "wave_host" + EXE)
    probe = a.probe or os.path.join(b, "version_probe" + EXE)
    probe_rb = a.probe_rebound or os.path.join(b, "version_probe_rebound" + EXE)

    allok = True

    def verdict(ok, text):
        nonlocal allok
        allok &= bool(ok)
        print("  %s %s" % ("ok  " if ok else "FAIL", text))
        return ok

    print("check_version: the version written once, every place it is printed, and the identity held across "
          "the program and the drop-in")
    art = os.environ.get("CFT_REBOUND_ARTIFACT") or ""
    print("  artifact: %s" % (art or "the software backend (CFT_REBOUND_ARTIFACT unset)"))

    # 1. the header ----------------------------------------------------------
    try:
        V, hl = header_version(a.header)
    except Refused as e:
        print("  REFUSED: %s" % e)
        print("RESULT: FAIL")
        return 2
    hstamp = os.stat(a.header).st_mtime
    print("1. the header, %s (written %s)" % (os.path.relpath(a.header, root),
                                             time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(hstamp))))
    for l in hl:
        print("     #define %s" % l)
    print("   the version: %s" % V)
    for exe in (program, wave, probe, probe_rb):
        print("   artifact %s: %s" % (os.path.relpath(exe, root) if exe.startswith(root) else exe, stamp(exe)))
    print("   python module %s: %s" % (os.path.relpath(a.python_module, root) if a.python_module.startswith(root)
                                       else a.python_module, stamp(a.python_module)))

    def stale(path):
        try:
            return " (built before the header was last written: a stale build)" \
                if os.stat(path).st_mtime < hstamp else ""
        except OSError:
            return ""

    def held(place, got, path=None):
        ok = got == V
        verdict(ok, "%s: %s%s" % (place, got if ok else "%r, where the header says %s" % (got, V),
                                  "" if ok or path is None else stale(path)))
        return ok

    # 2. every place it is printed ------------------------------------------
    print("2. every place the version is printed, held to %s" % V)
    for name, exe in (("ias15_cft", program), ("wave", wave)):
        rc, out, err = run([exe, "--version"])
        ls = lines_of(out)
        want = "%s (cft-rebound) " % name
        got = show(ls[0][len(want):]) if len(ls) == 1 and ls[0].startswith(want.encode()) else None
        if rc != 0 or err.strip() or got is None:
            verdict(False, "%s --version: rc %s, %d line(s) %r, stderr %r; it must be one line, \"%s%s\", rc 0%s"
                    % (name, rc, len(ls), [show(l) for l in ls][:3], err.strip()[:200], want, V, stale(exe)))
        else:
            held("%s --version (one line, rc 0)" % name, got, exe)

    for label, exe in (("libcft_ias15.a's cft_rebound_version(), through version_probe", probe),
                       ("libcft_rebound.a's cft_rebound_version(), through version_probe_rebound", probe_rb)):
        rc, out, err = run([exe])
        kv = {}
        for l in lines_of(out):
            k, _, v = show(l).partition(" ")
            kv[k] = v
        if rc != 0 or "header" not in kv or "library" not in kv:
            verdict(False, "%s: rc %s, stdout %r, stderr %r" % (label, rc, show(out)[:200], err.strip()[:200]))
            continue
        held(label, kv["library"], exe)
        held("%s: CFT_REBOUND_VERSION as the C compiler put it together" % os.path.basename(exe), kv["header"], exe)
        if exe is probe_rb:
            verdict(kv.get("api") == "format_name=fp128",
                    "%s calls into the subprocess API it linked: %s" % (os.path.basename(exe), kv.get("api")))

    mod_dir = os.path.dirname(os.path.abspath(a.python_module))
    rc, out, err = run([sys.executable, "-I", "-c",
                        "import sys; sys.path.insert(0, sys.argv[1]); import cft_rebound; "
                        "print(cft_rebound.__version__); print(cft_rebound.__file__); "
                        "print(sorted(m for m in sys.modules if m.startswith('rebound')))", mod_dir])
    ls = [show(l) for l in lines_of(out)]
    if rc != 0 or len(ls) != 3:
        verdict(False, "Python's cft_rebound.__version__: rc %s, stdout %r, stderr %r" % (rc, ls, err.strip()[-300:]))
    else:
        same = os.path.normcase(os.path.abspath(ls[1])) == os.path.normcase(os.path.abspath(a.python_module))
        verdict(same, "Python imported the module it was given: %s" % ls[1])
        held("Python's cft_rebound.__version__", ls[0], a.python_module)
        verdict(ls[2] == "[]", "Python's import imported no rebound module, so it loaded no library to answer: "
                "rebound modules %s" % ls[2])

    if a.python_lib:
        rc, out, err = run([sys.executable, "-I", "-c",
                            "import sys, ctypes; sys.path.insert(0, sys.argv[1]); import cft_rebound; "
                            "lib = cft_rebound.load(sys.argv[2]); f = lib.cft_rebound_version; "
                            "f.restype = ctypes.c_char_p; print(f().decode('ascii'))", mod_dir, a.python_lib])
        ls = [show(l) for l in lines_of(out)]
        if rc != 0 or len(ls) != 1:
            verdict(False, "the Python shared library's cft_rebound_version(): rc %s, stdout %r, stderr %r"
                    % (rc, ls, err.strip()[-300:]))
        else:
            held("the Python shared library's cft_rebound_version(), %s" % a.python_lib, ls[0], a.python_lib)

    # wave's identity token, from a short record of its own
    rc, out, err = run([wave, "--problem", a.problem, "--steps", str(a.steps), "--sample", "2", "--quiet"])
    wid = [l for l in lines_of(out) if l.startswith(PREFIX)]
    if rc != 0 or len(wid) != 1:
        verdict(False, "wave's record: rc %s, %d `# identity` line(s); stderr %r" % (rc, len(wid), err.strip()[:300]))
    else:
        w = show(wid[0][len(PREFIX):]).split()
        tok = w[0] if w else ""
        if verdict(tok.startswith("cft_rebound="), "wave's `# identity` line begins cft_rebound=: %s" % show(wid[0])):
            held("wave's identity token", tok[len("cft_rebound="):], wave)

    # 3. the identity, the program's and the drop-in's, at every format ------
    print("3. the identity at %s: the program's `# identity` line after its prefix, against the drop-in's "
          "cft_identity as its archive holds it" % ", ".join(FORMATS))
    work = a.work or tempfile.mkdtemp(prefix="check_version_")
    os.makedirs(work, exist_ok=True)
    try:
        for fmt in FORMATS:
            rc, out, err = run([program, "--format", fmt, "--problem", a.problem, "--steps", str(a.steps),
                                "--sample", "2", "--quiet"])
            ls = lines_of(out)
            ids = [l for l in ls if l.startswith(PREFIX)]
            tail = next((show(l) for l in ls if l.startswith(b"# steps_done=")), "")
            psteps = fields("x " + tail[2:]).get("steps_done")
            samples = [l for l in ls if l.startswith(b"sample ")]
            pt = show(samples[-1]).split()[3] if samples else "?"
            if rc != 0 or len(ids) != 1:
                verdict(False, "%s: the program's record: rc %s, %d `# identity` line(s); stderr %r"
                        % (fmt, rc, len(ids), err.strip()[:300]))
                continue
            prog_id = ids[0][len(PREFIX):]
            tok = show(prog_id).split()[0] if prog_id.split() else ""
            if verdict(tok.startswith("cft_rebound="), "%s: the program's `# identity` line begins cft_rebound=: %s"
                       % (fmt, show(prog_id))):
                held("%s: the program's identity token" % fmt, tok[len("cft_rebound="):], program)

            path = os.path.join(work, "version_%s.bin" % fmt)
            rc, out, err = run([probe, "--format", fmt, "--archive", path, "--steps", str(a.steps)])
            rows = {}
            for l in lines_of(out):
                k, _, v = show(l).partition(" ")
                rows.setdefault(k, []).append(v)
            need = ("run", "state_identity", "archive", "archive_identity")
            if rc != 0 or any(len(rows.get(k, ())) != 1 for k in need):
                verdict(False, "%s: the drop-in's run and archive: rc %s, stdout %r, stderr %r"
                        % (fmt, rc, show(out)[-300:], err.strip()[-300:]))
                continue
            runf = fields("x " + rows["run"][0])
            st = fields("x " + rows["state_identity"][0])
            ar = fields("x " + rows["archive"][0])
            ai = fields("x " + rows["archive_identity"][0])
            try:
                arch_id = bytes.fromhex(ai.get("hex", ""))
                state_id = bytes.fromhex(st.get("hex", ""))
            except ValueError:
                verdict(False, "%s: the probe's identity is not hex: %r" % (fmt, rows["archive_identity"][0][:200]))
                continue
            # the physics beside the bits: both runs took the steps asked of them
            verdict(psteps == str(a.steps) and runf.get("steps_done") == str(a.steps) and runf.get("status") == "0"
                    and runf.get("format") == fmt and ar.get("has_cft") == "1",
                    "%s: the program ran %s steps of %s to t=%s; the drop-in %s steps of two bodies to t=%s, "
                    "status %s, and saved an archive with its cft_ fields (has_cft=%s, %s snapshot(s))"
                    % (fmt, psteps, os.path.basename(a.problem), pt, runf.get("steps_done"), runf.get("t"),
                       runf.get("status"), ar.get("has_cft"), ar.get("snapshots")))
            atok = show(arch_id).split()[0] if arch_id.split() else ""
            if verdict(atok.startswith("cft_rebound="), "%s: the archive's cft_identity begins cft_rebound=" % fmt):
                held("%s: the archive's identity token" % fmt, atok[len("cft_rebound="):], probe)
            if prog_id == arch_id:
                verdict(True, "%s: IDENTICAL, %d bytes: the program's identity and the drop-in's cft_identity"
                        % (fmt, len(prog_id)))
            else:
                k = next((i for i in range(min(len(prog_id), len(arch_id))) if prog_id[i] != arch_id[i]),
                         min(len(prog_id), len(arch_id)))
                verdict(False, "%s: the program's identity (%d bytes) and the drop-in's cft_identity (%d bytes) "
                        "differ from byte %d: program %r, archive %r" % (fmt, len(prog_id), len(arch_id), k,
                                                                          show(prog_id[k:k + 40]),
                                                                          show(arch_id[k:k + 40])))
            verdict(ai.get("bytes") == str(len(arch_id) + 1) and ai.get("cut") == "0",
                    "%s: the archive's identity_bytes is %s, its %d bytes and the terminator, and cut=%s"
                    % (fmt, ai.get("bytes"), len(arch_id), ai.get("cut")))
            verdict(state_id == arch_id and st.get("bytes") == ai.get("bytes") and st.get("terminated") == "1",
                    "%s: the state's identity before the save is the same %s bytes, terminated=%s"
                    % (fmt, st.get("bytes"), st.get("terminated")))
    finally:
        if a.keep:
            print("  kept %s" % work)
        elif not a.work:
            shutil.rmtree(work, ignore_errors=True)

    print("RESULT: %s" % ("PASS" if allok else "FAIL"))
    return 0 if allok else 1


if __name__ == "__main__":
    sys.exit(main())
