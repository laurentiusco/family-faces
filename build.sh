#!/bin/zsh
# Builds "Family Faces.app" into ./build.
# Usage:
#   ./build.sh [--version 0.1.0] [--sign "Developer ID Application: ..."] [--notarize PROFILE] [--zip] [--install]
set -euo pipefail
cd "$(dirname "$0")"

VERSION="0.1.0"
SIGN_ID="${SIGN_IDENTITY:-}"
DO_NOTARIZE=false
NOTARY_PROFILE="${NOTARY_PROFILE:-nox-notary}"
MAKE_ZIP=false
DO_INSTALL=false

while [[ $# -gt 0 ]]; do
  case "$1" in
    --version) VERSION="$2"; shift 2 ;;
    --sign) SIGN_ID="$2"; shift 2 ;;
    --notarize)
      DO_NOTARIZE=true
      MAKE_ZIP=true
      if [[ $# -gt 1 && "${2}" != --* ]]; then
        NOTARY_PROFILE="$2"
        shift 2
      else
        shift
      fi
      ;;
    --zip) MAKE_ZIP=true; shift ;;
    --install) DO_INSTALL=true; shift ;;
    *) echo "Unknown option: $1" >&2; exit 2 ;;
  esac
done

# Auto-detect Developer ID Application identity if not explicitly set; fall back to ad-hoc.
if [[ -z "$SIGN_ID" ]]; then
  SIGN_ID=$(security find-identity -v -p codesigning 2>/dev/null | sed -n 's/.*"Developer ID Application: \([^"]*\)".*/Developer ID Application: \1/p' | head -n 1 || true)
  if [[ -z "$SIGN_ID" ]]; then
    SIGN_ID="-"
  fi
fi

mkdir -p build
blood build ff.app.main --release --opt z --lto full -o "build/Family Faces"
strip "build/Family Faces"

APP="build/Family Faces.app"
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "build/Family Faces" "$APP/Contents/MacOS/Family Faces"
cp Support/Info.plist "$APP/Contents/Info.plist"
plutil -replace CFBundleShortVersionString -string "$VERSION" "$APP/Contents/Info.plist"
plutil -replace LSMinimumSystemVersion -string 15.0 "$APP/Contents/Info.plist"
plutil -convert binary1 "$APP/Contents/Info.plist"
cp Support/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"

if [[ "$SIGN_ID" == "-" ]]; then
  echo "Signing ad-hoc..."
  codesign --force --sign - "$APP"
else
  echo "Signing with: $SIGN_ID (Hardened Runtime + timestamp)..."
  codesign --force --options runtime --timestamp \
    --entitlements Support/entitlements.plist \
    --sign "$SIGN_ID" "$APP"
fi

codesign --verify --deep --strict --verbose=2 "$APP"
echo "Built and signed: $APP"
du -sh "$APP"

if $MAKE_ZIP; then
  ZIP_NAME="build/Family-Faces-v${VERSION}-macos-arm64.zip"
  rm -f "$ZIP_NAME"
  ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP_NAME"

  if $DO_NOTARIZE; then
    echo "Submitting $ZIP_NAME for notarization (profile: $NOTARY_PROFILE)..."
    xcrun notarytool submit "$ZIP_NAME" --keychain-profile "$NOTARY_PROFILE" --wait
    echo "Stapling notarization ticket to $APP..."
    xcrun stapler staple "$APP"
    xcrun stapler validate "$APP"
    spctl --assess --type execute --verbose=4 "$APP"
    # Re-zip the stapled .app bundle so Gatekeeper verifies offline too
    rm -f "$ZIP_NAME"
    ditto -c -k --sequesterRsrc --keepParent "$APP" "$ZIP_NAME"
  fi

  (cd build && shasum -a 256 "$(basename "$ZIP_NAME")" > SHA256SUMS.txt)
  echo "Release archive ready: $ZIP_NAME"
  cat build/SHA256SUMS.txt
fi

if $DO_INSTALL; then
  mkdir -p ~/Applications
  rm -rf ~/Applications/"Family Faces.app"
  ditto "$APP" ~/Applications/"Family Faces.app"
  /System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f ~/Applications/"Family Faces.app"
  echo "Installed to ~/Applications/Family Faces.app"
fi
