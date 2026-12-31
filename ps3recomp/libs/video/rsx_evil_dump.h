// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* rsx_evil_dump.h: scenes for the bench (tools/evil_bench). LD_EVIL_DUMP=<dir>, a tool for this machine only: what it writes is the title's own data.
 *   <dir>\snap   with a name in it: at the next present the whole memory of the title, its video memory too, goes to <dir>\<name>.scene (400 MB). The bench
 *                plays that frame through this renderer again as often as one likes, with the real models, textures and lights.
 *   <dir>\go     with a name in it: the next frame's pictures go to <dir>\<name>\*.dds as they stand at the stages of rsx_evil.h (light before tone mapping,
 *                depth, numbers, normals, colours, gloss, motion, every shadow map), and scene.txt with the cameras, the sun and all lamps.
 * Included by rsx_evil.h. */
#ifndef RSX_EVIL_DUMP_H
#define RSX_EVIL_DUMP_H
#include <tlhelp32.h>
enum { ED_MOST = 64 };
static struct { const char* dir; int init, on, want; char to[MAX_PATH * 2]; struct { ID3D12Resource* rb; D3D12_PLACED_SUBRESOURCE_FOOTPRINT f; u32 bpp, dxgi; char name[40]; } b[ED_MOST]; u32 n, n_shadow; FILE* log; } g_ed;
static int ed_on(void) { return g_ed.on; }
static u32 ld_fp_units(const u8* uc, u32 size);

