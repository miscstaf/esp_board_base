#!/usr/bin/env bash
# Driver/data-path checks only: physical LED colors, hearing and mic response
# must be confirmed afterwards. No PCM or credentials are captured.
set -euo pipefail
if [[ ${1:-} != --worker ]]; then
    [[ $# -ge 2 && $# -le 3 ]] || { echo 'Usage: bash tests/host/peripherals.sh PORT PROFILE [rgb|speaker|mic|all]'; exit 2; }
    exec timeout --kill-after=3s 90s bash "$0" --worker "$@"
fi
shift
port=$1 profile=$2 mode=${3:-all} max_gap=150000
[[ $profile =~ ^[a-z0-9_-]+$ && $mode =~ ^(rgb|speaker|mic|all)$ ]] || exit 2
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile"
run_dir=$(mktemp -d "${TEST_RESULTS_DIR:-$project_root/.test-results}/$profile/$(date -u +%Y%m%dT%H%M%SZ)-peripherals-XXXXXX")
source "$project_root/tests/host/session.sh"
cleanup() {
    local status=$?
    trap - EXIT INT TERM
    if [[ ${serial_open:-0} == 1 ]]; then sendCommands 5 || true; fi
    printf 'exit_status=%s\n' "$status" >> "$run_dir/run.txt"
    exit "$status"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
printf 'profile=%s\nport=%s\nmode=%s\n' "$profile" "$port" "$mode" > "$run_dir/run.txt"
echo "Captures: $run_dir"
openSerial
serial_open=1
report baseline
grep -q '^Peripheral suite: RGB and ES8311 speaker/microphone' "$report_file"
startProgress
touch_before=$(number 'Touch counts:' errors)
audio_errors=$(number 'Audio status:' errors)
rgb_errors=$(number 'RGB status:' errors)
if [[ $mode == rgb || $mode == all ]]; then
    before=$(number 'RGB status:' completed)
    sendCommands 1
    capture rgb-start 1
    for ((attempt=0; attempt<4; ++attempt)); do
        report "rgb-result-$attempt"
        checkProgress
        if (( $(number 'RGB status:' completed) > before )); then break; fi
    done
    (( $(number 'RGB status:' completed) > before ))
    grep -Eq '^RGB status: supported=1 ready=1 running=0 .*color=off ' "$report_file"
    [[ $(number 'RGB status:' errors) == "$rgb_errors" ]]
    echo 'RGB-01 transport: PASS (sequence completed and off; visual colors still need confirmation)' | tee -a "$run_dir/result.txt"
fi
if [[ $mode == speaker || $mode == all ]]; then
    before=$(number 'Audio status:' tones)
    sendCommands 2
    capture speaker-start 1
    for ((attempt=0; attempt<4; ++attempt)); do
        report "speaker-result-$attempt"
        checkProgress
        if (( $(number 'Audio status:' tones) > before )) && [[ $(number 'Audio status:' pending) == 0 ]]; then break; fi
    done
    (( $(number 'Audio status:' tones) > before && $(number 'Audio checks:' tx_bytes) > 0 ))
    grep -Eq '^Audio checks: codec=1 id=0x8311 tx=1 ' "$report_file"
    grep -Eq '^Audio status: .*pending=0 .*amplifier=0' "$report_file"
    [[ $(number 'Audio status:' errors) == "$audio_errors" ]]
    echo 'AUDIO-01 transport: PASS (codec readback, PCM sent, amplifier off; audibility still needs confirmation)' | tee -a "$run_dir/result.txt"
fi
if [[ $mode == mic || $mode == all ]]; then
    before=$(number 'Audio status:' recordings)
    # First prove early Stop cancels capture without counting it as a complete
    # recording, and that another run can allocate/release the channels again.
    sendCommands 3
    capture mic-cancel-start 1
    sendCommands 5
    capture mic-cancel-stop 1
    report mic-cancel-result
    grep -Eq '^Audio status: .*pending=0 .*amplifier=0' "$report_file"
    [[ $(number 'Audio status:' recordings) == "$before" && $(number 'Audio status:' errors) == "$audio_errors" ]]
    checkProgress
    sendCommands 3
    capture mic-start 1
    sendCommands v  # Exercise UI allocations/events while the codec streams.
    capture mic-ui 1
    grep -q '^LVGL self-check: PASS' "$run_dir/mic-ui.log"
    for ((attempt=0; attempt<6; ++attempt)); do
        report "mic-result-$attempt"
        checkProgress
        if (( $(number 'Audio status:' recordings) > before )) && [[ $(number 'Audio status:' pending) == 0 ]]; then break; fi
    done
    (( $(number 'Audio status:' recordings) > before && $(number 'Mic level:' max_rms) > 0 ))
    grep -Eq '^Audio checks: codec=1 id=0x8311 .*rx=1 .*rx_bytes=640000 ' "$report_file"
    grep -Eq '^Mic level: frames=160000 ' "$report_file"
    grep -Eq '^Audio status: .*pending=0 .*amplifier=0' "$report_file"
    [[ $(number 'Audio status:' errors) == "$audio_errors" ]]
    echo 'AUDIO-02 transport: PASS (10 s nonconstant samples, live metrics/UI; response to speech still needs confirmation)' | tee -a "$run_dir/result.txt"
fi
[[ $(number 'Touch counts:' errors) == "$touch_before" ]]
report final
checkProgress
echo 'Shared I2C and UI progress: PASS (same boot, no new touch errors, bounded loop)' | tee -a "$run_dir/result.txt"
