#!/usr/bin/env bash
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
mkdir -p "$project_root/.test-results/native"
for suite in geometry wifi_policy wifi_settings certificate_time serial_command audio_signal secrets_protocol; do
    "${CXX:-c++}" -std=c++17 -Wall -Wextra -Werror \
        -I "$project_root/shared/board_support/include" \
        -I "$project_root/shared/connectivity/include" \
        -I "$project_root/shared/secrets/include" \
        -I "$project_root/shared/security/include" \
        -I "$project_root/apps/bringup/src" "$project_root/tests/native/$suite.cpp" \
        -o "$project_root/.test-results/native/$suite"
    "$project_root/.test-results/native/$suite"
done
