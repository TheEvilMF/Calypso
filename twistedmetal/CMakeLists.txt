# Twisted Metal (BCUS98106) — PPU boot harness.
#
# Wires the lifter output to ps3recomp's generic first-boot harness: load the
# EBOOT image -> register the lifted functions + HLE NID handlers -> dispatch
# the entry OPD -> run real game code until it hits an unlifted function, an
# unimplemented import or an lv2 syscall, each logged so the next thing to
# implement is obvious.
#
# Toolchain: clang-cl (the loader uses __builtin_bswap and weak symbols MSVC
# lacks; clang-cl keeps the MSVC ABI so it links the prebuilt runtime .lib).
#   cmake -S . -B build -G Ninja -DCMAKE_C_COMPILER=clang-cl -DCMAKE_CXX_COMPILER=clang-cl
#   cmake --build build
#   ./build/twistedmetal input/EBOOT.ELF
#
# Linux (GCC or Clang): the runtime is built here from PS3RECOMP_DIR, together
# with its dependencies (SDL2, Threads, glslang when Vulkan is on).
#   cmake -S . -B build-linux -G Ninja -DCMAKE_BUILD_TYPE=Release
#   cmake --build build-linux
#
# Without any game data: -DTM_BUILD_GAME=OFF -DTM_BUILD_SMOKE=ON builds
# twistedmetal_smoke, this repo's harness booting ps3recomp's smoke title.
#   ./build-linux/twistedmetal_smoke build-linux/smoke/smoke.elf   -> [smoke] PASS
cmake_minimum_required(VERSION 3.20)
project(twistedmetal CXX C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_C_STANDARD 17)

