#!/usr/bin/env bash
# Exercise real HTTP failure paths without uploading or resetting the board.
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 3 ]] || {
        echo 'Usage: bash tests/host/backend-recovery.sh PORT PROFILE [MAX_GAP_US]' >&2
        exit 2
    }
    exec timeout --kill-after=15s 240s bash "$0" --worker "$@"
fi
shift
port=$1
profile=$2
max_gap=${3:-150000}
backend_port=${BACKEND_PORT:-8080}
unit=esp-board-backend.service
[[ $profile =~ ^[a-z0-9_-]+$ && $max_gap =~ ^[1-9][0-9]*$ && $backend_port =~ ^[1-9][0-9]{0,4}$ ]] || exit 2
(( backend_port > 0 && backend_port < 65536 )) || exit 2
[[ -c $port && -r $port && -w $port ]] || { echo 'Serial device unavailable' >&2; exit 1; }
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$project_root/tests/host/serial.sh"
python="$project_root/.venv/bin/python"
endpoint="http://127.0.0.1:$backend_port/api/state"
[[ -x $python ]] || { echo 'Project Python environment required' >&2; exit 1; }
# Only take over the normal test service belonging to this project.
systemctl --user is-active --quiet "$unit"
service_command=$(systemctl --user show "$unit" --property=ExecStart --value)
[[ $service_command == *"$project_root/examples/backend/server.py --bind 0.0.0.0 --port $backend_port ;"* ]] || {
    echo "Start this project's normal esp-board-backend service first (see example guide)." >&2
    exit 1
}
results_root=${TEST_RESULTS_DIR:-"$project_root/.test-results"}
mkdir -p -- "$results_root/$profile"
run_dir=$(mktemp -d "$results_root/$profile/$(date -u +%Y%m%dT%H%M%SZ)-recovery-XXXXXX")
printf 'profile=%s\nport=%s\nmode=backend-recovery\nmax_gap_us=%s\nbackend_port=%s\n' \
    "$profile" "$port" "$max_gap" "$backend_port" > "$run_dir/run.txt"
