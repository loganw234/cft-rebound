#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# hw/gpu/gate_host.sh - the GPU release gate's half on a GPU host (round 6,
# G2). hw/gpu/release_gate.sh, on the desktop, sends it to the host with the
# bundles and runs it there; it is not run by hand inside a tree. The tree
# under test is built from the bundles, at the commit asked for, so the gate
# never runs this file from the tree it is gating.
#
#   gate_host.sh session W KIND COMMIT RUN END MODE SRC MIRROR [PLAN]
#
#   W       the run's own directory on the host (~/cft-rebound-g2 on
#           nvidia-box, /root/cft-rebound-g2 in WSL cft-gpu). Nothing is
#           written outside it; the GPU's lock file is only opened, by flock.
#   KIND    rx  - the RX 7600 on nvidia-box (ROCm, gfx1102);
#           wsl - the RTX 5060 Ti in WSL cft-gpu (HIP's NVIDIA layer, sm_120;
#                 CUDA device 1 by bus, never the RTX 4070);
#           dry - a test of this script on any POSIX host with no GPU: no
#                 build, no lock but one of its own, and every GPU command
#                 replaced by a replay of a kept log (gate_summary.py replay).
#   COMMIT  the full commit to gate. The tree is cloned from the bundle and
#           checked out detached at it; HEAD and `git status` are recorded
#           after the build, when the lock is taken, and at the end.
#   RUN     the run's label; its files go to W/runs/RUN.
#   END     when the booking that covers the run ends, as date -d reads it
#           ("2026-12-08 06:00 -0700"). A run that meets a held lock waits at
#           most until 15 minutes before END; its stop is reckoned when it
#           takes the lock, never before: everything under the lock is
#           stopped 10 minutes before END by this host's clock (timeout, TERM
#           to its process group, KILL 60 s later). G1's lesson (2026-11-21:
#           a run outlived its booking by 45 minutes). In WSL that clock
#           runs slow (its monotonic clock measured at 0.940 of the
#           desktop's, 2026-12-04), so there release_gate.sh stops the run
#           by the desktop's clock (`stop`, below) and the timeout is a
#           second stop.
#   MODE    gate     - `make HIP=1 check-gpu` with GPU_LEGS and GPU_SKIP
#                      cleared on its command line (neither reaches it from
#                      the environment), as the recipe spells it (check_wave's line with it),
#                      then the seam script, hw/gpu/p1p2_seam.py. If make
#                      stops at the recipe's first line, check_wave's line is
#                      run on its own afterwards, as the recipe spells it
#                      (read from `make -n`), and said so: the gate has FAILed
#                      by then, and this only finds more.
#            subset  - a NAMED SUBSET, never the gate: PLAN's items in its
#                      order, each the recipe's own line for one leg
#                      (GPU_LEGS=<leg>, read from `make -n`), `check_wave`
#                      (the recipe's second line), `parts` (the recipe's
#                      first line with --no-legs: the device, the witness's
#                      controls, the routes and the GPU seam) or `seam`
#                      (p1p2_seam.py). An item is started only if its
#                      measured cost fits before the stop; one that does not
#                      is NOT RUN by name.
#            control+gate, control+subset - first the CONTROL, then the
#                      mode: one planted failing leg. tools/
#                      check_record_grammar.py's expectation of control (a)
#                      ("the magic") is changed in the tree, the edit landing
#                      exactly once or refused; `make HIP=1 check-gpu
#                      GPU_LEGS=check_version,check_record_grammar` must then
#                      FAIL: a make that returns 0 refuses the run after it.
#                      The summary must name check_record_grammar as the one
#                      FAIL, or the run's verdict is a FAIL (gate_summary.py).
#                      The file is restored from git and the tree must be
#                      clean again, or the run after it is refused.
#   SRC     a directory holding the bundles (copied into W/bundles), or -
#           when they are already there. W/bundles/SHA256SUMS must hold.
#   MIRROR  a directory every log is also written to as it grows (the
#           desktop's, through /mnt/c, so the desktop times each line by its
#           own clock: WSL's own clocks read short; G3, 2026-12-04), or -.
#   PLAN    for subset: lines "ITEM MINUTES" (MINUTES the item's measured
#           cost on this GPU, from G1's runs; # comments).
#
# Files, under W/runs/RUN: README (one "key: value" a fact, read by
# gate_summary.py), session.log, build-hip.log, check-gpu.log (and
# check-gpu.log.stamps: each line with this host's time when it came),
# p1p2.log, control.log, item-*.log for a subset, and the seam's work
# directory. The last README line is "G2 DONE rc=N <date>".
#
# The run leads a session of its own (setsid, where the shell that starts
# it leads none) and records it at its start: session_sid, the session's
# id with its leader's arguments, and session_shell, the shell that records
# the run's end. Only processes of that session, and their descendants,
# are ever signalled (leftovers at the end, and `stop`); anything else that
# names W is reported by name and left alone. The session is the run's
# while its leader's arguments are `gate_host.sh session` (or session-own)
# with this W, and this RUN in RUN's place.
#
#   gate_host.sh stop W RUN SCOPE WHY
#       From outside the run (release_gate.sh): TERM to the run's own
#       session's processes, KILL to any left after 60 s, by the session_sid
#       the run recorded and only while that session's leader is still this
#       run's (W and RUN, as above); SCOPE run spares the session's own
#       shells, so that the run still records its end, its leftovers and
#       "G2 DONE", and SCOPE all spares nothing. What it did goes to README
#       (stop_asked, stop, stop_seen, stop_kill) and to its output. Exit 0
#       when nothing of the session is left (found with nothing of it left,
#       or ended: no process of it listed), 1 when it signalled, 2 when it
#       could not list or the session is not the run's, 3 when the run
#       recorded none.

