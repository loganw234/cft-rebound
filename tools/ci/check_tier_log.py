#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""Did every leg of a suite tier run? Read from the tier's own log.

CI runs `make check-quick` (or `make check-light`) and then this, on the
log the tier wrote (.github/workflows/ci.yml). A green tier is an exit
code; this reads the log, because a quick tier SKIPS a leg whose inputs
are unchanged (tools/gate_cache.py) and a skipped leg exits 0 as well.

THE LEG LIST IS DERIVED, NEVER TYPED
-----------------------------------
The legs are the `--leg NAME` lines of the tier's recipe in the Makefile,
read the way make reads a recipe: the tab-led lines after the rule line,
on through blank lines and column-0 comments, with backslash
continuations joined. A leg added to the recipe is counted by the next
run without this file changing. Anything it cannot read - a leg name
made of a variable, a second recipe for the tier, no recipe at all - is
refused by name rather than guessed at. So is a leg listed twice in one
recipe: gate_cache.py keeps one stamp a leg name, so one pass would
stand for both lines.

WHAT IT CHECKS, PER LEG
-----------------------
  executed  make echoed the leg's command line (make runs a recipe line
            right after echoing it; the tiers' leg lines carry no `@`).
  skipped   tools/gate_cache.py printed its skip line for the leg. The
            line's pattern is read from gate_cache.py's own format
            string, not copied here: a reworded skip line would
            otherwise stop being seen, silently.
  verdict   the leg's row in the gate-cache report that the tier's
            recipe prints last. gate_cache.py prints nothing when a leg
            runs, and the gates' own last words have no common form
            (the constants leg ends "(--no-write: not emitting)"), so
            the one uniform per-leg verdict in the log is that row: a
            stamp is written only when the leg's command returned 0, and
            a failure removes it. CI starts every run with no gate cache
            (--before refuses otherwise), so each row was written by this
            run, and a row older than --start-file is refused too.

A leg that ran, passed and printed nothing at all is refused too: every
gate here states its verdict in words, and silence is how a leg whose
command became a no-op would look.

IT NEVER PASSES WITHOUT ITS TWO WITNESSES
-----------------------------------------
--log needs --start-file, the time --before wrote, and --rc-file, make's
exit status. A missing, empty or unreadable start file, or one that does
not hold a time, fails the check: without it no stamp can be dated to
this run. A missing, empty or unreadable rc file fails it too, and so
does any status but 0. A tier whose make failed never passes, whatever
stamps the log shows.

NOT THE KEYS
------------
A report row's 12-digit key is printed and not compared with anything.
Within a CI run it cannot belong to another command: the cache starts
empty, a stamp is named by its leg, a tier runs each leg once (a second
listing is refused above), and a row older than the start file is
refused. Recomputing a key from the log would not be faithful either. On
Windows make echoes `/c/.../python.exe` after `--`, while gate_cache.py,
a native program, received `C:/.../python.exe` from MSYS2 and keyed on
that (measured on the desktop, 2026-12-01: build/.gate-cache/
constants.json's cmd against make's echo of the same line).

It prints a table - each leg, what it took (from consecutive stamps)
and its own last line, for a reader - then the count line, e.g.

    check-quick: 26 legs listed, 26 executed, 0 skipped

and PASS, or a FAIL line naming each leg that is not executed, skipped,
or without its verdict; a leg in the log that the recipe does not list;
a leg that ran twice. When make stopped, the leg it stopped on is named
from make's own `make: *** [Makefile:LINE: tier] Error N` line, by the
recipe line it points at.

    check_tier_log.py --tier T [--makefile M] --list
    check_tier_log.py --tier T [--makefile M] --before START_FILE
        print the legs, refuse a gate cache that holds anything at all
        (CI keeps no cache across runs, and on Windows gate_cache.py
        opens constants.JSON as constants.json), and write the start time
    check_tier_log.py --tier T [--makefile M] --log LOG
        --start-file START_FILE --rc-file RC_FILE
        the three checks
