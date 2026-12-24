/*
 * PC SETTINGS, pages HDR, GRAPHICS and EFFECTS: how the picture is made.
 */
#include "tm_page.h"
#include "tm_presets.h"
#include "rsx_live_draw.h"
#include "rsx_upscale.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>

void tm_hdr_calibrate(void);      /* tm_hdr_page.cpp */

static std::string pack() { return tm_root() + "evilhd\\pack"; }
static float num(const char* key) { return (float)atof(tm_row_val(key).c_str()); }
static bool on(const char* key) { return tm_row_val(key) == "true"; }
static void live_settings(const Row&) { rsx_live_draw_live_settings(on("evilHd"), pack().c_str(), (uint32_t)num("shadows"), num("sharpen")); }
static void live_effects(const Row&) { rsx_live_draw_live_effects((int)num("aniso"), on("ao"), on("mblur"), num("glow") * 0.01f); }
static void live_picture(const Row&)
{
    const std::string aa = tm_row_val("aa");      /* 2: the renderer decides by the picture's and the window's size */
    rsx_live_draw_live_picture(tm_row_val("upscaler") == "\"fsr1\"", aa == "\"fxaa\"" ? 1 : aa == "\"auto\"" && getenv("TM_NO_MLAA") ? 2 : 0);
}

/* ---- UPSCALING: DLSS, FSR and XeSS build each picture from several frames (rsx_upscale.h); FSR 1 only stretches the finished one. A choice that
 * does not work here says why in the help line and can be left again; the game then looks as with OFF. */
