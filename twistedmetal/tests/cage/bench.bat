@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem tests\cage\bench.bat [folder for the exes]    the ring's clock, the ring itself, the line, and whom the bots are after, without the game
call "%~dp0..\..\..\tools\env.bat" >nul
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%TEMP%"
set "R=%~dp0..\..\..\ps3recomp"
clang-cl /nologo /std:c++20 /EHsc /O1 -D_CRT_SECURE_NO_WARNINGS "%~dp0bench.cpp" "/Fe%OUT%\cage_bench.exe" "/Fo%OUT%\cage_bench.obj" || exit /b 1
"%OUT%\cage_bench.exe" || exit /b 1
clang-cl /nologo /std:c++20 /EHsc /O1 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -D_CRT_SECURE_NO_WARNINGS -DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 "-I%~dp0..\..\src\compat" "-I%~dp0..\..\src\recomp" "-I%R%\runtime\ppu" "-I%R%\include" "%~dp0ring_test.cpp" "/Fe%OUT%\ring_test.exe" "/Fo%OUT%\ring_test.obj" || exit /b 1
"%OUT%\ring_test.exe"
if errorlevel 1 exit /b 1
clang-cl /nologo /std:c++20 /EHsc /O1 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -D_CRT_SECURE_NO_WARNINGS -DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 "-I%~dp0..\..\src\compat" "-I%~dp0..\..\src\recomp" "-I%R%\runtime\ppu" "-I%R%\include" "%~dp0net_test.cpp" "/Fe%OUT%\cage_net_test.exe" "/Fo%OUT%\cage_net_test.obj" || exit /b 1
"%OUT%\cage_net_test.exe"
if errorlevel 1 exit /b 1
clang-cl /nologo /std:c++20 /EHsc /O1 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -D_CRT_SECURE_NO_WARNINGS -DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 "-I%~dp0..\..\src\compat" "-I%~dp0..\..\src\recomp" "-I%R%\runtime\ppu" "-I%R%\include" "%~dp0prey_test.cpp" "/Fe%OUT%\cage_prey_test.exe" "/Fo%OUT%\cage_prey_test.obj" || exit /b 1
"%OUT%\cage_prey_test.exe"
