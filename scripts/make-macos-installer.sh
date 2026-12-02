#!/usr/bin/env bash
#
# Builds the Zanders Piano macOS installer (.pkg).
#
# It installs, for every user on the Mac:
#   /Library/Audio/Plug-Ins/VST3/Zanders Piano.vst3
#   /Library/Audio/Plug-Ins/Components/Zanders Piano.component
#   /Applications/Zanders Piano.app
#   /Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander
#
# so a fresh instance loads the Salamander Grand Piano rather than the fallback
# synth (SampleLibrary::defaultFolder searches that folder after the user's own).
#
# Usage:
#   scripts/make-macos-installer.sh <salamander-samples-dir> [output.pkg]
#
# <salamander-samples-dir> is a folder holding Salamander's note files
# (A0v1.flac ... C8v16.flac): the Samples folder of
# https://github.com/sfzinstruments/SalamanderGrandPiano, or an existing
# install under ~/Library/Application Support/Zanders Audio/Zanders Piano/Samples.
# Only the note files are packaged; the release and string-resonance samples
# are not played by the plugin.
#
# Build the plugin first (cmake --build build --config Release).
#
# Environment:
#   BUILD_DIR             CMake build folder (default: build)
#   BUILD_NUMBER          appended to the package version (default: 0)
#   CODESIGN_IDENTITY     "Developer ID Application: ..." to sign the bundles
#                         with; default "-" (ad-hoc, fine on the Mac it was built on)
#   INSTALLER_IDENTITY    "Developer ID Installer: ..." to sign the .pkg with
#   NOTARY_PROFILE        notarytool keychain profile; when set (with both
#                         identities) the .pkg is notarised and stapled
#   REQUIRE_UNIVERSAL     1 to fail unless every binary has both arm64 and x86_64
#
# The installer admits only the Macs every packaged binary can run on: its
# architectures and minimum macOS are read from the binaries, not assumed.

set -euo pipefail

if [ $# -lt 1 ] || [ $# -gt 2 ]; then
    awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next } NR > 1 { exit }' "$0"
    exit 2
fi

REPO="$(cd "$(dirname "$0")/.." && pwd)"
SAMPLES_SRC="$(cd "$1" && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO/build}"
ARTEFACTS="$BUILD_DIR/ZandersPiano_artefacts/Release"
BUILD_NUMBER="${BUILD_NUMBER:-0}"
CODESIGN_IDENTITY="${CODESIGN_IDENTITY:--}"

VERSION="$(sed -nE 's/^project\(ZandersPiano VERSION ([0-9.]+).*/\1/p' "$REPO/CMakeLists.txt")"
test -n "$VERSION" || { echo "Could not read the version from CMakeLists.txt" >&2; exit 1; }
OUT="${2:-$REPO/dist/ZandersPiano-${VERSION}-macOS.pkg}"

VST3="$ARTEFACTS/VST3/Zanders Piano.vst3"
AU="$ARTEFACTS/AU/Zanders Piano.component"
APP="$ARTEFACTS/Standalone/Zanders Piano.app"
BINARIES=()
for b in "$VST3" "$AU" "$APP"; do
    test -d "$b" || { echo "Missing build product: $b (build the plugin first)" >&2; exit 1; }
    exe="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$b/Contents/Info.plist")"
    BINARIES+=("$b/Contents/MacOS/$exe")
done

# Architectures every binary has. A native-only local build gives a package
# for that architecture only, not one that also admits Macs it can't run on.
ARCHS=""
for arch in arm64 x86_64; do
    in_all=1
    for bin in "${BINARIES[@]}"; do
        lipo -archs "$bin" | tr ' ' '\n' | grep -qx "$arch" || in_all=0
    done
    [ "$in_all" -eq 1 ] && ARCHS="${ARCHS:+$ARCHS,}$arch"
done
test -n "$ARCHS" || { echo "The binaries share no architecture" >&2; exit 1; }
if [ "${REQUIRE_UNIVERSAL:-0}" = "1" ] && [ "$ARCHS" != "arm64,x86_64" ]; then
    echo "REQUIRE_UNIVERSAL is set but the binaries only cover: $ARCHS" >&2
    exit 1
fi

# The oldest macOS the package can run on. Per architecture, that is the
# newest minimum among the binaries' slices for it (from LC_BUILD_VERSION's
# minos or, for targets before 10.14, LC_VERSION_MIN_MACOSX); the installer
# takes the lowest of those. An arm64 slice says 11.0 even when built for
# 10.13, but every Apple Silicon Mac runs 11 or later, so Intel Macs back to
# the x86_64 slices' minimum are still admitted.
min_macos_for_arch() {
    local arch="$1" bin
    for bin in "${BINARIES[@]}"; do
        otool -arch "$arch" -l "$bin" | awk '
            $1 == "cmd" { cmd = $2 }
            cmd == "LC_BUILD_VERSION"      && $1 == "minos"   { print $2 }
            cmd == "LC_VERSION_MIN_MACOSX" && $1 == "version" { print $2 }'
    done | sort -t. -k1,1n -k2,2n -k3,3n | tail -1
}
MIN_MACOS="$(
    IFS=,
    for arch in $ARCHS; do min_macos_for_arch "$arch"; done \
        | sort -t. -k1,1n -k2,2n -k3,3n | head -1
)"
test -n "$MIN_MACOS" || { echo "Could not read the minimum macOS from the binaries" >&2; exit 1; }
echo "==> Binaries: ${ARCHS}, macOS ${MIN_MACOS} or later"

