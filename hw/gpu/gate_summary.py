#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# hw/gpu/gate_summary.py - the GPU release gate's reader (round 6, G2), and
# the small tools hw/gpu/gate_host.sh and hw/gpu/release_gate.sh run beside it.
#
#   gate_summary.py summary RUNDIR [RUNDIR ...] [--repo REPO] [--out FILE]
#       Each run's summary, for its own host only (as release_gate.sh
#       collects them: RUNDIR/host/ holds the host's files, RUNDIR/clock.txt
#       the desktop's times of each WSL line, RUNDIR/launcher.log the
#       desktop's times around the run). For every leg the commit's own
#       tools/check_gpu.py names (GPU_LEGS, read with `git show`, never
#       typed): its verdict, its ok and FAIL counts, its witness clause and
#       its device line (naming the host's GPU), no FAIL line under an ok
#       verdict, its planted differences where it has them, and its time by
#       check_gpu's clock, by the host's (each line's arrival, stamped there)
#       and, for WSL, by the desktop's. Then every control of the witness's
#       that the commit's check_gpu.py prints, check_wave's line, the seam
#       script (its FAIL lines counted), the tree (the commit asked for and
#       a clean status, at the build, when the lock was taken and at the
#       end), the build, the lock and the stop, the leftovers, and THE
#       CONTROL: absent in a control+ mode, not holding, or its planted make
#       returning 0 is each a FAIL by name. A verdict per run: PASS only
#       when every leg, check_wave's line and the seam passed on that host at
#       that commit with nothing left out. Its heading names its host and
#       its commit and speaks for no other host. Then the reader's own
#       control (below) on that run's logs. One run: exit 0 when it is a
#       PASS of the gate, 1 otherwise. Several runs without --joint: no
#       verdict, said in the heading, and exit 2 whatever each run's is.
#       The seam script's sha256 is printed from the run's src/SHA256SUMS.
#   gate_summary.py summary --joint RUNDIR RUNDIR [--repo REPO] [--out FILE]
#       THE GATE's verdict: the two runs read as above, refused (exit 2)
#       unless one is the RX 7600's (kind rx) and the other the RTX 5060
#       Ti's (kind wsl), both at one commit, both in mode control+gate. PASS
#       (exit 0) only when both runs are a PASS; anything else exit 1.
#       --known 'LEG|CITE|TEXT' (repeatable): a FAIL known before the run.
#       A leg's FAIL is marked KNOWN, citing CITE, only where every FAIL line
#       check_gpu printed under its verdict is a known line exactly, no known
#       line printed twice, their number the verdict's FAIL count, and
#       nothing else wrong with the leg. The line is printed, the reason
#       stays, and the verdict stays FAIL ("FAIL, every FAIL a known one"
#       when nothing else failed). Each known FAIL given is said: seen,
#       differing, or not shown, and why.
#   gate_summary.py known LOG --known ...
#       Each FAIL verdict in LOG, KNOWN or NOT KNOWN (release_gate.sh's
#       urgents); exit 0 only when every one is KNOWN.
#   gate_summary.py control RUNDIR [--repo REPO] [--known ...]
#       THE READER'S CONTROL alone: planted failures, each in a copy of the
#       run's logs, each landing exactly once or refused, each of which must
#       turn the verdict to FAIL naming what was planted (every leg in turn,
#       a verdict line taken out, a count, a FAIL line under an ok verdict,
#       a witness clause, a device line, a control of the witness's,
#       check_wave in check-gpu.log and in check-wave-alone.log, the seam
#       and a FAIL line in it, THE CONTROL's FAIL read as ok and its make
#       returning 0, the tree and its status at the end, the stop, the
#       controls' section, the closing count; each only where the run has
#       its target, and a plant whose target is absent is not made; for a FAIL
#       marked KNOWN, its line changed by a character and its count raised
#       by one, each of which must take the mark away).
#   gate_summary.py stamp FILE MIRROR
#       stdin to FILE, each line also to FILE.stamps with this host's time,
#       and to MIRROR/<FILE's name> unless MIRROR is "-" (gate_host.sh).
#   gate_summary.py clock --dir DIR --out FILE --stop STOPFILE [--every S]
#       The desktop's clock for a WSL run: every S seconds, each new line of
#       DIR's logs with the desktop's time when it was first seen.
#   gate_summary.py replay FILE
#       FILE's lines again, for a dry run of gate_host.sh (KIND dry); exit 2
#       if FILE holds make's error line, as make would.

import argparse
import os
import re
import shutil
import subprocess
import sys
import tempfile
import time

here = os.path.dirname(os.path.abspath(__file__))
DEFAULT_REPO = os.path.dirname(os.path.dirname(here))

# ---------------------------------------------------------------- small tools


def cmd_stamp(a):
    outs = [open(a.file, "ab")]
    st = open(a.file + ".stamps", "ab")
    if a.mirror != "-":
        try:
            outs.append(open(os.path.join(a.mirror, os.path.basename(a.file)), "ab"))
        except OSError:
            pass
    inp = sys.stdin.buffer
    while True:
        line = inp.readline()
        if not line:
            break
        t = time.time()
        for f in outs + [st]:
            try:
                if f is st:
                    f.write(b"%.3f " % t + line)
                else:
                    f.write(line)
                f.flush()
            except OSError:
                pass
    return 0


def cmd_clock(a):
    seen = {}
    with open(a.out, "a", encoding="utf-8", newline="\n") as out:
        last = False
        while True:
            stop = os.path.exists(a.stop)
            for name in sorted(os.listdir(a.dir)) if os.path.isdir(a.dir) else []:
                p = os.path.join(a.dir, name)
                if not name.endswith(".log") or not os.path.isfile(p):
                    continue
                off, n, part = seen.get(name, (0, 0, b""))
                try:
                    with open(p, "rb") as f:
                        f.seek(off)
                        data = f.read()
                except OSError:
                    continue
                if not data:
                    continue
                t = time.time()
                data = part + data
                lines = data.split(b"\n")
                part = lines.pop()
                for line in lines:
                    n += 1
                    out.write("%.3f\t%s\t%d\t%s\n" % (t, name, n, line.decode("utf-8", "replace").rstrip("\r")))
                seen[name] = (off + len(data) - len(seen.get(name, (0, 0, b""))[2]), n, part)
            out.flush()
            if last:
                return 0
            if stop:
                last = True
                continue
            time.sleep(a.every)


def cmd_replay(a):
    text = open(a.file, encoding="utf-8", errors="replace").read()
    for line in text.splitlines():
        print(line, flush=True)
        time.sleep(a.delay)
    return 2 if re.search(r"^make: \*\*\* .*Error \d+", text, re.M) else 0


# ---------------------------------------------------------------- reading a run


