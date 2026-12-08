#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright 2026 the cft-rebound contributors.
#
# hw/gpu/release_gate.sh - the GPU release gate (round 6, G2), run from the
# Windows desktop, once per release candidate: on each GPU, `make HIP=1
# check-gpu` in full, GPU_LEGS and GPU_SKIP cleared, as the recipe spells
# it (check_wave's line with it), then the seam script
# (hw/gpu/p1p2_seam.py), each built from bundles at the commit asked for; the logs
# collected; a summary for each host, and the gate's verdict from both
# (hw/gpu/gate_summary.py). The host half is hw/gpu/gate_host.sh. What
# docs/VALIDATION.md's entry 59 did by hand.
#
#   GATE_DIR=DIR release_gate.sh bundles COMMIT
#       DIR/bundles/<commit>/: this repository's bundle (every branch that
#       holds COMMIT), the pins' bundles and mpmath from the config, sha256
#       summed. Nothing comes from the web.
#   GATE_DIR=DIR release_gate.sh prepare KIND COMMIT MODE UNTIL [PLAN]
#       KIND rx (the RX 7600, nvidia-box) or wsl (the RTX 5060 Ti, WSL
#       cft-gpu), or dry: this launcher's own test on the desktop, the host
#       half run here with its GPU commands replayed from the kept logs in
#       DRY_REPLAY (gate_host.sh's dry kind), nothing booked;
#       MODE gate, subset, control+gate or control+subset
#       (gate_host.sh); UNTIL when the booking ends ("2026-12-08 06:00").
#       First the host must answer, with a short timeout: one that does not
#       is REFUSED by name in the run's directory and its summary, nothing is
#       booked, and nothing waits on it. Then the run's directory
#       DIR/runs/<kind>-<commit>-<mmdd-HHMM>/ (the scripts copied in, never
#       edited after), the bookings (TimeSheet, as cft-REBOUND/G2: rx7600
#       exclusive and nvidia-box shared; rtx5060ti and wsl-cft-gpu exclusive
#       and desktop shared), and go.sh, which PowerShell starts:
#         Start-Process -FilePath "C:\Program Files\Git\bin\bash.exe"
#                       -ArgumentList "<RUNDIR>/go.sh" -WindowStyle Hidden
#       (CLAUDE.md: a job the Bash tool starts runs at BelowNormal.)
#   release_gate.sh run RUNDIR        (go.sh's) the launcher: below
#   release_gate.sh status RUNDIR     where a run is, read only
#   release_gate.sh summary RUNDIR [RUNDIR ...]    each run for its own host
#   release_gate.sh summary --joint RUNDIR RUNDIR  the gate's verdict: the
#       RX 7600's run and the RTX 5060 Ti's, at one commit, both
#       control+gate, or refused (gate_summary.py)
#
# The launcher. wsl: the desktop's clock around the one wsl.exe call that
# runs the whole host session, which writes its logs into RUNDIR/host as
# they grow (through /mnt/c), and a poller here stamps each new line with the
# desktop's time (RUNDIR/clock.txt): WSL's own monotonic clock reads 6.0 %
# short and its realtime clock steps (G3, MEASURED 2026-12-04). rx: the
# session starts detached on nvidia-box (setsid nohup), and the launcher
# polls it over ssh, each call under a timeout, then collects its files.
# The host session stops itself 10 minutes before the booking ends by its
# own clock, reckoned when it takes the GPU's lock (gate_host.sh). In WSL
# that clock runs slow, so the launcher stops the run itself 10 minutes
# before the booking's end by the desktop's `date` (gate_host.sh stop,
# scope run: the run's own session, its own shells spared so that it still
# records its end), and the host's timeout is a second stop. The launcher
# gives up on a host that has not said "G2 DONE" 20 minutes after the
# booking's end: it stops the run's whole session by the same rule
# (gate_host.sh stop, scope all), or says plainly that it did not. Then it
# lists what of the run is still alive on the host (read only), writes the
# summary, and releases its bookings.
#
# Config: $GATE_DIR/config.sh sets FP256_BUNDLE, REBOUND_BUNDLE, MPMATH_TGZ
# (local files, the pins' bundles and mpmath 1.3.0), PY (the desktop's
# Python), TIMESHEET (timesheet.py), RX_HOST (ssh's name for
# nvidia-box), WIN_TEMP (the Windows temporary directory, which
# go.sh spells out as TMP and TEMP) and, optionally, GATE_REPO (the
# repository the summary reads check_gpu.py's legs from, at the commit),
# URGENT_DIR (where each new FAIL line goes to the lead as an urgent while
# the run goes on) and KNOWN_rx, KNOWN_wsl: a file of FAILs known before
# the run on that host, one 'LEG|CITE|TEXT' a line (gate_summary.py
# --known), copied into the run's directory at prepare. A known FAIL is
# marked, never hidden, and its urgent is still sent, titled as known only
# when every FAIL verdict in its log is a known one. The seam script is the
# tree's, hw/gpu/p1p2_seam.py beside this script: a SEAM the config still
# sets must be that file byte for byte, or prepare refuses. Its sha256 goes
# into the run's src/SHA256SUMS and launcher.log, the host's README
# (scripts_sha256) and the summary.

