# SPDX-License-Identifier: GPL-3.0-or-later
"""The binary64 equivalence gate, from Python.

The same problem, the same fixed step, twice: once through REBOUND's own
``ias15`` and once through the integrator this repository registers. At
binary64 the two must agree to the last bit - that is the gate the C
side runs (tools/check_equivalence.py) and this is the same claim seen
from a ``rebound.Simulation``.

    python python/example_equivalence.py --library build/libcft_ias15.so

(``.dylib`` on macOS, ``.dll`` on Windows - what ``make python-lib``
wrote. ``make check-python`` runs exactly this.)

The initial conditions are read from data/problems/kepler.txt as exact
hex floats, so this run and ``build/ias15_ref`` start from identical
bits.

``--expect-differ`` inverts the verdict, which is what makes this a
gate rather than a demonstration: run it at ``--format fp128`` and the
13 values must MOVE. See ``make check-python-control``.
"""

import argparse
import ctypes
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)

import cft_rebound  # noqa: E402


def read_problem(path):
    """A cft-rebound problem file: G, then one 'body' line per particle."""
    G = 1.0
    bodies = []
    with open(path) as f:
        for line in f:
            tok = line.split()
            if not tok or tok[0].startswith("#"):
                continue
            if tok[0] == "G":
                G = float.fromhex(tok[1])
            elif tok[0] == "body":
                # body NAME m x y z vx vy vz
                m, x, y, z, vx, vy, vz = (float.fromhex(t) for t in tok[2:9])
                bodies.append((m, x, y, z, vx, vy, vz))
    return G, bodies


def run(integrator, G, bodies, dt, steps, lib=None, format="fp64"):
    import rebound

    sim = rebound.Simulation()
    sim.G = G
    sim.integrator = integrator
    sim.dt = dt

    # Both runs must have the SAME step control or the comparison is
    # between two different integrations and says nothing about
    # arithmetic. REBOUND's own integrators expose it as an attribute
    # under the name a user knows; this one is configured through the
    # library, because REBOUND resolves sim.integrator.<field> against
    # the registered field descriptor list and every name in ours is
    # cft_-prefixed - so sim.integrator.epsilon does not resolve here.
    if lib is not None:
        cft_rebound.configure(lib, sim, format=format, epsilon=0.0)
        print("  configured through the library: %s, fixed step" % format)
    else:
        # REBOUND's own: sim.integrator is the configuration object for
        # whichever integrator is selected, and ias15's descriptor list
        # spells this field "epsilon". 0.0 is REBOUND's convention for
        # a fixed step.
        sim.integrator.epsilon = 0.0
    for m, x, y, z, vx, vy, vz in bodies:
        sim.add(m=m, x=x, y=y, z=z, vx=vx, vy=vy, vz=vz)
    sim.steps(steps)
    out = [sim.t]
    for p in sim.particles:
        out += [p.x, p.y, p.z, p.vx, p.vy, p.vz]
    return out