echo "Captures: $run_dir"
dirty=0
original=
start_server() {
    local mode_args=()
    if [[ $1 != normal ]]; then mode_args=(--mode "$1"); fi
    systemd-run --user --quiet --unit=esp-board-backend --collect \
        --property="WorkingDirectory=$project_root" \
        "$python" "$project_root/examples/backend/server.py" \
        --bind 0.0.0.0 --port "$backend_port" "${mode_args[@]}"
}
stop_server() {
    if ! systemctl --user show "$unit" --property=LoadState --value 2>/dev/null | grep -qx loaded; then
        return 0
    fi
    systemctl --user stop "$unit" || return
    # --collect removes the stopped transient unit; wait before recreating it.
    for ((attempt=0; attempt<20; ++attempt)); do
        if ! systemctl --user show "$unit" --property=LoadState --value 2>/dev/null | grep -qx loaded; then
            return 0
        fi
        sleep 0.1
    done
    echo 'Transient backend unit did not unload' >&2
    return 1
}
restore_server() {
    stop_server || return
    start_server normal || return
    local body
    [[ $original == 1 ]] && body='{"enabled":true}' || body='{"enabled":false}'
    for ((attempt=0; attempt<20; ++attempt)); do
        if curl --fail --silent --max-time 2 -X PUT -H 'Content-Type: application/json' \
            --data "$body" "$endpoint" > "$run_dir/restored-server.json"; then
            dirty=0
            return 0
        fi
        sleep 0.2
    done
    echo 'FAIL: could not restore normal backend and original enabled state' >&2
    return 1
}
cleanup() {
    local status=$?
    trap - EXIT INT TERM
    if (( dirty )); then
        echo 'Restoring normal backend after interrupted/failed check.' >&2
        restore_server || status=1
    fi
    printf 'exit_status=%s\n' "$status" >> "$run_dir/run.txt"
    if (( status )); then echo 'BACKEND-03: FAIL (see captures)' >> "$run_dir/result.txt"; fi
    exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
exec 3<> "$port"
flock -n 3 || { echo 'Serial device is busy with another host test' >&2; exit 1; }
stty 115200 raw -echo -hupcl -crtscts <&3
capture() {
    local status=0
    timeout --kill-after=1s 3s cat <&3 > "$run_dir/$1.log" || status=$?
    [[ $status == 0 || $status == 124 ]]
    awk -f "$project_root/tests/host/latest-report.awk" "$run_dir/$1.log" > "$run_dir/$1.report.log"
}
report() {
    sendCommands r
    capture "$1"
    report_file="$run_dir/$1.report.log"
    bash "$project_root/tests/host/check-report.sh" "$report_file" "$profile" > /dev/null
}
field() {
    # Scope fields to a named report line; reject missing/duplicated values.
    awk -v prefix="$1" -v key="$2" '$0 ~ "^" prefix {for(i=1;i<=NF;i++) if(index($i,key "=")==1) {v=$i; sub("^" key "=", "",v); gsub(/;|\r/,"",v); print v}}' "$report_file"
}
progress() {
    [[ $(sed -n 's/^Session: //p' "$report_file") == "$session" ]]
    local iterations gap
    iterations=$(field 'Loop timing:' iterations)
    gap=$(field 'Loop timing:' gap)
    (( iterations > previous_iterations && gap < max_gap )) || {
        echo 'FAIL: reset, stalled loop, or loop gap above threshold' >&2; return 1;
    }
    previous_iterations=$iterations
    grep -Eq '^Wi-Fi status: ready=1 state=connected connected=1 ' "$report_file"
}
sleep 1
report baseline
grep -Eq '^Backend status: ready=1 online=1 valid=1 ' "$report_file"
original=$(field 'Backend state:' enabled)
[[ $original == 0 || $original == 1 ]]
[[ $original == 1 ]] && original_word=true || original_word=false
curl --fail --silent --max-time 3 "$endpoint" > "$run_dir/original-server.json"
grep -Eq "\"enabled\": *$original_word" "$run_dir/original-server.json"
session=$(sed -n 's/^Session: //p' "$report_file")
previous_iterations=$(field 'Loop timing:' iterations)
(( $(field 'Loop timing:' gap) < max_gap )) || { echo 'Baseline loop gap exceeds threshold' >&2; exit 1; }
for mode in unavailable invalid-json oversized http-error; do
    retained=$(sed -n 's/^Backend state: \(.*\) age=.*$/\1/p' "$report_file")
    errors_before=$(field 'Backend status:' errors)
    gets_before=$(field 'Backend status:' gets)
    dirty=1
    stop_server
    if [[ $mode != unavailable ]]; then start_server "$mode"; fi
    # Let the normal periodic GET encounter the fault, without explicit refresh.
    sleep 5
    sendCommands v
    capture "$mode-ui"
    grep -q '^LVGL self-check: PASS' "$run_dir/$mode-ui.log"
    report "$mode"
    progress
    grep -Eq '^Backend status: ready=1 online=0 valid=1 ' "$report_file"
    [[ $(field 'Backend status:' command_pending) == 0 ]]
    [[ $(sed -n 's/^Backend state: \(.*\) age=.*$/\1/p' "$report_file") == "$retained" ]]
    (( $(field 'Backend status:' errors) > errors_before ))
    (( $(field 'Backend state:' age) >= 2 ))
    status=$(field 'Backend status:' http)
    case $mode in
        unavailable) (( status < 0 )) ;;
        invalid-json|oversized) [[ $status == 200 ]] ;;
        http-error) [[ $status == 503 ]] ;;
    esac
    # No explicit refresh or command goes to the MCU: recovery must be automatic.
    restore_server
    sleep 3
    report "$mode-recovered"
    progress
    grep -Eq '^Backend status: ready=1 online=1 valid=1 .*http=200 ' "$report_file"
    [[ $(field 'Backend state:' enabled) == "$original" ]]
    (( $(field 'Backend status:' gets) > gets_before ))
    echo "$mode: PASS (retained state, progressing loop, injected UI events, automatic recovery)" | tee -a "$run_dir/result.txt"
done
echo 'BACKEND-03: PASS (normal server and original enabled state restored; physical touch remains separate)' | tee -a "$run_dir/result.txt"
