#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
branded_url="${BRANDED_SERVER_URL:-https://playarr.raduta.synology.me}"
make package
make validate
version=$(python3 -c 'import json; print(json.load(open("revision.json"))["version"])')
base="dist/PS4Game_installer-$version"
sha=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha256"])' "$base.json")
printf '%s  %s\n' "$sha" "$base.pkg" | sha256sum --check
if [[ "${PSGI_IN_CONTAINER:-0}" == "1" ]]; then
    python3 scripts/package.py --branded-url "$branded_url"
else
    docker run --rm --user "$(id -u):$(id -g)" -v "$PWD:/work" -e PSGI_IN_CONTAINER=1 \
        "${IMAGE:-ps4-games-installer:build}" python3 scripts/package.py --branded-url "$branded_url"
fi
bbase="dist/PS4Game_installer-${version}_branded"
bsha=$(python3 -c 'import json,sys; print(json.load(open(sys.argv[1]))["sha256"])' "$bbase.json")
printf '%s  %s\n' "$bsha" "$bbase.pkg" | sha256sum --check
if [[ ${1:-} == --test ]]; then
    make test
fi
