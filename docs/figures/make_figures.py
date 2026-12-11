#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# The README's figures, drawn from the CSV files beside this script.
#
# Requires: Python 3.12 and matplotlib 3.11.2 (with what pip installs
# beside it: numpy 2.5.5, contourpy 1.4.0, cycler 0.12.1, fonttools
# 4.69.1, kiwisolver 1.5.1, packaging 26.4, pillow 13.0.0, pyparsing 3.3.3,
# python-dateutil 4.0.0). Install it in an environment of its own:
#
#   python -m venv figvenv && figvenv/bin/pip install matplotlib==3.11.2
#   figvenv/bin/python docs/figures/make_figures.py
#
# Nothing else in the tree needs matplotlib, and no build, gate or tool
# reads this directory: it is documentation.
#
#   make_figures.py               draw every figure, light and dark, as SVG
#   make_figures.py --check-data  derive every CSV again from its source in
#                                 the tree and compare, byte for byte; also
#                                 hold the medians to docs/VALIDATION.md's
#                                 entry 60 (the standard library only)
#   make_figures.py --write-data  write the CSVs from their sources
#
# The sources: results/*.csv (the sweep of 2026-09-09, VALIDATION entry 8)
# and archive/round6-ledger.zip, read in place (round 6's G4 and G3 logs,
# VALIDATION entry 60). Each CSV's header names its source and clocks.
#
# Run again with the same matplotlib, the script writes the same bytes:
# svg.hashsalt is fixed, the SVG carries no date, every glyph is a path
# from matplotlib's own DejaVu Sans, and the files are written with LF.
# Each figure is written twice, for GitHub's light and dark themes, each
# on an opaque background; the README picks one with <picture>.

import argparse
import csv
import io
import os
import re
import statistics
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
RESULTS = os.path.join(ROOT, "results")
ZIP = os.path.join(ROOT, "archive", "round6-ledger.zip")
VALIDATION = os.path.join(ROOT, "docs", "VALIDATION.md")

G4_WSL = "round6-ledger/evidence/g4/wsl-series-1210-083514/read.txt"
G4_RX = "round6-ledger/evidence/g4/rx-1210-224519/host/logs/read_rx.txt"
G3_LOG = "round6-ledger/G3.md"
VG3_REPORT = "round6-ledger/report-VG3.md"

FORMATS = ("fp64", "fp128", "fp256")
FORMAT_NAME = {"fp64": "binary64", "fp128": "binary128", "fp256": "binary256"}

# ---------------------------------------------------------------------------
# The data: each CSV is derived from its source, never typed in.
# ---------------------------------------------------------------------------

FORMAT_RUNS = (
    # panel, run (results/<run>.csv), format, time unit
    ("kepler", "kepler_adaptive_eps1e-9_fp64", "fp64", "orbits"),
    ("kepler", "kepler_adaptive_eps1e-9_fp128", "fp128", "orbits"),
    ("kepler", "kepler_adaptive_eps1e-9_fp256", "fp256", "orbits"),
    ("outer", "outer_fixed_dt20_fp64", "fp64", "years"),
    ("outer", "outer_fixed_dt20_fp128", "fp128", "years"),
    ("outer", "outer_fixed_dt20_fp256_300y", "fp256", "years"),
)

FORMATS_HEADER = """\
What each format buys: the relative energy error |dE/E| of each sample,
against time, at binary64, binary128 and binary256. MEASURED 2026-09-09
on the project's desktop, the software backend, by the sweep of
docs/VALIDATION.md entry 8 ("Phase 2: does a wider format buy anything?");
each run scored by tools/oracle.py from its record's exact bits.
Source: results/<run>.csv, the committed per-sample tables, copied here
value for value (make_figures.py --check-data compares them).
- panel kepler: Kepler, e = 1/2, REBOUND's default tolerance (adaptive
  step, epsilon 1e-9), 10,000 steps, 195 orbits; time in orbits.
- panel outer: the outer solar system at a fixed step of 20 days; binary64
  and binary128 over 1,200 years, binary256 over 300; time in years.
Sample 0 (t = 0, error 0) is left out: a log axis cannot draw a zero."""
FORMATS_FIELDS = ("panel", "run", "format", "sample", "step", "time", "time_unit", "rel_energy_err")


