# Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
"""The sound banks of 18 cars, without the game: python -I tests/car_banks/car_banks_test.py"""
import os, shutil, subprocess, sys, tempfile
HERE = os.path.dirname(os.path.abspath(__file__)); TITLE = os.path.normpath(f'{HERE}/../..')
with tempfile.TemporaryDirectory() as d:
    env = dict(x.split('=', 1) for x in subprocess.run(f'"{os.path.normpath(TITLE + "/../tools/env.bat")}" && set', shell=True, capture_output=True, text=True).stdout.splitlines() if '=' in x)
    r = subprocess.run([shutil.which('clang-cl', path=env.get('PATH') or env['Path']), '/nologo', '/O1', '/EHa', '/std:c++20', '/MD', '-mavx2', '-mfma', '/D_CRT_SECURE_NO_WARNINGS', '/DNOMINMAX', '-Wno-everything', f'/I{TITLE}/src', f'/I{TITLE}/src/recomp', f'/I{TITLE}/src/compat',
                        f'/I{TITLE}/../ps3recomp/runtime/ppu', f'{HERE}/car_banks_test.cpp', f'/Fo{d}/t.obj', f'/Fe{d}/t.exe'], cwd=d, env=env, capture_output=True, text=True)
    if r.returncode: sys.exit((r.stdout + r.stderr)[:4000])
    r = subprocess.run([f'{d}/t.exe'], capture_output=True, text=True, timeout=600); print(r.stdout[-3000:]); sys.exit(r.returncode)
