#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# THE WAVE KERNEL'S LADDER (ROADMAP's GPU half; round 6, G3). P2's rate rows
# ran its rungs once each and held two members of each (VALIDATION entry
# 56). This holds a rung's record EVERY MEMBER, against another GPU's record
# of the same problem and against the CPU's - the host twin, and the port
# member by member - with the rung's physics printed beside the verdict.
#
# THE RUNGS, as P2's rate rows ran them (its rates.sh): tools/make_ring.py's
# ring, seed 1, with its zonal line, 527 waves (30,039 particles, about 3 x
# 10^4: the RX 7600's) and 1,755 (100,035, about 10^5: the RTX 5060 Ti's),
# from dt0 600 s, epsilon 1e-9, 362 steps: 10 orbits at GPU-E's 36.2 steps an
# orbit. The wave count is read from the problem file, never typed.
#
#   python3 hw/gpu/ladder.py run --tree T --out DIR --expect TEXT --problem FILE [--problem FILE...]
#   python3 hw/gpu/ladder.py replay --tree T --problem FILE --out DIR (--twin | --port [--jobs J]
#                                   [--order index|spread|rspread] [--members A-B,C,...] [--limit K])
#   python3 hw/gpu/ladder.py compare A B [--att-a DIR --att-b DIR]
#   python3 hw/gpu/ladder.py compare-port A PORTDIR [--att-a DIR]
#   python3 hw/gpu/ladder.py physics REC --problem FILE
#   python3 hw/gpu/ladder.py controls CLEAN OTHER --work DIR [--att-a DIR]
#
# RUN, on a GPU host (the caller holds the GPU's lock): the probe first,
# `build/wave --device gpu --device-info`, whose line must contain --expect
# or nothing runs; then for each problem two runs of build/wave --device gpu:
#   RATE  P2's arguments exactly: --dt 600 --epsilon 1e-9 --steps 362
#         --sample 362 --quiet, one sample at the end: the rate row;
#   HELD  the same with --sample 181 and --attempts-dir: a sample at the
#         half, every member's attempts record and corrector schedule;
# each timed by `date` at its start and end beside the program's own two
# clocks (its trailer's wall_seconds, and kernel_seconds less
# first_launch_seconds, the stepping launches through their synchronize).
# The two runs must agree at step 362 in every member: the held run's last
# line is the rate run's but for the sample's index (where a launch ends,
# and the attempts' logging, move no bit).
#
# REPLAY, on a CPU: --twin runs build/wave_host (the host twin, src/wave/ as
# plain C++) on the whole problem with HELD's arguments; --port runs the port,
# `ias15_cft --format fp64 --arith fma --engine loop --member k` with HELD's
# arguments and --attempts-out and --record-iters, one process a member, as
# tools/compare_run.py reruns a member, and its --run-key, J at a time. A
# member already replayed (its record complete, rc 0) is not run again; a file
# STOP in --out stops the workers taking new members. --order spread takes the
# members in bit-reversed index order, so that any prefix spreads over the
# ring's radii (P2's waves are sorted by radius); rspread takes the same order
# from its end, whose every prefix spreads too, so two hosts can take one rung
# from its two ends and meet without running a member twice.
#
# COMPARE: two records of one problem from the wave program (two GPUs, or a
# GPU and the twin), member by member, line by line, value by value. Set
# aside, by name and printed: the header's backend= value, the `# identity`
# line (the compiler), the `# device` line(s) and the totals line's timings
# (TIMINGS). Every other line must be the same, every member's sample lines
# and trailer counters among them: a sample line token by token, its lead
# tokens (the word "sample", the sample's index, the step) as well as its
# values, every token that differs counted toward the member's verdict, and
# both records' steps held to the schedule (round 6, G3b: a lead token's
# difference had been noted and never counted, and B's steps never held, so
# VG3's planted index and step passed). COMPARE-PORT: a wave record against a
# directory of the port's member<k>.rec, one-system --member records: each
# member's sample lines (A's less its "system k"), its five counters, its
# bodies, and the run's header fields (RUN_FIELDS). With --att-a (and --att-b),
# every member's attempts record and schedule, line for line, and (against
# the port's) under the port's own --run-key. compare takes --att-a and
# --att-b together or neither, and refuses one alone (round 6, G3b: it had
# then compared no attempts record and said nothing). compare-port FAILs
# unless the port's member set is complete: every member 0..E-1 there, with
# its whole record (round 6, G3b: ten of 527 members, or a set with one
# member cut short and set aside as incomplete, had passed, VG3 MEASURED).
#
# THE COUNT RULE (check_wave's, VALIDATION entry 56): a comparison that
# reports a member IDENTICAL must have compared, value by value, the record's
# own count - its sample lines for that member, at the width its `# columns:`
# line and that member's `# body` lines make (390 values a line for a 64-body
# wave) - counted from the record here, never taken from the comparison's own
# loops. The closing verdict holds every member to it, and the members
# compared to the record's E.
#
# PHYSICS, beside every verdict (bit-identity is not validity; CLAUDE.md):
# every member's steps, its rejections and cap hits, the flags raised (a flag
# stops the program, rc 3, before its trailer, so a complete record had no
# stop), and the energy, each member's largest |E - E0| / |E0| over its
# samples, ASSERTED against check_wave's E_BOUND; and check_wave's own
# ring_physics() over every system, PRINTED, not asserted: the gate's bounds
# were derived for its short runs, and over 10 orbits some particles pass
# close to a moon (P2 measured 77 of 1,755 systems past MM_BOUND).
#
# CONTROLS: one copy of a record with values planted - nine values in five
# members, on more than one line of a member and on its first, middle and last
# sample lines, the schedule's columns, a massive body's and a test particle's
# coordinate and the exact-time pair, a member's trailer counters and the
# totals' - each found apart from the planting (the copy must differ from the
# clean record at exactly the planned places, or the control is refused);
# compare must FAIL exactly the planted members, each by its line and column,
# with its planted count, and leave every other member IDENTICAL. Then THE
# COLUMN SWEEP, a second copy with every value a line holds planted once, each
# in a member of its own (a rung has more members than a line has values),
# and then the line's two lead tokens a plant can change, the sample's index
# and the step: a plant holds only the column it sits in (CLAUDE.md), so every
# column has one; compare must FAIL exactly those members, each by its sample,
# step and column. Then THE LEAD TOKENS (round 6, G3b): a third copy with the
# sample's index planted on one member's middle line and another's last, and
# the step likewise, compared as the second record and then as the first, so
# each is planted in each record: compare must FAIL exactly those four members,
# each by the token it names. Then MUTANTS of this file's comparison, each one
# edit that must land exactly once or the mutant is refused: each must fail
# the count rule, the planted copy, the lead tokens or the sweep - one counts
# a middle column it never compares, which only the sweep can see, and three
# drop a lead token (b8e8653's fault among them). With --port DIR (the
# port's replays of the rung), THE MEMBER SET (round 6, G3b): compare-port
# against a copy of DIR with only its first ten members, and against a copy
# with one member's record cut before its totals line, each made and
# measured apart from the making, must FAIL the member set by name; and
# compare with --att-a alone, and with --att-b alone, must refuse.

import argparse
import concurrent.futures
import hashlib
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(os.path.dirname(here))
sys.path.insert(0, os.path.join(root, "tools"))
import check_wave  # noqa: E402  ring_physics, physics_verdict, trailers, the bounds, flip

EXE = ".exe" if os.name == "nt" else ""
TIMINGS = ("wall_seconds", "kernel_seconds", "first_launch_seconds", "launches", "system_steps_per_s")
COUNTERS = check_wave.COUNTERS
BASE = ["--dt", "600", "--epsilon", "1e-9", "--steps", "362"]
RATE = BASE + ["--sample", "362", "--quiet"]          # P2's rates.sh, exactly
HELD = BASE + ["--sample", "181", "--quiet"]
RUN_FIELDS = ("format", "problem", "N", "steps", "sample", "cs", "arith", "pc_tol_shift", "max_iter")
FAILS = []


class Refused(Exception):
    pass


def verdict(ok, text):
    print("  %s %s" % ("ok  " if ok else "FAIL", text))
    if not ok:
        FAILS.append(text)
    return ok


