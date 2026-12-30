#!/usr/bin/env bash
# Core tests (with sanitizers), app build, view tests, smoke test and .deb.
# Used by Docker and CI. Usage: test.sh [build-folder] [folder-for-outputs]
set -euo pipefail
src="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:-/tmp/readmd-build}"
shots="${2:-$out/out}"
mkdir -p "$shots"

cmake -S "$src/core" -B "$out/core" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DREADMD_BUILD_TESTS=ON -DREADMD_SANITIZE=ON
cmake --build "$out/core"
ctest --test-dir "$out/core" --output-on-failure --timeout 600

# The store description must be well formed. --no-net: its screenshots go live
# with the website, which may be later than this build.
appstreamcli validate --no-net "$src/linux/data/org.readmd.ReadMD.metainfo.xml"

cmake -S "$src/linux" -B "$out/app" -G Ninja -DREADMD_BUILD_TESTS=ON
cmake --build "$out/app"
ctest --test-dir "$out/app" -R view --output-on-failure --timeout 120

app="$out/app/readmd"
"$app" --version
"$app" --check "$src/README.md"
"$app" --render "$src/README.md" "$shots/readme.png"
"$app" --render "$src/linux/tests/sample.md" "$shots/sample.png"
"$app" --render "$src/linux/tests/sample.md" "$shots/sample-dark.png" --dark
xvfb-run -a "$app" --print-pdf "$src/linux/tests/sample.md" "$shots/sample.pdf"
test -s "$shots/sample.pdf"

# The window must open and stay open until timeout stops it (status 124).
status=0
timeout 5 xvfb-run -a dbus-run-session -- "$app" "$src/linux/tests/sample.md" || status=$?
if [ "$status" -ne 124 ]; then
    echo "smoke test: the app exited with status $status" >&2
    exit 1
fi

# A crash leaves a report that names no folders.
export XDG_STATE_HOME="$out/state"
rm -rf "$XDG_STATE_HOME"
"$app" --crash-test && { echo "crash test did not crash" >&2; exit 1; } || true
report=$(ls "$XDG_STATE_HOME"/readmd/crashes/*.new.txt)
grep -q "Call stack" "$report"
if grep -q "/" <(sed -n '/Call stack/,$p' "$report"); then
    echo "crash report holds a path" >&2
    exit 1
fi

(cd "$out/app" && cpack)
cp "$out"/app/*.deb "$shots/"
echo "All Linux checks passed."
