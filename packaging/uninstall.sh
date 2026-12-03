#!/bin/bash
#
# Removes Zanders Piano from a Mac: what the installer put there (the samples
# included), and copies of the plug-ins in any user's own
# ~/Library/Audio/Plug-Ins (where a hand-copied or locally built one would be,
# and where a host would keep finding it).
#
# It is the postinstall script of the uninstaller package that
# build_uninstaller.sh builds, so Installer runs it as root with the target
# volume as $3. It also runs on its own:
#
#   sudo packaging/uninstall.sh
#
# Kept: settings and presets, and sample libraries a user added to their own
# ~/Library/Application Support/Zanders Audio/Zanders Piano/Samples.
#
set -u
shopt -s nullglob

TARGET="${3:-/}"
TARGET="${TARGET%/}"            # "" for the startup disk, so paths read "$TARGET/Library/..."
[[ -d "$TARGET/" ]] || { echo "No volume at '$TARGET/'" >&2; exit 1; }

PRODUCT="Zanders Piano"
SUPPORT="Library/Application Support/Zanders Audio"

# Relative to the volume: what the installer installs.
SYSTEM_ITEMS=(
  "Library/Audio/Plug-Ins/VST3/$PRODUCT.vst3"
  "Library/Audio/Plug-Ins/Components/$PRODUCT.component"
  "Library/Application Support/Avid/Audio/Plug-Ins/$PRODUCT.aaxplugin"
  "Applications/$PRODUCT.app"
  "$SUPPORT/$PRODUCT/Samples"
)
# Relative to each user's home folder.
USER_ITEMS=(
  "Library/Audio/Plug-Ins/VST3/$PRODUCT.vst3"
  "Library/Audio/Plug-Ins/Components/$PRODUCT.component"
)
RECEIPTS=(
  com.zandersaudio.zanderspiano.vst3
  com.zandersaudio.zanderspiano.au
  com.zandersaudio.zanderspiano.aax
  com.zandersaudio.zanderspiano.standalone
  com.zandersaudio.zanderspiano.samples
)

remove () {
  if [[ -e "$1" || -L "$1" ]]; then
    rm -rf -- "$1" && echo "Removed $1"
  fi
}

for item in "${SYSTEM_ITEMS[@]}"; do
  remove "$TARGET/$item"
done
# The samples' folders, once nothing else is in them.
rmdir "$TARGET/$SUPPORT/$PRODUCT" "$TARGET/$SUPPORT" 2>/dev/null || true

for home in "$TARGET"/Users/*/; do
  [[ "$(basename "$home")" == "Shared" ]] && continue
  for item in "${USER_ITEMS[@]}"; do
    remove "${home%/}/$item"
  done
done

# Forget the installer's receipts, so macOS no longer lists Zanders Piano as installed.
for id in "${RECEIPTS[@]}"; do
  if pkgutil --volume "$TARGET/" --pkg-info "$id" >/dev/null 2>&1; then
    pkgutil --volume "$TARGET/" --forget "$id" >/dev/null && echo "Forgot receipt $id"
  fi
done

# Make hosts drop the removed Audio Unit from their lists (macOS restarts it).
if [[ -z "$TARGET" ]]; then
  killall -9 AudioComponentRegistrar >/dev/null 2>&1 || true
fi

echo "$PRODUCT is uninstalled."
exit 0
