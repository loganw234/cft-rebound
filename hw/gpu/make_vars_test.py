#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# The test of check-gpu's GPU_LEGS and GPU_SKIP reaching its second line,
# check_wave's, by that name (round 6). Nothing runs: every
# case is `make -n check-gpu` with the variables, in TREE (a tree with its
# third_party clones, so that make can plan the prerequisites), with the
# Makefile under test given by -f. Each case holds which of the recipe's two
# lines run, the argv each runs with, and that a line left out prints itself
# by name. The cases a user had before (neither variable, a GPU_SKIP without
# check_wave) must give the argv the OLD Makefile gives, word for word; and
# `make -n -B` of the three tiers (check, check-quick, check-light) must be
# the OLD Makefile's, byte for byte: the change reaches check-gpu only.
# Then each MUTANT, a copy of the new Makefile with one piece of the change
# undone, must FAIL; a mutant whose edit does not land exactly once is
# REFUSED, never run as if it were one, and the test FAILs.
#
#   python3 hw/gpu/make_vars_test.py --tree TREE --new MAKEFILE --old MAKEFILE
#                                    [--make MAKE] [--old-file F] [VAR=VALUE ...]
# (the OLD Makefile: e.g. `git show 4f53e4d:Makefile > /tmp/Makefile.old`)
# (VAR=VALUE: passed to every make, e.g. OS=Windows_NT PYTHON=python3 HIP=1)
import argparse
import os
import shlex
import subprocess
import sys
import tempfile

GPU = "python3 tools/check_gpu.py "
WAVE = "python3 tools/check_wave.py "

# (GPU_LEGS, GPU_SKIP) -> (check_gpu's line: None = runs with no --legs/--skip,
#   ("legs", X) / ("skip", X) / ("legs+skip", X, Y), or ("NOT RUN", why);
#   check_wave's line: "runs" or ("NOT RUN", why)); old: the old Makefile's
#   argv must be the same
CASES = [
    ("", "", None, "runs", True),
    ("", "check_records", ("skip", "check_records"), "runs", True),
    ("", "check_records,check_python", ("skip", "check_records,check_python"), "runs", True),
    ("", "check_wave", None, ("NOT RUN", "GPU_SKIP names it"), False),
    ("", "check_records,check_wave", ("skip", "check_records"), ("NOT RUN", "GPU_SKIP names it"), False),
    ("", "check_wave,check_records", ("skip", "check_records"), ("NOT RUN", "GPU_SKIP names it"), False),
    ("check_records", "", ("legs", "check_records"), ("NOT RUN", "GPU_LEGS does not name it"), False),
    ("check_records,check_zonal", "", ("legs", "check_records,check_zonal"), ("NOT RUN", "GPU_LEGS does not name it"),
     False),
    ("check_records,check_wave", "", ("legs", "check_records"), "runs", False),
    ("check_wave,check_records", "", ("legs", "check_records"), "runs", False),
    ("check_wave", "", ("NOT RUN", "GPU_LEGS names check_wave alone"), "runs", False),
    ("check_wave", "check_wave", ("NOT RUN", "GPU_LEGS names check_wave alone"), ("NOT RUN", "GPU_SKIP names it"),
     False),
    ("check_records,check_zonal", "check_zonal", ("legs+skip", "check_records,check_zonal", "check_zonal"),
     ("NOT RUN", "GPU_LEGS does not name it"), False),
    # a list may be spaced as well as commaed: each name its own, in either variable
    ("check_records check_zonal", "", ("legs", "check_records,check_zonal"), ("NOT RUN", "GPU_LEGS does not name it"),
     False),
    ("check_records check_wave", "", ("legs", "check_records"), "runs", False),
    ("", "check_records check_python", ("skip", "check_records,check_python"), "runs", False),
    ("", "check_records check_wave", ("skip", "check_records"), ("NOT RUN", "GPU_SKIP names it"), False),
]