/* ---- pictures ---- */
/* r stands in state `now` and goes back to it. plane 1: the numbers of a depth buffer */
static void ed_picture(const char* name, ID3D12Resource* r, D3D12_RESOURCE_STATES now, u32 plane)
{
    if (!r || g_ed.n == ED_MOST) return;
    D3D12_RESOURCE_DESC rd; r->lpVtbl->GetDesc(r, &rd); UINT64 total = 0; const u32 i = g_ed.n;
    g.dev->lpVtbl->GetCopyableFootprints(g.dev, &rd, plane, 1, 0, &g_ed.b[i].f, NULL, NULL, &total);
    if (!(g_ed.b[i].rb = ld_guest_buffer(D3D12_HEAP_TYPE_READBACK, total))) return;
    const int depth = (rd.Flags & D3D12_RESOURCE_FLAG_ALLOW_DEPTH_STENCIL) != 0;
    g_ed.b[i].dxgi = depth ? plane ? DXGI_FORMAT_R8_UNORM : DXGI_FORMAT_R32_FLOAT : rd.Format; g_ed.b[i].bpp = depth ? plane ? 1u : 4u : rd.Format == DXGI_FORMAT_R16G16B16A16_FLOAT ? 8u : 4u;
    if (g_ed.b[i].f.Footprint.RowPitch < g_ed.b[i].f.Footprint.Width * g_ed.b[i].bpp) { g_ed.b[i].rb->lpVtbl->Release(g_ed.b[i].rb); return; }
    snprintf(g_ed.b[i].name, sizeof g_ed.b[i].name, "%s", name); g_ed.n++;
    D3D12_RESOURCE_BARRIER b = ld_turn(r, now, D3D12_RESOURCE_STATE_COPY_SOURCE); if (now != D3D12_RESOURCE_STATE_COPY_SOURCE) g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_TEXTURE_COPY_LOCATION s = {0}, d = {0}; s.pResource = r; s.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX; s.SubresourceIndex = plane; d.pResource = g_ed.b[i].rb; d.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; d.PlacedFootprint = g_ed.b[i].f;
    g.list->lpVtbl->CopyTextureRegion(g.list, &d, 0, 0, 0, &s, NULL);
    b = ld_turn(r, D3D12_RESOURCE_STATE_COPY_SOURCE, now); if (now != D3D12_RESOURCE_STATE_COPY_SOURCE) g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
}
static void ed_write(void)
{
    ld_flush(LD_FLUSH_READBACK);
    for (u32 i = 0; i < g_ed.n; i++) {
        u8* m = NULL; const D3D12_SUBRESOURCE_FOOTPRINT* f = &g_ed.b[i].f.Footprint; char fn[MAX_PATH * 2 + 64]; snprintf(fn, sizeof fn, "%s\\%s.dds", g_ed.to, g_ed.b[i].name); FILE* o = fopen(fn, "wb");
        if (o && SUCCEEDED(g_ed.b[i].rb->lpVtbl->Map(g_ed.b[i].rb, 0, NULL, (void**)&m))) {
            u32 h[37] = {0}; h[0] = 0x20534444u; h[1] = 124; h[2] = 0x100Fu; h[3] = f->Height; h[4] = f->Width; h[5] = f->Width * g_ed.b[i].bpp; h[7] = 1; h[19] = 32; h[20] = 4; h[21] = 0x30315844u; h[27] = 0x1000u; h[32] = g_ed.b[i].dxgi; h[33] = 3; h[35] = 1; fwrite(h, 4, 37, o);
            for (u32 y = 0; y < f->Height; y++) fwrite(m + (size_t)y * f->RowPitch, g_ed.b[i].bpp, f->Width, o);
            const D3D12_RANGE none = {0, 0}; g_ed.b[i].rb->lpVtbl->Unmap(g_ed.b[i].rb, 0, &none);
        }
        if (o) fclose(o); g_ed.b[i].rb->lpVtbl->Release(g_ed.b[i].rb);
    }
    fprintf(stderr, "[evil2] %u pictures of frame %u in %s\n", g_ed.n, g_ld_frames, g_ed.to); g_ed.n = g_ed.n_shadow = 0;
}
static void ed_row(const char* n, const float* v, u32 k) { fprintf(g_ed.log, "%s", n); for (u32 i = 0; i < k; i++) fprintf(g_ed.log, " %.9g", (double)v[i]); fputc('\n', g_ed.log); }
static void ed_text(void)
{
    char fn[MAX_PATH * 2 + 32]; snprintf(fn, sizeof fn, "%s\\scene.txt", g_ed.to); g_ed.log = fopen(fn, "w"); if (!g_ed.log) return;
    fprintf(g_ed.log, "frame %u views %u scale %g\n", g_ld_frames, g_ev.views, (double)g_ev.f[0].time[2]);
    for (u32 v = 0; v < g_ev.views; v++) { const ev_cb* f = &g_ev.f[v]; fprintf(g_ed.log, "view %u\n", v); ed_row("clip", f->clip, 16); ed_row("world_of", f->world_of, 16); ed_row("clip_last", f->clip_last, 16); ed_row("view_of", f->view, 16); ed_row("eye", f->eye, 4); ed_row("rect", f->rect, 4); ed_row("size", f->size, 4); ed_row("near", f->nearfar, 4); ed_row("time", f->time, 4); ed_row("sun", f->sun, 4); ed_row("suncol", f->suncol, 3); ed_row("fog", f->fog, 4); ed_row("fogp", f->fogp[0], 16); for (u32 q = 0; q < 4u; q++) { ed_row("cas", f->cas[q][0], 16); ed_row("casr", f->casr[q], 4); } }
    fprintf(g_ed.log, "lamps %u\n", g_ev.n_lamp);
    for (u32 i = 0; i < g_ev.n_lamp; i++) { const ev_lamp* l = &g_ev.lamp[i]; fprintf(g_ed.log, "lamp %u view %u into %07X program %016llX\n", i, l->view, l->into, (unsigned long long)l->prog); for (u32 k = 0; k < l->n; k++) { char c[8]; snprintf(c, sizeof c, "c%u", k); ed_row(c, l->c[k], 4); } }
    fclose(g_ed.log); g_ed.log = NULL;
}
/* every draw of the frame, one a line in draws.txt: target(s), depth, triangles, vertex and fragment program, which units are colours (sRGB) and which normal maps (signed), textures; and each
 * fragment program once as HLSL, fp_<its structural hash>.hlsl */