def checkpoint_case(lib, G, bodies, dt, formats, before=20, after=20, expect_differ=False):
    """Save, load, free and step, from Python (round 6, R7, item 6).

    At every format, at a fixed step and at an adaptive one: a run of
    ``before`` steps saved with REBOUND's own ``save_to_file()``; that file
    loaded with REBOUND's own ``rebound.Simulation(file)`` - Python's only
    load - and freed without a step; loaded again and run ``after`` steps;
    and held, bit for bit, to an uninterrupted run of ``before + after``.

    Until 1.0 none of this worked on Windows: the wheel's REBOUND allocates
    the loaded buffers with the UCRT and this library freed them with
    msvcrt's ``free()``, an access violation on every load, at every format
    (R7a, MEASURED). And above binary64 a save made no ``cft_archive_bind()``
    Python could call, so it wrote every wide blob short. Since 1.0 the
    library frees what REBOUND allocated with REBOUND's ``reb_free()``, and
    every save is whole.

    ``expect_differ`` inverts the verdict, for the control: run with
    ``CFT_REBOUND_NO_ADOPT=1`` the resumed run must DIFFER, at every format
    (the polynomial and the carries it discards move even a binary64 run,
    MEASURED), or the comparison could not see a resume that lost the
    state.
    Returns True when every comparison says what it should.
    """
    import gc
    import tempfile
    import rebound

    print("\nsave, load, free and step, from Python%s:"
          % (" (the control: the resumed run must DIFFER)" if expect_differ else ""))
    # the pid keeps two runs at once apart on disk; nothing prints the path,
    # nor passes it to another process (item 39)
    path = os.path.join(tempfile.gettempdir(), "cft_rebound_checkpoint_%d.bin" % os.getpid())
    ok = True

    def fresh(fmt, eps):
        sim = rebound.Simulation()
        sim.G = G
        sim.integrator = "ias15_cft"
        sim.dt = dt
        cft_rebound.configure(lib, sim, format=fmt, epsilon=eps)
        for m, x, y, z, vx, vy, vz in bodies:
            sim.add(m=m, x=x, y=y, z=z, vx=vx, vy=vy, vz=vz)
        return sim

    def values(sim):
        out = [sim.t, sim.dt]
        for p in sim.particles:
            out += [p.x, p.y, p.z, p.vx, p.vy, p.vz]
        return out

    for fmt in formats:
        for eps in (0.0, 1e-9):
            label = "%s, %s" % (fmt, "a fixed step" if eps == 0.0 else "epsilon 1e-9")
            sim = fresh(fmt, eps)
            sim.steps(before + after)
            want = values(sim)
            del sim                      # one engine a process: free it first
            gc.collect()
            sim = fresh(fmt, eps)
            sim.steps(before)
            t_saved = sim.t
            if os.path.exists(path):
                os.remove(path)
            sim.save_to_file(path)
            del sim
            gc.collect()
            sim = rebound.Simulation(path)
            del sim                      # loaded and freed without a step
            gc.collect()
            sim = rebound.Simulation(path)
            try:
                sim.steps(after)
                got = values(sim)
            except Exception as e:      # a refusal is a failure here
                print("  FAIL %s: the resumed run raised %s: %s" % (label, type(e).__name__, e))
                ok = False
                del sim
                gc.collect()
                continue
            del sim
            gc.collect()
            differ = sum(1 for u, v in zip(want, got) if u.hex() != v.hex())
            moved = want[0] - t_saved
            good = differ > 0 if expect_differ else differ == 0
            print("  %s %s: saved at t = %s, %d steps on to t = %s; the resumed run %s"
                  % ("ok  " if good else "FAIL", label, t_saved.hex(), after, want[0].hex(),
                     "is IDENTICAL, %d values" % len(want) if differ == 0
                     else "DIFFERS in %d of %d values" % (differ, len(want))))
            if moved <= 0:
                print("  FAIL %s: the run did not move after the save, so this proves nothing" % label)
                good = False
            ok = ok and good
            if eps == 0.0 and not expect_differ:
                ok = eight_byte_version_case(path, label, after, want, values) and ok
    if os.path.exists(path):
        os.remove(path)
    return ok


def rewrite_field(src, dst, name, data):
    """A copy of a one-snapshot archive with one field's data replaced:
    REBOUND's format is a 64-byte header, then {uint64 size_name, uint64
    size_data, name, data} fields to "end". Refuses unless the field is
    there once."""
    import struct
    b = open(src, "rb").read()
    out, i, found = bytearray(b[:64]), 64, 0
    while i + 16 <= len(b):
        size_name, size_data = struct.unpack_from("<QQ", b, i)
        field = b[i + 16:i + 16 + size_name].split(b"\0")[0].decode("ascii", "replace")
        whole = 16 + size_name + size_data
        if field == name:
            found += 1
            out += struct.pack("<QQ", size_name, len(data)) + b[i + 16:i + 16 + size_name] + data
        else:
            out += b[i:i + whole]
        i += whole
        if field == "end":
            out += b[i:]
            break
    if found != 1:
        raise RuntimeError("%s is in the archive %d times, not once" % (name, found))
    with open(dst, "wb") as f:
        f.write(bytes(out))


def eight_byte_version_case(path, label, after, want, values):
    """VR7's C (round 6, R7): the archive at path with its cft_archive_version
    written as 8 bytes, 01000000 01000000. REBOUND's own reader copies a
    scalar field's whole length into the state, so the 4 bytes after the
    version are written too; until the heap's record left the state they
    were the member that said which heap a loaded buffer came from, and
    this resume died, rc 127 at fp128 and an access violation at fp256
    (VR7, MEASURED). Then it resumed as the run; since item 33 (VR7's fifth
    look) the word after the version is held, so the first step refuses it.
    Now: loaded, freed, loaded again and stepped, with no crash, the first
    step refused by name as a RuntimeError, the clock still. A crash ends
    this process, which the line before it names."""
    import gc
    import rebound
    planted = path + ".v8"
    rewrite_field(path, planted, "integrator.ias15_cft.cft_archive_version",
                  b"\x01\x00\x00\x00\x01\x00\x00\x00")
    print("  .. %s: the same archive with an 8-byte cft_archive_version, 01000000 01000000, "
          "through REBOUND's own load" % label, flush=True)
    sim = rebound.Simulation(planted)
    del sim
    gc.collect()
    sim = rebound.Simulation(planted)
    t0 = sim.t
    said = None
    try:
        sim.steps(after)
    except RuntimeError as e:
        said = str(e)
    still = sim.t == t0
    del sim
    gc.collect()
    os.remove(planted)
    good = said is not None and "cft_archive_version is longer than its 4 bytes" in said and still
    print("  %s %s: loaded, freed, loaded and stepped with no crash; the first step %s"
          % ("ok  " if good else "FAIL", label,
             ("refused it by name, the clock still: " + said) if good
             else "said %r, the clock %s" % (said, "still" if still else "MOVED")))
    return good


