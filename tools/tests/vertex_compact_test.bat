@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem vertex_compact_test <older rsx_vertex_compact.c> : the compact vertex fetch against an older version of itself
call "%~dp0..\env.bat"
set "R=%~dp0..\..\ps3recomp"
set "O=%~dp0..\..\runs\vctest"
if not exist "%O%" mkdir "%O%"
copy /y "%~1" "%O%\old_vc.c" >nul
start "" /low /affinity FF0000 /b /wait clang-cl /nologo /O2 -march=x86-64-v3 -Wno-everything -DOLD_C="\"%O:\=/%/old_vc.c\"" /I"%R%\include" /I"%R%\libs\video" "%~dp0vertex_compact_test.c" "%R%\libs\video\rsx_vertex_compact.c" "%R%\libs\video\rsx_dispatch.c" /Fe:"%O%\vctest.exe" /Fo:"%O%\\"
if errorlevel 1 exit /b 1
start "" /low /affinity FF0000 /b /wait "%O%\vctest.exe"
