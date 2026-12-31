@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem libs\network\np_share.c (files from player to player) on its own, no socket and no game. Into build\:
rem   sim.exe [hard] [part of a name]     rooms on simulated lines, the match's packets beside the files: what arrives when, and what the match feels of it
rem                                       sim120.exe, sim165.exe: the same with the send rate of a match at 120 and 165 frames a second
rem   fuzz.exe [packets] [seed]           rubbish, half-right and changed packets while the room changes; address and undefined-behaviour checks on, invariants after every packet
rem build.bat [test]     test: also runs a short round of both (about two minutes) and ends with 1 if something is wrong
setlocal
call "%~dp0..\..\..\tools\env.bat"
cd /d "%~dp0"
if not exist build mkdir build
set CC=clang -std=c11 -Wall -Wextra -Wno-unused-function -D_CRT_SECURE_NO_WARNINGS
%CC% -O2 sim.c -o build\sim.exe || exit /b 1
%CC% -O2 -DTICK=0.033 sim.c -o build\sim120.exe || exit /b 1
%CC% -O2 -DTICK=0.0242 sim.c -o build\sim165.exe || exit /b 1
%CC% -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all fuzz.c -o build\fuzz.exe || exit /b 1
for %%d in ("C:\Program Files\LLVM\lib\clang") do for /d %%v in (%%d\*) do if exist "%%v\lib\windows\clang_rt.asan_dynamic-x86_64.dll" copy /y "%%v\lib\windows\clang_rt.asan_dynamic-x86_64.dll" build >nul
if not "%1"=="test" exit /b 0
build\sim.exe || exit /b 1
for %%s in (81 82) do build\fuzz.exe 300000 %%s || exit /b 1
