"""Calypso-Linux-sources.tar: the source of the LGPL parts that the AppImage carries, for the release (it lies beside the AppImage). The files are the makers' own archives as they were loaded; sources.json names them.

  python -I -X utf8 tools/linux/sources.py <folder with the files of sources.json> <out>/Calypso-Linux-sources.tar

Nothing is loaded and nothing is unpacked here. A file that is missing or not the one of sources.json stops it. The same files make the same tar."""
import hashlib, io, json, os, sys, tarfile
HERE = os.path.dirname(os.path.abspath(__file__)); TOP = 'Calypso-Linux-sources/'
README = """THE SOURCE CODE OF PARTS OF CALYPSO FOR LINUX

Calypso.AppImage carries programs that others made. Four of them are under the GNU Lesser General Public License 2.1 (or later): Wine, vkd3d-proton, FFmpeg and libfuse. This is their source code, with everything that belongs to it, in the versions the AppImage carries: the makers' own archives, unchanged. You do not need any of it to play.

Which part each file belongs to, where it came from, its size and its checksum: SOURCES.txt.
The terms of all parts: the page CREDITS in Calypso, or usr/lib/calypso/licenses in the AppImage ("--appimage-extract" unpacks it).

How they belong together
  Wine            unpack wine-proton-wine-11.0-3.tar.gz, put the change of the builder in (fix-proton-compilation-and-version-output.patch in Wine-Builds-proton-11.0-3.tar.gz), then its build_wine.sh says how it is built. The build loads vk.xml and video.xml by itself; here they are.
  vkd3d-proton    unpack vkd3d-proton-3.2.tar.gz, then put the other five into the folders that SOURCES.txt names. Its README says how it is built.
  FFmpeg          unpack chromium-ffmpeg-9db86ce5.tar.gz, put the changes of Electron in, in the order of the file .patches. It is built as a part of Electron 45.8.2 (https://github.com/electron/electron/tree/v45.8.2): the target "ffmpeg", which gives libffmpeg.so.
  libfuse         unpack fuse-3.15.0.tar.xz, put patches/libfuse/mount.c.diff of type2-runtime-20251108.tar.gz in. The scripts of type2-runtime build the whole runtime, with squashfuse.

To use one that you have changed
  Wine, vkd3d-proton (and DXVK)
      make a folder with wine/ in it (bin, lib and share of your build), dxvk/x64/ and vkd3d/x64/ (their DLLs). What you do not change you find in the AppImage, in usr/lib/calypso/runtime. Copy film/, fonts/ and id.txt from there, too. Then
          CALYPSO_RUNTIME=/path/to/that/folder ./Calypso-x86_64.AppImage
      When the Windows part was made with another Wine before: once with --repair behind it.
  FFmpeg
          CALYPSO_FFMPEG=/path/to/libffmpeg.so ./Calypso-x86_64.AppImage
      (for the films of the game; a libavcodec.so does as well). For the window: put your libffmpeg.so in the place of usr/lib/calypso/window/libffmpeg.so in the unpacked AppImage and start its AppRun.
  libfuse
      build the runtime with it, unpack the AppImage with --appimage-extract, pack squashfs-root with mksquashfs (-comp zstd), and put your runtime in front:  cat runtime-x86_64 calypso.squashfs > Calypso-x86_64.AppImage

Not in here: the source of Chromium, which draws the window (Electron). A few files of its page engine are under the LGPL as well. It is many gigabytes; the version is 156.0.8078.159, at https://chromium.googlesource.com/chromium/src/+/refs/tags/156.0.8078.159

Questions: https://github.com/TheEvilMF/Calypso/issues
"""

def sha(p):
    with open(p, 'rb') as f: return hashlib.file_digest(f, 'sha256').hexdigest()

def main():
    if len(sys.argv) != 3: sys.exit(__doc__)
    at, out = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2]); files = json.load(open(os.path.join(HERE, 'sources.json'), encoding='utf-8'))['files']
    for f in files:
        p = os.path.join(at, *f['name'].split('/'))
        if not os.path.isfile(p): sys.exit('sources: missing: ' + p)
        if os.path.getsize(p) != f['bytes'] or sha(p) != f['sha256']: sys.exit('sources: not the file of sources.json: ' + p)
    text = 'SOURCES\n\nName in this file, the part it belongs to, where it came from (December 2026), bytes, SHA-256.\n' + ''.join('\n%s\n  %s\n  %s\n  %d\n  %s\n' % (f['name'], f['part'], f['url'], f['bytes'], f['sha256']) for f in files)
    def add(t, name, size, body): i = tarfile.TarInfo(TOP + name); i.size = size; i.mode = 0o644; t.addfile(i, body)      # (no date, no owner)
    with tarfile.open(out + '.new', 'w', format=tarfile.USTAR_FORMAT) as t:
        for name, s in (('README.txt', README), ('SOURCES.txt', text)): b = s.encode(); add(t, name, len(b), io.BytesIO(b))
        for f in files:
            with open(os.path.join(at, *f['name'].split('/')), 'rb') as b: add(t, f['name'], f['bytes'], b)
    os.replace(out + '.new', out); print('%s: %d files, %d bytes, SHA-256 %s' % (out, len(files) + 2, os.path.getsize(out), sha(out)))

main()