set -u
SELF=$(readlink -f "$0")
unset G2_SESSION_LOCKED          # set only by the session-locked entry, never from outside

readme() { printf '%s: %s\n' "$1" "$2" >> "$R/README"; mirror README; }
now() { date '+%F %T %z'; }
mirror() {   # copy small files to MIRROR as they change
    [ "$MIRROR" = "-" ] && return 0
    local f          # local: a caller's own f (control's file) must survive a readme
    for f in "$@"; do [ -f "$R/$f" ] && cp -f "$R/$f" "$MIRROR/.$f.new" 2>/dev/null && mv -f "$MIRROR/.$f.new" "$MIRROR/$f" 2>/dev/null; done
    return 0
}
stamp() {    # stamp LOGNAME: stdin to R/LOGNAME, its .stamps, and MIRROR
    python3 -u "$W/bin/gate_summary.py" stamp "$R/$1" "$MIRROR"
}
replay() {   # the dry kind's stand-in for a GPU command: a kept log, a line at a time
    # (the delay a line from W/replay/delay, a file: the environment does not
    # cross msys64's flock under Git's bash, where a dry run is tested)
    python3 "$W/bin/gate_summary.py" replay "$1" --delay "$(cat "$W/replay/delay" 2>/dev/null || echo 0.002)"
}

setkind() {
    case "$KIND" in
    rx)
        LOCK=$HOME/lead-lock/rx7600.lock
        EXPECT="RX 7600"
        MAKEVARS=(HIP=1 PYTHON=python3)
        ;;
    wsl)
        LOCK=/root/lead-gpu5060.lock
        EXPECT="RTX 5060 Ti"
        # hip:0 must be the RTX 5060 Ti, never the RTX 4070: CUDA device 1, by bus
        export CUDA_DEVICE_ORDER=PCI_BUS_ID CUDA_VISIBLE_DEVICES=1
        export HIP_PLATFORM=nvidia HIP_ROOT=/opt/rocm-7.2.4 HIP_ARCH=120
        MAKEVARS=(HIP=1 HIP_PLATFORM=nvidia HIP_ROOT=/opt/rocm-7.2.4 HIP_ARCH=120 PYTHON=python3)
        ;;
    dry)
        LOCK=$W/dry.lock
        EXPECT="DRY"
        MAKEVARS=(PYTHON=python3)
        ;;
    *) echo "REFUSED: KIND is rx, wsl or dry, not $KIND"; exit 2;;
    esac
    export TMPDIR=$W/tmp
    # mpmath 1.3.0 from the desktop, and REBOUND's Python module built here
    # from the pinned clone (G1: pip --no-index fails on these hosts)
    export PYTHONPATH=$W/py:$W/pyreb
}

args() {
    W=${1:?W}; KIND=${2:?KIND}; COMMIT=${3:?COMMIT}; RUN=${4:?RUN}; ENDS=${5:?END}; MODE=${6:?MODE}
    SRC=${7:--}; MIRROR=${8:--}; PLAN=${9:-}
    R=$W/runs/$RUN
    END=$(date -d "$ENDS" +%s) || { echo "REFUSED: END '$ENDS' is not a date"; exit 2; }
    setkind
}

left() { echo $(( END - $(date +%s) - 900 )); }        # a waiter returns 15 minutes before END
until_end() { echo $(( END - $(date +%s) - 600 )); }   # a run stops 10 minutes before END

tree_facts() {   # tree_facts WHEN: HEAD and status, recorded
    local head st
    head=$(git -C "$W/tree" rev-parse HEAD 2>/dev/null || echo none)
    st=$(git -C "$W/tree" status --porcelain 2>/dev/null | wc -l)
    readme "head_$1" "$head"
    readme "status_$1" "$st"
    if [ "$st" != 0 ]; then git -C "$W/tree" status --porcelain | head -20 | sed "s/^/status_$1 file: /" >> "$R/README"; fi
    [ "$head" = "$COMMIT" ] && [ "$st" = 0 ]
}

