#!/usr/bin/env bash
#
# Build a macOS .pkg installer for Zanders Piano.
#
# The installer places each part in its standard system location so hosts find
# it automatically (no manual copying):
#
#   VST3       -> /Library/Audio/Plug-Ins/VST3
#   Audio Unit -> /Library/Audio/Plug-Ins/Components
#   AAX        -> /Library/Application Support/Avid/Audio/Plug-Ins (Pro Tools)
#   Standalone -> /Applications
#   Samples    -> /Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander
#
# The samples are the Salamander Grand Piano's 480 note files, so a fresh
# instance plays the sampled piano rather than the fallback synth
# (SampleLibrary::defaultFolder searches that folder after the user's own).
#
# It is a distribution installer with a "Customize" screen, so users can
# deselect formats or the samples. All components are non-relocatable, so they
# always land in the exact folder above rather than tracking down a
# pre-existing copy. The installer admits only the Macs every packaged binary
# can run on: its architectures and minimum macOS are read from the binaries.
#
# Prerequisites: a completed Release build (see README "Building"), e.g.
#   cmake -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
#   cmake --build build --config Release
#
# Usage:
#   packaging/build_installer.sh [salamander-samples-dir]
#
# The samples folder holds Salamander's note files (A0v1.flac ... C8v16.flac):
# the Samples folder of https://github.com/sfzinstruments/SalamanderGrandPiano,
# or an existing install. Default: SAMPLES_DIR, else the user's own install at
# ~/Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander.
# Only the note files are packaged; the release and string-resonance samples
# are not played by the plugin.
#
# Environment overrides:
#   BUILD_DIR          build tree                (default: <repo>/build)
#   VERSION            installer version         (default: parsed from CMakeLists.txt)
#   BUILD_NUMBER       appended to the component versions (default: 0)
#   OUTPUT             output .pkg path          (default: <BUILD_DIR>/installer/ZandersPiano-macOS-v<VERSION>-Installer.pkg)
#   SAMPLES_DIR        Salamander note files     (default: see above)
#   CODESIGN_IDENTITY  "Developer ID Application: Name (TEAMID)" to sign the bundles
#                      with (default "-": ad-hoc, fine on the Mac it was built on)
#   SIGN_IDENTITY      "Developer ID Installer: Name (TEAMID)" to sign the .pkg
#                      (leave unset for an unsigned build)
#   NOTARY_PROFILE     notarytool keychain profile; when set (with both
#                      identities) the .pkg is notarised and stapled
#   REQUIRE_UNIVERSAL  1 to fail unless every binary has both arm64 and x86_64
#
set -euo pipefail

