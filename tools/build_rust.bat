@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem Rust build of the port: the lifted game code comes from tmrs (Rust), the
rem harness and the ps3recomp runtime are the same as the reference build.
rem   1. python tools\lift2rs.py --src twistedmetal\src\recomp --out tmrs\recomp --cxx-names --ipra --elf <the 1.06 EBOOT.elf> -j 8
rem   2. this script (cargo build of tm_ppu, then CMake into twistedmetal\build-rust)
call "%~dp0env.bat"
rem with a merged profile (tools\pgo_rust.bat) the game code is laid out and inlined by how a match really runs
rem (through --config: RUSTFLAGS splits at the spaces of this folder's name)
rem x86-64-v3 (AVX2, FMA, BMI: Intel from 2013, AMD from 2015): the AltiVec helpers use the processor's
rem own fused multiply-add and byte shuffle
set "TM_PGO_CFG=build.rustflags=['-Ctarget-cpu=x86-64-v3']"
if exist "%~dp0..\tmrs\pgo-data\merged.profdata" set "TM_PGO_CFG=build.rustflags=['-Ctarget-cpu=x86-64-v3','-Cprofile-use=%~dp0..\tmrs\pgo-data\merged.profdata']"
rem the generated functions with registers as locals need a very deep compiler stack: rustc 1.100 dies with
rem an access violation at 256 MB on some crates (512 MB passed; 1 GB leaves room). -j 5: twelve
rem compilers at once ran this 32 GB machine out of memory (the same access violation). The instrumented
rem build (pgo_rust.bat gen) still lost a crate at 1 GB with five compilers; 4 GB and four have held.
set RUST_MIN_STACK=4294967296
cd /d "%~dp0..\tmrs"
rem TM_PKG / TM_J: one crate, or another number of compilers (tools\cargo_retry.ps1 builds a crate
rem alone when rustc dies on it in the parallel build; with TM_PKG set the script stops after cargo)
if not defined TM_PKG set "TM_PKG=tm_ppu"
if not defined TM_J set "TM_J=4"
rem the same compiler in a program of ours with Windows' newer heap (tmrs\tools\maker\src\rustc.rs): the same bytes in half the time (ppu_012: 21 instead of 51 s of processor)
set "RUSTC="
call "%~dp0build_maker.bat" >nul 2>&1 && for /f "delims=" %%i in ('rustc --print sysroot') do set "CALYPSO_RUSTC=%%i"
if defined CALYPSO_RUSTC set "CALYPSO_MAKER=rustc"
if defined CALYPSO_RUSTC set "RUSTC=%~dp0..\tmrs\tools\maker\target\release\maker.exe"
cd /d "%~dp0..\tmrs"
cargo build --release -p %TM_PKG% -j %TM_J% --config "%TM_PGO_CFG%" || exit /b 1
set "CALYPSO_MAKER="
if /i not "%TM_PKG%"=="tm_ppu" exit /b 0
rem TM_RUST_ONLY: the game code alone (the C side is built by pgo_c.bat then)
if defined TM_RUST_ONLY exit /b 0
cd /d "%~dp0..\twistedmetal"
rem the C/C++ code generation (as tools\pgo_c.bat): AVX2/FMA/BMI, no a*b+c fusing (the SPU and RSX arithmetic must round
rem as written), /Z7 line tables and /DEBUG for tools\lineprof.py; with the profile when there is one (merged_c.profdata
rem first: a C-side-only retraining). EBOOT 1.06 (CMake's TM_EBOOT_VER default).
set "ARCH=-mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe /clang:-ffp-contract=off"
cmake -S . -B build-rust -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl -DTM_LINK_SPU_JOBS=ON "-DCMAKE_C_FLAGS=/DWIN32 /D_WINDOWS /Z7 %ARCH%" "-DCMAKE_CXX_FLAGS=/DWIN32 /D_WINDOWS /EHsc /Z7 %ARCH%" "-DCMAKE_EXE_LINKER_FLAGS=/machine:x64 /DEBUG /OPT:REF /OPT:ICF" "-DTM_RUST_PPU_LIB=%~dp0..\tmrs\target\release\tm_ppu.lib" "-DCMAKE_PROJECT_INCLUDE=%~dp0pgo_use.cmake" || exit /b 1
cmake --build build-rust -j 8 || exit /b 1