MUTANTS = [
    ("check_wave's line ignores both variables",
     '\t$(if $(GPU_WAVE_NOT),@echo "check_wave: NOT RUN ($(GPU_WAVE_NOT))",$(PYTHON) tools/check_wave.py',
     '\t$(if ,@echo "check_wave: NOT RUN ($(GPU_WAVE_NOT))",$(PYTHON) tools/check_wave.py'),
    ("check_gpu's line is given check_wave in GPU_LEGS",
     "GPU_LEGS_C    = $(subst $(GPU_SPACE),$(GPU_COMMA),$(strip $(filter-out check_wave,$(GPU_LEGS_W))))",
     "GPU_LEGS_C    = $(subst $(GPU_SPACE),$(GPU_COMMA),$(strip $(GPU_LEGS_W)))"),
    ("check_gpu's line is given check_wave in GPU_SKIP",
     "GPU_SKIP_C    = $(subst $(GPU_SPACE),$(GPU_COMMA),$(strip $(filter-out check_wave,$(GPU_SKIP_W))))",
     "GPU_SKIP_C    = $(subst $(GPU_SPACE),$(GPU_COMMA),$(strip $(GPU_SKIP_W)))"),
    ("GPU_LEGS naming check_wave alone still runs check_gpu (with every leg)",
     "GPU_GPU_NOT   = $(if $(strip $(GPU_LEGS_W)),$(if $(GPU_LEGS_C),,GPU_LEGS names check_wave alone))",
     "GPU_GPU_NOT   ="),
    ("a GPU_LEGS without check_wave still runs check_wave",
     ",$(if $(strip $(GPU_LEGS_W)),$(if $(filter check_wave,$(GPU_LEGS_W)),,GPU_LEGS does not name it)))",
     ",)"),
    ("a skipped line runs silently instead of printing itself",
     '@echo "check_wave: NOT RUN ($(GPU_WAVE_NOT))"', "@true"),
    ("check_gpu's list keeps its spaces, not commas",
     "GPU_LEGS_C    = $(subst $(GPU_SPACE),$(GPU_COMMA),",
     "GPU_LEGS_C    = $(subst $(GPU_SPACE),$(GPU_SPACE),"),
    ("a space in GPU_LEGS does not split two names (a comma still does)",
     "GPU_LEGS_W    = $(subst $(GPU_COMMA),$(GPU_SPACE),$(GPU_LEGS))",
     "GPU_LEGS_W    = $(subst $(GPU_COMMA),$(GPU_SPACE),$(subst $(GPU_SPACE),+,$(GPU_LEGS)))"),
    ("a space in GPU_SKIP does not split two names (a comma still does)",
     "GPU_SKIP_W    = $(subst $(GPU_COMMA),$(GPU_SPACE),$(GPU_SKIP))",
     "GPU_SKIP_W    = $(subst $(GPU_COMMA),$(GPU_SPACE),$(subst $(GPU_SPACE),+,$(GPU_SKIP)))"),
    # this one reaches a tier, not check-gpu: the tiers' comparison must see it
    ("TIER: make check's check_wave line given one more argument",
     "--leg check_wave --mode full $(IN_WAVE) -- $(PYTHON) tools/check_wave.py --build $(B)\n",
     "--leg check_wave --mode full $(IN_WAVE) -- $(PYTHON) tools/check_wave.py --build $(B) --keep\n"),
]


