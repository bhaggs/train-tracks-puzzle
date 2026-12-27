#!/bin/sh
# Prepares a release: sets the version, runs every test, refreshes the Plugin
# Hub folder, then commits and tags. It pushes nothing.
#
# The notes are what CHANGELOG.md lists under [Unreleased]. A release moves them
# under its version; a pre-release leaves them for the release.
set -eu
cd "$(dirname "$0")/.."
fail() { echo "release: $1" >&2; exit 1; }

version=${1:-}
echo "$version" | grep -Eq '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)(-rc\.[1-9][0-9]*)?$' ||
  fail "usage: scripts/release.sh 1.2.3, or 1.2.3-rc.1 for a pre-release"
[ "$(git branch --show-current)" = main ] || fail "switch to main first"
[ -z "$(git status --porcelain)" ] || fail "commit or put away your changes first"
git rev-parse -q --verify "refs/tags/v$version" >/dev/null && fail "v$version already exists"
# 1.2.3 as four numbers, a release after all of its candidates.
key() { echo "$1" | awk -F'[.-]' '{ printf "%09d%09d%09d%09d\n", $1, $2, $3, (NF > 3) ? $5 : 999999999 }'; }
new=$(key "$version")
[ -n "$new" ] || fail "cannot compare versions"
for tag in $(git tag -l 'v*'); do
  old=$(key "${tag#v}")
  [ -n "$old" ] && [ "$(printf '%s\n%s\n' "$old" "$new" | sort | tail -1)" = "$new" ] ||
    fail "$version is not newer than ${tag#v}"
done

mkdir -p build
scripts/changelog.py notes > build/notes.md

# From here a failure puts the files back.
trap 'git checkout -q -- CHANGELOG.md app.json train-tracks-puzzle.crosspoint-plugin; echo "release: stopped, nothing was committed" >&2' EXIT
sed "s/\"version\": \"[^\"]*\"/\"version\": \"$version\"/" app.json > app.json.new
mv app.json.new app.json
case "$version" in
  *-*) ;;
  *) scripts/changelog.py release "$version" ;;
esac
make -j4 release
make check-release TAG="v$version"
trap - EXIT

git add CHANGELOG.md app.json train-tracks-puzzle.crosspoint-plugin
git diff --cached --quiet || git commit -q -m "chore: release $version"
git tag -a "v$version" --cleanup=whitespace -F build/notes.md
echo
echo "v$version is ready: build/train-tracks-puzzle.zip"
echo "Try it on a reader, then publish it with:"
echo "    git push origin main v$version"
