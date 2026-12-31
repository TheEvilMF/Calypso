// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * ps3recomp - players' own paint jobs in the renderer (Windows, D3D12): two cars of one car file beside each other, each with its own design.
 *   test_livery_live <folder for its files and pictures>          and then
 *   LD_OPT_OFF=16 test_livery_live <folder>       the same where every texture is hashed: then a number alone does not even bring a new upload
 *   test_livery_live <the same folder> off                        the same steps with LD_LIVERY=0: the factory paint, whatever is asked, and the same picture as in the first run
 * The cars' pictures lie in the title's memory with the write watch on them, as in a running title.
 * Built like the other live-draw tests (libs/video/tests/live_draw_test_harness.h) plus libs/video/rsx_livery.c; its window is never shown.
 */
#include "rsx_live_draw.c"
#include "live_draw_test_harness.h"
#include "rsx_livery.h"

enum { LOCAL = 32 << 20, MAIN = 1 << 20, CAR = 0x155570, W = 640, H = 128, COL = 128, SIDE = 2048, FIN = 512, TARGET = 0x20000, A = 0x400000, B = 0x600000, C = 0x800000, NEW1 = 0xA00000, NEW2 = 0xC00000, SMALL = 0xE00000, WHOLE = 0x4000, NEAR_ = 0x4400, FP = 0x1000 };
static const u8* mem(void* user, u32 loc, u32 off, u32 n) { (void)user; return (u64)off + n > (loc ? MAIN : LOCAL) ? NULL : (loc ? ldh_main : ldh_local) + off; }
static char dir[MAX_PATH]; static u8 factory[W * H * 3], now[W * H * 3];

/* ---- a design: level 0 a chequer of blocks (4 texels), every further level one plain colour ---- */
typedef struct { u8 r, g, b; } rgb;
static void bits(u8* p, int* at, u32 v, int n) { for (int i = 0; i < n; i++, ++*at) if (v >> i & 1) p[*at >> 3] |= (u8)(1 << (*at & 7)); }
static void bc7(u8* p, rgb c) { int at = 0; memset(p, 0, 16); bits(p, &at, 0x40, 7); for (int k = 0; k < 3; k++) { const u32 v = (k == 0 ? c.r : k == 1 ? c.g : c.b) >> 1; bits(p, &at, v, 7); bits(p, &at, v, 7); } bits(p, &at, 127, 7); bits(p, &at, 127, 7); bits(p, &at, 3, 2); }      /* mode 6, both ends the same */
static rgb level(int design, int m) { rgb c = { (u8)(20 * m + 1), (u8)(design * 90 + 1), (u8)(255 - 20 * m) }; return c; }
static rgb chequer(int design, u32 x, u32 y) { rgb a = { 255, 1, (u8)(design * 100 + 1) }, b = { 1, 255, (u8)(design * 100 + 1) }; return (x + y) & 1 ? a : b; }
static u8* design_bytes(int design, u32 w, u32* n)
{
    u32 t = 0; for (u32 s = w;; s >>= 1) { t += ((s + 3) / 4) * ((s + 3) / 4) * 16; if (s == 1) break; } u8 *o = (u8*)malloc(t * 2), *p = o; *n = t * 2;
    for (int sheet = 0; sheet < 2; sheet++) { int m = 0; for (u32 s = w;; s >>= 1, m++) { const u32 k = (s + 3) / 4; for (u32 y = 0; y < k; y++) for (u32 x = 0; x < k; x++, p += 16) bc7(p, sheet ? level(9, 0) : m ? level(design, m) : chequer(design, x, y)); if (s == 1) break; } } return o;
}
static void write_dds(const char* path, const u8* d, u32 n, u32 w) { u32 h[37] = {0}, m = 0; while (w >> m) m++; memcpy(h, "DDS ", 4); h[1] = 124; h[2] = 0xA1007; h[3] = h[4] = w; h[7] = m; h[19] = 32; h[20] = 4; memcpy(h + 21, "DX10", 4); h[32] = 98; h[33] = 3; h[35] = 2; FILE* f = fopen(path, "wb"); if (!f) exit(3); fwrite(h, 1, 148, f); fwrite(d, 1, n, f); fclose(f); }

