// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* BCUS98106 EBOOT 1.06 (the last official update; input/v0106/EBOOT.ELF, md5 09fd1982305e8c6e45355b7486969f6c).
 * Values from docs/migration106/MIGRATION_PLAN_106.md section 3 (V = verified in the plan). */
#pragma once
#define TM_EBOOT_NAME   "1.06"
#define TM_ENTRY_OPD    0x00F13170u   /* V */
#define TM_ENTRY_FN     0x00354C80u   /* V */
#define TM_TOC          0x00F31AC0u   /* V */

/* Havok hkSpuJobThreadPool::processAllJobs override (TM_HAVOK_PPU; docs/migration106 A11) */
#define TM_FN_HK_PROCESSALLJOBS        func_00A358D8
#define TM_FN_HK_PROCESSALLJOBS_LIFTED func_00A358D8_lifted

/* per-frame hooks (docs/migration106 A19) */
#define TM_FN_PLAYERS_UPD        func_000D9AD0
#define TM_FN_PLAYERS_UPD_LIFTED func_000D9AD0_lifted
#define TM_FN_FRAME_UPD          func_0010B2D4
#define TM_FN_FRAME_UPD_LIFTED   func_0010B2D4_lifted

/* Havok job-queue reset (freeze A; docs/migration106 A13): the override, its helper and the four lock calls
 * it makes the way the guest does, each with the guest return address of that call. */
#define TM_FN_HK_JQ_RESET          func_00A368B0
#define TM_FN_HK_JQ_RESET_LIFTED   func_00A368B0_lifted
#define TM_FN_HK_JQ_HELPER         func_00A41624
#define TM_LR_HK_JQ_HELPER         0x00A3695Cull
#define TM_FN_LWMUTEX_LOCK         func_00C8CCDC   /* sys_lwmutex_lock stub */
#define TM_LR_HK_LWMUTEX_LOCK      0x00A36984ull
#define TM_FN_SYNCMUTEX_TRYLOCK    func_00C8C8EC   /* cellSyncMutexTryLock stub */
#define TM_LR_HK_SYNC_TRYLOCK      0x00A36998ull
#define TM_FN_SYNCMUTEX_UNLOCK     func_00C8C87C   /* cellSyncMutexUnlock stub */
#define TM_LR_HK_SYNC_UNLOCK       0x00A36A8Cull
#define TM_FN_LWMUTEX_UNLOCK       func_00C8CD14   /* sys_lwmutex_unlock stub */
#define TM_LR_HK_LWMUTEX_UNLOCK    0x00A36A9Cull
/* Havok's SPU launcher image (learns the taskset; docs/migration106 A14) */
#define TM_SPU_HAVOK_LAUNCHER      0x00DD2580u

/* Job queue emulation (docs/migration106 A6-A9, A24): SPU job binaries (+0x17D00) and heap queue EAs
 * (0 = not measured yet: classified by binary only; TM_JQ_ARGLOG=1 shows them). */
#define TM_SPU_BIN_EDGE          0x00D6AD00u   /* X */
#define TM_SPU_BIN_PAINT         0x00E1A780u   /* X */
#define TM_SPU_BIN_CULL          0x00E53A80u   /* +0x17D00 */
#define TM_SPU_BIN_POSTFX_FINAL  0x00E6A680u   /* X */
#define TM_JQ_EDGE               0x4001B280u   /* M: TM_JQ_BINLOG, same queue as 1.00 */
#define TM_JQ_POSTFX             0x40022380u   /* M: TM_JQ_BINLOG, same queue as 1.00 (all 14 post-FX binaries) */
#define TM_ADDR_POSTFX_IMAGE     0x40472A80u   /* M: queues identical to 1.00, so the heap is: verified by the vignette */
#define TM_ADDR_POSTFX_IO        0x40026A80u   /* M: as POSTFX_IMAGE (TM_JQ_TRACE dumps only) */
#define TM_LR_JQ_SYNC_DEFLIGHT   0x0065AB9Cu   /* V */
#define TM_ADDR_LUMA_SUMS        0x00F5A640u   /* X */
#define TM_ADDR_EXPOSURE         0x0195BF80u   /* X */
#define TM_ADDR_TRACE_LO         0u
/* diagnostics */
#define TM_ADDR_LOADDONE_BYTE    0x0194B529u   /* X */
#define TM_ADDR_QUERY_COUNT      0x0194A078u   /* X */
#define TM_ADDR_POOL             0u            /* B5: not ported */
#define TM_ADDR_POOL_COUNTER     0u
#define TM_ADDR_BRBDRV           0u            /* unresolved */
#define TM_ADDR_EF_KICK          0u            /* M */

