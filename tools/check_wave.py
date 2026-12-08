#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# The wave kernel's gate (ROUND5.md, P2): src/wave/'s step, on the host
# (the twin, build/wave_host) or on a GPU (build/wave --device gpu), held
# to this tree's port, `ias15_cft --arith fma --format fp64`, BIT FOR BIT,
# every column, member by member, through tools/compare_run.py - the
# driver a GPU run's record is held by - with particles sampled through
# round 4's replay. Beside every verdict, the physics.
#
#   python tools/check_wave.py [--build build] [--quick] [--keep DIR]
#          [--device host|gpu] [--wave PATH] [--twin PATH] [--corpus PATH]
#   (`make check-quick` and `make check-light` pass --quick: fewer and
#    shorter runs, every part still run.)
#
# THE PARTS, each asserted, each named in its verdict:
#   1. Gate 4: the arithmetic, measured. build/wave_corpus (or, on a GPU,
#      build/wave_corpus_gpu --device gpu) runs wave_arith.h's add, sub,
#      mul, div, sqrt, fma and augmentedAddition over a corpus - random
#      operands, ties, subnormals, extremes - against libcft's software
#      binary64, every result's bits and the four flags the port aborts
#      on; on the host also the hex text both ways and the step's decimal
#      literals. Any mismatch fails, and is printed by name.
#   2. The constants: the program's --dump-constants against the port's.
#   3. J2 and J4: the port's own --zonal-selftest points (two systems of
#      eight, an oblate body 2, `active 6`, a test particle with a mass),
#      read from its output and evaluated here; every acceleration and both
#      potentials must be the port's bits. tools/check_zonal.py holds the
#      port's to cft-fp256's golden model and to mpmath.
#   4. Records, through tools/compare_run.py --rerun-engine loop, every
#      member sampled (--strata E), and every member's particle replays:
#      A. a ring from tools/make_ring.py with its zonal line, 3 waves of 64,
#         from dt0 600 s (12 steps in --quick, 24 in full);
#      B. the same ring from dt0 1e5 s, far too large: every wave must
#         reject its first attempt, before any step is accepted (the one
#         rejection that leaves state; CLAUDE.md);
#      C. the ring with one test particle of wave 1 aimed past Janus: that
#         wave must reject attempts AFTER accepted steps;
#      D. this tree's problems: kepler_e099 (rejections and a cap hit),
#         zonal_saturn, outer and pythagorean (full only), and kepler at
#         fixed steps;
#      E. one member of A run alone (--member 1), a one-system record;
#      F. A's ring with every test particle given a mass of 2^-20: under
#         `active 7` it moves nothing, so every sample line must be A's. A
#         massless particle hides a reaction or a kinetic energy taken from
#         it (MEASURED: two such mutants of the step pass A and fail F);
#         the reactions' ORDER, below half an ulp of Saturn's acceleration
#         in a ring, is part 3's (its selftest catches it).
#      Each run also writes every member's attempts record and corrector
#      schedule (--attempts-dir), which must be the port's own for that
#      member, line for line, under the port's --run-key. Every ring's
#      particles are replayed, as many as compare_run's plan makes them (two
#      a rerun member), counted here, not taken from its summary. Every
#      compare_run run of the gate - these, the controls, P and every plant
#      copy - is held to its counts (hold_counts()): each IDENTICAL member
#      and particle line must report its record's own sample lines for that
#      member, and that many lines of values at the line's width, both
#      counted here from the record (390 a member line and 54 a particle's
#      for the ring); a line without them FAILs by name.
#      Beside each: steps, rejections, passes and cap hits from the
#      record's trailers, and for a ring the physics the bits cannot show,
#      asserted (ring_physics(), below): every particle started on its
#      circular orbit in Saturn's field with J2 and J4, so its distance from
#      Saturn moves by under 1e-2 of what the field's absence would move it
#      (check_ring_seams' delta r (1 - cos M)), it sweeps its orbit's n t in
#      that field to 1e-4 (Kepler's n misses by 2.2e-3 or more), and the
#      energy holds to 1e-13; the worst particle is named, with the
#      closest a moon came to it at a sample.
#   5. Controls, each asserted to fail by name:
#      - contraction: the same source with its flag checks compiled out
#        passes, and with a*b + c fused (-ffp-contract=fast; --fmad=true
#        under nvcc) fails compare_run; each record's identity line says
#        which build it is;
#      - THE PLANTS, in an ensemble record of the program under test (P: the
#        ring, 3 waves, 12 steps; A itself in --quick), on the host or on the
#        GPU as the run is: one value a plant, the classes read from the
#        record (record_classes()) - from its `# columns:` line the schedule
#        (t, dt_next, dt_last, E, t_hi, t_lo), a massive body's x to vz, a
#        sampled particle's own x to vz and the step field, from its trailer
#        the counters - every class in every member, a sample-line class on
#        the member's first sampled line and on its last, the columns dealt
#        out so that each is planted at least once. Each plant must FAIL its
#        own member naming its line and column; FAIL that member's sampled
#        particles whose replay carries the column (the schedule, the
#        counters, the member's massive bodies, the particle's own body, as
#        compare_run's own particle lines name them) and leave the others
#        IDENTICAL; and every member it is not in must stay IDENTICAL, its
#        particles too. A record copy holds up to one plant a member, and
#        each member is left out of one copy of its own; one copy more plants
#        the last massive body in every member, and two more sample 0 in
#        every member, a schedule column and then the step (compare_run's
#        hold_initial() holds sample 0's bodies against the problem file, and
#        a plant there refuses the whole run). Each copy must hold
#        exactly its planned values, measured against the clean record value
#        by value (measured_plants()) - by member, column, body and the
#        sampled line the plan names, found apart from the planting - or it
#        is refused by name. One closing verdict (coverage()) holds the
#        coverage from those measured values, against classes it reads from
#        the record itself (own_columns(), COUNTERS), with record_classes()
#        required to agree: every class in every member, on the member's
#        first and last sampled lines (found there, and required to differ),
#        the particle class only on particles the clean compare_run replays,
#        each on its own body, every massive body of the `# active` count
#        and the `# body` lines at least once and the last in every member,
#        sample 0 in every member (a schedule column and its step), every
#        column at least once, and each member left out of a copy that
#        planted another and held it IDENTICAL with its particles; a gap
#        fails by name;
#      - E's plants: a column on two lines of the one-system record;
#      - the attempts comparison: a member's attempts record with one dt
#        changed must not be the port's;
#      - the physics: wave 0 of A's ring with its zonal line deleted runs,
#        its sample lines are the port's bit for bit, and physics_verdict()
#        must reject it, the distance and the angle each (bit-identity is
#        not validity).
#   6. Flags: a problem made to raise each of INVALID, DIVBYZERO, OVERFLOW
#      and UNDERFLOW stops the port (rc 3) and stops this program (rc 3),
#      naming the flag; and with --no-flag-abort both run on and report
#      the same four flags. Then two test particles of A's ring at one
#      position (round 6, G3): the port's gravity forms the test-test pair
#      and discards it, this program never forms it, but both form every
#      pair's energy term at sample 0, so both stop there, before any line,
#      on the same flag - INVALID massless, DIVBYZERO of F's mass; with
#      --no-flag-abort both run on, every sample line and counter the same,
#      and the port's flags_seen also carries the DIVBYZERO and INVALID of
#      the gravity pair it discards (0x3 against this program's 0x1), as the
#      user documents state it.
#   7. The refusals (round 6, G3; G3b): the program's die() calls, read
#      from its source, each held by a case or listed unreachable with the
#      reason. A case is a run that must end in one die's sentence: an
#      argument it does not take (another format or arithmetic, --cs
#      augmented, another adaptive mode, softening, a step floor, dt files,
#      the program engine, any argument it does not know, a value out of
#      range or that does not parse, an epsilon whose 5040 times overflows, a
#      tolerance shift that is not exact), a problem file it cannot read or
#      hold (a missing file, more bodies a system than WAVE_MAXN, a value
#      that is not finite or does not parse, each malformed line, a body,
#      system or N line its two passes would read apart, a line too long, a
#      member it does not have), a --zonal-selftest-from file that is not the
#      port's - each held to its exit status and its whole sentence on
#      stderr, with nothing on stdout: nothing ran and no device was opened;
#      and the flag stop, held to its whole sentence after the header and
#      before any sample line. These are the sentences the user documents
#      quote; the bounds are read from the headers that set them. THE DIE
#      MAP (die_map()) then reads every die( call in src/wave/wave_main.cpp
#      and the files it includes, and which builds compile it (WAVE_HIP: a
#      GPU build; its absence: the twin), and holds that each is either held
#      - a passing case's exit status and sentence are that die's and no
#      other's - or listed in UNREACHABLE with the reason no input reaches
#      it; one that is neither FAILs by name, as does a case whose sentence
#      is no die's, a die listed unreachable that a case reaches, a listing
#      that is no die's, and two dies with one sentence. It prints the count
#      on the twin and on a GPU build, this build by its run and the other
#      by the cases its run makes. At G3b: 57 die calls in wave_main.cpp and
#      3 in wave_gpu.inc; the twin compiles 57, 52 held by its 66 cases and 5
#      unreachable; a GPU build compiles 59, 51 held by its 65 cases and 8
#      unreachable. Among them: a NUL byte or a Ctrl-Z (0x1A) in a problem
#      file, a negative --member, and an --attempts-dir it cannot write -
#      its .att, .sched and .key each a case - refused before the record's
#      first line. THE ATTEMPTS FILES KEPT (att_kept()): a run that is
#      refused, or stops on a flag before it writes its records, leaves
#      every file in its --attempts-dir byte for byte as it was, and makes
#      none; five scenarios, two of them VG3's, and an empty file there
#      before, which stays.
#   8. Malformed problem files (round 6, G3b): a corpus generated here at
#      check time (malformed_cases(); --malformed-out DIR writes it), each
#      file run through this program and through the port, `ias15_cft
#      --format fp64 --arith fma` (fp128 or fp256 where a file says), and
#      held in each to its outcome - its exit status and whole sentence with
#      nothing on stdout, or a whole run of its sample lines with nothing on
#      stderr - and every run to having ended without a signal (a negative
#      exit status on POSIX, an exception's NTSTATUS such as 0xC0000005 on
#      Windows). The two programs read a problem file through the same
#      function and refuse it in the same words: each file's sentence is
#      one, held in both, but where the port's format is not binary64. 118
#      files at G3b, 236 runs. A value that does not parse is refused at
#      every format with its field and file named, and one not finite in the
#      program's format with that format named; the port had said only
#      "cannot parse '1x': invalid argument", and run a value not finite
#      until its first flag (VG3, MEASURED). Every value field has a file,
#      a position and a velocity at their first and last coordinates. Wave
#      holds binary64: a value binary64 cannot hold that binary128 and
#      binary256 can (0x1p+2000, 0x1.fffffffffffff8p+1023) it refuses, and
#      the port runs at those formats, held so by name. THE PORT READER'S
#      DIE MAP (port_die_map()) then reads every die( call in the port's
#      read_problem() and every function of src/ias15_cft.c it calls,
#      transitively, and holds that each is held by a file that passed -
#      the port's exit status 3 and its sentence that die's and no other's -
#      or listed in PORT_UNREACHABLE with the reason; one that is neither
#      FAILs by name, as part 7's map does for this program. It prints each
#      die with the files that hold it, and each file whose two outcomes
#      differ with the format and the reason. At G3b: 33 die calls in eight
#      functions, 27 held and 6 unreachable; 5 files differ, all at fp128 or
#      fp256. A NUL or a Ctrl-Z (0x1A) is refused from a scan of the
#      file's bytes, alike on every host (on ubuntu-24.04, CI 47973242553
#      at 11e0756, READ from its log): Windows' text mode had ended a file
#      at a Ctrl-Z, so a body line after one was dropped without a word
#      there (VG3, MEASURED); three files hold it, LF and CR LF, and a
#      Ctrl-Z as the last byte. Two outcomes depend on the host's line
#      ends, and are
#      held by platform: a nameless system line and a 2047-character line,
#      each with CR LF line ends, run on Windows, whose text mode reads CR
#      LF as LF, and are refused elsewhere. Both run on Windows (MEASURED).
#      On Linux both are refused in both programs, on ubuntu-24.04: the
#      nameless system line by CI 47904546472 at 30a01ca, and the
#      2047-character line, as longer than 2047 characters, by CI
#      47950600712 at 5d715d2 (each READ from its log). At b8e8653 the
#      port died on four of these files (a name line with no name, in an
#      ensemble and alone; a body line with no name; 'body' alone) and this
#      program on one (VG3's).
# On a GPU (--device gpu): the same parts on build/wave --device gpu, and
# every record also against the host twin's, line for line. First, before
# anything runs on it, `wave --device gpu --device-info` names the device
# (opened and described, nothing launched, no problem read); --expect, as
# check_gpu.py takes it (empty: any), must be in that line, or nothing runs.
#
# Runs work in <build>/check_wave/<pid> unless --keep (as check_gpu.py
# works in <build>/check_gpu/<pid>); a passing run removes it. Never
# <build>/wave/: `make HIP=1 wave` builds the kernel there, as a file.

import argparse
import math
import os
import re
import shutil
import subprocess
import sys
import time

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
sys.path.insert(0, here)
from check_ensemble import parse as parse_samples   # noqa: E402
from check_replay import FLYBY                       # noqa: E402

EXE = ".exe" if os.name == "nt" else ""
FAILS = []
COUNTERS = ("steps_done", "steps_rejected", "iterations_max_exceeded", "mean_pc_iterations", "max_pc_iterations")


def verdict(ok, text):
    print("  %s %s" % ("ok  " if ok else "FAIL", text))
    if not ok:
        FAILS.append(text)
    return ok


def run(cmd, env=None):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    return p.returncode, p.stdout, p.stderr


def built(path):
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(os.path.getmtime(path)))


def write(path, text):
    with open(path, "w", encoding="ascii", newline="\n") as f:
        f.write(text)


def trailers(text):
    """{system: counters} from a record's trailers (an ensemble's per-system
    lines, or a one-system record's totals as system 0), and the totals."""
    per, tot = {}, {}
    for l in text.splitlines():
        m = re.match(r"^# system (\d+) (steps_done=.*)$", l)
        if m:
            per[int(m.group(1))] = dict(t.split("=", 1) for t in m.group(2).split() if "=" in t)
        elif l.startswith("# steps_done="):
            tot = dict(t.split("=", 1) for t in l[2:].split() if "=" in t)
    if not per and tot:
        per[0] = tot
    return per, tot


def sample_lines(text):
    return [l for l in text.splitlines() if l.startswith("sample ") or l.startswith("system ")]


# ---- ring files ---------------------------------------------------------------
def make_ring(path, particles, seed):
    rc, out, err = run([sys.executable, os.path.join(here, "make_ring.py"), path, "--particles", str(particles),
                        "--seed", str(seed)])
    if rc != 0:
        raise SystemExit("check_wave: make_ring failed: %s" % (err or out))


def massive_test_particles(src, dst, n_active, mass):
    """src with every test particle of every system given `mass`: under the
    `active` line it still moves nothing (testparticle_type 0), so the record's
    sample lines must not move, while a step that took its reaction or its
    energy would. A massless particle hides both."""
    out, k = [], 0
    for l in open(src).read().splitlines():
        t = l.split()
        if t[:1] == ["system"]:
            k = 0
        elif t[:1] == ["body"]:
            if k >= n_active:
                t[2] = float(mass).hex()
                l = " ".join(t)
            k += 1
        out.append(l)
    write(dst, "\n".join(out) + "\n")


def coincident_test_particles(src, dst, n_active):
    """src with system 0's second test particle (body n_active + 1) given the
    first's (body n_active) position and velocity, its name and mass kept:
    two test particles at one position, at the start and, in one field, at
    every step after it."""
    out, sysidx, k, first = [], -1, 0, None
    for l in open(src).read().splitlines():
        t = l.split()
        if t[:1] == ["system"]:
            sysidx, k = sysidx + 1, 0
        elif t[:1] == ["body"]:
            if sysidx == 0 and k == n_active:
                first = t[3:9]
            elif sysidx == 0 and k == n_active + 1:
                t[3:9] = first
                l = " ".join(t)
            k += 1
        out.append(l)
    write(dst, "\n".join(out) + "\n")


def flyby_ring(src, dst, wave):
    """src with the last test particle of system `wave` replaced by one aimed
    past Janus: tools/check_replay.py's FLYBY (km out from it along its
    radius, km/s toward it, km off its plane), in a make_ring wave. Plain
    binary64 arithmetic, each value written as exact hex."""
    lines = open(src).read().splitlines()
    sysidx, bodies = -1, {}
    for i, l in enumerate(lines):
        t = l.split()
        if t[:1] == ["system"]:
            sysidx += 1
        elif t[:1] == ["body"] and sysidx == wave:
            bodies.setdefault("list", []).append(i)
    rows = bodies["list"]
    jan = [l for l in (lines[i] for i in rows) if l.split()[1] == "janus"]
    sat = [l for l in (lines[i] for i in rows) if l.split()[1] == "saturn"]
    if len(jan) != 1 or len(sat) != 1:
        raise SystemExit("check_wave: wave %d of %s has no single janus and saturn" % (wave, src))
    jt, st = jan[0].split(), sat[0].split()
    jx = [float.fromhex(v) for v in jt[3:6]]
    jv = [float.fromhex(v) for v in jt[6:9]]
    sx = [float.fromhex(v) for v in st[3:6]]
    rel = [jx[k] - sx[k] for k in range(3)]
    r = math.sqrt(sum(c * c for c in rel))
    u = [c / r for c in rel]
    d, w, b = FLYBY
    x = [jx[0] + d * u[0], jx[1] + d * u[1], jx[2] + d * u[2] + b]
    v = [jv[k] - w * u[k] for k in range(3)]
    last = rows[-1]
    old = lines[last].split()
    lines[last] = "body %s %s %s" % (old[1], old[2], " ".join(float(q).hex() for q in x + v))
    write(dst, "\n".join(lines) + "\n")
    return old[1]


# ---- the physics beside the bits ---------------------------------------------
def ring_field(prob):
    """From a ring's problem file: the oblate body's index and GM (G times
    its mass), its zonal line's R, J2 and J4, and each system's body names."""
    def num(x):
        return float.fromhex(x) if x.lstrip("+-").startswith("0x") else float(x)
    G, zl, systems = 1.0, None, []
    for l in open(prob):
        t = l.split()
        if not t or t[0].startswith("#"):
            continue
        if t[0] == "G":
            G = num(t[1])
        elif t[0] == "zonal":
            zl = (int(t[1]), num(t[2]), num(t[3]), num(t[4]))
        elif t[0] == "system":
            systems.append([])
        elif t[0] == "body":
            if not systems:
                systems.append([])
            systems[-1].append((t[1], num(t[2])))
    if zl is None:
        raise SystemExit("check_wave: %s has no zonal line, so no field to hold a ring's physics to" % prob)
    k, R, J2, J4 = zl
    return k, G * systems[0][k][1], R, J2, J4, [[n for n, _ in s] for s in systems]


