@rem Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
@echo off
rem Start Twisted Metal (the port).   play.bat          the Rust build of the game code, post-processing on the GPU
rem                                  play.bat ref      the C++ reference build, same settings
rem                                  play.bat spu      Rust build with the game's own SPU post-processing programs
rem                                                    (the original code path; about half the frame rate)
rem                                  play.bat mlaa     as spu, plus the game's own SPU anti-aliasing (slower still)
rem                                  play.bat vrr      for a G-Sync / FreeSync display: frames are shown the moment they are
rem                                                    ready, so the display follows the frame rate (smoothest when variable
rem                                                    refresh is on; on a display without it this shows tearing). May be
rem                                                    combined with one of the others: play.bat ref vrr
rem                                  play.bat vsync    frames are shown on the display's refresh only: an even frame rate at a
rem                                                    whole fraction of the refresh rate (165 Hz: 82.5, or 55 when a scene is
rem                                                    heavy). The smooth choice for a display without variable refresh.
rem                                  play.bat half     as vsync, with every second refresh only: for a slow PC
rem                                  play.bat window   a 1280x720 window at the game's own resolution (default: borderless
rem                                                    fullscreen on the primary monitor)
rem                                  play.bat 1x|2x|3x|4x|6x   the scene is rendered at this multiple of the game's own 1280x704
rem                                                    (default 2x in fullscreen: a 2560x1440 picture; 3x fills a 4K display)
rem                                  play.bat hd       Evil HD: the game's textures redrawn at 2x (evilhd\pack, made on this
rem                                                    PC from your disc). Textures the pack does not have yet are saved
rem                                                    while you play and made after the game closes (Real-ESRGAN).
rem                                  play.bat sharp    the picture sharpened (strength 0.5; set LD_SHARPEN=0..1 before
rem                                                    this file for another)
rem                                  play.bat hdr      HDR10 output, for an HDR display with HDR turned on in Windows
rem                                                    (falls back to SDR when the display cannot). Paper white 200 nits,
rem                                                    highlights as far as the display goes: set LD_HDR_PAPER / LD_HDR_PEAK to
rem                                                    change; also LD_HDR_DARK=-5..5, LD_HDR_MIDDLE=-5..5, LD_HDR_HIGHLIGHTS=0..150,
rem                                                    LD_HDR_COLOR=80..120. PC SETTINGS in the game has the same rows.
rem Options may be combined in any order: play.bat ref vrr 3x
rem More about the picture, set before this file: LD_ANISO=0..16 (texture filtering, 16; 0 = as the game asks),
rem LD_TM_AO=0 (no ambient occlusion), LD_TM_MBLUR=0 (no motion blur), LD_TM_SOFT=0 (no blur in the distance), LD_TM_GLOW=0..200 (glow in percent).
rem The HUD, set before this file: TM_HUD=<size>,<left and right>,<top and bottom> in percent (100,0,0; -100 = to the edge); TM_PERF=fps, lows or
rem full (frames a second in a corner), TM_PERF_CORNER=bottom left, TM_PERF_KEY=F1..F10 or off. PC SETTINGS in the game has the same rows.
rem Default settings: the game's post-processing (ambient occlusion, motion blur, particles, bloom, lens flare,
rem tone mapping, grading, vignette) runs as GPU passes written from its SPU programs; its SPU MLAA is off; its edges
rem are smoothed on the GPU instead when it is not much finer than the window (LD_FXAA=2); the game's TV overscan border is removed (TM_BORDERS=1 keeps it).
rem Physics: since 2026-12-20 the Havok physics step runs on the game thread (TM_HAVOK_PPU=1, the default): same
rem speed as the game's SPU tasks in tests, without their occasional long stalls. set TM_HAVOK_PPU=0 before this file
rem puts the step back on the SPU tasks.
rem Timing: the game was written for 30 frames a second and counts many things once a frame. Above 30 each of them gets
rem its part of 1/30 s (500 places, twistedmetal\tools\rate_places.txt), so the game plays at any frame rate as it does
rem at 30; with a cap of 30 it is the original. TM_RATE=0: as written, which is faster and stronger above 30. Menus and
rem other Flash UI animate in real time (TM_UI_REALTIME=0: the game's fixed 1/30 s step).
rem Sound: the game's audio mixer runs in its compiled-region form (TM_AUDIO_REGIONS=0: the older form).
rem The screen, set before this file: PS3_WINDOW=1920x1080, PS3_MONITOR=<n>, TM_WIDE=auto (fill the screen) or 4:3, 21:9, 32:9, 1.9,
rem PS3_REFRESH=<hz> (the game asks if it is to be kept).
rem Frame cap: set LD_FPS_LIMIT=<fps> or screen (as many as it shows) to cap the frame rate (with vrr it defaults to 4 under the refresh rate,
rem so frames stay inside the variable-refresh range).
rem Keyboard: arrows = d-pad, Z = cross, X = circle, A = square, S = triangle, Q/W = L1/R1, 1/2 = L2/R2, Enter = Start, Tab = Select.
rem Controls: input.cfg next to this file (deadzones, stick response, trigger point, rumble strength, button and key
rem remapping; the comment at the top of ps3recomp\libs\input\cellPad.c lists every setting).
rem Paint jobs: yours lie in designs\. set TM_DESIGNS_OF_OTHERS=none before this file and the other players of an online
rem match drive in factory paint (default: all are shown).
rem set TM_DESIGNS=0 before this file turns the new paint shop off in the game: only the paints of the disc.
rem The game is version 1.06 (the disc plus the official updates, merged into game\disc\game\BCUS98106).
rem Logs go to runs\play\out.txt and err.txt.
setlocal
set "ROOT=%~dp0"
set "EXE=%ROOT%twistedmetal\build-rust\twistedmetal.exe"
set "ELF=%ROOT%twistedmetal\input\EBOOT.ELF"
set "VFS=%ROOT%game\disc"
set "SAVES=%ROOT%saves"
set "RUNDIR=%ROOT%runs\play"
set TM_NO_MLAA=1
set LD_TM_GPUFX=1
set LD_ALLOW_TEARING=
set LD_PRESENT_INTERVAL=
set PS3_FULLSCREEN=1
set LD_SCALE=
set LD_EVIL_HD=
set LD_TEX_DUMP=
set LD_HDR=
:args
if "%~1"=="" goto args_done
if /i "%~1"=="ref" set "EXE=%ROOT%twistedmetal\build\twistedmetal.exe"
if /i "%~1"=="spu" set LD_TM_GPUFX=
if /i "%~1"=="mlaa" set LD_TM_GPUFX=
if /i "%~1"=="mlaa" set TM_NO_MLAA=
if /i "%~1"=="vrr" set LD_ALLOW_TEARING=1
if /i "%~1"=="vsync" set LD_PRESENT_INTERVAL=1
if /i "%~1"=="half" set LD_PRESENT_INTERVAL=2
if /i "%~1"=="window" set PS3_FULLSCREEN=
if /i "%~1"=="1x" set LD_SCALE=1
if /i "%~1"=="2x" set LD_SCALE=2
if /i "%~1"=="3x" set LD_SCALE=3
if /i "%~1"=="4x" set LD_SCALE=4
if /i "%~1"=="6x" set LD_SCALE=6
if /i "%~1"=="hd" set "LD_EVIL_HD=%ROOT%evilhd\pack"
if /i "%~1"=="sharp" if not defined LD_SHARPEN set LD_SHARPEN=0.5
if /i "%~1"=="hdr" set LD_HDR=hdr10
if /i "%~1"=="dlss" set LD_UPSCALER=dlss
if /i "%~1"=="fsr" set LD_UPSCALER=fsr
if /i "%~1"=="xess" set LD_UPSCALER=xess
shift
goto args
:args_done
if not exist "%EXE%" set "EXE=%ROOT%twistedmetal\build\twistedmetal.exe"
if not defined LD_SCALE if defined PS3_FULLSCREEN (set LD_SCALE=2) else (set LD_SCALE=1)
set LD_FXAA=
if defined LD_EVIL_HD set "LD_TEX_DUMP=%ROOT%evilhd\new"
if defined LD_EVIL_HD if not exist "%ROOT%evilhd\new" mkdir "%ROOT%evilhd\new"
if defined TM_NO_MLAA set LD_FXAA=2
set LD_SUBMIT_DRAWS=128
set "PS3_VFS_ROOT=%VFS%"
rem saves and trophies in one fixed folder next to the game (they used to land in runs\play\gamedata)
set "PS3_GAMEDATA_ROOT=%SAVES%"
if not exist "%SAVES%" mkdir "%SAVES%"
set RSX_LIVE_DRAW=1
rem one shader cache for every build of the game
if not exist "%ROOT%cache\shaders" mkdir "%ROOT%cache\shaders"
set "RSX_SHADER_CACHE_DIR=%ROOT%cache\shaders"
set TM_JQ_WORKERS=6
set TM_JQ_EXTRA=10
rem all 16 job workers take post-processing jobs (36 -> 41 fps in the menus)
set TM_JQ_KEEP_BASE_FREE=0
set SPU_MFC_LOOKUP_CACHE=1
rem the vertical-blank beat stays at the console rate (menu animations are timed on it);
rem finished frames are shown between beats (TM_FLIP_HZ, default 500)
set GCM_SEMA_ACQUIRE=2
set GCM_SEMA_ACQUIRE_OFFS=420
set GCM_SEMA_ACQUIRE_MS=10000
rem With the GPU post-processing chain the picture does not depend on that label: one timeout, then no more waits.
if defined LD_TM_GPUFX set GCM_SEMA_ACQUIRE_GIVEUP=1
if defined LD_TM_GPUFX set GCM_SEMA_ACQUIRE_MS=5000
set GCM_BLIT_WAIT_MS=0
set GCM_PRESENT_EACH_FLIP=1
set PS3_VERBOSE=0
rem a guest read through NULL (never in a clean session) logs its call chain: the trail if the game then dies
set PS3_NULL_READ_STACK=1
if not exist "%RUNDIR%" mkdir "%RUNDIR%"
rem input.cfg lives next to play.bat; the game runs in runs\play
set "PAD_CONFIG=%ROOT%input.cfg"
cd /d "%RUNDIR%"
"%EXE%" "%ELF%" > out.txt 2> err.txt
rem Evil HD: textures seen for the first time this session -> the pack (a few seconds each, on the GPU)
if defined LD_EVIL_HD if exist "%ROOT%evilhd\new\*.dds" (
  echo Evil HD: making the textures this session showed for the first time...
  "%ROOT%tools\evilhd\evilhd.exe" bake "%ROOT%evilhd\new" "%ROOT%evilhd\pack" --esrgan "%ROOT%tools\realesrgan\realesrgan-ncnn-vulkan.exe" --clean 1
)
