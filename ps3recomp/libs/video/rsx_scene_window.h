// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
#ifndef RSX_SCENE_WINDOW_H
#define RSX_SCENE_WINDOW_H
/* The title's picture by itself, as its finishing pass made it: without its HUD, its pause menu and our page. The options pages
 * show it in a window of theirs, the HDR steps over all of it (rsx_live_draw_scene). Included once, by rsx_live_draw.c, after
 * rsx_hdr.h. The picture is copied and drawn only while somebody asks for it. */
static struct {
    rsx_scene_window w; ID3D12Resource* tex; u32 at;      /* asked for; the copy, and the frame it was last made in */
    u32 pw, ph;                                           /* its size in host pixels */
} g_scene = { .at = ~0u };

void rsx_live_draw_scene(const rsx_scene_window* w)
{
    if (w) g_scene.w = *w;
    InterlockedExchange(&g_ld_scene_on, w != NULL);
}
int rsx_live_draw_in_match(void) { return g_ld_match_frame != ~0u && g_ld_frames - g_ld_match_frame <= 8u; }

/* The finishing pass has put w x h pixels at dst: into the copy with them, at the same place. (Two players: twice a frame; the
 * strips beside their views stay black.) */
static void ld_scene_take(u32 dst, u32 pitch, u32 w, u32 h)
{
    u32 si = LD_INVALID_SURFACE; const u32 o = dst - 0x1190000u;
    for (u32 i = 0; i < g.n_surfaces; i++) if (g.surfaces[i].tex && g.surfaces[i].location == 0u && g.surfaces[i].offset == 0x1190000u && g.surfaces[i].w == 1280u) si = i;
    if (si == LD_INVALID_SURFACE || dst < 0x1190000u || !pitch) return;
    const surface_t* s = &g.surfaces[si]; const u32 k = LD_SQ(s), pw = LD_PXA(s->w, k), ph = LD_PX(s->h, k), x = o % pitch / 4u, y = o / pitch;
    if (x >= s->w || y >= s->h) return;
    if (w > s->w - x) w = s->w - x; if (h > s->h - y) h = s->h - y;
    if (!g_scene.tex || g_scene.pw != pw || g_scene.ph != ph) {
        if (g_scene.tex) { retire_texture(g_scene.tex); g_scene.tex = NULL; }
        D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_DEFAULT; D3D12_RESOURCE_DESC rd; s->tex->lpVtbl->GetDesc(s->tex, &rd); rd.Flags = D3D12_RESOURCE_FLAG_NONE;
        if (FAILED(g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &rd, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, NULL, &IID_ID3D12Resource, (void**)&g_scene.tex))) { g_scene.tex = NULL; return; }
        g_scene.pw = pw; g_scene.ph = ph; srv_write(SRV_SCENE_WINDOW, g_scene.tex);      /* it begins black */
    }
    if (g_gp.on > 0) ld_gp_mark(0xE00000FDu);
    tmfx_state(s->tex, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE); tmfx_state(g_scene.tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
    D3D12_TEXTURE_COPY_LOCATION d = {0}, c = {0}; d.pResource = g_scene.tex; c.pResource = s->tex; d.Type = c.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    const D3D12_BOX box = { LD_PXA(x, k), LD_PX(y, k), 0, LD_PXA(x + w, k), LD_PX(y + h, k), 1 };
    g.list->lpVtbl->CopyTextureRegion(g.list, &d, box.left, box.top, 0, &c, &box);
    tmfx_state(s->tex, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET); tmfx_state(g_scene.tex, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE);
    g_scene.at = g_ld_frames;
}
/* After the frame has been drawn into the back buffer (which is in its present state), before our page. */
static void ld_scene_draw(u32 bbi)
{
    if (!g_ld_scene_on) { if (g_scene.tex) { retire_texture(g_scene.tex); g_scene.tex = NULL; } return; }
    const rsx_scene_window v = g_scene.w; const int demo = v.demo && g_ld_hdr;
    if (!demo && (!g_scene.tex || g_ld_frames - g_scene.at > 8u)) return;
    const float W = (float)g.bb_w, H = (float)g.bb_h;
    const LONG x0 = lroundf(v.x0 * W), y0 = lroundf(v.y0 * H), x1 = lroundf(v.x1 * W), y1 = lroundf(v.y1 * H), rw = x1 - x0, rh = y1 - y0;
    if (rw < 8 || rh < 8 || x0 < 0 || y0 < 0 || x1 > (LONG)g.bb_w || y1 > (LONG)g.bb_h) return;
    /* it keeps its shape, black beside it (as in ld_present_draw) */
    const float shape = demo ? (float)rh / (float)rw : g_ld_wide_frame != ~0u && g_ld_frames - g_ld_wide_frame <= 1u ? g_ld_wide_shape : 0.5625f;
    LONG pw = rw, ph = rh; if ((float)rw * shape > (float)rh * 1.03125f) pw = lroundf((float)rh / shape); else if ((float)rh > (float)rw * shape * 1.03125f) ph = lroundf((float)rw * shape);
    const LONG x = x0 + (rw - pw) / 2, y = y0 + (rh - ph) / 2; const D3D12_RECT part = { x0, y0, x1, y1 };
    if (g_gp.on > 0) ld_gp_mark(0xE00000FCu);
    tmfx_state(g.backbuf[bbi], D3D12_RESOURCE_STATE_PRESENT, D3D12_RESOURCE_STATE_RENDER_TARGET);
    if (g_ld_hdr) ld_hdr_scene(bbi, (u32)x, (u32)y, (u32)pw, (u32)ph, &part, v.sdr * W, demo);
    else {
        const float rx = (float)g_scene.pw / (float)pw, ry = (float)g_scene.ph / (float)ph, black[4] = { 0.0f, 0.0f, 0.0f, 1.0f };
        const float c[LD_FILTER_CONSTS] = { 0.0f, 0.0f, 1.0f, 1.0f, rx, ry, 0.5f * rx - 0.5f, 0.5f * ry - 0.5f, 1.0f / (float)g_scene.pw, 1.0f / (float)g_scene.ph, (float)x, (float)y };
        if (pw != rw || ph != rh) g.list->lpVtbl->ClearRenderTargetView(g.list, rtv_handle(bbi), black, 1, &part);
        ld_filter_pass(rx > 2.02f || ry > 2.02f ? PF_DOWN : PF_PRESENT, SRV_SCENE_WINDOW, -2, bbi, (u32)x, (u32)y, (u32)pw, (u32)ph, c);
    }
    tmfx_state(g.backbuf[bbi], D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_PRESENT);
}
#endif
