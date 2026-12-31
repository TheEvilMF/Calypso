// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* A match somebody watches, as it looks, without the game: the real tm_watch_cam, _director, _draw, _keys over the cars of sim.cpp. The town is drawn as lines (boxes, cars, a grid), over it what the real file gives to the renderer: its layers and its quads.
 * match.exe <seconds> <seed> <folder> <w> <h> <mode 0 to 5> <people that join the picture list: seconds,seconds,...> [key@second ...]: keys as the pad's bits in hex, 1000@12.5 = triangle at 12.5 s; fov=1.2 a wider lens; rules=2 the room's SCORING RULES. */
#define SIM_NO_MAIN
#include "sim.cpp"
#include <map>
#include <mutex>
#include <string>
#include "../../src/tm_newcars.h"
#include "../../src/tm_page_draw.h"
#include "../../../ps3recomp/libs/video/rsx_live_draw.h"
#include "../../../ps3recomp/libs/input/cellPad.h"
static int s_w = 1280, s_h = 720; static std::mutex s_lay_mx; struct Lay { std::vector<uint8_t> px; int w = 0, h = 0, x = 0, y = 0; }; static std::map<int, Lay> s_lay; static std::vector<rsx_tag_quad> s_quads; static std::vector<uint8_t> s_let; static int s_let_w, s_let_h, s_layers, s_most;
extern "C" {
int rsx_live_draw_layer(int l, const void* p, u32 w, u32 h, int x, int y) { std::lock_guard<std::mutex> lk(s_lay_mx); s_layers++; if (!p) { s_lay.erase(l); return 1; } Lay& q = s_lay[l]; q.px.assign((const uint8_t*)p, (const uint8_t*)p + (size_t)w * h * 4); q.w = w; q.h = h; q.x = x; q.y = y; return 1; }
void rsx_live_draw_window_size(u32* w, u32* h) { *w = s_w; *h = s_h; } void rsx_live_draw_tags(u32, const rsx_tag_quad* q, int n, u32) { s_quads.assign(q, q + (n > 0 ? n : 0)); s_most = std::max(s_most, n); }
int rsx_live_draw_tags_letters(const unsigned char* p, u32 w, u32 h, u32) { std::lock_guard<std::mutex> lk(s_lay_mx); s_let.assign(p, p + (size_t)w * h * 2); s_let_w = w; s_let_h = h; return 1; } int rsx_live_draw_tags_lost(void) { return 0; } int rsx_live_draw_tags_open(void) { return 1; }
int cellPad_prompt_kind(void) { const char* e = getenv("WATCH_KIND"); return e ? atoi(e) : 1; } int cellPad_keyboard_player(int) { return 0; } int cellPad_port_kind(uint32_t) { return 1; } int cellPad_key_for(uint16_t, int) { return 0; } const char* cellPad_key_name(int) { return "?"; }
static cellPad_watch_hook_fn s_hook; void cellPad_set_watch_hook(cellPad_watch_hook_fn f) { s_hook = f; }
uint16_t vm_read16(uint64_t a);
}
#undef vm_read16
#undef vm_write16
extern "C" uint16_t vm_read16(uint64_t a) { uint16_t v; memcpy(&v, vm_base + (uint32_t)a, 2); return _byteswap_ushort(v); } extern "C" void vm_write16(uint64_t a, uint16_t v) { v = _byteswap_ushort(v); memcpy(vm_base + (uint32_t)a, &v, 2); }
std::wstring tm_watch_key(const char*) { return L"?"; } int tm_watch_button(const char*) { return 0; }      /* tm_keys_page.cpp: not here */
const TmNewCar* tm_newcar_of(uint32_t) { return nullptr; } double tm_hud_further(void) { return 0; } bool tm_pc_options_is_open(void) { return false; } bool tm_match_menu(void) { return false; } std::string tm_setting(const char*) { return ""; } bool tm_setting_set(const char*, const std::string&) { return true; }
int tm_cage_zone(float box[4], float* left)      /* WATCH_CAGE=x0,x1,y0,y1: ELECTRIC CAGE, the wall that stands now; without it another game */
{
    float b[4]; const char* e = getenv("WATCH_CAGE"); if (!e || sscanf(e, "%f,%f,%f,%f", b, b + 1, b + 2, b + 3) != 4) return -1; if (box) memcpy(box, b, sizeof b); if (left) *left = 30; return 0;
}
bool tm_cage_on() { return tm_cage_zone(nullptr, nullptr) >= 0; }
static std::vector<uint8_t> s_px;
static void mixpx(int x, int y, const float c[3], float a) { if (x < 0 || y < 0 || x >= s_w || y >= s_h) return; uint8_t* d = &s_px[((size_t)y * s_w + x) * 4]; for (int i = 0; i < 3; i++) d[i] = (uint8_t)std::clamp(d[i] * (1 - a) + c[i] * 255 * a, 0.0f, 255.0f); }
static float s_high = 0.42f;
static bool seen(const P3& p, double& x, double& y) { const uint32_t v = 0x20080000u; const auto r = [&](uint32_t o) { return P3{ vm_f32(v + o), vm_f32(v + o + 4), vm_f32(v + o + 8) }; }; const P3 d = p - r(0x310); const double f = dot(d, r(0x2F0)); if (f < 1) return false; x = s_w * 0.5 + dot(d, r(0x2E0)) / (f * s_high) * 0.5625 * s_w * 0.5; y = s_h * 0.5 - dot(d, r(0x300)) / (f * s_high) * s_h * 0.5; return std::fabs(x) < 1e4 && std::fabs(y) < 1e4; }
static void line3(const P3& a, const P3& b, const float c[3], float w = 1) { for (int k = 0, n = 24; k < n; k++) { double x0, y0, x1, y1; if (!seen(a + (b - a) * ((double)k / n), x0, y0) || !seen(a + (b - a) * ((k + 1.0) / n), x1, y1)) continue; const int m = (int)std::max(std::fabs(x1 - x0), std::fabs(y1 - y0)) + 1; if (m > 4000) continue; for (int i = 0; i < m; i++) for (float o = 0; o < w; o++) mixpx((int)(x0 + (x1 - x0) * i / m), (int)(y0 + (y1 - y0) * i / m + o), c, 0.8f); } }
static void picture(const std::string& to)
{
    s_px.resize((size_t)s_w * s_h * 4); for (int y = 0; y < s_h; y++) for (int x = 0; x < s_w; x++) { uint8_t* d = &s_px[((size_t)y * s_w + x) * 4]; d[0] = 46; d[1] = 58; d[2] = 74; d[3] = 255; }
    const float grid[3] = { .30f, .36f, .42f }, town[3] = { .55f, .62f, .70f }, cars[3] = { .3f, .75f, 1 }; for (int i = -9; i <= 9; i++) { line3({ i * 100.0, -900, 0 }, { i * 100.0, 900, 0 }, grid); line3({ -900, i * 100.0, 0 }, { 900, i * 100.0, 0 }, grid); }
    const auto box = [&](const P3 c[8], const float* rgb, float w) { static const int e[12][2] = { { 0, 1 }, { 1, 2 }, { 2, 3 }, { 3, 0 }, { 4, 5 }, { 5, 6 }, { 6, 7 }, { 7, 4 }, { 0, 4 }, { 1, 5 }, { 2, 6 }, { 3, 7 } }; for (const auto& k : e) line3(c[k[0]], c[k[1]], rgb, w); };
    for (const Box& b : s_box) { const P3 c[8] = { b.a, { b.b.x, b.a.y, 0 }, { b.b.x, b.b.y, 0 }, { b.a.x, b.b.y, 0 }, { b.a.x, b.a.y, b.b.z }, { b.b.x, b.a.y, b.b.z }, b.b, { b.a.x, b.b.y, b.b.z } }; box(c, town, 1); }
    for (const Drv& d : s_d) if (d.dead <= 0) { const P3 f = P3{ std::sin(d.yaw), std::cos(d.yaw), 0 } * 8, r = P3{ std::cos(d.yaw), -std::sin(d.yaw), 0 } * 3.5, z = { 0, 0, 5 }, o = d.at - P3{ 0, 0, 2 }; const P3 c[8] = { o - f - r, o - f + r, o + f + r, o + f - r, o - f - r + z, o - f + r + z, o + f * 0.6 + r + z, o + f * 0.6 - r + z }; box(c, cars, 3); }
    std::lock_guard<std::mutex> lk(s_lay_mx);
    const bool over = s_lay.count(RSX_LAYER_MAP) != 0;      /* the marks of the map lie on it */
    const auto quads = [&] { for (const rsx_tag_quad& q : s_quads) for (int y = (int)std::lround(q.y0); y < (int)std::lround(q.y1); y++) for (int x = (int)std::lround(q.x0); x < (int)std::lround(q.x1); x++) { const float c[3] = { q.b, q.g, q.r }; if (q.u0 < 0) { mixpx(x, y, c, q.a); continue; } if (s_let.empty()) continue; const float u = q.u0 + (q.u1 - q.u0) * (x + 0.5f - q.x0) / (q.x1 - q.x0), v = q.v0 + (q.v1 - q.v0) * (y + 0.5f - q.y0) / (q.y1 - q.y0); const float fx = std::clamp(u * s_let_w - 0.5f, 0.0f, s_let_w - 1.001f), fy = std::clamp(v * s_let_h - 0.5f, 0.0f, s_let_h - 1.001f); const int ix = (int)fx, iy = (int)fy;
        float t[2] = {}; for (int k = 0; k < 2; k++) for (int j = 0; j < 4; j++) t[k] += s_let[((size_t)(iy + (j >> 1)) * s_let_w + ix + (j & 1)) * 2 + k] / 255.0f * ((j & 1) ? fx - ix : 1 - fx + ix) * ((j >> 1) ? fy - iy : 1 - fy + iy); const float black[3] = {}; mixpx(x, y, black, (t[1] - t[0]) * q.a); mixpx(x, y, c, t[0] * q.a); } }; if (!over) quads();
    for (const auto& [l, q] : s_lay) for (int j = 0; j < q.h; j++) for (int i = 0; i < q.w; i++) { const int X = q.x + i, Y = q.y + j; if (X < 0 || Y < 0 || X >= s_w || Y >= s_h) continue; const uint8_t* s = &q.px[((size_t)j * q.w + i) * 4]; uint8_t* d = &s_px[((size_t)Y * s_w + X) * 4]; for (int c = 0; c < 3; c++) d[c] = (uint8_t)std::min(255, s[c] + d[c] * (255 - s[3]) / 255); }
    if (over) quads();
    BITMAPFILEHEADER bf{}; BITMAPINFOHEADER bi{}; bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + (DWORD)s_px.size(); bi.biSize = sizeof bi; bi.biWidth = s_w; bi.biHeight = -s_h; bi.biPlanes = 1; bi.biBitCount = 32; FILE* f = fopen(to.c_str(), "wb"); if (!f) return; fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(s_px.data(), 1, s_px.size(), f); fclose(f);
}
int main(int argc, char** argv)
{
    if (argc < 8) return 2; const double secs = atof(argv[1]); const std::string dir = argv[3]; s_w = atoi(argv[4]); s_h = atoi(argv[5]); const int mode = atoi(argv[6]); int rules = 0; std::vector<double> pics; for (char* p = strtok(argv[7], ","); p; p = strtok(nullptr, ",")) pics.push_back(atof(p)); std::vector<std::pair<double, unsigned>> press; for (int i = 8; i < argc; i++) { if (!strncmp(argv[i], "fov=", 4)) { s_high *= (float)atof(argv[i] + 4); continue; } if (!strncmp(argv[i], "rules=", 6)) { rules = atoi(argv[i] + 6); continue; } unsigned k = 0; double at = 0; if (sscanf(argv[i], "%x@%lf", &k, &at) == 2) press.emplace_back(at, k); }
    static ppu_context ctx; sim_world(ctx, atoi(argv[2])); keys_hook(); static const wchar_t* const names[] = { L"RustyPiston_77", L"xX_Needles_Xx", L"RavenClaw", L"Warthog", L"Crimson Fury", L"Reaper", L"Vermin", L"Outlaw" };
    vm_write8(MODE, (uint8_t)mode); vm_write8(0x016519D6u, (uint8_t)rules); vm_write16(0x016519DCu, mode == 1 || mode == 4 ? 0 : rules > 1 ? 2000 : 20); vm_write16(0x016519DEu, 10); vm_write32(CLIENT, 6); vm_write32(STATE, 9); vm_write32(LEVEL, 0x20090000u); wf(0x20080320u, 0.5625); wf(0x2008032Cu, s_high); wf(0x01A41580u, 0.5625); vm_write8(DRIVERS, 0); vm_write8(player(8) + P_CAR, 0);
    for (int i = 0; i < 8; i++) { for (int c = 0; names[i][c]; c++) vm_write16(player(i) + P_WIDE + 2 * c, names[i][c]); vm_write32(player(i) + P_SIDE, i & 1); vm_write8(player(i) + 0x178, 0xFF); } vm_write32(ORDER + 32, 0xFFFFFFFFu);
    int kills[8] = {}, deaths[8] = {}, frames = 0; bool dead[8] = {}; double t = 0; size_t pic = 0; double cost = 0; const double dt = 1 / 60.0; for (int i = 0; i < 8; i++) wf(0x015FB624u + 0x54 * i, 0); const int lives_each = mode == 1 || mode == 4 ? 1 : 99;
    if (tm_cage_on()) {      /* a level of its own number with a picture for the map (SELECT, 1@seconds): light streets on dark, 512 x 512 DXT1 */
        const uint32_t rec = 0x200A0000u, off = 0x00200000u; VirtualAlloc(vm_base + 0xC0000000u + off, 1u << 20, MEM_COMMIT, PAGE_READWRITE); vm_write32(0x00FBB020u + 0xF0u + 0x58u, rec); vm_write8(rec, 0x86); vm_write16(rec + 8, 512); vm_write16(rec + 10, 512); vm_write8(rec + 14, 0); vm_write32(rec + 20, off); vm_write32(0x0121B620u, 4);
        const float edge[4] = { -900, -900, 900, 900 }; for (uint32_t i = 0; i < 4; i++) wf(0x00F3C638u + 16u * 4u + 4u * i, edge[i]);
        for (uint32_t i = 0; i < 128u * 128u; i++) { uint8_t* q = vm_base + 0xC0000000u + off + 8u * i; const uint32_t x = i % 128u, y = i / 128u; const uint16_t c = x % 16u < 4u || y % 20u < 4u ? 0x9CD3 : 0x2124; memcpy(q, &c, 2); memcpy(q + 2, &c, 2); memset(q + 4, 0, 4); } }
    const ULONGLONG began = GetTickCount64(); while (t < secs) {
        while ((GetTickCount64() - began) / 1000.0 < t) Sleep(1);      /* the pictures go by the clock on the wall */
        uint64_t b; memcpy(&b, &dt, 8); vm_write64(0x017DFE70u, b); vm_write32(0x0194B524u, (uint32_t)++frames); t += dt; wf(0x016519E8u, 60 + t); unsigned now = 0; for (const auto& [at, k] : press) if (t >= at && t < at + 0.1) now |= k; const u8 st[6] = { 128, 128, 128, 128, 0, 0 }; if (s_hook) s_hook(0, (u16)now, st);
        LARGE_INTEGER q0, q1, hz; QueryPerformanceFrequency(&hz); QueryPerformanceCounter(&q0); keys_frame(true); cam_frame(&ctx, true); { static int was = -1, on = -1, who = -1; if (way() != was || director_on() != on || followed() != who) { was = way(); on = director_on(); who = followed(); printf("%.2f: %s, director %d, place %d\n", t, way_name(was), on, followed()); } } draw_frame(&ctx, true); QueryPerformanceCounter(&q1); cost += (double)(q1.QuadPart - q0.QuadPart) / hz.QuadPart;
        while (pic < pics.size() && t >= pics[pic]) { Sleep(60); picture(dir + "/m" + std::to_string(mode) + "_" + std::to_string(s_h) + "_" + std::to_string(pic) + ".bmp"); printf("picture %d at %.1f: way %d, place %d, director %d, %d quads\n", (int)pic, t, way(), followed(), director_on(), (int)s_quads.size()); pic++; }
        for (int i = 0; i < 8; i++) { drive(i, dt); const bool d = s_d[i].dead > 0; if (d && !dead[i]) { deaths[i]++; kills[s_by[i]]++; vm_write8(player(i) + 0x178, (uint8_t)s_by[i]); if (deaths[i] > lives_each) { s_d[i].dead = 1e9; vm_write32(driver_of(i) + C_WHO, vm_read32(driver_of(i) + C_WHO) | 4u); } } dead[i] = d; }
        int o[8]; for (int i = 0; i < 8; i++) o[i] = i; std::stable_sort(o, o + 8, [&](int a, int c) { const auto by = [&](int i) { return rules == 1 || rules == 3 ? kills[i] - deaths[i] : kills[i]; }; return by(a) > by(c); }); int sum[2] = {}; for (int i = 0; i < 8; i++) { vm_write32(ORDER + 4 * i, o[i]); const uint32_t r = 0x015FB624u + 0x54 * i; vm_write16(r + 0x10, (uint16_t)kills[i]); vm_write16(r + 0x12, (uint16_t)deaths[i]); const int points = mode == 1 || mode == 4 ? std::max(lives_each + 1 - deaths[i], 0) : rules == 1 ? kills[i] - deaths[i] : rules == 2 ? 940 * kills[i] + 13 * i : rules == 3 ? 940 * (kills[i] - deaths[i]) : kills[i]; vm_write32(r + 0xC, (uint32_t)points); sum[i & 1] += points; } for (int i = 0; i < 2; i++) vm_write32(SIDES + 0x54 * i, sum[i]);
        LARGE_INTEGER q2; QueryPerformanceCounter(&q1); tm_watch_camera(&ctx); QueryPerformanceCounter(&q2); cost += (double)(q2.QuadPart - q1.QuadPart) / hz.QuadPart; }
    printf("%d frames, ours %.1f us a frame on the title's thread (rays not counted: they are the town's here), %.1f layers a second, at most %d quads\n", frames, cost / frames * 1e6, s_layers / secs, s_most); return 0;
}
