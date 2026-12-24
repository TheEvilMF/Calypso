@echo off
rem maker.exe: builds the game's code on the player's PC, and ties our ready made engine to it (tmrs\tools\maker).
rem Called by build_rust.bat (it is the compiler there) and by pgo_c.bat with TM_GAME_FILE=1.
call "%~dp0env.bat"
cd /d "%~dp0..\tmrs\tools\maker"
rem players get this program: no folder of this PC in it
setlocal
set "CARGO_ENCODED_RUSTFLAGS=--remap-path-prefix=%USERPROFILE%=~"
cargo build --release --offline || exit /b 1
endlocal
