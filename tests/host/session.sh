#!/usr/bin/env bash
# Shared serial helpers for unattended diagnostics. Source after setting port,
# profile, max_gap and run_dir. Only the calling process owns descriptor 3.
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
source "$project_root/tests/host/serial.sh"
capture() {
    local status=0
    timeout --kill-after=1s "${2:-3}s" cat <&3 > "$run_dir/$1.log" || status=$?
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
    # Heartbeats can follow a report and repeat heap lines. Use the first
    # matching line from the newest report, never mix a later heartbeat into it.
    awk -v prefix="$1" -v key="$2" '$0 ~ "^" prefix {
        for(i=1;i<=NF;i++) if(index($i,key "=")==1) {
            v=$i; sub("^" key "=", "",v); gsub(/[,;\r]/,"",v); print v; exit
        }
        exit
    }' "$report_file"
}
number() {
    local value
    value=$(field "$1" "$2")
    [[ $value =~ ^[0-9]+$ ]] || { echo "Missing numeric $1 $2" >&2; return 1; }
    printf '%s' "$value"
}
bootSession() { sed -n 's/^Session: //p' "$report_file"; }
httpsPassed() {
    grep -Eq '^HTTPS status: ready=1 pending=0 .*result=PASS' "$report_file" &&
    grep -Eq '^HTTPS checks: clock=1 dns=1 verified=1 http=200 bytes=[1-9][0-9]* expired_rejected=1 tls_error=0 reject_error=-9984 ' "$report_file" &&
    grep -Eq '^HTTPS checks: .* date_checked=1 ' "$report_file"
}
waitIdle() {
    for ((idle_attempt=0; idle_attempt<15; ++idle_attempt)); do
        report "$1-idle-$idle_attempt"
        if grep -Eq '^HTTPS status: ready=1 pending=0 .*result=(PASS|FAIL)' "$report_file"; then return 0; fi
    done
    echo 'HTTPS worker did not become idle' >&2
    return 1
}
runHttps() {
    local label=$1 command=${2:-n} before after
    waitIdle "$label"
    before=$(number 'HTTPS status:' runs)
    sendCommands "$command"
    capture "$label-request" 2
    for ((https_attempt=0; https_attempt<15; ++https_attempt)); do
        report "$label-result-$https_attempt"
        after=$(number 'HTTPS status:' runs)
        if (( after > before )) && grep -Eq '^HTTPS status: ready=1 pending=0 .*result=(PASS|FAIL)' "$report_file"; then
            httpsPassed || { echo "HTTPS check failed: $label" >&2; return 1; }
            return 0
        fi
    done
    echo "No completed fresh HTTPS run: $label" >&2
    return 1
}
startProgress() {
    session=$(bootSession)
    previous_iterations=$(number 'Loop timing:' iterations)
    previous_handlers=$(number 'LVGL timing:' handlers)
    touch_errors=$(number 'Touch counts:' errors)
    (( $(number 'Loop timing:' gap) < max_gap ))
}
checkProgress() {
    local iterations handlers
    [[ $(bootSession) == "$session" ]] || { echo 'Board reset during test' >&2; return 1; }
    iterations=$(number 'Loop timing:' iterations)
    handlers=$(number 'LVGL timing:' handlers)
    (( iterations > previous_iterations && handlers > previous_handlers )) || { echo 'Loop/UI handlers stopped advancing' >&2; return 1; }
    (( $(number 'Loop timing:' gap) < max_gap )) || { echo 'Maximum loop gap exceeds board threshold' >&2; return 1; }
    [[ $(number 'Touch counts:' errors) == "$touch_errors" ]] || { echo 'New touch I2C error' >&2; return 1; }
    previous_iterations=$iterations
    previous_handlers=$handlers
}
openSerial() {
    [[ -c $port && -r $port && -w $port ]] || { echo 'Serial device unavailable' >&2; return 1; }
    exec 3<> "$port"
    flock -n 3 || { echo 'Another unattended test owns this serial device' >&2; return 1; }
    stty 115200 raw -echo -hupcl -crtscts <&3
    capture startup-drain 1
}