def run(cmd, env=None):
    p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, env=env)
    return p.returncode, p.stdout, p.stderr


def date_now():
    """The host's own `date`, as the brief asks (G4: a clock inside WSL may
    read short), with its epoch seconds; Python's wall clock where there is
    no POSIX date (the desktop's Python)."""
    if os.name != "nt" and shutil.which("date"):
        rc, out, _ = run(["date", "+%s.%N %F %T.%N %z"])
        if rc == 0 and out.strip():
            e, txt = out.strip().split(" ", 1)
            return float(e), txt
    t = time.time()
    return t, time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(t)) + ".%06d" % int((t % 1) * 1e6)


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def kv(words):
    return dict(w.split("=", 1) for w in words if "=" in w)


def problem_systems(path):
    """The wave count of a problem file: its system lines (1 if none)."""
    n = sum(1 for l in open(path) if l.startswith("system ") or l.strip() == "system")
    return max(1, n)


def expected_samples(steps, sample):
    """The steps a record's sample lines are at: 0, then each block's end
    (src/ias15_cft.c main()'s loop; wave_main.cpp's is the same)."""
    at, done = [0], 0
    while done < steps:
        done += min(sample, steps - done)
        at.append(done)
    return at


# ---- a record, read ------------------------------------------------------------
class Rec:
    """One record as this repository writes it: its header words, identity,
    device lines, columns, members' names and `# body` lines, every member's
    sample lines (line number, tokens), the per-system trailers, the totals,
    and every other line by number."""

    def __init__(self, path):
        self.path = path
        with open(path, encoding="ascii", errors="replace") as f:
            lines = f.read().split("\n")
        if lines and lines[-1] == "":
            lines.pop()
        self.lines = [l.rstrip("\r") for l in lines]
        first = self.lines[0] if self.lines else ""
        if first == "# cft-rebound ias15 ensemble record v1":
            self.ens = True
        elif first == "# cft-rebound ias15 record v1":
            self.ens = False
        else:
            raise Refused("%s is not a cft-rebound record (its first line is %r)" % (path, first[:60]))
        self.head, self.head_line, self.identity, self.device, self.columns = {}, None, None, [], None
        self.names, self.bodies, self.samples, self.trail = {}, {}, {}, {}
        self.totals, self.totals_line, self.other = None, None, []
        cur = None if self.ens else 0
        for i, l in enumerate(self.lines, 1):
            if i == 1:
                continue
            if self.ens and l.startswith("system "):
                t = l.split()
                self.samples.setdefault(int(t[1]), []).append((i, t))
            elif not self.ens and l.startswith("sample "):
                self.samples.setdefault(0, []).append((i, l.split()))
            elif l.startswith("# program="):
                self.head_line, self.head = (i, l), kv(l[2:].split())
            elif l.startswith("# identity "):
                self.identity = l
            elif l.startswith("# device "):
                self.device.append(l)
            elif l.startswith("# columns:"):
                self.columns = l
            elif l.startswith("# steps_done="):
                self.totals_line, self.totals = (i, l), kv(l[2:].split())
            elif re.match(r"^# system \d+ steps_done=", l):
                self.trail[int(l.split()[2])] = kv(l.split()[3:])
            elif self.ens and re.match(r"^# system \d+ \S+$", l):
                cur = int(l.split()[2])
                self.names[cur] = l.split()[3]
            elif l.startswith("# body "):
                self.bodies.setdefault(cur, []).append(l)
            else:
                self.other.append((i, l))
        if not self.ens:
            self.names[0] = self.head.get("system", self.head.get("problem", "?"))
            if self.totals is not None:
                self.trail[0] = {k: self.totals.get(k) for k in COUNTERS}
        if self.columns is None or self.head_line is None:
            raise Refused("%s has no %s line" % (path, "`# columns:`" if self.columns is None else "`# program=`"))
        words = self.columns.split(":", 1)[1].split()

        def between(a, b):
            return words[words.index(a) + 1:words.index(b)]
        try:
            self.scal = between("step", "then")
            self.per = between("body", ";")
            self.pair = words[words.index("pair") + 1:]
        except ValueError:
            raise Refused("%s: its `# columns:` line is not one this reads: %r" % (path, self.columns))
        self.lead = 5 if self.ens else 3             # [system s] sample k step
        self.E = int(self.head.get("E", "1")) if self.ens else 1

    def width(self, s):
        """The values on member s's sample line: its scalars, six a body of its
        `# body` lines, the exact-time pair - from the record."""
        return len(self.scal) + len(self.bodies.get(s, [])) * len(self.per) + len(self.pair)

    def colname(self, s, j):
        """The name of value j (0-based, after the lead tokens) of member s's line."""
        ns, np_ = len(self.scal), len(self.bodies.get(s, [])) * len(self.per)
        if j < ns:
            return self.scal[j]
        if j < ns + np_:
            b, c = divmod(j - ns, len(self.per))
            return "%s of body %d" % (self.per[c], b)
        if j == ns + np_:
            return "the pair's '|'"
        return "the exact-time pair's %s" % self.pair[j - ns - np_ - 1]


LEAD = ("the word 'sample'", "the sample's index", "the step")


def compare_lines(ra, sa, la, rb, lb):
    """Member sa's sample lines of record ra (la) against lb of rb, token by
    token: (lines compared, values compared, tokens that differ, the first
    difference's text). The values are the tokens after the lead, which THE
    COUNT RULE counts; the lead tokens - the word "sample", the sample's
    index and its step (LEAD) - are compared too, and each that differs
    counts toward the verdict as a value does (round 6, G3b: VG3 measured an
    index planted in either record, and a step planted in the second, called
    IDENTICAL; the difference had been noted as text and never counted). The
    member's own "system s" needs no comparing: it is what the line was
    filed under."""
    nlines = nvals = ndiff = 0
    first = None
    for (ia, ta), (ib, tb) in zip(la, lb):
        nlines += 1
        ka, kb = ta[ra.lead - 3:ra.lead], tb[rb.lead - 3:rb.lead]
        for j in range(len(LEAD)):
            u = ka[j] if j < len(ka) else "(none)"
            v = kb[j] if j < len(kb) else "(none)"
            if u != v:
                ndiff += 1                                  # a lead token
                if first is None:
                    first = "line %d (sample %s, step %s), %s: %s against %s" % (
                        ia, ta[ra.lead - 2], ta[ra.lead - 1], LEAD[j], u, v)
        va, vb = ta[ra.lead:], tb[rb.lead:]
        if len(va) != len(vb):
            ndiff += 1
            if first is None:
                first = "line %d: %d tokens against %d" % (ia, len(va), len(vb))
            continue
        for j in range(len(va)):
            if va[j] == "|" and vb[j] == "|":
                continue
            nvals += 1
            if va[j] != vb[j]:
                ndiff += 1
                if first is None:
                    first = "line %d (sample %s, step %s), %s: %s against %s" % (
                        ia, ta[ra.lead - 2], ta[ra.lead - 1], ra.colname(sa, j), va[j], vb[j])
    return nlines, nvals, ndiff, first


def hold_count(ra, s, nlines, nvals, want_lines):
    """THE COUNT RULE for member s: lines and values compared against the
    record's own count."""
    w = ra.width(s)
    return nlines == want_lines and nvals == want_lines * w, w


