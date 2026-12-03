#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
"""check_refusals: every message the drop-in can put in REBOUND's message
store fits it whole, at its widest arguments (round 6, R7).

REBOUND keeps REB_STRING_SIZE_MAX - 2 characters of a stored message, and
Python reads the store, so a longer sentence reaches a Python user cut.
Round 6's R3 held the support table's rows to that at run time
(check_dropin's case_sentences_fit). This holds every other message, by
reading the source, so that a sentence no gate can provoke - a card
without a format, a damaged archive's largest numbers, a path of any
length - is held too.

What it reads, and how each message reaches the store:

  src/reb_integrator_cft.c  refuse(r, FORMAT, ...) and
                            reb_simulation_warning(r, ...): directly;
  src/cft_archive.c         reb_simulation_warning(r, ...): directly;
  src/ias15_cft.c           snprintf(eng_err, ...): relayed by the shim's
                            refuse(r, "ias15_cft: %s", ias15_engine_error());
  src/cft_ias15_fields.c    snprintf(why, ...) in cft_ias15_check_loaded():
                            relayed by the shim's adoption, prefixed; in
                            cft_ias15_abi_sentence(): a warning, whole;
  src/reb_integrator_cft.c  snprintf(force_refused_why, ...): relayed by
                            refuse(r, "ias15_cft: %s", force_refused_why);
  src/cft_supported.c       the support table's rows, relayed by
                            supported(): check_dropin's case_sentences_fit
                            holds them, at their widest, at run time.

A format's widest is its text plus each conversion at its widest: an
integer at its type's most digits, `%.Ns` at N, and a plain `%s` only
when its argument is a literal, or one of the few this file bounds by a
rule it states, each derived from the source where it can be. Any other
`%s`, and any `%.*s`, fails the leg by name: give it a precision. The
store's size is read from REBOUND's own header.

    python tools/check_refusals.py [--rebound third_party/rebound/src]
    python tools/check_refusals.py --list-inputs    the files it reads, one a line

The files it reads are READS and REBOUND's rebound.h, and nothing else: every
read goes through source(), which refuses a file READS does not name, or
rebound_header(); and guard_reads() refuses, by line, any other read in this
script's text, module level included - open() or any alias of it, io.open,
builtins.open, os.open, codecs.open, a path's read_text() and read_bytes(), a
getattr() of one by name (round 6, R7; VR7's third and fourth looks). So the
Makefile's input list for the leg, which is this script's own --list-inputs,
cannot miss one (VR7's second look, small defect 4). It does not hold a read
through exec(), eval() or __import__().
"""
import argparse
import os
import re
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)

# Every file of the tree this reads; source() reads no other.
READS = ("include/cft_ias15.h", "src/ias15_cft.c", "src/reb_integrator_cft.c",
         "src/cft_ias15_fields.c", "src/cft_archive.c")


def source(path):
    """The text of one of READS, from the tree being checked."""
    if path not in READS:
        raise SystemExit("check_refusals: FAIL reads %s, which READS does not list, so the "
                         "Makefile's input list for this leg would miss it" % path)
    return open(os.path.join(root, path), encoding="utf-8").read()


def rebound_header(rebound):
    """The text of REBOUND's rebound.h, the one file this reads that is not
    one of READS; --list-inputs prints its path beside them."""
    return open(os.path.join(rebound, "rebound.h"), encoding="utf-8").read()


# The functions that may read a file: source() for READS, rebound_header()
# for rebound.h, and guard_reads() for this script's own text. Nothing else
# may, wherever it stands - at module level too.
READERS = ("source", "rebound_header", "guard_reads")
# Calls that read a file: a plain open(), and these attributes of anything -
# io.open, builtins.open, os.open, codecs.open, os.fdopen, and a path's
# open(), read_text() and read_bytes().
READING_ATTRS = ("open", "fdopen", "read_text", "read_bytes")


