#!/bin/bash
# Builds LAHotkey.app (universal: Apple silicon + Intel) into dist/.
#   ./build.sh          build the app, a .zip and a .dmg
#   ./build.sh test     run the C core unit tests
#   ./build.sh run      build, then open the app
# Needs Xcode or the Command Line Tools:  xcode-select --install
set -euo pipefail
cd "$(dirname "$0")"

APP=LAHotkey
VERSION=$(/usr/libexec/PlistBuddy -c "Print CFBundleShortVersionString" Resources/Info.plist)
BUILD=build
DIST=dist

if ! command -v swiftc >/dev/null 2>&1; then
  echo "swiftc not found. Install the Command Line Tools first:  xcode-select --install" >&2
  exit 1
fi

if [[ "${1:-}" == "test" ]]; then
  mkdir -p "$BUILD"
  clang -std=c11 -Wall -Wextra -Werror -O1 -g -fsanitize=address,undefined \
    core/lah_core.c core/tests/test_core.c -o "$BUILD/test_core"
  "$BUILD/test_core"
  exit 0
fi

rm -rf "$BUILD" "$DIST/$APP.app"
mkdir -p "$BUILD" "$DIST"

SWIFT_FILES=(Sources/*.swift)
FRAMEWORKS=(-framework AppKit -framework SwiftUI -framework Carbon -framework ApplicationServices
            -framework Security -framework ServiceManagement -framework UserNotifications)

for ARCH in arm64 x86_64; do
  echo "==> Compiling for $ARCH"
  TARGET="$ARCH-apple-macos13.0"
  clang -c -O2 -std=c11 -Wall -Wextra -target "$TARGET" core/lah_core.c -o "$BUILD/lah_core-$ARCH.o"
  swiftc -O -whole-module-optimization -parse-as-library \
    -target "$TARGET" \
    -import-objc-header Sources/Bridging.h \
    "${SWIFT_FILES[@]}" "$BUILD/lah_core-$ARCH.o" \
    "${FRAMEWORKS[@]}" \
    -Xlinker -dead_strip \
    -o "$BUILD/$APP-$ARCH"
done

echo "==> Making the app bundle"
lipo -create "$BUILD/$APP-arm64" "$BUILD/$APP-x86_64" -output "$BUILD/$APP"
strip -x "$BUILD/$APP" 2>/dev/null || true

BUNDLE="$DIST/$APP.app"
mkdir -p "$BUNDLE/Contents/MacOS" "$BUNDLE/Contents/Resources"
cp "$BUILD/$APP" "$BUNDLE/Contents/MacOS/$APP"
cp Resources/Info.plist "$BUNDLE/Contents/Info.plist"
cp Resources/AppIcon.icns "$BUNDLE/Contents/Resources/AppIcon.icns"
printf 'APPL????' > "$BUNDLE/Contents/PkgInfo"

echo "==> Signing (ad-hoc)"
codesign --force --deep --options runtime --sign - "$BUNDLE"
codesign --verify --strict "$BUNDLE"

echo "==> Packaging"
rm -f "$DIST/$APP-$VERSION.zip" "$DIST/$APP-$VERSION.dmg"
ditto -c -k --keepParent "$BUNDLE" "$DIST/$APP-$VERSION.zip"
STAGE="$BUILD/dmg"
mkdir -p "$STAGE"
cp -R "$BUNDLE" "$STAGE/"
ln -s /Applications "$STAGE/Applications"
hdiutil create -quiet -volname "$APP" -srcfolder "$STAGE" -ov -format UDZO "$DIST/$APP-$VERSION.dmg"

echo
echo "Done:"
du -sh "$BUNDLE" "$DIST/$APP-$VERSION.zip" "$DIST/$APP-$VERSION.dmg"

if [[ "${1:-}" == "run" ]]; then open "$BUNDLE"; fi