if [[ $# -gt 1 || "${1:-}" == "-h" || "${1:-}" == "--help" ]]; then
  awk 'NR > 1 && /^#/ { sub(/^# ?/, ""); print; next } NR > 1 { exit }' "$0"
  exit 2
fi

# --- Resolve paths -----------------------------------------------------------
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
BUILD_DIR="${BUILD_DIR:-$REPO_ROOT/build}"
REL="$BUILD_DIR/ZandersPiano_artefacts/Release"

# --- Config ------------------------------------------------------------------
PRODUCT="Zanders Piano"
PKG_BASE="com.zandersaudio.zanderspiano"
BUILD_NUMBER="${BUILD_NUMBER:-0}"
CODESIGN_IDENTITY="${CODESIGN_IDENTITY:--}"

if [[ -z "${VERSION:-}" ]]; then
  VERSION="$(grep -Eo 'project\(ZandersPiano VERSION [0-9]+\.[0-9]+\.[0-9]+' \
    "$REPO_ROOT/CMakeLists.txt" | grep -Eo '[0-9]+\.[0-9]+\.[0-9]+' | head -1)"
fi
[[ -n "$VERSION" ]] || { echo "error: could not determine VERSION" >&2; exit 1; }
PKG_VERSION="$VERSION.$BUILD_NUMBER"

OUTPUT="${OUTPUT:-$BUILD_DIR/installer/ZandersPiano-macOS-v${VERSION}-Installer.pkg}"

SAMPLES_SRC="${1:-${SAMPLES_DIR:-$HOME/Library/Application Support/Zanders Audio/Zanders Piano/Samples/Salamander}}"
if [[ ! -d "$SAMPLES_SRC" ]]; then
  echo "error: no Salamander samples at: $SAMPLES_SRC" >&2
  echo "       pass the folder holding A0v1.flac ... C8v16.flac (see the usage above)." >&2
  exit 1
fi
SAMPLES_SRC="$(cd "$SAMPLES_SRC" && pwd)"

VST3="$REL/VST3/$PRODUCT.vst3"
AU="$REL/AU/$PRODUCT.component"
AAX="$REL/AAX/$PRODUCT.aaxplugin"
APP="$REL/Standalone/$PRODUCT.app"

BINARIES=()
for b in "$VST3" "$AU" "$AAX" "$APP"; do
  if [[ ! -d "$b" ]]; then
    echo "error: missing build artifact: $b" >&2
    echo "       build the Release config first (see README > Building)." >&2
    exit 1
  fi
  exe="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleExecutable' "$b/Contents/Info.plist")"
  BINARIES+=("$b/Contents/MacOS/$exe")
done

# --- Which Macs the binaries run on -------------------------------------------
# Architectures every binary has. A native-only local build gives a package for
# that architecture only, not one that also admits Macs it can't run on.
ARCHS=""
for arch in arm64 x86_64; do
  in_all=1
  for bin in "${BINARIES[@]}"; do
    lipo -archs "$bin" | tr ' ' '\n' | grep -qx "$arch" || in_all=0
  done
  [[ "$in_all" -eq 1 ]] && ARCHS="${ARCHS:+$ARCHS,}$arch"
done
[[ -n "$ARCHS" ]] || { echo "error: the binaries share no architecture" >&2; exit 1; }
if [[ "${REQUIRE_UNIVERSAL:-0}" == "1" && "$ARCHS" != "arm64,x86_64" ]]; then
  echo "error: REQUIRE_UNIVERSAL is set but the binaries only cover: $ARCHS" >&2
  exit 1
fi

# The oldest macOS the package can run on. Per architecture, that is the newest
# minimum among the binaries' slices for it (from LC_BUILD_VERSION's minos or,
# for targets before 10.14, LC_VERSION_MIN_MACOSX); the installer takes the
# lowest of those. An arm64 slice says 11.0 even when built for 10.13, but every
# Apple Silicon Mac runs 11 or later, so Intel Macs back to the x86_64 slices'
# minimum are still admitted.
min_macos_for_arch () {  # $1 = architecture
  local bin
  for bin in "${BINARIES[@]}"; do
    otool -arch "$1" -l "$bin" | awk '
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
[[ -n "$MIN_MACOS" ]] || { echo "error: could not read the minimum macOS from the binaries" >&2; exit 1; }
echo "==> Binaries: $ARCHS, macOS $MIN_MACOS or later"

# --- Samples: Salamander, 30 root notes x 16 velocity layers -----------------
NOTE_RE='^[A-G]#?[0-9]v[0-9]+\.flac$'
NOTE_COUNT="$(ls "$SAMPLES_SRC" | grep -cE "$NOTE_RE" || true)"
if [[ "$NOTE_COUNT" -ne 480 ]]; then
  echo "error: expected 480 Salamander note files in $SAMPLES_SRC, found $NOTE_COUNT" >&2
  exit 1
fi

# --- Stage each part under a root that mirrors its install destination --------
# Staged in a temporary folder, not the build tree: in a synced folder (iCloud
# Drive's ~/Documents, for one) the File Provider puts Finder info back on the
# bundles after they're cleaned, and codesign then rejects their signatures.
WORK="$(mktemp -d "${TMPDIR:-/tmp}/zanderspiano-pkg.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
COMP="$WORK/components"
ROOTS="$WORK/roots"
rm -f "$OUTPUT"
mkdir -p "$COMP" "$ROOTS/vst3" "$ROOTS/au" "$ROOTS/aax" "$ROOTS/app" "$ROOTS/samples/Salamander" \
         "$WORK/resources" "$(dirname "$OUTPUT")"

echo "==> Staging plug-ins"
ditto --norsrc "$VST3" "$ROOTS/vst3/$PRODUCT.vst3"
ditto --norsrc "$AU"   "$ROOTS/au/$PRODUCT.component"
ditto --norsrc "$AAX"  "$ROOTS/aax/$PRODUCT.aaxplugin"
ditto --norsrc "$APP"  "$ROOTS/app/$PRODUCT.app"

# The linker signs only the executable inside each bundle, which leaves the AU
# with a signature that says its resources are missing. Sign every bundle as a
# whole so `codesign --verify` passes and hosts accept it.
echo "==> Signing bundles ($CODESIGN_IDENTITY)"
SIGN_ARGS=(--force --deep --sign "$CODESIGN_IDENTITY")
if [[ "$CODESIGN_IDENTITY" != "-" ]]; then
  SIGN_ARGS+=(--options runtime --timestamp)
fi
for b in "$ROOTS/vst3/$PRODUCT.vst3" "$ROOTS/au/$PRODUCT.component" "$ROOTS/aax/$PRODUCT.aaxplugin" \
         "$ROOTS/app/$PRODUCT.app"; do
  xattr -cr "$b"
  codesign "${SIGN_ARGS[@]}" "$b"
  codesign --verify --deep --strict "$b"
done

echo "==> Staging $NOTE_COUNT Salamander note samples"
ls "$SAMPLES_SRC" | grep -E "$NOTE_RE" | while IFS= read -r f; do
  cp "$SAMPLES_SRC/$f" "$ROOTS/samples/Salamander/$f"
done
cp "$SCRIPT_DIR/SALAMANDER-CREDITS.txt" "$ROOTS/samples/Salamander/CREDITS.txt"
chmod -R a+rX "$ROOTS"

# --- Force non-relocatable installs (always land in the exact folder) --------
# pkgbuild marks bundles relocatable by default: if Installer finds another copy
# with the same bundle ID anywhere on the disk (a build folder, a copy in
# ~/Library/Audio/Plug-Ins), it updates THAT copy instead. -replace also inserts
# the key where pkgbuild left it out (it does for some bundle types).
mk_plist () {  # $1 = staging root, $2 = output component plist
  pkgbuild --analyze --root "$1" "$2" >/dev/null
  local i=0
  while /usr/libexec/PlistBuddy -c "Print :$i" "$2" >/dev/null 2>&1; do
    plutil -replace "$i.BundleIsRelocatable" -bool NO "$2"
    i=$((i + 1))
  done
}
mk_plist "$ROOTS/vst3" "$WORK/vst3.plist"
mk_plist "$ROOTS/au"   "$WORK/au.plist"
mk_plist "$ROOTS/aax"  "$WORK/aax.plist"
mk_plist "$ROOTS/app"  "$WORK/app.plist"

# --- Build the five component packages ----------------------------------------
echo "==> Building component packages"
pkgbuild --root "$ROOTS/vst3" --component-plist "$WORK/vst3.plist" \
  --identifier "$PKG_BASE.vst3" --version "$PKG_VERSION" --ownership recommended \
  --install-location "/Library/Audio/Plug-Ins/VST3" "$COMP/ZandersPiano-VST3.pkg"

pkgbuild --root "$ROOTS/au" --component-plist "$WORK/au.plist" \
  --identifier "$PKG_BASE.au" --version "$PKG_VERSION" --ownership recommended \
  --install-location "/Library/Audio/Plug-Ins/Components" "$COMP/ZandersPiano-AU.pkg"

pkgbuild --root "$ROOTS/aax" --component-plist "$WORK/aax.plist" \
  --identifier "$PKG_BASE.aax" --version "$PKG_VERSION" --ownership recommended \
  --install-location "/Library/Application Support/Avid/Audio/Plug-Ins" "$COMP/ZandersPiano-AAX.pkg"

pkgbuild --root "$ROOTS/app" --component-plist "$WORK/app.plist" \
  --identifier "$PKG_BASE.standalone" --version "$PKG_VERSION" --ownership recommended \
  --install-location "/Applications" "$COMP/ZandersPiano-Standalone.pkg"

pkgbuild --root "$ROOTS/samples" \
  --identifier "$PKG_BASE.samples" --version "$PKG_VERSION" --ownership recommended \
  --install-location "/Library/Application Support/Zanders Audio/Zanders Piano/Samples" \
  "$COMP/ZandersPiano-Samples.pkg"

# --- Distribution definition (title + per-part Customize choices) ------------
cp "$SCRIPT_DIR/welcome.html"           "$WORK/resources/welcome.html"
cp "$SCRIPT_DIR/SALAMANDER-CREDITS.txt" "$WORK/resources/license.txt"

cat > "$WORK/distribution.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<installer-gui-script minSpecVersion="2">
    <title>$PRODUCT $VERSION</title>
    <organization>com.zandersaudio</organization>
    <welcome file="welcome.html" mime-type="text/html"/>
    <license file="license.txt" mime-type="text/plain"/>
    <options customize="allow" require-scripts="false" hostArchitectures="$ARCHS"/>
    <domains enable_anywhere="false" enable_currentUserHome="false" enable_localSystem="true"/>
    <volume-check>
        <allowed-os-versions><os-version min="$MIN_MACOS"/></allowed-os-versions>
    </volume-check>
    <choices-outline>
        <line choice="vst3"/>
        <line choice="au"/>
        <line choice="aax"/>
        <line choice="standalone"/>
        <line choice="samples"/>
    </choices-outline>
    <choice id="vst3" title="VST3 Plug-In" description="Installs to /Library/Audio/Plug-Ins/VST3">
        <pkg-ref id="$PKG_BASE.vst3"/>
    </choice>
    <choice id="au" title="Audio Unit (AU)" description="Installs to /Library/Audio/Plug-Ins/Components">
        <pkg-ref id="$PKG_BASE.au"/>
    </choice>
    <choice id="aax" title="AAX Plug-In (Pro Tools)" description="Installs to /Library/Application Support/Avid/Audio/Plug-Ins">
        <pkg-ref id="$PKG_BASE.aax"/>
    </choice>
    <choice id="standalone" title="Standalone App" description="Installs to /Applications">
        <pkg-ref id="$PKG_BASE.standalone"/>
    </choice>
    <choice id="samples" title="Salamander Grand Piano Samples" description="About 700 MB, in /Library/Application Support/Zanders Audio/Zanders Piano. Without them the piano plays its synthesized voice.">
        <pkg-ref id="$PKG_BASE.samples"/>
    </choice>
    <pkg-ref id="$PKG_BASE.vst3" version="$PKG_VERSION">ZandersPiano-VST3.pkg</pkg-ref>
    <pkg-ref id="$PKG_BASE.au" version="$PKG_VERSION">ZandersPiano-AU.pkg</pkg-ref>
    <pkg-ref id="$PKG_BASE.aax" version="$PKG_VERSION">ZandersPiano-AAX.pkg</pkg-ref>
    <pkg-ref id="$PKG_BASE.standalone" version="$PKG_VERSION">ZandersPiano-Standalone.pkg</pkg-ref>
    <pkg-ref id="$PKG_BASE.samples" version="$PKG_VERSION">ZandersPiano-Samples.pkg</pkg-ref>
</installer-gui-script>
XML

# --- Combine into the final product installer --------------------------------
# (Two branches rather than an array so an unset SIGN_IDENTITY stays clean under
# `set -u` on macOS's bash 3.2, where empty-array expansion is "unbound".)
echo "==> Building installer"
if [[ -n "${SIGN_IDENTITY:-}" ]]; then
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$COMP" --sign "$SIGN_IDENTITY" --timestamp "$OUTPUT"
else
  productbuild --distribution "$WORK/distribution.xml" --resources "$WORK/resources" \
    --package-path "$COMP" "$OUTPUT"
fi

if [[ -n "${NOTARY_PROFILE:-}" ]]; then
  if [[ "$CODESIGN_IDENTITY" == "-" || -z "${SIGN_IDENTITY:-}" ]]; then
    echo "error: NOTARY_PROFILE needs CODESIGN_IDENTITY and SIGN_IDENTITY too" >&2
    exit 1
  fi
  echo "==> Notarising"
  xcrun notarytool submit "$OUTPUT" --keychain-profile "$NOTARY_PROFILE" --wait
  xcrun stapler staple "$OUTPUT"
fi

echo "Built installer: $OUTPUT ($(du -h "$OUTPUT" | cut -f1))"