def structure(ra, rb, port=False):
    """Everything outside the members' lines: (ok, the lines that say why)."""
    notes, bad = [], []
    ha, hb = ra.head, rb.head
    if port:
        for k in RUN_FIELDS:
            if ha.get(k) != hb.get(k):
                bad.append("the header's %s: %s against %s" % (k, ha.get(k), hb.get(k)))
        notes.append("set aside: the producers' own header words (A: program=%s engine=%s backend=%s; B: program=%s "
                     "engine=%s backend=%s), both identity lines, A's %d device line(s), the port's `# route` lines and "
                     "both trailers' other keys" % (ha.get("program"), ha.get("engine"), ha.get("backend"),
                                                    hb.get("program"), hb.get("engine"), hb.get("backend"), len(ra.device)))
    else:
        wa = [w for w in ra.head_line[1].split() if not w.startswith("backend=")]
        wb = [w for w in rb.head_line[1].split() if not w.startswith("backend=")]
        if wa != wb or ra.ens != rb.ens:
            bad.append("the header lines differ beyond backend=: %r against %r" % (ra.head_line[1][:200], rb.head_line[1][:200]))
        if [l for _, l in ra.other] != [l for _, l in rb.other]:
            da = [l for _, l in ra.other if l not in [m for _, m in rb.other]]
            db = [l for _, l in rb.other if l not in [m for _, m in ra.other]]
            bad.append("the other header lines differ: %r against %r" % (da[:2], db[:2]))
        # the identity's words but the compiler: the same version, source and
        # build (contract=off, fma=hardware, flags=checked) on both sides
        ia = kv((ra.identity or "").split()[2:])
        ib = kv((rb.identity or "").split()[2:])
        ca, cb = ia.pop("compiler", None), ib.pop("compiler", None)
        if not ia or ia != ib:
            bad.append("the identity lines differ beyond compiler=: %r against %r" % (ia, ib))
        notes.append("set aside: backend=%s against backend=%s; the identity's compiler=%s against compiler=%s (its "
                     "other words held: %s); device %r against %r"
                     % (ha.get("backend"), hb.get("backend"), (ca or "")[:60], (cb or "")[:60],
                        " ".join("%s=%s" % kv_ for kv_ in sorted(ia.items())), [d[9:80] for d in ra.device],
                        [d[9:80] for d in rb.device]))
    if ra.columns.split(":", 1)[1].replace(" system s ", " ", 1).split() != rb.columns.split(":", 1)[1].replace(" system s ", " ", 1).split():
        bad.append("the `# columns:` lines differ: %r against %r" % (ra.columns, rb.columns))
    for pat in ("# dt0=", "# active ", "# zonal "):
        la = [l for _, l in ra.other if l.startswith(pat)]
        lb = [l for _, l in rb.other if l.startswith(pat)]
        if la != lb:
            bad.append("the %s line(s) differ: %r against %r" % (pat.strip(), la, lb))
    return bad, notes


def compare(a, b, att_a=None, att_b=None, quiet_members=False):
    """compare: two wave records of one problem, every member."""
    if bool(att_a) != bool(att_b):
        raise Refused("--att-a and --att-b go together: with %s alone no attempts record or schedule would be "
                      "compared" % ("--att-a" if att_a else "--att-b"))
    ra, rb = Rec(a), Rec(b)
    print("compare %s (A, %d lines) against %s (B, %d lines)" % (a, len(ra.lines), b, len(rb.lines)))
    bad, notes = structure(ra, rb)
    for n in notes:
        print("  " + n)
    verdict(not bad, "the records' header, columns, dt0, active and zonal lines agree%s" % ("" if not bad else ": " + "; ".join(bad)))
    E = ra.E
    steps, sample = int(ra.head["steps"]), int(ra.head["sample"])
    at = expected_samples(steps, sample)
    verdict(ra.E == rb.E and sorted(ra.names) == list(range(E)) and ra.names == rb.names and ra.bodies == rb.bodies,
            "both records hold the same %d members, by index, name and `# body` lines (%s .. %s)"
            % (E, ra.names.get(0), ra.names.get(E - 1)))
    ident = failed = 0
    counts_bad, values = [], 0
    for s in range(E):
        la, lb = ra.samples.get(s, []), rb.samples.get(s, [])
        steps_a = [int(t[ra.lead - 1]) for _, t in la]
        steps_b = [int(t[rb.lead - 1]) for _, t in lb]
        nl, nv, nd, first = compare_lines(ra, s, la, rb, lb)
        ok_count, w = hold_count(ra, s, nl, nv, len(at))
        values += nv
        if not ok_count:
            counts_bad.append("member %d: %d lines and %d values compared, where its %d sample lines at %d values make %d"
                              % (s, nl, nv, len(at), w, len(at) * w))
        ca = {k: ra.trail.get(s, {}).get(k) for k in COUNTERS}
        cb = {k: rb.trail.get(s, {}).get(k) for k in COUNTERS}
        cdiff = [k for k in COUNTERS if ca[k] != cb[k] or ca[k] is None]
        # both records' steps held to the schedule (round 6, G3b: B's had not been)
        complete = steps_a == at and steps_b == at
        if nd == 0 and not cdiff and complete:
            ident += 1
            if not quiet_members:
                print("member %d (%s): IDENTICAL: %d samples, %d values and their lead tokens; counters %s"
                      % (s, ra.names.get(s), nl, nv, " ".join("%s=%s" % (k, ca[k]) for k in COUNTERS)))
        else:
            failed += 1
            why = []
            if nd:
                why.append("%d value(s) differ; first: %s" % (nd, first))
            if not complete:
                why.append("its sample lines are at steps %s in A and %s in B, where %s are wanted" % (steps_a, steps_b, at))
            if cdiff:
                why.append("counters differ: %s" % ", ".join("%s %s against %s" % (k, ca[k], cb[k]) for k in cdiff))
            print("member %d (%s): FAIL: %s" % (s, ra.names.get(s), "; ".join(why)))
    ta = {k: v for k, v in (ra.totals or {}).items() if k not in TIMINGS}
    tb = {k: v for k, v in (rb.totals or {}).items() if k not in TIMINGS}
    tdiff = sorted(k for k in set(ta) | set(tb) if ta.get(k) != tb.get(k))
    verdict(not tdiff and ra.totals is not None, "the totals line agrees but for its timings, set aside by name (%s): %s"
            % (", ".join(TIMINGS), "every other key" if not tdiff else "NOT SO: " + ", ".join(
                "%s %s against %s" % (k, ta.get(k), tb.get(k)) for k in tdiff)))
    verdict(not counts_bad and ident + failed == E,
            "THE COUNT RULE: every member compared its record's own %d sample lines at its own width, %d values in all "
            "(%d members)%s" % (len(at), values, ident + failed, "" if not counts_bad else ": NOT SO: " + "; ".join(counts_bad[:5])))
    verdict(failed == 0, "%d of %d members IDENTICAL, bit for bit, every sample line and counter" % (ident, E))
    if att_a and att_b:
        compare_att(att_a, att_b, range(E), port=False)
    return ident, failed


def compare_att(da, db, members, port=False, key_of=None):
    """Every member's attempts record and schedule, A's against B's, line for
    line; against the port's, also its key line against the port's
    --run-key (key_of(k))."""
    same = keys = n = 0
    first = []
    for k in members:
        n += 1
        try:
            aa = [l.rstrip("\r") for l in open(os.path.join(da, "member%d.att" % k)).read().splitlines()]
            asch = [l.rstrip("\r") for l in open(os.path.join(da, "member%d.sched" % k)).read().splitlines()]
            ba = [l.rstrip("\r") for l in open(os.path.join(db, "member%d.att" % k)).read().splitlines()]
            bsch = [l.rstrip("\r") for l in open(os.path.join(db, "member%d.sched" % k)).read().splitlines()]
        except OSError as e:
            first.append("member %d: %s" % (k, e))
            continue
        ok = check_wave.attempts_same(aa, asch, ba, bsch) and len(aa) > 3 and len(asch) > 3
        same += ok
        if not ok and len(first) < 5:
            first.append("member %d: %s" % (k, "the attempts record" if aa != ba else "the schedule"))
        if port and key_of:
            keys += aa[1:2] == ["# run " + key_of(k)]
    verdict(same == n, "every member's attempts record and corrector schedule, line for line: %d of %d%s"
            % (same, n, "" if not first else "; " + "; ".join(first)))
    if port and key_of:
        verdict(keys == n, "every member's attempts record is filed under the port's own --run-key: %d of %d" % (keys, n))
    return same, n