def guard_reads():
    """No read of a file but through READERS: a read anywhere else would read
    a file the Makefile's input list for this leg does not name (VR7's third
    and fourth looks). Held on this script's own text, which is itself one of
    the leg's inputs, by an ast walk of the whole module, module level
    included: a call of open, or of an attribute in READING_ATTRS, outside
    READERS; any name bound to open or to one of those attributes, by an
    assignment or an import; and a getattr() that asks for one by name. What
    it does not hold, said so: a read through exec(), eval() or
    __import__(), and a module of this tree's own that reads."""
    import ast
    with open(os.path.abspath(__file__), encoding="utf-8") as f:
        own = f.read()
    tree = ast.parse(own)
    bad = []

    def where(stack, node):
        return "line %d, %s" % (node.lineno, "in %s()" % stack[-1] if stack else "at module level")

    def reads(node):
        f = node.func
        if isinstance(f, ast.Name) and f.id == "open":
            return "a plain open()"
        if isinstance(f, ast.Attribute) and f.attr in READING_ATTRS:
            return "a call of .%s()" % f.attr
        if (isinstance(f, ast.Name) and f.id == "getattr" and len(node.args) >= 2
                and isinstance(node.args[1], ast.Constant) and node.args[1].value in ("open",) + READING_ATTRS):
            return "a getattr() of %r" % node.args[1].value
        return None

    def binds(node):
        if isinstance(node, (ast.Assign, ast.AnnAssign, ast.AugAssign)):
            v = node.value
            if isinstance(v, ast.Name) and v.id == "open":
                return "a name bound to open"
            if isinstance(v, ast.Attribute) and v.attr in READING_ATTRS:
                return "a name bound to .%s" % v.attr
        if isinstance(node, ast.ImportFrom):
            for a in node.names:
                if a.name in ("open",) + READING_ATTRS:
                    return "an import of %s from %s" % (a.name, node.module)
        return None

    def visit(node, stack):
        inside = isinstance(node, (ast.FunctionDef, ast.AsyncFunctionDef))
        if inside:
            stack = stack + [node.name]
        allowed = bool(stack) and stack[0] in READERS
        if not allowed:
            what = reads(node) if isinstance(node, ast.Call) else binds(node)
            if what:
                bad.append("%s %s" % (what, where(stack, node)))
        for child in ast.iter_child_nodes(node):
            visit(child, stack)

    visit(tree, [])
    if bad:
        raise SystemExit("check_refusals: FAIL %s reads a file READS does not name, so the Makefile's input "
                         "list for this leg would miss it" % "; ".join(bad))

INT_WIDTH = {"": 11, "h": 6, "hh": 4, "l": 20, "ll": 20, "z": 20, "j": 20}
HEX_WIDTH = {"": 8, "h": 4, "hh": 2, "l": 16, "ll": 16, "z": 16, "j": 16}
CONV = re.compile(r"%(?P<flags>[-+ #0]*)(?P<width>\d+|\*)?(?:\.(?P<prec>\d+|\*))?"
                  r"(?P<len>hh|h|ll|l|z|j|L)?(?P<conv>[diouxXeEfgGcsp%a])")
failures = 0


def fail(text):
    global failures
    failures += 1
    print("  FAIL " + text, flush=True)


def strip_comments(text):
    """Comments blanked, strings kept, so offsets and line numbers stay."""
    out, i = [], 0
    while i < len(text):
        if text.startswith("/*", i):
            j = text.index("*/", i + 2) + 2
            out.append(re.sub(r"[^\n]", " ", text[i:j]))
            i = j
        elif text.startswith("//", i):
            j = text.find("\n", i)
            j = len(text) if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif text[i] in "\"'":
            q, j = text[i], i + 1
            while text[j] != q:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        else:
            out.append(text[i])
            i += 1
    return "".join(out)


