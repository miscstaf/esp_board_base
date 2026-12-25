#!/usr/bin/env bash
# Offline regressions for snapshot parsing and completed HTTPS results.
set -euo pipefail
source "$(dirname -- "${BASH_SOURCE[0]}")/session.sh"
mkdir -p "$project_root/.test-results/host-self-test"
work_dir=$(mktemp -d "$project_root/.test-results/host-self-test/session-XXXXXX")
cat > "$work_dir/pass.log" <<'REPORT'
Session: 0123abcd
Internal heap: free=134060, minimum=76320, largest block=49140 bytes
HTTPS status: ready=1 pending=0 runs=2 passes=2 errors=0 result=PASS
HTTPS checks: clock=1 dns=1 verified=1 http=200 bytes=1938 expired_rejected=1 tls_error=0 reject_error=-9984 duration=2858 ms date_checked=1 expired_date=1
Internal heap: free=100000, minimum=70000, largest block=30000 bytes
REPORT
report_file="$work_dir/pass.log"
[[ $(number 'Internal heap:' free) == 134060 && $(number 'Internal heap:' block) == 49140 ]]
[[ $(bootSession) == 0123abcd ]]
httpsPassed
if number 'Missing line:' missing > /dev/null 2>&1; then echo 'Missing field incorrectly accepted' >&2; exit 1; fi
sed 's/free=134060/free=invalid/' "$work_dir/pass.log" > "$work_dir/nonnumeric.log"
report_file="$work_dir/nonnumeric.log"
if number 'Internal heap:' free > /dev/null 2>&1; then echo 'Nonnumeric field incorrectly accepted' >&2; exit 1; fi
for replacement in 'pending=0|pending=1' 'result=PASS|result=RUNNING' \
    'expired_rejected=1|expired_rejected=0' 'date_checked=1|date_checked=0' \
    'http=200|http=-1' 'reject_error=-9984|reject_error=-1'; do
    sed "s/${replacement%%|*}/${replacement#*|}/" "$work_dir/pass.log" > "$work_dir/fail.log"
    report_file="$work_dir/fail.log"
    if httpsPassed; then echo "Invalid HTTPS result accepted: $replacement" >&2; exit 1; fi
done
echo 'Serial session fixtures: PASS (stable heap sample, missing fields, pending results and certificate failures)'
