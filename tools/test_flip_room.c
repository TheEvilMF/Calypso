// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* Unit test for ps3recomp\libs\video\gcm_flip_room.h (the room rule for queueing a flip).
 *   clang -O1 -o runs\test_flip_room.exe tools\test_flip_room.c && runs\test_flip_room.exe */
#include <stdio.h>
#include "../ps3recomp/libs/video/gcm_flip_room.h"

static int fails, total;
#define CHECK(expr, want) do { int got_ = (expr); total++; if (got_ != (want)) { fails++; \
    printf("FAIL line %d: %s = %d, want %d\n", __LINE__, #expr, got_, (want)); } } while (0)

int main(void)
{
    /* Twisted Metal's window as logged: begin 0x4F100200, end 0x4F1401F8. */
    const uint32_t B = 0x4F100200u, E = 0x4F1401F8u, SL = 0x1000u;

    /* the flip with its label wait needs 24 bytes (16 semaphore + flip word + 4) */
    CHECK(gcm_room_title_window(B, E, E - 24, 24), 1);   /* exactly 24 left: fits, end untouched */
    CHECK(gcm_room_title_window(B, E, E - 28, 24), 1);
    CHECK(gcm_room_title_window(B, E, E - 20, 24), 0);   /* 20 left: refused */
    CHECK(gcm_room_title_window(B, E, E - 4, 24), 0);
    CHECK(gcm_room_title_window(B, E, E, 24), 0);        /* head at end: full */
    CHECK(gcm_room_title_window(B, E, E - 416, 24), 1);  /* the logged near-end cases */
    CHECK(gcm_room_title_window(B, E, E - 4016, 24), 1);
    CHECK(gcm_room_title_window(B, E, B, 24), 1);        /* empty window */
    /* the flip word alone, after the 16 bytes were written */
    CHECK(gcm_room_title_window(B, E, E - 8, 8), 1);
    CHECK(gcm_room_title_window(B, E, E - 4, 8), 0);
    /* not a window we understand */
    CHECK(gcm_room_title_window(B, E, E + 4, 24), 0);    /* head past end (overrun) */
    CHECK(gcm_room_title_window(B, E, B - 4, 24), 0);    /* head before begin */
    CHECK(gcm_room_title_window(B, E, E - 26, 24), 0);   /* unaligned head */
    CHECK(gcm_room_title_window(B, E, E - 32, 22), 0);   /* unaligned size */
    CHECK(gcm_room_title_window(E, B, B, 24), 0);        /* end before begin */
    CHECK(gcm_room_title_window(0, 0, 0, 24), 0);        /* no context */
    CHECK(gcm_room_title_window(0xFFFFFF00u, 0xFFFFFFFCu, 0xFFFFFFE0u, 24), 1);  /* top of memory: no wrap */
    CHECK(gcm_room_title_window(0xFFFFFF00u, 0xFFFFFFFCu, 0xFFFFFFF0u, 24), 0);

    /* the runtime's own ring keeps its page of slack, exactly as before */
    CHECK(gcm_room_runtime_ring(E, E - 24 - SL, 24, SL), 1);
    CHECK(gcm_room_runtime_ring(E, E - 20 - SL, 24, SL), 0);
    CHECK(gcm_room_runtime_ring(E, E - 416, 24, SL), 0);  /* the cases that used to fall back */
    CHECK(gcm_room_runtime_ring(E, E - 4016, 24, SL), 0);
    CHECK(gcm_room_runtime_ring(0xFFFFFFFCu, 0xFFFFF000u, 24, SL), 0);  /* 64-bit sum: no wrap */

    printf("%d of %d checks passed\n", total - fails, total);
    return fails ? 1 : 0;
}
