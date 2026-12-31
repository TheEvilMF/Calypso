@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem Profile-guided build of the Rust game code (tm_ppu).
rem   tools\pgo_rust.bat gen    instrumented tm_ppu (tmrs\target-pgo); tools\pgo_c.bat gen links it into
rem                             twistedmetal\build-rust-pgo.
rem                             Play a match with that exe, create a file "pgo_dump" in its working
rem                             directory (the counters are written to tmrs\pgo-data), stop it.
rem   tools\pgo_rust.bat use    merges tmrs\pgo-data\*.profraw into merged.profdata and rebuilds the normal
rem                             Rust build with it (tools\build_rust.bat uses the profile whenever it exists).
call "%~dp0env.bat"
set "ROOT=%~dp0.."
if /i "%~1"=="gen" goto gen
if /i "%~1"=="use" goto use
echo usage: pgo_rust.bat gen ^| use
exit /b 2
:gen
if not exist "%ROOT%\tmrs\pgo-data" mkdir "%ROOT%\tmrs\pgo-data"
rem (the flags go through --config: RUSTFLAGS splits at the spaces of this folder's name)
set "CARGO_TARGET_DIR=%ROOT%\tmrs\target-pgo"
rem see tools\build_rust.bat
set RUST_MIN_STACK=4294967296
cd /d "%ROOT%\tmrs"
rem TM_PKG / TM_J: one crate, or another number of compilers (tools\cargo_retry.ps1 builds a crate
rem alone when rustc dies on it in the parallel build; with TM_PKG set the script stops after cargo)
if not defined TM_PKG set "TM_PKG=tm_ppu"
if not defined TM_J set "TM_J=4"
cargo build --release -p %TM_PKG% -j %TM_J% --config "build.rustflags=['-Ctarget-cpu=x86-64-v3','-Cprofile-generate=%ROOT%\tmrs\pgo-data']" || exit /b 1
rem The instrumented game is linked by tools\pgo_c.bat gen, which builds the C/C++ side instrumented too
rem and puts LLVM's profile runtime on the linker's path. Linking here, with plain C flags, worked only while
rem build-rust-pgo still held an instrumented configuration; in a new folder it fails (__llvm_profile_*).
exit /b 0
:use
rem only this collection's counters: the directory also holds the previous merged.profdata (the C
rem builds read it), and merging the directory would add the old program's counts in again
rem Merged ONCE per collection (marker file merged.stamp, deleted by pgo_collect.ps1): rustc lists the profile
rem among each crate's inputs, so a merge on a retry (new file time, same contents) made cargo rebuild all 116
rem crates from the start - 2026-12-18, an hour lost.
if exist "%ROOT%\tmrs\pgo-data\merged.stamp" goto :merged
rem the profraw files of THIS directory only (dir /s also took old runs parked in a subfolder)
if exist "%ROOT%\tmrs\pgo-data\raw.lst" del "%ROOT%\tmrs\pgo-data\raw.lst"
for %%F in ("%ROOT%\tmrs\pgo-data\*.profraw") do echo %%~fF>> "%ROOT%\tmrs\pgo-data\raw.lst"
if not exist "%ROOT%\tmrs\pgo-data\raw.lst" ( echo no profraw files & exit /b 1 )
llvm-profdata merge -o "%ROOT%\tmrs\pgo-data\merged.new" -f "%ROOT%\tmrs\pgo-data\raw.lst" || exit /b 1
move /y "%ROOT%\tmrs\pgo-data\merged.new" "%ROOT%\tmrs\pgo-data\merged.profdata" >nul || exit /b 1
echo merged> "%ROOT%\tmrs\pgo-data\merged.stamp"
:merged
call "%~dp0build_rust.bat"
exit /b %ERRORLEVEL%
