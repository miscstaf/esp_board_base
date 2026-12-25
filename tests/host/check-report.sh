#!/usr/bin/env bash
# Validate an existing capture; never opens a device or uploads firmware.
set -euo pipefail
[[ $# == 2 ]] || { echo "Usage: bash tests/host/check-report.sh LOG BOARD_PROFILE" >&2; exit 2; }
capture=$1
profile=$2
script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
report=$(awk -f "$script_dir/latest-report.awk" "$capture")
require() {
    if ! grep -Eq "$1" <<< "$report"; then
        echo "FAIL: missing $2 in $capture" >&2
        exit 1
    fi
}
[[ $profile =~ ^[a-z0-9_-]+$ ]] || { echo 'Invalid board profile' >&2; exit 2; }
require "^Board: $profile"$'\r?''$' 'matching board profile'
require '^Build: hardware-suite-v(1|2-lvgl|3-wifi|4-keyboard|5-backend|6-https) ' 'known suite build ID'
require '^Session: [0-9a-f]{8}' 'boot session ID'
require '^Flash size check: PASS' 'flash size check'
require '^PSRAM size check: PASS' 'PSRAM size check'
require '^Last 64 KiB PSRAM test: (PASS|SKIP)' 'PSRAM allocation result'
require '^Touch: (ready=1 valid=1|SKIP)' 'touch read or explicit unsupported capability'
require '^Display status: ready=1 .*canvas=(PASS|SKIP)' 'display and canvas initialization'
if grep -Eq '^Build: hardware-suite-v(2-lvgl|3-wifi|4-keyboard|5-backend|6-https) ' <<< "$report"; then
    require '^LVGL status: ready=1 ' 'LVGL initialization'
    require '^LVGL timing: handlers=[1-9][0-9]* .*flushes=[1-9][0-9]* ' 'LVGL handler and drawing progress'
fi
if grep -Eq '^Build: hardware-suite-v(3-wifi|4-keyboard|5-backend|6-https) ' <<< "$report"; then
    require '^Wi-Fi status: ready=1 ' 'Wi-Fi worker initialization'
fi
if grep -Eq '^Build: hardware-suite-v(5-backend|6-https) ' <<< "$report"; then
    require '^Backend status: ready=1 ' 'backend worker initialization'
    require '^Wi-Fi defaults: (pre-flashed|device-stored);' 'Wi-Fi credential policy'
fi
if grep -Eq '^Build: hardware-suite-v6-https ' <<< "$report"; then
    require '^HTTPS status: ready=1 ' 'HTTPS worker initialization'
    require '^HTTPS clock: .*trust=ISRG-Root-X1; verify=required' 'HTTPS certificate verification configuration'
fi
echo 'MEM-01 / DISP-01 / TOUCH-01 serial checks: PASS (visual checks still required)'
