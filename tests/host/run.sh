#!/usr/bin/env bash
# Linux host tests for the versioned hardware suite. No uploads or resets.
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 4 ]] || {
        echo 'Usage: bash tests/host/run.sh PORT PROFILE [report|usb-backpressure|ui|wifi-scan|wifi-link|wifi-storage|wifi-resume|serial-echo|backend|backend-protocol|https] [MAX_GAP_US]' >&2
        exit 2
    }
    # Bound opening the TTY, writing, sleeps and captures together.
    exec timeout --kill-after=2s 60s bash "$0" --worker "$@"
fi
shift
port=$1
profile=$2
mode=${3:-report}
max_gap=${4:-150000}
[[ $profile =~ ^[a-z0-9_-]+$ ]] || { echo 'Invalid board profile' >&2; exit 2; }
case $mode in report|usb-backpressure|ui|wifi-scan|wifi-link|wifi-storage|wifi-resume|serial-echo|backend|backend-protocol|https) ;; *) echo 'Unknown test mode' >&2; exit 2 ;; esac
[[ $max_gap =~ ^[1-9][0-9]*$ ]] || { echo 'MAX_GAP_US must be positive' >&2; exit 2; }
[[ -c $port && -r $port && -w $port ]] || {
    echo "Serial device unavailable or permission denied: $port" >&2
    exit 1
}
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$project_root/tests/host/serial.sh"
results_root=${TEST_RESULTS_DIR:-"$project_root/.test-results"}
mkdir -p -- "$results_root/$profile"
run_dir=$(mktemp -d "$results_root/$profile/$(date -u +%Y%m%dT%H%M%SZ)-XXXXXX")
trap 'status=$?; printf "exit_status=%s\n" "$status" >> "$run_dir/run.txt"' EXIT
printf 'profile=%s\nport=%s\nmode=%s\nmax_gap_us=%s\n' "$profile" "$port" "$mode" "$max_gap" > "$run_dir/run.txt"
echo "Captures: $run_dir"
# One descriptor throughout: reopening/toggling a monitor can reset the MCU
# and erase the very timing history this test is trying to inspect.
exec 3<> "$port"
flock -n 3 || { echo 'Serial device is busy with another host test' >&2; exit 1; }
stty 115200 raw -echo -hupcl -crtscts <&3
capture() {
    local status=0
    timeout --kill-after=1s 3s cat <&3 > "$run_dir/$1.log" || status=$?
    [[ $status == 0 || $status == 124 ]]
    awk -f "$project_root/tests/host/latest-report.awk" "$run_dir/$1.log" > "$run_dir/$1.report.log"
}
sleep 1
sendCommands r
capture baseline
bash "$project_root/tests/host/check-report.sh" "$run_dir/baseline.log" "$profile"
if [[ $mode == report ]]; then
    echo 'Report check: PASS' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == wifi-resume ]]; then
    before="$run_dir/baseline.report.log"
    grep -Eq '^Wi-Fi status: .*connected=1 ' "$before"
    selected_source=$(sed -n 's/^Wi-Fi storage: .*using_saved=\([01]\).*$/\1/p' "$before")
    session=$(sed -n 's/^Session: //p' "$before")
    attempts=$(sed -n 's/^Wi-Fi link: .*attempts=\([0-9]*\).*$/\1/p' "$before")
    restore_needed=1
    trap 'status=$?; if (( restore_needed )); then sendCommands q || true; fi; printf "exit_status=%s\n" "$status" >> "$run_dir/run.txt"' EXIT
    sendCommands o
    capture stopped
    sleep 7
    sendCommands r
    capture stopped-report
    report="$run_dir/stopped-report.report.log"
    grep -Eq '^Wi-Fi status: ready=1 state=offline connected=0 ' "$report"
    [[ $(sed -n 's/^Wi-Fi link: .*attempts=\([0-9]*\).*$/\1/p' "$report") == "$attempts" ]]
    sendCommands q
    for ((attempt=0; attempt<10; ++attempt)); do
        capture "resume-wait-$attempt"
        sendCommands r
        capture "resume-result-$attempt"
        report="$run_dir/resume-result-$attempt.report.log"
        if grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report"; then
            [[ $(sed -n 's/^Session: //p' "$report") == "$session" ]]
            [[ $(sed -n 's/^Wi-Fi storage: .*using_saved=\([01]\).*$/\1/p' "$report") == "$selected_source" ]]
            restore_needed=0
            echo 'WIFI-05 selected-network resume: PASS (Stop pauses attempts; q rejoins with same saved/default source)' | tee "$run_dir/result.txt"
            exit 0
        fi
    done
    echo 'WIFI-05 selected-network resume: FAIL (see captures; resume requested in cleanup)' | tee "$run_dir/result.txt"
    exit 1