/* ---- a car's picture as the title leaves it: DXT5, 1024 with 11 levels; its two smallest levels red and green ---- */
static void paint(u32 off, u32 side, u32 seed)
{
    u8* p = ldh_local + off; for (u32 s = side;; s >>= 1) { const u32 k = (s + 3) / 4; for (u32 i = 0; i < k * k; i++, p += 16) { seed = seed * 1664525u + 1013904223u; const u16 c = s > 2 ? (u16)((seed >> 16) & 0x7BEFu) : s == 2 ? 0xF800 : 0x07E0; memset(p, 255, 2); memset(p + 2, 0, 6); memcpy(p + 8, &c, 2); memcpy(p + 10, &c, 2); memset(p + 12, 0, 4); } if (s == 1) break; }
}
static void quad(u32 vtx) { static const u32 at[3] = { 0, 3, 8 }; for (u32 a = 0; a < 3; a++) ldh_m(NV4097_SET_VERTEX_DATA_ARRAY_OFFSET + at[a] * 4, 0x80000000u | (vtx + a * 16u)); }
static void car(u32 off, u32 side)
{
    u32 mips = 0; while (side >> mips) mips++;
    ldh_m(NV4097_SET_TEXTURE_OFFSET, off); ldh_m(NV4097_SET_TEXTURE_FORMAT, 1u | (2u << 4) | (0x88u << 8) | (mips << 16)); ldh_m(NV4097_SET_TEXTURE_ADDRESS, 1u | (1u << 8) | (1u << 16)); ldh_m(NV4097_SET_TEXTURE_CONTROL0, 0x80000000u | (((mips - 1u) << 8) << 7));
    ldh_m(NV4097_SET_TEXTURE_CONTROL1, 0xAAE4u); ldh_m(NV4097_SET_TEXTURE_CONTROL3, side * 4u); ldh_m(NV4097_SET_TEXTURE_FILTER, (6u << 16) | (2u << 24) | (1u << 13)); ldh_m(NV4097_SET_TEXTURE_IMAGE_RECT, (side << 16) | side); ldh_m(NV4097_SET_TEXTURE_BORDER_COLOR, 0u);
}
static void place(u32 x, u32 n) { ldh_mf(0x0A20, (float)x + (float)n * .5f); ldh_mf(0x0A24, (float)n * .5f); ldh_mf(0x0A30, (float)n * .5f); ldh_mf(0x0A34, (float)n * -.5f); }      /* a square of n pixels at x */
static void draw(void) { ldh_draw(FP, 0x40, 0, 0, 0x207); }
/* one frame: car A, car B, car C, car A so close that a texel of a 2048 picture is a pixel, and that once more (the renderer remembers a draw's textures) */
static void frame(u8* out)
{
    ldh_surface(8u | (1u << 8), TARGET, W * 4, 0x200000, 64, W, H); static const u32 of[5] = { A, B, C, A, A };
    for (u32 k = 0; k < 5; k++) { place(k * COL, COL); car(of[k], 1024); quad(k < 3 ? WHOLE : NEAR_); draw(); }
    if (out) { char p[MAX_PATH + 20]; u32 w = 0, h = 0; snprintf(p, sizeof p, "%s\\live.ppm", dir); if (ldh_read_rgb(TARGET, p, out, W, H, &w, &h) || w != W || h != H) { ldh_check("reads the picture back", 0); exit(1); } }
    rsx_live_draw_present(0);
}
static int is(const u8* s, u32 col, rgb c) { for (u32 y = 0; y < H; y++) for (u32 x = 0; x < COL; x++) { const u8* p = s + (y * W + col * COL + x) * 3; if (abs(p[0] - c.r) > 1 || abs(p[1] - c.g) > 1 || abs(p[2] - c.b) > 1) { printf("       column %u, %u %u: %u %u %u instead of %u %u %u\n", col, x, y, p[0], p[1], p[2], c.r, c.g, c.b); return 0; } } return 1; }
static int sharp(const u8* s, u32 col, int d) { for (u32 y = 0; y < H; y++) for (u32 x = 0; x < COL; x++) { const u8* p = s + (y * W + col * COL + x) * 3; const rgb c = chequer(d, x / 4, y / 4); if (abs(p[0] - c.r) > 2 || abs(p[1] - c.g) > 2 || abs(p[2] - c.b) > 2) { printf("       column %u, %u %u: %u %u %u instead of %u %u %u\n", col, x, y, p[0], p[1], p[2], c.r, c.g, c.b); return 0; } } return 1; }
static int same(const u8* s, u32 col) { for (u32 y = 0; y < H; y++) if (memcmp(s + (y * W + col * COL) * 3, factory + (y * W + col * COL) * 3, COL * 3)) return 0; return 1; }
static int cars(const u8* s, int a, int b, int c)      /* what each wears: 0 the factory paint, else the design */
{
    return (a ? is(s, 0, level(a, 4)) && sharp(s, 3, a) && sharp(s, 4, a) : same(s, 0) && same(s, 3) && same(s, 4)) && (b ? is(s, 1, level(b, 4)) : same(s, 1)) && (c ? is(s, 2, level(c, 4)) : same(s, 2));
}
static texcache_t* entry(u32 off) { for (u32 i = 0; i < g.n_textures; i++) if (g.textures[i].offset == off && g.textures[i].tex) return &g.textures[i]; return NULL; }
static int until(u32 design, int want) { for (int i = 0; i < 3000 && rsx_live_draw_livery_state(design) != want; i++) { frame(NULL); Sleep(1); } frame(NULL); return rsx_live_draw_livery_state(design) == want; }
static void keep(const char* name, const u8* s) { char p[MAX_PATH + 40]; snprintf(p, sizeof p, "%s\\%s.ppm", dir, name); FILE* f = fopen(p, "wb"); if (f) { fprintf(f, "P6 %d %d 255\n", W, H); fwrite(s, 1, W * H * 3, f); fclose(f); } }