set -u
here=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
: "${GATE_DIR:?GATE_DIR names the directory of the gate}"
. "${GATE_CONFIG:-$GATE_DIR/config.sh}" || { echo "REFUSED: no config $GATE_DIR/config.sh"; exit 2; }
WHO=cft-REBOUND/G2
WSL_W=/root/cft-rebound-g2

now() { date '+%F %T %z'; }
KA=()
known_args() {   # KA: --known for each line of the run's known.txt
    KA=()
    local l
    [ -f "$1/src/known.txt" ] || return 0
    while IFS= read -r l || [ -n "$l" ]; do
        l=${l%$'\r'}
        case "$l" in ''|\#*) continue;; esac
        KA+=(--known "$l")
    done < "$1/src/known.txt"
}
mnt() { echo "$1" | sed 's#^/\([a-zA-Z]\)/#/mnt/\L\1/#'; }
winpath() { echo "$1" | sed 's#^/\([a-zA-Z]\)/#\U\1:/#'; }
rssh() { timeout -k 5 "${2:-60}" ssh -o BatchMode=yes -o ConnectTimeout=15 "$RX_HOST" "$1" < /dev/null; }
wslx() { MSYS_NO_PATHCONV=1 timeout -k 5 "${WSL_T:-60}" wsl.exe -d cft-gpu --exec "$@" < /dev/null; }

reachable() {   # reachable KIND: 0, or a sentence on stdout
    local out rc
    case "$1" in
    wsl) out=$(WSL_T=30 wslx true 2>&1); rc=$?
         [ $rc = 0 ] || { echo "WSL cft-gpu did not answer a trivial \`wsl.exe -d cft-gpu --exec true\` within 30 s (rc $rc${out:+: $out}) at $(now)"; return 1; };;
    rx)  out=$(rssh true 40 2>&1); rc=$?
         [ $rc = 0 ] || { echo "nvidia-box did not answer \`ssh $RX_HOST true\` within 40 s (rc $rc${out:+: $out}) at $(now)"; return 1; };;
    dry) ;;      # the launcher's own test, on this desktop
    *) echo "no such host kind: $1"; return 1;;
    esac
    return 0
}

cmd_bundles() {
    local C=${1:?commit} full d refs
    full=$(git -C "$here" rev-parse --verify "$C^{commit}") || exit 2
    d=$GATE_DIR/bundles/${full:0:12}
    mkdir -p "$d"
    refs=$(git -C "$here" for-each-ref --contains "$full" --format='%(refname)' refs/heads | head -20)
    [ -n "$refs" ] || { echo "REFUSED: no branch holds $full"; exit 2; }
    git -C "$here" bundle create "$d/cft-rebound.bundle" $refs 2>&1 | tail -1
    git -C "$here" bundle verify "$d/cft-rebound.bundle" > /dev/null 2>&1 || { echo "REFUSED: the bundle does not verify"; exit 2; }
    git -C "$here" bundle list-heads "$d/cft-rebound.bundle" > /dev/null
    cp -f "$FP256_BUNDLE" "$d/cft-fp256.bundle"
    cp -f "$REBOUND_BUNDLE" "$d/rebound.bundle"
    cp -f "$MPMATH_TGZ" "$d/mpmath-1.3.0-desktop.tgz"
    echo "$full" > "$d/COMMIT"
    (cd "$d" && sha256sum cft-rebound.bundle cft-fp256.bundle rebound.bundle mpmath-1.3.0-desktop.tgz)
    echo "bundles for $full in $d"
}