fi
if [[ $mode == serial-echo ]]; then
    before="$run_dir/baseline.report.log"
    grep -Eq '^Wi-Fi status: .*connected=1 ' "$before"
    # Replay diagnostic text exactly as a host with local echo could return it.
    cat "$before" >&3
    capture echoed-report
    sendCommands r
    capture after-echo
    after="$run_dir/after-echo.report.log"
    bash "$project_root/tests/host/check-report.sh" "$after" "$profile"
    [[ $(sed -n 's/^Session: //p' "$before") == $(sed -n 's/^Session: //p' "$after") ]]
    grep -Eq '^Wi-Fi status: .*connected=1 ' "$after"
    for prefix in 'Wi-Fi storage:' 'Wi-Fi status:' 'LVGL checks:'; do
        [[ $(grep "^$prefix" "$before") == $(grep "^$prefix" "$after") ]]
    done
    for key in attempts joins losses; do
        [[ $(sed -n "s/^Wi-Fi link: .*$key=\([0-9]*\).*$/\1/p" "$before") == \
           $(sed -n "s/^Wi-Fi link: .*$key=\([0-9]*\).*$/\1/p" "$after") ]]
    done
    echo 'USB-02 echoed-report check: PASS (no scan/UI/storage/reconnect commands; same boot and Wi-Fi retained)' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == wifi-storage ]]; then
    before=$(sed -n 's/^Wi-Fi storage: .*checks=\([0-9]*\).*$/\1/p' "$run_dir/baseline.report.log")
    [[ -n $before ]] || { echo 'FAIL: persistent Wi-Fi firmware required'; exit 1; }
    session=$(sed -n 's/^Session: //p' "$run_dir/baseline.report.log")
    sendCommands z
    capture storage-request
    for ((attempt=0; attempt<4; ++attempt)); do
        sendCommands r
        capture "storage-result-$attempt"
        report="$run_dir/storage-result-$attempt.report.log"
        after=$(sed -n 's/^Wi-Fi storage: .*checks=\([0-9]*\).*$/\1/p' "$report")
        if [[ -n $after ]] && (( after > before )); then
            bash "$project_root/tests/host/check-report.sh" "$report" "$profile"
            [[ $(sed -n 's/^Session: //p' "$report") == "$session" ]]
            grep -Eq '^Wi-Fi storage: ready=1 .*result=PASS' "$report"
            echo 'WIFI-06 storage check: PASS (NVS save/reopen/replace/forget in isolated test namespace; reboot check remains manual)' | tee "$run_dir/result.txt"
            exit 0
        fi
    done
    echo 'WIFI-06 storage check: FAIL (no completed storage check)' | tee "$run_dir/result.txt"
    exit 1