"""
import argparse
import ast
import os
import re
import sys
import time

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))


class Refused(Exception):
    pass


# ------------------------------------------------------------- the Makefile

def read(path):
    with open(path, encoding="utf-8", errors="replace") as f:
        return f.read()


def recipe(text, target):
    """[(line number, recipe line)] of TARGET's rule, continuations joined."""
    lines = text.split("\n")
    found = []
    i = 0
    while i < len(lines):
        line = lines[i]
        m = re.match(r"^([^\t#:=][^:=]*?)\s*:(?![:=])", line)
        if not m or target not in m.group(1).split():
            i += 1
            continue
        body = []
        j = i + 1
        while j < len(lines):
            l = lines[j]
            if l.startswith("\t"):
                start = j
                joined = l[1:]
                while joined.endswith("\\") and j + 1 < len(lines):
                    j += 1
                    nxt = lines[j][1:] if lines[j].startswith("\t") else lines[j]
                    joined = joined[:-1] + " " + nxt.lstrip()
                body.append((start + 1, joined))
            elif l.strip() == "" or l.startswith("#"):
                pass
            else:
                break
            j += 1
        if body:
            found.append(body)
        i = j
    if not found:
        raise Refused("the Makefile has no recipe for %s" % target)
    if len(found) > 1:
        raise Refused("the Makefile has %d recipes for %s; make would run only the last"
                      % (len(found), target))
    return found[0]


def tier_legs(text, tier):
    """[(name, mode, makefile line)] in recipe order."""
    legs = []
    seen = {}
    for n, line in recipe(text, tier):
        names = re.findall(r"(?:^|\s)--leg\s+(\S+)", line)
        if not names:
            continue
        if len(names) > 1:
            raise Refused("Makefile:%d names %d legs on one line" % (n, len(names)))
        name = names[0]
        if "$" in name:
            raise Refused("Makefile:%d: the leg name %r is not a literal" % (n, name))
        if name in seen:
            raise Refused("the leg %s is in the recipe of %s twice, at Makefile:%d and Makefile:%d: "
                          "gate_cache.py keeps one stamp a leg name, so one pass would stand for both"
                          % (name, tier, seen[name], n))
        seen[name] = n
        mode = re.search(r"(?:^|\s)--mode\s+(\S+)", line)
        legs.append((name, mode.group(1) if mode else "?", n))
    if not legs:
        raise Refused("the recipe of %s has no --leg line" % tier)
    return legs


def expand(text, value, depth=0):
    """$(VAR) in VALUE from the Makefile's simple VAR := / = / ?= lines."""
    def one(m):
        var = m.group(1)
        d = re.search(r"^%s\s*[:?]?=[ \t]*(.*?)\s*$" % re.escape(var), text, re.M)
        if not d or depth > 8:
            raise Refused("cannot expand $(%s) in %r" % (var, value))
        return expand(text, d.group(1), depth + 1)
    return re.sub(r"\$\(([A-Za-z_][A-Za-z0-9_]*)\)", one, value)


def gate_cache_setup(text):
    """(cache dir, gate_cache.py path) from the Makefile's GATE_CACHE."""
    m = re.search(r"^GATE_CACHE\s*[:?]?=((?:.*\\\n)*.*)$", text, re.M)
    if not m:
        raise Refused("the Makefile defines no GATE_CACHE")
    words = m.group(1).replace("\\\n", " ").split()
    script = next((w for w in words if w.endswith("gate_cache.py")), None)
    if script is None or "--cache-dir" not in words[:-1]:
        raise Refused("GATE_CACHE names no gate_cache.py or no --cache-dir: %s" % " ".join(words))
    cdir = words[words.index("--cache-dir") + 1]
    return expand(text, cdir), expand(text, script)


# ------------------------------------------------------- tools/gate_cache.py

