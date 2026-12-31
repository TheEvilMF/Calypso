# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""Matches without the game: who does what nobody can do is found, and nobody else ever.   python -I tests/report/report_test.py [matches of each kind, 6 [only honest ones, from this number on [, from this kind on [, to this one]]]]
    report_test.py [n] cars 99: only the cheaters in each of the added cars.
    report_test.py text <n>: only the text of one match, as the server gets it (0 honest, 1 and more: a cheater).
report_test.cpp says what is played."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.normpath(f'{HERE}/../../src')
ENV = os.environ.get('TM_ENV_BAT', os.path.normpath(f'{HERE}/../../../tools/env.bat'))
many = sys.argv[1] if len(sys.argv) > 1 else '6'
with tempfile.TemporaryDirectory() as d:
    exe = os.path.join(d, 'report_test.exe')
    bat = os.path.join(d, 'make.bat')
    with open(bat, 'w', encoding='mbcs') as f:
        f.write(f'@call "{ENV}"\n@clang-cl /nologo /std:c++20 /O2 /EHsc /W4 -Wno-missing-field-initializers /I"{SRC}" "{HERE}\\report_test.cpp" "{SRC}\\tm_report_core.cpp" /Fe"{exe}" /Fo"{d}\\\\"\n')
    r = subprocess.run(['cmd', '/c', bat], capture_output=True, text=True, errors='replace')
    if r.returncode:
        sys.exit(r.stdout + r.stderr)
    if r.stdout.strip() or r.stderr.strip():
        print(r.stdout + r.stderr, file=sys.stderr)
    sys.exit(subprocess.run([exe, many, *sys.argv[2:5]], creationflags=0x4000).returncode)      # below normal
