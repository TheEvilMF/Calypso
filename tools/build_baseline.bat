@echo off
rem C++ reference build of the port (pclapida's harness) against ../ps3recomp.
call "%~dp0env.bat"
cd /d "%~dp0..\twistedmetal"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DTM_LINK_SPU_JOBS=ON || exit /b 1
cmake --build build -j 8 || exit /b 1