def derive_formats():
    rows = []
    for panel, run, fmt, unit in FORMAT_RUNS:
        with open(os.path.join(RESULTS, run + ".csv"), newline="") as f:
            for r in csv.DictReader(f):
                if r["sample"] == "0":
                    continue
                rows.append({"panel": panel, "run": run, "format": fmt, "sample": r["sample"], "step": r["step"],
                             "time": r["orbits"], "time_unit": unit, "rel_energy_err": r["rel_energy_err"]})
    return rows


GPU_ROWS = (("kepler", "loop"), ("kepler", "program"), ("ring", "loop"), ("ring", "program"))
ENTRY60_ROW = {("kepler", "loop"): "Kepler, loop", ("kepler", "program"): "Kepler, program",
               ("ring", "loop"): "ring wave, loop", ("ring", "program"): "ring wave, program"}

GPU_HEADER = """\
hip:0 on the RTX 5060 Ti against the software backend, at the release
candidate 29df56b. MEASURED by round 6's G4 on 2026-12-10, 08:35 to 09:10,
in WSL cft-gpu on the project's desktop, shared; docs/VALIDATION.md entry
60, "hip:N against the software backend".
Source: archive/round6-ledger.zip, %s,
"THE ROWS, ONE PROCESS A CALL": each run's "hip:0 desk" and "software
desk", in seconds: the desktop's clock around the wsl.exe call, less the
median empty wsl.exe call (0.221 s), opening the GPU included; the
software backend on the same desktop's CPU, inside WSL. Every record was
identical to its software twin's.
The figure draws median(hip:0) / median(software) a row: g4_hip_over_software
is G4's own figure for it ("hip/sw: ... desk"), and entry60_over_software
the figure entry 60 prints. The RX 7600 has no row here: its software rows
were thermally limited (entry 60), so it has no ratio.
problem kepler is two-body Kepler; ring is one 64-body ring wave (7 massive
bodies, 57 test particles); engine is --engine loop or program.""" % G4_WSL
GPU_FIELDS = ("problem", "engine", "format", "calls",
              "hip0_s_run1", "hip0_s_run2", "hip0_s_run3",
              "software_s_run1", "software_s_run2", "software_s_run3",
              "g4_hip_over_software", "entry60_over_software")


def zread(name):
    """A member of the ledger's archive, read in place; CRLF read as LF (G4's read.txt is CRLF)."""
    with zipfile.ZipFile(ZIP) as z:
        return z.read(name).decode("utf-8").replace("\r\n", "\n")


def entry60():
    text = open(VALIDATION, encoding="utf-8").read()
    i = text.index("\n## 60. ")
    return text[i:]


def derive_gpu():
    text = zread(G4_WSL)
    e60 = entry60()
    rows = []
    for prob, eng in GPU_ROWS:
        for fmt in FORMATS:
            m = re.search(r"\n  %s %s %s\n((?:    .*\n){4})" % (prob, fmt, eng), text)
            if not m:
                raise SystemExit("make_figures: no row %s %s %s in %s" % (prob, fmt, eng, G4_WSL))
            block = m.group(1)
            runs = re.findall(r"round (\d): hip:0 desk ([\d.]+) s, .*?; software desk ([\d.]+) s, .*?; calls (\d+);", block)
            med = re.search(r"median of 3: .*hip/sw: wall [\d.]+, desk ([\d.]+)", block)
            if [r[0] for r in runs] != ["1", "2", "3"] or not med:
                raise SystemExit("make_figures: row %s %s %s in %s is not three runs and a median" % (prob, fmt, eng, G4_WSL))
            calls = {r[3] for r in runs}
            if len(calls) != 1:
                raise SystemExit("make_figures: row %s %s %s: calls differ across runs" % (prob, fmt, eng))
            t = re.search(r"\n\| %s \| [^|]+\| ([\d.]+) / ([\d.]+) / ([\d.]+) \|" % re.escape(ENTRY60_ROW[(prob, eng)]), e60)
            if not t:
                raise SystemExit("make_figures: entry 60 has no row %r" % ENTRY60_ROW[(prob, eng)])
            row = {"problem": prob, "engine": eng, "format": fmt, "calls": calls.pop(),
                   "g4_hip_over_software": med.group(1), "entry60_over_software": t.group(1 + FORMATS.index(fmt))}
            for k, r in enumerate(runs, 1):
                row["hip0_s_run%d" % k] = r[1]
                row["software_s_run%d" % k] = r[2]
            rows.append(row)
    return rows


