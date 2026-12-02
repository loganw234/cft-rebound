#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# CLAUDE.md's 32-bit trap, as a check rather than a print. On the desktop
# a bare `cc` once resolved to MSYS2's mingw32 toolchain, and the link died
# on a good 64-bit object with "file format not recognized". make compiles
# with `cc`: the Makefile's `CC ?= gcc` does not override make's built-in
# default (every compile line in a tier's log begins `cc -c`). The wave
# host is built with `g++`.
#
# This fails unless every compiler it is given targets x86_64, by its own
# `-dumpmachine`, and names each one either way.
#
#   bash tools/ci/check_x86_64.sh cc g++
set -u
status=0
if [ $# -eq 0 ]; then
    echo "check_x86_64: FAIL - name the compilers to check"
    exit 2
fi
for c in "$@"; do
    if ! m="$("$c" -dumpmachine 2>&1)"; then
        echo "check_x86_64: FAIL - $c -dumpmachine did not run: $m"
        status=1
        continue
    fi
    case "$m" in
        x86_64-*)
            echo "check_x86_64: ok   $c ($(command -v "$c")) targets $m" ;;
        *)
            echo "check_x86_64: FAIL - $c ($(command -v "$c")) targets $m, not x86_64:" \
                 "a 32-bit or foreign toolchain is first on PATH (CLAUDE.md, \"Building on Windows\")"
            [ "${GITHUB_ACTIONS:-}" = true ] && echo "::error title=check_x86_64::$c targets $m, not x86_64"
            status=1 ;;
    esac
done
exit $status
