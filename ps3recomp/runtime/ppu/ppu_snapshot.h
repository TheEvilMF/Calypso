// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The file ppu_snapshot.cpp writes (PPU_SNAP). */
#ifndef PPU_SNAPSHOT_H
#define PPU_SNAPSHOT_H
#include <stdint.h>
#include "ppu_context.h"
#define SNAP_STACK 2048u
typedef struct snap_header { char magic[8]; uint32_t n_blocks, n_calls, call_size, ctx_size; } snap_header;
typedef struct snap_call { uint32_t addr, n_stack; uint64_t count; ppu_context ctx; uint8_t stack[SNAP_STACK]; } snap_call;
#ifdef __cplusplus
extern "C" {
#endif
extern volatile int g_ppu_snap;                      /* non-zero: hand every call through a pointer to ppu_snap_call */
void ppu_snap_call(ppu_context* ctx, uint32_t target);
#ifdef __cplusplus
}
#endif
#endif
