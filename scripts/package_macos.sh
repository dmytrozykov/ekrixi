#!/usr/bin/env bash
# Builds a preset and packages it as a signed, notarized ekrixi.app.
#
#   SIGN_IDENTITY="Developer ID Application: NAME (TEAMID)" scripts/package_macos.sh [preset]
#
# The preset is ship (default) or relwithdebinfo.
#
# Notarization reads credentials saved once with:
#   xcrun notarytool store-credentials ekrixi --apple-id ID --team-id TEAMID
#
# Optional: NOTARY_PROFILE (default ekrixi), BUNDLE_ID (default com.ekrixi.game).
set -euo pipefail

preset=${1:-ship}
case $preset in
    ship | relwithdebinfo) ;;
    *)
        echo "usage: $0 [ship|relwithdebinfo]" >&2
        exit 2
        ;;
esac

: "${SIGN_IDENTITY:?set SIGN_IDENTITY to your Developer ID Application identity}"
NOTARY_PROFILE=${NOTARY_PROFILE:-ekrixi}
BUNDLE_ID=${BUNDLE_ID:-com.ekrixi.game}

cd "$(dirname "$0")/.."

build=build/$preset

cmake --preset "$preset"
# The build never deletes outputs of removed assets, so cook them all again.
rm -rf "$build/assets"
cmake --build --preset "$preset"

app=$build/ekrixi.app
zip=$build/ekrixi.zip
version=$(sed -n 's/^CMAKE_PROJECT_VERSION:[^=]*=//p' $build/CMakeCache.txt)
min_macos=$(otool -l $build/ekrixi | awk '$1 == "minos" && !seen++ { print $2 }')

rm -rf "$app" "$zip"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
cp $build/ekrixi "$app/Contents/MacOS/"
# SDL_GetBasePath() is Contents/Resources inside a bundle.
cp -R $build/assets "$app/Contents/Resources/"

cat > "$app/Contents/Info.plist" <<PLIST
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleExecutable</key><string>ekrixi</string>
  <key>CFBundleIdentifier</key><string>$BUNDLE_ID</string>
  <key>CFBundleName</key><string>ekrixi</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$version</string>
  <key>CFBundleVersion</key><string>$version</string>
  <key>LSMinimumSystemVersion</key><string>$min_macos</string>
  <key>NSHighResolutionCapable</key><true/>
</dict></plist>
PLIST
plutil -lint "$app/Contents/Info.plist"

codesign --force --options runtime --timestamp --sign "$SIGN_IDENTITY" "$app"
codesign --verify --strict "$app"

# Submitted under another name, so a rejected build leaves no zip to send.
upload=$build/ekrixi-notarize.zip
trap 'rm -f "$upload"' EXIT
ditto -c -k --keepParent "$app" "$upload"
xcrun notarytool submit "$upload" --keychain-profile "$NOTARY_PROFILE" --wait
# Fails if Apple rejected the submission.
xcrun stapler staple "$app"
spctl -a -vvv -t exec "$app"

# Zipped after stapling, so the download carries the ticket.
ditto -c -k --keepParent "$app" "$zip"
echo "Packaged $zip (macOS $min_macos+, $(lipo -archs $build/ekrixi))"
