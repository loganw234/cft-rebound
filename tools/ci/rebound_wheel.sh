#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# The REBOUND wheel CI installs, derived from the pin rather than typed
# beside it: the nearest tag at or before the commit third_party/MANIFEST
# pins (git describe), which for bdfda4bd is 5.1.1 - README.md's
# "5.1.1 + 6". `make python-lib` then holds that wheel's rebound.h to the
# pinned clone's, with CRLF read as LF in both (check-rebound-match), and
# refuses a mismatch, so a pin moved past a release whose wheel differs
# fails there, by name.
#
# Only a plain release, N.N.N with an optional leading v, is taken. Any
# other nearest tag is refused by name, rather than handed to pip: an
# annotated tag on the pin's release commit outranks the release's own
# lightweight tag in git describe (VR2, measured on a scratch clone: a tag
# "5.1.1-annotated" there came back in place of 5.1.1).
#
#   tools/ci/rebound_wheel.sh            print the version
#   tools/ci/rebound_wheel.sh PYTHON     and install rebound==<it> with
#                                        tools/ci/requirements.txt into
#                                        PYTHON, wheels only: pip never
#                                        builds REBOUND from source here
set -euo pipefail
root="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
commit="$(awk '$1 == "rebound" { print $3 }' "$root/third_party/MANIFEST")"
if [ -z "$commit" ]; then
    echo "rebound_wheel: third_party/MANIFEST has no rebound line" >&2
    exit 1
fi
tag="$(git -C "$root/third_party/rebound" describe --tags --abbrev=0 "$commit")"
ver="${tag#v}"
if ! [[ "$ver" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo "rebound_wheel: REFUSED - the pin's nearest tag is '$tag', which is not a plain release N.N.N" >&2
    exit 1
fi
echo "rebound_wheel: the pin ${commit:0:8}'s nearest tag is $tag, so the wheel is rebound==$ver"
if [ $# -ge 1 ]; then
    "$1" -m pip install --only-binary=:all: "rebound==$ver" -r "$root/tools/ci/requirements.txt"
fi