set(PS3RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../ps3recomp" CACHE PATH "ps3recomp repo root")
if(WIN32)
    set(PS3RECOMP_RUNTIME_LIB "${PS3RECOMP_DIR}/build/ps3recomp_runtime.lib"
        CACHE FILEPATH "prebuilt runtime library")
else()
    add_subdirectory("${PS3RECOMP_DIR}" ps3recomp EXCLUDE_FROM_ALL)
endif()

option(TM_BUILD_GAME  "Build the game executable (needs the lift in TM_RECOMP_DIR)" ON)
option(TM_BUILD_SMOKE "Build twistedmetal_smoke: this harness on ps3recomp's smoke title" OFF)
# src/gen/spu_jobs.c registers the 15 JobQueue job binaries, which are dumped
# at run time and lifted separately from the 11 SPU images in the ELF. OFF
# links the images without them.
option(TM_LINK_SPU_JOBS "Link src/gen/spu_jobs.c (needs the lifted JobQueue jobs)" ON)
set(TM_RECOMP_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/recomp" CACHE PATH
    "lifted ppu_recomp.h and its chunks")
# Extra compile options for the lifted chunks only (e.g. -O1 to keep GCC's
# memory down on 40 MB translation units). Empty: the build type's own.
set(TM_RECOMP_COMPILE_OPTIONS "" CACHE STRING "extra options for the lifted chunks")
# Title the lift comes from. The by-address hooks in src/hle_extra.cpp and
# tools/post_lift.py are only valid for BCUS98106.
set(TM_TITLE "BCUS98106" CACHE STRING "title id of the lifted EBOOT")
# EBOOT version of the lift (docs/migration106): 0100 = the disc program, 0106 = the last official update.
# Picks src/tm_addr_v<ver>.h; the 1.00 by-address hooks (TM_US_ADDRESS_HOOKS) are on for 0100 only.
set(TM_EBOOT_VER "0106" CACHE STRING "EBOOT version of the lift: 0106 (the game updated to 1.06, the only version since 2026-12-21) or 0100 (archived)")

# PPU boot scaffold, compiled per game against the lifter's ppu_recomp.h.
set(TM_SCAFFOLD_SOURCES
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_loader.cpp"        # vm + ELF loader + run
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_snapshot.cpp"      # PPU_SNAP: memory + calls for tools/difftest
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_hle.cpp"           # NID -> handler dispatch
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_sysprx.cpp"        # boot-critical CRT
    "${PS3RECOMP_DIR}/runtime/ppu/ppu_fs.cpp"            # cellFs VFS
)

file(GLOB LIB_INC_DIRS LIST_DIRECTORIES true "${PS3RECOMP_DIR}/libs/*")

# Include paths, runtime and platform libraries shared by the game and the smoke
# target. recomp_dir is where that target's ppu_recomp.h lives.
function(tm_configure_target tgt recomp_dir)
    if(WIN32)
        target_include_directories(${tgt} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/compat"    # <dirent.h>/<unistd.h> Win shims
            "${recomp_dir}"                             # ppu_recomp.h
            "${PS3RECOMP_DIR}/runtime/ppu"
            "${PS3RECOMP_DIR}/runtime/spu"
            "${PS3RECOMP_DIR}/include"
            ${LIB_INC_DIRS}
        )
        target_link_libraries(${tgt} PRIVATE "${PS3RECOMP_RUNTIME_LIB}")
        target_link_libraries(${tgt} PRIVATE
            ws2_32 bcrypt xinput ole32 d3d12 dxgi dxguid d3dcompiler
            mfplat mfuuid delayimp)   # Media Foundation H.264 decoder (system component)
        # Windows N has no Media Foundation: the program starts there too, and its films are black
        target_link_options(${tgt} PRIVATE /DELAYLOAD:mfplat.dll)
        # Every guest call is a host call, so recompiled call chains nest deeply.
        # Reserve 256 MB for the main thread; spawned threads get theirs in
        # sys_ppu_thread_create.
        target_link_options(${tgt} PRIVATE /STACK:268435456 /MAP:${tgt}.map)
    else()
        # No Win32 shims here: they would shadow <dirent.h>/<unistd.h>. The main
        # guest thread's 256 MB stack is set up in boot_main.cpp instead.
        target_include_directories(${tgt} PRIVATE
            "${recomp_dir}"
            "${PS3RECOMP_DIR}/runtime/ppu"
            "${PS3RECOMP_DIR}/runtime/spu"
            "${PS3RECOMP_DIR}/runtime/memory"
            "${PS3RECOMP_DIR}/runtime/syscalls"
            "${PS3RECOMP_DIR}/runtime/platform"
            "${PS3RECOMP_DIR}/include"
            ${LIB_INC_DIRS}
        )
        target_sources(${tgt} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gstacks.cpp")  # TM_GSTACKS guest stack sampler
        find_package(Threads REQUIRED)
        target_link_libraries(${tgt} PRIVATE ps3recomp_runtime Threads::Threads ${CMAKE_DL_LIBS})
        target_compile_options(${tgt} PRIVATE -fno-strict-aliasing)
        set_target_properties(${tgt} PROPERTIES LINKER_LANGUAGE CXX)
    endif()
endfunction()

if(TM_BUILD_GAME)
    # Lifted game code (12 chunks, ~460 MB) + the generated HLE NID table.
    file(GLOB RECOMP_SOURCES "${TM_RECOMP_DIR}/*.cpp")
    # The Rust build of the lifted game code: tmrs/target/release/tm_ppu.lib,
    # made by tools/lift2rs.py --cxx-names + `cargo build --release -p tm_ppu`.
    # It defines every func_XXXXXXXX (under the C++ names this harness calls
    # them by) and the function table, so the generated C++ chunks are left out
    # and only their header is used.
    set(TM_RUST_PPU_LIB "" CACHE FILEPATH "tm_ppu.lib: link the lifted game code from Rust instead of src/recomp/*.cpp")
    if(TM_RUST_PPU_LIB)
        if(NOT EXISTS "${TM_RUST_PPU_LIB}")
            message(FATAL_ERROR "TM_RUST_PPU_LIB=${TM_RUST_PPU_LIB} does not exist")
        endif()
        set(RECOMP_SOURCES "")
        message(STATUS "twistedmetal: lifted game code from Rust (${TM_RUST_PPU_LIB})")
    endif()
    file(GLOB GEN_SOURCES    "src/gen/*.cpp" "src/gen/*.c")
    # The table that says which compiled SPU programs belong to the title's own images (sound mixer and others). Without it
    # everything links, but those programs run in the interpreter and the sound is full of holes.
    if(TM_LINK_SPU_JOBS AND NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/gen/spu_workloads.c")
        message(FATAL_ERROR "src/gen/spu_workloads.c is missing: run tools/setup_spu.py")
    endif()
    # One made before 2026-12-22 23:00 has no landing pads: an assertion in a sound program then ends all sound of the session.
    if(TM_LINK_SPU_JOBS)
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/gen/spu_workloads.c" TM_LANDED REGEX "spu_run_landed" LIMIT_COUNT 1)
        if(NOT TM_LANDED)
            message(WARNING "src/gen/spu_workloads.c is an old one (no landing pads for the sound): make it anew with ps3recomp/tools/build_spu_workloads.py")
        endif()
    endif()
    # Lifted SPU images, one directory per image, plus the workload registry that
    # maps each guest image's fingerprint to its lifted entry point.
    # The pixel loops of the occlusion jobs get their native rows (src/spu_native/tm_occ_rows.h); a second run changes nothing.
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_EXECUTABLE)
        execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tools/occ_rows.py" "${CMAKE_CURRENT_SOURCE_DIR}")
    endif()
    file(GLOB_RECURSE SPU_SOURCES "src/spu_gen/*.c")
    # spu_jobs.c registers the SPU jobs lifted under src/spu_gen and cannot link
    # without them. A first boot does not need them.
    if(NOT SPU_SOURCES OR NOT TM_LINK_SPU_JOBS)
        list(FILTER GEN_SOURCES EXCLUDE REGEX "/spu_jobs\\.c$")
        message(STATUS "twistedmetal: spu_jobs.c left out (no lifted SPU code, or TM_LINK_SPU_JOBS=OFF)")
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/gen/spu_workloads.c")
            file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tm_spu_jobs.c" CONTENT "extern void tm_spu_register_all(void);\nvoid tm_game_register_spu(void) { tm_spu_register_all(); }   /* boot_main.cpp */\n")
            list(APPEND GEN_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/tm_spu_jobs.c")
        endif()
    else()
        # spu_jobs.c names only fifteen of the jobs BCUS98106 runs (it runs at
        # least 29 plus the audio mixer's policy module), so every title,
        # BCUS98106 included, registers the
        # jobs it has lifted, one src/spu_gen/job_<fingerprint> directory each,
        # the way spu_jobs.c does: by fingerprint, image ids from 13. A SPURS
        # policy module (pm_<fingerprint>) runs at LS 0xA00, so it is lifted
        # there and registered by its 0xA00 entry, after the jobs.
        list(FILTER GEN_SOURCES EXCLUDE REGEX "/spu_jobs\\.c$")
        file(GLOB TM_JOB_DIRS LIST_DIRECTORIES true "src/spu_gen/job_*")
        file(GLOB TM_PM_DIRS  LIST_DIRECTORIES true "src/spu_gen/pm_*")
        list(SORT TM_JOB_DIRS)
        list(SORT TM_PM_DIRS)
        set(TM_JOB_DECLS "")
        set(TM_JOB_REGS "")
        set(TM_JOB_ID 13)
        foreach(dir IN LISTS TM_JOB_DIRS TM_PM_DIRS)
            get_filename_component(job "${dir}" NAME)      # job_<fp> or pm_<fp>
            string(REGEX REPLACE "^[a-z]+_" "" fp "${job}")
            set(entry 00000000)
            if(job MATCHES "^pm_")
                set(entry 00000A00)
            endif()
            # spu_float_rz_image: the program runs with the host rounding
            # single-precision results toward zero, as the SPU does (it has no
            # other mode). These programs are built with SPU_FAST_FLOAT, whose
            # add/multiply/fma are the host's own instructions: under
            # round-to-nearest their last bit differed from the console's, and the
            # title derives one transform in two of them -- for the depth pre-pass
            # and for the G-buffer pass -- that must agree to the bit for the
            # G-buffer's LEQUAL depth test.
            string(APPEND TM_JOB_DECLS
                "extern void ${job}_spu_func_${entry}(spu_context*); "
                "extern void ${job}_spu_recomp_register(void);\n")
            string(APPEND TM_JOB_REGS
                "    spu_begin_image(${TM_JOB_ID}); ${job}_spu_recomp_register();\n"
                "    spu_workload_register_img(0x${fp}ULL, ${job}_spu_func_${entry}, ${TM_JOB_ID}, \"${job}\");\n"
                "    spu_float_rz_image(${TM_JOB_ID}, tm_spu_rz);\n")
            math(EXPR TM_JOB_ID "${TM_JOB_ID} + 1")
        endforeach()
        # With TM_SPU_FAST_FLOAT_ALL the embedded images 1-6 (spu_0000..spu_0005, Havok's collision and
        # solver workers) take the host float path too, and then they must run at round toward zero
        # like the job programs: to nearest, the last bit of a sum or product differs from the SPU's.
        # They use no SPU double precision, so the exact helpers stay exact in that mode.
        set(TM_EMBEDDED_RZ "")
        if(TM_SPU_FAST_FLOAT_ALL)
            set(TM_EMBEDDED_RZ "    for (int i = 1; i <= 6; i++) spu_float_rz_image(i, tm_spu_rz);   /* Havok images: TM_SPU_FAST_FLOAT_ALL */\n")
        endif()
        file(CONFIGURE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/tm_spu_jobs.c" CONTENT
"/* Generated by CMakeLists.txt from src/spu_gen/job_* -- see src/gen/spu_jobs.c. */
#include \"spu_workload.h\"
#include <stdlib.h>
extern void spu_begin_image(int image_id);
extern void spu_float_rz_image(int image_id, int on);
static int tm_spu_rz = 1;   /* TM_SPU_RZ=0: host round-to-nearest in the job programs (the old behaviour) */
@TM_JOB_DECLS@static void tm_spu_jobs_register(void)
{
    { const char* e = getenv(\"TM_SPU_RZ\"); if (e) tm_spu_rz = atoi(e) != 0; }
@TM_JOB_REGS@@TM_EMBEDDED_RZ@    spu_begin_image(0);
}
extern void tm_spu_register_all(void);   /* src/gen/spu_workloads.c */
void tm_game_register_spu(void) { tm_spu_jobs_register(); tm_spu_register_all(); }   /* boot_main.cpp, before the game runs: nothing here runs before main() */
")
        list(APPEND GEN_SOURCES "${CMAKE_CURRENT_BINARY_DIR}/tm_spu_jobs.c")
        # files written before 2026-12-22 register themselves before main()
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/gen/spu_workloads.c" PROPERTIES COMPILE_DEFINITIONS "constructor=used")
        # Native versions of the hottest job code (hooked in by tools/regions_jobs.py, NATIVE).
        if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/spu_gen/job_36DBDE8DC251D8C4")
            list(APPEND SPU_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/spu_native/tm_edge_cull.c")
        endif()
        list(APPEND SPU_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/src/spu_native/tm_occ_rows.c")    # called by tools/occ_rows.py's lines
        list(LENGTH TM_JOB_DIRS TM_JOB_COUNT)
        list(LENGTH TM_PM_DIRS TM_PM_COUNT)
        message(STATUS "twistedmetal: ${TM_JOB_COUNT} lifted SPU job(s) and ${TM_PM_COUNT} policy module(s) registered for ${TM_TITLE}")
    endif()

    file(GLOB TM_DESIGN_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_designs*.cpp")
    file(GLOB TM_WATCH_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_watch*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_files*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_report*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_sky*.cpp")
    file(GLOB TM_HONOR_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_honors*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_aura*.cpp")
    file(GLOB TM_CAGE_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_cage*.cpp" "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_lock.cpp")
    add_executable(twistedmetal
        "${CMAKE_CURRENT_SOURCE_DIR}/src/boot_main.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gamefile.cpp"   # the game's code from a data file (TM_GAME_FILE, below)
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gameface_none.c" # ... and not in this program
        "${CMAKE_CURRENT_SOURCE_DIR}/src/hle_extra.cpp"     # imports the runtime lacks
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_pc_options.cpp" # PC OPTIONS in the game's Options menu
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_pc_options_ui.cpp" # and its page
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mouse.cpp"      # keyboard and mouse
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_moves.cpp"      # one button for what takes two of them, or a flick, on the console
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_pad_feel.cpp"   # a DualSense feels the car: triggers, light bar, touch pad, battery
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mash.cpp" # a tap out of the ice or a magnet counts the same at every frame rate
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_talon.cpp" # the helicopter's turbo is as fast at every frame rate
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_boxes.cpp"      # a body without a place does not break the physics
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_standstill.cpp" # a game that stands still says who holds it
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_solver.cpp"     # a broken list of the physics' solver does not stop the game
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_scene_sound.cpp" # a story scene never waits for a voice that is gone
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_start_screen.cpp"  # the picture until the game's own first one
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_look.cpp"       # the mouse turns the view around the car
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_keep_view.cpp"  # the view a player has chosen stays his
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_aim.cpp"        # the mouse in sights, turrets, gunner's views and steered weapons
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_prepare.cpp"    # the shaders before the game draws; TM_PREPARE, TM_PC_CHECK
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gamefiles.cpp"  # the shader programs in the player's files
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_wide.cpp"       # views wider or higher than 16:9
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_detail.cpp"     # models and effects in full detail far away
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_bomb_lock.cpp"  # the remote bomb keeps its target
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_online.cpp"     # the LAN mode over the players' network
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_net_check.cpp"  # .. and what others send is looked through first
        ${TM_DESIGN_SOURCES}                                # players' own paint jobs
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_balance.cpp"    # the tuning numbers Sony's servers sent, the same for a whole room
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_bots.cpp"       # computer drivers in online matches, and their rows in the match's settings
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_bots_director.cpp"   # .. who of them attacks whom, as offline
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_bots_head.cpp"       # .. and how well: flight, health, aim, driving, bots against bots
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_bots_eyes.cpp"       # .. and that he shoots only at what he sees
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_quit_row.cpp"   # QUIT GAME in the main menu, and its question
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_eighteen_net.cpp"   # 18 people in the session: its longer messages
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_eighteen_cars.cpp"   # 18 cars: what a longer count cannot do
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_eighteen_trap.cpp"  # .. a tool for tests: who uses a table that has moved
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_eighteen_pages.cpp"   # 18 people on the pages: rooms, results, end of a match
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_lobby.cpp"      # the list of online games: bars, order, joining, QUICK ONLINE ACTION
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_join.cpp"       # .. how a room is joined, and the line at its host
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_door.cpp"       # .. its password, and who was thrown out
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_door_word.cpp"  # .. the key made of it, and what the host answers
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_ask.cpp"        # a text field with letters for a controller, and a question
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_name.cpp"       # a player's name, the same for good
        ${TM_WATCH_SOURCES}                                 # who only watches; what the program's files are
        ${TM_HONOR_SOURCES}                                 # what the server gave somebody: the aura, a name that glows
        ${TM_CAGE_SOURCES}                                  # ELECTRIC CAGE online
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_send_rate.cpp"  # online: how often the cars' data goes out
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mods.cpp"       # mods: files, textures, balance
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mods_page.cpp"  # MODS in the main menu: the page
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mods_link.cpp"  # ... and its two files to the launcher, which does the work
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_wrapper.cpp"    # DLSS 5: loads ReShade out of Calypso's folder wrapper, when it is on
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_last_match.cpp" # what the launcher shows as "Your last match"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_polish.cpp"     # repairs of the game itself that belong to no other file
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_rate.cpp"       # what the game counts in pictures goes by time (tools/rate_places.txt)
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_prompts.cpp"    # button prompts of the controller in use
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars.cpp"        # Crazy 8, Yellow Jacket and Twister: who they are
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_doors.cpp"          # doors into the game's code for later cars: each leads to the original until somebody needs it
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_hatch.cpp"   # Minion's driver in the menus: he stands in the open hatch
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_menu.cpp"   # their places in the menus
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_show.cpp"   # .. and their models there, read when somebody looks at one
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_movie.cpp"  # their names and pictures in the menus' movie
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_special.cpp" # their special attacks
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_loader.cpp"  # Mr. Slam's boom and bucket
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_sound.cpp"  # their sound
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_beat.cpp"   # the beat of Thumper's Sound Wave
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_crew.cpp"   # the people in them
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_newcars_paint.cpp"  # their paint
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_carsize.cpp"       # Darkside a tenth smaller, made on the player's PC
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_fullcars.cpp"       # the cars of all others as their owners see them
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_floor.cpp"      # the physics' time at frame rates the console never had
        "${CMAKE_CURRENT_SOURCE_DIR}/src/calypso_utf8.manifest" # paths with foreign letters work
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_notice.cpp"     # our own messages, one after the other
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_game_pages.cpp" # the game's own pages CONTROLS and DISPLAY with a keyboard
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_trophy.cpp"     # the plate of a won trophy
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_inflate.cpp"    # host DEFLATE for the SPU decompressor
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_inflate_fast.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/vdec_mf.cpp"       # H.264 for cellVdec, on the Media Foundation MFT
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_ac3.cpp"        # the films' sound on every PC (AC-3)
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_mixer.c"        # the title's sound mixer on several threads
        "${CMAKE_CURRENT_SOURCE_DIR}/src/vdec_hle.cpp"      # the cellVdec*Ex entry points the title actually calls
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_voice.cpp"        # voice chat: the title's rules, the plate, PC SETTINGS: VOICE
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_page_draw.cpp"    # letters, strokes and keys of the program's own pages
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_rows_display.cpp" # PC SETTINGS: the page DISPLAY
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_rows_picture.cpp" # PC SETTINGS: the pages HDR, GRAPHICS and EFFECTS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_hdr_page.cpp"  # PC SETTINGS: CALIBRATE, the four steps of HDR
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_screens.cpp"      # the screens of this PC and their rates (also in calypso_pc)
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_display.cpp"      # the screen the game is on: another rate, the question, the way back
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_keys_page.cpp"  # PC SETTINGS: CHANGE KEYS, trigger point, stick curve
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_menu_pointer.cpp"      # the mouse in the game's own menus
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_jpeg_exit.cpp"  # a damaged picture in a menu film stays empty
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_pointer.cpp"    # the mouse on the program's own pages
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_presets.cpp"      # LOW to ULTRA, and which of them suits this PC
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_hud.cpp"          # the match HUD at the player's size and distances
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_hud_layout.cpp"   # where its parts stand then
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_perf.cpp"         # the performance display: its numbers and letters
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_rows_hud.cpp"     # PC SETTINGS: the page HUD
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_rows_game.cpp"    # PC SETTINGS: LANGUAGE and QUIT THE GAME
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_music.cpp"        # the player's own music: Spotify and other players, steered from the game
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_music_files.cpp"  # on Linux: what the launcher hands over of it
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_music_folder.cpp" # the songs of a folder, played by the game itself
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_music_lists.cpp"  # his playlists
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_music_page.cpp"   # PC SETTINGS: the page MUSIC, and the plate with a new song's name
        ${TM_SCAFFOLD_SOURCES}
        ${GEN_SOURCES}
        ${SPU_SOURCES}
        ${RECOMP_SOURCES}
    )
    tm_configure_target(twistedmetal "${TM_RECOMP_DIR}")
    # In the exe: the project's logo, Calypso (../branding/calypso.ico), as its icon, the pictures of the start picture (src/tm_start_screen.cpp), and as 106 the list of
    # the game's pipelines (src/tm_prepare.cpp; made by ../tools/shader_list, nothing of the game in it).
    get_filename_component(TM_BRANDING "${CMAKE_CURRENT_SOURCE_DIR}/../branding" ABSOLUTE)
    if(WIN32 AND EXISTS "${TM_BRANDING}/calypso.ico")
        enable_language(RC)
        set(TM_RC "1 ICON \"${TM_BRANDING}/calypso.ico\"\n")
        set(TM_RC_FILES "${TM_BRANDING}/calypso.ico")
        set(TM_RC_ID 101)
        foreach(pic face face_a word word_a still)
            string(APPEND TM_RC "${TM_RC_ID} RCDATA \"${TM_BRANDING}/start/${pic}.jpg\"\n")
            list(APPEND TM_RC_FILES "${TM_BRANDING}/start/${pic}.jpg")
            math(EXPR TM_RC_ID "${TM_RC_ID} + 1")
        endforeach()
        string(APPEND TM_RC "106 RCDATA \"${CMAKE_CURRENT_SOURCE_DIR}/data/shaders.cpl\"\n")
        list(APPEND TM_RC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/data/shaders.cpl")
        file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/calypso.rc" "${TM_RC}")
        set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/calypso.rc" PROPERTIES OBJECT_DEPENDS "${TM_RC_FILES}")
        target_sources(twistedmetal PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/calypso.rc")
    endif()
    if(TM_RUST_PPU_LIB)
        target_link_libraries(twistedmetal PRIVATE "${TM_RUST_PPU_LIB}" userenv ntdll synchronization)  # synchronization: Rust std locks (WaitOnAddress)
    endif()
    # The temporal upscalers (ps3recomp/libs/video/rsx_upscale_engine.h): NVIDIA's door to its driver is linked, all else is loaded from beside the program when a player
    # chooses it. No DLL of frame generation is ever taken along.
    if(WIN32)
        set(UPSCALE_SDKS "${CMAKE_CURRENT_SOURCE_DIR}/../sdk" CACHE PATH "folder with dlss-310.9.16, fsr-sdk-2.4.0-bin and xess-3.0.2")
        target_link_directories(twistedmetal PRIVATE "${UPSCALE_SDKS}/dlss-310.9.16/lib/Windows_x86_64/x64")
        target_link_libraries(twistedmetal PRIVATE wintrust version)
        foreach(dll "dlss-310.9.16/lib/Windows_x86_64/rel/nvngx_dlss.dll" "fsr-sdk-2.4.0-bin/amd_fidelityfx_loader_dx12.dll" "fsr-sdk-2.4.0-bin/amd_fidelityfx_upscaler_dx12.dll" "xess-3.0.2/sdk/bin/libxess.dll")
            if(EXISTS "${UPSCALE_SDKS}/${dll}")
                add_custom_command(TARGET twistedmetal POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "${UPSCALE_SDKS}/${dll}" "$<TARGET_FILE_DIR:twistedmetal>" VERBATIM)
            endif()
        endforeach()
    endif()
    # What the launcher asks about this PC, before there is a game: the C runtime is inside, so it runs on any Windows.
    if(WIN32)
        add_executable(calypso_pc WIN32
            "${CMAKE_CURRENT_SOURCE_DIR}/src/calypso_pc.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_screens.cpp"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_presets.cpp"
            "${PS3RECOMP_DIR}/libs/video/rsx_screen_hdr.c"
            "${CMAKE_CURRENT_SOURCE_DIR}/src/calypso_utf8.manifest")
        target_include_directories(calypso_pc PRIVATE "${PS3RECOMP_DIR}/libs/video")
        set_property(TARGET calypso_pc PROPERTY MSVC_RUNTIME_LIBRARY MultiThreaded)
        target_link_options(calypso_pc PRIVATE /ENTRY:mainCRTStartup)
        target_link_libraries(calypso_pc PRIVATE d3d12 dxgi)
    endif()
    # Players' own paint jobs, online: calypso_designs.dll (../calypso_designs: Rust, all of it ours, its C runtime inside) reads the designs of the other players. Every build
    # lays it beside the exe (and beside engine/TwistedMetal.exe, TM_GAME_FILE): without it everybody else drives in factory paint.
    get_filename_component(TM_DESIGNS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../calypso_designs" ABSOLUTE)
    if(WIN32 AND EXISTS "${TM_DESIGNS_DIR}/dll/Cargo.toml")
        find_program(TM_CARGO cargo HINTS "$ENV{USERPROFILE}/.cargo/bin" REQUIRED)
        file(GLOB TM_DESIGNS_SRC CONFIGURE_DEPENDS "${TM_DESIGNS_DIR}/cdz/src/*.rs" "${TM_DESIGNS_DIR}/dll/src/*.rs" "${TM_DESIGNS_DIR}/*/Cargo.toml" "${TM_DESIGNS_DIR}/*/Cargo.lock")
        set(TM_DESIGNS_DLL "${CMAKE_CURRENT_BINARY_DIR}/calypso_designs.dll")
        set(TM_DESIGNS_TOO "")
        if(TM_GAME_FILE)
            set(TM_DESIGNS_TOO COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/engine"
                COMMAND "${CMAKE_COMMAND}" -E copy "${TM_DESIGNS_DIR}/dll/target/release/calypso_designs.dll" "${CMAKE_CURRENT_BINARY_DIR}/engine/calypso_designs.dll")
        endif()
        # players get this file: no folder of this PC in it
        file(TO_NATIVE_PATH "$ENV{USERPROFILE}" TM_DESIGNS_HOME)
        get_filename_component(TM_DESIGNS_TOP "${TM_DESIGNS_DIR}/.." ABSOLUTE)
        file(TO_NATIVE_PATH "${TM_DESIGNS_TOP}" TM_DESIGNS_TOP)
        # started IN dll/: only there cargo reads its .cargo/config.toml (the C runtime inside); RUSTFLAGS would take its place
        add_custom_command(OUTPUT "${TM_DESIGNS_DLL}"
            COMMAND "${CMAKE_COMMAND}" -E env --unset=RUSTFLAGS "${TM_CARGO}" build --release --offline --target-dir target --config "target.x86_64-pc-windows-msvc.rustflags=['--remap-path-prefix=${TM_DESIGNS_HOME}=~','--remap-path-prefix=${TM_DESIGNS_TOP}=calypso']"
            COMMAND "${CMAKE_COMMAND}" -E copy "${TM_DESIGNS_DIR}/dll/target/release/calypso_designs.dll" "${TM_DESIGNS_DLL}"
            ${TM_DESIGNS_TOO}
            COMMAND "${CMAKE_COMMAND}" -E touch "${TM_DESIGNS_DLL}"
            WORKING_DIRECTORY "${TM_DESIGNS_DIR}/dll" DEPENDS ${TM_DESIGNS_SRC} "${TM_DESIGNS_DIR}/dll/.cargo/config.toml"
            COMMENT "calypso_designs.dll" VERBATIM)
        add_custom_target(calypso_designs ALL DEPENDS "${TM_DESIGNS_DLL}")
        add_dependencies(twistedmetal calypso_designs)
    endif()
    target_compile_definitions(twistedmetal PRIVATE TM_TITLE_${TM_TITLE}=1 TM_EBOOT_V${TM_EBOOT_VER}=1)
    if(TM_TITLE STREQUAL "BCUS98106" AND TM_EBOOT_VER STREQUAL "0100")
        target_compile_definitions(twistedmetal PRIVATE TM_US_ADDRESS_HOOKS=1)
    else()
        target_compile_definitions(twistedmetal PRIVATE TM_US_ADDRESS_HOOKS=0)
    endif()
    if(NOT MSVC)
        # Generated code: warnings bury what matters, and a PPC fmadd must not be
        # fused or split differently from what the lifter wrote.
        set_source_files_properties(${RECOMP_SOURCES} PROPERTIES
            COMPILE_OPTIONS "-w;-ffp-contract=off;${TM_RECOMP_COMPILE_OPTIONS}")
    endif()
    if(MSVC)
        # clang-cl links the prebuilt runtime .lib, which drops the runtime's
        # PUBLIC -msse4.1: the lifted SPU sources, which compile spu_helpers.h's
        # static inlines themselves, took the scalar shufb, local-store and float
        # helpers. No contraction: with FMA in the ISA, clang would fuse an SPU
        # fm + fa the lifter kept apart.
        set(TM_SPU_ISA "/arch:AVX2" CACHE STRING
            "ISA for the lifted SPU sources (-msse4.1 = the runtime's own minimum)")
        # SPU_FAST_FLOAT (ps3recomp runtime/spu/spu_helpers.h): the SPU float
        # add/multiply/fma on host instructions, exact path kept for results
        # that are not normal singles. The post-FX jobs are almost all fma.
        option(TM_SPU_FAST_FLOAT "Host float instructions in the lifted SPU code" ON)
        set(TM_SPU_DEFS "")
        if(TM_SPU_FAST_FLOAT)
            set(TM_SPU_DEFS ";-DSPU_FAST_FLOAT")
        endif()
        # Host float only in the SPURS job programs (post-FX, geometry). The
        # embedded SPU images are Havok's collision and solver workers, whose
        # results the PPU side cross-checks: those keep the exact SPU float.
        option(TM_SPU_FAST_FLOAT_ALL "Host float in the embedded SPU images too" OFF)
        set(TM_SPU_JOB_SOURCES ${SPU_SOURCES})
        set(TM_SPU_EMBEDDED_SOURCES ${SPU_SOURCES})
        # ... and in the audio mixer: the policy module and the five ELFs it
        # runs (spu_0006..spu_0010) are DSP, one fma after another, and on the
        # exact path one worker could not mix in real time.
        set(TM_SPU_FAST_RE "/(job_[0-9A-F]+|pm_[0-9A-F]+|spu_00(06|07|08|09|10)_at_[0-9A-F]+)/")
        list(FILTER TM_SPU_JOB_SOURCES INCLUDE REGEX "${TM_SPU_FAST_RE}")
        list(FILTER TM_SPU_EMBEDDED_SOURCES EXCLUDE REGEX "${TM_SPU_FAST_RE}")
        set_source_files_properties(${TM_SPU_JOB_SOURCES} PROPERTIES
            COMPILE_OPTIONS "${TM_SPU_ISA};-ffp-contract=off${TM_SPU_DEFS}")
        if(TM_SPU_FAST_FLOAT_ALL)
            set_source_files_properties(${TM_SPU_EMBEDDED_SOURCES} PROPERTIES
                COMPILE_OPTIONS "${TM_SPU_ISA};-ffp-contract=off${TM_SPU_DEFS}")
        else()
            set_source_files_properties(${TM_SPU_EMBEDDED_SOURCES} PROPERTIES
                COMPILE_OPTIONS "${TM_SPU_ISA};-ffp-contract=off")
        endif()
    endif()

    # The program WITHOUT the game's code, engine/TwistedMetal.exe, and the game's code as a data file beside it (src/tm_gamefile.h): what a player gets
    # is this program, and the file is made on his PC. Both come from the very objects of the program above, so both play the same.
    #   needs.txt      what the program calls in the game's code; the build stops when something that runs before main() would
    #   game.dat       the translated code: tm_ppu.lib and the SPU programs, linked by our maker
    #   tm_gameface.c  the doors into it, and what it gets from the program. A name missing on either side is an error here, never at a player's
    option(TM_GAME_FILE "Also build engine/TwistedMetal.exe, which loads the game's code from a data file" OFF)
    set(TM_MAKER "" CACHE FILEPATH "maker.exe, for TM_GAME_FILE (tmrs/tools/maker)")
    set(TM_GAME_ID "" CACHE STRING "id of the data file; empty: the checksum of what is in it")
    if(TM_GAME_FILE)
        if(NOT EXISTS "${TM_MAKER}" OR NOT TM_RUST_PPU_LIB)
            message(FATAL_ERROR "TM_GAME_FILE needs TM_MAKER (maker.exe) and TM_RUST_PPU_LIB")
        endif()
        set(_e "${CMAKE_CURRENT_BINARY_DIR}/engine")
        set(_game_re "/spu_gen/|/tm_spu_jobs\\.c|/spu_workloads\\.c")
        set(_game_objs "$<FILTER:$<TARGET_OBJECTS:twistedmetal>,INCLUDE,${_game_re}>")
        set(_engine_objs "$<FILTER:$<TARGET_OBJECTS:twistedmetal>,EXCLUDE,${_game_re}|/tm_gameface_none\\.c|\\.res$>")
        file(GENERATE OUTPUT "${_e}/engine.rsp" CONTENT "$<JOIN:${_engine_objs},\n>\n")
        file(GENERATE OUTPUT "${_e}/game.rsp"   CONTENT "$<JOIN:${_game_objs},\n>\n")
        set(_id "")
        if(TM_GAME_ID)
            set(_id --id "${TM_GAME_ID}")
        endif()
        add_custom_command(OUTPUT "${_e}/needs.txt"
            COMMAND "${TM_MAKER}" needs "${_e}/needs.txt" "@${_e}/engine.rsp" "${PS3RECOMP_RUNTIME_LIB}" -- "@${_e}/game.rsp" "${TM_RUST_PPU_LIB}"
            DEPENDS "${_engine_objs}" "${_game_objs}" "${PS3RECOMP_RUNTIME_LIB}" "${TM_RUST_PPU_LIB}" "${TM_MAKER}" "${_e}/engine.rsp" "${_e}/game.rsp" VERBATIM)
        add_custom_command(OUTPUT "${_e}/game.dat"
            COMMAND "${TM_MAKER}" link "${_e}/game.dat" ${_id} --roots "${_e}/needs.txt" "@${_e}/game.rsp" "${TM_RUST_PPU_LIB}"
            DEPENDS "${_e}/needs.txt" "${_game_objs}" "${TM_RUST_PPU_LIB}" "${TM_MAKER}" VERBATIM)
        add_custom_command(OUTPUT "${_e}/tm_gameface.c"
            COMMAND "${TM_MAKER}" face "${_e}/game.dat" "${_e}/tm_gameface.c"
            DEPENDS "${_e}/game.dat" "${TM_MAKER}" VERBATIM)
        add_executable(tm_engine "${_engine_objs}" "${_e}/tm_gameface.c" "${CMAKE_CURRENT_SOURCE_DIR}/src/calypso_utf8.manifest")      # (the manifest is no object: without it here a player whose folder has foreign letters has no game)
        # The ATRAC3 decoder is FFmpeg's (LGPL 2.1): in what players get it is a DLL of its own that anybody may exchange, and its source goes along
        # (tools/make_release.py). Its import library stands before the runtime's, whose own copy of it then stays out.
        file(GLOB _at3 "${PS3RECOMP_DIR}/third_party/at3_standalone/*.cpp")
        add_library(tm_at3 SHARED ${_at3})
        target_compile_options(tm_at3 PRIVATE -w)
        target_link_options(tm_at3 PRIVATE /EXPORT:at3p_open /EXPORT:at3p_close /EXPORT:at3p_flush /EXPORT:at3p_decode)
        set_target_properties(tm_at3 PROPERTIES OUTPUT_NAME calypso_at3 RUNTIME_OUTPUT_DIRECTORY "${_e}" ARCHIVE_OUTPUT_DIRECTORY "${_e}")
        target_link_libraries(tm_engine PRIVATE tm_at3)
        tm_configure_target(tm_engine "${TM_RECOMP_DIR}")
        target_include_directories(tm_engine PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
        if(EXISTS "${CMAKE_CURRENT_BINARY_DIR}/calypso.rc")
            target_sources(tm_engine PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/calypso.rc")
        endif()
        if(UPSCALE_SDKS)      # as for twistedmetal above: NVIDIA's door, and the makers' files beside the program
            target_link_directories(tm_engine PRIVATE "${UPSCALE_SDKS}/dlss-310.9.16/lib/Windows_x86_64/x64")
            add_custom_command(TARGET tm_engine POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE_DIR:twistedmetal>/nvngx_dlss.dll" "$<TARGET_FILE_DIR:twistedmetal>/amd_fidelityfx_loader_dx12.dll" "$<TARGET_FILE_DIR:twistedmetal>/amd_fidelityfx_upscaler_dx12.dll" "$<TARGET_FILE_DIR:twistedmetal>/libxess.dll" "${_e}" VERBATIM)
        endif()
        set_target_properties(tm_engine PROPERTIES OUTPUT_NAME TwistedMetal RUNTIME_OUTPUT_DIRECTORY "${_e}" LINKER_LANGUAGE CXX)
    endif()
endif()

if(TM_BUILD_SMOKE)
    # ps3recomp's smoke title: a hand-written program in the lifter's ABI that
    # checks the loader, the NID bridge, lv2, a guest thread, the frame clock,
    # the RSX backend and sys_process_exit. Generated here rather than taken
    # from ps3recomp's own build, which only makes it on UNIX.
    find_package(Python3 COMPONENTS Interpreter REQUIRED)
    set(TM_SMOKE_GEN "${CMAKE_CURRENT_BINARY_DIR}/smoke")
    add_custom_command(
        OUTPUT "${TM_SMOKE_GEN}/smoke.elf" "${TM_SMOKE_GEN}/ppu_recomp.h"
        COMMAND "${Python3_EXECUTABLE}" "${PS3RECOMP_DIR}/tools/make_smoke_elf.py"
                --out "${TM_SMOKE_GEN}/smoke.elf" --header "${TM_SMOKE_GEN}/ppu_recomp.h"
        DEPENDS "${PS3RECOMP_DIR}/tools/make_smoke_elf.py" "${PS3RECOMP_DIR}/tools/ppu_lifter.py"
        COMMENT "Generating the smoke title's image and ppu_recomp.h")
    add_custom_command(
        OUTPUT "${TM_SMOKE_GEN}/ppu_hle_nids.cpp"
        COMMAND "${Python3_EXECUTABLE}" "${PS3RECOMP_DIR}/tools/gen_hle_nids.py"
                --out "${TM_SMOKE_GEN}/ppu_hle_nids.cpp" --all
        DEPENDS "${PS3RECOMP_DIR}/tools/gen_hle_nids.py" "${PS3RECOMP_DIR}/tools/nid_database.py"
        COMMENT "Generating the HLE NID -> handler table")

    add_executable(twistedmetal_smoke
        "${CMAKE_CURRENT_SOURCE_DIR}/src/boot_main.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/smoke_stubs.cpp"   # the tm_* hooks, empty
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gamefile.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/tm_gameface_none.c"
        ${TM_SCAFFOLD_SOURCES}
        "${PS3RECOMP_DIR}/runtime/ppu/tests/smoke/smoke_recomp.c"
        "${TM_SMOKE_GEN}/ppu_hle_nids.cpp"
        "${TM_SMOKE_GEN}/ppu_recomp.h"
    )
    tm_configure_target(twistedmetal_smoke "${TM_SMOKE_GEN}")
endif()
