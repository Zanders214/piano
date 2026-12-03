#!/usr/bin/env bash
#
# Build the macOS uninstaller for Zanders Piano: a package that installs
# nothing and runs uninstall.sh, so users remove Zanders Piano the way they
# installed it, by double-clicking a .pkg. macOS Installer has no uninstall
# mode of its own.
#
# It removes the VST3, AU, AAX, standalone app and samples the installer put in
# place, any copies of the plug-ins in a user's own ~/Library/Audio/Plug-Ins,
# and the installer's receipts. Settings, presets and sample libraries a user
# added to their own Library are kept.
#
# Usage:
#   packaging/build_uninstaller.sh
#
# Environment overrides:
#   BUILD_DIR      build tree                (default: <repo>/build)
#   VERSION        uninstaller version       (default: parsed from CMakeLists.txt)
#   BUILD_NUMBER   appended to the package version (default: 0)
#   OUTPUT         output .pkg path          (default: <BUILD_DIR>/installer/ZandersPiano-macOS-v<VERSION>-Uninstaller.pkg)
#   SIGN_IDENTITY  "Developer ID Installer: Name (TEAMID)" to sign the .pkg
#                  (leave unset for an unsigned build)
#
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/build}"

PRODUCT="Zanders Piano"
PKG_ID="com.zandersaudio.zanderspiano.uninstaller"
BUILD_NUMBER="${BUILD_NUMBER:-0}"

if [[ -z "${VERSION:-}" ]]; then
  VERSION="$(grep -Eo 'project\(ZandersPiano VERSION [0-9]+\.[0-9]+\.[0-9]+' \
    "$REPO_ROOT/CMakeLists.txt" | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+' | head -1)"
fi
[[ -n "$VERSION" ]] || { echo "error: could not determine VERSION" >&2; exit 1; }
PKG_VERSION="$VERSION.$BUILD_NUMBER"

OUTPUT="${OUTPUT:-$BUILD_DIR/installer/ZandersPiano-macOS-v${VERSION}-Uninstaller.pkg}"

WORK="$(mktemp -d "${TMPDIR:-/tmp}/zanderspiano-uninstaller.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
mkdir -p "$WORK/scripts" "$WORK/components" "$WORK/resources" "$(dirname "$OUTPUT")"
rm -f "$OUTPUT"

cp "$SCRIPT_DIR/uninstall.sh" "$WORK/scripts/postinstall"
chmod 755 "$WORK/scripts/postinstall"

# No payload, so Installer leaves no receipt for the uninstaller itself.
pkgbuild --nopayload --scripts "$WORK/scripts" \
  --identifier "$PKG_ID" --version "$PKG_VERSION" \
  "$WORK/components/ZandersPiano-Uninstall.pkg"

cat > "$WORK/resources/welcome.html" <<HTML
<html><body style="font-family: -apple-system, Helvetica, sans-serif; font-size: 13px;">
<p>This removes <b>$PRODUCT</b> from this Mac:</p>
<ul>
  <li>the VST3 plug-in in /Library/Audio/Plug-Ins/VST3</li>
  <li>the Audio Unit in /Library/Audio/Plug-Ins/Components</li>
  <li>the AAX plug-in for Pro Tools in /Library/Application Support/Avid/Audio/Plug-Ins</li>
  <li>the standalone app in /Applications</li>
  <li>the Salamander Grand Piano samples in /Library/Application Support/Zanders Audio</li>
  <li>any copies of the plug-ins in a user's own Library/Audio/Plug-Ins folder</li>
</ul>
<p>Your settings and presets are kept, and so are sample libraries you added to your own Library folder. Quit your DAW and the $PRODUCT app before you continue.</p>
</body></html>
HTML

cat > "$WORK/resources/conclusion.html" <<HTML
<html><body style="font-family: -apple-system, Helvetica, sans-serif; font-size: 13px;">
<p><b>$PRODUCT has been removed.</b> Open your DAW again, or rescan its plug-ins, so it forgets $PRODUCT.</p>
</body></html>
HTML

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Uninstall $PRODUCT</title>
    <organization>com.zandersaudio</organization>
    <welcome file="welcome.html" mime-type="text/html"/>
    <conclusion file="conclusion.html" mime-type="text/html"/>
    <options customize="never" require-scripts="true" hostArchitectures="arm64,x86_64"/>
    <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
    <choices-outline>
        <line choice="uninstall"/>
    </choices-outline>
    <choice id="uninstall" title="Uninstall $PRODUCT">
        <pkg-ref id="$PKG_ID"/>
    </choice>
    <pkg-ref id="$PKG_ID" version="$PKG_VERSION">ZandersPiano-Uninstall.pkg</pkg-ref>
</installer-gui-script>
XML

# (Two branches rather than an array so an unset SIGN_IDENTITY stays clean under
# `set -u` on macOS's bash 3.2, where empty-array expansion is "unbound".)
if [[ -n "${SIGN_IDENTITY:-}" ]]; then
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$WORK/components" --sign "$SIGN_IDENTITY" --timestamp "$OUTPUT"
else
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$WORK/components" "$OUTPUT"
fi

echo "Built uninstaller: $OUTPUT"