WAVE_HEADER = """\
The wave kernel's ladder: two rungs of round 6's Saturn ring (seed 1,
64-body waves of 7 massive bodies and 57 test particles), 362 steps from a
first step of 600 s, epsilon 1e-9. A system-step is one wave's step, so a
rung is waves x 362 of them.
- rx7600 and rtx5060ti: MEASURED by round 6's G4 at the release candidate
  29df56b on 2026-12-10, three runs a rung, the rate run (--sample 362
  --quiet); docs/VALIDATION.md entry 60, "The wave kernel's ladder".
  Sources: archive/round6-ledger.zip, %s
  (rtx5060ti: "THE WAVE ROWS") and
  %s (rx7600: its rate_ lines).
  whole_s is the process by the host's clock, opening the GPU and writing
  the record included: `date` around it on nvidia-box for the RX 7600, and
  for the RTX 5060 Ti the desktop's clock around the wsl.exe call, less an
  empty one. timer_s is the program's own kernel_seconds, around its
  stepping launches: nvidia-box's CLOCK_MONOTONIC, and for the RTX 5060 Ti
  WSL's CLOCK_MONOTONIC, which runs 0.94201 of the desktop's clock
  (timer_rate; G4, over 2,084 s). The RX 7600's host CPU was at 89 to 90 C.
- host_twin: `wave --device host`, the same source on one core of the
  project's desktop, shared, on 2026-12-04, one run a rung, in the ladder's
  replay (hw/gpu/ladder.py replay --twin: --sample 181 with attempts
  records). MEASURED by round 6's G3: whole_s from %s
  (181 s and 676 s, "on the loaded desktop"), timer_s its own wall_seconds
  from %s, finding 6 (179 s and 667 s).
The figure draws waves x steps / (median(timer_s) / timer_rate).""" % (G4_WSL, G4_RX, G3_LOG, VG3_REPORT)
WAVE_FIELDS = ("engine", "waves", "particles", "steps", "run", "whole_s", "timer_s", "timer_rate", "date", "commit")
RUNGS = (("527", "30039"), ("1755", "100035"))


def derive_wave():
    wsl, rx = zread(G4_WSL), zread(G4_RX)
    rate = re.search(r"\(CLOCK_MONOTONIC's rate\) advanced [\d.]+ s: ([\d.]+) of the desktop's clock", wsl).group(1)
    rows = []
    for waves, particles in RUNGS:
        for k in (1, 2, 3):
            m = re.search(r"rate_%s_r%d: rc 0; date ([\d.]+) s, kernel ([\d.]+) s," % (waves, k), rx)
            rows.append({"engine": "rx7600", "waves": waves, "particles": particles, "steps": "362", "run": str(k),
                         "whole_s": m.group(1), "timer_s": m.group(2), "timer_rate": "1",
                         "date": "2026-12-10", "commit": "29df56b"})
        for k in (1, 2, 3):
            m = re.search(r"rate_%s_r%d: rc 0; desk ([\d.]+) s, kernel ([\d.]+) s \(vm\)," % (waves, k), wsl)
            rows.append({"engine": "rtx5060ti", "waves": waves, "particles": particles, "steps": "362", "run": str(k),
                         "whole_s": m.group(1), "timer_s": m.group(2), "timer_rate": rate,
                         "date": "2026-12-10", "commit": "29df56b"})
    g3 = zread(G3_LOG)
    m = re.search(r"The twin took (\d+) s for the 1,755 rung\s+and (\d+) s for the 527", g3)
    whole = {"1755": m.group(1), "527": m.group(2)}
    m = re.search(r"its CPU rows \((\d+) s, (\d+) s\) are wall_seconds, where the report gives (\d+) s and (\d+) s", zread(VG3_REPORT))
    if (m.group(3), m.group(4)) != (whole["527"], whole["1755"]):
        raise SystemExit("make_figures: G3's log and VG3's report disagree on the twin's times")
    timer = {"527": m.group(1), "1755": m.group(2)}
    for waves, particles in RUNGS:
        rows.append({"engine": "host_twin", "waves": waves, "particles": particles, "steps": "362", "run": "1",
                     "whole_s": whole[waves], "timer_s": timer[waves], "timer_rate": "1",
                     "date": "2026-12-04", "commit": "-"})
    return rows