def python_api_case(lib, library):
    """configure()'s epsilon=None and load()'s version warning (round 6, R7,
    item 5), each with what would show it broken. Nothing here steps, so
    no engine is opened and the runs below are unchanged by it.

    Returns True when every line holds.
    """
    import warnings
    import rebound

    print("\nthe Python API, before any run:")
    ok = True

    def say(good, text):
        nonlocal ok
        ok &= bool(good)
        print("  %s %s" % ("ok  " if good else "FAIL", text))

    sim = rebound.Simulation()
    sim.integrator = "ias15_cft"
    fresh = sim.integrator.cft_epsilon
    cft_rebound.configure(lib, sim, format="fp128")
    want = lib.cft_ias15_format_code(b"fp128")
    say(fresh == 1e-9 and sim.integrator.cft_epsilon == fresh and sim.integrator.cft_format == want,
        "configure(format='fp128') with no epsilon keeps a fresh state's %r, REBOUND's default, and sets "
        "cft_format %d" % (sim.integrator.cft_epsilon, sim.integrator.cft_format))
    sim.integrator.cft_epsilon = 0.0
    cft_rebound.configure(lib, sim, format="fp64")
    say(sim.integrator.cft_epsilon == 0.0,
        "and keeps an attribute's 0.0, a fixed step, through another call: %r" % sim.integrator.cft_epsilon)
    cft_rebound.configure(lib, sim, format="fp64", epsilon=1e-8)
    say(sim.integrator.cft_epsilon == 1e-8, "an epsilon it is given is set: %r" % sim.integrator.cft_epsilon)
    other = rebound.Simulation()                 # REBOUND's own ias15
    try:
        cft_rebound.configure(lib, other)
        say(False, "configure() with no epsilon was not refused on a simulation using REBOUND's ias15")
    except ValueError as e:
        say("not using this integrator" in str(e),
            "configure() with no epsilon on a simulation using REBOUND's ias15 is refused: %s" % e)
    del sim, other

    def loaded(version):
        """The warnings a load() gives with the module's __version__ set."""
        saved = cft_rebound.__version__
        cft_rebound.__version__ = version
        try:
            with warnings.catch_warnings(record=True) as w:
                warnings.simplefilter("always")
                cft_rebound.load(library)
        finally:
            cft_rebound.__version__ = saved
        return [str(x.message) for x in w if str(x.message).startswith("cft_rebound:")]
    f = lib.cft_rebound_version
    f.restype = ctypes.c_char_p
    have = f().decode("ascii")
    mine = loaded(cft_rebound.__version__)
    say(not mine and have == cft_rebound.__version__,
        "load() of this tree's library, cft-rebound %s, gives no warning%s"
        % (have, "" if not mine else ": " + mine[0]))
    other = loaded("0.0.0-not-this-tree")
    say(len(other) == 1 and "0.0.0-not-this-tree" in other[0] and have in other[0],
        "the control: with the module's __version__ set to another, load() warns once, naming both: %s"
        % (other[0] if other else "NO WARNING"))
    return ok


# The refusals the engine makes when it opens, each from Python in a
# process of its own, since a process opens the engine once (round 6, R7).
# Until 1.0 each reached Python cut at REBOUND's store: 286 characters and
# more for the missing artifact, 270 for the misspelt variable, 315 for
# the forced route (VR3, MEASURED at b4df656).
ARTIFACT_160 = "C:/" + "x" * 136 + "/no_such_image.xclbin"
OPEN_REFUSALS = (
    # What every libcft build prints of this one: the engine's prefix,
    # libcft's "cft_open: " and the path, whole. The reason after the path
    # is the build's own: "names a device, and this libcft build has no XRT
    # backend ..." without a device backend (cft-fp256's host/src/device.c
    # at the pin), "is not a GPU, and this libcft build's device backend is
    # the GPU backend (HIP=1) ..." with HIP=1 (host/src/backend_hip.cpp).
    # The case held the first until G1 ran it on a HIP=1 build, which failed
    # it on both GPUs and on the software backend (2026-12-02, MEASURED).
    ("a missing artifact, its path 160 characters long",
     {"CFT_REBOUND_ARTIFACT": ARTIFACT_160}, "ias15_cft: cft_open: " + ARTIFACT_160),
    ("a route variable spelt wrong", {"CFT_REBOUND_ROUTE_SCALR": "on"}, "is not one of the door's variables"),
    ("a route forced on that the device does not publish",
     {"CFT_REBOUND_HIDE_FEATURES": "scalar", "CFT_REBOUND_ROUTE_SCALAR": "on"}, "does not publish"),
)
OPEN_PROBE = r"""
import sys
sys.path.insert(0, sys.argv[1])
import rebound, cft_rebound
lib = cft_rebound.load(sys.argv[2])
sim = rebound.Simulation()
sim.integrator = "ias15_cft"
sim.add(m=1.0)
sim.add(m=1e-3, x=1.0, vy=1.0)
try:
    sim.steps(1)
    print("NOT REFUSED")
except RuntimeError as e:
    print("REFUSED %d %s" % (len(str(e)), e))
"""