cmd_prepare() {
    local KIND=${1:?kind} C=${2:?commit} MODE=${3:?mode} UNTIL=${4:?until} PLAN=${5:-} full b RUN RD why
    full=$(git -C "$here" rev-parse --verify "$C^{commit}") || exit 2
    b=$GATE_DIR/bundles/${full:0:12}
    [ -f "$b/cft-rebound.bundle" ] || { echo "REFUSED: no bundles for $full (release_gate.sh bundles $full)"; exit 2; }
    case "$MODE" in gate|subset|control+gate|control+subset) ;; *) echo "REFUSED: mode $MODE"; exit 2;; esac
    case "$MODE" in *subset) [ -f "$PLAN" ] || { echo "REFUSED: a subset needs its plan"; exit 2; };; esac
    # the seam script is the tree's, beside this one; a SEAM the config still
    # sets must be that file byte for byte
    local seam=$here/p1p2_seam.py seam_sha
    [ -f "$seam" ] || { echo "REFUSED: no p1p2_seam.py beside this script: $seam"; exit 2; }
    seam_sha=$(sha256sum < "$seam" | cut -c1-64)
    if [ -n "${SEAM:-}" ] && [ "$(sha256sum < "$SEAM" 2>/dev/null | cut -c1-64)" != "$seam_sha" ]; then
        echo "REFUSED: config.sh's SEAM ($SEAM) is not the tree's p1p2_seam.py byte for byte (sha256 $seam_sha): unset SEAM, or make it the tree's"
        exit 2
    fi
    local END
    END=$(date -d "$UNTIL" '+%F %H:%M %z') || exit 2
    RUN=$KIND-${full:0:7}-$(date +%m%d-%H%M)
    RD=$GATE_DIR/runs/$RUN
    mkdir -p "$RD/src" "$RD/host"
    {
        echo "KIND=$KIND"; echo "COMMIT=$full"; echo "MODE=$MODE"; echo "END='$END'"; echo "RUN=$RUN"
    } > "$RD/params"
    echo "prepared: $(now)" > "$RD/launcher.log"
    local kv="KNOWN_$KIND" kf
    kf=${!kv:-}
    if [ -n "$kf" ]; then
        [ -f "$kf" ] || { echo "REFUSED: $kv names no file: $kf"; exit 2; }
        cp -f "$kf" "$RD/src/known.txt"
        known_args "$RD"
        echo "known: $(( ${#KA[@]} / 2 )) FAIL(s) known before the run, from $kf (src/known.txt)" >> "$RD/launcher.log"
    fi
    if ! why=$(reachable "$KIND"); then
        # a host that does not answer: refused by name, nothing booked, nothing waits
        {
            echo "run: $RUN"; echo "kind: $KIND"; echo "commit_asked: $full"; echo "mode: $MODE"; echo "booking_end: $END"
            echo "refused: the host is unreachable: $why"
        } > "$RD/host/README"
        echo "refused: $why" >> "$RD/launcher.log"
        "$PY" "$here/gate_summary.py" summary "$RD" --repo "${GATE_REPO:-$here/../..}" --out "$RD/summary.md" --no-control \
            ${KA[@]+"${KA[@]}"} > /dev/null
        echo "REFUSED: $why"; echo "summary: $RD/summary.md"
        exit 3
    fi
    echo "reachable: $KIND at $(now)" >> "$RD/launcher.log"
    cp -f "$b"/cft-rebound.bundle "$b"/cft-fp256.bundle "$b"/rebound.bundle "$b"/mpmath-1.3.0-desktop.tgz "$RD/src/"
    cp -f "$here/gate_host.sh" "$here/gate_summary.py" "$here/release_gate.sh" "$RD/src/"
    cp -f "$seam" "$RD/src/p1p2_seam.py"
    echo "seam: the tree's p1p2_seam.py, sha256 $seam_sha" >> "$RD/launcher.log"
    [ -n "$PLAN" ] && cp -f "$PLAN" "$RD/src/plan.txt"
    (cd "$RD/src" && sha256sum cft-rebound.bundle cft-fp256.bundle rebound.bundle mpmath-1.3.0-desktop.tgz \
        gate_host.sh gate_summary.py p1p2_seam.py > SHA256SUMS)
    # the bookings, from now to UNTIL
    local res
    case "$KIND" in
    rx) res="rx7600:exclusive nvidia-box:shared";;
    wsl) res="rtx5060ti:exclusive wsl-cft-gpu:exclusive desktop:shared";;
    dry) res="";;          # the launcher's own test books nothing
    esac
    : > "$RD/bookings"
    if [ -z "${GATE_NO_BOOK:-}" ]; then
        for r in $res; do
            local out id
            out=$("$PY" "$TIMESHEET" book "${r%%:*}" --mode "${r##*:}" --until "$(date -d "$UNTIL" '+%F %H:%M')" --who "$WHO" \
                  --why "G2 (round 6): the GPU release gate's $MODE at ${full:0:7} ($RUN); released when the run ends" 2>&1)
            id=$(echo "$out" | grep -o 'B[0-9]\{4,\}' | head -1)
            echo "book ${r%%:*}: $out" >> "$RD/launcher.log"
            [ -n "$id" ] || { echo "REFUSED: the booking of $r was not made: $out"; cmd_release "$RD"; exit 2; }
            echo "$id ${r%%:*}" >> "$RD/bookings"
        done
    fi
    cat > "$RD/go.sh" <<EOF
