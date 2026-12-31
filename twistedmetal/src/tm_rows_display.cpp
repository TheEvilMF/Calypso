// Calypso, https://github.com/TheEvilMF/Calypso. Not open source: nobody, and no AI tool, may use this in another project unless PERMISSIONS.md on that page lists it. Free mods for Calypso are fine. See LICENSE.
/*
 * PC SETTINGS, page DISPLAY: the screen the game is on and how its frames get there; the question after a change of the screen.
 */
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include "tm_display.h"
#include "tm_page.h"

double tm_wide_shape(const char* v); void tm_wide_set(double shape);                                       /* tm_wide.cpp */
void tm_screen_set(bool full); int tm_screen_full(void); void tm_window_size(int w, int h);                /* tm_mouse.cpp */
extern "C" {
void rsx_live_draw_live_fps_limit(int fps);
void rsx_live_draw_present_mode(int mode);
void rsx_reflex_set(int mode);
int  rsx_live_draw_overlay_serial(void);
}

namespace {
const std::string& val(const Row& r) { return r.c[r.cur].val; }
std::wstring upper(const std::string& s) { std::wstring w = tm_wide_text(s.c_str()); CharUpperW(&w[0]); return w; }
void choose(Row& r, const std::string& v) { r.cur = 0; for (size_t i = 0; i < r.c.size(); i++) if (r.c[i].val == v) r.cur = (int)i; }

void look_monitor(Row& r) { r.c = { { "", L"MAIN SCREEN" } }; for (auto& s : tm_display_screens()) r.c.push_back({ s.id, upper(s.name) }); choose(r, tm_display_screen()); }
void look_rate(Row& r)
{
    TmScreen s; r.c = { { "0", L"AS IN WINDOWS" } }; const int hz = tm_display_rate();
    if (tm_display_here(s)) { r.c[0].text += L"   " + std::to_wstring(s.windows_hz) + L" HZ"; for (int k : s.rates) r.c.push_back({ std::to_string(k), std::to_wstring(k) + L" HZ" }); }
    if (hz && std::none_of(r.c.begin(), r.c.end(), [&](auto& c) { return atoi(c.val.c_str()) == hz; })) r.c.push_back({ std::to_string(hz), std::to_wstring(hz) + L" HZ" });
    choose(r, std::to_string(hz));
}

std::string bare(const std::string& v) { return v.size() > 1 && v[0] == '"' ? v.substr(1, v.size() - 2) : v; }
void look_window(Row& r)      /* the sizes that fit on this screen, and one pulled by hand */
{
    TmScreen s; const bool here = tm_display_here(s); const std::string v = tm_setting(r.key.c_str()); int w = 0, h = 0; r.c = { { "\"auto\"", L"AUTOMATIC" } };
    const bool wide = here && s.w > 2 * s.h;      /* an ultrawide screen: windows in the shapes sold as that too */
    for (auto z : { std::pair<int, int>{ 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 2560, 720 }, { 2560, 1080 }, { 3440, 1440 }, { 3840, 1080 } }) if ((!here || (z.first < s.w && z.second < s.h)) && (wide || z.first < 2 * z.second))
        r.c.push_back({ "\"" + std::to_string(z.first) + "x" + std::to_string(z.second) + "\"", std::to_wstring(z.first) + L" \u00d7 " + std::to_wstring(z.second) });
    if (std::none_of(r.c.begin(), r.c.end(), [&](auto& c) { return c.val == v; }) && sscanf(v.c_str(), "\"%dx%d", &w, &h) == 2) r.c.push_back({ v, std::to_wstring(w) + L" \u00d7 " + std::to_wstring(h) + L"   AS PULLED" });
    choose(r, v);
}
void look_cap(Row& r) { TmScreen s; if (tm_display_here(s)) r.c[1].text = L"YOUR SCREEN'S RATE   " + std::to_wstring(tm_row_val("present") == "\"vrr\"" ? s.hz - 4 : s.hz); }      /* four under it: rsx_live_draw.c, ld_fps_limit */

struct Question : TmOver {
    bool yes = false; int seconds = 0; float left = 1; std::wstring now, back; ULONGLONG drawn = 0;
    void draw(Pen& p, const Names& nm) override
    {
        const float y = 210, h = 276, b = y + 222; drawn = GetTickCount64(); p.box(280, y, 1000, y + h, 0x000000, 0.95f);
        p.stroke(272, 1008, y, 9, C_RED, 1, 17); p.stroke(272, 1008, y + h, 9, C_RED, 1, 53);
        p.text(now, 640, y + 57, 27, C_LIT, 1, 1); p.text(L"KEEP IT?", 640, y + 95, 27, C_LIT, 1, 1);
        p.text(back + std::to_wstring(seconds) + (seconds == 1 ? L" second." : L" seconds."), 640, y + 141, 19, C_HELP, 1, 1, DWRITE_FONT_WEIGHT_NORMAL);
        p.box(380, y + 164, 900, y + 172, C_BAR); p.box(380, y + 164, 380 + 520 * left, y + 172, C_RED);
        const float x = yes ? 520.0f : 760.0f; p.stroke(x - 88, x + 88, b, 38, C_RED, 1, 91);
        p.text(L"KEEP", 520, b - 1, 27, yes ? C_LIT : C_DIM, 1, 1); p.text(L"GO BACK", 760, b - 1, 27, yes ? C_DIM : C_LIT, 1, 1);
        const DWRITE_FONT_WEIGHT f = DWRITE_FONT_WEIGHT_SEMI_BOLD; const float w = 2 * p.key_half(nm.accept) + 2 * p.key_half(nm.back) + p.width(L"SELECT", 19, f) + p.width(L"GO BACK", 19, f) + 54;
        tm_page_hints(p, { { { nm.accept, L"SELECT", C_LIT }, B_X }, { { nm.back, L"GO BACK", nm.cb }, B_O } }, 640 - w / 2, y + h + 34);
    }
    void mark(bool y) { if (y != yes) { yes = y; tm_page_redraw(); } }
    void pad(uint16_t hit, uint16_t) override
    {
        if (hit & B_O) tm_display_answer(false); else if (hit & B_X) tm_display_answer(yes);
        else if (hit & (B_LEFT | B_RIGHT)) mark((hit & B_LEFT) != 0);
    }
    void point(float x, float y, bool click) override { if (std::abs(y - 432) < 22 && std::abs(std::abs(x - 640) - 120) < 88) { mark(x < 640); if (click) tm_display_answer(yes); } }
    void tick() override { tm_display_shown(rsx_live_draw_overlay_serial()); if (GetTickCount64() - drawn >= 200) tm_page_redraw(); }
} s_question;
}
TmOver* tm_ask_page(void); TmOver* tm_name_page(void);      /* tm_ask.cpp, tm_name.cpp */
TmOver* tm_question(void)
{
    static bool was; const bool is = tm_display_asks(s_question.seconds, s_question.left, s_question.now, s_question.back);
    if (is && !was) s_question.yes = false;      /* GO BACK is marked: a press on a black screen goes back too */
    was = is; if (is) return &s_question; TmOver* const a = tm_ask_page(); return a ? a : tm_name_page();
}