int main(int argc, char** argv)
{
    const int off = argc > 2 && !strcmp(argv[2], "off"); if (argc > 1) snprintf(dir, sizeof dir, "%s", argv[1]); else GetTempPathA(MAX_PATH - 1, dir);
    setvbuf(stdout, NULL, _IONBF, 0); _putenv("RSX_LIVE_DRAW=1"); _putenv("PS3RECOMP_VM_WRITE_WATCH=1"); _putenv("RSX_NO_SHADER_DISK_CACHE=1"); _putenv(off ? "LD_LIVERY=0" : "LD_LIVERY="); _putenv("LD_LIVERY_TEST=");
    vm_base = (u8*)VirtualAlloc(NULL, 0x100010000ull, MEM_RESERVE, PAGE_NOACCESS); ldh_local = (u8*)VirtualAlloc(vm_base + 0xC0000000u, LOCAL, MEM_COMMIT, PAGE_READWRITE); ldh_main = (u8*)VirtualAlloc(vm_base + 0x40000000u, MAIN, MEM_COMMIT, PAGE_READWRITE); if (!ldh_local || !ldh_main) return 2;
    WNDCLASSA wc = {0}; wc.lpfnWndProc = DefWindowProcA; wc.lpszClassName = "livery_live"; wc.hInstance = GetModuleHandleA(NULL); RegisterClassA(&wc); const HWND win = CreateWindowExA(WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "livery_live", "", WS_POPUP, -6000, 0, W, H, NULL, NULL, wc.hInstance, NULL);
    if (!vm_watch_enable() || rsx_live_draw_init(win, W, H, mem, NULL) != 0) { printf("the renderer did not start\n"); return 2; }
    ld_ab_init();      /* LD_OPT_OFF counts from the first texture on */
    ldh_setup_quad(NEAR_, (float)COL / SIDE, (float)COL / SIDE, 0, 0); ldh_setup_quad(WHOLE, 1, 1, 0, 0); rsx_test_fp_tex_r0_tc0(ldh_main + FP, 0);
    u32 nc, nf; char pc[2][MAX_PATH + 20], pf[MAX_PATH + 20]; u8 *c1 = design_bytes(1, SIDE, &nc), *c2 = design_bytes(2, SIDE, &nc), *fin = design_bytes(0, FIN, &nf); snprintf(pc[0], sizeof pc[0], "%s\\live_c.dds", dir); snprintf(pf, sizeof pf, "%s\\live_f.dds", dir); write_dds(pc[0], c1, nc, SIDE); write_dds(pf, fin, nf, FIN);

    paint(A, 1024, 5); paint(B, 1024, 5); paint(C, 1024, 6); frame(NULL); frame(factory); frame(now);
    ldh_check("two cars of one car file look the same, a third is another", !memcmp(factory, factory + COL * 3, COL * 3) && memcmp(factory, factory + 2 * COL * 3, COL * 3)); ldh_check("two frames are the same picture", !memcmp(now, factory, sizeof now));
    texcache_t *const ea = entry(A), *const eb = entry(B); ID3D12Resource *ta = ea->tex, *tb = eb->tex; const u64 h0 = ea->content_hash; const int hashed = h0 != 0; const u32 n0 = g.n_textures;
    vm_watch_stats_t w0, w1; vm_watch_stats(&w0);

    /* the title says which car a picture is of, while the picture is on the card already */
    u8 tail[32]; memcpy(tail, ldh_local + A + CAR - 32, 32);
    const u32 ia = rsx_live_draw_livery_stamp(ldh_local + A, CAR, 0, 9, 0), ib = rsx_live_draw_livery_stamp(ldh_local + B, CAR, 1, 9, 0); vm_watch_stats(&w1); frame(NULL); frame(now);
    if (off) ldh_check("LD_LIVERY=0: nothing is written into the picture", !ia && !ib && !memcmp(tail, ldh_local + A + CAR - 32, 32) && !ea->livery);
    else { ldh_check("two numbers; the write watch saw them come", ia && ib && ia != ib && ea->livery == ia && eb->livery == ib && w1.faults > w0.faults); }
    ldh_check(hashed ? "a number changes nothing: the same hash, no new upload, the same picture" : "a number changes nothing: the same picture", (!hashed || (ea->content_hash == h0 && ea->tex == ta && eb->tex == tb)) && !memcmp(now, factory, sizeof now)); ta = ea->tex; tb = eb->tex;

    /* a design comes, then the other player's */
    rsx_live_draw_livery_bind(0, 9, 1); frame(NULL); frame(now); ldh_check("a design that is not there yet: the factory paint", !memcmp(now, factory, sizeof now));
    rsx_live_draw_livery_load(1, pc[0], pf, NULL); const int r1 = until(1, off ? 0 : 2); frame(now); keep(off ? "live_off" : "live_1", now); ldh_check(off ? "asked for, and nothing happens" : "it comes: car A wears it, down to single texels; car B, of the same car file, and car C do not", r1 && cars(now, off ? 0 : 1, 0, 0));
    rsx_live_draw_livery_load_mem(0x80000001u, SIDE, FIN, 2, c2, nc, fin, nf, NULL); rsx_live_draw_livery_bind(1, 9, 0x80000001u); const int r2 = until(0x80000001u, off ? 0 : 2); frame(now); if (!off) keep("live_2", now); ldh_check(off ? "nor for the other's" : "the other's too: each car wears its own", r2 && cars(now, off ? 0 : 1, off ? 0 : 2, 0));
    ldh_check("for all this no picture was uploaded again", ea->content_hash == h0 && ea->tex == ta && eb->tex == tb && g.n_textures == n0);
    if (!off) {
        rsx_live_draw_livery_bind(0, 9, 0x80000001u); frame(NULL); frame(now); ldh_check("a change of mind: the next frame shows it", cars(now, 2, 2, 0)); rsx_live_draw_livery_bind(0, 9, 1); frame(NULL); frame(now); ldh_check("and back, still without an upload", cars(now, 1, 2, 0) && ea->tex == ta);
        ea->hd = 1; frame(now); ldh_check("a design goes before an Evil HD picture of the same paint", cars(now, 1, 2, 0)); ea->hd = 0;
        vm_watch_stats(&w0); rsx_live_draw_livery_stamp(ldh_local + A, CAR, 0, 9, 1); vm_watch_stats(&w1); ldh_check("said again: nothing is written", w1.faults == w0.faults);
        /* the title composes the car's picture anew: the number is gone until it is said again */
        paint(A, 1024, 5); frame(NULL); frame(now); ldh_check("composed anew: no number, the factory paint", !ea->livery && cars(now, 0, 2, 0)); rsx_live_draw_livery_stamp(ldh_local + A, CAR, 0, 9, 1); frame(NULL); frame(now); ldh_check("said again: the design", cars(now, 1, 2, 0) && (!hashed || ea->tex == ta));
        paint(A, 1024, 77); rsx_live_draw_livery_stamp(ldh_local + A, CAR, 0, 9, 1); frame(NULL); frame(now); ldh_check("another paint and a number at once: the paint is uploaded, the design shows", (!hashed || (ea->tex != ta && ea->content_hash != h0)) && cars(now, 1, 2, 0)); paint(A, 1024, 5); rsx_live_draw_livery_stamp(ldh_local + A, CAR, 0, 9, 1);
        rsx_live_draw_livery_drop(1); frame(NULL); frame(NULL); frame(now); ldh_check("dropped: the factory paint, the car beside it keeps its own", cars(now, 0, 2, 0) && ea->content_hash == h0 && rsx_live_draw_livery_state(1) == 0);
        rsx_live_draw_livery_drop(0x80000001u); frame(NULL); frame(now); ldh_check("both gone: the picture of the beginning", !memcmp(now, factory, sizeof now) && !rsx_livery_live);
    }
    /* pictures that carry a number when the renderer meets them first: their two smallest levels, where the number stands, as the title made them */
    { u8 px[2][64 * H * 3]; paint(NEW1, 1024, 9); paint(NEW2, 1024, 9); paint(SMALL, 512, 9); const u32 id = rsx_live_draw_livery_stamp(ldh_local + NEW2, CAR, 3, 9, 0), is5 = rsx_live_draw_livery_stamp(ldh_local + SMALL, 0x55570, 4, 9, 0);
      for (int k = 0; k < 2; k++) { ldh_surface(8u | (1u << 8), TARGET, W * 4, 0x200000, 64, W, H); ldh_m(NV4097_SET_COLOR_CLEAR_VALUE, 0); ldh_m(NV4097_CLEAR_SURFACE, 0xF0); quad(WHOLE); car(k ? NEW2 : NEW1, 1024); place(0, 2); draw(); place(8, 1); draw(); place(16, 32); draw(); char p[MAX_PATH + 20]; u32 w = 0, h = 0; snprintf(p, sizeof p, "%s\\live.ppm", dir); ldh_read_rgb(TARGET, p, now, W, H, &w, &h); rsx_live_draw_present(0); for (u32 y = 0; y < H; y++) memcpy(px[k] + y * 64 * 3, now + y * W * 3, 64 * 3); }
      car(SMALL, 512); draw(); rsx_live_draw_present(0); ldh_check("met with a number in it: its smallest levels are the title's", !memcmp(px[0], px[1], sizeof px[0]) && px[1][0] > 200 && px[1][1] < 60 && px[1][8 * 3] < 60 && px[1][8 * 3 + 1] > 200 && (off ? !id : id && entry(NEW2)->livery == id && entry(NEW2)->content_hash == entry(NEW1)->content_hash)); ldh_check("a car's picture of 512 too", off ? !is5 : is5 && entry(SMALL)->livery == is5); }
    char fp[MAX_PATH + 40]; snprintf(fp, sizeof fp, "%s\\live_factory.bin", dir);
    if (off) { FILE* f = fopen(fp, "rb"); ldh_check("the same picture as in the first run without a design", f && fread(now, 1, sizeof now, f) == sizeof now && !memcmp(now, factory, sizeof now)); if (f) fclose(f); }
    else { FILE* f = fopen(fp, "wb"); if (f) { fwrite(factory, 1, sizeof factory, f); fclose(f); } }
    rsx_live_draw_flush(); ldh_check("the card is well", g.ready && SUCCEEDED(g.dev->lpVtbl->GetDeviceRemovedReason(g.dev))); rsx_live_draw_shutdown(); DestroyWindow(win); DeleteFileA(pc[0]); DeleteFileA(pf);
    if (off) DeleteFileA(fp);
    return ldh_done(off ? "test_livery_live, LD_LIVERY=0" : "test_livery_live");
}