def read(path):
    try:
        with open(path, encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return None


def readme(path):
    """README's key: value lines, the first of each key, and every line."""
    facts, lines = {}, []
    for line in (read(path) or "").splitlines():
        lines.append(line)
        k, sep, v = line.partition(": ")
        if sep and k not in facts:
            facts[k] = v
    return facts, lines


_SOURCES = {}


def check_gpu_source(repo, commit):
    """The commit's own tools/check_gpu.py, by `git show`."""
    if (repo, commit) not in _SOURCES:
        p = subprocess.run(["git", "-C", repo, "show", "%s:tools/check_gpu.py" % commit], stdout=subprocess.PIPE,
                           stderr=subprocess.PIPE, text=True, encoding="utf-8", errors="replace")
        if p.returncode:
            raise SystemExit("REFUSED: git show %s:tools/check_gpu.py in %s: %s" % (commit, repo, p.stderr.strip()))
        _SOURCES[(repo, commit)] = p.stdout
    return _SOURCES[(repo, commit)]


def witness_controls(repo, commit):
    """The witness's controls the commit's check_gpu.py prints, by their
    letters ("control a: ...", "(control r)"), in its parts 0 and 1."""
    src = check_gpu_source(repo, commit)
    ids = set(re.findall(r'"(?:  note: )?control ([a-z]\d?)[: ]', src)) | set(re.findall(r"\(control ([a-z]\d?)\)", src))
    return sorted(ids)


def gpu_legs(repo, commit):
    """GPU_LEGS and NEW_LEGS from the commit's own tools/check_gpu.py."""
    src = check_gpu_source(repo, commit)
    m = re.search(r"^GPU_LEGS = \[(.*?)^\]", src, re.M | re.S)
    n = re.search(r"^NEW_LEGS = \((.*?)\)", src, re.M | re.S)
    legs = [leg for _, leg in re.findall(r'\("([\w-]+)", "(\w+)"\)', m.group(1))] if m else []
    new = re.findall(r'"(\w+)"', n.group(1)) if n else []
    if len(legs) < 10:
        raise SystemExit("REFUSED: GPU_LEGS read from %s's check_gpu.py has %d legs" % (commit, len(legs)))
    return legs, new


def stamps(path):
    """[(time, line)] of a .stamps file, in order, or None."""
    t = read(path)
    if t is None:
        return None
    out = []
    for line in t.split("\n"):
        if not line:
            continue
        ts, _, rest = line.partition(" ")
        try:
            out.append((float(ts), rest.rstrip("\r")))
        except ValueError:
            pass
    return out


def desk_clock(rundir):
    """{logname: [(time, line)]} from the desktop's clock.txt."""
    out = {}
    for line in (read(os.path.join(rundir, "clock.txt")) or "").splitlines():
        parts = line.split("\t", 3)
        if len(parts) == 4:
            try:
                out.setdefault(parts[1], []).append((float(parts[0]), parts[3]))
            except ValueError:
                pass
    return out


def when(timed, pattern, after=None):
    """The time of the first line of timed (a [(time, line)]) matching
    pattern, at or after the time after."""
    if not timed:
        return None
    rx = re.compile(pattern)
    for t, line in timed:
        if (after is None or t >= after) and rx.search(line):
            return t
    return None


def seam_sha(rundir, facts):
    """The seam script's sha256 as the run's src/SHA256SUMS records it (the
    launcher's copy of the tree's hw/gpu/p1p2_seam.py), and the host's."""
    m = re.search(r"^([0-9a-f]{64}) [ *]p1p2_seam\.py$", read(os.path.join(rundir, "src", "SHA256SUMS")) or "", re.M)
    host = (facts.get("scripts_sha256") or "").split()
    return "p1p2_seam.py sha256 %s (the run's src/SHA256SUMS)%s" % (
        m.group(1) if m else "NOT RECORDED", "; on the host %s" % host[2] if len(host) > 2 else "")


def mmss(s):
    if s is None:
        return "-"
    s = int(round(s))
    return "%dm%02ds" % (s // 60, s % 60)


VERDICT = re.compile(r"^  (ok  |FAIL) (.*)$")


def leg_parts(text, leg):
    """What check_gpu printed of one leg: (verdict line or None, plants line
    or None, NOT RUN line or None, closing-block word or None)."""
    v = p = nr = close = None
    for line in text.splitlines():
        m = VERDICT.match(line)
        if m and (m.group(2).startswith(leg + " (")):
            v = (m.group(1).strip(), m.group(2))
        elif m and m.group(2).startswith(leg + ": the planted differences"):
            p = (m.group(1).strip(), m.group(2))
        elif m and m.group(2).startswith(leg + ": ") and v is None:
            v = (m.group(1).strip(), m.group(2))          # a leg that could not run (python-lib missing, ...)
        if re.match(r"^  %s: NOT RUN" % re.escape(leg), line) or re.match(r"^  %s \(\S+\): NOT RUN" % re.escape(leg), line):
            nr = line.strip()
        c = re.match(r"^  %s\s+(PASS|FAIL|NOT RUN)\b" % re.escape(leg), line)
        if c:
            close = c.group(1)
    return v, p, nr, close


def leg_numbers(vtext):
    """(rc, result, ok, FAIL, check_gpu's own time, witness) from a verdict's text."""
    m = re.search(r"rc (-?\d+), (.*?), (\d+) ok, (\d+) FAIL, (\d+)m(\d+)s; (witness: .*)$", vtext)
    if m:
        return (int(m.group(1)), m.group(2), int(m.group(3)), int(m.group(4)),
                int(m.group(5)) * 60 + int(m.group(6)), m.group(7))
    m = re.search(r"\): (\d+)m(\d+)s; (.*)$", vtext)       # check_python's: the recipes' commands
    if m:
        return (None, None, None, None, int(m.group(1)) * 60 + int(m.group(2)), m.group(3))
    return (None, None, None, None, None, vtext)


# ---------------------------------------------------------------- known FAILs
#
# --known 'LEG|CITE|TEXT' (round 6): a FAIL known before the run, with a
# citation the caller gives. The case it was made for: round 6 found that
# check_headers FAILs on an NVIDIA HIP=1 build, a fault in the header check
# and not in the GPU's arithmetic, known before Wednesday's gate and fixed
# separately; a run that shows exactly that line must still say so, and
# must show anything else as it is. A leg's FAIL is marked KNOWN only when
# every FAIL line check_gpu printed under its verdict ("leg FAIL: ...") is a
# known line of that leg, exactly (its last 300 characters where check_gpu's
# short() cut it), no line printed twice (two FAILs with one text are two
# FAILs, and a known line stands for one), their number is the verdict's
# FAIL count, and nothing else (the witness) is wrong with the leg. Its line
# is never hidden: the reason stays, marked, and the verdict stays FAIL. A
# known FAIL that did not show (its leg passed, did not run, or is no leg of
# check-gpu's) is said, by name.

BENIGN = ("leg FAIL: ", "physics: ", "device: ", "note: ")


def parse_known(specs):
    out = []
    for s in specs or []:
        parts = s.split("|", 2)
        if len(parts) != 3 or not all(p.strip() for p in parts):
            raise SystemExit("gate_summary.py: REFUSED: --known %r is not LEG|CITE|TEXT" % s)
        leg, cite, text = (p.strip() for p in parts)
        out.append((leg, cite, text if text.startswith("FAIL ") else "FAIL " + text))
    return out


def details_after(lines, i):
    """The lines check_gpu printed under the verdict on line i (7 spaces in)."""
    out = []
    j = i + 1
    while j < len(lines) and lines[j].startswith("       "):
        out.append(lines[j].strip())
        j += 1
    return out


def leg_details(text, leg):
    """The lines under a leg's (last) verdict line."""
    lines = text.splitlines()
    idx = [i for i, l in enumerate(lines) if VERDICT.match(l) and VERDICT.match(l).group(2).startswith(leg + " (")]
    return details_after(lines, idx[-1]) if idx else []


def known_match(printed, text):
    """A FAIL line as check_gpu printed it against a known line, exactly.
    short() prints "..." and the last 300 characters of a longer line."""
    if printed.startswith("...") and len(printed) == 303:
        return len(text) > 300 and text.endswith(printed[3:])
    return printed == text


def known_verdict(det, leg, nfail, known):
    """(None, "") when no known FAIL names the leg; else ("KNOWN", cites)
    or ("NOT", why)."""
    specs = [k for k in known if k[0] == leg]
    if not specs:
        return None, ""
    lf = [d[len("leg FAIL: "):] for d in det if d.startswith("leg FAIL: ")]
    odd = [d for d in det if not d.startswith(BENIGN)]
    unmatched = [x for x in lf if not any(known_match(x, k[2]) for k in specs)]
    cites = []
    for k in specs:
        if any(known_match(x, k[2]) for x in lf) and k[1] not in cites:
            cites.append(k[1])
    given = "; ".join(sorted({k[1] for k in specs}))
    if not lf:
        return "NOT", "no 'leg FAIL:' line under its verdict, so not the known one (%s)" % given
    if unmatched:
        return "NOT", "a FAIL line of its differs from the known one (%s): %s" % (given, unmatched[0][:240])
    twice = [x for x in lf if lf.count(x) > 1]
    if twice:
        return "NOT", ("a FAIL line of its is printed %d times, and a known line stands for one FAIL: %s"
                       % (lf.count(twice[0]), twice[0][:200]))
    if nfail is None or nfail != len(lf) or nfail > 5:
        return "NOT", ("its verdict counts %s FAIL, and %d line(s) are printed, each a known one: not every FAIL "
                       "is seen" % (nfail, len(lf)))
    if odd:
        return "NOT", "its FAIL line(s) the known one(s), and more is wrong with it: %s" % odd[0][:200]
    return "KNOWN", "; ".join(cites)


def check_gpu_part(text):
    """check_gpu's own run inside a log: the text from its first line to its
    RESULT line (or the end), and whatever follows it."""
    i = text.find("check_gpu: this tree on ")
    if i < 0:
        return None, text
    j = text.find("\nRESULT: ", i)
    if j < 0:
        return text[i:], ""
    k = text.find("\n", j + 1)
    k = len(text) if k < 0 else k
    return text[i:k + 1], text[k + 1:]


def sections(cg):
    """{section heading's number: (ok, FAIL)} for check_gpu's parts 0 to 4."""
    out, cur = {}, None
    for line in cg.splitlines():
        m = re.match(r"^([0-9])\. ", line)
        if m:
            cur = m.group(1)
            out.setdefault(cur, [0, 0])
            continue
        v = VERDICT.match(line)
        if v and cur is not None:
            out[cur][0 if v.group(1).strip() == "ok" else 1] += 1
    return out


def wave_part(rest):
    """check_wave's line, after check_gpu's: (present, ok, FAIL, RESULT line)."""
    i = rest.find("check_wave: ")
    if i < 0:
        return False, 0, 0, None
    w = rest[i:]
    oks = len(re.findall(r"^  ok\b", w, re.M))
    fails = len(re.findall(r"^  FAIL\b", w, re.M))
    r = re.findall(r"^RESULT: .*$", w, re.M)
    return True, oks, fails, (r[-1] if r else None)


def seam_part(text):
    if text is None:
        return None
    m = re.findall(r"^p1p2_seam: (\d+) ok, (\d+) FAIL", text, re.M)
    r = re.findall(r"^RESULT: .*$", text, re.M)
    return (int(m[-1][0]), int(m[-1][1]), r[-1] if r else None) if m else (0, 0, None)


class Host:
    """One host's run: its facts and its verdict, with every reason."""

    def __init__(self, rundir, repo, known=()):
        self.dir = rundir
        self.h = os.path.join(rundir, "host")
        self.facts, self.lines = readme(os.path.join(self.h, "README"))
        self.launcher = read(os.path.join(rundir, "launcher.log")) or ""
        self.repo = repo
        self.reasons = []        # why it is not a PASS, each by name
        self.rows = []
        self.notes = []
        self.notrun = []
        self.known = list(known)  # (leg, cite, text): --known
        self.known_hits = []      # (log, leg, "KNOWN" or "NOT", cites or why)

    def bad(self, why):
        self.reasons.append(why)

    def all_known(self):
        """Every reason a KNOWN FAIL, or what check_gpu and make do because
        of one: check_gpu's count and RESULT, part 4's count, make's rc 2,
        check_wave's line run alone after make stopped. Nothing else."""
        hits = {}
        for log, _, ks, _ in self.known_hits:
            if ks == "KNOWN":
                hits[log] = hits.get(log, 0) + 1
        if not hits:
            return False
        for r in self.reasons:
            if "[KNOWN: " in r:
                continue
            m = re.match(r"^(\S+\.log): check_gpu: \d+ ok, (\d+) FAIL, ", r)
            if m and hits.get(m.group(1)) == int(m.group(2)):
                continue
            m = re.match(r"^(\S+\.log): check_gpu's RESULT: FAIL\b", r)
            if m and hits.get(m.group(1)):
                continue
            m = re.match(r"^check_gpu's part 4 \(the legs\): (\d+) FAIL$", r)
            if m and hits.get("check-gpu.log") == int(m.group(1)):
                continue
            if re.match(r"^make HIP=1 check-gpu: rc 2 "
                        r"|^make stopped at the recipe's first line, before check_wave's line \(rc 2 ", r) \
                    and hits.get("check-gpu.log"):
                continue
            return False
        return True

    # the tree, the build, the lock, the stop, the leftovers
    def tree(self):
        f = self.facts
        c = f.get("commit_asked", "")
        if not re.fullmatch(r"[0-9a-f]{40}", c):
            self.bad("the tree: no full commit asked for in README (%r)" % c)
        for when_ in ("setup", "start", "end"):
            hd, st = f.get("head_" + when_), f.get("status_" + when_)
            if hd is None:
                self.bad("the tree: no HEAD recorded at %s" % when_)
            elif hd != c:
                self.bad("the tree: HEAD at %s is %s, not the commit asked for, %s" % (when_, hd, c))
            if st is None:
                self.bad("the tree: no status recorded at %s, so its cleanness there is not known" % when_)
            elif st != "0":
                self.bad("the tree: %s file(s) changed at %s" % (st, when_))
        if "head_after_control" in f and (f["head_after_control"] != c or f.get("status_after_control") != "0"):
            self.bad("the tree: not clean at the commit after the control's restore")
        if not f.get("bundles_sha256", "").startswith("ok"):
            self.bad("the bundles: %s" % f.get("bundles_sha256", "no sha256 check recorded"))
        if f.get("kind") != "dry":
            if not f.get("build", "").startswith("rc 0 "):
                self.bad("the build: %s" % f.get("build", "not recorded"))
            if f.get("backend_hip_o") != "1":
                self.bad("the build: libcft.a's backend_hip.o: %s" % f.get("backend_hip_o", "not recorded"))
            exp = {"rx": "RX 7600", "wsl": "RTX 5060 Ti"}.get(f.get("kind"), "?")
            if exp not in f.get("probe", ""):
                self.bad("the device: the probe's line does not name %s: %s" % (exp, f.get("probe", "none")))
        if "refused" in f:
            self.bad("REFUSED: %s" % f["refused"])
        for k in ("setup", "subset", "control"):
            if k in f and (f[k].startswith("FAILED") or f[k].startswith("REFUSED") or "NOT clean" in f[k]):
                self.bad("%s: %s" % (k, f[k]))
        lk = f.get("locked")
        if lk is None:
            self.bad("the lock: the run under the lock never ended (no 'locked' line): %s"
                     % f.get("lock", f.get("lock_taken", "the lock never taken")))
        elif not lk.startswith("rc 0 "):
            self.bad("the run under the lock: %s" % lk)
        lo = f.get("leftovers", "")
        if not lo.startswith("none"):
            self.bad("leftovers: %s" % (lo or "not checked"))
        if not any(l.startswith("G2 DONE rc=0 ") for l in self.lines):
            self.bad("the session: %s" % next((l for l in self.lines if l.startswith("G2 DONE")), "no G2 DONE line"))

    def timing(self, logname, start_rx, end_rx):
        """(host clock, desktop clock) seconds between a log's first line
        matching start_rx and the first after it matching end_rx."""
        out = []
        for timed in (stamps(os.path.join(self.h, logname + ".stamps")),
                      desk_clock(self.dir).get(logname)):
            t0 = when(timed, start_rx)
            t1 = when(timed, end_rx, t0) if t0 is not None else None
            out.append(t1 - t0 if t0 is not None and t1 is not None else None)
        return out

    def verdict_holds(self, leg, vtext, det):
        """An ok verdict's own evidence: the witness's clause, one device line
        naming this host's GPU, and no FAIL line printed under it."""
        dev = "a device line each and every line the probe's"
        if leg == "check_python":          # its own form: the recipes' Python processes
            if "on the device, " + dev not in vtext:
                self.bad("%s: its ok verdict does not say its processes ran on the device, %s" % (leg, dev))
        else:
            if "; witness: " not in vtext or dev not in vtext:
                self.bad("%s: its ok verdict has no witness clause saying %s" % (leg, dev))
            dl = [d for d in det if d.startswith("device: ")]
            exp = {"rx": "RX 7600", "wsl": "RTX 5060 Ti"}.get(self.facts.get("kind"))
            if len(dl) != 1:
                self.bad("%s: %d device lines under its ok verdict, not one" % (leg, len(dl)))
            elif exp and exp not in dl[0]:
                self.bad("%s: its device line does not name the %s: %s" % (leg, exp, dl[0][:160]))
        fl = [d for d in det if d.startswith(("leg FAIL: ", "FAIL"))]
        if fl:
            self.bad("%s: its verdict is ok, and %d FAIL line(s) are printed under it: %s" % (leg, len(fl), fl[0][:200]))

    def controls_of(self, cg, where):
        """Every control of the witness's that the commit's check_gpu.py
        prints (parts 0 and 1): its verdict, or check_gpu's own NOT RUN note
        (control g where the host has no strace), which is said."""
        if not re.search(r"^  (ok  |FAIL) the clean run: ", cg, re.M):
            self.bad("%s: the witness's clean run (part 1's first verdict) is not in it" % where)
        for x in witness_controls(self.repo, self.facts.get("commit_asked", "")):
            if re.search(r"^  (ok  |FAIL) (control %s[: ]|.*\(control %s\))" % (x, x), cg, re.M):
                continue          # a FAIL is a reason already, by its part's count
            note = re.search(r"^  note: control %s NOT RUN\b.*$" % x, cg, re.M)
            if note:
                self.notes.append("%s: %s" % (where, note.group(0).strip()))
                continue
            self.bad("%s: the witness's control %s is not in it, neither its verdict nor check_gpu's NOT RUN note"
                     % (where, x))

    def legs_of(self, logname, legs, new, want_all):
        """Every leg in a check_gpu log: its row, and a reason for each that
        did not pass. want_all: every leg must have run (the gate)."""
        text = read(os.path.join(self.h, logname))
        if text is None:
            self.bad("%s: no log" % logname)
            return None, ""
        cg, rest = check_gpu_part(text)
        if cg is None:
            self.bad("%s: check_gpu never started%s" % (logname, "; " + next(
                (l for l in text.splitlines() if l.startswith(("REFUSED", "make: ***"))), "") if text else ""))
            return None, rest
        for leg in legs:
            v, p, nr, close = leg_parts(cg, leg)
            row = {"leg": leg, "log": logname}
            if v is None:
                row["verdict"] = "NOT RUN" if nr else "NO VERDICT"
                row["why"] = nr or "no verdict line"
                if want_all or (nr is None and close is not None):
                    self.bad(nr if nr else "%s: NO VERDICT (no verdict line)" % leg)
                elif nr:
                    self.notrun.append("%s (%s)" % (leg, nr))
                self.rows.append(row)
                continue
            rc, result, oks, fails, own, wit = leg_numbers(v[1])
            row.update({"verdict": "PASS" if v[0] == "ok" else "FAIL", "rc": rc, "result": result, "ok": oks,
                        "fail": fails, "own": own, "witness": wit})
            start = r"^  \.\.\. %s: " % re.escape(leg)
            end = r"^  (ok  |FAIL) %s[ :]" % re.escape(leg)
            row["host"], row["desk"] = self.timing(logname, start, end)
            if v[0] != "ok":
                row["fail_lines"] = [d[len("leg FAIL: "):] for d in leg_details(cg, leg) if d.startswith("leg FAIL: ")]
                ks, kt = known_verdict(leg_details(cg, leg), leg, fails, self.known)
                mark = ""
                if ks:
                    self.known_hits.append((logname, leg, ks, kt))
                    mark = (" [KNOWN: %s; every FAIL line of its a known one, printed below]" % kt if ks == "KNOWN"
                            else " [NOT the known FAIL: %s]" % kt)
                self.bad("%s: FAIL - %s%s" % (leg, v[1][:300], mark))
            elif fails:
                self.bad("%s: its verdict is ok but it counts %d FAIL" % (leg, fails))
            if v[0] == "ok":
                self.verdict_holds(leg, v[1], leg_details(cg, leg))
            if close is not None and close != row["verdict"]:
                self.bad("%s: the closing summary says %s, its verdict %s" % (leg, close, row["verdict"]))
            if want_all and close is None and re.search(r"^check_gpu: \d+ ok", cg, re.M):
                self.bad("%s: not in check_gpu's closing summary" % leg)
            if leg in new and v[0] == "ok":
                if p is None:
                    self.bad("%s: no planted-differences verdict" % leg)
                else:
                    row["plants"] = p[1][len(leg) + 2:]
                    if p[0] != "ok":
                        self.bad("%s: its planted differences: FAIL - %s" % (leg, p[1][:200]))
            self.rows.append(row)
        # check_gpu's own counts, held to its lines
        m = re.search(r"^check_gpu: (\d+) ok, (\d+) FAIL, in (\d+)m(\d+)s on (\S+?)(;.*)?$", cg, re.M)
        nok = len(re.findall(r"^  ok\b", cg, re.M))
        nfail = len(re.findall(r"^  FAIL\b", cg, re.M))
        res = re.findall(r"^RESULT: .*$", cg, re.M)
        cgsum = {"line": m.group(0) if m else None, "ok_lines": nok, "fail_lines": nfail, "result": res[-1] if res else None,
                 "sections": sections(cg)}
        if m is None:
            self.bad("%s: no closing check_gpu line (stopped, or never finished)" % logname)
        else:
            if (int(m.group(1)), int(m.group(2))) != (nok, nfail):
                self.bad("%s: check_gpu says %s ok, %s FAIL, and its log holds %d ok and %d FAIL lines"
                         % (logname, m.group(1), m.group(2), nok, nfail))
            if int(m.group(2)):
                self.bad("%s: %s" % (logname, m.group(0)))
            if want_all and m.group(6) and "NOT RUN" in m.group(6):
                self.bad("%s: legs left out: %s" % (logname, m.group(6).lstrip("; ")))
        if want_all:
            if not res or res[-1] != "RESULT: PASS":
                self.bad("%s: check_gpu's %s" % (logname, res[-1] if res else "no RESULT line"))
            for sec, name in (("0", "the device"), ("1", "the witness's controls"), ("2", "the routes"),
                              ("3", "the GPU seam"), ("4", "the legs")):
                ok_fail = cgsum["sections"].get(sec)
                if ok_fail is None:
                    self.bad("check_gpu's part %s (%s): not run" % (sec, name))
                elif ok_fail[1]:
                    self.bad("check_gpu's part %s (%s): %d FAIL" % (sec, name, ok_fail[1]))
                elif ok_fail[0] == 0 and sec != "4":
                    self.bad("check_gpu's part %s (%s): no verdict" % (sec, name))
            self.controls_of(cg, logname)
        return cgsum, rest

    def wave_of(self, logname, rest, label, required):
        present, oks, fails, result = wave_part(rest)
        host, desk = self.timing(logname, r"^python3 tools/check_wave\.py ", r"^RESULT: ")
        row = {"what": label, "present": present, "ok": oks, "fail": fails, "result": result, "host": host,
               "desk": desk}
        if present and (fails or result != "RESULT: PASS"):
            self.bad("check_wave (%s): %s, %d ok, %d FAIL" % (label, result or "no RESULT line", oks, fails))
        elif not present and required:
            self.bad("check_wave (%s): NOT RUN" % label)
        return row

    def seam_of(self, required=True):
        text = read(os.path.join(self.h, "p1p2.log"))
        s = seam_part(text)
        f = self.facts.get("seam")
        host, desk = self.timing("p1p2.log", r"^p1p2_seam: the ", r"^RESULT: ")
        row = {"present": s is not None, "line": f, "counts": s, "host": host, "desk": desk}
        if s is None:
            if required:
                self.bad("the seam script (p1p2_seam.py): NOT RUN")
            return row
        if not (f or "").startswith("rc 0 ") or s[1] or s[0] == 0 or s[2] != "RESULT: PASS":
            self.bad("the seam script (p1p2_seam.py): %d ok, %d FAIL, %s; %s" % (s[0], s[1], s[2], f))
        nok, nfail = len(re.findall(r"^  ok\b", text, re.M)), len(re.findall(r"^  FAIL\b", text, re.M))
        if (nok, nfail) != (s[0], s[1]):
            self.bad("the seam script (p1p2_seam.py): its count says %d ok, %d FAIL, and p1p2.log holds %d ok and "
                     "%d FAIL lines" % (s[0], s[1], nok, nfail))
        return row


def verdict_word(H, gate):
    if not H.reasons:
        return "PASS" if gate else "SUBSET, every item run passed"
    v = "FAIL, every FAIL a known one (--known), each printed" if H.all_known() else "FAIL"
    return v if gate else "SUBSET, " + v


def known_report(H, legs):
    """What became of each known FAIL given: seen, differing, or not shown."""
    out = []
    for leg, cite, text in H.known:
        hits = [h for h in H.known_hits if h[1] == leg]
        row = next((r for r in H.rows if r["leg"] == leg), None)
        if any(h[2] == "KNOWN" for h in hits):
            said = "SEEN, KNOWN: %s FAILed with this line, in %s" % (
                leg, ", ".join(h[0] for h in hits if h[2] == "KNOWN"))
        elif hits:
            said = "NOT the known FAIL: %s FAILed otherwise: %s" % (leg, hits[0][3])
        elif leg not in legs:
            said = ("not shown: %s is not one of check-gpu's legs at this commit (tools/check_gpu.py's GPU_LEGS), "
                    "so this run cannot show it" % leg)
        elif row is not None and row.get("verdict") == "PASS":
            said = "not shown: %s ran and PASSED here" % leg
        else:
            said = "not shown: %s did not run here (%s)" % (leg, row.get("why", "no row") if row else "not run")
        out.append("- %s (%s): %s\n  known line: `%s`" % (leg, cite, said, text[:400]))
    return out


def summarize(rundir, repo, known=()):
    """(Host, text) for one run directory."""
    H = Host(rundir, repo, known)
    f = H.facts
    out = []
    mode = f.get("mode", "?")
    commit = f.get("commit_asked", "")
    gate = mode.endswith("gate")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        H.bad("no commit asked for")
        return H, "## %s: no README with a commit (%s)\n" % (rundir, H.h)
    label = {"rx": "the RX 7600 (nvidia-box)", "wsl": "the RTX 5060 Ti (WSL cft-gpu)"}.get(f.get("kind"), f.get("kind"))
    if "refused" in f and "unreachable" in f["refused"]:
        # a host that did not answer: one named refusal, nothing derived from it
        H.bad("REFUSED: %s" % f["refused"])
        return H, ("## %s: %s at %s\n\n**Verdict: REFUSED** - %s. Nothing was booked for it and nothing ran on it.\n"
                   % (label, f.get("run", "?"), commit[:12], f["refused"]))
    legs, new = gpu_legs(repo, commit)
    H.tree()
    out.append("## %s, %s: %s at %s" % (label, "THE GATE" if gate else "A NAMED SUBSET, NOT THE GATE",
                                        f.get("run", "?"), commit[:12]))
    out.append("")
    cgsum = wave = None
    if gate:
        cgsum, rest = H.legs_of("check-gpu.log", legs, new, True)
        wave = H.wave_of("check-gpu.log", rest, "the recipe's second line", False)
        if not wave["present"]:
            text_alone = read(os.path.join(H.h, "check-wave-alone.log"))
            if text_alone is not None:
                wave = H.wave_of("check-wave-alone.log", text_alone, "run on its own after make stopped", True)
                # the whole fact in one reason: make stopped, and what check_wave's line then did
                H.bad("make stopped at the recipe's first line, before check_wave's line (%s); check_wave's line "
                      "then ran on its own, as the recipe spells it: %s, %d ok, %d FAIL"
                      % (f.get("gate_make", "?"), wave["result"] or "no RESULT line", wave["ok"], wave["fail"]))
            else:
                H.bad("check_wave's line: NOT RUN (%s)" % f.get("check_wave_alone", "make stopped before it"))
        if not f.get("gate_make", "").startswith("rc 0 "):
            H.bad("make HIP=1 check-gpu: %s" % f.get("gate_make", "never ended"))
        seam = H.seam_of(True)
    else:
        seam = None
        items = [(k[len("item "):], v) for k, v in ((l.partition(": ")[0], l.partition(": ")[2]) for l in H.lines)
                 if k.startswith("item ") and not k.endswith(" start")]
        plan = [l.split()[0] for l in (read(os.path.join(H.h, "plan.txt")) or "").splitlines()
                if l.strip() and not l.startswith("#")]
        ran = []
        for name, v in items:
            if v.startswith("NOT RUN"):
                H.notrun.append("%s (%s)" % (name, v))
                continue
            ran.append(name)
            log = "item-%s.log" % name
            before = len(H.reasons)
            if name in legs:
                H.legs_of(log, [name], new, False)
            elif name == "check_wave":
                wave = H.wave_of(log, read(os.path.join(H.h, log)) or "", "the recipe's second line, alone", True)
            elif name == "parts":
                cg, _ = check_gpu_part(read(os.path.join(H.h, log)) or "")
                sec = sections(cg or "")
                for s_, nm in (("0", "the device"), ("1", "the witness's controls"), ("2", "the routes"),
                               ("3", "the GPU seam")):
                    if s_ not in sec:
                        H.bad("parts: check_gpu's part %s (%s): not run" % (s_, nm))
                    elif sec[s_][1] or not sec[s_][0]:
                        H.bad("parts: check_gpu's part %s (%s): %d ok, %d FAIL" % (s_, nm, sec[s_][0], sec[s_][1]))
                H.controls_of(cg or "", log)
                H.notes.append("parts (--no-legs): " + "; ".join("part %s %d ok %d FAIL" % (k, v_[0], v_[1])
                                                                  for k, v_ in sorted(sec.items())))
            elif name == "seam":
                seam = H.seam_of(True)
            # the item's own exit status, held to what its log shows
            m = re.match(r"rc (-?\d+)\b", v)
            if m is None:
                H.bad("item %s: no exit status in README (%s)" % (name, v[:120]))
            elif m.group(1) != "0" and len(H.reasons) == before:
                H.bad("item %s: rc %s, and its log shows no FAIL (README: %s)" % (name, m.group(1), v[:120]))
            elif m.group(1) == "0" and len(H.reasons) > before:
                H.bad("item %s: rc 0, and its log is not a PASS: README and the log disagree" % name)
        for name in plan:
            if name not in ran and not any(n.startswith(name + " ") for n in H.notrun):
                H.notrun.append("%s (in the plan, never reached)" % name)
        named = set(plan)
        H.notrun += ["%s (not in this subset's plan)" % leg for leg in legs if leg not in named]
        if "check_wave" not in named:
            H.notrun.append("check_wave's line (not in this subset's plan)")
        if "seam" not in named:
            H.notrun.append("the seam script (not in this subset's plan)")
        if "parts" not in named:
            H.notrun.append("check_gpu's parts 0-3: the witness's controls, the routes, the GPU seam (not in the plan)")

    # THE CONTROL, read before the verdict, which it counts in: absent where
    # the mode asks for it, not holding, or its planted make returning 0 is
    # each a FAIL by name
    ctl = read(os.path.join(H.h, "control.log"))
    ctl_text = None
    if ctl is not None:
        ctl_text = control_verdict(H, ctl, new)
    elif mode.startswith("control+"):
        H.bad("THE CONTROL: control.log is absent, and the mode is %s, which runs the control first" % mode)
    # the verdict first, then the facts
    out.append("**Verdict: %s**%s" % (verdict_word(H, gate), "" if gate else " - a named subset is never the gate; "
                                                                             "the items NOT RUN are listed below"))
    for r in H.reasons:
        out.append("- %s" % r)
    out.append("")
    if H.known:
        out.append("Known FAILs given (--known), each held to this run:")
        out += known_report(H, legs)
        out.append("")
    out.append("- host: %s; kind %s; mode %s; booking ends %s" % (f.get("host"), f.get("kind"), mode,
                                                                   f.get("booking_end")))
    out.append("- tree: asked %s; HEAD %s at the build, %s when the lock was taken, %s at the end; files changed %s/%s/%s"
               % (commit, f.get("head_setup", "-")[:12], f.get("head_start", "-")[:12], f.get("head_end", "-")[:12],
                  f.get("status_setup", "-"), f.get("status_start", "-"), f.get("status_end", "-")))
    out.append("- pins: %s" % ", ".join("%s %s" % (k[4:], v_[:12]) for k, v_ in f.items() if k.startswith("pin_")))
    out.append("- bundles: %s; scripts %s" % (f.get("bundles_sha256"), f.get("scripts_sha256")))
    out.append("- the seam script: %s" % seam_sha(rundir, f))
    out.append("- build: %s; backend_hip.o %s" % (f.get("build"), f.get("backend_hip_o")))
    out.append("- device: %s" % f.get("probe"))
    out.append("- lock: waited %s; taken %s; %s" % (f.get("lock_wait"), f.get("lock_taken", f.get("lock")),
                                                     f.get("locked")))
    out.append("- leftovers: %s" % f.get("leftovers"))
    dl = re.findall(r"^desktop_(start|end): (.*)$", H.launcher, re.M)
    if dl:
        out.append("- by the desktop's clock around the host call: %s" % "; ".join("%s %s" % x for x in dl))
    out.append("")
    if cgsum:
        out.append("check_gpu: `%s`; %s; %d ok and %d FAIL lines counted here; parts %s"
                   % (cgsum["line"], cgsum["result"], cgsum["ok_lines"], cgsum["fail_lines"],
                      ", ".join("%s: %d ok %d FAIL" % (k, x[0], x[1]) for k, x in sorted(cgsum["sections"].items()))))
        out.append("")
    if H.rows:
        out.append("| leg | verdict | ok | FAIL | check_gpu's time | host clock | desktop clock | witness |")
        out.append("|---|---|---|---|---|---|---|---|")
        for r in H.rows:
            w = r.get("witness") or r.get("why") or ""
            out.append("| %s | %s | %s | %s | %s | %s | %s | %s |" % (
                r["leg"], r["verdict"], "-" if r.get("ok") is None else r["ok"],
                "-" if r.get("fail") is None else r["fail"], mmss(r.get("own")), mmss(r.get("host")),
                mmss(r.get("desk")), w.replace("|", "/")[:260]))
        out.append("")
        fl = [r for r in H.rows if r.get("verdict") == "FAIL"]
        if fl:
            out.append("The failing legs' own FAIL lines, as check_gpu printed them under each verdict:")
            for r in fl:
                for x in r.get("fail_lines") or ["(none printed)"]:
                    out.append("- %s: `%s`" % (r["leg"], x))
            out.append("")
        pl = [r for r in H.rows if r.get("plants")]
        if pl:
            out.append("Planted differences (check_gpu's, the legs round 6 added):")
            for r in pl:
                out.append("- %s: %s" % (r["leg"], r["plants"][:220]))
            out.append("")
    if wave:
        out.append("check_wave (%s): %s; %d ok, %d FAIL; host clock %s, desktop clock %s"
                   % (wave["what"], wave["result"] if wave["present"] else "NOT RUN", wave["ok"], wave["fail"],
                      mmss(wave["host"]), mmss(wave["desk"])))
    if seam:
        c = seam["counts"]
        out.append("the seam script: %s; %s; host clock %s, desktop clock %s"
                   % ("p1p2_seam: %d ok, %d FAIL, %s" % c if c else "NOT RUN", seam["line"], mmss(seam["host"]),
                      mmss(seam["desk"])))
    for n in H.notes:
        out.append(n)
    if H.notrun:
        out.append("")
        out.append("NOT RUN (%d):" % len(H.notrun))
        for n in H.notrun:
            out.append("- %s" % n)
    if ctl_text:
        out.append("")
        out.append(ctl_text)
    return H, "\n".join(out) + "\n"


def control_verdict(H, ctl, new):
    """The session's own control: check_record_grammar planted to fail
    (gate_host.sh), check_version beside it, read by the same reader. It
    holds only when check_record_grammar is the one FAIL, named, nothing
    else failed, check_version passed, check_wave's line did not run, and
    the planted make returned non-zero; where it does not, each way it
    does not is a reason of the run's own (H.bad), by name."""
    C = Host(H.dir, H.repo)
    C.facts = H.facts
    C.legs_of("control.log", ["check_version", "check_record_grammar"], new, False)
    named = [r for r in C.reasons if r.startswith("check_record_grammar: FAIL")]
    # check_gpu's closing line echoes the one FAIL; anything else is another failure
    others = [r for r in C.reasons if not r.startswith("check_record_grammar:")
              and not re.match(r"control\.log: check_gpu: \d+ ok, 1 FAIL, ", r)]
    rc = H.facts.get("control_make_rc")
    cv = next((r["verdict"] for r in C.rows if r["leg"] == "check_version"), None)
    why = []
    if len(named) != 1:
        why.append("check_record_grammar is not read as the one FAIL (%d FAIL reason(s) name it)" % len(named))
    if others:
        why.append("something else failed in it: %s" % others[0][:200])
    if cv != "PASS":
        why.append("check_version beside it is %s, not PASS" % (cv or "not read"))
    if re.search(r"^python3 tools/check_wave\.py ", ctl, re.M):
        why.append("check_wave's line ran in it, which GPU_LEGS should have left out")
    if rc is None:
        why.append("no exit status of its make recorded (control_make_rc)")
    elif rc == "0":
        why.append("its planted make returned rc 0: a failing leg did not fail make")
    for w in why:
        H.bad("THE CONTROL does not hold (the planted failing leg, control.log): %s" % w)
    return ("THE CONTROL (a planted failing leg: %s): make rc %s; read by this reader: %s%s - the control %s"
            % (H.facts.get("control_plant", "?")[:160], rc,
               "; ".join(C.reasons) or "no failure found",
               "; check_version %s" % (cv or "?"),
               "HOLDS: the FAIL is named, check_record_grammar, and nothing else" if not why
               else "DOES NOT HOLD: " + "; ".join(why)))


# ---------------------------------------------------------------- the reader's control


def plants(hostdir, mode):
    """(name, file, [(old, new), ...], what the verdict must name) for one
    run's logs. Each old must be in its file exactly once, and each edit
    lands exactly once in turn."""
    out = []

    def add(name, fname, old, new, must):
        out.append((name, fname, [(old, new)], must))

    cgl = read(os.path.join(hostdir, "check-gpu.log")) or ""
    lines = cgl.splitlines()
    vlines = [l for l in lines if re.match(r"^  ok   \w+ \((quick form|--light form|the recipes)", l)]
    closing = [l for l in lines if re.match(r"^  \w+\s+PASS\s+\d+m\d+s$", l)]
    mcount = re.search(r"^check_gpu: (\d+) ok, 0 FAIL,.*$", cgl, re.M)
    for l in vlines:
        leg = l.split()[1]
        add("%s's verdict turned to FAIL" % leg, "check-gpu.log", l, l.replace("  ok   ", "  FAIL ", 1), leg)
    if vlines:
        for l in sorted({vlines[0], vlines[len(vlines) // 2], vlines[-1]}, key=vlines.index):
            leg = l.split()[1]
            add("%s's verdict line taken out" % leg, "check-gpu.log", l + "\n", "", leg)
        l = next((x for x in vlines if ", 0 FAIL, " in x), None)
        if l:
            leg = l.split()[1]
            add("%s's count, 0 FAIL to 1 FAIL" % leg, "check-gpu.log", l, l.replace(", 0 FAIL, ", ", 1 FAIL, ", 1), leg)
        # a failing leg as check_gpu prints one: its verdict, its closing
        # line, check_gpu's count and its RESULT all agree. Only the leg's
        # own verdict names it.
        cg, _ = check_gpu_part(cgl)
        last2 = (cg or "").rstrip("\n").split("\n")[-2:]     # check_gpu's RESULT with the line before it
        rl = "\n".join(last2) + "\n" if len(last2) == 2 and last2[1].startswith("RESULT: PASS") else None
        for l in sorted({vlines[0], vlines[len(vlines) // 2], vlines[-1]}, key=vlines.index):
            leg = l.split()[1]
            cl = next((x for x in closing if x.split()[0] == leg), None)
            if cl and mcount and rl:
                n = int(mcount.group(1))
                add_m = [(l, l.replace("  ok   ", "  FAIL ", 1)), (cl, cl.replace("PASS", "FAIL", 1)),
                         (mcount.group(0), mcount.group(0).replace("%d ok, 0 FAIL" % n, "%d ok, 1 FAIL" % (n - 1), 1)),
                         (rl, last2[0] + "\nRESULT: FAIL\n")]
                out.append(("%s failing as check_gpu prints a FAIL (verdict, closing line, count, RESULT)" % leg,
                            "check-gpu.log", add_m, leg + ": FAIL"))
    pls = [l for l in lines if re.match(r"^  ok   \w+: the planted differences", l)]
    if pls:
        l = pls[len(pls) // 2]
        leg = l.split()[1].rstrip(":")
        add("%s's planted differences turned to FAIL" % leg, "check-gpu.log", l, l.replace("  ok   ", "  FAIL ", 1), leg)
        l = pls[-1]
        leg = l.split()[1].rstrip(":")
        add("%s's planted-differences line taken out" % leg, "check-gpu.log", l + "\n", "", leg)
    if closing:
        cl = closing[len(closing) // 2]
        leg = cl.split()[0]
        add("%s in the closing summary turned to FAIL" % leg, "check-gpu.log", cl, cl.replace("PASS", "FAIL", 1), leg)
    m = re.search(r"^check_gpu: (\d+) ok,.*$", cgl, re.M)
    if m:
        add("check_gpu's closing count, one ok more", "check-gpu.log", m.group(0),
            m.group(0).replace("%s ok" % m.group(1), "%d ok" % (int(m.group(1)) + 1), 1), "check_gpu says")
    if vlines:
        # an ok verdict's own evidence: a FAIL line under it, its witness
        # clause, its device line
        # (an insertion as an edit of the line and the one after it, so that
        # what it replaced is gone: land() holds every edit to that)
        l = vlines[len(vlines) // 2]
        leg = l.split()[1]
        nx = lines[lines.index(l) + 1] if lines.index(l) + 1 < len(lines) else ""
        add("a `leg FAIL:` line under %s's ok verdict" % leg, "check-gpu.log", l + "\n" + nx + "\n",
            l + "\n       leg FAIL: FAIL planted by the reader's control\n" + nx + "\n", leg)
        l = next((x for x in vlines if "; witness: " in x), None)
        if l:
            leg = l.split()[1]
            add("%s's witness clause taken out of its verdict" % leg, "check-gpu.log", l, l[:l.find("; witness: ")], leg)
        for i, l in enumerate(lines):
            if l != vlines[-1]:
                continue
            j = i + 1
            while j < len(lines) and lines[j].startswith("       ") and not lines[j].startswith("       device: "):
                j += 1
            if j < len(lines) and lines[j].startswith("       device: "):
                leg = l.split()[1]
                add("%s's device line taken out" % leg, "check-gpu.log", "\n".join(lines[i:j + 1]) + "\n",
                    "\n".join(lines[i:j]) + "\n", leg)
            break
    ctl = [l for l in lines if l.startswith("  ok   control b:")]
    if ctl:
        add("a control of the witness's turned to FAIL", "check-gpu.log", ctl[0], ctl[0].replace("  ok   ", "  FAIL ", 1),
            "part 1")
        add("a control of the witness's taken out (control b)", "check-gpu.log", ctl[0] + "\n", "", "control b")
    _, rest = check_gpu_part(cgl)
    if re.findall(r"^RESULT: PASS$", rest, re.M):
        i = cgl.rfind("\nRESULT: PASS")
        i = cgl.rfind("\n", 0, i)       # with the line before it: check_gpu's own may read the same
        tail = cgl[i:]
        k = tail.rfind("RESULT: PASS")
        add("check_wave's RESULT turned to FAIL", "check-gpu.log", tail, tail[:k] + tail[k:].replace("PASS", "FAIL", 1),
            "check_wave")
        wl = [l for l in rest.splitlines() if l.startswith("  ok   ")]
        if wl:
            pick = wl[len(wl) // 2]
            add("one of check_wave's verdicts turned to FAIL", "check-gpu.log", pick,
                pick.replace("  ok   ", "  FAIL ", 1), "check_wave")
        j = cgl.find("\npython3 tools/check_wave.py ")
        if j >= 0:
            add("check_wave's line and all it printed taken out", "check-gpu.log", cgl[j:], "\n", "check_wave")
    # check_wave's line run on its own after make stopped (check-wave-alone.log)
    wa = read(os.path.join(hostdir, "check-wave-alone.log")) or ""
    wl = [l for l in wa.splitlines() if l.startswith("  ok   ")]
    if wl:
        pick = wl[len(wl) // 2]
        add("one of check_wave's verdicts turned to FAIL (check-wave-alone.log)", "check-wave-alone.log", pick,
            pick.replace("  ok   ", "  FAIL ", 1), "check_wave")
    if re.findall(r"^RESULT: PASS$", wa, re.M):
        add("check_wave's RESULT turned to FAIL (check-wave-alone.log)", "check-wave-alone.log", "\nRESULT: PASS",
            "\nRESULT: FAIL", "check_wave")
    sp = read(os.path.join(hostdir, "p1p2.log")) or ""
    sl = re.findall(r"^p1p2_seam: \d+ ok, 0 FAIL$", sp, re.M)
    if sl:
        add("the seam script's count, 0 FAIL to 1 FAIL", "p1p2.log", sl[-1], sl[-1].replace("0 FAIL", "1 FAIL"),
            "the seam script")
        sls = sp.splitlines()
        so = [i for i, l in enumerate(sls) if l.startswith("  ok   ")]
        if so and so[len(so) // 2] + 1 < len(sls):
            i = so[len(so) // 2]
            add("a FAIL line in the middle of the seam's log, its count unchanged", "p1p2.log",
                sls[i] + "\n" + sls[i + 1] + "\n", sls[i] + "\n  FAIL planted by the reader's control\n" + sls[i + 1] + "\n",
                "the seam script")
    cl_ = read(os.path.join(hostdir, "control.log")) or ""
    cv = re.search(r"^  FAIL check_record_grammar \(.*$", cl_, re.M)
    if cv:
        add("THE CONTROL's planted FAIL read as ok (control.log)", "control.log", cv.group(0),
            cv.group(0).replace("  FAIL ", "  ok   ", 1), "THE CONTROL")
    rd = read(os.path.join(hostdir, "README")) or ""
    m = re.search(r"^control_make_rc: [1-9]\d*$", rd, re.M)
    if m:
        add("THE CONTROL's planted make returning 0", "README", m.group(0), "control_make_rc: 0", "THE CONTROL")
    m = re.search(r"^status_end: 0\n", rd, re.M)
    if m:
        add("the tree's status at the end not recorded", "README", m.group(0), "", "the tree")
    m = re.search(r"^head_end: ([0-9a-f]{40})$", rd, re.M)
    if m:
        add("the tree's HEAD at the end, another commit", "README", m.group(0),
            "head_end: %040x" % (int(m.group(1), 16) ^ 1), "the tree")
    m = re.search(r"^status_start: 0$", rd, re.M)
    if m:
        add("one file changed in the tree when the lock was taken", "README", m.group(0), "status_start: 1", "the tree")
    m = re.search(r"^locked: rc 0 .*$", rd, re.M)
    if m:
        add("the run stopped at its stop", "README", m.group(0),
            m.group(0).replace("rc 0 ", "rc 124: STOPPED at the stop, before it ended ", 1), "the run under")
    return out


def land(text, edits):
    """The text with each edit made exactly once, or None if one did not
    land exactly once."""
    for old, new in edits:
        if text.count(old) != 1:
            return None
        planted = text.replace(old, new, 1)
        if planted == text or len(planted) != len(text) - len(old) + len(new) or old in planted:
            return None
        text = planted
    return text


def known_plants(H0):
    """For each FAIL the run marks KNOWN: its FAIL line with its last
    character changed, and its verdict counting one FAIL more. Each must
    turn the mark to NOT the known FAIL: the mark holds the line exactly and
    every FAIL of the leg."""
    out = []
    for log, leg, ks, _ in H0.known_hits:
        if ks != "KNOWN":
            continue
        text = read(os.path.join(H0.h, log)) or ""
        lines = text.splitlines()
        idx = [i for i, l in enumerate(lines) if VERDICT.match(l) and VERDICT.match(l).group(2).startswith(leg + " (")]
        if not idx:
            continue
        v = lines[idx[-1]]
        fl = [l for l in lines[idx[-1] + 1:] if l.startswith("       ")]
        fl = [l for l in fl if l.strip().startswith("leg FAIL: ")]
        if fl:
            l = fl[0]
            out.append(("%s's known FAIL line, its last character changed" % leg, log,
                        [(l + "\n", l[:-1] + ("#" if l[-1] != "#" else "%") + "\n")], "[NOT the known FAIL: "))
        m = re.search(r", (\d+) FAIL, ", v)
        if m:
            out.append(("%s's verdict counting one FAIL more than its known line(s)" % leg, log,
                        [(v + "\n", v.replace(m.group(0), ", %d FAIL, " % (int(m.group(1)) + 1), 1) + "\n")],
                        "[NOT the known FAIL: "))
    return out


def cmd_control(rundir, repo, quiet=False, known=()):
    """Each plant in a copy of the run's files; each must land exactly once
    and turn the verdict to FAIL naming what it planted."""
    host = os.path.join(rundir, "host")
    H0, _ = summarize(rundir, repo, known)
    base_ok = not H0.reasons
    results, refused = [], []
    for name, fname, edits, must in plants(host, H0.facts.get("mode", "")) + known_plants(H0):
        text = read(os.path.join(host, fname))
        planted = None if text is None else land(text, edits)
        if planted is None:
            refused.append("%s: an edit's target is not in %s exactly once" % (name, fname))
            continue
        tmp = tempfile.mkdtemp(prefix="g2_ctl_")
        try:
            shutil.copytree(rundir, os.path.join(tmp, "run"))
            with open(os.path.join(tmp, "run", "host", fname), "w", encoding="utf-8", newline="\n") as f:
                f.write(planted)
            H, _ = summarize(os.path.join(tmp, "run"), repo, known)
            # caught: a reason the clean run did not give, naming what was
            # planted. Others it brings (a verdict turned to FAIL also puts
            # check_gpu's own count out of step with its lines) are printed.
            new_r = [r for r in H.reasons if r not in H0.reasons]
            named = [r for r in new_r if must in r]
            extra = [r for r in new_r if must not in r]
            results.append((name, bool(named), named[:1] or new_r[:2] or ["no new reason: the verdict did not change"],
                            extra[:2]))
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    n = sum(1 for r in results if r[1])
    ok = results and n == len(results) and not refused
    lines = ["THE READER'S CONTROL: %d of %d plants caught by name, %d refused (a plant must land exactly once); "
             "on a run whose own verdict is %s" % (n, len(results), len(refused), "PASS" if base_ok else "FAIL")]
    for name, caught, said, extra in results:
        if not caught or not quiet:
            lines.append("  %s %s: %s%s" % ("ok  " if caught else "MISS", name, "; ".join(said)[:200],
                                            (" - and also: " + "; ".join(extra)[:200]) if extra else ""))
    for r in refused:
        lines.append("  REFUSED %s" % r)
    return bool(ok), "\n".join(lines)


def cmd_known(a):
    """Each FAIL verdict in one log against the known FAILs given: KNOWN or
    NOT KNOWN, by name (release_gate.sh's urgents). Exit 0 only when there
    is at least one and every one is KNOWN."""
    known = parse_known(a.known)
    lines = (read(a.log) or "").splitlines()
    n = nk = 0
    for i, l in enumerate(lines):
        m = re.match(r"^  FAIL ([A-Za-z0-9_]+)(.*)$", l)
        if not m:
            continue
        n += 1
        leg = m.group(1)
        ks, kt = known_verdict(details_after(lines, i), leg, leg_numbers(m.group(2))[3], known) \
            if m.group(2).startswith(" (") else (None, "")
        if ks == "KNOWN":
            nk += 1
            print("KNOWN %s: %s" % (leg, kt))
        elif ks == "NOT":
            print("NOT KNOWN %s: %s" % (leg, kt))
        else:
            print("NOT KNOWN %s: no known FAIL given for it: %s" % (leg, l.strip()[:200]))
    print("known: %d FAIL verdict(s) in %s, %d of them KNOWN" % (n, os.path.basename(a.log), nk))
    return 0 if n and nk == n else 1


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    sub = ap.add_subparsers(dest="cmd", required=True)
    s = sub.add_parser("summary")
    s.add_argument("rundirs", nargs="+")
    s.add_argument("--repo", default=os.environ.get("GATE_REPO", DEFAULT_REPO))
    s.add_argument("--out")
    s.add_argument("--no-control", action="store_true")
    s.add_argument("--joint", action="store_true",
                   help="the gate's verdict: the RX 7600's run and the RTX 5060 Ti's, at one commit, both control+gate")
    KH = ("a FAIL known before the run, 'LEG|CITE|TEXT' (TEXT: the leg's FAIL line, its leading FAIL optional); "
          "marked KNOWN only where every FAIL line printed under the leg's verdict is a known line exactly, none "
          "printed twice, as many as its FAIL count; never hidden; repeatable")
    s.add_argument("--known", action="append", default=[], help=KH)
    c = sub.add_parser("control")
    c.add_argument("rundir")
    c.add_argument("--repo", default=os.environ.get("GATE_REPO", DEFAULT_REPO))
    c.add_argument("--known", action="append", default=[], help=KH)
    kn = sub.add_parser("known")
    kn.add_argument("log")
    kn.add_argument("--known", action="append", default=[], help=KH)
    st = sub.add_parser("stamp")
    st.add_argument("file")
    st.add_argument("mirror")
    cl = sub.add_parser("clock")
    cl.add_argument("--dir", required=True)
    cl.add_argument("--out", required=True)
    cl.add_argument("--stop", required=True)
    cl.add_argument("--every", type=float, default=5.0)
    rp = sub.add_parser("replay")
    rp.add_argument("file")
    rp.add_argument("--delay", type=float, default=float(os.environ.get("G2_REPLAY_DELAY", "0.002")),
                    help="seconds a line (default $G2_REPLAY_DELAY or 0.002): a dry run's stop is tested with a slow one")
    a = ap.parse_args()
    if a.cmd == "stamp":
        return cmd_stamp(a)
    if a.cmd == "clock":
        return cmd_clock(a)
    if a.cmd == "replay":
        return cmd_replay(a)
    if a.cmd == "known":
        return cmd_known(a)
    known = parse_known(a.known)
    if a.cmd == "control":
        ok, text = cmd_control(os.path.abspath(a.rundir), a.repo, known=known)
        print(text)
        return 0 if ok else 1
    if a.joint:
        refused = joint_refusal(a.rundirs)
        if refused:
            text = ("# The GPU release gate: REFUSED, no joint verdict\n\n- %s\n\nA joint summary reads two runs, the "
                    "RX 7600's (kind rx) and the RTX 5060 Ti's (kind wsl), at one commit, both in mode control+gate. "
                    "Each run's own summary still speaks for its host.\n" % "\n- ".join(refused))
            if a.out:
                with open(a.out, "w", encoding="utf-8", newline="\n") as f:
                    f.write(text)
            sys.stdout.write(text)
            return 2
    texts, verdicts = [], []
    for d in a.rundirs:
        H, text = summarize(os.path.abspath(d), a.repo, known)
        if not a.no_control and os.path.exists(os.path.join(d, "host", "check-gpu.log")):
            ok, ctext = cmd_control(os.path.abspath(d), a.repo, quiet=True, known=known)
            text += "\n" + ctext + "\n"
            if not ok:
                H.bad("the reader's control did not hold")
        texts.append(text)
        gate = H.facts.get("mode", "").endswith("gate")
        verdicts.append((d, H, gate, not H.reasons, verdict_word(H, gate)))
    allpass = all(g and p for _, _, g, p, _ in verdicts) and len(verdicts) > 0
    lines = []
    for d, H, g, p, w in verdicts:
        lines.append("- %s: %s" % (os.path.basename(os.path.normpath(d)), w if g else "a named subset: " + w[len("SUBSET, "):]))
    if a.joint:
        c = verdicts[0][1].facts.get("commit_asked", "?")
        head = ["# The GPU release gate at %s, both hosts: %s" % (c[:12], "PASS" if allpass else "NOT A PASS"), ""]
        head += lines + ["", "The joint verdict: a PASS only when the RX 7600's run and the RTX 5060 Ti's run are each a "
                         "PASS of the gate (mode control+gate) at %s; each run's own summary follows." % c, ""]
    elif len(verdicts) == 1:
        d, H, g, p, w = verdicts[0]
        head = ["# One host's run, %s at %s: %s" % (host_label(H), H.facts.get("commit_asked", "?")[:12],
                                                     w if g else "a named subset, " + w[len("SUBSET, "):]), ""]
        head += lines + ["", "This summary speaks for this host only. The release gate's verdict is the joint summary "
                         "of both hosts' runs at one commit (gate_summary.py summary --joint).", ""]
    else:
        head = ["# %d runs, each for its own host only: no joint verdict" % len(verdicts), ""]
        head += lines + ["", "Each summary below speaks for its own host. This is not the release gate's verdict, "
                         "whatever the runs' own verdicts are, and it exits 2, as a verdict refused does. The gate's "
                         "verdict is the joint summary of both hosts' runs at one commit (gate_summary.py summary "
                         "--joint).", ""]
    text = "\n".join(head) + "\n".join(texts)
    if a.out:
        with open(a.out, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    sys.stdout.write(text)
    if len(verdicts) > 1 and not a.joint:
        return 2            # several runs without --joint: no verdict, never 0
    return 0 if allpass else 1


def host_label(H):
    f = H.facts
    return {"rx": "the RX 7600 (nvidia-box)", "wsl": "the RTX 5060 Ti (WSL cft-gpu)"}.get(f.get("kind"),
                                                                                         "kind %s" % f.get("kind"))


def joint_refusal(rundirs):
    """Why these runs cannot be read as the gate together, or []: two runs,
    one of each kind (rx, wsl), at one commit, both in mode control+gate."""
    why = []
    facts = [(d, readme(os.path.join(d, "host", "README"))[0]) for d in rundirs]
    if len(facts) != 2:
        why.append("%d run(s) given, not two" % len(facts))
    kinds = sorted(f.get("kind", "none") for _, f in facts)
    if kinds != ["rx", "wsl"]:
        why.append("the kinds are %s, not one rx and one wsl" % ", ".join(kinds))
    commits = sorted({f.get("commit_asked", "none") for _, f in facts})
    if len(commits) != 1:
        why.append("the runs are at %d commits (%s), not one" % (len(commits), ", ".join(c[:12] for c in commits)))
    for d, f in facts:
        if f.get("mode") != "control+gate":
            why.append("%s is in mode %s, not control+gate" % (os.path.basename(os.path.normpath(d)), f.get("mode", "none")))
    return why


if __name__ == "__main__":
    sys.exit(main())
