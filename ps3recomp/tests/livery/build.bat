@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem Players' own paint jobs, without a title:   tests\livery\build.bat   then
rem   test_livery_card.exe [<colour.dds> <finish.dds>]                                      rsx_livery.c on a device of its own
rem   test_livery_live.exe <folder>      and then      test_livery_live.exe <folder> off     the whole renderer (needs build\ps3recomp_runtime.lib)
rem   test_livery_shine.exe <car.scn> <body.fp> <views.txt> <folder> <colour.dds> <finish.dds> [...]     the whole renderer, a whole car: the finishes, both sides (its head)
setlocal
if exist "%~dp0..\..\..\tools\env.bat" call "%~dp0..\..\..\tools\env.bat" >nul 2>nul
cd /d "%~dp0"
set "P=..\.."
if not exist build mkdir build
set "INC=-I%P%\libs\video -I%P%\libs\video\tests -I%P%\include -I%P%\libs\system -I%P%\libs\filesystem -I%P%\libs\input -I%P%\libs\audio -I%P%\libs\network -I%P%\libs\spurs -I%P%\libs\sync -I%P%\libs\codec -I%P%\libs\misc -I%P%\runtime -I%P%\runtime\spu"
set "FL=/nologo /DWIN32 /D_WINDOWS /DNDEBUG /O2 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe /clang:-ffp-contract=off /std:c17 -MD -w -fno-strict-aliasing"
set "LIBS=d3d12.lib dxgi.lib d3dcompiler.lib dxguid.lib gdi32.lib user32.lib ole32.lib ws2_32.lib xinput.lib bcrypt.lib winmm.lib shlwapi.lib synchronization.lib psapi.lib dbghelp.lib shell32.lib advapi32.lib oleaut32.lib uuid.lib"
clang-cl %FL% %INC% test_livery_card.c /Fobuild\ /Febuild\test_livery_card.exe /link %LIBS% || exit /b 1
if not exist "%P%\build\ps3recomp_runtime.lib" echo no build\ps3recomp_runtime.lib: test_livery_live and _shine are left out & exit /b 0
clang-cl %FL% %INC% test_livery_live.c %P%\runtime\host\host_stubs.c /Fobuild\ /Febuild\test_livery_live.exe /link "%P%\build\ps3recomp_runtime.lib" %LIBS% || exit /b 1
clang-cl %FL% %INC% test_livery_shine.c %P%\runtime\host\host_stubs.c /Fobuild\ /Febuild\test_livery_shine.exe /link "%P%\build\ps3recomp_runtime.lib" %LIBS%