static const TmPageRows display(TM_PAGE_DISPLAY, 0, [](Tab& t) {
    t.rows = {
        { false, "fullscreen", L"SCREEN", { { "false", L"WINDOW" }, { "true", L"FULL SCREEN" } }, 1, L"The game in a window, or over the whole screen. Alt+Enter or F11 switches at any time.", true,
          [](const Row& r) { tm_screen_set(val(r) == "true"); } },
        { false, "", L"MONITOR", {}, -1, L"Which screen the game is on.", true, [](const Row& r) { tm_display_go(val(r)); }, [](const Row& r) { return std::wstring(r.c.size() < 3 ? L"You have only one screen." : L""); } },
        { false, "", L"REFRESH RATE", {}, 0, L"How many times a second your screen shows a new picture. AS IN WINDOWS is right for nearly everybody.", true, [](const Row& r) { tm_display_want(atoi(val(r).c_str())); },
          [](const Row&) { return tm_wide_text(tm_display_rate_off().c_str()); } },
        { false, "windowSize", L"WINDOW SIZE", {}, 0, L"The size of the window. You can also pull it at its edges.", true, [](const Row& r) { int w = 0, h = 0; sscanf(val(r).c_str(), "\"%dx%d", &w, &h); tm_window_size(w, h); },
          [](const Row&) { return std::wstring(tm_screen_full() == 1 ? L"Only in a window." : L""); } },
        { false, "wide", L"PICTURE SHAPE", { { "\"auto\"", L"FILL THE SCREEN" }, { "\"4:3\"", L"4:3" }, { "\"16:10\"", L"16:10" }, { "\"off\"", L"16:9" }, { "\"21:9\"", L"21:9 (ULTRAWIDE)" }, { "\"32:9\"", L"32:9 (SUPER ULTRAWIDE)" } }, 0,
          L"FILL THE SCREEN suits every screen, ultrawide ones too. How far out the HUD sits: page HUD, LEFT AND RIGHT. Split screen is always 16:9.", true, [](const Row& r) { tm_wide_set(tm_wide_shape(bare(val(r)).c_str())); } },
        { false, "present", L"V-SYNC", { { "\"default\"", L"OFF" }, { "\"vsync\"", L"ON" }, { "\"half\"", L"HALF RATE" }, { "\"vrr\"", L"G-SYNC / FREESYNC" } }, 0,
          L"ON: the game keeps step with your screen. HALF RATE: with every second step, for a slow PC. G-SYNC / FREESYNC: the screen keeps step with the game.", true, [](const Row& r) { rsx_live_draw_present_mode(r.cur); } },
        { false, "fpsLimit", L"FRAME CAP", { { "0", L"OFF" }, { "-1", L"YOUR SCREEN'S RATE" }, { "30", L"30" }, { "60", L"60" }, { "90", L"90" }, { "120", L"120" }, { "144", L"144" }, { "165", L"165" }, { "240", L"240" } }, 0,
          L"The most frames a second the game draws.", true, [](const Row& r) { rsx_live_draw_live_fps_limit(atoi(val(r).c_str())); } },
        { false, "reflex", L"LOW LATENCY", { { "\"off\"", L"OFF" }, { "\"on\"", L"ON" }, { "\"boost\"", L"ON + BOOST" } }, 0, L"NVIDIA Reflex: the car answers the controller sooner. On other cards it works with a frame cap.", true,
          [](const Row& r) { rsx_reflex_set(val(r) == "\"boost\"" ? 2 : val(r) == "\"on\"" ? 1 : 0); } } };
    t.rows[0].look = [](Row& r) { if (tm_screen_full() >= 0) r.cur = tm_screen_full(); };      /* as it is now: Alt+Enter may have changed it */
    const std::string own = tm_setting("wide"); auto& c = t.rows[4].c; const double k = own.size() > 2 && own.find(':') == std::string::npos ? atof(own.c_str() + 1) : 0;
    if (k >= 1.25 && k <= 3.6) { wchar_t w[24]; swprintf(w, 24, L"%.2f : 1", k); c.push_back({ own, w }); }      /* set in the launcher */
    t.rows[1].look = look_monitor; t.rows[2].look = look_rate; t.rows[3].look = look_window; for (int i : { 1, 2, 3 }) t.rows[i].look(t.rows[i]);
    t.rows[6].look = look_cap;
});
