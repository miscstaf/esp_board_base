#!/usr/bin/env bash
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 3 ]] || { echo 'Usage: bash tests/host/https-resilience.sh PORT PROFILE [MAX_GAP_US]' >&2; exit 2; }
    exec timeout --kill-after=5s 180s bash "$0" --worker "$@"
fi
shift
port=$1 profile=$2 max_gap=${3:-150000}
[[ $profile =~ ^[a-z0-9_-]+$ && $max_gap =~ ^[1-9][0-9]*$ ]] || exit 2
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile"
run_dir=$(mktemp -d "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile/$(date -u +%Y%m%dT%H%M%SZ)-tls-resilience-XXXXXX")
source "$project_root/tests/host/session.sh"
cleanup() {
    local status=$?
    printf 'exit_status=%s\n' "$status" >> "$run_dir/run.txt"
    if (( status )); then echo 'HTTPS resilience: FAIL (see captures; normal automatic Wi-Fi retry remains enabled)' | tee -a "$run_dir/result.txt"; fi
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
printf 'profile=%s\nport=%s\nmode=https-resilience\nmax_gap_us=%s\n' "$profile" "$port" "$max_gap" > "$run_dir/run.txt"
echo "Captures: $run_dir"
openSerial
waitIdle baseline
httpsPassed
startProgress
runs=$(number 'HTTPS status:' runs)
runHttps duplicate-requests nnnnnnnnnnnn
(( $(number 'HTTPS status:' runs) == runs + 1 ))
completed=$(number 'HTTPS status:' runs)
capture duplicate-drain 3
report after-duplicates
checkProgress
[[ $(number 'HTTPS status:' runs) == "$completed" ]]
httpsPassed
echo 'HTTPS-03: PASS (twelve busy-time requests produce exactly one run; no deferred duplicates)' | tee -a "$run_dir/result.txt"
losses=$(number 'Wi-Fi link:' losses)
errors=$(number 'HTTPS status:' errors)
sendCommands n
capture active-start 0.5
sendCommands r
capture active-report 0.2
active_report="$run_dir/active-report.report.log"
# Prove the request reached a TLS stage before interrupting it. A queued
# request or a completed result is not an in-flight interruption test.
grep -Eq '^HTTPS status: ready=1 pending=1 ' "$active_report"
grep -Eq '^HTTPS note: Checking (verified HTTPS|expired certificate)' "$active_report"
sendCommands l
capture interrupted-request 2
recovered=0
for ((attempt=0; attempt<15; ++attempt)); do
    report "interruption-result-$attempt"
    checkProgress
    if grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file" &&
       grep -Eq '^HTTPS status: ready=1 pending=0 .*result=FAIL' "$report_file" &&
       (( $(number 'Wi-Fi link:' losses) > losses && $(number 'HTTPS status:' errors) > errors )); then
        recovered=1; break
    fi
done
(( recovered == 1 )) || { echo 'No bounded TLS failure and automatic Wi-Fi recovery observed' >&2; exit 1; }
expected_errors=$(number 'HTTPS status:' errors)
runHttps recovered-request
checkProgress
[[ $(number 'HTTPS status:' errors) == "$expected_errors" ]]
sendCommands mv
capture recovered-integrity-ui
grep -q '^Heap integrity: PASS' "$run_dir/recovered-integrity-ui.log"
grep -q '^LVGL self-check: PASS' "$run_dir/recovered-integrity-ui.log"
report final
checkProgress
httpsPassed
echo 'HTTPS-04: PASS (interrupted TLS fails, station automatically rejoins, fresh verified request and UI/integrity pass)' | tee -a "$run_dir/result.txt"
echo 'HTTPS resilience: PASS (intentional TLS error retained in cumulative counter)' | tee -a "$run_dir/result.txt"