def make_n(a, makefile, *extra):
    p = subprocess.run([a.make, "-n", "-C", a.tree, "-f", makefile] + a.vars + list(extra),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    return p.returncode, p.stdout


def recipe(text):
    """check-gpu's two lines from make -n's output: (gpu, wave), each an
    argv list, ("NOT RUN", why), or None if absent; backslash-newlines joined."""
    lines, joined = text.splitlines(), []
    i = 0
    while i < len(lines):
        l = lines[i]
        while l.rstrip().endswith("\\") and i + 1 < len(lines):
            i += 1
            l = l.rstrip()[:-1] + " " + lines[i].strip()
        joined.append(l.strip())
        i += 1
    gpu = wave = None
    for l in joined:
        if l.startswith(GPU):
            gpu = shlex.split(l)
        elif l.startswith(WAVE):
            wave = shlex.split(l)
        elif l.startswith('echo "check_gpu: NOT RUN ('):
            gpu = ("NOT RUN", l[len('echo "check_gpu: NOT RUN ('):-2])
        elif l.startswith('echo "check_wave: NOT RUN ('):
            wave = ("NOT RUN", l[len('echo "check_wave: NOT RUN ('):-2])
    return gpu, wave


def opts(argv):
    out = {}
    for k in ("--legs", "--skip"):
        if k in argv:
            out[k] = argv[argv.index(k) + 1]
    return out


def run_cases(a, makefile, old, say):
    bad = 0
    for legs, skip, want_gpu, want_wave, same_as_old in CASES:
        var = ["GPU_LEGS=" + legs] if legs else []
        var += ["GPU_SKIP=" + skip] if skip else []
        rc, out = make_n(a, makefile, *(var + ["check-gpu"]))
        gpu, wave = recipe(out)
        why = []
        if rc != 0:
            why.append("make -n rc %d: %s" % (rc, out.strip().splitlines()[-1:]))
        # check_gpu's line
        if isinstance(want_gpu, tuple) and want_gpu[0] == "NOT RUN":
            if gpu != want_gpu:
                why.append("check_gpu: want NOT RUN (%s), got %s" % (want_gpu[1], gpu))
        elif not isinstance(gpu, list):
            why.append("check_gpu: want it to run, got %s" % (gpu,))
        else:
            o = opts(gpu)
            want = {} if want_gpu is None else (
                {"--legs": want_gpu[1]} if want_gpu[0] == "legs" else {"--skip": want_gpu[1]} if want_gpu[0] == "skip"
                else {"--legs": want_gpu[1], "--skip": want_gpu[2]})
            if o != want:
                why.append("check_gpu: want %s, got %s" % (want, o))
            if any("check_wave" in x for x in gpu):
                why.append("check_gpu is given check_wave: %s" % " ".join(gpu))
        # check_wave's line
        if want_wave == "runs":
            if not isinstance(wave, list):
                why.append("check_wave: want it to run, got %s" % (wave,))
        elif wave != want_wave:
            why.append("check_wave: want NOT RUN (%s), got %s" % (want_wave[1], wave))
        if same_as_old:
            orc, oout = make_n(a, old, *(var + ["check-gpu"]))
            if recipe(oout) != (gpu, wave):
                why.append("not the old Makefile's argv: old %s, new %s" % (recipe(oout), (gpu, wave)))
        label = "GPU_LEGS=%s GPU_SKIP=%s" % (legs or "''", skip or "''")
        if say:
            print("  %s %s: check_gpu %s; check_wave %s%s" % (
                "ok  " if not why else "FAIL", label,
                " ".join(gpu[gpu.index("--expect") + 2:]) or "(no --legs, no --skip)" if isinstance(gpu, list)
                else "NOT RUN (%s)" % gpu[1] if gpu else "absent",
                "runs" if isinstance(wave, list) else "NOT RUN (%s)" % wave[1] if wave else "absent",
                "; " + "; ".join(why) if why else ""))
        bad += bool(why)
    return bad


def tiers(a, makefile, old, say):
    # -o: the staged install's recipe is a recursive make, which make runs
    # even under -n; held old, the plans are each tier's own lines
    bad = 0
    for t in ("check", "check-quick", "check-light"):
        rn, new_out = make_n(a, makefile, "-B", "-o", a.old_file, t)
        ro, old_out = make_n(a, old, "-B", "-o", a.old_file, t)
        new_out, old_out = new_out.replace(makefile, "Makefile"), old_out.replace(old, "Makefile")
        same = rn == ro == 0 and new_out == old_out
        if say:
            print("  %s make -n -B %s: rc %d and %d, %d and %d lines, %s" % (
                "ok  " if same else "FAIL", t, rn, ro, len(new_out.splitlines()), len(old_out.splitlines()),
                "byte for byte the old Makefile's" if same else "NOT the old Makefile's"))
        bad += not same
    return bad


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--tree", required=True)
    ap.add_argument("--new", required=True)
    ap.add_argument("--old", required=True)
    ap.add_argument("--make", default="make")
    ap.add_argument("--old-file", default="build/hstage/install.log",
                    help="held old (make -o) in the tiers' plans: a target whose recipe is a recursive make")
    ap.add_argument("vars", nargs="*")
    a = ap.parse_args()
    a.new, a.old = os.path.abspath(a.new), os.path.abspath(a.old)
    print("make_vars_test: check-gpu's GPU_LEGS and GPU_SKIP, by make -n in %s" % a.tree)
    bad = run_cases(a, a.new, a.old, True)
    bad += tiers(a, a.new, a.old, True)
    print("make_vars_test: the mutants, each one piece of the change undone, each must FAIL")
    src = open(a.new, encoding="utf-8").read()
    for name, old_t, new_t in MUTANTS:
        if src.count(old_t) != 1:
            print("  REFUSED %s: its edit's target is in the Makefile %d time(s), not once" % (name, src.count(old_t)))
            bad += 1
            continue
        mut = src.replace(old_t, new_t, 1)
        fd, path = tempfile.mkstemp(prefix="Makefile.mutant.")      # never in the tree under test
        try:
            with os.fdopen(fd, "w", encoding="utf-8", newline="") as f:
                f.write(mut)
            n = tiers(a, path, a.old, False) if name.startswith("TIER: ") else run_cases(a, path, a.old, False)
        finally:
            os.unlink(path)
        print("  %s %s: %d case(s) FAIL" % ("ok  " if n else "MISS", name, n))
        bad += not n
    print("RESULT: %s" % ("PASS" if not bad else "FAIL, %d" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
