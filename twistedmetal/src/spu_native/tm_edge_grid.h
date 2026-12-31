// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* tm_edge_grid.h: the cells of the geometry job's triangle sorter (tm_edge_cull.c). A triangle whose corners all lie between the same two borders,
 * across or down, is not drawn, so the borders have to be where the picture is sampled: at the centres of the pixels that are drawn, wherever a
 * frame moves them. The title gives them for its own 1280x704, for a smaller picture or for a tile of its shadow map: p = x * sx + ox, a border at
 * every whole number, ox the middle + 0.5. */
#ifndef TM_EDGE_GRID_H
#define TM_EDGE_GRID_H
#include <math.h>

typedef struct edge_grid { float sx, sy, ox, oy, edge; } edge_grid;      /* edge: a corner within -edge..edge is on the screen */

/* scale, shadow: pixels drawn for each of the title's, in a view and in the shadow map; across: how many times more of them a wide picture's view has
 * from side to side (1 at 16:9, 2 at 32:9). phases: temporal upscaling moves the views by another part of a
 * pixel in each frame (rsx_upscale.c: Halton 2 across, 3 down), so many different ones; 0: never. The job does not know which frame it works for,
 * so with it every place that is a centre in any frame is a border. */
static inline edge_grid edge_grid_of(float sx, float sy, float ox, float oy, float scale, float across, float shadow, int phases)
{
    const int tile = sx == -sy, view = !tile && fabsf(sx) >= 256.0f;      /* the pictures in the display (mirror, aiming) are 256x144 at every resolution */
    const float f = tile ? shadow : view ? scale : 1.0f, fx = view ? f * across : f;
    float gx = 1.0f, gy = 1.0f, half = 0.5f, edge = 1.0f;
    if (view && phases > 0) {
        while (gx <= (float)phases) gx *= 2.0f;
        while (gy <= (float)phases) gy *= 3.0f;
        half = 0.0f; edge += 1.0f / (fminf(fabsf(sx), fabsf(sy)) * f);
    }
    const edge_grid g = { sx * fx * gx, sy * f * gy, (ox - 0.5f) * fx * gx + half, (oy - 0.5f) * f * gy + half, edge };
    return g;
}
#endif