def open_refusal_verdict(line, phrase, store):
    """One OPEN_PROBE line judged, as (good, what to print): good when it
    is a refusal that carries the phrase and is shorter than REBOUND's
    store keeps."""
    import re
    m = re.match(r"REFUSED (\d+) (.*)", line)
    good = m is not None and phrase in m.group(2) and int(m.group(1)) < store
    return good, ("refused whole, %s of %d characters: %s" % (m.group(1), store, m.group(2))
                  if m else line)


def open_refusals_case(library):
    """Each of OPEN_REFUSALS refused, by its phrase, whole: shorter than
    REBOUND's store keeps (REB_STRING_SIZE_MAX less 2, read from the
    pinned rebound.h), so nothing was cut on the way to Python."""
    import re
    import subprocess
    with open(os.path.join(ROOT, "third_party", "rebound", "src", "rebound.h"), encoding="utf-8") as f:
        store = int(re.search(r"#define\s+REB_STRING_SIZE_MAX\s+(\d+)", f.read()).group(1)) - 2
    print("\nthe engine's refusals at its open, from Python, each in a process of its own:")
    ok = True
    for what, env, phrase in OPEN_REFUSALS:
        e = dict(os.environ)
        for k in list(e):
            if k.upper().startswith(("CFT_REBOUND_ROUTE_", "CFT_REBOUND_HIDE", "CFT_REBOUND_ARTIFACT")):
                del e[k]
        e.update(env)
        p = subprocess.run([sys.executable, "-c", OPEN_PROBE, HERE, library], env=e,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        line = next((l for l in p.stdout.splitlines() if l.startswith(("REFUSED", "NOT REFUSED"))), "")
        good, said = open_refusal_verdict(line, phrase, store)
        ok &= good
        print("  %s %s: %s" % ("ok  " if good else "FAIL", what, said or p.stderr.strip()[-300:]))
    return ok


# The automatic archive's guard, from Python (round 6, R7, item 30): REBOUND's
# own sim.save_to_file(path, interval=...), a save every step, until the guard
# refuses - in a process started with the test hook already set, since the
# library reads it from its own C runtime's environment.
#
# Item 37: the archive's size counts REBOUND's two wall-clock entries,
# walltime and walltime_last_steps, which an append writes once their values
# have moved from the first snapshot's - walltime_last_steps once the steps'
# wall time passes 0.1 s - and the guard's decision reads that size. From
# both in every snapshot to neither after the first, this archive's 143
# snapshots differ by 11,011 bytes, more than the 7,000 or so a step adds
# (MEASURED, round 6), so a refusal's step, and the count of library calls
# check_gpu holds the device's run to, would be wall time's. So the probe
# holds both fields at 0 - the first snapshot's - in a heartbeat, which
# REBOUND runs after every step and before every save, and no append writes
# them: the archive's size is the run's (tests/gate_real.c, sequence
# 21, does the same). The refusal's size is held to the file's and printed
# without it.
#
# Item 39: nothing printed or passed may depend on the process. The archive's
# name had carried the pid, and the refusal quotes the path, so the device's
# run and its software replay differed on that line and in the probe's
# command line, and check_gpu planted into neither command (G2, MEASURED on
# the RX). The case makes a directory of its own, unique on disk, and names
# the file in it the same in every run, longer than the 32 characters the
# refusal keeps of a path, so that only the name is printed; the probe has
# the path from its environment, and its command line carries none.
#
# Item 40: the probe's line that the wall-clock fields are in the first
# snapshot alone is its statement. The case counts them itself, by its own
# walk of the archive's records once the probe has ended, and then removes
# the directory (VR7, MEASURED in gate_real: a child that said so over an
# archive carrying wall time passed).
ARCHIVE_GUARD_PROBE = r"""
import os, re, struct, sys
sys.path.insert(0, sys.argv[1])
import rebound, cft_rebound
lib = cft_rebound.load(sys.argv[2])
path = os.environ["CFT_PY_GUARD_PROBE_ARCHIVE"]
WALL = (b"walltime", b"walltime_last_steps")
BOTH = sum(16 + len(w) + 1 + 8 for w in WALL)
def walk():
    b = open(path, "rb").read()
    i, w = 64, 0
    while i + 16 <= len(b):
        sn, sd = struct.unpack_from("<QQ", b, i)
        name = b[i + 16:i + 16 + sn].split(b"\0")[0]
        if name in WALL:
            w += 16 + sn + sd
        i += 16 + sn + sd
        if name == b"end":
            i += 12
    return len(b), w
def hold(simp):
    s = simp.contents
    s.walltime = 0.0
    s.walltime_last_steps = 0.0
# REBOUND's field itself, the callback kept here: sim.heartbeat's setter
# stores it in an attribute Simulation's __slots__ lack (rebound 5.1.1, and
# the pinned tree's simulation.py:95 and :509), and raises AttributeError
HOLD = rebound.simulation.AFF(hold)
try:
    sim = rebound.Simulation()
    sim.integrator = "ias15_cft"
    cft_rebound.configure(lib, sim, format="fp64", epsilon=0.0)
    sim.dt = 0.05
    sim.add(m=1.0)
    sim.add(m=1e-3, x=1.0, vy=1.0)
    sim.add(m=1e-3, x=-2.0, vy=-0.7071067811865476)
    sim._heartbeat = HOLD
    sim.save_to_file(path, interval=0.01)
    steps, said = 0, None
    while steps < 5000:
        try:
            sim.steps(1)
        except RuntimeError as e:
            said = str(e)
            break
        steps += 1
    stopped = (sim.simulationarchive_auto_interval == 0.0 and sim.simulationarchive_auto_walltime == 0.0
               and sim.simulationarchive_auto_step == 0)
    sa = rebound.Simulationarchive(path)
    n, loaded = len(sa), 0
    for i in range(n):
        try:
            loaded += sa[i] is not None
        except Exception:
            pass
    last = sa[n - 1]
    same = last.t == sim.t and all((p.x, p.y, p.z, p.vx, p.vy, p.vz) == (q.x, q.y, q.z, q.vx, q.vy, q.vz)
                                   for p, q in zip(last.particles, sim.particles))
    size, w = walk()
    m = re.search(r" is (\d+) bytes, and the next saves add up to \d+, past \d+", said or "")
    names = False
    if m:
        names = int(m.group(1)) == size
        said = said[:m.start(1)] + "(its size at that check)" + said[m.end(1):]
    print("GUARD|%s|%d|%s|%d|%d|%s|%s|%s|%s|%s" % ("refused" if said else "NOT refused", steps,
          "within" if 0 < size <= 1048576 else "PAST", n, loaded, "stopped" if stopped else "still set",
          "is" if same else "is NOT", "is" if names else "is NOT",
          "alone" if w == BOTH else "NOT alone (%d bytes of them)" % w, said or ""))
finally:
    sa = sim = None
"""


GUARD_PROBE_ENV = "CFT_PY_GUARD_PROBE_ARCHIVE"
GUARD_PROBE_NAME = "cft_rebound_python_guard_probe.bin"
GUARD_WALL = (b"walltime", b"walltime_last_steps")
GUARD_WALL_BOTH = sum(16 + len(w) + 1 + 8 for w in GUARD_WALL)


def archive_wall_bytes(path):
    """The bytes of REBOUND's wall-clock entries in the archive at path, by
    a walk of its records (each {uint64 size of the name, uint64 size of the
    data, the name, the data}; a blob footer of 12 bytes after each "end");
    -1 when the file is missing or the walk does not end on its last byte."""
    import struct
    try:
        b = open(path, "rb").read()
    except OSError:
        return -1
    i, w = 64, 0
    while i + 16 <= len(b):
        sn, sd = struct.unpack_from("<QQ", b, i)
        name = b[i + 16:i + 16 + sn].split(b"\0")[0]
        if name in GUARD_WALL:
            w += 16 + sn + sd
        i += 16 + sn + sd
        if name == b"end":
            i += 12
    return w if i == len(b) else -1


def archive_guard_case(library):
    """The automatic archive's guard, from Python (round 6, R7, item 30).

    REBOUND's own ``sim.save_to_file(path, interval=...)`` saves through
    REBOUND's heartbeat, which this library's guard watches. With the test
    hook ``CFT_REBOUND_ARCHIVE_LIMIT=1`` (a limit of 1 MiB on every platform)
    set before the library loads, in a process of its own: the step whose
    saves could pass the limit raises a ``RuntimeError`` naming the archive
    and the limit; the archive is no larger than the limit and its
    schedules are stopped; every snapshot loads by REBOUND's own load, and
    the last is the state the run was refused in; and the hook said so on
    stderr, once. Item 37: REBOUND's wall-clock fields are held at 0 before
    every save, and must be in the first snapshot alone; the size the
    refusal names must be the archive's, and is not printed. Item 39: the
    probe's archive is in a directory of the case's own, and neither its
    command line nor anything printed names the process. Item 40: the case
    counts the wall-clock entries in that archive itself.
    """
    import shutil
    import subprocess
    import tempfile
    print("\nthe automatic archive's guard, from Python, in a process of its own with "
          "CFT_REBOUND_ARCHIVE_LIMIT=1 (a limit of 1 MiB):")
    e = dict(os.environ)
    e["CFT_REBOUND_ARCHIVE_LIMIT"] = "1"
    work = tempfile.mkdtemp(prefix="cft_rebound_guard_")
    e[GUARD_PROBE_ENV] = os.path.join(work, GUARD_PROBE_NAME)
    try:
        p = subprocess.run([sys.executable, "-c", ARCHIVE_GUARD_PROBE, HERE, library], env=e,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        wall = archive_wall_bytes(e[GUARD_PROBE_ENV])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    line = next((l for l in p.stdout.splitlines() if l.startswith("GUARD|")), "")
    f = line.split("|", 10)
    if len(f) != 11:
        print("  FAIL: the probe said %r; its stderr ends %r" % (line, p.stderr.strip()[-300:]))
        return False
    _, how, steps, within, n, loaded, sched, last, names, held, said = f
    steps, n, loaded = int(steps), int(n), int(loaded)
    hook = p.stderr.count("cft-rebound: CFT_REBOUND_ARCHIVE_LIMIT is set:")
    named = all(w in said for w in ("automatic archive", "past 1048576", "It is stopped"))
    counted = wall == GUARD_WALL_BOTH
    good = (how == "refused" and named and within == "within" and sched == "stopped" and n > 0
            and loaded == n and last == "is" and names == "is" and held == "alone" and counted and hook == 1)
    if not counted:
        held = "NOT alone by the archive's own count, %d bytes of them, not %d%s (the probe said: %s)" % (
            wall, GUARD_WALL_BOTH, " - its walk FAILED" if wall < 0 else "", held)
    print("  %s %s after %d steps%s; the size it names %s the archive's; REBOUND's wall-clock fields, held at 0, "
          "in its first snapshot %s; the archive %s the limit, its schedules %s; %d of %d snapshots load by "
          "REBOUND's own load, and the last %s the state refused; the hook said so %d time%s"
          % ("ok  " if good else "FAIL", how if named or how != "refused" else "refused, NOT by name", steps,
             "" if not said else ": " + said, names, held, within, sched, loaded, n, last, hook,
             "" if hook == 1 else "s"))
    return good


def refusal_case(lib, G, bodies):
    """The drop-in's refusal, from Python (round 6, R3).

    A refused setting stops the step, and REBOUND's own ``sim.steps()``
    raises a ``RuntimeError`` carrying what the integrator said. Three
    things are held, each against REBOUND rather than against a number
    written here:

    * ONE message: one ``RuntimeError``, and nothing left in REBOUND's
      store afterwards, which is where a second copy would wait;
    * ``steps_done`` moved by what REBOUND's driver moves it for a refusal
      by one of its own integrators, measured here with ``bs`` and an ODE
      set that has no derivatives function (integrator_bs.c:424-428).
      The driver counts every step its callback returns from
      (simulation.c:605), and the drop-in matches that rather than undo it;
    * the sentence WHOLE: REBOUND's store keeps ``reb_string_size_max - 2``
      characters (rebound.c:172), and until round 6 this sentence was
      longer. The same refusal with ``save_messages = 0``, where REBOUND
      prints it on stderr and cuts nothing, must say exactly what Python
      was handed.

    Returns True when all three hold.
    """
    import ctypes
    import tempfile
    import rebound

    print("\nthe drop-in's refusal, from Python: N_active greater than N")
    ok = True

    ref = rebound.Simulation()
    ref.integrator = "bs"
    ref.add(m=1.0)
    ref.create_ode(length=1)            # and no derivatives function
    s0 = ref.steps_done
    try:
        ref.steps(1)
        ref_raised = None
    except Exception as e:
        ref_raised = type(e).__name__
    ref_moved = ref.steps_done - s0
    print("  REBOUND's own bs, refusing an ODE set with no derivatives function: "
          "%s, steps_done moved by %d" % (ref_raised, ref_moved))
    if ref_raised is None:
        print("  FAIL: REBOUND's own bs did not refuse, so there is no REBOUND count")
        return False

    def poisoned():
        sim = rebound.Simulation()
        sim.G = G
        sim.dt = 0.05
        sim.integrator = "ias15_cft"
        cft_rebound.configure(lib, sim, format="fp64", epsilon=1e-9)
        for m, x, y, z, vx, vy, vz in bodies:
            sim.add(m=m, x=x, y=y, z=z, vx=vx, vy=vy, vz=vz)
        sim.N_active = sim.N + 3
        return sim

    # Printed: REBOUND's own stderr, captured at the descriptor, because
    # the line is written by the library and not by Python.
    sim = poisoned()
    sim.save_messages = 0
    sys.stdout.flush()
    sys.stderr.flush()
    with tempfile.TemporaryFile() as cap:
        saved = os.dup(2)
        os.dup2(cap.fileno(), 2)
        try:
            try:
                sim.steps(1)
            except Exception:
                pass
        finally:
            os.dup2(saved, 2)
            os.close(saved)
        cap.seek(0)
        printed = cap.read().decode("ascii", "replace")
    said = [l[len("Error! "):] for l in printed.splitlines() if l.startswith("Error! ")]

    # Stored: REBOUND's Python default, which is what a user meets.
    sim = poisoned()
    s0, t0 = sim.steps_done, sim.t
    raised = []
    try:
        sim.steps(1)
    except RuntimeError as e:
        raised.append(str(e))
    left = 0
    while left < 20:
        try:
            sim.process_messages()
            break
        except Exception:
            left += 1
    moved = sim.steps_done - s0
    cut = ctypes.c_uint.in_dll(rebound.clibrebound, "reb_string_size_max").value - 2

    print("  printed with save_messages = 0: %d sentence(s), the first %d characters"
          % (len(said), len(said[0]) if said else 0))
    print("  handed to Python: %d RuntimeError(s), the first %d characters of REBOUND's "
          "%d, and %d message(s) left after it"
          % (len(raised), len(raised[0]) if raised else 0, cut, left))
    if len(said) != 1:
        print("  FAIL: REBOUND printed %d sentences for one refusal" % len(said))
        ok = False
    if len(raised) != 1 or left:
        print("  FAIL: one refusal is %d RuntimeError(s) and %d more stored" % (len(raised), left))
        ok = False
    if moved != ref_moved:
        print("  FAIL: steps_done moved by %d, and REBOUND's own refused step moved it by %d"
              % (moved, ref_moved))
        ok = False
    if t0.hex() != sim.t.hex():
        print("  FAIL: the clock moved, %s -> %s" % (t0.hex(), sim.t.hex()))
        ok = False
    if said and raised and raised[0] != said[0]:
        print("  FAIL: Python was handed %d of the %d characters REBOUND prints: the sentence"
              % (len(raised[0]), len(said[0])))
        print("        arrives cut at REBOUND's store")
        ok = False
    if ok:
        print("  REFUSAL OK: one sentence, whole (%d of %d), the clock still, steps_done "
              "moved by %d as REBOUND's own" % (len(raised[0]), cut, moved))
    return ok


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--library",
                    default=(os.environ.get("CFT_REBOUND_LIB")
                             or cft_rebound.default_library()),
                    help="the shared library that registers the integrator. "
                         "Defaults to $CFT_REBOUND_LIB, then to whatever "
                         "`make python-lib` left in build/.")
    ap.add_argument("--integrator", default="ias15_cft")
    ap.add_argument("--format", default="fp64",
                    choices=("fp64", "fp128", "fp256"),
                    help="the wide format for the registered integrator. "
                         "Only fp64 can be identical to REBOUND; the wider "
                         "ones are expected to differ, and by how much is "
                         "the point of running them.")
    ap.add_argument("--problem",
                    default=os.path.join(ROOT, "data", "problems", "kepler.txt"))
    ap.add_argument("--dt", default="0.05")
    ap.add_argument("--steps", type=int, default=252)
    ap.add_argument("--expect-differ", action="store_true",
                    help="invert the verdict: succeed only if the two runs "
                         "DIFFER. This is the control for the gate. At "
                         "--format fp128 the arithmetic has to reach the "
                         "integrator, so 13 identical values would mean the "
                         "format was accepted and ignored - and that the "
                         "default run is binary64 against binary64, passing "
                         "against itself. It also runs the checkpoint case's "
                         "control: this script again, in a process of its own "
                         "with CFT_REBOUND_NO_ADOPT=1, where the resumed run "
                         "must differ at every format.")
    ap.add_argument("--checkpoint-only", choices=("fp64", "fp128", "fp256"),
                    help="run the checkpoint case alone, at this format, and "
                         "nothing else: the engine's format is the process's, "
                         "so the gate runs this once a format, each in a "
                         "process of its own")
    ap.add_argument("--expect-checkpoint-differ", action="store_true",
                    help="invert the checkpoint case: the control, run with "
                         "CFT_REBOUND_NO_ADOPT=1")
    args = ap.parse_args()

    if not args.library:
        ap.error("give --library (or set CFT_REBOUND_LIB): the library built "
                 "from this repository that registers %r" % args.integrator)

    import rebound
    print("rebound %s (%s)" % (rebound.__version__, rebound.__githash__))
    print("librebound %s" % cft_rebound.library_path())

    lib = cft_rebound.load(args.library)
    names = cft_rebound.registered()
    print("loaded %s; registered integrators: %s" % (args.library, " ".join(names)))
    if args.integrator not in names:
        print("\n%r is not registered. This example needs the library that "
              "registers it." % args.integrator)
        return 2
    if args.integrator != args.integrator.lower():
        print("\n%r has an upper-case letter. REBOUND's Python layer "
              "lowercases the name before it reaches C, so it can never be "
              "selected from Python." % args.integrator)
        return 2

    dt = float.fromhex(args.dt) if args.dt.startswith(("0x", "-0x")) else float(args.dt)
    G, bodies = read_problem(args.problem)
    print("problem %s: N = %d, G = %s, dt = %s, %d steps\n"
          % (os.path.basename(args.problem), len(bodies), G.hex(), dt.hex(), args.steps))

    if args.checkpoint_only:
        ok = checkpoint_case(lib, G, bodies, dt, (args.checkpoint_only,),
                             expect_differ=args.expect_checkpoint_differ)
        print("CHECKPOINT %s %s" % (args.checkpoint_only, "OK" if ok else "FAILED"))
        return 0 if ok else 1

    # First, and whatever --expect-differ says: its verdict is not
    # inverted, and it opens no engine, so the runs below are unchanged.
    refusal_ok = refusal_case(lib, G, bodies)
    # The same, for configure() and load() (round 6, R7, item 5).
    api_ok = python_api_case(lib, args.library)
    # And the engine's refusals at its open, whole (round 6, R7).
    api_ok = open_refusals_case(args.library) and api_ok
    # And the automatic archive's guard (round 6, R7, item 30).
    guard_ok = archive_guard_case(args.library)

    # Then the checkpoint, from Python (round 6, R7): this script again,
    # once a format, each in a process of its own (the engine's format is
    # the process's), so the comparison below is unchanged by it. In the
    # gate each must resume exactly; in the control, run with
    # CFT_REBOUND_NO_ADOPT=1, each must differ: the polynomial and the
    # carries it discards move even a binary64 resume.
    import subprocess
    env = dict(os.environ)
    if args.expect_differ:
        env["CFT_REBOUND_NO_ADOPT"] = "1"
    checkpoint_ok = True
    for fmt in ("fp64", "fp128", "fp256"):
        cmd = [sys.executable, os.path.abspath(__file__), "--library", args.library,
               "--problem", args.problem, "--dt", args.dt, "--checkpoint-only", fmt]
        if args.expect_differ:
            cmd.append("--expect-checkpoint-differ")
        print("\nthe checkpoint at %s, in a process of its own%s:"
              % (fmt, " with CFT_REBOUND_NO_ADOPT=1" if args.expect_differ else ""), flush=True)
        p = subprocess.run(cmd, env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        sys.stdout.write(p.stdout)
        sys.stdout.flush()
        sys.stderr.write(p.stderr)
        rc = p.returncode
        if args.expect_differ:
            # The hook acts aloud (round 6, R7, item 9): one line on stderr
            # for each load it discards, naming itself - one a resume the
            # case printed, two a format (a fixed step and an adaptive one).
            said = p.stderr.count("cft-rebound: CFT_REBOUND_NO_ADOPT is set:")
            loads = sum(1 for line in p.stdout.splitlines() if "saved at t = " in line)
            good = loads > 0 and said == loads
            print("  CFT_REBOUND_NO_ADOPT said so %d time%s on stderr, for %d resume%s%s" % (
                said, "" if said == 1 else "s", loads, "" if loads == 1 else "s",
                "" if good else ": FAIL, a hook says so once each time it acts"))
            rc = rc or (not good)
        checkpoint_ok = checkpoint_ok and rc == 0

    def finish(rc):
        if refusal_ok and checkpoint_ok and api_ok and guard_ok:
            return rc
        print("\nThe %s case above FAILED, so this run fails whatever the "
              "comparison says." % ("refusal" if not refusal_ok else "checkpoint" if not checkpoint_ok
                                     else "Python API" if not api_ok else "archive guard"))
        return 1

    print("\nREBOUND's own ias15:")
    a = run("ias15", G, bodies, dt, args.steps)
    print("  %s:" % args.integrator)
    b = run(args.integrator, G, bodies, dt, args.steps, lib=lib, format=args.format)

    labels = ["t"] + ["p%d.%s" % (i, c) for i in range(len(bodies))
                      for c in ("x", "y", "z", "vx", "vy", "vz")]
    worst = 0.0
    differing = 0
    print("\n%-8s %-24s %-24s" % ("field", "ias15", args.integrator))
    for name, u, v in zip(labels, a, b):
        same = (u == v)
        if not same:
            differing += 1
            worst = max(worst, abs(u - v))
        print("%-8s %-24s %-24s %s" % (name, u.hex(), v.hex(), "" if same else "<-- differs"))

    print()
    if differing == 0:
        print("IDENTICAL: %d values, bit for bit." % len(a))
        if args.expect_differ:
            print("\nBut --expect-differ was given, so this is a FAILURE: at "
                  "%s the arithmetic must reach the integrator and move the "
                  "answer. Identical values mean the format was accepted and "
                  "ignored, which would also mean the plain run compares "
                  "binary64 against binary64 and passes against itself."
                  % args.format)
            return 1
        return finish(0)
    print("DIFFERS: %d of %d values, largest absolute difference %.3e"
          % (differing, len(a), worst))
    if args.expect_differ:
        print("\nExpected, and this is the control passing: %s changed the "
              "answer, so the format reaches the arithmetic and the binary64 "
              "comparison is a real one." % args.format)
        return finish(0)
    print("At binary64 this should be zero. A non-zero result is the gate "
          "failing, not a tolerance to widen.")
    return 1


if __name__ == "__main__":
    sys.exit(main())
