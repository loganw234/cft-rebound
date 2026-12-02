#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""The two rebound.h files `make python-lib` compares, and their line endings.

check-rebound-match (Makefile) holds the pinned clone's rebound.h to the
installed wheel's before it builds the Python library, with CRLF read as
LF in both. REBOUND's .gitattributes sets no eol, so the clone's line
endings are whatever the cloning git's core.autocrlf made them, and
REBOUND's Windows wheel ships its header with CRLF (measured on the
desktop, 2026-12-01: 913 lines, 913 CRLF). Until round 6 the comparison
was byte for byte and refused an LF clone on Windows. This prints both
files, so the log says which case a run took.

It refuses one case outright: a wheel with no src/rebound.h. There
check-rebound-match prints that it cannot compare and exits 0, and
python-lib would be built against headers nobody compared.
"""
import os
import sys

import rebound

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


def describe(path):
    with open(path, "rb") as f:
        data = f.read()
    return data, "%d lines, %d of them CRLF, %d bytes" % (data.count(b"\n"), data.count(b"\r\n"), len(data))


def main():
    pin = os.path.join(ROOT, "third_party", "rebound", "src", "rebound.h")
    wheel = os.path.join(os.path.dirname(rebound.__libpath__), "src", "rebound.h")
    print("rebound %s (githash %s) at %s" % (rebound.__version__, rebound.__githash__, rebound.__libpath__))
    a, da = describe(pin)
    print("  the pinned clone's rebound.h: %s" % da)
    if not os.path.isfile(wheel):
        print("FAIL: the wheel ships no %s, so check-rebound-match would compare nothing" % wheel)
        return 1
    b, db = describe(wheel)
    print("  the wheel's src/rebound.h:    %s" % db)
    if a == b:
        print("  identical, byte for byte")
    elif a.replace(b"\r\n", b"\n") == b.replace(b"\r\n", b"\n"):
        print("  the same once CRLF is read as LF, which is how check-rebound-match compares them")
    else:
        print("  they differ in content: check-rebound-match will refuse python-lib")
    return 0


if __name__ == "__main__":
    sys.exit(main())