# ---------------------------------------------------------------- setup (no lock: the CPU only)
setup() {
    local f dir url pin
    readme setup_start "$(now)"
    if [ "$SRC" != "-" ]; then
        mkdir -p "$W/bundles"
        cp -f "$SRC"/* "$W/bundles/" || { readme setup "FAILED: the bundles could not be copied from $SRC"; return 2; }
    fi
    if (cd "$W/bundles" && sha256sum -c --quiet SHA256SUMS) >> "$R/session.log" 2>&1; then
        readme bundles_sha256 "ok, $(wc -l < "$W/bundles/SHA256SUMS") files as the desktop wrote them"
    else
        readme bundles_sha256 "FAILED: a bundle's sha256 is not the desktop's"; return 2
    fi
    mkdir -p "$W/bin"
    for f in gate_host.sh gate_summary.py p1p2_seam.py; do cp -f "$W/bundles/$f" "$W/bin/.$f.new" && mv -f "$W/bin/.$f.new" "$W/bin/$f"; done
    readme scripts_sha256 "$(cd "$W/bin" && sha256sum gate_host.sh gate_summary.py p1p2_seam.py | cut -c1-16 | tr '\n' ' ')"
    cd "$W" || return 2
    rm -rf tree py pyreb
    git clone -q bundles/cft-rebound.bundle tree 2>> "$R/session.log" \
        && git -C tree checkout -q --detach "$COMMIT" || { readme setup "FAILED: $COMMIT is not in the bundle"; return 2; }
    # the pins, read from the tree's own MANIFEST, each from its bundle
    while read -r dir url pin; do
        case "$dir" in ''|\#*) continue;; esac
        git clone -q --no-checkout "bundles/$dir.bundle" "tree/third_party/$dir" 2>> "$R/session.log" \
            && git -C "tree/third_party/$dir" checkout -q "$pin" || { readme setup "FAILED: $dir at $pin"; return 2; }
        readme "pin_$dir" "$(git -C "tree/third_party/$dir" rev-parse HEAD)"
    done < tree/third_party/MANIFEST
    (cd tree && bash tools/check_pins.sh) >> "$R/session.log" 2>&1 || { readme setup "FAILED: check_pins"; return 2; }
    mkdir -p py && tar -C py -xzf bundles/mpmath-1.3.0-desktop.tgz
    readme python "$(python3 -c 'import sys, mpmath; print(sys.version.split()[0], sys.executable, "mpmath", mpmath.__version__)' 2>&1)"
    if [ "$KIND" != dry ]; then
        # REBOUND's Python module from the pinned clone, with no network: REBOUND's
        # own setup.py build_ext with its pyproject.toml taken out (how round 6
        # first built it on these hosts)
        local B=$W/tmp/rebound-build
        rm -rf "$B" && git clone -q --no-checkout tree/third_party/rebound "$B" \
            && git -C "$B" checkout -q "$(git -C tree/third_party/rebound rev-parse HEAD)" && rm "$B/pyproject.toml" \
            && (cd "$B" && python3 setup.py build_ext --inplace > "$R/pyreb-build.log" 2>&1) \
            && mkdir -p pyreb && cp "$B"/librebound*.so pyreb/ && cp -r "$B/rebound" pyreb/ \
            || { readme setup "FAILED: REBOUND's Python module (pyreb-build.log)"; return 2; }
        readme rebound_module "$(python3 -c 'import rebound; print(rebound.__version__, rebound.__githash__, rebound.__libpath__)' 2>&1)"
        cd tree || return 2
        make clean > /dev/null 2>&1
        local s=$(date +%s)
        make "${MAKEVARS[@]}" all programs wave-host wave archive version-probes python-lib > "$R/build-hip.log" 2>&1
        local rc=$?
        readme build "rc $rc in $(( $(date +%s) - s )) s by this host's date; $(grep -c 'warning:' "$R/build-hip.log") warnings"
        mirror build-hip.log
        [ $rc = 0 ] || { readme setup "FAILED: the build (build-hip.log)"; return 2; }
        local n
        n=$(ar t third_party/cft-fp256/host/libcft.a | grep -c '^backend_hip.o$')
        readme backend_hip_o "$n"
        [ "$n" = 1 ] || { readme setup "FAILED: libcft.a has no backend_hip.o (the stale-library trap)"; return 2; }
        cd "$W" || return 2
    fi
    tree_facts setup || { readme setup "FAILED: the tree is not $COMMIT, clean"; return 2; }
    readme setup_end "$(now)"
    return 0
}

# ------------------------------------------------------- the recipe's lines, read from make -n
recipe_lines() {   # writes R/recipe-legs.sh (GPU_LEGS=@LEG@), R/recipe-all.sh, R/recipe-wave.sh
    local f
    for f in legs all; do
        if [ $f = legs ]; then
            make -n "${MAKEVARS[@]}" GPU_EXPECT="$EXPECT" GPU_LEGS=@LEG@ GPU_SKIP= check-gpu > "$R/make-n-$f.txt" 2>&1
        else
            make -n "${MAKEVARS[@]}" GPU_EXPECT="$EXPECT" GPU_LEGS= GPU_SKIP= check-gpu > "$R/make-n-$f.txt" 2>&1
        fi
        # the first line, its backslash-newlines joined into one line
        awk '/^python3 tools\/check_gpu\.py / && !got { got = 1; cmd = $0
                 while (cmd ~ /\\[ \t]*$/) { sub(/\\[ \t]*$/, "", cmd); if ((getline nxt) <= 0) break
                                             sub(/^[ \t]+/, "", nxt); cmd = cmd " " nxt }
                 sub(/[ \t]+$/, "", cmd); print cmd }' "$R/make-n-$f.txt" > "$R/recipe-$f.sh"
    done
    grep '^python3 tools/check_wave\.py ' "$R/make-n-all.txt" > "$R/recipe-wave.sh"
    [ "$(grep -c '^python3 tools/check_gpu.py ' "$R/recipe-legs.sh")" = 1 ] && grep -q -- '--legs @LEG@' "$R/recipe-legs.sh" \
        && [ "$(grep -c '^python3 tools/check_gpu.py ' "$R/recipe-all.sh")" = 1 ] && ! grep -q -- '--legs\|--skip' "$R/recipe-all.sh" \
        && [ "$(wc -l < "$R/recipe-wave.sh")" = 1 ]
}

# ---------------------------------------------------------------- the steps, under the lock
control() {
    readme control_start "$(now)"
    local f=tools/check_record_grammar.py
    python3 - "$f" <<'EOF' >> "$R/session.log" 2>&1
import sys
p = sys.argv[1]
old, new = '"the magic")', '"the magik")'
t = open(p, newline="").read()
if t.count(old) != 1 or t.count(new) != 0:
    print("REFUSED: the plant's target is in %s %d time(s), not once" % (p, t.count(old)))
    sys.exit(1)
u = t.replace(old, new)
a, b = t.splitlines(), u.splitlines()
moved = [i for i in range(len(a)) if a[i] != b[i]]
if len(a) != len(b) or len(moved) != 1 or u.count(new) != 1:
    print("REFUSED: the plant did not land exactly once")
    sys.exit(1)
open(p, "w", newline="").write(u)
print("control: planted on line %d of %s: %s" % (moved[0] + 1, p, b[moved[0]].strip()))
EOF
    [ $? = 0 ] || { readme control "REFUSED: the plant did not land exactly once"; return 2; }
    readme control_plant "$(git diff --stat | tail -1); $(git diff -U0 | grep '^[-+] ' | tr '\n' ' ' | cut -c1-200)"
    if [ "$KIND" = dry ]; then
        replay "$W/replay/control.log" 2>&1 | stamp control.log
    else
        make "${MAKEVARS[@]}" GPU_EXPECT="$EXPECT" GPU_LEGS=check_version,check_record_grammar GPU_SKIP= check-gpu 2>&1 \
            | stamp control.log
    fi
    local rc=${PIPESTATUS[0]}
    readme control_make_rc "$rc"
    git checkout -q -- "$f"
    readme control_end "$(now)"
    tree_facts after_control || { readme control "the tree is NOT clean after the control's restore: what follows is refused"; return 2; }
    # a planted failing leg that does not fail make: nothing after it could show a failure either
    [ "$rc" != 0 ] || { readme control "REFUSED: the control does not hold: the planted make returned 0; the run after it is not started"; return 3; }
    return 0
}

gate() {
    readme gate_start "$(now)"
    local s=$(date +%s) rc
    if [ "$KIND" = dry ]; then
        replay "$W/replay/check-gpu.log" 2>&1 | stamp check-gpu.log
    else
        # GPU_LEGS and GPU_SKIP cleared here, so that neither reaches the gate from the environment
        make "${MAKEVARS[@]}" GPU_EXPECT="$EXPECT" GPU_LEGS= GPU_SKIP= check-gpu 2>&1 | stamp check-gpu.log
    fi
    rc=${PIPESTATUS[0]}
    readme gate_make "rc $rc in $(( $(date +%s) - s )) s by this host's date, ended $(now)"
    if [ "$rc" != 0 ] && ! grep -q '^python3 tools/check_wave\.py ' "$R/check-gpu.log"; then
        # make stopped at the first line; check_wave's line on its own, as the recipe spells it
        if [ "$KIND" = dry ] || recipe_lines; then
            s=$(date +%s)
            if [ "$KIND" = dry ]; then
                replay "$W/replay/check-wave.log" 2>&1 | stamp check-wave-alone.log
            else
                { cat "$R/recipe-wave.sh"; bash "$R/recipe-wave.sh"; } 2>&1 | stamp check-wave-alone.log
            fi
            readme check_wave_alone "rc ${PIPESTATUS[0]} in $(( $(date +%s) - s )) s (make stopped at the recipe's first line; run on its own after it)"
        else
            readme check_wave_alone "NOT RUN: the recipe's lines could not be read from make -n"
        fi
    fi
    seam
}

seam() {
    local s=$(date +%s)
    readme seam_start "$(now)"
    if [ "$KIND" = dry ]; then
        replay "$W/replay/p1p2.log" 2>&1 | stamp p1p2.log
    else
        python3 "$W/bin/p1p2_seam.py" --tree "$W/tree" --work "$R/seam" --expect "$EXPECT" 2>&1 | stamp p1p2.log
    fi
    SEAM_RC=${PIPESTATUS[0]}
    readme seam "rc $SEAM_RC in $(( $(date +%s) - s )) s by this host's date, ended $(now)"
    rm -rf "$R/seam/att3.plant"
}

subset() {
    readme subset_start "$(now)"
    [ -f "$PLAN" ] || { readme subset "REFUSED: no plan file $PLAN"; return 2; }
    cp -f "$PLAN" "$R/plan.txt"
    if [ "$KIND" != dry ]; then
        # the recipe's prerequisites, as `make check-gpu` builds them
        make "${MAKEVARS[@]}" check-pins all programs wave-host archive version-probes wave python-lib > "$R/subset-prereq.log" 2>&1 \
            || { readme subset "REFUSED: the recipe's prerequisites did not build (subset-prereq.log)"; return 2; }
        recipe_lines || { readme subset "REFUSED: the recipe's lines could not be read from make -n"; return 2; }
    fi
    local item mins rest need have s rc
    while read -r item mins rest; do
        case "$item" in ''|\#*) continue;; esac
        need=$(( mins * 60 + 60 ))
        have=$(( STOP - $(date +%s) ))
        if [ $need -gt $have ]; then
            readme "item $item" "NOT RUN: its measured cost is $mins min, and $(( have / 60 )) min are left before the stop"
            continue
        fi
        s=$(date +%s)
        readme "item $item start" "$(now)"
        if [ "$item" = seam ]; then
            seam; rc=$SEAM_RC          # p1p2.log, as in the gate
        elif [ "$KIND" = dry ]; then
            replay "$W/replay/item-$item.log" 2>&1 | stamp "item-$item.log"
            rc=${PIPESTATUS[0]}
        else
            case "$item" in
            check_wave) { cat "$R/recipe-wave.sh"; bash "$R/recipe-wave.sh"; } 2>&1 | stamp "item-$item.log"; rc=${PIPESTATUS[0]};;
            parts) { sed 's/$/ --no-legs/' "$R/recipe-all.sh"; sed 's/$/ --no-legs/' "$R/recipe-all.sh" | bash; } 2>&1 \
                       | stamp "item-$item.log"; rc=${PIPESTATUS[0]};;
            *) sed "s/@LEG@/$item/" "$R/recipe-legs.sh" > "$R/item-$item.sh"
               { cat "$R/item-$item.sh"; bash "$R/item-$item.sh"; } 2>&1 | stamp "item-$item.log"; rc=${PIPESTATUS[0]};;
            esac
        fi
        readme "item $item" "rc $rc in $(( $(date +%s) - s )) s by this host's date, ended $(now)"
    done < "$R/plan.txt"
    readme subset_end "$(now)"
}

locked() {   # under the lock and the timeout: the probe, the tree, the steps
    STOP=${STOP:?}
    cd "$W/tree" || exit 2
    if [ "$KIND" != dry ]; then
        local line
        line=$(CFT_REBOUND_ARTIFACT=hip:0 CFT_HIP_INFO=1 ./build/ias15_cft --probe 2>&1 | grep '^cft hip: ')
        readme probe "${line:-NONE}"
        case "$line" in *"$EXPECT"*) ;; *) readme refused "the probe's device line does not name $EXPECT"; exit 2;; esac
    fi
    tree_facts start || { readme refused "the tree is not $COMMIT, clean, when the lock is taken"; exit 2; }
    case "$MODE" in
    control+*) control || exit 2;;
    esac
    case "$MODE" in
    *gate) gate;;
    *subset) subset;;
    esac
    tree_facts end
    exit 0
}

# ------------------------------------------------ this run's own processes, and only those
#
# A process is signalled only as one of this run's own: a member of the
# session the run leads, whose id the run records when it starts
# (session_sid, with its leader's arguments), or a descendant (by parent
# pid, at any depth, at the listing) of such a member, and only while the
# session's leader is this run's (run_leader): check_gpu.py starts its stand-in
# control in a session of its own (start_new_session). Never by a path or
# a pattern: anything else that names the run's directory (another
# session's tail, grep, an ssh poll, walltime_leg.py on a witness) is
# reported by name and never signalled. A run that leads no session of
# its own signals nothing, and says so. This shell, its ancestors and its
# own children (the listing) are never candidates.

procs() {   # pid ppid sid args, a process a line: procps's ps, or /proc where ps has no -o (msys64)
    # A process a line, always: a newline inside an argument (a bash -c
    # script) would start a line of its own that reads as another process
    # (MEASURED 12-08 08:33 under msys64), so it is made a space; and a line
    # whose first three words are not numbers is dropped.
    { ps -eo pid=,ppid=,sid=,args= 2>/dev/null || {
        local d st a s
        for d in /proc/[0-9]*; do
            read -r st < "$d/stat" 2>/dev/null || continue
            set -- ${st##*) }                       # after the name: state ppid pgrp session ...
            mapfile -d '' -t a < "$d/cmdline" 2>/dev/null
            s="${a[*]}"
            printf '%s %s %s %s\n' "${d#/proc/}" "$2" "$4" "${s//$'\n'/ }"
        done
    }; } | awk '$1 ~ /^[0-9]+$/ && $2 ~ /^[0-9]+$/ && $3 ~ /^[0-9]+$/'
}

sid_of() {   # the session id of a pid, from /proc
    local st
    read -r st < "/proc/$1/stat" 2>/dev/null || return 1
    set -- ${st##*) }
    echo "$4"
}

run_leader() {   # run_leader ARGS: ARGS are this run's session leader's: gate_host.sh session|session-own W KIND COMMIT RUN ...
    # (by its words: W, and RUN in RUN's place; a leader that names W and
    # another run is not this run's)
    local a i
    read -r -a a <<< "$1"
    for ((i = 0; i + 5 < ${#a[@]}; i++)); do
        case "${a[i]}" in *gate_host.sh) ;; *) continue;; esac
        case "${a[i+1]}" in session|session-own) ;; *) continue;; esac
        [ "${a[i+2]}" = "$W" ] && [ "${a[i+5]}" = "$RUN" ] && return 0
    done
    return 1
}

own_procs() {   # own_procs LISTING SID KEEP ME: "O pid args" for the run's own, "N pid args" for any other naming W
    # KEEP: a pid whose chain of parents up to the session's leader is spared
    # (the session's own bookkeeping, which records the run's end). ME: the
    # shell that made the listing (never this function's own $BASHPID: run
    # in $(...), it is a subshell the listing never saw)
    awk -v sid="$2" -v keep="$3" -v me="$4" -v w="$W" '
        { pp[$1] = $2; sd[$1] = $3; a = $0; sub(/^ *[0-9]+ +[0-9]+ +[0-9]+ ?/, "", a); args[$1] = a; pid[NR] = $1 }
        END {
            x = " " me " "; p = me
            for (k = 0; k < 64 && (p in pp) && pp[p] > 1; k++) { p = pp[p]; x = x p " " }      # ancestors
            for (i = 1; i <= NR; i++) {                                                     # children
                q = pid[i]
                for (k = 0; k < 64 && (q in pp) && q > 1; k++) { if (q == me) { x = x pid[i] " "; break }; q = pp[q] }
            }
            if (keep != "") {
                p = keep; x = x p " "
                for (k = 0; k < 64 && (p in pp) && p != sid && pp[p] > 1; k++) { p = pp[p]; x = x p " " }
            }
            for (i = 1; i <= NR; i++) {
                p = pid[i]
                if (index(x, " " p " ")) continue
                own = 0; q = p
                for (k = 0; k < 64 && (q in pp) && q > 1; k++) { if (sd[q] == sid) { own = 1; break }; q = pp[q] }
                if (own) print "O", p, args[p]
                else if (index(args[p] " ", w "/") || index(args[p] " ", w " ")) print "N", p, args[p]
            }
        }' "$1"
}

signal_own() {   # signal_own KEY SID KEEP WAIT: TERM the run's own, KILL any left after WAIT s; the rest reported
    local key=$1 sid=$2 keep=$3 wait=${G2_WAIT:-$4} pf=$W/tmp/$1.ps lead sel own seen left t=0 ours=0 gone=0 me=$BASHPID
    mkdir -p "$W/tmp"
    # into a file: a listing that cannot list is no evidence that nothing is left
    if ! procs > "$pf" 2>&1 || [ ! -s "$pf" ]; then
        readme "$key" "NOT CHECKED: no process listing: $(head -c 120 "$pf" 2>/dev/null | tr '\n' ' ')"; return 2
    fi
    lead=$(awk -v s="$sid" '$1 == s { sub(/^ *[0-9]+ +[0-9]+ +[0-9]+ ?/, ""); print; exit }' "$pf")
    run_leader "$lead" && ours=1
    awk -v s="$sid" '$3 == s { n++ } END { exit (n ? 1 : 0) }' "$pf" && gone=1
    sel=$(own_procs "$pf" "$sid" "$keep" "$me")
    if [ $ours = 1 ]; then
        own=$(echo "$sel" | sed -n 's/^O //p'); seen=$(echo "$sel" | sed -n 's/^N //p')
    elif [ $gone = 1 ]; then
        # no process of the session is listed, its leader included: the run's
        # session has ended, and nothing of it is left to signal (a
        # descendant in a session of its own has lost its parent to init)
        own=""; seen=$(echo "$sel" | sed -n 's/^[ON] //p')
        readme "$key" "none: no process of the session $sid recorded at the start is left, its leader included; the run's session has ended ($(grep -m1 '^G2 DONE' "$R/README" 2>/dev/null || echo 'its README has no G2 DONE line')) ($(now))"
    else
        # the session recorded is not this run's now (its leader gone, or its
        # id another's): no process is proved the run's by it, so none is signalled
        own=""; seen=$(echo "$sel" | sed -n 's/^[ON] //p')
        readme "$key" "NOTHING SIGNALLED: the session $sid recorded at the start is not this run's now (its leader: ${lead:-gone}) ($(now))"
    fi
    [ -n "$seen" ] && readme "${key}_seen" "$(echo "$seen" | wc -l) process(es) not of this run's session name its directory, NOT signalled: $(echo "$seen" | cut -c1-120 | tr '\n' ';')"
    [ $ours = 1 ] || return $(( gone ? 0 : 2 ))
    [ -z "$own" ] && { readme "$key" "none of this run's session $sid ($(now))"; return 0; }
    readme "$key" "$(echo "$own" | wc -l) process(es) of this run's session $sid, TERM now and KILL to any left after $wait s: $(echo "$own" | cut -c1-120 | tr '\n' ';')"
    echo "$own" | awk '{print $1}' | xargs -r kill -TERM 2>/dev/null
    while :; do       # those still listed with the same arguments, a second at a time
        procs > "$pf.2" 2>/dev/null
        left=$(echo "$own" | awk 'NR == FNR { a = $0; sub(/^ *[0-9]+ +[0-9]+ +[0-9]+ ?/, "", a); now[$1] = a; next }
                                  ($1 in now) { p = $1; a = $0; sub(/^[0-9]+ ?/, "", a); if (now[p] == a) print p }' "$pf.2" -)
        [ -z "$left" ] || [ $t -ge "$wait" ] && break
        sleep 1; t=$((t + 1))
    done
    if [ -n "$left" ]; then
        echo "$left" | xargs -r kill -KILL 2>/dev/null
        readme "${key}_kill" "$(echo "$left" | wc -l) still alive after $t s, KILL: $(echo "$left" | tr '\n' ' ')"
    fi
    return 1
}

own_session() {   # at the start: the session this run leads, recorded, or that it leads none
    local pf=$W/tmp/session.ps sid lead me=$BASHPID
    mkdir -p "$W/tmp"
    procs > "$pf" 2>/dev/null
    sid=$(awk -v p="$me" '$1 == p { print $3; exit }' "$pf")
    lead=$(awk -v s="$sid" '$1 == s { sub(/^ *[0-9]+ +[0-9]+ +[0-9]+ ?/, ""); print; exit }' "$pf")
    if run_leader "$lead"; then
        readme session_sid "$sid (its leader, pid $sid: ${lead:0:160})"
        readme session_shell "$me"
    else
        readme session_sid "none: this run leads no session of its own (session ${sid:-not listed}, led by: ${lead:-not listed}); leftovers and a stop signal nothing, they report"
    fi
}

leftovers() {   # at the end: this run's own processes still alive, stopped; the rest reported
    local sid
    sid=$(sed -n 's/^session_sid: \([0-9][0-9]*\) (its leader.*/\1/p' "$R/README" | head -1)
    if [ -z "$sid" ]; then
        readme leftovers "NOT CHECKED: this run recorded no session of its own, so nothing is signalled ($(grep -m1 '^session_sid: ' "$R/README" | cut -c14-140))"
        return 2
    fi
    signal_own leftovers "$sid" "" 5
}

