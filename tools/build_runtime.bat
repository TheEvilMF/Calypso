@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
call "%~dp0env.bat"
cd /d "%~dp0..\ps3recomp"
rem the same code generation as the game (tools\build_rust.bat, tools\pgo_c.bat), with the profile when there is one
set "ARCH=-mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe /clang:-ffp-contract=off"
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl "-DCMAKE_C_FLAGS=/DWIN32 /D_WINDOWS /Z7 %ARCH%" "-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /Z7 %ARCH%" "-DCMAKE_PROJECT_INCLUDE=%~dp0pgo_use.cmake" || exit /b 1
cmake --build build || exit /b 1
