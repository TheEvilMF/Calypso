// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_card.h -- pictures stay readable between draws (optimization 23). Part of rsx_live_draw.c, included behind the recording thread.
 *
 * A picture the title has drawn went to "texture" before every draw that reads it and back to "target" behind it, one call each, and
 * at each change the card finishes what it has in hand: next to the fires of map 7 four pictures there and back for each of 110
 * lights. Now it goes back when its target view is asked for (rtv_handle). Whatever else touches it says so with a ResourceBarrier,
 * and all of those go through ld_barrier, which puts in the state the picture really has: so all other code may go on believing that
 * between two draws every picture is a target. */
static u16 g_rd[MAX_SURFACES];                  /* the surfaces that stand readable */
static u32 g_rd_n;

static D3D12_RESOURCE_BARRIER ld_turn(ID3D12Resource* r, D3D12_RESOURCE_STATES from, D3D12_RESOURCE_STATES to)
{
    D3D12_RESOURCE_BARRIER b = {0};
    b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = r; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = from; b.Transition.StateAfter = to;
    return b;
}
/* the next draw reads these pictures */
static void ld_to_read(const u32* slot, u32 n)
{
    D3D12_RESOURCE_BARRIER b[SRV_TABLE_SIZE]; u32 nb = 0;
    for (u32 k = 0; k < n; k++) {
        u32 j = 0; while (j < g_rd_n && g_rd[j] != slot[k]) j++;
        if (j < g_rd_n) continue;
        g_rd[g_rd_n++] = (u16)slot[k];
        b[nb++] = ld_turn(g.surfaces[slot[k]].tex, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    }
    if (nb) g.list->lpVtbl->ResourceBarrier(g.list, nb, b);
}
/* this one is drawn into next; gone: its texture is on the way out, nothing is left to change */
static void ld_to_draw(u32 slot, int gone)
{
    for (u32 j = 0; j < g_rd_n; j++) {
        if (g_rd[j] != slot) continue;
        g_rd[j] = g_rd[--g_rd_n];
        const D3D12_RESOURCE_BARRIER b = ld_turn(g.surfaces[slot].tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        if (!gone) g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
        return;
    }
}
static void ld_barrier(ID3D12GraphicsCommandList* l, UINT n, const D3D12_RESOURCE_BARRIER* b)
{
    D3D12_RESOURCE_BARRIER o[8]; UINT no = 0;
    if (!g_rd_n) { l->lpVtbl->ResourceBarrier(l, n, b); return; }
    for (UINT i = 0; i < n; i++) {
        o[no] = b[i];
        if (b[i].Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && b[i].Transition.StateBefore == D3D12_RESOURCE_STATE_RENDER_TARGET) {
            u32 j = 0; while (j < g_rd_n && g.surfaces[g_rd[j]].tex != b[i].Transition.pResource) j++;
            if (j < g_rd_n) {
                g_rd[j] = g_rd[--g_rd_n];
                if (b[i].Transition.StateAfter == D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE) continue;     /* it is that already */
                o[no].Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
            }
        }
        if (++no == 8u) { l->lpVtbl->ResourceBarrier(l, no, o); no = 0; }
    }
    if (no) l->lpVtbl->ResourceBarrier(l, no, o);
}
/* every call from here on, as it stands: list->lpVtbl->ResourceBarrier(list, n, b) */
#define ResourceBarrier(l, n, b) ResourceBarrier ? ld_barrier(l, n, b) : (void)0
