#!/usr/bin/env python3
"""Puts the port's hooks into the generated C++ under src/recomp, after every lift.

The lifter emits every guest function as a direct C++ call, so
ppu_register_function -- which only redirects INDIRECT dispatch -- cannot
replace one. What cannot be done at run time is done to the text here:

  overrides    a function is replaced: its body is renamed func_X_lifted, the
               replacement in src/*.cpp is called func_X
  trace        the same for a function we only want to watch
  numbers      a constant in one function gets another value
  before_call  a function of ours runs right before one call
  at           the number in one instruction, told by its address, gets another value: in every body it was lifted into
  after        a function of ours runs right behind one instruction, told by its address
  blinks       a function that blinks with the frame clock gets real time
  rate         what the game counts in pictures goes by time (rate_places.txt)

The entries are in TITLES (the port's own) and GROUPS (one table for each group
that works on it); how they are written stands above GROUPS.

Everything is looked up and counted first, and written only when the code is as
the tables say: a stop leaves every file as it was. A second run changes
nothing. Taking a hook out, or changing a number again, needs a fresh lift (or
a copy of one); a place of rate_places.txt does not.

Run after every re-lift:  python tools/post_lift.py
Only look, write nothing:  --check
A lift of another binary passes its title id:  --title BCES01010
"""
import argparse
import ast
import bisect
import collections
import glob
import os
import re
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import rate_places  # noqa: E402

# guest address -> reason. The lifted definition is renamed to <name>_lifted;
# src/hle_extra.cpp defines the replacement under the original name.
OVERRIDES = {
    '0034ACAC': "the title's log(level, fmt, ...)",
    '00980B20': "the title's second log(level, fmt, ...) -- FIOS, ArchiveLoader, WorldLoader",
    '004740EC': "the title's third log(channel, fmt, ...) -- the Ui state machine",
    '009CF718': 'TEMP diag: BRB driver block callback (call counter)',
    '009D9590': 'TEMP diag: BRB output processing (call counter)',
    '009D4200': 'TEMP diag: BRB completion poll (call counter)',
    '009BBE60': 'BRB bank free-to-unload check: always free under TM_BRB_SILENT',
    '009D7B08': 'BRB driver thread loop: idles under TM_BRB_SILENT',
    '004DBEC4': 'TEMP: memalign caller trace (TM_ALLOCTRACE)',
    '004DBB70': 'main heap init: TM_HEAP_MB overrides the fixed 15 MB',
    '0062EB40': 'TEMP diag: world query (cycle probe)',
    '00514EF8': 'TEMP diag: AI line-of-sight raycast (NaN probe)',
    '000DB394': 'TEMP diag: per-frame players update (call counter)',
    '0010C898': 'TEMP diag: frame update (call counter)',
    '00676ED8': 'TEMP diag: particle-pool init (logs that it ran)',
    '00678CE8': 'TEMP diag: particle-pool drain wait (dumps the pool once)',
    '009BBFB8': "BRB list append: skip a node already in the list (TM_SKIP_BANKUNLOAD re-registers banks)",
    '00A22168': "Havok hkSpuJobThreadPool::processAllJobs: with TM_HAVOK_PPU the pool starts no SPU tasks and the PPU side runs the whole step",
    '00A23140': "Havok hkJobQueue mode change: reset of the SPU task counters waits for, then keeps, the tasks still alive (TM_HAVOK_RESET_WAIT)",
    '003AFFE8': "scene-draw interpreter: native Rust in tmrs/crates/tm_native (TM_NATIVE_SCENE=0 runs the lifted one)",
}

# Guest functions to WRAP rather than replace: the lifted body is renamed the
# same way, and src/hle_extra.cpp defines a tracer under the original name that
# logs r3 in/out and calls through. Enabled at run time with TM_TRACE=1.
# These four are RTApp::initHardware's renderer init and its three main
# callees -- the init returns 0 and that is what ends the boot.
TRACE = {
    '00671698': 'renderer init (this, 1280, 720)',
    '00670C10': 'renderer init callee',
    '00671560': 'renderer init callee',
    '006A9430': 'renderer init callee',
    '0076C534': 'fios scheduler ctor (builds m_objectLock..m_workerLock)',
    '0076CDF4': 'fios createSchedulerForMedia',
    '0077A088': 'fios Mutex::lock',
    '00779C18': 'fios Mutex ctor (this, name) -> sys_lwmutex_create',
    '0076CB00': 'fios worker setup (writes the object that is never constructed)',
    '0076756C': 'candidate element ctor (copies a vtable to +0x00)',
    '007556B4': 'fios object base ctor (writes the "FIOS obj ...." tag)',
    '0099790C': 'edge decompressor wait(this, request, ...) -- dumps the request',
    '009978F8': 'edge decompressor isDone(this, request), polled by FIOS -- services the request on the host',
    '0077D180': "the title's command-buffer flush (put = ctx->current): waits for the RSX walker to take the new put",
    '0020C26C': 'WorldLoader::loadGame',
    '0020C33C': 'WorldLoader::loadUi',
    '0020C478': 'WorldLoader::loadCinema',
    '0035FBFC': 'ArchiveLoader::waitIO',
    '0035FD84': 'ArchiveLoader::load',
    '003609AC': 'ArchiveLoader::thread',
    '00474110': 'UiLegal_1::onEnter',
    '00474198': 'UiLegal_1::update',
    '0047447C': 'UiLegal_2::onEnter',
    '00474710': 'UiLegal_3::onEnter',
    '00474A68': 'UiLegal_4::onEnter',
    '00475150': 'UiLegal_Health::onEnter',
    '00475450': 'UiLegal_ESRB::onEnter',
    '005BA908': 'UiState::enter',
    '005BB358': 'UiState::update',
    '005CAEA0': 'UiState::setTimer',
    '004AA780': 'UiNetShutdown::onEnter (NOT IntroMovie -- its own log string names it)',
    '004AAA98': 'UiNetShutdown::update',
    '006AD8E8': 'MoviePlayer::a',
    '006ADA38': 'MoviePlayer::b',
    '004B6270': 'Movie::c',
    '004B6580': 'Movie::d',
    '006AC648': 'MoviePlayer::openFile',
    '0036255C': 'ArchiveLoader::moviesPath',
    '000120C4': 'attractScript',
    '0020C7F8': 'WorldLoader::createWorld (reads script factory +0x3F8)',
    '003A82C8': 'world ctor (takes the script factory in r9)',
    '002B8F38': 'scriptFactory(the one loadGame is normally given)',
    '00059F6C': 'movieNameForId',
    '001DB604': 'playMovieFile',
    '00799B5C': 'movie video-stream path',
    '0079A634': 'movie video-stream path',
    '00799EF0': 'movie video-stream path',
    '0079A1D8': 'movie video-stream path',
    '009B2574': 'cinema load: untraced library callee',
    '009B2784': 'cinema load: untraced library callee',
    '00606F78': 'cinema world load chain',
    '00606CE4': 'cinema world load chain',
    '0036168C': 'cinema world load chain',
    '00361750': 'cinema world load chain',
    '005F8FF4': 'cinema world load chain',
    '00606B6C': 'cinema world load chain',
    '00607670': 'cinema world load chain',
    '0060E500': 'cinema world load chain',
    '00617730': 'cinema world load chain',
    '007675D0': 'cinema world load chain',
    '0076B66C': 'cinema world load chain',
    '004BDA30': 'cinema world init chain',
    '00681630': 'cinema world init chain',
    '005A0AA0': 'cinema world init chain',
    '005A9034': 'cinema world init chain',
    '005A92A0': 'cinema world init chain',
    '006A1FC8': 'cinema world init chain',
    '001111EC': 'cinema world init chain',
    '003C00FC': 'cinema world init chain',
    '006107E8': 'cinema world init chain',
    '005B1D64': 'cinema world init chain',
    '000CBC3C': 'cinema world init chain',
    '003499E0': 'cinema world init chain',
    '003A87C4': 'cinema setup chain',
    '003A9050': 'cinema setup chain',
    '003AA034': 'cinema setup chain',
    '003BE230': 'cinema setup chain',
    '003BE810': 'cinema setup chain',
    '004DDCE0': 'cinema setup chain',
    '004DDD04': 'cinema setup chain',
    '004DDFD0': 'cinema setup chain',
    '00667DF8': 'cinema setup chain',
    '00669F8C': 'cinema setup chain',
    '003C24B4': 'WorldLoader::setup callee',
    '003A8A20': 'WorldLoader::setup callee',
    '004DCB4C': 'WorldLoader::setup callee',
    '003A78C8': 'WorldLoader::setup callee',
    '003622B0': 'WorldLoader::setup callee',
    '0005A028': 'forms avi names st_mid/mg_mid/df_mid (table A)',
    '0005A82C': 'forms an avi name from table A',
    '003D40E0': 'forms st_intro/mg_intro/df_intro + mid/end (table C) -- the campaign cinematics',
    '003D7BE0': 'forms st_intro (table C)',
    '003F1AF0': 'forms mg_intro/df_intro (table C2)',
    '003F33D0': 'forms mg_intro/df_intro (table C2)',
    '0066DD48': 'references avi table A (0x00C7DD34)',
    '002997B8': 'references avi table B (0x00C897B4)',
    '0056EF3C': 'references avi table D (0x00CBBED0)',
    '0056F7B0': 'references avi table D',
    '00692924': 'references avi table D',
    '00693600': 'references avi table D',
    '00693AD0': 'references avi table D',
    '00081D88': 'references avi table D',
    '001DB6B8': 'vtable 0x00CE78E0 slot 1, references avi table B',
    '001DB4FC': 'ctor of the class whose vtable slot 0 is playMovieFile (vtable 0x00CE78E0)',
    '0014BCA8': 'boot::seq',
    '0020C698': 'WorldLoader::setup',
    '00360B90': 'AL::b90',
    '00360C3C': 'AL::c3c',
    '00360E84': 'AL::e84',
    '00360EBC': 'AL::ebc',
    '00360F68': 'AL::f68',
    '00360F88': 'AL::f88',
    '0064BA08': 'updateLoadBar::frame',
    '0064C410': 'loadBar::finish -- sets the load-complete byte',
    '0010E57C': 'setLoadDone -- the other writer of that byte',
    '0036204C': 'AL::204c',
    '004AA5D8': 'a fourth log(level, fmt, ...)',
    '0034F060': 'stringTable::get(table, id) -- names the intro movie',
}

# Guest fragments the lifter emitted without a fall-through edge, mapped to the
# guest address execution should continue at. find_functions ended
# func_0076C534 at 0x0076CAFC while the real function runs to 0x0076CDF4, so the
# ~190 instructions in between became disconnected fragments. Every one of them
# ends in a trampoline except 0x0076CB00, whose loop simply falls off the end of
# the emitted function -- so when the loop exits, the rest of the FIOS scheduler
# constructor never runs, its workers are never built and the caller resumes
# with clobbered callee-saved registers.
FALLTHROUGH = {
    '0076CB00': '0076CBB4',
}

SCOREBOARD = "the scoreboard's 'Sorry, You Lose'"