#!/bin/bash
# $RUN: started by PowerShell's Start-Process through Git's bash; the script's path is its only argument.
export TMP='$WIN_TEMP' TEMP='$WIN_TEMP'
export GATE_DIR='$GATE_DIR' GATE_CONFIG='${GATE_CONFIG:-$GATE_DIR/config.sh}' GATE_REPO='${GATE_REPO:-$(cd "$here/../.." && pwd)}'
export DRY_REPLAY='${DRY_REPLAY:-}'
exec bash '$RD/src/release_gate.sh' run '$RD' >> '$RD/launcher.out' 2>&1
EOF
    echo "prepared $RD"
    cat "$RD/bookings"
    echo "start it: Start-Process -FilePath \"C:\\Program Files\\Git\\bin\\bash.exe\" -ArgumentList \"$(winpath "$RD")/go.sh\" -WindowStyle Hidden -PassThru"
}

cmd_release() {
    local RD=$1 id r
    while read -r id r; do
        [ -n "$id" ] && echo "release $id ($r): $("$PY" "$TIMESHEET" release "$id" --who "$WHO" 2>&1 | tail -1)" >> "$RD/launcher.log"
    done < "$RD/bookings"
}

attach() {   # attach PID [HOST]: the run's pid on each booking
    local id r
    while read -r id r; do
        [ -n "$id" ] && echo "attach $id: $("$PY" "$TIMESHEET" attach "$id" --pid "$1" ${2:+--host "$2"} --who "$WHO" 2>&1 | tail -1)" >> "$RD/launcher.log"
    done < "$RD/bookings"
}

