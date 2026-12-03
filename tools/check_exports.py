#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""check_exports: every name Python calls is exported by the library
Python loads (round 6, R7, item 12).

1.0 does not hide the shared library's exports. What it promises is the
installed headers' names and Python's `__all__`, and nothing else (the
header comments say so). This leg keeps the one dependency that promise
leaves open: python/cft_rebound.py reaches C through ctypes, by name, so
a later round that hides the exports must keep those names, or Python
breaks at a call rather than at a build.

The names are read, not listed: every `lib.cft_*` attribute in the
Python files under python/.

Where the library comes from:

  --objects O...   the objects `make python-lib` links the library from
                   ($(PIC_OBJ)), which the tiers build without a REBOUND
                   wheel. The library exports every global they define:
                   -Wl,--export-all-symbols on Windows, and default
                   visibility, set nowhere in this tree, on Linux and
                   macOS. So each name must be a defined global
                   function in them, by the toolchain's nm.
  --library L      the library itself, loaded as Python loads it
                   (python/cft_rebound.py's load()), each name resolved
                   through ctypes. check-python runs this.

Either way a planted name that no object defines must come out missing,
or this leg fails: a check that cannot fail is not one.

    python tools/check_exports.py --objects build/pic/*.o [--nm nm]
    python tools/check_exports.py --library build/libcft_ias15.dll
"""
import argparse
import os
import re
import shutil
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
PLANTED = "cft_ias15_planted_nowhere"


def python_calls():
    """{name: [file:line, ...]} for every lib.cft_* in python/*.py."""
    calls = {}
    pdir = os.path.join(root, "python")
    for fn in sorted(os.listdir(pdir)):
        if not fn.endswith(".py"):
            continue
        for no, line in enumerate(open(os.path.join(pdir, fn), encoding="utf-8"), 1):
            for m in re.finditer(r"\blib\.(cft_\w+)", line):
                calls.setdefault(m.group(1), []).append("%s:%d" % (fn, no))
    return calls


def defined_globals(nm, objects):
    """Defined global functions (nm's T) in the objects, and how many."""
    p = subprocess.run([nm, "-g", "--defined-only"] + objects, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       text=True)
    if p.returncode != 0:
        raise SystemExit("check_exports: %s failed: %s" % (nm, p.stderr.strip()[-300:]))
    names = set()
    for line in p.stdout.splitlines():
        w = line.split()
        if len(w) == 3 and w[1] == "T":
            names.add(w[2][1:] if w[2].startswith("_") and sys.platform == "darwin" else w[2])
    return names


def resolvable(library):
    sys.path.insert(0, os.path.join(root, "python"))
    import cft_rebound
    lib = cft_rebound.load(library)

    def has(name):
        try:
            getattr(lib, name)
            return True
        except AttributeError:
            return False
    return has


def main():
    ap = argparse.ArgumentParser()
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--objects", nargs="+")
    g.add_argument("--library")
    ap.add_argument("--nm", default=None, help="default: the nm of --cc's toolchain, else nm on PATH")
    ap.add_argument("--cc", default="cc", help="the compiler the objects were built with")
    a = ap.parse_args()
    ok = True

    def verdict(good, text):
        nonlocal ok
        ok &= bool(good)
        print("  %s %s" % ("ok  " if good else "FAIL", text), flush=True)

    calls = python_calls()
    print("check_exports: %d names Python calls, read from python/*.py: %s"
          % (len(calls), ", ".join("%s (%s)" % (n, " ".join(w[:3])) for n, w in sorted(calls.items()))))
    verdict(len(calls) > 0, "Python calls at least one name, so the check below has something to hold")
    if a.objects:
        nm = a.nm
        if nm is None:
            cc = shutil.which(a.cc) or a.cc
            p = subprocess.run([cc, "-print-prog-name=nm"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True)
            cand = p.stdout.strip() if p.returncode == 0 else ""
            nm = shutil.which(cand) if cand else None
            nm = nm or shutil.which("nm") or "nm"
        have = defined_globals(nm, a.objects)
        print("      %s over %d objects: %d defined global functions, %d of them cft_*"
              % (nm, len(a.objects), len(have), sum(1 for n in have if n.startswith("cft_"))))
        where = "a defined global function of the objects the Python library is linked from"
        has = have.__contains__
    else:
        has = resolvable(a.library)
        where = "resolved by ctypes in %s, loaded as cft_rebound.load() loads it" % a.library
    missing = [n for n in sorted(calls) if not has(n)]
    verdict(not missing, "every one is %s%s" % (where, (": MISSING %s" % ", ".join(missing)) if missing else ""))
    verdict(not has(PLANTED), "the control, %s, which nothing defines: %s" % (
        PLANTED, "missing, as it must be" if not has(PLANTED) else "FOUND, so this check cannot fail"))
    print("RESULT: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