# Every particle of a make_ring ring starts on the circular orbit of the
# oblate body's field, v^2 = (G M / r)(1 + delta), delta = 3/2 J2 (R/r)^2
# - 15/8 J4 (R/r)^4 (tools/make_ring.py). So, the bits aside:
#   circ - its distance from the body moves only by what the moons do: the
#          largest change over the samples, over the largest excursion the
#          field's ABSENCE would give at a sample, delta r (1 - cos M)
#          (check_ring_seams' theory: without the field it starts at the
#          pericentre of an orbit of eccentricity delta);
#   mm   - it sweeps its circular orbit's n t about the body, n = sqrt(G M
#          / r^3 (1 + delta)): the angle swept over n t, less 1. Kepler's n,
#          without J2 and J4, misses by 2.2e-3 to 2.7e-3 on the gate's ring
#          (MEASURED); so mm resolves J2, and not J4's share (about 4e-5);
#   and the energy, the zonal potential included, over the run.
# What the bounds stand on, MEASURED on the full tier's 3-wave ring (round
# 5, P2, at 7dec985, where a fixed 1 km bound on the change failed): circ
# at most 1.43e-3 in case A, from p0000159, 679 km from Pandora at a
# sample, which moved 1.76 km (and p0000131, 1,911 km from Prometheus,
# 1.46 km; every other particle 0.26 km at most); 3.4e-4 in B, and 2.34e-3
# in C's waves but the flyby's; |mm| at most 9e-6; the energy 6.5e-15.
# The field's absence gives circ about 1 and mm about -2 delta, -9e-3:
# part 5's control runs it, and both must catch it.
# circ reads the samples, so it holds a run whose samples are at most
# GAP_MAX radians of the orbit apart: their largest theory excursion is then
# at least (1 + cos 1) / 2, 0.77, of the run's. mm tracks each particle's phase
# from sample to sample, and so holds any run in which a particle stays
# within half a turn of its circular orbit between samples.
CIRC_BOUND, MM_BOUND, E_BOUND, GAP_MAX = 1e-2, 1e-4, 1e-13, 2.0


def ring_physics(text, prob, n_active, member=None):
    """For each system of a ring's record: the largest change of any test
    particle's distance from the oblate body (km), circ and mm at their
    worst and whose, the closest a massive body came to circ's worst at a
    sample, Kepler's n's range, the least angle swept, and |dE/E|."""
    zk, GM, R, J2, J4, names = ring_field(prob)
    out = {}
    systems = sorted({int(l.split()[1]) for l in text.splitlines() if l.startswith("system ")}) or [None]
    for s in systems:
        samples, _ = parse_samples(text, s)
        if not samples:
            continue
        nb = (len(samples[0][2]) - 4 - 2) // 6
        rows = []
        for _, _, v in samples:
            xs = [float(v[4 + 6 * b + c][0]) for b in range(nb) for c in range(3)]
            rows.append((float(v[0][0]), xs, float(v[3][0])))
        nm = names[member if member is not None else (s or 0)]
        t0, tend = rows[0][0], rows[-1][0] - rows[0][0]
        res = {"dr": 0.0, "circ": 0.0, "circ_who": "", "mm": 0.0, "mm_who": "", "kepler": [math.inf, -math.inf],
               "swept": math.inf, "near": ("", math.inf), "t": tend, "gap": 0.0}
        for b in range(n_active, nb):
            r0 = None
            dr, th, ang, near = 0.0, 0.0, 0.0, ("", math.inf)
            for t, xs, _ in rows:
                p = [xs[3 * b + c] - xs[3 * zk + c] for c in range(3)]
                r = math.sqrt(sum(c * c for c in p))
                phi = math.atan2(p[1], p[0])          # about the oblate body's pole, the z axis
                if r0 is None:
                    r0 = r
                    q = (R / r0) ** 2
                    delta = 1.5 * J2 * q - 15.0 / 8.0 * J4 * q * q
                    nk = math.sqrt(GM / r0 ** 3)
                    n = nk * math.sqrt(1.0 + delta)
                else:
                    # the angle swept since the last sample: n dt, and what
                    # the sample says beyond it, within half a turn - so the
                    # samples may be any distance apart that leaves the
                    # particle within half a turn of its circular orbit
                    adv = n * (t - tp)
                    ang += adv + ((phi - php - adv + math.pi) % (2.0 * math.pi) - math.pi)
                    res["gap"] = max(res["gap"], adv)
                tp, php = t, phi
                dr = max(dr, abs(r - r0))
                th = max(th, delta * r0 * (1.0 - math.cos(nk * (t - t0))))
                for m in range(n_active):
                    if m != zk:
                        d = math.dist(xs[3 * b:3 * b + 3], xs[3 * m:3 * m + 3])
                        if d < near[1]:
                            near = (nm[m], d)
            who = nm[b] if b < len(nm) else str(b)
            circ = dr / th if th > 0 else math.inf
            mm = ang / (n * tend) - 1.0 if tend > 0 else math.inf
            kep = ang / (nk * tend) - 1.0 if tend > 0 else math.inf
            res["dr"] = max(res["dr"], dr)
            if circ >= res["circ"]:
                res["circ"], res["circ_who"], res["near"] = circ, who, near
            if abs(mm) >= abs(res["mm"]):
                res["mm"], res["mm_who"] = mm, who
            res["kepler"] = [min(res["kepler"][0], kep), max(res["kepler"][1], kep)]
            res["swept"] = min(res["swept"], ang)
        e0, e1 = rows[0][2], rows[-1][2]
        res["dE"] = abs(e1 - e0) / abs(e0) if e0 else 0.0
        out[s if s is not None else 0] = res
    return out


def physics_verdict(ph, skip=()):
    """circ, mm and the energy at their worst over a record's systems (less
    those in skip), each against its bound: (ok, text, the criteria that
    refuse it, by name)."""
    sel = [v for s, v in sorted(ph.items()) if s not in skip]
    w = max(sel, key=lambda v: v["circ"])
    m = max(sel, key=lambda v: abs(v["mm"]))
    de = max(v["dE"] for v in sel)
    klo, khi = min(v["kepler"][0] for v in sel), max(v["kepler"][1] for v in sel)
    swept = min(v["swept"] for v in sel)
    gap = max(v["gap"] for v in sel)
    refused = [n for n, bad in (("samples", gap > GAP_MAX), ("circ", not w["circ"] <= CIRC_BOUND),
                                ("mm", not abs(m["mm"]) <= MM_BOUND), ("energy", not de <= E_BOUND),
                                ("swept", not swept > 0.0)) if bad]
    ok = not refused
    if gap <= GAP_MAX:
        circ = ("every test particle's distance from Saturn moved %.4f km at most, %.2e of the largest excursion J2 "
                "and J4's absence would give, delta r (1 - cos M) (the bound is %.0e; the worst, %s, %.0f km from %s "
                "at a sample)" % (max(v["dr"] for v in sel), w["circ"], CIRC_BOUND, w["circ_who"], w["near"][1],
                                  w["near"][0]))
    else:
        circ = ("the distance from Saturn NOT HELD: the samples are %.2f rad of an orbit apart, more than the %.0f "
                "it reads (it moved %.4f km at most at the samples)" % (gap, GAP_MAX, max(v["dr"] for v in sel)))
    text = ("%s; each swept its circular orbit's n t in that field to %.1e (%s; the bound is %.0e; Kepler's n "
            "misses by %.1e to %.1e), at least %.3f rad; the energy moved %.2e of itself (the bound is %.0e)"
            % (circ, m["mm"], m["mm_who"], MM_BOUND, klo, khi, swept, de, E_BOUND))
    return ok, text, refused


# ---- compare_run ----------------------------------------------------------------
def compare(record, problem, cft, E, keep=None):
    """compare_run on a record, and THE COUNT RULE on what it says
    (hold_counts()): every compare_run run of this gate comes through here."""
    cmd = [sys.executable, os.path.join(here, "compare_run.py"), record, "--problem", problem, "--format", "fp64",
           "--arith", "fma", "--exe", cft, "--rerun-engine", "loop", "--strata", str(max(1, E))]
    if keep:
        cmd += ["--keep", keep]
    rc, out, err = run(cmd)
    hold_counts(record, out + err)
    return rc, out + err


def record_counts(text):
    """The count rule's own reading of a record, an ensemble or one system:
    each system's sample lines and `# body` lines, counted here, and the
    widths those make from the `# columns:` words (the scalars after the
    step, the per-body fields, the exact-time pair) - a member's line over
    its bodies, a particle's replay line over the `# active` count's
    massive bodies and the particle. Returns (whether it is an ensemble,
    {system: sample lines}, {system: a member line's width}, a particle
    line's width or None)."""
    rows = text.splitlines()
    ens = rows[:1] == ["# cft-rebound ias15 ensemble record v1"]
    words = next((l for l in rows if l.startswith("# columns:")), "# columns:").split(":", 1)[1].split()

    def between(a, b):
        return words[words.index(a) + 1:words.index(b)] if a in words and b in words else []
    nsc, nper = len(between("step", "then")), len(between("body", ";"))
    npair = len(words[words.index("pair") + 1:]) if "pair" in words else 0
    act = re.search(r"^# active (\d+)", text, re.M)
    samples, bodies, cur = {}, {}, None if ens else 0
    for l in rows:
        t = l.split()
        if ens and t[:1] == ["system"] and len(t) > 2 and t[1].isdigit() and t[2] == "sample":
            samples[int(t[1])] = samples.get(int(t[1]), 0) + 1
        elif not ens and t[:1] == ["sample"]:
            samples[0] = samples.get(0, 0) + 1
        elif ens and t[:2] == ["#", "system"] and len(t) > 3 and t[2].isdigit() and not t[3].startswith("steps_done="):
            cur = int(t[2])                             # a member's header: its body lines follow
        elif t[:2] == ["#", "body"] and len(t) > 5 and t[2].isdigit() and t[4] == "m=" and cur is not None:
            bodies[cur] = bodies.get(cur, 0) + 1
    return (ens, samples, {s: nsc + n * nper + npair for s, n in bodies.items()},
            nsc + (int(act.group(1)) + 1) * nper + npair if act else None)


def hold_counts(record, out):
    """THE COUNT RULE: every IDENTICAL member line and particle line of
    compare_run's output must carry its counts, "N samples, M values" - N
    the record's own sample lines for that member, M that many lines at the
    line's width - both from the record (record_counts()), never from
    compare_run's output. A line without them, or with others, FAILs by
    name. A compare_run that compares fewer lines or values than it reports
    IDENTICAL - a sample line skipped in the middle, a loop that stops after
    four - is held here on every record, clean or planted."""
    name = os.path.basename(record)
    try:
        text = open(record, encoding="utf-8", errors="replace").read()
    except OSError as e:
        return verdict(False, "compare_run's counts on %s: the record does not read: %s" % (name, e))
    ens, samples, mwidth, pwidth = record_counts(text)
    bad, held = [], {"member": [], "particle": []}
    for l in out.splitlines():
        m = re.match(r"^member (\d+) \(([^)]*)\): IDENTICAL(.*)$", l)
        p = re.match(r"^  member (\d+): particle (\S+) \(body (\d+), [^)]*\): .*held to the record: IDENTICAL(.*)$", l)
        if not (m or p):
            continue
        k = int((m or p).group(1))
        s = k if ens else 0                             # a one-system record's member is its one system
        who = "member %d" % k if m else "member %d's particle %s (body %s)" % (k, p.group(2), p.group(3))
        c = re.match(r"^: (\d+) samples, (\d+) values", m.group(3) if m else p.group(4))
        if not c:
            bad.append("%s is IDENTICAL with no counts: %r" % (who, l.strip()[:200]))
            continue
        width = mwidth.get(s) if m else pwidth
        want = (samples.get(s), samples.get(s) * width if samples.get(s) is not None and width else None)
        got = (int(c.group(1)), int(c.group(2)))
        held["member" if m else "particle"].append((want[0], width))
        if got != want:
            bad.append("%s says %d samples, %d values, where the record's %s sample lines of member %d at %s values a "
                       "line make %s" % (who, got[0], got[1], want[0], k, width, want[1]))
    shape = "; ".join("%d %s line(s) of %s" % (len(v), kind, ", ".join(
        "%s lines x %s" % x for x in sorted(set(v), key=str))) for kind, v in held.items() if v) or "no IDENTICAL line"
    return verdict(not bad, "compare_run's counts on %s: every IDENTICAL line carries its record's own sample lines "
                   "and that many lines of values (%s)%s" % (name, shape, "" if not bad else ": NOT SO: " + "; ".join(bad)))


def compare_summary(out):
    members = re.findall(r"^member (\d+) \(([^)]*)\): (IDENTICAL|FAIL)", out, re.M)
    parts = re.findall(r"^  member \d+: particle (\S+) .*?: (IDENTICAL|FAIL)", out, re.M)
    res = re.search(r"^RESULT: (\w+)", out, re.M)
    return members, parts, res.group(1) if res else "none"


def particle_lines(out):
    """Each particle compare_run replayed, from its own line: (member, body,
    the massive bodies its replay carries, IDENTICAL or FAIL, the line). A
    line that says neither is a FAIL."""
    found = []
    for m in re.finditer(r"^  member (\d+): particle .*? \(body (\d+), [^)]*\): (.*)$", out, re.M):
        nact = re.search(r"replayed alone with the member's (\d+) massive bodies", m.group(3))
        said = re.search(r"held to the record: (IDENTICAL|FAIL)", m.group(3))
        found.append((int(m.group(1)), int(m.group(2)), int(nact.group(1)) if nact else None,
                      said.group(1) if said else "FAIL", m.group(0).strip()))
    return found


def particle_plan(prob, E):
    """How many particles compare_run's plan replays for a record of `prob`
    with every one of its E members rerun: two a member (its least closest
    approach and one by the seed), one if it has one test particle, none
    without an `active` line. Read from the problem file, not from
    compare_run."""
    active, bodies, systems = None, 0, 0
    for l in open(prob):
        t = l.split()
        if t[:1] == ["active"]:
            active = int(t[1])
        elif t[:1] == ["body"]:
            bodies += 1
        elif t[:1] == ["system"]:
            systems += 1
    if active is None:
        return 0
    n = bodies // max(1, systems)
    return E * min(2, max(0, n - active))


def identity(text):
    line = next((l for l in text.splitlines() if l.startswith("# identity ")), "")
    return dict(kv.split("=", 1) for kv in line.split()[2:] if "=" in kv), line


def attempts_same(mine_a, mine_s, port_a, port_s):
    """A member's attempts record and corrector schedule against the port's,
    line for line."""
    return mine_a == port_a and mine_s == port_s


class Cols:
    """A sample line's tokens, from the record's own `# columns:` line:
    [system s] sample k step, the scalars, six a body, `|`, the pair."""

    def __init__(self, text):
        line = next(l for l in text.splitlines() if l.startswith("# columns:"))
        words = line.split(":", 1)[1].split()
        self.lead = 3 if words[0] == "system" else 1        # "system s" before "sample"; the word "sample"
        self.step_named = "step" in words
        step = words.index("step")
        self.head = words[step + 1:words.index("then")]
        self.body = words[words.index("body") + 1:words.index(";")]
        self.pair = words[words.index("pair") + 1:]
        self.n = int(re.search(r"\bN=(\d+)", text).group(1))
        self.step_tok = self.lead + 1                       # sample's index, then the step

    def token(self, col, body=None):
        base = self.step_tok + 1
        if body is None and col in self.head:
            return base + self.head.index(col)
        if body is None and col in self.pair:
            return base + len(self.head) + self.n * len(self.body) + 1 + self.pair.index(col)
        return base + len(self.head) + body * len(self.body) + self.body.index(col)


def flip(tok):
    """One hex digit planted: the significand's last digit, xor 1."""
    mant = tok.split("p")[0]
    return mant[:-1] + "%x" % (int(mant[-1], 16) ^ 1) + tok[len(mant):]


def record_classes(text):
    """The plant classes a record carries, read from the record itself: from
    its `# columns:` line the schedule (the fields after the step, and the
    exact-time pair), a massive body's per-body columns, a sampled
    particle's own per-body columns and the step field; from its trailer the
    counter class, by its own keys. Returns (the sample-line classes, each
    (name, columns); the counter class (name, columns); the members; the
    active count)."""
    cols = Cols(text)
    rows = text.splitlines()
    trails = [l for l in rows if re.match(r"^# system \d+ steps_done=", l)]
    counters = [kv.split("=", 1)[0] for kv in trails[0].split()[3:] if "=" in kv] if trails else []
    m = re.search(r"^# active (\d+)", text, re.M)
    classes = [("schedule", list(cols.head) + list(cols.pair)), ("massive", list(cols.body)),
               ("particle", list(cols.body))]
    if cols.step_named:
        classes.append(("step", ["step"]))
    return classes, ("counter", counters), len(trails), int(m.group(1)) if m else 0


