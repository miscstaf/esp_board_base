#!/usr/bin/env bash
# Offline fixtures validate the host checker, never the physical hardware.
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "$project_root/.test-results/host-self-test"
work_dir=$(mktemp -d "$project_root/.test-results/host-self-test/run-XXXXXX")
checker="$project_root/tests/host/check-report.sh"
cat > "$work_dir/pass.log" <<'REPORT'
Board: fixture
Build: hardware-suite-v1 (offline fixture)
Session: 0123abcd
Flash size check: PASS
PSRAM size check: PASS
Last 64 KiB PSRAM test: PASS
Touch: ready=1 valid=1 pressed=0
Display status: ready=1 width=240 height=320 canvas=PASS
REPORT
bash "$checker" "$work_dir/pass.log" fixture > /dev/null
sed 's/$/\r/' "$work_dir/pass.log" > "$work_dir/crlf.log"
bash "$checker" "$work_dir/crlf.log" fixture > /dev/null
sed -e 's/Last 64 KiB PSRAM test: PASS/Last 64 KiB PSRAM test: SKIP/' \
    -e 's/Touch: ready=1 valid=1 pressed=0/Touch: SKIP (absent)/' \
    -e 's/canvas=PASS/canvas=SKIP/' "$work_dir/pass.log" > "$work_dir/skips.log"
bash "$checker" "$work_dir/skips.log" fixture > /dev/null
reject() {
    if bash "$checker" "$1" "$2" > /dev/null 2>&1; then
        echo "FAIL: checker incorrectly accepted $1 as $2" >&2; exit 1
    fi
}
reject "$work_dir/pass.log" another_board
for replacement in 'Flash size check: PASS|Flash size check: FAIL' \
                   'PSRAM size check: PASS|PSRAM size check: FAIL' \
                   'PSRAM test: PASS|PSRAM test: FAIL' \
                   'valid=1|valid=0' 'canvas=PASS|canvas=FAIL' \
                   'ready=1 width|ready=0 width' \
                   'hardware-suite-v1|old-firmware'; do
    sed "s/${replacement%%|*}/${replacement#*|}/" "$work_dir/pass.log" > "$work_dir/fail.log"
    reject "$work_dir/fail.log" fixture
done
: > "$work_dir/empty.log"
reject "$work_dir/empty.log" fixture
sed 's/hardware-suite-v1/hardware-suite-v2-lvgl/' "$work_dir/pass.log" > "$work_dir/lvgl.log"
reject "$work_dir/lvgl.log" fixture
printf 'LVGL status: ready=1 active=1 page=0 count=0 buffer=11520 bytes\n' >> "$work_dir/lvgl.log"
reject "$work_dir/lvgl.log" fixture
printf 'LVGL timing: handlers=100 max_handler=60000 us flushes=14 max_flush=4000 us\n' >> "$work_dir/lvgl.log"
bash "$checker" "$work_dir/lvgl.log" fixture > /dev/null
sed 's/LVGL status: ready=1/LVGL status: ready=0/' "$work_dir/lvgl.log" > "$work_dir/lvgl-fail.log"
reject "$work_dir/lvgl-fail.log" fixture
sed 's/hardware-suite-v2-lvgl/hardware-suite-v3-wifi/' "$work_dir/lvgl.log" > "$work_dir/wifi.log"
reject "$work_dir/wifi.log" fixture
printf 'Wi-Fi status: ready=1 state=offline connected=0 scanning=0 scan_runs=1 networks=3 scan_errors=0\n' >> "$work_dir/wifi.log"
bash "$checker" "$work_dir/wifi.log" fixture > /dev/null
sed 's/Wi-Fi status: ready=1/Wi-Fi status: ready=0/' "$work_dir/wifi.log" > "$work_dir/wifi-fail.log"
reject "$work_dir/wifi-fail.log" fixture
sed 's/hardware-suite-v3-wifi/hardware-suite-v4-keyboard/' "$work_dir/wifi.log" > "$work_dir/keyboard.log"
bash "$checker" "$work_dir/keyboard.log" fixture > /dev/null
sed 's/Wi-Fi status: ready=1/Wi-Fi status: ready=0/' "$work_dir/keyboard.log" > "$work_dir/keyboard-fail.log"
reject "$work_dir/keyboard-fail.log" fixture
sed 's/hardware-suite-v4-keyboard/hardware-suite-v5-backend/' "$work_dir/keyboard.log" > "$work_dir/backend.log"
reject "$work_dir/backend.log" fixture
printf 'Backend status: ready=1 online=0 valid=0 pending=0 http=0 gets=0 puts=0 errors=0\nWi-Fi defaults: pre-flashed; runtime overrides last until reset.\n' >> "$work_dir/backend.log"
bash "$checker" "$work_dir/backend.log" fixture > /dev/null
sed 's/Wi-Fi defaults: pre-flashed;/Wi-Fi defaults: device-stored;/' "$work_dir/backend.log" > "$work_dir/backend-stored.log"
bash "$checker" "$work_dir/backend-stored.log" fixture > /dev/null
sed 's/Backend status: ready=1/Backend status: ready=0/' "$work_dir/backend.log" > "$work_dir/backend-fail.log"
reject "$work_dir/backend-fail.log" fixture
sed 's/hardware-suite-v5-backend/hardware-suite-v6-https/' "$work_dir/backend.log" > "$work_dir/https.log"
reject "$work_dir/https.log" fixture
printf 'HTTPS status: ready=1 pending=0 runs=0 passes=0 errors=0 result=NOT_RUN\nHTTPS clock: epoch=0; trust=ISRG-Root-X1; verify=required\n' >> "$work_dir/https.log"
bash "$checker" "$work_dir/https.log" fixture > /dev/null
sed 's/HTTPS status: ready=1/HTTPS status: ready=0/' "$work_dir/https.log" > "$work_dir/https-fail.log"
reject "$work_dir/https-fail.log" fixture
sed 's/verify=required/verify=disabled/' "$work_dir/https.log" > "$work_dir/https-insecure.log"
reject "$work_dir/https-insecure.log" fixture
{
    echo '=== fixture hardware diagnostics ==='
    cat "$work_dir/wifi.log"
    echo '=== fixture hardware diagnostics ==='
    cat "$work_dir/wifi-fail.log"
} > "$work_dir/stale-pass.log"
reject "$work_dir/stale-pass.log" fixture
{
    echo '=== fixture hardware diagnostics ==='
    cat "$work_dir/wifi-fail.log"
    echo '=== fixture hardware diagnostics ==='
    cat "$work_dir/wifi.log"
} > "$work_dir/latest-pass.log"
bash "$checker" "$work_dir/latest-pass.log" fixture > /dev/null
printf '\n=== fixture hardware diagnostics ===\nBoard: fixture\n' >> "$work_dir/latest-pass.log"
reject "$work_dir/latest-pass.log" fixture
echo 'Host report checker fixtures: PASS (valid, CRLF, skips and failure cases)'
