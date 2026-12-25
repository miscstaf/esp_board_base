#!/usr/bin/env bash
# Run after the selected application environments have built successfully.
set -euo pipefail
project_root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/../.." && pwd)
if [[ $# == 0 ]]; then
    set -- bringup_es3c28p starter_es3c28p provision_es3c28p
fi
for environment in "$@"; do
    case "$environment" in
        bringup_es3c28p) application=bringup ;;
        starter_es3c28p) application=starter ;;
        provision_es3c28p) application=provision ;;
        *) echo "Unknown application environment: $environment" >&2; exit 2 ;;
    esac
    objects="$project_root/.pio/build/$environment/src"
    if [[ ! -f "$objects/apps/$application/src/main.cpp.o" ]]; then
        echo "Build $environment before checking its application objects" >&2; exit 2
    fi
    while IFS= read -r -d '' object; do
        case "$object" in
            "$objects/apps/$application/"*) ;;
            *) echo "Unexpected application object in $environment" >&2; exit 1 ;;
        esac
    done < <(find "$objects/apps" -name '*.o' -type f -print0)
done
echo 'Application build isolation: one selected application per environment: PASS'
