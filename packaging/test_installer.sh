#!/usr/bin/env bash
#
# Tests the macOS installer and uninstaller the way a user would use them:
# installed with Installer (every part, the samples included), each in the
# folder hosts and the plug-in look in (and not moved onto another copy of
# Zanders Piano elsewhere on the disk), then uninstalled with nothing left
# behind, receipts included.
#
# It installs into this Mac's /Library and /Applications with sudo, so it is
# for CI runners (the release workflow runs it before publishing):
#
#   packaging/test_installer.sh <installer.pkg> <uninstaller.pkg>
#
set -euo pipefail

INSTALLER="$1"
UNINSTALLER="$2"

PRODUCT="Zanders Piano"
SAMPLES="/Library/Application Support/Zanders Audio/$PRODUCT/Samples/Salamander"
BUNDLES=(
  "/Library/Audio/Plug-Ins/VST3/$PRODUCT.vst3"
  "/Library/Audio/Plug-Ins/Components/$PRODUCT.component"
  "/Library/Application Support/Avid/Audio/Plug-Ins/$PRODUCT.aaxplugin"
  "/Applications/$PRODUCT.app"
)

for path in "${BUNDLES[@]}" "$SAMPLES"; do
  [[ ! -e "$path" ]] || { echo "error: $PRODUCT is already installed on this Mac ($path)" >&2; exit 1; }
done

# A decoy: another bundle with the piano's ID, as a local build would be. A
# relocatable package would install onto it instead of into the folders.
DECOY_DIR="$(mktemp -d)"
DECOY="$DECOY_DIR/$PRODUCT.app"
trap 'rm -rf "$DECOY_DIR"' EXIT
mkdir -p "$DECOY/Contents/MacOS"
cat > "$DECOY/Contents/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleIdentifier</key><string>com.zandersaudio.zanderspiano</string>
  <key>CFBundleExecutable</key><string>Zanders Piano</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>0.0.1</string>
</dict></plist>
PLIST
echo decoy > "$DECOY/Contents/MacOS/$PRODUCT"
# Installer finds other copies through Launch Services and Spotlight.
/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister -f "$DECOY" >/dev/null 2>&1 || true
mdimport "$DECOY" >/dev/null 2>&1 || true

echo "Installing:"
sudo installer -pkg "$INSTALLER" -target /
for bundle in "${BUNDLES[@]}"; do
  [[ -n "$(find "$bundle/Contents/MacOS" -type f -print -quit 2>/dev/null)" ]] \
    || { echo "error: $bundle is missing or empty after installing" >&2; exit 1; }
done
NOTES="$(find "$SAMPLES" -name '*.flac' | wc -l | tr -d ' ')"
[[ "$NOTES" -eq 480 ]] || { echo "error: $NOTES of 480 samples installed in $SAMPLES" >&2; exit 1; }
[[ "$(cat "$DECOY/Contents/MacOS/$PRODUCT")" == decoy && ! -e "$DECOY/Contents/PkgInfo" ]] \
  || { echo "error: the installer wrote into the decoy at $DECOY (relocated)" >&2; exit 1; }
echo "  every part in its folder, 480 samples, the decoy untouched"

echo "Uninstalling:"
sudo installer -pkg "$UNINSTALLER" -target /
for path in "${BUNDLES[@]}" "/Library/Application Support/Zanders Audio/$PRODUCT"; do
  [[ ! -e "$path" ]] || { echo "error: $path is left behind after uninstalling" >&2; exit 1; }
done
if pkgutil --pkgs | grep -q '^com\.zandersaudio\.zanderspiano\.'; then
  echo "error: receipts are left behind after uninstalling:" >&2
  pkgutil --pkgs | grep '^com\.zandersaudio\.zanderspiano\.' >&2
  exit 1
fi
echo "  no bundles, samples or receipts left"

echo "The installer and uninstaller work."