static int upscaler_kind(const std::string& v) { return v == "\"dlss\"" ? UPS_DLSS : v == "\"fsr\"" ? UPS_FSR : v == "\"xess\"" ? UPS_XESS : UPS_OFF; }
static const char* const quality_val[] = { "\"native\"", "\"quality\"", "\"balanced\"", "\"performance\"" };
static int quality_now() { const std::string v = tm_row_val("upscaleQuality"); for (int i = 1; i < 4; i++) if (v == quality_val[i]) return i; return UPS_NATIVE; }
static int quarters() { const char* e = getenv("LD_SCALE"); const double v = e ? atof(e) : 1.0; return v >= 0.5 && v <= 6.0 ? (int)(v * 4 + 0.5) : 4; }      /* what the game runs with */
static void live_upscaler(const Row& r) { rsx_upscale_set(upscaler_kind(tm_row_val("upscaler")), quality_now()); live_picture(r); }
static std::wstring upscaler_why(int kind)      /* "" = it runs, or would */
{
    if (!kind) return L""; if (!rsx_live_draw_tm_gpufx()) return L"Needs EFFECTS: FAST.";
    const char* w = ""; return rsx_upscale_state(kind, UPS_NATIVE, &w) == 1 ? L"" : tm_wide_text(w);
}
static void upscaler_look(Row& r)
{
    static std::vector<std::wstring> own; if (own.empty()) for (const Choice& c : r.c) own.push_back(c.help);
    for (size_t i = 0; i < r.c.size() && i < own.size(); i++) { const std::wstring w = (int)i == r.cur ? upscaler_why(upscaler_kind(r.c[i].val)) : L""; r.c[i].help = w.empty() ? own[i] : w + L" Until then the picture is the one without it."; }
}
static std::wstring needs_upscaler(const Row&) { return upscaler_kind(tm_row_val("upscaler")) ? L"" : L"Needs UPSCALING."; }
static std::wstring smoothed(const Row&) { const int k = upscaler_kind(tm_row_val("upscaler")); return k && upscaler_why(k).empty() ? L"UPSCALING smooths the edges." : L""; }
static void quality_look(Row& r)
{
    static const wchar_t* const name[] = { L"NATIVE", L"QUALITY", L"BALANCED", L"PERFORMANCE" };
    const std::string v = r.cur < 0 ? tm_setting("upscaleQuality") : r.c[r.cur].val; const int q = quarters(); r.c.clear(); r.cur = 0;
    for (int i = 0; i < 4; i++) { const int s = rsx_upscale_step(i, q); if (!s) continue; if (v == quality_val[i]) r.cur = (int)r.c.size();
        r.c.push_back({ quality_val[i], std::wstring(name[i]) + (i ? L"   " : tm_row_val("upscaler") == "\"dlss\"" ? L" (DLAA)   " : L"   ") + std::to_wstring(320 * s) + L" \u00d7 " + std::to_wstring(180 * s) }); }
}
static void watch_upscaler(bool on)      /* while the page is up: "Starting ..." goes by itself */
{
    static HANDLE timer; if (timer) { DeleteTimerQueueTimer(nullptr, timer, nullptr); timer = nullptr; }
    if (on) CreateTimerQueueTimer(&timer, nullptr, [](void*, BOOLEAN) { static std::wstring was; const std::wstring w = upscaler_why(upscaler_kind(tm_row_val("upscaler"))); if (w != was) { was = w; tm_page_redraw(); } }, nullptr, 500, 500, WT_EXECUTEDEFAULT);
}
static void live_soft(const Row&) { rsx_live_draw_live_soft(on("dblur")); }
void tm_fov_set(int percent);      /* tm_wide.cpp */
static void live_hdr(const Row&)
{
    const std::string out = tm_row_val("hdr"), middle = tm_row_val("hdrMiddle"); rsx_hdr_values v = {};
    v.output = out == "\"hdr10\"" ? 1 : out == "\"scrgb\"" ? 2 : 0; v.white = num("hdrPaper"); v.peak = num("hdrPeak"); v.dark = num("hdrDark");
    v.middle_auto = middle == "\"auto\""; v.middle = v.middle_auto ? 0.0f : (float)atof(middle.c_str() + 1);
    v.highlights = num("hdrHighlights") * 0.01f; v.color = num("hdrColor") * 0.01f; rsx_live_draw_hdr_set(&v);
}
static std::wstring needs_fast(const Row&)      /* what counts is how the game was started */
{
    return rsx_live_draw_tm_gpufx() ? L"" : tm_row_val("postfx") == "\"gpu\"" ? L"Works after the next start, with EFFECTS: FAST." : L"Needs EFFECTS: FAST.";
}
static std::vector<Choice> steps(int lo, int hi, int step, const wchar_t* unit) { std::vector<Choice> v; for (int p = lo; p <= hi; p += step) v.push_back({ std::to_string(p), std::to_wstring(p) + unit }); return v; }
static const TmCard& card() { static const TmCard c = tm_card_here(); return c; }
static const Choice six = { "6", L"6X   7680 \u00d7 4320   FOR PICTURES" };      /* only for cards with room for it, and where it is set already */
static std::vector<Choice> scales()
{
    std::vector<Choice> v;
    for (const char* t : { "0.5", "0.75", "1", "1.25", "1.5", "1.75", "2", "2.5", "3", "4" }) { const double k = atof(t);
        v.push_back({ t, std::wstring(t, t + strlen(t)) + L"X   " + std::to_wstring((int)(1280 * k)) + L" \u00d7 " + std::to_wstring((int)(720 * k)) }); }
    if (tm_setting("scale") == six.val) v.push_back(six);
    return v;
}
static const std::vector<Choice> on_off = { { "false", L"OFF" }, { "true", L"ON" } };

