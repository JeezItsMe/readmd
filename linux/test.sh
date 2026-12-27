#!/usr/bin/env bash
# Core tests (with sanitizers), app build and smoke test. Used by Docker and CI.
set -euo pipefail
src="$(cd "$(dirname "$0")/.." && pwd)"
out="${1:-/tmp/readmd-build}"

cmake -S "$src/core" -B "$out/core" -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DREADMD_BUILD_TESTS=ON -DREADMD_SANITIZE=ON
cmake --build "$out/core"
ctest --test-dir "$out/core" --output-on-failure --timeout 600

cmake -S "$src/linux" -B "$out/app" -G Ninja
cmake --build "$out/app"

app="$out/app/readmd"
"$app" --version
"$app" --check "$src/README.md"

# The window must open and stay open until timeout stops it (status 124).
status=0
timeout 5 xvfb-run -a dbus-run-session -- "$app" "$src/README.md" || status=$?
if [ "$status" -ne 124 ]; then
    echo "smoke test: the app exited with status $status" >&2
    exit 1
fi
echo "All Linux checks passed."
