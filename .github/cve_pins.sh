#!/usr/bin/env bash
# Asks the public OSV database for known vulnerabilities in the third-party code that the given
# CMake files download (GIT_REPOSITORY + GIT_TAG). Usage: cve_pins.sh FILE...
# Fails on a finding, on any error, and when it could not have found anything.
set -euo pipefail

# The normal empty answer is `{}`. No body (`jq -e`), or a body that is not an object, is an error.
osv() {
  curl -fsS --retry 3 -d "{\"commit\":\"$1\"}" https://api.osv.dev/v1/query |
    jq -er 'if type == "object" then [.vulns[]?.id] | join(" ") else error("not an answer from OSV") end'
}

# zlib 1.2.11 has known vulnerabilities: no answer for it means the check went blind.
control=$(osv cacf7f1d4e3d44d871b605da3b647f07d718623f)
[ -n "$control" ] || { echo "OSV knows nothing about a vulnerable commit: the check is blind"; exit 1; }

pins=0
found=0
while read -r repo ref; do
  sha=$ref
  if ! [[ "$ref" =~ ^[0-9a-f]{40}$ ]]; then # a tag; `^{}` is the commit of an annotated one
    sha=$(git ls-remote "$repo" "refs/tags/$ref" "refs/tags/$ref^{}" | tail -n 1 | cut -f 1)
    [ -n "$sha" ] || { echo "tag not found: $repo $ref"; exit 1; }
  fi
  ids=$(osv "$sha")
  echo "$repo $ref: ${ids:-nothing known}"
  pins=$((pins + 1))
  [ -z "$ids" ] || found=$((found + 1))
done < <(awk '$1 == "GIT_REPOSITORY" { repo = $2 } $1 == "GIT_TAG" { print repo, $2 }' "$@")

echo "pins: $pins, vulnerable: $found"
[ "$pins" -gt 0 ] && [ "$found" -eq 0 ]