/* ---- PRESET: kept nowhere. It names the set whose values are in place, else CUSTOM; choosing one writes its rows as if the player had. */
static int best() { return tm_preset_best(card(), tm_screen_lines(nullptr)); }
static void preset_look(Row& r)
{
    int at = 0;
    for (; at < TM_PRESETS; at++) { int k = 0; while (k < TM_PRESET_KEYS && tm_row_val(tm_preset_key[k]) == tm_presets[at].val[k]) k++; if (k == TM_PRESET_KEYS) break; }
    r.c.erase(std::remove_if(r.c.begin(), r.c.end(), [](const Choice& c) { return c.val.empty(); }), r.c.end());
    if (at == TM_PRESETS) r.c.insert(r.c.begin() + (at = best() + 1), { "", L"CUSTOM" });      /* beside the best one: one step back is right */
    r.cur = at;
}
static void preset_apply(const Row& r)
{
    for (const TmPreset& p : tm_presets) if (r.c[r.cur].val == p.id) for (int k = 0; k < TM_PRESET_KEYS; k++) tm_row_set(tm_preset_key[k], p.val[k]);
}
/* DEFAULTS puts the rows of a set where this PC's best set has them. */
static void best_look(Row& r)
{
    for (int k = 0; k < TM_PRESET_KEYS; k++) if (r.key == tm_preset_key[k])
        for (size_t i = 0; i < r.c.size(); i++) if (r.c[i].val == tm_presets[best()].val[k]) r.def = (int)i;
}
static void scale_look(Row& r) { if (!card().shared && card().own >= 7500ull << 20 && r.c.back().val != six.val) r.c.push_back(six); best_look(r); }

/* ---- the window to the game: the match behind the page, without its pause menu. The renderer draws it (rsx_live_draw_scene), the page
 * leaves a hole for it. */
static bool there() { return rsx_live_draw_in_match() != 0; }
static void game_window(Pen& p)
{
    rsx_scene_window w = {}; float at[4]; const bool on = there() && tm_page_place(742, 184, 480, 270, at);
    if (on) { w.x0 = at[0]; w.y0 = at[1]; w.x1 = at[2]; w.y1 = at[3]; p.hole(742, 184, 1222, 454); }
    else { p.box(742, 184, 1222, 454, 0x050404, 0.82f); p.text(rsx_live_draw_tm_gpufx() ? L"IN A MATCH YOU SEE THE GAME HERE" : L"WITH EFFECTS: FAST YOU SEE THE GAME HERE", 982, 318, 19, C_MID, 1, 1, DWRITE_FONT_WEIGHT_SEMI_BOLD); }
    rsx_live_draw_scene(on ? &w : nullptr); p.frame(742, 184, 480, 270);
}
static void watch(bool on)      /* while such a page is up: HDR may be switched in Windows, the window go to another screen, the match begin or end */
{
    static HANDLE timer; if (timer) { DeleteTimerQueueTimer(nullptr, timer, nullptr); timer = nullptr; }
    if (!on) { rsx_live_draw_scene(nullptr); return; }
    CreateTimerQueueTimer(&timer, nullptr, [](void*, BOOLEAN) {
        static rsx_screen_hdr was; static int hdr, match; rsx_screen_hdr s; rsx_live_draw_screen_hdr(&s); const int h = rsx_live_draw_hdr(), m = there();
        if (s.can != was.can || s.on != was.on || s.peak != was.peak || h != hdr || m != match) { was = s; hdr = h; match = m; tm_page_redraw(); } }, nullptr, 500, 500, WT_EXECUTEDEFAULT);
}

/* ---- HDR. The switch in Windows is the player's: the page says how it stands and what it would take, and never touches it. */
static rsx_screen_hdr s_screen;      /* the screen the game is on, as the page shows it */
static bool hdr_there() { return s_screen.on || rsx_live_draw_hdr(); }
static std::wstring needs_hdr(const Row&)
{
    return !hdr_there() ? s_screen.can ? L"HDR is switched off in Windows." : L"This screen cannot show HDR." : tm_row_val("hdr") == "\"off\"" ? L"Needs HDR OUTPUT." : L"";
}
static std::wstring needs_hdr_fast(const Row& r) { const std::wstring w = needs_hdr(r); return w.empty() ? needs_fast(r) : w; }
static void hdr_look(Row& r)      /* the first row: the others look after it */
{
    rsx_live_draw_screen_hdr(&s_screen);
    r.help = L"Brighter fire, lamps and explosions on a screen that can show them."; if (!hdr_there()) r.help += s_screen.can ? L" These rows wake up when HDR is on in Windows." : L" This one cannot.";
}
/* HDR PEAK: what the screen says stands in the list in place of the same number, and the row begins there. It is kept as 0: another
 * screen brings its own. 600, which older files all have, means the same; a chosen 600 is kept as 601. */
