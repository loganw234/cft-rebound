#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# This tree on a GPU as it is, held to the software backend gate by gate
# (ROUND5.md, P1; ROADMAP's GPU half, step 2). `make HIP=1 check-gpu` runs
# it on a GPU host. It is in none of the desktop's three tiers: the desktop
# has no GPU, and there it refuses by name.
#
#   python tools/check_gpu.py [--build build] [--artifact hip:0] [--hip 1]
#                             [--expect TEXT] [--legs a,b,...] [--skip a,b,...]
#                             [--no-legs] [--parts controls,routes,seam]
#                             [--formats fp64,fp128,fp256] [--keep] [--list]
#   python tools/check_gpu.py --reach check_archive,check_seams,check_headers
#   python tools/check_gpu.py --analyse <build>/check_gpu/<pid>/witness/<leg>
#                             (a kept leg's verdict re-read; runs nothing)
#   python tools/check_gpu.py --legs LEG --standin 'PROG [WORD ...]'
#                             (control s: a stand-in in LEG, which must FAIL it)
#
# 0. THE DEVICE. ias15_cft --probe opens the artifact with CFT_HIP_INFO=1. A
#    host with no such device, or a build whose libcft has no GPU backend, is
#    REFUSED by name (rc 2) and nothing else runs. With --hip 1 (the
#    Makefile's HIP) a libcft.a without backend_hip.o is named as V0's
#    stale-library trap. The probe's one device line is the line every later
#    process must print; the routes the device does not publish are read
#    from the probe, never typed.
#
# 1. THE WITNESS. A record's `backend=hip:0` only echoes the artifact string
#    the run was given (src/ias15_cft.c, main(); V0, entry 54), so it proves
#    nothing. Each leg runs against a shadow of the build directory, its
#    top-level files linked, in which ias15_cft, check_dropin, gate_real and
#    version_probe (and the other gate programs, watched, for --reach) are a
#    witness: a script that runs the real program
#    with the caller's arguments, environment and stdin, passes its output
#    back as it comes, and keeps it. When the run was on a device
#    (CFT_REBOUND_ARTIFACT, or --artifact, set) it runs the same arguments
#    once more on the software backend, its output files redirected, and keeps
#    that too. An archive a run writes (gate_real --save and --save-each,
#    version_probe --archive, gate_real's own files in its working directory)
#    is kept from both runs and held field by field (compare_archives(): what
#    any two runs of one build differ in - REBOUND's walltime,
#    walltime_last_steps, rand_seed and each body's pointers - set aside by
#    name, taken out of both sides before they are paired, with the snapshot
#    sizes in each blob footer held less their bytes, and nothing else); and
#    the software run of a --resume reads the archive the software backend's
#    own run wrote, through the witness's map, never the device's, or the
#    process FAILs. So for every process a leg
#    starts, whatever spawns it (a gate, compare_run.py, extract_particle.py,
#    check_corrector's check_dropin, check_checkpoint's gate_real, the
#    subprocess API's ias15_cft), this driver holds:
#    - its device line: at least one, and every one the probe's. A process
#      that ran the software backend while its leg was pointed at the device
#      is a STAND-IN and FAILs its leg by name, with its arguments. Counted
#      apart, and reported: a process refused by its own arguments before it
#      opened any device (it exits non-zero with no record, and the software
#      backend refuses the same arguments with the same rc, stdout and
#      stderr; check_corrector's --trace-pc beside --replay-iters is one);
#      a process whose arguments open no device (NO_DEVICE_ARGV: `ias15_cft
#      --version`, a version probe with none), held to exactly those
#      arguments, rc 0, no record, and the software run printing the same;
#      and a DRIVER, gate_subprocess, which opens no device by design and
#      starts the ias15_cft processes that do, held to printing no device
#      line of its own (its children inherit its stderr: its device lines
#      must be exactly theirs, each read from its own record - more and it
#      opened a device, whose work has no software run; fewer and a child's
#      record claims a line it never passed on - or the leg FAILs);
#    - its record: the software backend's from the same arguments, every line,
#      every counter and every output file (--dt-out, --attempts-out,
#      --record-iters) byte for byte. Set aside: the header's backend= value
#      and the two self-tests' banners, which name what they ran on; the
#      trailer's timings, each by its name (seconds, steps_per_s,
#      wall_seconds, today's nine t_ buckets, system_steps_per_s: a key not
#      named is held, t_ or not); and the by= of a route the device does not
#      publish (absent on the device, opt_in in software; entry 54), counted.
#      stderr is compared too, device lines and the `done:` line's seconds
#      set aside, and a difference there is printed;
#      An archive a flag names that the device's run did not write is
#      kept as missing and FAILs, by name (before round 6's item 10 for G1,
#      only the leg's own reader failed it);
#    - its physics, beside the bits: steps, rejections, passes, flags.
#    A CHILD a witnessed program runs through its own argv[0] (gate_real's
#    sequences 16 to 20, R7: system("\"<argv[0]>\" --switch-child ...")) comes
#    back through the witness too: the witness starts the real program with
#    argv[0] its own path, and each child's witness, knowing it by
#    CHECK_GPU_TREE, keeps its record with its place in its parent's run
#    (ROOT/dev/N in the device's run, ROOT/sw/N in the software replay, N/M
#    for a child's own) and runs it once. The software replay's children run
#    on the software backend; they are counted, and must print no device
#    line. Each child of the device's run is accounted for: a device line,
#    the probe's, where it opened the device, or none, only in a mode
#    CHILD_OPENS_NONE names (gate_real's --big-child, --switch-child and
#    --switch-rebound, MEASURED on the RX 7600 at every format; any other
#    child with no device line FAILs by name, round 6, G1's item 12), each
#    class named in the leg's verdict line by program and mode; and
#    either way it is held to the child at its place in the replay - its
#    arguments, rc, stdout, each file a flag names and each archive it wrote
#    in its working directory, field by field. A child with no twin, or of a
#    run with no record, FAILs; a device run's child on the software backend
#    is a STAND-IN; a child of a process on the software backend is named
#    with it, a stand-in's children once that stand-in is found above them,
#    and a child marked as under a stand-in with none above it FAILs (round 6,
#    G1's item 8: at bd419cf gate_real's 52 children ran past the witness,
#    which strace caught on the RX 7600 and WSL would not).
#    The leg's own verdict (rc 0, RESULT: PASS or check_dropin's "every case
#    passed", no FAIL line) is required as well. So a leg passes on the GPU
#    only if it passes, every process it started ran on the device, and every
#    record it made is the software backend's.
#    Where strace is installed (nvidia-box; not WSL cft-gpu), each leg runs
#    under it, execve alone traced (seccomp-bpf), and every run of a witnessed
#    program must be one its witness accounts for: a process that ran the real
#    program past the witness, which the witness cannot see, FAILs its leg.
#
#    THE CONTROLS, permanent, each a real run through the witness: a record
#    with one hex digit planted after the run must DIFFER by line and column,
#    and so must the trailer's calls= one more (on the line whose timings are
#    set aside), a key t_new=1 added to that line (a t_ key that is not one
#    of today's timings; the clean run's own timings, every one set aside,
#    are counted beside it) and an attempts record with one outcome turned;
#    a device line changed by one character must FAIL as not the probe's; a
#    run whose environment names no artifact must FAIL as a stand-in; a run
#    without CFT_HIP_INFO must FAIL for its missing device line;
#    check_records' whole quick leg run with no artifact, which passes by
#    itself, must FAIL here, every process of it a stand-in; under strace, a
#    process that runs ias15_cft past its witness must be caught; and a
#    program that runs itself again in two children through argv[0], as
#    gate_real does (control h, CONTROL_H_C, built here with cc), must have
#    each child held to its twin at its place in the software replay, must
#    have its children caught as run past the witness with the fix taken out
#    (argv[0] the real program's: no record of theirs, and the strace of
#    execve where it runs), and must FAIL naming its first child when that
#    child is a STAND-IN. Three more rules are held on records written
#    here, run with every check-gpu: a Python command whose processes made
#    no library call on the device's environment FAILs, but
#    tools/check_exports.py's, by that path from the tree's root and not
#    by its end (control i); a driver with one device line fewer or one
#    more than its children's records FAILs (control j); a device run's
#    archive recorded as missing FAILs by name (control k); and a gate_real
#    --hook-child child with no device line FAILs by name, where a
#    --switch-child passes as one that opened none, and a child marked as
#    under a stand-in with none above it FAILs (control l).
#    And the VERDICT READER (control r, run with every check-gpu): every last
#    line the C gates and check_archive can print, read from their sources,
#    each read as PASS or FAIL as it says, and a planted "check_dropin
#    --wide256: 1 FAILURES" read as a failure (round 6, G1: R3's leg's lines
#    were unknown to it).
#
#    Each leg round 6 added (NEW_LEGS) runs its PLANTED DIFFERENCES too, on
#    what it kept (plant_leg()): at every format its replayed processes ran
#    at, one process's first and last value-bearing stdout lines and, where
#    it wrote archives, a byte of its first and of its last wide field; the
#    same in one child it ran through argv[0]; one such child's device line
#    taken out, a --hook-child where there is one, as a child that ran in
#    software would print; an archive a flag names, recorded as missing; and
#    in gate_subprocess, one device line taken out of the driver's stderr.
#    Each is planted alone into a copy of what the
#    leg kept of the process, its children with it, and each is caught by
#    name by the same analysis the leg's verdict came from, nothing else in
#    the copy differing. Each edit is checked on the copy itself to land
#    exactly once - its target where it was, the planted text once more than
#    before, nothing else moved - and is refused otherwise, never run as a
#    "mutant" that is the clean copy; a plant whose target is absent (a line
#    the process never printed, a byte past the end) is shown refused (round
#    6, G1's item 11: before, the check compared the plant with itself and
#    was true by construction). The Python leg's plants are checked the same
#    way. And each has a
#    STAND-IN control (--standin, control s): one process of the leg runs the
#    software backend while the leg points at the device, and the leg must
#    FAIL naming it (the leg is stopped once that process's record is kept).
#
# 2. THE ROUTES (V0, entry 54), at every format. Forced on, `scalar` and
#    `reduce_seg` run on the device in the software backend's bits: every
#    line of the forced run is the unforced software run's but the route's
#    own, and the operations the software run carried as fallbacks the
#    device carried as calls, with no fallback. Forced on, every route the
#    device does not publish is refused by name, where the software backend
#    runs the same command. --door-selftest on the device gives the summary
#    the software backend gives with those routes hidden (116 identical and
#    48 not compared at binary64 at this commit, derived, not typed), and
#    every case line the same, `absent` for `hidden`.
#
# 3. THE GPU SEAM (ROUND4.md, "What the integrator keeps"; ROUND5.md).
#    tools/make_ring.py's two-wave ring, its zonal line kept, recorded on the
#    device from a first step far too large, so that both waves reject and
#    are sampled. tools/compare_run.py, run with no artifact, holds that GPU
#    record against this tree's CPU reruns: both members IDENTICAL, and
#    their particles. A particle's replay (particle_compare()) carries four
#    classes of value: the schedule (t, dt_next, dt_last, E, the exact-time
#    pair), the trailer's counters, the wave's massive bodies (its first
#    ones, tools/extract_particle.py) and the particle's own body, where the
#    member's own comparison holds all four and every other body; the
#    sampled bodies and the massive count are read from compare_run.py's own
#    particle lines. In each wave in turn one value on one line is planted,
#    one plant a run, in every class:
#    - the schedule: t, dt_next and the exact-time pair's t_lo, which the
#      host's augmented sum makes;
#    - the trailer's counters: mean_pc_iterations, on the wave's trailer line;
#    - a massive body: x of body 1;
#    - a sampled particle's own body: vy of the wave's first sampled
#      particle in the clean run;
#    - and a body no sampled replay carries: vz of the last body, a test
#      particle (unless it is one sampled).
#    The sample-line plants go on the wave's first and last sampled lines.
#    Each must FAIL the planted wave naming that line and column (or that
#    counter), and FAIL naming them too every sampled particle of the wave
#    whose replay carries the value (all of them for the schedule, the
#    trailer and a massive body; the one for its own body; none for a body
#    no replay carries), the rest staying IDENTICAL; the other wave stays
#    IDENTICAL, its particles too. A last verdict a form holds that every
#    class has a plant in each wave. So a compare_run.py that never compares
#    a member, a member's particles, a particle's own body or the trailer's
#    counters FAILs the seam on those plants (V1 measured the gaps in turn:
#    every plant in wave 0; no plant asking anything of the planted wave's
#    particles; none on a particle's own body). The record's columns are
#    read here from its own `# columns:` line, apart from compare_run.py's
#    reader. That is REBOUND's order; the same is done once more in the FMA
#    form (--arith fma), the form P2's kernel is held in, with x of body 1,
#    dt_next, the sampled particle's vy and the trailer in each wave.
#
# 4. THE LEGS, each in its quick form as the Makefile's check-quick runs it
#    (check_dropin as check-light runs it, --light), the commands read from
#    the Makefile and never retyped: check_records, check_equivalence and
#    check_program_engine at binary64; check_ensemble, check_ring,
#    check_replay and check_compare_run; check_zonal and check_reversal;
#    check_corrector (with --library, check_dropin --light with the exit
#    test forced on) and check_dropin, the registered integrator's.
#    Round 6 (G1) adds, each as check-quick runs it: check_version (the
#    version, and the identity of the program and of a drop-in archive at
#    each format, on the device); check_record_grammar (fresh records of the
#    device read by docs/RECORD.md's grammar); gate_subprocess (the
#    subprocess API: its ias15_cft children on the device, each held to the
#    software backend, the long line's at binary256 among them);
#    gate_real_fp64, _fp128 and _fp256 and check_checkpoint (the drop-in's
#    checkpoints, R7's sequences 9 to 11 among them, every archive held field
#    by field); check_dropin_wide256 (R3's: the drop-in at binary256); and
#    check_python, which is 4b.
#
# 4b. PYTHON (check_python): the commands of the check-python and
#    check-python-control recipes, each run on the device and on the software
#    backend, every Python process of each held by PY_SITE (its header, at
#    the section): the processes the leg points at the device that compute
#    print the probe's device line, the processes their parents point
#    elsewhere compute nothing, each process makes the same count of library
#    calls on both, and the command's stdout is the software backend's byte
#    for byte. Every command must have a process on the device but one:
#    check-python's tools/check_exports.py, which reads the library's
#    exports and calls none of it (PY_OPENS_NONE, its exact path from the
#    tree's root; round 6, G1's items 9 and 12: before, any command whose
#    processes made no library call passed with none there). Its planted
#    differences go into each
#    command that ran on the device and printed the software backend's
#    stdout, even one failing by its own rc alone (py_plantable()). It needs
#    make HIP=1 python-lib and a rebound module.
#
# --skip LEGS (make's GPU_SKIP) leaves legs out, and each prints itself by
# name: NOT RUN (--skip) where the legs are listed (and in --list), again in
# the closing summary beside the legs that ran, and after RESULT's verdict,
# so that a run with legs left out never reads as the whole gate (round 6,
# the lead's ruling of 12-02 on G1's urgent fit-5060). The legs --legs or
# --no-legs leave out are named in a note in both places.
#
# --reach LEGS is not the gate: legs this gate does not hold (check_archive,
# check_seams, check_headers, ...) run on the device through the witness,
# each program reported by whether its processes opened the device, and what
# the witness would say of them. It answers which legs can be pointed at a
# GPU, and gates nothing.
#
# Every verdict carries the device line captured from the run. Exit 0 PASS,
# 1 FAIL, 2 REFUSED. Under <build>/check_gpu/<pid>/: each leg's stdout
# (<leg>.log, which its verdict is read from) and stderr (<leg>.log.err)
# apart, since two streams into one file can cut a line, and the witness's
# copies of every process's output, which are removed after a PASS unless
# --keep; the legs' logs stay.
#
# Not through the gate cache: a GPU run is its own evidence, and a cached
# pass would carry no device line.

import argparse
import json
import os
import platform
import re
import shutil
import signal
import socket
import struct
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
EXE = ".exe" if os.name == "nt" else ""

# The legs: (the Makefile target whose recipe holds the command, the leg's
# name there). The order puts the long ones last. Round 5's eleven, and
# round 6's (G1): R1's check_version, R7's check_record_grammar, the
# subprocess API's gate_subprocess, the drop-in's checkpoints (gate_real at
# each format and check_checkpoint), R3's check_dropin_wide256, and Python,
# whose commands are check-python's and check-python-control's recipes
# (check_python below; a leg of its own kind, PY_LEGS).
GPU_LEGS = [
    ("check-quick", "check_version"),
    ("check-quick", "check_records"),
    ("check-quick", "check_record_grammar"),
    ("check-quick", "gate_subprocess"),
    ("check-quick", "check_equivalence"),
    ("check-quick", "check_program_engine"),
    ("check-quick", "check_ensemble"),
    ("check-quick", "check_ring"),
    ("check-quick", "check_replay"),
    ("check-quick", "gate_real_fp64"),
    ("check-quick", "check_checkpoint"),
    ("python", "check_python"),
    ("check-quick", "check_compare_run"),
    ("check-quick", "check_zonal"),
    ("check-quick", "check_reversal"),
    ("check-quick", "gate_real_fp128"),
    ("check-quick", "check_dropin_wide256"),
    ("check-quick", "check_corrector"),
    ("check-light", "check_dropin_light"),
    ("check-quick", "gate_real_fp256"),
]
# The legs round 6 added. Each also runs its planted differences on what
# it kept (plant_leg(), below), at every format its records carry.
NEW_LEGS = ("check_version", "check_record_grammar", "gate_subprocess", "gate_real_fp64", "gate_real_fp128",
            "gate_real_fp256", "check_checkpoint", "check_python", "check_dropin_wide256")
# Python's leg: the recipes it runs, each line as the Makefile has it.
PY_LEGS = {"check_python": ("check-python", "check-python-control")}
# The programs a leg may start that open the engine, or that --reach asks
# whether they do: each must show a device line when its environment names
# the device. Those in REPLAYED are also run again on the software backend
# and held to it: what they print, and every file they write that a flag
# below names. The rest are only watched, for --reach. gate_stock links no
# libcft at all (the Makefile), and is watched so that the survey shows it
# opening nothing. ias15_ref is REBOUND's own, and wave_host, the kernel's
# host twin, links no libcft.
WITNESSED = ("ias15_cft", "check_dropin", "gate_real", "gate_subprocess", "gate_restart", "gate_write",
             "gate_stock", "gate_promote", "version_probe", "reexec_probe")
REPLAYED = ("ias15_cft", "check_dropin", "gate_real", "version_probe", "reexec_probe")
# A witnessed program that runs itself again in a child does it through its
# argv[0] (gate_real since R7's sequences 16 to 20: system("\"<argv[0]>\"
# --switch-child ..."), tests/gate_real.c's gate_self). So the witness starts
# the real program with argv[0] its own path, and every such child comes back
# through a witness of its own, which knows it as a child by CHILD_TREE: its
# place in its parent's run, the device's or the software replay's. A child is
# run once, never replayed itself; the device run's children are held to the
# software replay's children, place by place (analyse()). reexec_probe is
# control h's program (CONTROL_H_C), a parent and two such children.
CHILD_TREE = "CHECK_GPU_TREE"
UNDER_STANDIN = "CHECK_GPU_UNDER_STANDIN"
# The child modes that may open no device, by program, each its mode's flag,
# which is the child's first argument (round 6, G1's item 12; VG1's finding
# 2). MEASURED on the RX 7600 at f24442d, at all three formats: gate_real's
# --big-child, --switch-child and --switch-rebound children print no device
# line (loads and refusals that never open the engine), and its
# --env-child, --hook-child and --hook-make children print the probe's. A
# child of a device run with no device line FAILs by name unless its program
# and mode are listed here, so that a child that ran on the software backend
# while pointed at the device cannot pass as one that opened none.
CHILD_OPENS_NONE = {"gate_real": ("--big-child", "--switch-child", "--switch-rebound")}


def child_mode(k):
    """A child's program and mode: its program's name and its first argument."""
    return os.path.basename(k["real"]), (k.get("argv") or [""])[0]
# A program's flags that name a file it writes, held byte for byte (OUT);
# an archive it writes, held field by field (ARCH; compare_archives()); a
# prefix of archives it writes, one a step (PREFIX); and an archive it reads
# (IN), which the software backend's run reads as the software backend's own
# run of the same arguments wrote it, never as the device wrote it.
OUT_FLAGS = ("--dt-out", "--attempts-out", "--record-iters")
FLAGS = {
    "ias15_cft": {"out": OUT_FLAGS},
    "gate_real": {"arch": ("--save",), "prefix": ("--save-each",), "in": ("--resume",)},
    "version_probe": {"arch": ("--archive",)},
}
# A program that writes archives under fixed names in its working directory
# (tests/gate_real.c: gate_real.bin, gate_real_old.bin, ...): each written
# during the run is kept from both runs and held field by field too.
CWD_ARCHIVES = {"gate_real": re.compile(r"^gate_real\w*\.bin$")}
# A DRIVER opens no device of its own by design, and starts the processes
# that do: gate_subprocess runs the subprocess API, which runs ias15_cft
# (each a witnessed process), and opens only the software backend itself,
# to read hex (tests/gate_subprocess.c). Held to that: its children inherit
# its stderr, so a driver whose stderr holds more device lines than its
# children's own records do opened the device itself, and is a device
# process like any other.
DRIVERS = ("gate_subprocess",)
# The arguments with which a program opens no device and computes nothing:
# `ias15_cft --version` and a version probe with no arguments, which print
# versions (tools/check_version.py). Such a process is counted apart only
# with exactly these arguments, rc 0, no device line, no record, and the
# software backend's run printing the same rc, stdout and stderr.
NO_DEVICE_ARGV = {"ias15_cft": (("--version",),), "version_probe": ((),)}
DEVICE_LINE = "cft hip: "
# The trailer's timings, set aside, each by its name as src/ias15_cft.c
# prints it today: seconds and steps_per_s in the trailer's printf,
# wall_seconds and the nine t_ rows of trailer_keys[], and an ensemble's
# system_steps_per_s. Named, not matched by a pattern: a key that is not one
# of these is held, until it is named here (V1: under `t_[a-z_]+` a planted
# t_new=1 passed). Control a3 plants one.
TIMING_KEYS = ("seconds", "steps_per_s", "wall_seconds", "t_program", "t_elem", "t_divsqrt", "t_gravity", "t_g_copy",
               "t_g_accum", "t_g_lib", "t_g_divsqrt", "t_reduce", "system_steps_per_s")
TIMING = re.compile(r" (?:%s)=\S+" % "|".join(TIMING_KEYS))

FAILS = []
OKS = [0]


def verdict(ok, text, detail=()):
    print("  %s %s" % ("ok  " if ok else "FAIL", text))
    for d in detail:
        print("       %s" % d)
    if ok:
        OKS[0] += 1
    else:
        FAILS.append(text)
    sys.stdout.flush()
    return ok


class Refused(Exception):
    pass


def built(path):
    try:
        return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(path)))
    except OSError:
        return "MISSING"


def short(text, n=300):
    text = (text or "").strip()
    return text if len(text) <= n else "..." + text[-n:]


# ---------------------------------------------------------------- 0. the device