watch_fails() {   # each new FAIL line in the run's logs: an urgent to the lead at once
    # (any FAIL goes to the lead as an urgent at once, with its log).
    # control.log is left out: its one FAIL is the planted one, and the
    # summary holds it. URGENT_DIR unset: nothing is sent.
    [ -n "${URGENT_DIR:-}" ] || return 0
    local pat='^  FAIL |^RESULT: FAIL|^make: \*\*\*|^REFUSED' lines new f slug t
    case "$KIND" in
    rx) lines=$(rssh "cd $RW/runs/$RUN 2>/dev/null && grep -HnE '$pat' *.log 2>/dev/null | grep -v '^control\.log:'" 60);;
    *)  lines=$(cd "$RD/host" 2>/dev/null && grep -HnE "$pat" *.log 2>/dev/null | grep -v '^control\.log:');;
    esac
    [ -n "$lines" ] || return 0
    touch "$RD/fails.seen"
    new=$(printf '%s\n' "$lines" | grep -vxF -f "$RD/fails.seen")
    [ -n "$new" ] || return 0
    printf '%s\n' "$new" >> "$RD/fails.seen"
    # the FAILs known before the run (KNOWN_<kind>): each FAIL verdict in
    # each log of the batch, KNOWN or NOT KNOWN, by the summary's reader.
    # The urgent is sent either way; it is titled known only when every
    # FAIL verdict in its logs is a known one and nothing was refused.
    local kn="" kall=1 lg ko krc
    if [ ${#KA[@]} -gt 0 ]; then
        for lg in $(printf '%s\n' "$new" | cut -d: -f1 | sort -u); do
            rm -f "$RD/known-check.log"
            case "$KIND" in
            rx) rssh "cat $RW/runs/$RUN/$lg" 120 > "$RD/known-check.log" 2>/dev/null;;
            *)  cp -f "$RD/host/$lg" "$RD/known-check.log" 2>/dev/null;;
            esac
            ko=$("$PY" "$RD/src/gate_summary.py" known "$RD/known-check.log" "${KA[@]}" 2>&1); krc=$?
            [ $krc = 0 ] || kall=0
            kn+="$lg:"$'\n'"$ko"$'\n'
        done
        printf '%s\n' "$new" | grep -q '^[^:]*:[0-9]*:REFUSED' && kall=0
    else
        kall=0
    fi
    t=$(date '+%Y-%m-%d %H:%M')
    slug="fail-$KIND-${COMMIT:0:7}-$(date +%H%M%S)"
    f=$URGENT_DIR/urgent-G2-$slug.md
    {
        if [ $kall = 1 ]; then
            printf '## %s - G2: only a KNOWN FAIL (given before the run) in the GPU gate run %s (%s at %s)\n\nFor: lead\n\n' \
                "$t" "$RUN" "$KIND" "${COMMIT:0:12}"
        else
            printf '## %s - G2: a FAIL in the GPU gate run %s (%s at %s)\n\nFor: lead\n\n' "$t" "$RUN" "$KIND" "${COMMIT:0:12}"
        fi
        printf 'Mode %s. The new FAIL lines, file:line:text, as the run printed them:\n\n```\n%s\n```\n\n' "$MODE" "$(printf '%s\n' "$new" | cut -c1-400)"
        [ -n "$kn" ] && printf 'Each FAIL verdict in those logs, against the FAILs known before the run (src/known.txt; gate_summary.py known):\n\n```\n%s```\n\n' "$kn"
        printf 'The run goes on: a FAIL does not stop it. Its directory on the desktop: %s\n' "$RD"
        local lf ln a b pf="" pb=0
        printf '%s\n' "$new" | head -5 | while IFS=: read -r lf ln _; do
            # a line inside the block shown just before it is shown already
            [ "$lf" = "$pf" ] && [ "$ln" -le "$pb" ] && continue
            a=$(( ln > 5 ? ln - 5 : 1 )); b=$(( ln + 8 )); pf=$lf pb=$b
            printf '\n%s, lines %d to %d (the log grows as the run goes on):\n\n```\n' "$lf" "$a" "$b"
            case "$KIND" in
            rx) rssh "sed -n '${a},${b}p' $RW/runs/$RUN/$lf" 60 | cut -c1-300;;
            *)  sed -n "${a},${b}p" "$RD/host/$lf" | cut -c1-300;;
            esac
            printf '```\n'
        done
    } > "$f"
    echo "urgent: $f ($(printf '%s\n' "$new" | wc -l) new FAIL line(s)) at $(now)" >> "$RD/launcher.log"
}

