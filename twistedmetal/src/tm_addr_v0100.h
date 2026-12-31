// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* BCUS98106 EBOOT 1.00 (the disc program; input/EBOOT.ELF, md5 40428511fb99d1ac27ba02aa50a423bb). */
#pragma once
#define TM_EBOOT_NAME   "1.00"
#define TM_ENTRY_OPD    0x00F030D0u   /* entry function descriptor */
#define TM_ENTRY_FN     0x00348DE0u   /* its code address */
#define TM_TOC          0x00F21930u   /* its TOC (r2) */

/* Havok hkSpuJobThreadPool::processAllJobs override (TM_HAVOK_PPU; docs/migration106 A11) */
#define TM_FN_HK_PROCESSALLJOBS        func_00A22168
#define TM_FN_HK_PROCESSALLJOBS_LIFTED func_00A22168_lifted

/* per-frame hooks (docs/migration106 A19) */
#define TM_FN_PLAYERS_UPD        func_000DB394
#define TM_FN_PLAYERS_UPD_LIFTED func_000DB394_lifted
#define TM_FN_FRAME_UPD          func_0010C898
#define TM_FN_FRAME_UPD_LIFTED   func_0010C898_lifted

/* Havok job-queue reset (freeze A; docs/migration106 A13): the override, its helper and the four lock calls
 * it makes the way the guest does, each with the guest return address of that call. */
#define TM_FN_HK_JQ_RESET          func_00A23140
#define TM_FN_HK_JQ_RESET_LIFTED   func_00A23140_lifted
#define TM_FN_HK_JQ_HELPER         func_00A2DEB4
#define TM_LR_HK_JQ_HELPER         0x00A231ECull
#define TM_FN_LWMUTEX_LOCK         func_00C79304   /* sys_lwmutex_lock stub */
#define TM_LR_HK_LWMUTEX_LOCK      0x00A23214ull
#define TM_FN_SYNCMUTEX_TRYLOCK    func_00C78EDC   /* cellSyncMutexTryLock stub */
#define TM_LR_HK_SYNC_TRYLOCK      0x00A23228ull
#define TM_FN_SYNCMUTEX_UNLOCK     func_00C78E6C   /* cellSyncMutexUnlock stub */
#define TM_LR_HK_SYNC_UNLOCK       0x00A2331Cull
#define TM_FN_LWMUTEX_UNLOCK       func_00C7933C   /* sys_lwmutex_unlock stub */
#define TM_LR_HK_LWMUTEX_UNLOCK    0x00A2332Cull
/* Havok's SPU launcher image (learns the taskset; docs/migration106 A14) */
#define TM_SPU_HAVOK_LAUNCHER      0x00DBA880u

/* Job queue emulation (docs/migration106 A6-A9, A24): SPU job binaries (the SPU section moved +0x17D00 in 1.06)
 * and heap queue EAs (1.06: measure with TM_JQ_ARGLOG=1; 0 = unknown, classify by binary only). */
#define TM_SPU_BIN_EDGE          0x00D53000u
#define TM_SPU_BIN_PAINT         0x00E02A80u
#define TM_SPU_BIN_CULL          0x00E3BD80u
#define TM_SPU_BIN_POSTFX_FINAL  0x00E52980u
#define TM_JQ_EDGE               0x4001B280u
#define TM_JQ_POSTFX             0x40022380u
#define TM_ADDR_POSTFX_IMAGE     0x40472A80u
#define TM_ADDR_POSTFX_IO        0x40026A80u
#define TM_LR_JQ_SYNC_DEFLIGHT   0x00647D6Cu   /* PortPushSync made a barrier at DeferredLighting */
#define TM_ADDR_LUMA_SUMS        0x00F4A3F0u   /* JQ_TRACE dumps */
#define TM_ADDR_EXPOSURE         0x01920700u
#define TM_ADDR_TRACE_LO         0x01900000u
/* diagnostics */
#define TM_ADDR_LOADDONE_BYTE    0x0190FC89u
#define TM_ADDR_QUERY_COUNT      0x0190E7D8u
#define TM_ADDR_POOL             0x019307A4u
#define TM_ADDR_POOL_COUNTER     0x019307D0u
#define TM_ADDR_BRBDRV           0x01AA8700u
#define TM_ADDR_EF_KICK          0x400EDA00u

/* The SPU program section (11 images, 29 job binaries) is byte-identical in 1.06, moved by this much (V). */
#define TM_SPU_SHIFT 0u

/* Scaleform GFxMovieView::Advance on real time (docs/migration106 A17) and the gfxlog code bound */
#define TM_FN_GFX_ADVANCE          func_007D80E0
#define TM_ADDR_GFX_ADVANCE        0x007D80E0u
#define TM_CODE_END_BOUND          0x00C80000u
/* the frame clock's inner call and its return address (TM_BLINKSCAN/TM_WTRACE/TM_FPE_TRAP tick; 3.D) */
#define TM_ADDR_FRAME_CLOCK_INNER  0x004DE120u
#define TM_LR_FRAME_CLOCK          0x004DE364u
/* TM_NO_MLAA (docs/migration106 A15): the build path string checked first, then the flag byte */
#define TM_MLAA_PATH               "c:/TMX/Build/packages/RT_BCUS98106/RTApp/MLAA.cpp"
#define TM_ADDR_MLAA_FLAG          0x00F5B158u
#define TM_ADDR_MLAA_PATH          0x00CD7868u

/* boot_main.cpp: the main loop's usleep(1000) call site skipped (LR, hex text; A16) and the blink scanner's ticks (3.D) */
#define TM_USLEEP_SKIP_LR_HEX     "64C338"
#define TM_ADDR_BLINKSCAN_TICKS   0x017B0D88u

/* GPU post-FX pass (LD_TM_GPUFX; ps3recomp rsx_live_draw.c, set at boot): parameter block, AO/depth constants,
 * flare table, AO sample table (in the executable), exposure feedback (written). */
#define TM_TMPOST_BLK       0x01920570u
#define TM_TMPOST_BLK2      0x01928B08u
#define TM_TMPOST_FLARE     0x0190FB70u
#define TM_TMPOST_AO_TABLE  0x00F4A520u
#define TM_TMPOST_LUM_OUT   0x00F4A3F0u

/* the scene-draw interpreter: native Rust (tm_native) under TM_NATIVE_SCENE, the lifted body as _lifted (3.G) */
#define TM_FN_SCENE_INTERP        func_003AFFE8
#define TM_FN_SCENE_INTERP_LIFTED func_003AFFE8_lifted