DATASETS = (
    ("formats.csv", FORMATS_HEADER, FORMATS_FIELDS, derive_formats),
    ("gpu_hip_vs_software.csv", GPU_HEADER, GPU_FIELDS, derive_gpu),
    ("wave_ladder.csv", WAVE_HEADER, WAVE_FIELDS, derive_wave),
)


def csv_text(header, fields, rows):
    out = io.StringIO(newline="")
    for line in header.split("\n"):
        out.write(("# " + line).rstrip() + "\n")
    w = csv.DictWriter(out, fieldnames=fields, lineterminator="\n")
    w.writeheader()
    w.writerows(rows)
    return out.getvalue()


def read_data(name):
    with open(os.path.join(HERE, name), encoding="utf-8", newline="") as f:
        return list(csv.DictReader(l for l in f if not l.startswith("#")))


def write_text(path, text):
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)


def check_data():
    bad = 0
    for name, header, fields, derive in DATASETS:
        want = csv_text(header, fields, derive())
        have = open(os.path.join(HERE, name), encoding="utf-8", newline="").read()
        if have == want:
            print("ok    %s: %d rows, each the same as its source" % (name, want.count("\n") - header.count("\n") - 2))
        else:
            bad += 1
            print("FAIL  %s differs from what its source gives (make_figures.py --write-data writes it)" % name)
    # The ratios the figure draws, held to what G4 and entry 60 print. The
    # log gives each time to the millisecond, so a ratio of them may sit a
    # little off G4's, which used the unrounded times: that rounding is
    # allowed for, and nothing more.
    nbad = 0
    for r in read_data("gpu_hip_vs_software.csv"):
        ratio = gpu_ratio(r)
        hip = statistics.median(float(r["hip0_s_run%d" % k]) for k in (1, 2, 3))
        sw = statistics.median(float(r["software_s_run%d" % k]) for k in (1, 2, 3))
        slack = ratio * (0.0005 / hip + 0.0005 / sw)
        for key in ("g4_hip_over_software", "entry60_over_software"):
            printed = r[key]
            places = len(printed.split(".")[1]) if "." in printed else 0
            if abs(ratio - float(printed)) > 0.5 * 10 ** -places + slack:
                nbad += 1
                print("FAIL  %s %s %s: median ratio %.4f, %s prints %s" % (r["problem"], r["engine"], r["format"], ratio, key, printed))
    if not nbad:
        print("ok    gpu_hip_vs_software.csv: each median ratio is G4's figure and entry 60's, to the digits printed")
    bad += nbad
    # The rates the figure draws, held to entry 60's ladder table.
    nbad = 0
    e60 = entry60()
    rates = wave_rates()
    for engine in ("rx7600", "rtx5060ti"):
        for waves, _ in RUNGS:
            row = re.search(r"\n\| %s \([\d,]+\) \| ([^\n]+)\n" % format(int(waves), ","), e60).group(1).split("|")
            printed = (row[1] if engine == "rx7600" else row[3]).strip()
            if round(rates[(engine, waves)], -3) != float(printed.replace(",", "")):
                nbad += 1
                print("FAIL  %s %s waves: %.0f system-steps a second, entry 60 prints %s" % (engine, waves, rates[(engine, waves)], printed))
    if not nbad:
        print("ok    wave_ladder.csv: each GPU's rate, to the nearest thousand, is entry 60's")
    bad += nbad
    print("RESULT: %s" % ("PASS" if not bad else "FAIL, %d" % bad))
    return 1 if bad else 0