def compare_port(a, pdir, att_a=None):
    """compare-port: a wave record against the port's member<k>.rec files."""
    ra = Rec(a)
    found = sorted(int(m.group(1)) for m in (re.match(r"^member(\d+)\.rec$", f) for f in os.listdir(pdir)) if m)
    print("compare-port %s (A, E=%d) against the port's member records in %s: %d found" % (a, ra.E, pdir, len(found)))
    steps, sample = int(ra.head["steps"]), int(ra.head["sample"])
    at = expected_samples(steps, sample)
    ident = failed = values = 0
    counts_bad, incomplete, refused = [], [], []
    for k in found:
        p = os.path.join(pdir, "member%d.rec" % k)
        try:
            rb = Rec(p)
        except Refused as e:
            refused.append(str(e))
            continue
        if rb.totals is None:
            incomplete.append(k)
            continue
        bad, _ = structure(ra, rb, port=True)
        if rb.head.get("member") != str(k) or rb.head.get("system") != ra.names.get(k):
            bad.append("the port's record is member=%s system=%s, not member %d (%s)"
                       % (rb.head.get("member"), rb.head.get("system"), k, ra.names.get(k)))
        if rb.bodies.get(0) != ra.bodies.get(k):
            bad.append("its `# body` lines are not member %d's" % k)
        fl = int(rb.totals.get("flags_seen", "0x0"), 16)
        if fl & 0xf:
            bad.append("the port raised flags_seen=0x%02x" % fl)
        la, lb = ra.samples.get(k, []), rb.samples.get(0, [])
        nl, nv, nd, first = compare_lines(ra, k, la, rb, lb)
        ok_count, w = hold_count(ra, k, nl, nv, len(at))
        values += nv
        if not ok_count:
            counts_bad.append("member %d: %d lines, %d values, where %d lines at %d make %d" % (k, nl, nv, len(at), w, len(at) * w))
        ca = {c: ra.trail.get(k, {}).get(c) for c in COUNTERS}
        cb = {c: rb.totals.get(c) for c in COUNTERS}
        cdiff = [c for c in COUNTERS if ca[c] != cb[c] or ca[c] is None]
        steps_b = [int(t[rb.lead - 1]) for _, t in lb]
        if nd == 0 and not cdiff and not bad and steps_b == at:
            ident += 1
        else:
            failed += 1
            print("member %d (%s): FAIL against the port: %s" % (k, ra.names.get(k), "; ".join(
                bad + (["%d value(s) differ; first: %s" % (nd, first)] if nd else []) +
                (["counters: %s" % ", ".join("%s %s against %s" % (c, ca[c], cb[c]) for c in cdiff)] if cdiff else []) +
                ([] if steps_b == at else ["the port's lines are at steps %s" % steps_b]))))
    if refused or incomplete:
        print("  not compared: %d incomplete (still running, or stopped): %s; %d refused: %s"
              % (len(incomplete), compress(incomplete), len(refused), "; ".join(refused[:3])))
    done = [k for k in found if k not in incomplete]
    # the member set (round 6, G3b): every member of the rung, each with the
    # port's whole record; a partial set is not a rung compared
    missing = sorted(set(range(ra.E)) - set(found))
    extra = sorted(set(found) - set(range(ra.E)))
    whole = [k for k in found if k not in incomplete and 0 <= k < ra.E]
    verdict(not missing and not extra and not incomplete and not refused and len(whole) == ra.E,
            "the port's member set is complete: %d of the rung's %d members have the port's whole record%s"
            % (len(whole) - len(refused), ra.E, "" if not (missing or extra or incomplete or refused) else ": NOT SO: " +
               "; ".join(x for x in ("missing %s" % compress(missing) if missing else "",
                                     "incomplete %s" % compress(incomplete) if incomplete else "",
                                     "refused %d" % len(refused) if refused else "",
                                     "not members of the rung %s" % compress(extra) if extra else "") if x)))
    verdict(not counts_bad, "THE COUNT RULE: every member compared its record's own %d sample lines at its own width, "
            "%d values in all (%d members)%s" % (len(at), values, ident + failed,
                                                  "" if not counts_bad else ": NOT SO: " + "; ".join(counts_bad[:5])))
    verdict(failed == 0 and not refused and ident == len(done),
            "%d of %d members replayed by the port IDENTICAL, bit for bit, every sample line and counter; the members: %s"
            % (ident, len(done), compress(done)))
    if att_a:
        compare_att(att_a, pdir, done, port=True,
                    key_of=lambda k: open(os.path.join(pdir, "member%d.key" % k)).read().strip())
    return ident, failed, done


def compress(ks):
    """0-3,7,9-10"""
    out, ks = [], sorted(ks)
    i = 0
    while i < len(ks):
        j = i
        while j + 1 < len(ks) and ks[j + 1] == ks[j] + 1:
            j += 1
        out.append(str(ks[i]) if i == j else "%d-%d" % (ks[i], ks[j]))
        i = j + 1
    return ",".join(out) or "none"


