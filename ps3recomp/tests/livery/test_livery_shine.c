// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs in the renderer (Windows, D3D12): a whole car with a design, by the title's own paint program, as in a match or in the menus. The four pictures that the
 * program writes are kept, to be laid beside those of the paint shop.
 *   test_livery_shine <car.scn> <body.fp | menu.fp> <views.txt> <folder for the pictures> <colour.dds> <finish.dds> [...]
 * views.txt, one picture a line:  name design yaw pitch distance      (design: 0 = none, 1.. = the pairs of the command line; a line of its own "off" = from here on without their finish)
 * A picture <name>.0 .. .3: width, height, then RGBA. Car, program and rooms are of the player's own disc (our notes), none of them is here; menu2.bc3, menu3.bc3: beside the program.
 * SUN=r,g,b: the level's sun colour (levels/<level>.ltn), without it that of the suburbs.
 * A fragment program that has "menu" in its name is the menus' one. Built like test_livery_live; its window is never shown.
 */
#include "rsx_live_draw.c"
#include "live_draw_test_harness.h"
#include "rsx_livery.h"
enum { LOCAL = 240 << 20, MAIN = 1 << 20, W = 1600, H = 900, RT = 0x100000, RTS = 0x600000, ZB = RT + 4 * RTS };
typedef struct { int kind, color, normal, scratch, mask, sheet; float P, L, R, n, k, spare[5]; } mat;
typedef struct { u32 first, count, mat, flags; } part;
static const u8* mem(void* user, u32 loc, u32 off, u32 n) { (void)user; return (u64)off + n > (loc ? MAIN : LOCAL) ? NULL : (loc ? ldh_main : ldh_local) + off; }
static u32 top = ZB + RTS; static u32 room(u32 n) { const u32 at = top; top = (top + n + 255u) & ~255u; if (top > LOCAL) { printf("too little memory\n"); exit(2); } return at; }
static u8* whole(const char* p, u32* n) { FILE* f = fopen(p, "rb"); if (!f) { printf("cannot read %s\n", p); exit(2); } fseek(f, 0, SEEK_END); *n = (u32)ftell(f); fseek(f, 0, SEEK_SET); u8* b = malloc(*n + 1u); fread(b, 1, *n, f); b[*n] = 0; fclose(f); return b; }
static void be(u8* p, u32 v) { p[0] = (u8)(v >> 24); p[1] = (u8)(v >> 16); p[2] = (u8)(v >> 8); p[3] = (u8)v; }
static void bef(u8* p, float f) { u32 v; memcpy(&v, &f, 4); be(p, v); }
static void fpc(u8* p, const float* f) { for (int i = 0; i < 4; i++) { u32 v; memcpy(&v, f + i, 4); p[4 * i] = (u8)(v >> 8); p[4 * i + 1] = (u8)v; p[4 * i + 2] = (u8)(v >> 24); p[4 * i + 3] = (u8)(v >> 16); } }
typedef struct { u32 at, fmt, w, h, mips; } pic;
static void unit(u32 u, const pic* t, int cube, int srgb)
{
    const u32 d = u * 32u, s = u * 4u; ldh_m(NV4097_SET_TEXTURE_OFFSET + d, t->at); ldh_m(NV4097_SET_TEXTURE_FORMAT + d, 1u | (cube ? 4u : 0u) | 2u << 4 | t->fmt << 8 | t->mips << 16);
    ldh_m(NV4097_SET_TEXTURE_ADDRESS + d, (cube ? 3u | 3u << 8 | 3u << 16 : 1u | 1u << 8 | 1u << 16) | (srgb ? 7u << 20 : 0u)); ldh_m(NV4097_SET_TEXTURE_CONTROL0 + d, 0x80000000u | (t->mips - 1u) << 8 << 7 | (cube ? 0u : 3u << 4));
    ldh_m(NV4097_SET_TEXTURE_CONTROL1 + d, 0xAAE4u); ldh_m(NV4097_SET_TEXTURE_CONTROL3 + s, t->w * 4u | 1u << 20); ldh_m(NV4097_SET_TEXTURE_FILTER + d, 6u << 16 | 2u << 24 | 1u << 13); ldh_m(NV4097_SET_TEXTURE_IMAGE_RECT + d, t->w << 16 | t->h); ldh_m(NV4097_SET_TEXTURE_BORDER_COLOR + d, 0);
}
static void keep(const char* dir, const char* name, int k)
{
    ID3D12Resource* rb = NULL; const u32 pitch = (W * 4u + 255u) & ~255u; surface_t* s = NULL; for (u32 i = 0; i < g.n_surfaces; i++) if (g.surfaces[i].tex && !g.surfaces[i].location && g.surfaces[i].offset == (u32)(RT + k * RTS)) s = &g.surfaces[i];
    if (!s || s->w != W || s->h != H) { ldh_check("the picture is there", 0); exit(1); }
    D3D12_HEAP_PROPERTIES hp = {0}; hp.Type = D3D12_HEAP_TYPE_READBACK; D3D12_RESOURCE_DESC bd = {0}; bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER; bd.Width = (UINT64)pitch * H; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1; bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
    g.dev->lpVtbl->CreateCommittedResource(g.dev, &hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void**)&rb);
    D3D12_RESOURCE_BARRIER b = {0}; b.Transition.pResource = s->tex; b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES; b.Transition.StateBefore = D3D12_RESOURCE_STATE_RENDER_TARGET; b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE; g.list->lpVtbl->ResourceBarrier(g.list, 1, &b);
    D3D12_TEXTURE_COPY_LOCATION from = {0}, to = {0}; from.pResource = s->tex; to.pResource = rb; to.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT; to.PlacedFootprint.Footprint.Format = s->fmt; to.PlacedFootprint.Footprint.Width = W; to.PlacedFootprint.Footprint.Height = H; to.PlacedFootprint.Footprint.Depth = 1; to.PlacedFootprint.Footprint.RowPitch = pitch;
    g.list->lpVtbl->CopyTextureRegion(g.list, &to, 0, 0, 0, &from, NULL); b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE; b.Transition.StateAfter = D3D12_RESOURCE_STATE_RENDER_TARGET; g.list->lpVtbl->ResourceBarrier(g.list, 1, &b); ld_flush(LD_FLUSH_READBACK);
    u8* px = NULL; if (FAILED(rb->lpVtbl->Map(rb, 0, NULL, (void**)&px))) { ldh_check("the picture can be read", 0); exit(1); }
    char p[MAX_PATH]; snprintf(p, sizeof p, "%s\\%s.%d", dir, name, k); FILE* f = fopen(p, "wb"); const u32 wh[2] = { W, H }; fwrite(wh, 4, 2, f); for (u32 y = 0; y < H; y++) fwrite(px + (size_t)y * pitch, 1, W * 4, f); fclose(f); rb->lpVtbl->Unmap(rb, 0, NULL); rb->lpVtbl->Release(rb);
}
int main(int argc, char** argv)
{
    if (argc < 7) return 2; setvbuf(stdout, NULL, _IONBF, 0); _putenv("RSX_LIVE_DRAW=1"); _putenv("PS3RECOMP_VM_WRITE_WATCH=1"); _putenv("RSX_NO_SHADER_DISK_CACHE=1");
    vm_base = (u8*)VirtualAlloc(NULL, 0x100010000ull, MEM_RESERVE, PAGE_NOACCESS); ldh_local = (u8*)VirtualAlloc(vm_base + 0xC0000000u, LOCAL, MEM_COMMIT, PAGE_READWRITE); ldh_main = (u8*)VirtualAlloc(vm_base + 0x40000000u, MAIN, MEM_COMMIT, PAGE_READWRITE); if (!ldh_local || !ldh_main) return 2;
    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "livery_shine"; wc.hInstance = GetModuleHandleA(NULL); RegisterClassA(&wc); const HWND win = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "livery_shine", "", WS_POPUP, -6000, 0, 640, 360, NULL, NULL, wc.hInstance, NULL);
    if (!vm_watch_enable() || rsx_live_draw_init(win, W, H, mem, NULL) != 0) { printf("the renderer did not start\n"); return 2; }
    u32 n; const u8 *const file = whole(argv[1], &n), *q = file; const u32* const h = (const u32*)q; const u32 nv = h[1], ni = h[2], nd = h[3], nm = h[4], nt = h[5]; q += 48; const float* const vx = (const float*)q; q += nv * 72; const u32* const ix = (const u32*)q; q += ni * 4;
    const part* const dr = (const part*)q; q += nd * 16; const mat* const mt = (const mat*)q; q += nm * 64; pic tex[64], cube, none, flat, rooms[2]; const int menu = strstr(strrchr(argv[2], '\\') ? strrchr(argv[2], '\\') : argv[2], "menu") != NULL;
    for (u32 i = 0; i < nt; i++) { const u32* const t = (const u32*)q; q += 24; tex[i].at = room(t[5]); tex[i].fmt = t[0] == 5 ? 0x88u : 0x86u; tex[i].w = t[1]; tex[i].h = t[2]; tex[i].mips = t[3]; memcpy(ldh_local + tex[i].at, q, t[5]); q += t[5]; }
    cube.at = room(h[8] * 6); cube.fmt = 0x88; cube.w = cube.h = h[6]; cube.mips = h[7]; memcpy(ldh_local + cube.at, q, h[8] * 6);
    none.at = room(64); none.fmt = 0x85; none.w = none.h = 4; none.mips = 1; flat = none; flat.at = room(64); for (u32 i = 0; i < 16; i++) be(ldh_local + flat.at + 4 * i, 0x808080FFu | 0x80000000u); for (u32 i = 0; i < 16; i++) be(ldh_local + flat.at + 4 * i, 0x808080FFu);      /* ARGB: x in alpha, y in green, z in blue */
    if (menu) for (int i = 0; i < 2; i++) { char p[MAX_PATH]; snprintf(p, sizeof p, "%s", argv[2]); snprintf(strrchr(p, '\\') + 1, 20, "menu%d.bc3", i + 2); u8* b = whole(p, &n); rooms[i].at = room(n); rooms[i].fmt = 0x88; rooms[i].w = rooms[i].h = 256; rooms[i].mips = 1; memcpy(ldh_local + rooms[i].at, b, n); free(b); }
    /* one copy of the program for every material, the material's numbers in it as the title writes them */
    u8* const uc = whole(argv[2], &n); u32 co[64]; const int nc = rsx_fp_constant_offsets(uc, n, co, 64); if (nc != (menu ? 20 : 21)) { printf("%d constants in the program\n", nc); return 2; } u32 fp[64];
    float sun[4] = { 2.39f, 1.89f, 1.21f }; if (getenv("SUN")) sscanf(getenv("SUN"), "%f,%f,%f", sun, sun + 1, sun + 2);
    for (u32 i = 0; i < nm; i++) { const mat m = mt[i]; const float sg[21][4] = {{1}, {m.n}, {m.k}, {1}, {4, 1}, {10}, {0, 1}, {m.P}, {4}, {0}, {m.R}, {1}, {0.2f}, {sun[0], sun[1], sun[2]}, {0.05f}, {0.1f}, {m.L}, {-0.5f}, {1.732f}, {255}, {1 / 255.f}},
        mg[20][4] = {{0}, {0.1f}, {0.1f}, {0, 1}, {1}, {1}, {1}, {m.n}, {0.65f}, {9}, {m.k}, {0, 0.799805f, 1}, {m.P}, {m.L}, {0.1f}, {0.05f}, {1.732f}, {255}, {-0.5f}, {1 / 255.f}}; memcpy(ldh_local + (fp[i] = room(n)), uc, n); for (int c = 0; c < nc; c++) fpc(ldh_local + fp[i] + co[c], menu ? mg[c] : sg[c]); }
    const u32 ib = room(ni * 4); u32 vb; for (u32 i = 0; i < ni; i++) be(ldh_local + ib + 4 * i, ix[i]);
    static const u8 attr[8] = { 0, 3, 8, 9, 10, 11, 12, 13 }, outs[2][8] = { { 0, 1, 7, 8, 9, 10, 12, 13 }, { 0, 1, 7, 8, 9, 10, 11, 13 } }; u8 vp[128]; for (int i = 0; i < 8; i++) rsx_test_vp_mov_out(vp + 16 * i, attr[i], RSX_TEST_VP_SWZ_IDENT, outs[menu][i], i == 7);
    ldh_m(NV4097_SET_TRANSFORM_PROGRAM_LOAD, 0); for (u32 k = 0; k < sizeof vp / 4u; k++) ldh_m(NV4097_SET_TRANSFORM_PROGRAM + (k & 3u) * 4u + (k >> 2 & 7u) * 16u, vp[4 * k] | (u32)vp[4 * k + 1] << 8 | (u32)vp[4 * k + 2] << 16 | (u32)vp[4 * k + 3] << 24); ldh_m(NV4097_SET_TRANSFORM_PROGRAM_START, 0);
    static const float look[16] = { 1, 1, 900, 1, 0, 0, 0, 0, .2f }; for (int i = 5; i + 1 < argc; i += 2) rsx_live_draw_livery_load((u32)(i - 3) / 2u, argv[i], argv[i + 1], look);
    int car_tex = -1; for (u32 i = 0; i < nd; i++) if (mt[dr[i].mat].sheet && mt[dr[i].mat].kind != 5) car_tex = mt[dr[i].mat].color; u32 bytes = 0; { const pic* t = &tex[car_tex]; for (u32 l = 0; l < t->mips; l++) { const u32 b = ((t->w >> l ? t->w >> l : 1u) + 3u) / 4u; bytes += b * b * 16u; } }
    const u32 mark = rsx_live_draw_livery_stamp(ldh_local + tex[car_tex].at, bytes, 0, 1, 0); ldh_check("the car's picture has its number", mark != 0);
    int off = 0; u32 len; for (char *v = (char*)whole(argv[3], &len), *l = strtok(v, "\r\n"); l; l = strtok(NULL, "\r\n")) {
        char name[64]; int design; float yaw, pitch, dist; if (!strcmp(l, "off")) { off = 1; continue; } if (sscanf(l, "%63s %d %f %f %f", name, &design, &yaw, &pitch, &dist) != 5) continue;
        const float ya = yaw * .0174533f, pi = pitch * .0174533f, dv[3] = { cosf(pi) * sinf(ya), cosf(pi) * cosf(ya), sinf(pi) }, eye[3] = { dv[0] * dist, dv[1] * dist, .4f + dv[2] * dist }, z[3] = { -dv[0], -dv[1], -dv[2] }, ln = sqrtf(z[0] * z[0] + z[1] * z[1]), x[3] = { z[1] / ln, -z[0] / ln, 0 }, y[3] = { x[1] * z[2], -x[0] * z[2], x[0] * z[1] - x[1] * z[0] }, f = 1 / tanf(32 * .0087266f);
        vb = room(nv * 128); for (u32 a = 0; a < 8; a++) { ldh_m(NV4097_SET_VERTEX_DATA_ARRAY_OFFSET + attr[a] * 4u, vb + a * 16u); ldh_m(NV4097_SET_VERTEX_DATA_ARRAY_FORMAT + attr[a] * 4u, 2u | 4u << 4 | 128u << 8); }
        u8* const o = ldh_local + vb; for (u32 i = 0; i < nv; i++) {      /* the lab's vsCar and vsMenu */
            const float *const a = vx + 18 * i, *const N = a + 3, *const T = a + 6, d[3] = { a[0] - eye[0], a[1] - eye[1], a[2] - eye[2] }, zz = d[0] * z[0] + d[1] * z[1] + d[2] * z[2], s = T[3] > 0 ? 1.f : -1.f, nn = 1 / sqrtf(N[0] * N[0] + N[1] * N[1] + N[2] * N[2]), tn = 1 / sqrtf(T[0] * T[0] + T[1] * T[1] + T[2] * T[2]), b = s * nn * tn;
            const float P[4] = { (d[0] * x[0] + d[1] * x[1] + d[2] * x[2]) * f * H / W, (d[0] * y[0] + d[1] * y[1] + d[2] * y[2]) * f, (zz - .1f) * 400 / 399.9f, zz }, B[4] = { (N[1] * T[2] - N[2] * T[1]) * b, (N[2] * T[0] - N[0] * T[2]) * b, (N[0] * T[1] - N[1] * T[0]) * b, 0 }, V[4] = { d[0], d[1], d[2], 0 }, N4[4] = { N[0], N[1], N[2], 0 }, T4[4] = { T[0], T[1], T[2], 0 };
            const float C[4] = { .15f, a[16], 0, a[17] }, U[4] = { a[10], a[11], a[1] * .1f, a[2] * .2f }, G[4] = { a[0] * .1f, a[1] * .1f, 0, 0 }, zero[4] = { 0 }; const float* const w[2][8] = { { P, a + 14, a + 10, N4, T4, B, V, zero }, { P, C, U, G, N4, T4, B, V } };
            for (int k = 0; k < 8; k++) for (int c = 0; c < 4; c++) bef(o + 128u * i + 16u * k + 4u * c, w[menu][k][c]);
        }
        rsx_live_draw_livery_bind(0, 1, (u32)design); int new_form = 0, body = 0;
        for (int turn = 0, still = 0; turn < 3000 && still < 3; turn++) {      /* until the design is there and its pipelines are */
            ldh_surface(8u | 2u << 5 | 1u << 8, RT, W * 4, ZB, W * 4, W, H); ldh_m(NV4097_SET_CONTEXT_DMA_COLOR_B, CELL_GCM_CONTEXT_DMA_MEMORY_FRAME_BUFFER); ldh_m(0x1B4, CELL_GCM_CONTEXT_DMA_MEMORY_FRAME_BUFFER); ldh_m(0x1B8, CELL_GCM_CONTEXT_DMA_MEMORY_FRAME_BUFFER);
            ldh_m(NV4097_SET_SURFACE_COLOR_BOFFSET, RT + RTS); ldh_m(NV4097_SET_SURFACE_COLOR_COFFSET, RT + 2 * RTS); ldh_m(NV4097_SET_SURFACE_COLOR_DOFFSET, RT + 3 * RTS); ldh_m(NV4097_SET_SURFACE_PITCH_B, W * 4); ldh_m(NV4097_SET_SURFACE_PITCH_C, W * 4); ldh_m(NV4097_SET_SURFACE_PITCH_D, W * 4); ldh_m(NV4097_SET_SURFACE_COLOR_TARGET, 0x1F);
            ldh_mf(0x0A28, 0.f); ldh_mf(0x0A38, 1.f); ldh_m(NV4097_SET_COLOR_MASK, 0x01010101u); ldh_m(NV4097_SET_COLOR_CLEAR_VALUE, 0); ldh_m(NV4097_SET_ZSTENCIL_CLEAR_VALUE, 0xFFFFFF00u); for (u32 k = 4; k-- > 0;) { ldh_m(NV4097_SET_SURFACE_COLOR_TARGET, 1); ldh_m(NV4097_SET_SURFACE_COLOR_AOFFSET, RT + k * RTS); ldh_m(NV4097_CLEAR_SURFACE, k ? 0xF0 : 0xF3); } ldh_m(NV4097_SET_SURFACE_COLOR_TARGET, 0x1F);
            ldh_m(NV4097_SET_CULL_FACE_ENABLE, 1); ldh_m(NV4097_SET_CULL_FACE, 0x0405); ldh_m(NV4097_SET_FRONT_FACE, 0x0901); ldh_m(NV4097_SET_DEPTH_TEST_ENABLE, 1); ldh_m(NV4097_SET_DEPTH_FUNC, 0x0203); ldh_m(NV4097_SET_DEPTH_MASK, 1); ldh_m(NV4097_SET_SHADER_CONTROL, 0); ldh_m(0x1FEC, 1u); /* the title writes sRGB */
            ldh_m(NV4097_SET_INDEX_ARRAY_ADDRESS, ib); ldh_m(NV4097_SET_INDEX_ARRAY_DMA, 0); new_form = body = 0; const unsigned long long lost = g_ld_stats.group_drop_pso;
            for (u32 i = 0; i < nd; i++) {
                const mat* const m = &mt[dr[i].mat]; const int paint = m->sheet && m->kind != 5 && m->kind != 3; /* 3: the windows, another program of the title */ unit(0, m->color >= 0 ? &tex[m->color] : &none, 0, 1); unit(1, m->normal >= 0 ? &tex[m->normal] : &flat, 0, 0);
                if (menu) { unit(2, &rooms[0], 0, 1); unit(3, &rooms[1], 0, 1); } else { unit(2, m->scratch >= 0 ? &tex[m->scratch] : &none, 0, 1); unit(3, &cube, 1, 1); }
                ldh_m(NV4097_SET_SHADER_PROGRAM, fp[dr[i].mat] | 1u); ldh_m(NV4097_SET_BEGIN_END, 5u); for (u32 k = 0; k < dr[i].count; k += 255u) ldh_m(NV4097_DRAW_INDEX_ARRAY, ((dr[i].count - k < 255u ? dr[i].count - k : 255u) - 1u) << 24 | (dr[i].first + k)); ldh_m(NV4097_SET_BEGIN_END, 0);
                if (paint) { body++; new_form += g_ld_livery != 0; }
            }
            if (turn < 3 || (design && rsx_live_draw_livery_state((u32)design) != 2) || g_ld_stats.group_drop_pso != lost || (design && !off && new_form != body)) { still = 0; Sleep(2); } else still++;
            if (still == 3) for (int k = 0; k < 4; k++) keep(argv[4], name, k);
            rsx_live_draw_present(0);
        }
        char say[160]; snprintf(say, sizeof say, "%s: %d parts of the car in its paint, %d with the design's finish", name, body, new_form); ldh_check(say, body && new_form == (design && !off ? body : 0));
    }
    rsx_live_draw_flush(); ldh_check("the card is well", g.ready && SUCCEEDED(g.dev->lpVtbl->GetDeviceRemovedReason(g.dev))); rsx_live_draw_shutdown(); DestroyWindow(win); return ldh_done("test_livery_shine");
}
