#!/usr/bin/env bash
# Each command is its own complete line. Leading LF discards stale partial input.
sendCommands() {
    local batch=$1 index
    printf '\n' >&3
    for ((index=0; index<${#batch}; ++index)); do
        printf '%s\n' "${batch:index:1}" >&3
    done
}