static void peak_look(Row& r)
{
    const int own = (int)(rsx_screen_hdr_peak(&s_screen) + 0.5f); int v = atoi((r.cur < 0 ? tm_setting("hdrPeak") : r.c[r.cur].val).c_str()), at = v == 601 ? 600 : v;
    std::map<int, std::string> l; for (int p = 200; p <= 2000; p += p < 600 ? 20 : p < 1000 ? 50 : 100) l[p] = std::to_string(p == 600 ? 601 : p);
    if (v < 200 || v > 2000 || v == 600) at = own;
    l.emplace(at, std::to_string(v)); l[own] = "0"; r.c.clear();
    for (auto& i : l) { if (i.first == own) r.def = (int)r.c.size(); if (i.first == at) r.cur = (int)r.c.size(); r.c.push_back({ i.second, std::to_wstring(i.first) + L" NITS" }); }
}
static std::vector<Choice> fifths(const char* q) { std::vector<Choice> v; for (int i = -5; i <= 5; i++) v.push_back({ q + std::to_string(i) + q, (i > 0 ? L"+" : L"") + std::to_wstring(i) }); return v; }
static void hdr_side(const TmDraw& d)
{
    Pen& p = d.p; const float x = 742, y = 184; const bool said = s_screen.peak >= 200 && s_screen.peak <= 2000;      /* 0, 80 or 10000: it does not know, or it lies */
    const std::wstring nits = std::to_wstring((int)(s_screen.peak + 0.5f)); const auto thin = DWRITE_FONT_WEIGHT_NORMAL, half = DWRITE_FONT_WEIGHT_SEMI_BOLD;
    if (hdr_there()) { game_window(p); p.text(L"YOUR SCREEN: HDR IS ON" + (said ? L", BRIGHTEST " + nits + L" NITS" : L""), 744, 475, 17, C_BONE, 1, 0, half); return; }
    rsx_live_draw_scene(nullptr); const float h = s_screen.can ? 178.0f : 112.0f; p.box(x, y, x + 480, y + h, 0x050404, 0.82f); p.frame(x, y, 480, h); p.text(L"YOUR SCREEN", x + 22, y + 30, 19, C_BONE);
    auto say = [&](const wchar_t* s, float down) { p.text(s, x + 22, y + down, 19, C_HELP, 1, 0, thin); };
    if (!s_screen.can) { say(L"It cannot show HDR,", 62); say(L"so the game looks the way it always did.", 86); return; }
    say((L"It can show HDR" + (said ? L", up to " + nits + L" nits" : L"") + L",").c_str(), 62); say(L"but HDR is switched off in Windows.", 86);
    say(L"Switch it on: SETTINGS, SYSTEM, DISPLAY, HDR", 122); say(L"or press", 147); float at = x + 22 + p.width(L"or press", 19, thin) + 10;
    for (const wchar_t* s : { L"WINDOWS", L"+", L"ALT", L"+", L"B" }) {
        if (*s == L'+') { p.text(s, at + 1, y + 147, 17, C_MID, 1, 0, half); at += p.width(s, 17, half) + 8; continue; }
        const float w = p.key_half(s, false); p.key(at + w, y + 147, s, C_LIT, false); at += 2 * w + 6; }
}
static const TmPageRows hdr(TM_PAGE_HDR, 0, [](Tab& t) {
    std::vector<Choice> middle = fifths("\""); middle.insert(middle.begin(), { "\"auto\"", L"AUTOMATIC" });
    t.rows = {
        { false, "hdr", L"HDR OUTPUT", { { "\"off\"", L"OFF" }, { "\"hdr10\"", L"HDR10" }, { "\"scrgb\"", L"SCRGB" } }, 0, L"", true, live_hdr },
        { false, "", L"CALIBRATE", { { "", L"FOUR STEPS ..." } }, -1, L"", true, nullptr, needs_hdr_fast },
        { false, "hdrPaper", L"HDR WHITE", steps(80, 500, 10, L" NITS"), 12, L"How bright white letters are, in the menus and in the HUD.", true, live_hdr, needs_hdr },
        { false, "hdrPeak", L"HDR PEAK", {}, 0, L"The brightest your screen can show.", true, live_hdr, needs_hdr_fast },
        { false, "hdrDark", L"DARK PARTS", fifths(""), 5, L"Lifts or lowers the darkest parts.", true, live_hdr, needs_hdr_fast },
        { false, "hdrMiddle", L"MIDDLE TONES", middle, 0, L"How bright the game is between dark and white.", true, live_hdr, needs_hdr_fast },
        { false, "hdrHighlights", L"HIGHLIGHTS", steps(0, 150, 10, L"%"), 10, L"How far fire, lamps and the sun rise above white.", true, live_hdr, needs_hdr_fast },
        { false, "hdrColor", L"COLOR", steps(80, 120, 5, L"%"), 4, L"Paler or stronger colors.", true, live_hdr, needs_hdr_fast } };
    t.rows[0].look = hdr_look; t.rows[3].look = peak_look; peak_look(t.rows[3]); t.rows[1].act = tm_hdr_calibrate; t.rows[1].verb = L"START";
    t.rows[1].look = [](Row& r) { r.help = there() ? L"Four short steps with the running game behind them: darkest, brightest, white, colors. Takes a minute." : L"Four short steps: darkest, brightest, white, colors. Takes a minute."; };
    t.right = 700; t.side = hdr_side; t.shown = watch;
});

