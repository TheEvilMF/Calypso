#!/bin/bash
# Calypso.AppImage out of the Linux package (make_player.py) and the parts of others (get_parts.py). Runs under Linux; needs mksquashfs, and gcc for the small Linux half of the films' decoder (film/film.h).
#   make_appimage.sh <Calypso-Linux folder> <parts folder> <out folder> [--test]
# --test: goes on without parts that are not there and says which; what comes out then is no AppImage for players.
set -e
here=$(cd "$(dirname "$0")" && pwd); player=$1 parts=$2 out=$3 test=$4
[ -f "$player/engine/release.json" ] && [ -n "$out" ] || { sed -n 2,4p "$0"; exit 1; }
missing=(); need() { [ -e "$1" ] || missing+=("$2"); }
need "$parts/wine/bin/wine" "Wine"; need "$parts/dxvk/x64/d3d11.dll" "DXVK"; need "$parts/vkd3d/x64/d3d12.dll" "vkd3d-proton"; need "$parts/window/electron" "Electron"; need "$parts/runtime-x86_64" "the AppImage runtime"
if [ ${#missing[@]} -gt 0 ]; then printf 'missing: %s\n' "${missing[@]}"; [ "$test" = --test ] || exit 1; fi
version=$(sed -n 's/.*"version": *"\([^"]*\)".*/\1/p' "$player/engine/release.json" | head -1)
dir=$out/AppDir; rm -rf "$dir"; lib=$dir/usr/lib/calypso; mkdir -p "$lib/runtime" "$lib/licenses" "$dir/usr/share/applications" "$dir/usr/share/metainfo" "$dir/usr/share/icons/hicolor/256x256/apps"
cp -r "$player" "$lib/player"; find "$lib/player" -type f -exec chmod 644 {} +; chmod 755 "$lib/player/engine/linux/calypso"
if [ -d "$parts/wine" ]; then
  cp -a "$parts/wine" "$lib/runtime/wine"; rm -rf "$lib/runtime/wine/include" "$lib/runtime/wine/share/man"
  sed -n 's/^ "id": "\(.*\)",/\1/p' "$here/parts.json" > "$lib/runtime/id.txt"
fi
for p in dxvk vkd3d; do if [ -d "$parts/$p/x64" ]; then mkdir -p "$lib/runtime/$p"; cp -r "$parts/$p/x64" "$lib/runtime/$p/"; fi; done
if [ -f "$here/film/calypso_film.dll" ]; then      # made by make_player.py
  mkdir -p "$lib/runtime/film/x86_64-windows" "$lib/runtime/film/x86_64-unix"; cp "$here/film/calypso_film.dll" "$lib/runtime/film/x86_64-windows/"
  gcc -O2 -Wall -fPIC -shared -fvisibility=hidden -s -Wl,--build-id=none -ffile-prefix-map="$here"=. -o "$lib/runtime/film/x86_64-unix/calypso_film.so" "$here/film/film_unix.c" -l:libdl.so.2
else echo "missing: film/calypso_film.dll (make_player.py makes it)"; [ "$test" = --test ] || exit 1; fi
for p in extra fonts; do if [ -d "$parts/$p" ]; then cp -r "$parts/$p" "$lib/runtime/$p"; fi; done
if [ -d "$parts/window" ]; then
  cp -a "$parts/window" "$lib/window"; rm -f "$lib/window/chrome-sandbox" "$lib/window/resources/default_app.asar.bak"
  find "$lib/window/locales" -type f ! -name 'en-US.pak' -delete 2>/dev/null || true; cp "$lib/window/LICENSE" "$lib/licenses/Electron.txt"; mv "$lib/window/LICENSES.chromium.html" "$lib/licenses/"
fi
cp "$here"/licenses/* "$lib/licenses/"; cp "$here/Linux-parts.txt" "$lib/licenses/"
install -m 755 "$here/AppRun" "$dir/AppRun"; sed -i 's/\r$//' "$dir/AppRun"
for f in "$dir/calypso.desktop" "$dir/usr/share/applications/calypso.desktop"; do sed 's/\r$//' "$here/calypso.desktop" > "$f"; done; echo "X-AppImage-Version=$version" >> "$dir/calypso.desktop"
sed "s/\r$//; s/@VERSION@/$version/; s/@DATE@/$(date +%F)/" "$here/io.github.theevilmf.Calypso.metainfo.xml" > "$dir/usr/share/metainfo/io.github.theevilmf.Calypso.metainfo.xml"
cp "$here/calypso.png" "$dir/calypso.png"; cp "$here/calypso.png" "$dir/usr/share/icons/hicolor/256x256/apps/"; ln -s calypso.png "$dir/.DirIcon"
# what one PC has made for itself goes to nobody: the number a player's name hangs on, keys, settings (tools/update_list.py, private; here once more, for whatever has come in since)
own=$( { find "$dir" -iname 'calypso.key*' -o -iname 'calypso_key*' -o -iname 'calypso.json*' -o -iname 'house.json' -o -iname 'update_key*'; find "$lib/player" -iname '*.pem' -o -iname '*.key' -o -iname 'input.cfg' -o -iname 'setup.json'; } | head -5)
[ -z "$own" ] || { echo "not for players: $own"; exit 1; }
# the same files make the same AppImage: no dates, no names of who built it
rm -f "$out/calypso.squashfs"; mksquashfs "$dir" "$out/calypso.squashfs" -quiet -no-progress -root-owned -noappend -comp zstd -Xcompression-level 19 -b 256K -mkfs-time 0 -all-time 0
if [ -f "$parts/runtime-x86_64" ]; then
  a=$out/Calypso-$version-x86_64.AppImage; cat "$parts/runtime-x86_64" "$out/calypso.squashfs" > "$a"; chmod 755 "$a"; rm "$out/calypso.squashfs"
  [ "$(dd if="$a" bs=1 skip=8 count=3 2>/dev/null | od -An -tx1 | tr -d ' ')" = 414902 ] || { echo "no AppImage: the runtime has no mark"; exit 1; }
  printf '%s: %s bytes, SHA-256 %s\n' "$a" "$(stat -c %s "$a")" "$(sha256sum "$a" | cut -d' ' -f1)"
else printf 'the content is packed: %s, %s bytes. The runtime in front of it is missing: no AppImage yet\n' "$out/calypso.squashfs" "$(stat -c %s "$out/calypso.squashfs")"; fi
