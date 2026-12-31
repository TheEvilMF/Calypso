#!/usr/bin/env python3
# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The FIFO walker leaves out a word that cannot be a packet header, also when the
live renderer's inner loop sees it first (libs/video/tests/test_gcm_stray_header.c,
which compiles cellGcmSys.c and the text of rsx_live_draw_walk in)."""
import os
from pathlib import Path
import platform
import shutil
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
video = root / 'libs/video'
if platform.machine().lower() not in ('x86_64', 'amd64'):
    print('SKIP: the inner loop is SSE code')
    raise SystemExit(0)
windows = os.name == 'nt'
cc = os.environ.get('CC') or (shutil.which('clang') or r'C:\Program Files\LLVM\bin\clang.exe' if windows else 'cc')
text = (video / 'rsx_live_draw.c').read_text(encoding='utf-8', errors='replace')
start = text.index('u32 rsx_live_draw_walk(const u8* p')
with tempfile.TemporaryDirectory(prefix='gcm-stray-header-') as tmp:
    loop = Path(tmp) / 'fast_loop.inc'
    loop.write_text(text[start:text.index('\n}\n', start) + 3], encoding='utf-8')
    binary = Path(tmp) / ('test.exe' if windows else 'test')
    linker = ['-lws2_32', '-lwinmm', '-luser32', '-ldbghelp'] if windows else ['-Wl,--gc-sections', '-pthread', '-lm']
    subprocess.run([cc, '-std=gnu17', '-O2', '-UNDEBUG', '-w', '-mssse3', '-ffunction-sections', '-fdata-sections',
                    '-DFAST_LOOP="%s"' % loop.as_posix(), '-I' + str(root / 'include'), '-I' + str(video),
                    str(video / 'tests/test_gcm_stray_header.c'), str(video / 'rsx_dispatch.c'), *linker,
                    '-o', str(binary)], check=True)
    result = subprocess.run([str(binary)], timeout=120, capture_output=True, text=True)
    print('\n'.join(l for l in result.stdout.splitlines() if l.startswith(('FAIL', '[gcm_stray'))))
    if result.returncode:
        print(result.stderr[-1500:])
        raise SystemExit('test_gcm_stray_header failed (%d)' % result.returncode)