def gate_cache_formats(path):
    """(skip-line regex, stamp time format), read from gate_cache.py itself."""
    tree = ast.parse(read(path))
    consts = [n.value for n in ast.walk(tree)
              if isinstance(n, ast.Constant) and isinstance(n.value, str)]
    skips = [s for s in consts if "SKIPPED" in s and s.startswith("%s")]
    if len(skips) != 1:
        raise Refused("%s: expected one %%-format with SKIPPED for its skip line, found %d"
                      % (path, len(skips)))
    rx = re.compile("^" + re.escape(skips[0]).replace("%s", "(.+?)") + "$")
    times = [n.args[0].value for n in ast.walk(tree)
             if isinstance(n, ast.Call) and getattr(n.func, "attr", None) == "strftime"
             and n.args and isinstance(n.args[0], ast.Constant)]
    if len(set(times)) != 1:
        raise Refused("%s: expected one strftime format for its stamps, found %r" % (path, times))
    return rx, skips[0], times[0]


# ------------------------------------------------------------------ the log

ECHO = re.compile(r"gate_cache\.py\s.*?(?:^|\s)--leg\s+(\S+)\s")
REPORT = re.compile(r"^gate cache: (\d+) leg\(s\) recorded")
ROW = re.compile(r"^  (\S+)\s+([0-9a-f]{12})\s+(\S+)\s+(\d{4}-\d\d-\d\d \d\d:\d\d:\d\d)\s*$")
MAKE_ERR = re.compile(r"^make(?:\[\d+\])?: \*\*\* \[([^\]]*?):(\d+): ([^\]]+)\] (.*)$")


def parse_log(lines, skip_rx):
    runs, skips, report, make_err = [], [], None, None
    for n, line in enumerate(lines):
        m = skip_rx.match(line)
        if m:
            skips.append((m.group(1), n))
            continue
        m = ECHO.search(line + " ")
        if m and " --report" not in line:
            runs.append((m.group(1), n))
            continue
        m = MAKE_ERR.match(line)
        if m:
            make_err = (m.group(1), int(m.group(2)), m.group(3), m.group(4), line)
    last_run = runs[-1][1] if runs else -1
    for n in range(last_run + 1, len(lines)):
        m = REPORT.match(lines[n])
        if m:
            rows = {}
            for l in lines[n + 1:]:
                r = ROW.match(l)
                if not r:
                    break
                rows[r.group(1)] = (r.group(2), r.group(3), r.group(4))
            report = (int(m.group(1)), rows, n)
            break
    return runs, skips, report, make_err


def last_words(lines, start, end):
    for l in reversed(lines[start + 1:end]):
        if l.strip():
            return l.strip()
    return ""


