@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem tests\edge_ring\bench.bat [folder for the exe]    the output rings of the Edge jobs: no lost picture and no amount of geometry may stop a match, without the game
call "%~dp0..\..\..\tools\env.bat" >nul
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%TEMP%"
clang-cl /nologo /std:c++20 /EHsc /O2 -D_CRT_SECURE_NO_WARNINGS "%~dp0edge_ring_test.cpp" "/Fe%OUT%\edge_ring_test.exe" "/Fo%OUT%\edge_ring_test.obj" || exit /b 1
"%OUT%\edge_ring_test.exe"
