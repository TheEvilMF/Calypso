@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem C++ reference build of the port (pclapida's harness) against ../ps3recomp.
call "%~dp0env.bat"
cd /d "%~dp0..\twistedmetal"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DTM_LINK_SPU_JOBS=ON || exit /b 1
cmake --build build -j 8 || exit /b 1