def hms(seconds):
    s = int(round(seconds))
    return "%d:%02d:%02d" % (s // 3600, s % 3600 // 60, s % 60)


def witness(path, what, fails):
    """The stripped text of a file the check rests on, or None with a FAIL
    appended: not given, missing, unreadable or empty all count as absent."""
    if not path:
        fails.append("%s was not given" % what)
        return None
    try:
        text = read(path).strip()
    except OSError as e:
        fails.append("%s %s cannot be read: %s" % (what, path, e.strerror or e))
        return None
    if not text:
        fails.append("%s %s is empty" % (what, path))
        return None
    return text


def annotate(msg):
    if os.environ.get("GITHUB_ACTIONS") == "true":
        print("::error title=check_tier_log::%s" % msg.replace("%", "%25").replace("\n", "%0A"))


def check(args, text, legs):
    cdir, script = gate_cache_setup(text)
    skip_rx, skip_fmt, tfmt = gate_cache_formats(os.path.join(args.root, script))
    with open(args.log, encoding="utf-8", errors="replace") as f:
        lines = f.read().splitlines()
    runs, skips, report, make_err = parse_log(lines, skip_rx)
    fails = []
    # The two witnesses. Each must be there and say something; a bad one
    # is a FAIL of its own, so the check never passes without both.
    start = witness(args.start_file, "the start file", fails)
    if start is not None:
        try:
            time.strptime(start, tfmt)
        except ValueError:
            fails.append("the start file %s holds %r, not a time in gate_cache.py's form %r"
                         % (args.start_file, start[:40], tfmt))
            start = None
    if start is None:
        fails.append("without a start time no stamp can be dated to this run")
    rc = None
    rc_text = witness(args.rc_file, "the rc file", fails)
    if rc_text is not None:
        if re.match(r"^-?\d+$", rc_text):
            rc = int(rc_text)
        else:
            fails.append("the rc file %s holds %r, not make's exit status" % (args.rc_file, rc_text[:40]))
    if rc is not None and rc != 0:
        fails.append("make exited %d%s, and a tier whose make failed never passes"
                     % (rc, "" if make_err else " with no `make: ***` line in the log"))

    names = [l[0] for l in legs]
    listed = set(names)
    ran = {}
    for name, n in runs:
        if name in ran:
            fails.append("%s: executed twice in one log (lines %d and %d)" % (name, ran[name] + 1, n + 1))
        ran.setdefault(name, n)
    for name, n in runs:
        if name not in listed:
            fails.append("%s: executed (log line %d) but is not a leg of the %s recipe"
                         % (name, n + 1, args.tier))
    skipped = {}
    for name, n in skips:
        skipped.setdefault(name, n)
        if name not in listed:
            fails.append("%s: a skip line (log line %d) for a leg the %s recipe does not list"
                         % (name, n + 1, args.tier))

    rows = report[1] if report else {}
    stopped_on = None
    if make_err:
        mf, mline, mtarget, what, _ = make_err
        hit = [l for l in legs if l[2] == mline]
        stopped_on = (hit[0][0] if hit else None, make_err)

    order = sorted((ran[n], n) for n in names if n in ran)
    last_ran = order[-1][1] if order else None
    run_lines = sorted(n for _, n in runs)

    print("check_tier_log: %s, %d legs in the recipe at Makefile:%d-%d; log %s"
          % (args.tier, len(legs), legs[0][2], legs[-1][2], args.log))
    print("  skip lines read as gate_cache.py prints them: %r" % skip_fmt)
    if start:
        print("  tier started %s (the stamps' clock)" % start)
    print("  %-26s %-4s %-4s %-30s %8s  %s" % ("leg", "ran", "skip", "verdict (its stamp)", "took", "its last line"))
    prev_end = start
    n_exec = n_skip = n_verdict = 0
    for name, mode, mline in legs:
        is_skip = name in skipped
        # make echoes a skipped leg's line too: executed means echoed and not skipped
        is_run = name in ran and not is_skip
        row = rows.get(name)
        took = ""
        verdict = "-"
        ok_verdict = False
        if row:
            key, rmode, when = row
            verdict = "%s %s %s" % (key, rmode, when[11:])
            ok_verdict = True
            if rmode != mode:
                fails.append("%s: its stamp is from a %s run; the recipe runs it --mode %s" % (name, rmode, mode))
                ok_verdict = False
            if start and when < start:
                fails.append("%s: its stamp (%s) is older than this run (%s)" % (name, when, start))
                ok_verdict = False
            if is_run and ok_verdict:
                if prev_end:
                    try:
                        took = hms(time.mktime(time.strptime(when, tfmt))
                                   - time.mktime(time.strptime(prev_end, tfmt)))
                    except ValueError:
                        took = "?"
                prev_end = when
        if name in ran:
            nxt = [x for x in run_lines if x > ran[name]]
            end = nxt[0] if nxt else (report[2] if report else len(lines))
            words = last_words(lines, ran[name], end)
        else:
            words = ""
        if is_run:
            n_exec += 1
        if is_skip:
            n_skip += 1
        if ok_verdict and is_run:
            n_verdict += 1
        print("  %-26s %-4s %-4s %-30s %8s  %s" % (name, "yes" if is_run else "NO", "YES" if is_skip else "-",
                                                  verdict, took, words[:100]))
        if is_skip:
            fails.append("%s: SKIPPED by the gate cache (log line %d): this run did not execute it"
                         % (name, skipped[name] + 1))
        elif not is_run:
            fails.append("%s: listed in the %s recipe (Makefile:%d) and not executed" % (name, args.tier, mline))
        elif not row:
            why = "no row for it in the tier's gate-cache report"
            if not report:
                why = "the log has no gate-cache report after its last leg, so the tier did not finish"
            if stopped_on and stopped_on[0] == name:
                why = "make stopped on it: %s" % stopped_on[1][4].strip()
            elif name == last_ran and not report:
                why += "; it is the last leg make started"
                if rc not in (None, 0):
                    why += ", and make exited %d" % rc
            fails.append("%s: executed, and no verdict: %s" % (name, why))
        elif not words:
            fails.append("%s: executed and printed nothing; every gate states its verdict" % name)

    if report:
        extra = sorted(set(rows) - listed)
        if extra:
            print("  note: the report also holds stamps for %s, not legs of %s" % (", ".join(extra), args.tier))
        if report[0] != len(rows):
            fails.append("the report says %d leg(s) recorded and lists %d rows" % (report[0], len(rows)))
    if make_err and not stopped_on[0]:
        fails.append("make stopped outside the legs: %s" % make_err[4].strip())

    count = "%s: %d legs listed, %d executed, %d skipped" % (args.tier, len(legs), n_exec, n_skip)
    print(count)
    if os.environ.get("GITHUB_STEP_SUMMARY"):
        with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as s:
            s.write("**%s**\n\n" % count)
            for f in fails:
                s.write("- FAIL %s\n" % f)
            if not fails:
                s.write("PASS: %d of %d with a verdict\n" % (n_verdict, len(legs)))
            s.write("\n")
    if fails:
        for f in fails:
            print("FAIL: " + f)
            annotate(f)
        return 1
    print("PASS: every leg the %s recipe lists ran, none was skipped, and each has its verdict "
          "(%d stamps written by this run in the tier's own gate-cache report)" % (args.tier, n_verdict))
    return 0


def before(args, text, legs):
    cdir, script = gate_cache_setup(text)
    _, _, tfmt = gate_cache_formats(os.path.join(args.root, script))
    path = os.path.join(args.root, cdir)
    # Anything at all, not only "*.json": a name's case means nothing to
    # NTFS, and gate_cache.py opens constants.JSON as the stamp for the leg
    # constants (VR2, measured 2026-12-01).
    msg = None
    if os.path.exists(path) and not os.path.isdir(path):
        msg = "the gate cache %s is a file, not a directory" % cdir
    elif os.path.isdir(path) and os.listdir(path):
        held = sorted(os.listdir(path))
        stamps = [f for f in held if f.lower().endswith(".json")]
        msg = ("the gate cache %s is not empty: it holds %s. CI keeps no cache across runs, so every leg "
               "must execute%s" % (cdir, ", ".join(held),
                                   "; gate_cache.py would read %s as stamps, whatever their case"
                                   % ", ".join(stamps) if stamps else ""))
    if msg:
        print("FAIL: " + msg)
        annotate(msg)
        return 1
    print("gate cache %s: empty, so every leg of %s executes" % (cdir, args.tier))
    with open(args.before, "w", encoding="utf-8") as f:
        f.write(time.strftime(tfmt) + "\n")
    return 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--tier", required=True, help="the Makefile target, e.g. check-quick")
    ap.add_argument("--makefile", default=None, help="default: the Makefile at the tree's root")
    ap.add_argument("--root", default=ROOT, help=argparse.SUPPRESS)
    g = ap.add_mutually_exclusive_group(required=True)
    g.add_argument("--list", action="store_true", help="print the legs and exit")
    g.add_argument("--before", metavar="START_FILE", help="refuse a warm gate cache; write the start time")
    g.add_argument("--log", help="the tier's log, as make printed it")
    ap.add_argument("--start-file", help="what --before wrote; --log fails without it")
    ap.add_argument("--rc-file", help="a file holding make's exit status; --log fails without it")
    args = ap.parse_args()
    mk = args.makefile or os.path.join(args.root, "Makefile")
    try:
        text = read(mk)
        legs = tier_legs(text, args.tier)
        if args.list or args.before:
            print("%s: %d legs in the recipe (%s:%d-%d): %s"
                  % (args.tier, len(legs), os.path.basename(mk), legs[0][2], legs[-1][2],
                     " ".join(l[0] for l in legs)))
        if args.list:
            return 0
        if args.before:
            return before(args, text, legs)
        return check(args, text, legs)
    except (Refused, OSError) as e:
        print("FAIL: %s" % e)
        annotate(str(e))
        return 2


if __name__ == "__main__":
    sys.exit(main())
