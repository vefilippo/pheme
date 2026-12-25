#!/bin/bash
# Builds Pheme.app for the legacy macOS target (x86_64, macOS 10.13+)
# with Qt 5.15 (the last Qt that runs on High Sierra) and the
# dependencies from build-deps.sh, then packages a DMG.
#
# Usage: build-app.sh DEPS_PREFIX QT_DIR VERSION
#   VERSION only labels the DMG; the app itself uses app/version.txt
#   QT_DIR is the Qt 5.15 clang_64 directory (contains bin/qmake)
set -euo pipefail

DEPS="$1"
QT_DIR="$2"
VERSION="$3"
MIN_OS=10.13

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BUILD="$ROOT/build/macos-legacy"
OUT="$ROOT/build/installer-macos-legacy"
JOBS=$(sysctl -n hw.ncpu)

export MACOSX_DEPLOYMENT_TARGET=$MIN_OS
export PATH="$QT_DIR/bin:$PATH"
# Only our own dependencies: never pick up Homebrew packages on the runner
export PKG_CONFIG_LIBDIR="$DEPS/lib/pkgconfig"
unset PKG_CONFIG_PATH

echo "::group::Patch Qt 5.15 for the current macOS SDK"
# The AGL framework is gone from recent SDKs; Qt 5.15 still asks to link it
grep -rl -- "-framework AGL" "$QT_DIR/mkspecs" "$QT_DIR/lib" 2>/dev/null | while read -r f; do
    sed -i '' 's/-framework AGL//g' "$f"
done
echo "::endgroup::"

# The bundle declares the oldest macOS it runs on
sed -i '' "/<key>LSMinimumSystemVersion<\/key>/{n;s|<string>.*</string>|<string>$MIN_OS</string>|;}" "$ROOT/app/Info.plist"

echo "::group::qmake"
rm -rf "$BUILD"
mkdir -p "$BUILD"
cd "$BUILD"
qmake "$ROOT/artemis.pro" \
    CONFIG+=release CONFIG-=debug_and_release \
    CONFIG+=disable-prebuilts \
    CONFIG+=qtquickcompiler CONFIG+=c++17 \
    CONFIG+=sdk_no_version_check \
    QMAKE_MACOSX_DEPLOYMENT_TARGET=$MIN_OS \
    QMAKE_APPLE_DEVICE_ARCHS=x86_64
echo "::endgroup::"

echo "::group::make"
# -k: report every compile error in one run, still fail at the end
make -k -j "$JOBS"
echo "::endgroup::"

APP="$(find "$BUILD/app" -maxdepth 2 -name Pheme.app -type d | head -1)"
[ -n "$APP" ] || { echo "Pheme.app was not built"; exit 1; }
echo "Built $APP"

echo "::group::macdeployqt"
# Bundles Qt and every non-system dylib (SDL2, SDL2_ttf, FFmpeg) into Contents/Frameworks
DYLD_LIBRARY_PATH="$DEPS/lib" macdeployqt "$APP" -qmldir="$ROOT/app/gui" -libpath="$DEPS/lib" -verbose=1
echo "::endgroup::"

echo "::group::Verify the bundle runs on macOS $MIN_OS"
fail=0
while IFS= read -r -d '' f; do
    file -b "$f" | grep -q "Mach-O" || continue

    # Every binary must declare a minimum OS no newer than $MIN_OS
    minos=$(otool -l "$f" | awk '
        /LC_VERSION_MIN_MACOSX/ { v=1 } v && /version/ { print $2; exit }
        /LC_BUILD_VERSION/ { b=1 } b && /minos/ { print $2; exit }')
    if [ -n "$minos" ] && [ "$(printf '%s\n%s\n' "$minos" "$MIN_OS" | sort -V | tail -1)" != "$MIN_OS" ]; then
        echo "ERROR: $f requires macOS $minos"
        fail=1
    fi

    # And must not load anything from outside the bundle or the OS.
    # otool -L also lists a dylib's own install name (LC_ID_DYLIB), which isn't a dependency.
    selfid=$(otool -D "$f" | tail -n +2)
    if otool -L "$f" | tail -n +2 | awk '{print $1}' | grep -vxF -- "${selfid:-/nonexistent}" \
        | grep -vE '^(/usr/lib/|/System/Library/|@executable_path|@loader_path|@rpath)' ; then
        echo "ERROR: $f links a library outside the bundle (above)"
        fail=1
    fi

    # Bundled libraries must really be in the bundle, or dyld aborts at launch.
    # @rpath is Contents/Frameworks (the app's own rpath).
    while IFS= read -r dep; do
        case "$dep" in
            @rpath/*) target="$APP/Contents/Frameworks/${dep#@rpath/}" ;;
            @executable_path/*) target="$APP/Contents/MacOS/${dep#@executable_path/}" ;;
            @loader_path/*) target="$(dirname "$f")/${dep#@loader_path/}" ;;
            *) continue ;;
        esac
        [ "$dep" = "$selfid" ] || [ -e "$target" ] || { echo "ERROR: $f needs $dep, which is not in the bundle"; fail=1; }
    done < <(otool -L "$f" | tail -n +2 | awk '{print $1}')

    # x86_64 only: the 2010 MacBook Air has no other architecture
    lipo -archs "$f" 2>/dev/null | grep -q x86_64 || { echo "ERROR: $f has no x86_64 slice"; fail=1; }
done < <(find "$APP" -type f -print0)
[ $fail -eq 0 ] || exit 1
echo "All binaries target macOS <= $MIN_OS and load only bundled or system libraries"
echo "::endgroup::"

echo "::group::DMG"
mkdir -p "$OUT"
DMG="$OUT/Pheme-$VERSION-macOS-10.13-x86_64.dmg"
rm -f "$DMG"
# HFS+ so High Sierra can always mount it
hdiutil create -volname "Pheme" -srcfolder "$APP" -fs HFS+ -format UDZO -ov "$DMG"
echo "Created $DMG"
echo "::endgroup::"