stop_run() {   # gate_host.sh stop W RUN SCOPE WHY: from outside the run (the launcher), its own session only
    W=${1:?W}; RUN=${2:?RUN}; local scope=${3:?run or all} why=${4:-asked} sid shell keep="" n0 rc
    case "$W" in */cft-rebound-g2|*/g2-dry*) ;; *) echo "stop: REFUSED: W must be a cft-rebound-g2 directory, not $W"; return 2;; esac
    case "$scope" in run|all) ;; *) echo "stop: REFUSED: SCOPE is run or all, not $scope"; return 2;; esac
    R=$W/runs/$RUN; MIRROR=-
    [ -f "$R/README" ] || { echo "stop: NOTHING SIGNALLED: no README at $R"; return 3; }
    n0=$(wc -l < "$R/README")
    readme stop_asked "$(now): scope $scope ($why)"
    sid=$(sed -n 's/^session_sid: \([0-9][0-9]*\) (its leader.*/\1/p' "$R/README" | head -1)
    if [ -z "$sid" ]; then
        readme stop "NOTHING SIGNALLED: no session of this run's own recorded ($(grep -m1 '^session_sid: ' "$R/README" | cut -c1-140))"
        rc=3
    else
        # scope run spares the session's own shells (its leader, flock, the shell that records the end)
        [ "$scope" = run ] && keep=$(sed -n 's/^session_shell: \([0-9][0-9]*\)$/\1/p' "$R/README" | head -1)
        signal_own stop "$sid" "$keep" 60; rc=$?
    fi
    tail -n +$((n0 + 1)) "$R/README"
    return $rc
}

