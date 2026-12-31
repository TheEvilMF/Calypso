// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* LD_TEX_AUDIT=<file>[;<every n frames>]: are the pictures on the card what the game's memory holds, and is that what its files hold?
 * Part of rsx_live_draw.c.
 *
 * Every n frames (300) each block-compressed texture bound in the last frame is read back from the card and compared with its bytes
 * in the game's memory: a difference is said in the log ([tex-audit] BAD). One line a texture goes into the file, with the CRC of
 * its bytes; tools/tex_audit.py looks those up in the game's own archives. The frame waits for the card meanwhile: a tool, not for play. */
#ifndef RSX_TEXAUDIT_H
#define RSX_TEXAUDIT_H
/* CRC-32, as every archive tool has it */
static u32 ta_crc(const u8* p, u32 n)
{
    static u32 t[256]; if (!t[1]) for (u32 i = 0; i < 256u; i++) { u32 c = i; for (int k = 0; k < 8; k++) c = c & 1u ? 0xEDB88320u ^ c >> 1 : c >> 1; t[i] = c; }
    u32 c = ~0u; while (n--) c = t[(c ^ *p++) & 255u] ^ c >> 8; return ~c;
}
static void ta_barrier(ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b)
{
    D3D12_RESOURCE_BARRIER x = {0}; x.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION; x.Transition.pResource = r; x.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    x.Transition.StateBefore = a; x.Transition.StateAfter = b; g.list->lpVtbl->ResourceBarrier(g.list, 1, &x);
}
static void tex_audit(void)
{
    static FILE* out = (FILE*)-1; static u32 every = 300u; static ID3D12Resource* rb; static u8* map; enum { ROOM = 192 << 20 };
    if (out == (FILE*)-1) {
        char path[MAX_PATH] = ""; const char* e = getenv("LD_TEX_AUDIT"); out = NULL; if (!e || !*e) return;
        const char* c = strchr(e, ';'); snprintf(path, sizeof path, "%.*s", c ? (int)(c - e) : (int)strlen(e), e); if (c && atoi(c + 1) > 0) every = (u32)atoi(c + 1);
        out = fopen(path, "w"); if (!out) return;
    }
    if (!out || g_ld_frames % every || g_ld_frames < 600u) return;
    if (!rb) { rb = ld_guest_buffer(D3D12_HEAP_TYPE_READBACK, ROOM); if (!rb || FAILED(rb->lpVtbl->Map(rb, 0, NULL, (void**)&map))) { rb = NULL; return; } }
    u32 last = 0; for (u32 i = 0; i < g.n_textures; i++) if (g.textures[i].tex && g.textures[i].dbg_frame > last && g.textures[i].dbg_frame <= g_ld_frames) last = g.textures[i].dbg_frame;
    static struct { u16 at; u8 levels; u32 from[14]; } job[MAX_TEXTURES]; u32 n = 0, used = 0;
    ld_cv_wait_all();
    for (u32 i = 0; i < g.n_textures; i++) {
        texcache_t* const e = &g.textures[i]; const u32 f = e->format & TEX_FMT_BASE_MASK & ~(u32)TEX_FMT_UNNORM;
        if (!e->tex || e->dbg_frame != last || e->cubemap || e->depth || e->hd || e->livery || (f != TEX_FMT_DXT1 && f != TEX_FMT_DXT23 && f != TEX_FMT_DXT45)) continue;
        D3D12_RESOURCE_DESC rd; e->tex->lpVtbl->GetDesc(e->tex, &rd);
        const u32 block = f == TEX_FMT_DXT1 ? 8u : 16u; u32 w = e->width, h = e->height, need = 0;
        for (u32 m = 0; m < rd.MipLevels && m < 14u; m++) { need += ((((w + 3u) / 4u * block + 255u) & ~255u) * ((h + 3u) / 4u) + 511u) & ~511u; w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1; }
        if (used + need > ROOM) break;
        job[n].at = (u16)i; job[n].levels = (u8)(rd.MipLevels < 14u ? rd.MipLevels : 14u); w = e->width; h = e->height;
        ta_barrier(e->tex, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE, D3D12_RESOURCE_STATE_COPY_SOURCE);
        for (u32 m = 0; m < job[n].levels; m++) {
            D3D12_TEXTURE_COPY_LOCATION s = {0}, d = {0}; s.pResource = e->tex; s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; s.SubresourceIndex = m;
            d.pResource = rb; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; d.PlacedFootprint.Offset = used; d.PlacedFootprint.Footprint.Format = rd.Format;
            d.PlacedFootprint.Footprint.Width = (w + 3u) & ~3u; d.PlacedFootprint.Footprint.Height = (h + 3u) & ~3u; d.PlacedFootprint.Footprint.Depth = 1;
            d.PlacedFootprint.Footprint.RowPitch = ((w + 3u) / 4u * block + 255u) & ~255u;
            g.list->lpVtbl->CopyTextureRegion(g.list, &d, 0, 0, 0, &s, NULL);
            job[n].from[m] = used; used += (d.PlacedFootprint.Footprint.RowPitch * ((h + 3u) / 4u) + 511u) & ~511u; w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1;
        }
        ta_barrier(e->tex, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_PIXEL_SHADER_RESOURCE); n++;
    }
    ld_flush(LD_FLUSH_READBACK);
    u32 bad = 0;
    for (u32 k = 0; k < n; k++) {
        const texcache_t* const e = &g.textures[job[k].at]; const u32 f = e->format & TEX_FMT_BASE_MASK & ~(u32)TEX_FMT_UNNORM, block = f == TEX_FMT_DXT1 ? 8u : 16u;
        u32 w = e->width, h = e->height, off = 0, wrong = 0, first = 0xFFFFFFFFu, span = 0;
        for (u32 m = 0; m < job[k].levels; m++) { span += (w + 3u) / 4u * block * ((h + 3u) / 4u); w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1; }
        const u8* const src = guest_ptr(e->location, e->offset, span); if (!src) continue;
        w = e->width; h = e->height;
        for (u32 m = 0; m < job[k].levels; m++) {
            const u32 row = (w + 3u) / 4u * block, rows = (h + 3u) / 4u, pitch = (row + 255u) & ~255u;
            for (u32 y = 0; y < rows; y++, off += row) if (memcmp(map + job[k].from[m] + (size_t)y * pitch, src + off, row)) { if (first == 0xFFFFFFFFu) first = off; wrong += row; }
            w = w > 1 ? w >> 1 : 1; h = h > 1 ? h >> 1 : 1;
        }
        const int clean = e->watch_epoch && vm_clean_since(e->watch_ea, e->watch_len, e->watch_epoch);
        fprintf(out, "%u %u %08X %02X %u %u %u %u %08X %d %u\n", g_ld_frames, e->location, e->offset, e->format & 0xFFu, e->width, e->height, e->dbg_mips, span, ta_crc(src, span), clean, wrong);
        if (wrong) { bad++; fprintf(stderr, "[tex-audit] BAD frame %u: %u:0x%08X fmt=0x%02X %ux%u mips %u (texture of %u): %u of %u bytes on the card are not what memory holds, first at +0x%X; watch %s, made for submit %llu of %llu\n",
                                    g_ld_frames, e->location, e->offset, e->format & 0xFFu, e->width, e->height, e->dbg_mips, job[k].levels, wrong, span, first, clean ? "says not written" : "says written or none", (unsigned long long)e->made, (unsigned long long)g.fence_value); }
    }
    fflush(out); fprintf(stderr, "[tex-audit] frame %u: %u textures, %u bad on the card, %u MB\n", g_ld_frames, n, bad, used >> 20);
}
#endif