static void ed_draw(u32 target, u32 n_tri)
{
    static FILE* f; static u32 frame, n; static u64 seen[1024]; static u32 n_seen; const ld_pso_metadata* p = &g_ld_current_pso;
    if (frame != g_ld_frames || !f) { if (f) fclose(f); char fn[MAX_PATH * 2 + 32]; snprintf(fn, sizeof fn, "%s\\draws.txt", g_ed.to); f = fopen(fn, "w"); frame = g_ld_frames; n = n_seen = 0; if (!f) return; }
    rsx_dsp_surface sf; rsx_dsp_get_surface(&g.rsx, &sf); const u8* fu = guest_ptr(p->fp_location, p->fp_offset, p->fp_size); const u64 h = fu ? rsx_fp_structural_hash(fu, p->fp_size, LD_HASH_SEED) : 0; const u32 units = fu ? ld_fp_units(fu, p->fp_size) : 0;
    fprintf(f, "%u %07X x%u z%07X w%u func%X blend%u tri%u vp%016llX fp%016llX at%07X colour%04X normal%04X", n++, g.surfaces[target].offset, ld_rt_count(sf.color_target), sf.zeta_offset, rsx_dsp_reg(&g.rsx, 0x0A70u) & 1u, rsx_dsp_reg(&g.rsx, 0x0A6Cu) & 15u, rsx_dsp_reg(&g.rsx, 0x0310u) & 1u, n_tri,
            (unsigned long long)p->vp_hash, (unsigned long long)h, p->fp_offset, p->gamma_units, p->expand_units);
    for (u32 u = 0; u < 16u; u++) { rsx_dsp_texture t; ld_draw_texture(u, &t); if ((units >> u & 1u) && t.enabled) fprintf(f, " %u=%u:%07X/%02X/%ux%u%s", u, t.location, t.offset, t.format & 0xFFu, t.width, t.height, t.cubemap ? "cube" : ""); }
    fputc('\n', f); u32 k = 0; while (k < n_seen && seen[k] != h) k++;
    if (k == n_seen && n_seen < 1024u && fu) { seen[n_seen++] = h; static char hb[256 * 1024]; u32 nc = 0; char fn[MAX_PATH * 2 + 64]; snprintf(fn, sizeof fn, "%s\\fp_%016llX.hlsl", g_ed.to, (unsigned long long)h); if (rsx_fp_decompile_buffered_ex(fu, p->fp_size, rsx_dsp_reg(&g.rsx, 0x1D60), p->cube_mask, hb, sizeof hb, &nc) > 0) { FILE* o = fopen(fn, "w"); if (o) { fputs(hb, o); fclose(o); } } }
}
/* called by ev_stage: everything can be read */
static void ed_stage(int stage)
{
    const D3D12_RESOURCE_STATES now = EV_READ;
    if (stage == EV_GBUF) ed_picture("gbuf_a", g_ev.src[EV_T_A], now, 0);
    if (stage == EV_SUN) { ed_picture("lamps_a", g_ev.src[EV_T_A], now, 0); ed_picture("normal", g_ev.src[EV_T_NORMAL], now, 0); ed_picture("albedo", g_ev.src[EV_T_ALBEDO], now, 0); ed_picture("spec", g_ev.src[EV_T_SPEC], now, 0); ed_picture("shadow_near", g_ev.src[EV_T_SHADOW], now, 0); }
    if (stage == EV_RESOLVE) ed_picture("sun_p", g_ev.src[EV_T_P], now, 0);
    if (stage == EV_OPAQUE) { ed_picture("depth", g_ev.src[EV_T_DEPTH], now, 0); ed_picture("number", g_ev.src[EV_T_NUMBER], now, 1); ed_picture("motion", g_ev.src[EV_T_MOTION], now, 0); ed_picture("light_opaque", g_ev.light, now, 0); ed_picture("particles_p", g_ev.src[EV_T_P], now, 0); ed_text(); }
    if (stage == EV_SCENE) ed_picture("light", g_ev.light, now, 0);
}

