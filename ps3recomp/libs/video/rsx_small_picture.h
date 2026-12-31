// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * A small picture of what the title shows, for the program's own use (Twisted Metal: "Your last match" on the launcher's first page).
 * Part of rsx_live_draw.c. The card brings the finished picture down to 540 lines and copies it into memory the processor can
 * read, two megabytes, behind the frame's own work: no thread waits for it, and nothing is read before somebody wants it. Two places, the newest finished
 * one stays until the next is finished.
 */
#define SP_LINES 540u
#define SP_FILTER 3                                     /* its picture among the present filter's (g_flt) */
static struct { ID3D12Resource* rb; const u8* at; u64 size, fence; u32 w, h, pitch; } g_sp[2];
static SRWLOCK g_sp_lock = SRWLOCK_INIT;
static volatile LONG g_sp_want; static u32 g_sp_next, g_sp_made; static int g_sp_off;
/* the place with the newest picture that has arrived, or -1 (under the lock) */
static int ld_sp_newest(void)
{
    if (!g.fence) return -1;
    const u64 done = g.fence->lpVtbl->GetCompletedValue(g.fence);
    for (u32 k = 1; k <= 2u; k++) { const u32 i = (g_sp_next - k) & 1u; if (k <= g_sp_made && g_sp[i].fence && g_sp[i].fence <= done && done != UINT64_MAX) return (int)i; }
    return -1;
}
/* At a present, before the frame goes into the window: surface si, of which src_w x src_h are to be seen, `wide` times as broad as they lie there. */
static void ld_small_picture(u32 si, u32 src_w, u32 src_h, double wide, u32 bbi)
{
    if (!g_sp_want || g_sp_off || g_lost.from || !TryAcquireSRWLockExclusive(&g_sp_lock)) return;
    InterlockedExchange(&g_sp_want, 0);
    const surface_t* s = &g.surfaces[si]; const u32 k = g_sp_next & 1u;
    if (!s->tex || !s->w || !s->h || (g_sp_made && ld_sp_newest() == (int)k) || (g_sp[k].fence && g.fence->lpVtbl->GetCompletedValue(g.fence) < g_sp[k].fence)) goto out;
    if (!src_w || src_w > s->w) src_w = s->w;
    if (!src_h || src_h > s->h) src_h = s->h;
    D3D12_RESOURCE_DESC sd; s->tex->lpVtbl->GetDesc(s->tex, &sd);
    double shape = (double)src_w / src_h * wide; if (wide == 1.0 && shape > 1.72 && shape < 1.84) shape = 16.0 / 9.0;      /* 1280x704 stands for 1280x720 */
    const u32 h = SP_LINES, w = (u32)(h * (shape < 0.5 ? 0.5 : shape > 4.0 ? 4.0 : shape) + 0.5) & ~1u, pitch = (w * 4u + 255u) & ~255u;
    const float rx = (float)sd.Width * src_w / s->w / w, ry = (float)sd.Height * src_h / s->h / h;
    float c[LD_FILTER_CONSTS]; memset(c, 0, sizeof c);
    c[2] = (float)src_w / s->w; c[3] = (float)src_h / s->h; c[4] = rx; c[5] = ry; c[6] = 0.5f * rx - 0.5f; c[7] = 0.5f * ry - 0.5f;
    c[8] = 1.0f / (float)sd.Width; c[9] = 1.0f / (float)sd.Height;
    for (u32 i = 0; i < 2u; i++) {      /* both at once, with the first picture: the title asks for that one while it loads */
        if (g_sp[i].size == (u64)pitch * h || (g_sp[i].fence && g.fence->lpVtbl->GetCompletedValue(g.fence) < g_sp[i].fence)) continue;
        if (g_sp[i].rb) g_sp[i].rb->lpVtbl->Release(g_sp[i].rb);
        memset(&g_sp[i], 0, sizeof g_sp[i]);
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC rd = {0}; rd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; rd.Width = (u64)pitch * h; rd.Height = 1; rd.DepthOrArraySize = 1;
        rd.MipLevels = 1; rd.SampleDesc.Count = 1; rd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        void* m = NULL; ID3D12Resource* rb = NULL;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&rb)) ||
            FAILED(rb->lpVtbl->Map(rb, 0, NULL, &m))) {
            if (rb) rb->lpVtbl->Release(rb);
            g_sp_off = 1; fprintf(stderr, "[small-picture] no memory for it: none in this run\n"); goto out; }
        g_sp[i].rb = rb; g_sp[i].at = (const u8*)m; g_sp[i].size = (u64)pitch * h;
    }
    g_sp[k].fence = 0; g_sp[k].w = w; g_sp[k].h = h; g_sp[k].pitch = pitch;
    if (!ld_filter_target(SP_FILTER, w, h)) goto out;
    D3D12_RESOURCE_BARRIER b = {0}; b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition.pResource = s->tex; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    const int drawn = ld_filter_pass(rx > 2.02f || ry > 2.02f ? PF_DOWN : PF_PRESENT, SRV_SURFACE_BASE + si, SP_FILTER, bbi, 0, 0, w, h, c);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    if (!drawn) { g_sp_off = 1; goto out; }
    b.Transition.pResource = g_flt.t[SP_FILTER];
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0};
    from.pResource = g_flt.t[SP_FILTER]; from.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    to.pResource = g_sp[k].rb; to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    to.PlacedFootprint.Footprint.Format = DXGI_FORMAT_R8G8B8A8_UNORM; to.PlacedFootprint.Footprint.Width = w; to.PlacedFootprint.Footprint.Height = h;
    to.PlacedFootprint.Footprint.Depth = 1; to.PlacedFootprint.Footprint.RowPitch = pitch;
    g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL);
    b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE;
    g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    g_sp[k].fence = g.fence_value + 1u; g_sp_next++; if (g_sp_made < 2u) g_sp_made++;
out:
    ReleaseSRWLockExclusive(&g_sp_lock);
}
/* Any thread. The next picture the title finishes is kept, unless the one before it is still under way. */
void rsx_live_draw_small_picture(void) { InterlockedExchange(&g_sp_want, 1); }
/* Any thread. Not the next one after all; what was taken stays. */
void rsx_live_draw_small_picture_not(void) { InterlockedExchange(&g_sp_want, 0); }
/* Any thread. Forgets what was taken so far. */
void rsx_live_draw_small_picture_forget(void)
{
    AcquireSRWLockExclusive(&g_sp_lock); InterlockedExchange(&g_sp_want, 0);
    g_sp_made = 0;
    ReleaseSRWLockExclusive(&g_sp_lock);
}
/* Any thread. The newest that has arrived, as rows of R G B A from the top; NULL: none. Free it with free(). */
unsigned char* rsx_live_draw_small_picture_get(unsigned* w, unsigned* h)
{
    unsigned char* px = NULL;
    AcquireSRWLockExclusive(&g_sp_lock);
    const int i = g.ready && !g_lost.from ? ld_sp_newest() : -1;
    if (i >= 0 && (px = (unsigned char*)malloc((size_t)g_sp[i].w * g_sp[i].h * 4u)) != NULL) {
        *w = g_sp[i].w; *h = g_sp[i].h;
        for (u32 y = 0; y < g_sp[i].h; y++) memcpy(px + (size_t)y * *w * 4u, g_sp[i].at + (size_t)y * g_sp[i].pitch, (size_t)*w * 4u);
    }
    ReleaseSRWLockExclusive(&g_sp_lock);
    return px;
}
