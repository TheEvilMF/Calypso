// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Which car is this picture of?  A number written into the last 32 bytes of the car's own paint composite (its 2x2 and 1x1 mips). The game's paint job never writes the last
 * 112 bytes (our notes 1), a car file loaded over the place wipes the number: so nobody has to say when a car is gone.
 * Writer: the game side, for EVERY car that is dressed (also without a design: then a design that comes later is only a change in the table). Reader: the renderer, where it hashes the picture. */
#ifndef LIVERY_TAG_H
#define LIVERY_TAG_H
#include <stdint.h>
#include <string.h>
enum { LIVERY_CARS = 64, LIVERY_TAG_BYTES = 32 };
typedef struct { uint8_t* pic; uint32_t bytes, design; int player, type; uint8_t tail[LIVERY_TAG_BYTES]; } livery_car;      /* tail: what stood there before (for the content hash) */
static livery_car g_livery_car[LIVERY_CARS];                                                                                /* [0] is never used */
static const char LIVERY_MAGIC[17] = "CALYPSO LIVERY 1";

/* the number in a picture, 0 = none. A tag caught half written counts as none; the write watch shows the picture again next frame. */
static uint32_t livery_read(const uint8_t* pic, uint32_t bytes)
{
    const uint8_t* const t = pic + bytes - LIVERY_TAG_BYTES; uint32_t id, inv;
    if (memcmp(t, LIVERY_MAGIC, 16)) return 0;
    memcpy(&id, t + 16, 4); memcpy(&inv, t + 20, 4);
    return id == ~inv && id < LIVERY_CARS ? id : 0;
}
/* pic: the composite (vm_base + 0x6BCCF4's answer), bytes: 0x155570 or 0x55570. Same place = same number. 0: table full (63 cars alive at once: cannot happen, a match has 16 places). */
static uint32_t livery_stamp(uint8_t* pic, uint32_t bytes, int player, int type, uint32_t design)
{
    uint8_t* const t = pic + bytes - LIVERY_TAG_BYTES; uint32_t id = livery_read(pic, bytes), i, inv; const uint32_t zero = 0;
    if (id && g_livery_car[id].pic != pic) { memcpy(t, g_livery_car[id].tail, LIVERY_TAG_BYTES); id = 0; }      /* a copy of another car's picture */
    if (!id) {
        for (i = 1; i < LIVERY_CARS && !id; i++) if (g_livery_car[i].pic == pic) id = i;
        for (i = 1; i < LIVERY_CARS && !id; i++) if (!g_livery_car[i].pic || livery_read(g_livery_car[i].pic, g_livery_car[i].bytes) != i) id = i;
        if (!id) return 0;
        memcpy(g_livery_car[id].tail, t, LIVERY_TAG_BYTES);
    }
    g_livery_car[id].pic = pic; g_livery_car[id].bytes = bytes; g_livery_car[id].player = player; g_livery_car[id].type = type; g_livery_car[id].design = design;
    if (livery_read(pic, bytes) == id) return id;      /* it stands there already: nothing written, so the renderer need not look at the picture again */
#if defined(__clang__) || defined(__GNUC__)
    __atomic_signal_fence(__ATOMIC_SEQ_CST);           /* what stood there is in the table before the mark is in the picture: the renderer reads both without a lock */
#endif
    inv = ~id; memcpy(t + 16, &id, 4); memcpy(t + 20, &inv, 4); memcpy(t + 24, &zero, 4); memcpy(t + 28, &zero, 4); memcpy(t, LIVERY_MAGIC, 16);
    return id;
}
/* a design came, went or was changed: every car of this player and type (player -1: all players) */
static void livery_bind(int player, int type, uint32_t design)
{
    for (uint32_t i = 1; i < LIVERY_CARS; i++) if (g_livery_car[i].pic && g_livery_car[i].type == type && (player < 0 || g_livery_car[i].player == player)) g_livery_car[i].design = design;
}
/* texture_content_hash (rsx_live_draw.c) for a picture up to 2 MB, with the tag taken out: the Evil HD name of a factory paint stays what it was */
static uint64_t livery_hash(const uint8_t* src, uint32_t span)
{
    uint64_t h = 1469598103934665603ull, w; const uint32_t id = span > 64u ? livery_read(src, span) : 0, cut = id ? span - LIVERY_TAG_BYTES : span; uint32_t i;
    for (i = 0; i + 8u <= cut; i += 8u) { memcpy(&w, src + i, 8); h ^= w; h *= 1099511628211ull; }
    if (id) for (i = 0; i < LIVERY_TAG_BYTES; i += 8u) { memcpy(&w, g_livery_car[id].tail + i, 8); h ^= w; h *= 1099511628211ull; }
    return h;
}
#endif