host_stop() {   # host_stop SCOPE WHY: the run's own session on its host stopped, by gate_host.sh stop's rule
    # (only the session the run recorded at its start, while it is still the
    # run's; anything else is reported, never signalled). Its lines, and
    # plainly whether it stopped anything; exit 0 when it did, or when
    # nothing of the session was left (found with nothing left, or ended).
    # One call: a failed one is next tried by the give-up stop at END+20.
    local out rc said
    case "$KIND" in
    wsl) out=$(WSL_T=150 wslx bash "$(mnt "$RD")/src/gate_host.sh" stop "$WSL_W" "$RUN" "$1" "$2" 2>&1); rc=$?;;
    dry) out=$(bash "$RD/src/gate_host.sh" stop "$GATE_DIR/g2-dry-launch" "$RUN" "$1" "$2" 2>&1); rc=$?;;
    rx)  said=$(printf '%s' "$2" | tr -d "'")         # (no quote inside the remote shell's quotes)
         out=$(rssh "bash $RW/runs/$RUN/src/gate_host.sh stop $RW $RUN $1 '$said'" 150 2>&1); rc=$?;;
    esac
    case $rc in
    0) said="nothing of the run's session was left to stop (found with nothing of it left, or ended: its stop line says which)";;
    1) said="the run's own processes were signalled, as listed";;
    124|137) said="the call to the host timed out: NOTHING is known to have been stopped";;
    *) said="NOTHING was signalled: the run's processes are NOT known to be stopped";;
    esac
    printf '%s\n' "$out" | cut -c1-400 | sed 's/^/  /'
    echo "  gate_host.sh stop $1: rc $rc: $said ($(now))"
    case $rc in 0|1) return 0;; *) return 1;; esac
}

end_urgent() {   # a run whose summary is not a PASS: an urgent to the lead, with its verdict and reasons
    # (a setup that failed, a stop, a refusal can print no FAIL line for
    # watch_fails to find)
    [ -n "${URGENT_DIR:-}" ] || return 0
    local v f t
    v=$(sed -n '3s/^- [^:]*: //p' "$RD/summary.md" 2>/dev/null)
    case "$v" in PASS|"a named subset: every item run passed") return 0;; esac
    t=$(date '+%Y-%m-%d %H:%M')
    f=$URGENT_DIR/urgent-G2-end-$KIND-${COMMIT:0:7}-$(date +%H%M%S).md
    {
        printf '## %s - G2: the GPU gate run %s ended, %s (%s at %s)\n\nFor: lead\n\n' "$t" "$RUN" "${v:-with no summary}" \
            "$KIND" "${COMMIT:0:12}"
        printf 'Its summary: %s\n\nThe verdict and every reason, as the summary gives them:\n\n' "$RD/summary.md"
        awk '/^\*\*Verdict/ { p = 1 } p && /^$/ { exit } p' "$RD/summary.md" 2>/dev/null | cut -c1-600
        printf '\nThe end of the launcher log:\n\n```\n'
        tail -8 "$RD/launcher.log" | cut -c1-300
        printf '```\n'
    } > "$f"
    echo "urgent: $f (the run ended: ${v:-no summary}) at $(now)" >> "$RD/launcher.log"
}