static const TmPageRows graphics(TM_PAGE_GRAPHICS, 0, [](Tab& t) {
    const bool made = GetFileAttributesA(pack().c_str()) != INVALID_FILE_ATTRIBUTES;
    Row preset = { false, "", L"PRESET", {}, -1, L"Sets resolution, texture filtering, ambient occlusion and motion blur together. Change one of them yourself and it says CUSTOM.", true, preset_apply };
    for (const TmPreset& p : tm_presets) preset.c.push_back({ p.id, tm_wide_text(p.name) });
    preset.c[TM_PRESET_ULTRA].help = L"ULTRA is for 4K screens and the fastest graphics cards. The new resolution comes with the next start, the rest at once.";
    preset.look = preset_look; preset.tag = [](const Row& r) { return std::wstring(r.c[r.cur].val == tm_presets[best()].id ? L"BEST FOR THIS PC" : L""); };
    t.rows = { preset,
        { false, "scale", L"RESOLUTION", scales(), 6, L"The scene is drawn at a multiple of the game's 720p, then shown at your screen's size.", false },
        { false, "upscaler", L"UPSCALING", { { "\"off\"", L"OFF", L"The scene is drawn at your RESOLUTION. ANTI-ALIASING smooths the edges." },
            { "\"dlss\"", L"DLSS", L"NVIDIA DLSS: calm edges, fine detail. It is for the look, hardly for more frames. Needs a GeForce RTX card." },
            { "\"fsr\"", L"AMD FSR", L"AMD FSR: calm edges on every graphics card. More frames only for a slow card at RESOLUTION 3X, not at 2X." } }, 0, L"", true, live_upscaler },
        { false, "aa", L"ANTI-ALIASING", { { "\"auto\"", L"AUTOMATIC" }, { "\"off\"", L"OFF" }, { "\"fxaa\"", L"FXAA" } }, 0, L"Smooths jagged edges. Automatic: whenever the picture is not much finer than your screen.", true, live_picture, smoothed },
        { false, "sharpen", L"SHARPENING", { { "0", L"OFF" }, { "0.25", L"25%" }, { "0.5", L"50%" }, { "0.75", L"75%" }, { "1", L"100%" } }, 0, L"Brings out fine detail in the finished picture.", true, live_settings },
        { false, "aniso", L"TEXTURE FILTERING", { { "0", L"ORIGINAL" }, { "2", L"2X" }, { "4", L"4X" }, { "8", L"8X" }, { "16", L"16X" } }, 4, L"Keeps roads and walls sharp when you look along them.", true, live_effects },
        { false, "evilHd", L"EVIL HD", on_off, 0, made ? L"The game's own textures with twice the detail, made on this PC from your disc." : L"The Evil HD textures are not made yet. The page Evil HD of the launcher makes them.", true, live_settings } };
    wchar_t here[MAX_PATH]; GetModuleFileNameW(nullptr, here, MAX_PATH); Row& up = t.rows[2];      /* a maker's file may not have come along: then its choice is not there */
    const auto came = [&](const wchar_t* dll) { if (wchar_t* e = wcsrchr(here, L'\\')) wcscpy(e + 1, dll); return GetFileAttributesW(here) != INVALID_FILE_ATTRIBUTES; };
    if (!came(L"nvngx_dlss.dll") && tm_setting("upscaler") != "\"dlss\"") up.c.erase(up.c.begin() + 1);
    if (came(L"libxess.dll") || tm_setting("upscaler") == "\"xess\"") up.c.push_back({ "\"xess\"", L"INTEL XESS", L"Intel XeSS: calm edges, not more frames at RESOLUTION 2X. Best on Intel cards." });
    up.c.push_back({ "\"fsr1\"", L"AMD FSR 1 (FAST)", L"Costs almost nothing. For weak graphics cards: set RESOLUTION below your screen's." });
    if (tm_setting("upscaler").empty() && tm_setting("fsr") == "true") up.cur = (int)up.c.size() - 1;      /* what the row was before */
    up.look = upscaler_look; t.shown = watch_upscaler;
    t.rows[1].look = scale_look; t.rows[5].look = best_look;
    if (rsx_upscale_step(UPS_QUALITY, 12)) {      /* the steps are there: a row for them */
        Row q = { false, "upscaleQuality", L"UPSCALING QUALITY", { { quality_val[0], L"NATIVE" } }, 0, L"NATIVE looks best. The others are softer in driving. They help a slow card at RESOLUTION 3X, not at 2X.", true, live_upscaler, needs_upscaler };
        q.look = quality_look; quality_look(q); t.rows.insert(t.rows.begin() + 3, std::move(q));
    }
});

