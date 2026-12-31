@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem The page MODS without the game: the real tm_mods_page.cpp, tm_mods_link.cpp, tm_pc_options_ui.cpp and tm_ask.cpp (bench.cpp). bench.bat <folder for the program>
call "%~dp0..\..\..\..\..\..\tools\env.bat"
set "R=%~dp0..\..\..\ps3recomp"
set "T=%~dp0..\.."
cd /d "%~1"
clang-cl /nologo /EHsc /O2 -mavx2 -std:c++20 -MD -w /DTM_EBOOT_V0106=1 /DTM_TITLE_BCUS98106=1 /DTM_US_ADDRESS_HOOKS=0 /D_CRT_SECURE_NO_WARNINGS -I"%T%\src\compat" -I"%T%\src\recomp" -I"%R%\runtime\ppu" -I"%R%\include" -I"%R%" -I"%R%\libs\misc" -I"%R%\libs\network" -I"%R%\libs\system" ^
  "%~dp0bench.cpp" "%T%\src\tm_mods_page.cpp" "%T%\src\tm_mods_link.cpp" "%T%\src\tm_pc_options_ui.cpp" "%T%\src\tm_ask.cpp" "%T%\src\tm_page_draw.cpp" /Fe:mods_bench.exe d2d1.lib dwrite.lib windowscodecs.lib ole32.lib user32.lib gdi32.lib shell32.lib advapi32.lib /link /errorlimit:0
