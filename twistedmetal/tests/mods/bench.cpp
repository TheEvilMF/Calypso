// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/* The page MODS (the real files, bench.bat) without the game: buttons, mouse and keyboard by a script, pictures of what is drawn, and how long the game's thread was held up. The launcher's side is the real
 * one too (Calypso.exe --mods-test of a test build, launcher/tests/gb_fake.py for GameBanana), or a now.txt of our own.
 *   mods_bench.exe <folder with mods\> <script> <folder for pictures> <width> <height> <0 keyboard, 1 Xbox, 2 PlayStation>
 * The script: words one after the other. show | x o sq tri up down left right l1 r1 l2 r2 (pressed for 60 ms) | wait <ms> | until <a word of now.txt> | pic <name> | type <text> | key <code> | at <x> <y> | click <x> <y> | gone | quit? */
#define NOMINMAX
#include "../../src/tm_page.h"
#include "../../src/tm_mods_link.h"
#include "../../src/tm_music.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <thread>
typedef int (*ui_hook)(uint32_t port, uint16_t buttons, uint8_t x, uint8_t y);
static ui_hook s_hook; static uint32_t s_w = 1280, s_h = 720; static int s_kind = 2; static std::mutex s_mx; static std::vector<uint8_t> s_px; static std::atomic<int> s_drawn, s_quit; static std::atomic<uint16_t> s_pad; static std::string s_notice;
extern "C" {
volatile int cellPad_keys_off; const void* g_tm_gameface; const void* g_tm_gamefile;
void cellPad_set_ui_hook(ui_hook f) { s_hook = f; } int cellPad_prompt_kind(void) { return s_kind; } int cellPad_port_kind(uint32_t) { return s_kind; } int cellPad_keyboard_player(int) { return 0; } int cellPad_stands_for(void) { return -1; }
int cellPad_key_for(uint16_t b, int) { return b; } const char* cellPad_key_name(int b) { return b == B_X ? "ENTER" : b == B_O ? "ESC" : b == B_TRI ? "R" : b == B_SQ ? "F" : b == B_L1 ? "Q" : b == B_R1 ? "E" : ""; } void cellPad_config_reload(void) {} uint32_t cellpad_host_buttons(void) { return 0; }
void cellMsgDialog_set_ui(const void*) {} const char* np_own_name(void) { return ""; } void osk_native_did_finish(uint64_t, int32_t, const uint16_t*, uint32_t) {} void osk_native_did_open(uint64_t) {} void osk_program_host(const void*) {}
void ps3_host_quit(const char* why) { s_quit = 1; printf("the game ends: %s\n", why); fflush(stdout); }
void* read_file_safely(const char*, size_t* n, int* e) { if (n) *n = 0; if (e) *e = 2; return nullptr; } int read_file_missing(int) { return 1; } int write_file_safely_to(const char*, const void*, size_t, const char*) { return 5; } void write_error_words(int, const char*, char* t, size_t n) { if (n) *t = 0; }
void rsx_live_draw_hdr_field(int, float, float, float, float) {} void rsx_live_draw_window_size(uint32_t* w, uint32_t* h) { *w = s_w; *h = s_h; }
void rsx_live_draw_overlay(const void* p, uint32_t w, uint32_t h) { std::lock_guard<std::mutex> lk(s_mx); s_drawn++; if (p) s_px.assign((const uint8_t*)p, (const uint8_t*)p + (size_t)w * h * 4); else s_px.clear(); }
}
int tm_music_pad(int, uint16_t) { return 0; } TmMusicNow tm_music_now(void) { return {}; } TmOver* tm_question(void) { return nullptr; } extern "C" void tm_start_end(void) {} void tm_balance_row(const char*) {} void tm_designs_show(bool) {} void tm_notice(const char* t) { s_notice = t; printf("notice: %s\n", t); fflush(stdout); }
void tm_notice_install(bool) {} void tm_pc_options_closed(void) {} void tm_pointer_tick(bool) {} void tm_prompts_tick(void) {} void tm_trophy_install(void) {}
int tm_text_char(unsigned c, bool again); bool tm_mods_show(int port); bool tm_page_is_alone(void);

