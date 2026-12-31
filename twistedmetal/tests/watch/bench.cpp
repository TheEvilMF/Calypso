// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The pictures over a watched match (the real tm_watch_look.h) without the game, over a picture of the game: bench.exe <picture.bmp, 24 or 32 bit> <out.bmp> <case: dm lms team keys damage net teamdamage pool>. How they are put into the window is a copy of tm_watch_draw.cpp's. */
#define NOMINMAX
#include "../../src/tm_watch_look.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
using namespace tm_watch_look;
extern "C" { int cellPad_prompt_kind(void) { return 1; } int cellPad_keyboard_player(int) { return 0; } int cellPad_port_kind(uint32_t) { return 1; } int cellPad_key_for(uint16_t, int) { return 0; } const char* cellPad_key_name(int) { return "?"; } }
static std::vector<uint8_t> s_px; static int s_w, s_h; static float k;
static void over(float x, float y, float w, float h, const std::function<void(Pen&)>& paint)
{
    const uint32_t pw = (uint32_t)std::ceil(w * k), ph = (uint32_t)std::ceil(h * k); const int at_x = (int)std::lround(x * k), at_y = (int)std::lround(y * k);
    tm_paint(pw, ph, [&](Pen& p) { p.k = k; p.ox = p.oy = 0; p.page(); paint(p); }, [&](const void* v) { const uint8_t* q = (const uint8_t*)v;
        for (int j = 0; j < (int)ph; j++) for (int i = 0; i < (int)pw; i++, q += 4) { const int X = at_x + i, Y = at_y + j; if (X < 0 || Y < 0 || X >= s_w || Y >= s_h) continue; uint8_t* d = &s_px[((size_t)Y * s_w + X) * 4]; for (int c = 0; c < 3; c++) d[c] = (uint8_t)std::min(255, q[c] + d[c] * (255 - q[3]) / 255); } });
}
static void quad(float x0, float y0, float x1, float y1, uint32_t rgb, float a)
{
    for (int y = (int)std::lround(y0 * k); y < (int)std::lround(y1 * k); y++) for (int x = (int)std::lround(x0 * k); x < (int)std::lround(x1 * k); x++) { if (x < 0 || y < 0 || x >= s_w || y >= s_h) continue; uint8_t* d = &s_px[((size_t)y * s_w + x) * 4]; const int c[3] = { (int)(rgb & 255), (int)(rgb >> 8 & 255), (int)(rgb >> 16) }; for (int i = 0; i < 3; i++) d[i] = (uint8_t)(d[i] * (1 - a) + c[i] * a); }
}
static void bar(float x0, float y0, float x1, float y1, float h, float rim) { quad(x0 - rim, y0 - rim, x1 + rim, y1 + rim, 0, 0.75f); if (h > 0) quad(x0, y0, x0 + (x1 - x0) * h, y1, h > 0.6f ? GREEN : h >= 0.25f ? YELLOW : RED, 1); }
int main(int argc, char** argv)
{
    if (argc < 4) return 2; FILE* f = fopen(argv[1], "rb"); BITMAPFILEHEADER bf; BITMAPINFOHEADER bi; if (!f || fread(&bf, sizeof bf, 1, f) != 1 || fread(&bi, sizeof bi, 1, f) != 1) return 3;
    s_w = bi.biWidth; s_h = std::abs(bi.biHeight); const int n = bi.biBitCount / 8, line = (s_w * n + 3) & ~3; s_px.resize((size_t)s_w * s_h * 4); std::vector<uint8_t> row(line); fseek(f, bf.bfOffBits, SEEK_SET); k = s_h / 720.0f;
    for (int y = 0; y < s_h; y++) { fread(row.data(), 1, line, f); uint8_t* d = &s_px[(size_t)(bi.biHeight > 0 ? s_h - 1 - y : y) * s_w * 4]; for (int x = 0; x < s_w; x++) memcpy(d + 4 * x, &row[(size_t)x * n], 3); } fclose(f);
    const std::string what = argv[3]; const int mode = what == "lms" ? 1 : what == "team" || what == "teamdamage" ? 3 : what == "pool" ? 4 : 0, rules = what == "damage" || what == "teamdamage" ? 2 : what == "net" ? 3 : 0; const Counts by = counts(mode, rules, what == "pool"); static const wchar_t* const names[] = { L"RustyPiston_77", L"Hexbolt", L"xX_Needles_Xx", L"RavenClaw", L"Yellow Jacket", L"Warthog", L"Grim", L"PizzaBoyWasHere99", L"Vermin", L"Outlaw", L"Kane", L"Dollface", L"Mr. Slam", L"Twister", L"Shadow" }; static const wchar_t* const cars[] = { L"SWEET TOOTH", L"DRAGULA", L"DEATH WARRANT", L"SHADOW", L"", L"", L"REAPER", L"JUNKYARD DOG", L"", L"", L"ROADBOAT", L"TALON", L"", L"", L"MEAT WAGON" }; static const float health[] = { .82f, .41f, 1, .18f, .66f, .9f, .05f, .5f, 1, .75f, .33f, .6f, 0, 0, 0 };
    Board b; b.on = true; b.mode = mode; b.by = by; b.followed = 1; const int count = what == "keys" ? 7 : 15; for (int i = 0; i < count; i++) { Man m; m.place = i; m.rank = i + 1; m.kills = 18 - i; m.deaths = 3 + i / 2; m.points = by == Counts::LIVES ? 3 - i / 5 : by == Counts::DAMAGE ? 12840 - 870 * i : by == Counts::NET_DAMAGE ? 9310 - 1417 * i : m.kills; m.side = i % 3 == 1; m.name = names[i]; m.car = cars[i]; m.out = mode == 1 && i > 11; b.men.push_back(m); }
    Head h; h.on = true; h.mode = mode; h.by = by; h.limit = life(mode) ? 0 : rules ? 20000 : 20; h.left = 12; h.clock = what == "keys" ? 27 : 252; h.sum[0] = rules ? 18240 : 14; h.sum[1] = rules ? 9075 : 9; for (int i = 0; i < 2; i++) b.sum[i] = h.sum[i]; const Rows r = rows(b);
    for (const auto& [p, y] : r.at) if (!b.men[(size_t)p].out) bar(16 + B_NAME + 1, B_Y + y + BAR_IN + 1, 16 + B_NAME + B_BAR - 1, B_Y + y + BAR_IN + BAR_THICK - 0.2f, health[p], 1); bar(F_X + BAR_X + 1.5f, F_Y + BAR_Y + 1.5f, F_X + BAR_X + BAR_W - 1.5f, F_Y + BAR_Y + BAR_H - 1.5f, health[1], 1.5f);
    over(16, B_Y, B_W + 6, r.h + 4, [&](Pen& p) { board(p, b); }); over(640 - H_W / 2, H_Y, H_W, H_H, [&](Pen& p) { head(p, h); });
    std::vector<Line> l = { { L"RustyPiston_77", L"Outlaw", 0, mode == 3 ? 0 : -1, mode == 3 ? 1 : -1 }, { L"", L"Vermin", 0, -1, mode == 3 ? 0 : -1 }, { L"", L"Mr. Slam", 13 }, { L"Hexbolt", L"PizzaBoyWasHere99", 0, mode == 3 ? 1 : -1, mode == 3 ? 0 : -1, true } }; if (mode != 1) l.erase(l.begin() + 2); over(1280 - 16 - K_W, K_Y, K_W, K_ROW * l.size(), [&](Pen& p) { feed(p, l); });
    Plate f1; f1.on = true; f1.mode = mode; f1.by = by; f1.man = b.men[1]; f1.way = what == "dm" ? "DIRECTOR" : what == "lms" ? "WIDE" : ""; over(F_X, F_Y - F_OVER, F_W, F_H + F_OVER, [&](Pen& p) { plate(p, f1); });
    if (what == "keys") { int at = 0; for (const int kind : { 1, 2, 0 }) for (const bool free : { false, true }) over(640 - W_W / 2, F_Y - F_OVER - (W_MOST + 2) * ++at, W_W, W_MOST, [&](Pen& p) { keys(p, key_lines(kind, free)); });
        over(640 - N_W / 2, 120, N_W, N_H, [&](Pen& p) { note(p, L"RustyPiston_77 IS WATCHING"); }); }
    bf = {}; bf.bfType = 0x4D42; bf.bfOffBits = sizeof bf + sizeof bi; bf.bfSize = bf.bfOffBits + (DWORD)s_px.size(); bi = {}; bi.biSize = sizeof bi; bi.biWidth = s_w; bi.biHeight = -s_h; bi.biPlanes = 1; bi.biBitCount = 32; f = fopen(argv[2], "wb"); if (!f) return 4; fwrite(&bf, sizeof bf, 1, f); fwrite(&bi, sizeof bi, 1, f); fwrite(s_px.data(), 1, s_px.size(), f); fclose(f); return 0;
}
