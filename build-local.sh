#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
make package
make validate
version=$(python3 -c 'import json; print(json.load(open("revision.json"))["version"])')
base="dist/PS4Game_installer-$version"
sha=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha256"])' "$base.json")
printf '%s  %s\n' "$sha" "$base.pkg" | sha256sum --check
if [[ ${1:-} == --test ]]; then
    make test
fi
