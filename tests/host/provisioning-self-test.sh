#!/usr/bin/env bash
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
work="$project_root/.test-results/provisioning-fixtures"
mkdir -p "$work"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    -I "$project_root/shared/secrets/include" -I "$project_root/shared/connectivity/include" \
    "$project_root/tools/provisioning/provision.cpp" -o "$work/provision"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    -I "$project_root/shared/secrets/include" \
    "$project_root/tests/host/provisioning-self-test.cpp" -lutil -o "$work/test"
"$work/test" "$work/provision" "$work/dummy-token"