cmd_run() {
    RD=${1:?rundir}
    . "$RD/params"
    known_args "$RD"
    local endt giveup rc=0
    endt=$(date -d "$END" +%s)
    giveup=$(( endt + 1200 ))
    echo "desktop_start: $(now)" >> "$RD/launcher.log"
    if ! why=$(reachable "$KIND"); then
        echo "refused: $why" >> "$RD/launcher.log"
        echo "refused: the host is unreachable at the launch: $why" >> "$RD/host/README"
        rc=3
    elif [ "$KIND" = wsl ] || [ "$KIND" = dry ]; then
        local M; M=$(mnt "$RD")
        "$PY" -u "$RD/src/gate_summary.py" clock --dir "$RD/host" --out "$RD/clock.txt" --stop "$RD/clock.stop" &
        local poller=$!
        if [ "$KIND" = wsl ]; then
            MSYS_NO_PATHCONV=1 wsl.exe -d cft-gpu --exec bash "$M/src/gate_host.sh" session "$WSL_W" wsl "$COMMIT" "$RUN" "$END" \
                "$MODE" "$M/src" "$M/host" "$M/src/plan.txt" < /dev/null > "$RD/wsl.out" 2>&1 &
        else
            # the launcher's own test: the host half here, its GPU commands replays
            # of kept logs (gate_host.sh's dry kind; DRY_REPLAY holds them)
            mkdir -p "$GATE_DIR/g2-dry-launch/replay" "$GATE_DIR/g2-dry-launch/shim" \
                && cp -f "${DRY_REPLAY:?}"/* "$GATE_DIR/g2-dry-launch/replay/"
            printf '#!/bin/sh\nexec "%s" "$@"\n' "$PY" > "$GATE_DIR/g2-dry-launch/shim/python3"   # python3 is $PY here
            PATH=$GATE_DIR/g2-dry-launch/shim:$PATH bash "$RD/src/gate_host.sh" session "$GATE_DIR/g2-dry-launch" dry "$COMMIT" "$RUN" "$END" \
                "$MODE" "$RD/src" "$RD/host" "$RD/src/plan.txt" < /dev/null > "$RD/wsl.out" 2>&1 &
        fi
        local p=$!
        sleep 2
        local wp; wp=$(cat /proc/$p/winpid 2>/dev/null)
        echo "$KIND: msys pid $p, windows pid $wp, from $(now)" >> "$RD/launcher.log"
        [ -n "$wp" ] && attach "$wp"
        # the run's stop by the desktop's clock, 10 minutes before the booking
        # ends: WSL's own clocks run slow (the host's timeout stays, a second stop)
        local stopat=$(( endt - 600 )) stopped=0
        echo "the stop by the desktop's clock: at $(date -d @$stopat '+%F %T %z'), if the run is still going" >> "$RD/launcher.log"
        while kill -0 $p 2>/dev/null; do
            if [ $stopped = 0 ] && [ "$(date +%s)" -ge $stopat ]; then
                stopped=1
                echo "stop: the desktop's clock is at 10 minutes before the booking's end, $(now), and the run is still going: its own session asked to stop, once (gate_host.sh stop, scope run; its rc below)" >> "$RD/launcher.log"
                host_stop run "the desktop clock: 10 minutes before the booking ends" >> "$RD/launcher.log" 2>&1
            fi
            if [ "$(date +%s)" -gt $giveup ]; then
                echo "gave up: wsl.exe had not returned 20 minutes after the booking's end, $(now): the run's whole session asked to stop, once (gate_host.sh stop, scope all; its rc below), then wsl.exe killed here" >> "$RD/launcher.log"
                host_stop all "the launcher gave up, 20 minutes after the booking ends" >> "$RD/launcher.log" 2>&1 \
                    || echo "  the run's session was NOT stopped: its processes in the VM are NOT known to be stopped" >> "$RD/launcher.log"
                kill $p 2>/dev/null; taskkill //F //PID "$wp" > /dev/null 2>&1
                rc=4
                break
            fi
            watch_fails
            sleep 20
        done
        wait $p; local wrc=$?
        [ $rc = 0 ] && rc=$wrc
        echo "desktop_end: $(now); $KIND's call rc $wrc" >> "$RD/launcher.log"
        touch "$RD/clock.stop"; wait $poller
        watch_fails
        [ "$KIND" = wsl ] && echo "after: $(WSL_T=60 wslx ps -eo pid,args 2>&1 | grep -F "$WSL_W/" | grep -v -F ' ps -eo' | cut -c1-160 | tr '\n' ';' ) (WSL processes of the run, by ps from the desktop at $(now); empty is none)" >> "$RD/launcher.log"
    else
        local RS out p
        RW=$(rssh 'echo $HOME' 30)
        case "$RW" in /*) RW=$RW/cft-rebound-g2;; *) RW=; echo "refused: nvidia-box did not say its home directory" >> "$RD/launcher.log"; rc=3;; esac
        RS=$RW/runs/$RUN/src
        [ $rc = 0 ] && { rssh "mkdir -p $RS" 30 || { echo "refused: mkdir on nvidia-box failed" >> "$RD/launcher.log"; rc=3; }; }
        if [ $rc = 0 ]; then
            # about 74 MB of bundles; MEASURED 2026-12-07 07:49: 0.21 MB/s to
            # nvidia-box, so about 6 minutes. 40 minutes before it is refused.
            local cs; cs=$(date +%s)
            if timeout 2400 scp -q -o BatchMode=yes -o ConnectTimeout=15 "$RD"/src/* "$RX_HOST:$RS/"; then
                echo "copied to nvidia-box: $(du -sk "$RD/src" | cut -f1) KiB in $(( $(date +%s) - cs )) s, $(now)" >> "$RD/launcher.log"
            else
                echo "refused: the copy to nvidia-box failed after $(( $(date +%s) - cs )) s" >> "$RD/launcher.log"; rc=3
            fi
        fi
        if [ $rc = 0 ]; then
            p=$(rssh "setsid nohup bash $RS/gate_host.sh session $RW rx $COMMIT $RUN '$END' $MODE $RS - $RS/plan.txt > /dev/null 2>&1 < /dev/null & echo \$!" 30)
            echo "nvidia-box: the session started, pid $p, at $(now)" >> "$RD/launcher.log"
            [ -n "$p" ] && attach "$p" nvidia-box
            local last="" n=0
            while :; do
                sleep $(( n < 6 ? 60 : 300 )); n=$((n + 1))
                last=$(rssh "tail -n 1 $RW/runs/$RUN/README" 60 2>/dev/null)
                watch_fails
                case "$last" in "G2 DONE"*) break;; esac
                if [ "$(date +%s)" -gt $giveup ]; then
                    echo "gave up: no G2 DONE from nvidia-box 20 minutes after the booking's end, $(now) (last README line: $last): the run's whole session asked to stop, once (gate_host.sh stop, scope all; its rc below)" >> "$RD/launcher.log"
                    host_stop all "the launcher gave up, 20 minutes after the booking ends" >> "$RD/launcher.log" 2>&1 \
                        || echo "  the run's session was NOT stopped: its processes on nvidia-box are NOT known to be stopped" >> "$RD/launcher.log"
                    rc=4; break
                fi
            done
            echo "desktop_end: $(now); nvidia-box: $last" >> "$RD/launcher.log"
            rssh "cd $RW/runs/$RUN && tar --exclude=./src --exclude=./seam -cf - . && true" 600 | tar -C "$RD/host" -xf - \
                || echo "the collection from nvidia-box failed at $(now)" >> "$RD/launcher.log"
            mkdir -p "$RD/host/seam"
            rssh "cd $RW/runs/$RUN/seam 2>/dev/null && tar -cf - *.log" 120 2>/dev/null | tar -C "$RD/host/seam" -xf - 2>/dev/null
            echo "after: $(rssh "ps -eo pid,args | grep -F '$RW/' | grep -v -e grep -e 'ps -eo'" 60 | cut -c1-160 | tr '\n' ';') (nvidia-box processes of the run, by ps at $(now); empty is none)" >> "$RD/launcher.log"
            case "$last" in "G2 DONE rc=0 "*) ;; *) [ $rc = 0 ] && rc=1;; esac
        fi
    fi
    "$PY" "$RD/src/gate_summary.py" summary "$RD" --repo "${GATE_REPO:-$here/../..}" --out "$RD/summary.md" \
        ${KA[@]+"${KA[@]}"} > /dev/null 2>&1
    echo "summary: $RD/summary.md ($(head -1 "$RD/summary.md" 2>/dev/null)) at $(now)" >> "$RD/launcher.log"
    end_urgent
    cmd_release "$RD"
    echo "launcher done rc $rc $(now)" >> "$RD/launcher.log"
    exit $rc
}

cmd_status() {
    local RD=${1:?rundir}
    . "$RD/params"
    tail -5 "$RD/launcher.log"
    if [ "$KIND" = wsl ]; then
        tail -3 "$RD/host/README" 2>/dev/null
        grep -E '^  (ok  |FAIL) [a-z_0-9]+ \(|^check_gpu: [0-9]|^RESULT' "$RD/host/check-gpu.log" 2>/dev/null | cut -c1-140 | tail -4
    else
        rssh "tail -n 3 ~/cft-rebound-g2/runs/$RUN/README; grep -hE '^  (ok  |FAIL) [a-z_0-9]+ \(|^check_gpu: [0-9]|^RESULT' ~/cft-rebound-g2/runs/$RUN/*.log 2>/dev/null | cut -c1-140 | tail -4" 30
    fi
}

case "${1:-}" in
bundles) shift; cmd_bundles "$@";;
prepare) shift; cmd_prepare "$@";;
run) shift; cmd_run "$@";;
status) shift; cmd_status "$@";;
summary) shift; "$PY" "$here/gate_summary.py" summary "$@" --repo "${GATE_REPO:-$here/../..}";;
*) sed -n '2,50p' "$0"; exit 2;;
esac