# Salamander: 30 root notes x 16 velocity layers.
NOTE_RE='^[A-G]#?[0-9]v[0-9]+\.flac$'
NOTE_COUNT="$(ls "$SAMPLES_SRC" | grep -cE "$NOTE_RE" || true)"
if [ "$NOTE_COUNT" -ne 480 ]; then
    echo "Expected 480 Salamander note files in $SAMPLES_SRC, found $NOTE_COUNT" >&2
    exit 1
fi

WORK="$(mktemp -d "${TMPDIR:-/tmp}/zanderspiano-pkg.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT

ROOT="$WORK/root"
SAMPLES_DST="$ROOT/Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander"
mkdir -p "$ROOT/Library/Audio/Plug-Ins/VST3" \
         "$ROOT/Library/Audio/Plug-Ins/Components" \
         "$ROOT/Applications" \
         "$SAMPLES_DST"

echo "==> Staging plug-ins"
ditto --norsrc "$VST3" "$ROOT/Library/Audio/Plug-Ins/VST3/Zanders Piano.vst3"
ditto --norsrc "$AU"   "$ROOT/Library/Audio/Plug-Ins/Components/Zanders Piano.component"
ditto --norsrc "$APP"  "$ROOT/Applications/Zanders Piano.app"

# The linker signs only the executable inside each bundle, which leaves the AU
# with a signature that says its resources are missing. Sign every bundle as a
# whole so `codesign --verify` passes and hosts accept it.
echo "==> Signing bundles (${CODESIGN_IDENTITY})"
SIGN_ARGS=(--force --deep --sign "$CODESIGN_IDENTITY")
if [ "$CODESIGN_IDENTITY" != "-" ]; then
    SIGN_ARGS+=(--options runtime --timestamp)
fi
for b in "$ROOT/Library/Audio/Plug-Ins/VST3/Zanders Piano.vst3" \
         "$ROOT/Library/Audio/Plug-Ins/Components/Zanders Piano.component" \
         "$ROOT/Applications/Zanders Piano.app"; do
    xattr -cr "$b"
    codesign "${SIGN_ARGS[@]}" "$b"
    codesign --verify --deep --strict "$b"
done

echo "==> Staging ${NOTE_COUNT} Salamander note samples"
ls "$SAMPLES_SRC" | grep -E "$NOTE_RE" | while IFS= read -r f; do
    cp "$SAMPLES_SRC/$f" "$SAMPLES_DST/$f"
done
cp "$REPO/installer/macos/SALAMANDER-CREDITS.txt" "$SAMPLES_DST/CREDITS.txt"
chmod -R a+rX "$ROOT"

# pkgbuild marks bundles relocatable by default: if Installer finds another
# copy with the same bundle ID anywhere on the disk (a build folder, a copy in
# ~/Library/Audio/Plug-Ins), it updates THAT copy instead of installing to
# /Library. Pin every bundle to the location given here.
echo "==> Building component package"
COMPONENTS="$WORK/components.plist"
pkgbuild --analyze --root "$ROOT" "$COMPONENTS" >/dev/null
i=0
while /usr/libexec/PlistBuddy -c "Print :$i" "$COMPONENTS" >/dev/null 2>&1; do
    # -replace inserts the key when pkgbuild left it out (it does for some bundle types).
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$COMPONENTS"
    i=$((i + 1))
done

pkgbuild --root "$ROOT" \
         --component-plist "$COMPONENTS" \
         --identifier com.zandersaudio.zanderspiano.pkg \
         --version "${VERSION}.${BUILD_NUMBER}" \
         --install-location / \
         --ownership recommended \
         "$WORK/ZandersPiano.pkg"

echo "==> Building installer"
RESOURCES="$WORK/resources"
mkdir -p "$RESOURCES"
cp "$REPO/installer/macos/welcome.html" "$RESOURCES/welcome.html"
cp "$REPO/installer/macos/SALAMANDER-CREDITS.txt" "$RESOURCES/license.txt"

cat > "$WORK/distribution.xml" <<EOF
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>Zanders Piano</title>
    <welcome file="welcome.html" mime-type="text/html"/>
    <license file="license.txt" mime-type="text/plain"/>
    <options customize="never" require-scripts="false" hostArchitectures="${ARCHS}"/>
    <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
    <volume-check>
        <allowed-os-versions><os-version min="${MIN_MACOS}"/></allowed-os-versions>
    </volume-check>
    <choices-outline>
        <line choice="default"/>
    </choices-outline>
    <choice id="default" title="Zanders Piano">
        <pkg-ref id="com.zandersaudio.zanderspiano.pkg"/>
    </choice>
    <pkg-ref id="com.zandersaudio.zanderspiano.pkg" version="${VERSION}.${BUILD_NUMBER}">ZandersPiano.pkg</pkg-ref>
</installer-gui-script>
EOF

mkdir -p "$(dirname "$OUT")"
PRODUCT_ARGS=(--distribution "$WORK/distribution.xml" --resources "$RESOURCES" --package-path "$WORK")
if [ -n "${INSTALLER_IDENTITY:-}" ]; then
    PRODUCT_ARGS+=(--sign "$INSTALLER_IDENTITY" --timestamp)
fi
productbuild "${PRODUCT_ARGS[@]}" "$OUT"

if [ -n "${NOTARY_PROFILE:-}" ]; then
    if [ "$CODESIGN_IDENTITY" = "-" ] || [ -z "${INSTALLER_IDENTITY:-}" ]; then
        echo "NOTARY_PROFILE needs CODESIGN_IDENTITY and INSTALLER_IDENTITY too" >&2
        exit 1
    fi
    echo "==> Notarising"
    xcrun notarytool submit "$OUT" --keychain-profile "$NOTARY_PROFILE" --wait
    xcrun stapler staple "$OUT"
fi

echo "==> Wrote $OUT ($(du -h "$OUT" | cut -f1))"