def gpu_ratio(r):
    hip = statistics.median(float(r["hip0_s_run%d" % k]) for k in (1, 2, 3))
    sw = statistics.median(float(r["software_s_run%d" % k]) for k in (1, 2, 3))
    return hip / sw


def wave_rates():
    by = {}
    for r in read_data("wave_ladder.csv"):
        by.setdefault((r["engine"], r["waves"]), []).append(r)
    rates = {}
    for key, rr in by.items():
        t = statistics.median(float(r["timer_s"]) for r in rr) / float(rr[0]["timer_rate"])
        rates[key] = int(rr[0]["waves"]) * int(rr[0]["steps"]) / t
    return rates


# ---------------------------------------------------------------------------
# The drawing. Colours from the dataviz reference palette: the three formats
# are an ordered set (64, 128, 256 bits), so one blue ramp, darker for wider
# on the light theme and lighter for wider on the dark one, each validated
# as an ordinal ramp against its surface.
# ---------------------------------------------------------------------------

THEMES = {
    "light": {"surface": "#ffffff", "ink": "#191919", "ink2": "#666666", "grid": "#e7e7e7", "axis": "#c2c2c2",
              "fp64": "#6aabf1", "fp128": "#2370cd", "fp256": "#0e3d7e", "bar": "#257de0"},
    "dark": {"surface": "#191919", "ink": "#efefef", "ink2": "#9c9c9c", "grid": "#303030", "axis": "#474747",
             "fp64": "#1b64be", "fp128": "#519ced", "fp256": "#b6d5f8", "bar": "#338ced"},
}
WIDTH = 9.0       # inches; 648 pt, about 860 px
PX = 96.0 / 72.0  # a CSS pixel in points is 0.75: px = pt * PX
LINE = 1.5        # 2 px
HAIR = 0.75       # 1 px


def mpl():
    import matplotlib
    from matplotlib.figure import Figure
    matplotlib.rcParams.update({
        "svg.hashsalt": "cft-rebound-docs-figures",
        "svg.fonttype": "path",
        "font.family": "DejaVu Sans",
        "font.size": 9.0,
        "axes.unicode_minus": True,
        "path.simplify": False,
    })
    return matplotlib, Figure


def style_axes(ax, th, grid_axis="y"):
    ax.set_facecolor(th["surface"])
    for s in ("top", "right"):
        ax.spines[s].set_visible(False)
    for s in ("left", "bottom"):
        ax.spines[s].set_color(th["axis"])
        ax.spines[s].set_linewidth(HAIR)
    ax.tick_params(colors=th["ink2"], labelcolor=th["ink2"], width=HAIR, length=3, labelsize=8.5)
    ax.tick_params(which="minor", length=0)
    ax.grid(True, axis=grid_axis, which="major", color=th["grid"], linewidth=HAIR, linestyle="-")
    ax.set_axisbelow(True)


def heading(fig, th, title, subtitle):
    """The title and its subtitle lines, set from the figure's top edge in points."""
    h = fig.get_figheight() * 72.0
    fig.text(0.012, 1 - 9.0 / h, title, color=th["ink"], fontsize=11, fontweight="bold", va="top", ha="left")
    fig.text(0.012, 1 - 27.0 / h, subtitle, color=th["ink2"], fontsize=8.5, va="top", ha="left", linespacing=1.35)


def legend(fig, th, handles, labels, **kw):
    """One legend for the figure, top right, on the title's line."""
    h = fig.get_figheight() * 72.0
    fig.legend(handles, labels, loc="upper right", bbox_to_anchor=(0.995, 1 - 4.0 / h), ncol=len(labels),
               frameon=False, fontsize=8.5, labelcolor=th["ink2"], **kw)


def save(fig, th, name):
    buf = io.StringIO()
    fig.savefig(buf, format="svg", facecolor=th["surface"], metadata={"Date": None})
    write_text(os.path.join(HERE, name), buf.getvalue())
    print("wrote docs/figures/%s" % name)