session() {
    args "$@"
    case "$W" in */cft-rebound-g2|*/g2-dry*) ;; *) echo "REFUSED: W must be a cft-rebound-g2 directory, not $W"; exit 2;; esac
    mkdir -p "$W/logs" "$W/tmp" "$R" || exit 2
    [ "$MIRROR" = "-" ] || mkdir -p "$MIRROR" || exit 2
    exec >> "$R/session.log" 2>&1
    # one session at a time in W: setup removes and rebuilds W/tree. The lock's
    # file form, so that one flock binary serves every shell it meets.
    # (an argument, not the environment: msys64's flock under Git's bash drops it)
    if [ -z "${G2_SESSION_LOCKED:-}" ]; then
        flock -n -E 76 "$W/session.lock" bash "$SELF" session-locked "$@"
        local src=$?
        if [ $src = 76 ]; then
            readme refused "another session holds $W/session.lock"
            printf 'G2 DONE rc=2 %s\n' "$(now)" >> "$R/README"; mirror README; exit 2
        fi
        exit $src
    fi
    echo "=== G2 session $(now): $*; pid $$"
    readme run "$RUN"
    readme kind "$KIND"
    readme host "$(hostname)"
    readme commit_asked "$COMMIT"
    readme mode "$MODE"
    readme booking_end "$ENDS"
    readme session_start "$(now)"
    own_session
    local rc t0
    # the setup (the CPU only) is stopped too, 10 minutes before the booking ends
    t0=$(until_end)
    if [ $t0 -le 60 ]; then
        readme setup "NOT RUN: no time left before the stop ($t0 s)"; rc=124
    else
        timeout -k 60 $t0 bash "$SELF" setup "$@"; rc=$?
        case $rc in
        124|137) readme setup "STOPPED: still running 10 minutes before the booking ends, $(now)";;
        143) readme setup "STOPPED by a TERM (the launcher's stop: stop_asked, stop), $(now)";;
        esac
    fi
    if [ $rc = 0 ]; then
        local w=$(left)
        if [ $w -le 0 ]; then
            readme lock "NOT TAKEN: no time left in the booking to wait ($w s)"; rc=124
        else
            readme lock_wait "from $(now), at most $w s"
            flock -E 75 -w $w "$LOCK" bash -c '
                . "$0" --functions-only
                args "${@:1:9}"
                t=$(until_end)
                readme lock_taken "$(now); the run is stopped after at most $t s, at $(date -d @$(( $(date +%s) + t )) "+%F %T %z") (10 minutes before the booking ends)"
                [ $t -gt 60 ] || exit 124
                export STOP=$(( $(date +%s) + t ))
                exec timeout -k 60 $t bash "$0" locked "${@:1:9}"' "$SELF" "$W" "$KIND" "$COMMIT" "$RUN" "$ENDS" "$MODE" "$SRC" "$MIRROR" "$PLAN"
            rc=$?
            case $rc in
            75) readme locked "rc 75: the lock was NOT free within the wait; nothing ran on the GPU $(now)";;
            124|137) readme locked "rc $rc: STOPPED at the stop, before it ended $(now)";;
            143) readme locked "rc 143: STOPPED by a TERM (the launcher's stop: stop_asked, stop), before it ended $(now)";;
            *) readme locked "rc $rc $(now)";;
            esac
        fi
    fi
    leftovers
    readme session_end "$(now)"
    mirror README session.log
    if [ "$MIRROR" != "-" ]; then
        (cd "$R" && tar --exclude=./seam -cf - .) | (cd "$MIRROR" && tar -xf -) 2>/dev/null
        mkdir -p "$MIRROR/seam" && cp -f "$R"/seam/*.log "$MIRROR/seam/" 2>/dev/null
    fi
    printf 'G2 DONE rc=%s %s\n' "$rc" "$(now)" >> "$R/README"; mirror README
    exit $rc
}

[ "${1:-}" = "--functions-only" ] && return 0 2>/dev/null
case "${1:-}" in
session) shift
    # the run leads a session of its own, so that its processes are known by
    # it (leftovers, stop): setsid, waited for, where this shell leads none
    if [ "$(sid_of $$)" != "$$" ] && setsid -w true > /dev/null 2>&1; then exec setsid -w bash "$SELF" session-own "$@"; fi
    session "$@";;
session-own) shift; session "$@";;          # (setsid's: never again through setsid)
session-locked) shift; G2_SESSION_LOCKED=1; session "$@";;
stop) shift; stop_run "$@"; exit $?;;
setup) shift; args "$@"; exec >> "$R/session.log" 2>&1; setup; exit $?;;
locked) shift; args "$@"; exec >> "$R/session.log" 2>&1; locked;;
*) sed -n '2,60p' "$SELF"; exit 2;;
esac
