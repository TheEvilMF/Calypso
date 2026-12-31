@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem tests\five_repairs\bench.bat [folder for the exe] [another tm_look.cpp] [another tm_newcars_special.cpp]    middle wheels, rear view over an added car, turning in the menus
call "%~dp0..\..\..\tools\env.bat" >nul
set "OUT=%~1"
if "%OUT%"=="" set "OUT=%TEMP%"
set "R=%~dp0..\..\..\ps3recomp"
set "LOOK=%~2"
if "%LOOK%"=="" set "LOOK=%~dp0..\..\src\tm_look.cpp"
set "SPECIAL=%~3"
if "%SPECIAL%"=="" set "SPECIAL=%~dp0..\..\src\tm_newcars_special.cpp"
rem PY: the Python to take; without it the .venv of the project folder, else the one on the path
if "%PY%"=="" for %%p in ("%~dp0..\..\..\..\..\..\.venv\Scripts\python.exe" "%~dp0..\..\..\.venv\Scripts\python.exe") do if exist %%p set "PY=%%~fp"
if "%PY%"=="" set "PY=python"
"%PY%" -I -X utf8 "%~dp0roof.py" "%LOOK%" "%OUT%\roof.h" "%SPECIAL%" "%OUT%\name_up.h" || exit /b 1
clang-cl /nologo /std:c++20 /EHsc /O1 -mavx2 -mfma -mbmi -mbmi2 -mlzcnt -mmovbe -D_CRT_SECURE_NO_WARNINGS -DTM_EBOOT_V0106=1 -DTM_TITLE_BCUS98106=1 -DTM_US_ADDRESS_HOOKS=0 "-I%OUT%" "-I%~dp0..\..\src" "-I%~dp0..\..\src\compat" "-I%~dp0..\..\src\recomp" "-I%R%\runtime\ppu" "-I%R%\include" "%~dp0repairs_test.cpp" "/Fe%OUT%\repairs_test.exe" "/Fo%OUT%\repairs_test.obj" || exit /b 1
"%OUT%\repairs_test.exe" || exit /b 1
"%PY%" -I -X utf8 "%~dp0turning.py"
