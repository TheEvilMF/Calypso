# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""pgo_names.py <merged.profdata> <out.profdata> [llvm-profdata.exe]: a speed profile that fits in every folder.

The profile keeps each static function under "<full path of its file>;<name>". So a build in another folder (a tree, a release, a player's PC) found no profile for any
static function -- the renderer's and the SPU regions' among them, 2,287 in all -- and the compiler said nothing. Here every path is cut to what lies below the
project's folder ("ps3recomp\\libs\\video\\rsx_live_draw.c;..."); tools/pgo_use.cmake has the compiler cut its own names the same way."""
import os, re, subprocess, sys

src, dst = sys.argv[1:3]
tool = sys.argv[3] if len(sys.argv) > 3 else r'C:\Program Files\LLVM\bin\llvm-profdata.exe'
text = dst + '.txt'
subprocess.run([tool, 'merge', '--text', src, '-o', text], check=True)
data = open(text, 'rb').read()
data, n = re.subn(rb'(?m)^[A-Za-z]:[\\/][^;\r\n]*?[\\/](?=(?:twistedmetal|ps3recomp|tmrs)[\\/])', b'', data)
left = len(re.findall(rb'(?m)^[A-Za-z]:[\\/]', data))
open(text, 'wb').write(data)
subprocess.run([tool, 'merge', text, '-o', dst + '.part'], check=True)
os.replace(dst + '.part', dst)
os.remove(text)
print(f'pgo_names: {n} names of static functions cut to the project\'s folder, {left} with another path; {os.path.getsize(dst) / 1e6:.1f} MB')