def split_args(text, start):
    """The top-level arguments of the call whose '(' is text[start]."""
    args, depth, cur, i = [], 0, "", start + 1
    while True:
        c = text[i]
        if c in "\"'":
            j = i + 1
            while text[j] != c:
                j += 2 if text[j] == "\\" else 1
            cur += text[i:j + 1]
            i = j + 1
            continue
        if c in "([{":
            depth += 1
        elif c in ")]}":
            if depth == 0:
                return args + [cur.strip()]
            depth -= 1
        elif c == "," and depth == 0:
            args.append(cur.strip())
            cur = ""
            i += 1
            continue
        cur += c
        i += 1


def literal(expr, macros):
    """A format argument of adjacent string literals and known macros, or None."""
    out, i = "", 0
    while i < len(expr):
        if expr[i].isspace():
            i += 1
        elif expr[i] == '"':
            j = i + 1
            while expr[j] != '"':
                j += 2 if expr[j] == "\\" else 1
            out += expr[i + 1:j].encode("utf-8").decode("unicode_escape")
            i = j + 1
        else:
            m = re.match(r"[A-Za-z_]\w*", expr[i:])
            if not m or m.group(0) not in macros:
                return None
            out += macros[m.group(0)]
            i += len(m.group(0))
    return out


def ternary_literals(expr, macros):
    """The two branches of `cond ? A : B` when each is string literals, or
    None. The ? and : are found outside strings and parentheses."""
    depth, q, cut = 0, None, []
    i = 0
    while i < len(expr):
        c = expr[i]
        if q:
            if c == "\\":
                i += 2
                continue
            if c == q:
                q = None
        elif c in "\"'":
            q = c
        elif c in "([":
            depth += 1
        elif c in ")]":
            depth -= 1
        elif c in "?:" and depth == 0:
            cut.append(i)
        i += 1
    if len(cut) != 2 or expr[cut[0]] != "?" or expr[cut[1]] != ":":
        return None
    a, b = literal(expr[cut[0] + 1:cut[1]], macros), literal(expr[cut[1] + 1:], macros)
    return None if a is None or b is None else (a, b)


FUNC = re.compile(r"^[A-Za-z_][\w \*]*?\b(\w+)\s*\([^;{}]*\)\s*\{", re.M)


def calls(path, pattern, fmt_at):
    """(where, function, format expression, the arguments after it) for each call."""
    text = strip_comments(source(path))
    starts = [(m.start(), m.group(1)) for m in FUNC.finditer(text)]
    out = []
    for m in re.finditer(pattern, text):
        args = split_args(text, text.index("(", m.start()))
        fn = None
        for pos, name in starts:
            if pos > m.start():
                break
            fn = name
        out.append(("%s:%d" % (path, text.count("\n", 0, m.start()) + 1), fn, args[fmt_at], args[fmt_at + 1:]))
    return out


def widest(fmt, args, where, bounds, macros):
    """The widest text fmt can make with args, or None, having failed, when
    an argument has no bound."""
    total, ai, last = 0, 0, 0
    for c in CONV.finditer(fmt):
        total += c.start() - last
        last = c.end()
        conv, prec, lenm = c.group("conv"), c.group("prec"), c.group("len") or ""
        if conv == "%":
            total += 1
            continue
        if c.group("width") == "*" or prec == "*":
            fail("%s: a conversion whose width or precision is an expression; give it a number" % where)
            return None
        arg = args[ai] if ai < len(args) else ""
        ai += 1
        if conv == "s":
            if prec is not None:
                total += int(prec)
                continue
            lit = literal(arg, macros)
            if lit is not None:
                total += len(lit)
                continue
            branches = ternary_literals(arg, macros)
            if branches is not None:          # cond ? "..." : "...", each side literals
                total += max(len(b) for b in branches)
                continue
            key = re.sub(r"\s+", "", arg)
            if key.startswith("cut_mark("):           # "..." or "": src/ias15_cft.c's cut_mark()
                total += len("...")
                continue
            if key not in bounds:
                fail("%s: %%s of `%s`, which nothing bounds; give it a precision, or a bound in this file "
                     "with its reason" % (where, arg.strip()))
                return None
            total += bounds[key][0]
        elif conv in "xX":
            total += max(HEX_WIDTH.get(lenm, 16), int(c.group("width") or 0))
        elif conv in "diou":
            total += max(INT_WIDTH.get(lenm, 20), int(c.group("width") or 0))
        elif conv == "c":
            total += 1
        elif conv == "p":
            total += 18
        else:
            fail("%s: a %%%s conversion, whose width this does not bound" % (where, conv))
            return None
    return total + len(fmt) - last