# Per-title tables. Every address above is a BCUS98106 one.
# BCES01010 (Europe, v01.01): the title's three loggers, found through the
# format strings they are passed, with the same bodies as their US
# counterparts, and the Edge decompressor's wait, the binary's only caller of
# cellSpursEventFlagWait. No tracer or other by-address fix is ported yet; the
# vector-op lowerings below are generic and apply to every title.
TITLES = {
    'BCUS98106': dict(overrides=OVERRIDES, trace=TRACE, fallthrough=FALLTHROUGH, before_call={'00116178': 'tm_havok_hw_patch'},
                      blinks={'00468340': SCOREBOARD}, address_patches=True),
    'BCES01010': dict(overrides={
                          '0034AE6C': "the title's log(level, fmt, ...) (BCUS98106 0x0034ACAC)",
                          '00981860': "the title's second log (BCUS98106 0x00980B20)",
                          '004747BC': "the Ui state machine's log (BCUS98106 0x004740EC)",
                          '0099864C': "the Edge decompressor's completion wait (BCUS98106 0x0099790C)",
                          '00998638': "the Edge decompressor's isDone(this, request), polled by FIOS's archive reader",
                          '00976FD4': "the title's dlmalloc free(mspace, mem), checked under TM_FREECHECK",
                          '0077DEC0': "the title's command-buffer flush (put = ctx->current): waits for the RSX walker to take the new put",
                      },
                      trace={}, fallthrough={}, address_patches=False),
    # BCUS98106 EBOOT 1.06 (docs/migration106/MIGRATION_PLAN_106.md, sections 3.A/3.B). Only the hooks the
    # game needs by default and the ones the test drivers wait on; diagnostics stay on 1.00 until wanted.
    'BCUS98106_0106': dict(overrides={
                          '00356B50': "the title's log(level, fmt, ...) (1.00 0x0034ACAC)",
                          '009953B8': "the title's second log (1.00 0x00980B20)",
                          '004830FC': "the Ui state machine's log (1.00 0x004740EC)",
                          '009CF728': "BRB list append: skip a node already in the list (1.00 0x009BBFB8)",
                          '004EC8D0': "main heap init: TM_HEAP_MB (1.00 0x004DBB70)",
                          '000D9AD0': "per-frame players update (1.00 0x000DB394)",
                          '0010B2D4': "frame update: g_tm_frame_upd, spike stacks, CPU placement (1.00 0x0010C898)",
                          '00A358D8': "Havok hkSpuJobThreadPool::processAllJobs: TM_HAVOK_PPU (1.00 0x00A22168)",
                          '00A368B0': "Havok hkJobQueue mode change: TM_HAVOK_RESET_WAIT (1.00 0x00A23140)",
                          '003BC248': "scene-draw interpreter: native Rust in tmrs106/crates/tm_native (1.00 0x003AFFE8)",
                          '0011350C': "TUS register int(registry, name, &var, default): src/tm_balance.cpp (docs/tus/TUS_PLAN.md)",
                          '00113584': "TUS register float: the same",
                          '00113608': "TUS register uint8: the same",
                          '001134E8': "TUS print routine (compiled out): TM_TUSLOG",
                          '00B408A8': "Havok hkpWorld::stepMultithreaded: dt and cost per step (1.00 0x00B2D138)",
                          '00768B44': "FIOS Allocate: TM_FIOS_MEMTRACK (the 1.06 free() abort)",
                          '00768A78': "FIOS Deallocate: TM_FIOS_MEMTRACK",
                          '004ECAB0': "game heap free(): TM_HEAP_FREECHECK (the 1.06 free() abort)",
                          '0049110C': "UiOptionsMenu builds its list: PC OPTIONS (src/tm_pc_options.cpp)",
                          '004916F0': "UiOptionsMenu::onSelect: PC OPTIONS",
                          '005F7FBC': "menu row with a Flash button: what the Options list passes, for PC OPTIONS",
                          '005F10B0': "menu list with room for n rows: one more for PC OPTIONS",
                          '004612FC': "the pause menu builds its rows: PC Options (src/tm_pc_options.cpp)",
                          '005D4098': "rows with a panel each, room for n: one more for PC Options in the pause menu",
                          '00463BE0': "the pause menu's onSelect: PC Options",
                          '004653A0': "the menu of an online match builds its rows: PC Options (src/tm_pc_options.cpp)",
                          '00468870': "the same menu's onSelect: PC Options",
                          '004DF264': "the pause menu of a story event builds its rows: PC Options (src/tm_pc_options.cpp)",
                          '004E21D0': "the same menu's onSelect: PC Options",
                          '004916B0': "the Options page's update: its rows follow the page's fade, and the menu comes back after PC OPTIONS",
                          '00680978': "camera: field of view across (src/tm_wide.cpp)",
                          '00680A20': "camera: shape (src/tm_wide.cpp)",
                          '0066AF60': "the frame's cameras for the renderer (src/tm_wide.cpp)",
                          '006C0694': "the picture's shape, for what is drawn over the view (src/tm_wide.cpp)",
                          '006C08B8': "where the screen's 3D parts sit, with the numbers of 16:9 (src/tm_wide.cpp)",
                         '00680DB8': "a point of the world to the screen, for labels (src/tm_wide.cpp)",
                         '00680F68': "the same for names, health bars and damage numbers (src/tm_wide.cpp)",
                         '00680B48': "camera: field of view from its tangent, the turbo dash (src/tm_wide.cpp)",
                          '00167438': "another player's gunner turns: 60 times a second (src/tm_online.cpp)",
                          '00167650': "the same for the other kind of vehicle (src/tm_online.cpp)",
                          '00433E50': "the game room page is built: the bots' two rows and BALANCE (src/tm_bots.cpp)",
                          '0043D908': "the head of the game room page: which balance is played (src/tm_bots.cpp)",
                          '004478FC': "the rows of a type of match: the bots' two, not for nuke",
                          '0043B900': "the settings page takes the room's settings: the bots",
                          '0044D0A4': "the room takes the settings page's: the bots",
                          '0044F87C': "the settings page's lines of changed rows: the bots",
                          '004488EC': "the settings page's hint: the bots",
                          '004F2ED8': "a computer driver starts: how good it is, in an online match (src/tm_bots.cpp)",
                      },
                      trace={
                          '0077FFEC': "fios worker setup (1.00 0x0076CB00)",
                          '009AAC5C': "edge decompressor wait(this, request, ...) (1.00 0x0099790C)",
                          '009AAC48': "edge decompressor isDone(this, request) (1.00 0x009978F8)",
                          '0079066C': "command-buffer flush (1.00 0x0077D180)",
                          '0065E838': "updateLoadBar::frame: sets g_tm_main_ctx (1.00 0x0064BA08)",
                      },
                      fallthrough={'0077FFEC': '007800A0'},
                      address_patches=False,
                      # (the forms of the next three: above GROUPS)
                      numbers={'0044F338': ("rows of a match's settings that get a line (src/tm_bots.cpp)", 'ctx->gpr[26] = (int64_t)(int32_t)(%s);', '0x2F', '0x32'),
                               '0043B078': ("the same, where the rows are", 'ctx->gpr[30] = (int64_t)(int32_t)(%s);', '0x2F', '0x32')},
                      before_call={'001151E8': 'tm_havok_hw_patch', # Havok's setup: TM_HAVOK_NOSPU, _CELLRULES, _SPUPOLICY (src/hle_extra.cpp)
                                   '002C7D5C': 'tm_bot_car',       # the car of an online match's bot (src/tm_online.cpp)
                                   '00467F04': 'tm_score_bot',     # the in-game menu's score page lists the bots too (src/tm_bots.cpp)
                                   '0028FAE4': 'tm_score_bot_list',     # the list on the screen, in every mode that has it, not DEATHMATCH alone
                                   '00298628': 'tm_score_bot_lives'},    # TEAM LAST MAN STANDING: a side's lives are its bots' too
                      blinks={'00476578': SCOREBOARD}, blink_clock=('-0x19C', '0x17E << 16'),
                      rate=dict(path=f'{HERE}/rate_places.txt', elf=f'{HERE}/../input/EBOOT.ELF', lifter=f'{HERE}/../../ps3recomp/tools',
                                code_end=0xC8E89C, toc=0xF31AC0)),      # (what tools/setup_game.py gives the lifter)
}
# False for a title the TOI/segment probes below have not been ported to.
ADDRESS_PATCHES = True

# A table for each group that works on the port, for the game's 1.06 program: nobody has to edit anybody else's lines,
# tables() lays them together with TITLES['BCUS98106_0106'] when the tool runs. The same forms hold in both.
#
#   overrides    '0049B628': "what for (src/file.cpp)"         (trace: the same, for a function that is only watched)
#                    void func_0049B628(ppu_context* ctx) is ours then, func_0049B628_lifted(ctx) the original
#   numbers      '0043B078': ("what for", line, was, now)
#                    line: the lifted line, or enough of it, with %s for the number (li() to addic() below write the usual
#                    ones); was, now: text, as the lifter writes numbers ('9', '0x19', '-10088')
#                    a line that stands there more than once: (.., now, 2) changes both, (.., now, 2, 'first') only the
#                    first, (.., now, 3, [1, 3]) the first and the third
#                    several numbers in one function: a list of these
#   before_call  '002C7D5C': 'tm_bot_car'
#                    the key is the address the call returns to (its own + 4), the value a function of ours, another one
#                    for each address: ('tm_name', 2) for a call that stands in two bodies. It gets all registers and may
#                    change them all; HOOKS in tools/ipra.py can say which it really uses (faster).
#   blinks       '00476578': "what for"
#                    what this function (and the pieces of it) reads from the frame clock are ticks of real time: for its
#                    on/off waves, see BLINK_DISP below
#
# Where the game jumps into the middle of a function, the lifter made a second body of it, from there to its end
# (func_00400130 out of func_00400108). A number in that part stands in both, and both need an entry: the tool names the
# ones that are missing.
# An address stands only once in all tables together, and so does the name of a hook. But a function that one group
# replaces may have a number, a call or a blink of another group in it.
#   at           '000CAAA8': ("what for", was, now)
#                    the number of the instruction at this address (the address itself, not the one behind it), in all bodies made from it: no
#                    pieces to look for, and it does not matter how often the same line stands there. was: as the lifter writes it ('0x17C', '-26468')
#   after        '00272804': 'tm_name'
#                    a function of ours right behind the instruction at this address, in all bodies. It gets all registers and may change them all.
#                    Not in front of a call (before_call does that) and not behind a jump.
#   shift        '0029C1F8': ("what for", 0x7E031AF0)
#                    the address this instruction loads from, stores to or makes gets this many bytes added: a table or a field that
#                    has moved to another place (tools/eighteen.txt). In all bodies the instruction was lifted into.
GROUPS_TITLE = 'BCUS98106_0106'


def li(d):              # li d,N
    return 'ctx->gpr[%d] = (int64_t)(int32_t)(%%s);' % d


def cmpwi(a):           # cmpwi a,N
    return '{ int64_t a = (int32_t)ctx->gpr[%d]; int64_t b = (int64_t)%%s; uint32_t cr_val' % a


def cmplwi(a):          # cmplwi a,N
    return '{ uint64_t a = (uint32_t)ctx->gpr[%d]; uint64_t b = (uint64_t)%%s; uint32_t cr_val' % a


def addi(d, a):         # addi d,a,N
    return 'ctx->gpr[%d] = ctx->gpr[%d] + (int64_t)(%%s);' % (d, a)


