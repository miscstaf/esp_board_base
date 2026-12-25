#!/usr/bin/env bash
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 3 ]] || { echo 'Usage: bash tests/host/network-recovery.sh PORT PROFILE [MAX_GAP_US]' >&2; exit 2; }
    exec timeout --kill-after=5s 240s bash "$0" --worker "$@"
fi
shift
port=$1 profile=$2 max_gap=${3:-150000}
[[ $profile =~ ^[a-z0-9_-]+$ && $max_gap =~ ^[1-9][0-9]*$ ]] || exit 2
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile"
run_dir=$(mktemp -d "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile/$(date -u +%Y%m%dT%H%M%SZ)-network-XXXXXX")
source "$project_root/tests/host/session.sh"
restore_needed=0
cleanup() {
    local status=$?
    trap - EXIT INT TERM
    if (( restore_needed )); then sendCommands q || true; fi
    printf 'exit_status=%s\n' "$status" >> "$run_dir/run.txt"
    if (( status )); then echo 'Unattended network checks: FAIL (see captures; selected network resumed if needed)' | tee -a "$run_dir/result.txt"; fi
    exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
printf 'profile=%s\nport=%s\nmode=network-recovery\nmax_gap_us=%s\n' "$profile" "$port" "$max_gap" > "$run_dir/run.txt"
echo "Captures: $run_dir"
openSerial
waitIdle baseline
httpsPassed
grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"
selected_source=$(number 'Wi-Fi storage:' using_saved)
startProgress
# Force the clock to the unset epoch in the worker, then require a fresh SNTP
# time update before both positive/negative TLS checks can pass.
runHttps fresh-clock f
grep -Eq '^HTTPS clock: .*reset=1 ntp_sync=1' "$report_file"
checkProgress
echo 'TIME-01: PASS (clock cleared, fresh SNTP and verified TLS)' | tee -a "$run_dir/result.txt"
losses=$(number 'Wi-Fi link:' losses)
joins=$(number 'Wi-Fi link:' joins)
sendCommands l
capture link-drop 2
saw_offline=0
for ((attempt=0; attempt<12; ++attempt)); do
    report "link-recovery-$attempt"
    checkProgress
    if grep -Eq '^Wi-Fi status: .*connected=0 ' "$report_file"; then saw_offline=1; fi
    if grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file" &&
       (( $(number 'Wi-Fi link:' losses) > losses && $(number 'Wi-Fi link:' joins) > joins )); then break; fi
done
(( saw_offline == 1 && $(number 'Wi-Fi link:' losses) > losses && $(number 'Wi-Fi link:' joins) > joins ))
grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"
runHttps after-link-recovery
checkProgress
echo 'WIFI-04: PASS (actual link drop, automatic timed rejoin and working HTTPS)' | tee -a "$run_dir/result.txt"
# Stop must stop retries. Resume the same network, preserving saved overrides.
sendCommands o
restore_needed=1
capture explicit-disconnect 2
report disconnected-baseline
attempts_before=$(number 'Wi-Fi link:' attempts)
grep -Eq '^Wi-Fi status: ready=1 state=offline connected=0 ' "$report_file"
capture disconnected-wait 7
report disconnected-final
checkProgress
grep -Eq '^Wi-Fi status: ready=1 state=offline connected=0 ' "$report_file"
[[ $(number 'Wi-Fi link:' attempts) == "$attempts_before" ]]
sendCommands q
for ((attempt=0; attempt<12; ++attempt)); do
    report "selected-network-rejoin-$attempt"
    if grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"; then break; fi
done
grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"
restore_needed=0
[[ $(number 'Wi-Fi storage:' using_saved) == "$selected_source" ]]
runHttps after-explicit-reconnect
checkProgress
echo 'WIFI-05: PASS (Stop halts retries; selected network resumes; HTTPS restored)' | tee -a "$run_dir/result.txt"
sendCommands mtvh
capture integrity-ui-protocol
grep -q '^Heap integrity: PASS' "$run_dir/integrity-ui-protocol.log"
grep -q '^PSRAM test: PASS' "$run_dir/integrity-ui-protocol.log"
grep -q '^LVGL self-check: PASS' "$run_dir/integrity-ui-protocol.log"
grep -q '^Backend protocol check: PASS' "$run_dir/integrity-ui-protocol.log"
report final
checkProgress
echo 'MEM-02 / UI-01 / backend parser: PASS (allocator integrity, PSRAM patterns, injected events, JSON fixtures)' | tee -a "$run_dir/result.txt"
echo 'Unattended network checks: PASS (router/AP outage and physical interaction remain separate)' | tee -a "$run_dir/result.txt"
