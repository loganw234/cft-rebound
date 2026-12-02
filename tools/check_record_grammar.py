#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""check_record_grammar: the record's grammar, docs/RECORD.md, held over
fresh records from all three producers and over every committed record
(round 6, R7, item 11).

The record stays v1. What this holds is that every record there is reads
as the grammar says, so that a reader written from docs/RECORD.md takes
all of them:

  - fresh records from build/ias15_cft (one system at binary64 and at
    binary128, an ensemble, a problem with an `active` line and one with a
    `zonal` line), from build/ias15_ref, and from build/wave_host (one
    system and an ensemble);
  - every committed record: `git ls-files '*.rec'`, or, outside a git
    checkout, every *.rec under results/. A file of zero bytes is not a
    record, and is named as such rather than read.

And its controls, from copies of a fresh record, each of which must go the
way it says or this leg fails:

  - the magic changed: refused, naming the magic;
  - the `# columns:` line taken out: refused, naming the columns;
  - a sample line one value short: refused, naming the count;
  - an unknown comment line, an unknown program word and an unknown
    trailer word: accepted, and tools/check_equivalence.py's reader
    returns the same samples and counters from it as from the original.

    python tools/check_record_grammar.py [--build build] [FILE ...]

With FILEs it checks those alone, and runs nothing.
"""
import argparse
import os
import re
import subprocess
import sys
import tempfile

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
sys.path.insert(0, here)
from check_equivalence import parse_record  # noqa: E402

EXE = ".exe" if os.name == "nt" else ""

# The grammar (docs/RECORD.md). Two magics, one word between them.
MAGIC_ONE = "# cft-rebound ias15 record v1"
MAGIC_ENS = "# cft-rebound ias15 ensemble record v1"
REQUIRED_PROGRAM = ("format", "problem", "N", "steps", "sample")
HEX = re.compile(r"^[-+]?(0[xX][0-9a-fA-F]+(\.[0-9a-fA-F]*)?[pP][-+]?[0-9]+|inf|nan|infinity)$", re.I)
COLUMNS = re.compile(r"^# columns: (system s )?(?P<lead>.+?) then per body (?P<body>.+?)"
                     r"(?: ; then exact-time pair (?P<pair>.+))?$")


def is_hex(w):
    return HEX.match(w) is not None


def words_kv(words):
    """key=value words; a `key=` word takes the next word as its value (the
    port's and wave's `# dt0= <hex>`), a `key=value` word its own
    (ias15_ref's `# dt0=<hex>`)."""
    out, i = {}, 0
    while i < len(words):
        k, eq, v = words[i].partition("=")
        if eq and v == "" and i + 1 < len(words) and "=" not in words[i + 1]:
            v = words[i + 1]
            i += 1
        if eq:
            out[k] = v
        i += 1
    return out


def check(text):
    """(errors, facts) for one record's text. An error is a sentence naming
    the rule it breaks; facts are what the record says it is."""
    errs, facts = [], {"unknown": []}
    lines = text.split("\n")
    if lines and lines[-1] == "":
        lines.pop()
    lines = [l[:-1] if l.endswith("\r") else l for l in lines]
    if not lines:
        return ["empty: not a record"], facts
    if lines[0] not in (MAGIC_ONE, MAGIC_ENS):
        errs.append("the magic: line 1 is %r, not %r or %r" % (lines[0][:60], MAGIC_ONE, MAGIC_ENS))
        return errs, facts
    ens = lines[0] == MAGIC_ENS
    facts["kind"] = "ensemble" if ens else "one system"
    prog = None
    columns = None
    want = None              # the words a sample line has, from the columns line
    n = e = None
    bodies = []              # (system, index) of each `# body` line
    systems_head = []
    samples = []             # (system, k, step)
    trailer = None
    systems_tail = []
    phase = "header"
    for no, line in enumerate(lines[1:], start=2):
        if line.startswith("#"):
            if phase == "samples":
                phase = "trailer"
            w = line[1:].split()
            head = w[0] if w else ""
            if head.startswith("program="):
                if phase != "header" or prog is not None:
                    errs.append("line %d: a second or late `# program=` line" % no)
                    continue
                prog = words_kv(w)
                for k in REQUIRED_PROGRAM:
                    if k not in prog:
                        errs.append("line %d: `# program=` has no %s=" % (no, k))
                try:
                    n = int(prog.get("N", ""))
                    if n < 1:
                        raise ValueError
                except ValueError:
                    errs.append("line %d: N=%r is not a body count" % (no, prog.get("N")))
                if ens:
                    try:
                        e = int(prog.get("E", ""))
                        if e < 2:
                            raise ValueError
                    except ValueError:
                        errs.append("line %d: an ensemble record's `# program=` has E=%r, not a count of 2 or more"
                                    % (no, prog.get("E")))
                elif "E" in prog:
                    errs.append("line %d: a one-system record's `# program=` has E=%s" % (no, prog["E"]))
                facts.update(producer=prog.get("program"), format=prog.get("format"), N=n, E=e if ens else 1)
            elif head == "columns:":
                if phase != "header" or columns is not None or prog is None:
                    errs.append("line %d: `# columns:` is not once, after `# program=` and before the samples" % no)
                    continue
                m = COLUMNS.match(line)
                if not m or bool(m.group(1)) != ens:
                    errs.append("line %d: `# columns:` is not of the form for a%s record: %r"
                                % (no, "n ensemble" if ens else " one-system", line[:100]))
                    continue
                columns = line
                lead = m.group("lead").split()
                if not lead or lead[0] != "sample":
                    errs.append("line %d: `# columns:` does not begin with sample" % no)
                    continue
                # `sample` names two words, the word and the sample's index;
                # `system s`, in an ensemble, names its two itself
                want = (2 if ens else 0, len(lead) + 1, len(m.group("body").split()),
                        len(m.group("pair").split()) if m.group("pair") else None)
            elif head == "body":
                if phase != "header":
                    errs.append("line %d: a `# body` line after the samples" % no)
                elif len(w) < 4 or not w[1].isdigit() or not is_hex(words_kv(w[3:]).get("m", "")):
                    errs.append("line %d: `# body` is not `# body <i> <name> m= <hex>`: %r" % (no, line[:100]))
                else:
                    bodies.append((len(systems_head) - 1, int(w[1])))
            elif head == "system":
                if phase == "header":
                    if not ens or len(w) < 3 or w[1] != str(len(systems_head)):
                        errs.append("line %d: a `# system` header line out of order or in a one-system record" % no)
                    systems_head.append(w[1])
                else:
                    if not ens or len(w) < 3 or w[1] != str(len(systems_tail)) or not w[2].startswith("steps_done="):
                        errs.append("line %d: a `# system` trailer line out of order or malformed" % no)
                    systems_tail.append(w[1])
            elif head.startswith("steps_done="):
                if phase != "trailer" or trailer is not None:
                    errs.append("line %d: `# steps_done=` is not once, after the samples" % no)
                    continue
                trailer = words_kv(w)
                if not trailer["steps_done"].isdigit():
                    errs.append("line %d: steps_done=%r is not a count" % (no, trailer["steps_done"]))
            elif head.startswith("dt0="):
                kv = words_kv(w)
                bad = [k for k in ("dt0", "epsilon", "G") if k not in kv or not is_hex(kv[k])]
                bad += [k for k in ("pc_tol",) if k in kv and not is_hex(kv[k])]
                if bad or phase != "header":
                    errs.append("line %d: `# dt0=` is not the header's constants (%s)" % (no, " ".join(bad) or "late"))
            elif head == "route":
                if not re.match(r"^# route \w+=(on|off) by=\S+ calls=\d+ fallbacks=\d+", line):
                    errs.append("line %d: `# route` is not `# route <name>=on|off by= calls= fallbacks=`" % no)
            elif head in ("identity", "device", "active", "zonal"):
                if phase != "header":
                    errs.append("line %d: `# %s` after the samples" % (no, head))
            else:
                facts["unknown"].append(line[:60])
            continue
        # a sample line
        if phase == "trailer":
            errs.append("line %d: a sample line after the trailer began" % no)
            phase = "samples"
        if phase == "header":
            if prog is None or columns is None:
                errs.append("line %d: the first sample line, and %s" % (
                    no, "no `# columns:` line before it" if columns is None else "no `# program=` line before it"))
                return errs, facts
            phase = "samples"
        w = line.split()
        sysno = None
        if ens:
            if len(w) < 2 or w[0] != "system" or not w[1].isdigit():
                errs.append("line %d: an ensemble sample line does not begin `system <s>`" % no)
                continue
            sysno = int(w[1])
            w = w[2:]
        if not w or w[0] != "sample" or len(w) < 3 or not w[1].isdigit() or not w[2].isdigit():
            errs.append("line %d: neither a comment nor a `sample <k> <step>` line: %r" % (no, line[:60]))
            continue
        vals = w[3:]
        lead, per, pair = want[1] - 3, want[2], want[3]
        if pair is not None:
            if "|" not in vals:
                errs.append("line %d: no `|` before the exact-time pair the columns name" % no)
                continue
            bar = vals.index("|")
            body, tail = vals[:bar], vals[bar + 1:]
            if len(tail) != pair:
                errs.append("line %d: %d words after `|`, and the columns name %d" % (no, len(tail), pair))
        else:
            body, tail = vals, []
        if len(body) != lead + per * n:
            errs.append("line %d: %d values before the exact-time pair; the columns name %d, %d and %d a body for "
                        "%d bodies" % (no, len(body), lead + per * n, lead, per, n))
        notx = [v for v in body + tail if not is_hex(v)]
        if notx:
            errs.append("line %d: %d values are not hex floats (%s)" % (no, len(notx), notx[0][:30]))
        samples.append((sysno, int(w[1]), int(w[2])))
    # what the whole must hold
    if prog is None:
        errs.append("no `# program=` line")
    if columns is None:
        errs.append("no `# columns:` line")
    if not samples and not errs:
        errs.append("no sample line")
    E = e if ens else 1
    if samples and E:
        want_order = [(s if ens else None, k) for k in range(len(samples) // E) for s in range(E)]
        got = [(s, k) for s, k, _ in samples]
        if got != want_order:
            first = next((i for i, (a, b) in enumerate(zip(got, want_order)) if a != b), len(want_order))
            errs.append("the samples are not in order: sample line %d is %s, and %s was due"
                        % (first + 1, got[first] if first < len(got) else "missing",
                           want_order[first] if first < len(want_order) else "nothing"))
        for s in range(E):
            steps = [st for ss, _, st in samples if (ss if ens else 0) == s]
            if any(b < a for a, b in zip(steps, steps[1:])):
                errs.append("system %d's step count goes down between samples" % s)
    if bodies and n:
        if [i for _, i in bodies] != list(range(n)) * (E or 1):
            errs.append("the `# body` lines are not 0..N-1%s" % (" in every system" if ens else ""))
    if ens and systems_head and len(systems_head) != E:
        errs.append("%d `# system` header lines for E=%s" % (len(systems_head), E))
    facts.update(samples=len(samples), last_step=samples[-1][2] if samples else None,
                 complete=trailer is not None, bodies=len(bodies), pair=want[3] is not None if want else None)
    return errs, facts


def describe(f):
    return "%s %s, %s, N=%s%s, %d samples to step %s%s%s%s" % (
        f.get("producer"), f.get("format"), f.get("kind"), f.get("N"),
        (" E=%s" % f["E"]) if f.get("E", 1) != 1 else "", f.get("samples", 0), f.get("last_step"),
        "" if f.get("complete") else ", NO TRAILER",
        "" if f.get("pair") else ", no exact-time pair",
        (", %d unknown lines ignored" % len(f["unknown"])) if f.get("unknown") else "")


def committed():
    try:
        p = subprocess.run(["git", "ls-files", "--", "*.rec"], cwd=root, stdout=subprocess.PIPE,
                           stderr=subprocess.DEVNULL, text=True)
        if p.returncode == 0:
            return "git ls-files '*.rec'", [l for l in p.stdout.splitlines() if l.strip()]
    except OSError:
        pass
    out = []
    for dp, _, fn in os.walk(os.path.join(root, "results")):
        out += [os.path.relpath(os.path.join(dp, f), root).replace(os.sep, "/") for f in fn if f.endswith(".rec")]
    return "every *.rec under results/ (no git checkout)", sorted(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--build", default=os.path.join(root, "build"))
    ap.add_argument("files", nargs="*")
    a = ap.parse_args()
    ok = True

    def verdict(good, text):
        nonlocal ok
        ok &= bool(good)
        print("  %s %s" % ("ok  " if good else "FAIL", text), flush=True)
        return good

    if a.files:
        for path in a.files:
            errs, facts = check(open(path, encoding="utf-8", errors="replace").read())
            verdict(not errs, "%s: %s%s" % (path, describe(facts), "".join("\n         " + x for x in errs[:6])))
        print("RESULT: %s" % ("PASS" if ok else "FAIL"))
        return 0 if ok else 1

    B = os.path.abspath(a.build)
    cft, ref, wave = (os.path.join(B, p + EXE) for p in ("ias15_cft", "ias15_ref", "wave_host"))
    probs = os.path.join(root, "data", "problems")
    kepler = os.path.join(probs, "kepler.txt")
    tmp = tempfile.mkdtemp(prefix="cft_grammar_")
    ens = os.path.join(tmp, "kepler_ens3.txt")
    active = os.path.join(tmp, "kepler_active1.txt")
    subprocess.run([sys.executable, os.path.join(here, "make_ensemble.py"), kepler, "--members", "3", "--out", ens,
                    "--offset", "planet", "x", "0x1p-20"], check=True, stdout=subprocess.DEVNULL)
    with open(kepler, encoding="utf-8") as f, open(active, "w", encoding="utf-8") as g:
        for line in f:
            g.write(line)
            if line.startswith("N "):
                g.write("active 1\n")
    short = ["--dt", "0.05", "--epsilon", "0", "--steps", "6", "--sample", "3"]
    fresh = [
        ("ias15_cft, one system, binary64", [cft, "--format", "fp64", "--problem", kepler, "--quiet"] + short),
        ("ias15_cft, one system, binary128, adaptive", [cft, "--format", "fp128", "--problem",
                                                        os.path.join(probs, "pythagorean.txt"), "--quiet", "--dt",
                                                        "0.01", "--epsilon", "1e-9", "--steps", "6", "--sample", "2"]),
        ("ias15_cft, an ensemble of 3, binary256", [cft, "--format", "fp256", "--problem", ens, "--quiet"] + short),
        ("ias15_cft, an `active` line", [cft, "--format", "fp64", "--problem", active, "--quiet"] + short),
        ("ias15_cft, a `zonal` line", [cft, "--format", "fp64", "--problem", os.path.join(probs, "zonal_saturn.txt"),
                                       "--quiet", "--dt", "100", "--epsilon", "0", "--steps", "4", "--sample", "2"]),
        ("ias15_ref", [ref, "--problem", kepler] + short),
        ("wave_host, one system", [wave, "--problem", kepler, "--quiet"] + short),
        ("wave_host, an ensemble of 3", [wave, "--problem", ens, "--quiet"] + short),
    ]
    print("check_record_grammar: fresh records from the three producers, against docs/RECORD.md")
    texts = {}
    for name, cmd in fresh:
        p = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        if p.returncode != 0:
            verdict(False, "%s: the run failed (rc %d): %s" % (name, p.returncode, p.stderr.strip()[-200:]))
            continue
        errs, facts = check(p.stdout)
        texts[name] = p.stdout
        verdict(not errs and facts["complete"], "%s: %s%s" % (name, describe(facts),
                                                             "".join("\n         " + x for x in errs[:6])))

    how, recs = committed()
    print("check_record_grammar: every committed record (%s: %d files)" % (how, len(recs)))
    empty, good, bad, unknown = [], 0, [], 0
    kinds = {}
    for rel in recs:
        path = os.path.join(root, rel)
        if os.path.getsize(path) == 0:
            empty.append(rel)
            continue
        errs, facts = check(open(path, encoding="utf-8", errors="replace").read())
        if errs or not facts["complete"]:
            bad.append((rel, errs or ["no trailer"]))
        else:
            good += 1
            unknown += len(facts["unknown"])
            key = "%s %s" % (facts["producer"], facts["kind"])
            kinds[key] = kinds.get(key, 0) + 1
    verdict(not bad and good > 0, "%d records read as the grammar says (%s), %d unknown lines among them%s"
            % (good, ", ".join("%d %s" % (v, k) for k, v in sorted(kinds.items())), unknown,
               "".join("\n         %s: %s" % (r, "; ".join(e[:3])) for r, e in bad[:10])))
    if empty:
        print("      %d files of zero bytes, which are not records: %s" % (len(empty), " ".join(empty)))

    print("check_record_grammar: the controls, each a copy of the fresh binary64 record")
    base = texts.get("ias15_cft, one system, binary64")
    if not verdict(base is not None, "the fresh binary64 record to copy"):
        print("RESULT: FAIL")
        return 1
    lines = base.split("\n")
    first_sample = next(i for i, l in enumerate(lines) if l.startswith("sample "))

    def plant(name, edit, refused_by):
        text = edit(list(lines))
        if text is None:
            return verdict(False, "control %s: its edit did not land" % name)
        errs, _ = check(text)
        if refused_by is None:
            return errs
        hit = [x for x in errs if refused_by in x]
        return verdict(bool(hit), "control %s: refused, %s" % (name, hit[0] if hit else "NOT refused: %s" % errs))

    plant("(a), the magic changed", lambda L: "\n".join(["# cft-rebound ias15 record v2"] + L[1:]), "the magic")
    plant("(b), the columns line taken out",
          lambda L: "\n".join(l for l in L if not l.startswith("# columns:")) if sum(
              l.startswith("# columns:") for l in L) == 1 else None, "columns")
    plant("(c), a sample line one value short",
          lambda L: "\n".join(L[:first_sample + 1] + [" ".join(L[first_sample + 1].split(" |")[0].split()[:-1]) +
                                                      " |" + L[first_sample + 1].split(" |")[1]] + L[first_sample + 2:]),
          "values before")

    def unknown_lines(L):
        out = []
        for l in L:
            if l.startswith("# program="):
                l += " a_word_no_reader_knows=1"
            if l.startswith("# steps_done="):
                l += " another_unknown_word=2"
            out.append(l)
            if l.startswith("# columns:"):
                out.insert(len(out) - 1, "# a comment line no reader knows, with = signs=and words")
        return "\n".join(out)
    text = unknown_lines(lines)
    errs = plant("(d)", lambda L: text, None)
    s0, t0 = parse_record(base)
    s1, t1 = parse_record(text)
    t1 = {k: v for k, v in t1.items() if k != "another_unknown_word"}
    verdict(not errs and s0 == s1 and t0 == t1 and text != base,
            "control (d), an unknown comment line, program word and trailer word: accepted%s, and "
            "check_equivalence's reader takes %d samples and %d counters from it, the same as from the original"
            % ("" if not errs else " NOT: %s" % errs, len(s1), len(t1)))

    print("RESULT: %s" % ("PASS" if ok else "FAIL"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