fi
if [[ $mode == ui ]]; then
    sendCommands v
    capture ui-self-check
    bash "$project_root/tests/host/check-report.sh" "$run_dir/ui-self-check.log" "$profile"
    if ! grep -q '^LVGL self-check: PASS' "$run_dir/ui-self-check.log"; then
        echo 'UI-01 injected-event check: FAIL (see capture)' | tee "$run_dir/result.txt"
        exit 1
    fi
    echo 'UI-01 injected-event check: PASS (physical touch check still required)' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == wifi-link ]]; then
    if ! grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$run_dir/baseline.report.log" ||
       ! grep -Eq '^Wi-Fi link: ip=[1-9][0-9]*\.' "$run_dir/baseline.report.log"; then
        echo 'WIFI-02 link check: FAIL (connect using the touchscreen first)' | tee "$run_dir/result.txt"
        exit 1
    fi
    echo 'WIFI-02 link check: PASS (association and IP; internet/backend not tested)' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == backend-protocol ]]; then
    grep -q '^Backend status: ready=1 ' "$run_dir/baseline.report.log" || { echo 'FAIL: backend application required'; exit 1; }
    sendCommands h
    capture backend-protocol
    grep -q '^Backend protocol check: PASS' "$run_dir/backend-protocol.log" || { echo 'FAIL: backend JSON parser check'; exit 1; }
    echo 'Backend protocol check: PASS (injected JSON; no network round trip)' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == https ]]; then
    baseline="$run_dir/baseline.report.log"
    grep -Eq '^HTTPS status: ready=1 ' "$baseline" || { echo 'FAIL: HTTPS application required'; exit 1; }
    grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$baseline" || { echo 'FAIL: connected Wi-Fi required'; exit 1; }
    # First let any automatic startup run finish, then demand a fresh repeat.
    for ((attempt=0; attempt<12; ++attempt)); do
        if grep -Eq '^HTTPS status: ready=1 pending=0 ' "$baseline"; then break; fi
        sendCommands r
        capture "https-startup-$attempt"
        baseline="$run_dir/https-startup-$attempt.report.log"
    done
    grep -Eq '^HTTPS status: ready=1 pending=0 ' "$baseline" || { echo 'FAIL: startup HTTPS run did not finish'; exit 1; }
    before=$(sed -n 's/^HTTPS status: .*runs=\([0-9]*\).*$/\1/p' "$baseline")
    session=$(sed -n 's/^Session: //p' "$baseline")
    iterations=$(sed -n 's/^Loop timing: .*iterations=\([0-9]*\).*$/\1/p' "$baseline")
    sendCommands n
    capture https-request
    for ((attempt=0; attempt<12; ++attempt)); do
        sendCommands r
        capture "https-result-$attempt"
        report="$run_dir/https-result-$attempt.report.log"
        after=$(sed -n 's/^HTTPS status: .*runs=\([0-9]*\).*$/\1/p' "$report")
        if [[ -n $after ]] && (( after > before )) && grep -Eq '^HTTPS status: ready=1 pending=0 .*result=(PASS|FAIL)' "$report"; then
            bash "$project_root/tests/host/check-report.sh" "$report" "$profile"
            if ! grep -Eq '^HTTPS status: .*result=PASS' "$report" ||
               ! grep -Eq '^HTTPS checks: clock=1 dns=1 verified=1 http=200 bytes=[1-9][0-9]* expired_rejected=1 tls_error=0 reject_error=-9984 ' "$report" ||
               ! grep -Eq '^HTTPS checks: .* date_checked=1 ' "$report"; then
                echo 'HTTPS-01/02: FAIL (completed run did not pass all certificate/HTTP checks; see report)' | tee "$run_dir/result.txt"
                exit 1
            fi
            [[ $(sed -n 's/^Session: //p' "$report") == "$session" ]]
            after_iterations=$(sed -n 's/^Loop timing: .*iterations=\([0-9]*\).*$/\1/p' "$report")
            gap=$(sed -n 's/^Loop timing: maximum gap=\([0-9]*\).*$/\1/p' "$report")
            (( after_iterations > iterations && gap < max_gap ))
            echo 'HTTPS-01/02: PASS (new verified GET, expired certificate rejected, same session and progressing loop)' | tee "$run_dir/result.txt"
            exit 0
        fi
    done
    echo 'HTTPS-01/02: FAIL (no completed fresh run; see captures)' | tee "$run_dir/result.txt"
    exit 1
