#!/usr/bin/env bash
# Makes the AppImage of Silver Dawn for Linux: the program in one file, to be
# started without unpacking or setup (on a Steam Deck too, as a non-Steam
# game in Game Mode).
#
#   tools/release/make_appimage.sh "<package folder>" <AppImage to write> [<tools folder>]
#
# The package folder is the one the release's tar.gz holds ("Silver Dawn":
# the program, the builder, Silver Dusk in its folder, the licences and the
# README). It goes into the image as it is, in usr/lib/silver-dawn, so that
# the program finds the builder and Silver Dusk beside it as in the tar.gz.
# AppRun is the program itself (a link to it): the AppImage's runtime starts
# it with the AppImage's arguments, nothing in between.
#
# Nothing else is bundled: the program has SDL built in and needs only the
# C library of the system; the libraries it loads while it runs (the window
# systems', the graphics driver's Vulkan, sound, controllers) must be the
# system's own, to match its hardware. Python, which builds the game at the
# first start, is the system's too (SteamOS has it), and the compiler is
# fetched by the builder, into a temporary folder.
#
# appimagetool and the AppImage runtime are fetched pinned, and checked,
# into the tools folder (a temporary one by default). The image is read-only
# while it runs: the program keeps everything in the user data folder
# (~/.local/share/silver-dawn), as the tar.gz does.
set -euo pipefail

if [ $# -lt 2 ]; then
  echo "usage: $0 <package folder> <AppImage to write> [<tools folder>]" >&2
  exit 2
fi
package=$(cd "$1" && pwd)
out=$2
root=$(cd "$(dirname "$0")/../.." && pwd)

# appimagetool 1.9.1 and the type 2 runtime of 2025-11-08 (static: it needs
# no libfuse on the player's system, only the kernel's FUSE and fusermount).
appimagetool_url=https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage
appimagetool_sha256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0
runtime_url=https://github.com/AppImage/type2-runtime/releases/download/20251108/runtime-x86_64
runtime_sha256=2fca8b443c92510f1483a883f60061ad09b46b978b2631c807cd873a47ec260d

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
tools=${3:-$work/tools}
mkdir -p "$tools"
fetch() {  # url sha256 file
  if [ ! -f "$3" ] || ! echo "$2  $3" | sha256sum -c --status -; then
    curl -fsSL --retry 2 -o "$3" "$1"
  fi
  echo "$2  $3" | sha256sum -c -
}
fetch "$appimagetool_url" "$appimagetool_sha256" "$tools/appimagetool-x86_64.AppImage"
fetch "$runtime_url" "$runtime_sha256" "$tools/runtime-x86_64"
chmod +x "$tools/appimagetool-x86_64.AppImage"

test -x "$package/silver-dawn"
app="$work/Silver Dawn.AppDir"
mkdir -p "$app/usr/lib" "$app/usr/share/applications" "$app/usr/share/icons/hicolor/256x256/apps" \
  "$app/usr/share/icons/hicolor/scalable/apps"
cp -a "$package" "$app/usr/lib/silver-dawn"
ln -s usr/lib/silver-dawn/silver-dawn "$app/AppRun"

# The menu entry and the icon: at the top, where the runtime and appimagetool
# look for them, and in usr/share, where desktops that integrate AppImages do.
cp "$root/tools/release/silver-dawn.desktop" "$app/silver-dawn.desktop"
cp "$root/tools/release/silver-dawn.desktop" "$app/usr/share/applications/silver-dawn.desktop"
rsvg-convert -w 256 -h 256 -o "$app/silver-dawn.png" "$root/src/app/icon/silver-dawn.svg"
cp "$app/silver-dawn.png" "$app/usr/share/icons/hicolor/256x256/apps/silver-dawn.png"
cp "$root/src/app/icon/silver-dawn.svg" "$app/usr/share/icons/hicolor/scalable/apps/silver-dawn.svg"
ln -s silver-dawn.png "$app/.DirIcon"

# appimagetool is an AppImage itself: run unpacked, so that the machine
# making it needs no FUSE. No update information is embedded: the program
# updates its AppImage itself (src/app/self_update.h).
rm -f "$out"
ARCH=x86_64 APPIMAGE_EXTRACT_AND_RUN=1 "$tools/appimagetool-x86_64.AppImage" --no-appstream \
  --runtime-file "$tools/runtime-x86_64" "$app" "$out"
chmod 755 "$out"
ls -l "$out"