def decade_formatter():
    from matplotlib.ticker import FuncFormatter
    return FuncFormatter(lambda v, _: "$10^{%d}$" % round(__import__("math").log10(v)))


def fig_formats(theme):
    matplotlib, Figure = mpl()
    from matplotlib.ticker import MultipleLocator, FixedLocator, NullLocator
    from matplotlib.lines import Line2D
    th = THEMES[theme]
    data = read_data("formats.csv")
    H = 4.2
    fig = Figure(figsize=(WIDTH, H))
    fig.patch.set_facecolor(th["surface"])
    heading(fig, th, "What each format buys: a run's energy error, against time",
            "|\u0394E/E| at each sample, scored from the record's exact bits; the software backend, "
            "measured 2026-09-09 (docs/VALIDATION.md entry 8)")
    dash = (0, (3.0, 2.0))
    panels = (
        ("kepler", "Kepler, e = 0.5, at REBOUND's default tolerance", "orbits",
         (0, 200), 50, (1e-21, 1e-14), range(-21, -13)),
        ("outer", "The outer solar system, at a fixed step of 20 days", "years",
         (0, 1200), 300, (1e-39, 1e-13), (-35, -30, -25, -20, -15)),
    )
    axes = {}
    for i, (panel, title, unit, xlim, xstep, ylim, decades) in enumerate(panels):
        ax = fig.add_axes((0.075 + i * 0.5, 0.12, 0.40, 0.61))
        axes[panel] = ax
        style_axes(ax, th)
        ax.set_yscale("log")
        ax.set_xlim(*xlim)
        ax.set_ylim(*ylim)
        ax.xaxis.set_major_locator(MultipleLocator(xstep))
        ax.yaxis.set_major_locator(FixedLocator([10.0 ** k for k in decades]))
        ax.yaxis.set_minor_locator(NullLocator())
        ax.yaxis.set_major_formatter(decade_formatter())
        ax.set_xlabel(unit, color=th["ink2"], fontsize=8.5, labelpad=3)
        ax.set_title(title, loc="left", color=th["ink"], fontsize=9.5, pad=7)
        for fmt in FORMATS:
            rr = [r for r in data if r["panel"] == panel and r["format"] == fmt]
            ax.plot([float(r["time"]) for r in rr], [float(r["rel_energy_err"]) for r in rr], color=th[fmt],
                    linewidth=LINE, solid_joinstyle="round", solid_capstyle="round", dash_capstyle="round",
                    linestyle=dash if fmt == "fp256" else "-", zorder=3 + FORMATS.index(fmt))
    # Direct labels, each beside its own line, in the text inks.
    t = dict(fontsize=8.5, color=th["ink"], linespacing=1.15)
    ax = axes["kepler"]
    ax.text(197, 1.7e-15, "binary64", ha="right", va="top", **t)
    ax.text(197, 1.2e-18, "binary128 and binary256,\nthe same to every digit printed", ha="right", va="bottom", **t)
    ax = axes["outer"]
    ax.text(1185, 2.5e-15, "binary64", ha="right", va="bottom", **t)
    ax.text(1185, 4e-33, "binary128", ha="right", va="bottom", **t)
    ax.text(15, 7e-37, "binary256, run for 300 years", ha="left", va="top", **t)
    handles = [Line2D([], [], color=th[f], linewidth=LINE, linestyle=dash if f == "fp256" else "-") for f in FORMATS]
    legend(fig, th, handles, [FORMAT_NAME[f] for f in FORMATS], handlelength=2.2, columnspacing=1.4)
    save(fig, th, "formats-%s.svg" % theme)


