@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem What lies over a watched match, without the game (bench.cpp). bench.bat <folder for the program>
call "%~dp0..\..\..\tools\env.bat"
set "T=%~dp0..\.."
cd /d "%~1"
clang-cl /nologo /EHsc /O2 -mavx2 -std:c++20 -MD -w /D_CRT_SECURE_NO_WARNINGS "%~dp0bench.cpp" "%T%\src\tm_page_draw.cpp" /Fe:watch_bench.exe d2d1.lib dwrite.lib windowscodecs.lib ole32.lib user32.lib gdi32.lib
clang-cl /nologo /EHsc /O2 -mavx2 -std:c++20 -MD -w /D_CRT_SECURE_NO_WARNINGS -I"%T%\..\ps3recomp\include" "%~dp0chart.cpp" "%T%\src\tm_page_draw.cpp" /Fe:watch_chart.exe d2d1.lib dwrite.lib windowscodecs.lib ole32.lib user32.lib gdi32.lib
