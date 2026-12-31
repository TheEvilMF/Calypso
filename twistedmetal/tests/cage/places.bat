@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem tests\cage\places.bat [folder for the exe]    starts and returns without the game: several PCs, many deaths at once
call "%~dp0..\..\..\tools\env.bat" >nul
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%TEMP%"
clang-cl /nologo /std:c++20 /EHsc /O1 -D_CRT_SECURE_NO_WARNINGS "%~dp0places_bench.cpp" "/Fe%OUT%\cage_places_bench.exe" "/Fo%OUT%\cage_places_bench.obj" || exit /b 1
"%OUT%\cage_places_bench.exe"
if errorlevel 1 exit /b 1
set "R=%~dp0..\..\..\ps3recomp"
if "%~2"=="" exit /b 0
rem the file itself on the disc's own points: the second word is the folder with times.pts and park.pts
clang-cl /nologo /std:c++20 /EHsc /O1 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -D_CRT_SECURE_NO_WARNINGS -DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 "-I%~dp0..\..\src\compat" "-I%~dp0..\..\src\recomp" "-I%R%\runtime\ppu" "-I%R%\include" "%~dp0places_test.cpp" "/Fe%OUT%\places_test.exe" "/Fo%OUT%\places_test.obj" || exit /b 1
"%OUT%\places_test.exe" "%~2"
