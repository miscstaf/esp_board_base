#!/usr/bin/env bash
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "$project_root/.test-results/tools"
"${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
    -I "$project_root/shared/secrets/include" \
    -I "$project_root/shared/connectivity/include" \
    "$project_root/tools/provisioning/provision.cpp" \
    -o "$project_root/.test-results/tools/provision"
exec "$project_root/.test-results/tools/provision" "$@"