def fig_gpu(theme):
    matplotlib, Figure = mpl()
    from matplotlib.ticker import FixedLocator, NullLocator, FuncFormatter
    from matplotlib.lines import Line2D
    th = THEMES[theme]
    data = read_data("gpu_hip_vs_software.csv")
    H = 3.6
    fig = Figure(figsize=(WIDTH, H))
    fig.patch.set_facecolor(th["surface"])
    heading(fig, th, "hip:0 on the RTX 5060 Ti: a run's time over the software backend's",
            "The median of three runs a row, each by the desktop's clock, opening the GPU included; "
            "the release candidate,\n29df56b, on 2026-12-10 (docs/VALIDATION.md entry 60). 1\u00d7 is the "
            "software backend's own time, on the same desktop's CPU.")
    ax = fig.add_axes((0.31, 0.14, 0.66, 0.56))
    style_axes(ax, th, grid_axis="x")
    ax.set_xscale("log")
    ax.set_xlim(0.15, 40)
    ax.xaxis.set_major_locator(FixedLocator([0.2, 0.5, 1, 2, 5, 10, 20]))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: ("%g\u00d7" % v)))
    labels = {("kepler", "loop"): "two-body Kepler, loop engine",
              ("kepler", "program"): "two-body Kepler, program engine",
              ("ring", "loop"): "one 64-body ring wave, loop engine",
              ("ring", "program"): "one 64-body ring wave, program engine"}
    order = list(GPU_ROWS)
    ax.set_ylim(len(order) - 0.45, -0.75)
    ax.yaxis.set_major_locator(FixedLocator(range(len(order))))
    ax.set_yticklabels([labels[k] for k in order], color=th["ink"], fontsize=8.8)
    ax.tick_params(axis="y", length=0, pad=8)
    ax.spines["left"].set_visible(False)
    ax.axvline(1.0, color=th["ink2"], linewidth=HAIR * 1.4, zorder=2)
    ax.text(0.95, -0.72, "\u2190 faster on the GPU", ha="right", va="bottom", fontsize=8.3, color=th["ink2"])
    ax.text(1.05, -0.72, "slower on the GPU \u2192", ha="left", va="bottom", fontsize=8.3, color=th["ink2"])
    for yi, key in enumerate(order):
        vals = []
        for fmt in FORMATS:
            r = [r for r in data if (r["problem"], r["engine"]) == key and r["format"] == fmt][0]
            vals.append(gpu_ratio(r))
        lo, hi = min(vals), max(vals)
        ax.plot([lo, hi], [yi, yi], color=th["axis"], linewidth=LINE, zorder=3, solid_capstyle="round")
        for fmt, v in zip(FORMATS, vals):
            ax.plot([v], [yi], marker="o", markersize=7.5, color=th[fmt], markeredgecolor=th["surface"],
                    markeredgewidth=1.5, linestyle="none", zorder=4)
        # the row's range, printed as entry 60 prints it, on the side away from 1x
        if lo >= 1:
            ax.text(hi * 1.12, yi, "%.1f to %.1f\u00d7" % (lo, hi), ha="left", va="center", fontsize=8.5, color=th["ink"])
        else:
            ax.text(lo / 1.12, yi, "%.2f to %.2f\u00d7" % (lo, hi), ha="right", va="center", fontsize=8.5, color=th["ink"])
    handles = [Line2D([], [], color=th[f], marker="o", markersize=7.5, markeredgecolor=th["surface"],
                      markeredgewidth=1.5, linestyle="none") for f in FORMATS]
    legend(fig, th, handles, [FORMAT_NAME[f] for f in FORMATS], handletextpad=0.3, columnspacing=1.2)
    save(fig, th, "gpu-hip-%s.svg" % theme)


def rounded_bar(ax, y, width, height, color, fig_w_pt, fig_h_pt):
    """A horizontal bar from 0, its data end rounded by 4 px, its baseline end square."""
    from matplotlib.patches import BoxStyle, FancyBboxPatch, Rectangle
    pos = ax.get_position()
    x0, x1 = ax.get_xlim()
    y0, y1 = ax.get_ylim()
    px_x = pos.width * fig_w_pt * PX / (x1 - x0)
    px_y = pos.height * fig_h_pt * PX / abs(y1 - y0)
    r = 4.0 / px_x
    ax.add_patch(FancyBboxPatch((0, y - height / 2), width, height, boxstyle=BoxStyle.Round(pad=0, rounding_size=float(r)),
                                mutation_aspect=px_x / px_y, linewidth=0, facecolor=color, zorder=3))
    ax.add_patch(Rectangle((0, y - height / 2), min(width, r), height, linewidth=0, facecolor=color, zorder=3))
    return px_y


