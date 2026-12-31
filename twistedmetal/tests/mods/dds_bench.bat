@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem dds_bench.bat <folder for the program> <folder of pictures> [how many spoilt ones]      (dds_bench.c)
call "%~dp0..\..\..\..\..\..\tools\env.bat"
cd /d "%~1"
clang-cl /nologo /O1 /Zi -MT -w -fsanitize=address "%~dp0dds_bench.c" /Fe:dds_bench.exe d3d12.lib dxgi.lib dxguid.lib || exit /b 1
for /d %%i in ("C:\Program Files\LLVM\lib\clang\*") do set "PATH=%%i\lib\windows;%PATH%"
.\dds_bench.exe "%~2" %3 "%~1"