static void picture(const std::string& to)      /* over a grey that lets the dark cover be seen */
{
    std::vector<uint8_t> o; { std::lock_guard<std::mutex> lk(s_mx); o = s_px; } if (o.size() != (size_t)s_w * s_h * 4) { printf("%s: nothing is drawn\n", to.c_str()); return; }
    for (size_t i = 0; i < o.size(); i += 4) for (int c = 0; c < 3; c++) o[i + c] = (uint8_t)std::min(255, o[i + c] + (255 - o[i + 3]) * 110 / 255);
    BITMAPFILEHEADER f = {}; BITMAPINFOHEADER b = {}; f.bfType = 0x4D42; f.bfOffBits = sizeof f + sizeof b; f.bfSize = f.bfOffBits + (DWORD)o.size(); b.biSize = sizeof b; b.biWidth = (LONG)s_w; b.biHeight = -(LONG)s_h; b.biPlanes = 1; b.biBitCount = 32;
    std::ofstream w(to + ".bmp", std::ios::binary); w.write((char*)&f, sizeof f); w.write((char*)&b, sizeof b); w.write((char*)o.data(), o.size());
}
static std::string file(const std::string& p) { std::ifstream f(p, std::ios::binary); std::stringstream s; s << f.rdbuf(); return s.str(); }
int main(int argc, char** argv)
{
    if (argc < 7) return 2; _putenv_s("ROOT", argv[1]); s_w = atoi(argv[4]); s_h = atoi(argv[5]); s_kind = atoi(argv[6]); CoInitializeEx(nullptr, COINIT_MULTITHREADED); if (!tm_gfx()) return 3;
    std::atomic<bool> ends{ false }; std::atomic<int64_t> worst{ 0 }; LARGE_INTEGER hz; QueryPerformanceFrequency(&hz);
    std::thread game([&] { CoInitializeEx(nullptr, COINIT_MULTITHREADED); while (!ends) { LARGE_INTEGER a, b; QueryPerformanceCounter(&a); if (s_hook) s_hook(0, s_pad, 128, 128); QueryPerformanceCounter(&b); const int64_t us = (b.QuadPart - a.QuadPart) * 1000000 / hz.QuadPart; if (us > worst) worst = us; Sleep(8); } });
    std::istringstream in(file(argv[2])); std::string w; int bad = 0;
    static const struct { const char* n; uint16_t b; } keys[] = { { "x", B_X }, { "o", B_O }, { "sq", B_SQ }, { "tri", B_TRI }, { "up", B_UP }, { "down", B_DOWN }, { "left", B_LEFT }, { "right", B_RIGHT }, { "l1", B_L1 }, { "r1", B_R1 }, { "l2", B_L2 }, { "r2", B_R2 } };
    while (in >> w) {
        bool done = false; for (auto& k : keys) if (w == k.n) { s_pad = k.b; Sleep(60); s_pad = 0; Sleep(90); done = true; } if (done) continue;
        if (w == "show") { const bool ok = tm_mods_show(0); Sleep(150); if (!ok) { printf("the page does not open\n"); bad++; } }
        else if (w == "wait") { int n; in >> n; Sleep(n); } else if (w == "pic") { in >> w; Sleep(120); picture(std::string(argv[3]) + "\\" + w); }
        else if (w == "until") { in >> w; for (char& c : w) if (c == '~') c = '\t'; else if (c == '_') c = ' '; const ULONGLONG t = GetTickCount64(); while (file(std::string(argv[1]) + "\\mods\\_hand\\now.txt").find(w) == std::string::npos) { if (GetTickCount64() - t > 30000) { printf("never: %s\n", w.c_str()); bad++; break; } Sleep(20); } Sleep(250); }
        else if (w == "type") { in >> w; for (char c : w) tm_text_char((unsigned char)c, false); } else if (w == "key") { int n; in >> n; tm_text_char(n, false); }
        else if (w == "at" || w == "click") { float x, y; in >> x >> y; tm_page_point(x, y, false); if (w == "click") tm_page_point(x, y, true); Sleep(80); }
        else if (w == "gone") { Sleep(200); if (tm_page_is_alone()) { printf("the page is still there\n"); bad++; } } else if (w == "quit?") { for (int i = 0; i < 100 && !s_quit; i++) Sleep(50); if (!s_quit) { printf("the game does not end\n"); bad++; } }
        else if (w == "worst") { printf("the longest the game's thread was held: %.2f ms; the page was drawn %d times\n", worst.exchange(0) / 1000.0, s_drawn.exchange(0)); }
        else { printf("? %s\n", w.c_str()); bad++; }
    }
    ends = true; game.join(); fflush(stdout); _exit(bad);
}