def fig_wave(theme):
    matplotlib, Figure = mpl()
    from matplotlib.ticker import FixedLocator, FuncFormatter, NullLocator
    th = THEMES[theme]
    rates = wave_rates()
    H = 3.9
    fig = Figure(figsize=(WIDTH, H))
    fig.patch.set_facecolor(th["surface"])
    heading(fig, th, "The wave kernel: system-steps a second, many 64-body systems at once",
            "Two rungs of round 6's Saturn-ring ladder, 362 steps, binary64. The GPUs at the release candidate, "
            "29df56b, on 2026-12-10,\nthe median of three runs (docs/VALIDATION.md entry 60); the host twin on "
            "2026-12-04, one run, on the desktop shared with other work.")
    ax = fig.add_axes((0.31, 0.14, 0.60, 0.60))
    style_axes(ax, th, grid_axis="x")
    names = (("host_twin", "the host twin, one CPU core"), ("rx7600", "RX 7600"), ("rtx5060ti", "RTX 5060 Ti"))
    ys, labels, rows = [], [], []
    y = 0.0
    for waves, particles in RUNGS:
        for eng, label in names:
            ys.append(y)
            labels.append(label)
            rows.append((eng, waves))
            y += 1.0
        y += 0.75
    ax.set_xlim(0, 75000)
    ax.set_ylim(ys[-1] + 0.6, -1.3)
    ax.xaxis.set_major_locator(FixedLocator(range(0, 75001, 10000)))
    ax.xaxis.set_minor_locator(NullLocator())
    ax.xaxis.set_major_formatter(FuncFormatter(lambda v, _: format(int(v), ",")))
    ax.yaxis.set_major_locator(FixedLocator(ys))
    ax.set_yticklabels(labels, color=th["ink"], fontsize=8.8)
    ax.tick_params(axis="y", length=0, pad=8)
    fw, fh = WIDTH * 72, H * 72
    pos = ax.get_position()
    px_y = pos.height * fh * PX / abs(ax.get_ylim()[1] - ax.get_ylim()[0])
    height = min(20.0 / px_y, 0.62)   # 20 px, under the 24 px cap
    for yy, (eng, waves) in zip(ys, rows):
        v = rates[(eng, waves)]
        rounded_bar(ax, yy, v, height, th["bar"], fw, fh)
        ax.text(v + 900, yy, format(int(round(v, -3)), ","), ha="left", va="center", fontsize=8.5, color=th["ink"])
    for k, (waves, particles) in enumerate(RUNGS):
        ax.text(-0.012, ys[3 * k] - 0.68, "%s waves (%s particles)" % (format(int(waves), ","), format(int(particles), ",")),
                transform=ax.get_yaxis_transform(), ha="right", va="center", fontsize=8.5, color=th["ink2"],
                fontweight="bold")
    ax.set_xlabel("system-steps a second: the GPUs' by the kernel's own timer, the twin's by its own clock",
                  color=th["ink2"], fontsize=8.5, labelpad=4)
    save(fig, th, "wave-%s.svg" % theme)


def main():
    ap = argparse.ArgumentParser(description="Draw the README's figures from the CSVs beside this script.")
    g = ap.add_mutually_exclusive_group()
    g.add_argument("--check-data", action="store_true", help="derive each CSV from its source and compare")
    g.add_argument("--write-data", action="store_true", help="write each CSV from its source")
    args = ap.parse_args()
    if args.check_data:
        return check_data()
    if args.write_data:
        for name, header, fields, derive in DATASETS:
            write_text(os.path.join(HERE, name), csv_text(header, fields, derive()))
            print("wrote docs/figures/%s" % name)
        return 0
    import matplotlib
    if matplotlib.__version__ != "3.11.2":
        print("make_figures: matplotlib %s, not 3.11.2: the figures will not be the committed bytes" % matplotlib.__version__)
    for theme in ("light", "dark"):
        fig_formats(theme)
        fig_gpu(theme)
        fig_wave(theme)
    return 0


if __name__ == "__main__":
    sys.exit(main())
