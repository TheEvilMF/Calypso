// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A film's picture is always shown whole. Part of rsx_live_draw.c.
 *
 * The title has ONE texture for its film (Twisted Metal: 1280x720 at local 0x0DFCD880) and the decoder's thread writes the next picture
 * into it whenever it is due, in no order with the frames that are drawn from it. The console's memory was as fast as that; here the
 * writing took 3 to 7 ms, 24 times a second, and the drawing thread took over what was there: the upper rows of the new picture, the
 * lower ones of the old. Its own copying was open as well: optimization 11 leaves that to workers, for later in the frame.
 *
 * Now the decoder puts the picture together in memory of its own and hands it over (rsx_film_picture). While it is being copied into the
 * title's memory, the drawing thread takes the decoder's one, whole and new; else the title's memory, which cannot be written before it
 * is done with it. The drawing thread never waits for a copy, only for a flag to be set; the decoder waits for one texture at most.
 * LD_FILM_WHOLE=0: as before. */
#ifndef RSX_FILM_H
#define RSX_FILM_H
#include <string.h>
#include "../../runtime/memory/vm_watch_hooks.h"

typedef struct { u32 ea, len; const u8* pic; } film_mem_t;      /* pic: only while it is copied to ea */
static SRWLOCK g_film_lock = SRWLOCK_INIT;                      /* shared: somebody reads a picture. Exclusive: only to change what stands here */
static film_mem_t g_film[4];                                    /* the memory films were written to; stays known, the next film gets the same */
static volatile LONG g_film_n;
static const u8* g_film_guest; static const u8* g_film_whole;   /* drawing thread: the texture it reads now is a film's */
static u32 g_film_during;                                       /* pictures taken while they were being written: each of them would have been torn */

static int film_on(void)
{
    static int v = -1; if (v < 0) { const char* e = getenv("LD_FILM_WHOLE"); v = e ? atoi(e) != 0 : 1; }
    return v;
}
/* Decoder: `pic` is whole and stays as it is until this returns. */
void rsx_film_picture(u32 ea, const u8* pic, u32 len)
{
    if (!film_on()) { memcpy(vm_base + ea, pic, len); return; }
    AcquireSRWLockExclusive(&g_film_lock);
    LONG i = 0; const LONG n = g_film_n;
    while (i < n && g_film[i].ea != ea) i++;
    if (i == n) { if (n < 4) g_film_n = n + 1; else for (i = 0; i < 3 && g_film[i].pic; i++) { } }
    g_film[i].ea = ea; g_film[i].len = len; g_film[i].pic = pic;
    const u32 during = g_film_during;
    ReleaseSRWLockExclusive(&g_film_lock);
    vm_note_write(ea, len);                                     /* the watch lets go of all its pages at once, not with a fault for each */
    memcpy(vm_base + ea, pic, len);
    AcquireSRWLockExclusive(&g_film_lock);
    g_film[i].pic = NULL;
    ReleaseSRWLockExclusive(&g_film_lock);
    static u32 pics; if (++pics == 1 || pics % 720u == 0) fprintf(stderr, "[film] %u pictures handed over whole, %u of them were asked for in the middle of it\n", pics, during);
}
/* Drawing thread, around the reading of a texture. 1: it is a film's; what is read then lies at rsx_film_src() and is read before _leave. */
static int rsx_film_enter(const u8* guest, u32 len)
{
    if (!g_film_n || !guest) return 0;
    const u32 ea = (u32)((uintptr_t)guest - (uintptr_t)vm_base);
    AcquireSRWLockShared(&g_film_lock);
    for (LONG i = 0; i < g_film_n; i++) {
        const film_mem_t* const f = &g_film[i];
        if (ea < f->ea || (u64)ea + len > (u64)f->ea + f->len) continue;
        g_film_guest = guest; g_film_whole = f->pic ? f->pic + (ea - f->ea) : guest;
        if (f->pic) g_film_during++;
        return 1;
    }
    ReleaseSRWLockShared(&g_film_lock);
    return 0;
}
static const u8* rsx_film_src(const u8* guest) { return g_film_guest && guest == g_film_guest ? g_film_whole : guest; }
static int rsx_film_held(void) { return g_film_guest != NULL; }
static void rsx_film_leave(void) { g_film_guest = g_film_whole = NULL; ReleaseSRWLockShared(&g_film_lock); }
#endif