/* ---- the title's memory, in the layout of runtime/ppu/ppu_snapshot.cpp, with its video memory ---- */
static HANDLE ed_h; static void ed_put(const void* p, DWORD n) { DWORD w; WriteFile(ed_h, p, n, &w, 0); }
static int ed_memory(const char* path)
{
    static HANDLE th[2048]; static u32 list[0x10000]; static u8 buf[0x10000]; u32 nt = 0, n = 0;      /* nothing in here may take a lock another thread can hold: they are all stopped */
    ed_h = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0); if (ed_h == INVALID_HANDLE_VALUE) return 0;
    HANDLE sn = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0); THREADENTRY32 t; t.dwSize = sizeof t;
    if (Thread32First(sn, &t)) do { if (t.th32OwnerProcessID == GetCurrentProcessId() && t.th32ThreadID != GetCurrentThreadId() && nt < 2048u) { HANDLE h = OpenThread(THREAD_SUSPEND_RESUME, FALSE, t.th32ThreadID); if (h) th[nt++] = h; } t.dwSize = sizeof t; } while (Thread32Next(sn, &t));
    CloseHandle(sn); for (u32 i = 0; i < nt; i++) SuspendThread(th[i]);
    memset(buf, 0, sizeof buf); ed_put(buf, sizeof buf); MEMORY_BASIC_INFORMATION m; memset(&m, 0, sizeof m);
    for (u64 a = 0x10000; a < 0xFFFF0000ull; a += 0x10000) {
        int any = 0;
        for (u64 p = a; p < a + 0x10000; ) {
            VirtualQuery(vm_base + p, &m, sizeof m); const u64 end0 = (u64)((u8*)m.BaseAddress - vm_base) + m.RegionSize, end = end0 < a + 0x10000 ? end0 : a + 0x10000; const int ok = m.State == MEM_COMMIT && !(m.Protect & (PAGE_NOACCESS | PAGE_GUARD));
            if (ok) memcpy(buf + (p - a), vm_base + p, (size_t)(end - p)); else memset(buf + (p - a), 0, (size_t)(end - p));
            any |= ok; if (!ok && p == a && end0 > a + 0x10000) { a = (end0 & ~0xFFFFull) - 0x10000; any = 0; break; }
            p = end;
        }
        if (!any) continue;
        const u64* q = (const u64*)buf; u32 i = 0; while (i < 0x2000u && !q[i]) i++; if (i == 0x2000u) continue;
        ed_put(buf, 0x10000); list[n++] = (u32)(a >> 16);
    }
    for (u32 i = 0; i < nt; i++) { ResumeThread(th[i]); CloseHandle(th[i]); }
    ed_put(list, n * 4u); u32 h[8] = {0}; memcpy(h, "PPUSNAP1", 8); h[2] = n; h[5] = rsx_upscale_frame_argument(); h[6] = 0x4C495645u;      /* "EVIL": +20 is the number of the frame that was just shown */
    LARGE_INTEGER z; z.QuadPart = 0; SetFilePointerEx(ed_h, z, 0, FILE_BEGIN); ed_put(h, sizeof h); CloseHandle(ed_h);
    fprintf(stderr, "[evil2] %s: %u MB, frame %u\n", path, n >> 4, h[5]); return 1;
}
static int ed_asked(const char* what, char* name, size_t cap)
{
    char fn[MAX_PATH * 2]; snprintf(fn, sizeof fn, "%s\\%s", g_ed.dir, what); if (GetFileAttributesA(fn) == INVALID_FILE_ATTRIBUTES) return 0;
    FILE* f = fopen(fn, "rb"); size_t n = f ? fread(name, 1, cap - 1, f) : 0; if (f) fclose(f); while (n && (u8)name[n - 1] <= ' ') n--; name[n] = 0; if (!n) return 0;      /* still being written */ DeleteFileA(fn); return 1;
}
/* once a present, before the frame's last submit */
static void ed_frame(void)
{
    if (!g_ed.init) { g_ed.init = 1; g_ed.dir = getenv("LD_EVIL_DUMP"); if (g_ed.dir && !*g_ed.dir) g_ed.dir = NULL; }
    if (g_ed.on) { if (g_ed.n) ed_write(); g_ed.on = 0; }
    if (g_ed.want) { g_ed.want = 0; g_ed.on = 1; return; }
    if (!g_ed.dir) return;
    char name[128];
    if (ed_asked("snap", name, sizeof name)) { char p[MAX_PATH * 2]; snprintf(p, sizeof p, "%s\\%s.scene", g_ed.dir, name); if (!ed_memory(p)) fprintf(stderr, "[evil2] cannot write %s\n", p); }
    if (ed_asked("go", name, sizeof name)) { snprintf(g_ed.to, sizeof g_ed.to, "%s\\%s", g_ed.dir, name); CreateDirectoryA(g_ed.to, NULL); g_ed.on = 1; }
}
/* The bench: the card's ms a frame by pass since the last call (LD_GPU_PASSES; fewer than 300 frames), dearest first. f NULL: only begin anew. */
void rsx_live_draw_evil_times(FILE* f, const char* name)
{
    static const char* const stage[8] = { "copies at GBUF", "copies at SUN", "copies at RESOLVE", "copies at OPAQUE", "copies at SCENE", "", "", "" };
    const double n = g_gp.frames ? (double)g_gp.frames : 1.0; double evil = 0, evil_l = 0, least = 0;
    if (f && g_gp.frames) {
        for (u32 k = 0; k < g_gp.n_sum; k++) least += g_gp.sum[k].least;
        for (u32 k = 0; k < g_gp.n_sum; k++) if (g_gp.sum[k].tag >= 0xE00000F0u && g_gp.sum[k].tag < 0xE0020000u && g_gp.sum[k].tag != 0xE00000FFu) { evil += g_gp.sum[k].ms / n; evil_l += g_gp.sum[k].least; }
        fprintf(f, "%s: %.3f ms a frame, of it Evil HD's own passes %.3f (the quickest of each pass added up: what counts while other programs use the card) | mean %.3f, longest %.3f, own %.3f (%u frames)\n   quickest    mean  (longest)  times\n", name, least, evil_l, g_gp.all / n, g_gp.all_worst, evil, g_gp.frames);
        for (u32 r = 0; r < g_gp.n_sum; r++) {
            u32 b = 0; for (u32 k = 1; k < g_gp.n_sum; k++) if (g_gp.sum[k].least > g_gp.sum[b].least) b = k;
            const u32 t = g_gp.sum[b].tag; const double ms = g_gp.sum[b].ms / n; const double le = g_gp.sum[b].least; g_gp.sum[b].least = -1.0; if (le < 0.002) break;
            fprintf(f, "  %8.3f %8.3f (%.3f) %4ux ", le, ms, g_gp.sum[b].worst, (g_gp.sum[b].n + g_gp.frames / 2u) / g_gp.frames);
            if (t >= 0xE0000100u && t < 0xE0020000u) { const char* w = "?"; for (u32 i = 0; i < g_ev.n_name; i++) if (g_ev.name[i].tag == t) w = g_ev.name[i].say; fprintf(f, "evil: %s\n", w); }
            else if (t >= 0xE00000F0u && t < 0xE00000F8u) fprintf(f, "evil: %s\n", stage[t & 7u]);
            else if (t == 0xE00000F8u) fprintf(f, "evil: back to the title\n");
            else if ((t >> 28) == 0xEu) fprintf(f, "finish %s\n", (t & 0xFFFu) < TMFX_NPSO ? g_tmfx_entry[t & 0xFFFu] : "to the screen");
            else fprintf(f, "%s%07X%s%s\n", (t >> 28) == 0xDu ? "program " : "into ", t & 0x0FFFFFF0u, t & 1u ? " blended" : "", t & 2u ? " depth written" : "");
        }
        fflush(f);
    }
    g_gp.n_sum = 0; g_gp.frames = 0; g_gp.all = g_gp.all_worst = 0.0;
}
/* the bench asks: the next frame's pictures into `dir` */
void rsx_live_draw_evil_dump(const char* dir) { snprintf(g_ed.to, sizeof g_ed.to, "%s", dir); CreateDirectoryA(dir, NULL); g_ed.want = 1; }
#endif
