#!/usr/bin/env bash
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 6 ]] || { echo 'Usage: bash tests/host/stability.sh PORT PROFILE [SECONDS=1800] [INTERVAL=60] [MAX_GAP_US=150000] [HEAP_LOSS_BUDGET=8192]' >&2; exit 2; }
    duration=${3:-1800}
    [[ $duration =~ ^[1-9][0-9]{0,5}$ ]] || exit 2
    exec timeout --kill-after=5s "$((duration + 180))s" bash "$0" --worker "$@"
fi
shift
port=$1 profile=$2 duration=${3:-1800} interval=${4:-60} max_gap=${5:-150000} heap_budget=${6:-8192}
[[ $profile =~ ^[a-z0-9_-]+$ && $duration =~ ^[1-9][0-9]{0,5}$ && $interval =~ ^[1-9][0-9]{0,4}$ && $max_gap =~ ^[1-9][0-9]*$ && $heap_budget =~ ^[0-9]+$ ]] || exit 2
(( duration >= 60 && interval >= 30 && interval <= duration )) || { echo 'Duration >= 60; interval >= 30 and <= duration required' >&2; exit 2; }
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile"
run_dir=$(mktemp -d "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile/$(date -u +%Y%m%dT%H%M%SZ)-soak-XXXXXX")
source "$project_root/tests/host/session.sh"
cleanup() {
    local status=$?
    printf 'exit_status=%s\n' "$status" >> "$run_dir/run.txt"
    if (( status )); then echo 'Stability check: FAIL (see captures)' | tee -a "$run_dir/result.txt"; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
printf 'profile=%s\nport=%s\nmode=stability\nduration_seconds=%s\ninterval_seconds=%s\nmax_gap_us=%s\nheap_loss_budget_bytes=%s\n' \
    "$profile" "$port" "$duration" "$interval" "$max_gap" "$heap_budget" > "$run_dir/run.txt"
echo "Captures: $run_dir"
openSerial
runHttps warmup
startProgress
baseline_free=$(number 'Internal heap:' free)
baseline_largest=$(number 'Internal heap:' block)
baseline_psram=$(number 'PSRAM:' free)
baseline_losses=$(number 'Wi-Fi link:' losses)
baseline_errors=$(number 'HTTPS status:' errors)
baseline_passes=$(number 'HTTPS status:' passes)
min_free=$baseline_free min_largest=$baseline_largest min_psram=$baseline_psram
printf 'elapsed_seconds,iterations,handlers,internal_free,largest_block,psram_free,https_runs,https_passes,https_errors,wifi_losses,max_gap_us\n' > "$run_dir/samples.csv"
record() {
    local free largest psram
    free=$(number 'Internal heap:' free)
    largest=$(number 'Internal heap:' block)
    psram=$(number 'PSRAM:' free)
    (( free >= baseline_free - heap_budget && largest >= baseline_largest - heap_budget && psram >= baseline_psram - heap_budget )) || {
        echo 'Retained heap/PSRAM loss exceeds declared budget' >&2; return 1;
    }
    (( free < min_free )) && min_free=$free
    (( largest < min_largest )) && min_largest=$largest
    (( psram < min_psram )) && min_psram=$psram
    [[ $(number 'HTTPS status:' errors) == "$baseline_errors" ]]
    [[ $(number 'Wi-Fi link:' losses) == "$baseline_losses" ]]
    grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"
    printf '%s,%s,%s,%s,%s,%s,%s,%s,%s,%s,%s\n' "$elapsed" "$previous_iterations" "$previous_handlers" \
        "$free" "$largest" "$psram" "$(number 'HTTPS status:' runs)" "$(number 'HTTPS status:' passes)" \
        "$(number 'HTTPS status:' errors)" "$(number 'Wi-Fi link:' losses)" "$(number 'Loop timing:' gap)" >> "$run_dir/samples.csv"
}
started=$SECONDS
elapsed=0
record
round=0
while (( SECONDS - started < duration )); do
    round=$((round + 1))
    next=$((round * interval))
    (( next > duration )) && next=$duration
    wait_seconds=$((next - (SECONDS - started)))
    if (( wait_seconds > 0 )); then capture "idle-$round" "$wait_seconds"; fi
    runHttps "round-$round"
    sendCommands mv
    capture "round-$round-integrity-ui"
    grep -q '^Heap integrity: PASS' "$run_dir/round-$round-integrity-ui.log"
    grep -q '^LVGL self-check: PASS' "$run_dir/round-$round-integrity-ui.log"
    report "round-$round-final"
    checkProgress
    elapsed=$((SECONDS - started))
    record
    printf 'Stability progress: %s/%s s; round=%s; heap=%s; largest=%s; max_gap=%s us\n' \
        "$elapsed" "$duration" "$round" "$(number 'Internal heap:' free)" "$(number 'Internal heap:' block)" "$(number 'Loop timing:' gap)"
done
(( $(number 'HTTPS status:' passes) > baseline_passes ))
printf 'Stability check: PASS (%s s, %s repeated HTTPS/UI/integrity rounds; same session; no new Wi-Fi/TLS/touch errors)\nMinimum idle free=%s; largest=%s; PSRAM=%s; loss budget=%s bytes\n' \
    "$elapsed" "$round" "$min_free" "$min_largest" "$min_psram" "$heap_budget" | tee "$run_dir/result.txt"
if (( duration >= 1800 )); then
    echo 'SOAK-01 automated portion: PASS (physical interaction remains separate)' | tee -a "$run_dir/result.txt"
else
    echo 'SOAK-01 full 30-minute duration: NOT RUN (short validation only)' | tee -a "$run_dir/result.txt"
fi