def plants(text, clean):
    """The plants, derived from the record (record_classes()) and its clean
    compare_run (which particles each member's replays are): in every
    member, each sample-line class on its first sampled line and on its
    last, in turn, and the counter class, the columns of each class dealt
    out across the members so that each is planted at least once. Then the
    copies: one plant a member a copy, and each member left out of one copy
    of its own, in turn. Then one copy more, after those and leaving them as
    they were: the last massive body in every member, its columns dealt
    from the last back and its lines first, last, first, so that a loop over
    the massive bodies that stops one short is held too. Then two more, the
    sample loops' first line: sample 0 in every member, a schedule column
    (the line's first, the last before the bodies, the pair's last) and
    then its step, so that a loop over the sample lines that starts one late
    is held too. Each plant is (member, class, column, body, line: 0 the
    first sampled line, -1 the last, "initial" sample 0, None the
    trailer)."""
    classes, (_, counters), E, nact = record_classes(text)
    parts = particle_lines(clean)

    def pbody(w, why):
        got = [q[1] for q in parts if q[0] == w and why in q[4]]
        return got[0] if got else "missing"
    per = {}
    for w in range(E):
        mine = []
        for cls, columns in classes:
            n = max(2, -(-len(columns) // E))          # each member's share, first and last lines in turn
            for j in range(n):
                k = w * n + j
                at = 0 if j % 2 == 0 else -1
                body = None
                if cls == "massive":
                    body = k % max(1, nact)            # a massive body: one the replays carry
                elif cls == "particle":
                    body = pbody(w, "by the seed" if at == 0 else "its least closest approach")
                mine.append((w, cls, columns[k % len(columns)], body, at))
        n = max(1, -(-len(counters) // E)) if counters else 0
        for j in range(n):
            mine.append((w, "counter", counters[(w * n + j) % len(counters)], None, None))
        per[w] = mine
    C = max([len(v) for v in per.values()] + [0]) + 1
    left = {C - E + w: w for w in range(E)}            # copy -> the member it leaves out
    queues = {w: list(per[w]) for w in per}
    copies = []
    for k in range(C):
        copies.append([queues[w].pop(0) for w in range(E) if left.get(k) != w and queues[w]])
    # the last massive body, in every member: the dealing above reaches
    # bodies 0 to 5 of a ring's seven and never the last
    massive = dict(classes).get("massive", [])
    if nact and massive:
        copies.append([(w, "massive", massive[(len(massive) - 1 - w) % len(massive)], nact - 1,
                        0 if w % 2 == 0 else -1) for w in range(E)])
    # sample 0, in every member: the sample loops' first line, which the
    # plants above never touch. compare_run's hold_initial() holds its bodies
    # against the problem file (a plant there refuses the whole run) and
    # scan() its step's place; its schedule columns, which the member's and
    # the particle's loops both compare, nothing else holds
    schedule = dict(classes).get("schedule", [])
    if schedule:
        pick = [0, len(schedule) // 2, len(schedule) - 1]
        copies.append([(w, "schedule", schedule[pick[w % 3]], None, "initial") for w in range(E)])
    if "step" in dict(classes):
        copies.append([(w, "step", "step", None, "initial") for w in range(E)])
    return copies


def own_columns(text):
    """The coverage verdict's own reading of a record, apart from Cols and
    record_classes(): the `# columns:` words (the step field, the fields
    after it, the per-body fields, the exact-time pair), the `# active`
    count and its bodies a system, each member's body lines (index, name
    and m, from the `# body` lines under its `# system` line), each
    member's sampled lines' indices and each member's trailer keys."""
    rows = text.splitlines()
    words = next((l for l in rows if l.startswith("# columns:")), "# columns:").split(":", 1)[1].split()
    def between(a, b):
        return words[words.index(a) + 1:words.index(b)] if a in words and b in words else []
    scalars = between("step", "then")
    per = between("body", ";")
    pair = words[words.index("pair") + 1:] if "pair" in words else []
    act = re.search(r"^# active (\d+)", text, re.M)
    of = re.search(r"^# active \d+ of (\d+) bodies", text, re.M)
    samples, keys, bodies, cur = {}, {}, {}, None
    for l in rows:
        t = l.split()
        if t[:1] == ["system"] and len(t) > 4 and t[2] == "sample":
            samples.setdefault(int(t[1]), []).append(int(t[3]))
        elif t[:2] == ["#", "system"] and len(t) > 3 and t[3].startswith("steps_done="):
            keys[int(t[2])] = [kv.split("=", 1)[0] for kv in t[3:] if "=" in kv]
        elif t[:2] == ["#", "system"] and len(t) > 2 and t[2].isdigit():
            cur = int(t[2])                             # a member's header: its body lines follow
        elif t[:2] == ["#", "body"] and len(t) > 5 and t[2].isdigit() and t[4] == "m=" and cur is not None:
            bodies.setdefault(cur, []).append((int(t[2]), t[3], t[5]))
    return {"step": "step" in words, "scalars": scalars, "per": per, "pair": pair,
            "active": int(act.group(1)) if act else None, "N": int(of.group(1)) if of else None,
            "bodies": bodies, "samples": samples, "keys": keys}


def measured_plants(clean, copy):
    """What a copy holds, measured against the clean record value by value:
    each difference as (member, where, column, body) - where is the sample's
    index on a sample line, "trailer" on a member's trailer and "total" on
    the record's own total; column is a `# columns:` word ("step" for the
    step field) or a trailer key; body is the body's index for a per-body
    column. And the lines that differ in any other way."""
    own = own_columns(clean)
    a, b = clean.splitlines(), copy.splitlines()
    nsc, nper = len(own["scalars"]), len(own["per"])
    found, other = [], []
    if len(a) != len(b):
        other.append("%d lines, where the clean record has %d" % (len(b), len(a)))
    for i, (x, y) in enumerate(zip(a, b)):
        if x == y:
            continue
        tx, ty = x.split(), y.split()
        if tx[:1] == ["system"] and len(tx) == len(ty) and tx[:4] == ty[:4] and len(tx) > 4 and tx[2] == "sample":
            w, k = int(tx[1]), int(tx[3])
            bar = tx.index("|")
            for j, (u, v) in enumerate(zip(tx, ty)):
                if u == v:
                    continue
                if j == 4:
                    found.append((w, k, "step", None))
                elif 5 <= j < 5 + nsc:
                    found.append((w, k, own["scalars"][j - 5], None))
                elif 5 + nsc <= j < bar and nper:
                    body, f = divmod(j - 5 - nsc, nper)
                    found.append((w, k, own["per"][f], body))
                elif j > bar and j - bar - 1 < len(own["pair"]):
                    found.append((w, k, own["pair"][j - bar - 1], None))
                else:
                    other.append("line %d, field %d" % (i + 1, j + 1))
        elif tx[:2] == ty[:2] and (tx[:2] == ["#", "system"] or x.startswith("# steps_done=")) and len(tx) == len(ty):
            w = int(tx[2]) if tx[1] == "system" else None
            for u, v in zip(tx, ty):
                if u != v:
                    ku, kv = u.split("=", 1)[0], v.split("=", 1)[0]
                    if ku != kv or "=" not in u:
                        other.append("line %d, %r for %r" % (i + 1, v, u))
                    else:
                        found.append((w, "trailer" if w is not None else "total", ku, None))
        else:
            other.append("line %d" % (i + 1))
    return found, other


def hold_plants(work, tag, text, clean, prob, cft):
    """THE PLANTS (part 5): copies of an ensemble record of three members,
    one value planted a member a copy, each held to what compare_run must
    say of it; then one coverage verdict, from the plants actually made,
    against the classes the record carries."""
    copies = plants(text, clean)
    rows = text.splitlines()
    cols = Cols(text)
    sampled = {w: [i for i, l in enumerate(rows) if l.startswith("system %d sample " % w)][1:] for w in range(3)}
    initial = {w: next((i for i, l in enumerate(rows) if l.startswith("system %d sample 0 " % w)), None) for w in range(3)}
    trail = {w: next(i for i, l in enumerate(rows) if l.startswith("# system %d steps_done=" % w)) for w in range(3)}
    total = next(i for i, l in enumerate(rows) if l.startswith("# steps_done="))
    # each member's first and last sampled lines, by their sample indices
    # (past the initial sample 0), and its sample 0, read here apart from
    # `sampled` and `initial`: the line a plan names is held to these, not
    # to the line the planting chose
    own = own_columns(text)
    ends = {}
    for w, ks in own["samples"].items():
        zero = 0 if 0 in ks else None
        ks = sorted(k for k in ks if k >= 1)
        ends[w] = (ks[0] if ks else None, ks[-1] if ks else None, zero)

    def line_of(w, at):
        """The sample index the plan's line names: first, last or sample 0."""
        return ends.get(w, (None, None, None))[2 if at == "initial" else 0 if at == 0 else 1]
    measured = []                                       # (copy, member, where, column, body), measured
    left_out = set()                                    # members held IDENTICAL beside another member's plant
    for n, copy in enumerate(copies, 1):
        mut = list(rows)
        made, planned = [], []
        for w, cls, col, body, at in copy:
            if body == "missing":
                # the clean compare_run named no such particle of member w
                verdict(False, "%s plant %d.%d: member %d, %s of its %s particle: compare_run's clean run replayed no "
                        "such particle to plant in" % (tag, n, w, w, col, "seeded" if at == 0 else "nearest"))
                continue
            if at == "initial" and initial.get(w) is None:
                verdict(False, "%s plant %d.%d: member %d, %s on sample 0: the record has no sample 0 line of member %d "
                        "to plant in" % (tag, n, w, w, col, w))
                continue
            if cls in ("schedule", "massive", "particle"):
                i = initial[w] if at == "initial" else sampled[w][at]
                toks = mut[i].split()
                t = cols.token(col, body)
                old, new = toks[t], flip(toks[t])
                toks[t] = new
                mut[i] = " ".join(toks)
                label = ("the exact-time pair's %s" % col if col in cols.pair else col) if body is None else \
                    "%s of body %d" % (col, body)
                where = r"record line %d \(system %d sample \d+, step \d+\): %s(?: \([^)]*\))?: record " % (
                    i + 1, w, re.escape(label))
                mreg = r"^member %d \(\S+\): FAIL: first differing line: %s" % (w, where)
                preg = r"held to the record: FAIL: " + where
                # a replay carries the schedule, the member's massive bodies
                # (as many as compare_run's line says) and its own body
                carries = (lambda q, body=body: body is None or (q[2] is not None and (body < q[2] or body == q[1])))
                desc = "%s, %s on line %d (%s to %s)" % (cls, label, i + 1, old, new)
                planned.append((w, line_of(w, at), col, body))
            elif cls == "step":
                i = initial[w] if at == "initial" else sampled[w][at]
                toks = mut[i].split()
                t = cols.step_tok
                old, new = toks[t], str(int(toks[t]) + 1)
                toks[t] = new
                mut[i] = " ".join(toks)
                mreg = (r"^member %d \(\S+\): FAIL: incomplete in the record: .*line %d is sample \d+ at step %s, where "
                        r"its place makes it sample \d+ at step %s" % (w, i + 1, new, old))
                preg, carries = None, None
                desc = "step, the step field on line %d (%s to %s)" % (i + 1, old, new)
                planned.append((w, line_of(w, at), "step", None))
            else:
                i = trail[w]
                toks = mut[i].split()
                t = next(j for j, x in enumerate(toks) if x.startswith(col + "="))
                old = toks[t].split("=", 1)[1]
                new = (old[:-1] + str((int(old[-1]) + 1) % 10)) if "." in old else str(int(old) + 1)
                toks[t] = "%s=%s" % (col, new)
                mut[i] = " ".join(toks)
                if col == "steps_rejected":             # the record's total with it, as a producer's would be
                    tt = mut[total].split()
                    j = next(j for j, x in enumerate(tt) if x.startswith("steps_rejected="))
                    tt[j] = "steps_rejected=%d" % (int(tt[j].split("=")[1]) + 1)
                    mut[total] = " ".join(tt)
                if col == "steps_done":
                    mreg = (r"^member %d \(\S+\): FAIL: incomplete in the record: .*its trailer \(line %d\) says "
                            r"steps_done=%s" % (w, i + 1, new))
                    preg, carries = None, None
                else:
                    mreg = r"^member %d \(\S+\): FAIL: trailer %s is %s in the record \(line %d\), and %s here" % (
                        w, col, re.escape(new), i + 1, re.escape(old))
                    preg = r"held to the record: FAIL: trailer %s is %s in the record, and %s in the replay" % (
                        col, re.escape(new), re.escape(old))
                    carries = lambda q: True
                desc = "counter, the trailer's %s on line %d (%s to %s%s)" % (
                    col, i + 1, old, new, ", the total with it" if col == "steps_rejected" else "")
                planned.append((w, "trailer", col, None))
                if col == "steps_rejected":
                    planned.append((None, "total", "steps_rejected", None))
            made.append((w, cls, desc, mreg, preg, carries))
        # what the copy holds, measured against the clean record value by
        # value: exactly its planned values, or it is refused by name
        meas, odd = measured_plants(text, "\n".join(mut))
        lost = sorted(set(planned) - set(meas), key=str)
        extra = sorted(set(meas) - set(planned), key=str)
        verdict(meas and not odd and not lost and not extra,
                "%s copy %d holds exactly its %d planned value(s), measured against the clean record: %s%s" % (
                    tag, n, len(planned), "; ".join("member %s %s %s%s" % (
                        m[0], "sample %d" % m[1] if isinstance(m[1], int) else m[1], m[2],
                        "" if m[3] is None else " of body %d" % m[3]) for m in sorted(meas, key=str)) or "NOTHING",
                    "" if (meas and not odd and not lost and not extra) else
                    "; NOT SO: planned and not in the copy: %s; in the copy and not planned: %s; other: %s" % (
                        lost or "none", extra or "none", odd or "none")))
        measured.extend((n,) + m for m in meas)
        path = os.path.join(work, "%s_plants_%d.rec" % (tag, n))
        write(path, "\n".join(mut) + "\n")
        rc, out = compare(path, prob, cft, 3)
        said = {int(m.group(1)): m.group(2) for m in re.finditer(r"^member (\d+) \(\S+\): (IDENTICAL|FAIL)", out, re.M)}
        parts = particle_lines(out)
        planted = {m[0] for m in made}
        quiet = [u for u in range(3) if u not in planted]
        touched = {m[0] for m in meas if m[0] is not None}
        for u in range(3):
            # left out, measured: nothing of u's in the copy, another member's
            # value in it, and u held IDENTICAL with its two particles
            if u not in touched and touched - {u} and said.get(u) == "IDENTICAL" and \
                    [q[3] for q in parts if q[0] == u] == ["IDENTICAL", "IDENTICAL"]:
                left_out.add(u)
        # a member a copy leaves alone: IDENTICAL, its two particles too
        still = all(said.get(u) == "IDENTICAL" and len([q for q in parts if q[0] == u]) == 2 and
                    all(q[3] == "IDENTICAL" for q in parts if q[0] == u) for u in quiet)
        for w, cls, desc, mreg, preg, carries in made:
            mine = [q for q in parts if q[0] == w]
            named = re.search(mreg, out, re.M) is not None
            if preg is None:
                # a member whose record is incomplete is not rerun, so none of
                # its particles is replayed
                pok, ptext = not mine, "none replayed, as for any member incomplete in the record"
            else:
                held = [q for q in mine if carries(q)]
                right = [q for q in mine if (re.search(preg, q[4]) if carries(q) else q[3] == "IDENTICAL")]
                pok = len(mine) == 2 and len(right) == len(mine)
                ptext = "%d of %d carry it and FAIL naming it, the rest IDENTICAL: %d of %d as they must be" % (
                    len(held), len(mine), len(right), len(mine))
            ok = rc == 1 and "\nRESULT: FAIL" in "\n" + out and named and pok and still
            verdict(ok, "%s plant %d.%d: member %d, %s: member %d FAILs naming it (%s); its particles: %s; %s" % (
                tag, n, w, w, desc, w, "yes" if named else "NO", ptext,
                ("member(s) %s IDENTICAL, their particles too" % ", ".join(map(str, quiet)) if still else
                 "member(s) %s NOT all IDENTICAL" % ", ".join(map(str, quiet))) if quiet else
                "every member of this copy planted, each FAIL its own"))
            if not ok:
                for l in out.splitlines():
                    if l.startswith(("member %d " % w, "  member %d: particle" % w, "RESULT")):
                        print("      " + l[:300])
    coverage(tag, text, clean, measured, left_out)


def coverage(tag, text, clean, measured, left_out):
    """THE COVERAGE, part 5's closing verdict: from what the copies
    measurably hold (measured_plants(), each value as (copy, member, where,
    column, body)) and the members measurably left out, against classes
    read here apart from record_classes(): own_columns()' reading of the
    `# columns:` words, of each member's trailer keys, of the `# active`
    count and of each member's `# body` lines, and COUNTERS. Every class in
    every member - a sample-line class on the member's first sampled line
    and on its last, found here and required to differ; the particle class
    only on a particle the clean compare_run replays, and each such particle
    planted on its own body - every massive body at least once and the last
    in every member, sample 0 in every member (a schedule column and its
    step), every column at least once, and each member left out of a copy
    that planted another member, held IDENTICAL with its particles there.
    record_classes(), which the plan is dealt from, must agree. Each gap by
    name."""
    own = own_columns(text)
    members = sorted(own["samples"])
    nact = own["active"]
    replayed = {}                                       # member -> the bodies of the particles compare_run replays
    for q in particle_lines(clean):
        replayed.setdefault(q[0], set()).add(q[1])
    want = [("schedule", own["scalars"] + own["pair"]), ("massive", own["per"]), ("particle", own["per"])]
    if own["step"]:
        want.append(("step", ["step"]))
    counters = list(COUNTERS)
    gaps = []
    rc_classes, rc_counter, rc_E, rc_nact = record_classes(text)
    if [(c, list(cl)) for c, cl in rc_classes] != [(c, list(cl)) for c, cl in want]:
        gaps.append("record_classes() gives the classes %s, where the record carries %s" % (
            "; ".join("%s (%s)" % (c, " ".join(cl)) for c, cl in rc_classes),
            "; ".join("%s (%s)" % (c, " ".join(cl)) for c, cl in want)))
    # the counters as sets of keys: a trailer's own order is not COUNTERS'
    if sorted(rc_counter[1]) != sorted(counters):
        gaps.append("record_classes() gives the counters %s, where COUNTERS names %s (order aside)" % (
            " ".join(rc_counter[1]) or "none", " ".join(counters)))
    if (rc_E, rc_nact) != (len(members), nact):
        gaps.append("record_classes() gives %s members and active %s, where the record has %d and %s" % (
            rc_E, rc_nact, len(members), nact))
    for w in members:
        if sorted(own["keys"].get(w, [])) != sorted(counters):
            gaps.append("member %d's trailer keys are %s, where COUNTERS names %s (order aside)" % (
                w, " ".join(own["keys"].get(w, [])) or "none", " ".join(counters)))
    # the massive bodies, from the record's own lines: the `# active` count,
    # and each member's `# body` lines, which must list its bodies a system
    # in order, with m nonzero on exactly the bodies below the active count
    massive = list(range(nact)) if nact else []
    names = {}
    if not massive:
        gaps.append("no massive body: the record has no `# active` count")
    for w in members:
        bl = own["bodies"].get(w, [])
        if own["N"] is None or [b[0] for b in bl] != list(range(own["N"])):
            gaps.append("member %d's body lines are %d, not the %s bodies a system its `# active` line counts" % (
                w, len(bl), own["N"]))
            continue
        try:
            heavy = [b[0] for b in bl if float.fromhex(b[2]) != 0]
        except ValueError:
            heavy = None
        if heavy != massive:
            gaps.append("member %d's body lines give m to bodies %s, where the active count makes bodies %s massive" % (
                w, " ".join(map(str, heavy)) if heavy is not None else "(an m that does not read)",
                " ".join(map(str, massive)) or "none"))
        names[w] = {b[0]: b[1] for b in bl}

    def named(b, w=None):
        """A body's index and its name from the body lines (member w's, or the first member's)."""
        nm = names.get(w if w in names else min(names) if names else None, {}).get(b)
        return "%d (%s)" % (b, nm) if nm else "%d" % b

    def kind(m):
        """A measured difference's class, read here: a per-body column is
        massive below the active count, and particle only on a particle the
        clean compare_run replays for that member."""
        if m[2] == "trailer":
            return "counter" if m[3] in counters else None
        if not isinstance(m[2], int):
            return None
        if m[3] == "step":
            return "step"
        if m[3] in own["scalars"] or m[3] in own["pair"]:
            return "schedule"
        if m[3] in own["per"] and m[4] is not None and nact is not None:
            if m[4] < nact:
                return "massive"
            return "particle" if m[4] in replayed.get(m[1], ()) else None
        return None
    have = [(m[1], kind(m), m[2], m[3], m[4]) for m in measured]    # (member, class, where, column, body)
    lines = {}
    for w in members:
        ks = sorted(k for k in own["samples"][w] if k >= 1)
        if len(ks) < 2 or ks[0] == ks[-1]:
            gaps.append("member %d has no two sampled lines to plant first and last on (%s)" % (w, ks))
            continue
        lines[w] = (ks[0], ks[-1])
        for cls, _ in want:
            for k, which in ((ks[0], "first"), (ks[-1], "last")):
                if not any(h[0] == w and h[1] == cls and h[2] == k for h in have):
                    gaps.append("class %s not planted in member %d on its %s sampled line (sample %d)" % (
                        cls, w, which, k))
        if not any(h[0] == w and h[1] == "counter" for h in have):
            gaps.append("class counter not planted in member %d" % w)
        if not replayed.get(w):
            gaps.append("member %d has no particle the clean compare_run replays" % w)
        for b in sorted(replayed.get(w, ())):
            if not any(h[0] == w and h[1] == "particle" and h[4] == b for h in have):
                gaps.append("member %d's replayed particle, body %d, never planted on its own body" % (w, b))
    for cls, columns in want + [("counter", counters)]:
        for col in columns:
            if not any(h[1] == cls and h[3] == col for h in have):
                gaps.append("column %s of class %s not planted in any member" % (col, cls))
    # every massive body at least once, and the last in every member: a loop
    # or slice over the massive bodies that stops one short is held only by
    # a plant on the last one
    for b in massive:
        if not any(h[1] == "massive" and h[4] == b for h in have):
            gaps.append("massive body %s not planted in any member" % named(b))
    lastm = {}                                          # member -> where its last massive body is planted
    for w in members:
        got = [h for h in have if h[0] == w and h[1] == "massive" and massive and h[4] == massive[-1]]
        if massive and not got:
            gaps.append("the last massive body, %s, not planted in member %d" % (named(massive[-1], w), w))
        elif got:
            lastm[w] = got[0]
    # sample 0, the sample loops' first line, in every member: a schedule
    # column, which only those loops compare (compare_run's hold_initial()
    # holds the line's bodies against the problem file), and its step, whose
    # place only compare_run's scan() holds; a loop over the sample lines
    # that starts one late is held only by a plant on sample 0
    zero = {}                                           # member -> its sample-0 values planted
    for w in members:
        if 0 not in own["samples"][w]:
            gaps.append("member %d has no sample 0 to plant" % w)
            continue
        got = [h for h in have if h[0] == w and h[2] == 0 and h[1] in ("schedule", "step")]
        if not any(h[1] == "schedule" for h in got):
            gaps.append("sample 0 of member %d: no schedule column planted on it" % w)
        if own["step"] and not any(h[1] == "step" for h in got):
            gaps.append("sample 0 of member %d: its step not planted" % w)
        zero[w] = [h[3] for h in got]
    for w in members:
        if w not in left_out:
            gaps.append("member %d never left out of a copy that planted another member and held it IDENTICAL with "
                        "its particles" % w)
    verdict(len(members) == 3 and not gaps,
            "%s plants' coverage, measured from the %d values the copies hold: the record carries members %s and "
            "the classes %s; each class planted in each member, a sample-line class on the member's first and last "
            "sampled lines (%s), the particle class on the particles compare_run replays, each on its own body "
            "(%s), every massive body of the active count and the body lines at least once (%s), the last in every "
            "member (%s), sample 0 in every member, a schedule column and its step (%s), every column at least once, "
            "record_classes() agreeing, and each member left out of a copy that planted another, held IDENTICAL with "
            "its particles (%s)%s" % (
                tag, len(measured), ", ".join(map(str, members)),
                "; ".join("%s (%s)" % (c, " ".join(cl)) for c, cl in want + [("counter", counters)]),
                ", ".join("member %d: samples %d and %d" % ((w,) + lines[w]) for w in sorted(lines)),
                ", ".join("member %d: bodies %s" % (w, " ".join(map(str, sorted(replayed[w]))))
                          for w in sorted(replayed)) or "none",
                " ".join(map(str, sorted({h[4] for h in have if h[1] == "massive"}))) or "none",
                ", ".join("member %d: %s of body %s on sample %d" % (w, lastm[w][3], named(lastm[w][4], w), lastm[w][2])
                          for w in sorted(lastm)) or "none",
                ", ".join("member %d: %s" % (w, " and ".join(zero[w]) or "nothing") for w in sorted(zero)) or "none",
                ", ".join(map(str, sorted(left_out))) or "none",
                "" if not gaps else ": NOT SO: " + "; ".join(gaps)))


# ---- the gate ---------------------------------------------------------------------
def coincident(work, ring, heavy, cft, wave, dev):
    """Part 6's last case: two test particles of A's ring (`ring`, and F's
    `heavy`) at one position, through the port and this program (main()'s
    comment above the call says why)."""
    same = os.path.join(work, "ring_coincident.txt")
    coincident_test_particles(ring, same, 7)
    samem = os.path.join(work, "ring_coincident_massive.txt")
    coincident_test_particles(heavy, samem, 7)
    a = ["--dt", "600", "--steps", "4", "--sample", "2", "--quiet"]
    port = [cft, "--format", "fp64", "--arith", "fma", "--engine", "loop"]
    for what, prob, fname, bit in (("massless", same, "INVALID", 1), ("of mass 2^-20", samem, "DIVBYZERO", 2)):
        r1, o1, e1 = run(port + ["--problem", prob] + a)
        r2, o2, e2 = run([wave] + dev + ["--problem", prob] + a)
        m1 = re.search(r"raised 0x([0-9a-f]+)", e1)
        stop = "system 0 (w00000) stopped: div raised %s (0x%02x) in the energy" % (fname, bit)
        verdict(r1 == 3 and r2 == 3 and m1 is not None and int(m1.group(1), 16) & 0xf == bit and stop in e2 and
                not sample_lines(o1) and not sample_lines(o2),
                "two test particles at one position, %s (wave 0's bodies 7 and 8): both stop at sample 0, before any "
                "line, on %s: the port rc %d, \"%s\"; this program rc %d, \"%s\"" % (
                    what, fname, r1, m1.group(0) if m1 else e1.strip()[-80:], r2,
                    re.sub(r"; every flag.*", "", e2.strip())[:200]))
    r1, o1, e1 = run(port + ["--no-flag-abort", "--problem", same] + a)
    r2, o2, e2 = run([wave] + dev + ["--no-flag-abort", "--problem", same] + a)
    f1 = re.search(r"flags_seen=0x([0-9a-f]+)", o1)
    f2 = re.search(r"flags_raised=0x([0-9a-f]+)", o2)
    c1 = {s: {k: c.get(k) for k in COUNTERS} for s, c in trailers(o1)[0].items()}
    c2 = {s: {k: c.get(k) for k in COUNTERS} for s, c in trailers(o2)[0].items()}
    n = len(sample_lines(o1))
    verdict(r1 == 0 and r2 == 0 and n == 3 * 3 and sample_lines(o1) == sample_lines(o2) and len(c1) == 3 and c1 == c2
            and f1 is not None and f2 is not None and int(f1.group(1), 16) & 0xf == 0x3 and int(f2.group(1), 16) == 0x1,
            "two massless test particles at one position with --no-flag-abort: both run on, %d of %d sample lines and "
            "%d members' counters the same; the flag words differ as stated: the port's flags_seen=0x%s (the gravity "
            "pair it discards adds DIVBYZERO and INVALID), this program's flags_raised=0x%s (the energy's INVALID)"
            % (sum(1 for x, y in zip(sample_lines(o1), sample_lines(o2)) if x == y), n, len(c1),
               f1.group(1) if f1 else "?", f2.group(1) if f2 else "?"))


def define(path, name):
    """A #define's integer, read from the header that sets it (never typed
    here): a test that breaks when the definition moves is working."""
    m = re.search(r"^#\s*define\s+%s\s+(\d+)" % name, open(os.path.join(root, path)).read(), re.M)
    if not m:
        raise SystemExit("check_wave: no #define %s in %s" % (name, path))
    return int(m.group(1))


MISSING = object()        # a case's file that must not exist
TWIN_ONLY = ("--device gpu on a host build",)   # part 7's cases a GPU build does not run


def refusals(work, wave, dev, gpu):
    """PART 7 (round 6, G3; G3b): the cases, each a run that must end in one
    die()'s sentence, held to its exit status and its whole sentence on
    stderr with nothing on stdout - so nothing ran and no device was opened
    - and the flag stop, after the header; then the die map (die_map()),
    every die( call in the source held by a passing case or listed
    unreachable. These are the sentences the user documents quote. The
    bounds are read from the headers that set them: WAVE_MAXN
    (src/wave/wave_hd.h) and the body cap (include/cft_rebound_limits.h)."""
    maxn = define("src/wave/wave_hd.h", "WAVE_MAXN")
    cap = define("include/cft_rebound_limits.h", "CFT_REBOUND_MAX_BODIES")
    one = "G 0x1p+0\nbody a 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n" \
          "body b 0x1p-10 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n"
    two = one.split("\n", 1)[1]                         # the two body lines
    ba, bb = two.split("\n")[0] + "\n", two.split("\n")[1] + "\n"
    ens = "G 0x1p+0\nN 2\nsystem s0\n%ssystem s1\n%s" % (two, two)
    zl = "zonal 0 0x1p+0 0x1p-10 0x1p-12"
    many = lambda n: "G 0x1p+0\n" + "".join("body p%d 0x1p+0 0x1p+%d 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n" % (i, i % 900)
                                           for i in range(n))
    # the problem-word refusal's rule (src/wave/wave_main.cpp, problem_word())
    word = ("; a body, system or N line starts at its first character with the word and a space, and a system with no "
            "name is 'system' alone on its line")
    # (what, the problem file's text (None: no --problem; MISSING: a path with
    # no file), more arguments ("{P}" among them: the file goes there, not
    # after --problem), rc, the sentence; {P} is the file's path)
    cases = [
        ("--format fp128", one, ["--format", "fp128"], 3, "--format fp128: the wave kernel is the hardware's binary64 only "
         "(fp64); binary128 and binary256 need a divide and a square root inside a kernel, which this release does not "
         "have"),
        ("--arith rebound", one, ["--arith", "rebound"], 3,
         "--arith rebound: the wave kernel is the port's FMA form only (--arith fma)"),
        ("--cs augmented", one, ["--cs", "augmented"], 3,
         "--cs augmented: the wave kernel carries Kahan's add_cs only (--cs kahan)"),
        ("--adaptive-mode 1", one, ["--adaptive-mode", "1"], 3, "--adaptive-mode 1: the wave kernel is PRS23 only (2)"),
        ("--softening", one, ["--softening", "0x1p-10"], 3, "--softening: not built in the wave kernel"),
        ("--min-dt", one, ["--min-dt", "0x1p-10"], 3, "--min-dt: not built in the wave kernel"),
        ("--dt-file", one, ["--dt-file", "x"], 3, "--dt-file: not built in the wave kernel"),
        ("--engine", one, ["--engine", "program"], 3, "--engine: not built in the wave kernel"),
        ("an argument it does not have", one, ["--trace-pc", "1"], 3, "unknown argument --trace-pc"),
        ("--device cpu", one, ["--device", "cpu"], 3, "--device cpu: host or gpu"),
        ("--sample 0", one, ["--sample", "0"], 3, "--steps 1000 --sample 0"),
        ("--steps -1", one, ["--steps", "-1"], 3, "--steps -1 --sample 100"),
        ("--max-iter 0", one, ["--max-iter", "0"], 3, "--max-iter 0"),
        ("--pc-tol-shift -1", one, ["--pc-tol-shift", "-1"], 3, "--pc-tol-shift -1: negative"),
        ("--dt 1e", one, ["--dt", "1e"], 3, "cannot parse --dt '1e'"),
        ("--epsilon x", one, ["--epsilon", "x"], 3, "cannot parse --epsilon 'x'"),
        ("no --problem", None, [], 2, "usage: wave --problem FILE [--dt DT] [--epsilon EPS] [--steps N] [--sample K] "
         "[--member K] [--device host|gpu]"),
        ("%d bodies a system" % (maxn + 1), many(maxn + 1), [], 3, "N = %d bodies per system: this program's systems hold "
         "at most %d (WAVE_MAXN, one workgroup)" % (maxn + 1, maxn)),
        ("%d bodies a system" % (cap + 1), many(cap + 1), [], 3, "N = %d bodies per system is outside 1..%d; memory and "
         "time here grow as E*N^2 (README, \"Scope\")" % (cap + 1, cap)),
        ("a mass of inf", one.replace("body a 0x1p+0", "body a inf"), [], 3,
         "'inf' (a body's mass in {P}) is not finite in binary64"),
        ("a position that does not parse", one.replace("body b 0x1p-10 0x1p+0", "body b 0x1p-10 zz"), [], 3,
         "cannot parse 'zz' (a body's position in {P})"),
        ("a short G line", one.replace("G 0x1p+0", "G"), [], 3, "a short G line in {P}: it is 'G value'"),
        ("no G line", two, [], 3, "no G line in {P}"),
        ("an unknown line", one + "foo 1\n", [], 3, "unknown line 'foo' in {P}"),
        ("a short body line", "G 0x1p+0\nbody a 0x1p+0 0x0p+0\n", [], 3, "short body line"),
        ("an ensemble without N", "G 0x1p+0\nsystem s0\n%ssystem s1\n%s" % (two, two), [], 3,
         "an ensemble file needs an N line (bodies per system)"),
        ("an E line of 3 for 2 systems", ens.replace("N 2\n", "N 2\nE 3\n"), [], 3, "E line disagrees with the system count"),
        ("systems of 1 and 3 bodies", "G 0x1p+0\nN 2\nsystem s0\n%ssystem s1\n%s%s" % (
            two.split("\n")[0] + "\n", two, two.split("\n")[0] + "\n"), [], 3, "system 0 has 1 bodies, not 2"),
        ("a body before the first system line", "G 0x1p+0\nN 2\n%ssystem s0\nsystem s1\n%s" % (two, two), [], 3,
         "body line before the first system line in {P}"),
        ("two active lines", one + "active 1\nactive 1\n", [], 3, "a second active line in {P}: a problem has one N_active"),
        ("active of two fields", one + "active 1 2\n", [], 3, "'active 1 2' in {P}: the line is 'active n', one field"),
        ("active 0", one + "active 0\n", [], 3, "'active 0' in {P}: it takes the count of massive bodies a system, 1 to N = 2"),
        ("two zonal lines", one + zl + "\n" + zl + "\n", [], 3, "a second zonal line in {P}: a problem has one oblate body, "
         "and the first zonal line named body 0"),
        ("a zonal line of five fields", one + zl + " x\n", [], 3,
         "a zonal line in {P} with a fifth field 'x': it is 'zonal k R J2 J4'"),
        ("a short zonal line", one + "zonal 0 0x1p+0\n", [], 3, "a short zonal line in {P}: it is 'zonal k R J2 J4'"),
        ("zonal on body 5 of 2", one + zl.replace("zonal 0", "zonal 5") + "\n", [], 3,
         "'zonal 5' in {P}: k is a body of each system, 0 to 1"),
        ("zonal on a test particle", one + "active 1\n" + zl.replace("zonal 0", "zonal 1") + "\n", [], 3,
         "the zonal line's body 1 is a test particle (active 1): J2 and J4 belong to one of the first N_active bodies, "
         "which act on the others"),
        ("--member 5 of 2 systems", ens, ["--member", "5"], 3, "--member 5, but {P} has 2 system(s)"),
        # round 6, G3b: VG3's reachable refusals, and the lines the two passes
        # of read_problem() must read alike (a crash here at b8e8653)
        ("3 body lines for 2 systems of 2", ens[:-len(bb)], [], 3, "3 body lines for 2 system(s) of 2 bodies in {P}"),
        ("--member 0 of systems of 3 and 1 bodies", "G 0x1p+0\nN 2\nsystem s0\n%s%ssystem s1\n%s" % (two, bb, ba),
         ["--member", "0"], 3, "too many body lines"),
        ("--member 0 of a file with no system lines", one, ["--member", "0"], 3, "read 0 bodies, expected 2"),
        ("--epsilon 1e306", one, ["--epsilon", "1e306"], 3,
         "--epsilon 1e306: epsilon*5040 raised OVERFLOW (pass --no-flag-abort to continue anyway)"),
        ("--pc-tol-shift 1000", one, ["--pc-tol-shift", "1000"], 3,
         "--pc-tol-shift 1000: the corrector's tolerance, 1e-16 scaled by 2^-1000, would not be exact in binary64"),
        ("--dt 0xg", one, ["--dt", "0xg"], 3, "cannot parse --dt '0xg' as a hex float"),
        ("a name line with no name", one + "name\n", [], 3, "a short name line in {P}: it is 'name NAME'"),
        ("--steps abc (atol's 0 until G3b)", one, ["--steps", "abc"], 3,
         "--steps 'abc': it takes a whole number (a C long)"),
        ("--member 1x (atoi's 1 until G3b)", ens, ["--member", "1x"], 3,
         "--member '1x': it takes a whole number from 0 (a C int)"),
        ("--member -1 (the whole file until G3b; the port's still is)", ens, ["--member", "-1"], 3,
         "--member '-1': it takes a whole number from 0 (a C int)"),
        ("a NUL byte in a comment line", one + "# x\0y\n", [], 3,
         "line 5 of {P} has a NUL byte, character 4: a problem file is text"),
        ("a Ctrl-Z byte (0x1A) in a comment line (where Windows' text mode had ended the file, until G3b)",
         one + "# x\x1ay\n", [], 3, "line 5 of {P} has a Ctrl-Z byte (0x1A), character 4: a problem file is text"),
        ("--attempts-dir that is not there (the record and then perror's words, rc 2, until G3b)", one,
         ["--attempts-dir", "{A}"], 2, "--attempts-dir {A}: member0.att: No such file or directory"),
        ("--attempts-dir whose member0.key is a directory (a .key that did not open was skipped until G3b)", one,
         ["--attempts-dir", "{K}"], 2, "--attempts-dir {K}: member0.key: {KWHY}"),
        ("--attempts-dir whose member0.sched is a directory", one, ["--attempts-dir", "{S}"], 2,
         "--attempts-dir {S}: member0.sched: {KWHY}"),
        ("'N 2x'", ens.replace("N 2\n", "N 2x\n"), [], 3,
         "line 3 of {P}: 'N 2x' does not give N, the bodies a system, as a whole number"),
        ("a problem file that is not there", MISSING, [], 2, "--problem {P}: No such file or directory"),
        ("VG3's file: a second system line 'system<TAB>s1', its body lines after a space",
         ens.replace("system s1\n" + two, "system\ts1\n " + ba + " " + bb), [], 3,
         "line 7 of {P}: 'system' has a tab after it" + word),
        ("a body line after a space", one.replace("body b", " body b"), [], 3,
         "line 4 of {P}: 'body' comes after a space, a tab or a carriage return" + word),
        ("a nameless system line with a carriage return (a CR LF file as Linux reads it)",
         ens.replace("system s1\n", "system\r\r\n"), [], 3, "line 7 of {P}: 'system' has a carriage return after it" + word),
        ("'N' alone", ens.replace("N 2\n", "N\n"), [], 3, "line 3 of {P}: 'N' is alone on its line" + word),
        ("'body' with no line end", one + "body", [], 3, "line 5 of {P}: 'body' ends the line, with no line end after it" + word),
        ("a line of 3000 characters", one.replace("0x1p+0 0x0p+0\n", "0x1p+0 0x0p+0 %s\n" % ("x" * 2900)), [], 3,
         "line 4 of {P} is longer than 2047 characters"),
        ("--zonal-selftest-from a file that is not there", MISSING, ["--zonal-selftest-from", "{P}"], 2,
         "--zonal-selftest-from {P}: No such file or directory"),
        ("--zonal-selftest-from a file of no selftest", "", ["--zonal-selftest-from", "{P}"], 3,
         "--zonal-selftest-from {P}: not ias15_cft --zonal-selftest's fp64 output (E=0 N=0 k=-1 active=-1, 0 bodies)"),
        ("--zonal-selftest-from a body of a third system", "zst body 2 0 0 0 0 0\n", ["--zonal-selftest-from", "{P}"], 3,
         "--zonal-selftest-from: body 2 0 is outside 2 systems of 8"),
    ]
    cases.append(("--device gpu on a host build", one, ["--device", "gpu"], 3,
                  "--device gpu: this build has no GPU (make HIP=1 wave)"))
    # the attempts directories: {A} is not there; {K} is, with member0.key
    # a directory, so the .key is the file that does not open, and {S} with
    # member0.sched one; {KWHY} is what this host's C library says when one
    # opens a directory to write
    att_none, att_key = os.path.join(work, "att_none"), os.path.join(work, "att_key")
    att_sched = os.path.join(work, "att_sched")
    if os.path.isdir(att_none):
        shutil.rmtree(att_none)
    os.makedirs(os.path.join(att_key, "member0.key"), exist_ok=True)
    os.makedirs(os.path.join(att_sched, "member0.sched"), exist_ok=True)
    try:
        open(os.path.join(att_key, "member0.key"), "w").close()
        kwhy = "(this host opened a directory to write)"
    except OSError as e:
        kwhy = e.strerror
    sub = lambda s: s.replace("{A}", att_none).replace("{K}", att_key).replace("{S}", att_sched).replace("{KWHY}", kwhy)
    held = []                    # (what, rc, sentence, passed; None: not run on this build): the die map's evidence
    for n, (what, text, more, want_rc, sentence) in enumerate(cases):
        if gpu and what in TWIN_ONLY:
            held.append((what, want_rc, sub(sentence), None))
            continue
        args = list(dev)
        more = [sub(m) for m in more]
        sentence = sub(sentence)
        if text is not None:
            prob = os.path.join(work, "refuse_%02d.txt" % n)
            if text is MISSING:
                if os.path.exists(prob):
                    os.remove(prob)
            else:
                write(prob, ("name refuse_%02d\n%s" % (n, text)) if "{P}" not in more else text)
            if "{P}" in more:
                more[more.index("{P}")] = prob
            else:
                args += ["--problem", prob]
            sentence = sentence.replace("{P}", prob)
        rc, out, err = run([wave] + args + more)
        got = err.strip()
        ok = rc == want_rc and got == "wave: " + sentence and out == ""
        held.append((what, want_rc, sentence, ok))
        verdict(ok, "refused, %s: rc %d, \"%s\"%s" % (what, rc, got[:300], "" if ok else
                                                     "; WANTED rc %d, \"wave: %s\", and nothing on stdout (%d bytes)"
                                                     % (want_rc, sentence[:200], len(out))))
    # the flag stop: not a refusal - the header is written first - but a
    # die() all the same: held to its whole sentence, with the header on
    # stdout and no sample line (part 6 holds the flags; this, the words)
    prob = os.path.join(work, "refuse_stop.txt")
    write(prob, "name refuse_stop\nG 0x1p+0\nbody a 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
                "body b 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n")
    sentence = ("system 0 (refuse_stop) stopped: div raised DIVBYZERO (0x02) in the energy; every flag this system "
                "raised: DIVBYZERO. This workload can only raise inexact; invalid, divide-by-zero, overflow or underflow "
                "means the integration or the port is wrong (pass --no-flag-abort to continue anyway)")
    rc, out, err = run([wave] + dev + ["--problem", prob, "--steps", "2", "--sample", "1"])
    got = err.strip()
    ok = rc == 3 and got == "wave: " + sentence and not sample_lines(out) and out.startswith("# cft-rebound ias15 record v1\n")
    held.append(("the flag stop (two bodies at one position)", 3, sentence, ok))
    verdict(ok, "the flag stop, two bodies at one position: rc %d, \"%s\"; %d header line(s) on stdout and %d sample "
            "line(s)%s" % (rc, got[:300], sum(1 for l in out.splitlines() if l.startswith("#")), len(sample_lines(out)),
                           "" if ok else "; WANTED rc 3, \"wave: %s\", the header and no sample line" % sentence[:200]))
    att_kept(work, wave, dev, prob, sentence, ens, kwhy)
    die_map(held, gpu)


def att_kept(work, wave, dev, stop, stop_sentence, ens, kwhy):
    """PART 7 (round 6, G3b): an attempts directory's files, kept. A run
    that is refused, or that stops before it writes its records, leaves every
    file there byte for byte as it was, and makes none. Each scenario starts
    from a whole run's files (or from none), runs again into the same
    directory, and holds the listing and every file's bytes. 667ea81 opened
    each file to write before the run, which emptied a previous run's files
    when the run then stopped on a flag, and emptied member0.att when
    member0.sched was a directory (VG3, MEASURED); and it made the files it
    checked, empty, when the run was refused."""
    ensp = os.path.join(work, "keep_ens.txt")
    write(ensp, "name keep_ens\n" + ens)
    steps = ["--steps", "2", "--sample", "1"]

    def snap(d):
        return {f: (open(os.path.join(d, f), "rb").read() if os.path.isfile(os.path.join(d, f)) else "a directory")
                for f in sorted(os.listdir(d))}

    scenarios = (
        ("a run that stops on a flag, after a whole run's files (VG3's)",
         ["--problem", stop, "--no-flag-abort"], None, ["--problem", stop], 3, stop_sentence),
        ("member0.sched a directory, after a whole run's files (VG3's)",
         ["--problem", ensp], "member0.sched", ["--problem", ensp], 2, "--attempts-dir {D}: member0.sched: " + kwhy),
        ("member1.key a directory, after a whole run's files",
         ["--problem", ensp], "member1.key", ["--problem", ensp], 2, "--attempts-dir {D}: member1.key: " + kwhy),
        ("member0.key a directory and no other file: none made",
         None, "member0.key", ["--problem", ensp], 2, "--attempts-dir {D}: member0.key: " + kwhy),
        # VG3's mutant W9 took an empty file for one the check had made,
        # and removed it: a file that was there stays, empty or not
        ("an empty member0.att there before, and a run that stops on a flag",
         None, None, ["--problem", stop], 3, stop_sentence, "member0.att"))
    for n, (what, first, dirname, again, want_rc, sentence, *empty) in enumerate(scenarios):
        d = os.path.join(work, "att_kept_%d" % n)
        if os.path.isdir(d):
            shutil.rmtree(d)
        os.makedirs(d)
        setup = ""
        if first is not None:
            rc0, out0, err0 = run([wave] + dev + first + steps + ["--attempts-dir", d, "--quiet"])
            made = snap(d)
            if rc0 != 0 or not made or not all(made.values()):
                setup = "; the first run did not leave its files: rc %d, %s" % (rc0, sorted(made))
        if dirname is not None:
            if os.path.isfile(os.path.join(d, dirname)):
                os.remove(os.path.join(d, dirname))
            os.makedirs(os.path.join(d, dirname))
        for f in empty:
            open(os.path.join(d, f), "wb").close()
        before = snap(d)
        rc, out, err = run([wave] + dev + again + steps + ["--attempts-dir", d])
        after = snap(d)
        got = err.strip()
        want = "wave: " + sentence.replace("{D}", d)
        changed = ["%s: %s" % (f, "made" if f not in before else "gone" if f not in after else
                               "%d bytes, was %d" % (len(after[f]), len(before[f])) if isinstance(after[f], bytes)
                               and isinstance(before[f], bytes) else "changed")
                   for f in sorted(set(before) | set(after)) if before.get(f) != after.get(f)]
        ok = not setup and rc == want_rc and got == want and not changed
        verdict(ok, "the attempts files kept, %s: rc %d, \"%s\"; %d file(s) there, each its bytes as before, none made%s"
                % (what, rc, got[:160], len(before), "" if ok else "; NOT SO: %s%s%s" % (
                    ", ".join(changed) or "the files kept", setup,
                    "" if rc == want_rc and got == want else "; WANTED rc %d, \"%s\"" % (want_rc, want[:160]))))


# The die() calls no input reaches, each with the reason: the die map's
# listing (round 6, G3b). Keyed by the call's format string, as the source
# writes it. A die compiled only in a GPU build is listed here too.
UNREACHABLE = {
    "constant %s[%d]: cannot parse %s":
        "the constants are compiled in (src/ias15_constants.h) and every one parses; part 2 holds them to the port's",
    "constant %s[%d]: hex form %s and decimal form %s round to different binary64 bits":
        "the constants are compiled in, and their two forms agree; part 2 holds them to the port's",
    "the constants raised %s":
        "1/n of small whole n and 1/0.25 raise no flag but inexact; no argument or file reaches them",
    "system line %ld of %s is past the %ld the first pass counted: the two passes disagree":
        "the bound on the system names: both passes read the same lines, held in memory, through problem_word(), so "
        "the second meets exactly the system lines the first counted (G3b's control removes that and shows it fire)",
    "the last system has %ld bodies, not %d":
        "the first pass holds the body lines to E*N, a body line before the first system line is refused, and each "
        "system but the last is held to N at the next system line, so the last holds N",
    "%s: %s":
        "a GPU build's HIP runtime call that fails (HIPCHECK, src/wave/wave_gpu.inc): a lost or busy device, memory the "
        "GPU does not have; no argument or file reaches it",
    "--device gpu: no GPU is visible":
        "a GPU build on a host that shows it no GPU; check_wave's GPU line runs only after its probe opened one",
    "system %zu made %d step attempts in a launch of %d":
        "a GPU build's check that the kernel stopped each system's attempts at the launch's count, which it does "
        "(src/wave/wave_gpu.inc)",
}


# THE MALFORMED CORPUS (round 6, G3b, part 8): problem files a reader can
# get wrong, each run through this program and the port. Each file is
# generated here at check time, so no corpus file is committed;
# `--malformed-out DIR` writes them for a person to read. Each case:
# (what, the file's text, or MISSING for a path with no file; more
# arguments; the outcome, which is the same for both programs unless a
# pair (this program's, the port's) is given). An outcome is (rc, the
# sentence after the program's "NAME: ", {P} for the path) or ("run", the
# sample lines a whole run writes).
M_BA = "body a 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
M_BB = "body b 0x1p-10 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n"
M_ONE = "name one\nG 0x1p+0\n" + M_BA + M_BB
M_ENS = "name ens\nG 0x1p+0\nN 2\nsystem s0\n" + M_BA + M_BB + "system s1\n" + M_BA + M_BB
M_ENSE = "name ens\nG 0x1p+0\nN 2\nE 2\nsystem s0\n" + M_BA + M_BB + "system s1\n" + M_BA + M_BB
M_ZL = "zonal 0 0x1p+0 0x1p-10 0x1p-12\n"
M_ONEZ = M_ONE + "active 2\n" + M_ZL
M_RULE = ("; a body, system or N line starts at its first character with the word and a space, and a system with no "
          "name is 'system' alone on its line")
M_SCOPE = "; memory and time here grow as E*N^2 (README, \"Scope\")"


def m_sub(text, old, new, last=False):
    """replace one occurrence (the first, or the last), which must be there:
    a case whose edit does not land is no case"""
    if old not in text:
        raise SystemExit("check_wave: the malformed case's edit %r is not in its text" % old)
    i = text.rindex(old) if last else text.index(old)
    return text[:i] + new + text[i + len(old):]


def malformed_cases():
    c = []
    add = lambda what, text, outcome, more=(), pfmt="fp64": c.append((what, text, list(more), outcome, pfmt))
    w = lambda ln, word, why: (3, "line %d of {P}: '%s' %s%s" % (ln, word, why, M_RULE))
    TAB, SP, CR, ALONE, NOEND = ("has a tab after it", "comes after a space, a tab or a carriage return",
                                 "has a carriage return after it", "is alone on its line",
                                 "ends the line, with no line end after it")
    run2, run1 = ("run", 6), ("run", 3)
    add("VG3's file: 'system<TAB>s1', its two body lines after a space",
        m_sub(M_ENS, "system s1\n" + M_BA + M_BB, "system\ts1\n " + M_BA + " " + M_BB, last=True), w(7, "system", TAB))
    # each word: a tab after it, a space before it, a tab before it, alone.
    # Lines read by the second pass alone (name, G, E, active, zonal) are
    # split there at any blank, as the port reads them; a body, system or N
    # line must be what the first pass counts.
    words = (("name", M_ENS, "name ens\n", 1, (run2, run2, run2, (3, "a short name line in {P}: it is 'name NAME'"))),
             ("G", M_ENS, "G 0x1p+0\n", 2, (run2, run2, run2, (3, "a short G line in {P}: it is 'G value'"))),
             ("N", M_ENS, "N 2\n", 3, None),
             ("E", M_ENSE, "E 2\n", 4, (run2, run2, run2, (3, "E line disagrees with the system count"))),
             ("system", M_ENS, "system s0\n", 4, None),
             ("system", M_ENS, "system s1\n", 7, None),
             ("body", M_ENS, M_BA, 5, None),
             ("active", M_ONEZ, "active 2\n", 5, (run1, run1, run1, (3, "'active ' in {P}: it takes the count of massive "
                                                                     "bodies a system, 1 to N = 2"))),
             ("zonal", M_ONEZ, M_ZL, 6, (run1, run1, run1, (3, "a short zonal line in {P}: it is 'zonal k R J2 J4'"))))
    for word, base, line, ln, outs in words:
        edits = (("a tab after the word", line.replace(word + " ", word + "\t", 1), TAB),
                 ("a space before it", " " + line, SP), ("a tab before it", "\t" + line, SP),
                 ("the word alone", word + "\n", ALONE))
        for k, (how, new, why) in enumerate(edits):
            if outs is None:
                out = w(ln, word, why)
                if word == "system" and how == "the word alone":
                    out = run2                                   # a system with no name
            else:
                out = outs[k]
            add("%s (line %d): %s" % (word, ln, how), m_sub(base, line, new), out)
    add("body (the last, line 9): a tab after the word", m_sub(M_ENS, M_BB, M_BB.replace("body ", "body\t"), last=True),
        w(9, "body", TAB))
    add("body (the last, line 9): the word alone", m_sub(M_ENS, M_BB, "body\n", last=True), w(9, "body", ALONE))
    # one system
    add("one system, body b after a space", m_sub(M_ONE, "body b ", " body b "), w(4, "body", SP))
    add("one system, 'N<TAB>5' with 2 bodies (the port had ignored it)", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN\t5\n"),
        w(3, "N", TAB))
    add("one system, 'N 5' with 2 bodies", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN 5\n"),
        (3, "2 body lines for 1 system(s) of 5 bodies in {P}"))
    add("one system, 'N -5' (read as no N line until G3b)", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN -5\n"),
        (3, "N = -5 bodies per system is outside 1..1024" + M_SCOPE))
    add("one system, 'N 2x' (read as 2 until G3b)", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN 2x\n"),
        (3, "line 3 of {P}: 'N 2x' does not give N, the bodies a system, as a whole number"))
    add("one system, 'N 4294967298', 2^32 + 2 (read as 2 where a long is 4 bytes until G3b)",
        m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN 4294967298\n"),
        (3, "N = 4294967298 bodies per system is outside 1..1024" + M_SCOPE))
    add("one system, 'N 99999999999999999999', past a long long",
        m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN 99999999999999999999\n"),
        (3, "line 3 of {P}: 'N 99999999999999999999' does not give N, the bodies a system, as a whole number"))
    add("one system, 'body ' and nothing after it (the port crashed)", M_ONE + "body \n", (3, "short body line"))
    add("one system, 'body b' and no fields", M_ONE + "body b\n", (3, "short body line"))
    add("one system, 'body' alone before the bodies (the port crashed)", m_sub(M_ONE, M_BA, "body\n" + M_BA),
        w(3, "body", ALONE))
    add("one system, 'name' alone (the port crashed)", m_sub(M_ONE, "name one\n", "name\n"),
        (3, "a short name line in {P}: it is 'name NAME'"))
    add("one system, 'G' alone (the port parsed '(null)')", m_sub(M_ONE, "G 0x1p+0\n", "G\n"), (3, "a short G line in {P}: it is 'G value'"))
    add("one system, 'E' alone (atol(NULL) in the port)", M_ONE + "E\n", (3, "E line disagrees with the system count"))
    add("one system, 'E 1x'", M_ONE + "E 1x\n", (3, "E line disagrees with the system count"))
    add("the ensemble, 'E 4294967298' (2^32 + 2: as 2 where a long is 4 bytes until G3b)",
        m_sub(M_ENSE, "E 2\n", "E 4294967298\n"), (3, "E line disagrees with the system count"))
    # line ends. A text-mode read on Windows turns CR LF into LF, and a POSIX
    # read keeps the CR: a nameless system line then ends in one.
    nameless = M_ENS.replace("system s0", "system").replace("system s1", "system")
    add("the ensemble, CR LF line ends", M_ENS.replace("\n", "\r\n"), run2)
    add("the ensemble, nameless system lines, CR LF line ends", nameless.replace("\n", "\r\n"),
        run2 if os.name == "nt" else w(4, "system", CR))
    add("the ensemble, nameless system lines, CR CR LF", nameless.replace("\n", "\r\r\n"), w(4, "system", CR))
    add("the ensemble, CR CR LF line ends, the systems named", M_ENS.replace("\n", "\r\r\n"), run2)
    add("the ensemble, nameless system lines 'system' and 'system '", nameless.replace("system\n" + M_BA + M_BB + "system\n",
                                                                                       "system\n" + M_BA + M_BB + "system \n"), run2)
    add("the ensemble, CR line ends only (one line)", M_ENS.replace("\n", "\r"),
        (3, "N = 0 bodies per system is outside 1..1024" + M_SCOPE))
    # the body count
    add("the ensemble, a third body in system s1", M_ENS + M_BB, (3, "5 body lines for 2 system(s) of 2 bodies in {P}"))
    add("the ensemble, system s1 of one body", M_ENS[:-len(M_BB)], (3, "3 body lines for 2 system(s) of 2 bodies in {P}"))
    s31 = m_sub(M_ENS[:-len(M_BB)], "system s1\n", M_BB + "system s1\n")
    add("the ensemble, systems of 3 and 1 bodies", s31, (3, "system 0 has 3 bodies, not 2"))
    add("the ensemble, a body before the first system", m_sub(M_ENS, "system s0\n", M_BA + "system s0\n"),
        (3, "5 body lines for 2 system(s) of 2 bodies in {P}"))
    add("one system, 'N 2' and one body line", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\nN 2\n")[:-len(M_BB)],
        (3, "1 body lines for 1 system(s) of 2 bodies in {P}"))
    # --member
    add("--member 0 of a file with no system lines", M_ONE, (3, "read 0 bodies, expected 2"), ["--member", "0"])
    add("--member 0 of systems of 3 and 1 bodies", s31, (3, "too many body lines"), ["--member", "0"])
    add("--member 1 of systems of 3 and 1 bodies", s31, (3, "system 0 has 3 bodies, not 2"), ["--member", "1"])
    add("--member 0, a third system 'system<TAB>s2' (the port had run system 0)",
        M_ENS + "system\ts2\n " + M_BA + " " + M_BB, w(10, "system", TAB), ["--member", "0"])
    add("--member 1 of the ensemble", M_ENS, run1, ["--member", "1"])
    # odd files
    add("an empty file", "", (3, "N = 0 bodies per system is outside 1..1024" + M_SCOPE))
    add("only a comment", "# nothing\n", (3, "N = 0 bodies per system is outside 1..1024" + M_SCOPE))
    add("a UTF-8 byte order mark before 'name'", "\ufeff" + M_ONE, (3, "unknown line '\ufeffname' in {P}"))
    add("a body line of 3000 characters", m_sub(M_ONE, M_BB, M_BB[:-1] + " " + "x" * 3000 + "\n"),
        (3, "line 4 of {P} is longer than 2047 characters"))
    add("a name line of 3000 characters, its 2048th character the start of 'system s9' (the port had read two lines)",
        m_sub(M_ONE, "name one\n", "name " + "y" * 2042 + "system s9\n"), (3, "line 1 of {P} is longer than 2047 characters"))
    add("a name line of exactly 2047 characters", m_sub(M_ONE, "name one\n", "name " + "y" * 2042 + "\n"), run1)
    add("a NUL after 'body'", m_sub(M_ONE, "body b ", "body\0b "),
        (3, "line 4 of {P} has a NUL byte, character 5: a problem file is text"))
    # VG3's: a NUL hid the rest of its line from the 2047-character bound,
    # and the rest, read as a line of its own, was a body line: both ran
    add("a NUL in a comment line, a body line hidden after it from character 2048 (both programs ran it)",
        m_sub(M_ONE, M_BB, "# x\0" + "y" * 2043 + M_BB), (3, "line 4 of {P} has a NUL byte, character 4: a problem file is text"))
    # the host's line ends: Windows' text mode reads CR LF as LF, so this is
    # a 2047-character line there (VG3, MEASURED); elsewhere the CR is a
    # 2048th character, and both programs refuse the line (ubuntu-24.04,
    # CI 47950600712 at 5d715d2, READ from its log)
    add("a name line of exactly 2047 characters, CR LF line ends",
        m_sub(M_ONE, "name one\n", "name " + "y" * 2042 + "\n").replace("\n", "\r\n"),
        run1 if os.name == "nt" else (3, "line 1 of {P} is longer than 2047 characters"))
    # a Ctrl-Z (0x1A): Windows' text mode ended the file at it, so a body
    # line after it was dropped without a word - a file of three bodies ran
    # with two (VG3, MEASURED on the Windows twin) - where Linux read the
    # byte as text (BELIEVED, read from the code). Refused alike on both
    # hosts (on ubuntu-24.04, CI 47973242553 at 11e0756, READ from its log),
    # by the line and
    # character each host's reading counts: the line ends before it, and
    # the bytes since the last, CR LF or LF
    zc = M_ONE + "# x\x1ay\n" + "body c 0x1p-10 0x0p+0 0x1p+1 0x0p+0 -0x1p-1 0x0p+0 0x0p+0\n"
    add("a Ctrl-Z in a comment line, a third body line after it (Windows had run two bodies)", zc,
        (3, "line 5 of {P} has a Ctrl-Z byte (0x1A), character 4: a problem file is text"))
    add("a Ctrl-Z in a comment line, a third body line after it, CR LF line ends", zc.replace("\n", "\r\n"),
        (3, "line 5 of {P} has a Ctrl-Z byte (0x1A), character 4: a problem file is text"))
    add("a Ctrl-Z alone as the file's last byte, after its last line end (Windows had run it, MEASURED; Linux read a line, BELIEVED)",
        M_ONE + "\x1a", (3, "line 5 of {P} has a Ctrl-Z byte (0x1A), character 1: a problem file is text"))
    # a value that does not parse, or is not finite (G3b item 16): the port
    # had said only "cannot parse '1x': invalid argument", naming neither
    # the field nor the file, and run a value that is not finite until its
    # first flag (VG3, MEASURED). Each field in a file of its own, and a
    # position and a velocity at their first and last coordinates, so a
    # field named wrongly fails by name. Finite is the format's: wave holds
    # binary64, and the port runs at fp64 here unless a file says
    # otherwise; the files after these hold the port at fp128 and fp256.
    def bb(m="0x1p-10", x="0x1p+0", y="0x0p+0", z="0x0p+0", vx="0x0p+0", vy="0x1p+0", vz="0x0p+0"):
        return M_ONE.replace(M_BB, "body b %s %s %s %s %s %s %s\n" % (m, x, y, z, vx, vy, vz))
    cp = lambda v, what: (3, "cannot parse '%s' (%s in {P})" % (v, what))
    nf = lambda v, what, fmt="binary64": (3, "'%s' (%s in {P}) is not finite in %s" % (v, what, fmt))
    add("a body's mass that does not parse, '1x' (the port named neither the field nor the file until G3b)", bb(m="1x"),
        cp("1x", "a body's mass"))
    add("a body's x that does not parse, '1x'", bb(x="1x"), cp("1x", "a body's position"))
    add("a body's z that does not parse, '0x1.8', no exponent", bb(z="0x1.8"), cp("0x1.8", "a body's position"))
    add("a body's vx that does not parse, 'zz'", bb(vx="zz"), cp("zz", "a body's velocity"))
    add("a body's vy in decimal, '1.5'", bb(vy="1.5"), cp("1.5", "a body's velocity"))
    add("a body's vz that does not parse, '0x1p', an exponent with no digits", bb(vz="0x1p"), cp("0x1p", "a body's velocity"))
    add("G that does not parse, '1x'", m_sub(M_ONE, "G 0x1p+0\n", "G 1x\n"), cp("1x", "G"))
    zl = lambda r="0x1p+0", j2="0x1p-10", j4="0x1p-12": M_ONE + "active 2\nzonal 0 %s %s %s\n" % (r, j2, j4)
    add("the zonal R that does not parse, '1x'", zl(r="1x"), cp("1x", "the zonal R"))
    add("the zonal J2 that does not parse, '1x'", zl(j2="1x"), cp("1x", "the zonal J2"))
    add("the zonal J4 that does not parse, '1x'", zl(j4="1x"), cp("1x", "the zonal J4"))
    add("a body's mass of 'inf' (the port ran it to its first flag until G3b)", bb(m="inf"), nf("inf", "a body's mass"))
    add("a body's y of 'nan'", bb(y="nan"), nf("nan", "a body's position"))
    add("a body's vx of '-infinity'", bb(vx="-infinity"), nf("-infinity", "a body's velocity"))
    add("G of '0x1p+1024', past binary64's range", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+1024\n"), nf("0x1p+1024", "G"))
    add("the zonal J4 of 'inf'", zl(j4="inf"), nf("inf", "the zonal J4"))
    hw = "0x1.fffffffffffff8p+1023"     # halfway between binary64's largest and 2^1024: to even, an infinity
    add("a body's mass of '%s', halfway past binary64's largest, which rounds to inf" % hw, bb(m=hw), nf(hw, "a body's mass"))
    # the port's format (G3b item 16): text that does not parse is refused
    # at every format; a value is finite or not in the port's own format,
    # which it names; and a value binary64 cannot hold that binary128 and
    # binary256 can is refused by wave, which holds binary64 only, and run
    # by the port at those formats
    add("G of '0x1p+2000', the port at fp128, which holds it", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+2000\n"),
        [nf("0x1p+2000", "G"), run1], pfmt="fp128")
    add("G of '0x1p+2000', the port at fp256, which holds it", m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+2000\n"),
        [nf("0x1p+2000", "G"), run1], pfmt="fp256")
    add("a body's mass of '%s', the port at fp128, which holds it" % hw, bb(m=hw), [nf(hw, "a body's mass"), run1],
        pfmt="fp128")
    add("a body's mass of 'inf', the port at fp128", bb(m="inf"),
        [nf("inf", "a body's mass"), nf("inf", "a body's mass", "binary128")], pfmt="fp128")
    add("a body's y of 'nan', the port at fp256", bb(y="nan"),
        [nf("nan", "a body's position"), nf("nan", "a body's position", "binary256")], pfmt="fp256")
    add("a body's mass that does not parse, '1x', the port at fp128", bb(m="1x"), cp("1x", "a body's mass"), pfmt="fp128")
    add("a body's vy in decimal, '1.5', the port at fp256", bb(vy="1.5"), cp("1.5", "a body's velocity"), pfmt="fp256")
    # the port reader's other refusals, each in a file (G3b item 16: the
    # die map below holds every one)
    add("no G line", m_sub(M_ONE, "G 0x1p+0\n", ""), (3, "no G line in {P}"))
    add("an ensemble with no N line", m_sub(M_ENS, "N 2\n", ""), (3, "an ensemble file needs an N line (bodies per system)"))
    add("--member 5 of 2 systems", M_ENS, (3, "--member 5, but {P} has 2 system(s)"), ["--member", "5"])
    add("a body line before the first system line, the count right",
        "name ens\nG 0x1p+0\nN 2\n" + M_BA + "system s0\n" + M_BB, (3, "body line before the first system line in {P}"))
    add("two active lines", M_ONE + "active 1\nactive 1\n", (3, "a second active line in {P}: a problem has one N_active"))
    add("an active line of two fields", M_ONE + "active 1 2\n", (3, "'active 1 2' in {P}: the line is 'active n', one field"))
    add("two zonal lines", zl() + M_ZL, (3, "a second zonal line in {P}: a problem has one oblate body, and the first zonal "
                                         "line named body 0"))
    add("a zonal line of five fields", zl(j4="0x1p-12 x"), (3, "a zonal line in {P} with a fifth field 'x': it is 'zonal k R J2 J4'"))
    add("a zonal line whose body is not one, 'zonal 5'", M_ONE + "active 2\nzonal 5 0x1p+0 0x1p-10 0x1p-12\n",
        (3, "'zonal 5' in {P}: k is a body of each system, 0 to 1"))
    # the scan's count and its order (VG3's mutants W5 and W13 passed part 8
    # without these): a lone CR is a character of its line on every host, and
    # the whole file is scanned before any line is read, so a NUL after a
    # line longer than 2047 characters is refused as the NUL
    add("a lone CR before a NUL on its line (the CR is a character)", M_ONE + "# a\rb\0\n",
        (3, "line 5 of {P} has a NUL byte, character 6: a problem file is text"))
    add("a NUL after a line of 3000 characters (refused as the NUL: the bytes are scanned first)",
        m_sub(M_ONE, "G 0x1p+0\n", "G 0x1p+0\n# " + "y" * 3000 + "\n") + "# x\0\n",
        (3, "line 6 of {P} has a NUL byte, character 4: a problem file is text"))
    add("a problem file that is not there", MISSING, (2, "--problem {P}: No such file or directory"))
    # a body line of six values, one short of seven (G3b item 17: VG3's
    # mutant Q5, the port checking six fields, passed part 8 without it,
    # and read the missing velocity as '(null)'; 'body ' and 'body b'
    # above have no values). Last, so no file before it is renumbered
    add("a body line of six values, one short of seven (VG3's mutant Q5 had passed part 8 without it)",
        m_sub(M_ONE, M_BB, "body b 0x1p-10 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0\n"), (3, "short body line"))
    return c


def malformed_write(out):
    """--malformed-out DIR: the corpus as files, and expect.txt beside them"""
    os.makedirs(out, exist_ok=True)
    lines = []
    for n, (what, text, more, outcome, pfmt) in enumerate(malformed_cases()):
        p = os.path.join(out, "m%02d.txt" % n)
        if text is not MISSING:
            with open(p, "wb") as f:
                f.write(text.encode("utf-8"))
        lines.append("m%02d %s%s%s: %s" % (n, what, " " + " ".join(more) if more else "",
                                            "" if pfmt == "fp64" else " (the port at --format %s)" % pfmt, outcome))
    with open(os.path.join(out, "expect.txt"), "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    print("check_wave: %d malformed files and expect.txt in %s" % (len(lines), out))


def signal_of(rc):
    """a run that ended in a signal: a negative rc on POSIX (subprocess's -N),
    an exception's NTSTATUS on Windows (0xC0000005 is 3221225477)"""
    return rc < 0 or rc >= 0xC0000000


def malformed(work, wave, dev, cft):
    """PART 8 (round 6, G3b): the malformed corpus through this program and
    through the port, each file held to its outcome in each - rc and whole
    sentence with nothing on stdout, or a whole run of its sample lines with
    nothing on stderr - and every run to having ended without a signal."""
    cases = malformed_cases()
    a = ["--dt", "0.01", "--steps", "2", "--sample", "1", "--quiet"]
    # the port at fp64 unless the file names another format (G3b item 16)
    progs = lambda pfmt: (("wave", [wave] + list(dev)), ("ias15_cft", [cft, "--format", pfmt, "--arith", "fma"]))
    signals, runs = [], 0
    held, apart = [], []          # the port's refusals, for its die map; the files whose two outcomes differ
    for n, (what, text, more, outcome, pfmt) in enumerate(cases):
        p = os.path.join(work, "malformed_%02d.txt" % n)
        if text is MISSING:
            if os.path.exists(p):
                os.remove(p)
        else:
            with open(p, "wb") as f:
                f.write(text.encode("utf-8"))
        outs = outcome if isinstance(outcome, list) else [outcome, outcome]
        said, ok = [], True
        for (name, cmd), want in zip(progs(pfmt), outs):
            q = subprocess.run(cmd + ["--problem", p] + a + more, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
            runs += 1
            rc, out, err = q.returncode, q.stdout.decode("utf-8", "replace"), q.stderr.decode("utf-8", "replace").strip()
            if signal_of(rc):
                signals.append("m%02d %s: rc %s" % (n, name, hex(rc & 0xffffffff) if rc > 0 else rc))
                ok = False
                said.append("%s ended in a SIGNAL, rc %s" % (name, hex(rc) if rc > 0 else rc))
                continue
            if want[0] == "run":
                good = rc == 0 and err == "" and len(sample_lines(out)) == want[1]
                said.append("%s runs, rc %d, %d sample lines%s" % (name, rc, len(sample_lines(out)), "" if good else
                            ": WANTED a whole run of %d sample lines and nothing on stderr, got \"%s\"" % (want[1], err[:200])))
            else:
                sentence = "%s: %s" % (name, want[1].replace("{P}", p))
                good = rc == want[0] and err == sentence and out == ""
                said.append("%s rc %d%s" % (name, rc, "" if good else ", \"%s\": WANTED rc %d, \"%s\" and nothing on "
                                            "stdout (%d bytes)" % (err[:300], want[0], sentence[:300], len(out))))
            ok = ok and good
        if outs[1][0] != "run":
            held.append(("m%02d" % n, outs[1][0], outs[1][1], ok))
        same = outs[0] == outs[1]
        if not same:
            apart.append(("m%02d" % n, pfmt, outs))
        # ASCII only, every other character as its escape: a sentence may
        # carry a file's bytes (the BOM's U+FEFF), and under make on Windows
        # this program's stdout is cp1252, which cannot print it (G3b: the
        # first check-light with part 8 died there).
        verdict(ok, ("m%02d %s%s: %s; %s" % (
            n, what, " (%s)" % " ".join(more) if more else "", ", ".join(said),
            ("a whole run in both" if outs[0][0] == "run" else "the same sentence in both, \"%s\"" % outs[0][1]) if same
            else "this program %s, the port %s" % tuple("a whole run" if o[0] == "run" else "rc %d, \"%s\"" % o for o in outs)
        )).encode("ascii", "backslashreplace").decode("ascii"))
    verdict(not signals, "no run of the %d files ended in a signal: %d runs, this program's and the port's%s"
            % (len(cases), runs, "" if not signals else ": NOT SO: " + "; ".join(signals)))
    port_die_map(held, apart, sum(1 for c in cases if c[4] != "fp64"))


# The port's problem-file reader: the die() calls part 8's map lists as no
# file reaches, each with the reason (round 6, G3b item 16). Keyed by the
# call's format string, as src/ias15_cft.c writes it.
PORT_UNREACHABLE = {
    "out of memory":
        "an allocation the host cannot make; a file reaches it only with more lines, or more systems times N^2, than "
        "the host's memory holds, which no test writes",
    "system line %ld of %s is past the %ld the first pass counted: the two passes disagree":
        "the bound on the system names: both passes read the same lines, held in memory, through problem_word(), so "
        "the second meets exactly the system lines the first counted (wave's, part 7, is the same)",
    "the last system has %ld bodies, not %zu":
        "the first pass holds the body lines to E*N, a body line before the first system line is refused, and each "
        "system but the last is held to N at the next system line, so the last holds N (wave's, part 7, is the same)",
}
PORT_ROOT = "read_problem"


def c_functions(text):
    """The function definitions of a C file's text (comments blanked by
    c_source()): {name: [(first line, body text)]}, a name defined under
    two #if branches listed twice."""
    found = {}
    for m in re.finditer(r"^[A-Za-z_][\w \t\*]*?\b([A-Za-z_]\w*)\s*\(([^;{}()]|\([^()]*\))*\)\s*\{", text, re.M):
        if m.group(1) in ("if", "for", "while", "switch", "return", "sizeof"):
            continue
        depth, i = 0, m.end() - 1
        while i < len(text):
            c = text[i]
            if c in "\"'":
                j = i + 1
                while j < len(text) and text[j] != c:
                    j += 2 if text[j] == "\\" else 1
                i = j + 1
                continue
            depth += c == "{"
            depth -= c == "}"
            i += 1
            if depth == 0:
                break
        found.setdefault(m.group(1), []).append((text.count("\n", 0, m.start()) + 1, text[m.end() - 1:i], m.end() - 1))
    return found


def port_reader_dies():
    """Every die( call in the port's read_problem() and in every function of
    src/ias15_cft.c it calls, and they call, die itself aside: [{line, fmt,
    fn, text}], fmt None where the first argument is not a string literal;
    and the functions, in the order found."""
    text = c_source(os.path.join(root, "src", "ias15_cft.c"))
    fns = c_functions(text)
    order, todo = [], [PORT_ROOT]
    while todo:
        f = todo.pop(0)
        if f in order or f not in fns or f == "die":
            continue
        order.append(f)
        for _, body, _ in fns[f]:
            for m in re.finditer(r"\b([A-Za-z_]\w*)\s*\(", body):
                if m.group(1) in fns and m.group(1) not in order and m.group(1) != "die":
                    todo.append(m.group(1))
    dies = []
    for f in order:
        for first, body, at in fns[f]:
            for m in re.finditer(r"\bdie\s*\(", body):
                args, end = call_args(body, m.end() - 1)
                fmt = None
                if args and re.fullmatch(r'("(?:[^"\\]|\\.)*"\s*)+', args[0]):
                    fmt = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', args[0])).replace('\\"', '"').replace("\\\\", "\\")
                dies.append({"line": first + body.count("\n", 0, m.start()), "fmt": fmt, "fn": f,
                             "text": re.sub(r"\s+", " ", body[m.start():end])[:160]})
    return dies, order


def port_die_map(held, apart, nwide):
    """THE PORT READER'S DIE MAP (round 6, G3b item 16): every die( call in
    the port's read_problem() and what it calls (port_reader_dies()), held
    by a part 8 file that passed - the port's exit status 3 and its sentence
    that die's and no other's, the same sentence wave's - or listed in
    PORT_UNREACHABLE with its reason. One that is neither FAILs by name, as
    does a file whose port sentence is no die's or two dies', a die listed
    unreachable that a file reaches, a listing that is no die's, and two
    reachable dies with one sentence. Each die is printed with the files
    that hold it, or the reason it is unreachable."""
    dies, fns = port_reader_dies()
    unread = [d for d in dies if d["fmt"] is None]
    verdict(not unread and len(fns) > 1, "the port's reader, read from src/ias15_cft.c: %s() and the functions it "
            "calls, %s; %d die calls in them%s" % (PORT_ROOT, ", ".join(fns[1:]), len(dies),
                                                  "".join("; NOT READ: line %d %s" % (d["line"], d["text"]) for d in unread)))
    dies = [d for d in dies if d["fmt"] is not None]
    listed = set(PORT_UNREACHABLE)
    stale = sorted(listed - set(d["fmt"] for d in dies))
    verdict(not stale, "every port die listed unreachable is in the reader (%d listed)%s"
            % (len(listed), "" if not stale else ": NOT SO, no such die: " + "; ".join(stale)))
    holder, bad = {}, []
    for f, rc, s, ok in held:
        if rc != 3:
            continue                                 # not a die(): the missing file is the reader's fprintf, exit 2
        hits = [d for d in dies if fmt_regex(d["fmt"]).fullmatch(s)]
        reach = [d for d in hits if d["fmt"] not in listed]
        if not reach and hits:
            bad.append("%s reaches a die listed unreachable (line %d)" % (f, hits[0]["line"]))
        elif len(reach) != 1:
            bad.append("%s's sentence is %s" % (f, "no die's" if not reach else "%d dies' (lines %s)" % (
                len(reach), ", ".join(str(d["line"]) for d in reach))))
        elif ok:
            holder.setdefault(id(reach[0]), []).append(f)
    reachable = [d for d in dies if d["fmt"] not in listed]
    keys = [d["fmt"] for d in reachable]
    for k in sorted(set(k for k in keys if keys.count(k) > 1)):
        bad.append("two dies with one sentence, which no file can tell apart: die(\"%s\")" % k[:120])
    for d in reachable:
        if id(d) not in holder:
            bad.append("die(\"%s\") at src/ias15_cft.c:%d (%s) is neither held by a file nor listed unreachable"
                       % (d["fmt"][:120], d["line"], d["fn"]))
    nheld = sum(1 for d in dies if id(d) in holder)
    verdict(not bad, "the port reader's die map: its %d die calls are %d held by part 8's files, each file's exit status "
            "3 and sentence that die's and no other's, and %d listed unreachable with the reason; none is neither%s"
            % (len(dies), nheld, len(dies) - len(reachable), "" if not bad else ": NOT SO: " + "; ".join(bad)))
    for d in dies:
        if id(d) in holder:
            hs = holder[id(d)]
            print("    held: src/ias15_cft.c:%d %s() die(\"%s\"): %s" % (d["line"], d["fn"], d["fmt"][:100],
                                                                   ", ".join(hs[:4]) + (" and %d more" % (len(hs) - 4) if len(hs) > 4 else "")))
        elif d["fmt"] in listed:
            print("    unreachable: src/ias15_cft.c:%d %s() die(\"%s\"): %s" % (d["line"], d["fn"], d["fmt"][:90],
                                                                          PORT_UNREACHABLE[d["fmt"]]))
    # where the two programs' outcomes differ, by the port's format, and why
    why, wrong = [], []
    for f, pfmt, (w, p) in apart:
        fmt = {"fp128": "binary128", "fp256": "binary256"}.get(pfmt)
        if fmt and w[0] == 3 and p[0] == "run" and w[1].endswith("is not finite in binary64"):
            why.append("%s at %s: wave refuses a value binary64 cannot hold, and the port runs it, as %s holds it"
                       % (f, pfmt, fmt))
        elif fmt and w[0] == p[0] == 3 and w[1].endswith(" in binary64") and p[1] == w[1][:-len("binary64")] + fmt:
            why.append("%s at %s: both refuse it as not finite, each naming its own format" % (f, pfmt))
        else:
            wrong.append("%s (the port at %s)" % (f, pfmt))
    verdict(not wrong, "the two programs' outcomes differ only where the port's format is not binary64, which wave's is: "
            "%d of the %d files at fp128 or fp256, a value binary64 cannot hold or a sentence naming each program's "
            "format; at fp64 every file's outcome is one in both%s" % (len(apart), nwide,
                                                                      "" if not wrong else ": NOT SO: " + "; ".join(wrong)))
    for line in why:
        print("    format: " + line)


def c_source(path):
    """A C/C++ file's text with its comments blanked, line breaks and string
    literals kept, so that what is found in it is code."""
    s = open(path, encoding="utf-8", errors="replace").read()
    out, i, n = [], 0, len(s)
    while i < n:
        c = s[i]
        if s.startswith("//", i):
            j = s.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif s.startswith("/*", i):
            j = s.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in s[i:j]))
            i = j
        elif c in "\"'":
            j = i + 1
            while j < n and s[j] != c:
                j += 2 if s[j] == "\\" else 1
            out.append(s[i:j + 1])
            i = j + 1
        else:
            out.append(c)
            i += 1
    return "".join(out)


def call_args(text, k):
    """The arguments of the call whose '(' is text[k], split at its top-level
    commas, and the index past its ')'."""
    depth, i, args, cur = 0, k, [], []
    while i < len(text):
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < len(text) and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            cur.append(text[i:j + 1])
            i = j + 1
            continue
        if c == "(":
            depth += 1
            if depth == 1:
                i += 1
                continue
        elif c == ")":
            depth -= 1
            if depth == 0:
                args.append("".join(cur).strip())
                return args, i + 1
        elif c == "," and depth == 1:
            args.append("".join(cur).strip())
            cur = []
            i += 1
            continue
        cur.append(c)
        i += 1
    return args, i


def die_calls():
    """Every die( call of the wave program, read from its source: wave_main.cpp
    and every file it includes by a quoted name (src/wave/, src/, include/),
    each with the builds that compile it, from the #if/#ifdef/#ifndef/#else
    lines around it and around its file's #include: under WAVE_HIP a GPU
    build only, under !WAVE_HIP the twin only. Each is {file, line, rc, fmt,
    twin, gpu, text}; rc and fmt are None where the call's first two
    arguments are not an integer and a string literal."""
    found, seen = [], set()

    def walk(rel, twin, gpu):
        if rel in seen:
            return
        seen.add(rel)
        text = c_source(os.path.join(root, rel))
        lines = text.split("\n")
        starts = [0]
        for l in lines:
            starts.append(starts[-1] + len(l) + 1)
        stack, at = [], []           # per line: (twin, gpu) where it compiles
        for l in lines:
            m = re.match(r"^\s*#\s*(ifdef|ifndef|if|elif|else|endif)\b(.*)$", l)
            if m:
                kw, rest = m.group(1), m.group(2)
                if kw == "ifdef":
                    stack.append("gpu" if rest.split()[:1] == ["WAVE_HIP"] else "both")
                elif kw == "ifndef":
                    stack.append("twin" if rest.split()[:1] == ["WAVE_HIP"] else "both")
                elif kw == "if":
                    r = rest.replace(" ", "")
                    stack.append("twin" if r.startswith("!defined(WAVE_HIP)") else "gpu" if r.startswith("defined(WAVE_HIP)")
                                 else "both")
                elif kw == "elif" and stack:
                    stack[-1] = "both"
                elif kw == "else" and stack:
                    stack[-1] = {"gpu": "twin", "twin": "gpu"}.get(stack[-1], "both")
                elif kw == "endif" and stack:
                    stack.pop()
            at.append((twin and "gpu" not in stack, gpu and "twin" not in stack))
            inc = re.match(r'^\s*#\s*include\s+"([^"]+)"', l)
            if inc:
                for d in (os.path.dirname(rel), "src", "include"):
                    p = os.path.normpath(os.path.join(d, inc.group(1))).replace("\\", "/")
                    if os.path.isfile(os.path.join(root, p)):
                        walk(p, at[-1][0], at[-1][1])
                        break
        for m in re.finditer(r"\bdie\s*\(", text):
            ln = next(i for i in range(len(lines)) if starts[i + 1] > m.start()) + 1
            if re.search(r"\bvoid\s+$", text[max(0, m.start() - 20):m.start()]):
                continue                                    # the definition
            args, end = call_args(text, m.end() - 1)
            rc = int(args[0]) if args and re.fullmatch(r"\d+", args[0]) else None
            fmt = None
            if rc is not None and len(args) > 1 and re.fullmatch(r'("(?:[^"\\]|\\.)*"\s*)+', args[1]):
                fmt = "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', args[1])).replace('\\"', '"').replace("\\\\", "\\")
            found.append({"file": rel, "line": ln, "rc": rc, "fmt": fmt, "twin": at[ln - 1][0], "gpu": at[ln - 1][1],
                          "text": re.sub(r"\s+", " ", text[m.start():end])[:160]})

    walk("src/wave/wave_main.cpp", True, True)
    return found


def fmt_regex(fmt):
    """A printf format as a regular expression its output must match whole."""
    out, i = [], 0
    for m in re.finditer(r"%[-+ #0]*(?:\d+|\*)?(?:\.(?:\d+|\*))?(?:hh|h|ll|l|z|j|t|L)?([diouxXeEfgGsc%])", fmt):
        out.append(re.escape(fmt[i:m.start()]))
        out.append({"d": r"-?\d+", "i": r"-?\d+", "u": r"\d+", "o": r"[0-7]+", "x": r"[0-9a-f]+", "X": r"[0-9A-F]+",
                    "s": r".*", "c": r".", "%": "%"}.get(m.group(1), r"[-+0-9.a-zA-Z]+"))
        i = m.end()
    out.append(re.escape(fmt[i:]))
    return re.compile("".join(out), re.S)


def die_map(held, gpu):
    """THE DIE MAP (round 6, G3b): every die( call in the source, held by a
    case of this part that passed (its exit status and its sentence that
    die's and no other's) or listed in UNREACHABLE with its reason; one that
    is neither FAILs by name. For this build from its run; for the other
    build from the cases its run makes (all of them but the host build's
    --device gpu), which this run does not execute."""
    calls = die_calls()
    by_file = {}
    for d in calls:
        by_file[d["file"]] = by_file.get(d["file"], 0) + 1
    verdict(all(d["fmt"] is not None for d in calls),
            "the die calls, read from the source (die's own definition aside): %s; the twin compiles %d of them, a "
            "GPU build %d%s"
            % (", ".join("%d in %s" % (n, f) for f, n in sorted(by_file.items(), key=lambda x: x[0] != "src/wave/wave_main.cpp")),
               sum(1 for d in calls if d["twin"]), sum(1 for d in calls if d["gpu"]),
               "".join("; NOT READ: %s:%d %s (its exit status and sentence are not an integer and a string)"
                       % (d["file"], d["line"], d["text"]) for d in calls if d["fmt"] is None)))
    calls = [d for d in calls if d["fmt"] is not None]
    listed = set(UNREACHABLE)
    stale = sorted(listed - set(d["fmt"] for d in calls))
    verdict(not stale, "every die listed unreachable is in the source (%d listed)%s"
            % (len(listed), "" if not stale else ": NOT SO, no such die: " + "; ".join(stale)))
    for build, this in (("twin", not gpu), ("gpu", gpu)):
        name = "the twin" if build == "twin" else "a GPU build"
        mine = [d for d in calls if d[build]]
        keys = [(d["rc"], d["fmt"]) for d in mine]
        dup = sorted(set(k for k in keys if keys.count(k) > 1))
        # the cases this build's run makes, and whether each passed (the
        # other build's: by its sentence alone, not run here)
        cases = [(w, rc, s, ok if this else True) for w, rc, s, ok in held if build == "twin" or w not in TWIN_ONLY]
        holder, bad = {}, []
        for w, rc, s, ok in cases:
            hits = [d for d in mine if d["rc"] == rc and fmt_regex(d["fmt"]).fullmatch(s)]
            reach = [d for d in hits if d["fmt"] not in listed]
            if not reach and hits:
                bad.append("the case '%s' reaches a die listed unreachable (%s:%d)" % (w, hits[0]["file"], hits[0]["line"]))
            elif len(reach) != 1:
                bad.append("the case '%s' (rc %d) is %s" % (w, rc, "no die's sentence" if not reach else
                                                             "the sentence of %d dies (%s)" % (len(reach), "; ".join(
                                                                 "%s:%d" % (d["file"], d["line"]) for d in reach))))
            elif ok:
                holder.setdefault(id(reach[0]), []).append(w)
        nheld = sum(1 for d in mine if id(d) in holder)
        nun = sum(1 for d in mine if d["fmt"] in listed and id(d) not in holder)
        neither = [d for d in mine if id(d) not in holder and d["fmt"] not in listed]
        for d in neither:
            bad.append("die(%d, \"%s\") at %s:%d is neither held by a case nor listed unreachable" % (
                d["rc"], d["fmt"][:120], d["file"], d["line"]))
        for k in dup:
            bad.append("two die calls with one exit status and sentence, which no case can tell apart: die(%d, \"%s\")"
                       % (k[0], k[1][:120]))
        verdict(not bad, "the die map, %s (%s): its %d die calls are %d held by its %d cases%s, each case's exit "
                "status and sentence that die's and no other's, and %d listed unreachable with the reason; none is "
                "neither%s" % (name, "this run" if this else "not run here: the cases its line runs",
                               len(mine), nheld, len(cases),
                               " above (%d passed)" % sum(1 for c in cases if c[3]) if this else "",
                               nun, "" if not bad else ": NOT SO: " + "; ".join(bad)))
        if this:
            for d in mine:
                if d["fmt"] in listed:
                    print("    unreachable: %s:%d die(%d, \"%s\"): %s" % (d["file"], d["line"], d["rc"], d["fmt"][:90],
                                                                         UNREACHABLE[d["fmt"]]))
    others = [d for d in calls if not d["twin"] and not d["gpu"]]
    if others:
        verdict(False, "die calls neither build compiles, by this reading of their #if lines: %s"
                % "; ".join("%s:%d" % (d["file"], d["line"]) for d in others))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(root, "build"))
    ap.add_argument("--quick", action="store_true")
    ap.add_argument("--keep", default=None)
    ap.add_argument("--device", default="host", choices=("host", "gpu"))
    ap.add_argument("--wave", default=None, help="the program under test (default build/wave_host, or build/wave on a GPU)")
    ap.add_argument("--twin", default=None, help="on a GPU: the host twin each GPU record is also held to "
                                                 "(default: the GPU build's own --device host)")
    ap.add_argument("--corpus", default=None)
    ap.add_argument("--expect", default=None, help="on a GPU: text its device line must contain, or nothing runs")
    ap.add_argument("--malformed-out", default=None, help="write part 8's malformed problem files and their outcomes "
                                                          "to this directory, and run nothing")
    args = ap.parse_args()
    if args.malformed_out:
        malformed_write(os.path.abspath(args.malformed_out))
        return 0
    B = os.path.abspath(args.build)
    gpu = args.device == "gpu"
    wave = os.path.abspath(args.wave or os.path.join(B, ("wave" if gpu else "wave_host") + EXE))
    unchecked = os.path.join(B, ("wave_unchecked" if gpu else "wave_host_unchecked") + EXE)
    contract = os.path.join(B, ("wave_contract" if gpu else "wave_host_contract") + EXE)
    corpus = os.path.abspath(args.corpus or os.path.join(B, ("wave_corpus_gpu" if gpu else "wave_corpus") + EXE))
    host_corpus = os.path.join(B, "wave_corpus" + EXE)      # on a GPU, the corpus is held to this build's (g++'s)
    cft = os.path.join(B, "ias15_cft" + EXE)
    dev = ["--device", "gpu"] if gpu else []
    # the default work directory: no build product's name (the `wave`
    # target's build/wave is the kernel itself)
    work = os.path.abspath(args.keep or os.path.join(B, "check_wave", str(os.getpid())))
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    os.makedirs(work, exist_ok=True)
    print("check_wave: the wave kernel on the %s, held to this tree's port" % ("GPU" if gpu else "host (the twin)"))
    for p in (wave, unchecked, contract, corpus, cft) + ((host_corpus,) if gpu else ()):
        if not os.path.isfile(p):
            raise SystemExit("check_wave: %s is not built (make wave-host%s)" % (p, "; make HIP=1 wave" if gpu else ""))
        print("  %s, built %s" % (p, built(p)))
    twin = None
    if gpu:
        twin = [os.path.abspath(args.twin)] if args.twin else [wave, "--device", "host"]
        # The proof the GPU ran is its own description, not a backend= the
        # program writes (V0, VALIDATION entry 54): every GPU record carries
        # a `# device` line from the runtime. Before anything runs, the probe
        # opens the device and prints that line, launching nothing and
        # reading no problem (--device-info); --expect, taken as check_gpu.py
        # takes it (empty: any device), must be in it, so a shell that would
        # open another device (cft-gpu without CUDA_VISIBLE_DEVICES: hip:0 is
        # then the 4070) is refused here, with nothing run on it.
        rc, out, err = run([wave] + dev + ["--device-info"])
        dline = next((l for l in out.splitlines() if l.startswith("# device ")), "")
        print("  " + (dline or "no device line: %s" % (err or out).strip()[-200:]))
        if rc != 0 or not dline or (args.expect and args.expect not in dline):
            raise SystemExit("check_wave: REFUSED: the GPU is not the one expected (--expect %r): rc %d, %r"
                             % (args.expect, rc, dline))

    # 1. gate 4 ------------------------------------------------------------
    print("1. gate 4: the arithmetic against libcft's software binary64")
    ncorpus = "4000" if args.quick else "20000"
    rc, out, err = run([corpus] + dev + ["--n", ncorpus])
    for l in out.splitlines():
        if l.startswith(("device:", "wave_corpus:", "corpus:", "text:", "RESULT")) or re.match(r"^\S+ +\d+ cases", l):
            print("    " + l)
    mism = [l for l in out.splitlines() if l.startswith("MISMATCH")]
    for l in mism[:50]:
        print("    " + l)
    # on a GPU the corpus names its device as the records do, and it must
    # be the one expected
    cdev = next((l for l in out.splitlines() if l.startswith("device: ")), "")
    ondev = not gpu or (cdev != "" and (not args.expect or args.expect in cdev))
    verdict(rc == 0 and "RESULT: PASS" in out and not mism and ondev,
            "every result's bits and every flag of %d operations are libcft's (rc %d, %d mismatches)%s"
            % (sum(int(n) for n in re.findall(r"^\S+ +(\d+) cases", out, re.M)), rc, len(mism),
               "" if not gpu else ", on %s" % (cdev[8:].split(" (")[0] if cdev else "NO DEVICE LINE")))
    if gpu:
        # the same corpus as the host build's: one seed drew another corpus
        # under clang than under g++ until the draws were sequenced (MEASURED
        # on the RX 7600, src/wave/wave_corpus.cpp, CASE2), so the GPU
        # build's digest is held to the host build's, made by the host's g++
        dig = re.findall(r"^corpus: .* digest ([0-9a-f]{16})", out, re.M)
        hrc, hout, herr = run([host_corpus, "--n", ncorpus, "--digest-only"])
        hdig = re.findall(r"^corpus: .* digest ([0-9a-f]{16})", hout, re.M)
        verdict(hrc == 0 and len(dig) == 1 and dig == hdig,
                "the GPU build's corpus is the host build's, operand for operand: digest %s, and %s from %s"
                % (dig[0] if dig else "NONE", hdig[0] if hdig else "NONE (rc %d)" % hrc, os.path.basename(host_corpus)))

    # 2. the constants ------------------------------------------------------
    print("2. the constants")
    rc1, o1, _ = run([cft, "--format", "fp64", "--dump-constants"])
    rc2, o2, _ = run([wave, "--dump-constants"])
    c1 = [l for l in o1.splitlines() if l and not l.startswith("constants:")]
    c2 = [l for l in o2.splitlines() if l]
    verdict(rc1 == rc2 == 0 and c1 == c2 and len(c1) > 70,
            "--dump-constants gives the port's %d lines (h, rr, c, d and pc_tol at binary64)" % len(c1))

    # 3. J2 and J4 ----------------------------------------------------------
    print("3. J2 and J4 at the port's --zonal-selftest points")
    rc1, o1, _ = run([cft, "--format", "fp64", "--zonal-selftest"])
    zst = os.path.join(work, "zonal_selftest.txt")
    write(zst, o1)
    rc2, o2, e2 = run([wave] + dev + ["--zonal-selftest-from", zst])
    z1 = [l for l in o1.splitlines() if l.startswith(("zst acc", "zst pot"))]
    z2 = [l for l in o2.splitlines() if l.startswith(("zst acc", "zst pot"))]
    verdict(rc1 == rc2 == 0 and z1 == z2 and len(z1) == 18,
            "%d accelerations and potentials, every one the port's bits (16 bodies of 2 systems, k = 2, active 6, "
            "a test particle with a mass)%s%s" % (len(z1), " in a kernel, a workgroup a system" if gpu else "",
                                                 "" if rc2 == 0 else ": " + e2.strip()[-200:]))

    # 4. records ------------------------------------------------------------
    print("4. records, through tools/compare_run.py --rerun-engine loop, every member sampled")
    nwaves = 3
    steps, sample = (12, 4) if args.quick else (24, 6)
    ring = os.path.join(work, "ring.txt")
    make_ring(ring, 57 * nwaves, 1)
    fly = os.path.join(work, "ring_flyby.txt")
    flyname = flyby_ring(ring, fly, 1)
    heavy = os.path.join(work, "ring_massive_tp.txt")
    massive_test_particles(ring, heavy, 7, 2.0 ** -20)
    probs = os.path.join(root, "data", "problems")
    cases = [
        ("A", "the ring, %d waves with the zonal line, from dt0 600 s" % nwaves, ring,
         ["--dt", "600", "--steps", str(steps), "--sample", str(sample)], nwaves, 7),
        ("B", "the same ring from dt0 1e5 s, far too large", ring,
         ["--dt", "1e5", "--steps", str(steps // 2), "--sample", str(sample // 2)], nwaves, 7),
        ("C", "the ring with %s of wave 1 aimed past Janus, from dt0 100 s" % flyname, fly,
         ["--dt", "100", "--steps", str(steps if args.quick else 30), "--sample", "1"], nwaves, 7),
        ("D1", "kepler_e099 from dt0 0.01", os.path.join(probs, "kepler_e099.txt"),
         ["--dt", "0.01", "--steps", "80", "--sample", "20"], 1, None),
        ("D2", "zonal_saturn from dt0 100 s", os.path.join(probs, "zonal_saturn.txt"),
         ["--dt", "100", "--steps", "60", "--sample", "20"], 1, 2),
        ("D3", "kepler at a fixed step (epsilon 0)", os.path.join(probs, "kepler.txt"),
         ["--dt", "0.01", "--epsilon", "0", "--steps", "30", "--sample", "10"], 1, None),
        ("E", "member 1 of the ring alone (--member 1)", ring,
         ["--member", "1", "--dt", "600", "--steps", str(steps), "--sample", str(sample)], 1, 7),
        ("F", "the ring with every test particle given a mass of 2^-20, from dt0 600 s", heavy,
         ["--dt", "600", "--steps", str(steps), "--sample", str(sample)], nwaves, 7),
    ]
    if not args.quick:
        cases += [("D4", "outer from dt0 10", os.path.join(probs, "outer.txt"), ["--dt", "10", "--steps", "40", "--sample", "10"], 1, None),
                  ("D5", "pythagorean from dt0 0.01", os.path.join(probs, "pythagorean.txt"),
                   ["--dt", "0.01", "--steps", "200", "--sample", "50"], 1, None)]
    records = {}
    for name, what, prob, a, E, n_active in cases:
        rec = os.path.join(work, "%s.rec" % name)
        attd = os.path.join(work, "att_%s" % name)
        os.makedirs(attd, exist_ok=True)
        rc, out, err = run([wave] + dev + ["--problem", prob, "--quiet", "--attempts-dir", attd] + a)
        write(rec, out)
        records[name] = (rec, prob, a, E, out)
        if not verdict(rc == 0, "%s %s: the program ran (rc %d)%s" % (name, what, rc, "" if rc == 0 else ": " + err.strip()[-300:])):
            continue
        if gpu:
            d = [l for l in out.splitlines() if l.startswith("# device ")]
            verdict(len(d) == 1 and d[0] == dline, "%s: the record's one device line is the GPU's" % name)
        rc, cout = compare(rec, prob, cft, E)
        records[name] = records[name] + (cout,)
        members, parts, res = compare_summary(cout)
        ident = sum(1 for m in members if m[2] == "IDENTICAL")
        pid = sum(1 for p in parts if p[1] == "IDENTICAL")
        want = particle_plan(prob, E)
        per, tot = trailers(out)
        # a one-system record of member k (--member k) is compare_run's member k
        label = (lambda s: int(a[a.index("--member") + 1])) if "--member" in a else (lambda s: s)
        cnt = "; ".join("member %d: steps %s, rejected %s, mean passes %s, max %s, cap hits %s" % (
            label(s), c.get("steps_done"), c.get("steps_rejected"), c.get("mean_pc_iterations"),
            c.get("max_pc_iterations"), c.get("iterations_max_exceeded")) for s, c in sorted(per.items()))
        none_said = want > 0 or "particles: none to sample" in cout
        ok = rc == 0 and res == "PASS" and ident == E and len(parts) == want and pid == want and none_said
        verdict(ok, "%s %s: compare_run %s: %d of %d members IDENTICAL, %d of %d particles replayed IDENTICAL (the "
                "plan: %d); %s" % (name, what, res, ident, E, pid, len(parts), want, cnt))
        if not ok:
            for l in cout.splitlines():
                if "FAIL" in l or "REFUSED" in l:
                    print("    " + l)
        if gpu:
            r2, o2, e2 = run(twin + ["--problem", prob, "--quiet"] + a)
            verdict(r2 == 0 and sample_lines(o2) == sample_lines(out) and
                    {s: {k: c.get(k) for k in COUNTERS} for s, c in trailers(o2)[0].items()} ==
                    {s: {k: c.get(k) for k in COUNTERS} for s, c in per.items()},
                    "%s: the GPU's %d sample lines and counters are the host twin's, line for line"
                    % (name, len(sample_lines(out))))
        # the attempts records and schedules: the port's own, under its key
        same, keys, total = 0, 0, 0
        first_rej, late_rej = 0, 0
        for s in range(E):
            k = s if "--member" not in a else int(a[a.index("--member") + 1])
            att, sch = os.path.join(attd, "member%d.att" % k), os.path.join(attd, "member%d.sched" % k)
            pa, ps = os.path.join(work, "port_%s_%d.att" % (name, k)), os.path.join(work, "port_%s_%d.sched" % (name, k))
            base = list(a)
            if "--member" in a:
                i = a.index("--member")
                base = a[:i] + a[i + 2:]
            # the member run alone, as compare_run reruns it and as P3's
            # driver keys a producer's files: --member k; a problem run
            # whole as one system is rerun whole, with no --member (the port
            # refuses --member on a file with no system lines)
            pargs = [cft, "--format", "fp64", "--arith", "fma", "--engine", "loop", "--problem", prob, "--quiet"] +                     (["--member", str(k)] if E > 1 or "--member" in a else []) + base
            r1, _, e1 = run(pargs + ["--attempts-out", pa, "--record-iters", ps])
            r2, kout, _ = run(pargs + ["--run-key"])
            total += 1
            try:
                mine_a = open(att).read().splitlines()
                mine_s = open(sch).read().splitlines()
                port_a = [l.rstrip("\r") for l in open(pa).read().splitlines()]
                port_s = [l.rstrip("\r") for l in open(ps).read().splitlines()]
            except OSError as e:
                print("    %s member %d: %s" % (name, k, e))
                continue
            same += attempts_same(mine_a, mine_s, port_a, port_s)
            keys += r2 == 0 and mine_a[1:2] == ["# run " + kout.strip()]
            outcomes = [l.split()[1] for l in mine_a if l and not l.startswith("#")][:-1]
            first_rej += bool(outcomes) and outcomes[0] == "r"
            late_rej += any(o == "r" for o in outcomes[outcomes.index("a"):]) if "a" in outcomes else 0
        verdict(same == total and keys == total,
                "%s: every member's attempts record and corrector schedule are the port's own, line for line (%d of %d), "
                "under the port's --run-key (%d of %d)" % (name, same, total, keys, total))
        if name == "B":
            verdict(first_rej == E, "B: every wave rejected its first attempt, before any step was accepted (%d of %d)"
                    % (first_rej, E))
        if name == "C":
            verdict(late_rej >= 1, "C: %d wave(s) rejected an attempt AFTER an accepted step" % late_rej)
        if name == "F":
            verdict(sample_lines(out) == sample_lines(records["A"][4]),
                    "F: the test particles' masses move no bit: every sample line is A's (%d lines), as the port's "
                    "testparticle_type 0 makes it; a step that took their reaction on Saturn or their kinetic energy "
                    "would move them" % len(sample_lines(out)))
        if name == "A":
            idv, idl = identity(out)
            verdict(idv.get("contract") == "off" and idv.get("flags") == "checked" and idv.get("fma") == "hardware",
                    "A: the record's identity line says the shipped build: %s" % idl[2:])
        if name == "D1":
            c = per.get(0, {})
            verdict(int(c.get("steps_rejected", 0)) >= 1 and int(c.get("iterations_max_exceeded", 0)) >= 1,
                    "D1: kepler_e099 rejects (%s) and hits the corrector's cap (%s)"
                    % (c.get("steps_rejected"), c.get("iterations_max_exceeded")))
        if n_active is not None and name in ("A", "B", "C", "E"):
            member = int(a[a.index("--member") + 1]) if "--member" in a else None
            phys = ring_physics(out, prob, n_active, member)
            ok, text, _ = physics_verdict(phys, skip=(1,) if name == "C" else ())
            verdict(ok, "%s: the physics%s: %s" % (name, ", the flyby's wave aside" if name == "C" else "", text))
            if name == "C":
                f = phys[1]
                print("    C: the flyby's wave: its particles' distance from Saturn moved %.1f km at most (%s, %.0f km "
                      "from %s at a sample), each swept at least %.4f rad"
                      % (f["dr"], f["circ_who"], f["near"][1], f["near"][0], f["swept"]))

    # 5. controls -------------------------------------------------------------
    print("5. controls, each of which must fail")
    recA, probA, aA, EA, outA = records["A"][:5]
    coutA = records["A"][5] if len(records["A"]) > 5 else ""
    for label, exe, want, wid in (("the flag checks compiled out, contraction off", unchecked, "PASS", ("off", "unchecked")),
                                  ("the flag checks compiled out, a*b + c fused (contraction on)", contract, "FAIL",
                                   ("on", "unchecked"))):
        rec = os.path.join(work, "A_%s.rec" % os.path.basename(exe).split(".")[0])
        rc, out, err = run([exe] + dev + ["--problem", probA, "--quiet"] + aA)
        write(rec, out)
        idv, idl = identity(out)
        rc, cout = compare(rec, probA, cft, EA)
        members, parts, res = compare_summary(cout)
        first = next((l for l in cout.splitlines() if re.match(r"^member \d+ .*: FAIL:", l)), "")
        verdict(res == want and (idv.get("contract"), idv.get("flags")) == wid,
                "contraction control, %s: compare_run %s%s; its identity line: %s" % (
                    label, res, (" (%s)" % first.strip()[:240]) if first else ", %d of %d members IDENTICAL" % (
                        sum(1 for m in members if m[2] == "IDENTICAL"), EA), " ".join(idl.split()[4:])))
    # THE PLANTS, in an ensemble record of the program under test: A itself
    # in --quick (3 waves, 12 steps), P in full (A's ring, 12 steps)
    if args.quick:
        tag, recP, outP, coutP = "A", recA, outA, coutA
    else:
        tag, aP = "P", ["--dt", "600", "--steps", "12", "--sample", "4"]
        recP = os.path.join(work, "P.rec")
        rcp, outP, errp = run([wave] + dev + ["--problem", probA, "--quiet"] + aP)
        write(recP, outP)
        rc, coutP = compare(recP, probA, cft, 3)
        members, parts, res = compare_summary(coutP)
        want = particle_plan(probA, 3)
        verdict(rcp == 0 and rc == 0 and res == "PASS" and sum(1 for m in members if m[2] == "IDENTICAL") == 3
                and len(parts) == want and all(x[1] == "IDENTICAL" for x in parts),
                "P, the plants' record (A's ring, 3 waves, 12 steps, from dt0 600 s): compare_run %s, %d of 3 members "
                "IDENTICAL, %d of %d particles replayed IDENTICAL (the plan: %d)"
                % (res, sum(1 for m in members if m[2] == "IDENTICAL"), sum(1 for x in parts if x[1] == "IDENTICAL"),
                   len(parts), want))
    if EA == 3 and coutP:
        hold_plants(work, tag, outP, coutP, probA, cft)
    else:
        verdict(False, "the plants: no three-member record to plant in (E=%d)" % EA)
    # E's: one hex digit planted in the one-system record, a column on two lines
    recE, probE, aE, _, outE = records["E"][:5]
    lines = outE.splitlines()
    sl = [i for i, l in enumerate(lines) if l.startswith("sample ")]
    nE = Cols(outE).n
    cols = [("t", 3), ("E", 6), ("vz of body %d" % (nE - 1), -4), ("the exact-time pair's t_lo", -1)]
    if args.quick:
        cols = cols[1:2] + cols[3:]
    for cname, tok in cols:
        mut = list(lines)
        planted = 0
        for i in sl[1:3]:
            t = mut[i].split()
            v = t[tok]
            j = len(v) - 1 if "p" not in v else v.index("p") - 1
            if not v[j].isalnum() or v[j] in "x.":
                j = 2
            c = v[j]
            nc = "1" if c != "1" else "2"
            t[tok] = v[:j] + nc + v[j + 1:]
            mut[i] = " ".join(t)
            planted += 1
        rec = os.path.join(work, "E_planted.rec")
        write(rec, "\n".join(mut) + "\n")
        rc, cout = compare(rec, probE, cft, 1)
        line = next((l for l in cout.splitlines() if re.match(r"^member \d+ .*: FAIL:", l)), "")
        where = r"^member 1 \(\S+\): FAIL: first differing line: record line %d \(sample \d+, step \d+\): %s(?: \([^)]*\))?: record " % (
            sl[1] + 1, re.escape(cname))
        verdict(rc == 1 and re.search(where, cout, re.M) is not None and planted == 2,
                "E: a digit planted in %s on %d sample lines of member 1's one-system record: compare_run rc %d: %s"
                % (cname, planted, rc, line.strip()[:260]))
    # the attempts comparison (part 4's, attempts_same()): member 0 of A's
    # attempts record with one dt changed is not the port's, and as written it is
    pa0, att0 = os.path.join(work, "port_A_0.att"), os.path.join(work, "att_A", "member0.att")
    ps0, sch0 = os.path.join(work, "port_A_0.sched"), os.path.join(work, "att_A", "member0.sched")
    try:
        mine_a, mine_s = open(att0).read().splitlines(), open(sch0).read().splitlines()
        port_a = [l.rstrip("\r") for l in open(pa0).read().splitlines()]
        port_s = [l.rstrip("\r") for l in open(ps0).read().splitlines()]
        j = next(k for k, l in enumerate(mine_a) if l and not l.startswith("#"))
        toks = mine_a[j].split()
        bad = list(mine_a)
        bad[j] = " ".join([flip(toks[0])] + toks[1:])
        verdict(attempts_same(mine_a, mine_s, port_a, port_s) and not attempts_same(bad, mine_s, port_a, port_s),
                "the attempts comparison: member 0 of A's attempts record is the port's as written, and not with one "
                "dt changed (its line %d, %s to %s)" % (j + 1, toks[0], flip(toks[0])))
    except (OSError, StopIteration) as e:
        verdict(False, "the attempts comparison: no attempts record of A's member 0 to plant in: %s" % e)
    # bit-identity is not validity (CLAUDE.md): wave 0 of A's ring with its
    # zonal line deleted (not regenerated, so the speeds are still its
    # field's) runs, and this program's record is the port's bit for bit;
    # the physics, held to the field the speeds were made for, must fail it
    noz = os.path.join(work, "ring_no_zonal.txt")
    write(noz, "".join(l for l in open(probA) if not l.startswith("zonal ")))
    za = ["--member", "0"] + aA
    rc1, out1, err1 = run([wave] + dev + ["--problem", noz, "--quiet"] + za)
    rc2, out2, err2 = run([cft, "--format", "fp64", "--arith", "fma", "--engine", "loop", "--problem", noz, "--quiet"] + za)
    write(os.path.join(work, "A_no_zonal.rec"), out1)
    same = rc1 == 0 and rc2 == 0 and sample_lines(out1) == sample_lines(out2) and len(sample_lines(out1)) > 1
    caught, text, refused = False, err1.strip()[-200:], []
    if rc1 == 0:
        # physics_verdict's own decision, and each of the distance and the
        # angle among the criteria that make it
        okp, text, refused = physics_verdict(ring_physics(out1, probA, 7, 0))
        caught = not okp and "circ" in refused and "mm" in refused
    verdict(same and caught,
            "the physics control: wave 0 of A's ring with its zonal line deleted: this program's %d sample lines are "
            "the port's (%s), and physics_verdict() refuses it (by %s), the distance and the angle each: %s"
            % (len(sample_lines(out1)), "IDENTICAL" if same else "NOT identical, rc %d/%d" % (rc1, rc2),
               ", ".join(refused) or "nothing", text))

    # 6. flags ------------------------------------------------------------------
    print("6. flags: the port aborts, and this program stops by name")
    flagcases = [
        ("DIVBYZERO", "two bodies at one position", "G 0x1p+0\nbody a 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
         "body b 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n", 2),
        ("INVALID", "G = 0 and two bodies at one position", "G 0x0p+0\nbody a 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
         "body b 0x1p+0 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n", 1),
        ("OVERFLOW", "two bodies 2^600 apart", "G 0x1p+0\nbody a 0x1p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
         "body b 0x1p+0 0x1p+600 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n", 4),
        ("UNDERFLOW", "two bodies 2^-540 apart", "G 0x1p+0\nbody a 0x1p-40 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0 0x0p+0\n"
         "body b 0x1p-40 0x1p-540 0x0p+0 0x0p+0 0x0p+0 0x1p+0 0x0p+0\n", 8),
    ]
    for fname, what, body, bit in flagcases:
        prob = os.path.join(work, "flag_%s.txt" % fname)
        write(prob, "name flag_%s\n%s" % (fname.lower(), body))
        a = ["--problem", prob, "--dt", "0.01", "--steps", "4", "--sample", "2", "--quiet"]
        r1, o1, e1 = run([cft, "--format", "fp64", "--arith", "fma"] + a)
        r2, o2, e2 = run([wave] + dev + a)
        m1 = re.search(r"raised 0x([0-9a-f]+)", e1)
        verdict(r1 == 3 and r2 == 3 and m1 and int(m1.group(1), 16) & bit and fname in e2,
                "%s (%s): the port stops, rc %d, \"%s\"; this program stops, rc %d, \"%s\"" % (
                    fname, what, r1, (m1.group(0) if m1 else e1.strip()[-80:]), r2,
                    re.sub(r"\. This workload.*", "", e2.strip())[:200]))
        r1, o1, e1 = run([cft, "--format", "fp64", "--arith", "fma", "--no-flag-abort"] + a)
        r2, o2, e2 = run([wave] + dev + ["--no-flag-abort"] + a)
        f1 = re.search(r"flags_seen=0x([0-9a-f]+)", o1)
        f2 = re.search(r"flags_raised=0x([0-9a-f]+)", o2)
        verdict(r1 == 0 and r2 == 0 and f1 and f2 and int(f1.group(1), 16) & 0xf == int(f2.group(1), 16),
                "%s with --no-flag-abort: both run on; the port's flags_seen=0x%s (less inexact) is this program's "
                "flags_raised=0x%s" % (fname, f1.group(1) if f1 else "?", f2.group(1) if f2 else "?"))
    # Two test particles at one position (round 6, G3; P2's open note, as
    # measured). The port's gravity forms every pair of the triangle and
    # discards the test-test pairs, which this program never forms; but
    # both form every pair's ENERGY term at sample 0 (energy_all();
    # wave_step.h's energy()), so both stop there, before any line, on the
    # same flag: INVALID (0/0) when the two are massless, DIVBYZERO when
    # they have a mass (F's 2^-20). With --no-flag-abort both run on, every
    # sample line and counter the same, and the flag words differ as the
    # user documents say: the port's gravity adds DIVBYZERO and INVALID
    # (G/0, then inf * 0) from the pair it discards. A kernel that stopped
    # forming the energy's test-test terms would run on where the port
    # stops, and fails here.
    coincident(work, ring, heavy, cft, wave, dev)

    # 7. the refusals -------------------------------------------------------
    print("7. the refusals: each by name, rc and sentence, before anything runs")
    refusals(work, wave, dev, gpu)

    # 8. the malformed corpus ------------------------------------------------
    print("8. malformed problem files: this program and the port, each by name, and neither by a signal")
    malformed(work, wave, dev, cft)

    if FAILS:
        print("RESULT: FAIL: %d check(s) failed; the work is kept in %s" % (len(FAILS), work))
        return 1
    if not args.keep:
        shutil.rmtree(work, ignore_errors=True)
    print("RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())