/* The SPU program section (11 images, 29 job binaries) is byte-identical in 1.06, moved by this much (V). */
#define TM_SPU_SHIFT 0x17D00u

/* Scaleform GFxMovieView::Advance on real time (docs/migration106 A17) and the gfxlog code bound */
#define TM_FN_GFX_ADVANCE          func_007EB5CC
#define TM_ADDR_GFX_ADVANCE        0x007EB5CCu
#define TM_CODE_END_BOUND          0x00C90D00u
/* the frame clock's inner call and its return address (TM_BLINKSCAN/TM_WTRACE/TM_FPE_TRAP tick; 3.D) */
#define TM_ADDR_FRAME_CLOCK_INNER  0x004EEE80u
#define TM_ADDR_SOUND_BLOCK        0x009E2E04u  /* the audio driver's thread (0x009EB224) prepares one block: port address, -, 256, time, object, 1 first / 2 last of this round */
#define TM_ADDR_SOUND_TICK         0x009DD414u  /* "brbClient", once for each block: moves the sounds on, turns voices on and off */
#define TM_ADDR_FILE_STATE         0x0062ACBCu  /* a file of the sound (r3: +0 its handle, +4 its path): what it was asked for last, 0 on its way, 1 done, -2 it failed */
#define TM_ADDR_STREAM_STEP        0x009F2D9Cu  /* a thread that cuts the streams into blocks: a stream's next step (r3: the stream; +0x584 what it is at, +0x57C its parts, +0x1E79 there how many) */
#define TM_ADDR_FRAME_BEGIN        0x0010D928u  /* the title's frame method (vtable): reads the controllers, then runs the frame */
#define TM_LR_FRAME_CLOCK          0x004EF0C4u
#define TM_STR_HEALTH_WARNING      0x00CD14DCu  /* "... UiLegal_HealthWarning::onEnter() ...": the title's first screen to read */
/* the title's lines "%10d ms WorldLoader::loadGame", loadUi, loadCinema, written as it begins to load (their format strings) */
#define TM_LINE_LOAD_GAME          0x00C9E9E4u
#define TM_LINE_LOAD_UI            0x00C9EA1Cu
#define TM_LINE_LOAD_CINEMA        0x00C9EA78u
#define TM_LINE_NO_SOUND_PLACE     0x00CE9B0Cu  /* "CommonSound::Play(...) : WARNING! Out of available sound instances. ..." */
#define TM_ADDR_SOUND_PLACES       0x01932C60u  /* those 128 places, 0x110 bytes each: +4 -> the effect, its +4 -> its sound, its +4 -> the name */
/* main's endless wait after a start that failed: the return addresses of its two cellSysutilCheckCallback calls */
#define TM_LR_GAVE_UP_1            0x0014BF54u
#define TM_LR_GAVE_UP_2            0x0014BF74u
/* TM_NO_MLAA (docs/migration106 A15): the build path string checked first, then the flag byte */
#define TM_MLAA_PATH               "c:/TMX/Build/packages/RT_BCUS98106_P0106/RTApp/MLAA.cpp"
#define TM_ADDR_MLAA_FLAG          0x00F6B3A8u
#define TM_ADDR_MLAA_PATH          0x00CEEEC8u

/* loose pieces of wreckage alive (Game/DynODebris.cpp, a pool of 512; our notes 4.2) */
#define TM_ADDR_DEBRIS_ALIVE      0x01142D98u

/* boot_main.cpp: the main loop's usleep(1000) call site skipped (LR, hex text; A16) and the blink scanner's ticks (3.D) */
#define TM_USLEEP_SKIP_LR_HEX     "65F168"
#define TM_ADDR_BLINKSCAN_TICKS   0x017DFE88u

/* GPU post-FX pass (A23): the plan's candidates, checked on the first runs by the [tm-gpufx] parameter line
 * (the same values as 1.00) and screenshots. blk2 was S (+0x3B880 by neighbours), the rest X. */
#define TM_TMPOST_BLK       0x0195BDF0u
#define TM_TMPOST_BLK2      0x01964388u
#define TM_TMPOST_FLARE     0x0194B410u
#define TM_TMPOST_AO_TABLE  0x00F5A770u
#define TM_TMPOST_LUM_OUT   0x00F5A640u
#define TM_TMPOST_SECONDS   0x017DFE70u   /* a double: the seconds since the last picture (read at 0x4EF0F4) */

/* the scene-draw interpreter: native Rust (tm_native) under TM_NATIVE_SCENE, the lifted body as _lifted (3.G) */
#define TM_FN_SCENE_INTERP        func_003BC248
#define TM_FN_SCENE_INTERP_LIFTED func_003BC248_lifted