static const TmPageRows effects(TM_PAGE_EFFECTS, 0, [](Tab& t) {
    t.rows = {
        { false, "postfx", L"EFFECTS", { { "\"gpu\"", L"FAST" }, { "\"spu\"", L"ORIGINAL" }, { "\"mlaa\"", L"ORIGINAL + SMOOTH EDGES" } }, 0, L"Blur, glow and color made by the graphics card, or the way the PS3 made them, at about half the frame rate.", false },
        { false, "ao", L"AMBIENT OCCLUSION", on_off, 1, L"Soft shadows where things meet: under cars, in corners.", true, live_effects, needs_fast },
        { false, "mblur", L"MOTION BLUR", on_off, 1, L"Blurs what moves fast, as on the PS3.", true, live_effects, needs_fast },
        { false, "dblur", L"DISTANCE BLUR", on_off, 1, L"What is far away is a little soft, as on the PS3. Off: sharp to the horizon.", true, live_soft, needs_fast },
        { false, "glow", L"GLOW", steps(0, 200, 10, L"%"), 10, L"How strongly fire, lamps and explosions glow. 100% is what the game was made with.", true, live_effects, needs_fast },
        { false, "shadows", L"SHADOWS", { { "1", L"ORIGINAL" }, { "2", L"SHARP" }, { "4", L"SHARPEST" } }, 0, L"The size of the shadow picture: finer edges, a little more work for the graphics card.", true, live_settings },
        { false, "fov", L"FIELD OF VIEW", steps(80, 130, 5, L"%"), 4, L"How much of the arena the camera shows in a match. 100% is the game's own; more makes the cars smaller.", true, [](const Row&) { tm_fov_set((int)num("fov")); } } };
    t.rows[1].look = t.rows[2].look = best_look;
    t.right = 700; t.shown = watch;
    t.side = [](const TmDraw& d) { game_window(d.p); if (there()) d.p.text(L"THE GAME, AS IT IS NOW", 744, 475, 17, C_BONE, 1, 0, DWRITE_FONT_WEIGHT_SEMI_BOLD); };
});