def addic(d, a):        # addic d,a,N: the low half of an address
    return '{ uint64_t _a = ctx->gpr[%d]; uint64_t _r = _a + (uint64_t)(int64_t)(%%s); ctx->gpr[%d] = _r;' % (a, d)


# ---- The cars' block: guest memory of our own, made and filled by src/tm_newcars*.cpp before the first menu (our notes).
# 128 rows (row = number - 900) for every table the game keeps by car, and the ends of its loops, read while it runs: another car needs no new game code.
CARS = 0x7F200000


def word(o):            # a word of the block, as a signed number
    return f'(int32_t)vm_read32(0x{CARS + o:X}u)'


ROWS, LAST, PAINT_ROWS, PAINT_LAST = word(0), word(4), word(8), word(0xC)       # one behind the last row; the last row; the same for the game's own paint page
READY, HAS_PAINT, ARM, LIMIT, FREE, COUNT = (CARS + o for o in (0x100, 0x180, 0x200, 0x280, 0x300, 0x400))      # bytes, the last two for each side
TIPS, CAR, SKIN, WHEEL, SKIN_INDEX, PORTRAIT = (CARS + o for o in (0x600, 0x800, 0xA00, 0xC00, 0xE00, 0x1000))    # words; the last 0x18 bytes a row
RULES, MIXER = 0x1608280, 0xFD6E50              # the game's objects that had some of them inside
TEXT_SPECIAL, TEXT_TIPS = 40000, 41000          # numbers of texts: + row, + 10 * row (were 9903, 17000)


def to(new, old, was):  # the number that made the address `old`, for `new`
    return str(int(was, 0) + new - old)


def portrait(was):
    return to(PORTRAIT, 0x120D898, was)


def tips(was):
    return to(TIPS, 0xF45034, was)


def moved(what, new, old, was, *addresses):
    return {a: (what, was, to(new, old, was)) for a in addresses}


