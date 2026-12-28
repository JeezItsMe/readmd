#!/bin/bash
# Builds ReadMD.app for Apple silicon and Intel. Needs Xcode's command line
# tools and CMake. From the repo root:  bash mac/build.sh
# The result is build/mac/ReadMD.app (signed ad hoc, for testing only).
# APPSTORE=1 bash mac/build.sh builds the Mac App Store variant.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
out="$root/build/mac"
app="$out/ReadMD.app"
min=11.0

cmake -S "$root/core" -B "$out/core" -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=$min
cmake --build "$out/core" --parallel

clang++ -c -O2 -std=c++17 -fno-exceptions -fno-rtti -Wall -Wextra \
    -arch arm64 -arch x86_64 -mmacosx-version-min=$min \
    -I"$root/core/include" "$root/mac/bridge/readmd_bridge.cpp" -o "$out/bridge.o"

for arch in arm64 x86_64; do
    swiftc -O -swift-version 5 -target "$arch-apple-macos$min" \
        -import-objc-header "$root/mac/bridge/readmd_bridge.h" \
        "$root"/mac/Sources/*.swift "$root/mac/QuickLook/PreviewController.swift" \
        "$out/bridge.o" "$out/core/libreadmd_core.a" "$out/core/libmd4c.a" -lc++ \
        -o "$out/ReadMD-$arch"
    # Quick Look: the same drawing code, as an app extension.
    swiftc -O -swift-version 5 -target "$arch-apple-macos$min" \
        -parse-as-library -application-extension -module-name ReadMDQuickLook \
        -import-objc-header "$root/mac/bridge/readmd_bridge.h" \
        "$root/mac/Sources/Renderer.swift" "$root/mac/Sources/Theme.swift" \
        "$root/mac/Sources/ReaderView.swift" "$root/mac/QuickLook/PreviewController.swift" \
        "$out/bridge.o" "$out/core/libreadmd_core.a" "$out/core/libmd4c.a" -lc++ \
        -Xlinker -e -Xlinker _NSExtensionMain \
        -o "$out/ReadMDQuickLook-$arch"
done

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources/Fonts"
lipo -create "$out/ReadMD-arm64" "$out/ReadMD-x86_64" -output "$app/Contents/MacOS/ReadMD"
cp "$root/mac/Info.plist" "$app/Contents/Info.plist"
cp "$root"/core/fonts/*.ttf "$root/core/fonts/OFL.txt" "$app/Contents/Resources/Fonts/"
cp "$root/LICENSE" "$root/LICENSE-EXCEPTION.md" "$root/core/third_party/md4c/LICENSE" "$app/Contents/Resources/" 2>/dev/null || true
cp "$root/core/third_party/md4c/LICENSE" "$app/Contents/Resources/LICENSE-md4c"
rm -f "$app/Contents/Resources/LICENSE"
cp "$root/LICENSE" "$app/Contents/Resources/LICENSE-ReadMD"

# The icon, from the Windows one until the Mac has its own artwork.
iconset="$out/ReadMD.iconset"
mkdir -p "$iconset"
if sips -s format png "$root/windows/res/readmd.ico" --out "$out/icon.png" >/dev/null; then
    for s in 16 32 128 256; do
        sips -z $s $s "$out/icon.png" --out "$iconset/icon_${s}x${s}.png" >/dev/null
    done
    iconutil -c icns "$iconset" -o "$app/Contents/Resources/ReadMD.icns"
else
    echo "warning: no icon"
fi

# The extension is signed first, in the sandbox macOS requires of it.
appex="$app/Contents/PlugIns/ReadMDQuickLook.appex"
mkdir -p "$appex/Contents/MacOS" "$appex/Contents/Resources"
lipo -create "$out/ReadMDQuickLook-arm64" "$out/ReadMDQuickLook-x86_64" -output "$appex/Contents/MacOS/ReadMDQuickLook"
cp "$root/mac/QuickLook/Info.plist" "$appex/Contents/Info.plist"
cp -R "$app/Contents/Resources/Fonts" "$appex/Contents/Resources/Fonts"
# APPSTORE=1 leaves out the exception the App Store does not allow.
rights=QuickLook.entitlements
[ "${APPSTORE:-}" = 1 ] && rights=QuickLook-AppStore.entitlements
codesign --force --sign - --entitlements "$root/mac/QuickLook/$rights" "$appex"

codesign --force --sign - "$app"
echo "Built $app"