# ---- the physics ---------------------------------------------------------------
def physics(rec, prob):
    """A rung's physics beside its bits: steps, rejections, cap hits and passes,
    flags and stops, the energy (asserted), check_wave's ring physics
    (printed)."""
    r = Rec(rec)
    text = "\n".join(r.lines) + "\n"
    steps = int(r.head["steps"])
    E = r.E
    done = [int(r.trail.get(s, {}).get("steps_done", -1)) for s in range(E)]
    rej = sum(int(r.trail.get(s, {}).get("steps_rejected", 0)) for s in range(E))
    rej_m = [s for s in range(E) if int(r.trail.get(s, {}).get("steps_rejected", 0))]
    caps = sum(int(r.trail.get(s, {}).get("iterations_max_exceeded", 0)) for s in range(E))
    mx = max(int(r.trail.get(s, {}).get("max_pc_iterations", 0)) for s in range(E))
    flags = (r.totals or {}).get("flags_raised", (r.totals or {}).get("flags_seen", "?"))
    print("physics of %s (%d members, %s):" % (os.path.basename(rec), E, r.head.get("problem")))
    verdict(all(d == steps for d in done), "every member made its %d steps (%d of %d)" % (
        steps, sum(1 for d in done if d == steps), E))
    print("    rejections: %d, in %d member(s)%s; cap hits %d; at most %d corrector passes an attempt; mean %s"
          % (rej, len(rej_m), (" (%s)" % compress(rej_m)) if rej_m else "", caps, mx, (r.totals or {}).get("mean_pc_iterations")))
    fl = int(flags, 16) if flags not in ("?", None) else None
    verdict(fl is not None and fl & 0xf == 0 and r.totals is not None,
            "no flag but inexact was raised (flags_raised=%s) and no system stopped: a stop ends the program, rc 3, before "
            "this trailer, which is here" % flags)
    jE = r.scal.index("E")
    worst = (0.0, None)
    dEs = []
    for s in range(E):
        es = [float.fromhex(t[r.lead + jE]) for _, t in r.samples.get(s, [])]
        if not es:
            continue
        d = max(abs(e - es[0]) / abs(es[0]) for e in es)
        dEs.append(d)
        if d >= worst[0]:
            worst = (d, s)
    dEs.sort()
    verdict(worst[1] is not None and worst[0] <= check_wave.E_BOUND,
            "the energy: each member's largest |E - E0| / |E0| over its samples is %.2e at most (member %s, %s), median "
            "%.2e; check_wave's bound is %.0e" % (worst[0], worst[1], r.names.get(worst[1]), dEs[len(dEs) // 2] if dEs else 0,
                                                  check_wave.E_BOUND))
    na = None
    for l in open(prob):
        if l.startswith("active "):
            na = int(l.split()[1])
    if na is None:
        print("    no active line: the ring physics is not read")
        return
    ph = check_wave.ring_physics(text, prob, na)
    okp, ptext, refused = check_wave.physics_verdict(ph)
    mm = sorted(abs(v["mm"]) for v in ph.values())
    over = sorted(s for s, v in ph.items() if abs(v["mm"]) > check_wave.MM_BOUND)
    dr = sorted(v["dr"] for v in ph.values())
    print("    the ring (check_wave's ring_physics, printed, not asserted on a 10-orbit run): %s" % ptext)
    print("    over the members: each one's worst |mm| has median %.1e, and %d of %d exceed %.0e%s; each one's largest "
          "change of distance from Saturn at the samples has median %.3f km and is %.3f km at most"
          % (mm[len(mm) // 2], len(over), len(ph), check_wave.MM_BOUND, (" (%s)" % compress(over)) if over else "",
             dr[len(dr) // 2], dr[-1]))


# ---- the GPU runs -----------------------------------------------------------------
def trailer_times(text):
    tot = {}
    for l in text.splitlines():
        if l.startswith("# steps_done="):
            tot = kv(l[2:].split())
    return tot


def cmd_run(args):
    tree = os.path.abspath(args.tree)
    wave = os.path.join(tree, "build", "wave" + EXE)
    os.makedirs(args.out, exist_ok=True)
    print("ladder run: %s, built %s; out %s" % (wave, check_wave.built(wave), os.path.abspath(args.out)))
    rc, out, err = run([wave, "--device", "gpu", "--device-info"])
    dline = next((l for l in out.splitlines() if l.startswith("# device ")), "")
    print("  probe: " + (dline or (err or out).strip()[-200:]))
    if rc != 0 or not dline or (args.expect and args.expect not in dline):
        print("ladder: REFUSED: the GPU is not the one expected (--expect %r): rc %d" % (args.expect, rc))
        return 2
    rows = []
    for prob in args.problem:
        W = problem_systems(prob)
        print("rung %d waves: %s, sha256 %s" % (W, prob, sha256(prob)))
        recs = {}
        for kind, a in (("rate", RATE), ("held", HELD)):
            rec = os.path.join(args.out, "%s_%d.rec" % (kind, W))
            cmd = [wave, "--device", "gpu", "--problem", prob] + a
            if kind == "held":
                attd = os.path.join(args.out, "att_%d" % W)
                shutil.rmtree(attd, ignore_errors=True)
                os.makedirs(attd)
                cmd += ["--attempts-dir", attd]
            e0, d0 = date_now()
            rc, out, err = run(cmd)
            e1, d1 = date_now()
            with open(rec, "w", newline="\n") as f:
                f.write(out)
            tt = trailer_times(out)
            ks, fs, ws = (float(tt.get(k, "nan")) for k in ("kernel_seconds", "first_launch_seconds", "wall_seconds"))
            ss = int(tt.get("system_steps", "0"))
            dev = [l for l in out.splitlines() if l.startswith("# device ")]
            print("  %s: %s" % (kind, " ".join(cmd[1:])))
            print("    date %s to %s: %.3f s by date; rc %d; the program's clocks: kernel %.3f s (kernel_seconds %.3f less "
                  "first_launch_seconds %.3f), wall_seconds %.3f, launches %s; %d system-steps: %.0f a second by the kernel "
                  "clock, %.0f by wall_seconds, %.0f by date"
                  % (d0, d1, e1 - e0, rc, ks - fs, ks, fs, ws, tt.get("launches"), ss, ss / (ks - fs) if ks > fs else 0,
                     ss / ws if ws > 0 else 0, ss / (e1 - e0) if e1 > e0 else 0))
            verdict(rc == 0 and len(dev) == 1 and dev[0] == dline and ss == W * 362,
                    "%s run of %d waves: rc %d, its one device line the probe's, %d system-steps" % (kind, W, rc, ss))
            recs[kind] = rec
            rows.append((W, kind, d0, d1, e1 - e0, ks - fs, ws, ss))
        # the held run's last line in every member is the rate run's but for
        # the sample's index; and every member's other lines are where they
        # should be
        ra, rb = Rec(recs["rate"]), Rec(recs["held"])
        same = 0
        for s in range(W):
            la, lb = ra.samples.get(s, []), rb.samples.get(s, [])
            if la and lb and la[-1][1][ra.lead - 1:] == lb[-1][1][rb.lead - 1:] and la[0][1] == lb[0][1]:
                same += 1
        verdict(same == W, "rung %d: the held run's sample 0 and step-362 lines are the rate run's in %d of %d members "
                "(the sample's index aside): where a launch ends and the attempts' logging move no bit" % (W, same, W))
    print("ladder rows (one run a row): waves, run, date start, date end, s by date, kernel clock s, wall_seconds, "
          "system-steps")
    for r in rows:
        print("  %d %s %s %s %.3f %.3f %.3f %d" % r)
    return 1 if FAILS else 0


# ---- the CPU replays --------------------------------------------------------------
def spread(n):
    """0..n-1 in bit-reversed order: any prefix spreads over the indices."""
    bits = max(1, (n - 1).bit_length())
    order = []
    for i in range(1 << bits):
        j = int(format(i, "0%db" % bits)[::-1], 2)
        if j < n:
            order.append(j)
    return order


def parse_members(spec, n):
    out = []
    for part in spec.split(","):
        if "-" in part:
            a, b = part.split("-")
            out += list(range(int(a), int(b) + 1))
        elif part:
            out.append(int(part))
    return [k for k in out if 0 <= k < n]


def complete(rec):
    try:
        with open(rec, encoding="ascii", errors="replace") as f:
            return any(l.startswith("# steps_done=") for l in f)
    except OSError:
        return False


def cmd_replay(args):
    tree = os.path.abspath(args.tree)
    prob = os.path.abspath(args.problem)
    W = problem_systems(prob)
    os.makedirs(args.out, exist_ok=True)
    if args.twin:
        twin = os.path.join(tree, "build", "wave_host" + EXE)
        attd = os.path.join(args.out, "att")
        shutil.rmtree(attd, ignore_errors=True)
        os.makedirs(attd)
        cmd = [twin, "--problem", prob] + HELD + ["--attempts-dir", attd]
        print("replay, the host twin: %s (built %s) on %d waves; %s" % (twin, check_wave.built(twin), W, " ".join(cmd[1:])))
        e0, d0 = date_now()
        rc, out, err = run(cmd)
        e1, d1 = date_now()
        with open(os.path.join(args.out, "held_%d.rec" % W), "w", newline="\n") as f:
            f.write(out)
        tt = trailer_times(out)
        print("  %s to %s: %.1f s by the clock; rc %d; wall_seconds %s; %s system-steps" % (
            d0, d1, e1 - e0, rc, tt.get("wall_seconds"), tt.get("system_steps")))
        return 0 if rc == 0 else 1
    cft = os.path.join(tree, "build", "ias15_cft" + EXE)
    rc, out, err = run([cft, "--version"])
    if rc != 0:
        print("replay: REFUSED: %s does not start (rc %d: %s); on Windows, mingw64's bin must lead PATH (CLAUDE.md)"
              % (cft, rc, (err or out).strip()[-200:]))
        return 2
    members = parse_members(args.members, W) if args.members else list(range(W))
    if args.order in ("spread", "rspread"):
        rank = {k: i for i, k in enumerate(spread(W))}
        members.sort(key=lambda k: rank[k], reverse=args.order == "rspread")
    if args.limit:
        members = members[:args.limit]
    todo = [k for k in members if not (complete(os.path.join(args.out, "member%d.rec" % k)) and
                                       os.path.isfile(os.path.join(args.out, "member%d.time" % k)) and
                                       " rc 0" in open(os.path.join(args.out, "member%d.time" % k)).read())]
    print("replay, the port: %s (built %s), %d waves; %d member(s) asked, %d to run, %d at a time; %s ... --member k %s"
          % (cft, check_wave.built(cft), W, len(members), len(todo), args.jobs, os.path.basename(prob), " ".join(HELD)))
    sys.stdout.flush()

    def one(k):
        if os.path.exists(os.path.join(args.out, "STOP")):
            return k, None
        base = [cft, "--format", "fp64", "--arith", "fma", "--engine", "loop", "--problem", prob, "--member", str(k)] + HELD
        rec = os.path.join(args.out, "member%d.rec" % k)
        e0, d0 = date_now()
        with open(rec + ".part", "w", newline="\n") as f:
            p = subprocess.run(base + ["--attempts-out", os.path.join(args.out, "member%d.att" % k),
                                       "--record-iters", os.path.join(args.out, "member%d.sched" % k)],
                               stdout=f, stderr=subprocess.PIPE, text=True)
        e1, d1 = date_now()
        os.replace(rec + ".part", rec)
        r2, kout, _ = run(base + ["--run-key"])
        with open(os.path.join(args.out, "member%d.key" % k), "w", newline="\n") as f:
            f.write(kout.strip() + "\n")
        with open(os.path.join(args.out, "member%d.time" % k), "w", newline="\n") as f:
            f.write("member %d start %s end %s %.1f s rc %d key-rc %d %s\n" % (k, d0, d1, e1 - e0, p.returncode, r2,
                                                                             p.stderr.strip()[-200:]))
        return k, p.returncode

    n = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.jobs) as ex:
        futs = [ex.submit(one, k) for k in todo]
        for fu in concurrent.futures.as_completed(futs):
            k, rc = fu.result()
            if rc is None:
                continue
            n += 1
            print("  member %d rc %d (%d of %d) %s" % (k, rc, n, len(todo), time.strftime("%H:%M:%S")))
            sys.stdout.flush()
    return 0


# ---- the controls -------------------------------------------------------------------
def plant_plan(r):
    """Nine plants in five members: (member, line index or a counter, column
    or counter name). Members 0, the middle and the last carry two each, on
    two of their lines; member 1 a trailer counter; the last but one
    another; and the totals' steps_rejected."""
    E = r.E
    mid = E // 2
    nb = len(r.bodies.get(0, []))
    return [
        (0, 0, "t"), (0, -1, "vz of body %d" % (nb - 1)),
        (mid, 1, "E"), (mid, -1, "the exact-time pair's t_lo"),
        (E - 1, 0, "x of body 1"), (E - 1, 1, "dt_next"),
        (1, "trailer", "mean_pc_iterations"), (E - 2, "trailer", "steps_rejected"),
        (None, "totals", "steps_rejected"),
    ]


def colindex(r, s, name):
    for j in range(r.width(s) + 1):
        if r.colname(s, j) == name:
            return j
    raise Refused("no column %r" % name)


def make_planted(clean, path):
    """The planted copy: every plant one changed digit, measured apart from
    the planting (the copy must differ from the clean record at exactly the
    planned places)."""
    r = Rec(clean)
    lines = list(r.lines)
    plan = plant_plan(r)
    want = set()
    for s, where, col in plan:
        if where == "totals":
            i = r.totals_line[0] - 1
            lines[i] = re.sub(r"\b%s=(\d+)" % col, lambda m: "%s=%d" % (col, int(m.group(1)) + 1), lines[i], count=1)
            want.add((i + 1, col))
        elif where == "trailer":
            i = next(n for n, l in enumerate(lines) if l.startswith("# system %d steps_done=" % s))
            lines[i] = re.sub(r"\b%s=([0-9.]+)" % col, lambda m: "%s=%s" % (col, m.group(1)[:-1] + (
                "1" if m.group(1)[-1] != "1" else "2")), lines[i], count=1)
            want.add((i + 1, col))
        else:
            ln, toks = r.samples[s][where]
            j = colindex(r, s, col)
            t = list(toks)
            t[r.lead + j] = check_wave.flip(t[r.lead + j])
            lines[ln - 1] = " ".join(t)
            want.add((ln, "%d:%d" % (s, j)))
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    # measured apart from the planting: every token that differs
    got = set()
    for n, (x, y) in enumerate(zip(r.lines, lines), 1):
        if x == y:
            continue
        tx, ty = x.split(), y.split()
        for j, (u, v) in enumerate(zip(tx, ty)):
            if u != v:
                if x.startswith("# "):
                    got.add((n, u.split("=")[0]))
                else:
                    s = int(tx[1]) if r.ens else 0
                    got.add((n, "%d:%d" % (s, j - r.lead)))
    if got != want or len(plan) != 9:
        raise Refused("the planted copy differs from the clean record at %s, where the plan is %s" % (sorted(got), sorted(want)))
    return plan


def cmd_controls(args):
    """The planted copy against the clean record, then the mutants of this
    file's comparison, each on the clean pair and the planted copy."""
    os.makedirs(args.work, exist_ok=True)
    r = Rec(args.clean)
    E = r.E
    planted = os.path.join(args.work, "planted.rec")
    plan = make_planted(args.clean, planted)
    print("controls on %s (E=%d): 9 plants, measured apart from the planting: %s" % (args.clean, E, "; ".join(
        "member %s %s %s" % (s, w if isinstance(w, str) else "line %d" % w, c) for s, w, c in plan)))
    p = subprocess.run([sys.executable, os.path.abspath(__file__), "compare", args.other, planted],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    ok, why = judge_planted(p.stdout, p.returncode, E)
    verdict(ok, "the planted copy: compare FAILs exactly the 5 planted members, each by its first planted line and column "
            "(or its counter) and its planted count, and the totals' steps_rejected; the other %d members IDENTICAL%s"
            % (E - 5, "" if ok else ": NOT SO: " + why))
    # THE COLUMN SWEEP: every value a line holds planted once, each in a
    # member of its own, so a comparison that counts a column it never
    # compares FAILs here, wherever the column is
    sweep = os.path.join(args.work, "sweep.rec")
    swept = make_sweep(args.clean, sweep)
    if swept is None:
        verdict(False, "the column sweep: the record has %d members, fewer than a line's %d values" % (E, r.width(0)))
    else:
        p = subprocess.run([sys.executable, os.path.abspath(__file__), "compare", args.other, sweep],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        ok, why = judge_sweep(p.stdout, p.returncode, E, swept)
        verdict(ok, "the column sweep: every one of a line's %d values and its two lead tokens (the sample's index, the "
                "step) planted once, each in a member of its own (members 0 to %d, on their first, middle and last lines "
                "in turn), measured apart from the planting: compare FAILs exactly those members, each by its line and "
                "column, and holds the other %d IDENTICAL%s"
                % (len(swept) - 2, len(swept) - 1, E - len(swept), "" if ok else ": NOT SO: " + why))
    # THE LEAD TOKENS (round 6, G3b): the sample's index and the step, each on
    # a member's middle line and on another's last, planted in one copy that
    # is compared as B and then as A, so that each is planted in each record
    lead = os.path.join(args.work, "lead.rec")
    lplan = make_lead(args.clean, lead)
    print("the lead-token plants, measured apart from the planting: %s" % "; ".join(
        "member %d's %s sample line, record line %d: %s %s to %s" % (s, which, ln, col, old, new)
        for s, which, ln, col, old, new, _, _ in lplan))
    lead_out = []
    for order, pair in (("B", (args.other, lead)), ("A", (lead, args.other))):
        p = subprocess.run([sys.executable, os.path.abspath(__file__), "compare"] + list(pair),
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        ok, why = judge_lead(p.stdout, p.returncode, E, lplan, order)
        lead_out.append((p.stdout, p.returncode))
        verdict(ok, "the lead tokens, planted in %s: compare FAILs exactly the %d planted members, each by its planted "
                "line's sample and step and by the token it names (the sample's index, the step), and holds the other %d "
                "IDENTICAL%s" % ("the second record (B)" if order == "B" else "the first record (A)", len(lplan),
                                 E - len(lplan), "" if ok else ": NOT SO: " + why))
    # THE MEMBER SET and THE ATTEMPTS PAIR (round 6, G3b)
    if args.port:
        member_set_controls(args, E)
    for flag in ("--att-a", "--att-b"):
        p = subprocess.run([sys.executable, os.path.abspath(__file__), "compare", args.other, args.clean, flag, args.work],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        said = next((l for l in p.stdout.splitlines() if l.startswith("ladder: REFUSED")), "")
        verdict(p.returncode == 2 and flag in said and "go together" in said,
                "compare with %s alone refuses, rc %d: \"%s\"" % (flag, p.returncode, said[:200] or p.stdout.strip()[-200:]))
    # the mutants: one edit each, landing exactly once, or refused
    src = open(os.path.abspath(__file__)).read()
    mutants = [
        ("compares every line but the last", "    for (ia, ta), (ib, tb) in zip(la, lb):\n",
         "    for (ia, ta), (ib, tb) in list(zip(la, lb))[:-1]:\n"),
        ("compares no member past the second last", "    for s in range(E):\n        la, lb = ra.samples.get(s, []), rb.samples.get(s, [])\n",
         "    for s in range(E - 1):\n        la, lb = ra.samples.get(s, []), rb.samples.get(s, [])\n"),
        ("compares the first 300 values of a line", "        for j in range(len(va)):\n",
         "        for j in range(min(300, len(va))):\n"),
        ("never compares a member's counters", "        cdiff = [k for k in COUNTERS if ca[k] != cb[k] or ca[k] is None]\n",
         "        cdiff = []\n"),
        ("counts each value it does not compare", "            nvals += 1\n            if va[j] != vb[j]:\n",
         "            nvals += 1\n            if j > 10 and va[j] != vb[j]:\n"),
        ("counts one middle column it never compares", "            nvals += 1\n            if va[j] != vb[j]:\n",
         "            nvals += 1\n            if j != 200 and va[j] != vb[j]:\n"),
        # round 6, G3b: b8e8653's fault, and two narrower ones
        ("notes a lead token's difference and never counts it", "                ndiff += 1                                  # a lead token\n",
         "                pass\n"),
        ("compares the step and not the sample's index", "        for j in range(len(LEAD)):\n",
         "        for j in (0, 2):\n"),
        ("compares the sample's index and not the step", "        for j in range(len(LEAD)):\n",
         "        for j in (0, 1):\n"),
    ]
    for label, old, new in mutants:
        n = src.count(old)
        if n != 1:
            verdict(False, "mutant (%s): REFUSED: its edit lands %d times, not once" % (label, n))
            continue
        mpath = os.path.join(here, "_ladder_mutant.py")
        with open(mpath, "w", newline="\n") as f:
            f.write(src.replace(old, new))
        try:
            outs, rcs = [], []
            for pair in ((args.other, args.clean), (args.other, planted), (args.other, lead), (lead, args.other)) + (
                    ((args.other, sweep),) if swept else ()):
                q = subprocess.run([sys.executable, mpath, "compare"] + list(pair), stdout=subprocess.PIPE,
                                   stderr=subprocess.STDOUT, text=True)
                outs.append(q.stdout)
                rcs.append(q.returncode)
        finally:
            os.remove(mpath)
        clean_fail = re.search(r"^  FAIL (.{0,100})", outs[0], re.M)
        pok, pwhy = judge_planted(outs[1], rcs[1], E)
        lok = [judge_lead(outs[2 + i], rcs[2 + i], E, lplan, order) for i, order in enumerate("BA")]
        sok, swhy = judge_sweep(outs[4], rcs[4], E, swept) if swept else (True, "")
        verdict(bool(clean_fail) or not pok or not sok or not all(x[0] for x in lok),
                "mutant (%s): caught: on the clean pair %s; on the planted copy %s; on the lead tokens in B %s, in A %s; "
                "on the sweep %s"
                % (label, "FAIL (%s)" % clean_fail.group(1) if clean_fail else "it passes",
                   "it is not the plan: " + pwhy[:160] if not pok else "it is the plan",
                   *["it is not the plan: " + w[:120] if not k else "it is the plan" for k, w in lok],
                   "it is not the plan: " + swhy[:160] if not sok else "it is the plan" if swept else "none made"))
    return 1 if FAILS else 0


def member_set_controls(args, E):
    """THE MEMBER SET (round 6, G3b): two copies of the port's directory,
    each made and then measured apart from the making - its first ten
    members only; every member, one with its record cut before its totals
    line, as a replay still running leaves it - against which compare-port
    must FAIL the member set by name."""
    src = args.port
    files = sorted(os.listdir(src))
    members = sorted(int(m.group(1)) for m in (re.match(r"^member(\d+)\.rec$", f) for f in files) if m)
    if members != list(range(E)):
        raise Refused("--port %s does not hold the rung's %d members (%d found)" % (src, E, len(members)))
    cut = E // 2
    for tag, keep, want in (("ten", lambda f: re.match(r"^member[0-9]\.", f) is not None, "missing %s" % compress(range(10, E))),
                            ("cut", lambda f: True, "incomplete %d" % cut)):
        d = os.path.join(args.work, "port_" + tag)
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        for f in files:
            if keep(f):
                shutil.copyfile(os.path.join(src, f), os.path.join(d, f))
        if tag == "cut":
            rp = os.path.join(d, "member%d.rec" % cut)
            lines = open(rp).read().splitlines(True)
            at = [i for i, l in enumerate(lines) if l.startswith("# steps_done=")]
            with open(rp, "w", newline="") as f:
                f.write("".join(lines[:at[0]] if len(at) == 1 else lines))
        # measured apart from the making
        got = sorted(os.listdir(d))
        differ = [f for f in got if open(os.path.join(src, f), "rb").read() != open(os.path.join(d, f), "rb").read()]
        if tag == "ten":
            made = got == [f for f in files if re.match(r"^member[0-9]\.", f)] and not differ and len(got) > 10
            what = "its first ten members only (%d files of %d)" % (len(got), len(files))
        else:
            a = open(os.path.join(src, "member%d.rec" % cut)).read().splitlines()
            b = open(os.path.join(d, "member%d.rec" % cut)).read().splitlines()
            at = [i for i, l in enumerate(a) if l.startswith("# steps_done=")]
            made = got == files and differ == ["member%d.rec" % cut] and len(at) == 1 and b == a[:at[0]]
            what = "every member, member %d's record cut before its totals line (%d of its %d lines kept)" % (
                cut, len(b), len(a))
        if not made:
            raise Refused("the member-set copy %s is not what was made: %s" % (tag, differ[:3]))
        p = subprocess.run([sys.executable, os.path.abspath(__file__), "compare-port", args.clean, d],
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        line = next((l for l in p.stdout.splitlines() if "the port's member set is complete" in l), "")
        verdict(p.returncode == 1 and line.startswith("  FAIL ") and want in line,
                "the member set, a copy with %s: compare-port FAILs it by name (\"%s\"), rc %d"
                % (what, line.strip()[:220] or "no member-set line", p.returncode))


def make_sweep(clean, path):
    """THE COLUMN SWEEP's copy: member i planted at the i-th value position of
    its line (every value a line holds, the '|' aside), on its first, middle
    or last sample line in turn; measured apart from the planting. Returns
    [(member, line number, value index, column name)], or None when the record
    has fewer members than a line has values."""
    r = Rec(clean)
    s0 = 0
    # every value a line holds, then the two lead tokens a plant can change
    # (round 6, G3b): the sample's index (-2) and the step (-1), as offsets
    # from the first value
    pos = [j for j in range(r.width(s0) + 1) if r.colname(s0, j) != "the pair's '|'"] + [-2, -1]
    if r.E < len(pos):
        return None
    lines = list(r.lines)
    plan = []
    for i, j in enumerate(pos):
        ln, toks = r.samples[i][i % len(r.samples[i])]
        t = list(toks)
        t[r.lead + j] = check_wave.flip(t[r.lead + j])
        lines[ln - 1] = " ".join(t)
        plan.append((i, ln, j, r.colname(i, j) if j >= 0 else LEAD[3 + j], toks[r.lead - 2], toks[r.lead - 1]))
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    got = set()
    for n, (x, y) in enumerate(zip(r.lines, lines), 1):
        if x != y:
            tx, ty = x.split(), y.split()
            for k, (u, v) in enumerate(zip(tx, ty)):
                if u != v:
                    got.add((int(tx[1]) if r.ens else 0, n, k - r.lead))
    if got != set((s, ln, j) for s, ln, j, _, _, _ in plan):
        raise Refused("the sweep's copy differs from the clean record at %d places, where the plan has %d"
                      % (len(got), len(plan)))
    return plan


def make_lead(clean, path):
    """THE LEAD-TOKEN COPY (round 6, G3b): the sample's index and the step,
    each planted on one member's middle sample line and on another member's
    last (members 2 to 5), one changed digit each, measured apart from the
    planting: the copy must differ from the clean record at exactly those four
    tokens, or it is refused. Returns [(member, which line, line number, the
    token's name, clean value, planted value, the line's clean index, its
    clean step)]."""
    r = Rec(clean)
    if r.E < 6 or any(len(r.samples.get(s, [])) < 3 for s in range(2, 6)):
        raise Refused("the lead-token plants need members 2 to 5, each with three sample lines or more")
    lines = list(r.lines)
    plan, want = [], set()
    for s, which, k in ((2, "middle", -2), (3, "last", -2), (4, "middle", -1), (5, "last", -1)):
        sl = r.samples[s]
        ln, toks = sl[len(sl) // 2] if which == "middle" else sl[-1]
        t = list(toks)
        t[r.lead + k] = check_wave.flip(toks[r.lead + k])
        lines[ln - 1] = " ".join(t)
        plan.append((s, which, ln, LEAD[3 + k], toks[r.lead + k], t[r.lead + k], toks[r.lead - 2], toks[r.lead - 1]))
        want.add((s, ln, k))
    with open(path, "w", newline="\n") as f:
        f.write("\n".join(lines) + "\n")
    got = set()
    for n, (x, y) in enumerate(zip(r.lines, lines), 1):
        if x != y:
            tx, ty = x.split(), y.split()
            for kk, (u, v) in enumerate(zip(tx, ty)):
                if u != v:
                    got.add((int(tx[1]) if r.ens else 0, n, kk - r.lead))
    if got != want or len(r.lines) != len(lines):
        raise Refused("the lead-token copy differs from the clean record at %s, where the plan is %s" % (sorted(got), sorted(want)))
    return plan


def judge_lead(out, rc, E, plan, order):
    """Whether compare's output on the lead-token copy is exactly the plan:
    each planted member FAILs by exactly one token, the one planted, named
    with the planted line's sample and step as A reads them and both values
    (the copy is B when order is "B", A when it is "A"); every other member
    IDENTICAL. (ok, why not)."""
    fails = dict((int(m.group(1)), m.group(2)) for m in re.finditer(r"^member (\d+) \([^)]*\): FAIL: (.*)$", out, re.M))
    idents = set(int(m.group(1)) for m in re.finditer(r"^member (\d+) \([^)]*\): IDENTICAL", out, re.M))
    bad = []
    for s, which, ln, col, old, new, k, step in plan:
        if order == "A":
            k, step = (new, step) if col == LEAD[1] else (k, new)
            a, b = new, old
        else:
            a, b = old, new
        want = r"^1 value\(s\) differ; first: line %d \(sample %s, step %s\), %s: %s against %s(;|$)" % (
            ln, k, step, re.escape(col), a, b)
        f = fails.get(s, "")
        if not re.search(want, f):
            bad.append("member %d (%s on its %s line): %r" % (s, col, which, f[:140] or "IDENTICAL"))
    planted = set(p[0] for p in plan)
    why = []
    if rc != 1:
        why.append("rc %d, not 1" % rc)
    if bad:
        why.append("; ".join(bad))
    if set(fails) - planted:
        why.append("unplanned FAILs in members %s" % compress(sorted(set(fails) - planted)))
    if not set(range(E)) - planted <= idents:
        why.append("%d unplanted member(s) not IDENTICAL" % len(set(range(E)) - planted - idents))
    return not why, "; ".join(why)


def judge_sweep(out, rc, E, plan):
    """Whether compare's output on the sweep's copy is exactly the plan: each
    planted member FAILs with 1 value, by its planted line's sample and step
    and its planted column; every other member IDENTICAL. (ok, why not)."""
    fails = dict((int(m.group(1)), m.group(2)) for m in re.finditer(r"^member (\d+) \([^)]*\): FAIL: (.*)$", out, re.M))
    idents = set(int(m.group(1)) for m in re.finditer(r"^member (\d+) \([^)]*\): IDENTICAL", out, re.M))
    bad = []
    for s, ln, j, col, k, step in plan:
        f = fails.get(s, "")
        if not re.search(r"^1 value\(s\) differ; first: line \d+ \(sample %s, step %s\), %s: " % (k, step, re.escape(col)), f):
            bad.append("member %d (%s on sample %s): %r" % (s, col, k, f[:100] or "IDENTICAL"))
    planted = set(p[0] for p in plan)
    extra = sorted(set(fails) - planted)
    quiet = set(range(E)) - planted
    why = []
    if rc != 1:
        why.append("rc %d, not 1" % rc)
    if bad:
        why.append("%d planted member(s) not FAILed as planned, first %s" % (len(bad), "; ".join(bad[:2])))
    if extra:
        why.append("unplanned FAILs in members %s" % compress(extra))
    if not quiet <= idents:
        why.append("%d unplanted member(s) not IDENTICAL" % len(quiet - idents))
    return not why, "; ".join(why)


def judge_planted(out, rc, E):
    """Whether compare's output on the planted copy is exactly the plan: the 5
    planted members FAIL, each by its first planted line and column with its
    planted count (or by its counter), the totals' steps_rejected FAILs, and
    every other member is IDENTICAL. (ok, why not)."""
    fails = dict((int(m.group(1)), m.group(2)) for m in re.finditer(r"^member (\d+) \([^)]*\): FAIL: (.*)$", out, re.M))
    idents = [int(m.group(1)) for m in re.finditer(r"^member (\d+) \([^)]*\): IDENTICAL", out, re.M)]
    mid = E // 2
    expect = {0: (2, "t"), mid: (2, "E"), E - 1: (2, "x of body 1"), 1: (0, "mean_pc_iterations"), E - 2: (0, "steps_rejected")}
    bad = []
    for s, (nd, col) in expect.items():
        f = fails.get(s, "")
        if nd:
            if not re.search(r"^%d value\(s\) differ; first: line \d+ \(sample \d+, step \d+\), %s: " % (nd, re.escape(col)), f):
                bad.append("member %d: %r" % (s, f[:120]))
        elif not re.search(r"counters differ: %s " % col, f):
            bad.append("member %d: %r" % (s, f[:120]))
    extra = sorted(set(fails) - set(expect))
    tot = re.search(r"^  FAIL the totals line agrees but for its timings.*NOT SO: steps_rejected", out, re.M)
    why = []
    if rc != 1:
        why.append("rc %d, not 1" % rc)
    if bad:
        why.append("; ".join(bad))
    if extra:
        why.append("unplanned FAILs in members %s" % compress(extra))
    if len(idents) != E - len(expect):
        why.append("%d IDENTICAL members, not %d" % (len(idents), E - len(expect)))
    if tot is None:
        why.append("the totals' steps_rejected not FAILed")
    return not why, "; ".join(why)


def main():
    ap = argparse.ArgumentParser()
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("run")
    p.add_argument("--tree", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--expect", required=True)
    p.add_argument("--problem", action="append", required=True)
    p = sub.add_parser("replay")
    p.add_argument("--tree", required=True)
    p.add_argument("--problem", required=True)
    p.add_argument("--out", required=True)
    g = p.add_mutually_exclusive_group(required=True)
    g.add_argument("--twin", action="store_true")
    g.add_argument("--port", action="store_true")
    p.add_argument("--jobs", type=int, default=1)
    p.add_argument("--order", choices=("index", "spread", "rspread"), default="index")
    p.add_argument("--members", default=None)
    p.add_argument("--limit", type=int, default=0)
    p = sub.add_parser("compare")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--att-a")
    p.add_argument("--att-b")
    p.add_argument("--quiet-members", action="store_true")
    p = sub.add_parser("compare-port")
    p.add_argument("a")
    p.add_argument("pdir")
    p.add_argument("--att-a")
    p = sub.add_parser("physics")
    p.add_argument("rec")
    p.add_argument("--problem", required=True)
    p = sub.add_parser("controls")
    p.add_argument("clean")
    p.add_argument("other")
    p.add_argument("--work", required=True)
    p.add_argument("--port", default=None, help="the port's replays of the rung (member<k>.rec): the member-set controls")
    args = ap.parse_args()
    try:
        if args.cmd == "run":
            return cmd_run(args)
        if args.cmd == "replay":
            return cmd_replay(args)
        if args.cmd == "compare":
            compare(args.a, args.b, args.att_a, args.att_b, args.quiet_members)
        elif args.cmd == "compare-port":
            compare_port(args.a, args.pdir, args.att_a)
        elif args.cmd == "physics":
            physics(args.rec, args.problem)
        elif args.cmd == "controls":
            return cmd_controls(args)
    except Refused as e:
        print("ladder: REFUSED: %s" % e)
        return 2
    print("RESULT: %s" % ("PASS" if not FAILS else "FAIL: %d check(s) failed" % len(FAILS)))
    return 1 if FAILS else 0


if __name__ == "__main__":
    sys.exit(main())