GROUPS = {
    'jpeg': dict(          # a damaged picture in a menu film stays empty (src/tm_jpeg_exit.cpp)
        overrides={
            '00986284': "setjmp of the films' JPEG reader (src/tm_jpeg_exit.cpp)",
            '009863A8': "longjmp of it (src/tm_jpeg_exit.cpp)",
            '0089058C': "the ten functions that wait for it (src/tm_jpeg_exit.cpp)",
            '00890688': "the same",
            '00C331A8': "the same",
            '00C3324C': "the same",
            '00C332EC': "the same",
            '00C33398': "the same",
            '00C33444': "the same",
            '00C33E84': "the same",
            '00C34018': "the same",
            '00C34138': "the same",
        },
        numbers={
        },
        before_call={
        }),
    'options': dict(
        overrides={
            '005DDF18': "a page of the menus says which row is chosen: the mouse chooses too (src/tm_menu_pointer.cpp)",
            '004E1748': "the pause menu of a story event, once a picture: the mouse in it (src/tm_menu_pointer.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'lobby': dict(
        overrides={
            # the list of games (src/tm_lobby.cpp)
            '00479144': "the list of games opens (src/tm_lobby.cpp)",
            '0047BA04': "its order: room first, then the best connection (src/tm_lobby.cpp)",
            '0047BCD0': "its rows, once a frame: search again, who is gone, bars (src/tm_lobby.cpp)",
            '00479CD8': "the line of an empty list (src/tm_lobby.cpp)",
            '0047CFE4': "a button on it: no try at a host nobody can reach (src/tm_lobby.cpp)",
            '0047D818': "a try to join, once a frame: GAME FULL, no way, 15 s in all (src/tm_lobby.cpp)",
            '004C5360': "BACK on a box that has only an OK (src/tm_lobby.cpp)",
            '005DD434': "the buttons of the page on top, once a frame: the right mouse button in online play (src/tm_lobby.cpp)",
            '002AEDF0': "a game answers the search: a known one is brought up to date (src/tm_lobby.cpp)",
            '002AF1A4': "what a host says about his game: people without bots, no password (src/tm_lobby.cpp)",
            '0048F1A8': "main menu, once a frame: QUICK ONLINE ACTION can be chosen (src/tm_lobby.cpp)",
            '0048FAA4': "main menu, a row is chosen: QUICK ONLINE ACTION (src/tm_lobby.cpp)",
            # people who come and go while bots drive (src/tm_bots.cpp)
            '002AB1D4': "a player has left his place: the bot that takes it (src/tm_bots.cpp)",
            '002AFB24': "the host says who has which place: a bot's goes to a player (src/tm_bots.cpp)",
            '002ACCEC': "somebody has connected: the same on the host (src/tm_bots.cpp)",
            '002C3968': "a dead driver waits for his next car: a bot without lives is out (src/tm_bots.cpp)",
            '002C40F0': "is the match over: LAST MAN STANDING with bots, alone and in teams (src/tm_bots.cpp)",
            '002C93E4': "how many of a side are left: the bots are as good as people (src/tm_bots.cpp)",
            # a match of lives that ends with bots only: its winner and its order (src/tm_bots.cpp)
            '00296530': "everybody in the order of his points: who is out in the order he went (src/tm_bots.cpp)",
            '00297DB8': "the same for each side (src/tm_bots.cpp)",
            '00298094': "the points of the sides: as many lives left on both (src/tm_bots.cpp)",
            '00298B74': "who has won: the best bot, no tie (src/tm_bots.cpp)",
            '00299250': "the place somebody ends on (src/tm_bots.cpp)",
            '005129C0': "a computer driver thinks: in teams he hunts the other side (src/tm_bots.cpp)",
            # (src/tm_online.cpp)
            '00740238': "a connection stands: how long it may be silent (src/tm_online.cpp)",
            # how often the cars' data goes out (src/tm_send_rate.cpp)
            '00265760': "NetCodes' update: the count of updates goes by sixtieths of a second (src/tm_send_rate.cpp)",
            '0026F308': "the own input goes into the sample of the count (src/tm_send_rate.cpp)",
            '0026FBD8': "another player's input is played: cars (src/tm_send_rate.cpp)",
            '0026FF90': "the same: the truck (src/tm_send_rate.cpp)",
            '00270288': "the same: gunners (src/tm_send_rate.cpp)",
            '002705A0': "the same: gunners of the other kind of vehicle (src/tm_send_rate.cpp)",
        },
        numbers={
        },
        before_call={
            # what another player's packet says about its lengths (src/tm_online.cpp)
            '007254C4': 'tm_answer_fits',   # the library copies what a host says about his game to its stack
            '00726180': 'tm_search_fits',   # the same with what somebody says who looks for games
            '0073A694': 'tm_piece_fits',    # a piece of a long message
        }),
    'cars': dict(
        overrides={
            # src/tm_newcars.cpp
            '001DAD9C': "a car is made: 925..927, the lender, the far rows",
            '004E9098': "campaign garage: is it the same car?",
            '00059178': "campaign script: the same",
            '000D91FC': "spawns: 925..927 are cars",
            '001CC9A8': "health",
            '002B30FC': "match rules: is there a limit for this car",
            '002AA680': "match rules: is the car free",
            '00182A08': "may this car be chosen",
            '001CA538': "match rules: a car is lost",
            '00295EB0': "a computer driver's name",
            '000C71B0': "the picture beside KILLED BY",
            '004448C8': "game room: may this car stay",
            '004BDBE4': "respawn page: the same",
            '001E5680': "KILLED BY: a computer driver's car",
            '001AD978': "trophies that count kills by car",
            '00154F98': "the next opponent of an offline match",
            # src/tm_newcars_menu.cpp
            '0035AE68': "a text by set and number: new ones",
            '005D2FBC': "lists of cars: room for 28",
            '005F1874': "lists of cars: which one comes next",
            '003D308C': "names for the menus",
            '003D3978': "menu cars: their paint is ordered",
            '003D0CE0': "menu cars: which rows ours use",
            '003CFF90': "the same",
            '003D9918': "the same",
            '003D95DC': "the same",
            '003D9B9C': "the same",
            '003D5BD0': "the same",
            '0018306C': "portraits",
            '0020F198': "the menus' world: our menu models",
            # src/tm_newcars_special.cpp
            '001BF3E8': "a car's weapons: our special attacks",
            '001C6C40': "a ram, on the PC of the victim",
            '0026D2D4': "a ram, on the PC of the attacker",
            # src/tm_newcars_sound.cpp
            '00621150': "sound files of a car: the donor's",
            '009C6070': "a sound bank comes into memory: the engine's pitch",
            '00613FB0': "sounds of launchers: the donor's name",
            '0061416C': "the same",
            '00614650': "the same",
            '0061480C': "the same",
            # src/tm_newcars_crew.cpp
            '00397208': "the people of a car are made: their size",
            '003A8A6C': "who leans out for a special",
            '0062528C': "voices: no gunner's voice for Twister",
            '00625460': "the same",
            '00625620': "the same",
            # src/tm_newcars_paint.cpp
            '002B8168': "a player's car is written down: its look",
            '00084A38': "which node receives the paint",
            '00084AF8': "the same, read",
            '00084B18': "paint files",
            '00084BA0': "the same",
            '00084E74': "the same",
            '00085964': "the same",
            '0008599C': "is a skin allowed",
            '00085A94': "default looks",
            '00085BCC': "the look that was chosen",
            '0026CF3C': "look in the request to the host; then the paint shop's part",
            '00159F94': "paint records: a store of our own",
            '00159FBC': "the same",
            '00159FE8': "the same",
            '00084CC8': "names of colours and skins",
            '00084D48': "the same",
            '00084DAC': "the same",
            '00084E10': "the same",
            '002B82E0': "custom skin of the original: none",
            # doors for later cars: src/tm_doors.cpp calls the original, until somebody needs one
            '003D9290': "door: name of a car for the menus, by row",
            '002B211C': "door: match rules: FREE and COUNT are made anew",
            '0046CCA4': "door: respawn menu: may this car stay",
            '004534CC': "door: game room: a car is taken",
            '004BEE88': "door: respawn page: the same",
            '00272688': "door: message 04 is read",
            '00260150': "door: message 04 is written",
            '003D9C88': "door: menu cars: every car is hidden or shown",
            '003D8C08': "door: menu cars: a driver takes another pose",
            '003B6900': "door: menu cars: class of an object",
            '004CD938': "door: menu cars: the objects of a world that was loaded",
            '003D4F70': "door: menu cars: an object of the menu world is one",
            '000CA320': "door: the paint mixer starts again: clears READY",
            '000CBB40': "door: the same, in a match",
            '000CA7F0': "door: a job for the paint mixer",
            '000CA928': "door: the paint mixer works, in the menus",
            '000CB110': "door: the same, in a match",
            '00274DC0': "door: a message about a car",
            '0027AFD8': "door: the same",
            '003D92D8': "door: menu cars: which one is shown",
            '003D96BC': "door: menu cars: the driver and his side arm",
            '005E19D4': "door: a picture of a movie by its number",
            '005E1CA8': "door: a movie clip goes to a picture",
            '005E2134': "door: the same",
            '00065818': "door: own weapons",
            '00067DC0': "door: the same",
            '001D48C8': "door: the same",
            '0052C080': "door: a computer driver uses his special",
            '00606AF0': "door: a world is loaded: whose cars",
            '00610130': "door: sounds of a car",
            '000945E0': "door: handling",
            '00061FF0': "door: camera",
            '002696D0': "door: messages of the online match by car",
            '00227B60': "door: statistics by car",
            '00054A98': "door: the same",
            '002C766C': "door: an online computer driver gets a car and a name",
            '002B258C': "door: match rules: a car for a mode",
            '0026D980': "door: message 46, a kill: written",
            '002800F8': "door: the same: read",
            '00545E9C': "door: start places: big car or not, by the number",
            '005460B0': "door: the same, respawn",
            '005462B0': "door: the same",
            '00218574': "door: places in the race, by the number",
            '00153F50': "door: the last opponents, by the number",
            '00455450': "door: game room: the list of people",
            '001D6C10': "door: own weapons, turret, trailer",
            '00332BA8': "door: the same",
            '00329300': "door: the same",
            '0032AE8C': "door: the same",
            '0015FD50': "door: the same",
            '001BE330': "door: the same",
            '00109964': "door: the same",
            '00065D30': "door: the same",
            '00065D9C': "door: the same",
            '001D2E60': "door: the same",
            '001F69D0': "door: the same",
            '001FDF98': "door: the same",
            '001D2A04': "door: the same",
            '001B36F0': "door: paint pictures that are kept, by the number",
            '001B4628': "door: the same",
            '001B4BE8': "door: the same",
        },
        numbers={
            '000557A4': ("portraits", addic(3, 3), '-31688', portrait('-31688')),
            '000C71B0': ("portraits", addic(3, 3), '-10508', portrait('-10508')),
            '001994B0': [("portraits", addic(4, 4), '-10088', portrait('-10088')), ("number of tips", addic(3, 3), '0x5034', tips('0x5034'))],
            '003DC838': [("lists of cars, their end", cmpwi(25), '0x19', ROWS), ("portraits", addic(29, 29), '-10088', portrait('-10088'))],
            '003FC6D8': ("lists of cars, their end", cmpwi(29), '0x19', ROWS),
            '003FCD88': ("lists of cars, their end", cmpwi(3), '0x19', ROWS),
            '003FDBB4': [("lists of cars, their end", cmpwi(3), '0x19', ROWS), ("the same", cmpwi(29), '0x19', ROWS)],
            '003FE728': ("lists of cars, their end", cmpwi(29), '0x19', ROWS),
            '003FEC28': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '003FFDA0': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00400108': ("lists of cars, their end", cmpwi(26), '0x19', ROWS),
            '00429188': ("lists of cars, their end", cmpwi(22), '0x19', ROWS),
            '00438C78': ("lists of cars, their end", cmpwi(29), '0x19', ROWS),
            '004448C8': [("lists of cars, their end", cmpwi(24), '0x19', ROWS), ("the same", cmpwi(26), '0x19', ROWS), ("the same", cmpwi(27), '0x19', ROWS)],
            '0044DEF4': ("range of a car, the last", cmpwi(28), '0x18', LAST, 2),
            '004538A4': ("range of a car, the last", cmpwi(30), '0x18', LAST, 2, 'first'),
            '0046B460': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '0046C398': ("lists of cars, their end", cmpwi(20), '0x19', ROWS),
            '0046CCA4': [("lists of cars, their end", cmpwi(24), '0x19', ROWS), ("the same", cmpwi(30), '0x19', ROWS), ("the same", cmpwi(25), '0x19', ROWS)],
            '0046D920': ("portraits", addic(29, 29), '-10088', portrait('-10088')),
            '0046E348': ("portraits", addic(29, 29), '-10088', portrait('-10088')),
            '0046EA8C': ("portraits", addic(30, 30), '-10088', portrait('-10088')),
            '0046F144': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '0049B628': ("lists of cars, their end", cmpwi(18), '0x19', ROWS),
            '0049BFC8': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '0049C8E4': ("range of a car, the last", cmpwi(5), '0x18', LAST),
            '0049DF20': ("lists of cars, their end", cmpwi(24), '0x19', ROWS),
            '0049E938': ("lists of cars, their end", cmpwi(25), '0x19', ROWS),
            '0049F6B8': ("range of a car, the last", cmpwi(5), '0x18', LAST),
            '004A0E00': ("lists of cars, their end", cmpwi(22), '0x19', ROWS),
            '004BC9D8': ("lists of cars, their end", cmpwi(3), '0x19', ROWS),
            '004BDBE4': [("lists of cars, their end", cmpwi(21), '0x19', ROWS), ("the same", cmpwi(29), '0x19', ROWS), ("the same", cmpwi(23), '0x19', ROWS)],
            '004BE050': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '004BF2C0': ("range of a car, the last", cmpwi(4), '0x18', LAST),
            '004BFF58': ("range of a car, the last", cmpwi(27), '0x18', LAST, 2),
            '004C0448': ("lists of cars, their end", cmpwi(28), '0x19', ROWS),
            '004EB8F0': ("portraits", addic(4, 4), '-10088', portrait('-10088')),
            # the campaign's "pick best vehicle for event" and the page of the vehicle tips
            '004EA8D0': ("lists of cars, their end", cmpwi(29), '0x19', ROWS),
            '004EAF28': ("lists of cars, their end", cmpwi(30), '0x19', ROWS),
            '004EB6E4': [("lists of cars, their end", cmpwi(3), '0x19', ROWS), ("the same", cmpwi(28), '0x19', ROWS)],
            '004D8944': [("lists of cars, their end", cmpwi(24), '0x18', LAST), ("number of tips", addic(29, 29), '0x5034', tips('0x5034'))],
            '004D8EEC': ("number of tips", addic(5, 5), '0x5034', tips('0x5034')),
            '004D9254': [("number of tips", addic(28, 3), '0x5034', tips('0x5034')), ("the same", addic(4, 4), '0x5034', tips('0x5034'))],
            # pieces of 400108, 4448C8, 46C398, 46EA8C
            '00400130': ("lists of cars, their end", cmpwi(26), '0x19', ROWS),
            '00400198': ("lists of cars, their end", cmpwi(26), '0x19', ROWS),
            '004001B0': ("lists of cars, their end", cmpwi(26), '0x19', ROWS),
            '00444980': [("lists of cars, their end", cmpwi(24), '0x19', ROWS), ("the same", cmpwi(26), '0x19', ROWS), ("the same", cmpwi(27), '0x19', ROWS)],
            '00444B28': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00444C24': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00444F28': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00444F38': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00444F60': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '00444F64': ("lists of cars, their end", cmpwi(27), '0x19', ROWS),
            '0046C510': ("lists of cars, their end", cmpwi(20), '0x19', ROWS),
            '0046C57C': ("lists of cars, their end", cmpwi(20), '0x19', ROWS),
            '0046EB38': ("portraits", addic(30, 30), '-10088', portrait('-10088')),
            '0046ECA8': ("portraits", addic(30, 30), '-10088', portrait('-10088')),
            '0046ECD8': ("portraits", addic(30, 30), '-10088', portrait('-10088')),
        },
        at={
            **moved("the menu car has its paint", READY, 0xFD7350, '0x7350', '003FD570', '0049C900', '004A82B8'),
            # the mixer that makes the paint keeps these bytes in its own object, + the car's number
            **moved("the same, in the mixer", READY, MIXER + 900 + 0x17C, '0x17C', '000CAAA8', '000CAAE8', '000CABD4', '000CAED0', '000CAF28', '000CAF88', '000CB2BC', '003D3840', '003D3910', '004A67B8'),
            **moved("has a paint of the player's", HAS_PAINT, 0x17B989C, '-26468', '003D35B8', '003DA2D8', '00444580', '0049D1E8', '004A08A4', '004A4338', '004A6AC4', '004BD974'),
            **moved("the same, its first byte", HAS_PAINT, 0x17B989C, '-0x6764', '003DA2E8'),
            **moved("colour of the car", CAR, 0x17B98B8, '-26440', '00085CD8', '0026D120', '003D3614', '00444618', '0046E600', '0046EBBC', '0049D2E8', '004A0928', '004A6138', '004A6DAC', '004A6F20', '004A6F6C', '004A6FDC',
                    '004A7244', '004BD9E0'),
            **moved("colour of the skin", SKIN, 0x17B991C, '-26340', '00085CF8', '0026D13C', '003D3708', '0044462C', '0046E604', '0046EBD8', '0049D2FC', '004A093C', '004A61C4', '004A70C0', '004A710C', '004A717C', '004A7248',
                    '004BDA14'),
            **moved("colour of the wheels", WHEEL, 0x17B9980, '-26240', '003D37B4', '0046E608', '0046EBDC', '0049D2F4', '004A0958', '004BD9E4'),
            **moved("number of the skin", SKIN_INDEX, 0x17B99E4, '-26140', '003D30DC', '003D35F4', '004A76D0'),
            **moved("how a side arm is held", ARM, 0xF52384, '0x2384', '003D98A8', '00453240', '004546BC', '004BF6D8'),
            **moved("match rules: is the car free", FREE, 0x1609110, '0xE90', '00444A04', '0046CFB8', '004BDCEC'),
            **moved("the same", FREE, 0x1609110, '-28400', '00453558', '004BEF40'),
            **moved("match rules: most of a car", LIMIT, 0x1609142, '0xEC2', '00444A8C', '00444BC8', '00444BF4', '00444F88', '0046CDD8', '0046D044', '004BDD74', '004BDE34'),
            **moved("the same, by number", LIMIT, 0x1609142, '0xB3E', '0044F2F0'),
            **moved("match rules: how many have the car", COUNT, 0x160931D, '0x109D', '00444BDC', '004BDE28'),
            **moved("text: name of the special", TEXT_SPECIAL, 9903, '0x26AF', '003FD990', '003FF860', '00453BEC', '0049CD88', '0049FDE8', '004BECA0'),
            **moved("the same, by number", TEXT_SPECIAL, 9903, '0x232B', '004CC740'),
            **moved("text: a tip", TEXT_TIPS, 17000, '0x4268', '00199848', '004D8E10', '004D9204', '004D953C', '004D95AC'),
            '004A2A44': ("the game's own paint page: its end", '0x19', PAINT_ROWS),
            '004A5CA0': ("the same", '0x19', PAINT_ROWS),
            '004A68A8': ("the game's own paint page: the last", '0x18', PAINT_LAST),
        },
        after={
            '00272804': 'tm_newcars_row_said',         # message 04: r3 = what the sender says (0..31) + 900 - the player's number (r4); r29 the player, r23 the message. 0 = the same car
        },
        before_call={
            '00272840': 'tm_newcars_bot_row',          # message 04: a computer driver has another car (the call of 2B8168): r3 the player, r4 = 900 + 0..31
            '001DAFB8': 'tm_newcars_file',             # the name of the car's archive
            '0044F30C': 'tm_newcars_team',             # switch of teams
            '001BCCCC': 'tm_newcars_seconds',          # seconds driven, by car
            '00155278': 'tm_newcars_opponent',         # a computer driver of an offline match gets his car (the call of D91FC in 1550B4; r26 and r7 = its number)
            '00060278': 'tm_newcars_paint',            # paint in a match (the call of CBBF0 in 60064)
            '00149FB4': ('tm_newcars_name_149FB4', 2), # a car's name: a weapon that sticks
            '0014A078': ('tm_newcars_name_14A078', 2), # the same
            '0015323C': 'tm_newcars_name_15323C',      # score board
            '00153BC0': 'tm_newcars_name_153BC0',      # a driver is out, a new leader
            '00172AC4': 'tm_newcars_name_172AC4',      # race
            '00476D18': 'tm_newcars_name_476D18',      # score board in the match
            '001CAC9C': 'tm_newcars_crew',             # people of a lost car (tm_newcars_crew.cpp)
            '003D11E0': 'tm_newcars_menu_row',         # menus: behind the pages' own update (tm_newcars_menu.cpp)
            '00063C88': 'tm_newcars_target',           # tm_newcars_paint.cpp from here: the node of the paint, in a match
            '003D4FD4': 'tm_newcars_menu_target',      # in the menus
            '0046E6A0': 'tm_newcars_look_46E6A0',      # the look of a car chosen in a respawn menu
            '0046EC6C': ('tm_newcars_look_46EC6C', 2), # the same
        }),
    'paint': dict(
        overrides={
            # src/tm_designs_car.cpp
            '00060064': "a car of a match gets its paint: the mark of its design",
            '0011C8BC': "the helicopter: the same",
            '00085A84': "is it the golden skin: not while a design is on",
            '000CBBF0': "factory paint is ordered: skin 12 mixes nothing",
            '000CA6C0': "the menus and the paint page mix a car: the mark of player 16",
            '003D354C': "a menu car's paint is ordered: first the new cars' part, then the wheels of the design (26CF3C, the request to the host: the cars' function calls ours)",
            '002B8214': "the words of a look go into a player's record: the design's own",
            # src/tm_designs_menu.cpp
            '004A2700': "paint page, made: row DESIGN",
            '004A5BD0': "paint page, entered",
            '004A66C0': "paint page, every frame",
            '004A8298': "paint page, square (default)",
            '004A7C4C': "paint page, cross (save)",
            '004A6524': "paint page, closed",
            '0049B628': "vehicle page, made: row PAINT",
            '005F1A0C': "a list is bound to its movie: row PAINT",
            '0049BFC8': "vehicle page, entered",
            '0049C8E4': "vehicle page, every frame",
            '0049CF54': "vehicle page, cross",
            '009B30FC': "a button the pages do not use: L2, R2",
            '009B3100': "the same",
            '009B3104': "the same",
            '0049E818': "another page with a car, made: L2, R2",
            '004BD590': "the same",
            '003FE9F0': "the same",
            '004367B0': "the same",
            # src/tm_designs.cpp
            '005D4A18': "a menu hides a row: not PLAYERS' DESIGNS in LAN",
            '005D4CA0': "a menu switches a row off: the same",
            '004705AC': "the page of the others: who is hidden",
            '004708D8': "the page of the others, cross: hide or show",
        },
        numbers={
        },
        before_call={
        }),
    'mouse': dict(
        overrides={
            '00672AC8': "draws the scene of every view: the turned camera of the mouse lies over the title's here (src/tm_look.cpp)",
            '0010B79C': "this frame's cameras, then the particles that face them (src/tm_look.cpp)",
            '0004A78C': "the cameras of all views (src/tm_look.cpp)",
            '00621EF8': "where the ears are (src/tm_look.cpp)",
            '000B4C98': "names, bars, marks and arrows over a view (src/tm_look.cpp)",
            '001382B8': "a point of the world to the screen or its edge (src/tm_look.cpp)",
            '000D6D60': "the ring on a weapon's target (src/tm_look.cpp)",
            '000ABAA8': "the mark on the target of the car with the gunner (src/tm_look.cpp)",
            '0099BD50': "is a ball in a camera's picture? what only the turned one shows counts too (src/tm_look.cpp)",
            '002D4438': "Reaper's sight: turn, up and down, zoom (src/tm_aim.cpp)",
            '002E5C58': "Talon's gunner: turn, up and down (src/tm_aim.cpp)",
            '001632F0': "Juggernaut's first turret: turn, up and down (src/tm_aim.cpp)",
            '001631C0': "Juggernaut's second turret: the same (src/tm_aim.cpp)",
            '002E3B38': "Shadow's coffin: how high it is thrown (src/tm_aim.cpp)",
            '000E14C8': "the Nuke missile is steered (src/tm_aim.cpp)",
            '002D8AE8': "Vermin's rat rocket is steered (src/tm_aim.cpp)",
            '0034F7A0': "Sweet Tooth's baby head is steered (src/tm_aim.cpp)",
            '002CD840': "the gurney is steered (src/tm_aim.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'hud': dict(                    # the match HUD at the player's size and distances: all of them in src/tm_hud.cpp
        overrides={
            '006C0C98': "the viewport of everything flat (src/tm_hud.cpp)",
            '006C10B4': "the scissor: the radar's map (src/tm_hud.cpp)",
            '000C8520': "a match begins (src/tm_hud.cpp)",
            '00137320': "the loop over the parts of a player's HUD (src/tm_hud.cpp)",
            '000A8EB0': "part: radar (src/tm_hud.cpp)",
            '002915B0': "part: timer (src/tm_hud.cpp)",
            '000B79C0': "part: hint, top right (src/tm_hud.cpp)",
            '000AC770': "part: press FIRE to detonate (src/tm_hud.cpp)",
            '0028E690': "part: the teams' numbers (src/tm_hud.cpp)",
            '0028F508': "part: the leaders (src/tm_hud.cpp)",
            '002902A0': "part: clock of nuke (src/tm_hud.cpp)",
            '000C52E8': "part: experience (src/tm_hud.cpp)",
            '000C0E08': "part: weapons (src/tm_hud.cpp)",
            '000BEB70': "part: gun (src/tm_hud.cpp)",
            '000BF278': "part: marks of the story (src/tm_hud.cpp)",
            '000BF518': "part: numbers on health and turbo (src/tm_hud.cpp)",
            '000C1C30': "respawns and opponents left (src/tm_hud.cpp)",
            '00137B00': "3D parts in front of the camera (src/tm_hud.cpp)",
            '002CC9A8': "nuke: a team's meter and arrow (src/tm_hud.cpp)",
            '000F8918': "nuke: the arrow at the top (src/tm_hud.cpp)",
            '0017F5F8': "cage: the arrow (src/tm_hud.cpp)",
            '00171258': "race: the arrow (src/tm_hud.cpp)",
            '001393E0': "a message of the match (src/tm_hud.cpp)",
            '0013DAB8': "the hint line under the radar (src/tm_hud.cpp)",
            '001538A0': "list: opponents of a challenge (src/tm_hud.cpp)",
            '00153420': "list: kills to win (src/tm_hud.cpp)",
            '00152E18': "list: its second half (src/tm_hud.cpp)",
            '00152828': "list: lives (src/tm_hud.cpp)",
            '00050138': "list: opponents of the story (src/tm_hud.cpp)",
            '0004F6C8': "list: the next opponent (src/tm_hud.cpp)",
            '00051598': "list: killed n of m (src/tm_hud.cpp)",
            '00171530': "list: start of a race (src/tm_hud.cpp)",
            '00171C10': "list: race (src/tm_hud.cpp)",
            '0017F8C0': "list: cage (src/tm_hud.cpp)",
            '0017CBC8': "the small camera pictures: which are open (src/tm_hud.cpp)",
            '00463038': "the pause page gives way to the page HUD (src/tm_hud.cpp)",
            '00467988': "the same online (src/tm_hud.cpp)",
            '0040A050': "is a page open: not for the page HUD (src/tm_hud.cpp)",
            '0015682C': "is the timer drawn: also behind the page HUD (src/tm_hud.cpp)",
            '000C27FC': "next weapon: not behind the page HUD (src/tm_hud.cpp)",
        },
        numbers={
        },
        before_call={
            '000B86EC': 'tm_hud_killstreak',
            '000B86F0': 'tm_hud_killstreak_end',
            '000C2128': 'tm_hud_respawns',
            '000C2278': 'tm_hud_opponents',
            '000502B8': 'tm_hud_round_opponents',       # the round of a player in a list drawn for all of them
            '0004FBF8': 'tm_hud_round_new',
            '0004FF38': 'tm_hud_round_next',
            '00051814': 'tm_hud_round_killed',
            '00171628': 'tm_hud_round_start',
            '0017FAB0': 'tm_hud_round_cage',
            '0017FE70': 'tm_hud_cage_middle',
            '0017FCA4': 'tm_hud_cage_list',
            '00171D78': 'tm_hud_round_race',
            '00171E58': 'tm_hud_race_list',
            '0017322C': 'tm_hud_race_wrong',
            '001731A8': 'tm_hud_race_missed',
            '00172F34': 'tm_hud_race_picture',
            '00172CA0': 'tm_hud_race_rest',
        }),
    'upscale': dict(
        overrides={
            # '003B668C': "the frame's list of what is drawn: numbers for what moves (src/tm_upscale.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'start': dict(
        overrides={
            # '0012ABCD': "what for (src/tm_start.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'floor': dict(
        overrides={
            '000FB370': "a loose piece of an explosion, each frame: one that lies still is left asleep (src/tm_floor.cpp)",
        },
        numbers={
        },
        before_call={
            '00115C54': 'tm_phys_dt',       # the physics' step takes a frame of another length at once (src/tm_floor.cpp)
            '0011837C': 'tm_part_put',      # a part of the level put back in its place loses a speed the console could not leave there
        }),
    'fault': dict(
        overrides={
            # '0012ABCD': "what for (src/hle_extra.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'last_match': dict(             # what the launcher shows as "Your last match" (src/tm_last_match.cpp)
        overrides={
            '00475298': "the results of a challenge or a split screen match (src/tm_last_match.cpp)",
            '004E3E40': "a story event is won (src/tm_last_match.cpp)",
            '004E6F18': "a story event is lost (src/tm_last_match.cpp)",
            '004B6630': "the results of an online match (src/tm_last_match.cpp)",
        },
        numbers={
        },
        before_call={
        }),
    'polish': dict(
        overrides={
            '007A4FF4': "the clock of the films: a late wake-up is made good with the next picture (src/tm_polish.cpp)",
            '001A8560': "a lesson of the training gets its texts: which ones (src/tm_game_pages.cpp)",
            '001ABE18': "the training, once a picture: its texts anew when the words have changed (src/tm_game_pages.cpp)",
        },
        numbers={
        },
        before_call={
        },
        blinks={
        }),
    'rate': dict(               # (the places themselves: rate_places.txt)
        overrides={
            '005C09C0': "one look at a pad: how long its buttons are up and down (src/tm_rate.cpp)",
            '005C0BF0': "a button tapped twice, by time instead of looks (src/tm_rate.cpp)",
            '00BC4400': "a body the game moves by hand gets its speed: that of the last 1/30 s (src/tm_rate.cpp)",
        }),
}

# vsumsws sites this lift emitted as "/* TODO */" no-ops -- the lifter only
# learned the instruction afterwards (ps3recomp 93f1377). 1100 of them sit in
# Havok, mostly "count the lanes that passed": vcmpgefp, vand, vsumsws. With
# the sum missing, Havok reads a lane value as a count. Same lowering as the
# lifter: vr[] is big-endian bytes, saturated sum of vA's four words plus
# vB word 3 lands in word 3, the rest are zero.
VSUMSWS = re.compile(r'/\* TODO: vsumsws v(\d+), v(\d+), v(\d+) \*/;')


def vsumsws(m):
    vd, va, vb = m.groups()
    return ('{ const uint8_t* a=(const uint8_t*)&ctx->vr[%s]; '
            'const uint8_t* b=(const uint8_t*)&ctx->vr[%s]; uint8_t o[16]; '
            'memset(o,0,16); int64_t acc=0; '
            'for(int j=0;j<4;j++){ acc+=(int64_t)(int32_t)(((uint32_t)a[j*4]<<24)|'
            '((uint32_t)a[j*4+1]<<16)|((uint32_t)a[j*4+2]<<8)|a[j*4+3]); } '
            'acc+=(int64_t)(int32_t)(((uint32_t)b[12]<<24)|((uint32_t)b[13]<<16)|'
            '((uint32_t)b[14]<<8)|b[15]); '
            'if(acc>2147483647LL) acc=2147483647LL; '
            'if(acc<-2147483648LL) acc=-2147483648LL; '
            'uint32_t r=(uint32_t)(int32_t)acc; '
            'for(int k=0;k<4;k++) o[12+k]=(uint8_t)(r>>(8*(3-k))); '
            'memcpy(&ctx->vr[%s], o, 16); }' % (va, vb, vd))

# The other vector ops this lift left as "/* TODO */". Halfword lanes are
# big-endian byte pairs; word lanes go through the lifter's ppu_vldu4/vstu4.
VMXOPS = re.compile(r'/\* TODO: (vslh|vsrh|vsubuws|vpkuwum|vrfin|vexptefp) v(\d+), v(\d+), v(\d+) \*/;')
HALF = ('{ const uint8_t* a=(const uint8_t*)&ctx->vr[%(a)s]; const uint8_t* b=(const uint8_t*)&ctx->vr[%(b)s]; '
        'uint8_t o[16]; for(int i=0;i<8;i++){ uint16_t x=(uint16_t)((a[2*i]<<8)|a[2*i+1]); '
        'unsigned n=b[2*i+1]&15u; uint16_t r=(uint16_t)(%(expr)s); o[2*i]=(uint8_t)(r>>8); o[2*i+1]=(uint8_t)r; } '
        'memcpy(&ctx->vr[%(d)s], o, 16); }')


def vmxop(m):
    mn, d, a, b = m.groups()
    if mn == 'vslh':
        return HALF % dict(a=a, b=b, d=d, expr='x<<n')
    if mn == 'vsrh':
        return HALF % dict(a=a, b=b, d=d, expr='x>>n')
    if mn == 'vsubuws':
        return ('{ uint32_t x[4],y[4]; ppu_vldu4(&ctx->vr[%s],x); ppu_vldu4(&ctx->vr[%s],y); '
                'for(int i=0;i<4;i++) x[i]=x[i]>y[i]?x[i]-y[i]:0u; ppu_vstu4(&ctx->vr[%s],x); }' % (a, b, d))
    if mn == 'vpkuwum':
        return ('{ const uint8_t* x=(const uint8_t*)&ctx->vr[%s]; const uint8_t* y=(const uint8_t*)&ctx->vr[%s]; '
                'uint8_t o[16]; for(int i=0;i<4;i++){ o[2*i]=x[4*i+2]; o[2*i+1]=x[4*i+3]; '
                'o[8+2*i]=y[4*i+2]; o[8+2*i+1]=y[4*i+3]; } memcpy(&ctx->vr[%s], o, 16); }' % (a, b, d))
    # vrfin / vexptefp vD,vB: the disassembler prints them as vD, v0, vB.
    fn = 'nearbyintf' if mn == 'vrfin' else 'exp2f'
    return ('{ float x[4]; ppu_vldf4(&ctx->vr[%s],x); for(int i=0;i<4;i++) x[i]=%s(x[i]); '
            'ppu_vstf4(&ctx->vr[%s],x); }' % (b, fn, d))

# Havok's time-of-impact loop at guest 0x00B955D0 runs `while (t + dt < tEnd)`
# via fcmpu + cror(GT|EQ). An unordered compare (any NaN) never sets the exit
# bit, so a NaN that real hardware does not produce spins it forever on the
# match's first physics step. Exit when unordered, and report the operands.
# ponytail: guard, not a fix -- the NaN's producer is the real bug.
TOI_HEAD = ('ctx->fpr[0] = ppu_fp_single(ppu_fadd(ctx->fpr[25], ctx->fpr[18]));')  # the t + dt compare; the guard goes 3 lines on
TOI_GUARD = ('        if (ctx->cr & 1u) { extern void tm_toi_nan(ppu_context*); tm_toi_nan(ctx); goto loc_00B96088; }' + chr(10))

# TEMP diag: the segment-raycast loop in func_00630150 (back-edge to
# loc_00630288) steps t by `step` until t >= tmax; report its operands.
SEG_EDGE = '        goto loc_00630288;'
SEG_PROBE = '        { extern void tm_seg_probe(ppu_context*); tm_seg_probe(ctx); }'
# Frame-clock blinks: the title's on/off blinks (the scoreboard's "Sorry, You Lose" in func_00468340,
# HUD flashers) read the frame clock's game ticks (0x017B0D64), make them an integer and test a
# half-duty square wave, ((int)t & 2m-1) against m-1. Those ticks count at least 2 a frame -- 1/30 s,
# the 30 fps written in -- so above 30 fps every such blink ran that many times too fast (the
# scoreboard's: 0.06-0.10 s against the console's 0.53 s). After each such read a call puts ticks of
# real time (60 a second) in the same fpr instead: tm_ui_blink_clock (f1) / tm_ui_blink_clock_f2
# (hle_extra.cpp). tools/blink_sites.py lists the sites; tools/blink_rust.py hooks generated crates.
# Only in the functions the tables name (`blinks`), today the scoreboard's. The other 29 sites of the same form were hooked
# too on 2026-12-20, and one of them is game logic, not a picture: with them on, map 2's player position turned NaN (car out
# of the world) in 4 of 6 long drives, 0 of 4 without.
BLINK_DISP = '0xD64'          # 1.00: lis r4,0x17B; lfs f1,0xD64(r4). 1.06: blink_clock in TITLES.
BLINK_BASE = '0x17B << 16'
def blink_read_re():
    return re.compile(r'^\s*\{ uint32_t tmp = vm_read32\(ctx->gpr\[(\d+)\] \+ ' + re.escape(BLINK_DISP) +
                      r'\); float ftmp; memcpy\(&ftmp, &tmp, 4\); ctx->fpr\[(\d+)\] = ftmp; \}\s*$')
BLINK_READ = blink_read_re()
BLINK_MASK = re.compile(r'ppc_rlw64\(ctx->gpr\[\d+\], 0, (2[4-9]|30), 31, 0, 0\)')
BLINK_CMPI = re.compile(r'int64_t b = \(int64_t\)(0x[0-9A-F]+|\d+);')


def blink_hook(f):
    name = 'tm_ui_blink_clock' if f == 1 else 'tm_ui_blink_clock_f%d' % f
    return '        { extern void %s(ppu_context*); %s(ctx); }' % (name, name)


def clock_reads(lines):
    """(line index, fpr) of each read of the frame clock into f1 or f2 in a list of lifted C++ lines"""
    out = []
    for i, l in enumerate(lines):
        m = BLINK_READ.match(l)
        if not m:
            continue
        r, f = m.group(1), m.group(2)
        base = False
        for j in range(i - 1, max(0, i - 40), -1):
            if re.search(r'ctx->gpr\[%s\] = ' % r, lines[j]):
                base = BLINK_BASE in lines[j]
                break
        if base and f in ('1', '2'):
            out.append((i, int(f)))
    return out


def blink_sites(lines):
    """(line index, fpr, mask) of each frame-clock blink read in a list of lifted C++ lines"""
    out = []
    for i, f in clock_reads(lines):
        nxt = lines[i + 1:i + 10]
        if not any('ppu_f2i32(ctx->fpr[%s]' % f in x for x in nxt[:2]):
            continue
        for k, x in enumerate(nxt):
            mm = BLINK_MASK.search(x)
            if mm:
                mk = (1 << (32 - int(mm.group(1)))) - 1
                c = BLINK_CMPI.search(' '.join(nxt[k + 1:k + 3]))
                if c and int(c.group(1), 0) == (mk + 1) // 2 - 1:
                    out.append((i, f, mk))
                break
    return out

RECOMP = 'src/recomp'
KINDS = 'overrides', 'trace', 'numbers', 'before_call', 'blinks', 'at', 'after', 'shift'
SHIFT = re.compile(r'(?:vm_(?:read|write)\d+\(\(?|uint64_t (?:_r|result) = )(?:_a|~?ctx->gpr\[\d+\])(?=[ ),])')      # the added part goes right behind this


def eighteen():
    """tools/eighteen.txt: more people in a match than the title's tables have room for. A line, parts with a TAB between: address, kind, the entry, what for"""
    g = collections.defaultdict(dict); twice = []
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'eighteen.txt'), encoding='utf-8') as f:
        for n, line in enumerate(f, 1):
            if not line.strip() or line.startswith('#'):
                continue
            a, kind, *e, what = line.rstrip('\r\n').split('\t')
            if a in g[kind]:
                twice.append(f'eighteen.txt, line {n}: {a} {kind} is there twice')
            g[kind][a] = (what, int(e[0], 16)) if kind == 'shift' else (what, *e) if kind == 'at' else e[0] if kind == 'after' else what
    if twice:
        raise Stop(twice)
    return dict(g)
HEAD = re.compile(r'void func_([0-9A-F]{8})(_lifted)?\(ppu_context\* ctx\) \{')
CALL = '        ctx->lr = 0x%s; func_'
HOOK = '        { extern void %s(ppu_context*); %s(ctx); }'
RATE_H = '#include "../tm_rate.h"'
HOOKED = re.compile(r'        \{ extern void (tm_(?!ui_blink_clock)\w+)\(ppu_context\*\); \1\(ctx\); \}\r?\n(?=' + CALL % '([0-9A-F]{8})' + ')')


class Stop(Exception):
    """The tables or the lifted code are not as they should be; args[0], a list of lines, says what. Nothing was written."""


def named_twice():
    """The same key twice within one table: Python takes the last and says nothing, so this looks at the text of this file."""
    out = []
    with open(__file__, encoding='utf-8') as f:
        tree = ast.parse(f.read())
    for d in ast.walk(tree):
        seen = {}
        for k in d.keys if isinstance(d, ast.Dict) else ():
            if isinstance(k, ast.Constant):
                if k.value in seen:
                    out.append(f'{k.value} is named twice in one table, in lines {seen[k.value]} and {k.lineno}')
                seen[k.value] = k.lineno
    return out


def number_in_full(e):
    """(what for, line, was, now, how often, which), the last two filled in, `which` a set counted from 0"""
    what, line, was, now, n, which = e + (1, 'all')[len(e) - 4:]
    which = set({'all': range(n), 'first': [0]}[which] if isinstance(which, str) else [k - 1 for k in which])
    if not all(isinstance(x, str) for x in (what, line, was, now)) or line.count('%s') != 1 or was == now or not which or not which <= set(range(n)):
        raise ValueError
    return what, line, was, now, n, which


def call_in_full(v):
    """(the hook's name, in how many bodies the call stands)"""
    name, n = v if isinstance(v, tuple) else (v, 1)
    if not re.fullmatch(r'tm_\w+', name) or n < 1:
        raise ValueError
    return name, n


def tables(title):
    """TITLES[title] and the tables of the groups in one, every entry in its full form, and which group wrote it
    ('' for TITLES): (table, {kind: {address: group}}). Raises Stop."""
    t = dict(TITLES[title]); owner = {k: {} for k in KINDS}; bad = named_twice(); hooks = {}
    parts = [('', {k: TITLES[title].get(k, {}) for k in KINDS})] + ([*GROUPS.items(), ('eighteen.txt', eighteen())] if title == GROUPS_TITLE else [])
    t.update({k: {} for k in KINDS})
    for g, part in parts:
        for k, entries in part.items():
            if k not in KINDS:
                bad.append(f'{g}: no table is called {k}, only {", ".join(KINDS)}'); continue
            for a, v in entries.items():
                here = f'{k} of {g}' if g else k
                try:
                    if not re.fullmatch('[0-9A-F]{8}', a):
                        raise ValueError
                    if k == 'numbers':
                        v = [number_in_full(e) for e in (v if isinstance(v, list) else [v])]
                        lines = [line % x for _, line, was, now, _, _ in v for x in (was, now)]
                        if len(set(lines)) < len(lines):
                            bad.append(f'{here}, {a}: two of the numbers are about the same line')
                    elif k == 'before_call':
                        v = call_in_full(v)
                        if v[0] in hooks:
                            bad.append(f'{v[0]} is named twice, at {hooks[v[0]]} and at {a} ({here}): every place gets a hook of its own')
                        hooks[v[0]] = a
                    elif k == 'at':
                        what, was, now = v
                        if not all(isinstance(x, str) for x in v) or was == now or int(a, 16) & 3:
                            raise ValueError
                    elif k == 'shift':
                        what, d = v
                        if not isinstance(what, str) or not 0 < abs(d) < 0x80000000 or int(a, 16) & 3:
                            raise ValueError
                    elif k == 'after':
                        if call_in_full(v)[1] != 1 or int(a, 16) & 3:
                            raise ValueError
                        if v in hooks:
                            bad.append(f'{v} is named twice, at {hooks[v]} and at {a} ({here}): every place gets a hook of its own')
                        hooks[v] = a
                except (TypeError, ValueError, KeyError, AttributeError):
                    bad.append(f'{here}: not written as described above GROUPS: {a!r}: {v!r}'); continue
                for x in ('overrides', 'trace') if k in ('overrides', 'trace') else (k,):       # (both of these rename the function)
                    if a in owner[x]:
                        bad.append(f'{a} is named twice: {x}{" of " + owner[x][a] if owner[x][a] else ""} and {here}')
                t[k][a] = v; owner[k][a] = g
    if bad:
        raise Stop(bad)
    return t, owner


# A number an earlier version of these tables put there: a tree that was made with it is taken on without a fresh lift.
EARLIER = {'0044F338': '0x31', '0043B078': '0x31'}


def places(e, body):
    """Where the line of a number stands in a body: [(position of the number, is it the new one)]"""
    _, line, was, now, _, _ = e; a, b = line.split('%s')
    find = ('' if a else r'(?<![\w.-])') + re.escape(a) + f'({re.escape(was)}|{re.escape(now)})' + re.escape(b) + ('' if b else r'(?![\w.])')
    return [(m.start(1), m.group(1) == now) for m in re.finditer(find, body)]


class Patch:
    """What the tables change in the lifted files. Everything is looked up and counted first: `edits` collects what there is to
    write, `did` the same in words, `bad` what is not as the tables say. write() comes last."""

    def __init__(self, files, t, owner):
        self.t, self.owner = t, owner
        self.did, self.bad = [], []
        self.left = []                                      # what an earlier run put in and no table names any more
        self.edits = collections.defaultdict(list)          # file -> [(position, length, new text)]
        self.last = None, ''                                # the file read last, and its text
        self.eol = {}
        self.at = {}                                        # address -> (file, position, is it called func_X_lifted already)
        self.functions, self.pieces = [], []
        self.label = {}                                     # address -> the last label in that body
        self.rated = set()                                  # the bodies that have lines of an earlier rate_places.txt in them
        self.calls = {ra: [] for ra in t['before_call']}    # return address -> [(file, position, is the hook there)]
        self.clocks = []                                    # the blinks' hooks that are there: [(file, position)]
        for path in files:
            self.scan(path)

    def read(self, path):
        if self.last[0] != path:
            self.last = None, ''        # (first let go of the other one: 45 MB each)
            with open(path, encoding='latin-1', newline='') as f:       # every byte stays as it is, CRLF too
                self.last = path, f.read()
        return self.last[1]

    def edit(self, path, position, length, new, what=''):
        self.edits[path].append((position, length, new))
        if what:
            self.did.append(f'{path}: {what}')

    def wrong(self, kind, a, what):
        g = self.owner[kind].get(a)
        self.bad.append(f'{kind}{" of " + g if g else ""}, {a}: {what}')

    def scan(self, path):
        """One pass over a file: where the bodies and the wanted calls are, and what does not need a table."""
        text = self.read(path); eol = self.eol[path] = '\r\n' if '\r\n' in text else '\n'
        i = text.find('\nvoid func_'); rate = text.find('_rate_')
        while i >= 0:
            m = HEAD.match(text, i + 1); behind = text.find('\nvoid func_', i + 1); end = behind if behind >= 0 else len(text)
            if m:
                a = m.group(1)
                if a in self.at:
                    self.bad.append(f'func_{a} has two bodies')
                self.at[a] = path, i + 1, bool(m.group(2))
                # the lifter writes the functions in the order of their addresses, and the pieces of them after the last one
                (self.pieces if self.functions and a < self.functions[-1] else self.functions).append(a)
                k = text.rfind('\nloc_', i, end); self.label[a] = text[k + 5:k + 13] if k >= 0 else a
                if 0 <= rate < end:
                    self.rated.add(a); rate = text.find('_rate_', end)
            i = behind

        hooked = {}
        for m in HOOKED.finditer(text):
            hooked[m.end()] = m.group(1)
            if self.t['before_call'].get(m.group(2), ('',))[0] != m.group(1):
                self.left.append(f'{m.group(1)} at {m.group(2)}')
        for m in re.finditer(CALL % f'({"|".join(self.calls)})', text) if self.calls else ():
            self.calls[m.group(1)].append((path, m.start(), m.start() in hooked))
        self.clocks += [(path, m.start()) for m in re.finditer(r'\{ extern void tm_ui_blink_clock', text)]

        for pattern, lowered, what in (VSUMSWS, vsumsws, 'vsumsws'), (VMXOPS, vmxop, 'vector ops'):
            n = 0
            for m in pattern.finditer(text):
                self.edit(path, m.start(), len(m.group()), lowered(m)); n += 1
            if n:
                self.did.append(f'{path}: lowered {n} {what}')
        if ADDRESS_PATCHES and 'void func_00630150(' in text and 'tm_seg_probe' not in text:
            for m in re.finditer(re.escape(SEG_EDGE), text):
                self.edit(path, m.start(), 0, SEG_PROBE + eol, 'probed segment raycast loop')
        if ADDRESS_PATCHES and TOI_HEAD in text and 'tm_toi_nan' not in text:
            exit_br = '        if (((ctx->cr >> 0) & 2)) goto loc_00B96088;'
            # TOI_HEAD, the fcmpu, the cror, then the exit branch: guard only there.
            for m in re.finditer(re.escape(TOI_HEAD) + r'(?:[^\n]*\n){3}(?=' + re.escape(exit_br) + ')', text):
                self.edit(path, m.end(), 0, TOI_GUARD.replace('\n', eol), 'guarded a TOI loop head')

    def bodies(self, addresses):
        out = {}
        for a in sorted({a for a in addresses if a in self.at}, key=self.at.get):       # (file after file)
            path, i, _ = self.at[a]; text = self.read(path); out[a] = text[i:text.find('\n}', i)]
        return out

    def family(self, a):
        """The function an address lies in, and its pieces."""
        i = bisect.bisect_right(self.functions, a); f = self.functions[i - 1:i]; end = self.functions[i:i + 1] or ['G']
        return f + [p for p in self.pieces if f and f[0] < p < end[0]]

    def inside(self, path, position):
        """The body a place in a file lies in."""
        return max((i, a) for a, (f, i, _) in self.at.items() if f == path and i < position)[1]

    def missing(self, a):
        """What is at an address no body begins at."""
        inside = [f'func_{b}' for b, text in self.bodies(self.family(a)).items() if f'\nloc_{a}:' in text]
        return f'no function begins there, it is a label in {" and ".join(inside)}' if inside else \
            f'there is no func_{a} in the lifted code' + ''.join(f', the function before it is func_{f}' for f in self.family(a)[:1])

    def replaced(self):
        """overrides, trace: the body gets another name. fallthrough: and an end that leads on."""
        for k in 'overrides', 'trace':
            for a in self.t[k]:
                if a not in self.at:
                    self.wrong(k, a, self.missing(a))
                elif not self.at[a][2]:
                    path, i, _ = self.at[a]
                    self.edit(path, i + len('void func_') + 8, 0, '_lifted', f'renamed func_{a} definition')
        self.left += [f'func_{a}_lifted' for a, (_, _, renamed) in self.at.items() if renamed and a not in self.t['overrides'] and a not in self.t['trace']]
        for a, body in self.bodies(self.t['fallthrough']).items():
            path, i, _ = self.at[a]; edge = f'        {{ g_trampoline_fn = (void(*)(void*))func_{self.t["fallthrough"][a]}; return; }}'
            if edge not in body:
                self.edit(path, i + len(body.rstrip('\r')), 0, self.eol[path] + edge, f'func_{a} falls through to func_{self.t["fallthrough"][a]}')

    def numbers(self):
        t = self.t['numbers']; body = self.bodies(b for a in t for b in self.family(a)); done = set()
        for a in t:
            if a not in self.at:
                self.wrong('numbers', a, self.missing(a)); continue
            path, start, _ = self.at[a]
            for e in t[a]:
                what, line, was, now, n, which = e; p = places(e, body[a])
                if not p and a in EARLIER:
                    was = EARLIER[a]; p = places((what, line, was, now, n, which), body[a])
                new = [x for _, x in p]; here = {(a, p[k][0]) for k in which if k < len(p)}
                if here & done:
                    self.wrong('numbers', a, f'"{what}": an entry before it changes the same number: {line % was}')
                done |= here
                if new == [False] * n:
                    for k in which:
                        self.edit(path, start + p[k][0], len(was), now)
                    self.did.append(f'{path}: func_{a} {was} -> {now}{f", {len(which)} times" if len(which) > 1 else ""}, {what}')
                elif new != [k in which for k in range(n)]:
                    there = [now if x else was for x in new] or re.findall(re.escape(line).replace('%s', r'(-?\w+)'), body[a])
                    self.wrong('numbers', a, f'"{what}": the line ' + (
                        'is not there' if not there else
                        f'has other numbers there ({", ".join(there)}), {was} and {now} are not among them' if not p else
                        f'stands there {len(p)} times ({", ".join(there)}), the entry says {n}' if len(p) != n else
                        f'was changed in another way by an earlier run ({", ".join(there)}), that takes a fresh lift') + f': {line % was}')
        # The same place in the other bodies made from the same function. All of them reach to its end, so it is counted from there.
        for a in t:
            for e in t[a] if a in self.at else ():
                what, line, was, _, n, which = e; more = []
                for b in self.family(a):
                    p = places(e, body[b]); here = {(b, p[k - n][0]) for k in which if n - k <= len(p) and not p[k - n][1]} - done
                    if here and b != a:
                        more.append(b + (f' ({len(p)} times)' if len(p) != n else '')); done |= here
                if more:
                    self.wrong('numbers', a, f'"{what}": the same line also stands in {", ".join(more)}, made from the same function, and keeps {was} there: '
                                             f'{"each of them" if len(more) > 1 else "it"} needs the entry too: {line % was}')

    def blinks(self):
        body = self.bodies(b for a in self.t['blinks'] for b in self.family(a))
        for a in self.t['blinks']:
            if a not in body:
                self.wrong('blinks', a, self.missing(a))
            elif not clock_reads(body[a].splitlines()):
                self.wrong('blinks', a, 'it does not read the frame clock (into f1 or f2)')
        for a, text in body.items():
            path, start, _ = self.at[a]; lines = text.splitlines(True)
            for i, f in clock_reads(lines):
                if 'tm_ui_blink_clock' not in lines[i + 1]:
                    self.edit(path, start + sum(map(len, lines[:i + 1])), 0, blink_hook(f) + self.eol[path], f'func_{a}: a frame-clock blink on real time')
        self.left += [f'the blinks of func_{a}' for a in dict.fromkeys(self.inside(*x) for x in self.clocks) if a not in body]

    def before_calls(self):
        for ra, (hook, n) in self.t['before_call'].items():
            p = self.calls[ra]
            for path, i, there in p if len(p) == n else ():
                if not there:
                    self.edit(path, i, 0, HOOK % (hook, hook) + self.eol[path], f'{hook} before the call that returns to {ra}')
            if not p:
                near = ''.join(self.bodies(self.family(ra)).values()); behind = f'{int(ra, 16) + 4:08X}'
                self.wrong('before_call', ra, 'no call returns there' + (
                    f', it is the call itself: write {behind}, the address behind it' if CALL % behind in near else
                    ' but one through a pointer, and those cannot have a hook' if f' ctx->lr = 0x{ra}; ' in near else ''))
            elif len(p) != n:
                self.wrong('before_call', ra, f'the call stands in {", ".join("func_" + self.inside(path, i) for path, i, _ in p)}: {len(p)} times, the entry says {n}')

    def reach(self, addresses):
        """The bodies an instruction at one of these addresses can stand in."""
        # a function whose table of jumps has cases behind other functions was lifted up to the last of them, over those functions
        behind = self.functions + ['G']; out = set()
        far = [(int(b, 16), int(x, 16) + 0x4000) for b, x in self.label.items() if x >= behind[bisect.bisect_right(self.functions, b)]]
        for a in addresses:
            out.update(b for b in self.family(f'{a:08X}') if int(b, 16) <= a)
            out.update(f'{b:08X}' for b, end in far if b <= a < end)
        return out

    def by_address(self, places):
        """at, after: the instruction's line is found beside the program itself, as those of rate_places.txt are."""
        at, after, shift = ({int(a, 16): v for a, v in self.t[k].items()} for k in ('at', 'after', 'shift')); found = collections.Counter(); moved = 0
        last, places.last = places.last, max([places.last, *at, *after, *shift]); places.put = at      # what an earlier run may have put there
        for b, text in self.bodies(self.reach([*at, *after, *shift])).items():
            path, start, _ = self.at[b]; eol = self.eol[path]; lines = text.rstrip('\r').split(eol); offset = [0]
            for s in lines:
                offset.append(offset[-1] + len(s) + len(eol))
            try:
                where, _ = places.walk(int(b, 16), lines)
            except rate_places.Odd as e:
                self.bad.append(f'at, after, func_{b}: {e}'); continue
            for a in sorted({*at, *after, *shift} & {a for a, k in where.items() if k}):
                k = where[a]; s = lines[k]; found[a] += 1
                if a in shift:
                    what, d = shift[a]; more = rate_places.added(d); there = [m.end() for m in SHIFT.finditer(s)]
                    if len(there) != 1:
                        self.wrong('shift', f'{a:08X}', f'"{what}": {len(there)} addresses in its line in func_{b}: {s.strip()[:160]}')
                    elif not s.startswith(more, there[0]):
                        if rate_places.ADDED.match(s, there[0]):
                            self.wrong('shift', f'{a:08X}', f'"{what}": moved by another amount by an earlier run, that takes a fresh lift')
                        self.edit(path, start + offset[k] + there[0], 0, more); moved += 1
                if a in at:
                    what, was, now = at[a]; there = [m.start() for m in re.finditer(r'(?<![\w.-])' + re.escape(was) + r'(?![\w.])', s)]
                    if s.count(now) == 1 and not there:
                        pass
                    elif len(there) != 1 or now in s:
                        self.wrong('at', f'{a:08X}', f'"{what}": {was} stands {len(there)} times in its line in func_{b}: {s.strip()[:160]}')
                    else:
                        self.edit(path, start + offset[k] + there[0], len(was), now, f'func_{b} at {a:X}: {was} -> {now}, {what}')
                if a in after:
                    hook = HOOK % (after[a], after[a]); behind = lines[k + 1] if k + 1 < len(lines) else ''
                    if behind != hook and (' ctx->lr = 0x' in behind or re.search(r'\bgoto\b|\breturn\b|g_trampoline_fn|DRAIN_TRAMPOLINE', s)):
                        self.wrong('after', f'{a:08X}', f'no place for a hook in func_{b}: {s.strip()[:100]}')
                    elif behind != hook:
                        self.edit(path, start + offset[k + 1], 0, hook + eol, f'{after[a]} behind {a:X} in func_{b}')
        places.last = last
        if moved:
            self.did.append(f'shift: {len(shift)} addresses moved, {moved} lines')
        for kind, t in ('at', at), ('after', after), ('shift', shift):
            for a in t:
                if not found[a]:
                    self.wrong(kind, f'{a:08X}', 'none of the lifted functions has a line for it')

    def rate(self, places):
        """What the game counts in pictures (rate_places.txt), in every body its instruction was lifted into."""
        self.bad += places.bad; found = set(); n = changed = 0; want = self.rated | self.reach(places.at)
        for b, text in self.bodies(want).items():
            path, start, _ = self.at[b]
            try:
                edits, here, lines = places.body(int(b, 16), text.rstrip('\r'), self.eol[path])
            except rate_places.Odd as e:
                self.bad.append(f'{places.name}, func_{b}: {e}'); continue
            for i, length, new in edits:
                self.edit(path, start + i, length, new)
            found.update(p.address for p in here); n += lines; changed += bool(edits)
        self.bad += [f'{places.name}, line {p.line}: {a:X} is in none of the lifted functions' for a, p in places.at.items() if a not in found and not self.bad]
        if changed:
            self.did.append(f'{places.name}: {len(found)} places, {n} lines, {changed} bodies changed')

    def header(self, path):
        """ppu_recomp.h declares the original name, which is the one of our replacement; the renamed body needs a declaration too."""
        with open(path, encoding='latin-1') as f:
            h = f.read()
        if 'rate' in self.t and RATE_H not in h:
            h = h.rstrip('\n') + f'\n{RATE_H}\n'; self.did.append(f'{path}: {RATE_H}')
        for a in list(self.t['overrides']) + list(self.t['trace']):
            decl = f'void func_{a}_lifted(ppu_context* ctx);'
            if decl not in h and a in self.at:
                h = h.replace(f'void func_{a}(ppu_context* ctx);', f'void func_{a}(ppu_context* ctx);\n{decl}')
                self.did.append(f'{path}: declared func_{a}_lifted')
        with open(path, encoding='latin-1', newline='') as f:
            old = f.read()
        if old != h:                    # (only then: the whole C side is compiled again for a new header)
            self.edit(path, 0, len(old), h)

    def write(self):
        """All new files beside the old ones first, then one after the other in their place. (Should that end halfway, because another
        program holds a file: every file is whole, and the next run does the rest.)"""
        try:
            for path, edits in self.edits.items():
                text = self.read(path); out = []; end = 0
                for i, n, new in sorted(edits, key=lambda e: e[0]):
                    out += text[end:i], new; end = i + n
                with open(path + '.new', 'w', encoding='latin-1', newline='') as f:
                    f.write(''.join(out) + text[end:])
            for path in self.edits:
                for t in range(60):                 # somebody reads the old file just now (a search, the virus scanner): wait for him
                    try:
                        os.replace(path + '.new', path)
                        break
                    except PermissionError:
                        if t == 59:
                            raise
                        time.sleep(.5)
        finally:
            for path in self.edits:
                if os.path.exists(path + '.new'):
                    os.remove(path + '.new')


def main():
    global ADDRESS_PATCHES, BLINK_DISP, BLINK_BASE, BLINK_READ
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--title', default='BCUS98106_0106', choices=sorted(TITLES),
                    help='title of the lifted EBOOT (default: BCUS98106_0106, the game updated to 1.06; BCUS98106 = the archived 1.00)')
    ap.add_argument('--recomp', default=RECOMP, help='folder of the lifted sources (default: src/recomp)')
    ap.add_argument('--check', action='store_true', help='only look everything up and count it, write nothing')
    args = ap.parse_args()
    files = sorted(glob.glob(f'{glob.escape(args.recomp)}/*.cpp'))
    if not files:
        print(f'no lifted sources under {args.recomp}/ -- run ppu_lifter first', file=sys.stderr)
        return 1
    try:
        t, owner = tables(args.title)
        ADDRESS_PATCHES = t['address_patches']
        if 'blink_clock' in t:
            BLINK_DISP, BLINK_BASE = t['blink_clock']
            BLINK_READ = blink_read_re()
        p = Patch(files, t, owner)
        p.replaced(); p.numbers(); p.blinks()               # (what goes to one and the same place stands there in this order)
        if 'rate' in t:
            places = rate_places.Places(**t['rate'], lowered=lambda line: VMXOPS.sub(vmxop, VSUMSWS.sub(vsumsws, line)))
            p.by_address(places); p.rate(places)
        p.before_calls(); p.header(f'{args.recomp}/ppu_recomp.h')
        if p.left:
            p.bad.append(f'put in by an earlier run, and no table names it any more, which takes a fresh lift: {", ".join(dict.fromkeys(p.left))}')
        # A pattern that matched nothing used to print nothing: the 1.00 TOI guard was dead for weeks that way. So everything
        # has to be there, as often as the tables say, for the titles with their own tables.
        if p.bad and args.title != 'BCUS98106':
            raise Stop(p.bad)
        if not args.check:
            p.write()
    except Stop as e:
        print('\n'.join(f'post_lift: {x}' for x in e.args[0]) + f'\npost_lift: STOP, {len(e.args[0])} thing(s) to put right; no file was changed', file=sys.stderr)
        return 2
    print('\n'.join(p.did + [('post_lift: %d change(s)' % len(p.did) if p.did else 'post_lift: already applied') + (', nothing written (--check)' if args.check else '')]))
    return 0


if __name__ == '__main__':
    sys.exit(main())