def probe(real, art, info=True):
    env = {k: v for k, v in os.environ.items() if not k.upper().startswith("CFT_REBOUND_")}
    env["CFT_REBOUND_ARTIFACT"] = art
    if info:
        env["CFT_HIP_INFO"] = "1"
    p = subprocess.run([real, "--probe"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env,
                       cwd=root, stdin=subprocess.DEVNULL)
    caps = {}
    for line in p.stdout.splitlines():
        k, sep, v = line.partition(": ")
        if sep:
            caps.setdefault(k, v)
    routes = {}
    for m in re.finditer(r"^route (\w+): (\S+) .*?(published|NOT published)", p.stdout, re.M):
        routes[m.group(1)] = (m.group(2), m.group(3) == "published")
    devlines = [l for l in p.stderr.splitlines() if l.startswith(DEVICE_LINE)]
    return p.returncode, p.stdout, p.stderr, caps, routes, devlines


def feature_names(bits):
    """The cft_caps.seq_features bits in a mask, by their names in the pinned
    cft.h, read rather than typed."""
    names = []
    try:
        with open(os.path.join(root, "third_party", "cft-fp256", "host", "include", "cft.h")) as f:
            for m in re.finditer(r"^#define (CFT_(?:SEQ_FEAT|FEAT|ALU_EXT)_\w+)\s+0x([0-9a-fA-F]+)u", f.read(), re.M):
                if bits & int(m.group(2), 16):
                    names.append(m.group(1))
    except OSError:
        pass
    return " and ".join(names) or "?"


def libcft_has_hip(lib):
    """Whether libcft.a carries the GPU backend's object, by its member list."""
    try:
        p = subprocess.run(["ar", "t", lib], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    except OSError:
        return None
    if p.returncode != 0:
        return None
    return "backend_hip.o" in p.stdout.split()


# ---------------------------------------------------------------- 1. the witness

WRAPPER = r'''#!%(python)s -B
# check_gpu's witness around %(real)s.
# tools/check_gpu.py writes this file into its shadow build directory; it is
# not a tool of its own. It runs the real program with the caller's arguments,
# environment and stdin, passes its output back as it comes, and keeps it; and
# when the run was on a device, it runs the same arguments once more on the
# software backend, output files redirected, and keeps that too. An archive
# the software run is told to read is the one the software backend's own run
# of the same arguments wrote, found through a map this witness keeps beside
# its records (map-*), never the device's.
# The real program's argv[0] is this witness's own path (SELF), so that a
# program that runs itself again through argv[0] does it through a witness;
# a witness started inside a witnessed run (CHILD_TREE set) is that run's
# child, runs the program once, and keeps its place in the run.
import hashlib, json, os, re, subprocess, sys, threading, time
REAL = %(real)r
PROG = %(prog)r
SHADOW = %(shadow)r
SELF = %(self)r
ARGV0 = %(argv0)r
FLAGS = %(flags)r
CWD_ARCH = %(cwd_arch)r
REPLAY = %(replay)r
TREE = %(tree)r
UNDER = %(under)r


def pump(src, sink, keep):
    while True:
        b = src.read1(65536)
        if not b:
            break
        keep.append(b)
        if sink is not None:
            sink.write(b)
            sink.flush()


def run(argv, env, data, live):
    # argv[0] the witness's own path (ARGV0 "self"); "real" only in control h,
    # the fix taken out, whose children must then be caught running past it
    p = subprocess.Popen([SELF if ARGV0 == "self" else REAL] + argv, executable=REAL, stdin=subprocess.PIPE,
                         stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=env)
    out, err = [], []
    ts = [threading.Thread(target=pump, args=(p.stdout, sys.stdout.buffer if live else None, out)),
          threading.Thread(target=pump, args=(p.stderr, sys.stderr.buffer if live else None, err))]
    for t in ts:
        t.start()
    try:
        if data:
            p.stdin.write(data)
        p.stdin.close()
    except (BrokenPipeError, OSError):
        pass
    for t in ts:
        t.join()
    return p.wait(), b"".join(out), b"".join(err)


def keep(d, name, data):
    with open(os.path.join(d, name), "wb") as f:
        f.write(data)


def mapname(d, key):
    return os.path.join(d, "map-" + hashlib.sha1(key.encode("utf-8", "replace")).hexdigest())


def put_map(d, key, path):
    with open(mapname(d, key) + ".tmp", "w") as f:
        f.write(path)
    os.replace(mapname(d, key) + ".tmp", mapname(d, key))


def twin(d, path):
    """The software backend's own file for an archive this leg's device run
    wrote at path: by the path, or by the prefix of a --save-each it is one
    of (PREFIX<n>.bin). None when no replay in this leg wrote one."""
    p = os.path.abspath(path)
    try:
        with open(mapname(d, p)) as f:
            return f.read()
    except OSError:
        pass
    m = re.match(r"^(.*?)(\d+)\.bin$", p)
    if m:
        try:
            with open(mapname(d, "prefix:" + m.group(1))) as f:
                return f.read() + m.group(2) + ".bin"
        except OSError:
            pass
    return None


def cwd_archives(t0):
    """The archives this program writes under fixed names in its working
    directory, written since t0."""
    out = {}
    if not CWD_ARCH:
        return out
    pat = re.compile(CWD_ARCH)
    for n in sorted(os.listdir(".")):
        try:
            if pat.match(n) and os.path.isfile(n) and os.path.getmtime(n) >= t0:
                with open(n, "rb") as f:
                    out[n] = f.read()
        except OSError:
            pass
    return out


def main():
    argv = sys.argv[1:]
    data = b""
    try:
        if not os.isatty(0):
            data = sys.stdin.buffer.read()
    except (OSError, ValueError):
        data = b""
    env = dict(os.environ)
    try:
        with open(os.path.join(SHADOW, ".leg")) as f:
            d = f.read().strip()
    except OSError:
        d = ""
    d = d or os.path.join(SHADOW, "unattributed")
    os.makedirs(d, exist_ok=True)
    # A child of a witnessed run (gate_real's --switch-child, ...): its place
    # among its parent's children, the n-th of them to start, by a counter
    # file each child claims in turn. It runs the program once: the device
    # run's children and the software replay's are held to each other, place
    # by place, by the driver (analyse()), never replayed one by one, so that
    # what a child writes for its parent is written once, by its own side.
    parent = env.get(TREE, "")
    place = None
    if parent:
        key = hashlib.sha1(parent.encode("utf-8", "replace")).hexdigest()[:16]
        n = 1
        while True:
            try:
                os.close(os.open(os.path.join(d, "kid-%%s-%%d" %% (key, n)), os.O_CREAT | os.O_EXCL | os.O_WRONLY))
                break
            except FileExistsError:
                n += 1
        place = "%%s/%%d" %% (parent, n)
    under = bool(env.get(UNDER))
    # A stand-in, for a control only: SHADOW/.standin names a program and,
    # after it, words its arguments must all hold. The first such process of
    # the leg claims it, and runs the software backend, the device's name
    # taken out of its arguments and its environment. Its record says what it
    # ran on, as any stand-in's would; this marks nothing the driver reads.
    standin = False
    try:
        with open(os.path.join(SHADOW, ".standin")) as f:
            want = f.read().split()
    except OSError:
        want = []
    if want and want[0] == PROG and all(w in argv for w in want[1:]):
        try:
            os.close(os.open(os.path.join(d, "standin.claimed"), os.O_CREAT | os.O_EXCL | os.O_WRONLY))
            standin = True
        except OSError:
            pass
    if standin:
        bare, i = [], 0
        while i < len(argv):
            if argv[i] == "--artifact" and i + 1 < len(argv):
                i += 2
                continue
            bare.append(argv[i])
            i += 1
        argv = bare
        env["CFT_REBOUND_ARTIFACT"] = ""
        env[UNDER] = "1"                # its own children ran under a stand-in
    art = None
    for i in range(len(argv) - 1):
        if argv[i] == "--artifact":
            art = argv[i + 1]
    if art is None:
        art = env.get("CFT_REBOUND_ARTIFACT", "")
    tag = "inv-%%d-%%d" %% (os.getpid(), time.time_ns())
    # Its children know their place in this run: this child's own, or this
    # run's device side. A driver's children (gate_subprocess's ias15_cft)
    # are each a run of its own, replayed by its own witness.
    renv = dict(env)
    if place:
        renv[TREE] = place
    elif REPLAY:
        renv[TREE] = tag + "/dev"
    else:
        renv.pop(TREE, None)
    t0 = time.time()
    rc, out, err = run(argv, renv, data, True)
    t1 = time.time()
    rec = {"real": REAL, "argv": argv, "cwd": os.getcwd(), "artifact": art, "hip_info": env.get("CFT_HIP_INFO"),
           "rc": rc, "seconds": t1 - t0, "stdin_bytes": len(data), "started": t0, "standin": standin,
           "tree": place, "under_standin": under, "argv0": ARGV0,
           "door_env": sorted("%%s=%%s" %% (k, v) for k, v in env.items()
                              if k.upper().startswith("CFT_REBOUND_") and k != "CFT_REBOUND_ARTIFACT")}
    keep(d, tag + ".dev.out", out)
    keep(d, tag + ".dev.err", err)
    # what the device's run wrote: each file a flag names, and each archive
    # of a --save-each prefix, kept as it was when the run ended
    rec["outputs"] = []
    for kind in ("out", "arch"):
        for i in range(len(argv) - 1):
            if argv[i] in FLAGS.get(kind, ()):
                try:
                    with open(argv[i + 1], "rb") as f:
                        keep(d, tag + ".dev" + argv[i], f.read())
                    rec["outputs"].append([kind, argv[i]])
                except OSError:
                    rec["outputs"].append([kind, argv[i] + ":missing"])
    for i in range(len(argv) - 1):
        if argv[i] in FLAGS.get("prefix", ()):
            pdir, base = os.path.split(os.path.abspath(argv[i + 1]))
            got = []
            for n in sorted(os.listdir(pdir)):
                m = re.match(re.escape(base) + r"(\d+)\.bin$", n)
                if m:
                    with open(os.path.join(pdir, n), "rb") as f:
                        keep(d, "%%s.dev%%s.%%s" %% (tag, argv[i], m.group(1)), f.read())
                    got.append(m.group(1))
            rec["outputs"].append(["prefix", argv[i], got])
    cw = cwd_archives(t0)
    for n, b in cw.items():
        keep(d, tag + ".dev-cwd-" + n, b)
    rec["cwd_archives"] = sorted(cw)
    if art and REPLAY and not place:
        sargv, notes, i = [], [], 0
        while i < len(argv):
            a = argv[i]
            if a == "--artifact" and i + 1 < len(argv):
                i += 2
                continue
            if i + 1 < len(argv) and (a in FLAGS.get("out", ()) or a in FLAGS.get("arch", ())):
                sp = os.path.join(d, tag + ".sw" + a)
                if a in FLAGS.get("arch", ()):
                    put_map(d, os.path.abspath(argv[i + 1]), sp)
                sargv += [a, sp]
                i += 2
                continue
            if i + 1 < len(argv) and a in FLAGS.get("prefix", ()):
                sp = os.path.join(d, tag + ".sw" + a + "-")
                put_map(d, "prefix:" + os.path.abspath(argv[i + 1]), sp)
                sargv += [a, sp]
                i += 2
                continue
            if i + 1 < len(argv) and a in FLAGS.get("in", ()):
                t = twin(d, argv[i + 1])
                if t is None:
                    notes.append("%%s %%s: no run of this leg on the software backend wrote it" %% (a, argv[i + 1]))
                    t = argv[i + 1]
                sargv += [a, t]
                i += 2
                continue
            sargv.append(a)
            i += 1
        senv = dict(env)
        senv["CFT_REBOUND_ARTIFACT"] = ""
        senv[TREE] = tag + "/sw"            # its children: the software replay's side
        senv.pop(UNDER, None)
        s0 = time.time()
        src, sout, serr = run(sargv, senv, data, False)
        rec.update({"sw_rc": src, "sw_seconds": time.time() - s0, "sw_argv": sargv, "sw_notes": notes})
        keep(d, tag + ".sw.out", sout)
        keep(d, tag + ".sw.err", serr)
        cw = cwd_archives(s0)
        for n, b in cw.items():
            keep(d, tag + ".sw-cwd-" + n, b)
        rec["sw_cwd_archives"] = sorted(cw)
    with open(os.path.join(d, tag + ".json.tmp"), "w") as f:
        json.dump(rec, f)
    os.replace(os.path.join(d, tag + ".json.tmp"), os.path.join(d, tag + ".json"))
    sys.exit(rc if rc >= 0 else 128 - rc)


main()
'''


class Shadow:
    """The build directory again, its top-level files linked, with a witness
    in place of each program that opens the engine. argv0 is "self" (each
    real program's argv[0] its witness's path) but in control h, whose second
    shadow takes the fix out ("real")."""

    def __init__(self, build, work, argv0="self"):
        self.build = build
        self.dir = os.path.join(work, "build")
        os.makedirs(self.dir)
        for name in sorted(os.listdir(build)):
            src = os.path.join(build, name)
            if os.path.isfile(src) and os.path.splitext(name)[0] not in WITNESSED:
                os.symlink(src, os.path.join(self.dir, name))
        for prog in WITNESSED:
            real = os.path.join(build, prog + EXE)
            if not os.path.isfile(real):
                continue                          # not built here (the gates are `make archive`'s)
            path = os.path.join(self.dir, prog + EXE)
            cwd_arch = CWD_ARCHIVES.get(prog)
            with open(path, "w") as f:
                f.write(WRAPPER % {"python": sys.executable, "real": real, "prog": prog, "shadow": self.dir,
                                   "self": path, "argv0": argv0, "tree": CHILD_TREE, "under": UNDER_STANDIN,
                                   "flags": FLAGS.get(prog, {}), "cwd_arch": cwd_arch.pattern if cwd_arch else None,
                                   "replay": prog in REPLAYED})
            os.chmod(path, 0o755)
            st = os.stat(real)
            os.utime(path, (st.st_atime, st.st_mtime))   # a leg that prints a binary's build time prints the real one's
        self.legs = os.path.join(work, "witness")

    def start(self, leg, standin=None):
        """A leg's witness directory, empty; and, for a stand-in control
        only, the program (and words of its arguments) whose first process
        runs the software backend."""
        d = os.path.join(self.legs, leg)
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        sp = os.path.join(self.dir, ".standin")
        if standin:
            with open(sp + ".tmp", "w") as f:
                f.write(standin + "\n")
            os.replace(sp + ".tmp", sp)
        elif os.path.exists(sp):
            os.remove(sp)
        with open(os.path.join(self.dir, ".leg.tmp"), "w") as f:
            f.write(d + "\n")
        os.replace(os.path.join(self.dir, ".leg.tmp"), os.path.join(self.dir, ".leg"))
        return d


def read(path, binary=False):
    try:
        with open(path, "rb") as f:
            b = f.read()
    except OSError:
        return None
    return b if binary else b.decode("utf-8", "replace")


# ---------------------------------------------------------------- archives
#
# An archive the device's run wrote is held to the one the software backend's
# run of the same arguments wrote, field by field, in REBOUND's own format
# (third_party/rebound/src/binarydata.h and simulationarchive.h): a 64-byte
# header; then each snapshot's fields, each {uint64 size of the name, uint64
# size of the data, the name, the data}, to the one named "end"; then a blob
# footer of three int32. The first snapshot is whole and each later one a
# diff. Set aside, by name, what any two runs of one build differ in (entry
# 59, measured; tools/check_archive.py's docstring): walltime,
# walltime_last_steps and rand_seed, and in particles each body's pointer
# members, read from the pinned rebound.h. Nothing that names the device is
# set aside: on hip:N libcft refuses cft_get_image_id, as the software
# backend does, so cft_identity says image=none on both (src/ias15_cft.c,
# engine_identity(); READ), and a difference there is a difference.
#
# A set-aside field can be in one archive's snapshot and not the other's
# (round 6, R7, item 38; G2's urgent of 2026-12-07). REBOUND's append writes
# each field that differs from the archive's FIRST snapshot
# (simulationarchive.c:483-495), and walltime_last_steps moves only once the
# steps' wall time passes 0.1 s (simulation.c:595-600): on the RX it was in
# the device's snapshot 1 and not in software's, and the archives were 44
# bytes apart. So the set-aside fields are taken out of both sides BEFORE
# the two lists are paired - paired first, one present on one side only
# shifts every later field - and each blob footer's two sizes, of its own
# snapshot (offset_prev) and the next (offset_next; simulationarchive.c:
# 597-604), are held less the set-aside fields' bytes in those snapshots,
# not left out. A footer that differs even so is named after the snapshot's
# fields, which say why.
ARCHIVE_SET_ASIDE = ("walltime", "walltime_last_steps", "rand_seed")
CFT_WIDTH = {1: 8, 2: 16, 3: 32}      # cft_format, libcft's numbering, to an element's bytes


def archive_records(b):
    """[(snapshot, name, data, bytes)] in file order, bytes each record's
    length in the file; snapshot -1 is the header and a name in <> says the
    file broke off there."""
    out = [(-1, "header", b[:64], 64)]
    i, snap = 64, 0
    while i < len(b):
        if i + 16 > len(b):
            out.append((snap, "<a field's head cut short>", b[i:], len(b) - i))
            break
        size_name, size_data = struct.unpack_from("<QQ", b, i)
        if i + 16 + size_name + size_data > len(b):
            out.append((snap, "<a field cut short>", b[i:], len(b) - i))
            break
        name = b[i + 16:i + 16 + size_name].split(b"\0")[0].decode("ascii", "replace")
        out.append((snap, name, b[i + 16 + size_name:i + 16 + size_name + size_data], 16 + size_name + size_data))
        i += 16 + size_name + size_data
        if name == "end":
            out.append((snap, "blob footer", b[i:i + 12], len(b[i:i + 12])))
            i += 12
            snap += 1
    return out


def archive_fields(b):
    """[(snapshot, name, data)] in file order; snapshot -1 is the header and a
    name in <> says the file broke off there."""
    return [(s, n, d) for s, n, d, _ in archive_records(b)]


def set_aside(recs):
    """archive_records() with the set-aside fields taken out, and each blob
    footer's two sizes less the set-aside fields' bytes in the snapshots
    they measure: [(snapshot, name, data)]."""
    aside = {}
    for s, n, d, ln in recs:
        if n in ARCHIVE_SET_ASIDE:
            aside[s] = aside.get(s, 0) + ln
    out = []
    for s, n, d, ln in recs:
        if n in ARCHIVE_SET_ASIDE:
            continue
        if n == "blob footer" and len(d) == 12:
            index, prev, nxt = struct.unpack("<iii", d)
            # snapshot 0's offset_prev is 0, and the last one's offset_next
            prev -= aside.get(s, 0) if prev else 0
            nxt -= aside.get(s + 1, 0) if nxt else 0
            d = struct.pack("<iii", index, prev, nxt)
        out.append((s, n, d))
    return out


PARTICLE = []


def particle_layout():
    """(size, [(offset, bytes)] of the pointer members) of struct
    reb_particle, from the pinned rebound.h: doubles and pointers, 8 bytes
    each on x86-64, REB_PAD() empty on a 64-bit build. Refused (None) if the
    struct holds anything else."""
    if PARTICLE:
        return PARTICLE[0]
    text = (read(os.path.join(root, "third_party", "rebound", "src", "rebound.h")) or "").replace("\r\n", "\n")
    m = re.search(r"^struct reb_particle \{\n(.*?)^\};", text, re.M | re.S)
    lay = None
    if m:
        off, ptrs, ok = 0, [], True
        for line in m.group(1).splitlines():
            line = re.sub(r"//.*|/\*.*?\*/", "", line).strip()
            if not line or line.startswith("REB_PAD"):
                continue
            mm = re.match(r"^(const\s+)?([\w ]+?)\s*(\*?)\s*(\w+);$", line)
            if not mm:
                ok = False
                break
            if mm.group(3):
                ptrs.append((off, 8))
            elif mm.group(2) != "double":
                ok = False
                break
            off += 8
        lay = (off, ptrs) if ok and off else None
    PARTICLE.append(lay)
    return lay


def compare_archives(a, b):
    """None when two archives are the same but for what is set aside; else
    where they first differ, by snapshot and field name (and, in a wide field,
    by element), with both values. The set-aside fields are out of both
    lists before they are paired, and the blob footers' sizes are held less
    their bytes (set_aside()); a footer that differs is named only when no
    field does."""
    if a is None or b is None:
        return "%s archive is missing" % ("the device's" if a is None else "the software backend's")
    fa, fb = set_aside(archive_records(a)), set_aside(archive_records(b))
    width = 0
    for snap, name, data in fa:
        if name.endswith(".cft_format") and len(data) >= 4:
            width = CFT_WIDTH.get(struct.unpack_from("<i", data)[0], 0)
    lay = particle_layout()
    footer = None
    for k, ((sa, na, da), (sb, nb, db)) in enumerate(zip(fa, fb)):
        if (sa, na) != (sb, nb):
            return ("field %d, the set-aside ones left out: the device's archive has %s in snapshot %d, the software "
                    "backend's %s in snapshot %d" % (k, na, sa, nb, sb))
        if na == "particles" and lay and len(da) == len(db) and len(da) % lay[0] == 0:
            da, db = bytearray(da), bytearray(db)
            for p in range(0, len(da), lay[0]):
                for off, n in lay[1]:
                    da[p + off:p + off + n] = db[p + off:p + off + n] = b"\0" * n
            da, db = bytes(da), bytes(db)
        if da != db:
            if na == "blob footer" and len(da) == len(db):
                if footer is None:
                    footer = (sa, da, db)   # a snapshot's size: its fields, after it, say why
                continue
            if len(da) != len(db):
                return "snapshot %d, field %s: %d bytes on the device, %d in software" % (sa, na, len(da), len(db))
            j = next(i for i in range(len(da)) if da[i] != db[i])
            el = (" (element %d of %d bytes)" % (j // width, width)) if width and ".cft_" in na and len(da) % width == 0 \
                else ""
            return "snapshot %d, field %s, byte %d of %d%s: device %02x, software %02x" % (
                sa, na, j, len(da), el, da[j], db[j])
    if len(fa) != len(fb):
        return "the device's archive has %d fields, the software backend's %d, the set-aside ones left out" % (
            len(fa), len(fb))
    if footer:
        sa, da, db = footer
        j = next(i for i in range(len(da)) if da[i] != db[i])
        return ("snapshot %d, field blob footer, byte %d of %d, its sizes less the set-aside fields' bytes: device "
                "%02x, software %02x" % (sa, j, len(da), da[j], db[j]))
    return None


ART = ["hip:0"]          # the artifact under test, set in main()


def norm_stdout(text, unpublished, side):
    """The lines compared, with what may differ set aside. Each line keeps
    its number, so a difference is named where it is."""
    keep = []
    rt = re.compile(r"\b(%s)=(on|off) by=(%s)\b" % ("|".join(map(re.escape, unpublished)) or "(?!)",
                                                    "absent" if side == "dev" else "opt_in"))
    # the two self-tests' banners name what they ran on (src/ias15_cft.c,
    # door_selftest() and corrector_selftest()), as the header's backend= does
    banner = re.compile(r"^((?:door|corrector): fp\d+ on )(?:%s|the software backend)(,|$)" % re.escape(ART[0]))
    routed = 0
    for line in text.splitlines():
        if line.startswith("# program="):
            line = re.sub(r" backend=\S+", " backend=*", line)
        elif line.startswith("# steps_done="):
            line = TIMING.sub("", line)
        line = banner.sub(r"\1*\2", line)
        line, n = rt.subn(r"\1=\2 by=~", line)
        routed += n
        keep.append(line)
    return keep, routed


def norm_stderr(text):
    out = []
    for line in text.splitlines():
        if line.startswith(DEVICE_LINE):
            continue
        out.append(re.sub(r"^(done: .*?), [0-9.]+ s, ", r"\1, ", line))
    return out


def first_diff(a, b):
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            return i, x, y
    if len(a) != len(b):
        i = min(len(a), len(b))
        return i, a[i] if i < len(a) else "<end>", b[i] if i < len(b) else "<end>"
    return None


def name_column(x, y):
    """Where two lines first differ: the field, by the record's column layout
    on a sample line (system s sample k step, t dt_next dt_last E, six a body,
    then | t_hi t_lo), and its two values."""
    xs, ys = x.split(), y.split()
    j = next((k for k, (p, q) in enumerate(zip(xs, ys)) if p != q), min(len(xs), len(ys)))
    vals = (xs[j] if j < len(xs) else "<end>", ys[j] if j < len(ys) else "<end>")
    off = 2 if xs[:1] == ["system"] else 0
    if xs[off:off + 1] != ["sample"]:
        return "field %d" % (j + 1), vals
    k = j - off - 3
    if "|" in xs and j > xs.index("|"):
        return ("t_hi", "t_lo")[min(j - xs.index("|") - 1, 1)], vals
    if k < 0:
        return ("sample", "step")[min(j - off - 1, 1)] if j > off else "sample", vals
    if k < 4:
        return ("t", "dt_next", "dt_last", "E")[k], vals
    b, c = divmod(k - 4, 6)
    return "%s of body %d" % (("x", "y", "z", "vx", "vy", "vz")[c], b), vals


def physics(text):
    """The counters of one record, from its trailer."""
    m = re.search(r"^# steps_done=.*$", text, re.M)
    if not m:
        return None
    kv = dict(t.partition("=")[::2] for t in m.group(0)[2:].split())
    try:
        e = int(kv.get("E", "1"))
        return {"steps": int(kv["steps_done"]), "rejected": int(kv["steps_rejected"]),
                "attempts": int(kv["steps_done"]) + int(kv["steps_rejected"]),
                "mean_passes": float(kv["mean_pc_iterations"]), "max_passes": int(kv["max_pc_iterations"]),
                "capped": int(kv["iterations_max_exceeded"]), "flags": int(kv["flags_seen"], 16),
                "calls": int(kv["calls"]), "wall": float(kv.get("wall_seconds", "0")), "E": e}
    except (KeyError, ValueError):
        return None


def refused_early(r, d, dev_out, dev_err):
    """A process with no device line that opened no device: it exited non-zero,
    printed no record (no trailer), and the software backend, given the same
    arguments, refused it the same way - its rc, its stdout and its stderr.
    Such a process computed nothing, on any backend. A process that computed
    and printed no device line is still caught (no_line), and so is one that
    exits 0."""
    if r["rc"] == 0 or "sw_rc" not in r or r["sw_rc"] != r["rc"] or "# steps_done=" in dev_out:
        return False
    sw_out = read(os.path.join(d, r["tag"] + ".sw.out")) or ""
    sw_err = read(os.path.join(d, r["tag"] + ".sw.err")) or ""
    return dev_out == sw_out and norm_stderr(dev_err) == norm_stderr(sw_err) and bool(norm_stderr(dev_err))


def opened_none(prog, r, d, dev_out, dev_err):
    """A process with no device line that opened no device by its own
    arguments (NO_DEVICE_ARGV): exactly those arguments, rc 0, no record,
    and the software backend's run of them printing the same rc, stdout and
    stderr."""
    if tuple(r["argv"]) not in NO_DEVICE_ARGV.get(prog, ()) or r["rc"] != 0 or "# steps_done=" in dev_out:
        return False
    if r.get("sw_rc") != 0:
        return False
    sw_out = read(os.path.join(d, r["tag"] + ".sw.out")) or ""
    sw_err = read(os.path.join(d, r["tag"] + ".sw.err")) or ""
    return dev_out == sw_out and norm_stderr(dev_err) == norm_stderr(sw_err)


def archives_of(d, r):
    """[(label, device's bytes, software's bytes)]: every archive a process
    wrote that a flag names, each of a --save-each prefix by its step, and
    each under a fixed name in its working directory."""
    out = []
    tag = r["tag"]
    for o in r.get("outputs", []):
        if o[0] == "arch":
            # one the device's run did not write is kept as FLAG:missing, and
            # is held as missing (compare_archives()), never left out (round
            # 6, G1's item 10: before, only the leg's own reader failed it)
            flag = o[1][:-len(":missing")] if o[1].endswith(":missing") else o[1]
            out.append(("its %s archive" % flag, None if o[1].endswith(":missing")
                        else read(os.path.join(d, tag + ".dev" + flag), True),
                        read(os.path.join(d, tag + ".sw" + flag), True)))
        elif o[0] == "prefix":
            got = o[2]
            sw = sorted(re.match(r".*-(\d+)\.bin$", n).group(1) for n in os.listdir(d)
                        if n.startswith(tag + ".sw" + o[1] + "-") and re.match(r".*-(\d+)\.bin$", n))
            if sorted(got) != sw:
                out.append(("its %s archives" % o[1], b"device steps %s" % ",".join(got).encode(),
                            b"software steps %s" % ",".join(sw).encode()))
                continue
            for n in got:
                out.append(("its %s archive %s" % (o[1], n), read(os.path.join(d, "%s.dev%s.%s" % (tag, o[1], n)), True),
                            read(os.path.join(d, "%s.sw%s-%s.bin" % (tag, o[1], n)), True)))
    dev_cwd, sw_cwd = r.get("cwd_archives", []), r.get("sw_cwd_archives", [])
    for n in sorted(set(dev_cwd) | set(sw_cwd)):
        out.append(("its working directory's %s" % n, read(os.path.join(d, tag + ".dev-cwd-" + n), True)
                    if n in dev_cwd else None, read(os.path.join(d, tag + ".sw-cwd-" + n), True) if n in sw_cwd else None))
    return out


def children(d, tops, kids, probe_line, unpublished, res):
    """The children witnessed runs started through argv[0] (gate_real's
    sw_child()), each kept by a witness of its own with its place: ROOT/dev/N
    in the device's run of the witnessed process whose tag is ROOT, ROOT/sw/N
    in that process's software replay (N/M for a child's own children). Each
    child of a device run is accounted for: a device line, the probe's, where
    it opened the device, or none, only in a mode CHILD_OPENS_NONE lists (any
    other child with no device line FAILs by name); and either way held to
    the child at its place in the software replay - its
    arguments, rc, stdout, each file a flag names and each archive it wrote in
    its working directory, field by field. The replay's children must run on
    the software backend: no artifact and no device line. A device run's
    child on the software backend is a STAND-IN (res["software"]); a child
    of a process on the software backend (a stand-in, or a run whose
    environment named no artifact) is named with it, once the stand-in is
    found above it (its top-level process, or a child on its path); a child
    marked as under a stand-in with none above it FAILs. A child with no twin
    at its place, or of a run with no record, is unpaired. Device lines and
    archives count into res as a process's do."""
    c = {"dev": 0, "sw": 0, "opened": [], "none": [], "no_line": [], "standin": [], "under": [], "unfounded": [],
         "unpaired": [], "differ": [], "sw_device": [], "identical": 0, "said": {}}
    top = {r["tag"]: r for r in tops}
    at = {}
    for k in kids:
        parts = k["tree"].split("/")
        if len(parts) < 3 or parts[1] not in ("dev", "sw"):
            c["unpaired"].append("%s %s: a child with no place in a run (%s)"
                                 % (os.path.basename(k["real"]), " ".join(k["argv"]), k["tree"]))
            continue
        at[(parts[0], parts[1], "/".join(parts[2:]))] = k
    for (root, side, place), k in sorted(at.items(), key=lambda kv: kv[1].get("started", 0)):
        c[side] += 1
        what = "%s %s" % (os.path.basename(k["real"]), " ".join(k["argv"]))
        out = read(os.path.join(d, k["tag"] + ".dev.out")) or ""
        err = read(os.path.join(d, k["tag"] + ".dev.err")) or ""
        lines = [l for l in err.splitlines() if l.startswith(DEVICE_LINE)]
        if side == "sw":
            if k.get("artifact") or lines:
                c["sw_device"].append("%s (its place %s): %s" % (
                    what, place, "CFT_REBOUND_ARTIFACT=%s" % k["artifact"] if k.get("artifact")
                    else "a device line, %s" % lines[0]))
            if (root, "dev", place) not in at:
                c["unpaired"].append("%s: a child of a software replay (its place %s) with no child at that place in "
                                     "the device's run" % (what, place))
            continue
        parent = top.get(root)
        if parent is None:
            c["unpaired"].append("%s: a child (its place %s) of a run with no record of its own" % (what, place))
        if k.get("under_standin"):
            # marked by a stand-in's witness for its children: trusted only
            # where that stand-in is found, its top-level process or a child
            # on its path (a leg's environment never carries the mark: main())
            steps = place.split("/")
            above = [parent] + [at.get((root, "dev", "/".join(steps[:i]))) for i in range(1, len(steps))]
            if any(q is not None and q.get("standin") for q in above):
                c["under"].append(what)
                continue
            c["unfounded"].append("%s (its place %s): marked as run under a stand-in, and no process above it is one"
                                  % (what, place))
        elif parent is not None and not parent.get("artifact"):
            c["under"].append(what)
            continue
        if not k.get("artifact"):
            c["standin"].append(what)
            res["software"].append(what)
            continue
        bad = [l for l in lines if l != probe_line]
        if bad:
            res["bad_line"].append("%s: %s" % (what, bad[0]))
        res["lines"].update(lines)
        prog, mode = child_mode(k)
        if lines:
            c["opened"].append((what, place))
        elif mode in CHILD_OPENS_NONE.get(prog, ()):
            c["none"].append((what, place))
        else:
            c["no_line"].append("%s (its place %s): no device line, and %s %s is not a mode that opens none "
                                "(CHILD_OPENS_NONE)" % (what, place, prog, mode or "(no argument)"))
        first = next((l for l in out.splitlines() if l.strip()), "(nothing on stdout)")
        c["said"][first] = c["said"].get(first, 0) + 1
        tw = at.get((root, "sw", place))
        if tw is None:
            c["unpaired"].append("%s: a child of the device's run (its place %s) with no child at that place in the "
                                 "software replay" % (what, place))
            continue
        sw_out = read(os.path.join(d, tw["tag"] + ".dev.out")) or ""
        sw_err = read(os.path.join(d, tw["tag"] + ".dev.err")) or ""
        why = []
        if tw["argv"] != k["argv"]:
            why.append("its twin's arguments: %s" % short(" ".join(tw["argv"]), 120))
        if k["rc"] != tw["rc"]:
            why.append("rc %d on the device, %d in the software replay" % (k["rc"], tw["rc"]))
        a, _ = norm_stdout(out, unpublished, "dev")
        b, _ = norm_stdout(sw_out, unpublished, "sw")
        fd = first_diff(a, b)
        if fd:
            col, (vx, vy) = name_column(fd[1], fd[2])
            why.append("stdout line %d, %s: device %s, software %s" % (fd[0] + 1, col, short(vx, 80), short(vy, 80)))
        for label, how, x, y in child_files(d, k, tw):
            if how == "archive":
                res["archives"] += 1
                diff = compare_archives(x, y)
            elif x == y:
                diff = None
            elif how == "steps":
                diff = "%s on the device, %s in the software replay" % (x.decode(), y.decode())
            elif x is None or y is None:
                diff = "missing %s" % ("on the device" if x is None else "in the software replay")
            else:
                fx = first_diff(x.decode("utf-8", "replace").splitlines(), y.decode("utf-8", "replace").splitlines())
                diff = "line %s" % (fx[0] + 1 if fx else "?")
            if diff:
                why.append("%s: %s" % (label, diff))
        if why:
            c["differ"].append("%s (its place %s): %s" % (what, place, "; ".join(why)))
        else:
            c["identical"] += 1
        if norm_stderr(err) != norm_stderr(sw_err):
            fe = first_diff(norm_stderr(err), norm_stderr(sw_err))
            res["stderr"].append("%s: stderr line %d: device %r, software %r"
                                 % (what, fe[0] + 1, short(fe[1], 120), short(fe[2], 120)))
    return c


def child_files(d, k, tw):
    """[(label, how, device child's bytes, its twin's bytes)]: what two
    children wrote, each kept by its own witness under its own tag: each
    file a flag names ("bytes"), each archive a flag names and each of a
    --save-each prefix ("archive", field by field; "steps" where the two
    wrote different steps), each archive in its working directory."""
    out = []
    # a file its run did not write is kept as FLAG:missing, and read as None
    flags = sorted({(o[0], o[1].split(":missing")[0]) for r in (k, tw) for o in r.get("outputs", [])})
    for kind, flag in flags:
        if kind == "prefix":
            steps = [sorted(next((o[2] for o in r.get("outputs", []) if o[0] == "prefix" and o[1] == flag), []))
                     for r in (k, tw)]
            if steps[0] != steps[1]:
                out.append(("its %s archives" % flag, "steps", ("steps %s" % ",".join(steps[0])).encode(),
                            ("steps %s" % ",".join(steps[1])).encode()))
                continue
            for n in steps[0]:
                out.append(("its %s archive %s" % (flag, n), "archive",
                            read(os.path.join(d, "%s.dev%s.%s" % (k["tag"], flag, n)), True),
                            read(os.path.join(d, "%s.dev%s.%s" % (tw["tag"], flag, n)), True)))
            continue
        out.append(("its %s %s" % (flag, "archive" if kind == "arch" else "file"), "archive" if kind == "arch" else "bytes",
                    read(os.path.join(d, k["tag"] + ".dev" + flag), True),
                    read(os.path.join(d, tw["tag"] + ".dev" + flag), True)))
    for n in sorted(set(k.get("cwd_archives", [])) | set(tw.get("cwd_archives", []))):
        out.append(("its working directory's %s" % n, "archive",
                    read(os.path.join(d, k["tag"] + ".dev-cwd-" + n), True) if n in k.get("cwd_archives", []) else None,
                    read(os.path.join(d, tw["tag"] + ".dev-cwd-" + n), True)
                    if n in tw.get("cwd_archives", []) else None))
    return out


def analyse(d, probe_line, unpublished):
    """Every process a leg started, from what the witness kept."""
    invs = []
    for name in sorted(os.listdir(d)) if os.path.isdir(d) else []:
        if name.endswith(".json"):
            with open(os.path.join(d, name)) as f:
                rec = json.load(f)
            rec["tag"] = name[:-5]
            invs.append(rec)
    invs.sort(key=lambda r: r.get("started", 0))
    # the children witnessed runs started through argv[0] apart (children())
    kids = [r for r in invs if r.get("tree")]
    invs = [r for r in invs if not r.get("tree")]
    res = {"n": len(invs), "by_prog": {}, "device": 0, "software": [], "no_line": [], "bad_line": [],
           "lines": set(), "identical": 0, "routed": 0, "differ": [], "stderr": [], "phys": [], "dropin": [],
           "per_prog": {}, "unreplayed": 0, "refused": [], "drivers": [], "driver_own": [], "driver_short": [],
           "opened_none": [],
           "archives": 0, "gates": [], "device_refused": []}
    res["children"] = children(d, invs, kids, probe_line, unpublished, res)
    for r in invs:
        prog = os.path.basename(r["real"])
        res["by_prog"][prog] = res["by_prog"].get(prog, 0) + 1
        dev_out = read(os.path.join(d, r["tag"] + ".dev.out")) or ""
        dev_err = read(os.path.join(d, r["tag"] + ".dev.err")) or ""
        what = "%s %s" % (prog, " ".join(r["argv"]))
        if not r["artifact"]:
            res["software"].append(what)
            continue
        lines = [l for l in dev_err.splitlines() if l.startswith(DEVICE_LINE)]
        if prog in DRIVERS:
            # A driver's children inherit its stderr, so their device lines
            # are in what it printed: its own are what is left once its
            # children's, each read from its own record, are counted out.
            # Its children are the witnessed processes that started while it
            # ran (a leg runs one driver at a time).
            t0, t1 = r.get("started", 0), r.get("started", 0) + r.get("seconds", 0)
            kids = [q for q in invs if q is not r and t0 <= q.get("started", 0) <= t1]
            theirs = sum(len([l for l in (read(os.path.join(d, q["tag"] + ".dev.err")) or "").splitlines()
                              if l.startswith(DEVICE_LINE)]) for q in kids)
            said = "%s (rc %d; %d device line(s) in its stderr, its %d children's %d)" % (
                what, r["rc"], len(lines), len(kids), theirs)
            res["per_prog"].setdefault(prog, [0, 0, 0])
            res["per_prog"][prog][0] += 1
            res["per_prog"][prog][2] += r["rc"] != 0
            # More lines than its children printed: it opened a device itself
            # (or a child ran past its witness), and what a driver computes
            # has no software run to be held to. Fewer: a child's record
            # claims a line its driver never passed on. Either FAILs
            # (witness_verdict); the rule is exact (round 6, G1's item 10).
            res["drivers" if len(lines) == theirs else "driver_own" if len(lines) > theirs
                else "driver_short"].append(said)
            continue
        if not lines and opened_none(prog, r, d, dev_out, dev_err):
            # some arguments open no device (NO_DEVICE_ARGV)
            res["opened_none"].append(what)
            res["per_prog"].setdefault(prog, [0, 0, 0])
            res["per_prog"][prog][0] += 1
            continue
        res["device"] += 1
        res["lines"].update(lines)
        if not lines and refused_early(r, d, dev_out, dev_err):
            # refused by its own arguments before it opened any device (on
            # the 5060 Ti, check_corrector's --trace-pc beside --replay-iters,
            # rc 3): nothing computed, and the same refusal in software
            res["refused"].append("%s (rc %d): %s" % (what, r["rc"], short(norm_stderr(dev_err)[-1:][0]
                                                                       if norm_stderr(dev_err) else "", 160)))
        elif not lines:
            res["no_line"].append("%s (CFT_HIP_INFO=%s, rc %d)" % (what, r.get("hip_info"), r["rc"]))
        bad = [l for l in lines if l != probe_line]
        if bad:
            res["bad_line"].append("%s: %s" % (what, bad[0]))
        res["per_prog"].setdefault(prog, [0, 0, 0])
        res["per_prog"][prog][0] += 1
        res["per_prog"][prog][1] += bool(lines)
        if "sw_rc" not in r:                   # a watched program, not replayed (--reach)
            res["per_prog"][prog][2] += r["rc"] != 0
            res["unreplayed"] += 1
            continue
        sw_out = read(os.path.join(d, r["tag"] + ".sw.out")) or ""
        sw_err = read(os.path.join(d, r["tag"] + ".sw.err")) or ""
        forced = [g for g in unpublished if "CFT_REBOUND_ROUTE_%s=on" % g.upper() in r.get("door_env", [])]
        if forced and r["rc"] != 0 and r.get("sw_rc") == 0 and lines and "does not publish" in dev_err:
            # refused by the device, by name, for a route it does not publish
            # and the software backend does (the routes part's rule, 2.)
            res["device_refused"].append("%s (%s on, rc %d)" % (what, ", ".join(forced), r["rc"]))
            continue
        a, ra = norm_stdout(dev_out, unpublished, "dev")
        b, rb = norm_stdout(sw_out, unpublished, "sw")
        why = []
        if r["rc"] != r.get("sw_rc"):
            why.append("rc %d on the device, %s in software" % (r["rc"], r.get("sw_rc")))
        fd = first_diff(a, b)
        if fd:
            i, x, y = fd
            col, (vx, vy) = name_column(x, y)
            why.append("stdout line %d, %s: device %s, software %s" % (i + 1, col, short(vx, 80), short(vy, 80)))
        for o in r.get("outputs", []):
            if o[0] != "out" or o[1].endswith(":missing"):
                continue
            x = read(os.path.join(d, r["tag"] + ".dev" + o[1]), True)
            y = read(os.path.join(d, r["tag"] + ".sw" + o[1]), True)
            if x != y:
                fx = first_diff((x or b"").decode("utf-8", "replace").splitlines(),
                                (y or b"").decode("utf-8", "replace").splitlines())
                why.append("its %s file, line %s" % (o[1], fx[0] + 1 if fx else "?"))
        for label, x, y in archives_of(d, r):
            res["archives"] += 1
            diff = compare_archives(x, y)
            if diff:
                why.append("%s: %s" % (label, diff))
        for note in r.get("sw_notes", []):
            why.append("its software run could not read the software backend's own archive: %s" % note)
        if why:
            res["differ"].append("%s: %s" % (what, "; ".join(why)))
        else:
            res["identical"] += 1
            res["routed"] += ra
        if norm_stderr(dev_err) != norm_stderr(sw_err):
            fe = first_diff(norm_stderr(dev_err), norm_stderr(sw_err))
            res["stderr"].append("%s: stderr line %d: device %r, software %r"
                                 % (what, fe[0] + 1, short(fe[1], 120), short(fe[2], 120)))
        ph = physics(dev_out)
        if ph:
            res["phys"].append(ph)
        if prog.startswith("check_dropin"):
            # its own last line (--light's "every case passed", --wide's and
            # --wide256's "passed"), and the counts its cases print beside
            # their comparisons: bodies before and after, steps held
            last = re.findall(r"^(check_dropin(?: --wide(?:256)?)?: .*)$", dev_out, re.M)
            res["dropin"].append((len(re.findall(r"^\s*ok\b", dev_out, re.M)),
                                  len(re.findall(r"^\s*FAIL\b", dev_out, re.M)),
                                  last[-1] if last else "no last line",
                                  re.findall(r"\b\d+ particles? became \d+(?: and then \d+)?", dev_out),
                                  re.findall(r"\b(\d+) of (\d+) steps", dev_out)))
        if prog in ("gate_real", "version_probe"):
            res["gates"].append(gate_physics(prog, r["argv"], dev_out))
    return res


def gate_physics(prog, argv, out):
    """What a gate program's run computed, from what it printed: a
    gate_real phase's dump (its last t, and the wide state's digest), a
    self-contained gate_real's PASS lines and digests, a version probe's
    run (its steps and t)."""
    if prog == "version_probe":
        m = re.search(r"^run (.*)$", out, re.M)
        return "version_probe %s" % (m.group(1) if m else "(no run: %s)" % " ".join(argv))
    digests = re.findall(r"\b([0-9a-f]{16})\b", out)
    ts = re.findall(r"^t\s+(\S+)$", out, re.M)
    passes = len(re.findall(r"\bPASS\b", out))
    fmt = next((a[2:] for a in argv if a in ("--fp64", "--fp128", "--fp256")), "fp64")
    phase = next((a[2:] for a in argv if a in ("--straight", "--save", "--resume", "--save-each")), "self-contained")
    return "gate_real %s %s: %d PASS, %d wide digest(s)%s%s" % (
        fmt, phase, passes, len(digests), " (last %s)" % digests[-1] if digests else "",
        ", t reached %s" % ts[-1] if ts else "")


def physics_text(res):
    ph = res["phys"]
    parts = []
    if ph:
        att = sum(p["attempts"] for p in ph)
        passes = sum(p["mean_passes"] * p["attempts"] for p in ph)
        flags = 0
        for p in ph:
            flags |= p["flags"]
        parts.append("%d records, %d steps and %d rejected (systems' first), %.2f passes an attempt (at most %d), "
                     "%d capped, flags 0x%02x, %d library calls in %.1f s on the device's own clock"
                     % (len(ph), sum(p["steps"] for p in ph), sum(p["rejected"] for p in ph),
                        passes / att if att else 0.0, max(p["max_passes"] for p in ph), sum(p["capped"] for p in ph),
                        flags, sum(p["calls"] for p in ph), sum(p["wall"] for p in ph)))
    for ok, fail, last, became, steps in res["dropin"]:
        parts.append("check_dropin: %d ok, %d FAIL, its last line %r%s%s" % (
            ok, fail, last, "; bodies: %s" % ", ".join(became) if became else "",
            "; held at %s steps" % ", ".join("%s of %s" % s for s in steps) if steps else ""))
    gates = res.get("gates", [])
    if gates:
        shown = gates if len(gates) <= 4 else gates[:2] + ["... %d more ..." % (len(gates) - 3)] + gates[-1:]
        parts.append("%d gate process(es): %s" % (len(gates), "; ".join(shown)))
    said = (res.get("children") or {}).get("said")
    if said:
        # what each child of a device run said it did, its first line
        top = sorted(said.items(), key=lambda kv: (-kv[1], kv[0]))
        parts.append("%d child(ren) of the device's runs, their first lines: %s%s" % (
            sum(said.values()), "; ".join("%s (%d)" % (short(l, 100), n) for l, n in top[:4]),
            "; and %d more" % (len(top) - 4) if len(top) > 4 else ""))
    if res.get("archives"):
        parts.append("%d archive(s) held field by field" % res["archives"])
    return "; ".join(parts) or "no record"


def modes(kids):
    """Children by program and mode, its first flag: "gate_real --switch-child
    4, gate_real --hook-make 1"."""
    n = {}
    for what, place in kids:
        w = what.split()
        key = " ".join(w[:1] + [x for x in w[1:] if x.startswith("--")][:1])
        n[key] = n.get(key, 0) + 1
    return ", ".join("%s %d" % kv for kv in sorted(n.items()))


def witness_verdict(label, res, need_device=True):
    """The witness's half of a leg's verdict: (ok, text, detail)."""
    detail = []
    ok = True
    if need_device and res["device"] == 0:
        ok = False
        detail.append("no process of this leg ran on the device")
    if res["software"]:
        ok = False
        detail.append("%d STAND-IN process(es) ran the software backend, the leg's environment naming no artifact: %s"
                      % (len(res["software"]), short(res["software"][0], 240)))
    if res["no_line"]:
        ok = False
        detail.append("%d device process(es) printed no device line: %s" % (len(res["no_line"]),
                                                                          short(res["no_line"][0], 240)))
    if res["bad_line"]:
        ok = False
        detail.append("%d device line(s) not the probe's: %s" % (len(res["bad_line"]), short(res["bad_line"][0], 300)))
    if res.get("driver_own"):
        ok = False
        detail.append("%d driver(s) printed device lines beyond their children's, so opened a device themselves (or a "
                      "child ran past its witness), and a driver has no software run to be held to: %s"
                      % (len(res["driver_own"]), short(res["driver_own"][0], 240)))
    if res.get("driver_short"):
        ok = False
        detail.append("%d driver(s) printed fewer device lines than their children's records hold, so a child's "
                      "record claims a line its driver never passed on: %s"
                      % (len(res["driver_short"]), short(res["driver_short"][0], 240)))
    if res["differ"]:
        ok = False
        detail.append("%d of %d device record(s) NOT the software backend's: %s"
                      % (len(res["differ"]), res["device"], short(res["differ"][0], 600)))
        for extra in res["differ"][1:4]:
            detail.append("  and %s" % short(extra, 300))
    ch = res.get("children") or {}
    held = ch.get("dev", 0) - len(ch.get("standin", [])) - len(ch.get("under", []))
    if ch.get("unpaired"):
        ok = False
        detail.append("%d child(ren) run through argv[0] with no twin at their place, or no run of their own: %s"
                      % (len(ch["unpaired"]), short(ch["unpaired"][0], 300)))
    if ch.get("sw_device"):
        ok = False
        detail.append("%d child(ren) of a software replay NOT on the software backend: %s"
                      % (len(ch["sw_device"]), short(ch["sw_device"][0], 300)))
    if ch.get("differ"):
        ok = False
        detail.append("%d of %d child(ren) of the device's runs NOT their twins at their place in the software "
                      "replay: %s" % (len(ch["differ"]), held, short(ch["differ"][0], 600)))
        for extra in ch["differ"][1:4]:
            detail.append("  and %s" % short(extra, 300))
    if ch.get("no_line"):
        ok = False
        detail.append("%d child(ren) of the device's runs printed no device line, each of a mode not listed as one "
                      "that opens none: %s" % (len(ch["no_line"]), short(ch["no_line"][0], 300)))
    if ch.get("unfounded"):
        ok = False
        detail.append("%d child(ren) marked as run under a stand-in with no stand-in above them: %s"
                      % (len(ch["unfounded"]), short(ch["unfounded"][0], 300)))
    if ch.get("under"):
        detail.append("%d child(ren) of a process on the software backend, named with it: %s"
                      % (len(ch["under"]), short("; ".join(ch["under"]), 300)))
    progs = ", ".join("%s %d" % kv for kv in sorted(res["by_prog"].items()))
    refused = res.get("refused", [])
    text = ("%s: %d of %d process(es) on the device (%s), a device line each and every line the probe's%s; "
            "%d of %d record(s) identical to the software backend's from the same arguments%s"
            % (label, res["device"] - len(res["no_line"]) - len(refused), res["n"], progs or "none",
               ", and %d refused by their own arguments before opening it, as the software backend refuses them"
               % len(refused) if refused else "", res["identical"],
               res["device"] - res["unreplayed"] - len(res.get("device_refused", [])),
               ", %d route line(s) by=absent against opt_in" % res["routed"] if res["routed"] else ""))
    drivers, none, dref = res.get("drivers", []), res.get("opened_none", []), res.get("device_refused", [])
    if dref:
        text += ("; %d refused by the device by name, each forced onto a route it does not publish, which the "
                 "software backend's run of it took (%s)" % (len(dref), short(dref[0], 160)))
    if drivers:
        text += "; %d driver(s) that open no device by design and printed no device line of their own (%s)" % (
            len(drivers), "; ".join(sorted({x.split()[0] + " " + x[x.index("("):] for x in drivers})))
    if none:
        text += "; %d that opened none by their own arguments, as the software backend's run of them prints (%s)" % (
            len(none), ", ".join(sorted(set(none))))
    if ch.get("dev") or ch.get("sw"):
        text += ("; %d child(ren) run again through argv[0], each through a witness of its own: %d opened the device, "
                 "a device line each (%s), %d opened none, each in a mode listed as one (%s), and %d of %d "
                 "identical to their twins at the same "
                 "place in the software replay, whose %d child(ren) ran on the software backend%s"
                 % (ch["dev"], len(ch["opened"]), modes(ch["opened"]) or "none", len(ch["none"]),
                    modes(ch["none"]) or "none", ch["identical"], held, ch["sw"],
                    "; %d STAND-IN" % len(ch["standin"]) if ch["standin"] else ""))
    for x in refused[:2]:
        detail.append("refused before the device: %s" % short(x, 300))
    for s in res["stderr"][:2]:
        detail.append("note: stderr differs, %s" % short(s, 300))
    return ok, text, detail


STRACE = shutil.which("strace") if os.name != "nt" else None


def run_witnessed(shadow, leg, cmd, env, log, errlog=None, standin=None):
    """A leg's command, its stdout to log and its stderr with it unless
    errlog names a file of its own. Where strace is installed the command
    runs under it, every execve of every process recorded (seccomp-bpf, so
    nothing else stops), so that a process that ran a witnessed program
    without its witness cannot pass unseen (bypassed(), below).

    With standin (a control only), the first process of that program runs
    the software backend (Shadow.start()), and once its record is kept the
    rest of the leg is stopped: the verdict is the witness's, and the GPU
    time the leg's other processes would take buys nothing more."""
    d = shadow.start(leg, standin)
    t0 = time.time()
    if STRACE and not standin:
        cmd = [STRACE, "-f", "-qq", "--seccomp-bpf", "-e", "trace=execve", "-e", "signal=none",
               "-o", os.path.join(d, "execve.strace")] + cmd
    with open(log, "w") as f, open(errlog or os.devnull, "w") as g:
        p = subprocess.Popen(cmd, stdout=f, stderr=g if errlog else subprocess.STDOUT, stdin=subprocess.DEVNULL,
                             env=env, cwd=root, start_new_session=bool(standin))
        while standin:
            try:
                rc = p.wait(timeout=2)
                break
            except subprocess.TimeoutExpired:
                pass
            if os.path.exists(os.path.join(d, "standin.claimed")) and any(
                    json.load(open(os.path.join(d, n))).get("standin") for n in os.listdir(d) if n.endswith(".json")):
                os.killpg(p.pid, signal.SIGTERM)
                try:
                    p.wait(timeout=60)
                except subprocess.TimeoutExpired:
                    os.killpg(p.pid, signal.SIGKILL)
                    p.wait()
                with open(log, "a") as h:
                    h.write("\ncheck_gpu: the stand-in's record is kept; the rest of this leg was stopped\n")
                break
        rc = p.wait()
    if standin:
        os.remove(os.path.join(shadow.dir, ".standin"))
    return rc, time.time() - t0, d


def bypassed(d, shadow):
    """From the strace of a leg: for each witnessed program, how often its
    witness ran and how often the real program ran, against what the
    witness's own records account for (one run, and one more where it
    replayed). None where nothing was traced."""
    path = os.path.join(d, "execve.strace")
    if not os.path.isfile(path):
        return None
    wrapper, real = {}, {}
    done, pending = [], {}
    with open(path, errors="replace") as f:
        for line in f:
            line = line.rstrip("\n")
            # one process's execve is cut in two when another's interleaves:
            # `PID execve("path", ... <unfinished ...>`, then `PID <... execve
            # resumed>...) = 0` later
            m = re.match(r'^(\d+)\s+execve\("([^"]+)", (.*)$', line)
            if m:
                if m.group(3).endswith("<unfinished ...>"):
                    pending[m.group(1)] = m.group(2)
                elif re.search(r"\)\s*=\s*0$", line):
                    done.append(m.group(2))
                continue
            m = re.match(r"^(\d+)\s+<\.\.\. execve resumed>.*\)\s*=\s*0$", line)
            if m and m.group(1) in pending:
                done.append(pending.pop(m.group(1)))
        for exe in done:
            prog = os.path.basename(exe)
            if prog.endswith(EXE) and EXE:
                prog = prog[:-len(EXE)]
            if prog not in WITNESSED:
                continue
            if os.path.dirname(exe) == shadow.dir:
                wrapper[prog] = wrapper.get(prog, 0) + 1
            else:
                real[prog] = real.get(prog, 0) + 1
    want_w, want_r = {}, {}
    for name in os.listdir(d):
        if name.endswith(".json"):
            with open(os.path.join(d, name)) as f:
                r = json.load(f)
            prog = os.path.basename(r["real"])
            want_w[prog] = want_w.get(prog, 0) + 1
            want_r[prog] = want_r.get(prog, 0) + 1 + ("sw_rc" in r)
    bad = ["%s: %d run(s) of its witness and %d of the program, where the witness accounts for %d and %d"
           % (p, wrapper.get(p, 0), real.get(p, 0), want_w.get(p, 0), want_r.get(p, 0))
           for p in sorted(set(wrapper) | set(real) | set(want_w))
           if wrapper.get(p, 0) != want_w.get(p, 0) or real.get(p, 0) != want_r.get(p, 0)]
    return {"wrapper": sum(wrapper.values()), "real": sum(real.values()), "bad": bad}


def controls(shadow, work, art, probe_line, unpublished, env_dev, legs=None):
    """The witness's own controls: each must FAIL what it plants."""
    print("1. the witness's controls: each plant must be caught by name")
    kepler = os.path.join(root, "data", "problems", "kepler.txt")
    att = os.path.join(work, "control.att")
    cmd = [os.path.join(shadow.dir, "ias15_cft" + EXE), "--format", "fp64", "--problem", kepler, "--dt", "0.01",
           "--epsilon", "1e-9", "--steps", "6", "--sample", "3", "--quiet", "--attempts-out", att]
    rc, secs, d = run_witnessed(shadow, "control-clean", cmd, env_dev, os.path.join(work, "control-clean.log"))
    res = analyse(d, probe_line, unpublished)
    ok, text, detail = witness_verdict("the clean run", res)
    verdict(ok and rc == 0 and res["identical"] == 1, text + " (rc %d)" % rc, detail)
    if not res["identical"]:
        return
    # (a) one hex digit of the device's record, planted after the run
    pd = os.path.join(shadow.legs, "control-planted")
    shutil.copytree(d, pd)
    tag = next(n[:-5] for n in os.listdir(pd) if n.endswith(".json"))
    out = read(os.path.join(pd, tag + ".dev.out")).splitlines()
    i = max(k for k, l in enumerate(out) if l.startswith("sample "))
    toks = out[i].split()
    j = 3 + 4 + 6                                  # sample k step, t dt_next dt_last E, body 0's six, then body 1's x
    mant = toks[j].split("p")[0]
    toks[j] = mant[:-1] + "%x" % (int(mant[-1], 16) ^ 1) + toks[j][len(mant):]
    out[i] = " ".join(toks)
    with open(os.path.join(pd, tag + ".dev.out"), "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    pres = analyse(pd, probe_line, unpublished)
    hit = pres["differ"] and ("stdout line %d, x of body 1: device %s" % (i + 1, toks[j])) in pres["differ"][0]
    verdict(hit and not witness_verdict("", pres)[0],
            "control a: one hex digit of body 1's x on the record's line %d, planted in the device's output: %s"
            % (i + 1, "caught: " + pres["differ"][0].split(": ", 1)[1] if pres["differ"] else "NOT CAUGHT"))
    # (a2) a counter of the trailer, which shares its line with the timings
    # the comparison sets aside: calls= one more
    out = read(os.path.join(d, tag + ".dev.out")).splitlines()
    k = next(n for n, l in enumerate(out) if l.startswith("# steps_done="))
    out[k] = re.sub(r" calls=(\d+)", lambda m: " calls=%d" % (int(m.group(1)) + 1), out[k], count=1)
    with open(os.path.join(pd, tag + ".dev.out"), "w", newline="\n") as f:
        f.write("\n".join(out) + "\n")
    pres = analyse(pd, probe_line, unpublished)
    hit = pres["differ"] and ("stdout line %d" % (k + 1)) in pres["differ"][0]
    verdict(hit, "control a2: the trailer's calls= one more on line %d, the line whose timings are set aside: %s"
            % (k + 1, "caught" if hit else "NOT CAUGHT"))
    # (a3) on that line, a key that is not one of today's timings, t_new=1,
    # which `t_[a-z_]+` set aside with them (V1). Beside it, the clean run's
    # own timings: each one named in TIMING_KEYS, and each one set aside
    clean = read(os.path.join(d, tag + ".dev.out")).splitlines()
    sw_line = next(l for l in read(os.path.join(d, tag + ".sw.out")).splitlines() if l.startswith("# steps_done="))
    td = dict(m.group(0)[1:].split("=", 1) for m in TIMING.finditer(clean[k]))
    ts = dict(m.group(0)[1:].split("=", 1) for m in TIMING.finditer(sw_line))
    moved = [x for x in td if td[x] != ts.get(x)]
    absent = [x for x in TIMING_KEYS if x not in td and x != "system_steps_per_s"]   # that one an ensemble's alone
    with open(os.path.join(pd, tag + ".dev.out"), "w", newline="\n") as f:
        f.write("\n".join(clean[:k] + [clean[k] + " t_new=1"] + clean[k + 1:]) + "\n")
    pres = analyse(pd, probe_line, unpublished)
    hit = bool(pres["differ"]) and ("stdout line %d, " % (k + 1)) in pres["differ"][0] \
        and "device t_new=1, software <end>" in pres["differ"][0]
    verdict(hit and not absent and sorted(td) == sorted(ts),
            "control a3: t_new=1, a t_ key that is not one of today's timings, added to the device's trailer on line "
            "%d: %s; the clean run's %d timing value(s) on that line, each named and set aside (%s), %d of them "
            "different between the device and the software backend (%s)%s"
            % (k + 1, "caught: " + pres["differ"][0].split(": ", 1)[1] if hit else "NOT CAUGHT", len(td),
               ", ".join(td), len(moved), ", ".join(moved) or "none",
               "; named and NOT printed today: %s" % ", ".join(absent) if absent else ""))
    # (b) one byte of the device's attempts record
    with open(os.path.join(pd, tag + ".dev.out"), "w", newline="\n") as f:
        f.write(read(os.path.join(d, tag + ".dev.out")))
    a = read(os.path.join(pd, tag + ".dev--attempts-out")).splitlines()
    k = max(n for n, l in enumerate(a) if not l.startswith("#") and l.endswith(" a"))
    a[k] = a[k][:-1] + "r"
    with open(os.path.join(pd, tag + ".dev--attempts-out"), "w", newline="\n") as f:
        f.write("\n".join(a) + "\n")
    pres = analyse(pd, probe_line, unpublished)
    hit = pres["differ"] and ("its --attempts-out file, line %d" % (k + 1)) in pres["differ"][0]
    verdict(hit, "control b: an attempt's outcome turned from a to r on line %d of the device's attempts record: %s"
            % (k + 1, "caught" if hit else "NOT CAUGHT"))
    # (c) a device line one character off
    with open(os.path.join(pd, tag + ".dev--attempts-out"), "w", newline="\n") as f:
        f.write("\n".join(read(os.path.join(d, tag + ".dev--attempts-out")).splitlines()) + "\n")
    err = read(os.path.join(pd, tag + ".dev.err"))
    bad = err.replace(probe_line, probe_line[:-1] + chr(ord(probe_line[-1]) ^ 1), 1)
    with open(os.path.join(pd, tag + ".dev.err"), "w", newline="\n") as f:
        f.write(bad)
    pres = analyse(pd, probe_line, unpublished)
    verdict(len(pres["bad_line"]) == 1 and not witness_verdict("", pres)[0],
            "control c: the device line's last character changed: %s"
            % ("caught as not the probe's" if pres["bad_line"] else "NOT CAUGHT"))
    # (d) a stand-in: the same run with no artifact in its environment
    env_sw = dict(env_dev)
    env_sw["CFT_REBOUND_ARTIFACT"] = ""
    rc, secs, d2 = run_witnessed(shadow, "control-standin", cmd, env_sw, os.path.join(work, "control-standin.log"))
    sres = analyse(d2, probe_line, unpublished)
    sok = witness_verdict("", sres)[0]
    verdict(rc == 0 and len(sres["software"]) == 1 and not sok,
            "control d: the run with CFT_REBOUND_ARTIFACT empty, a leg that quietly ran the software backend: rc %d, "
            "%s" % (rc, "caught as a stand-in" if sres["software"] and not sok else "NOT CAUGHT"))
    # (e) a device run with no device line: CFT_HIP_INFO unset
    env_ni = {k: v for k, v in env_dev.items() if k != "CFT_HIP_INFO"}
    rc, secs, d3 = run_witnessed(shadow, "control-noinfo", cmd, env_ni, os.path.join(work, "control-noinfo.log"))
    nres = analyse(d3, probe_line, unpublished)
    verdict(rc == 0 and len(nres["no_line"]) == 1 and not witness_verdict("", nres)[0],
            "control e: the run without CFT_HIP_INFO, on the device with no evidence of it: rc %d, %s"
            % (rc, "caught for its missing device line" if nres["no_line"] else "NOT CAUGHT"))
    # (f) a whole leg as a stand-in: check_records in its quick form with no
    # artifact passes by itself, and the leg verdict below must FAIL it
    if legs and ("check-quick", "check_records") in legs:
        cmd = expand(legs[("check-quick", "check_records")], shadow.dir)
        log = os.path.join(work, "control-standin-leg.log")
        rc, secs, d4 = run_witnessed(shadow, "control-standin-leg", cmd, env_sw, log)
        passed, oks, fails, result = leg_result(read(log) or "")
        fres = analyse(d4, probe_line, unpublished)
        wok = witness_verdict("", fres)[0]
        verdict(rc == 0 and passed and not wok and fres["n"] > 0 and len(fres["software"]) == fres["n"],
                "control f: check_records' quick form with no artifact, a whole leg run on the software backend: by "
                "itself rc %d, %s; held here, %d of its %d process(es) caught as stand-ins, so the leg FAILs"
                % (rc, result, len(fres["software"]), fres["n"]))
    # (g) a process that runs the real program past its witness, which only
    # the strace of execve can see
    if STRACE:
        real = os.path.join(shadow.build, "ias15_cft" + EXE)
        script = ("import subprocess, sys; a = sys.argv[1:]; "
                  "subprocess.run([%r] + a, capture_output=True); subprocess.run([%r] + a, capture_output=True)"
                  % (os.path.join(shadow.dir, "ias15_cft" + EXE), real))
        rc, secs, d5 = run_witnessed(shadow, "control-bypass", [sys.executable, "-c", script, "--probe"], env_dev,
                                     os.path.join(work, "control-bypass.log"))
        bp = bypassed(d5, shadow)
        verdict(rc == 0 and bp is not None and len(bp["bad"]) == 1,
                "control g: a process that runs %s itself, past its witness, beside one that goes through it: %s"
                % (os.path.basename(real), ("caught by the strace of execve: " + bp["bad"][0]) if bp and bp["bad"]
                   else "NOT CAUGHT"))
    else:
        print("  note: control g NOT RUN: no strace on this host, so a run past the witness is not traced here")
    control_h(work, probe_line, env_dev)


# (h) A program that runs itself again in a child through argv[0], as
# tests/gate_real.c does since R7's sequences 16 to 20 (gate_self). It
# fakes no arithmetic: it prints the probe's device line where its
# environment names the device and asks for it (CFT_HIP_INFO), and nothing
# else, so that only the witness's own handling of children is under test.
CONTROL_H_C = r'''/* check_gpu's control h (tools/check_gpu.py writes this file): a program
 * that runs itself again in two children through argv[0], each child's
 * output to a file of its own, as tests/gate_real.c's sw_child() does. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void device_line(void){
    const char *a = getenv("CFT_REBOUND_ARTIFACT"), *l = getenv("CHECK_GPU_CONTROL_LINE");
    if (a && !strncmp(a, "hip:", 4) && getenv("CFT_HIP_INFO") && l) fprintf(stderr, "%s\n", l);
}
int main(int argc, char **argv){
    device_line();
    if (argc > 3 && !strcmp(argv[1], "--child")){
        printf("child %s of 2\n", argv[2]);
        return 0;
    }
    if (argc < 2) return 2;
    for (int k = 0; k < 2; k++){
        char cmd[4096];
        snprintf(cmd, sizeof cmd, "\"%s\" --child %d \"%s\" > \"%s/child_%d.txt\" 2>&1", argv[0], k, argv[1],
                 argv[1], k);
        fflush(stdout);
        const int rc = system(cmd);
        printf("parent: child %d exit %d\n", k, rc);
    }
    return 0;
}
'''


def control_h(work, probe_line, env_dev):
    """Control h: CONTROL_H_C's program, a parent and two children it runs
    through argv[0], through the witness three times. (1) As the witness
    runs every program: each child must come back through a witness of its
    own, print the probe's device line, and be held to its twin at the same
    place in the software replay, whose children print none. (2) With the
    fix taken out, the real program's argv[0] its own path: its children run
    past the witness, and must be caught - by the strace of execve where it
    runs, and everywhere by their records, none of the two the program says
    it ran. (3) With the first child a STAND-IN, on the software backend
    while its parent ran on the device: caught by name."""
    base = os.path.join(work, "control_h")
    shutil.rmtree(base, ignore_errors=True)
    bdir = os.path.join(base, "build")
    os.makedirs(bdir)
    src = os.path.join(base, "reexec_probe.c")
    with open(src, "w") as f:
        f.write(CONTROL_H_C)
    cc = shutil.which("cc") or shutil.which("gcc")
    p = subprocess.run([cc, "-O1", "-o", os.path.join(bdir, "reexec_probe" + EXE), src], stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True) if cc else None
    if p is None or p.returncode:
        verdict(False, "control h NOT RUN: its program could not be built here (%s)"
                % ("no cc" if p is None else short(p.stdout, 200)))
        return
    env = dict(env_dev, CHECK_GPU_CONTROL_LINE=probe_line)
    got = {}
    for name, argv0, standin in (("self", "self", None), ("real", "real", None),
                                 ("standin", "self", "reexec_probe --child")):
        w = os.path.join(base, name)
        os.makedirs(os.path.join(w, "out"))
        sh = Shadow(bdir, w, argv0)
        log = os.path.join(w, "control_h.log")
        rc, secs, d = run_witnessed(sh, "control_h", [os.path.join(sh.dir, "reexec_probe" + EXE),
                                                      os.path.join(w, "out")], env, log, standin=standin)
        said = len(re.findall(r"^parent: child \d+ exit 0$", read(log) or "", re.M))
        res = analyse(d, probe_line, [])
        got[name] = (rc, res, bypassed(d, sh), said, witness_verdict("", res))
    # (1) the fix
    rc, res, bp, said, (wok, wtext, wdetail) = got["self"]
    c = res["children"]
    held = (rc == 0 and wok and said == 2 and c["dev"] == 2 and c["sw"] == 2 and len(c["opened"]) == 2
            and c["identical"] == 2 and not c["differ"] and not c["unpaired"] and not c["sw_device"]
            and res["device"] == 1 and res["identical"] == 1 and (bp is None or not bp["bad"]))
    # (2) the fix taken out
    rc2, res2, bp2, said2, _ = got["real"]
    c2 = res2["children"]
    caught = rc2 == 0 and said2 == 2 and c2["dev"] == 0 and c2["sw"] == 0 and (bp2 is None or bool(bp2["bad"]))
    # (3) a child on the software backend
    rc3, res3, bp3, said3, (wok3, wtext3, wdetail3) = got["standin"]
    c3 = res3["children"]
    stood = (not wok3 and len(res3["software"]) == 1 and res3["software"][0].startswith("reexec_probe --child")
             and c3["standin"] == res3["software"])
    verdict(held and caught and stood,
            "control h: a program that runs itself again in 2 children through argv[0], as gate_real does. With "
            "argv[0] the witness's path, %d of the %d children it ran held, each with the probe's line, to its twin "
            "at its place in the software replay (%d child(ren), no device line)%s; with the fix taken out, %d of %d "
            "child(ren) with a record of its own, so caught as run past the witness%s; with its first child a "
            "STAND-IN on the software backend, %s"
            % (c["identical"] if len(c["opened"]) == 2 else 0, said, c["sw"], "" if bp is None else
               ", strace %d run(s) of the witness and %d of the program, as the witness accounts"
               % (bp["wrapper"], bp["real"]),
               c2["dev"], said2, "" if bp2 is None else
               (", and by the strace of execve: " + bp2["bad"][0]) if bp2["bad"] else ", but NOT by strace",
               ("caught by name: " + short(next((x for x in wdetail3 if "STAND-IN" in x), ""), 200)) if stood
               else "NOT CAUGHT (%s)" % short("; ".join(wdetail3[:2]) or wtext3, 300)),
            ([] if held else ["with the fix: " + wtext] + wdetail[:3]))


# ---------------------------------------------------------------- 2. the routes

def kvs(line):
    return dict(t.partition("=")[::2] for t in line.split())


def route_lines(text):
    out = {}
    for m in re.finditer(r"^# route (\w+)=(on|off) by=(\w+) calls=(\d+) fallbacks=(\d+)$", text, re.M):
        out[m.group(1)] = (m.group(2), m.group(3), int(m.group(4)), int(m.group(5)))
    return out


def run_env(cmd, env):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env, cwd=root,
                       stdin=subprocess.DEVNULL)
    return p.returncode, p.stdout, p.stderr


def routes(real, art, probe_line, unpublished, published, envs, formats):
    env_dev, env_sw = envs
    print("2. the routes on %s, at every format (V0, entry 54)" % art)
    # The door's own names and variables, from the program's self-test lines.
    rc, out, err = run_env([real, "--door-selftest", "--format", "fp64"], env_sw)
    door = {m.group(1): (m.group(2), m.group(3)) for m in
            re.finditer(r"^door route (\w+)=\w+ by=\w+ env=(\S+) bit=(\S+)$", out, re.M)}
    if not door:
        verdict(False, "--door-selftest named no route (rc %d): %s" % (rc, short(err)))
        return
    probs = {"fp64": ("kepler.txt", "0.01", "8"), "fp128": ("kepler.txt", "0.01", "6"), "fp256": ("kepler.txt", "0.01", "4")}
    for fmt in formats:
        prob, dt, steps = probs[fmt]
        base = [real, "--format", fmt, "--problem", os.path.join(root, "data", "problems", prob), "--dt", dt,
                "--epsilon", "1e-9", "--steps", steps, "--sample", "2", "--quiet"]
        rc0, sw, e0 = run_env(base, env_sw)
        if rc0:
            verdict(False, "%s: the software backend's unforced run failed (rc %d): %s" % (fmt, rc0, short(e0)))
            continue
        swr = route_lines(sw)
        for name in sorted(door):
            var = door[name][0]
            if name in unpublished:
                rc, out, err = run_env(base, dict(env_dev, **{var: "on"}))
                lines = [l for l in err.splitlines() if l.startswith(DEVICE_LINE)]
                want = "%s=on asks for the %s route, and %s does not publish %s" % (var, name, art, door[name][1])
                rcs, outs, errs = run_env(base, dict(env_sw, **{var: "on"}))
                verdict(rc != 0 and want in err and lines == [probe_line] and rcs == 0,
                        "%s: %s=on on %s is REFUSED by name (rc %d): \"%s ...\"; the software backend runs the same "
                        "command (rc %d), so the refusal is the device's" % (fmt, var, art, rc, want, rcs),
                        [] if want in err else ["its stderr: %s" % short(err, 300)])
                continue
            rc, out, err = run_env(base, dict(env_dev, **{var: "on"}))
            lines = [l for l in err.splitlines() if l.startswith(DEVICE_LINE)]
            a, _ = norm_stdout(out, unpublished, "dev")
            b, _ = norm_stdout(sw, unpublished, "sw")
            dr, srr = route_lines(out).get(name), swr.get(name)
            # the route's own line is held below; staged_bytes is the door's
            # tally of what a route presents, which a route moves (entry 45)
            a = [re.sub(r" staged_bytes=\d+", "", l) for l in a if not l.startswith("# route %s=" % name)]
            b = [re.sub(r" staged_bytes=\d+", "", l) for l in b if not l.startswith("# route %s=" % name)]
            fd = first_diff(a, b)
            moved = dr and srr and dr[0] == "on" and dr[1] == "forced" and dr[3] == 0 and dr[2] > 0 \
                and srr[0] == "off" and srr[2] == 0 and dr[2] == srr[3]
            ph = physics(out) or {}
            verdict(rc == 0 and not fd and moved and lines == [probe_line],
                    "%s: %s=on on %s runs in the software backend's bits: %d lines identical to the unforced software "
                    "run but the route's own; the route on by=forced carried %s operation(s) the software run carried "
                    "as %s fallback(s), no fallback; %s steps, %s rejected, %s passes a step"
                    % (fmt, var, art, len(a), dr[2] if dr else "?", srr[3] if srr else "?", ph.get("steps"),
                       ph.get("rejected"), ph.get("mean_passes")),
                    ([] if not fd else ["line %d: device %r, software %r" % (fd[0] + 1, short(fd[1], 160),
                                                                             short(fd[2], 160))])
                    + ([] if rc == 0 else ["rc %d: %s" % (rc, short(err))]))
        # the door's self-test, against the software backend with the same routes hidden
        hide = ",".join(sorted(unpublished))
        rc, out, err = run_env([real, "--door-selftest", "--format", fmt], env_dev)
        rcs, outs, errs = run_env([real, "--door-selftest", "--format", fmt],
                                  dict(env_sw, CFT_REBOUND_HIDE_FEATURES=hide) if hide else env_sw)
        summ = re.compile(r"^door: (\d+) identical, (\d+) differ, (\d+) not compared, (\d+) accounting errors; "
                          r"controls (\d+) of (\d+)$", re.M)
        m, ms = summ.search(out), summ.search(outs)
        lines = [l for l in err.splitlines() if l.startswith(DEVICE_LINE)]
        # every line but the first, which names the backend, and the summary,
        # compared above; a route the device lacks reads absent, and hidden
        # on the software backend
        a = [re.sub(r"\babsent\b", "~", l) for l in out.splitlines() if not l.startswith("door: ")]
        b = [re.sub(r"\bhidden\b", "~", l) for l in outs.splitlines() if not l.startswith("door: ")]
        fd = first_diff(a, b)
        verdict(rc == 0 and m and ms and m.groups() == ms.groups() and m.group(2) == "0" and m.group(4) == "0"
                and m.group(5) == m.group(6) and not fd and lines == [probe_line],
                "%s: --door-selftest on %s: \"%s\", the software backend's with %s hidden: \"%s\"; %d case lines the "
                "same, absent for hidden" % (fmt, art, m.group(0)[6:] if m else "no summary (rc %d)" % rc,
                                             hide or "nothing", ms.group(0)[6:] if ms else "no summary", len(a)),
                [] if not fd else ["line %d: device %r, software %r" % (fd[0] + 1, short(fd[1], 160), short(fd[2], 160))])


# ---------------------------------------------------------------- 3. the seam

class Cols:
    """The record's own `# columns:` line, read here, apart from
    compare_run.py: system s sample k step, then the head columns, then six
    a body, then the exact-time pair after a `|`."""

    def __init__(self, line, n):
        words = line.split(":", 1)[1].split()
        step = words.index("step")
        self.head = words[step + 1:words.index("then")]
        self.body = words[words.index("body") + 1:words.index(";")]
        self.pair = words[words.index("pair") + 1:]
        # in a sample line the word sample is followed by its index, which
        # the columns line does not name: one token more than its words
        self.lead, self.n = step + 2, n

    def token(self, col, body=None):
        if body is None and col in self.head:
            return self.lead + self.head.index(col)
        if body is None and col in self.pair:
            return self.lead + len(self.head) + self.n * len(self.body) + 1 + self.pair.index(col)
        return self.lead + len(self.head) + body * len(self.body) + self.body.index(col)


def seam(shadow, work, art, probe_line, unpublished, env_dev, env_sw, real):
    print("3. the GPU seam: tools/compare_run.py holds a %s record of the ring against this tree's CPU reruns" % art)
    waves = os.path.join(work, "ring2w_z.txt")
    rc, out, err = run_env([sys.executable, "-B", os.path.join(here, "make_ring.py"), waves, "--seed", "1",
                            "--particles", "114"], env_sw)
    if rc:
        verdict(False, "make_ring.py failed (rc %d): %s" % (rc, short(err or out)))
        return
    # REBOUND's own order, seven plants a wave; then the FMA form, P2's
    # kernel's (ROUND5.md, P2), four a wave: each class in each wave
    for arith in ("rebound", "fma"):
        seam_form(shadow, work, art, probe_line, unpublished, env_dev, env_sw, real, waves, arith)


def seam_form(shadow, work, art, probe_line, unpublished, env_dev, env_sw, real, waves, arith):
    zl = [l for l in open(waves) if l.split()[:1] == ["zonal"]]
    run_args = ["--format", "fp64", "--problem", waves, "--dt", "1e5", "--epsilon", "1e-9", "--max-iter", "60",
                "--steps", "8", "--sample", "4", "--arith", arith, "--quiet"]
    recpath = os.path.join(work, "ring2w_z.%s.%s.rec" % (arith, art.replace(":", "")))
    rc, secs, d = run_witnessed(shadow, "seam-" + arith, [os.path.join(shadow.dir, "ias15_cft" + EXE)] + run_args,
                                env_dev, recpath, recpath + ".err")
    rec_text = read(recpath) or ""
    res = analyse(d, probe_line, unpublished)
    ok, text, detail = witness_verdict("the ring's record", res)
    E = len(re.findall(r"^# system \d+ steps_done=", rec_text, re.M))
    rejected = [int(x) for x in re.findall(r"^# system \d+ steps_done=\S+ \S+ steps_rejected=(\d+)", rec_text, re.M)]
    verdict(ok and rc == 0 and len(zl) == 1 and "# zonal " in rec_text and E == 2 and all(rejected)
            and " arith=%s " % arith in rec_text,
            "the record, arith=%s: make_ring.py's %d waves of 64 bodies with the zonal line, 8 steps from a first step "
            "of 1e5 s on %s (rejections %s, so both waves are sampled); %s" % (arith, E, art, rejected, text), detail)
    if not (rc == 0 and E == 2):
        return
    print("       device: %s" % (sorted(res["lines"])[0] if res["lines"] else "NONE"))
    drv = [sys.executable, "-B", os.path.join(here, "compare_run.py"), None, "--problem", waves, "--format", "fp64",
           "--arith", arith, "--exe", real, "--strata", "2", "--seed", "1"]

    def drive(path, tag):
        cmd = list(drv)
        cmd[3] = path
        rc, out, err = run_env(cmd, env_sw)
        with open(os.path.join(work, "compare_run.%s.%s.log" % (arith, tag)), "w") as f:
            f.write(out + err)
        mem = {int(m.group(1)): m.group(2) for m in re.finditer(r"^member (\d+) \(\S+\): (IDENTICAL|FAIL): ", out, re.M)}
        # each sampled particle, from compare_run.py's own line for it: (its
        # wave, its body, how many massive bodies its replay carries, IDENTICAL
        # or FAIL, the line); a line that says neither (a replay refused or
        # not run) is a FAIL
        parts = []
        for m in re.finditer(r"^  member (\d+): particle .*? \(body (\d+), [^)]*\): (.*)$", out, re.M):
            nact = re.search(r"replayed alone with the member's (\d+) massive bodies", m.group(3))
            said = re.search(r"held to the record: (IDENTICAL|FAIL)", m.group(3))
            parts.append((int(m.group(1)), int(m.group(2)), int(nact.group(1)) if nact else None,
                          said.group(1) if said else "FAIL", m.group(0).strip()))
        return rc, out, err, mem, parts

    def listed(parts):
        return ", ".join("%d:%d %s" % (p[0], p[1], p[3]) for p in parts) or "none"

    def told(line):
        # what compare_run.py said of a particle, from its head: the line's
        # tail is its closest approaches
        m = re.search(r"held to the record: (.*)", line)
        what = m.group(1) if m else line
        return what if len(what) <= 240 else what[:240] + "..."

    rc, out, err, mem, parts = drive(recpath, "clean")
    same = bool(parts) and all(p[3] == "IDENTICAL" for p in parts)
    verdict(rc == 0 and mem == {0: "IDENTICAL", 1: "IDENTICAL"} and same and "\nRESULT: PASS: " in out
            and "backend=%s" % art in out,
            "compare_run.py --arith %s, no artifact, on the %s record: %s; %d particle(s) replayed alone with the zonal "
            "line, %s (wave:body %s; rc %d)"
            % (arith, art, ", ".join("member %d %s" % kv for kv in sorted(mem.items())) or "no member", len(parts),
               "all IDENTICAL" if same else "NOT all identical", listed(parts), rc),
            [] if rc == 0 else [short(out + err, 400)])
    rows = rec_text.splitlines()
    n = int(re.search(r"\bN=(\d+)", rec_text).group(1))
    cols = Cols(next(l for l in rows if l.startswith("# columns:")), n)
    # what the clean run sampled, from compare_run.py's own lines: each wave's
    # particles, and how many massive bodies their replays carry
    chosen = {w: [p[1] for p in parts if p[0] == w] for w in (0, 1)}
    nact = sorted({p[2] for p in parts if p[2] is not None})
    nact = nact[0] if len(nact) == 1 else None
    # what a particle's replay carries, each class with as many particles of
    # the planted wave as must FAIL on a plant in it: the schedule (t, dt_next,
    # dt_last, E, the exact-time pair) and the trailer's counters, every one;
    # a massive body (the wave's first nact, tools/extract_particle.py), every
    # one; a sampled particle's own body, that particle alone; and a body no
    # sampled replay carries, none
    CARRIED = ("the schedule", "the trailer's counters", "a massive body", "a sampled particle's own body")

    def kind(body, w, trailer):
        if trailer:
            return "the trailer's counters"
        if body is None:
            return "the schedule"
        if nact is not None and body < nact:
            return "a massive body"
        return "a sampled particle's own body" if body in chosen[w] else "a body no sampled replay carries"

    covered = {0: set(), 1: set()}
    for w in (0, 1):
        o = 1 - w
        # the wave's sampled lines; its sample 0 is the problem's
        sampled = [k for k, l in enumerate(rows) if l.startswith("system %d sample " % w)][1:]
        # each label is the value as compare_run.py names it in its verdict;
        # a sample-line plant goes on the wave's first (0) or last (-1)
        # sampled line, the trailer's (at None) on the wave's trailer line
        plants = [("x", 1, -1, "x of body 1"), ("dt_next", None, 0, "dt_next")]
        if arith == "rebound":
            plants += [("t_lo", None, 0, "the exact-time pair's t_lo"), ("vz", n - 1, -1, "vz of body %d" % (n - 1)),
                       ("t", None, -1, "t")]
        if chosen[w]:
            plants.append(("vy", chosen[w][0], 0, "vy of body %d" % chosen[w][0]))
        plants.append(("mean_pc_iterations", None, None, "the trailer's mean_pc_iterations"))
        for col, body, at, label in plants:
            trailer = at is None
            cls = kind(body, w, trailer)
            covered[w].add(cls)
            if trailer:
                i = next(k for k, l in enumerate(rows) if l.startswith("# system %d steps_done=" % w))
                toks = rows[i].split()
                t = next(j for j, x in enumerate(toks) if x.startswith(col + "="))
                old = toks[t]
                toks[t] = old[:-1] + str(int(old[-1]) ^ 1)
                was, now = old.split("=", 1)[1], toks[t].split("=", 1)[1]
                where = r"trailer %s is %s in the record" % (col, re.escape(now))
                named_re = r"FAIL: %s \(line %d\), and %s here" % (where, i + 1, re.escape(was))
                where += r", and %s in the replay" % re.escape(was)
                what = "one digit of %s on wave %d's trailer, record line %d (%s to %s)" % (label, w, i + 1, was, now)
            else:
                i = sampled[at]
                toks = rows[i].split()
                t = cols.token(col, body)
                old = toks[t]
                mant = old.split("p")[0]
                toks[t] = mant[:-1] + "%x" % (int(mant[-1], 16) ^ 1) + old[len(mant):]
                where = r"record line %d \(system %d sample \d+, step \d+\): %s(?: \([^)]*\))?: record " % (
                    i + 1, w, re.escape(label))
                named_re = "FAIL: first differing line: " + where
                what = "one hex digit of %s on wave %d's record line %d (%s to %s)" % (label, w, i + 1, old, toks[t])
            slug = "w%d-%s" % (w, re.sub(r"\W+", "_", label))
            bad = os.path.join(work, "ring2w_z.%s.planted-%s.rec" % (arith, slug))
            with open(bad, "w", newline="\n") as f:
                f.write("\n".join(rows[:i] + [" ".join(toks)] + rows[i + 1:]) + "\n")
            rc, out, err, mem, parts = drive(bad, "planted-" + slug)
            named = re.search(r"^member %d \(\S+\): %s" % (w, named_re), out, re.M)
            others = [p for p in parts if p[0] == o]
            mine = [p for p in parts if p[0] == w]
            # the particles whose replay carries the planted value, from this
            # run's own lines: every one for the schedule and the trailer, and
            # for a body those whose replay carries it, a massive one or its own
            holds = [p for p in mine if body is None or (p[2] is not None and (body < p[2] or body == p[1]))]
            want = {"a sampled particle's own body": 1, "a body no sampled replay carries": 0}.get(cls, len(chosen[w]))
            right = [p for p in mine if (re.search(r"held to the record: FAIL: " + where, p[4]) if p in holds
                                         else p[3] == "IDENTICAL")]
            ok = (rc == 1 and mem.get(w) == "FAIL" and mem.get(o) == "IDENTICAL" and named is not None
                  and len(mine) == len(chosen[w]) > 0 and len(holds) == want and len(right) == len(mine)
                  and others and all(p[3] == "IDENTICAL" for p in others))
            verdict(ok, "the plant, arith=%s, on %s: %s: wave %d FAILs naming it; of its %d sampled particle(s) the "
                        "%d whose replay carries it FAIL naming it too, where a plant on %s must make %d, and the rest "
                        "stay IDENTICAL: %d of %d as they must be (a replay carries the schedule, the trailer's "
                        "counters, the wave's %s massive bodies and the particle's own body); wave %d stays IDENTICAL, "
                        "its %d particle(s) too (rc %d; particles, wave:body, %s)"
                    % (arith, cls, what, w, len(mine), len(holds), cls, want, len(right), len(mine),
                       nact if nact is not None else "no", o, len(others), rc, listed(parts)),
                    [] if ok else [short(l, 400) for l in out.splitlines() if l.startswith(("member 0 ", "member 1 "))]
                    + ["wave %d's particle, body %d: %s" % (p[0], p[1], told(p[4])) for p in mine if p not in right])
    missing = ["wave %d: no plant on %s" % (w, ", ".join(c for c in CARRIED if c not in covered[w])) for w in (0, 1)
               if any(c not in covered[w] for c in CARRIED)]
    uncarried = all("a body no sampled replay carries" in covered[w] for w in (0, 1))
    verdict(not missing, "the plants, arith=%s: every class a particle's replay carries has a plant in each wave - "
                         "the schedule, the trailer's counters, a massive body, a sampled particle's own body (bodies "
                         "%s and %s, the clean run's)%s"
            % (arith, ",".join(map(str, chosen[0])) or "none", ",".join(map(str, chosen[1])) or "none",
               "; and a body no sampled replay carries" if uncarried else ""),
            missing)


# ---------------------------------------------------------------- 4. the legs

def recipe_lines(text, target):
    """A target's recipe, each command whole: its tab-led lines, a line that
    ends in a backslash joined to the next."""
    m = re.search(r"^%s:[^\n]*\n((?:\t[^\n]*\n)+)" % re.escape(target), text, re.M)
    if not m:
        return None
    out, cur = [], ""
    for line in m.group(1).splitlines():
        line = line[1:]
        cur = (cur + " " + line.strip()) if cur else line
        if cur.endswith("\\"):
            cur = cur[:-1].rstrip()
            continue
        out.append(cur)
        cur = ""
    return out


def makefile_legs():
    """{(tier, leg): command} from the Makefile's quick tiers; and for each
    Python leg, ("python", leg): every command of the recipes it runs."""
    with open(os.path.join(root, "Makefile")) as f:
        text = f.read()
    legs = {}
    for tier in ("check-quick", "check-light"):
        m = re.search(r"^%s:[^\n]*\n((?:\t[^\n]*\n)+)" % re.escape(tier), text, re.M)
        if not m:
            raise Refused("the Makefile has no %s recipe to read the legs from" % tier)
        for line in m.group(1).splitlines():
            g = re.match(r"\t\$\(GATE_CACHE\) --leg (\S+) --mode \S+ .*? -- (.*)$", line)
            if g:
                legs[(tier, g.group(1))] = g.group(2)
    for leg, targets in PY_LEGS.items():
        cmds = []
        for t in targets:
            got = recipe_lines(text, t)
            if not got:
                raise Refused("the Makefile has no %s recipe for the leg %s" % (t, leg))
            cmds += [(t, c) for c in got]
        legs[("python", leg)] = cmds
    return legs


def shlib_name():
    """The Python shared library's name, as the Makefile's SHLIB names it."""
    if os.name == "nt":
        return "libcft_ias15.dll"
    return "libcft_ias15.dylib" if platform.system() == "Darwin" else "libcft_ias15.so"


def expand_py(cmd, build):
    """A Python recipe's command, its words: $(PYTHON) this interpreter, and
    '$(SHLIB_PATH)' the build's own shared library (not the shadow's: Python
    loads it in-process)."""
    words = []
    for w in cmd.split():
        w = w.strip("'\"")
        w = w.replace("$(PYTHON)", sys.executable).replace("$(SHLIB_PATH)", os.path.join(build, shlib_name()))
        if "$(" in w:
            raise Refused("the Python leg's command has a variable this driver does not expand: %s" % cmd)
        words.append(w)
    return words


# ---------------------------------------------------------------- 4b. Python
#
# Python's engine is the shared library inside the interpreter, so there is
# no program to put a witness in place of. Each recipe command runs twice,
# with the device's environment and with the software backend's, and every
# Python process either run starts - the command's own, and the processes it
# starts, a format's checkpoint and the engine's refusals each in a process
# of its own (python/example_equivalence.py) - goes through PY_SITE, put
# first on PYTHONPATH as sitecustomize. It records the process's arguments
# and what its environment pointed it at; takes fd 2 into a file of its own,
# so that its libcft's device line is its own and no parent that re-emits a
# child's stderr can show the child's line as its own (the device lines are
# kept there, and the rest handed on at exit); and at exit reads the engine's
# count of library calls, cft_ias15_library_calls(), from the library the
# process loaded. So each process is held: a process the leg pointed at the
# device that computed (calls above 0) printed the probe's device line; a
# process pointed elsewhere computed nothing (the engine's refusals, which
# their parent points at a missing artifact or at none: counted apart, by
# name); a process that computed while pointed elsewhere is a STAND-IN. The
# two runs: the same processes, each with the same count of calls, the
# command's stdout byte for byte, its rc. Python's -I ignores PYTHONPATH,
# and none of these runs uses it.
PY_SITE = r'''# check_gpu's witness for a Python process: tools/check_gpu.py writes this
# file as sitecustomize.py into its work directory, first on PYTHONPATH. It
# shadows the interpreter's own sitecustomize, if it has one.
import os as _os
if _os.environ.get("CHECK_GPU_PYWITNESS") and _os.path.isdir(_os.environ["CHECK_GPU_PYWITNESS"]):
    def _witness(d):
        import atexit, json, sys, time
        tag = "py-%d-%d" % (_os.getpid(), time.time_ns())
        argv = list(getattr(sys, "orig_argv", None) or sys.argv)
        # a stand-in, for a control only: the first process whose arguments
        # hold this text runs the software backend
        standin = False
        want = _os.environ.get("CHECK_GPU_PYSTANDIN", "")
        if want and want in " ".join(argv):
            try:
                _os.close(_os.open(_os.path.join(d, "standin.claimed"), _os.O_CREAT | _os.O_EXCL | _os.O_WRONLY))
                standin = True
                _os.environ["CFT_REBOUND_ARTIFACT"] = ""
            except OSError:
                pass
        rec = {"pid": _os.getpid(), "ppid": _os.getppid(), "argv": argv, "cwd": _os.getcwd(),
               "artifact": _os.environ.get("CFT_REBOUND_ARTIFACT", ""), "hip_info": _os.environ.get("CFT_HIP_INFO"),
               "standin": standin, "started": time.time()}

        def put(name, obj):
            with open(_os.path.join(d, name + ".tmp"), "w") as f:
                json.dump(obj, f)
            _os.replace(_os.path.join(d, name + ".tmp"), _os.path.join(d, name))
        put(tag + ".start.json", rec)
        errp = _os.path.join(d, tag + ".err")
        orig = _os.dup(2)
        fd = _os.open(errp, _os.O_WRONLY | _os.O_CREAT | _os.O_TRUNC, 0o644)
        _os.dup2(fd, 2)
        _os.close(fd)

        def end():
            for s in (sys.stdout, sys.stderr):
                try:
                    s.flush()
                except Exception:
                    pass
            calls, lib = 0, None                # no library loaded: no engine, no calls
            try:
                import ctypes
                if _os.name == "nt":            # a desktop dry run: the loaded DLL by its name
                    ctypes.windll.kernel32.GetModuleHandleW.restype = ctypes.c_void_p
                    h = ctypes.windll.kernel32.GetModuleHandleW("libcft_ias15.dll")
                    dll = ctypes.CDLL("libcft_ias15.dll", handle=h) if h else None
                    lib = "libcft_ias15.dll" if h else None
                else:
                    with open("/proc/self/maps") as m:
                        paths = sorted({l.split(None, 5)[5].strip() for l in m if len(l.split(None, 5)) == 6})
                    lib = next((p for p in paths if _os.path.basename(p).startswith("libcft_ias15")), None)
                    dll = ctypes.CDLL(lib) if lib else None
                if dll is not None:
                    f = dll.cft_ias15_library_calls
                    f.restype = ctypes.c_ulonglong
                    calls = int(f())
            except Exception as e:
                calls = "unread: %s" % e
            rec["library"] = lib
            _os.dup2(orig, 2)
            _os.close(orig)
            with open(errp, "rb") as f:
                kept = b"".join(l for l in f.read().splitlines(True) if not l.startswith(b"cft hip: "))
            while kept:
                kept = kept[_os.write(2, kept):]
            rec.update({"ended": time.time(), "calls": calls})
            put(tag + ".json", rec)
        atexit.register(end)
    _witness(_os.environ["CHECK_GPU_PYWITNESS"])
    del _witness
'''


def py_records(d):
    """Every Python process one run started, in the order they started."""
    starts, ends = {}, {}
    for n in os.listdir(d) if os.path.isdir(d) else []:
        if n.endswith(".start.json"):
            starts[n[:-len(".start.json")]] = json.load(open(os.path.join(d, n)))
        elif n.endswith(".json"):
            ends[n[:-len(".json")]] = json.load(open(os.path.join(d, n)))
    out = []
    for tag, s in starts.items():
        e = ends.get(tag)
        err = read(os.path.join(d, tag + ".err")) or ""
        out.append(dict(s, tag=tag, ended=e is not None, calls=(e or {}).get("calls"),
                        lines=[l for l in err.splitlines() if l.startswith(DEVICE_LINE)],
                        what=" ".join(os.path.basename(a) if i == 0 else a for i, a in enumerate(s["argv"]))))
    return sorted(out, key=lambda r: r["started"])


def py_run(cmd, env, d, pysite, standin=None):
    """One run of a Python recipe command through PY_SITE: rc, stdout,
    stderr, seconds."""
    os.makedirs(d, exist_ok=True)
    env = dict(env, CHECK_GPU_PYWITNESS=d,
               PYTHONPATH=os.pathsep.join([pysite] + [p for p in [env.get("PYTHONPATH")] if p]))
    env.pop("CHECK_GPU_PYSTANDIN", None)
    if standin:
        env["CHECK_GPU_PYSTANDIN"] = standin
    t0 = time.time()
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, stdin=subprocess.DEVNULL, env=env,
                       cwd=root)
    return p.returncode, p.stdout.decode("utf-8", "replace"), p.stderr.decode("utf-8", "replace"), time.time() - t0


# The one Python command allowed to open no engine (round 6, G1's item 9):
# tools/check_exports.py reads the library's exports and calls none of it
# (MEASURED: one process, no library call). Every other command must have a
# process on the device: before, a command whose processes made no library
# call passed with none there, the leg held only as a whole (VG1's
# finding 8, on synthetic records).
PY_OPENS_NONE = ("tools/check_exports.py",)


def py_opens_none(words):
    """Whether a command (its words, the interpreter first) is the one that
    may open no engine: its script by its exact path from the tree's root,
    never by the path's end (round 6, G1's item 12: my_tools/check_exports.py
    had passed)."""
    if len(words) < 2:
        return False
    p = os.path.relpath(words[1], root) if os.path.isabs(words[1]) else words[1]
    return os.path.normpath(p).replace("\\", "/") in PY_OPENS_NONE


def py_analyse(art, probe_line, dev, sw, words):
    """One command's two runs, each (rc, stdout, stderr, records), and the
    command's words: (ok, text, detail, facts)."""
    rc, out, err, recs = dev
    src, sout, serr, srecs = sw
    detail, ok = [], True
    on, apart, none, stand, noline, badline, crashed, unread = [], [], [], [], [], [], [], []
    leg = {r["pid"] for r in recs if r["artifact"] == art}
    for r in recs:
        if not r["ended"]:
            crashed.append(r["what"])
            continue
        if not isinstance(r["calls"], int):
            unread.append("%s: %s" % (r["what"], r["calls"]))
            continue
        if r["artifact"] == art:
            if r["calls"] > 0 and not r["lines"]:
                noline.append(r["what"])
            elif r["lines"] and any(l != probe_line for l in r["lines"]):
                badline.append("%s: %s" % (r["what"], next(l for l in r["lines"] if l != probe_line)))
            elif r["calls"] > 0 or r["lines"]:
                on.append(r)
            else:
                none.append(r["what"])
        elif r["calls"] > 0:
            stand.append("%s (CFT_REBOUND_ARTIFACT=%r, %d library calls)" % (r["what"], r["artifact"], r["calls"]))
        elif r["ppid"] in leg:
            apart.append("%s (CFT_REBOUND_ARTIFACT=%r)" % (r["what"], short(r["artifact"], 40)))
        else:
            stand.append("%s (CFT_REBOUND_ARTIFACT=%r, started by no process of the leg pointed at the device)"
                         % (r["what"], r["artifact"]))
    for bad, text in ((crashed, "ended without its exit record (killed, or it crashed)"),
                      (unread, "whose library calls could not be read"),
                      (stand, "STAND-IN(S): computed while pointed at no device or another"),
                      (noline, "computed on the device's environment and printed no device line"),
                      (badline, "printed a device line that is not the probe's")):
        if bad:
            ok = False
            detail.append("%d process(es) %s: %s" % (len(bad), text, short(bad[0], 300)))
    # a command with no process on the device FAILs, but check_exports'
    if not on and not py_opens_none(words):
        ok = False
        detail.append("no process of this command ran on the device: only %s may open no engine"
                      % ", ".join(PY_OPENS_NONE))
    # the same processes in software, each with the same count of calls
    key = lambda r: tuple(r["argv"][1:])                     # the interpreter's own path aside
    dc, sc = {}, {}
    for r in recs:
        dc.setdefault(key(r), []).append(r["calls"])
    for r in srecs:
        sc.setdefault(key(r), []).append(r["calls"])
    if sorted(dc) != sorted(sc) or any(len(dc[k]) != len(sc[k]) for k in dc):
        ok = False
        detail.append("the two runs started different Python processes: %s"
                      % short("; ".join("%s x%d/%d" % (" ".join(k), len(dc.get(k, [])), len(sc.get(k, [])))
                                        for k in sorted(set(dc) | set(sc))
                                        if len(dc.get(k, [])) != len(sc.get(k, []))), 400))
    else:
        moved = ["%s: %s on the device, %s in software" % (" ".join(k), dc[k], sc[k]) for k in dc if dc[k] != sc[k]]
        if moved:
            ok = False
            detail.append("%d process(es) made another count of library calls than the software backend's run of "
                          "them: %s" % (len(moved), short(moved[0], 300)))
    if rc != 0 or src != 0:
        ok = False
        detail.append("rc %d on the device, %d in software" % (rc, src))
    fd = first_diff(out.splitlines(), sout.splitlines())
    if fd:
        ok = False
        detail.append("stdout line %d: device %r, software %r" % (fd[0] + 1, short(fd[1], 160), short(fd[2], 160)))
    fe = first_diff(norm_stderr(err), norm_stderr(serr))
    if fe:
        detail.append("note: stderr differs, line %d: device %r, software %r" % (fe[0] + 1, short(fe[1], 120),
                                                                                 short(fe[2], 120)))
    calls = sum(r["calls"] for r in on if isinstance(r["calls"], int))
    text = ("%d Python process(es): %d on the device, a device line each and every line the probe's, %d library "
            "calls among them; %d pointed elsewhere by the process that started them, which computed nothing%s%s; "
            "the software backend's run the same %d process(es), call for call; stdout %s, %d lines"
            % (len(recs), len(on), calls, len(apart), (" (%s)" % "; ".join(apart)) if apart else "",
               "; %d that opened no engine (%s)" % (len(none), "; ".join(none)) if none else "", len(srecs),
               "byte for byte the software backend's" if not fd else "NOT the software backend's",
               len(out.splitlines())))
    return ok, text, detail, {"calls": calls, "on": len(on)}


def py_values(out):
    """The value-bearing lines of a Python command's stdout, each with the
    format it was computed at: the field table at the command's --format
    (fp64 unless given), and each checkpoint line at the format it names."""
    lines = out.splitlines()
    fmt = "fp64"
    got = []
    for i, l in enumerate(lines):
        m = re.match(r"^  configured through the library: (fp\d+)", l)
        if m:
            fmt = m.group(1)
        hx = re.search(r"-?0x[0-9a-f]+(?:\.[0-9a-f]+)?p[-+]\d+", l)
        if not hx:
            continue
        c = re.match(r"^\s*(?:ok  |FAIL) (fp\d+), ", l)
        if c:
            got.append((i, c.group(1)))
        elif re.match(r"^(t|p\d+\.(?:x|y|z|vx|vy|vz))\s", l):
            got.append((i, fmt))
    return got


def plant_hex(line, last=True):
    """The line with one hex digit of its last (or first) hex value's
    mantissa turned, and that value before and after; None when it has none."""
    ms = list(re.finditer(r"(-?0x[0-9a-f]+(?:\.[0-9a-f]+)?)(p[-+]\d+)", line))
    if not ms:
        return None
    m = ms[-1] if last else ms[0]
    mant = m.group(1)
    new = mant[:-1] + "%x" % (int(mant[-1], 16) ^ 1)
    return line[:m.start(1)] + new + line[m.end(1):], m.group(0), new + m.group(2)


def python_leg(leg, cmds, build, work, art, probe_line, env_dev, env_sw, standin=None):
    """Python's leg: each command of its recipes, held as PY_SITE says; and,
    from what the device's runs printed, the planted differences: at every
    format a command's stdout carries values for, one hex digit on its first
    and on its last value line, each in a copy, each caught by name."""
    pysite = os.path.join(work, "pywitness")
    os.makedirs(pysite, exist_ok=True)
    with open(os.path.join(pysite, "sitecustomize.py"), "w") as f:
        f.write(PY_SITE)
    base = os.path.join(work, "witness", leg)
    shutil.rmtree(base, ignore_errors=True)
    t0 = time.time()
    oks, texts, details, plants, total = True, [], [], [], {"calls": 0, "on": 0}
    log = open(os.path.join(work, leg + ".log"), "w")
    for k, (target, cmd) in enumerate(cmds):
        words = expand_py(cmd, build)
        dd, ds = os.path.join(base, "%d-dev" % k), os.path.join(base, "%d-sw" % k)
        dev = py_run(words, env_dev, dd, pysite, standin)
        sw = py_run(words, env_sw, ds, pysite)
        for side, r in (("device", dev), ("software", sw)):
            log.write("=== %s, %s run (rc %d, %.0f s): %s\n%s\n--- stderr\n%s\n" % (target, side, r[0], r[3],
                                                                                 " ".join(words), r[1], r[2]))
            # kept beside its processes' records, for --analyse
            with open(os.path.join(base, "%d-%s.json" % (k, side[:3] if side == "device" else "sw")), "w") as f:
                json.dump({"target": target, "words": words, "rc": r[0], "out": r[1], "err": r[2],
                           "seconds": r[3]}, f)
        dv, sv = dev[:3] + (py_records(dd),), sw[:3] + (py_records(ds),)
        ok, text, detail, facts = py_analyse(art, probe_line, dv, sv, words)
        oks &= ok
        # the physics beside the bits: what the command itself concluded
        said = [l.strip() for l in dev[1].splitlines() if re.match(r"^(IDENTICAL|DIFFERS|REFUSAL OK)", l.strip())]
        resumes = len(re.findall(r"^\s*ok\s+fp\d+, [^:]*: saved at t = ", dev[1], re.M))
        texts.append("%s (%s): %s; it said: %s; %d checkpoint resume(s) as they must be" % (
            target, " ".join(w for w in words[1:2]), text, " / ".join(s[:90] for s in said) or "nothing", resumes))
        details += ["%s: %s" % (target, x) for x in detail]
        total["calls"] += facts["calls"]
        total["on"] += facts["on"]
        if py_plantable(ok, detail, facts) and not standin:
            plants.append((target, dv, sv, words))
    log.close()
    if total["on"] == 0:
        oks = False
        details.append("no Python process of the leg ran on the device")
    return oks, texts, details, plants, total, time.time() - t0


def proc_format(prog, argv):
    """The format a witnessed process ran at, from its arguments."""
    if prog == "gate_real":
        return next((a[2:] for a in argv if a in ("--fp64", "--fp128", "--fp256")), "fp64")
    if prog == "check_dropin":
        return "fp256" if "--wide256" in argv else "fp128" if "--wide" in argv else "fp64"
    return next((argv[i + 1] for i in range(len(argv) - 1) if argv[i] == "--format"), "fp64")


TOKEN = re.compile(r"(-?0x[0-9a-f]+(?:\.[0-9a-f]+)?)p[-+]\d+|\b([0-9a-f]{16})\b|(?<![\w.])(\d+)(?![\w.])")


def plant_line(line):
    """The line with one digit of its last value turned - a hex float's
    mantissa, a 16-digit digest, or a decimal count, in that order of
    preference - and the token before and after; None when it has none."""
    ms = list(TOKEN.finditer(line))
    for g in (1, 2, 3):
        hit = [m for m in ms if m.group(g)]
        if hit:
            m = hit[-1]
            s, e = m.start(g), m.end(g)
            tok = line[s:e]
            new = tok[:-1] + ("%x" % (int(tok[-1], 16) ^ 1) if g < 3 else str((int(tok[-1]) + 1) % 10))
            return line[:s] + new + line[e:], tok, new
    return None


def wide_fields(x):
    """The wide state's own arrays in an archive, by what it says of itself:
    each cft_ field of cft_n_elem elements of the format's width (not the
    scalars, not the high-water family), as [(k, snapshot, name, data)]."""
    af = archive_fields(x)
    ne = [struct.unpack_from("<Q", dt)[0] for s, nm, dt in af if nm.endswith(".cft_n_elem") and len(dt) == 8]
    wd = [CFT_WIDTH.get(struct.unpack_from("<i", dt)[0], 0) for s, nm, dt in af
          if nm.endswith(".cft_format") and len(dt) >= 4]
    whole = ne[-1] * wd[-1] if ne and wd else -1
    return [(k, s, nm, dt) for k, (s, nm, dt) in enumerate(af) if ".cft_" in nm and len(dt) == whole]


def plant_leg(leg, d, probe_line, unpublished):
    """The planted differences of a leg (round 6, G1): at every format its
    replayed processes ran at, one process's first and last value-bearing
    lines of stdout, and, where it wrote archives, a byte in the first and in
    the last of its wide fields; the same in one child it ran again through
    argv[0], held to its twin in the software replay (items 8 and 11); an
    archive a flag names recorded as missing on the device; and, in a
    driver's leg, one device line taken out of the driver's stderr (item
    10). Each is planted alone into a copy of what the leg kept of that
    process, with its children, and each must be caught by name by the same
    analyse() the leg's verdict came from, nothing else in the copy
    differing. Each edit must land exactly once (land_line(), land_byte()),
    and a plant whose target is absent must be refused: shown once, on the
    first process, for a line and for a byte."""
    recs, kids, drivers, every = [], {}, [], []
    for n in sorted(os.listdir(d)):
        if n.endswith(".json"):
            r = json.load(open(os.path.join(d, n)))
            r["tag"] = n[:-5]
            if r.get("tree"):
                kids.setdefault(r["tree"].split("/")[0], []).append(r)
                continue
            every.append(r)
            if os.path.basename(r["real"]) in DRIVERS:
                drivers.append(r)
            elif r.get("artifact") and "sw_rc" in r and r["rc"] == 0:
                recs.append(r)
    recs.sort(key=lambda r: r["started"])
    by = {}
    for r in recs:
        by.setdefault(proc_format(os.path.basename(r["real"]), r["argv"]), []).append(r)
    caught, missed, where, formats = 0, [], [], set()
    tmp = tempfile.mkdtemp(prefix="plant_", dir=os.path.dirname(d))

    def copy_run(rs):
        shutil.rmtree(tmp, ignore_errors=True)
        os.makedirs(tmp)
        tags = [q["tag"] for r in rs for q in [r] + kids.get(r["tag"], [])]
        for n in os.listdir(d):
            if any(n.startswith(t + ".") for t in tags):
                shutil.copy(os.path.join(d, n), os.path.join(tmp, n))

    def trial(rs, edit, want, key, label, fmt=None):
        """rs's kept files and their children's copied, one plant made in the
        copy (edit() says why it refused, or None), and analyse() on it: the
        plant caught by name in res[key] alone. fmt: the format it is
        planted at (none for the driver's, which runs at no format)."""
        nonlocal caught
        copy_run(rs)
        why = edit()
        if why:
            missed.append("%s: the plant refused, %s" % (label, why))
            return
        res = analyse(tmp, probe_line, unpublished)
        c = res["children"]
        got = {"differ": res["differ"], "child": c["differ"], "driver": res["driver_short"], "noline": c["no_line"]}
        others = [x for k, v in got.items() if k != key for x in v] + c["unpaired"] + c["sw_device"] + c["unfounded"]
        if len(got[key]) == 1 and want in got[key][0] and not others:
            caught += 1
            where.append(label)
            if fmt:
                formats.add(fmt)
        else:
            missed.append("%s: %s" % (label, "; ".join([short(x, 200) for x in got[key][:1]] or ["NOT caught"])
                                      + ("; and besides %s" % short(others[0], 200) if others else "")))

    def line_plants(fmt, rs, q, key, who):
        """q's first and last value-bearing lines of stdout (q a process or a
        child of rs[0])."""
        out = (read(os.path.join(d, q["tag"] + ".dev.out")) or "").splitlines()
        rows = [i for i, l in enumerate(out) if not l.startswith("#") and plant_line(l)]
        for i in sorted({rows[0], rows[-1]}) if rows else []:
            got = plant_line(out[i])
            trial(rs, lambda i=i, got=got: land_line(os.path.join(tmp, q["tag"] + ".dev.out"), i, out[i], got[0]),
                  ("(its place %s): stdout line %d," % (q["tree"].split("/", 2)[2], i + 1)) if key == "child"
                  else "stdout line %d," % (i + 1), key,
                  "%s: %s stdout line %d (%s to %s)" % (fmt, who, i + 1, got[1], got[2]), fmt)
        return bool(rows)

    def arch_plants(fmt, rs, q, key, who, archives):
        """A byte in q's first and last wide fields, in the first of its
        archives that has them."""
        for label, x, name in archives:
            fields = wide_fields(x)
            if not fields:
                continue
            for k, s, nm, dt in {fields[0][0]: fields[0], fields[-1][0]: fields[-1]}.values():
                pos = field_offset(x, k) + len(dt) - 1
                trial(rs, lambda name=name, pos=pos: land_byte(os.path.join(tmp, name), pos),
                      "field %s, byte %d" % (nm, len(dt) - 1), key,
                      "%s: %s %s, snapshot %d, field %s, its last byte" % (fmt, who, label, s, nm), fmt)
            return True
        return False

    try:
        for fmt in sorted(by):
            done = set()
            for r in by[fmt]:
                prog = os.path.basename(r["real"])
                if "lines" not in done and line_plants(fmt, [r], r, "differ", prog):
                    done.add("lines")
                if "arch" not in done and arch_plants(fmt, [r], r, "differ", prog,
                                                      [(a[0], a[1], archive_file(r, a[0]))
                                                       for a in archives_of(d, r) if a[1] and a[2]]):
                    done.add("arch")
                # one child of a device run, held to its twin (item 8)
                tw = {q["tree"].split("/", 2)[2] for q in kids.get(r["tag"], []) if q["tree"].split("/")[1] == "sw"}
                for q in sorted(kids.get(r["tag"], []), key=lambda q: q.get("started", 0)):
                    parts = q["tree"].split("/", 2)
                    if parts[1] != "dev" or parts[2] not in tw or not q.get("artifact") or q.get("under_standin"):
                        continue
                    what = "%s's child %s (its place %s)" % (prog, " ".join(q["argv"][:1]), parts[2])
                    if "child lines" not in done and line_plants(fmt, [r], q, "child", what):
                        done.add("child lines")
                    if "child arch" not in done and arch_plants(
                            fmt, [r], q, "child", what,
                            [("its working directory's %s" % n, read(os.path.join(d, q["tag"] + ".dev-cwd-" + n), True),
                              q["tag"] + ".dev-cwd-" + n) for n in q.get("cwd_archives", [])]):
                        done.add("child arch")
                # a child of a mode that opens the device, its device line
                # taken out, as one that ran in software would print (item 12):
                # a --hook-child where there is one
                lit = [q for q in sorted(kids.get(r["tag"], []), key=lambda q: q.get("started", 0))
                       if q["tree"].split("/")[1] == "dev" and q["tree"].split("/", 2)[2] in tw and q.get("artifact")
                       and not q.get("under_standin")
                       and any(l.startswith(DEVICE_LINE) for l in
                               (read(os.path.join(d, q["tag"] + ".dev.err")) or "").splitlines())]
                lit.sort(key=lambda q: child_mode(q)[1] != "--hook-child")
                if "child line" not in done and lit:
                    q = lit[0]
                    place = q["tree"].split("/", 2)[2]

                    def unlit(q=q):
                        p = os.path.join(tmp, q["tag"] + ".dev.err")
                        text = read(p)
                        if text is None:
                            return "its target, %s.dev.err, is not there" % q["tag"]
                        lines = text.splitlines()
                        kept = [l for l in lines if not l.startswith(DEVICE_LINE)]
                        if len(kept) == len(lines):
                            return "its target, a device line, is not in %s.dev.err" % q["tag"]
                        with open(p, "w", newline="\n") as f:
                            f.write("\n".join(kept) + ("\n" if kept else ""))
                        after = (read(p) or "").splitlines()
                        return None if after == kept and not any(l.startswith(DEVICE_LINE) for l in after) \
                            else "it did not land"
                    trial([r], unlit, "(its place %s): no device line, and %s %s is not a mode that opens none"
                          % (place, prog, child_mode(q)[1]), "noline",
                          "%s: %s's child %s (its place %s), its device line taken out" % (
                              fmt, prog, child_mode(q)[1], place), fmt)
                    done.add("child line")
            # a device archive a flag names, recorded as missing (item 10)
            for r in by[fmt]:
                o = next((o for o in r.get("outputs", []) if o[0] == "arch" and not o[1].endswith(":missing")), None)
                if o is None:
                    continue

                def gone(r=r, o=o):
                    jp = os.path.join(tmp, r["tag"] + ".json")
                    rec = json.load(open(jp))
                    if rec["outputs"].count(o) != 1:
                        return "its target, the record of %s, is not there once" % o[1]
                    rec["outputs"][rec["outputs"].index(o)] = [o[0], o[1] + ":missing"]
                    with open(jp, "w") as f:
                        json.dump(rec, f)
                    os.remove(os.path.join(tmp, r["tag"] + ".dev" + o[1]))
                    back = json.load(open(jp))["outputs"]
                    return None if back.count([o[0], o[1] + ":missing"]) == 1 and o not in back else "it did not land"
                trial([r], gone, "its %s archive: the device's archive is missing" % o[1], "differ",
                      "%s: %s %s, its %s archive recorded as missing" % (fmt, os.path.basename(r["real"]),
                                                                       " ".join(r["argv"][:2]), o[1]), fmt)
                break
        # a driver showing one device line fewer than its children (item 10)
        for dr in drivers:
            t0, t1 = dr.get("started", 0), dr.get("started", 0) + dr.get("seconds", 0)
            theirs = [q for q in every if q is not dr and t0 <= q.get("started", 0) <= t1]
            err = read(os.path.join(d, dr["tag"] + ".dev.err")) or ""
            idx = [i for i, l in enumerate(err.splitlines()) if l.startswith(DEVICE_LINE)]
            if not theirs or not idx:
                continue

            def fewer(dr=dr, i=idx[0]):
                p = os.path.join(tmp, dr["tag"] + ".dev.err")
                text = read(p) or ""
                lines = text.splitlines()
                if i >= len(lines) or not lines[i].startswith(DEVICE_LINE):
                    return "its target, a device line at line %d, is not there" % (i + 1)
                with open(p, "w", newline="\n") as f:
                    f.write("\n".join(lines[:i] + lines[i + 1:]) + "\n")
                after = (read(p) or "").splitlines()
                n0 = sum(l.startswith(DEVICE_LINE) for l in lines)
                n1 = sum(l.startswith(DEVICE_LINE) for l in after)
                return None if n1 == n0 - 1 and len(after) == len(lines) - 1 else "it did not land once"
            trial([dr] + theirs, fewer, "%s %s" % (os.path.basename(dr["real"]), " ".join(dr["argv"])), "driver",
                  "%s %s: one device line of its stderr taken out" % (os.path.basename(dr["real"]),
                                                                      short(" ".join(dr["argv"]), 60)))
            break
        # a plant whose target is absent is refused, never run as the clean
        # copy (item 11): a line the process never printed, a byte past the end
        absent = []
        if recs:
            r = recs[0]
            copy_run([r])
            p = os.path.join(tmp, r["tag"] + ".dev.out")
            n = len(read(p, True) or b"")
            for why in (land_line(p, 0, "check_gpu: a line no process prints", "check_gpu: planted"),
                        land_byte(p, n + 7)):
                absent.append(("refused, " + why) if why else "NOT refused: it landed")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    planted = sorted(formats)
    bare = [f for f in sorted(by) if f not in planted]
    if any(w.startswith(tuple("%s " % os.path.basename(dr["real"]) for dr in drivers)) for w in where):
        planted.append("and the driver's")
    kinds = ["%d in children run through argv[0]" % sum("child" in w for w in where)] if kids else []
    verdict(caught > 0 and not missed and len(absent) == 2 and not any(a.startswith("NOT") for a in absent),
            "%s: the planted differences, each alone in a copy of what the leg kept of a process and its children, "
            "each landing exactly once: %d of %d caught by name, at %s%s (%s)%s; a plant whose target is absent: %s"
            % (leg, caught, caught + len(missed), ", ".join(planted) or "no format",
               " (%s)" % ", ".join(kinds) if kinds else "", "; ".join(where) or "none",
               "; at %s its replayed processes printed no value to plant" % ", ".join(bare) if bare else "",
               "; ".join(absent) or "NOT shown: no process to plant into"),
            missed)


def archive_file(r, label):
    """The kept file of the device's archive a label of archives_of() names."""
    m = re.match(r"^its working directory's (\S+)$", label)
    if m:
        return r["tag"] + ".dev-cwd-" + m.group(1)
    m = re.match(r"^its (\S+) archive (\d+)$", label)
    if m:
        return "%s.dev%s.%s" % (r["tag"], m.group(1), m.group(2))
    return r["tag"] + ".dev" + re.match(r"^its (\S+) archive$", label).group(1)


def field_offset(b, k):
    """Where the data of archive_fields(b)[k] begins in b."""
    i, n = 64, 1
    while i < len(b):
        size_name, size_data = struct.unpack_from("<QQ", b, i)
        name = b[i + 16:i + 16 + size_name].split(b"\0")[0]
        if n == k:
            return i + 16 + size_name
        i += 16 + size_name + size_data
        n += 1
        if name == b"end":
            if n == k:
                return i
            i += 12
            n += 1
    raise ValueError("no field %d" % k)


def py_plantable(ok, detail, facts):
    """Whether a command's planted differences mean something: some process
    of it ran on the device, and its stdout is the software backend's byte
    for byte, so that a plant is the only line that differs. A command that
    fails for another cause alone is planted too, since the plant must still
    be named by its line: check-python on a HIP build at a6f7b2f, whose rc
    is 1 on both backends for a phrase its refusal case wants (round 6)."""
    return ok or (facts["on"] > 0 and not any(x.startswith("stdout line ") for x in detail))


def land_text(text, i, old, new):
    """A plant of one line into a copy of a kept text: line i of it must be
    old, and the copy must differ from it in line i alone, holding new once
    more than the text did. (copy, None), or (None, why it refused): a plant
    that does not land exactly once is refused, never run as a "mutant" that
    is the clean copy (CLAUDE.md; round 6, G1's item 11)."""
    lines = text.splitlines()
    if i >= len(lines) or lines[i] != old:
        return None, "its target, line %d, is not there" % (i + 1)
    if new == old:
        return None, "the plant changes nothing on line %d" % (i + 1)
    copy = "\n".join(lines[:i] + [new] + lines[i + 1:]) + "\n"
    after = copy.splitlines()
    moved = [k for k, (a, b) in enumerate(zip(lines, after)) if a != b]
    if len(after) != len(lines) or moved != [i] or copy.count(new) != text.count(new) + 1:
        return None, "it landed on %d line(s), %d more time(s) than before, not once" % (
            len(moved), copy.count(new) - text.count(new))
    return copy, None


def land_line(path, i, old, new):
    """land_text() on a kept file, in place; None, or why it refused (the
    file left as it was)."""
    text = read(path)
    if text is None:
        return "its target, %s, is not there" % os.path.basename(path)
    copy, why = land_text(text, i, old, new)
    if why:
        return why
    with open(path, "w", newline="\n") as f:
        f.write(copy)
    if (read(path) or "") != copy:
        return "the copy did not take the plant"
    return None


def land_byte(path, pos):
    """A plant of one bit, the low bit of byte pos, into a kept file, in
    place: the copy must differ from what it was in that byte alone. None,
    or why it refused."""
    b = read(path, True)
    if b is None:
        return "its target, %s, is not there" % os.path.basename(path)
    if pos < 0 or pos >= len(b):
        return "its target, byte %d, is not in the file's %d bytes" % (pos, len(b))
    p = bytearray(b)
    p[pos] ^= 1
    with open(path, "wb") as f:
        f.write(bytes(p))
    a = read(path, True) or b""
    if len(a) != len(b) or a[:pos] != b[:pos] or a[pos + 1:] != b[pos + 1:] or a[pos] != b[pos] ^ 1:
        return "it did not land in byte %d alone" % pos
    return None


def python_plants(art, probe_line, plants):
    """The planted differences of the Python leg: at every format a
    command printed values for, its first and its last value line, each
    planted alone in a copy of the device run's stdout, each of which
    py_analyse() - the leg's own verdict - must FAIL naming its line. Each
    plant must land exactly once (land_text()); and a plant whose target is
    absent must be refused, which is shown once on the first command.
    plants: [(target, the device run, the software run, the command's
    words)], each run (rc, stdout, stderr, records). Returns (caught,
    missed, formats, where, the absent target's refusal or None)."""
    caught, missed, formats, where = 0, [], set(), []
    absent = None
    for target, dv, sv, words in plants:
        if absent is None:
            # a plant whose target is absent: a line the command never printed
            _, absent = land_text(dv[1], 0, "check_gpu: a line no command prints", "check_gpu: planted")
            absent = absent or "NOT refused: it landed"
        chosen = {}
        for i, fmt in py_values(dv[1]):
            chosen.setdefault(fmt, []).append(i)
        for fmt, rows in sorted(chosen.items()):
            for i in sorted({rows[0], rows[-1]}):
                lines = dv[1].splitlines()
                got = plant_hex(lines[i])
                if got is None:
                    missed.append("%s %s line %d: refused, no value on the line to plant" % (target, fmt, i + 1))
                    continue
                copy, why = land_text(dv[1], i, lines[i], got[0])
                if why:
                    missed.append("%s %s line %d: refused, %s" % (target, fmt, i + 1, why))
                    continue
                ok, _, detail, _ = py_analyse(art, probe_line, (dv[0], copy, dv[2], dv[3]), sv, words)
                if not ok and any(x.startswith("stdout line %d:" % (i + 1)) for x in detail):
                    caught += 1
                    formats.add(fmt)
                    where.append("%s %s line %d (%s to %s)" % (target, fmt, i + 1, got[1], got[2]))
                else:
                    missed.append("%s %s line %d (%s to %s): NOT caught (%s)" % (target, fmt, i + 1, got[1], got[2],
                                                                               "passed" if ok else detail[:1]))
    return caught, missed, sorted(formats), where, absent or "NOT shown: no command to plant into"


def expand(cmd, shadow_dir):
    words = []
    for w in cmd.split():
        w = w.replace("$(PYTHON)", sys.executable).replace("$(B)", shadow_dir).replace("$(EXE)", EXE)
        if "$(" in w:
            raise Refused("the leg's command has a variable this driver does not expand: %s" % cmd)
        words.append(w)
    return words


def leg_result(text):
    oks = len(re.findall(r"^\s*ok\b", text, re.M))
    fails = [l.strip() for l in text.splitlines() if re.match(r"^\s*FAIL\b", l)]
    m = re.findall(r"^RESULT: (PASS|FAIL)\b.*$", text, re.M)
    if m:
        return m[-1] == "PASS", oks, fails, re.findall(r"^RESULT: .*$", text, re.M)[-1]
    if "check_dropin: every case passed" in text:
        return True, oks, fails, "check_dropin: every case passed"
    # the C gates' and check_archive's own last words; check_dropin --wide256
    # is R3's (round 6), and its line went unread until G1 (R3 and VR3, READ)
    g = re.findall(r"^(check_dropin: \d+ FAILURES|check_dropin --wide(?:256)?: (?:passed|\d+ FAILURES)"
                   r"|gate_real: (?:PASS|FAIL)|gate_subprocess: (?:PASS|\d+ FAILURES)"
                   r"|check_archive: (?:all archive gates pass|FAIL.*))$", text, re.M)
    if g:
        return g[-1].endswith(("PASS", "passed", "pass")), oks, fails, g[-1]
    return False, oks, fails, "no RESULT line"


def reader_control():
    """The verdict reader against every last line the C gates and
    check_archive can print, read from their sources rather than typed: each
    pass line must read PASS and each failure line FAIL. And the brief's own
    plant (round 6, G1), "check_dropin --wide256: 1 FAILURES", must read as a
    failure: the line R3's leg prints when it fails, which this reader did not
    know until round 6 (R3 and VR3, READ), so that the leg's pass line read as
    "no RESULT line"."""
    lines = []
    for src in ("tools/check_dropin.c", "tests/gate_subprocess.c"):
        text = read(os.path.join(root, src)) or ""
        for fmt in re.findall(r'printf\("((?:check_dropin|gate_subprocess)[^"\n]*?: [^"\n]*?)\\n"', text):
            if "%d" in fmt and "FAILURES" in fmt:
                lines.append((fmt.replace("%d", "1"), False))
            elif "%" not in fmt and re.search(r": (passed|every case passed|PASS)$", fmt):
                lines.append((fmt, True))
    gr = read(os.path.join(root, "tests", "gate_real.c")) or ""
    if re.search(r'printf\("gate_real: %s\\n", ok \? "PASS" : "FAIL"\)', gr):
        lines += [("gate_real: PASS", True), ("gate_real: FAIL", False)]
    ca = read(os.path.join(root, "tools", "check_archive.py")) or ""
    lines += [(m, not m.endswith("- ")) for m in re.findall(r'print\("(check_archive: [^"]*)"', ca)]
    lines = list(dict.fromkeys((l + "x" if l.endswith("- ") else l, ok) for l, ok in lines))
    lines.append(("check_dropin --wide256: 1 FAILURES", False))
    wrong = []
    for line, want in lines:
        got, _, _, said = leg_result(line + "\n")
        if got != want or said != line:
            wrong.append("%r read %s (%s), where it must read %s" % (line, "PASS" if got else "FAIL", said,
                                                                     "PASS" if want else "FAIL"))
    forms = sorted({re.sub(r"\b1\b", "N", l) for l, _ in lines})
    verdict(not wrong and len(lines) > 8 and any(l == "check_dropin --wide256: passed" for l, _ in lines),
            "the verdict reader (control r): %d last lines the gates can print, read from their sources, each read as "
            "it must be - %d pass and %d failure lines, among them the planted \"check_dropin --wide256: 1 FAILURES\", "
            "read as a failure, and \"check_dropin --wide256: passed\", read as a pass (%s)"
            % (len(lines), sum(1 for _, ok in lines if ok), sum(1 for _, ok in lines if not ok), "; ".join(forms)),
            wrong)


def rule_controls(probe_line, work):
    """The witness's rules held on records written here, nothing run: each
    rule must FAIL its plant and pass the same records without it (round 6,
    G1's items 9 and 10, VG1's findings 8 and 9). It opens nothing.
    (i) a Python command whose processes make no library call, on the
    device's environment: FAILs, but for tools/check_exports.py's.
    (j) a driver whose stderr holds one device line fewer, or one more, than
    its children's records: FAILs; as many: passes.
    (k) an archive a flag names that the device's run recorded as missing:
    FAILs, by name; the same record with the archive kept: passes.
    (l) a gate_real child of the device's run that prints no device line: in
    a mode CHILD_OPENS_NONE lists (--switch-child), passes as one that opened
    none; a --hook-child, which opens the device, FAILs by name; and a child
    marked as run under a stand-in with no stand-in above it FAILs by name
    (round 6, G1's item 12, VG1's finding 2 and its minor notes)."""
    base = os.path.join(work, "rule_controls")
    shutil.rmtree(base, ignore_errors=True)
    os.makedirs(base)
    art = ART[0]
    # (i)
    pr = {"pid": 11, "ppid": 1, "artifact": art, "ended": True, "calls": 0, "lines": [], "what": "python script",
          "argv": [sys.executable, "script"]}
    dev, sw = (0, "same\n", "", [pr]), (0, "same\n", "", [dict(pr, artifact="")])
    got = {w: py_analyse(art, probe_line, dev, sw, [sys.executable, w, "--library", "x"])
           for w in ("python/example_equivalence.py", "tools/check_exports.py", "my_tools/check_exports.py")}
    bad, good = got["python/example_equivalence.py"], got["tools/check_exports.py"]
    alike = got["my_tools/check_exports.py"]
    named = [x for x in bad[2] if x.startswith("no process of this command ran on the device")]
    named2 = [x for x in alike[2] if x.startswith("no process of this command ran on the device")]
    verdict(not bad[0] and bool(named) and good[0] and not alike[0] and bool(named2),
            "control i: a Python command whose one process made no library call on the device's environment: "
            "python/example_equivalence.py %s; my_tools/check_exports.py, the allowed path's end and not the path, "
            "%s; tools/check_exports.py, the one allowed to open no engine, %s"
            % ("FAILs by name (%s)" % short(named[0], 120) if named and not bad[0] else "NOT CAUGHT",
               "FAILs by name" if named2 and not alike[0] else "NOT CAUGHT",
               "passes" if good[0] else "FAILs too (%s)" % short("; ".join(good[2]), 160)))

    def record(d, tag, prog, argv, started, err, extra=None, out="ok\n"):
        rec = {"real": os.path.join(base, prog), "argv": argv, "cwd": base, "artifact": art, "hip_info": "1",
               "rc": 0, "seconds": 1.0, "stdin_bytes": 0, "started": started, "standin": False, "tree": None,
               "under_standin": False, "argv0": "self", "door_env": [], "outputs": [], "cwd_archives": []}
        rec.update(extra or {})
        for name, text in (("dev.out", out), ("dev.err", err), ("sw.out", out), ("sw.err", "")):
            with open(os.path.join(d, "%s.%s" % (tag, name)), "w", newline="\n") as f:
                f.write(text)
        with open(os.path.join(d, tag + ".json"), "w") as f:
            json.dump(rec, f)
    # (j) a driver and two children, each child a device line and a replay
    seen = {}
    for name, lines in (("as many", 2), ("one fewer", 1), ("one more", 3)):
        d = os.path.join(base, "driver-" + name.replace(" ", "-"))
        os.makedirs(d)
        record(d, "inv-1-1", "gate_subprocess", ["--x"], 100.0, (probe_line + "\n") * lines,
               {"seconds": 50.0, "artifact": art})
        for k in (1, 2):
            record(d, "inv-%d-2" % (k + 1), "ias15_cft", ["--problem", "p%d" % k], 100.0 + 10 * k,
                   probe_line + "\n", {"sw_rc": 0, "sw_argv": ["--problem", "p%d" % k], "sw_notes": [],
                                       "sw_cwd_archives": []})
        res = analyse(d, probe_line, [])
        seen[name] = (witness_verdict("", res)[0], res)
    jok = (seen["as many"][0] and not seen["one fewer"][0] and len(seen["one fewer"][1]["driver_short"]) == 1
           and not seen["one more"][0] and len(seen["one more"][1]["driver_own"]) == 1)
    verdict(jok, "control j: a driver (gate_subprocess) and its two children, each with the probe's device line: with "
                 "as many lines in the driver's stderr as its children's records, %s; one fewer, %s; one more, %s"
            % ("passes" if seen["as many"][0] else "FAILs",
               "FAILs as fewer" if seen["one fewer"][1]["driver_short"] and not seen["one fewer"][0] else "NOT CAUGHT",
               "FAILs as more" if seen["one more"][1]["driver_own"] and not seen["one more"][0] else "NOT CAUGHT"))
    # (k) an archive the device's run did not write, and the same kept
    tiny = b"\0" * 64 + struct.pack("<QQ", 4, 0) + b"end\0" + b"\0" * 12
    seen = {}
    for name, flag in (("kept", "--save"), ("missing", "--save:missing")):
        d = os.path.join(base, "archive-" + name)
        os.makedirs(d)
        record(d, "inv-1-1", "gate_real", ["--fp64", "--save", "ckpt.bin"], 100.0, probe_line + "\n",
               {"outputs": [["arch", flag]], "sw_rc": 0, "sw_argv": ["--fp64", "--save", "x"], "sw_notes": [],
                "sw_cwd_archives": []})
        with open(os.path.join(d, "inv-1-1.sw--save"), "wb") as f:
            f.write(tiny)
        if name == "kept":
            with open(os.path.join(d, "inv-1-1.dev--save"), "wb") as f:
                f.write(tiny)
        res = analyse(d, probe_line, [])
        seen[name] = (witness_verdict("", res)[0], res["differ"])
    named = [x for x in seen["missing"][1] if "its --save archive: the device's archive is missing" in x]
    verdict(seen["kept"][0] and not seen["missing"][0] and len(named) == 1,
            "control k: a gate_real --save run whose archive the device's run did not write (kept as --save:missing): "
            "%s; the same record with its archive kept, %s"
            % ("FAILs by name (%s)" % short(named[0], 160) if named and not seen["missing"][0] else "NOT CAUGHT",
               "passes" if seen["kept"][0] else "FAILs (%s)" % short("; ".join(seen["kept"][1]), 160)))
    # (l) a gate_real top-level run and one child with its twin, the child's
    # mode, its device line and its stand-in mark as each case says
    seen = {}
    for name, mode, line, mark in (("switch", "--switch-child", False, False), ("hook", "--hook-child", False, False),
                                   ("hook lit", "--hook-child", True, False), ("marked", "--hook-child", True, True)):
        d = os.path.join(base, "child-" + name.replace(" ", "-"))
        os.makedirs(d)
        record(d, "inv-1-1", "gate_real", ["--fp64"], 100.0, probe_line + "\n",
               {"sw_rc": 0, "sw_argv": ["--fp64"], "sw_notes": [], "sw_cwd_archives": []})
        for side, tag in (("dev", "inv-2-2"), ("sw", "inv-3-3")):
            record(d, tag, "gate_real", [mode, "gate_real_hook.bin", "1"], 110.0 if side == "dev" else 160.0,
                   probe_line + "\n" if (side == "dev" and line) else "",
                   {"tree": "inv-1-1/%s/1" % side, "artifact": art if side == "dev" else "",
                    "under_standin": mark and side == "dev"}, out="child: done\n")
        res = analyse(d, probe_line, [])
        seen[name] = (witness_verdict("", res)[0], res["children"])
    sw_none = [w for w, pl in seen["switch"][1]["none"]]
    hooked = seen["hook"][1]["no_line"]
    marked = seen["marked"][1]["unfounded"]
    verdict(seen["switch"][0] and len(sw_none) == 1 and not seen["hook"][0] and len(hooked) == 1
            and "--hook-child" in hooked[0] and seen["hook lit"][0] and not seen["marked"][0] and len(marked) == 1,
            "control l: a gate_real child of the device's run with no device line: a --switch-child, a mode listed "
            "as opening none, %s; a --hook-child, which opens the device, %s; the same --hook-child with its device "
            "line, %s; and that one marked as run under a stand-in with none above it, %s"
            % ("passes as one that opened none" if seen["switch"][0] and sw_none else "FAILs",
               "FAILs by name (%s)" % short(hooked[0], 140) if hooked and not seen["hook"][0] else "NOT CAUGHT",
               "passes" if seen["hook lit"][0] else "FAILs",
               "FAILs by name (%s)" % short(marked[0], 140) if marked and not seen["marked"][0] else "NOT CAUGHT"))


def reach(args, legs, shadow, work, art, probe_line, unpublished, env_dev):
    """Legs this gate does not hold, run on the device through the witness:
    which of their processes open it. A survey: it reports, and gates
    nothing."""
    print("5. the reach: legs NOT held by check-gpu, run on %s through the witness (a survey, not a gate)" % art)
    for leg in [x for x in args.reach.split(",") if x]:
        key = ("check-quick", leg) if ("check-quick", leg) in legs else next((k for k in legs if k[1] == leg), None)
        if not key:
            print("  %s: NOT RUN, no such leg in the Makefile's check-quick or check-light" % leg)
            continue
        if key[0] == "python":
            print("  %s: NOT RUN, a Python leg has no program for the witness to stand in for; it is a leg" % leg)
            continue
        try:
            cmd = expand(legs[key], shadow.dir)
        except Refused as e:
            print("  %s: NOT RUN through the witness: %s" % (leg, e))
            continue
        if cmd[0].startswith(shadow.dir) and not os.path.exists(cmd[0]):
            print("  %s: NOT RUN, %s is not built here (make HIP=1 archive)" % (leg, os.path.basename(cmd[0])))
            continue
        log = os.path.join(work, "reach-" + leg + ".log")
        print("  ... %s: %s (log %s), from %s" % (leg, " ".join(cmd), log, time.strftime("%H:%M:%S")))
        sys.stdout.flush()
        rc, secs, d = run_witnessed(shadow, "reach-" + leg, cmd, env_dev, log)
        text = read(log) or ""
        passed, oks, fails, result = leg_result(text)
        res = analyse(d, probe_line, unpublished)
        per = "; ".join("%s: %d process(es), %d with a device line%s" % (p, n, k, ", %d rc != 0" % e if e else "")
                        for p, (n, k, e) in sorted(res["per_prog"].items())) or "no witnessed process"
        print("  reach %s: rc %d, %s, %d ok, %d FAIL, %dm%02ds; %s"
              % (leg, rc, result, oks, len(fails), int(secs) // 60, int(secs) % 60, per))
        wok, wtext, wdetail = witness_verdict("       the witness would say", res)
        print(wtext + ("" if wok else " - and it would FAIL the leg"))
        for x in wdetail[:3]:
            print("         %s" % short(x, 300))
        print("       physics: %s" % physics_text(res))
        for f in fails[:4]:
            print("       leg FAIL: %s" % short(f, 300))
        for s in res["software"][:2]:
            print("       ran the software backend: %s" % short(s, 200))
        sys.stdout.flush()
    print("  kept: %s" % work)
    print("RESULT: REACH (a survey: nothing above is a verdict on the leg)")
    return 0


def reanalyse(d):
    """A leg's verdict again, from its kept witness directory and its log: the
    device line is the one its processes' kept stderr share, and the routes
    the device does not publish are those its kept records say by=absent."""
    leg = os.path.basename(d.rstrip("/"))
    work = os.path.dirname(os.path.dirname(d.rstrip("/")))
    counts, unpublished = {}, set()
    pyruns = sorted(n for n in os.listdir(d) if re.match(r"^\d+-(dev|sw)\.json$", n))
    for name in os.listdir(d):
        if name.endswith(".dev.err"):
            for l in (read(os.path.join(d, name)) or "").splitlines():
                if l.startswith(DEVICE_LINE):
                    counts[l] = counts.get(l, 0) + 1
        elif name.endswith(".dev.out"):
            unpublished.update(re.findall(r"^# route (\w+)=\w+ by=absent ", read(os.path.join(d, name)) or "", re.M))
        elif re.match(r"^\d+-dev$", name):
            for n in os.listdir(os.path.join(d, name)):
                if n.endswith(".err"):
                    for l in (read(os.path.join(d, name, n)) or "").splitlines():
                        if l.startswith(DEVICE_LINE):
                            counts[l] = counts.get(l, 0) + 1
    probe_line = max(counts, key=counts.get) if counts else ""
    print("check_gpu --analyse %s: leg %s, the device line its processes share (%d of %d lines): %s; routes absent "
          "on it: %s" % (d, leg, counts.get(probe_line, 0), sum(counts.values()), probe_line or "NONE",
                         ", ".join(sorted(unpublished)) or "none"))
    if pyruns:
        # a Python leg (4b): each command's two runs, and its plants
        art = probe_line[len(DEVICE_LINE):].split(" = ")[0] if probe_line else ART[0]
        plants, ok, on = [], True, 0
        for k in sorted({int(n.split("-")[0]) for n in pyruns}):
            dv = json.load(open(os.path.join(d, "%d-dev.json" % k)))
            sv = json.load(open(os.path.join(d, "%d-sw.json" % k)))
            dr = (dv["rc"], dv["out"], dv["err"], py_records(os.path.join(d, "%d-dev" % k)))
            sr = (sv["rc"], sv["out"], sv["err"], py_records(os.path.join(d, "%d-sw" % k)))
            good, text, detail, facts = py_analyse(art, probe_line, dr, sr, dv["words"])
            ok &= good
            on += facts["on"]
            verdict(good, "%s, re-read, %s (%s): %s" % (leg, dv["target"], " ".join(dv["words"][1:2]), text), detail)
            if py_plantable(good, detail, facts):
                plants.append((dv["target"], dr, sr, dv["words"]))
        verdict(on > 0, "%s, re-read: %d Python process(es) of the leg on the device" % (leg, on))
        caught, missed, fmts, where, absent = python_plants(art, probe_line, plants)
        verdict(caught > 0 and not missed and not (absent or "").startswith("NOT"),
                "%s, re-read: the planted differences, %d of %d caught by name, at %s (%s); a plant whose target is "
                "absent: %s" % (leg, caught, caught + len(missed), ", ".join(fmts) or "no format", "; ".join(where),
                                absent if (absent or "").startswith("NOT") else "refused (%s)" % absent), missed)
        print("RESULT: %s" % ("FAIL" if FAILS else "PASS"))
        return 1 if FAILS else 0
    text = read(os.path.join(work, leg + ".log")) or ""
    passed, oks, fails, result = leg_result(text)
    res = analyse(d, probe_line, sorted(unpublished))
    wok, wtext, wdetail = witness_verdict("witness", res)
    ok = passed and not fails and wok
    verdict(ok, "%s, re-read: %s, %d ok, %d FAIL; %s" % (leg, result, oks, len(fails), wtext),
            ["leg FAIL: %s" % short(f, 300) for f in fails[:5]] + wdetail + ["physics: %s" % physics_text(res)])
    if ok and leg in NEW_LEGS:
        plant_leg(leg, d, probe_line, sorted(unpublished))
    print("RESULT: %s" % ("FAIL" if FAILS else "PASS"))
    return 1 if FAILS else 0


def main():
    ap = argparse.ArgumentParser(description="this tree on a GPU, held to the software backend gate by gate")
    ap.add_argument("--build", default=os.path.join(root, "build"))
    ap.add_argument("--artifact", default="hip:0")
    ap.add_argument("--hip", default="", help="the Makefile's HIP, so a stale libcft.a can be named")
    ap.add_argument("--expect", default="", help="text the device line must contain, or nothing runs: the GPU "
                    "this host's run is meant for (in cft-gpu, RTX 5060 Ti, so that hip:0 is never the 4070)")
    ap.add_argument("--legs", default="", help="only these legs, by name, comma separated")
    ap.add_argument("--skip", default="", help="every leg but these")
    ap.add_argument("--no-legs", action="store_true", help="the device, the controls, the routes and the seam only")
    ap.add_argument("--parts", default=None,
                    help="which of the controls, the routes and the seam run before the legs: all three by default, "
                    "none when --legs names a subset, unless this names them")
    ap.add_argument("--formats", default="fp64,fp128,fp256", help="the routes' formats")
    ap.add_argument("--keep", action="store_true")
    ap.add_argument("--list", action="store_true", help="print each leg's command and exit")
    ap.add_argument("--reach", default="", help="instead of the gate: legs NOT held here (gate_real_fp64, "
                    "gate_subprocess, check_archive, ...), run on the device through the witness, each process "
                    "reported by whether it opened the device; a survey, never a verdict")
    ap.add_argument("--analyse", default="", help="re-read a kept witness directory, <work>/witness/<leg>, and "
                    "print that leg's verdict again from what it kept; runs nothing and opens no device")
    ap.add_argument("--standin", default="", help="a control, with --legs: 'PROG [WORD ...]', the first process of "
                    "PROG whose arguments hold every WORD runs the software backend while the leg points at the "
                    "device, and the leg must FAIL naming it ('python TEXT' for the Python leg: the first Python "
                    "process whose arguments hold TEXT). The leg stops once that process's record is kept")
    args = ap.parse_args()
    if args.standin and not args.legs:
        print("REFUSED: --standin is a control of the legs --legs names")
        return 2
    if args.analyse:
        return reanalyse(os.path.abspath(args.analyse))
    build = os.path.abspath(args.build)
    art = args.artifact
    ART[0] = art
    real = os.path.join(build, "ias15_cft" + EXE)
    print("check_gpu: this tree on %s, held to the software backend gate by gate (docs/history/ROUND5.md, P1)" % art)
    try:
        legs = makefile_legs()
        names = [leg for _, leg in GPU_LEGS]
        for tier, leg in GPU_LEGS:
            if (tier, leg) not in legs:
                raise Refused("the Makefile's %s has no leg named %s" % (tier, leg))
        want = [x for x in args.legs.split(",") if x]
        skip = [x for x in args.skip.split(",") if x]
        unknown = [x for x in want + skip if x not in names]
        if unknown:
            raise Refused("no such leg: %s; the legs are %s" % (", ".join(unknown), ", ".join(names)))
        chosen = [(t, l) for t, l in GPU_LEGS if (not want or l in want) and l not in skip and not args.no_legs]
        # Every leg left out prints itself by name (CLAUDE.md: "every skip
        # prints itself by name"): each --skip leg where the legs are listed
        # and in the closing summary beside the legs that ran, and RESULT
        # says how many; the legs --legs or --no-legs leave out, in a note.
        unasked = [l for t, l in GPU_LEGS if l not in skip and ((want and l not in want) or args.no_legs)]
        why_unasked = "--no-legs" if args.no_legs else "--legs names a subset"
        if args.list:
            for tier, leg in GPU_LEGS:
                if leg in skip or leg in unasked:
                    print("  %s (%s): NOT RUN (%s)" % (leg, tier, "--skip" if leg in skip else why_unasked))
                    continue
                if tier == "python":
                    for target, cmd in legs[(tier, leg)]:
                        print("  %s (%s): %s" % (leg, target, " ".join(expand_py(cmd, build))))
                    continue
                print("  %s (%s): %s" % (leg, tier, " ".join(expand(legs[(tier, leg)], "<shadow>"))))
            return 0
        print("  host %s, %s %s; Python %s" % (socket.gethostname(), platform.system(), platform.release(),
                                               platform.python_version()))
        for prog in ("ias15_cft", "check_dropin", "ias15_ref"):
            print("  %s, built %s" % (os.path.join(build, prog + EXE), built(os.path.join(build, prog + EXE))))
        lib = os.path.join(root, "third_party", "cft-fp256", "host", "libcft.a")
        has_hip = libcft_has_hip(lib)
        print("  %s, built %s; backend_hip.o in it: %s" % (lib, built(lib), {True: "yes", False: "NO",
                                                                             None: "unknown (no ar)"}[has_hip]))
        if not os.path.isfile(real):
            raise Refused("%s is not built: make HIP=1 all programs" % real)

        # 0. the device
        print("0. the device")
        rc, out, err, caps, rts, lines = probe(real, art)
        if rc != 0:
            why = short(err, 600)
            if args.hip == "1" and has_hip is False:
                why += (" -- and this make asked for HIP=1 while libcft.a has no backend_hip.o: the stale-library "
                        "trap (V0, entry 54). make clean, then make HIP=1 all programs")
            raise Refused("this host has no %s for this build: %s" % (art, why))
        if art.startswith("hip:") and caps.get("backend") != "hip":
            raise Refused("%s opened, and its backend is %r, not hip" % (art, caps.get("backend")))
        if len(lines) != 1 or not lines[0].startswith("%s%s = " % (DEVICE_LINE, art)):
            raise Refused("%s opened with CFT_HIP_INFO=1 and printed %d device line(s), not one naming it: %s"
                          % (art, len(lines), short(err, 400)))
        probe_line = lines[0]
        if args.expect and args.expect not in probe_line:
            raise Refused("%s is not the GPU this run is meant for: its device line does not name %r: %s"
                          % (art, args.expect, probe_line))
        rcs, outs, errs, scaps, srts, slines = probe(real, "")
        unpublished = sorted(r for r, (bit, pub) in rts.items() if not pub)
        published = sorted(r for r, (bit, pub) in rts.items() if pub)
        print("  device: %s" % probe_line)
        try:
            diff = int(scaps.get("seq_features", "0"), 16) & ~int(caps.get("seq_features", "0"), 16)
        except ValueError:
            diff = -1
        verdict(rcs == 0 and not slines and caps.get("formats") and caps.get("max_scratch") and caps.get("max_consts"),
                "%s --probe: backend %s, formats %s, seq_features %s (the software backend's %s less 0x%x, %s), "
                "max_scratch %s, max_consts %s, buffers_resident %s; routes published: %s; NOT published: %s"
                % (art, caps.get("backend"), caps.get("formats"), caps.get("seq_features"),
                   scaps.get("seq_features"), diff, feature_names(diff) if diff > 0 else "none",
                   caps.get("max_scratch"), caps.get("max_consts"), caps.get("buffers_resident"),
                   ", ".join(published) or "none", ", ".join(unpublished) or "none"))
        if os.name == "nt":
            raise Refused("the witness is a POSIX script; run this on the GPU host's Linux")
    except Refused as e:
        print("REFUSED: %s" % e)
        print("RESULT: REFUSED")
        return 2

    work = os.path.join(build, "check_gpu", str(os.getpid()))
    shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work)
    shadow = Shadow(build, work)
    # (and the witness's own: a leg's processes are no witnessed run's children)
    base_env = {k: v for k, v in os.environ.items()
                if not k.upper().startswith("CFT_REBOUND_ROUTE_") and not k.upper().startswith("CFT_REBOUND_HIDE")
                and k not in (CHILD_TREE, UNDER_STANDIN)}
    dropped = sorted(set(os.environ) - set(base_env))
    if dropped:
        print("  note: %s left out of every leg's environment, so it cannot choose a route behind the gate's back"
              % ", ".join(dropped))
    env_dev = dict(base_env, CFT_REBOUND_ARTIFACT=art, CFT_HIP_INFO="1")
    env_sw = {k: v for k, v in base_env.items() if k not in ("CFT_REBOUND_ARTIFACT", "CFT_HIP_INFO")}
    print("  work: %s; every witnessed program's kept output is under %s" % (work, shadow.legs))

    t_start = time.time()
    # the verdict reader, held to every last line the gates can print
    # (control r); it opens nothing, and runs before any leg is read by it
    reader_control()
    # the witness's own rules, on records written here (controls i, j, k and l)
    rule_controls(probe_line, work)
    if args.reach:
        return reach(args, legs, shadow, work, art, probe_line, unpublished, env_dev)
    if args.parts is None:
        parts = [] if want and not args.no_legs else ["controls", "routes", "seam"]
    else:
        parts = [p for p in args.parts.split(",") if p]
    if [p for p in parts if p not in ("controls", "routes", "seam")]:
        print("REFUSED: --parts takes controls, routes and seam")
        return 2
    if "controls" in parts:
        controls(shadow, work, art, probe_line, unpublished, env_dev, legs)
    if "routes" in parts:
        routes(real, art, probe_line, unpublished, published, (env_dev, env_sw),
               [f for f in args.formats.split(",") if f])
    if "seam" in parts:
        seam(shadow, work, art, probe_line, unpublished, env_dev, env_sw, real)
    skipped = [p for p in ("controls", "routes", "seam") if p not in parts]
    if skipped:
        print("  note: NOT RUN: %s (%s)" % (", ".join(skipped), "--parts" if args.parts is not None
                                             else "--legs names a subset"))

    if chosen or skip:
        print("4. the legs, each in its quick form, as the Makefile runs it, on %s through the witness%s"
              % (art, "; CONTROL s: each with a STAND-IN, %r, which must FAIL it by name" % args.standin
                 if args.standin else ""))
    if unasked:
        print("  note: NOT RUN (%s): %d leg(s), %s" % (why_unasked, len(unasked), ", ".join(unasked)))
    summary = []
    for tier, leg in [(t, l) for t, l in GPU_LEGS if (t, l) in chosen or l in skip]:
        if leg in skip:
            print("  %s: NOT RUN (--skip)" % leg)
            summary.append((leg, None, 0))
            continue
        if tier == "python":
            print("  ... %s: %s, from %s" % (leg, "; ".join(" ".join(expand_py(c, build)[1:])
                                                            for _, c in legs[(tier, leg)]), time.strftime("%H:%M:%S")))
            sys.stdout.flush()
            so = os.path.join(build, shlib_name())
            pre = subprocess.run([sys.executable, "-c", "import rebound; print(rebound.__version__, rebound.__file__)"],
                                 stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env_sw)
            if not os.path.isfile(so) or pre.returncode:
                verdict(False, "%s: %s" % (leg, "%s is not built: make HIP=1 python-lib" % so if not os.path.isfile(so)
                                           else "no rebound module this interpreter imports: %s"
                                           % short(pre.stderr, 200)))
                summary.append((leg, False, 0))
                continue
            pstand = args.standin[len("python "):] if args.standin.startswith("python ") else None
            if args.standin and not pstand:
                verdict(False, "%s: --standin for the Python leg is 'python TEXT'" % leg)
                continue
            ok, texts, details, plants, total, secs = python_leg(leg, legs[(tier, leg)], build, work, art, probe_line,
                                                                 env_dev, env_sw, pstand)
            if pstand:
                caught = not ok and any("STAND-IN" in x for x in details)
                verdict(caught, "control s, %s: the first Python process whose arguments hold %r run on the software "
                                "backend while the leg pointed at the device: %s" % (
                                    leg, pstand, "caught by name" if caught else "NOT CAUGHT"),
                        [x for x in details if "STAND-IN" in x][:2] or details[:3])
                summary.append((leg, caught, secs))
                continue
            verdict(ok, "%s (the recipes check-python and check-python-control; rebound %s): %dm%02ds; %s"
                    % (leg, pre.stdout.split()[0], int(secs) // 60, int(secs) % 60, " | ".join(texts)),
                    details + ["device: %s" % probe_line])
            summary.append((leg, ok, secs))
            if ok or plants:
                caught, missed, fmts, where, absent = python_plants(art, probe_line, plants)
                verdict(caught > 0 and not missed and not absent.startswith("NOT"),
                        "%s: the planted differences, a hex digit of a value line, each alone in a copy of a command's "
                        "stdout on the device, each landing exactly once and FAILing the leg's own verdict by its "
                        "line: %d of %d caught, at %s (%s); a plant whose target is absent: %s"
                        % (leg, caught, caught + len(missed), ", ".join(fmts) or "no format", "; ".join(where),
                           "refused (%s)" % absent if not absent.startswith("NOT") else absent),
                        missed)
            continue
        cmd = expand(legs[(tier, leg)], shadow.dir)
        log = os.path.join(work, leg + ".log")
        print("  ... %s: %s (log %s), from %s" % (leg, " ".join(cmd[1:] if cmd[0] == sys.executable else cmd), log,
                                                  time.strftime("%H:%M:%S")))
        sys.stdout.flush()
        # stderr apart: two streams into one file can cut a line, and a line
        # cut is a verdict line not counted (measured: 169 ok of check_dropin's 170)
        rc, secs, d = run_witnessed(shadow, leg, cmd, env_dev, log, log + ".err", args.standin or None)
        text = read(log) or ""
        passed, oks, fails, result = leg_result(text)
        res = analyse(d, probe_line, unpublished)
        wok, wtext, wdetail = witness_verdict("witness", res)
        if args.standin:
            prog = args.standin.split()[0]
            caught = not wok and len(res["software"]) == 1 and res["software"][0].split()[0] == prog
            verdict(caught, "control s, %s: the first %s process whose arguments hold %r run on the software backend "
                            "while the leg pointed at the device: %s; %s" % (
                                leg, prog, " ".join(args.standin.split()[1:]),
                                "caught by name" if caught else "NOT CAUGHT", wtext),
                    [x for x in wdetail if "STAND-IN" in x] or wdetail[:3])
            summary.append((leg, caught, secs))
            continue
        bp = bypassed(d, shadow)
        if bp is None:
            wtext += "; execs not traced (no strace on this host)"
        elif bp["bad"]:
            wok = False
            wdetail = ["strace: a witnessed program ran past its witness: %s" % "; ".join(bp["bad"])] + wdetail
        else:
            wtext += "; strace: %d run(s) of the witnesses and %d of the real programs, as the witness accounts" \
                     % (bp["wrapper"], bp["real"])
        ok = rc == 0 and passed and not fails and wok
        verdict(ok, "%s (%s form): rc %d, %s, %d ok, %d FAIL, %dm%02ds; %s"
                % (leg, "--light" if tier == "check-light" else "quick", rc, result, oks, len(fails),
                   int(secs) // 60, int(secs) % 60, wtext),
                (["leg FAIL: %s" % short(f, 300) for f in fails[:5]] + wdetail
                 + ["physics: %s" % physics_text(res)]
                 + ["device: %s" % l for l in sorted(res["lines"])]))
        summary.append((leg, ok, secs))
        if ok and leg in NEW_LEGS:
            plant_leg(leg, d, probe_line, unpublished)

    print()
    print("check_gpu: %d ok, %d FAIL, in %dm%02ds on %s%s" % (
        OKS[0], len(FAILS), int(time.time() - t_start) // 60, int(time.time() - t_start) % 60, art,
        "; %d leg(s) NOT RUN (--skip): %s" % (len(skip), ", ".join(skip)) if skip else ""))
    print("  device: %s" % probe_line)
    for leg, ok, secs in summary:
        if ok is None:
            print("  %-22s NOT RUN (--skip)" % leg)
            continue
        print("  %-22s %s  %dm%02ds" % (leg, "PASS" if ok else "FAIL", int(secs) // 60, int(secs) % 60))
    if unasked:
        print("  NOT RUN (%s): %s" % (why_unasked, ", ".join(unasked)))
    if FAILS:
        print("  kept: %s" % work)
        for f in FAILS:
            print("  FAILED: %s" % short(f, 200))
    elif args.keep:
        print("  kept: %s" % work)
    else:
        # the witness's copies and the shadow go; the legs' own logs stay
        shutil.rmtree(shadow.legs, ignore_errors=True)
        shutil.rmtree(shadow.dir, ignore_errors=True)
        print("  the legs' logs kept: %s" % work)
    # RESULT's first word is the verdict of what ran, as before; what did not
    # run follows it, so a run with legs left out never reads as the whole
    # gate. Read by nothing in this tree (leg_result() reads the legs' own
    # RESULT lines, and make the exit status).
    left = (["%d leg(s) NOT RUN (--skip): %s" % (len(skip), ", ".join(skip))] if skip else []) + \
        (["%d NOT RUN (%s)" % (len(unasked), why_unasked)] if unasked else [])
    print("RESULT: %s%s" % ("FAIL" if FAILS else "PASS", ", with " + "; ".join(left) if left else ""))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
