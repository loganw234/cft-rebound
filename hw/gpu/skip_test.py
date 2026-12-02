#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# The test of tools/check_gpu.py's --skip (make's GPU_SKIP; round 6, G1, at
# the lead's ruling of 2026-12-02): every leg --skip leaves out prints itself
# by name as NOT RUN where the legs are listed (and in --list), again in the
# closing summary beside the legs that ran, in the check_gpu line, and after
# RESULT's verdict. POSIX only, as check_gpu.py is. It runs the script under
# test against a FAKE build whose ias15_cft answers --probe as a device would,
# so that main() goes past the device and through the legs' section, the
# summary and RESULT with every chosen leg skipped: no GPU is opened and no
# leg runs. Then each MUTANT, a copy of the script with one NOT RUN print
# dropped, written beside it in tools/ and removed after, must FAIL the same
# test; a mutant whose edit does not land exactly once is REFUSED, never run
# as if it were one, and the test FAILs.
#
#   python3 hw/gpu/skip_test.py [TREE]   (TREE/tools/check_gpu.py is under
#                                         test; this tree by default)
import os, re, shutil, subprocess, sys, tempfile

tree = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else
                       os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
src = os.path.join(tree, "tools", "check_gpu.py")
SKIP = ["check_version", "check_records"]

FAKE = r'''#!/usr/bin/env python3
import os, sys
art = os.environ.get("CFT_REBOUND_ARTIFACT", "")
if "--probe" in sys.argv:
    dev = art.startswith("hip:")
    print("backend: %s" % ("hip" if dev else "software"))
    print("formats: fp32 fp64 fp128 fp256")
    print("seq_features: 0x7ff1f")
    print("max_scratch: 256")
    print("max_consts: 512")
    print("buffers_resident: %d" % (1 if dev else 0))
    for r, bit in (("indexed", "0x10"), ("pair_gather", "0x100"), ("reduce_seg", "0x1000"), ("scalar", "0x10000")):
        print("route %s: %s published" % (r, bit))
    if dev and os.environ.get("CFT_HIP_INFO"):
        sys.stderr.write("cft hip: hip:0 = FAKE (hw/gpu/skip_test.py: no device is opened)\n")
    sys.exit(0)
sys.stderr.write("skip_test.py's fake ias15_cft runs nothing\n")
sys.exit(3)
'''


def run(script, fake, *args):
    p = subprocess.run([sys.executable, "-B", script, "--build", fake, "--artifact", "hip:0"] + list(args),
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, stdin=subprocess.DEVNULL)
    return p.returncode, p.stdout


def test(script, fake):
    """[] when every NOT RUN line is where it must be; else what is missing."""
    bad = []
    rc, out = run(script, fake, "--list", "--skip", ",".join(SKIP))
    for leg in SKIP:
        if not re.search(r"^  %s \(check-quick\): NOT RUN \(--skip\)$" % leg, out, re.M):
            bad.append("--list does not name %s NOT RUN (--skip)" % leg)
    rc, out = run(script, fake, "--legs", ",".join(SKIP), "--skip", ",".join(SKIP))
    if rc != 0:
        bad.append("rc %d, not 0: %s" % (rc, out[-400:]))
    lines = out.splitlines()
    head = next((i for i, l in enumerate(lines) if l.startswith("4. the legs")), None)
    tail = next((i for i, l in enumerate(lines) if re.match(r"^check_gpu: \d+ ok, \d+ FAIL", l)), None)
    if head is None or tail is None or head > tail:
        return bad + ["no legs' section or no closing summary: %s" % out[-600:]]
    for leg in SKIP:
        if "  %s: NOT RUN (--skip)" % leg not in lines[head:tail]:
            bad.append("the legs' section does not name %s NOT RUN (--skip)" % leg)
        if not any(re.match(r"^  %s\s+NOT RUN \(--skip\)$" % leg, l) for l in lines[tail:]):
            bad.append("the closing summary does not name %s NOT RUN (--skip)" % leg)
    want = "%d leg(s) NOT RUN (--skip): %s" % (len(SKIP), ", ".join(SKIP))
    if want not in lines[tail]:
        bad.append("the check_gpu line does not say %r: %r" % (want, lines[tail]))
    res = [l for l in lines if l.startswith("RESULT: ")]
    if not res or not res[-1].startswith("RESULT: PASS, with " + want):
        bad.append("RESULT does not say %r: %r" % (want, res[-1:]))
    if not any(l.startswith("  note: NOT RUN (--legs names a subset): ") for l in lines[head:tail]):
        bad.append("the legs --legs leaves out are not noted by name")
    return bad


MUTANTS = [
    ("--list drops its NOT RUN line",
     '                    print("  %s (%s): NOT RUN (%s)" % (leg, tier, "--skip" if leg in skip else why_unasked))\n',
     '                    pass\n'),
    ("the legs' section drops its NOT RUN line",
     '            print("  %s: NOT RUN (--skip)" % leg)\n', '            pass\n'),
    ("the closing summary drops its NOT RUN line",
     '            print("  %-22s NOT RUN (--skip)" % leg)\n', '            pass\n'),
    ("the check_gpu line drops its count",
     '"; %d leg(s) NOT RUN (--skip): %s" % (len(skip), ", ".join(skip)) if skip else ""', '""'),
    ("RESULT drops what did not run",
     'print("RESULT: %s%s" % ("FAIL" if FAILS else "PASS", ", with " + "; ".join(left) if left else ""))',
     'print("RESULT: %s" % ("FAIL" if FAILS else "PASS"))'),
]

work = tempfile.mkdtemp(prefix="skip_test_")
copies = []
fails = []
try:
    fake = os.path.join(work, "build")
    os.makedirs(fake)
    with open(os.path.join(fake, "ias15_cft"), "w") as f:
        f.write(FAKE)
    os.chmod(os.path.join(fake, "ias15_cft"), 0o755)
    text = open(src).read()
    bad = test(src, fake)
    print("  %s the script under test: %s" % ("ok  " if not bad else "FAIL", "every NOT RUN line in place" if not bad
                                              else "; ".join(bad)))
    if bad:
        fails.append("clean")
    for name, old, new in MUTANTS:
        n = text.count(old)
        if n != 1:
            print("  FAIL mutant '%s': REFUSED, its edit lands %d times, not once" % (name, n))
            fails.append(name)
            continue
        path = os.path.join(tree, "tools", "_g1_mutant_%d_check_gpu.py" % len(copies))
        copies.append(path)
        with open(path, "w") as f:
            f.write(text.replace(old, new))
        got = test(path, fake)
        print("  %s mutant '%s': %s" % ("ok  " if got else "FAIL", name,
                                        "FAILS the test (%s)" % got[0] if got else "PASSES the test: NOT held"))
        if not got:
            fails.append(name)
finally:
    for p in copies:
        if os.path.exists(p):
            os.remove(p)
    shutil.rmtree(work, ignore_errors=True)
print("SKIP TEST: %s" % ("FAIL %s" % fails if fails else "PASS: the script under test holds every NOT RUN line, and "
                         "%d of %d mutants FAIL it" % (len(MUTANTS), len(MUTANTS))))
sys.exit(1 if fails else 0)
