#!/usr/bin/env bash
# Builds the snap on an Ubuntu 24.04 machine that has snapd and snapcraft.
# It builds on the machine itself (--destructive-mode), so use a throwaway one.
# Usage: sudo linux/snap/build.sh [folder-for-the-snap]
set -euo pipefail
src="$(cd "$(dirname "$0")/../.." && pwd)"
out="$(mkdir -p "${1:-/tmp/readmd-snap-out}" && cd "${1:-/tmp/readmd-snap-out}" && pwd)"
work=/var/tmp/readmd-snap

rm -rf "$work"
mkdir -p "$work/snap"
cp -r "$src/core" "$src/linux" "$src/branding" "$src/LICENSE" "$work/"
rm -rf "$work"/{core,linux}/build
cp "$src/linux/snap/snapcraft.yaml" "$work/snap/"

cd "$work"
snapcraft pack --destructive-mode
cp ./*.snap "$out/"
ls -l "$out"/*.snap