fi
if [[ $mode == backend ]]; then
    report="$run_dir/baseline.report.log"
    grep -Eq '^Backend status: ready=1 online=1 valid=1 ' "$report" || {
        echo 'BACKEND-01: FAIL (connect Wi-Fi and start the LAN backend first)' | tee "$run_dir/result.txt"; exit 1;
    }
    before_gets=$(sed -n 's/^Backend status: .*gets=\([0-9]*\).*$/\1/p' "$report")
    original=$(sed -n 's/^Backend state: enabled=\([01]\).*$/\1/p' "$report")
    [[ -n $before_gets && -n $original ]] || { echo 'FAIL: missing backend counters'; exit 1; }
    sendCommands hg
    capture backend-protocol
    grep -q '^Backend protocol check: PASS' "$run_dir/backend-protocol.log" || { echo 'FAIL: backend JSON parser check'; exit 1; }
    sendCommands r
    capture backend-get
    report="$run_dir/backend-get.report.log"
    bash "$project_root/tests/host/check-report.sh" "$report" "$profile"
    after_gets=$(sed -n 's/^Backend status: .*gets=\([0-9]*\).*$/\1/p' "$report")
    [[ -n $after_gets ]] && (( after_gets > before_gets )) || { echo 'FAIL: no new GET response'; exit 1; }
    # Explicit desired states make retries idempotent. Retain the original state.
    restore_needed=1
    # The normal EXIT status is preserved below; on failure restoration is best effort.
    trap 'status=$?; if [[ ${restore_needed:-0} == 1 ]]; then if [[ $original == 1 ]]; then sendCommands j; else sendCommands k; fi; fi; printf "exit_status=%s\n" "$status" >> "$run_dir/run.txt"' EXIT
    step=0
    for desired in 1 0 "$original"; do
        step=$((step + 1))
        before_puts=$(sed -n 's/^Backend status: .*puts=\([0-9]*\).*$/\1/p' "$report")
        [[ $desired == 1 ]] && command=j || command=k
        confirmed=0
        # A periodic GET can briefly make the API busy. Retry the same desired
        # state once; the overall host deadline still bounds the entire run.
        for attempt in 1 2; do
            sendCommands "$command"
            capture "backend-put-$step-$attempt-request"
            sendCommands r
            capture "backend-put-$step-$attempt-result"
            report="$run_dir/backend-put-$step-$attempt-result.report.log"
            bash "$project_root/tests/host/check-report.sh" "$report" "$profile"
            after_puts=$(sed -n 's/^Backend status: .*puts=\([0-9]*\).*$/\1/p' "$report")
            if grep -Eq "^Backend state: enabled=$desired " "$report" && [[ -n $after_puts ]] && (( after_puts > before_puts )); then
                confirmed=1; break
            fi
        done
        [[ $confirmed == 1 ]] || {
            echo 'BACKEND-02: FAIL (command not confirmed; restoration requested)' | tee "$run_dir/result.txt"; exit 1;
        }
    done
    restore_needed=0
    echo 'BACKEND-01/02: PASS (new GET, JSON parser, confirmed ON/OFF, original state restored)' | tee "$run_dir/result.txt"
    exit 0
fi
if [[ $mode == wifi-scan ]]; then
    before=$(sed -n 's/^Wi-Fi status: .*scan_runs=\([0-9]*\).*$/\1/p' "$run_dir/baseline.report.log" | tail -1)
    [[ -n $before ]] || { echo 'FAIL: Wi-Fi-capable firmware required' >&2; exit 1; }
    sendCommands s
    capture scan-progress
    for ((attempt = 1; attempt <= 3; ++attempt)); do
        sendCommands r
        capture "after-scan-$attempt"
        log="$run_dir/after-scan-$attempt.report.log"
        after=$(sed -n 's/^Wi-Fi status: .*scanning=0 scan_runs=\([0-9]*\).*$/\1/p' "$log" | tail -1)
        if [[ -n $after ]] && (( after > before )); then
            bash "$project_root/tests/host/check-report.sh" "$log" "$profile"
            if grep -Eq '^Wi-Fi status: .*networks=[1-9][0-9]* ' "$log"; then
                echo 'WIFI-01 scan check: PASS (received access-point advertisements)' | tee "$run_dir/result.txt"
                exit 0
            fi
            echo 'WIFI-01 scan check: INCONCLUSIVE (scan completed but no networks received)' | tee "$run_dir/result.txt"
            exit 1
        fi
    done
    echo 'WIFI-01 scan check: FAIL (scan did not complete; see captures)' | tee "$run_dir/result.txt"
    exit 1
fi
# Saturate output while withholding reads, preserving the original regression.
for ((request = 0; request < 100; ++request)); do sendCommands r; done
sleep 20
capture recovery
sendCommands r
capture after-pressure
bash "$project_root/tests/host/check-report.sh" "$run_dir/after-pressure.log" "$profile"
awk -v limit="$max_gap" '
    { sub(/\r$/, "") }
    /^Session:/ {
        if (FILENAME == ARGV[1]) before = $2; else after = $2;
    }
    /Loop timing: maximum gap=/ {
        gap = $0; sub(/^.*maximum gap=/, "", gap); sub(/ us;.*$/, "", gap);
        count = $0; sub(/^.*iterations=/, "", count);
        if (FILENAME == ARGV[1]) baseline_count = count + 0;
        else { seen = 1; final_count = count + 0; if (gap + 0 > worst) worst = gap + 0; }
    }
    END {
        if (!seen || before == "" || after != before || final_count <= baseline_count) {
            print "FAIL: missing progress or board reset during USB test"; exit 1;
        }
        printf "Maximum loop gap: %d us; limit: %d us\n", worst, limit;
        if (worst >= limit) { print "FAIL: loop gap exceeds limit"; exit 1; }
        print "USB-01 stalled-reader check: PASS";
    }
' "$run_dir/baseline.log" "$run_dir/after-pressure.log" > "$run_dir/result.txt"
cat "$run_dir/result.txt"