def main():
    global root
    ap = argparse.ArgumentParser()
    ap.add_argument("--rebound", default=os.path.join(root, "third_party", "rebound", "src"))
    ap.add_argument("--src", default=None, help="read the sources from this tree instead (for a control)")
    ap.add_argument("--list-inputs", action="store_true", help="print the files this reads, and stop")
    a = ap.parse_args()
    guard_reads()
    if a.list_inputs:
        for path in READS:
            print(path)
        print(os.path.join(a.rebound, "rebound.h").replace(os.sep, "/"))
        return 0
    if a.src:
        root = os.path.abspath(a.src)

    m = re.search(r"#define\s+REB_STRING_SIZE_MAX\s+(\d+)", rebound_header(a.rebound))
    if not m:
        raise SystemExit("check_refusals: no REB_STRING_SIZE_MAX in %s" % a.rebound)
    store = int(m.group(1)) - 2
    limit = store - 1                      # shorter than the cut, so never cut
    ias = source("include/cft_ias15.h")
    name = re.search(r'#define\s+CFT_IAS15_INTEGRATOR_NAME\s+"([^"]+)"', ias).group(1)
    macros = {"CFT_IAS15_INTEGRATOR_NAME": name}
    prefix = len(name + ": ")

    # The few plain %s arguments, each bounded by a rule, derived from the
    # source where it can be.
    eng = source("src/ias15_cft.c")
    rdef = re.search(r"route_def\[N_ROUTES\]\s*=\s*\{(.*?)\n\};", eng, re.S).group(1)
    rows = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)",\s*\w+,\s*"([^"]+)"', rdef)
    rnames, renvs, rbits = ([r[i] for r in rows] for i in range(3))
    by_words = re.findall(r'"(\w+)"', " ".join(re.findall(r"route_by\[r\]\s*=\s*([^;]+);", eng)))
    def joined(xs):
        return ", ".join(xs[:-1]) + " and " + xs[-1]
    fmts = ["fp64", "fp128", "fp256"]
    bounds = {
        "cft_format_name(F)": (max(map(len, fmts)), "libcft's format names"),
        "cft_format_name((cft_format)engine_fmt)": (max(map(len, fmts)), "libcft's format names"),
        "cft_format_name((cft_format)st->format)": (max(map(len, fmts)), "libcft's format names"),
        "fname(s->format)": (max(map(len, fmts + ["?"])), "libcft's format names, or ?"),
        "route_def[r].env": (max(map(len, renvs)), "route_def's variables"),
        "route_def[r].name": (max(map(len, rnames)), "route_def's names"),
        "route_def[r].bit_name": (max(map(len, rbits)), "route_def's capability bits"),
        "route_by[ROUTE_REDUCE_SEG]": (max(map(len, by_words)), "the words route_by is given"),
        "route_list(0)": (len(joined(rnames)), "route_def's names, joined"),
        "route_list(1)": (len(joined(renvs)), "route_def's variables, joined"),
        "field": (2, "force_write_found()'s names, x y z vx vy vz and m"),
        "now": (len("65535.65535"), "cft_ias15_abi_differs()'s \"%u.%u\" of 16-bit halves"),
    }
    bounds = {re.sub(r"\s+", "", k): v for k, v in bounds.items()}

    print("check_refusals: REBOUND keeps %d characters of a stored message (REB_STRING_SIZE_MAX less 2), "
          "so each is held to %d" % (store, limit))

    def family(label, found, plus):
        """Each producer's widest, plus the relay's prefix; the family's widest."""
        worst, at, n, before = 0, None, 0, failures
        for where, fn, fexpr, args in found:
            fmt = literal(fexpr, macros)
            if fmt is None:
                fail("%s: a format that is not a string literal: %s" % (where, fexpr[:60]))
                continue
            w = widest(fmt, args, where, bounds, macros)
            if w is None:
                continue
            n += 1
            if w + plus > limit:
                fail("%s (%s): %d characters at its widest%s" % (where, fn, w + plus,
                                                                 " with the prefix" if plus else ""))
            if w + plus > worst:
                worst, at = w + plus, "%s, %s" % (where, fn)
        good = n and worst <= limit and failures == before
        print("  %s %s: %d, the widest %d (%s)" % ("ok  " if good else "FAIL", label, n, worst, at))
        return worst

    shim = "src/reb_integrator_cft.c"
    fields = "src/cft_ias15_fields.c"
    relay = {
        "ias15_engine_error()": family("the engine's sentences, relayed with the prefix",
                                       calls("src/ias15_cft.c", r"snprintf\(\s*eng_err\s*,", 2), prefix),
        "force_refused_why": family("the force hook's sentences, relayed with the prefix",
                                    calls(shim, r"snprintf\(\s*force_refused_why\s*,", 2), prefix),
        "why@adopt_loaded_state": family("the load check's sentences, relayed with the prefix",
                                         [c for c in calls(fields, r"snprintf\(\s*why\s*,", 2)
                                          if c[1] == "cft_ias15_check_loaded"], prefix),
    }
    abi = family("the ABI sentence, a warning with its own prefix",
                 [c for c in calls(fields, r"snprintf\(\s*why\s*,", 2) if c[1] == "cft_ias15_abi_sentence"], 0)

    direct = (calls(shim, r"\brefuse\(\s*r\s*,", 1) + calls(shim, r"\breb_simulation_warning\(\s*r\s*,", 1)
              + calls("src/cft_archive.c", r"\breb_simulation_warning\(\s*r\s*,", 1))
    worst, at, n = 0, None, 0
    for where, fn, fexpr, args in direct:
        fmt = literal(fexpr, macros)
        if fmt is None and re.sub(r"\s+", "", fexpr) == "why":
            w = abi                                   # the ABI warning, made by the family above
        elif fmt == name + ": %s":
            arg = re.sub(r"\s+", "", args[0])
            if fn == "supported":
                print("      %s: the support table's sentence, which case_sentences_fit holds" % where)
                continue
            key = arg if arg in relay else "%s@%s" % (arg, fn)
            if key not in relay:
                fail("%s (%s): relays `%s`, whose producers this does not know" % (where, fn, args[0]))
                continue
            w = relay[key]
        elif fmt is not None:
            w = widest(fmt, args, where, bounds, macros)
            if w is None:
                continue
        else:
            fail("%s (%s): a message that is not a format this reads: %s" % (where, fn, fexpr[:60]))
            continue
        n += 1
        if w > limit:
            fail("%s (%s): %d characters at its widest" % (where, fn, w))
        if w > worst:
            worst, at = w, "%s, %s" % (where, fn)
    print("  %s the shim's own refusals and the warnings, relays included: %d, the widest %d (%s)"
          % ("ok  " if worst <= limit and n else "FAIL", n, worst, at))
    print("      the bounds it takes for a plain %%s: %s" % "; ".join(
        "%s %d (%s)" % (k, v[0], v[1]) for k, v in sorted(bounds.items())))
    print("RESULT: %s" % ("PASS" if failures == 0 else "FAIL (%d)" % failures))
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
